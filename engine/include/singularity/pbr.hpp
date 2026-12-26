#pragma once

#include <singularity/model.hpp>
#include <singularity/renderer.hpp>

namespace singularity {

struct StudioSettings {
    float yaw = 0;
    float pitch = 0;
    float light = 1;
    // A negative override preserves the per-material value.
    float metallic = -1;
    float roughness = -1;
};

// Owns uploaded mesh, material views and studio lighting. The CPU Model can be discarded.
class PbrStudio {
public:
    PbrStudio(ID3D11Device* device, const Model& model);
    void render(Renderer& renderer, Extent size, const StudioSettings& settings) const;

private:
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    struct Draw {
        MeshPart part;
        std::array<Ptr<ID3D11ShaderResourceView>, Material::count> textures;
    };
    DirectX::XMFLOAT4X4 normalize_;
    std::vector<Draw> draws_;
    UINT indexCount_;
    Ptr<ID3D11Buffer> vertices_, indices_, frame_, surface_;
    Ptr<ID3D11VertexShader> modelVS_, studioVS_, shadowVS_;
    Ptr<ID3D11PixelShader> modelPS_, studioPS_;
    Ptr<ID3D11InputLayout> layout_;
    Ptr<ID3D11RasterizerState> solid_, twoSided_, caster_;
    Ptr<ID3D11DepthStencilView> shadowDepth_;
    Ptr<ID3D11ShaderResourceView> shadowView_;
    Ptr<ID3D11SamplerState> shadowSampler_, materialSampler_;
};

} // namespace singularity
