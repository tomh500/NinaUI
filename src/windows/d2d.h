#pragma once

#include <d2d1.h>
#include <dwrite.h>

#include "wic.h"

namespace NinaUI::detail::graphics {

inline D2D1_POINT_2F d2d_point(Point point) {
    return D2D1::Point2F(static_cast<float>(point.x), static_cast<float>(point.y));
}

inline D2D1_RECT_F d2d_bounds(Rect rect) {
    auto origin = d2d_point(rect.position);
    return D2D1::RectF(origin.x, origin.y, origin.x + rect.size.width, origin.y + rect.size.height);
}

inline D2D1_COLOR_F d2d_color(Color color) {
    return D2D1::ColorF(color.red / 255.0f, color.green / 255.0f, color.blue / 255.0f, color.alpha / 255.0f);
}

// 工厂不依赖具体设备。窗口渲染目标依赖设备，显卡重置时只需丢弃目标和它创建的资源。
// 所有调用都来自 UI 线程，因此单线程工厂足够。ComPtr 负责逐个 Release，无需手工计数。
class Direct2DSession {
public:
    explicit Direct2DSession(HWND window) : window_(window) {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()))) {
            throw UIError(Error::backend_unavailable, "D2D1CreateFactory");
        }
        auto write = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                         reinterpret_cast<IUnknown**>(writer.GetAddressOf()));
        if (FAILED(write)) {
            throw UIError(Error::backend_unavailable, "DWriteCreateFactory");
        }
        // 在切换后端时立刻验证目标可用，避免第一次 WM_PAINT 才暴露创建错误。
        prepare();
    }

    bool prepare() {
        RECT client{};
        if (!GetClientRect(window_, &client)) {
            throw UIError(Error::native_failure, "GetClientRect");
        }
        if (client.right <= 0 || client.bottom <= 0) {
            return false; // 最小化时没有可用的客户区，等还原后再绑定目标。
        }
        auto size = D2D1::SizeU(static_cast<UINT>(client.right), static_cast<UINT>(client.bottom));
        if (target) {
            auto previous = target->GetPixelSize();
            if (size.width != previous.width || size.height != previous.height) {
                auto result = target->Resize(size);
                if (result == D2DERR_RECREATE_TARGET) {
                    target.Reset();
                } else {
                    check_result(result, "ID2D1HwndRenderTarget::Resize");
                }
            }
        }
        if (!target) {
            auto result = factory->CreateHwndRenderTarget(
                D2D1::RenderTargetProperties(), D2D1::HwndRenderTargetProperties(window_, size), &target);
            if (FAILED(result)) {
                throw UIError(Error::backend_unavailable, "CreateHwndRenderTarget");
            }
        }
        return true;
    }

    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> writer;
    ComPtr<ID2D1HwndRenderTarget> target;

private:
    HWND window_;
};

class Direct2DPainter final : public Painter {
public:
    explicit Direct2DPainter(Direct2DSession& session)
        : Direct2DPainter(*session.factory.Get(), *session.writer.Get(), *session.target.Get()) {}

    // 窗口和离屏位图只在目标的创建及提交方式上有差异，绘制命令使用相同的接口。
    Direct2DPainter(ID2D1Factory& factory, IDWriteFactory& writer, ID2D1RenderTarget& target)
        : factory_(factory), writer_(writer), target_(target) {
        check_result(target_.CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Black), &brush_),
                     "CreateSolidColorBrush");
    }

    Direct2DPainter(const Direct2DPainter&) = delete;
    Direct2DPainter& operator=(const Direct2DPainter&) = delete;

    ~Direct2DPainter() override {
        // 即使用户在第一次 save 前就裁剪，或回调抛出异常，也必须在 EndDraw 前全部弹出。
        pop_clips(0);
    }

    void save() override {
        D2D1_MATRIX_3X2_F transform;
        target_.GetTransform(&transform);
        states_.push_back({transform, clip_count_});
    }

    void restore() override {
        const auto& state = states_.back();
        pop_clips(state.clip_count);
        target_.SetTransform(state.transform);
        states_.pop_back();
    }

    void clip_rect(Rect bounds) override {
        // 裁剪区入栈时按当前变换固定在目标上。后续变换不会移动已经形成的交集。
        target_.PushAxisAlignedClip(d2d_bounds(bounds), D2D1_ANTIALIAS_MODE_ALIASED);
        ++clip_count_;
    }

    void line(Point from, Point to, Color color, float width) override {
        target_.DrawLine(d2d_point(from), d2d_point(to), ink(color), width);
    }

    void rect(Rect bounds, Color color, float width, bool fill) override {
        if (fill) {
            target_.FillRectangle(d2d_bounds(bounds), ink(color));
        } else {
            target_.DrawRectangle(d2d_bounds(bounds), ink(color), width);
        }
    }

    void rounded_rect(Rect bounds, int diameter, Color color, float width, bool fill) override {
        const float radius = static_cast<float>(diameter) / 2.0f;
        const auto shape = D2D1::RoundedRect(d2d_bounds(bounds), radius, radius);
        if (fill) {
            target_.FillRoundedRectangle(shape, ink(color));
        } else {
            target_.DrawRoundedRectangle(shape, ink(color), width);
        }
    }

    void ellipse(Rect bounds, Color color, float width, bool fill) override {
        auto center = d2d_point(bounds.position);
        float horizontal = bounds.size.width / 2.0f;
        float vertical = bounds.size.height / 2.0f;
        center.x += horizontal;
        center.y += vertical;
        auto shape = D2D1::Ellipse(center, horizontal, vertical);
        if (fill) {
            target_.FillEllipse(shape, ink(color));
        } else {
            target_.DrawEllipse(shape, ink(color), width);
        }
    }

    void polygon(const std::vector<Point>& points, Color color, float width, bool fill) override {
        ComPtr<ID2D1PathGeometry> path;
        ComPtr<ID2D1GeometrySink> sink;
        check_result(factory_.CreatePathGeometry(&path), "CreatePathGeometry");
        check_result(path->Open(&sink), "ID2D1PathGeometry::Open");
        sink->BeginFigure(d2d_point(points.front()), D2D1_FIGURE_BEGIN_FILLED);
        for (std::size_t index = 1; index < points.size(); ++index) {
            sink->AddLine(d2d_point(points[index]));
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        check_result(sink->Close(), "ID2D1GeometrySink::Close");
        if (fill) {
            target_.FillGeometry(path.Get(), ink(color));
        } else {
            target_.DrawGeometry(path.Get(), ink(color), width);
        }
    }

    void path(const Path& shape, Color color, float width, bool fill) override {
        auto geometry = make_geometry(shape, fill);
        if (fill) {
            target_.FillGeometry(geometry.Get(), ink(color));
        } else {
            target_.DrawGeometry(geometry.Get(), ink(color), width);
        }
    }

    void gradient_path(const Path& shape, const LinearGradient& gradient) override {
        auto geometry = make_geometry(shape, true);
        const D2D1_GRADIENT_STOP stops[] = {
            {0.0f, d2d_color(gradient.start)},
            {1.0f, d2d_color(gradient.end)}
        };
        // 色标和渐变刷属于当前渲染目标，按相反顺序释放，不能带到重建后的目标上。
        ComPtr<ID2D1GradientStopCollection> collection;
        ComPtr<ID2D1LinearGradientBrush> brush;
        check_result(target_.CreateGradientStopCollection(stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_MIRROR,
                                                          &collection), "CreateGradientStopCollection");
        auto endpoints = D2D1::LinearGradientBrushProperties(d2d_point(gradient.from), d2d_point(gradient.to));
        check_result(target_.CreateLinearGradientBrush(endpoints, collection.Get(), &brush),
                     "CreateLinearGradientBrush");
        target_.FillGeometry(geometry.Get(), brush.Get());
    }

    void text(Rect bounds, const std::string& value, Color color, const FontOptions& font) override {
        if (value.empty()) {
            return;
        }
        auto family = font_family(font);
        auto content = platform::wide(value);
        auto weight = font.bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL;
        ComPtr<IDWriteTextFormat> format;
        ComPtr<IDWriteTextLayout> layout;
        // DirectWrite 按逻辑像素和 UTF-16 长度排版，交给 D2D 统一应用裁剪和变换。
        check_result(writer_.CreateTextFormat(family.c_str(), nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                             DWRITE_FONT_STRETCH_NORMAL, font.size, L"", &format),
                     "CreateTextFormat");
        if (font.align == TextAlign::Center) {
            check_result(format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER), "SetTextAlignment");
            check_result(format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER), "SetParagraphAlignment");
            check_result(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), "SetWordWrapping");
        }
        check_result(writer_.CreateTextLayout(content.c_str(), static_cast<UINT32>(content.size()),
                                             format.Get(), static_cast<float>(bounds.size.width),
                                             static_cast<float>(bounds.size.height), &layout),
                     "CreateTextLayout");
        target_.DrawTextLayout(d2d_point(bounds.position), layout.Get(), ink(color),
                               D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    void image(Rect bounds, const std::string& path) override {
        DecodedImage source(path);
        ComPtr<ID2D1Bitmap> bitmap;
        check_result(target_.CreateBitmapFromWicBitmap(source.pixels(), &bitmap),
                     "CreateBitmapFromWicBitmap");
        target_.DrawBitmap(bitmap.Get(), d2d_bounds(bounds));
    }

    void translate(float x, float y) override {
        transform(D2D1::Matrix3x2F::Translation(x, y));
    }

    void scale(float x, float y) override {
        transform(D2D1::Matrix3x2F::Scale(x, y));
    }

private:
    struct State {
        D2D1_MATRIX_3X2_F transform;
        std::size_t clip_count;
    };

    void pop_clips(std::size_t remaining) noexcept {
        while (clip_count_ > remaining) {
            target_.PopAxisAlignedClip();
            --clip_count_;
        }
    }

    ComPtr<ID2D1PathGeometry> make_geometry(const Path& shape, bool fill) {
        ComPtr<ID2D1PathGeometry> geometry;
        ComPtr<ID2D1GeometrySink> sink;
        check_result(factory_.CreatePathGeometry(&geometry), "CreatePathGeometry");
        check_result(geometry->Open(&sink), "ID2D1PathGeometry::Open");
        sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);

        // 直到看到第一段才开始子路径，避免连续移动留下零长度图形。
        // 填充时隐式封口。描边时只有显式 close 才连接终点和起点。
        Point start{};
        bool open = false;
        auto finish = [&](bool closed) {
            if (open) {
                sink->EndFigure(fill || closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
                open = false;
            }
        };
        for (const auto& command : commands(shape)) {
            if (command.verb == PathVerb::move) {
                finish(false);
                start = command.end;
                continue;
            }
            if (command.verb == PathVerb::close) {
                finish(true);
                continue;
            }
            if (!open) {
                sink->BeginFigure(d2d_point(start), D2D1_FIGURE_BEGIN_FILLED);
                open = true;
            }
            if (command.verb == PathVerb::line) {
                sink->AddLine(d2d_point(command.end));
            } else {
                sink->AddBezier(D2D1::BezierSegment(d2d_point(command.control1), d2d_point(command.control2),
                                                   d2d_point(command.end)));
            }
        }
        finish(false);
        check_result(sink->Close(), "ID2D1GeometrySink::Close");
        return geometry;
    }

    ID2D1Brush* ink(Color color) {
        brush_->SetColor(d2d_color(color));
        return brush_.Get();
    }

    void transform(const D2D1::Matrix3x2F& change) {
        D2D1::Matrix3x2F current;
        target_.GetTransform(&current);
        target_.SetTransform(change * current);
    }

    ID2D1Factory& factory_;
    IDWriteFactory& writer_;
    ID2D1RenderTarget& target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    std::vector<State> states_;
    std::size_t clip_count_ = 0;
};

inline void render_direct2d(Node& node, Direct2DSession& session, unsigned dpi) {
    if (!session.prepare()) {
        return;
    }

    auto& target = *session.target.Get();
    target.SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
    target.BeginDraw();
    target.SetTransform(D2D1::Matrix3x2F::Identity());
    auto background = GetSysColor(COLOR_WINDOW);
    target.Clear(D2D1::ColorF(GetRValue(background) / 255.0f, GetGValue(background) / 255.0f,
                              GetBValue(background) / 255.0f));
    try {
        Direct2DPainter painter(session);
        paint(node, painter);
    } catch (...) {
        // BeginDraw 和 EndDraw 必须成对。保留用户异常，下一帧重新申请可能损坏的目标。
        target.EndDraw();
        session.target.Reset();
        throw;
    }

    // DrawLine 等调用只排入绘图命令，实际错误通常到 EndDraw 提交批次时才报告。
    auto result = target.EndDraw();
    if (!node.handle || node.destroying) {
        return;
    }
    if (result == D2DERR_RECREATE_TARGET) {
        session.target.Reset();
        if (!InvalidateRect(static_cast<HWND>(node.handle), nullptr, FALSE)) {
            throw UIError(Error::native_failure, "InvalidateRect");
        }
        return;
    }
    check_result(result, "ID2D1RenderTarget::EndDraw");
}

} // namespace NinaUI::detail::graphics
