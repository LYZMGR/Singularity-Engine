#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string_view>

namespace sandbox {

struct Options {
    unsigned width = 960;
    unsigned height = 600;
    bool warp = false;
    std::optional<std::uint32_t> frames;
    std::optional<double> fixedStep;
    std::map<std::uint32_t, std::filesystem::path> captures;
    std::filesystem::path log = L"sandbox.log";
};

constexpr auto usage =
    "sandbox [--driver hardware|warp] [--size WIDTH HEIGHT] [--frames N]\n"
    "        [--fixed-dt SECONDS] [--capture FRAME FILE.png]... [--log FILE.log]\n"
    "Frames start at 1. The first frame is at time zero. Fixed step range: (0, 1].";

Options parse(std::span<const std::wstring_view> args);

} // namespace sandbox
