#include "backend.h"

namespace NinaUI::detail::platform {
namespace {

// 绘图和命中共用一个 HWND。非整数 DPI 下两条边分别取整，从物理宽度反算
// 可能多出一个逻辑像素。保留控件的逻辑尺寸，用本次客户区校准画布的两条轴。
ButtonPaint snapshot(Node& node, Canvas& canvas) {
    const auto window = hwnd(node);
    const auto drawing = node.drawing;
    const auto current = [&] {
        return !node.destroying && node.handle == window && node.drawing == drawing && node.button_paint;
    };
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
    // 状态和文字查询都可能经子类过程切换画笔，旧画布不能交给后安装的回调。
    const bool numeric = node.kind == Kind::ProgressBar || node.kind == Kind::Slider;
    const auto state = numeric ? 0 : SendMessageW(window, BM_GETSTATE, 0, 0);
    if (!current()) { return {}; }
    auto text = numeric ? std::string{} : get_text(node);
    if (!current()) { return {}; }
    Rect bounds{{0, 0}, size};
    return {bounds, std::move(text), node.hovered, (state & BST_PUSHED) != 0,
            GetFocus() == window, IsWindowEnabled(window) != FALSE, node.backend};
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

Point slider_thumb(const Node& node) {
    // 滑块有系统主题保留的左右留白，使用实际滑块中心，确保拖拽与绘制重合。
    const auto window = hwnd(node);
    const auto dpi = window_dpi(window);
    RECT thumb{};
    SendMessageW(window, TBM_GETTHUMBRECT, 0, reinterpret_cast<LPARAM>(&thumb));
    return {logical((thumb.left + thumb.right) / 2, dpi), logical((thumb.top + thumb.bottom) / 2, dpi)};
}

void set_button_paint(Node& node, bool enabled) {
    if (enabled) {
        std::function<void(Canvas&)> paint = [&node](Canvas& canvas) {
            const auto state = snapshot(node, canvas);
            if (state.bounds.size.width <= 0 || state.bounds.size.height <= 0) { return; }
            if (auto callback = node.button_paint) { callback(canvas, state); }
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
        graphics::render_buffered(node, update.dc, &update.info.rcPaint);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (first && node.backend != GraphicsBackend::Direct2D) {
            graphics::render_buffered(node, reinterpret_cast<HDC>(first));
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
        // 自绘悬停不再启动系统按钮的热态动画。捕获时仍由系统跟踪按压状态。
        if (GetCapture() != window) {
            return 0;
        }
        break;
    }
    case WM_MOUSELEAVE:
        if (node.hovered) {
            node.hovered = false;
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    }
    // 点击、捕获、按键和焦点仍由系统按钮处理。它们可同步触发用户代码销毁窗口。
    const auto result = DefSubclassProc(window, msg, first, second);
    if (node.destroying || !node.handle || !node.button_paint) {
        return result;
    }
    switch (msg) {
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
    case BM_SETCHECK:
        InvalidateRect(window, nullptr, FALSE);
        break;
    case PBM_SETPOS:
    case TBM_SETPOS:
        if (node.kind == Kind::ProgressBar || node.kind == Kind::Slider) {
            InvalidateRect(window, nullptr, FALSE);
        }
        break;
    }
    return result;
}
} // namespace NinaUI::detail::platform
