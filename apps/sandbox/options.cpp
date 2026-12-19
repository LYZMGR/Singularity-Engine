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
T positive(wstring_view value, wstring_view option) {
    const auto text = utf8(value);
    T number{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, number);
    if (result.ec != std::errc{} || result.ptr != end || number <= 0 || !std::isfinite(number)) {
        throw invalid_argument("Invalid value for " + utf8(option) + " " + text);
    }
    return number;
}

std::filesystem::path output(wstring_view value, const wchar_t* extension) {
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
        if (key == L"--frames") {
            options.frames = positive<std::uint32_t>(take(), key);
        } else if (key == L"--fixed-dt") {
            options.fixedStep = positive<double>(take(), key);
            if (*options.fixedStep > 1.0) {
                throw invalid_argument("--fixed-dt must not exceed 1 second");
            }
        } else if (key == L"--size") {
            options.width = positive<unsigned>(take(), key);
            options.height = positive<unsigned>(take(), key);
            if (options.width < 64 || options.height < 64 || options.width > 16384 || options.height > 16384) {
                throw invalid_argument("--size must be in [64, 16384] pixels per axis");
            }
        } else if (key == L"--driver") {
            const auto value = take();
            if (value != L"hardware" && value != L"warp") {
                throw invalid_argument("Expected --driver hardware or warp");
            }
            options.warp = value == L"warp";
        } else if (key == L"--log") {
            options.log = output(take(), L".log");
        } else if (key == L"--capture") {
            const auto frame = positive<std::uint32_t>(take(), key);
            const auto path = output(take(), L".png");
            std::error_code error;
            const auto absolute = std::filesystem::absolute(path, error);
            if (error || !paths.insert(absolute.lexically_normal().native()).second) {
                throw invalid_argument("Invalid or duplicate capture path " + utf8(path.native()));
            }
            if (!options.captures.emplace(frame, path).second) {
                throw invalid_argument("Duplicate capture frame");
            }
        } else {
            throw invalid_argument("Unknown option " + utf8(key));
        }
    }
    if (options.frames && !options.captures.empty() && options.captures.rbegin()->first > *options.frames) {
        throw invalid_argument("--capture frame exceeds --frames");
    }
    return options;
}

} // namespace sandbox
