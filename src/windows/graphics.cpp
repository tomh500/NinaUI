#include "backend.h"

#include <algorithm>
#include <memory>
#include <type_traits>

namespace NinaUI::detail::graphics {

// Windows 不把 Pango 的通用族名 Sans 识别为具体字体。三个后端共用相同的系统字体。
std::wstring font_family(const FontOptions& font) {
    if (font.family.empty() || font.family == "Sans") {
        return L"Segoe UI";
    }
    return platform::wide(font.family);
}

} // namespace NinaUI::detail::graphics

#include "gdi.h"
#include "gdiplus.h"
#include "d2d.h"



namespace NinaUI::detail::graphics {

struct DrawingState {
    std::unique_ptr<GdiPlusSession> plus;
    std::unique_ptr<Direct2DSession> direct;
    bool painting = false;
};

void select_backend(Node& node, GraphicsBackend requested) {
    // 先创建新后端。初始化失败时原窗口仍保留原有后端和完整资源。
    auto state = std::make_shared<DrawingState>();
    switch (requested) {
    case GraphicsBackend::Auto:
    case GraphicsBackend::GDI:
        requested = GraphicsBackend::GDI;
        break;
    case GraphicsBackend::GDIPlus:
        state->plus = std::make_unique<GdiPlusSession>();
        break;
    case GraphicsBackend::Direct2D:
        state->direct = std::make_unique<Direct2DSession>(static_cast<HWND>(node.handle));
        break;
    default:
        throw UIError(Error::unsupported, "graphics backend");
    }
#ifdef NINA_TEST_BACKEND_FAILURE
    // 只在独立恢复测试中模拟最后一步失败，此时新画笔和旧窗口仍分别拥有自己的资源。
    extern void check_backend_commit(const Node&, GraphicsBackend);
    check_backend_commit(node, requested);
#endif
    node.drawing = std::move(state);
    node.backend = requested;
}

void render(Node& node, HDC dc, unsigned dpi) {
    // 回调可能关闭窗口、切换后端或进入一个嵌套的消息循环。此处持有本帧状态，
    // 让外层先结束绘制并释放画笔，再释放旧后端，同时避免向同一个目标嵌套 BeginDraw。
    auto state = std::static_pointer_cast<DrawingState>(node.drawing);
    if (!state) {
        throw UIError(Error::backend_unavailable, "render");
    }
    if (state->painting) {
        return;
    }
    state->painting = true;
    struct PaintGuard {
        DrawingState& state;
        ~PaintGuard() {
            state.painting = false;
        }
    } guard{*state};

    if (state->direct) {
        render_direct2d(node, *state->direct, dpi);
    } else if (state->plus) {
        GdiPlusPainter painter(dc, dpi);
        paint(node, painter);
    } else {
        GdiPainter painter(dc, dpi);
        paint(node, painter);
    }
}

// 位图必须先从内存 DC 中换出才能释放，回调抛出异常时也遵守这个顺序。
struct PaintBuffer {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ previous;

    PaintBuffer(HDC target, int width, int height)
        : dc(CreateCompatibleDC(target)),
          bitmap(CreateCompatibleBitmap(target, width, height)),
          previous(dc && bitmap ? SelectObject(dc, bitmap) : nullptr) {}

    PaintBuffer(const PaintBuffer&) = delete;
    PaintBuffer& operator=(const PaintBuffer&) = delete;

    ~PaintBuffer() {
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

void render_buffered(Node& node, HDC target, const RECT* update) {
    const auto state = std::static_pointer_cast<DrawingState>(node.drawing);
    // 嵌套消息循环中 render 会跳过绘制，不能把只有背景色的位图提交出去。
    if (state && state->painting) {
        return;
    }
    const auto window = platform::hwnd(node);
    const auto dpi = platform::window_dpi(window);
    if (node.backend == GraphicsBackend::Direct2D) {
        render(node, target, dpi);
        return;
    }
    RECT client{};
    if (!GetClientRect(window, &client)) {
        throw UIError(Error::native_failure, "GetClientRect");
    }
    RECT area = client;
    if ((update && !IntersectRect(&area, &client, update)) || IsRectEmpty(&area)) {
        return;
    }
    // 保持窗口原点和完整画布坐标。目标 DC 的系统裁剪区还会排除子窗口和无效区之间的空隙。
    PaintBuffer buffer(target, client.right, client.bottom);
    if (!buffer.previous || !FillRect(buffer.dc, &area, GetSysColorBrush(COLOR_WINDOW))) {
        throw UIError(Error::native_failure, "paint bitmap");
    }
    render(node, buffer.dc, dpi);
    if (!node.destroying && node.handle == window && node.drawing == state &&
        !BitBlt(target, area.left, area.top, area.right - area.left, area.bottom - area.top,
                buffer.dc, area.left, area.top, SRCCOPY)) {
        throw UIError(Error::native_failure, "BitBlt");
    }
}

} // namespace NinaUI::detail::graphics
