#include <singularity/renderer.hpp>
#include "capture.hpp"
#include "post.hpp"

#include <d3d11sdklayers.h>
#include <dxgi1_6.h>

#include <format>
#include <stdexcept>
#include <vector>

namespace singularity {

using Microsoft::WRL::ComPtr;

namespace {
constexpr auto colorFormat = DXGI_FORMAT_B8G8R8A8_UNORM;
constexpr auto depthFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
}

void Renderer::createDevice(Driver driver) {
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif
    const auto create = [&](IDXGIAdapter* adapter, D3D_DRIVER_TYPE type) {
        auto attempt = [&] {
            constexpr D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
            return D3D11CreateDevice(adapter, type, nullptr, flags, &level, 1, D3D11_SDK_VERSION,
                                     device_.ReleaseAndGetAddressOf(), nullptr, context_.ReleaseAndGetAddressOf());
        };
        HRESULT hr = attempt();
        if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING && (flags & D3D11_CREATE_DEVICE_DEBUG)) {
            log_.write("D3D11 debug layer unavailable, retrying without it");
            flags &= ~D3D11_CREATE_DEVICE_DEBUG;
            hr = attempt();
        }
        return hr;
    };

    if (driver == Driver::warp) {
        checkHr(create(nullptr, D3D_DRIVER_TYPE_WARP), "D3D11CreateDevice WARP");
    } else {
        ComPtr<IDXGIFactory1> factory;
        checkHr(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1");
        ComPtr<IDXGIFactory6> preferred;
        factory.As(&preferred);
        for (UINT i = 0; ; ++i) {
            ComPtr<IDXGIAdapter1> adapter;
            const auto hr = preferred
                ? preferred->EnumAdapterByGpuPreference(i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                        IID_PPV_ARGS(&adapter))
                : factory->EnumAdapters1(i, &adapter);
            if (hr == DXGI_ERROR_NOT_FOUND) {
                break;
            }
            checkHr(hr, "Enumerate DXGI adapter");
            DXGI_ADAPTER_DESC1 info{};
            checkHr(adapter->GetDesc1(&info), "Get DXGI adapter description");
            if (info.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
                continue;
            }
            const auto result = create(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN);
            if (SUCCEEDED(result)) {
                break;
            }
            log_.write(std::format("Rejected adapter={} HRESULT=0x{:08X}", utf8(info.Description),
                                   static_cast<unsigned long>(result)));
        }
        if (!device_) {
            throw std::runtime_error("No D3D11 hardware device available. Try --driver warp for software tests.");
        }
    }
    log_.write(std::format("D3D11 driver={} feature=11_0 debug_layer={}",
                           driver == Driver::warp ? "warp" : "hardware",
                           (flags & D3D11_CREATE_DEVICE_DEBUG) ? "on" : "off"));
}

Renderer::Renderer(HWND window, Driver driver, Log& log, bool hdr) : log_(log) {
    createDevice(driver);
    ComPtr<IDXGIDevice> dxgi;
    checkHr(device_.As(&dxgi), "Query IDXGIDevice");
    ComPtr<IDXGIAdapter> adapter;
    checkHr(dxgi->GetAdapter(&adapter), "Get device adapter");
    DXGI_ADAPTER_DESC info{};
    checkHr(adapter->GetDesc(&info), "Get actual adapter description");
    log_.write(std::format("adapter={} vendor=0x{:04X} device=0x{:04X}", utf8(info.Description),
                           info.VendorId, info.DeviceId));

    ComPtr<IDXGIFactory2> factory;
    checkHr(adapter->GetParent(IID_PPV_ARGS(&factory)), "Get swap chain factory");
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Format = colorFormat;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    checkHr(factory->CreateSwapChainForHwnd(device_.Get(), window, &desc, nullptr, nullptr, &swap_),
            "CreateSwapChainForHwnd");
    checkHr(factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER), "Disable fullscreen shortcut");

    if (hdr) {
        post_ = std::make_unique<PostProcess>(device_.Get());
        renderFormat_ = PostProcess::format;
    }
    UINT colorLevels{}, depthLevels{};
    if (SUCCEEDED(device_->CheckMultisampleQualityLevels(renderFormat_, 4, &colorLevels)) && colorLevels &&
        SUCCEEDED(device_->CheckMultisampleQualityLevels(depthFormat, 4, &depthLevels)) && depthLevels) {
        samples_ = 4;
    }
    log_.write(std::format("swap=flip_discard buffers=2 color=BGRA8 depth=D24S8 samples={} vsync=1", samples_));
    if (hdr) log_.write("scene=RGBA16F output=sRGB");
}

Renderer::~Renderer() {
    releaseResources();
}

void Renderer::releaseResources() {
    if (!context_) {
        return;
    }
    context_->ClearState();
    releaseTargets();
    post_.reset();
    swap_.Reset();
    context_->Flush();
    context_.Reset();
}

void Renderer::releaseTargets() {
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    depth_.Reset();
    color_.Reset();
    display_.Reset();
    multisampled_.Reset();
    backBuffer_.Reset();
}

void Renderer::resize(Extent size) {
    releaseTargets();
    checkHr(swap_->ResizeBuffers(0, size.width, size.height, DXGI_FORMAT_UNKNOWN, 0), "ResizeBuffers");
    checkHr(swap_->GetBuffer(0, IID_PPV_ARGS(&backBuffer_)), "Get back buffer");
    auto* target = backBuffer_.Get();
    if (post_) {
        post_->resize(device_.Get(), size);
        target = post_->scene();
        checkHr(device_->CreateRenderTargetView(backBuffer_.Get(), nullptr, &display_), "Create display view");
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = size.width;
    desc.Height = size.height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.SampleDesc.Count = samples_;
    desc.Usage = D3D11_USAGE_DEFAULT;
    if (samples_ > 1) {
        desc.Format = renderFormat_;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        checkHr(device_->CreateTexture2D(&desc, nullptr, &multisampled_), "Create MSAA color texture");
    }
    checkHr(device_->CreateRenderTargetView(multisampled_ ? multisampled_.Get() : target,
                                             nullptr, &color_), "Create color view");
    desc.Format = depthFormat;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depthTexture;
    checkHr(device_->CreateTexture2D(&desc, nullptr, &depthTexture), "Create depth texture");
    checkHr(device_->CreateDepthStencilView(depthTexture.Get(), nullptr, &depth_), "Create depth view");
    size_ = size;
    log_.write(std::format("targets pixels={}x{}", size.width, size.height));
}

void Renderer::begin(Extent size) {
    if (size.width == 0 || size.height == 0) {
        throw std::invalid_argument("Cannot render a zero-sized frame");
    }
    if (size != size_) {
        resize(size);
    }
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(size.width), static_cast<float>(size.height), 0, 1};
    context_->RSSetViewports(1, &viewport);
    context_->OMSetRenderTargets(1, color_.GetAddressOf(), depth_.Get());
    constexpr float clear[]{0.02f, 0.04f, 0.08f, 1.0f};
    context_->ClearRenderTargetView(color_.Get(), clear);
    context_->ClearDepthStencilView(depth_.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
}

void Renderer::present(const std::filesystem::path* capture, PostSettings settings) {
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    if (multisampled_) {
        context_->ResolveSubresource(post_ ? post_->scene() : backBuffer_.Get(), 0,
                                     multisampled_.Get(), 0, renderFormat_);
    }
    if (post_) post_->draw(context_.Get(), display_.Get(), settings);
    if (capture) {
        savePng(device_.Get(), context_.Get(), backBuffer_.Get(), *capture);
    }
    const HRESULT hr = swap_->Present(1, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        checkHr(device_->GetDeviceRemovedReason(), "D3D11 device lost during Present");
    }
    checkHr(hr, "Present");
    if (hr == DXGI_STATUS_OCCLUDED) {
        Sleep(50);
    }
}

void Renderer::shutdown() {
    releaseResources();
    ComPtr<ID3D11InfoQueue> queue;
    if (FAILED(device_.As(&queue))) {
        return;
    }
    ComPtr<ID3D11Debug> debug;
    checkHr(device_.As(&debug), "Get D3D11 debug layer");
    const auto firstLive = queue->GetNumStoredMessagesAllowedByRetrievalFilter();
    checkHr(debug->ReportLiveDeviceObjects(D3D11_RLDO_DETAIL | D3D11_RLDO_IGNORE_INTERNAL),
            "Report live D3D11 objects");
    if (queue->GetNumMessagesDiscardedByMessageCountLimit() != 0) {
        throw std::runtime_error("D3D11 diagnostic queue overflowed, validation incomplete");
    }
    unsigned errors = 0;
    const auto count = queue->GetNumStoredMessagesAllowedByRetrievalFilter();
    for (UINT64 index = 0; index < count; ++index) {
        SIZE_T bytes{};
        checkHr(queue->GetMessage(index, nullptr, &bytes), "Get debug message size");
        std::vector<std::byte> storage(bytes);
        auto* msg = reinterpret_cast<D3D11_MESSAGE*>(storage.data());
        checkHr(queue->GetMessage(index, msg, &bytes), "Read D3D11 debug message");
        // The reporting device itself is still referenced by this method.
        if (index >= firstLive && (msg->ID == D3D11_MESSAGE_ID_LIVE_DEVICE ||
                                   msg->ID == D3D11_MESSAGE_ID_LIVE_DEVICE_WIN7)) {
            continue;
        }
        if (index >= firstLive || msg->Severity <= D3D11_MESSAGE_SEVERITY_WARNING) {
            log_.write(std::format("D3D11 message={} {}", static_cast<int>(msg->ID), msg->pDescription));
            ++errors;
        }
    }
    if (errors) {
        throw std::runtime_error("D3D11 debug layer reported errors, warnings or live resources");
    }
    log_.write("D3D11 validation clean live_resources=0");
}

} // namespace singularity
