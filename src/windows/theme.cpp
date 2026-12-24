#include "backend.h"
#include "gdi.h"
#include <uxtheme.h>

#pragma comment(lib, "uxtheme.lib")

namespace NinaUI::detail {
void paint_control(Node& node, Painter& painter, const ControlPaint& state) {
    if (auto callback = node.control_paint) {
        Canvas canvas(painter);
        const auto revision = node.frame_revision;
        callback(canvas, state);
        canvas.finish();
        finish_frame(node, revision, canvas.next_frame_, canvas.clock_);
    }
}
} // namespace NinaUI::detail

namespace NinaUI::detail::platform {
namespace {
bool input_control(Kind kind) {
    return kind == Kind::ComboBox || kind == Kind::CheckBox || kind == Kind::TextBox || kind == Kind::Slider;
}

LOGFONTW system_font(unsigned dpi) {
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof(metrics);
    const BOOL success = dpi_api.metrics
        ? dpi_api.metrics(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, dpi)
        : SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
    if (!success) {
        throw UIError(Error::native_failure, "SPI_GETNONCLIENTMETRICS");
    }
    return metrics.lfMessageFont;
}

LOGFONTW control_font(unsigned dpi, const std::optional<ControlTheme>& theme) {
    auto spec = system_font(dpi);
    if (theme && theme->font) {
        const auto& font = *theme->font;
        const auto family = graphics::font_family(font);
        const double pixels = font.size * (dpi / 96.0);
        if (!(pixels >= 0.5 && pixels <= INT16_MAX) || family.size() >= LF_FACESIZE) {
            throw UIError(Error::invalid_argument, "control font");
        }
        std::copy_n(family.c_str(), family.size() + 1, spec.lfFaceName);
        spec.lfHeight = -std::lround(pixels);
        spec.lfWeight = font.bold ? FW_BOLD : FW_NORMAL;
    }
    return spec;
}

struct ClientDC {
    HWND window;
    HDC dc = GetDC(window);
    ~ClientDC() {
        if (dc) {
            ReleaseDC(window, dc);
        }
    }
};
} // namespace

FontMetrics message_font(const Node& window) {
    const auto dpi = window_dpi(hwnd(window));
    const auto spec = system_font(dpi);
    graphics::GdiObject font(CreateFontIndirectW(&spec));
    ClientDC client{hwnd(window)};
    graphics::SavedDC saved(client.dc);
    graphics::select_object(client.dc, font.get());
    TEXTMETRICW metrics{};
    if (!GetTextMetricsW(client.dc, &metrics)) {
        throw UIError(Error::native_failure, "GetTextMetricsW");
    }
    const auto size = std::abs(spec.lfHeight) * 96.0f / dpi;
    return {{utf8(spec.lfFaceName), size, spec.lfWeight >= FW_BOLD},
            logical(metrics.tmHeight, dpi), logical(metrics.tmAscent, dpi), logical(metrics.tmDescent, dpi)};
}

void apply_font(Node& node, unsigned dpi) {
    const auto parent = require(node.parent);
    const auto spec = control_font(dpi, parent->control_theme);
    auto font = std::make_shared<graphics::GdiObject>(CreateFontIndirectW(&spec));
    // WM_SETFONT 借用字体。等同步消息返回后再释放先前的字体。
    SendMessageW(hwnd(node), WM_SETFONT, reinterpret_cast<WPARAM>(font->get()), TRUE);
    node.data = std::move(font);
    if (node.kind == Kind::ComboBox) {
        // 固定 owner-draw 行高不会随 WM_SETFONT 自动更新，按真实字体度量同步列表行。
        const auto window = hwnd(node);
        const auto dc = GetDC(window);
        if (!dc) {
            throw UIError(Error::native_failure, "ComboBox font DC");
        }
        const auto previous = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(window, WM_GETFONT, 0, 0)));
        TEXTMETRICW metrics{};
        const bool measured = GetTextMetricsW(dc, &metrics) != 0;
        SelectObject(dc, previous);
        ReleaseDC(window, dc);
        if (!measured || SendMessageW(window, CB_SETITEMHEIGHT, 0, metrics.tmHeight + physical(4, dpi)) == CB_ERR) {
            throw UIError(Error::native_failure, "ComboBox font height");
        }
    }
}

void apply_control_theme(Node& node, bool enabled) {
    if (input_control(node.kind)) {
        // 视觉样式会覆盖 WM_CTLCOLOR 的画刷。仅对显式设色的输入框关闭，恢复时交还系统。
        const auto name = enabled ? L"" : nullptr;
        SetWindowTheme(hwnd(node), name, name);
    }
}

void set_control_theme(Node& window, std::optional<ControlTheme> theme) {
    const auto dpi = window_dpi(hwnd(window));
    std::shared_ptr<graphics::GdiObject> brush;
    if (theme) {
        (void)control_font(dpi, theme);
        (void)graphics::gdi_color(theme->foreground);
        (void)graphics::gdi_color(theme->disabled);
        brush = std::make_shared<graphics::GdiObject>(CreateSolidBrush(graphics::gdi_color(theme->background)));
    }
    std::vector<std::uint64_t> children;
    for (const auto& entry : nodes) {
        if (entry.second->parent == window.token && entry.second->kind != Kind::Window) {
            children.push_back(entry.first);
        }
    }
    window.control_theme = std::move(theme);
    window.theme_brush = std::move(brush);
    for (auto token : children) {
        auto child = find(token);
        if (!child || child->destroying || !child->handle || window.destroying) {
            continue;
        }
        apply_control_theme(*child, window.control_theme.has_value());
        if (child->destroying) {
            continue;
        }
        apply_font(*child, dpi);
        if (!child->destroying && child->kind == Kind::ComboBox) {
            position_control(*child, child->bounds, dpi);
            COMBOBOXINFO info{sizeof(COMBOBOXINFO)};
            if (GetComboBoxInfo(hwnd(*child), &info) && info.hwndList) {
                InvalidateRect(info.hwndList, nullptr, TRUE);
            }
        }
    }
    if (!window.destroying) {
        RedrawWindow(hwnd(window), nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
}

LRESULT control_color(Node& window, HDC dc, HWND child) {
    if (!window.theme_brush) {
        return 0;
    }
    const auto& theme = *window.control_theme;
    const auto ink = IsWindowEnabled(child) ? theme.foreground : theme.disabled;
    SetTextColor(dc, graphics::gdi_color(ink));
    SetBkColor(dc, graphics::gdi_color(theme.background));
    return reinterpret_cast<LRESULT>(static_cast<graphics::GdiObject*>(window.theme_brush.get())->get());
}

void set_control_paint(Node& node, std::function<void(Canvas&, const ControlPaint&)> callback) {
    if (!input_control(node.kind)) {
        throw UIError(Error::unsupported, "control_paint");
    }
    node.control_paint = std::move(callback);
    cancel_frame(node);
    node.hovered = false;
    redraw(node);
}

LRESULT control_paint_message(Node& node, UINT msg, WPARAM first, LPARAM second) {
    const auto window = hwnd(node);
    // 先让系统完成编辑、选择、输入法和焦点处理。同步通知期间可能已经销毁此控件。
    const auto result = DefSubclassProc(window, msg, first, second);
    if (node.destroying || !node.control_paint || hwnd(node) != window) {
        return result;
    }
    switch (msg) {
    case WM_MOUSEMOVE:
        if (!node.hovered) {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window, 0};
            node.hovered = TrackMouseEvent(&track) != FALSE;
            InvalidateRect(window, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        node.hovered = false;
        [[fallthrough]];
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
    case WM_ENABLE:
        InvalidateRect(window, nullptr, FALSE);
        break;
    case WM_PAINT: {
        RECT client{};
        if (GetClientRect(window, &client) && !IsRectEmpty(&client)) {
            const auto dpi = window_dpi(window);
            ClientDC target{window};
            graphics::GdiPainter painter(target.dc, dpi);
            const Rect bounds{{}, {logical(client.right, dpi), logical(client.bottom, dpi)}};
            paint_control(node, painter, {bounds, node.hovered, GetFocus() == window, !!IsWindowEnabled(window)});
        }
        break;
    }
    }
    return result;
}
} // namespace NinaUI::detail::platform
