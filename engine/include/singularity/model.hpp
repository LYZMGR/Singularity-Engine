#pragma once

#include <DirectXMath.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace singularity {

struct MeshVertex {
    DirectX::XMFLOAT3 position;
    DirectX::XMFLOAT3 normal;
    DirectX::XMFLOAT2 uv;
    DirectX::XMFLOAT3 color{1, 1, 1};
};

struct Material {
    DirectX::XMFLOAT3 baseColor{1, 1, 1};
    float metallic = 1;
    DirectX::XMFLOAT3 emission{};
    float roughness = 1;
    float normalScale = 1;
    float occlusionStrength = 1;
    bool doubleSided = false;
    // Indices into Model::images. -1 uses a neutral texture.
    enum Slot { albedo, metalRough, normal, occlusion, emissive, count };
    std::array<int, count> maps{-1, -1, -1, -1, -1};
};

struct MeshPart {
    std::uint32_t firstIndex, indexCount;
    Material material;
};

// Static, right-handed scene. Node transforms are baked into a single mesh.
struct Model {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<MeshPart> parts;
    std::vector<std::vector<std::uint8_t>> images;
    DirectX::XMFLOAT3 center{};
    float radius = 0;
};

Model loadGlb(const std::filesystem::path& path);

} // namespace singularity
