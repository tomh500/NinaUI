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
struct InputBrush {
    graphics::GdiObject background;
    Color border;
    Color focus;
    bool modern;

    InputBrush(Color surface, Color edge, Color accent, bool styled)
        : background(CreateSolidBrush(graphics::gdi_color(surface))), border(edge), focus(accent),
          modern(styled) {}
};

// 系统继续负责输入法、选区、滚动和可访问性。只在原生绘制后替换外框和下拉箭头。
LRESULT CALLBACK input_frame(HWND handle, UINT msg, WPARAM first, LPARAM second,
                             UINT_PTR id, DWORD_PTR token) noexcept {
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(handle, input_frame, id);
    }
    const auto result = DefSubclassProc(handle, msg, first, second);
    if (msg != WM_NCPAINT && msg != WM_PAINT && msg != WM_PRINT && msg != WM_PRINTCLIENT &&
        msg != WM_SETFOCUS && msg != WM_KILLFOCUS && msg != WM_ENABLE &&
        msg != WM_NCCALCSIZE && msg != WM_SETFONT) { return result; }
    try {
        auto node = find(token);
        if (!node || node->destroying || node->handle != handle || node->control_paint) { return result; }
        auto parent = find(node->parent);
        if (!parent || parent->destroying || !parent->control_theme) { return result; }
        auto brush = std::static_pointer_cast<InputBrush>(parent->theme_brush);
        if (!brush || !brush->modern) { return result; }
        if (msg == WM_NCCALCSIZE) {
            if (node->kind != Kind::TextBox || node->multiline || !second || !node->data) { return result; }
            // 单行 EDIT 不支持 EM_SETRECT。缩小垂直客户区，让原生插入符和文字一起居中。
            const auto font = std::static_pointer_cast<graphics::GdiObject>(node->data);
            const auto dc = GetDC(handle);
            if (!dc) { return result; }
            const auto old = SelectObject(dc, font->get());
            TEXTMETRICW metrics{};
            const bool measured = GetTextMetricsW(dc, &metrics) != FALSE;
            if (old) { SelectObject(dc, old); }
            ReleaseDC(handle, dc);
            auto& rect = first ? reinterpret_cast<NCCALCSIZE_PARAMS*>(second)->rgrc[0]
                               : *reinterpret_cast<RECT*>(second);
            if (measured && metrics.tmHeight > 0) {
                const auto pad = (std::max)(0L, (rect.bottom - rect.top - metrics.tmHeight - 2) / 2);
                rect.top += pad;
                rect.bottom -= pad;
            }
            return result;
        }
        if (msg == WM_SETFONT) {
            // EDIT 每次换字体都会按字符重新计算左右边距。
            if (node->kind == Kind::TextBox && !node->multiline) {
                const auto margin = physical(9, window_dpi(handle));
                SendMessageW(handle, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(margin, margin));
            }
            return result;
        }
        if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_ENABLE) {
            RedrawWindow(handle, nullptr, nullptr, RDW_FRAME | RDW_INVALIDATE);
            return result;
        }
        const bool combo = node->kind == Kind::ComboBox;
        if (!combo && msg == WM_PRINTCLIENT) { return result; }
        RECT bounds{};
        if (!GetWindowRect(handle, &bounds)) { return result; }
        OffsetRect(&bounds, -bounds.left, -bounds.top);
        const auto dpi = window_dpi(handle);
        const bool focused = GetFocus() == handle && IsWindowEnabled(handle);
        const auto& theme = *parent->control_theme;
        const auto ink = graphics::gdi_color(IsWindowEnabled(handle) ? theme.foreground : theme.disabled);
        const auto edge = focused ? brush->focus : brush->border;
        const bool printing = msg == WM_PRINT || msg == WM_PRINTCLIENT;
        COMBOBOXINFO info{sizeof(info)};
        if (combo && !GetComboBoxInfo(handle, &info)) { return result; }
        HDC dc = printing ? reinterpret_cast<HDC>(first) : GetWindowDC(handle);
        if (!dc) { return result; }
        struct Release {
            HWND window;
            HDC dc;
            ~Release() { if (window) { ReleaseDC(window, dc); } }
        } release{printing ? nullptr : handle, dc};
        const auto saved = SaveDC(dc);
        if (saved) {
            auto fill = static_cast<HBRUSH>(brush->background.get());
            if (combo && !IsRectEmpty(&info.rcButton)) {
                auto box = info.rcButton;
                FillRect(dc, &box, fill);
                const int x = (box.left + box.right) / 2;
                const int y = (box.top + box.bottom) / 2;
                const int r = (std::max)(2, physical(4, dpi));
                SelectObject(dc, GetStockObject(DC_PEN));
                SetDCPenColor(dc, ink);
                const POINT arrow[] = {{x - r, y - r / 2}, {x, y + r / 2}, {x + r + 1, y - r / 2 - 1}};
                Polyline(dc, arrow, 3);
            }
            const int thickness = (std::max)(2, GetSystemMetricsForDpi(SM_CXEDGE, dpi));
            if (!combo && !node->multiline) {
                RECT content{};
                if (GetClientRect(handle, &content)) {
                    const int pad = (bounds.bottom - content.bottom) / 2;
                    RECT top{0, 0, bounds.right, pad};
                    RECT bottom{0, bounds.bottom - pad, bounds.right, bounds.bottom};
                    FillRect(dc, &top, fill);
                    FillRect(dc, &bottom, fill);
                }
            }
            auto strip = bounds;
            for (int i = 0; i < thickness; ++i) {
                FrameRect(dc, &strip, fill);
                InflateRect(&strip, -1, -1);
            }
            RestoreDC(dc, saved);
            graphics::draw_input_border(dc, bounds, physical(7, dpi), edge, focused);
        }
    } catch (...) { capture_exception(); }
    return result;
}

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
    // WM_SETFONT 可能同步触发另一次主题切换。两次发送期间都要保留借出的字体。
    const auto window = hwnd(node);
    const auto previous = node.data;
    const auto handle = reinterpret_cast<WPARAM>(font->get());
    SendMessageW(window, WM_SETFONT, handle, TRUE);
    if (node.destroying || hwnd(node) != window) {
        return;
    }
    if (node.data != previous && static_cast<WPARAM>(SendMessageW(window, WM_GETFONT, 0, 0)) != handle) {
        return;
    }
    if (!node.destroying && hwnd(node) == window) {
        node.data = std::move(font);
        const auto brush = std::static_pointer_cast<InputBrush>(parent->theme_brush);
        if (node.kind == Kind::TextBox && !node.multiline && brush && brush->modern) {
            SetWindowPos(window, nullptr, 0, 0, 0, 0,
                         SWP_FRAMECHANGED | SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

void apply_control_theme(Node& node, bool enabled) {
    if (input_control(node.kind)) {
        // 视觉样式会覆盖 WM_CTLCOLOR 的画刷。仅对显式设色的输入框关闭，恢复时交还系统。
        const auto name = enabled ? L"" : nullptr;
        SetWindowTheme(hwnd(node), name, name);
        if (node.destroying || !node.handle || (node.kind != Kind::TextBox && node.kind != Kind::ComboBox)) {
            return;
        }
        const auto parent = find(node.parent);
        const auto brush = parent ? std::static_pointer_cast<InputBrush>(parent->theme_brush) : nullptr;
        if (enabled && brush && brush->modern) {
            if (!SetWindowSubclass(hwnd(node), input_frame, 1, node.token)) {
                throw UIError(Error::native_failure, "input frame");
            }
        } else if (RemoveWindowSubclass(hwnd(node), input_frame, 1) && node.kind == Kind::TextBox && !node.multiline) {
            SendMessageW(hwnd(node), EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, EC_USEFONTINFO);
            if (!node.destroying && node.handle) {
                SetWindowPos(hwnd(node), nullptr, 0, 0, 0, 0,
                             SWP_FRAMECHANGED | SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
    }
}

static void update_inputs(Node& window, std::optional<ControlTheme> theme,
                          Color border, Color accent, bool modern) {
    const auto dpi = window_dpi(hwnd(window));
    std::shared_ptr<InputBrush> brush;
    if (theme) {
        (void)control_font(dpi, theme);
        (void)graphics::gdi_color(theme->foreground);
        (void)graphics::gdi_color(theme->disabled);
        brush = std::make_shared<InputBrush>(theme->background, border, accent, modern);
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
        RedrawWindow(hwnd(window), nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    }
}

void set_control_theme(Node& window, std::optional<ControlTheme> theme) {
    update_inputs(window, std::move(theme), {}, {}, false);
}

void set_modern_inputs(Node& window, const ControlTheme& theme, Color border, Color accent, bool) {
    border.alpha = accent.alpha = 255;
    update_inputs(window, theme, border, accent, true);
}

LRESULT control_color(Node& window, HDC dc, HWND child) {
    if (!window.theme_brush) {
        return 0;
    }
    const auto& theme = *window.control_theme;
    const auto ink = IsWindowEnabled(child) ? theme.foreground : theme.disabled;
    SetTextColor(dc, graphics::gdi_color(ink));
    SetBkColor(dc, graphics::gdi_color(theme.background));
    return reinterpret_cast<LRESULT>(static_cast<InputBrush*>(window.theme_brush.get())->background.get());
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
