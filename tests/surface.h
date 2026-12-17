#pragma once

#include <NinaUI>
#include <type_traits>
#include <memory>
#include <stdexcept>

#ifdef _WIN32
#include "../src/windows/backend.h"
#include "../src/windows/gdi.h"
#include "../src/windows/gdiplus.h"
#include "d2d_surface.h"
#else
#include "../src/linux/cairo.h"
#endif

namespace nina_test {
namespace ui = NinaUI;
namespace graphics = ui::detail::graphics;
using Backend = ui::GraphicsBackend;
using Painter = ui::detail::Painter;
using Pixels = std::vector<std::uint32_t>;

inline void check(bool condition, const char* operation) {
    if (!condition) {
        throw std::runtime_error(operation);
    }
}

#ifdef _WIN32
inline Pixels render_dc(const std::function<void(HDC)>& draw, int width, int height) {
    std::unique_ptr<std::remove_pointer_t<HDC>, decltype(&DeleteDC)> dc(CreateCompatibleDC(nullptr), DeleteDC);
    check(dc != nullptr, "CreateCompatibleDC");
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* data = nullptr;
    graphics::GdiObject bitmap(CreateDIBSection(dc.get(), &info, DIB_RGB_COLORS, &data, nullptr, 0));
    graphics::SavedDC restore_bitmap(dc.get());
    graphics::select_object(dc.get(), bitmap.get());
    draw(dc.get());
    check(GdiFlush() != FALSE, "GdiFlush");
    const auto* pixels = static_cast<const std::uint32_t*>(data);
    return Pixels(pixels, pixels + width * height);
}
#endif

// 以 96 DPI 的原生位图代替屏幕，复用库中的画笔、Canvas 和绘制回调。
inline Pixels render(Backend backend, const std::function<void(Painter&)>& draw,
                     int width = 192, int height = 144) {
#ifdef _WIN32
    return render_dc([&](HDC dc) {
        if (backend == Backend::Direct2D) {
            with_d2d_surface(dc, width, height, draw);
        } else if (backend == Backend::GDIPlus) {
            graphics::GdiPlusSession session;
            graphics::GdiPlusPainter painter(dc, 96);
            draw(painter);
        } else {
            graphics::GdiPainter painter(dc, 96);
            draw(painter);
        }
    }, width, height);
#else
    check(backend == Backend::Cairo, "Cairo backend");
    Pixels pixels(width * height);
    std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
        cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(pixels.data()),
                                            CAIRO_FORMAT_RGB24, width, height, width * 4),
        cairo_surface_destroy);
    std::unique_ptr<cairo_t, decltype(&cairo_destroy)> context(cairo_create(surface.get()), cairo_destroy);
    cairo_move_to(context.get(), 13, 17);
    {
        graphics::CairoPainter painter(context.get());
        draw(painter);
    }
    double x = 0;
    double y = 0;
    cairo_get_current_point(context.get(), &x, &y);
    check(x == 13 && y == 17, "Cairo borrowed path");
    check(cairo_status(context.get()) == CAIRO_STATUS_SUCCESS, "cairo_status");
    cairo_surface_flush(surface.get());
    return pixels;
#endif
}

} // namespace nina_test
