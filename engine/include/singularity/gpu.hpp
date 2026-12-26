#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include <string_view>

namespace singularity {

struct ShaderSource {
    const char* name;
    std::string_view text;
};

Microsoft::WRL::ComPtr<ID3DBlob> compileShader(ShaderSource source, const char* entry, const char* profile);
Microsoft::WRL::ComPtr<ID3D11PixelShader> makePixelShader(ID3D11Device* device, ShaderSource source,
                                                         const char* entry);
Microsoft::WRL::ComPtr<ID3D11VertexShader> makeVertexShader(ID3D11Device* device, ID3DBlob* code);
Microsoft::WRL::ComPtr<ID3D11Buffer> makeBuffer(ID3D11Device* device, UINT bind, size_t bytes,
                                               const void* data = nullptr);

} // namespace singularity
