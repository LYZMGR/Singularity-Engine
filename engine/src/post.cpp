#include "post.hpp"
#include "post_shader.hpp"
#include <singularity/gpu.hpp>

namespace singularity {

PostProcess::PostProcess(ID3D11Device* device) {
    constexpr ShaderSource source{"post.hlsl", postShader};
    screen_ = makeVertexShader(device, compileShader(source, "ScreenVS", "vs_5_0").Get());
    extract_ = makePixelShader(device, source, "Extract");
    blur_ = makePixelShader(device, source, "Blur");
    composite_ = makePixelShader(device, source, "Composite");
    constants_ = makeBuffer(device, D3D11_BIND_CONSTANT_BUFFER, 8 * sizeof(float));
    D3D11_SAMPLER_DESC desc{};
    desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    checkHr(device->CreateSamplerState(&desc, &clamp_), "Create post sampler");
}

void PostProcess::resize(ID3D11Device* device, Extent size) {
    size_ = size;
    small_ = {(size.width + 3) / 4, (size.height + 3) / 4};
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = size.width;
    desc.Height = size.height;
    desc.Format = format;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    checkHr(device->CreateTexture2D(&desc, nullptr, &scene_), "Create HDR scene");
    checkHr(device->CreateShaderResourceView(scene_.Get(), nullptr, &sceneView_), "Create HDR input");
    desc.Width = small_.width;
    desc.Height = small_.height;
    for (auto& target : bloom_) {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        checkHr(device->CreateTexture2D(&desc, nullptr, &texture), "Create bloom texture");
        checkHr(device->CreateShaderResourceView(texture.Get(), nullptr, &target.srv), "Create bloom input");
        checkHr(device->CreateRenderTargetView(texture.Get(), nullptr, &target.rtv), "Create bloom output");
    }
}

void PostProcess::draw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* output, PostSettings settings) {
    ctx->RSSetState(nullptr);
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(screen_.Get(), nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    ctx->PSSetSamplers(0, 1, clamp_.GetAddressOf());
    const auto pass = [&](ID3D11PixelShader* shader, Extent size, ID3D11RenderTargetView* target,
                          ID3D11ShaderResourceView* input, float dx, float dy, ID3D11ShaderResourceView* glow = nullptr) {
        const float values[8]{dx, dy, settings.exposure, settings.bloom, settings.toneMap ? 1.f : 0.f};
        ctx->UpdateSubresource(constants_.Get(), 0, nullptr, values, 0, 0);
        const D3D11_VIEWPORT viewport{0,0,static_cast<float>(size.width),static_cast<float>(size.height),0,1};
        ctx->RSSetViewports(1, &viewport);
        ctx->OMSetRenderTargets(1, &target, nullptr);
        ctx->PSSetShader(shader, nullptr, 0);
        ID3D11ShaderResourceView* inputs[]{input, glow};
        ctx->PSSetShaderResources(0, 2, inputs);
        ctx->Draw(3, 0);
        // Every intermediate changes role between passes.
        ID3D11ShaderResourceView* empty[2]{};
        ctx->PSSetShaderResources(0, 2, empty);
        ctx->OMSetRenderTargets(0, nullptr, nullptr);
    };
    if (settings.bloom > 0) {
        pass(extract_.Get(), small_, bloom_[0].rtv.Get(), sceneView_.Get(), 1.f/size_.width, 1.f/size_.height);
        pass(blur_.Get(), small_, bloom_[1].rtv.Get(), bloom_[0].srv.Get(), 1.f/small_.width, 0);
        pass(blur_.Get(), small_, bloom_[0].rtv.Get(), bloom_[1].srv.Get(), 0, 1.f/small_.height);
    }
    pass(composite_.Get(), size_, output, sceneView_.Get(), 0, 0,
         settings.bloom > 0 ? bloom_[0].srv.Get() : sceneView_.Get());
}

} // namespace singularity
