#pragma once

#include "options.hpp"

namespace sandbox {

singularity::Model readModel(const std::filesystem::path& path, singularity::Log& log);

class Viewer {
public:
    Viewer(ID3D11Device* device, const singularity::Model& model, const Options& options, singularity::Log& log);
    void draw(singularity::Renderer& renderer, const singularity::Window& window,
              singularity::Extent size, double seconds);
    singularity::PostSettings post() const { return post_; }

private:
    void key(singularity::KeyPress event, ID3D11Device* device, double seconds);
    float yaw(double seconds) const;

    singularity::PbrStudio studio_;
    const Options& options_;
    singularity::Log& log_;
    singularity::StudioSettings pose_;
    singularity::PostSettings post_;
    bool spinning_ = true;
    double anchor_ = 0;
};

} // namespace sandbox
