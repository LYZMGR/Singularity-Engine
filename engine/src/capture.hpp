#pragma once

#include <d3d11.h>
#include <filesystem>

namespace singularity {

void savePng(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* source,
             const std::filesystem::path& path);

} // namespace singularity
