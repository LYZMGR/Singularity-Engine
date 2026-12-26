#include "textures.hpp"
#include <singularity/diagnostics.hpp>

#include <wincodec.h>
#include <stdexcept>

namespace singularity {
using Microsoft::WRL::ComPtr;

namespace {

std::vector<std::uint8_t> decode(const std::vector<std::uint8_t>& bytes, UINT& w, UINT& h, size_t& total) {
    ComPtr<IWICImagingFactory> factory;
    checkHr(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                             IID_PPV_ARGS(&factory)), "Create WIC image factory");
    ComPtr<IWICStream> stream;
    checkHr(factory->CreateStream(&stream), "Create GLB image stream");
    checkHr(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()), static_cast<DWORD>(bytes.size())),
            "Read GLB image stream");
    ComPtr<IWICBitmapDecoder> decoder;
    checkHr(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder),
            "Decode GLB image");
    GUID container{};
    checkHr(decoder->GetContainerFormat(&container), "Get image format");
    if (container != GUID_ContainerFormatPng && container != GUID_ContainerFormatJpeg) {
        throw std::runtime_error("Unsupported GLB image encoding");
    }
    ComPtr<IWICBitmapFrameDecode> frame;
    checkHr(decoder->GetFrame(0, &frame), "Read GLB image");
    checkHr(frame->GetSize(&w, &h), "Get GLB image size");
    if (!w || !h || w > 8192 || h > 8192 || total + size_t(w)*h > (64u << 20)) {
        throw std::runtime_error("GLB exceeds decoded texture budget");
    }
    total += size_t(w)*h;
    ComPtr<IWICBitmapSource> rgba;
    checkHr(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, frame.Get(), &rgba), "Convert GLB image");
    std::vector<std::uint8_t> pixels(w*h*4);
    checkHr(rgba->CopyPixels(nullptr, w*4, w*h*4, pixels.data()), "Copy GLB pixels");
    return pixels;
}

} // namespace

TextureLoader::View TextureLoader::get(const Material& material, Material::Slot slot) {
    const bool srgb = slot == Material::albedo || slot == Material::emissive;
    int index = material.maps[slot];
    if (index < 0 && slot == Material::normal) index = -2;
    auto& result = cache_[{index, srgb}];
    if (result) return result;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = desc.SampleDesc.Count = desc.ArraySize = 1;
    desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    std::vector<std::uint8_t> pixels(4, 255);
    if (index == -2) pixels[0] = pixels[1] = 128;
    if (index >= 0) {
        pixels = decode(model_.images.at(index), desc.Width, desc.Height, pixels_);
    }
    ComPtr<ID3D11Texture2D> texture;
    checkHr(device_->CreateTexture2D(&desc, nullptr, &texture), "Create material texture");
    checkHr(device_->CreateShaderResourceView(texture.Get(), nullptr, &result), "Create material texture view");
    ComPtr<ID3D11DeviceContext> context;
    device_->GetImmediateContext(&context);
    context->UpdateSubresource(texture.Get(), 0, nullptr, pixels.data(), desc.Width * 4, 0);
    if (desc.Width > 1 || desc.Height > 1) context->GenerateMips(result.Get());
    return result;
}

} // namespace singularity
