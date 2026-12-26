#include "options.hpp"

#include <singularity/diagnostics.hpp>

#include <charconv>
#include <cmath>
#include <set>
#include <stdexcept>

namespace sandbox {
namespace {

using singularity::utf8;
using std::invalid_argument;
using std::wstring_view;

template<class T>
T numberIn(wstring_view value, wstring_view option, T low, T high) {
    const auto text = utf8(value);
    T number{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, number);
    if (result.ec != std::errc{} || result.ptr != end || number < low || number > high || !std::isfinite(number)) {
        throw invalid_argument("Invalid value for " + utf8(option) + " " + text);
    }
    return number;
}

std::filesystem::path typedPath(wstring_view value, const wchar_t* extension) {
    std::filesystem::path path(value);
    if (_wcsicmp(path.extension().c_str(), extension) != 0) {
        throw invalid_argument("Expected a " + utf8(extension) + " path, got " + utf8(value));
    }
    return path;
}

} // namespace

Options parse(std::span<const wstring_view> args) {
    Options options;
    std::set<wstring_view> seen;
    bool studioOption = false;
    const auto pathLess = [](const std::wstring& a, const std::wstring& b) {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    };
    std::set<std::wstring, decltype(pathLess)> paths;
    while (!args.empty()) {
        const auto key = args.front();
        args = args.subspan(1);
        if (key != L"--capture" && !seen.insert(key).second) {
            throw invalid_argument("Duplicate option " + utf8(key));
        }
        const auto take = [&]() {
            if (args.empty() || args.front().empty() || args.front().starts_with(L"--")) {
                throw invalid_argument("Missing value for " + utf8(key));
            }
            const auto value = args.front();
            args = args.subspan(1);
            return value;
        };
        const auto frameNumber = [&]() { return numberIn(take(), key, 1u, UINT32_MAX); };
        if (key == L"--cube") {
            options.cube = true;
        } else if (key == L"--frames") {
            options.frames = frameNumber();
        } else if (key == L"--fixed-dt") {
            options.fixedStep = numberIn(take(), key, 0.0, 1.0);
            if (*options.fixedStep == 0) throw invalid_argument("--fixed-dt must be positive");
        } else if (key == L"--size") {
            options.width = numberIn(take(), key, 64u, 16384u);
            options.height = numberIn(take(), key, 64u, 16384u);
        } else if (key == L"--driver") {
            const auto value = take();
            if (value != L"hardware" && value != L"warp") {
                throw invalid_argument("Expected --driver hardware or warp");
            }
            options.warp = value == L"warp";
        } else if (key == L"--log") {
            options.log = typedPath(take(), L".log");
        } else if (key == L"--capture") {
            const auto frame = frameNumber();
            const auto path = typedPath(take(), L".png");
            std::error_code error;
            const auto absolute = std::filesystem::absolute(path, error);
            if (error || !paths.insert(absolute.lexically_normal().native()).second) {
                throw invalid_argument("Invalid or duplicate capture path " + utf8(path.native()));
            }
            if (!options.captures.emplace(frame, path).second) {
                throw invalid_argument("Duplicate capture frame");
            }
        } else {
            studioOption = true;
            if (key == L"--model") {
                options.model = typedPath(take(), L".glb");
            } else if (key == L"--metallic") {
                options.studio.metallic = numberIn(take(), key, 0.f, 1.f);
            } else if (key == L"--roughness") {
                options.studio.roughness = numberIn(take(), key, 0.f, 1.f);
            } else if (key == L"--light") {
                options.studio.light = numberIn(take(), key, 0.f, 8.f);
            } else if (key == L"--exposure") {
                options.post.exposure = numberIn(take(), key, -6.f, 6.f);
            } else if (key == L"--bloom") {
                options.post.bloom = numberIn(take(), key, 0.f, 2.f);
            } else if (key == L"--tonemap") {
                const auto mode = take();
                if (mode != L"aces" && mode != L"off") throw invalid_argument("Expected --tonemap aces or off");
                options.post.toneMap = mode == L"aces";
            } else {
                throw invalid_argument("Unknown option " + utf8(key));
            }
        }
    }
    if (options.cube && studioOption) throw invalid_argument("--cube cannot use model or PBR options");
    if (options.frames && !options.captures.empty() && options.captures.rbegin()->first > *options.frames) {
        throw invalid_argument("--capture frame exceeds --frames");
    }
    return options;
}

} // namespace sandbox
