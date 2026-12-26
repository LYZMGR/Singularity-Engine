#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>

namespace fixture {

// GLB 2.0 container for generated fixtures. All integer fields are little-endian.
inline void writeGlb(const std::filesystem::path& path, std::string json, std::span<const std::byte> binary) {
    while (json.size() % 4) json += ' ';
    const auto padding = (4 - binary.size() % 4) % 4;
    std::ofstream file;
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file.open(path, std::ios::binary | std::ios::trunc);
    const auto word = [&](size_t value) {
        const auto part = static_cast<std::uint32_t>(value);
        file.write(reinterpret_cast<const char*>(&part), sizeof(part));
    };
    file.write("glTF", 4);
    word(2);
    word(28 + json.size() + binary.size() + padding);
    word(json.size());
    file.write("JSON", 4);
    file.write(json.data(), json.size());
    word(binary.size() + padding);
    file.write("BIN\0", 4);
    file.write(reinterpret_cast<const char*>(binary.data()), binary.size());
    file.write("\0\0\0", padding);
    file.close();
}

} // namespace fixture
