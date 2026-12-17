#include "backend.h"

namespace NinaUI::detail::platform {
namespace {

// 绘图和命中共用一个 HWND。非整数 DPI 下两条边分别取整，从物理宽度反算
// 可能多出一个逻辑像素。保留控件的逻辑尺寸，用本次客户区校准画布的两条轴。
ButtonPaint snapshot(Node& node, Canvas& canvas) {
    const auto window = hwnd(node);
    RECT client{};
    if (!GetClientRect(window, &client)) {
        throw UIError(Error::native_failure, "GetClientRect");
    }
    if (!client.right || !client.bottom) {
        return {};
    }
    const auto size = node.bounds.size;
    const float ratio = window_dpi(window) / 96.0f;
    const float sx = static_cast<float>(client.right) / size.width;
    const float sy = static_cast<float>(client.bottom) / size.height;
    canvas.scale(sx / ratio, sy / ratio);
    const auto state = SendMessageW(window, BM_GETSTATE, 0, 0);
    Rect bounds{{0, 0}, size};
    return {bounds, get_text(node), node.hovered, (state & BST_PUSHED) != 0,
            GetFocus() == window, IsWindowEnabled(window) != FALSE, node.backend};
}

// GDI 和 GDI+ 画进临时位图，完成整帧后才提交，避免用户看到背景擦除和文字分次出现。
// Direct2D 自带 HWND 渲染目标，直接向同一个按钮提交，无需再复制一次。
struct Buffer {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ previous;

    Buffer(HDC target, int width, int height)
        : dc(CreateCompatibleDC(target)),
          bitmap(CreateCompatibleBitmap(target, width, height)),
          previous(dc && bitmap ? SelectObject(dc, bitmap) : nullptr) {}

    ~Buffer() {
        if (previous) {
            SelectObject(dc, previous);
        }
        if (bitmap) {
            DeleteObject(bitmap);
        }
        if (dc) {
            DeleteDC(dc);
        }
    }
};

void draw_button(Node& node, HDC target) {
    const auto window = hwnd(node);
    const unsigned dpi = window_dpi(window);
    if (node.backend == GraphicsBackend::Direct2D) {
        graphics::render(node, target, dpi);
        return;
    }
    RECT client{};
    if (!GetClientRect(window, &client)) {
        throw UIError(Error::native_failure, "GetClientRect");
    }
    if (!client.right || !client.bottom) {
        return;
    }
    Buffer buffer(target, client.right, client.bottom);
    if (!buffer.previous || !FillRect(buffer.dc, &client, GetSysColorBrush(COLOR_WINDOW))) {
        throw UIError(Error::native_failure, "button bitmap");
    }
    graphics::render(node, buffer.dc, dpi);
    if (!node.destroying && node.handle && !BitBlt(target, 0, 0, client.right, client.bottom,
                                                  buffer.dc, 0, 0, SRCCOPY)) {
        throw UIError(Error::native_failure, "button BitBlt");
    }
}

struct UpdateRegion {
    HWND window;
    PAINTSTRUCT info{};
    HDC dc = BeginPaint(window, &info);
    ~UpdateRegion() {
        if (dc) {
            EndPaint(window, &info);
        }
    }
};

} // namespace

void set_button_paint(Node& node, bool enabled) {
    if (enabled) {
        std::function<void(Canvas&)> paint = [&node](Canvas& canvas) {
            auto callback = node.button_paint;
            const auto state = snapshot(node, canvas);
            if (callback && state.bounds.size.width > 0 && state.bounds.size.height > 0) {
                callback(canvas, state);
            }
        };
        const auto backend = node.backend == GraphicsBackend::Auto ? GraphicsBackend::GDIPlus : node.backend;
        graphics::select_backend(node, backend);
        node.paint.swap(paint);
    } else {
        node.paint = {};
        node.drawing.reset();
        node.hovered = false;
    }
    InvalidateRect(hwnd(node), nullptr, TRUE);
}

LRESULT button_message(Node& node, UINT msg, WPARAM first, LPARAM second) {
    const auto window = hwnd(node);
    switch (msg) {
    case WM_ERASEBKGND:
        return TRUE;
    case WM_PAINT: {
        UpdateRegion update{window};
        if (!update.dc) {
            throw UIError(Error::native_failure, "BeginPaint");
        }
        draw_button(node, update.dc);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (first && node.backend != GraphicsBackend::Direct2D) {
            draw_button(node, reinterpret_cast<HDC>(first));
            return 0;
        }
        break;
    case WM_MOUSEMOVE: {
        RECT client{};
        const POINT cursor{static_cast<short>(LOWORD(second)), static_cast<short>(HIWORD(second))};
        const bool inside = GetClientRect(window, &client) && PtInRect(&client, cursor);
        if (inside != node.hovered) {
            if (inside) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
                if (!TrackMouseEvent(&track)) {
                    throw UIError(Error::native_failure, "TrackMouseEvent");
                }
            }
            node.hovered = inside;
            InvalidateRect(window, nullptr, FALSE);
        }
        break;
    }
    case WM_MOUSELEAVE:
        node.hovered = false;
        break;
    }
    // 点击、捕获、按键和焦点仍由系统按钮处理。它们可同步触发用户代码销毁窗口。
    const auto result = DefSubclassProc(window, msg, first, second);
    if (node.destroying || !node.handle || !node.button_paint) {
        return result;
    }
    switch (msg) {
    case WM_MOUSELEAVE:
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_SETTEXT:
    case WM_ENABLE:
    case WM_SIZE:
    case WM_CAPTURECHANGED:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_KEYDOWN:
    case WM_KEYUP:
    case BM_SETSTATE:
        InvalidateRect(window, nullptr, FALSE);
        break;
    }
    return result;
}
} // namespace NinaUI::detail::platform
