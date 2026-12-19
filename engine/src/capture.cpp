#include "capture.hpp"
#include <singularity/diagnostics.hpp>

#include <wincodec.h>
#include <wrl/client.h>

#include <stdexcept>

namespace singularity {

void savePng(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* source,
             const std::filesystem::path& path) {
    using Microsoft::WRL::ComPtr;
    D3D11_TEXTURE2D_DESC desc{};
    source->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> staging;
    checkHr(device->CreateTexture2D(&desc, nullptr, &staging), "Create PNG staging texture");
    context->CopyResource(staging.Get(), source);

    std::error_code error;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) {
            checkHr(HRESULT_FROM_WIN32(error.value()), "Create PNG directory");
        }
    }
    ComPtr<IWICImagingFactory> factory;
    checkHr(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(&factory)), "Create WIC factory");
    ComPtr<IWICStream> stream;
    checkHr(factory->CreateStream(&stream), "Create WIC stream");
    checkHr(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "Open PNG");
    ComPtr<IWICBitmapEncoder> encoder;
    checkHr(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "Create PNG encoder");
    checkHr(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize PNG encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    checkHr(encoder->CreateNewFrame(&frame, nullptr), "Create PNG frame");
    checkHr(frame->Initialize(nullptr), "Initialize PNG frame");
    checkHr(frame->SetSize(desc.Width, desc.Height), "Set PNG size");
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    checkHr(frame->SetPixelFormat(&format), "Set PNG format");
    if (format != GUID_WICPixelFormat32bppBGRA) {
        throw std::runtime_error("WIC encoder did not accept BGRA8");
    }
    D3D11_MAPPED_SUBRESOURCE pixels{};
    checkHr(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &pixels), "Map PNG pixels");
    const auto result = frame->WritePixels(desc.Height, pixels.RowPitch, pixels.RowPitch * desc.Height,
                                           static_cast<BYTE*>(pixels.pData));
    context->Unmap(staging.Get(), 0);
    checkHr(result, "Write PNG pixels");
    checkHr(frame->Commit(), "Commit PNG frame");
    checkHr(encoder->Commit(), "Commit PNG");
}

} // namespace singularity
