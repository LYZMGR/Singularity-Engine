#include <singularity/diagnostics.hpp>

#include <Windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace fixture {

// Encode a radial optical test pattern into the GLB, with detail across several mip levels.
std::vector<std::uint8_t> lensPattern() {
    using Microsoft::WRL::ComPtr;
    using singularity::checkHr;
    constexpr UINT side = 512;
    std::vector<BYTE> pixels(side*side*4);
    for (UINT y = 0; y < side; ++y) {
        for (UINT x = 0; x < side; ++x) {
            const float u = (2.f*x+1)/side-1, v = (2.f*y+1)/side-1;
            const float r = std::sqrt(u*u + v*v);
            const float angle = std::atan2(v,u);
            const auto ring = [&](float radius, float width) {
                const float d = (r-radius)/width;
                return std::exp(-d*d);
            };
            const float facets = 0.5f+0.5f*std::cos(48*angle + 7*r);
            const float iris = ring(0.52f,0.15f)*(0.3f+0.5f*facets+0.2f*std::cos(168*angle));
            const float lines = ring(0.32f,0.011f) + 0.48f*ring(0.69f,0.006f) +
                                0.7f*ring(0.74f,0.028f)*std::pow(std::abs(std::cos(angle*36)), 8.f);
            const float glow = ring(0,0.042f) + 0.36f*ring(0,0.14f);
            const auto channel = [](float c) { return static_cast<BYTE>(std::clamp(c,0.f,255.f)); };
            auto* p = &pixels[4*(x+side*y)];
            p[0] = channel(27+172*iris+204*lines+255*glow);
            p[1] = channel(12+92*iris+202*lines+254*glow);
            p[2] = channel(5+21*iris+94*lines+180*glow);
            p[3] = 255;
        }
    }
    ComPtr<IStream> stream;
    checkHr(CreateStreamOnHGlobal(nullptr, TRUE, &stream), "Create in-memory PNG stream");
    ComPtr<IWICImagingFactory> factory;
    checkHr(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)),
            "Create WIC encoder factory");
    ComPtr<IWICBitmapEncoder> encoder;
    checkHr(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "Create lens encoder");
    checkHr(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Initialize lens encoder");
    ComPtr<IWICBitmapFrameEncode> frame;
    checkHr(encoder->CreateNewFrame(&frame, nullptr), "Create lens frame");
    checkHr(frame->Initialize(nullptr), "Initialize lens frame");
    checkHr(frame->SetSize(side, side), "Set lens size");
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
    checkHr(frame->SetPixelFormat(&format), "Set lens format");
    if (format != GUID_WICPixelFormat32bppBGRA) throw std::runtime_error("Expected BGRA8 PNG");
    checkHr(frame->WritePixels(side, side*4, side*side*4, pixels.data()), "Write lens");
    checkHr(frame->Commit(), "Commit lens frame");
    checkHr(encoder->Commit(), "Commit lens PNG");
    STATSTG stat{};
    checkHr(stream->Stat(&stat, STATFLAG_NONAME), "Read PNG size");
    pixels.resize(stat.cbSize.LowPart);
    checkHr(stream->Seek({}, STREAM_SEEK_SET, nullptr), "Rewind PNG");
    ULONG count{};
    checkHr(stream->Read(pixels.data(), stat.cbSize.LowPart, &count), "Read lens PNG");
    if (count != pixels.size()) throw std::runtime_error("Incomplete PNG");
    return pixels;
}

} // namespace fixture
