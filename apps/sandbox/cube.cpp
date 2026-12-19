#include "cube.hpp"
#include "cube_shader.hpp"

#include <DirectXMath.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace sandbox {
namespace {

using namespace DirectX;
using Microsoft::WRL::ComPtr;
using singularity::checkHr;

struct Vertex {
    XMFLOAT3 position, normal, color;
    XMFLOAT2 uv;
};

struct Constants {
    XMFLOAT4X4 transform, world;
    XMFLOAT4 eye, viewport;
};
static_assert(sizeof(Constants) % 16 == 0);

struct Face {
    XMFLOAT3 normal, right, up, color;
};

// Project six grids onto a rounded box. Separate face vertices keep the six colors sharp.
void makeCube(std::vector<Vertex>& vertices, std::vector<std::uint16_t>& indices) {
    constexpr Face faces[]{
        {{0, 0,-1}, { 1, 0, 0}, {0, 1, 0}, {0.19f, 0.47f, 1.00f}},
        {{1, 0, 0}, { 0, 0, 1}, {0, 1, 0}, {1.00f, 0.40f, 0.19f}},
        {{0, 0, 1}, {-1, 0, 0}, {0, 1, 0}, {0.65f, 0.35f, 1.00f}},
        {{-1,0, 0}, { 0, 0,-1}, {0, 1, 0}, {1.00f, 0.72f, 0.13f}},
        {{0, 1, 0}, { 1, 0, 0}, {0, 0, 1}, {0.085f, 0.74f, 0.66f}},
        {{0,-1, 0}, { 1, 0, 0}, {0, 0,-1}, {0.97f, 0.25f, 0.51f}},
    };
    constexpr float inner = 0.92f;
    constexpr float grid[]{-1, -0.98f, -0.96f, -0.94f, -inner, inner, 0.94f, 0.96f, 0.98f, 1};
    constexpr unsigned side = std::size(grid);
    const auto limit = XMVectorReplicate(inner);
    for (const auto& face : faces) {
        const auto first = static_cast<unsigned>(vertices.size());
        for (float v : grid) {
            for (float u : grid) {
                const auto point = XMLoadFloat3(&face.normal) + u * XMLoadFloat3(&face.right)
                                   + v * XMLoadFloat3(&face.up);
                const auto center = XMVectorClamp(point, -limit, limit);
                const auto normal = XMVector3Normalize(point - center);
                Vertex vertex{};
                XMStoreFloat3(&vertex.position, center + (1 - inner) * normal);
                XMStoreFloat3(&vertex.normal, normal);
                vertex.color = face.color;
                vertex.uv = {u, v};
                vertices.push_back(vertex);
            }
        }
        for (unsigned y = 0; y + 1 < side; ++y) {
            for (unsigned x = 0; x + 1 < side; ++x) {
                const auto a = first + y * side + x;
                for (auto index : {a, a + side, a + 1, a + 1, a + side, a + side + 1}) {
                    indices.push_back(static_cast<std::uint16_t>(index));
                }
            }
        }
    }
}

ComPtr<ID3DBlob> compile(const char* entry, const char* profile) {
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS;
#ifdef _DEBUG
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif
    ComPtr<ID3DBlob> code, errors;
    const auto result = D3DCompile(cubeShader, sizeof(cubeShader) - 1, "cube.hlsl", nullptr, nullptr,
                                   entry, profile, flags, 0, &code, &errors);
    if (FAILED(result) && errors) {
        throw std::runtime_error(static_cast<const char*>(errors->GetBufferPointer()));
    }
    checkHr(result, entry);
    return code;
}

ComPtr<ID3D11Buffer> makeBuffer(ID3D11Device* device, UINT usage, size_t bytes, const void* data) {
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(bytes);
    desc.BindFlags = usage;
    desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    const D3D11_SUBRESOURCE_DATA initial{data, 0, 0};
    ComPtr<ID3D11Buffer> buffer;
    checkHr(device->CreateBuffer(&desc, data ? &initial : nullptr, &buffer), "Create cube buffer");
    return buffer;
}

} // namespace

Cube::Cube(ID3D11Device* device) {
    const auto vs = compile("CubeVS", "vs_5_0");
    const auto ps = compile("CubePS", "ps_5_0");
    const auto bgVS = compile("BackgroundVS", "vs_5_0");
    const auto bgPS = compile("BackgroundPS", "ps_5_0");
    checkHr(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertex_),
            "Create CubeVS");
    checkHr(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixel_),
            "Create CubePS");
    checkHr(device->CreateVertexShader(bgVS->GetBufferPointer(), bgVS->GetBufferSize(), nullptr, &backgroundVertex_),
            "Create BackgroundVS");
    checkHr(device->CreatePixelShader(bgPS->GetBufferPointer(), bgPS->GetBufferSize(), nullptr, &backgroundPixel_),
            "Create BackgroundPS");
    constexpr D3D11_INPUT_ELEMENT_DESC layout[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, color), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    checkHr(device->CreateInputLayout(layout, std::size(layout), vs->GetBufferPointer(), vs->GetBufferSize(),
                                      &layout_), "Create cube layout");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    checkHr(device->CreateRasterizerState(&raster, &rasterizer_), "Create cube rasterizer");

    std::vector<Vertex> vertices;
    std::vector<std::uint16_t> indices;
    makeCube(vertices, indices);
    indexCount_ = static_cast<UINT>(indices.size());
    vertices_ = makeBuffer(device, D3D11_BIND_VERTEX_BUFFER, vertices.size() * sizeof(Vertex), vertices.data());
    indices_ = makeBuffer(device, D3D11_BIND_INDEX_BUFFER, indices.size() * sizeof(std::uint16_t), indices.data());
    constants_ = makeBuffer(device, D3D11_BIND_CONSTANT_BUFFER, sizeof(Constants), nullptr);
}

void Cube::draw(ID3D11DeviceContext* context, singularity::Extent size, double seconds) const {
    const float w = static_cast<float>(size.width), h = static_cast<float>(size.height);
    const auto yaw = static_cast<float>(std::fmod(0.62 + 0.46 * seconds, XM_2PI));
    const auto tilt = static_cast<float>(0.09 * std::sin(0.72 * seconds));
    const auto world = XMMatrixRotationY(yaw) * XMMatrixRotationZ(tilt);
    const auto eye = XMVectorSet(0, 2.5f, -5.5f, 1);
    const auto view = XMMatrixLookAtLH(eye, XMVectorSet(0, -0.26f, 0, 1), XMVectorSet(0, 1, 0, 0));
    // Keep the field of view of the shorter axis fixed, including portrait windows.
    const auto fov = 2.0f * std::atan(0.36f * h / std::min(w, h));
    const auto projection = XMMatrixPerspectiveFovLH(fov, w / h, 0.1f, 100.0f);
    Constants data{};
    XMStoreFloat4x4(&data.transform, world * view * projection);
    XMStoreFloat4x4(&data.world, world);
    XMStoreFloat4(&data.eye, eye);
    data.viewport = {w, h, std::min(w, h), 0};
    context->UpdateSubresource(constants_.Get(), 0, nullptr, &data, 0, 0);
    context->VSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context->RSSetState(rasterizer_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetInputLayout(layout_.Get());
    constexpr UINT stride = sizeof(Vertex), offset = 0;
    context->IASetVertexBuffers(0, 1, vertices_.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(indices_.Get(), DXGI_FORMAT_R16_UINT, 0);
    context->VSSetShader(vertex_.Get(), nullptr, 0);
    context->PSSetShader(pixel_.Get(), nullptr, 0);
    context->DrawIndexed(indexCount_, 0, 0);

    // Draw the background last. The default LESS depth test must preserve the cube.
    context->IASetInputLayout(nullptr);
    context->VSSetShader(backgroundVertex_.Get(), nullptr, 0);
    context->PSSetShader(backgroundPixel_.Get(), nullptr, 0);
    context->Draw(3, 0);
}

} // namespace sandbox
