#pragma once

#include <singularity/diagnostics.hpp>
#include <singularity/window.hpp>

#include <d3d11.h>
#include <dxgi1_2.h>
#include <memory>
#include <wrl/client.h>

namespace singularity {

enum class Driver { hardware, warp };

struct PostSettings {
    float exposure = -0.35f;
    float bloom = 0.24f;
    bool toneMap = true;
};

class PostProcess;

class Renderer {
public:
    Renderer(HWND window, Driver driver, Log& log, bool hdr = false);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    ID3D11Device* device() const { return device_.Get(); }
    ID3D11DeviceContext* context() const { return context_.Get(); }
    void begin(Extent size);
    void present(const std::filesystem::path* capture = nullptr, PostSettings settings = {});
    // Call after scene objects are gone to check the debug layer for leaked resources.
    void shutdown();

private:
    void createDevice(Driver driver);
    void releaseTargets();
    void releaseResources();
    void resize(Extent size);

    Log& log_;
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swap_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> backBuffer_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> multisampled_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> color_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> display_;
    std::unique_ptr<PostProcess> post_;
    DXGI_FORMAT renderFormat_ = DXGI_FORMAT_B8G8R8A8_UNORM;
    Extent size_{};
    unsigned samples_ = 1;
};

} // namespace singularity
