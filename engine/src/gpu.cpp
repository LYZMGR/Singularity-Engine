#include <singularity/gpu.hpp>
#include <singularity/diagnostics.hpp>

#include <d3dcompiler.h>
#include <stdexcept>

namespace singularity {

using Microsoft::WRL::ComPtr;

ComPtr<ID3DBlob> compileShader(ShaderSource source, const char* entry, const char* profile) {
    UINT flags = D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_WARNINGS_ARE_ERRORS;
#ifdef _DEBUG
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    flags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif
    ComPtr<ID3DBlob> code, errors;
    const auto result = D3DCompile(source.text.data(), source.text.size(), source.name, nullptr, nullptr,
                                   entry, profile, flags, 0, &code, &errors);
    if (FAILED(result) && errors) {
        throw std::runtime_error(static_cast<const char*>(errors->GetBufferPointer()));
    }
    checkHr(result, entry);
    return code;
}

ComPtr<ID3D11PixelShader> makePixelShader(ID3D11Device* device, ShaderSource source, const char* entry) {
    const auto code = compileShader(source, entry, "ps_5_0");
    ComPtr<ID3D11PixelShader> shader;
    checkHr(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader), entry);
    return shader;
}

ComPtr<ID3D11VertexShader> makeVertexShader(ID3D11Device* device, ID3DBlob* code) {
    ComPtr<ID3D11VertexShader> shader;
    checkHr(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader),
            "CreateVertexShader");
    return shader;
}

ComPtr<ID3D11Buffer> makeBuffer(ID3D11Device* device, UINT bind, size_t bytes, const void* data) {
    if (!bytes || bytes > UINT_MAX) throw std::invalid_argument("Invalid buffer size");
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(bytes);
    desc.BindFlags = bind;
    desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    const D3D11_SUBRESOURCE_DATA initial{data, 0, 0};
    ComPtr<ID3D11Buffer> buffer;
    checkHr(device->CreateBuffer(&desc, data ? &initial : nullptr, &buffer), "CreateBuffer");
    return buffer;
}

} // namespace singularity
