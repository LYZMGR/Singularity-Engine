#pragma once

#include <singularity/renderer.hpp>

namespace singularity {

class PostProcess {
public:
    static constexpr auto format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    explicit PostProcess(ID3D11Device* device);
    void resize(ID3D11Device* device, Extent size);
    ID3D11Texture2D* scene() const { return scene_.Get(); }
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* output, PostSettings settings);

private:
    struct Target {
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    };
    Microsoft::WRL::ComPtr<ID3D11VertexShader> screen_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> extract_, blur_, composite_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> clamp_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> scene_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> sceneView_;
    Target bloom_[2];
    Extent size_{}, small_{};
};

} // namespace singularity
