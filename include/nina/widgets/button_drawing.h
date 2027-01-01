#pragma once

#include "controls.h"
#include <algorithm>
#include <optional>
#include <type_traits>

namespace NinaUI {
struct ButtonFace;

/// @brief 只在本次按钮绘制中有效。跨帧使用的文字和范围请按值复制。
class ButtonCanvas {
public:
    ButtonCanvas(const ButtonCanvas&) = delete;
    ButtonCanvas& operator=(const ButtonCanvas&) = delete;

    /// @brief 借用当前画布，可调用完整的 Canvas 接口。
    Canvas& canvas() const noexcept { return canvas_; }
    /// @brief 以按钮左上角为原点的逻辑范围。
    Rect bounds() const noexcept { return state_.bounds; }
    /// @brief 本帧按钮的 UTF-8 标签。
    const std::string& text() const noexcept { return state_.text; }
    /// @brief 指针是否悬停。
    bool hovered() const noexcept { return state_.hovered; }
    /// @brief 按钮是否处于按下状态。
    bool pressed() const noexcept { return state_.pressed; }
    /// @brief 按钮是否持有键盘焦点。
    bool focused() const noexcept { return state_.focused; }
    /// @brief 按钮当前是否可用。
    bool enabled() const noexcept { return state_.enabled; }

    /// @brief 在指定区域等比居中绘制图形，退出后恢复变换和裁剪。
    void draw_graphic(Rect area, const ButtonGraphic& graphic) const;
    /// @brief 使用整个按钮范围绘制图形。
    void draw_graphic(const ButtonGraphic& graphic) const { draw_graphic(bounds(), graphic); }

    /// @brief 左侧绘制图标，余下区域居中显示当前标签。空间不足时优先显示标签。
    void draw_icon_text(const ButtonGraphic& graphic, Color color, int side = 20,
                        int gap = 6, FontOptions font = {}) const {
        if (side <= 0 || gap < 0) {
            throw UIError(Error::invalid_argument, "draw_icon_text");
        }
        const auto size = bounds().size;
        // 用宽类型计算留白，避免极端参数使排版坐标溢出。
        const auto offset = static_cast<std::int64_t>(gap) * 2 + side;
        if (size.height < side || size.width < offset + side) {
            draw_text_center(color, std::move(font));
            return;
        }
        draw_graphic({{gap, (size.height - side) / 2}, {side, side}}, graphic);
        const int left = static_cast<int>(offset);
        font.align = TextAlign::Center;
        canvas_.with_state([&](Canvas& target) {
            const Rect label{{left, 0}, {size.width - left, size.height}};
            target.clip_rect(label);
            target.font(font).draw_text(label, text(), color);
        });
    }

    /// @brief 仅在可用且有焦点时绘制内缩焦点框，空间不足时跳过。
    void draw_focus(Color color, int inset = 3) const {
        if (inset < 0) {
            throw UIError(Error::invalid_argument, "draw_focus");
        }
        const auto size = bounds().size;
        if (enabled() && focused() && inset <= (size.width - 1) / 2 && inset <= (size.height - 1) / 2) {
            canvas_.draw_rect({{inset, inset}, {size.width - 2 * inset, size.height - 2 * inset}}, color);
        }
    }

    /// @brief 在整个按钮范围内填充圆角矩形。
    void fill_round_rect(int radius, Color color) const {
        canvas_.fill_rounded_rect(bounds(), radius, color);
    }

    /// @brief 将当前标签居中绘制，退出时恢复原画布状态。
    void draw_text_center(Color color, FontOptions font = {}) const {
        canvas_.draw_text_center(bounds(), text(), color, std::move(font));
    }

    /// @brief 按当前按钮状态绘制背景、边界、图标和标签。
    void draw_face(const ButtonFace& face) const;

private:
    friend class Button;
    ButtonCanvas(Canvas& canvas, const ButtonPaint& state) : canvas_(canvas), state_(state) {}
    Canvas& canvas_;
    const ButtonPaint& state_;
};

/// @copydoc ButtonCanvas::bounds
inline Rect bounds(const ButtonCanvas& g) noexcept { return g.bounds(); }
/// @copydoc ButtonCanvas::text
inline const std::string& text(const ButtonCanvas& g) noexcept { return g.text(); }
/// @copydoc ButtonCanvas::hovered
inline bool hovered(const ButtonCanvas& g) noexcept { return g.hovered(); }
/// @copydoc ButtonCanvas::pressed
inline bool pressed(const ButtonCanvas& g) noexcept { return g.pressed(); }
/// @copydoc ButtonCanvas::focused
inline bool focused(const ButtonCanvas& g) noexcept { return g.focused(); }
/// @copydoc ButtonCanvas::enabled
inline bool enabled(const ButtonCanvas& g) noexcept { return g.enabled(); }
/// @copydoc ButtonCanvas::fill_round_rect
inline void fill_round_rect(const ButtonCanvas& g, int radius, Color color) {
    g.fill_round_rect(radius, color);
}
/// @copydoc ButtonCanvas::draw_text_center
inline void draw_text_center(const ButtonCanvas& g, Color color, FontOptions font = {}) {
    g.draw_text_center(color, std::move(font));
}

/// @brief 带设计尺寸的组合图形，使用按钮文字作为无障碍名称。
struct ButtonGraphic {
    Size size;
    Drawing drawing;
};

/// @brief 可直接传给 create_button 或 set_drawing 的按钮外观。按值保存，独立于 Modern。
/// @note 默认使用纯色。设置 gradient_end 可增加纵向渐变，显式选择 GDI 时使用纯色。
struct ButtonFace {
    Color background{44, 84, 213};                         ///< 常态底色或渐变起点。
    Color foreground = colors::white;                     ///< 标签颜色。
    int radius = 8;                                       ///< 圆角半径，零为直角。
    Color surface = colors::white;                        ///< 按钮周围的父窗口底色。
    std::optional<Color> gradient_end{};                   ///< 渐变终点。
    std::optional<Color> border{};                         ///< 可选的一像素边框。
    FontOptions font{"Sans", 14, false, TextAlign::Center}; ///< 标签字体。
    std::optional<ButtonGraphic> icon{};                   ///< 可选的左侧图形。

    /// @brief 绘制当前状态，不改变点击回调。
    void operator()(ButtonCanvas& g) const { g.draw_face(*this); }
};

namespace detail {
inline Color face_mix(Color from, Color to, int percent) noexcept {
    const auto channel = [percent](int a, int b) {
        return static_cast<std::uint8_t>((a * (100 - percent) + b * percent + 50) / 100);
    };
    return {channel(from.red, to.red), channel(from.green, to.green), channel(from.blue, to.blue),
            channel(from.alpha, to.alpha)};
}
} // namespace detail

inline void ButtonCanvas::draw_face(const ButtonFace& face) const {
    if (face.radius < 0) { throw UIError(Error::invalid_argument, "ButtonFace::radius"); }
    const auto shade = [&](Color color) {
        if (!enabled()) { return detail::face_mix(color, face.surface, 78); }
        if (pressed()) { return detail::face_mix(color, colors::black, 16); }
        if (hovered()) { return detail::face_mix(color, face.foreground, 10); }
        return color;
    };
    const auto size = bounds().size;
    canvas_.with_state([&](Canvas& target) {
        target.clip_rect(bounds());
        if (size.width < 12 || size.height < 12) {
            target.fill_rect(bounds(), shade(face.background));
            return;
        }
        target.fill_rect(bounds(), face.surface);
        const Rect area{{3, 3}, {size.width - 6, size.height - 6}};
        target.stroke_width(1);
        if (enabled() && focused()) {
            target.stroke_width(2).draw_rounded_rect({{1, 1}, {size.width - 2, size.height - 2}},
                (std::min)(face.radius, (std::min)(size.width, size.height) / 2) + 2,
                detail::face_mix(face.background, face.foreground, 30));
            target.stroke_width(1);
        }
        if (face.gradient_end && state_.backend != GraphicsBackend::GDI) {
            target.fill_gradient(area, shade(face.background), shade(*face.gradient_end), face.radius);
        } else {
            target.fill_rounded_rect(area, face.radius, shade(face.background));
        }
        if (face.border) { target.draw_rounded_rect(area, face.radius, shade(*face.border)); }
        const auto ink = enabled() ? face.foreground : detail::face_mix(face.background, face.foreground, 35);
        target.clip_rect(area);
        if (pressed() && enabled()) { target.translate(0, 1); }
        if (face.icon) {
            draw_icon_text(*face.icon, ink, 18, 10, face.font);
        } else {
            draw_text_center(ink, face.font);
        }
    });
}

/// @copydoc ButtonCanvas::draw_face
inline void draw_face(const ButtonCanvas& g, const ButtonFace& face) { g.draw_face(face); }

inline void ButtonCanvas::draw_graphic(Rect area, const ButtonGraphic& graphic) const {
    const auto size = graphic.size;
    if (size.width <= 0 || size.height <= 0 || area.size.width <= 0 || area.size.height <= 0) {
        throw UIError(Error::invalid_argument, "draw_graphic");
    }
    const float factor = (std::min)(static_cast<float>(area.size.width) / size.width,
                                    static_cast<float>(area.size.height) / size.height);
    canvas_.with_state([&](Canvas& target) {
        target.clip_rect(area);
        target.translate(area.position.x + (area.size.width - size.width * factor) / 2,
                         area.position.y + (area.size.height - size.height * factor) / 2);
        target.scale(factor, factor);
        graphic.drawing.draw(target);
    });
}

/// @brief 在按钮指定区域内绘制可复用图形。
inline void draw_graphic(const ButtonCanvas& g, Rect area, const ButtonGraphic& graphic) {
    g.draw_graphic(area, graphic);
}
/// @brief 在整个按钮内绘制可复用图形。
inline void draw_graphic(const ButtonCanvas& g, const ButtonGraphic& graphic) {
    g.draw_graphic(graphic);
}
/// @copydoc ButtonCanvas::draw_focus
inline void draw_focus(const ButtonCanvas& g, Color color, int inset = 3) {
    g.draw_focus(color, inset);
}
/// @copydoc ButtonCanvas::draw_icon_text
inline void draw_icon_text(const ButtonCanvas& g, const ButtonGraphic& graphic, Color color,
                           int side = 20, int gap = 6, FontOptions font = {}) {
    g.draw_icon_text(graphic, color, side, gap, std::move(font));
}

inline Button& Button::set_drawing(std::function<void(ButtonCanvas&)> paint, GraphicsBackend backend) {
    if (!paint) {
        return clear_drawing();
    }
    return on_paint([paint = std::move(paint)](Canvas& canvas, const ButtonPaint& state) {
        ButtonCanvas frame(canvas, state);
        paint(frame);
    }, backend);
}

inline Button& Button::set_drawing(Drawing drawing, GraphicsBackend backend) {
    return set_drawing(ButtonGraphic{record()->bounds.size, std::move(drawing)}, backend);
}

inline Button& Button::set_drawing(ButtonGraphic graphic, GraphicsBackend backend) {
    if (graphic.size.width <= 0 || graphic.size.height <= 0) {
        throw UIError(Error::invalid_argument, "ButtonGraphic::size");
    }
    return set_drawing([graphic = std::move(graphic)](ButtonCanvas& g) {
        g.draw_graphic(graphic);
    }, backend);
}

/// @brief 替换按钮绘图，支持单参数回调、Drawing 和 ButtonGraphic。
template <typename Paint>
inline void set_drawing(Button& button, Paint&& paint, GraphicsBackend backend = GraphicsBackend::Auto) {
    button.set_drawing(std::forward<Paint>(paint), backend);
}

/// @copydoc Button::clear_drawing
inline void clear_drawing(Button& button) {
    button.clear_drawing();
}

/// @brief 按配置创建自绘按钮，图形按设计尺寸等比居中，透明区域仍参与矩形命中。
template <typename Paint>
inline auto create_button(Window& parent, const WidgetOptions& options, Paint&& paint)
    -> decltype(std::declval<Button&>().set_drawing(std::forward<Paint>(paint)), Button(parent, options)) {
    Button button(parent, options);
    button.set_drawing(std::forward<Paint>(paint));
    return button;
}

/// @brief 以 UTF-8 标签创建绘图按钮。花括号配置由 WidgetOptions 重载接收。
template <typename Text, typename Paint,
          std::enable_if_t<std::is_convertible_v<Text, std::string>, int> = 0>
inline auto create_button(Window& parent, Text&& label, Paint&& paint)
    -> decltype(create_button(parent, WidgetOptions{}, std::forward<Paint>(paint))) {
    WidgetOptions options;
    options.text = std::forward<Text>(label);
    if constexpr (std::is_same_v<std::decay_t<Paint>, ButtonGraphic>) {
        options.size = paint.size;
    }
    return create_button(parent, options, std::forward<Paint>(paint));
}
} // namespace NinaUI
