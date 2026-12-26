#pragma once

#include <cairo.h>
#include <pango/pangocairo.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace NinaUI::detail::graphics {

// GTK 在快照阶段为 DrawingArea 借出 cairo_t。这里保存并恢复状态，
// 不销毁由 GTK 拥有的上下文。异常退出也不能把变换或裁剪泄漏给下一次绘制。
class CairoState final {
public:
    explicit CairoState(cairo_t* context) : context_(context) {
        cairo_save(context_);
    }

    CairoState(const CairoState&) = delete;
    CairoState& operator=(const CairoState&) = delete;

    ~CairoState() {
        cairo_restore(context_);
    }

private:
    cairo_t* context_;
};

class CairoPainter final : public Painter {
public:
    explicit CairoPainter(cairo_t* context)
        : context_(context), previous_path_(cairo_copy_path(context), cairo_path_destroy) {
        // 当前路径不随 cairo_save 保存。先拷贝借入的路径，避免第一次填充或裁剪误用它。
        if (previous_path_->status != CAIRO_STATUS_SUCCESS) {
            throw UIError(Error::native_failure, "cairo_copy_path");
        }
        save();
        cairo_new_path(context_);
    }

    ~CairoPainter() override {
        // Canvas 已配对应用保存的各层。先恢复 GTK 的变换，才能用原坐标还原借入的路径。
        cairo_restore(context_);
        cairo_new_path(context_);
        cairo_append_path(context_, previous_path_.get());
    }

    void save() override {
        cairo_save(context_);
        check();
    }

    void restore() override {
        cairo_restore(context_);
        check();
    }

    void clip_rect(Rect bounds) override {
        // Cairo 的内部路径使用定点坐标。超大离屏矩形可能在转换时绕回可见区。
        // 先在用户空间用双精度求交，再交给 Cairo 保留 GTK 非矩形裁剪的真实形状。
        double left, top, right, bottom;
        cairo_clip_extents(context_, &left, &top, &right, &bottom);
        left = std::max(left, double(bounds.position.x));
        top = std::max(top, double(bounds.position.y));
        right = std::min(right, double(bounds.position.x) + bounds.size.width);
        bottom = std::min(bottom, double(bounds.position.y) + bounds.size.height);
        cairo_new_path(context_);
        if (right > left && bottom > top) {
            cairo_rectangle(context_, left, top, right - left, bottom - top);
        }
        cairo_clip(context_);
        check();
    }

    void path(const Path& shape, Color color, float width, bool fill) override {
        CairoState state(context_);
        trace_path(shape);
        finish(color, width, fill);
    }

    void gradient_path(const Path& shape, const LinearGradient& gradient) override {
        // 先检查画刷，避免将失败的模式绑定到 GTK 借出的上下文，导致同一帧后续绘制失效。
        std::unique_ptr<cairo_pattern_t, decltype(&cairo_pattern_destroy)> pattern(
            cairo_pattern_create_linear(gradient.from.x, gradient.from.y, gradient.to.x, gradient.to.y),
            cairo_pattern_destroy);
        add_stop(pattern.get(), 0, gradient.start);
        add_stop(pattern.get(), 1, gradient.end);
        cairo_pattern_set_extend(pattern.get(), CAIRO_EXTEND_REFLECT);
        if (cairo_pattern_status(pattern.get()) != CAIRO_STATUS_SUCCESS) {
            throw UIError(Error::native_failure, "cairo_pattern_create_linear");
        }

        CairoState state(context_);
        trace_path(shape);
        cairo_set_source(context_, pattern.get());
        cairo_fill(context_);
        check();
    }

    void line(Point from, Point to, Color color, float width) override {
        cairo_move_to(context_, from.x, from.y);
        cairo_line_to(context_, to.x, to.y);
        finish(color, width, false);
    }

    void rect(Rect bounds, Color color, float width, bool fill) override {
        rectangle_path(bounds);
        finish(color, width, fill);
    }

    void rounded_rect(Rect bounds, int diameter, Color color, float width, bool fill) override {
        const double radius = diameter / 2.0;
        const double left = bounds.position.x + radius;
        const double top = bounds.position.y + radius;
        const double right = bounds.position.x + bounds.size.width - radius;
        const double bottom = bounds.position.y + bounds.size.height - radius;
        const double pi = std::acos(-1.0);
        // Cairo 用弧度表示角度。沿顺时针连接四段圆弧，闭合后再统一填充或描边。
        cairo_new_sub_path(context_);
        cairo_arc(context_, right, top, radius, -pi / 2, 0);
        cairo_arc(context_, right, bottom, radius, 0, pi / 2);
        cairo_arc(context_, left, bottom, radius, pi / 2, pi);
        cairo_arc(context_, left, top, radius, pi, 3 * pi / 2);
        cairo_close_path(context_);
        finish(color, width, fill);
    }

    void ellipse(Rect bounds, Color color, float width, bool fill) override {
        const auto radius_x = bounds.size.width / 2.0;
        const auto radius_y = bounds.size.height / 2.0;
        {
            // Cairo 的当前路径不属于 save/restore 的图形状态。
            // 先在单位圆空间建立椭圆，再恢复用户坐标系，让描边各方向等宽。
            CairoState unit_circle(context_);
            cairo_translate(context_, bounds.position.x + radius_x, bounds.position.y + radius_y);
            cairo_scale(context_, radius_x, radius_y);
            cairo_arc(context_, 0, 0, 1, 0, 2 * std::acos(-1.0));
            cairo_close_path(context_);
        }
        finish(color, width, fill);
    }

    void polygon(const std::vector<Point>& points, Color color, float width, bool fill) override {
        cairo_move_to(context_, points.front().x, points.front().y);
        for (std::size_t i = 1; i < points.size(); ++i) {
            cairo_line_to(context_, points[i].x, points[i].y);
        }
        cairo_close_path(context_);
        finish(color, width, fill);
    }

    void text(Rect bounds, const std::string& text, Color color, const FontOptions& font) override {
        check_ui_text(text);
        check_ui_text(font.family);
        if (bounds.size.width > (std::numeric_limits<int>::max)() / PANGO_SCALE) {
            throw UIError(Error::invalid_argument, "pango_layout_set_width");
        }
        // Pango 处理 Unicode 字形选择、双向文本和换行。absolute_size 的单位是
        // PANGO_SCALE 分之一逻辑像素，GTK 已处理显示缩放，不能再乘屏幕 DPI。
        std::unique_ptr<PangoLayout, decltype(&g_object_unref)> layout(pango_cairo_create_layout(context_),
                                                                      g_object_unref);
        std::unique_ptr<PangoFontDescription, decltype(&pango_font_description_free)> description(
            pango_font_description_new(), pango_font_description_free);
        if (!layout || !description) {
            throw UIError(Error::creation_failed, "PangoLayout");
        }
        pango_font_description_set_family(description.get(), font.family.c_str());
        pango_font_description_set_absolute_size(description.get(), double(font.size) * PANGO_SCALE);
        pango_font_description_set_weight(description.get(), font.bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
        pango_layout_set_font_description(layout.get(), description.get());
        pango_layout_set_width(layout.get(), bounds.size.width * PANGO_SCALE);
        pango_layout_set_wrap(layout.get(), PANGO_WRAP_WORD_CHAR);
        pango_layout_set_text(layout.get(), text.c_str(), -1);

        CairoState clip(context_);
        clip_rect(bounds);
        source(color);
        double top = bounds.position.y;
        if (font.align == TextAlign::Center) {
            pango_layout_set_alignment(layout.get(), PANGO_ALIGN_CENTER);
            pango_layout_set_single_paragraph_mode(layout.get(), true);
            pango_layout_set_ellipsize(layout.get(), PANGO_ELLIPSIZE_END);
            int height = 0;
            pango_layout_get_pixel_size(layout.get(), nullptr, &height);
            top += (bounds.size.height - height) / 2.0;
        }
        cairo_move_to(context_, bounds.position.x, top);
        pango_cairo_show_layout(context_, layout.get());
        cairo_new_path(context_);
        check();
    }

    void image(Rect bounds, const std::string& path) override {
        check_ui_text(path);
        // GTK 文件名编码可能由 G_FILENAME_ENCODING 指定。
        std::unique_ptr<char, decltype(&g_free)> native_path(
            g_filename_from_utf8(path.data(), static_cast<gssize>(path.size()), nullptr, nullptr, nullptr), g_free);
        if (!native_path) {
            throw UIError(Error::invalid_argument, "filename encoding");
        }
        // 加载失败时 Cairo 返回带错误状态的 surface，仍要调用 destroy。
        std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
            cairo_image_surface_create_from_png(native_path.get()), cairo_surface_destroy);
        if (cairo_surface_status(surface.get()) != CAIRO_STATUS_SUCCESS) {
            throw UIError(Error::native_failure, "cairo_image_surface_create_from_png");
        }
        CairoState clip(context_);
        clip_rect(bounds);
        cairo_translate(context_, bounds.position.x, bounds.position.y);
        cairo_scale(context_, double(bounds.size.width) / cairo_image_surface_get_width(surface.get()),
                    double(bounds.size.height) / cairo_image_surface_get_height(surface.get()));
        cairo_set_source_surface(context_, surface.get(), 0, 0);
        // 放大时将最外层像素延伸到采样范围。此前的 clip 限制了实际输出矩形。
        cairo_pattern_set_extend(cairo_get_source(context_), CAIRO_EXTEND_PAD);
        cairo_paint(context_);
        check();
    }

    void translate(float x, float y) override {
        cairo_translate(context_, x, y);
        check();
    }

    void scale(float x, float y) override {
        cairo_scale(context_, x, y);
        check();
    }

private:
    static void add_stop(cairo_pattern_t* pattern, double offset, Color color) {
        cairo_pattern_add_color_stop_rgba(pattern, offset, color.red / 255.0, color.green / 255.0,
                                          color.blue / 255.0, color.alpha / 255.0);
    }

    void trace_path(const Path& shape) {
        // 仅填充时隐式闭合开放的子路径。描边时保留真实端点，避免多出一条连线。
        cairo_set_fill_rule(context_, CAIRO_FILL_RULE_EVEN_ODD);
        for (const auto& command : detail::commands(shape)) {
            switch (command.verb) {
            case PathVerb::move:
                cairo_move_to(context_, command.end.x, command.end.y);
                break;
            case PathVerb::line:
                cairo_line_to(context_, command.end.x, command.end.y);
                break;
            case PathVerb::cubic:
                cairo_curve_to(context_, command.control1.x, command.control1.y,
                               command.control2.x, command.control2.y, command.end.x, command.end.y);
                break;
            case PathVerb::close:
                cairo_close_path(context_);
                break;
            }
        }
    }

    void rectangle_path(Rect bounds) {
        cairo_rectangle(context_, bounds.position.x, bounds.position.y, bounds.size.width, bounds.size.height);
    }

    void source(Color color) {
        cairo_set_source_rgba(context_, color.red / 255.0, color.green / 255.0, color.blue / 255.0,
                              color.alpha / 255.0);
    }

    void finish(Color color, float width, bool fill) {
        source(color);
        if (fill) {
            cairo_fill(context_);
        } else {
            cairo_set_line_width(context_, width);
            cairo_stroke(context_);
        }
        check();
    }

    void check() const {
        if (cairo_status(context_) != CAIRO_STATUS_SUCCESS) {
            throw UIError(Error::native_failure, "cairo_status");
        }
    }

    cairo_t* context_;
    std::unique_ptr<cairo_path_t, decltype(&cairo_path_destroy)> previous_path_;
};

} // namespace NinaUI::detail::graphics
