#pragma once

#include "surface.h"
#include <array>

namespace nina_test {
namespace win_reference {

// 透明.png 的 4×4 个样本为 (20, 80*y, 190, 85*x)。直接合成白底上的参考色，
// 独立检查解码、通道顺序、透明度与定位。每个通道最后一步四舍五入。
inline std::array<std::uint32_t, 16> png_on_white() {
    std::array<std::uint32_t, 16> pixels{};
    for (unsigned y = 0; y < 4; ++y) {
        for (unsigned x = 0; x < 4; ++x) {
            auto channel = [x](unsigned value) { return (value * x + 1) / 3 + 255 - 85 * x; };
            pixels[y * 4 + x] = 0xff000000u | (channel(20) << 16) | (channel(80 * y) << 8) | channel(190);
        }
    }
    return pixels;
}

// 使用设备坐标绘制预期位置。最后一个蓝色矩形的边界直接按 2*x+12、2*y+108 计算，
// 这样即使适配器颠倒了平移与缩放顺序，参考图的位置也不会跟着变。
inline void gdi(HDC dc) {
    auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    auto fill = [&](RECT bounds, COLORREF color) {
        check(SetDCBrushColor(dc, color) != CLR_INVALID && FillRect(dc, &bounds, brush), "GDI FillRect");
    };
    fill({0, 0, 192, 144}, RGB(255, 255, 255));
    const auto pixels = png_on_white();
    for (int index = 0; index < 16; ++index) {
        const auto color = pixels[index];
        check(SetPixelV(dc, 8 + index % 4, 8 + index / 4, RGB(color >> 16, color >> 8, color)), "SetPixelV");
    }
    check(SelectObject(dc, brush) && SelectObject(dc, GetStockObject(NULL_PEN)), "GDI stock objects");
    // RoundRect 在兼容模式和高级模式下采用不同的边缘取整。对照支持缩放的高级模式，
    // 且只允许 60×40 个像素内着色，避免把包含式右下边界算作按钮的一部分。
    check(SetGraphicsMode(dc, GM_ADVANCED) && IntersectClipRect(dc, 32, 8, 92, 48) != ERROR, "GDI clip");
    check(SetDCBrushColor(dc, RGB(0, 128, 0)) != CLR_INVALID && RoundRect(dc, 32, 8, 92, 48, 20, 20),
          "GDI RoundRect");
    check(SelectClipRgn(dc, nullptr) != ERROR, "GDI reset clip");
    fill({104, 8, 140, 44}, RGB(255, 0, 0));
    fill({120, 24, 156, 60}, RGB(0, 0, 255));
    fill({20, 112, 48, 132}, RGB(0, 0, 255));

    // 归还原字体后才能删除临时字体。
    std::unique_ptr<std::remove_pointer_t<HFONT>, decltype(&DeleteObject)> font(
        CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                    CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, L"Segoe UI"), DeleteObject);
    check(font && SetBkMode(dc, TRANSPARENT), "GDI font");
    const auto original = SelectObject(dc, font.get());
    check(original != nullptr, "GDI SelectObject");
    RECT bounds{8, 64, 158, 100};
    const auto result = DrawTextW(dc, L"你好", 2, &bounds, DT_WORDBREAK | DT_NOPREFIX);
    check(SelectObject(dc, original) && result, "GDI DrawTextW");
}

inline void plus(HDC dc) {
    using namespace Gdiplus;
    auto ok = [](Status status) { check(status == Ok, "GDI+ reference"); };
    GdiplusStartupInput input;
    ULONG_PTR token{};
    ok(GdiplusStartup(&token, &input, nullptr));
    struct Session {
        ULONG_PTR token;
        ~Session() { GdiplusShutdown(token); }
    } session{token};

    Graphics canvas(dc);
    ok(canvas.SetPageUnit(UnitPixel));
    ok(canvas.SetSmoothingMode(SmoothingModeAntiAlias));
    ok(canvas.SetPixelOffsetMode(PixelOffsetModeHalf));
    ok(canvas.Clear(Color(255, 255, 255)));
    auto pixels = png_on_white();
    Bitmap png(4, 4, 16, PixelFormat32bppARGB, reinterpret_cast<BYTE*>(pixels.data()));
    ok(canvas.DrawImage(&png, 8, 8, 4, 4));

    GraphicsPath rounded;
    ok(rounded.AddArc(32, 8, 20, 20, 180.0f, 90.0f));
    ok(rounded.AddArc(72, 8, 20, 20, 270.0f, 90.0f));
    ok(rounded.AddArc(72, 28, 20, 20, 0.0f, 90.0f));
    ok(rounded.AddArc(32, 28, 20, 20, 90.0f, 90.0f));
    ok(rounded.CloseFigure());
    SolidBrush brush(Color(0, 128, 0));
    ok(canvas.FillPath(&brush, &rounded));
    ok(brush.SetColor(Color(128, 255, 0, 0)));
    ok(canvas.FillRectangle(&brush, 104, 8, 36, 36));
    ok(brush.SetColor(Color(128, 0, 0, 255)));
    ok(canvas.FillRectangle(&brush, 120, 24, 36, 36));
    ok(brush.SetColor(Color(0, 0, 255)));
    ok(canvas.FillRectangle(&brush, 20, 112, 28, 20));
    ok(brush.SetColor(Color(0, 0, 0)));
    Font font(L"Segoe UI", 20, FontStyleRegular, UnitPixel);
    ok(canvas.DrawString(L"你好", 2, &font, RectF(8, 64, 150, 36), nullptr, &brush));
}

inline void direct(HDC dc) {
    using Microsoft::WRL::ComPtr;
    using namespace D2D1;
    auto ok = [](HRESULT result) { check(SUCCEEDED(result), "Direct2D reference"); };
    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> writer;
    ComPtr<ID2D1DCRenderTarget> target;
    ok(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()));
    ok(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                           reinterpret_cast<IUnknown**>(writer.GetAddressOf())));
    const auto format = PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE);
    const auto properties = RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, format, 96, 96);
    ok(factory->CreateDCRenderTarget(&properties, &target));
    const RECT area{0, 0, 192, 144};
    ok(target->BindDC(dc, &area));
    ComPtr<IDWriteTextFormat> font;
    ok(writer->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                DWRITE_FONT_STRETCH_NORMAL, 20, L"", &font));
    ComPtr<ID2D1Bitmap> png;
    const auto pixels = png_on_white();
    ok(target->CreateBitmap(SizeU(4, 4), pixels.data(), 16, BitmapProperties(format), &png));
    ComPtr<ID2D1SolidColorBrush> brush;
    ok(target->CreateSolidColorBrush(ColorF(ColorF::Green), &brush));

    target->BeginDraw();
    target->Clear(ColorF(ColorF::White));
    target->DrawBitmap(png.Get(), RectF(8, 8, 12, 12));
    target->FillRoundedRectangle(RoundedRect(RectF(32, 8, 92, 48), 10, 10), brush.Get());
    brush->SetColor(ColorF(ColorF::Red, 128.0f / 255));
    target->FillRectangle(RectF(104, 8, 140, 44), brush.Get());
    brush->SetColor(ColorF(ColorF::Blue, 128.0f / 255));
    target->FillRectangle(RectF(120, 24, 156, 60), brush.Get());
    brush->SetColor(ColorF(ColorF::Blue));
    target->FillRectangle(RectF(20, 112, 48, 132), brush.Get());
    brush->SetColor(ColorF(ColorF::Black));
    target->DrawText(L"你好", 2, font.Get(), RectF(8, 64, 158, 100), brush.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    ok(target->EndDraw());
}
} // namespace win_reference

inline Pixels reference(Backend backend) {
    switch (backend) {
    case Backend::GDI: return render_dc(win_reference::gdi, 192, 144);
    case Backend::GDIPlus: return render_dc(win_reference::plus, 192, 144);
    case Backend::Direct2D: return render_dc(win_reference::direct, 192, 144);
    default: throw std::runtime_error("unexpected Windows graphics backend");
    }
}
} // namespace nina_test
