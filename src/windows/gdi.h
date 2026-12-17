#pragma once

#include <cmath>
#include <limits>

#include "wic.h"

namespace NinaUI::detail::graphics {

inline void check_gdi(bool success, const char* operation) {
    if (!success) {
        throw UIError(Error::native_failure, operation);
    }
}

// BeginPaint 借来的 HDC 由窗口过程归还。SaveDC 记录画笔、字体、坐标变换等状态，
// 即使用户的绘图回调抛出异常，下一位使用者也不会继承当前帧的设置。
class SavedDC {
public:
    explicit SavedDC(HDC dc) : dc_(dc), index_(SaveDC(dc)) {
        check_gdi(index_ != 0, "SaveDC");
    }

    ~SavedDC() {
        RestoreDC(dc_, index_);
    }

    SavedDC(const SavedDC&) = delete;
    SavedDC& operator=(const SavedDC&) = delete;

private:
    HDC dc_;
    int index_;
};

// 仅接收本模块创建、需要 DeleteObject 的 GDI 对象。系统库存画笔由系统管理。
class GdiObject {
public:
    explicit GdiObject(HGDIOBJ object) : object_(object) {
        check_gdi(object_ != nullptr, "create GDI object");
    }

    ~GdiObject() {
        DeleteObject(object_);
    }

    GdiObject(const GdiObject&) = delete;
    GdiObject& operator=(const GdiObject&) = delete;

    HGDIOBJ get() const {
        return object_;
    }

private:
    HGDIOBJ object_;
};

inline void select_object(HDC dc, HGDIOBJ object) {
    auto old = SelectObject(dc, object);
    check_gdi(old && old != HGDI_ERROR, "SelectObject");
}

// 经典 GDI 的 COLORREF 只有 RGB。半透明图元交给调用者显式换用支持合成的后端。
// 图片单独走 AlphaBlend，因此 PNG 的透明通道可以保留。
inline COLORREF gdi_color(Color color) {
    if (color.alpha != 255) {
        throw UIError(Error::unsupported, "GDI vector alpha");
    }
    return RGB(color.red, color.green, color.blue);
}

inline int gdi_length(float length) {
    if (!(length > 0) || length >= static_cast<float>((std::numeric_limits<int>::max)())) {
        throw UIError(Error::invalid_argument, "GDI length");
    }
    return (std::max)(1, static_cast<int>(std::lround(length)));
}

inline RECT gdi_bounds(Rect rect) {
    return {rect.position.x, rect.position.y, rect.position.x + rect.size.width,
            rect.position.y + rect.size.height};
}

class GdiPainter final : public Painter {
public:
    GdiPainter(HDC dc, unsigned dpi) : dc_(dc), saved_(dc) {
        check_gdi(SetGraphicsMode(dc_, GM_ADVANCED) != 0, "SetGraphicsMode");
        float ratio = dpi / 96.0f;
        XFORM transform{ratio, 0, 0, ratio, 0, 0};
        check_gdi(SetWorldTransform(dc_, &transform) != FALSE, "SetWorldTransform");
        check_gdi(SetPolyFillMode(dc_, ALTERNATE) != 0, "SetPolyFillMode");
    }

    void line(Point from, Point to, Color color, float width) override {
        with_style(color, width, false, [&] {
            POINT points[] = {{from.x, from.y}, {to.x, to.y}};
            return Polyline(dc_, points, 2);
        });
    }

    void rect(Rect bounds, Color color, float width, bool fill) override {
        auto area = gdi_bounds(bounds);
        with_style(color, width, fill, [&] {
            if (fill) {
                clip_rect(bounds);
            }
            return Rectangle(dc_, area.left, area.top, area.right, area.bottom);
        });
    }

    void rounded_rect(Rect bounds, int diameter, Color color, float width, bool fill) override {
        const auto area = gdi_bounds(bounds);
        with_style(color, width, fill, [&] {
            if (fill) {
                clip_rect(bounds);
            }
            return RoundRect(dc_, area.left, area.top, area.right, area.bottom, diameter, diameter);
        });
    }

    void ellipse(Rect bounds, Color color, float width, bool fill) override {
        auto area = gdi_bounds(bounds);
        with_style(color, width, fill, [&] {
            // GM_ADVANCED 下右边和下边也可能着色。仅限制实心图形，
            // 保留以轮廓为中心的描边。with_style 返回时一并恢复调用者的裁剪。
            if (fill) {
                clip_rect(bounds);
            }
            return Ellipse(dc_, area.left, area.top, area.right, area.bottom);
        });
    }

    void polygon(const std::vector<Point>& points, Color color, float width, bool fill) override {
        std::vector<POINT> vertices;
        vertices.reserve(points.size());
        for (auto point : points) {
            vertices.push_back({point.x, point.y});
        }
        with_style(color, width, fill,
                   [&] { return Polygon(dc_, vertices.data(), static_cast<int>(vertices.size())); });
    }

    void save() override {
        // 每个图元借用的 SavedDC 在返回前已还原。用户保存的状态按栈顶顺序取回，
        // 最外层 saved_ 则按绝对编号归还整帧，异常退出也能清理未配对的保存。
        check_gdi(SaveDC(dc_) != 0, "SaveDC");
    }

    void restore() override {
        check_gdi(RestoreDC(dc_, -1) != FALSE, "RestoreDC");
    }

    void clip_rect(Rect bounds) override {
        // GDI 区域坐标范围小于 int。极远的离屏矩形先与可见范围相交，
        // 避免将超出范围的顶点交给 IntersectClipRect。空交集同样是合法裁剪。
        auto area = gdi_bounds(bounds);
        constexpr LONG kLimit = 1L << 26;
        if (area.left < -kLimit || area.top < -kLimit || area.right >= kLimit || area.bottom >= kLimit) {
            RECT visible{};
            check_gdi(GetClipBox(dc_, &visible) != ERROR, "GetClipBox");
            const auto requested = area;
            IntersectRect(&area, &requested, &visible);
        }
        check_gdi(IntersectClipRect(dc_, area.left, area.top, area.right, area.bottom) != ERROR,
                  "IntersectClipRect");
    }

    void path(const Path& shape, Color color, float width, bool fill) override {
        with_style(color, width, fill, [&] {
            check_gdi(BeginPath(dc_) != FALSE, "BeginPath");
            try {
                for (const auto& command : commands(shape)) {
                    const auto end = command.end;
                    switch (command.verb) {
                    case PathVerb::move:
                        check_gdi(MoveToEx(dc_, end.x, end.y, nullptr) != FALSE, "MoveToEx");
                        break;
                    case PathVerb::line:
                        check_gdi(LineTo(dc_, end.x, end.y) != FALSE, "LineTo");
                        break;
                    case PathVerb::cubic: {
                        const POINT points[] = {{command.control1.x, command.control1.y},
                                                {command.control2.x, command.control2.y}, {end.x, end.y}};
                        check_gdi(PolyBezierTo(dc_, points, 3) != FALSE, "PolyBezierTo");
                        break;
                    }
                    case PathVerb::close:
                        check_gdi(CloseFigure(dc_) != FALSE, "CloseFigure");
                        break;
                    }
                }
                check_gdi(EndPath(dc_) != FALSE, "EndPath");
                // FillPath 自动闭合各段并遵循 ALTERNATE。描边只闭合显式指定的段。
                const auto result = fill ? FillPath(dc_) : StrokePath(dc_);
                check_gdi(result != FALSE, fill ? "FillPath" : "StrokePath");
                return result;
            } catch (...) {
                // 失败可能发生在记录中或 EndPath 之后。都需丢弃路径才能继续画下一笔。
                AbortPath(dc_);
                throw;
            }
        });
    }

    void gradient_path(const Path&, const LinearGradient&) override {
        // GradientFill 只支持三角形和矩形，无法给任意曲线路径提供渐变画刷。
        throw UIError(Error::unsupported, "GDI gradient path");
    }

    void text(Rect bounds, const std::string& value, Color color, const FontOptions& font) override {
        auto ink = gdi_color(color);
        if (value.empty()) {
            return;
        }
        auto family = font_family(font);
        auto content = platform::wide(value);
        auto area = gdi_bounds(bounds);
        // 负高度指定字符高度，GDI 使用世界变换将其随图形一同放大。
        GdiObject face(CreateFontW(-gdi_length(font.size), 0, 0, 0, font.bold ? FW_BOLD : FW_NORMAL, FALSE,
                                   FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   DEFAULT_QUALITY, DEFAULT_PITCH, family.c_str()));
        SavedDC saved(dc_);
        select_object(dc_, face.get());
        check_gdi(SetTextColor(dc_, ink) != CLR_INVALID, "SetTextColor");
        check_gdi(SetBkMode(dc_, TRANSPARENT) != 0, "SetBkMode");
        const auto flags = font.align == TextAlign::Center
            ? DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS : DT_WORDBREAK;
        check_gdi(DrawTextW(dc_, content.c_str(), -1, &area, DT_NOPREFIX | flags) != 0, "DrawTextW");
    }

    void image(Rect bounds, const std::string& path) override {
        DecodedImage source(path);
        UINT width = 0, height = 0;
        check_result(source.pixels()->GetSize(&width, &height), "WIC GetSize");
        // WIC 的缓冲区长度仅有 32 位，先检查乘法以免分配过小的位图。
        if (!width || !height || width > (std::numeric_limits<UINT>::max)() / 4 / height) {
            throw UIError(Error::invalid_argument, "GDI image dimensions");
        }
        BITMAPINFO info{};
        auto& header = info.bmiHeader;
        header.biSize = sizeof(header);
        header.biWidth = static_cast<LONG>(width);
        header.biHeight = -static_cast<LONG>(height); // 负高度表示首行位于顶部，与 WIC 行序一致。
        header.biPlanes = 1;
        header.biBitCount = 32;
        header.biCompression = BI_RGB;
        void* bits = nullptr;
        GdiObject bitmap(CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits, nullptr, 0));
        check_result(
            source.pixels()->CopyPixels(nullptr, width * 4, width * height * 4, static_cast<BYTE*>(bits)),
            "WIC CopyPixels");
        // 先释放内存 DC，使位图不再被选中，再由外层 GdiObject 释放位图。
        std::unique_ptr<std::remove_pointer_t<HDC>, decltype(&DeleteDC)> memory(CreateCompatibleDC(dc_),
                                                                                DeleteDC);
        check_gdi(memory != nullptr, "CreateCompatibleDC");
        select_object(memory.get(), bitmap.get());
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        check_gdi(AlphaBlend(dc_, bounds.position.x, bounds.position.y, bounds.size.width, bounds.size.height,
                             memory.get(), 0, 0, static_cast<int>(width), static_cast<int>(height),
                             blend) != FALSE,
                  "AlphaBlend");
    }

    void translate(float x, float y) override {
        transform({1, 0, 0, 1, x, y});
    }

    void scale(float x, float y) override {
        transform({x, 0, 0, y, 0, 0});
    }

private:
    void transform(XFORM change) {
        check_gdi(ModifyWorldTransform(dc_, &change, MWT_LEFTMULTIPLY) != FALSE, "ModifyWorldTransform");
    }

    template <class Draw> void with_style(Color color, float width, bool fill, Draw draw) {
        auto ink = gdi_color(color);
        // Rectangle 等原语会同时描边和填充。另一个槽必须选入空画笔或空画刷。
        // SavedDC 在对象之后创建，逆序析构时先取消选中，再执行 DeleteObject。
        GdiObject object(fill ? static_cast<HGDIOBJ>(CreateSolidBrush(ink))
                              : static_cast<HGDIOBJ>(CreatePen(PS_SOLID, gdi_length(width), ink)));
        SavedDC saved(dc_);
        select_object(dc_, object.get());
        select_object(dc_, GetStockObject(fill ? NULL_PEN : NULL_BRUSH));
        check_gdi(draw() != FALSE, "GDI draw");
    }

    HDC dc_;
    SavedDC saved_;
};

} // namespace NinaUI::detail::graphics
