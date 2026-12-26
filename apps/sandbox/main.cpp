#include "cube.hpp"
#include "options.hpp"
#include "viewer.hpp"

#include <singularity/frame_clock.hpp>

#include <format>
#include <iostream>
#include <vector>

namespace {

using namespace singularity;

class ComApartment {
public:
    ComApartment() { checkHr(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "CoInitializeEx"); }
    ~ComApartment() { CoUninitialize(); }
};

std::filesystem::path samplePath() {
    std::wstring name(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
    if (!length || length >= name.size()) throw std::runtime_error("Cannot locate sandbox.exe");
    name.resize(length);
    return std::filesystem::path(name).parent_path() / "assets" / "orbit.glb";
}

void renderLoop(const sandbox::Options& options, Log& log, Window& window, Renderer& renderer,
                std::optional<Model> model) {
    std::optional<sandbox::Cube> cube;
    std::optional<sandbox::Viewer> viewer;
    if (model) {
        viewer.emplace(renderer.device(), *model, options, log);
        model.reset();
    } else {
        cube.emplace(renderer.device());
    }
    log.write("HLSL compiled model=5_0");
    FrameClock clock(options.fixedStep);
    auto capture = options.captures.begin();
    Extent previous{};
    bool paused = false;
    ShowWindow(window.handle(), SW_SHOWNOACTIVATE);

    while (window.poll()) {
        const auto size = window.clientSize();
        if (!size.width || !size.height) {
            if (!paused) {
                log.write(std::format("paused frames={}", clock.frame()));
                clock.pause();
                paused = true;
            }
            Window::wait();
            continue;
        }
        if (paused) {
            log.write(std::format("resumed frames={}", clock.frame()));
        }
        const auto seconds = clock.advance();
        if (viewer) {
            viewer->draw(renderer, window, size, seconds);
        } else {
            renderer.begin(size);
            cube->draw(renderer.context(), size, seconds);
        }
        const std::filesystem::path* output = nullptr;
        if (capture != options.captures.end() && capture->first == clock.frame()) {
            log.write(std::format("capture frame={} seconds={:.9f} path={}",
                                  clock.frame(), seconds, utf8(capture->second.native())));
            output = &capture->second;
            ++capture;
        }
        renderer.present(output, viewer ? viewer->post() : options.post);
        if (paused || size != previous) {
            log.write(std::format("presented frame={} pixels={}x{}", clock.frame(), size.width, size.height));
        }
        paused = false;
        previous = size;
        if (options.frames && clock.frame() == *options.frames) {
            break;
        }
    }
    const bool reached = options.frames && clock.frame() == *options.frames;
    log.write(std::format("stop reason={} frames={}", reached ? "limit" : "close", clock.frame()));
    if ((options.frames && !reached) || capture != options.captures.end()) {
        throw std::runtime_error("Window closed before completing the requested frames");
    }
}

void run(const sandbox::Options& options, Log& log) {
    std::optional<Model> model;
    if (!options.cube) {
        model = sandbox::readModel(options.model, log);
    }
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
        log.write(std::format("SetProcessDpiAwarenessContext Win32 error={}", GetLastError()));
    }
    ComApartment com;
    const auto* title = options.cube || options.frames ? L"SINGULARITY ENGINE  |  D3D11 Sandbox" :
        L"SINGULARITY ENGINE  |  Space Pause   \u2190\u2192 Turn   W/S Tilt   \u2191\u2193 EV   B Bloom   T Tone   R Reset   F5 Reload";
    Window window(title, {options.width, options.height});
    Renderer renderer(window.handle(), options.warp ? Driver::warp : Driver::hardware, log, !options.cube);
    try {
        renderLoop(options, log, window, renderer, std::move(model));
    } catch (...) {
        try {
            renderer.shutdown();
        } catch (const std::exception& error) {
            log.write(error.what());
        }
        throw;
    }
    renderer.shutdown();
}

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    singularity::Log log;
    sandbox::Options options;
    try {
        const std::vector<std::wstring_view> args(argv + 1, argv + argc);
        if (args.size() == 1 && args.front() == L"--help") {
            std::cout << sandbox::usage << '\n';
            return 0;
        }
        options = sandbox::parse(args);
    } catch (const std::invalid_argument& error) {
        std::cerr << "Argument error: " << error.what() << '\n' << sandbox::usage << '\n';
        return 2;
    }
    try {
        log.open(options.log);
        if (!options.cube && options.model.empty()) options.model = samplePath();
        log.write(std::format("Singularity Engine build={} x64 fixed_dt={} frames={}",
                              SINGULARITY_CONFIG, options.fixedStep.value_or(0), options.frames.value_or(0)));
        run(options, log);
        log.write("exit code=0");
        return 0;
    } catch (const std::exception& error) {
        log.write(std::format("error={} exit code=1", error.what()));
        return 1;
    }
}
