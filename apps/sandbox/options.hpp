#pragma once

#include <singularity/pbr.hpp>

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
    bool cube = false;
    std::filesystem::path model;
    singularity::StudioSettings studio;
    singularity::PostSettings post;
    std::optional<std::uint32_t> frames;
    std::optional<double> fixedStep;
    std::map<std::uint32_t, std::filesystem::path> captures;
    std::filesystem::path log = L"sandbox.log";
};

constexpr auto usage =
    "sandbox [--driver hardware|warp] [--size WIDTH HEIGHT] [--frames N]\n"
    "        [--fixed-dt SECONDS] [--capture FRAME FILE.png]... [--log FILE.log]\n"
    "        [--cube | --model FILE.glb] [--light 0..8] [--metallic 0..1] [--roughness 0..1]\n"
    "        [--exposure -6..6] [--bloom 0..2] [--tonemap aces|off]\n"
    "Default: assets/orbit.glb next to sandbox.exe. --cube runs the original non-HDR sample.\n"
    "Frames start at 1. The first frame is at time zero. Fixed step range: (0, 1].\n"
    "Interactive model controls (without --frames): Space pause/resume, Left/Right turn,\n"
    "W/S tilt, Up/Down exposure, B bloom, T tone mapping, R reset, F5 reload model.";

Options parse(std::span<const std::wstring_view> args);

} // namespace sandbox
