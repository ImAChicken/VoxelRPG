#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "render/LeafCards.h"
#include "render/TubeMesher.h"
#include "world/TreeSkeleton.h"

// ══════════════════════════════════════════════════════════
// Tree impostors: a tree kind's far pictures, baked (GL-free)
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-07: "we need a tool to generate low res sprites at
// multiple angles from our rendered tree models with textures ... separately
// with the leaves ... always draw our leaves on top of the trunk image ... It
// needs to be a tool in case we create new tree models or add new textures"
// / "It can be one card, but two images. The low res trunk under the low res
// leaves" / "Maybe a texture pack would need to be able to generate this".
//
// Each tree kind is drawn from VIEWS x VIEWS directions spread over the dome
// above it (hemi-octahedral: a grid over the upper half of an octahedron,
// so it holds from a hill or the air too), on the CPU, from the game's own
// models: the trunk from its recipe's tubes (render/TubeMesher.h), the
// leaves as the leaf cards (render/LeafCards.h) over a dark core of their
// voxels. Two pictures a view, the trunk (TRUNK_PX) and the leaves (LEAF_PX),
// and no colour in them, only what the renderer needs to light and tint
// them itself (shaders/impostor.frag), so the sun, the time of day, a
// tree's bark_color or a leaf block's colour change without a bake:
//   R  bit 7 drawn; bits 2-3 which of the tree's leaf blocks (leaves);
//      bits 0-1 the tone (bark: 0-3 of its 2 or 4; leaves: 0 dark, 1 light)
//   G  how near the camera (128 the card's plane through the tree's middle,
//      +-127 its reach): where the trunk is in front of leaves it shows
//   B, A  the way the surface faces, world space (octahedral)
// tests/tree_impostors.cpp bakes every kind the generator grows into
// data/textures/tree_impostors_{leaves,trunks}.png and tree_impostors.toml
// (render/TreeImpostors.h draws them). (Claude, 2026-12-07)
namespace impostor {

constexpr int VIEWS = 6;                   // a VIEWS x VIEWS grid of directions
constexpr int LEAF_PX = 64, TRUNK_PX = 32; // a view's picture, each way

// The dome's directions (y up, y >= 0) to and from the grid (0..1 each way)
inline glm::vec2 domeEncode(glm::vec3 d) {
    d.y = std::max(d.y, 0.0f);
    d /= (std::fabs(d.x) + std::fabs(d.y) + std::fabs(d.z));
    return glm::vec2(d.x + d.z, d.x - d.z) * 0.5f + 0.5f;
}
inline glm::vec3 domeDecode(glm::vec2 uv) {
    uv = uv * 2.0f - 1.0f;
    const glm::vec2 p((uv.x + uv.y) * 0.5f, (uv.x - uv.y) * 0.5f);
    return glm::normalize(glm::vec3(p.x, std::max(0.0f, 1.0f - std::fabs(p.x) - std::fabs(p.y)), p.y));
}
inline glm::vec3 viewDir(int i, int j) { return domeDecode(glm::vec2((float)i, (float)j) / (float)(VIEWS - 1)); }
// a view's picture's right and up (d: toward the camera)
inline void viewBasis(glm::vec3 d, glm::vec3& right, glm::vec3& up) {
    right = std::fabs(d.y) < 0.999f ? glm::normalize(glm::cross(glm::vec3(0, 1, 0), d)) : glm::vec3(1, 0, 0);
    up = glm::cross(d, right);
}
// normals, octahedral (the whole sphere), to two bytes
void normalEncode(glm::vec3 n, uint8_t& b, uint8_t& a);

// A grey picture in layers side by side (the bark patterns, the leaf clusters)
struct Grey {
    int size = 0, layers = 0;
    std::vector<uint8_t> grey, alpha;      // layer-major rows
    float at(int layer, float u, float v, bool wrap, float* a = nullptr) const;
};

// What a tree kind is made of, for its pictures
struct Kind {
    std::string name;
    std::shared_ptr<const trees::Skeleton> skeleton;   // null: a built-in tree (its wood as cubes)
    std::vector<glm::ivec4> voxels;                    // x, y, z from its base, block
    std::function<bool(uint16_t)> isWood;
    std::function<int(uint16_t)> leafCardOf;           // a leaf block's cluster (-1: cubes)
    std::function<int(uint16_t)> barkOf;               // a wood block's pattern (built-in trees)
};

// One kind baked
struct Baked {
    glm::vec3 center{ 0.0f };      // the pictures' middle, from the base (voxels)
    float radius = 1.0f;           // their reach from it (a picture spans 2 radius)
    std::vector<uint16_t> leafBlocks;   // the leaf blocks, by their index in R bits 2-3
    std::vector<uint8_t> leaves, trunk; // VIEWS x VIEWS views each, RGBA: rows of views
    bool hasLeaves = false;
    // (bake's probe: one more view, from any way, for impostor_test to check the views against)
    std::vector<uint8_t> probeLeaves, probeTrunk;
};

// ── The rasteriser: one view's picture ──
struct Canvas {
    int px = 0;
    glm::vec3 c{ 0.0f }, d{ 0, 0, 1 }, right{ 1, 0, 0 }, up{ 0, 1, 0 };
    float radius = 1.0f;
    std::vector<float> z;
    std::vector<uint8_t> rgba;
    void begin(int size, glm::vec3 center, float r, glm::vec3 dir) {
        px = size; c = center; radius = r; d = dir; viewBasis(d, right, up);
        z.assign((size_t)px * px, -1e9f);
        rgba.assign((size_t)px * px * 4, 0);
    }
    // a point to the picture: x, y in pixels (y down), z nearness (-1..1)
    glm::vec3 project(glm::vec3 p) const {
        const glm::vec3 q = p - c;
        return glm::vec3((glm::dot(q, right) / radius * 0.5f + 0.5f) * (float)px,
                         (0.5f - glm::dot(q, up) / radius * 0.5f) * (float)px,
                         glm::dot(q, d) / radius);
    }
    void put(int x, int y, float depth, uint8_t r, glm::vec3 n);
    // a triangle; shade(bary) gives the R bits and the normal, or false: not drawn there
    template <class F>
    void triangle(glm::vec3 a, glm::vec3 b, glm::vec3 cc, const F& shade) {
        const glm::vec3 A = project(a), B = project(b), C = project(cc);
        const float area = (B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x);
        if (std::fabs(area) < 1e-9f) return;
        const int x0 = std::max(0, (int)std::floor(std::min({ A.x, B.x, C.x }))), x1 = std::min(px - 1, (int)std::ceil(std::max({ A.x, B.x, C.x })));
        const int y0 = std::max(0, (int)std::floor(std::min({ A.y, B.y, C.y }))), y1 = std::min(px - 1, (int)std::ceil(std::max({ A.y, B.y, C.y })));
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                const float sx = (float)x + 0.5f, sy = (float)y + 0.5f;
                float w0 = ((B.x - sx) * (C.y - sy) - (B.y - sy) * (C.x - sx)) / area;
                float w1 = ((C.x - sx) * (A.y - sy) - (C.y - sy) * (A.x - sx)) / area;
                float w2 = 1.0f - w0 - w1;
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
                const float depth = A.z * w0 + B.z * w1 + C.z * w2;
                if (depth <= z[(size_t)y * px + x]) continue;
                uint8_t r = 0; glm::vec3 n(0.0f);
                if (!shade(glm::vec3(w0, w1, w2), r, n)) continue;
                put(x, y, depth, r, n);
            }
    }
    // a voxel's open faces as cubes (open(x, y, z): nothing there)
    template <class OpenF, class ShadeF>
    void cube(glm::ivec3 p, const OpenF& open, const ShadeF& shade) {
        static const int F[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
        for (const auto& f : F) {
            const glm::ivec3 o(f[0], f[1], f[2]);
            if (!open(p + o)) continue;
            if (glm::dot(glm::vec3(o), d) <= 0.0f) continue;           // (facing away)
            const glm::vec3 n(o), m = glm::vec3(p) + 0.5f + n * 0.5f;
            const glm::vec3 t = std::fabs(n.y) < 0.5f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), s = glm::cross(n, t);
            const glm::vec3 q[4] = { m + (t + s) * 0.5f, m + (t - s) * 0.5f, m + (-t - s) * 0.5f, m + (-t + s) * 0.5f };
            auto sh = [&](glm::vec3 bc, uint8_t& r, glm::vec3& nn) { (void)bc; return shade(n, r, nn); };
            triangle(q[0], q[1], q[2], sh);
            triangle(q[0], q[2], q[3], sh);
        }
    }
};

inline float barkToneOf(float g, int tones) {
    const int n = tones == 2 ? 2 : 4;
    return (float)std::min(n - 1, (int)(std::clamp(g, 0.0f, 0.999f) * (float)n));
}

// Bake a kind: its trunk and leaf pictures, from every view
Baked bake(const Kind& k, const Grey& bark, const Grey& cards, const glm::vec3* probe = nullptr);

} // namespace impostor
