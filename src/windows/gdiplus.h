#pragma once

#include <gdiplus.h>

namespace NinaUI::detail::graphics {

// UI 线程和正在绘制的窗口共享令牌。即使回调关闭应用，也要等本帧 Graphics 析构后再停止。
class GdiPlusSession {
public:
    GdiPlusSession() {
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&token_, &input, nullptr) != Gdiplus::Ok) {
            throw UIError(Error::backend_unavailable, "GdiplusStartup");
        }
    }

    ~GdiPlusSession() {
        Gdiplus::GdiplusShutdown(token_);
    }

    GdiPlusSession(const GdiPlusSession&) = delete;
    GdiPlusSession& operator=(const GdiPlusSession&) = delete;

private:
    ULONG_PTR token_{};
};

inline void check_plus(Gdiplus::Status status, const char* operation) {
    if (status != Gdiplus::Ok) {
        throw UIError(Error::native_failure, operation);
    }
}

inline Gdiplus::Color plus_color(Color color) {
    return {color.alpha, color.red, color.green, color.blue};
}

inline Gdiplus::Rect plus_bounds(Rect rect) {
    return {rect.position.x, rect.position.y, rect.size.width, rect.size.height};
}

inline void build_plus_path(Gdiplus::GraphicsPath& path, const Path& shape) {
    check_plus(path.GetLastStatus(), "GDI+ GraphicsPath");
    Point current{};
    for (const auto& command : commands(shape)) {
        const auto end = command.end;
        switch (command.verb) {
        case PathVerb::move:
            // GraphicsPath 默认连接相邻的线段。新起点必须显式断开上一条子路径。
            check_plus(path.StartFigure(), "GDI+ StartFigure");
            break;
        case PathVerb::line:
            check_plus(path.AddLine(current.x, current.y, end.x, end.y), "GDI+ AddLine");
            break;
        case PathVerb::cubic:
            check_plus(path.AddBezier(current.x, current.y, command.control1.x, command.control1.y,
                                      command.control2.x, command.control2.y, end.x, end.y),
                       "GDI+ AddBezier");
            break;
        case PathVerb::close:
            check_plus(path.CloseFigure(), "GDI+ CloseFigure");
            break;
        }
        current = end;
    }
}

class GdiPlusPainter final : public Painter {
public:
    GdiPlusPainter(HDC dc, unsigned dpi, Point offset = {}) : graphics_(dc) {
        check_plus(graphics_.GetLastStatus(), "GDI+ Graphics");
        check_plus(graphics_.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias), "SetSmoothingMode");
        // 逻辑矩形的整数边界应在两个像素中心之间。窗口和按钮共用此设置，
        // 避免整幅不透明填充在左边和上边混入背景色。
        check_plus(graphics_.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf), "SetPixelOffsetMode");
        // 固定像素单位后只通过矩阵应用一次 DPI，防止默认页面单位造成双重缩放。
        check_plus(graphics_.SetPageUnit(Gdiplus::UnitPixel), "SetPageUnit");
        // 局部缓冲的原点偏移已经是物理像素，必须先平移再前乘 DPI 缩放。
        if (offset.x || offset.y) { translate(-static_cast<float>(offset.x), -static_cast<float>(offset.y)); }
        scale(dpi / 96.0f, dpi / 96.0f);
    }

    void line(Point from, Point to, Color color, float width) override {
        Gdiplus::Pen pen(plus_color(color), width);
        check_plus(graphics_.DrawLine(&pen, from.x, from.y, to.x, to.y), "GDI+ DrawLine");
    }

    void rect(Rect bounds, Color color, float width, bool fill) override {
        if (fill) {
            Gdiplus::SolidBrush brush(plus_color(color));
            check_plus(graphics_.FillRectangle(&brush, plus_bounds(bounds)), "GDI+ FillRectangle");
        } else {
            Gdiplus::Pen pen(plus_color(color), width);
            check_plus(graphics_.DrawRectangle(&pen, plus_bounds(bounds)), "GDI+ DrawRectangle");
        }
    }

    void rounded_rect(Rect bounds, int diameter, Color color, float width, bool fill) override {
        if (fill && !graphics_.IsVisible(plus_bounds(bounds))) { return; }
        // GDI+ 自动用直线连接相邻的圆弧。一次填充闭合路径，避免半透明图形拼接处叠色。
        Gdiplus::GraphicsPath path;
        check_plus(path.GetLastStatus(), "GDI+ GraphicsPath");
        const int left = bounds.position.x;
        const int top = bounds.position.y;
        const int right = left + bounds.size.width - diameter;
        const int bottom = top + bounds.size.height - diameter;
        check_plus(path.AddArc(left, top, diameter, diameter, 180.0f, 90.0f), "GDI+ AddArc");
        check_plus(path.AddArc(right, top, diameter, diameter, 270.0f, 90.0f), "GDI+ AddArc");
        check_plus(path.AddArc(right, bottom, diameter, diameter, 0.0f, 90.0f), "GDI+ AddArc");
        check_plus(path.AddArc(left, bottom, diameter, diameter, 90.0f, 90.0f), "GDI+ AddArc");
        check_plus(path.CloseFigure(), "GDI+ CloseFigure");
        if (fill) {
            Gdiplus::SolidBrush brush(plus_color(color));
            check_plus(graphics_.FillPath(&brush, &path), "GDI+ FillPath");
        } else {
            Gdiplus::Pen pen(plus_color(color), width);
            check_plus(graphics_.DrawPath(&pen, &path), "GDI+ DrawPath");
        }
    }

    void ellipse(Rect bounds, Color color, float width, bool fill) override {
        if (fill) {
            Gdiplus::SolidBrush brush(plus_color(color));
            check_plus(graphics_.FillEllipse(&brush, plus_bounds(bounds)), "GDI+ FillEllipse");
        } else {
            Gdiplus::Pen pen(plus_color(color), width);
            check_plus(graphics_.DrawEllipse(&pen, plus_bounds(bounds)), "GDI+ DrawEllipse");
        }
    }

    void polygon(const std::vector<Point>& points, Color color, float width, bool fill) override {
        std::vector<Gdiplus::Point> vertices;
        vertices.reserve(points.size());
        for (auto point : points) {
            vertices.emplace_back(point.x, point.y);
        }
        auto count = static_cast<int>(vertices.size());
        if (fill) {
            Gdiplus::SolidBrush brush(plus_color(color));
            check_plus(graphics_.FillPolygon(&brush, vertices.data(), count), "GDI+ FillPolygon");
        } else {
            Gdiplus::Pen pen(plus_color(color), width);
            check_plus(graphics_.DrawPolygon(&pen, vertices.data(), count), "GDI+ DrawPolygon");
        }
    }

    void save() override {
        // 先为令牌分配空间，避免原生 Save 成功后分配失败。GetLastStatus 会清除
        // 先前调用留下的错误，必须在 Save 前重置才能准确判断本次保存是否成功。
        states_.emplace_back();
        graphics_.GetLastStatus();
        const auto state = graphics_.Save();
        const auto status = graphics_.GetLastStatus();
        if (status != Gdiplus::Ok) {
            states_.pop_back();
            check_plus(status, "GDI+ Save");
        }
        states_.back() = state;
    }

    void restore() override {
        check_plus(graphics_.Restore(states_.back()), "GDI+ Restore");
        states_.pop_back();
    }

    void clip_rect(Rect bounds) override {
        check_plus(graphics_.SetClip(plus_bounds(bounds), Gdiplus::CombineModeIntersect), "GDI+ SetClip");
    }

    void path(const Path& shape, Color color, float width, bool fill) override {
        Gdiplus::GraphicsPath path(Gdiplus::FillModeAlternate);
        build_plus_path(path, shape);
        if (fill) {
            Gdiplus::SolidBrush brush(plus_color(color));
            check_plus(brush.GetLastStatus(), "GDI+ SolidBrush");
            check_plus(graphics_.FillPath(&brush, &path), "GDI+ FillPath");
        } else {
            Gdiplus::Pen pen(plus_color(color), width);
            check_plus(pen.GetLastStatus(), "GDI+ Pen");
            check_plus(graphics_.DrawPath(&pen, &path), "GDI+ DrawPath");
        }
    }

    void gradient_path(const Path& shape, const LinearGradient& gradient) override {
        Gdiplus::GraphicsPath path(Gdiplus::FillModeAlternate);
        build_plus_path(path, shape);
        const Gdiplus::Point from(gradient.from.x, gradient.from.y);
        const Gdiplus::Point to(gradient.to.x, gradient.to.y);
        Gdiplus::LinearGradientBrush brush(from, to, plus_color(gradient.start), plus_color(gradient.end));
        check_plus(brush.GetLastStatus(), "GDI+ LinearGradientBrush");
        check_plus(brush.SetWrapMode(Gdiplus::WrapModeTileFlipXY), "GDI+ SetWrapMode");
        check_plus(graphics_.FillPath(&brush, &path), "GDI+ FillPath");
    }

    void text(Rect bounds, const std::string& value, Color color, const FontOptions& font) override {
        if (value.empty()) {
            return;
        }
        auto family = font_family(font);
        auto content = platform::wide(value);
        // 先校验 UTF-8。局部重绘时，区域外的标签无需创建字体和执行文本布局。
        if (!graphics_.IsVisible(plus_bounds(bounds))) { return; }
        int style = font.bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
        Gdiplus::Font face(family.c_str(), font.size, style, Gdiplus::UnitPixel);
        check_plus(face.GetLastStatus(), "GDI+ Font");
        Gdiplus::RectF area(static_cast<float>(bounds.position.x), static_cast<float>(bounds.position.y),
                            static_cast<float>(bounds.size.width), static_cast<float>(bounds.size.height));
        Gdiplus::SolidBrush brush(plus_color(color));
        Gdiplus::StringFormat format;
        if (font.align == TextAlign::Center) {
            check_plus(format.SetAlignment(Gdiplus::StringAlignmentCenter), "SetAlignment");
            check_plus(format.SetLineAlignment(Gdiplus::StringAlignmentCenter), "SetLineAlignment");
            check_plus(format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap), "SetFormatFlags");
            check_plus(format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter), "SetTrimming");
        }
        check_plus(graphics_.DrawString(content.c_str(), -1, &face, area, &format, &brush),
                   "GDI+ DrawString");
    }

    void image(Rect bounds, const std::string& path) override {
        auto file = platform::wide(path);
        // Image 可能持有文件句柄，限制其存活范围在这次绘制之内。
        Gdiplus::Image source(file.c_str());
        check_plus(source.GetLastStatus(), "GDI+ Image");
        // 缩放时边缘的滤波核会采样到图像之外。镜像延伸最外层像素，
        // 防止不透明的边缘混入一圈透明黑色。
        Gdiplus::ImageAttributes attributes;
        check_plus(attributes.GetLastStatus(), "GDI+ ImageAttributes");
        check_plus(attributes.SetWrapMode(Gdiplus::WrapModeTileFlipXY), "GDI+ image wrap");
        const auto width = source.GetWidth();
        const auto height = source.GetHeight();
        check_plus(source.GetLastStatus(), "GDI+ image dimensions");
        if (!width || !height || width > INT32_MAX || height > INT32_MAX) {
            throw UIError(Error::invalid_argument, "GDI+ image dimensions");
        }
        check_plus(graphics_.DrawImage(&source, plus_bounds(bounds), 0, 0, static_cast<int>(width),
                                       static_cast<int>(height), Gdiplus::UnitPixel, &attributes), "GDI+ DrawImage");
    }

    void translate(float x, float y) override {
        check_plus(graphics_.TranslateTransform(x, y, Gdiplus::MatrixOrderPrepend), "TranslateTransform");
    }

    void scale(float x, float y) override {
        check_plus(graphics_.ScaleTransform(x, y, Gdiplus::MatrixOrderPrepend), "ScaleTransform");
    }

private:
    Gdiplus::Graphics graphics_;
    std::vector<Gdiplus::GraphicsState> states_;
};

} // namespace NinaUI::detail::graphics
