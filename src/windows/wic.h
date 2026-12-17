#pragma once

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

namespace NinaUI::detail::graphics {

using Microsoft::WRL::ComPtr;

inline void check_result(HRESULT result, const char* operation) {
    if (FAILED(result)) {
        throw UIError(Error::native_failure, operation);
    }
}

// WIC 解码器是 COM 对象。仅在读取图片时请求 COM，避免替纯 GDI 窗口选择线程模型。
// 已有 MTA 时，RPC_E_CHANGED_MODE 表明线程已初始化，可直接使用，不能替调用者反初始化。
class ComScope {
public:
    ComScope() : result_(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {
        if (result_ != RPC_E_CHANGED_MODE) {
            check_result(result_, "CoInitializeEx");
        }
    }

    ComScope(const ComScope&) = delete;
    ComScope& operator=(const ComScope&) = delete;

    ~ComScope() {
        if (SUCCEEDED(result_)) {
            CoUninitialize();
        }
    }

private:
    HRESULT result_;
};

// 解码第一帧，转为预乘 alpha 的 BGRA。这样 D2D 位图和 GDI AlphaBlend 可复用解码路径。
// WIC 可能在 CopyPixels 时才实际读取文件，成员逆序析构，让解码器先于 COM 环境释放。
class DecodedImage {
public:
    explicit DecodedImage(const std::string& path) {
        check_result(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(factory_.GetAddressOf())),
                     "WIC factory");
        auto file = platform::wide(path);
        check_result(factory_->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ,
                                                         WICDecodeMetadataCacheOnLoad, &decoder_),
                     "WIC CreateDecoderFromFilename");
        check_result(decoder_->GetFrame(0, &frame_), "WIC GetFrame");
        check_result(factory_->CreateFormatConverter(&pixels_), "WIC CreateFormatConverter");
        check_result(pixels_->Initialize(frame_.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                         nullptr, 0.0, WICBitmapPaletteTypeCustom),
                     "WIC Initialize");
    }

    IWICBitmapSource* pixels() const {
        return pixels_.Get();
    }

private:
    ComScope com_;
    ComPtr<IWICImagingFactory> factory_;
    ComPtr<IWICBitmapDecoder> decoder_;
    ComPtr<IWICBitmapFrameDecode> frame_;
    ComPtr<IWICFormatConverter> pixels_;
};

} // namespace NinaUI::detail::graphics
