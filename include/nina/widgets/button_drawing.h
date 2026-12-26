#pragma once

#include "controls.h"
#include <algorithm>
#include <type_traits>

namespace NinaUI {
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

    /// @brief 在整个按钮范围内填充圆角矩形。
    void fill_round_rect(int radius, Color color) const {
        canvas_.fill_rounded_rect(bounds(), radius, color);
    }

    /// @brief 将当前标签居中绘制，退出时恢复原画布状态。
    void draw_text_center(Color color, FontOptions font = {}) const {
        font.align = TextAlign::Center;
        canvas_.with_state([&](Canvas& target) {
            target.font(font).draw_text(bounds(), text(), color);
        });
    }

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
    return set_drawing([drawing = std::move(graphic.drawing), size = graphic.size](ButtonCanvas& g) {
        const auto area = g.bounds();
        const float factor = (std::min)(static_cast<float>(area.size.width) / size.width,
                                        static_cast<float>(area.size.height) / size.height);
        auto& target = g.canvas();
        target.clip_rect(area);
        target.translate((area.size.width - size.width * factor) / 2,
                         (area.size.height - size.height * factor) / 2);
        target.scale(factor, factor);
        drawing.draw(target);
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
