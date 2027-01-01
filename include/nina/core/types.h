#pragma once

#include "../compat/config.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace NinaUI {

/// @brief 逻辑像素坐标，控件原点为父窗口客户区左上角。
struct Point {
    int x = 0;
    int y = 0;
};

/// @brief 逻辑像素尺寸，创建控件和窗口时两个分量必须为正。
struct Size {
    int width = 0;
    int height = 0;
};

/// @brief 由左上角与宽高确定的矩形。
struct Rect {
    Point position;
    Size size;
};

/// @brief 非预乘 RGBA 颜色，alpha 为 255 表示不透明。
struct Color {
    std::uint8_t red;
    std::uint8_t green;
    std::uint8_t blue;
    std::uint8_t alpha = 255;
};

/// @brief 常用颜色。
namespace colors {
inline constexpr Color red{255, 0, 0};           ///< 红色。
inline constexpr Color green{0, 128, 0};         ///< 绿色。
inline constexpr Color blue{0, 0, 255};          ///< 蓝色。
inline constexpr Color white{255, 255, 255};     ///< 白色。
inline constexpr Color black{0, 0, 0};           ///< 黑色。
inline constexpr Color transparent{0, 0, 0, 0};  ///< 全透明。
} // namespace colors

/// @brief 可选绘制引擎。Auto 只在创建或切换时解析。
enum class GraphicsBackend { Auto, GDI, GDIPlus, Direct2D, Cairo };

/// @brief 帧调度方式。Timer 使用 16 毫秒计时器，Display 按显示器节奏请求重绘。
enum class FrameClock { Timer, Display };

/// @brief 原生按钮在本次绘制时的状态。bounds 使用按钮局部逻辑坐标，原点恒为 (0, 0)。
struct ButtonPaint {
    Rect bounds;
    std::string text;
    bool hovered = false;
    bool pressed = false;
    bool focused = false;
    bool enabled = true;
    GraphicsBackend backend = GraphicsBackend::Auto;
};

/// @brief 用户可选的标识，零表示自动分配。窗口和控件共享一个作用域。
struct Id {
    std::uint64_t value = 0;
};

/// @brief 文本在绘制矩形中的布局。Center 用于水平和垂直居中的单行文字。
enum class TextAlign { Start, Center };

/// @brief 文字样式，字号以逻辑像素计。
struct FontOptions {
    std::string family = "Sans";
    float size = 16;
    bool bold = false;
    TextAlign align = TextAlign::Start;
};

/// @brief 系统消息字体和逻辑像素度量。ascent 为行顶到基线的距离。
struct FontMetrics {
    FontOptions font;
    int height;
    int ascent;
    int descent;
};

/// @brief Win32 原生输入控件的底色与文字色，均须不透明。字体留空时跟随系统消息字体。
struct ControlTheme {
    Color background = colors::white;
    Color foreground = colors::black;
    Color disabled{128, 128, 128};
    std::optional<FontOptions> font{};
};

/// @brief 原生控件绘制结束时的状态。bounds 为本控件的逻辑客户区。
struct ControlPaint {
    Rect bounds;
    bool hovered;
    bool focused;
    bool enabled;
};

/// @brief 窗口客户区、标题与绘制选项，默认隐藏。
struct WindowOptions {
    std::string title = "NinaUI";
    Size size{800, 600};
    bool resizable = true;
    GraphicsBackend backend = GraphicsBackend::Auto;
    Id id{};
    /// @brief 允许布局超出客户区时纵向滚动。菜单和窗口绘图保持固定。
    bool scrollable = false;
    /// @brief 可选的原生控件主题。当前仅 Win32 支持。
    std::optional<ControlTheme> control_theme{};
};

/// @brief 通用控件初值。items 用于列表，group 用于单选框，范围用于滑块和进度条。
struct WidgetOptions {
    std::string text;
    Point position{};
    Size size{160, 32};
    bool enabled = true;
    bool visible = true;
    Id id{};
    bool multiline = false;
    std::vector<std::string> items{};
    int minimum = 0;
    int maximum = 100;
    std::string group{};
    /// @brief Win32 下拉框弹层最多显示的行数。正值同时按 size.height 调整折叠高度，零沿用系统外观。
    int drop_down_rows = 0;
};

/// @brief 按钮使用与其他控件相同的聚合配置。
using ButtonOptions = WidgetOptions;

/// @brief 当前平台是否编入该引擎。设备是否可用以创建结果为准。
inline constexpr bool supports(GraphicsBackend backend) noexcept {
#if defined(NINA_API_ONLY) || defined(__ANDROID__)
    (void)backend;
    return false;
#elif defined(_WIN32)
    return backend == GraphicsBackend::Auto || backend == GraphicsBackend::GDI ||
           backend == GraphicsBackend::GDIPlus || backend == GraphicsBackend::Direct2D;
#elif defined(__linux__)
    return backend == GraphicsBackend::Auto || backend == GraphicsBackend::Cairo;
#else
    return false;
#endif
}

/// @brief 选择支持抗锯齿和渐变的窗口绘图后端。Windows 选 GDI+，GTK 选 Cairo。
/// @note 无原生后端时返回 Auto。普通窗口的默认后端保持不变。
inline constexpr GraphicsBackend drawing_backend() noexcept {
    if (supports(GraphicsBackend::GDIPlus)) { return GraphicsBackend::GDIPlus; }
    if (supports(GraphicsBackend::Cairo)) { return GraphicsBackend::Cairo; }
    return GraphicsBackend::Auto;
}

} // namespace NinaUI
