// A small armillary material study generated off-line. The viewer only sees the GLB.
#include "glb_writer.hpp"

#include <DirectXMath.h>
#include <objbase.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <iostream>
#include <sstream>
#include <vector>

namespace fixture {
std::vector<std::uint8_t> lensPattern();
}

namespace {
using namespace DirectX;

enum Finish { iron, silver, copper, porcelain, orange, black, lens, ice, amber, finishCount };
struct Paint {
    const char* name;
    XMFLOAT3 color;
    float metal, rough;
    XMFLOAT3 glow{};
    float power = 1;
};
constexpr Paint paints[finishCount]{
    {"Gunmetal", {0.078f,0.098f,0.13f}, 0.86f, 0.32f},
    {"Nickel", {0.62f,0.68f,0.73f}, 1, 0.24f},
    {"Copper", {0.95f,0.43f,0.155f}, 0.97f, 0.27f},
    {"Porcelain", {0.74f,0.80f,0.83f}, 0.04f, 0.26f},
    {"Vermilion", {0.95f,0.105f,0.012f}, 0.26f, 0.32f},
    {"Carbon", {0.014f,0.021f,0.032f}, 0.42f, 0.48f},
    {"Optic", {0.68f,0.85f,1}, 0.28f, 0.14f, {0.12f,0.78f,1}, 1.65f},
    {"Ion", {0.02f,0.43f,0.66f}, 0.1f, 0.18f, {0.012f,0.62f,1}, 5.5f},
    {"Marker", {0.8f,0.11f,0.02f}, 0, 0.25f, {1,0.14f,0.01f}, 4}
};

struct Vertex { XMFLOAT3 p, n; };
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
};
std::array<Mesh, finishCount> meshes;
std::vector<XMFLOAT2> lensUVs;

XMMATRIX basis(XMVECTOR axis) {
    const auto z = XMVector3Normalize(axis);
    const auto guide = std::abs(XMVectorGetY(z)) > 0.95f ? g_XMIdentityR0.v : g_XMIdentityR1.v;
    const auto x = XMVector3Normalize(XMVector3Cross(guide, z));
    return {x, XMVector3Cross(z, x), z, g_XMIdentityR3};
}

struct Profile { float r, z, nr, nz; };

void revolve(Finish finish, FXMMATRIX pose, const std::vector<Profile>& profile,
             float start, float sweep, unsigned sides, bool closed) {
    auto& mesh = meshes[finish];
    const auto add = [&](float x, float y, float z, float nx, float ny, float nz) {
        Vertex v;
        XMStoreFloat3(&v.p, XMVector3TransformCoord(XMVectorSet(x,y,z,1), pose));
        XMStoreFloat3(&v.n, XMVector3Normalize(XMVector3TransformNormal(XMVectorSet(nx,ny,nz,0), pose)));
        mesh.vertices.push_back(v);
        if (finish == lens) lensUVs.emplace_back(0.5f+x/0.674f, 0.5f-y/0.674f);
    };
    const auto first = static_cast<unsigned>(mesh.vertices.size());
    const auto stride = static_cast<unsigned>(profile.size());
    for (unsigned i = 0; i <= sides; ++i) {
        const float a = start + sweep * i / sides;
        const float c = std::cos(a), s = std::sin(a);
        for (const auto& p : profile) add(p.r*c, p.r*s, p.z, p.nr*c, p.nr*s, p.nz);
        if (!i) continue;
        for (unsigned j = 0; j < (closed ? stride : stride - 1); ++j) {
            const auto row = first + (i-1)*stride;
            const auto a0 = row+j, b0 = row+(j+1)%stride;
            if (profile[j].r > 0) mesh.indices.insert(mesh.indices.end(), {a0,a0+stride,b0});
            if (profile[(j+1)%stride].r > 0) mesh.indices.insert(mesh.indices.end(), {b0,a0+stride,b0+stride});
        }
    }
    if (sweep >= XM_2PI) return;
    for (int end : {0,1}) {
        const float a = start + end*sweep, c = std::cos(a), s = std::sin(a);
        const auto root = static_cast<unsigned>(mesh.vertices.size());
        for (const auto& p : profile) add(p.r*c, p.r*s, p.z, end ? -s : s, end ? c : -c, 0);
        for (unsigned j = 1; j + 1 < stride; ++j) {
            mesh.indices.insert(mesh.indices.end(), {root, root+j+end, root+j+1-end});
        }
    }
}

// A rounded rectangular cross section swept over all or part of a circle.
void band(Finish finish, FXMMATRIX pose, float inner, float outer, float z, float half,
          float bevel, float start = 0, float sweep = XM_2PI, unsigned sides = 0) {
    std::vector<Profile> profile;
    for (int corner = 0; corner < 4; ++corner) {
        const float r = corner == 1 || corner == 2 ? inner+bevel : outer-bevel;
        const float h = z + (corner < 2 ? half-bevel : bevel-half);
        for (int i = 0; i <= 2; ++i) {
            const float a = (corner + i*0.5f)*XM_PIDIV2;
            profile.push_back({r+bevel*std::cos(a),h+bevel*std::sin(a),std::cos(a),std::sin(a)});
        }
    }
    if (!sides) sides = static_cast<unsigned>(std::ceil(sweep * (outer > 0.3f ? 26 : 5)));
    revolve(finish, pose, profile, start, sweep, sides, true);
}

void sphere(Finish finish, FXMMATRIX pose, float radius, float depth, float z) {
    std::vector<Profile> profile;
    for (int i = 0; i <= 48; ++i) {
        const float a = XM_PI * i / 48 - XM_PIDIV2;
        const float c = i == 0 || i == 48 ? 0 : std::cos(a);
        profile.push_back({radius*c, z+depth*std::sin(a), c/radius, std::sin(a)/depth});
    }
    revolve(finish, pose, profile, 0, XM_2PI, 112, false);
}

void joint(XMVECTOR from, XMVECTOR to, float r0, float r1, float size) {
    const auto axis = XMVector3Normalize(XMVector3Cross(from, to));
    for (int sign : {-1,1}) {
        const auto pose = basis(axis*static_cast<float>(sign));
        band(silver, pose, 0.018f,size,(r0+r1)/2,(r1-r0)/2,0.01f);
        band(iron, pose, 0.01f,size*1.28f,r1,0.045f,0.012f);
        band(copper, pose, size*0.73f,size*1.12f,r1+0.04f,0.023f,0.008f);
        band(black, pose, 0.01f,size*0.7f,r1+0.05f,0.024f,0.007f,0,XM_2PI,6);
    }
}

void build() {
    const auto a = XMVectorSet(0.49f, 0.36f, 0.80f, 0);
    const auto b = XMVectorSet(-0.48f, 0.73f, 0.49f, 0);
    const auto c = XMVectorSet(0.76f, -0.2f, 0.61f, 0);
    const auto d = XMVectorSet(0.11f, 0.16f, 0.98f, 0);
    const auto outer = basis(a), middle = basis(b), inner = basis(c), core = basis(d);
    band(iron, outer, 1.665f,1.98f,0,0.119f,0.029f);
    band(black, outer, 1.972f,1.989f,0,0.048f,0.006f);
    band(silver, outer, 1.654f,1.689f,0,0.121f,0.013f);
    band(copper, outer, 1.646f,1.666f,0,0.033f,0.007f);
    band(copper, middle, 1.27f,1.503f,0,0.132f,0.026f);
    band(black, middle, 1.49f,1.514f,0,0.066f,0.009f);
    band(iron, inner, 0.94f,1.121f,0,0.128f,0.026f);
    band(copper, inner, 0.918f,0.958f,0,0.082f,0.012f);
    band(ice, inner, 0.911f,0.93f,0,0.028f,0.007f);
    for (int i = 0; i < 48; ++i) {
        band(i%4 ? iron : silver, middle, 1.509f,1.523f,0,0.045f,0.006f,
             XM_2PI*i/48,0.082f);
    }
    for (int i = 0; i < 12; ++i) {
        band(i%6 ? iron : orange, inner, 1.106f,1.148f,0,0.092f,0.014f,
             XM_2PI*i/12,0.49f);
    }
    for (float sign : {-1.f,1.f}) {
        band(copper, outer, 1.937f,1.969f,sign*0.112f,0.018f,0.008f);
        band(black, outer, 1.703f,1.751f,sign*0.119f,0.006f,0.003f);
        for (int i = 0; i < 12; ++i) {
            const float start = XM_2PI*i/12;
            const float length = XM_2PI/12 - 0.019f;
            band(i%6 == 1 ? orange : porcelain,outer,1.769f,1.916f,sign*0.124f,0.033f,0.019f,
                 start,length);
            for (float offset : {0.052f,length-0.052f}) {
                const float t = start+offset;
                const auto screw = XMMatrixTranslation(1.84f*std::cos(t),1.84f*std::sin(t),sign*0.156f)*outer;
                band(black,screw,0.004f,0.022f,0,0.004f,0.001f,0,XM_2PI,12);
                band(silver,screw,0.006f,0.015f,sign*0.003f,0.004f,0.001f,0,XM_2PI,6);
            }
            if (i%3 == 0) {
                band(iron,outer,1.806f,1.88f,sign*0.157f,0.006f,0.004f,start+0.16f,0.18f);
                band(ice,outer,1.835f,1.853f,sign*0.163f,0.004f,0.002f,start+0.18f,0.14f);
            }
        }
        for (int i = 0; i < 120; ++i) {
            band(i%10 ? silver : amber,outer,1.71f,i%5 ? 1.728f : 1.749f,sign*0.125f,
                 0.003f,0.001f,XM_2PI*i/120,i%5 ? 0.004f : 0.009f,1);
        }
        band(iron,middle,1.324f,1.449f,sign*0.129f,0.01f,0.006f);
        for (int i = 0; i < 32; ++i) {
            band(i%8 ? copper : amber,middle,1.344f,1.428f,sign*0.14f,0.01f,0.005f,
                 XM_2PI*i/32, XM_2PI/32-0.014f);
        }
        band(silver,inner,1.069f,1.098f,sign*0.125f,0.009f,0.006f);
        for (int i = 0; i < 8; ++i) {
            band(ice,inner,0.984f,1.012f,sign*0.126f,0.009f,0.006f,XM_2PI*i/8,0.725f);
        }
    }
    joint(a,b,1.43f,2.005f,0.119f);
    joint(b,c,1.035f,1.535f,0.106f);
    joint(c,d,0.71f,1.152f,0.09f);
    sphere(black,core,0.782f,0.782f,0);
    band(iron,core,0.72f,0.797f,0,0.106f,0.021f);
    band(copper,core,0.788f,0.804f,0,0.018f,0.007f);
    for (float sign : {-1.f,1.f}) {
        const auto face = sign > 0 ? core : XMMatrixRotationY(XM_PI)*core;
        band(porcelain,face,0.49f,0.754f,0.326f,0.178f,0.089f);
        band(iron,face,0.31f,0.612f,0.524f,0.086f,0.038f);
        band(copper,face,0.506f,0.569f,0.61f,0.029f,0.013f);
        band(silver,face,0.396f,0.486f,0.63f,0.035f,0.014f);
        band(ice,face,0.355f,0.429f,0.668f,0.031f,0.014f);
        band(iron,face,0.312f,0.36f,0.697f,0.039f,0.014f);
        sphere(lens,face,0.337f,0.158f,0.69f);
    }
}

std::string triple(XMFLOAT3 v) {
    return std::format("{},{},{}",v.x,v.y,v.z);
}

void write(const std::filesystem::path& path) {
    std::ostringstream views, accessors, primitives, materials;
    std::vector<std::byte> binary;
    const auto emit = [&](const auto& values) {
        const auto bytes = std::as_bytes(std::span(values));
        const auto start = binary.size();
        binary.insert(binary.end(), bytes.begin(), bytes.end());
        return start;
    };
    for (int i = 0; i < finishCount; ++i) {
        const auto& m = meshes[i];
        const auto& paint = paints[i];
        if (i) {
            views << ',';
            accessors << ',';
            primitives << ',';
            materials << ',';
        }
        const auto pos = emit(m.vertices), idx = emit(m.indices);
        views << R"({"buffer":0,"byteOffset":)" << pos << R"(,"byteLength":)" << idx-pos
              << R"(,"byteStride":24,"target":34962},{"buffer":0,"byteOffset":)" << idx
              << R"(,"byteLength":)" << binary.size()-idx << R"(,"target":34963})";
        auto low = XMLoadFloat3(&m.vertices.front().p), high = low;
        for (const auto& v : m.vertices) {
            low = XMVectorMin(low, XMLoadFloat3(&v.p));
            high = XMVectorMax(high, XMLoadFloat3(&v.p));
        }
        XMFLOAT3 lo,hi;
        XMStoreFloat3(&lo,low);
        XMStoreFloat3(&hi,high);
        accessors << R"({"bufferView":)" << 2*i << R"(,"componentType":5126,"type":"VEC3","count":)"
                  << m.vertices.size() << R"(,"min":[)" << triple(lo) << R"(],"max":[)" << triple(hi)
                  << R"(]},{"bufferView":)" << 2*i << R"(,"componentType":5126,"type":"VEC3","byteOffset":12,"count":)"
                  << m.vertices.size() << R"(},{"bufferView":)" << 2*i+1
                  << R"(,"componentType":5125,"type":"SCALAR","count":)" << m.indices.size() << '}';
        primitives << R"({"attributes":{"POSITION":)" << 3*i << R"(,"NORMAL":)" << 3*i+1;
        if (i == lens) primitives << R"(,"TEXCOORD_0":)" << 3*finishCount;
        primitives << R"(},"indices":)" << 3*i+2 << R"(,"material":)" << i << '}';
        materials << R"({"name":")" << paint.name << '"';
        if (i == lens) materials << R"(,"emissiveTexture":{"index":0})";
        materials << R"(,"pbrMetallicRoughness":{)";
        if (i == lens) materials << R"("baseColorTexture":{"index":0},)";
        materials << R"("baseColorFactor":[)"
                  << triple(paint.color) << R"(,1],"metallicFactor":)" << paint.metal
                  << R"(,"roughnessFactor":)" << paint.rough << R"(},"emissiveFactor":[)" << triple(paint.glow)
                  << R"(],"extensions":{"KHR_materials_emissive_strength":{"emissiveStrength":)" << paint.power << "}}}";
    }
    const auto uvOffset = emit(lensUVs);
    const auto pngOffset = emit(fixture::lensPattern());
    views << R"(,{"buffer":0,"byteOffset":)" << uvOffset << R"(,"byteLength":)" << pngOffset-uvOffset
          << R"(,"target":34962},{"buffer":0,"byteOffset":)" << pngOffset
          << R"(,"byteLength":)" << binary.size()-pngOffset << '}';
    accessors << R"(,{"bufferView":)" << 2*finishCount
              << R"(,"componentType":5126,"type":"VEC2","count":)" << lensUVs.size() << '}';
    std::ostringstream json;
    json << R"({"asset":{"version":"2.0","generator":"Singularity Orbit"},)"
         << R"("extensionsUsed":["KHR_materials_emissive_strength"],)"
         << R"("textures":[{"source":0}],"images":[{"mimeType":"image/png","bufferView":)" << 2*finishCount+1 << "}],"
         << R"("scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[)"
         << primitives.str() << R"(]}],"materials":[)" << materials.str()
         << R"(],"buffers":[{"byteLength":)" << binary.size() << R"(}],"bufferViews":[)"
         << views.str() << R"(],"accessors":[)" << accessors.str() << "]}";
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    fixture::writeGlb(path, json.str(), binary);
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    try {
        build();
        write(argv[1]);
        CoUninitialize();
        return 0;
    } catch (const std::exception& error) {
        CoUninitialize();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
