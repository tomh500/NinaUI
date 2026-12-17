#include <NinaUI>
#include <nina/native.h>
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace ui = NinaUI;

namespace {
void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

HWND handle(const ui::Widget& child) {
    return static_cast<HWND>(ui::native::handle(child));
}

template <class F>
void rejects_destroyed(F action) {
    try {
        action();
    } catch (const ui::UIError& error) {
        check(error.code() == ui::make_error_code(ui::Error::destroyed), "unexpected stale object error");
        return;
    }
    throw std::runtime_error("scroll accepted a destroyed object");
}

// 布局坐标属于内容，HWND 的矩形则相对于客户区移动。以原生矩形核对两套坐标。
RECT bounds(const ui::Window& window, const ui::Widget& child, int y) {
    const auto parent = static_cast<HWND>(ui::native::handle(window));
    RECT rect{};
    check(GetWindowRect(handle(child), &rect), "GetWindowRect");
    SetLastError(ERROR_SUCCESS);
    const int translation = MapWindowPoints(nullptr, parent, reinterpret_cast<POINT*>(&rect), 2);
    check(translation || GetLastError() == ERROR_SUCCESS, "MapWindowPoints");
    const auto dpi = GetDpiForWindow(parent);
    const auto origin = ui::get_position(child);
    const auto size = child.size();
    const auto shift = MulDiv(ui::scroll_offset(window), dpi, 96);
    check(dpi && origin.y == y, "scroll changed content coordinates");
    check(rect.left == MulDiv(origin.x, dpi, 96) && rect.right == MulDiv(origin.x + size.width, dpi, 96) &&
          rect.top == MulDiv(y, dpi, 96) - shift && rect.bottom == MulDiv(y + size.height, dpi, 96) - shift,
          "native child did not follow content");
    return rect;
}

// 只向隐藏输入框送达焦点通知，不用 SetFocus 激活窗口，也不向桌面注入 Tab。
void notify_focus(const ui::TextBox& editor) {
    const auto focus = GetFocus();
    SendMessageW(handle(editor), WM_SETFOCUS, 0, 0);
    SendMessageW(handle(editor), WM_KILLFOCUS, 0, 0);
    check(GetFocus() == focus, "unexpected focus transfer");
}

void ordinary_window() {
    ui::Window window("普通窗口", {460, 140});
    ui::Label caption(window, "说明");
    ui::TextBox editor(window, "末尾");
    ui::column(window, {ui::fixed(caption, 220), editor});
    const auto parent = static_cast<HWND>(ui::native::handle(window));
    ui::scroll_to(window, 42);
    editor.scroll_into_view();
    SendMessageW(parent, WM_VSCROLL, SB_BOTTOM, 0);
    notify_focus(editor);
    check(window.scroll_offset() == 0 && !(GetWindowLongPtrW(parent, GWL_STYLE) & WS_VSCROLL),
          "ordinary window unexpectedly scrolled");
    bounds(window, editor, 246);
}

// 在外层 SetWindowPos 生效前再次滚动。最终每个 HWND 都必须跟随最新偏移。
LRESULT CALLBACK redirect_scroll(HWND child, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) noexcept {
    if (msg == WM_WINDOWPOSCHANGING && RemoveWindowSubclass(child, redirect_scroll, id)) {
        SendMessageW(GetParent(child), WM_VSCROLL, SB_BOTTOM, 0);
    }
    return DefSubclassProc(child, msg, w, l);
}

void tall_field() {
    ui::WindowOptions options;
    options.scrollable = true;
    options.size = {400, 144};
    ui::Window window(options);
    ui::Label first(window), tall(window), last(window);
    ui::column(window, {first, ui::fixed(tall, 220), last}, {12, 8});
    check(SetWindowSubclass(handle(tall), redirect_scroll, 1, 0), "install scroll notification");
    window.scroll_to(20);
    check(window.scroll_offset() == 324 - window.size().height, "nested scroll lost");
    bounds(window, first, 12);
    bounds(window, tall, 52);
    bounds(window, last, 280);
    for (int i = 0; i < 2; ++i) {
        tall.scroll_into_view();
        check(bounds(window, tall, 52).top == 0, "oversized field oscillated");
    }
    window.destroy();
}

// 滚动后创建一个可拖动标签。模拟消息相对标签本身，抓取点始终在左上角内侧。
void drag_scrolled_label(ui::Window& window) {
    window.scroll_to(80);
    ui::Label label(window, "拖动");
    label.size(80, 40).position(20, 100).draggable(true);
    const auto child = handle(label);
    const auto dpi = GetDpiForWindow(child);
    const auto point = [dpi](int dy) {
        return MAKELPARAM(MulDiv(8, dpi, 96), MulDiv(8 + dy, dpi, 96));
    };
    SendMessageW(child, WM_LBUTTONDOWN, MK_LBUTTON, point(0));
    SendMessageW(child, WM_MOUSEMOVE, MK_LBUTTON, point(16));
    bounds(window, label, 116);
    window.scroll_to(120);
    SendMessageW(child, WM_MOUSEMOVE, MK_LBUTTON, point(40));
    bounds(window, label, 156);
    SendMessageW(child, WM_MOUSEMOVE, MK_LBUTTON, point(-500));
    check(bounds(window, label, 120).top == 0, "drag escaped above viewport");
    SendMessageW(child, WM_LBUTTONUP, 0, point(500));
    bounds(window, label, 120 + window.size().height - label.size().height);
    check(GetCapture() != child, "drag kept capture");
}

void form() {
    ui::WindowOptions options;
    options.scrollable = true;
    options.size = {480, 360};
    ui::Window window(options);
    ui::Label title(window, "名称");
    ui::TextBox first(window, "第一项");
    ui::TextBox a(window), b(window), c(window), d(window), e(window);
    ui::Label footer(window, "备注");
    ui::TextBox last(window, "最后一项 🌱");
    wchar_t content[32]{};
    check(GetWindowTextW(handle(last), content, 32) && std::wstring_view(content) == L"最后一项 🌱",
          "native UTF-8 text mismatch");
    const auto parent = static_cast<HWND>(ui::native::handle(window));
    const auto install = [&] {
        ui::column(window, {ui::row({ui::fixed(title, 80), first}),
                            ui::column({a, b, c, d, e}, {0, 8}),
                            ui::row({ui::fixed(footer, 80), last})}, {12, 8});
    };
    install();
    window.scroll_to(INT32_MAX);
    check(window.scroll_offset() == 0, "scrolling when all fields fit");
    bounds(window, last, 252);
    window.size(480, 132);
    constexpr int kContentHeight = 2 * 12 + 7 * 32 + 6 * 8;
    const int maximum = kContentHeight - window.size().height;
    check(maximum > 0 && (GetWindowLongPtrW(parent, GWL_STYLE) & WS_VSCROLL), "no vertical scrollbar");
    ui::scroll_to(window, 61);
    check(ui::scroll_offset(window) == 61, "explicit offset");
    check(bounds(window, first, 12).bottom < 0, "first field still in view");
    bounds(window, last, 252);

    const auto height = window.size().height;
    auto item = ui::MenuBar(window).add_menu("文件").add_item("关闭");
    const auto menu = GetMenu(parent);
    check(menu && item.valid() && window.size().height == height, "menu changed viewport height");
    window.scroll_to(INT32_MIN);
    check(window.scroll_offset() == 0, "negative offset");
    window.scroll_to(INT32_MAX);
    check(window.scroll_offset() == maximum, "excess offset");
    bounds(window, last, 252);
    const auto scroll = [&](int action) {
        SendMessageW(parent, WM_VSCROLL, MAKEWPARAM(action, 0), 0);
        check(GetScrollPos(parent, SB_VERT) == window.scroll_offset(), "native thumb position");
        bounds(window, last, 252);
    };
    scroll(SB_TOP);
    check(!window.scroll_offset(), "scroll to top");
    SendMessageW(parent, WM_VSCROLL, SB_BOTTOM, reinterpret_cast<LPARAM>(handle(first)));
    check(!window.scroll_offset(), "child scrollbar moved its parent");
    scroll(SB_LINEDOWN);
    check(window.scroll_offset() > 0 && window.scroll_offset() < height, "line down");
    scroll(SB_LINEUP);
    check(!window.scroll_offset(), "line up");
    scroll(SB_PAGEDOWN);
    check(window.scroll_offset() == height, "page down");
    scroll(SB_PAGEUP);
    check(!window.scroll_offset(), "page up");
    scroll(SB_BOTTOM);
    check(window.scroll_offset() == maximum, "scroll to bottom");
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
    SendMessageW(parent, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA / 2), 0);
    check(window.scroll_offset() == maximum, "premature half-wheel movement");
    SendMessageW(parent, WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA / 2), 0);
    const auto step = (std::min<std::int64_t>)(height, std::int64_t{lines} * 24);
    check(window.scroll_offset() == maximum - step, "wheel up");
    SendMessageW(parent, WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
    check(window.scroll_offset() == maximum, "wheel down");

    // 滚动到可见范围时只移动必要距离。随后通过原生焦点通知验证两个方向的自动滚动。
    last.scroll_into_view();
    check(window.scroll_offset() == maximum, "visible field moved");
    ui::scroll_into_view(first);
    check(window.scroll_offset() == 12 && bounds(window, first, 12).top == 0, "reveal first");
    notify_focus(last);
    RECT client{};
    check(GetClientRect(parent, &client) && bounds(window, last, 252).bottom == client.bottom,
          "focused field not at viewport bottom");
    notify_focus(first);
    check(bounds(window, first, 12).top == 0, "focus did not bring back first field");
    check(GetMenu(parent) == menu && !IsWindowVisible(parent), "menu or visibility changed");
    drag_scrolled_label(window);

    window.scroll_to(maximum).size(480, 360);
    check(window.scroll_offset() == 0, "resize did not reset scroll");
    bounds(window, last, 252);
    window.size(480, 132).scroll_to(maximum);
    ui::clear_layout(window);
    window.scroll_to(maximum);
    check(window.scroll_offset() == 0 && !(GetWindowLongPtrW(parent, GWL_STYLE) & WS_VSCROLL),
          "stale scrolling after clear_layout");
    bounds(window, last, 252);
    install();
    window.scroll_to(INT32_MAX);
    e.destroy();
    check(window.scroll_offset() == maximum - 40, "removed row did not shorten range");
    bounds(window, last, 212);
    d.destroy();
    c.destroy();
    b.destroy();
    a.destroy();
    check(window.scroll_offset() == 0 && !(GetWindowLongPtrW(parent, GWL_STYLE) & WS_VSCROLL),
          "empty nested group retained scroll range");
    bounds(window, last, 52);
    SendMessageW(parent, WM_CLOSE, 0, 0);
    check(!window.valid() && !last.valid() && !item.valid() && !IsWindow(parent), "close retained controls");
    rejects_destroyed([&] { ui::scroll_to(window, 0); });
    rejects_destroyed([&] { ui::scroll_into_view(last); });
}
} // namespace

int main() {
    try {
        ui::Application app;
        ordinary_window();
        tall_field();
        form();
        // 所有窗口都已关闭，事件循环只需重新抛出原生回调可能保存的异常。
        app.run();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
