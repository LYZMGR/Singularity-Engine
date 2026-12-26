#include <singularity/model.hpp>
#include <singularity/diagnostics.hpp>
#include <cgltf.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace singularity {
namespace {

using namespace DirectX;
constexpr size_t maxFileBytes = 128u << 20;
constexpr size_t maxVertices = 2'000'000;
constexpr size_t maxIndices = 6'000'000;

void require(bool valid, const char* reason) {
    if (!valid) {
        throw std::runtime_error(reason);
    }
}

void validate(cgltf_data& data) {
    require(data.asset.version && std::string_view(data.asset.version) == "2.0", "expected glTF 2.0");
    require(data.buffers_count == 1 && !data.buffers[0].uri && data.bin &&
            data.buffers[0].size <= data.bin_size, "expected one embedded GLB buffer");
    require(!data.skins_count && !data.animations_count, "only static scenes are supported");
    require(data.nodes_count <= 8192 && data.images_count <= 256, "scene exceeds resource limits");
    for (size_t i = 0; i < data.extensions_required_count; ++i) {
        require(std::string_view(data.extensions_required[i]) == "KHR_materials_emissive_strength",
                "unsupported required GLB extension");
    }
    // Check ranges using subtraction before handing any binary data to the accessor readers.
    for (size_t i = 0; i < data.buffer_views_count; ++i) {
        const auto& v = data.buffer_views[i];
        require(v.buffer && !v.has_meshopt_compression && v.offset <= v.buffer->size &&
                v.size <= v.buffer->size - v.offset, "invalid or compressed buffer view");
    }
    for (size_t i = 0; i < data.accessors_count; ++i) {
        const auto& a = data.accessors[i];
        const auto element = cgltf_calc_size(a.type, a.component_type);
        const auto alignment = cgltf_component_size(a.component_type);
        const auto* v = a.buffer_view;
        require(v && !a.is_sparse && a.count && element && alignment && a.stride >= element &&
                a.stride <= 252 && a.stride % alignment == 0 && a.offset <= v->size &&
                (a.offset + v->offset) % alignment == 0 && element <= v->size - a.offset &&
                a.count - 1 <= (v->size - a.offset - element) / a.stride, "invalid or sparse accessor");
    }
    // No external URI resolution. The GLB bytes stay alive until after cgltf_free.
    data.buffers[0].data = const_cast<void*>(data.bin);
    require(cgltf_validate(&data) == cgltf_result_success, "invalid GLB structure or index");
}

bool unit(float value) {
    return value >= 0 && value <= 1;
}

Material materialFor(const cgltf_data& data, const cgltf_material* source) {
    Material m;
    if (!source) {
        return m;
    }
    require(source->alpha_mode == cgltf_alpha_mode_opaque, "only opaque materials are supported");
    const auto& pbr = source->pbr_metallic_roughness;
    if (source->has_pbr_metallic_roughness) {
        m.baseColor = XMFLOAT3(pbr.base_color_factor);
        m.metallic = pbr.metallic_factor;
        m.roughness = pbr.roughness_factor;
    }
    require(unit(m.metallic) && unit(m.roughness) && unit(m.baseColor.x) &&
            unit(m.baseColor.y) && unit(m.baseColor.z), "invalid PBR factor");
    m.doubleSided = source->double_sided != 0;
    const float strength = source->has_emissive_strength ? source->emissive_strength.emissive_strength : 1;
    const auto* light = source->emissive_factor;
    require(strength >= 0 && strength <= 65000 && unit(light[0]) && unit(light[1]) && unit(light[2]),
            "invalid emission");
    m.emission = {light[0] * strength, light[1] * strength, light[2] * strength};
    m.normalScale = source->normal_texture.scale;
    m.occlusionStrength = source->occlusion_texture.scale;
    require(std::isfinite(m.normalScale) && unit(m.occlusionStrength), "invalid texture strength");
    const auto map = [&](const cgltf_texture_view& view) {
        if (!view.texture) return -1;
        require(view.texture->image && !view.has_transform && view.texcoord == 0,
                "expected an embedded image and TEXCOORD_0 without a transform");
        return static_cast<int>(view.texture->image - data.images);
    };
    m.maps = {map(pbr.base_color_texture), map(pbr.metallic_roughness_texture), map(source->normal_texture),
              map(source->occlusion_texture), map(source->emissive_texture)};
    return m;
}

void read(const cgltf_accessor* a, size_t index, float* values, size_t count) {
    require(cgltf_accessor_read_float(a, index, values, count) &&
            std::all_of(values, values + count, [](float f) { return std::isfinite(f); }),
            "invalid vertex component");
}

void append(Model& model, const cgltf_data& data, const cgltf_primitive& p, FXMMATRIX world) {
    require(p.type == cgltf_primitive_type_triangles && !p.has_draco_mesh_compression &&
            !p.targets_count, "expected uncompressed static triangles");
    const auto* positions = cgltf_find_accessor(&p, cgltf_attribute_type_position, 0);
    const auto* normals = cgltf_find_accessor(&p, cgltf_attribute_type_normal, 0);
    const auto* uv = cgltf_find_accessor(&p, cgltf_attribute_type_texcoord, 0);
    const auto* color = cgltf_find_accessor(&p, cgltf_attribute_type_color, 0);
    require(positions && positions->type == cgltf_type_vec3 &&
            positions->component_type == cgltf_component_type_r_32f, "expected float3 POSITION");
    require((!normals || normals->type == cgltf_type_vec3) && (!uv || uv->type == cgltf_type_vec2) &&
            (!color || color->type == cgltf_type_vec3 || color->type == cgltf_type_vec4),
            "unsupported vertex layout");
    const auto count = p.indices ? p.indices->count : positions->count;
    require(count && count % 3 == 0, "expected complete triangles");
    require(positions->count <= maxVertices - model.vertices.size() &&
            count <= maxIndices - model.indices.size() && model.parts.size() < 8192,
            "mesh exceeds resource limits");
    const auto material = materialFor(data, p.material);
    require(uv || std::all_of(material.maps.begin(), material.maps.end(), [](int i) { return i < 0; }),
            "textured primitive is missing TEXCOORD_0");
    const auto offset = static_cast<std::uint32_t>(model.vertices.size());
    const auto first = static_cast<std::uint32_t>(model.indices.size());
    const float determinant = XMVectorGetX(XMMatrixDeterminant(world));
    require(std::isfinite(determinant) && determinant != 0, "singular node transform");
    const auto normalMatrix = XMMatrixTranspose(XMMatrixInverse(nullptr, world));
    for (size_t i = 0; i < positions->count; ++i) {
        MeshVertex v{};
        float values[4]{};
        read(positions, i, values, 3);
        const auto pos = XMVector3TransformCoord(XMVectorSet(values[0], values[1], values[2], 1), world);
        require(!XMVector3IsNaN(pos) && !XMVector3IsInfinite(pos), "invalid transformed position");
        XMStoreFloat3(&v.position, pos);
        if (normals) {
            read(normals, i, values, 3);
            const auto n = XMVector3TransformNormal(XMVectorSet(values[0], values[1], values[2], 0), normalMatrix);
            XMStoreFloat3(&v.normal, n);
        }
        if (uv) {
            read(uv, i, values, 2);
            v.uv = {values[0], values[1]};
        }
        if (color) {
            read(color, i, values, color->type == cgltf_type_vec3 ? 3 : 4);
            v.color = XMFLOAT3(values);
        }
        model.vertices.push_back(v);
    }
    for (size_t i = 0; i < count; i += 3) {
        std::uint32_t triangle[3]{};
        for (size_t j = 0; j < 3; ++j) {
            const auto id = p.indices ? cgltf_accessor_read_index(p.indices, i + j) : i + j;
            require(id < positions->count, "index outside vertex range");
            triangle[j] = offset + static_cast<std::uint32_t>(id);
        }
        if (determinant < 0) std::swap(triangle[1], triangle[2]);
        if (!normals) {
            const auto point = [&](int j) { return XMLoadFloat3(&model.vertices[triangle[j]].position); };
            const auto face = XMVector3Cross(point(1) - point(0), point(2) - point(0));
            for (auto index : triangle) {
                auto& n = model.vertices[index].normal;
                XMStoreFloat3(&n, XMLoadFloat3(&n) + face);
            }
        }
        model.indices.insert(model.indices.end(), std::begin(triangle), std::end(triangle));
    }
    model.parts.push_back({first, static_cast<std::uint32_t>(count), material});
}

Model unpack(const cgltf_data& data) {
    Model model;
    size_t imageBytes = 0;
    for (size_t i = 0; i < data.images_count; ++i) {
        const auto& image = data.images[i];
        const auto* view = image.buffer_view;
        const std::string_view mime = image.mime_type ? image.mime_type : "";
        require(view && !image.uri && (mime == "image/png" || mime == "image/jpeg"),
                "expected embedded PNG or JPEG");
        imageBytes += view->size;
        require(imageBytes <= maxFileBytes, "embedded images exceed resource limits");
        const auto* pixels = cgltf_buffer_view_data(view);
        model.images.emplace_back(pixels, pixels + view->size);
    }
    const auto* scene = data.scene ? data.scene : (data.scenes_count ? data.scenes : nullptr);
    std::vector<const cgltf_node*> pending;
    if (scene) {
        for (size_t i = 0; i < scene->nodes_count; ++i) pending.push_back(scene->nodes[i]);
    } else {
        for (size_t i = 0; i < data.nodes_count; ++i) {
            if (!data.nodes[i].parent) pending.push_back(&data.nodes[i]);
        }
    }
    std::vector<bool> visited(data.nodes_count);
    while (!pending.empty()) {
        const auto* node = pending.back();
        pending.pop_back();
        const auto id = node - data.nodes;
        require(!visited[id], "repeated node in scene");
        visited[id] = true;
        for (size_t i = 0; i < node->children_count; ++i) pending.push_back(node->children[i]);
        if (!node->mesh) continue;
        require(!node->has_mesh_gpu_instancing, "GPU instancing not supported");
        float transform[16];
        cgltf_node_transform_world(node, transform);
        // glTF column-major storage maps to DirectXMath row vectors without a shuffle.
        const XMFLOAT4X4 matrix(transform);
        for (size_t i = 0; i < node->mesh->primitives_count; ++i) {
            append(model, data, node->mesh->primitives[i], XMLoadFloat4x4(&matrix));
        }
    }
    require(!model.vertices.empty(), "no renderable mesh in scene");
    auto low = XMLoadFloat3(&model.vertices.front().position), high = low;
    for (auto& vertex : model.vertices) {
        const auto pos = XMLoadFloat3(&vertex.position);
        low = XMVectorMin(low, pos);
        high = XMVectorMax(high, pos);
        const auto n = XMVector3Normalize(XMLoadFloat3(&vertex.normal));
        require(!XMVector3IsNaN(n) && !XMVector3IsInfinite(n), "invalid normal");
        XMStoreFloat3(&vertex.normal, XMVector3Equal(n, XMVectorZero()) ? XMVectorSet(0, 1, 0, 0) : n);
    }
    const auto center = (low + high) * 0.5f;
    XMStoreFloat3(&model.center, center);
    for (const auto& vertex : model.vertices) {
        const float distance = XMVectorGetX(XMVector3Length(XMLoadFloat3(&vertex.position) - center));
        model.radius = std::max(model.radius, distance);
    }
    require(std::isfinite(model.radius) && model.radius > 0, "invalid model bounds");
    return model;
}

} // namespace

Model loadGlb(const std::filesystem::path& path) {
    try {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        require(file.is_open(), "cannot open file");
        const std::streamoff length = file.tellg();
        require(length >= 20 && length <= static_cast<std::streamoff>(maxFileBytes), "invalid GLB file size");
        std::vector<char> bytes(static_cast<size_t>(length));
        file.seekg(0);
        require(!!file.read(bytes.data(), length), "incomplete file read");
        std::uint32_t declared{};
        std::memcpy(&declared, bytes.data() + 8, sizeof(declared));
        require(declared == bytes.size(), "GLB length mismatch");
        cgltf_options options{};
        options.type = cgltf_file_type_glb;
        cgltf_data* parsed = nullptr;
        const auto result = cgltf_parse(&options, bytes.data(), bytes.size(), &parsed);
        require(result == cgltf_result_success, "cannot parse GLB 2.0");
        std::unique_ptr<cgltf_data, decltype(&cgltf_free)> document(parsed, cgltf_free);
        validate(*document);
        return unpack(*document);
    } catch (const std::exception& error) {
        throw std::runtime_error("GLB " + utf8(path.native()) + ": " + error.what());
    }
}

} // namespace singularity
