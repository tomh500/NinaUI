#pragma once

#include "path.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <utility>

namespace NinaUI {
class Canvas;
namespace detail {
struct Node;

// 使用直径能精确表达奇数短边的一半。先比较再乘二，允许用 INT_MAX 直接画胶囊形。
inline constexpr int corner_diameter(Size size, int radius) {
    if (radius < 0) {
        throw UIError(Error::invalid_argument, "corner radius");
    }
    const int limit = (std::min)(size.width, size.height);
    return radius > limit / 2 ? limit : 2 * radius;
}

// 画笔只借用当前帧的系统上下文。各 API 共享几何语义，原生资源由具体画笔管理。
struct Painter {
    virtual ~Painter() = default;
    virtual void save() = 0;
    virtual void restore() = 0;
    virtual void clip_rect(Rect) = 0;
    virtual void path(const Path&, Color, float width, bool fill) = 0;
    virtual void gradient_path(const Path&, const LinearGradient&) = 0;
    virtual void line(Point, Point, Color, float width) = 0;
    virtual void rect(Rect, Color, float width, bool fill) = 0;
    virtual void rounded_rect(Rect, int diameter, Color, float width, bool fill) = 0;
    virtual void ellipse(Rect, Color, float width, bool fill) = 0;
    virtual void polygon(const std::vector<Point>&, Color, float width, bool fill) = 0;
    virtual void text(Rect, const std::string&, Color, const FontOptions&) = 0;
    virtual void image(Rect, const std::string& path) = 0;
    virtual void translate(float x, float y) = 0;
    virtual void scale(float x, float y) = 0;
};

inline void paint(Node&, Painter&);
inline void paint_button(Node&, Painter&, ButtonPaint);
void paint_control(Node&, Painter&, const ControlPaint&);
} // namespace detail

/// @brief on_paint 的临时绘图上下文。仅可在此次 UI 线程回调内使用，禁止保存引用。
class Canvas {
public:
    /// @brief 当前帧不能复制到其他回调。
    Canvas(const Canvas&) = delete;
    /// @brief 画布不能重新绑定。
    Canvas& operator=(const Canvas&) = delete;

    /// @brief 保存变换、裁剪、线宽与字体。可嵌套，已有像素和重绘请求不受影响。
    void save() {
        // 先复制可能分配内存的字体，避免失败时留下多余的原生状态。
        states_.push_back({width_, font_});
        try {
            painter_.save();
        } catch (...) {
            states_.pop_back();
            throw;
        }
    }

    /// @brief 恢复最近一次保存的状态。没有匹配的 save 时报告 invalid_argument。
    void restore() {
        if (states_.empty()) {
            throw UIError(Error::invalid_argument, "Canvas::restore");
        }
        painter_.restore();
        width_ = states_.back().width;
        font_ = std::move(states_.back().font);
        states_.pop_back();
    }

    /// @brief 将当前裁剪区与矩形相交。裁剪位置由调用此函数时的变换确定。
    void clip_rect(Rect rect) {
        painter_.clip_rect(checked(rect));
    }

    /// @brief 使用当前线宽描边，保留开放子路径的端点。
    void draw_path(const Path& path, Color color) {
        if (!path.empty()) {
            painter_.path(path, color, width_, false);
        }
    }

    /// @brief 按奇偶规则填充路径。开放的轮廓在填充时自动闭合，原路径不变。
    void fill_path(const Path& path, Color color) {
        if (!path.empty()) {
            painter_.path(path, color, width_, true);
        }
    }

    /// @brief 用线性渐变填充路径。普通 GDI 不支持渐变，起终点重合时参数无效。
    void fill_path(const Path& path, const LinearGradient& gradient) {
        if (gradient.from.x == gradient.to.x && gradient.from.y == gradient.to.y) {
            throw UIError(Error::invalid_argument, "LinearGradient");
        }
        if (!path.empty()) {
            painter_.gradient_path(path, gradient);
        }
    }

    /// @brief 请求下一帧。仅在需要继续动画时调用，同一帧内的请求会合并。
    /// @note 同一回调内最后一次选择的时钟生效，系统可合并重绘。
    void request_frame(FrameClock clock = FrameClock::Timer) noexcept {
        next_frame_ = true;
        clock_ = clock;
    }

    /// @brief 取消本次绘制中的下一帧请求。
    void cancel_frame() noexcept {
        next_frame_ = false;
    }

    /// @brief 本次绘制开始时的单调时间戳，不表示合成器呈现时间。
    std::chrono::steady_clock::time_point frame_time() const noexcept {
        return time_;
    }

    /// @brief 设置后续轮廓线宽，以逻辑像素为单位。
    Canvas& stroke_width(float width) {
        positive(width);
        width_ = width;
        return *this;
    }

    /// @brief 设置后续文字的字体。
    Canvas& font(const FontOptions& options) {
        positive(options.size);
        font_ = options;
        return *this;
    }

    /// @brief 连接两个逻辑坐标。
    void draw_line(Point from, Point to, Color color) {
        painter_.line(from, to, color, width_);
    }

    /// @brief 绘制矩形边界。
    void draw_rect(Rect rect, Color color) {
        painter_.rect(checked(rect), color, width_, false);
    }

    /// @brief 填充矩形。
    void fill_rect(Rect rect, Color color) {
        painter_.rect(checked(rect), color, width_, true);
    }

    /// @brief 用两点间的线性渐变填充矩形，区间外镜像重复。
    void fill_rect(Rect rect, const LinearGradient& gradient) {
        checked(rect);
        const int right = rect.position.x + rect.size.width;
        const int bottom = rect.position.y + rect.size.height;
        Path path;
        path.move_to(rect.position).line_to({right, rect.position.y});
        path.line_to({right, bottom}).line_to({rect.position.x, bottom}).close();
        fill_path(path, gradient);
    }

    /// @brief 按当前线宽绘制圆角矩形边界。
    /// @param radius 非负逻辑像素半径。零表示直角，最大为短边的一半，超出时自动缩小。
    /// @throws UIError 半径为负或矩形无效时报告 Error::invalid_argument。
    void draw_rounded_rect(Rect rect, int radius, Color color) {
        rounded_rect(checked(rect), radius, color, false);
    }

    /// @brief 填充圆角矩形。
    /// @param radius 非负逻辑像素半径。零表示直角，最大为短边的一半，超出时自动缩小。
    /// @throws UIError 半径为负或矩形无效时报告 Error::invalid_argument。
    void fill_rounded_rect(Rect rect, int radius, Color color) {
        rounded_rect(checked(rect), radius, color, true);
    }

    /// @brief 在给定矩形内绘制椭圆轮廓。
    void draw_ellipse(Rect rect, Color color) {
        painter_.ellipse(checked(rect), color, width_, false);
    }

    /// @brief 填充矩形的内切椭圆。
    void fill_ellipse(Rect rect, Color color) {
        painter_.ellipse(checked(rect), color, width_, true);
    }

    /// @brief 按圆心和半径描边。
    void draw_circle(Point center, int radius, Color color) {
        draw_ellipse(circle(center, radius), color);
    }

    /// @brief 按圆心和半径填充。
    void fill_circle(Point center, int radius, Color color) {
        fill_ellipse(circle(center, radius), color);
    }

    /// @brief 绘制至少三个点组成的闭合多边形。
    void draw_polygon(const std::vector<Point>& points, Color color) {
        check_polygon(points);
        painter_.polygon(points, color, width_, false);
    }

    /// @brief 填充多边形，无需重复首点。
    void fill_polygon(const std::vector<Point>& points, Color color) {
        check_polygon(points);
        painter_.polygon(points, color, width_, true);
    }

    /// @brief 在矩形内绘制 UTF-8 字符串。
    void draw_text(Rect rect, const std::string& text, Color color = colors::black) {
        painter_.text(checked(rect), text, color, font_);
    }

    /// @brief 从 UTF-8 本地路径解码图片并缩放到目标矩形。
    void draw_image(Rect rect, const std::string& path) {
        painter_.image(checked(rect), path);
    }

    /// @brief 平移后续绘制的原点。
    void translate(float x, float y) {
        if (!std::isfinite(x) || !std::isfinite(y)) {
            throw UIError(Error::invalid_argument, "translate");
        }
        painter_.translate(x, y);
    }

    /// @brief 按正比例因子缩放后续图形。
    void scale(float x, float y) {
        positive(x);
        positive(y);
        painter_.scale(x, y);
    }

private:
    friend void detail::paint(detail::Node&, detail::Painter&);
    friend void detail::paint_button(detail::Node&, detail::Painter&, ButtonPaint);
    friend void detail::paint_control(detail::Node&, detail::Painter&, const ControlPaint&);
    explicit Canvas(detail::Painter& painter) : painter_(painter) {}

    // 正常返回时由 finish 报告原生恢复错误。用户回调抛异常时保留最初的异常。
    ~Canvas() {
        try {
            finish();
        } catch (...) {
        }
    }

    void finish() {
        while (!states_.empty()) {
            restore();
        }
    }

    void rounded_rect(Rect rect, int radius, Color color, bool fill) {
        const int diameter = detail::corner_diameter(rect.size, radius);
        if (diameter == 0) {
            painter_.rect(rect, color, width_, fill);
            return;
        }
        painter_.rounded_rect(rect, diameter, color, width_, fill);
    }

    static void positive(float value) {
        if (!(value > 0 && std::isfinite(value))) {
            throw UIError(Error::invalid_argument, "Canvas");
        }
    }

    static void check_polygon(const std::vector<Point>& points) {
        if (points.size() < 3) {
            throw UIError(Error::invalid_argument, "polygon");
        }
    }

    static Rect checked(Rect rect) {
        if (rect.size.width <= 0 || rect.size.height <= 0 ||
            rect.position.x > INT32_MAX - rect.size.width ||
            rect.position.y > INT32_MAX - rect.size.height) {
            throw UIError(Error::invalid_argument, "Rect");
        }
        return rect;
    }

    static Rect circle(Point center, int radius) {
        if (radius <= 0 || radius > INT32_MAX / 2 ||
            center.x < INT32_MIN + radius || center.y < INT32_MIN + radius) {
            throw UIError(Error::invalid_argument, "radius");
        }
        return {{center.x - radius, center.y - radius}, {2 * radius, 2 * radius}};
    }

    struct Style {
        float width;
        FontOptions font;
    };
    std::vector<Style> states_;
    detail::Painter& painter_;
    bool next_frame_ = false;
    FrameClock clock_ = FrameClock::Timer;
    const std::chrono::steady_clock::time_point time_ = std::chrono::steady_clock::now();
    float width_ = 1;
    FontOptions font_;
};

// 自由函数只借用本次 on_paint 的画布。线宽、字体、变换及参数检查都由 Canvas 统一管理。

/// @brief 保存当前变换、裁剪区、线宽和字体。
inline void save(Canvas& canvas) {
    canvas.save();
}

/// @brief 恢复最近保存的画布状态，已绘制的内容保持不变。
inline void restore(Canvas& canvas) {
    canvas.restore();
}

/// @brief 将后续绘制限制在现有裁剪区与给定矩形的交集内。
inline void clip_rect(Canvas& canvas, Rect rect) {
    canvas.clip_rect(rect);
}

/// @brief 使用当前线宽描绘路径。
inline void draw_path(Canvas& canvas, const Path& path, Color color) {
    canvas.draw_path(path, color);
}

/// @brief 按奇偶规则填充路径。
inline void fill_path(Canvas& canvas, const Path& path, Color color) {
    canvas.fill_path(path, color);
}

/// @brief 用线性渐变按奇偶规则填充路径。
inline void fill_path(Canvas& canvas, const Path& path, const LinearGradient& gradient) {
    canvas.fill_path(path, gradient);
}

/// @brief 请求下一帧重绘。同一帧内的多次请求会合并。
inline void request_frame(Canvas& canvas, FrameClock clock = FrameClock::Timer) noexcept {
    canvas.request_frame(clock);
}

/// @brief 读取本次绘制的单调时间戳。
inline std::chrono::steady_clock::time_point frame_time(const Canvas& canvas) noexcept {
    return canvas.frame_time();
}

/// @brief 撤回当前画布中的重绘请求。
inline void cancel_frame(Canvas& canvas) noexcept {
    canvas.cancel_frame();
}

/// @brief 设置后续轮廓的线宽，单位为逻辑像素，必须为有限正数。
inline void set_stroke_width(Canvas& canvas, float width) {
    canvas.stroke_width(width);
}

/// @brief 设置后续文字的字体、字号和对齐方式。
inline void set_font(Canvas& canvas, const FontOptions& options) {
    canvas.font(options);
}

/// @brief 使用当前线宽连接两个逻辑坐标。
inline void draw_line(Canvas& canvas, Point from, Point to, Color color) {
    canvas.draw_line(from, to, color);
}

/// @brief 按当前线宽绘制矩形边界。
inline void draw_rect(Canvas& canvas, Rect rect, Color color) {
    canvas.draw_rect(rect, color);
}

/// @brief 填充矩形。
inline void fill_rect(Canvas& canvas, Rect rect, Color color) {
    canvas.fill_rect(rect, color);
}

/// @brief 用线性渐变填充矩形。
inline void fill_rect(Canvas& canvas, Rect rect, const LinearGradient& gradient) {
    canvas.fill_rect(rect, gradient);
}

/// @brief 绘制圆角矩形边界。半径须非负，超出短边一半时自动缩小。
inline void draw_rounded_rect(Canvas& canvas, Rect rect, int radius, Color color) {
    canvas.draw_rounded_rect(rect, radius, color);
}

/// @brief 填充圆角矩形。半径为零时填充直角矩形。
inline void fill_rounded_rect(Canvas& canvas, Rect rect, int radius, Color color) {
    canvas.fill_rounded_rect(rect, radius, color);
}

/// @brief 绘制矩形的内切椭圆轮廓。
inline void draw_ellipse(Canvas& canvas, Rect rect, Color color) {
    canvas.draw_ellipse(rect, color);
}

/// @brief 填充矩形的内切椭圆。
inline void fill_ellipse(Canvas& canvas, Rect rect, Color color) {
    canvas.fill_ellipse(rect, color);
}

/// @brief 根据圆心和正半径绘制圆周。
inline void draw_circle(Canvas& canvas, Point center, int radius, Color color) {
    canvas.draw_circle(center, radius, color);
}

/// @brief 根据圆心和正半径填充圆形。
inline void fill_circle(Canvas& canvas, Point center, int radius, Color color) {
    canvas.fill_circle(center, radius, color);
}

/// @brief 用至少三个顶点绘制闭合多边形，无需重复首点。
inline void draw_polygon(Canvas& canvas, const std::vector<Point>& points, Color color) {
    canvas.draw_polygon(points, color);
}

/// @brief 填充至少三个顶点组成的多边形。
inline void fill_polygon(Canvas& canvas, const std::vector<Point>& points, Color color) {
    canvas.fill_polygon(points, color);
}

/// @brief 按当前字体在矩形内绘制 UTF-8 文字，默认使用黑色。
inline void draw_text(Canvas& canvas, Rect rect, const std::string& text, Color color = colors::black) {
    canvas.draw_text(rect, text, color);
}

/// @brief 从 UTF-8 本地路径解码图片并缩放到目标矩形。
inline void draw_image(Canvas& canvas, Rect rect, const std::string& path) {
    canvas.draw_image(rect, path);
}

/// @brief 平移后续绘制的原点，两个偏移量均须为有限数。
inline void translate(Canvas& canvas, float x, float y) {
    canvas.translate(x, y);
}

/// @brief 分别按水平和垂直方向的有限正比例因子缩放后续图形。
inline void scale(Canvas& canvas, float x, float y) {
    canvas.scale(x, y);
}
} // namespace NinaUI
