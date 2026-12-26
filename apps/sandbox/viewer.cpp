#include "viewer.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace sandbox {
using namespace singularity;

Model readModel(const std::filesystem::path& path, Log& log) {
    log.write("loading model=" + utf8(path.native()));
    auto model = loadGlb(path);
    log.write(std::format("GLB vertices={} triangles={} parts={} images={}",
                          model.vertices.size(), model.indices.size()/3, model.parts.size(), model.images.size()));
    return model;
}

Viewer::Viewer(ID3D11Device* device, const Model& model, const Options& options, Log& log)
    : studio_(device, model), options_(options), log_(log), pose_(options.studio), post_(options.post) {
    log_.write(std::format("PBR light={} metallic={} roughness={} exposure={} bloom={} tonemap={}",
                           pose_.light, pose_.metallic, pose_.roughness, post_.exposure,
                           post_.bloom, post_.toneMap ? "aces" : "off"));
}

float Viewer::yaw(double seconds) const {
    return static_cast<float>(std::fmod(pose_.yaw + (spinning_ ? (seconds - anchor_) * 0.31 : 0),
                                        DirectX::XM_2PI));
}

void Viewer::key(KeyPress event, ID3D11Device* device, double seconds) {
    const auto code = event.code;
    if (event.repeat && (code == VK_SPACE || code == VK_F5 || code == 'B' || code == 'T' || code == 'R')) {
        return;
    }
    constexpr float step = DirectX::XM_PI / 36;
    switch (code) {
    case VK_SPACE:
        pose_.yaw = yaw(seconds);
        anchor_ = seconds;
        spinning_ = !spinning_;
        break;
    case VK_LEFT:
    case VK_RIGHT:
        pose_.yaw = yaw(seconds) + (code == VK_LEFT ? -step : step);
        spinning_ = false;
        break;
    case 'W':
    case 'S':
        pose_.pitch = std::clamp(pose_.pitch + (code == 'W' ? step : -step), -DirectX::XM_PIDIV2, DirectX::XM_PIDIV2);
        break;
    case VK_UP:
    case VK_DOWN:
        post_.exposure = std::clamp(post_.exposure + (code == VK_UP ? 0.25f : -0.25f), -6.f, 6.f);
        break;
    case 'B':
        post_.bloom = post_.bloom > 0 ? 0 : (options_.post.bloom > 0 ? options_.post.bloom : PostSettings{}.bloom);
        break;
    case 'T':
        post_.toneMap = !post_.toneMap;
        break;
    case 'R':
        pose_ = options_.studio;
        post_ = options_.post;
        spinning_ = true;
        anchor_ = seconds;
        break;
    case VK_F5:
        try {
            // Commit only after both parsing and GPU upload succeed.
            studio_ = PbrStudio(device, readModel(options_.model, log_));
            log_.write("reload succeeded");
        } catch (const std::exception& error) {
            log_.write(std::format("reload failed, kept previous model: {}", error.what()));
        }
        return;
    default:
        return;
    }
    log_.write(std::format("view key={} spin={} yaw={:.3f} pitch={:.3f} exposure={:.2f} bloom={} tonemap={}",
                           code, spinning_, yaw(seconds), pose_.pitch, post_.exposure, post_.bloom,
                           post_.toneMap ? "aces" : "off"));
}

void Viewer::draw(Renderer& renderer, const Window& window, Extent size, double seconds) {
    if (!options_.frames) {
        for (auto event : window.keys()) key(event, renderer.device(), seconds);
    }
    auto current = pose_;
    current.yaw = yaw(seconds);
    studio_.render(renderer, size, current);
}

} // namespace sandbox
