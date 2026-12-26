#include <singularity/pbr.hpp>
#include "textures.hpp"
#include "pbr_shader.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace singularity {
namespace {

using namespace DirectX;
constexpr UINT shadowSize = 1536;
struct Frame {
    XMFLOAT4X4 world, viewProjection, lightProjection;
    XMFLOAT4 eye, key, viewport, overrides;
};
struct Surface {
    XMFLOAT3 baseColor;
    float metallic;
    XMFLOAT3 emission;
    float roughness;
    XMFLOAT4 normalAndAO;
};
static_assert(sizeof(Frame) == 256 && sizeof(Surface) == 48);

} // namespace

PbrStudio::PbrStudio(ID3D11Device* device, const Model& model) {
    if (!(model.radius > 0) || model.parts.empty()) throw std::invalid_argument("Empty model");
    const float scale = 1 / model.radius;
    XMStoreFloat4x4(&normalize_, XMMatrixTranslationFromVector(-XMLoadFloat3(&model.center)) *
                                XMMatrixScaling(scale,scale,scale));
    constexpr ShaderSource source{"pbr.hlsl", pbrShader};
    const auto code = compileShader(source, "ModelVS", "vs_5_0");
    modelVS_ = makeVertexShader(device, code.Get());
    modelPS_ = makePixelShader(device, source, "ModelPS");
    shadowVS_ = makeVertexShader(device, compileShader(source, "ShadowVS", "vs_5_0").Get());
    studioVS_ = makeVertexShader(device, compileShader(source, "StudioVS", "vs_5_0").Get());
    studioPS_ = makePixelShader(device, source, "StudioPS");
    constexpr D3D11_INPUT_ELEMENT_DESC layout[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(MeshVertex,position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(MeshVertex,normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(MeshVertex,uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(MeshVertex,color), D3D11_INPUT_PER_VERTEX_DATA, 0}
    };
    checkHr(device->CreateInputLayout(layout, std::size(layout), code->GetBufferPointer(), code->GetBufferSize(),
                                      &layout_), "Create PBR input layout");
    vertices_ = makeBuffer(device, D3D11_BIND_VERTEX_BUFFER, model.vertices.size()*sizeof(MeshVertex),
                           model.vertices.data());
    indices_ = makeBuffer(device, D3D11_BIND_INDEX_BUFFER, model.indices.size()*sizeof(std::uint32_t),
                          model.indices.data());
    indexCount_ = static_cast<UINT>(model.indices.size());
    frame_ = makeBuffer(device, D3D11_BIND_CONSTANT_BUFFER, sizeof(Frame));
    surface_ = makeBuffer(device, D3D11_BIND_CONSTANT_BUFFER, sizeof(Surface));
    TextureLoader textures(device, model);
    for (const auto& part : model.parts) {
        Draw draw{part, {}};
        for (int i = 0; i < Material::count; ++i) {
            draw.textures[i] = textures.get(part.material, static_cast<Material::Slot>(i));
        }
        draws_.push_back(std::move(draw));
    }

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_BACK;
    raster.FrontCounterClockwise = TRUE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    checkHr(device->CreateRasterizerState(&raster, &solid_), "Create opaque rasterizer");
    raster.CullMode = D3D11_CULL_NONE;
    checkHr(device->CreateRasterizerState(&raster, &twoSided_), "Create two-sided rasterizer");
    raster.MultisampleEnable = FALSE;
    raster.DepthBias = 240;
    raster.SlopeScaledDepthBias = 1.5f;
    checkHr(device->CreateRasterizerState(&raster, &caster_), "Create shadow rasterizer");

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = shadowSize;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R32_TYPELESS;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_DEPTH_STENCIL;
    Ptr<ID3D11Texture2D> depth;
    checkHr(device->CreateTexture2D(&desc, nullptr, &depth), "Create shadow map");
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DXGI_FORMAT_D32_FLOAT;
    dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    checkHr(device->CreateDepthStencilView(depth.Get(), &dsv, &shadowDepth_), "Create shadow depth");
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R32_FLOAT;
    srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv.Texture2D.MipLevels = 1;
    checkHr(device->CreateShaderResourceView(depth.Get(), &srv, &shadowView_), "Create shadow input");
    D3D11_SAMPLER_DESC sampler{};
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    checkHr(device->CreateSamplerState(&sampler, &shadowSampler_), "Create shadow sampler");
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.Filter = D3D11_FILTER_ANISOTROPIC;
    sampler.MaxAnisotropy = 4;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    checkHr(device->CreateSamplerState(&sampler, &materialSampler_), "Create material sampler");
}

void PbrStudio::render(Renderer& renderer, Extent size, const StudioSettings& settings) const {
    auto* ctx = renderer.context();
    const float w = static_cast<float>(size.width), h = static_cast<float>(size.height);
    const auto world = XMLoadFloat4x4(&normalize_) * XMMatrixRotationY(settings.yaw) *
                       XMMatrixRotationX(settings.pitch);
    const auto eye = XMVectorSet(0, 0.22f, 3.85f, 1);
    const auto up = XMVectorSet(0,1,0,0);
    const auto view = XMMatrixLookAtRH(eye, XMVectorSet(0,-0.035f,0,1), up);
    const auto fov = 2.f * std::atan(0.338f * h / std::min(w,h));
    const auto projection = XMMatrixPerspectiveFovRH(fov, w/h, 0.1f, 16);
    const auto light = XMVector3Normalize(XMVectorSet(-0.58f,0.86f,0.68f,0));
    const auto shadow = XMMatrixLookAtRH(light*3.f, XMVectorZero(), up) *
                        XMMatrixOrthographicRH(2.1f,2.1f,0.5f,5.f);
    Frame frame{};
    XMStoreFloat4x4(&frame.world, world);
    XMStoreFloat4x4(&frame.viewProjection, view * projection);
    XMStoreFloat4x4(&frame.lightProjection, shadow);
    XMStoreFloat4(&frame.eye, eye);
    XMStoreFloat4(&frame.key, light);
    frame.key.w = settings.light;
    frame.viewport = {w,h,std::min(w,h),1.f/shadowSize};
    frame.overrides = {settings.metallic,settings.roughness,0,0};
    ctx->UpdateSubresource(frame_.Get(), 0, nullptr, &frame, 0, 0);
    ctx->VSSetConstantBuffers(0, 1, frame_.GetAddressOf());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->IASetInputLayout(layout_.Get());
    constexpr UINT stride = sizeof(MeshVertex), offset = 0;
    ctx->IASetVertexBuffers(0, 1, vertices_.GetAddressOf(), &stride, &offset);
    ctx->IASetIndexBuffer(indices_.Get(), DXGI_FORMAT_R32_UINT, 0);

    // Render all opaque casters in one indexed draw, then reuse the depth as input.
    const D3D11_VIEWPORT lightViewport{0,0,shadowSize,shadowSize,0,1};
    ctx->RSSetViewports(1, &lightViewport);
    ctx->RSSetState(caster_.Get());
    ctx->OMSetRenderTargets(0, nullptr, shadowDepth_.Get());
    ctx->ClearDepthStencilView(shadowDepth_.Get(), D3D11_CLEAR_DEPTH, 1, 0);
    ctx->VSSetShader(shadowVS_.Get(), nullptr, 0);
    ctx->PSSetShader(nullptr, nullptr, 0);
    ctx->DrawIndexed(indexCount_, 0, 0);

    renderer.begin(size);
    ctx->VSSetShader(modelVS_.Get(), nullptr, 0);
    ctx->PSSetShader(modelPS_.Get(), nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, frame_.GetAddressOf());
    ctx->PSSetConstantBuffers(1, 1, surface_.GetAddressOf());
    ctx->PSSetSamplers(0, 1, materialSampler_.GetAddressOf());
    ctx->PSSetSamplers(1, 1, shadowSampler_.GetAddressOf());
    ctx->PSSetShaderResources(Material::count, 1, shadowView_.GetAddressOf());
    for (const auto& draw : draws_) {
        const auto& m = draw.part.material;
        const float bump = m.maps[Material::normal] < 0 ? 0.f : m.normalScale;
        const Surface data{m.baseColor,m.metallic,m.emission,m.roughness,{bump,m.occlusionStrength,0,0}};
        ctx->UpdateSubresource(surface_.Get(), 0, nullptr, &data, 0, 0);
        ctx->RSSetState(m.doubleSided ? twoSided_.Get() : solid_.Get());
        ID3D11ShaderResourceView* views[Material::count]{};
        for (int i = 0; i < Material::count; ++i) views[i] = draw.textures[i].Get();
        ctx->PSSetShaderResources(0, Material::count, views);
        ctx->DrawIndexed(draw.part.indexCount, draw.part.firstIndex, 0);
    }
    ID3D11ShaderResourceView* empty[Material::count + 1]{};
    ctx->PSSetShaderResources(0, std::size(empty), empty);
    ctx->RSSetState(nullptr);
    ctx->IASetInputLayout(nullptr);
    ctx->VSSetShader(studioVS_.Get(), nullptr, 0);
    ctx->PSSetShader(studioPS_.Get(), nullptr, 0);
    ctx->Draw(3,0);
}

} // namespace singularity
