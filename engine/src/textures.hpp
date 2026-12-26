#pragma once

#include <singularity/model.hpp>
#include <singularity/gpu.hpp>
#include <map>

namespace singularity {

// One upload per (image, color space). Materials retain the resulting views.
class TextureLoader {
public:
    TextureLoader(ID3D11Device* device, const Model& model) : device_(device), model_(model) {}
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> get(const Material& material, Material::Slot slot);

private:
    using View = Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>;
    ID3D11Device* device_;
    const Model& model_;
    std::map<std::pair<int, bool>, View> cache_;
    size_t pixels_ = 0;
};

} // namespace singularity
