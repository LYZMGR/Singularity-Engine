#include <singularity/model.hpp>
#include <singularity/diagnostics.hpp>
#include "../tools/glb_writer.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

namespace fs = std::filesystem;
using singularity::loadGlb;

constexpr std::string_view description = R"({
    "asset":{"version":"2.0"},
    "scene":0,"scenes":[{"nodes":[0]}],
    "nodes":[{"translation":[3,4,5],"children":[1]},{"mesh":0,"scale":[-2,1,1]},{"mesh":0}],
    "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],
    "buffers":[{"byteLength":42}],
    "bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],
    "accessors":[
        {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
        {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
    "materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,0.4,0.2,1],
                   "roughnessFactor":0.25,"metallicFactor":0.9}}]
})";

struct Triangle {
    float positions[9]{0,0,0, 1,0,0, 0,1,0};
    std::uint16_t indices[3]{0,1,2};
};

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void save(const fs::path& path, std::string_view json = description, Triangle triangle = {}) {
    fixture::writeGlb(path, std::string(json), std::as_bytes(std::span(&triangle, 1)).first(42));
}

std::string replace(std::string_view from, std::string_view to) {
    return std::string(description).replace(description.find(from), from.size(), to);
}

void reject(const fs::path& path, std::string_view reason) {
    try {
        loadGlb(path);
    } catch (const std::runtime_error& e) {
        const std::string_view message = e.what();
        if (message.find(reason) == message.npos ||
            message.find(singularity::utf8(path.native())) == message.npos) throw;
        return;
    }
    throw std::runtime_error("invalid GLB was accepted");
}

void verify(const fs::path& folder) {
    fs::create_directories(folder);
    const auto file = folder / L"材质 样例.glb";
    save(file);
    for (int i = 0; i < 12; ++i) {
        const auto model = loadGlb(file);
        require(model.parts.size() == 1 && model.vertices.size() == 3, "wrong scene");
        require(model.indices == std::vector<std::uint32_t>{0,2,1}, "mirrored winding was not fixed");
        require(model.center.x == 2 && model.center.y == 4.5f && model.center.z == 5 &&
                std::abs(model.radius - std::sqrt(1.25f)) < 1e-5f, "wrong bounds or node transforms");
        require(model.vertices[2].normal.z == 1, "wrong generated normals");
        const auto& mat = model.parts[0].material;
        require(mat.baseColor.y == 0.4f && mat.roughness == 0.25f && mat.metallic == 0.9f, "PBR factors");
    }
    require(fs::remove(file), "GLB still in use");
    reject(file, "cannot open");
    save(file, replace(R"("indices":1,)", ""));
    require(loadGlb(file).indices.size() == 3, "unindexed triangle");
    save(file, replace(R"("mesh":0,"scale":[-2)", R"("mesh":0,"scale":[0)"));
    reject(file, "singular");
    save(file, replace(R"("byteLength":42)", R"("byteLength":42,"uri":"missing.bin")"));
    reject(file, "embedded");
    save(file, replace("0.25", "-1"));
    reject(file, "factor");
    save(file, replace(R"("byteLength":36)", R"("byteLength":32)"));
    reject(file, "accessor");
    Triangle bad;
    bad.indices[2] = 3;
    save(file, description, bad);
    reject(file, "index");
    bad = {};
    bad.positions[1] = std::numeric_limits<float>::quiet_NaN();
    save(file, description, bad);
    reject(file, "vertex");
    fs::resize_file(file, 32);
    reject(file, "length");
    save(file, "{bad json}");
    reject(file, "parse");
    require(fs::remove(file), "invalid GLB still in use");
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        require(argc == 3, "expected fixture directory and sample");
        verify(argv[1]);
        const auto orbit = loadGlb(argv[2]);
        require(orbit.parts.size() == 9 && orbit.radius > 2 && orbit.radius < 2.2f, "wrong sample bounds");
        require(orbit.parts[7].material.emission.z > 5, "lost emissive strength");
        require(orbit.images.size() == 1 && orbit.images[0].size() > 8 &&
                orbit.parts[6].material.maps[singularity::Material::albedo] == 0 &&
                orbit.parts[6].material.maps[singularity::Material::emissive] == 0, "missing lens texture");
        std::cout << "Static GLB, material, lifetime and invalid input checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
