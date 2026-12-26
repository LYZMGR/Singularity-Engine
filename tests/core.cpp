#include "options.hpp"

#include <singularity/diagnostics.hpp>
#include <singularity/frame_clock.hpp>

#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void testClock() {
    using namespace std::chrono_literals;
    using singularity::FrameClock;
    const FrameClock::Clock::time_point start{};
    FrameClock real;
    require(real.advance(start) == 0 && real.frame() == 1, "bad initial frame");
    require(std::abs(real.advance(start + 25ms) - 0.025) < 1e-12, "wrong wall time");
    real.pause();
    require(std::abs(real.advance(start + 1h) - 0.025) < 1e-12, "pause counted as animation");
    require(std::abs(real.advance(start + 2h) - 0.125) < 1e-12, "stall was not clamped");

    FrameClock fixed(1.0 / 60.0);
    for (int index = 0; index <= 120; ++index) {
        fixed.pause();
        const auto seconds = fixed.advance(start + index * 1h);
        require(std::abs(seconds - index / 60.0) < 1e-12, "fixed step used wall time");
    }
    require(fixed.frame() == 121, "wrong frame count");
}

void testOptions() {
    const auto defaults = sandbox::parse({});
    require(!defaults.warp && !defaults.frames && !defaults.fixedStep && !defaults.cube &&
            defaults.model.empty() && defaults.post.toneMap && defaults.studio.metallic < 0, "wrong default mode");
    const std::wstring_view args[]{
        L"--capture", L"12", L"截图 2.png", L"--driver", L"warp", L"--frames", L"12",
        L"--size", L"720", L"480", L"--fixed-dt", L"0.05", L"--capture", L"1", L"a.PNG",
        L"--log", L"记录.log"};
    const auto options = sandbox::parse(args);
    require(options.warp && options.frames == 12u && options.fixedStep == 0.05, "wrong timing/driver");
    require(options.width == 720 && options.height == 480, "wrong client size");
    require(options.captures.size() == 2 && options.captures.at(12) == L"截图 2.png" &&
                options.log == L"记录.log", "wrong Unicode outputs");
    const std::wstring_view studioArgs[]{
        L"--model", L"模型 1.GLB", L"--light", L"8", L"--roughness", L"0.2", L"--metallic", L"0",
        L"--exposure", L"-1.25", L"--bloom", L"0", L"--tonemap", L"off"};
    const auto view = sandbox::parse(studioArgs);
    require(view.model == L"模型 1.GLB" && view.studio.light == 8 && view.studio.roughness == 0.2f &&
            view.studio.metallic == 0, "wrong PBR options");
    require(view.post.exposure == -1.25f && view.post.bloom == 0 && !view.post.toneMap, "wrong post options");

    const auto reject = [](std::initializer_list<std::wstring_view> input) {
        try {
            sandbox::parse(input);
        } catch (const std::invalid_argument&) {
            return;
        }
        throw std::runtime_error("accepted invalid arguments");
    };
    reject({L"--unknown"});
    reject({L"--frames"});
    reject({L"--frames", L"0"});
    reject({L"--frames", L"-1"});
    reject({L"--frames", L"4294967296"});
    reject({L"--frames", L"1x"});
    reject({L"--frames", L"1", L"--frames", L"2"});
    reject({L"--fixed-dt", L"nan"});
    reject({L"--fixed-dt", L"inf"});
    reject({L"--fixed-dt", L"0"});
    reject({L"--fixed-dt", L"2"});
    reject({L"--driver", L"unknown"});
    reject({L"--size", L"0", L"1"});
    reject({L"--size", L"16385", L"720"});
    reject({L"--log", L"source.cpp"});
    reject({L"--capture", L"0", L"a.png"});
    reject({L"--capture", L"1", L"--log"});
    reject({L"--capture", L"1", L"a.bmp"});
    reject({L"--capture", L"2", L"a.png", L"--frames", L"1"});
    reject({L"--capture", L"1", L"a.png", L"--capture", L"1", L"b.png"});
    reject({L"--capture", L"1", L"a.png", L"--capture", L"2", L".\\A.png"});
    reject({L"--model"});
    reject({L"--model", L"sandbox.log"});
    reject({L"--model", L"mesh.glb", L"--cube"});
    reject({L"--cube", L"--light", L"0"});
    reject({L"--exposure", L"-6.01"});
    reject({L"--exposure", L"nan"});
    reject({L"--metallic", L"1.1"});
    reject({L"--roughness", L"-1"});
    reject({L"--light", L"9"});
    reject({L"--tonemap", L"unknown"});
    reject({L"--bloom", L"2.01"});
}

void testDiagnostics() {
    require(singularity::utf8(L"奇点") == "奇点", "incorrect UTF-8");
    singularity::checkHr(1, "S_FALSE");
    try {
        singularity::checkHr(static_cast<long>(0x80070057), "bad call");
    } catch (const std::runtime_error& e) {
        require(std::string_view(e.what()).starts_with("bad call failed (0x80070057)"), "lost HRESULT");
        return;
    }
    throw std::runtime_error("failed HRESULT was ignored");
}

} // namespace

int main() {
    try {
        testClock();
        testOptions();
        testDiagnostics();
        std::cout << "Passed time, options and diagnostic checks\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
