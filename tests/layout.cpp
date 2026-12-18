#include <NinaUI>
#include <nina/native.h>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <commctrl.h>
#endif

namespace ui = NinaUI;

namespace {
void check(bool result, const char* message) {
    if (!result) {
        throw std::runtime_error(message);
    }
}

template <typename F>
void rejects(F action, ui::Error expected = ui::Error::invalid_argument) {
    try {
        action();
    } catch (const ui::UIError& error) {
        check(error.code() == ui::make_error_code(expected), "unexpected error code");
        return;
    }
    throw std::runtime_error("invalid layout accepted");
}

#ifdef _WIN32
RECT native_bounds(const ui::Widget& control) {
    const HWND handle = static_cast<HWND>(ui::native::handle(control));
    RECT rect{};
    check(GetWindowRect(handle, &rect) != 0, "native bounds");
    SetLastError(ERROR_SUCCESS);
    const int offset = MapWindowPoints(nullptr, GetParent(handle), reinterpret_cast<POINT*>(&rect), 2);
    check(offset != 0 || GetLastError() == ERROR_SUCCESS, "native coordinates");
    return rect;
}
#endif

void bounds(const ui::Widget& control, int x, int y, int width, int height) {
    auto p = ui::get_position(control);
    auto size = ui::get_size(control);
    if (p.x != x || p.y != y || size.width != width || size.height != height) {
        std::cerr << "actual " << p.x << ',' << p.y << ' ' << size.width << 'x' << size.height
                  << ", expected " << x << ',' << y << ' ' << width << 'x' << height << '\n';
        throw std::runtime_error("layout mismatch");
    }
#ifdef _WIN32
    const HWND handle = static_cast<HWND>(ui::native::handle(control));
    const auto rect = native_bounds(control);
    const int dpi = static_cast<int>(GetDpiForWindow(handle));
    check(dpi && rect.left == MulDiv(x, dpi, 96) && rect.top == MulDiv(y, dpi, 96) &&
          rect.right == MulDiv(x + width, dpi, 96) &&
          rect.bottom == MulDiv(y + height, dpi, 96), "native position or size");
#endif
}

#ifdef _WIN32
void dpi_edges() {
    ui::Window window("DPI", {320, 200});
    ui::Button a(window), b(window), c(window), d(window);
    // 在 125% 下，分开换算 10 和 150 会得到 13 + 188，公共边界 160 实际为 200。
    ui::row(window, {a, b}, {10, 0});
    bounds(a, 10, 10, 150, 32);
    check(native_bounds(a).right == native_bounds(b).left, "row boundary");
    a.size(150, 34);
    b.size(150, 34);
    ui::grid(window, 2, {a, b, c, d}, {10, 0});
    bounds(c, 10, 44, 150, 32);
    check(native_bounds(a).bottom == native_bounds(c).top &&
          native_bounds(c).right == native_bounds(d).left, "grid boundaries");

    // 预检必须早于第一项移动，失败也不能替换已生效的网格。
    rejects([&] { ui::row(window, {a, ui::fixed(b, 100000)}); });
    bounds(a, 10, 10, 150, 34);
    window.size(340, 200);
    bounds(c, 10, 44, 160, 32);
    ui::clear_layout(window);
    a.position(-10, -6);
    bounds(a, -10, -6, 160, 34);
    rejects([&] { a.position(INT32_MAX, 0); });
    rejects([&] { a.position(0, INT32_MIN); });
    rejects([&] { a.size(INT32_MAX, 32); });
    bounds(a, -10, -6, 160, 34);
    ui::ComboBox choices(window);
    rejects([&] { choices.size(160, INT32_MAX); });
    check(choices.size().height == 32, "dropdown overflow changed logical height");
}
#endif

void rows() {
#ifdef _WIN32
    dpi_edges();
#endif
    auto window = ui::create_window("测试 🌱", {520, 300});
    auto first = ui::create_button(window, "确认");
    auto second = ui::create_button(window, "取消");
    ui::on_paint(first, [](ui::Canvas&, const ui::ButtonPaint&) {});
    ui::row(window, {first, second}, {10, 8});
    auto moved = std::move(first);
    for (int width : {520, 701, 361, 700, 520}) {
        ui::set_size(window, {width, 300});
        const int available = width - 28;
        bounds(moved, 10, 10, available / 2, 32);
        bounds(second, 18 + available / 2, 10, available - available / 2, 32);
    }
    ui::row(window, {ui::stretch(moved, 2, 60), ui::stretch(second, 1, 30)}, {10, 8});
    bounds(moved, 10, 10, 328, 32);
    bounds(second, 346, 10, 164, 32);
    ui::row(window, {ui::stretch(moved, 1, 310), ui::fixed(second, 120)}, {10, 8});
    window.size(360, 300);
    bounds(moved, 10, 10, 310, 32);
    bounds(second, 328, 10, 120, 32);
    window.size(520, 300);
    bounds(moved, 10, 10, 372, 32);
    bounds(second, 390, 10, 120, 32);
    ui::hide(moved);
    window.size(620, 300);
    bounds(moved, 10, 10, 472, 32);
    bounds(second, 490, 10, 120, 32);
    ui::show(moved);
    ui::clear_layout(window);
    window.size(460, 300);
    bounds(moved, 10, 10, 472, 32);
    check(!window.visible(), "layout made a window visible");
}

void grid() {
    ui::Window window("网格", {521, 320});
    ui::Label name(window, "姓名");
    ui::TextBox first(window, "小明");
    ui::Label work(window, "职业");
    ui::TextBox second(window, "工程师");
    first.size(160, 48);
    ui::grid(window, 2, {name, first, work, second}, {10, 8});
    for (int width : {521, 700, 360, 521}) {
        window.size(width, 320);
        const int left = (width - 28) / 2;
        const int right = width - 28 - left;
        bounds(name, 10, 10, left, 32);
        bounds(first, 18 + left, 10, right, 48);
        bounds(work, 10, 66, left, 32);
        bounds(second, 18 + left, 66, right, 32);
    }
    auto id = first.id();
    first.destroy();
    bounds(work, 264, 10, 247, 32);
    bounds(second, 10, 50, 246, 32);
    ui::WidgetOptions options;
    options.id = id;
    options.position = {30, 42};
    ui::Button replacement(window, options);
    window.size(640, 320);
    bounds(replacement, 30, 42, 160, 32);
    bounds(second, 10, 50, 306, 32);
    ui::destroy(window);
    check(!name.valid() && !work.valid() && !second.valid(), "child outlived parent");
}

void nested() {
    ui::Window window("编辑", {510, 320});
    ui::TextBox title(window, "汉字");
    ui::Button save(window, "保存");
    ui::TextBox editor(window, "正文");
    ui::Label status(window, "就绪");
    ui::column(window, {ui::row({title, ui::fixed(save, 100)}),
                        ui::stretch(editor, 1, 60), status}, {10, 8});
    for (int height : {320, 601, 240, 320}) {
        window.size(510, height);
        bounds(title, 10, 10, 380, 32);
        bounds(save, 400, 10, 100, 32);
        bounds(editor, 10, 50, 490, height - 100);
        bounds(status, 10, height - 42, 490, 32);
    }
    title.size(170, 46);
    bounds(editor, 10, 64, 490, 206);
    ui::column(window, {ui::grid(2, {title, save}, {4, 6}), editor, status}, {10, 8});
    bounds(editor, 10, 72, 490, 32);
    bounds(status, 10, 112, 490, 32);
    title.destroy();
    save.destroy();
    bounds(editor, 10, 10, 490, 32);
    bounds(status, 10, 50, 490, 32);
    std::initializer_list<std::reference_wrapper<ui::Widget>> original{editor, status};
    ui::column(window, original);
    bounds(status, 16, 58, 478, 32);
    ui::column(window, {});
    window.size(540, 350);
    bounds(status, 16, 58, 478, 32);
}

void minimums() {
    ui::Window window("Minimums", {320, 115});
    ui::Button a(window), b(window);
    ui::Label c(window);
    ui::row(window, {ui::row({ui::fixed(a, 180), b}), c});
    check(b.position().x == 206 && c.position().x == b.position().x + b.size().width + 10,
          "nested row overlap");
    ui::column(window, {ui::stretch(ui::column({a, b})), c});
    bounds(c, 16, 100, 288, 32);
    ui::grid(window, 2, {ui::row({ui::fixed(a, 180), b}), c});
    bounds(c, 217, 16, 191, 32);
    ui::column(window, {std::ref(a), std::ref(c)});
    ui::Widget& base = a;
    ui::column(window, {std::ref(base), c});
    bounds(c, 16, 58, 288, 32);
}

#ifdef _WIN32
struct Replacement {
    ui::Window& window;
    ui::Button& a;
    ui::Button& b;
    bool fired = false;
    std::exception_ptr error{};
};

LRESULT CALLBACK replace_layout(HWND handle, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) noexcept {
    auto& state = *reinterpret_cast<Replacement*>(data);
    if (msg == WM_WINDOWPOSCHANGING && !state.fired) {
        state.fired = true;
        try {
            ui::column(state.window, {state.a, state.b}, {36, 10});
        } catch (...) {
            state.error = std::current_exception();
        }
    }
    return DefSubclassProc(handle, msg, w, l);
}

void reentry() {
    ui::Window window("Reentry", {680, 320});
    ui::Button a(window), b(window);
    ui::row(window, {a, b});
    const auto native = static_cast<HWND>(ui::native::handle(a));
    for (int i = 0; i != 2; ++i) {
        Replacement state{window, a, b};
        check(SetWindowSubclass(native, replace_layout, 77, reinterpret_cast<DWORD_PTR>(&state)) != 0,
              "test subclass");
        ui::row(window, {ui::fixed(a, 172), b}, {12, 8});
        RemoveWindowSubclass(native, replace_layout, 77);
        if (state.error) {
            std::rethrow_exception(state.error);
        }
        check(state.fired, "no native bounds notification");
        bounds(a, 36, 36, 608, 32);
        bounds(b, 36, 78, 608, 32);
    }
    rejects([&] { ui::row(window, {a, ui::fixed(b, 100000)}); });
    bounds(a, 36, 36, 608, 32);
    window.size(660, 320);
    bounds(b, 36, 78, 588, 32);
}
#endif

void scroll_view() {
    ui::Window window("Viewport", {520, 320});
    ui::Label sidebar(window);
    auto view = ui::create_scroll_view(window, {{124, 12}, {300, 180}}, 540);
    ui::TextBox editor(view, "input");
    editor.position(18, 410);
    ui::scroll_to(view, 105);
    check(view.scroll_offset() == 105 && !window.scroll_offset(), "isolated offset");
    const auto point = ui::to_viewport(view, editor.position());
    check(point.x == 18 && point.y == 305 && view.to_content(point).y == 410, "viewport coordinates");
    rejects([&] { view.to_content({0, INT32_MAX}); });
    rejects([&] { ui::set_content_height(view, -1); });
    ui::row(window, {ui::fixed(sidebar, 100), view});
    ui::column(view, {editor});
    check(view.content_height() == 540, "layout lost explicit extent");
    ui::clear_layout(view);
    check(view.content_height() == 540, "clear lost explicit extent");
    ui::set_content_height(view, 0);
    check(!view.scroll_offset() && !ui::get_content_height(view), "offset after shrink");
    window.destroy();
    check(!view.valid() && !editor.valid(), "viewport subtree outlived owner");
}

void invalid() {
    ui::Window window("Invalid", {510, 320});
    ui::Window other("Other");
    ui::Button a(window), b(window), foreign(other);
    ui::row(window, {a, b}, {10, 8});
    rejects([&] { ui::column(window, {a, ui::row({b, a})}); });
    rejects([&] { ui::grid(window, 2, {a, foreign}); });
    rejects([&] { ui::grid(window, 0, {a, b}); });
    rejects([&] { ui::grid(window, 2, {a, ui::fixed(b, 50)}); });
    rejects([&] { ui::row(window, {a}, {-1, 0}); });
    rejects([&] { ui::row(window, {a}, {0, -1}); });
    rejects([&] { ui::column(window, {a, b}, {0, INT32_MAX}); });
    rejects([&] { ui::row(window, {a, b}, {INT32_MAX, 2}); });
    rejects([&] { ui::row(window, {ui::stretch(a, 0)}); });
    rejects([&] { ui::row(window, {ui::stretch(a, 1, -1)}); });
    rejects([&] { ui::row(window, {ui::fixed(a, 0)}); });
    rejects([&] { ui::row(window, {a, ui::fixed(b, INT32_MAX)}); });
    bounds(a, 10, 10, 241, 32);
    window.size(600, 320);
    bounds(b, 304, 10, 286, 32);
    auto old = ui::row({a, b});
    a.destroy();
    rejects([&] { ui::column(window, {old}); }, ui::Error::destroyed);
    bounds(b, 10, 10, 580, 32);
}
} // namespace

int main() {
    try {
        ui::Application app;
        rows();
        grid();
        nested();
        minimums();
        scroll_view();
#ifdef _WIN32
        reentry();
#endif
        invalid();
        check(ui::detail::nodes.empty() && !ui::detail::pending, "layout leaked state");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
