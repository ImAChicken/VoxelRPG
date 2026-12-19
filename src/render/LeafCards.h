#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <glm/glm.hpp>

// ══════════════════════════════════════════════════════════
// Leaf cards: canopies as a green cloud (Settings > Leaves: Cards)
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-02; Eddie: "I was thinking of leaves more like in the
// game the witness. With those larger leaf textures with altered normals and
// the green cloud".) Leaves stay voxels (chopping, collision, light); only
// the drawing changes. Over each crown's outside, large flat cards (a few
// voxels across) each carry one cluster of leaves (data/textures/
// leaf_cards.png, grey, made from Kenney's Foliage Sprites by
// tools/gen_leaf_cards.py) tinted with the tree's own leaf colour. Their
// normals aren't the cards' own: they point out of the crown (from how the
// leaves round them lie), so the whole crown is lit like one soft rounded
// mass, sun side bright, underside shaded, light glowing through it from
// behind. Cards deeper in the crown are darker. Each sways a little with the
// wind. The leaf cubes under them are drawn as a dark core (no see-through
// to the trunk). Placement is by a hash of the voxel: stable, and the same
// either side of a section seam.
//
// blocks.toml `leaf_card = "broad"` (one of VARIANTS) picks a block's
// cluster; leaf blocks without one keep their cubes.

namespace leafcards {

inline const char* const VARIANTS[] = { "broad", "oak", "maple", "needle", "small", "radial", "radial2", "sprig" };
constexpr int VARIANT_COUNT = 8;
inline int variantOf(const std::string& name) {
    for (int i = 0; i < VARIANT_COUNT; i++) if (name == VARIANTS[i]) return i;
    return -1;
}

constexpr float DENSITY = 0.38f;      // how many of a crown's outside voxels get a card
constexpr float CARD_MIN = 4.5f, CARD_MAX = 7.0f;   // a card's width (voxels)
constexpr float POS_SCALE = 128.0f, POS_BIAS = 8.0f;   // position fixed point (cards reach past the section)

// 16 bytes; six to a card (two triangles)
struct Vertex {
    uint16_t x = 0, y = 0, z = 0;      // (voxels from the section's corner + POS_BIAS) * POS_SCALE
    int8_t   nx = 0, ny = 127, nz = 0; // out of the crown
    uint8_t  corner = 0;               // bits 0-1: which corner (u, v); bits 2-4: the variant
    uint8_t  tileX = 0, tileY = 0;     // the leaf block's atlas tile (its colour: the tile's average)
    uint8_t  depth = 0;                // how deep in the crown (0 outside .. 255 deep): darker
    uint8_t  phase = 0;                // its own moment in the wind
    uint16_t toCenter = 0;             // signed offset for camera-facing leaves (leaves.vert)
};
// Three biased five-bit coordinates fit the former padding. Maximum
// corner radius is 7/sqrt(2), so thirds of a voxel cover every card.
inline uint16_t packCenter(glm::vec3 d) {
    auto q = [](float x) { return std::clamp((int)std::lround(x * 3.f) + 16, 0, 31); };
    return (uint16_t)(q(d.x) | (q(d.y) << 5) | (q(d.z) << 10));
}
static_assert(sizeof(Vertex) == 16, "leaf card vertex is 16 bytes");

inline glm::vec3 position(const Vertex& v) { return glm::vec3(v.x, v.y, v.z) / POS_SCALE - POS_BIAS; }

inline uint32_t hash3(int x, int y, int z, uint32_t salt) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^ salt * 2654435761u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h;
}
inline float rnd(int x, int y, int z, uint32_t salt) { return (float)(hash3(x, y, z, salt) & 0xFFFFFF) / 16777216.0f; }

// The cards for one section. leafAt(x, y, z): the variant of a leaf voxel
// there (section voxels, -1 .. D), or -1; tileOf(x, y, z, tx, ty): its
// atlas tile; open(x, y, z): air (a card's voxel must face some). wx0, wy0,
// wz0: the section's first voxel in the world (for the hashes)
// The cards come out in groups by which way they face out of their crown
// (Face order: up, down, +z, -z, -x, +x; then 6: the rest, leaning between),
// starts[g] .. starts[g + 1]: a camera wholly on the other side of the section
// from a group's way skips it (they're behind their crowns' blobs:
// render/CrownMesher.h; ChunkMesh::drawCards)
constexpr int GROUPS = 7;
inline int groupOf(glm::vec3 n) {
    const glm::vec3 a = glm::abs(n);
    if (a.y >= 0.8f) return n.y > 0.0f ? 0 : 1;
    if (a.z >= 0.8f) return n.z > 0.0f ? 2 : 3;
    if (a.x >= 0.8f) return n.x < 0.0f ? 4 : 5;
    return 6;
}
// (2026-12-07, Claude: about a tenth of a column's meshing. The leaves read once into a grid;
// buildPlain below is the way it was, for tests/smooth_test.cpp to see the same bytes)
inline bool plain = false;     // (tests: build as buildPlain does)
template <class LeafFn, class TileFn, class OpenFn>
void buildPlain(int D, int wx0, int wy0, int wz0, const LeafFn& leafAt, const TileFn& tileOf, const OpenFn& open,
           std::vector<Vertex>& out, uint32_t* starts);
template <class LeafFn, class TileFn, class OpenFn>
void build(int D, int wx0, int wy0, int wz0, const LeafFn& leafAt, const TileFn& tileOf, const OpenFn& open,
           std::vector<Vertex>& out, uint32_t* starts = nullptr) {
    if (plain) { buildPlain(D, wx0, wy0, wz0, leafAt, tileOf, open, out, starts); return; }
    out.clear();
    // every leaf from -1 to D each way read once (the 5 x 5 x 5 round each card reads it 125 times)
    const int W = D + 2;
    static thread_local std::vector<int16_t> L;
    L.resize((size_t)W * W * W);
    auto li = [&](int x, int y, int z) { return ((size_t)(y + 1) * W + (size_t)(x + 1)) * W + (size_t)(z + 1); };
    for (int y = -1; y <= D; y++) for (int x = -1; x <= D; x++) {
        int16_t* row = &L[li(x, y, -1)];
        for (int z = -1; z <= D; z++) row[z + 1] = (int16_t)leafAt(x, y, z);
    }
    auto leafAtG = [&](int x, int y, int z) -> int { return L[li(x, y, z)]; };
    std::vector<Vertex> grp[GROUPS];
    std::vector<float> key[GROUPS];           // (each card's place in a shuffled order: below)
    for (int y = 0; y < D; y++)
    for (int x = 0; x < D; x++)
    for (int z = 0; z < D; z++) {
        const int var = leafAtG(x, y, z);
        if (var < 0) continue;
        // the crown's outside only
        if (!(open(x + 1, y, z) || open(x - 1, y, z) || open(x, y + 1, z) || open(x, y - 1, z) || open(x, y, z + 1) || open(x, y, z - 1))) continue;
        const int wx = wx0 + x, wy = wy0 + y, wz = wz0 + z;
        if (rnd(wx, wy, wz, 1) > DENSITY) continue;
        // out of the crown: away from where the leaves round it are (2 voxels each way)
        // (in whole numbers: the same sums as adding them as floats, every one exact)
        int gx = 0, gy = 0, gz = 0, leaves = 0;
        const int seen = 125;
        if (x >= 1 && y >= 1 && z >= 1 && x <= D - 2 && y <= D - 2 && z <= D - 2) {     // (no clamping needed)
            for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
                const int16_t* row = &L[li(x + dx, y + dy, z - 2)];
                for (int dz = -2; dz <= 2; dz++)
                    if (row[dz + 2] >= 0) { gx += dx; gy += dy; gz += dz; leaves++; }
            }
        } else {
            for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) for (int dz = -2; dz <= 2; dz++) {
                const int qx = std::clamp(x + dx, -1, D), qy = std::clamp(y + dy, -1, D), qz = std::clamp(z + dz, -1, D);
                if (leafAtG(qx, qy, qz) >= 0) { gx += dx; gy += dy; gz += dz; leaves++; }
            }
        }
        const glm::vec3 g((float)gx, (float)gy, (float)gz);
        glm::vec3 n = glm::length(g) > 0.01f ? -glm::normalize(g) : glm::vec3(0.0f, 1.0f, 0.0f);
        n = glm::normalize(n + glm::vec3(0.0f, 0.25f, 0.0f));                 // (a crown's light leans up a little)
        const float depth = std::clamp(((float)leaves / (float)seen - 0.2f) / 0.6f, 0.0f, 1.0f);
        // where: the voxel's middle, a little out and about
        const glm::vec3 c = glm::vec3((float)x, (float)y, (float)z) + 0.5f + n * 0.6f +
                            (glm::vec3(rnd(wx, wy, wz, 2), rnd(wx, wy, wz, 3), rnd(wx, wy, wz, 4)) - 0.5f) * 0.9f;
        // the card's face: mostly toward the outside, tipped at random, turned at random in its plane
        glm::vec3 f = glm::normalize(n + (glm::vec3(rnd(wx, wy, wz, 5), rnd(wx, wy, wz, 6), rnd(wx, wy, wz, 7)) - 0.5f) * 1.6f);
        glm::vec3 t = std::fabs(f.y) < 0.95f ? glm::normalize(glm::cross(glm::vec3(0, 1, 0), f)) : glm::vec3(1, 0, 0);
        glm::vec3 b = glm::cross(f, t);
        const float spin = rnd(wx, wy, wz, 8) * 6.2831853f;
        const glm::vec3 tu = t * std::cos(spin) + b * std::sin(spin), tv = glm::cross(f, tu);
        const float half = 0.5f * (CARD_MIN + (CARD_MAX - CARD_MIN) * rnd(wx, wy, wz, 9));
        uint8_t tx = 0, ty = 0;
        tileOf(x, y, z, tx, ty);
        const uint8_t phase = (uint8_t)(hash3(wx, wy, wz, 10) & 255);
        auto vert = [&](int cu, int cv) {
            Vertex v;
            const glm::vec3 p = (c + tu * (cu ? half : -half) + tv * (cv ? half : -half) + POS_BIAS) * POS_SCALE;
            v.x = (uint16_t)std::clamp((int)std::lround(p.x), 0, 65535);
            v.y = (uint16_t)std::clamp((int)std::lround(p.y), 0, 65535);
            v.z = (uint16_t)std::clamp((int)std::lround(p.z), 0, 65535);
            v.nx = (int8_t)std::lround(n.x * 127.0f); v.ny = (int8_t)std::lround(n.y * 127.0f); v.nz = (int8_t)std::lround(n.z * 127.0f);
            v.corner = (uint8_t)(cu | (cv << 1) | ((var & 7) << 2));
            v.tileX = tx; v.tileY = ty;
            v.depth = (uint8_t)std::lround(depth * 255.0f);
            v.phase = phase;
            v.toCenter = packCenter(c + POS_BIAS - p / POS_SCALE);
            return v;
        };
        const Vertex a = vert(0, 0), bq = vert(1, 0), cq = vert(1, 1), d = vert(0, 1);
        grp[groupOf(n)].insert(grp[groupOf(n)].end(), { a, bq, cq, a, cq, d });
        key[groupOf(n)].push_back(rnd(wx, wy, wz, 11));
    }
    // each group's cards in a shuffled order, so the first part of it is an
    // even thinning of the whole (Settings > Card density: fewer drawn far off,
    // ChunkMesh::drawCards)
    for (int g = 0; g < GROUPS; g++) {
        if (starts) starts[g] = (uint32_t)out.size();
        std::vector<uint32_t> order(key[g].size());
        for (uint32_t i = 0; i < order.size(); i++) order[i] = i;
        std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return key[g][a] < key[g][b]; });
        for (uint32_t i : order) out.insert(out.end(), grp[g].begin() + i * 6, grp[g].begin() + i * 6 + 6);
    }
    if (starts) starts[GROUPS] = (uint32_t)out.size();
}


// The way build was before 2026-12-07 (the same bytes, slower)
template <class LeafFn, class TileFn, class OpenFn>
void buildPlain(int D, int wx0, int wy0, int wz0, const LeafFn& leafAt, const TileFn& tileOf, const OpenFn& open,
           std::vector<Vertex>& out, uint32_t* starts) {
    out.clear();
    std::vector<Vertex> grp[GROUPS];
    std::vector<float> key[GROUPS];           // (each card's place in a shuffled order: below)
    for (int y = 0; y < D; y++)
    for (int x = 0; x < D; x++)
    for (int z = 0; z < D; z++) {
        const int var = leafAt(x, y, z);
        if (var < 0) continue;
        // the crown's outside only
        if (!(open(x + 1, y, z) || open(x - 1, y, z) || open(x, y + 1, z) || open(x, y - 1, z) || open(x, y, z + 1) || open(x, y, z - 1))) continue;
        const int wx = wx0 + x, wy = wy0 + y, wz = wz0 + z;
        if (rnd(wx, wy, wz, 1) > DENSITY) continue;
        // out of the crown: away from where the leaves round it are (2 voxels each way)
        glm::vec3 g(0.0f); int leaves = 0, seen = 0;
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) for (int dz = -2; dz <= 2; dz++) {
            const int qx = std::clamp(x + dx, -1, D), qy = std::clamp(y + dy, -1, D), qz = std::clamp(z + dz, -1, D);
            seen++;
            if (leafAt(qx, qy, qz) >= 0) { g += glm::vec3((float)dx, (float)dy, (float)dz); leaves++; }
        }
        glm::vec3 n = glm::length(g) > 0.01f ? -glm::normalize(g) : glm::vec3(0.0f, 1.0f, 0.0f);
        n = glm::normalize(n + glm::vec3(0.0f, 0.25f, 0.0f));                 // (a crown's light leans up a little)
        const float depth = std::clamp(((float)leaves / (float)seen - 0.2f) / 0.6f, 0.0f, 1.0f);
        // where: the voxel's middle, a little out and about
        const glm::vec3 c = glm::vec3((float)x, (float)y, (float)z) + 0.5f + n * 0.6f +
                            (glm::vec3(rnd(wx, wy, wz, 2), rnd(wx, wy, wz, 3), rnd(wx, wy, wz, 4)) - 0.5f) * 0.9f;
        // the card's face: mostly toward the outside, tipped at random, turned at random in its plane
        glm::vec3 f = glm::normalize(n + (glm::vec3(rnd(wx, wy, wz, 5), rnd(wx, wy, wz, 6), rnd(wx, wy, wz, 7)) - 0.5f) * 1.6f);
        glm::vec3 t = std::fabs(f.y) < 0.95f ? glm::normalize(glm::cross(glm::vec3(0, 1, 0), f)) : glm::vec3(1, 0, 0);
        glm::vec3 b = glm::cross(f, t);
        const float spin = rnd(wx, wy, wz, 8) * 6.2831853f;
        const glm::vec3 tu = t * std::cos(spin) + b * std::sin(spin), tv = glm::cross(f, tu);
        const float half = 0.5f * (CARD_MIN + (CARD_MAX - CARD_MIN) * rnd(wx, wy, wz, 9));
        uint8_t tx = 0, ty = 0;
        tileOf(x, y, z, tx, ty);
        const uint8_t phase = (uint8_t)(hash3(wx, wy, wz, 10) & 255);
        auto vert = [&](int cu, int cv) {
            Vertex v;
            const glm::vec3 p = (c + tu * (cu ? half : -half) + tv * (cv ? half : -half) + POS_BIAS) * POS_SCALE;
            v.x = (uint16_t)std::clamp((int)std::lround(p.x), 0, 65535);
            v.y = (uint16_t)std::clamp((int)std::lround(p.y), 0, 65535);
            v.z = (uint16_t)std::clamp((int)std::lround(p.z), 0, 65535);
            v.nx = (int8_t)std::lround(n.x * 127.0f); v.ny = (int8_t)std::lround(n.y * 127.0f); v.nz = (int8_t)std::lround(n.z * 127.0f);
            v.corner = (uint8_t)(cu | (cv << 1) | ((var & 7) << 2));
            v.tileX = tx; v.tileY = ty;
            v.depth = (uint8_t)std::lround(depth * 255.0f);
            v.phase = phase;
            v.toCenter = packCenter(c + POS_BIAS - p / POS_SCALE);
            return v;
        };
        const Vertex a = vert(0, 0), bq = vert(1, 0), cq = vert(1, 1), d = vert(0, 1);
        grp[groupOf(n)].insert(grp[groupOf(n)].end(), { a, bq, cq, a, cq, d });
        key[groupOf(n)].push_back(rnd(wx, wy, wz, 11));
    }
    // each group's cards in a shuffled order, so the first part of it is an
    // even thinning of the whole (Settings > Card density: fewer drawn far off,
    // ChunkMesh::drawCards)
    for (int g = 0; g < GROUPS; g++) {
        if (starts) starts[g] = (uint32_t)out.size();
        std::vector<uint32_t> order(key[g].size());
        for (uint32_t i = 0; i < order.size(); i++) order[i] = i;
        std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return key[g][a] < key[g][b]; });
        for (uint32_t i : order) out.insert(out.end(), grp[g].begin() + i * 6, grp[g].begin() + i * 6 + 6);
    }
    if (starts) starts[GROUPS] = (uint32_t)out.size();
}

} // namespace leafcards
