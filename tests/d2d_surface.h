#pragma once

#include "../src/windows/d2d.h"

// 借用测试用的 32 位 DIB。离屏 DC 目标在 EndDraw 时才把图像写入位图。
// 固定软件栅格化和 96 DPI，让测试坐标直接对应像素，无需可见窗口或 GPU。
inline void with_d2d_surface(HDC dc, int width, int height,
                             const std::function<void(NinaUI::detail::Painter&)>& draw) {
    using namespace NinaUI::detail::graphics;

    ComPtr<ID2D1Factory> factory;
    ComPtr<IDWriteFactory> writer;
    ComPtr<ID2D1DCRenderTarget> target;
    check_result(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()),
                 "D2D1CreateFactory");
    check_result(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                     reinterpret_cast<IUnknown**>(writer.GetAddressOf())),
                 "DWriteCreateFactory");
    const auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE);
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, format, 96, 96);
    check_result(factory->CreateDCRenderTarget(&properties, &target), "CreateDCRenderTarget");
    const RECT bounds{0, 0, width, height};
    check_result(target->BindDC(dc, &bounds), "BindDC");
    target->BeginDraw();
    try {
        Direct2DPainter painter(*factory.Get(), *writer.Get(), *target.Get());
        draw(painter);
    } catch (...) {
        target->EndDraw();
        throw;
    }
    check_result(target->EndDraw(), "ID2D1DCRenderTarget::EndDraw");
}
