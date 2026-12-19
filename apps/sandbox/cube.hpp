#pragma once

#include <singularity/renderer.hpp>

namespace sandbox {

class Cube {
public:
    explicit Cube(ID3D11Device* device);
    void draw(ID3D11DeviceContext* context, singularity::Extent size, double seconds) const;

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex_, backgroundVertex_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel_, backgroundPixel_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices_, indices_, constants_;
    UINT indexCount_{};
};

} // namespace sandbox
