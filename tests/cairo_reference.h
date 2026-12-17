#pragma once

#include "surface.h"

namespace nina_test {
// 直接向 Cairo/Pango 提交同一场景的绝对坐标，与 NinaUI 的变换、颜色、布局和解码路径独立。
inline Pixels reference(Backend backend) {
    check(backend == Backend::Cairo, "Cairo reference");
    Pixels pixels(192 * 144);
    std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
        cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(pixels.data()),
                                            CAIRO_FORMAT_RGB24, 192, 144, 192 * 4),
        cairo_surface_destroy);
    std::unique_ptr<cairo_t, decltype(&cairo_destroy)> context(cairo_create(surface.get()), cairo_destroy);
    auto* cr = context.get();
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> image(
        cairo_image_surface_create_from_png("tests/透明.png"), cairo_surface_destroy);
    cairo_set_source_surface(cr, image.get(), 8, 8);
    cairo_paint(cr);

    const double half_pi = std::acos(-1.0) / 2;
    cairo_set_source_rgb(cr, 0, 128.0 / 255, 0);
    cairo_arc(cr, 82, 18, 10, -half_pi, 0);
    cairo_arc(cr, 82, 38, 10, 0, half_pi);
    cairo_arc(cr, 42, 38, 10, half_pi, 2 * half_pi);
    cairo_arc(cr, 42, 18, 10, 2 * half_pi, 3 * half_pi);
    cairo_close_path(cr);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 1, 0, 0, 128.0 / 255);
    cairo_rectangle(cr, 104, 8, 36, 36);
    cairo_fill(cr);
    cairo_set_source_rgba(cr, 0, 0, 1, 128.0 / 255);
    cairo_rectangle(cr, 120, 24, 36, 36);
    cairo_fill(cr);

    std::unique_ptr<PangoLayout, decltype(&g_object_unref)> layout(pango_cairo_create_layout(cr), g_object_unref);
    std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)> font(
        pango_font_description_from_string("Sans 20px"), pango_font_description_free);
    pango_layout_set_font_description(layout.get(), font.get());
    pango_layout_set_text(layout.get(), "你好", -1);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_move_to(cr, 8, 64);
    pango_cairo_show_layout(cr, layout.get());
    cairo_set_source_rgb(cr, 0, 0, 1);
    cairo_rectangle(cr, 20, 112, 28, 20);
    cairo_fill(cr);
    cairo_surface_flush(surface.get());
    check(cairo_status(cr) == CAIRO_STATUS_SUCCESS, "Cairo reference status");
    return pixels;
}
} // namespace nina_test
