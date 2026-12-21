#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#include <glm/glm.hpp>
#include "chunk/Chunk.h"

// ══════════════════════════════════════════════════════════
// Smooth ground — one skin over the land instead of cubes
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-01; Eddie: "for surface netting on the terrain. I
// think we should do that on all the blocks we use for our ground ...
// I would still like the terrain to be made out of voxels and stored as
// voxels. The surface netting is purely rendering. We should be able to
// go back to a simple rendering for testing")
//
// Drawing only: the world is the same voxels to walk on, mine and save.
// Settings > Ground (terrain_shape): 0 cubes as before, 1 this.
//
// How: what's solid (any opaque block) round a section, out to 3 voxels
// past its sides, is averaged over 5 x 5 x 5 (a voxel's "density": how
// much of its neighbourhood is solid). Where that crosses half, surface
// nets put the skin: one vertex in every cube of 8 voxel centres the
// surface passes through, at the average of where it crosses the cube's
// edges, and a quad for every pair of neighbouring voxels one either
// side of it. A flat floor comes out exactly where the cube tops were;
// a staircase of 1-voxel steps becomes a slope, and a 45-degree one a
// plane. Every section works from the same voxels round its border, so
// neighbours' skins meet without a crack.
//
// Who's drawn how:
//   - ground blocks (blocks.toml smooth = true) inside the averaged
//     solid: no cube faces; the skin covers them
//   - ground the averaging would leave outside (a slope's edge, a tower,
//     a 1-wide dirt wall) is held inside the skin (holdIn): nothing pokes
//     out as a cube, nothing disappears
//   - everything else solid (bricks, logs, planks): cubes as ever; the
//     skin counts them as solid, so the ground runs up to them
// A quad is only made where the ground is a smooth block (the raw voxel
// on the solid side, or for a dip the averaging filled, a smooth voxel
// beside or under it).
//
// Materials blend: a section keeps up to 8 ground materials (its "slots":
// each one's top and under tiles), and every vertex how much of each is
// round it (the top-most ground block in each of the 4 x 4 columns round
// it, near its height), so grass fades into sand over a few voxels. The
// vertices are shared (indexed triangles): about a sixth of the memory.

// 20 bytes. Position fixed point: (voxels from the section's corner + 4) * 128
struct SmoothVertex {
    uint16_t x = 0, y = 0, z = 0;
    int8_t   nx = 0, ny = 127, nz = 0;
    uint8_t  ao = 255;            // how open it is round here (255 open; ambient occlusion)
    uint8_t  w[8] = {};           // weight of each of the section's material slots (sum 255)
    uint8_t  pad2[2] = {};        // a round trunk's bark (render/TubeMesher.h): tile x, tile y + 1 (0, 0: the ground's slots)
};
static_assert(sizeof(SmoothVertex) == 20, "SmoothVertex is 20 bytes");

// What a section's skin is: the vertices, the triangles, and its materials
struct SmoothMesh {
    std::vector<SmoothVertex> verts;
    std::vector<uint32_t>     idx;          // 3 a triangle
    uint8_t  slots[8][4] = {};              // per slot: top tile x, y; under tile x, y
    uint16_t slotBlock[8] = {};             // per slot: the block (0: unused)
    void clear() { verts.clear(); idx.clear(); for (auto& s : slots) for (auto& c : s) c = 0; for (auto& b : slotBlock) b = 0; }
    bool empty() const { return idx.empty(); }
};

namespace smooth {

// ── A plant's ground normal in 5 bits (Mesher.h sprites(): the skin's slope
// under it; shaders/chunk.vert groundDir decodes it the same way).
// 0 straight up, then rings of directions tipped 18, 35, 50 and 65 degrees
// (8, 8, 8 and 7 of them round the ring)
inline glm::vec3 groundDir(int code) {
    if (code <= 0 || code > 31) return glm::vec3(0.0f, 1.0f, 0.0f);
    static const float TILT[4] = { 18.0f, 35.0f, 50.0f, 65.0f };
    const int r = code <= 8 ? 0 : code <= 16 ? 1 : code <= 24 ? 2 : 3;
    const int k = code - 1 - r * 8, n = r == 3 ? 7 : 8;
    const float t = glm::radians(TILT[r]), az = (float)k * 6.2831853f / (float)n;
    return glm::vec3(std::sin(t) * std::cos(az), std::cos(t), std::sin(t) * std::sin(az));
}
inline int groundCode(glm::vec3 n) {
    int best = 0; float bd = -2.0f;
    for (int c = 0; c < 32; c++) { const float d = glm::dot(groundDir(c), n); if (d > bd) { bd = d; best = c; } }
    return best;
}


constexpr int   R     = 2;                       // averaging radius (5 x 5 x 5)
constexpr int   HALO  = R + 1;                   // voxels read past each side
constexpr int   FULL  = (2 * R + 1) * (2 * R + 1) * (2 * R + 1);   // 125
constexpr float ISO   = FULL * 0.5f;             // half solid
constexpr float POS_SCALE = 128.0f, POS_BIAS = 4.0f;

inline glm::vec3 position(const SmoothVertex& v) {
    return glm::vec3(v.x, v.y, v.z) / POS_SCALE - POS_BIAS;
}

// The 27 sections round this one: around[(dy + 1) * 9 + (dx + 1) * 3 + (dz + 1)]
// (null: open air, or for the one under the bottom of the world, solid)
using Around = std::array<std::shared_ptr<const RleData>, 27>;

// Every ground voxel is kept inside the skin (Eddie, 2026-12-01: "single
// block towers poke out ... gaps between terrain and some trees"): one the
// averaging left outside is held in, a little if it nearly made it (a
// slope's edge: the slope stays smooth), firmly if it's thin (a tower, a
// 1-wide wall: a rounded lump, never a cube and never gone). 'd' its averaged
// density; the density it gets
// A ground voxel on the water's edge (open air over it, water beside it at
// its height) isn't held in: the skin there slopes down under the water,
// so the shoreline is where the two cross, a curve, not the voxels' steps
// (the water's top reaches over it: render/Mesher.h emitShore). 3 marks
// water in the solid grids (it counts as open in the sums)
constexpr uint8_t WATER_CELL = 3;
template <class At>
inline bool onShore(const At& at, int x, int y, int z) {
    if (at(x, y + 1, z) != 0) return false;
    return at(x + 1, y, z) == WATER_CELL || at(x - 1, y, z) == WATER_CELL || at(x, y, z + 1) == WATER_CELL || at(x, y, z - 1) == WATER_CELL;
}
// A continuous hard floor already covers the crossing, even where the
// density bends up against furniture. Preserve skirts along exposed edges.
template<class Hard>
inline bool floorInterior(int x,int y,int z,const Hard& hard) {
    for(int i=x-1;i<=x+1;i++) for(int j=z-1;j<=z+1;j++)
        if(!hard(i,y,j)) return false;
    return true;
}
// A flat crossing puts all four surface-net vertices exactly on the
// corners of the block top. Keep non-planar skirts at walls and slopes.
template<class Density>
inline bool flatBlockTop(int x, int y, int z, const Density& sample) {
    constexpr int plane = (2 * R + 1) * (2 * R + 1);
    for (int i = x - 1; i <= x + 1; ++i)
    for (int j = z - 1; j <= z + 1; ++j)
        if (sample(i, y, j) != (R + 1) * plane || sample(i, y + 1, j) != R * plane)
            return false;
    return true;
}

inline float holdIn(float d) {
    if (d > ISO) return d;
    return std::min((float)FULL, ISO + 1.0f + 0.6f * (ISO - d));
}

// Where a cube's vertex goes from its 8 corner densities (corner k at
// (k & 1, k >> 1 & 1, k >> 2 & 1)): the average of where the surface
// crosses its edges, in the cube (0..1); and the normal. False if the
// surface doesn't pass through it. Shared by the mesher and Query, so a
// height asked for is exactly what's drawn
inline bool cubeVertex(const float d[8], glm::vec3& at, glm::vec3& nrm) {
    int mask = 0;
    for (int k = 0; k < 8; k++) if (d[k] > ISO) mask |= 1 << k;
    if (mask == 0 || mask == 255) return false;
    static const int E[12][2] = { {0,1},{2,3},{4,5},{6,7}, {0,2},{1,3},{4,6},{5,7}, {0,4},{1,5},{2,6},{3,7} };
    glm::vec3 sum(0.0f); int n = 0;
    for (const auto& e : E) {
        const bool a = (mask >> e[0]) & 1, b = (mask >> e[1]) & 1;
        if (a == b) continue;
        const float tt = std::clamp((ISO - d[e[0]]) / (d[e[1]] - d[e[0]]), 0.0f, 1.0f);
        const glm::vec3 pa((float)(e[0] & 1), (float)((e[0] >> 1) & 1), (float)((e[0] >> 2) & 1));
        const glm::vec3 pb((float)(e[1] & 1), (float)((e[1] >> 1) & 1), (float)((e[1] >> 2) & 1));
        sum += pa + (pb - pa) * tt;
        n++;
    }
    at = sum / (float)n;
    glm::vec3 g(0.0f);
    for (int k = 0; k < 8; k++) {
        g.x += (k & 1) ? d[k] : -d[k];
        g.y += ((k >> 1) & 1) ? d[k] : -d[k];
        g.z += ((k >> 2) & 1) ? d[k] : -d[k];
    }
    nrm = glm::length(g) > 1e-4f ? -glm::normalize(g) : glm::vec3(0.0f, 1.0f, 0.0f);
    return true;
}

struct Tables {
    // per block id
    const std::vector<uint8_t>* solid = nullptr;     // opaque
    const std::vector<uint8_t>* smooth = nullptr;    // smooth ground (and drawn that way now)
    const std::vector<std::array<uint8_t, 4>>* tiles = nullptr;   // top x, y, under x, y
};

class Mesher {
public:
    static constexpr int D  = VOXEL_DIM;
    static constexpr int SN = D + 2 * HALO;          // solid grid a side (-HALO .. D + HALO - 1)
    static constexpr int DN = D + 2;                 // density a side (-1 .. D)

    // the solid grid, the sums along the way, the density
    std::vector<uint8_t> solidG, sumZ, sumXZ, dens;
    std::vector<int> run, rowXZ;                     // the y sums of the layer being made; the x sums of a row
    std::vector<int32_t> cubeVert;                   // a cube's vertex (index into verts), -1 none yet, -2 none
    struct CV { glm::vec3 p, n; uint8_t tile[4]; };
    std::vector<CV> verts;

    static int sidx(int x, int y, int z) { return ((y + HALO) * SN + (x + HALO)) * SN + (z + HALO); }
    static int didx(int x, int y, int z) { return ((y + 1) * DN + (x + 1)) * DN + (z + 1); }
    static int cidx(int x, int y, int z) { return ((y + 1) * (DN - 1) + (x + 1)) * (DN - 1) + (z + 1); }   // cubes -1 .. D-1

    uint8_t density(int x, int y, int z) const { return dens[(size_t)didx(x, y, z)]; }

    // After skin(): how high the drawn skin is over the middle of voxel
    // column (x, z), where it crosses between voxel k and k + 1 (the quad
    // of the 4 cubes round that edge, cut along its shorter diagonal: the
    // middle is on the diagonal). False if no skin was made there
    bool skinHeight(int x, int k, int z, float& h) const {
        if (x < 0 || z < 0 || x >= D || z >= D || k < -1 || k >= D - 1 || cubeVert.empty()) return false;
        int32_t v[4];
        static const int ORD[4][2] = { {-1,-1}, {0,-1}, {0,0}, {-1,0} };      // (z, x), as skin() walks them for a = y
        for (int i = 0; i < 4; i++) {
            const int cz = z + ORD[i][0], cx = x + ORD[i][1];
            if (cx < -1 || cz < -1) return false;
            v[i] = cubeVert[(size_t)cidx(cx, k, cz)];
            if (v[i] < 0 || (size_t)v[i] >= verts.size()) return false;
        }
        const glm::vec3 &A = verts[(size_t)v[0]].p, &B = verts[(size_t)v[1]].p, &C = verts[(size_t)v[2]].p, &Dd = verts[(size_t)v[3]].p;
        h = glm::dot(A - C, A - C) <= glm::dot(B - Dd, B - Dd) ? (A.y + C.y) * 0.5f : (B.y + Dd.y) * 0.5f;
        return true;
    }
    // The skin's normal there (the same quad as skinHeight; up, not down)
    bool skinNormal(int x, int k, int z, glm::vec3& n) const {
        if (x < 0 || z < 0 || x >= D || z >= D || k < -1 || k >= D - 1 || cubeVert.empty()) return false;
        int32_t v[4];
        static const int ORD[4][2] = { {-1,-1}, {0,-1}, {0,0}, {-1,0} };
        for (int i = 0; i < 4; i++) {
            const int cz = z + ORD[i][0], cx = x + ORD[i][1];
            if (cx < -1 || cz < -1) return false;
            v[i] = cubeVert[(size_t)cidx(cx, k, cz)];
            if (v[i] < 0 || (size_t)v[i] >= verts.size()) return false;
        }
        const glm::vec3 &A = verts[(size_t)v[0]].p, &B = verts[(size_t)v[1]].p, &C = verts[(size_t)v[2]].p, &Dd = verts[(size_t)v[3]].p;
        glm::vec3 c = glm::cross(C - A, Dd - B);
        if (glm::dot(c, c) < 1e-8f) return false;
        n = glm::normalize(c);
        if (n.y < 0.0f) n = -n;
        return true;
    }
    bool    inside(int x, int y, int z) const { return dens[(size_t)didx(x, y, z)] > ISO; }

    // 1. The density over the section and one voxel round it. 'vol' is the
    //    mesher's padded volume (the section, cuts made; pidx gives the index)
    template <class PIdx>
    void density(const uint16_t* vol, PIdx pidx, const Around& around, bool bottomOfWorld, const Tables& t) {
        const std::vector<uint8_t>& sol = *t.solid;
        const std::vector<uint8_t>& smo = *t.smooth;
        // 0 open, 1 solid, 2 solid smooth ground, 3 water (open, for onShore)
        auto solidId = [&](uint16_t id) -> uint8_t {
            if (id == BLOCK_WATER) return WATER_CELL;
            return id < sol.size() && sol[id] ? (id < smo.size() && smo[id] ? 2 : 1) : 0;
        };
        solidG.assign((size_t)SN * SN * SN, 0);
        for (int y = -HALO; y < D + HALO; y++)
        for (int x = -HALO; x < D + HALO; x++) {
            const int sy = y < 0 ? 0 : y >= D ? 2 : 1, sx = x < 0 ? 0 : x >= D ? 2 : 1;
            const int ly = y - (sy - 1) * D, lx = x - (sx - 1) * D;
            for (int z = -HALO; z < D + HALO; z++) {
                const int sz = z < 0 ? 0 : z >= D ? 2 : 1;
                uint8_t v;
                if (sx == 1 && sy == 1 && sz == 1) v = solidId(vol[(size_t)pidx(x, y, z)]);
                else {
                    const RleData* r = around[(size_t)(sy * 9 + sx * 3 + sz)].get();
                    if (!r) v = (sy == 0 && bottomOfWorld) ? 1 : 0;
                    else v = solidId(r->at((uint32_t)Chunk::index(lx, ly, z - (sz - 1) * D)));
                }
                solidG[(size_t)sidx(x, y, z)] = v;
            }
        }
        if (plainSums) { plainDensity(); return; }
        // all solid or all open round about (deep rock, open sky): the density is the same
        // everywhere, no sums needed (a solid ground voxel's is already over ISO: holdIn keeps it)
        {
            size_t solidN = 0, waterN = 0;
            for (uint8_t g : solidG) { solidN += (g == 1 || g == 2); waterN += g == WATER_CELL; }
            if (solidN == solidG.size() || (solidN == 0 && waterN == 0)) {
                const uint8_t v = solidN ? (uint8_t)FULL : 0;
                dens.assign((size_t)DN * DN * DN, v);
                for (uint8_t& l : layer) l = solidN ? 1 : 0;
                return;
            }
        }
        // the 5 x 5 x 5 sums, one axis at a time, each a running sum along its
        // line (the next voxel in, the last one out: the same sums as adding
        // up the 2R + 1 each time, a few times quicker. 2026-12-04)
        sumZ.assign(solidG.size(), 0);
        auto solidAt = [&](int x, int y, int z) -> int { const uint8_t g = solidG[(size_t)sidx(x, y, z)]; return (g == 1 || g == 2) ? 1 : 0; };
        for (int y = -HALO; y < D + HALO; y++)
        for (int x = -HALO; x < D + HALO; x++) {
            int sum = 0;
            for (int k = -R; k <= R; k++) sum += solidAt(x, y, -1 + k);
            for (int z = -1; z <= D; z++) {
                sumZ[(size_t)sidx(x, y, z)] = (uint8_t)sum;
                if (z < D) sum += solidAt(x, y, z + R + 1) - solidAt(x, y, z - R);
            }
        }
        sumXZ.assign(solidG.size(), 0);
        rowXZ.assign((size_t)DN, 0);
        for (int y = -HALO; y < D + HALO; y++) {
            for (int z = 0; z < DN; z++) rowXZ[(size_t)z] = 0;
            for (int k = -R; k <= R; k++) { const uint8_t* a = &sumZ[(size_t)sidx(-1 + k, y, -1)]; for (int z = 0; z < DN; z++) rowXZ[(size_t)z] += a[z]; }
            for (int x = -1; x <= D; x++) {
                uint8_t* o = &sumXZ[(size_t)sidx(x, y, -1)];
                for (int z = 0; z < DN; z++) o[z] = (uint8_t)rowXZ[(size_t)z];
                if (x < D) {
                    const uint8_t* in = &sumZ[(size_t)sidx(x + R + 1, y, -1)];
                    const uint8_t* out = &sumZ[(size_t)sidx(x - R, y, -1)];
                    for (int z = 0; z < DN; z++) rowXZ[(size_t)z] += (int)in[z] - (int)out[z];
                }
            }
        }
        // (and up: a layer's sums from the one under it, a whole layer at a time)
        run.assign((size_t)DN * DN, 0);
        for (int x = -1; x <= D; x++)
        for (int z = -1; z <= D; z++) {
            int sum = 0;
            for (int k = -R; k <= R; k++) sum += sumXZ[(size_t)sidx(x, -1 + k, z)];
            run[(size_t)((x + 1) * DN + (z + 1))] = sum;
        }
        dens.assign((size_t)DN * DN * DN, 0);
        for (int y = -1; y <= D; y++) {
            int in = 0;
            if (y > -1)
                for (int x = -1; x <= D; x++) {
                    const uint8_t* up = &sumXZ[(size_t)sidx(x, y + R, -1)];
                    const uint8_t* out = &sumXZ[(size_t)sidx(x, y - R - 1, -1)];
                    int* r = &run[(size_t)((x + 1) * DN)];
                    for (int z = 0; z < DN; z++) r[z] += (int)up[z] - (int)out[z];
                }
            for (int x = -1; x <= D; x++)
            for (int z = -1; z <= D; z++) {
                int s = run[(size_t)((x + 1) * DN + (z + 1))];
                if (solidG[(size_t)sidx(x, y, z)] == 2 &&                               // ground: inside the skin,
                    !onShore([&](int ax, int ay, int az) { return solidG[(size_t)sidx(ax, ay, az)]; }, x, y, z))   // (not on the water's edge)
                    s = (int)holdIn((float)s);
                dens[(size_t)didx(x, y, z)] = (uint8_t)s;
                in += s > ISO ? 1 : 0;
            }
            // the layer: all outside (0), all inside (1), or the surface goes through it (2)
            layer[(size_t)(y + 1)] = in == 0 ? 0 : in == DN * DN ? 1 : 2;
        }
    }
    uint8_t layer[DN] = {};       // per density layer (y + 1): 0 all out, 1 all in, 2 mixed

    // The sums as they were first written: each voxel adds up its 2R + 1 every
    // time (slow; smooth_test sets plainSums to check the running sums give the
    // very same density, mesh for mesh)
    static inline bool plainSums = false;
    void plainDensity() {
        sumZ.assign(solidG.size(), 0);
        for (int y = -HALO; y < D + HALO; y++)
        for (int x = -HALO; x < D + HALO; x++)
        for (int z = -1; z <= D; z++) {
            int s = 0;
            for (int k = -R; k <= R; k++) { const uint8_t g = solidG[(size_t)sidx(x, y, z + k)]; s += (g == 1 || g == 2) ? 1 : 0; }
            sumZ[(size_t)sidx(x, y, z)] = (uint8_t)s;
        }
        sumXZ.assign(solidG.size(), 0);
        for (int y = -HALO; y < D + HALO; y++)
        for (int x = -1; x <= D; x++)
        for (int z = -1; z <= D; z++) {
            int s = 0;
            for (int k = -R; k <= R; k++) s += sumZ[(size_t)sidx(x + k, y, z)];
            sumXZ[(size_t)sidx(x, y, z)] = (uint8_t)s;
        }
        dens.assign((size_t)DN * DN * DN, 0);
        for (int y = -1; y <= D; y++) {
            int in = 0;
            for (int x = -1; x <= D; x++)
            for (int z = -1; z <= D; z++) {
                int s = 0;
                for (int k = -R; k <= R; k++) s += sumXZ[(size_t)sidx(x, y + k, z)];
                if (solidG[(size_t)sidx(x, y, z)] == 2 &&
                    !onShore([&](int ax, int ay, int az) { return solidG[(size_t)sidx(ax, ay, az)]; }, x, y, z))
                    s = (int)holdIn((float)s);
                dens[(size_t)didx(x, y, z)] = (uint8_t)s;
                in += s > ISO ? 1 : 0;
            }
            layer[(size_t)(y + 1)] = in == 0 ? 0 : in == DN * DN ? 1 : 2;
        }
    }

    // 2. The skin. 'vol' is the mesher's padded volume (raw block ids, -1 .. D
    //    a side; pidx gives the index)
    template <class PIdx>
    void skin(const uint16_t* vol, PIdx pidx, const Tables& t, SmoothMesh& out) {
        out.clear();
        const std::vector<uint8_t>& smo = *t.smooth;
        const auto& tiles = *t.tiles;
        auto isSmooth = [&](uint16_t id) { return id < smo.size() && smo[id]; };
        auto isSolid = [&](uint16_t id) { return id != 0 && id < t.solid->size() && (*t.solid)[id]; };
        auto raw = [&](int x, int y, int z) { return vol[(size_t)pidx(x, y, z)]; };
        auto rawC = [&](int x, int y, int z) -> uint16_t {          // (clamped into the padded volume)
            return raw(std::clamp(x, -1, D), std::clamp(y, -1, D), std::clamp(z, -1, D)); };

        // only the layers the surface is in or next to: a layer that's all one
        // thing, with the one above it the same thing, has nothing
        auto quiet = [&](int y) { return layer[(size_t)(y + 1)] != 2 && (y + 1 > D || layer[(size_t)(y + 2)] == layer[(size_t)(y + 1)]); };
        int ylo = D, yhi = -2;
        for (int y = -1; y < D; y++) if (!quiet(y)) { ylo = std::min(ylo, y); yhi = std::max(yhi, y); }
        if (yhi < ylo) return;
        const int cylo = std::max(-1, ylo - 1), cyhi = std::min(D - 1, yhi + 1);     // cubes reach one layer down
        const size_t perLayer = (size_t)(DN - 1) * (DN - 1);
        if (cubeVert.size() != perLayer * (DN - 1)) cubeVert.assign(perLayer * (DN - 1), -1);
        else std::fill(cubeVert.begin() + (std::ptrdiff_t)((size_t)(cylo + 1) * perLayer),
                       cubeVert.begin() + (std::ptrdiff_t)((size_t)(cyhi + 2) * perLayer), -1);
        verts.clear();

        // a smooth block to colour the ground at voxel (x, y, z): itself, else
        // under it, else beside it (a dip the averaging filled in). 0: none
        auto groundAt = [&](int x, int y, int z) -> uint16_t {
            const uint16_t id = raw(x, y, z);
            if (isSmooth(id)) return id;
            if (isSolid(id)) {
                // a cube block: drawn as one, but its bottom course, standing on
                // ground, takes the skin (the ground runs into the wall or trunk:
                // no slit at its foot)
                if (y > -1 && isSmooth(raw(x, y - 1, z))) return raw(x, y - 1, z);
                return 0;
            }
            // open air the averaging filled (a hollow, the foot of a wall): the
            // ground under it (up to 3 down), else beside it
            for (int dy = 1; dy <= 3 && y - dy >= -1; dy++) {
                const uint16_t q = raw(x, y - dy, z);
                if (isSmooth(q)) return q;
                if (isSolid(q)) break;
            }
            static const int N[5][3] = { {-1,0,0}, {1,0,0}, {0,0,-1}, {0,0,1}, {0,1,0} };
            for (const auto& o : N) {
                const int qx = x + o[0], qy = y + o[1], qz = z + o[2];
                if (qx < -1 || qy < -1 || qz < -1 || qx > D || qy > D || qz > D) continue;
                const uint16_t q = raw(qx, qy, qz);
                if (isSmooth(q)) return q;
            }
            return 0;
        };

        // the section's material slots, filled as materials turn up (past 8:
        // the first slot stands in)
        int slotsUsed = 0;
        auto slotOf = [&](uint16_t id) -> int {
            for (int k = 0; k < slotsUsed; k++) if (out.slotBlock[k] == id) return k;
            if (slotsUsed == 8) return 0;
            out.slotBlock[slotsUsed] = id;
            std::memcpy(out.slots[slotsUsed], tiles[id < tiles.size() ? id : 0].data(), 4);
            return slotsUsed++;
        };

        // the vertex in cube (x, y, z) (its corners: voxel centres x..x+1 ...)
        auto vertexIn = [&](int x, int y, int z, uint16_t fallback) -> int32_t {
            int32_t& slot = cubeVert[(size_t)cidx(x, y, z)];
            if (slot >= 0) return slot;
            float d[8];
            for (int k = 0; k < 8; k++) d[k] = density(x + (k & 1), y + ((k >> 1) & 1), z + ((k >> 2) & 1));
            glm::vec3 in, nrm;
            if (!cubeVertex(d, in, nrm)) return -1;
            const glm::vec3 p = glm::vec3((float)x, (float)y, (float)z) + in + 0.5f;   // (+0.5: voxel centres)
            // its materials: in each of the 4 x 4 columns round it, the top-most
            // ground block near its height (y - 1 .. y + 2)
            int cnt[8] = {}; int total = 0;
            for (int cx = x - 1; cx <= x + 2; cx++)
            for (int cz = z - 1; cz <= z + 2; cz++)
                for (int cy = y + 2; cy >= y - 1; cy--) {
                    const uint16_t id = rawC(cx, cy, cz);
                    if (isSmooth(id)) { cnt[slotOf(id)]++; total++; break; }
                    if (isSolid(id)) break;                  // a cube block on top: not ground here
                }
            if (total == 0) { cnt[slotOf(fallback)] = 1; total = 1; }
            SmoothVertex sv;
            // ambient occlusion: how much more solid there is round it than its own
            // slope accounts for. Samples 2 voxels out along the normal, there
            // and 4 voxels along the slope four ways; a sample at distance t over
            // a plane would read e(t) solid (the 5-voxel box dipping under it);
            // anything over that is something else closing in (a wall, the far
            // side of a hollow). 255 open .. 89 shut in
            {
                auto densAt = [&](glm::vec3 a) {
                    const glm::ivec3 s = glm::clamp(glm::ivec3(glm::floor(a)), glm::ivec3(-1), glm::ivec3(D));
                    return std::min(1.0f, (float)density(s.x, s.y, s.z) / (float)FULL);
                };
                const float T = 2.0f, expect = std::clamp((R + 0.5f - T) / (2.0f * R + 1.0f), 0.0f, 1.0f);
                glm::vec3 tx = glm::vec3(1, 0, 0) - nrm * nrm.x, tz = glm::vec3(0, 0, 1) - nrm * nrm.z;
                tx = glm::length(tx) > 0.1f ? glm::normalize(tx) : glm::vec3(0, 1, 0);
                tz = glm::length(tz) > 0.1f ? glm::normalize(tz) : glm::vec3(0, 1, 0);
                const glm::vec3 o = p + nrm * T;
                const glm::vec3 S[5] = { o, o + tx * 4.0f, o - tx * 4.0f, o + tz * 4.0f, o - tz * 4.0f };
                float occ = 0.0f;
                for (const glm::vec3& a : S) occ += std::max(0.0f, densAt(a) - expect);
                occ /= 5.0f;
                sv.ao = (uint8_t)std::lround(255.0f * std::clamp(1.0f - occ * 2.6f, 0.35f, 1.0f));
            }
            const glm::vec3 q = (p + POS_BIAS) * POS_SCALE;
            sv.x = (uint16_t)std::lround(q.x); sv.y = (uint16_t)std::lround(q.y); sv.z = (uint16_t)std::lround(q.z);
            sv.nx = (int8_t)std::lround(nrm.x * 127.0f); sv.ny = (int8_t)std::lround(nrm.y * 127.0f); sv.nz = (int8_t)std::lround(nrm.z * 127.0f);
            int given = 0, most = 0;
            for (int k = 0; k < 8; k++) { sv.w[k] = (uint8_t)(cnt[k] * 255 / total); given += sv.w[k]; if (cnt[k] > cnt[most]) most = k; }
            sv.w[most] = (uint8_t)(sv.w[most] + (255 - given));
            slot = (int32_t)out.verts.size();
            out.verts.push_back(sv);
            verts.push_back({ p, nrm, {} });
            return slot;
        };

        static const int ORD[4][2] = { {-1,-1}, {0,-1}, {0,0}, {-1,0} };
        // every pair of neighbouring voxels, one inside and one out, where the
        // inside one is this section's
        for (int y = ylo; y <= yhi; y++)
        for (int x = -1; x < D; x++)
        for (int z = -1; z < D; z++) {
            const bool s0 = inside(x, y, z);
            for (int a = 0; a < 3; a++) {
                glm::ivec3 p(x, y, z), q = p; q[a]++;
                const bool s1 = inside(q.x, q.y, q.z);
                if (s0 == s1) continue;
                const glm::ivec3 in = s0 ? p : q;
                if (in.x < 0 || in.y < 0 || in.z < 0 || in.x >= D || in.y >= D || in.z >= D) continue;
                const uint16_t mat = groundAt(in.x, in.y, in.z);
                if (!mat) continue;
                // The opaque cube already owns this face. Skip even vertex allocation.
                if (a == 1 && s0 && raw(x, y, z) != mat && isSolid(raw(x, y, z)) &&
                    !isSolid(raw(x, y + 1, z)) &&
                    (floorInterior(x,y,z,[&](int i,int j,int k){
                        const auto id=raw(i,j,k);
                        return isSolid(id) && !isSmooth(id);
                    }) || flatBlockTop(x, y, z, [&](int i, int j, int k) { return density(i, j, k); })))
                    continue;
                const int b = (a + 1) % 3, c = (a + 2) % 3;
                int32_t v[4]; bool ok = true;
                for (int k = 0; k < 4; k++) {
                    glm::ivec3 cc = p;
                    cc[b] += ORD[k][0]; cc[c] += ORD[k][1];
                    v[k] = vertexIn(cc.x, cc.y, cc.z, mat);
                    if (v[k] < 0) { ok = false; break; }
                }
                if (!ok) continue;
                uint32_t o[4];
                if (s0) { o[0] = (uint32_t)v[0]; o[1] = (uint32_t)v[1]; o[2] = (uint32_t)v[2]; o[3] = (uint32_t)v[3]; }
                else    { o[0] = (uint32_t)v[0]; o[1] = (uint32_t)v[3]; o[2] = (uint32_t)v[2]; o[3] = (uint32_t)v[1]; }
                const glm::vec3 &A = verts[o[0]].p, &B = verts[o[1]].p, &C = verts[o[2]].p, &Dd = verts[o[3]].p;
                // split along the shorter diagonal
                if (glm::dot(A - C, A - C) <= glm::dot(B - Dd, B - Dd))
                    out.idx.insert(out.idx.end(), { o[0], o[1], o[2], o[0], o[2], o[3] });
                else
                    out.idx.insert(out.idx.end(), { o[0], o[1], o[3], o[1], o[2], o[3] });
            }
        }
    }
};

// ── Asking where the drawn ground is ──────────────────────
// The skin's height under a point, from the voxels round it, with the same
// sums, vertices and triangles as the mesher (for the characters' feet and
// ragdolls: Eddie, "our ragdoll and animations need to collide with the
// mesh, but not the hitboxes"). World coordinates. 'solid' says whether a
// voxel counts as solid (any opaque block), 'smoothAt' whether it's ground
// drawn smooth. Looks for ground within 'reach' voxels of y. False where
// the ground there is cubes (built blocks, thin ground) or there's none
// near: then the voxels are the ground.
struct NoWater { bool operator()(int, int, int) const { return false; } };
// The same in two steps, so the answers can be kept (world/GroundCache.h):
// groundQuads works out the skin's quad over each of the 9 columns round
// (fx, fz) (the top crossing at or under yhi, from ylo), and pickGround finds
// the point under them. groundHeight is the two together.
struct GroundQuad { bool ok = false; glm::vec3 V[4], N[4]; };
// the columns' order: ox in { 0, -1, 1 }, then oz in { 0, -1, 1 }
inline void groundColumn(int i, int fx, int fz, int& qx, int& qz) {
    static const int O[3] = { 0, -1, 1 };
    qx = fx + O[i / 3]; qz = fz + O[i % 3];
}
template <class SolidFn, class SmoothFn, class WaterFn>
inline bool groundQuads(const SolidFn& solid, const SmoothFn& smoothAt, const WaterFn& waterAt,
                        int fx, int fz, int ylo, int yhi, GroundQuad out[9]) {
    // the solid voxels round (samples fx-2 .. fx+2, ylo-1 .. yhi+2, and R round them)
    const int X0 = fx - 2 - R, Z0 = fz - 2 - R, Y0 = ylo - 1 - R;
    const int NX = 5 + 2 * R, NZ = 5 + 2 * R, NY = (yhi + 2 - (ylo - 1) + 1) + 2 * R;
    for (int i = 0; i < 9; i++) out[i].ok = false;
    if (NY > 40) return false;
    uint8_t S[9][40][9];
    for (int ix = 0; ix < NX; ix++) for (int iy = 0; iy < NY; iy++) for (int iz = 0; iz < NZ; iz++)
        S[ix][iy][iz] = solid(X0 + ix, Y0 + iy, Z0 + iz) ? (smoothAt(X0 + ix, Y0 + iy, Z0 + iz) ? 2 : 1)
                      : waterAt(X0 + ix, Y0 + iy, Z0 + iz) ? WATER_CELL : 0;
    auto dens = [&](int vx, int vy, int vz) -> float {
        int s = 0;
        const int bx = vx - X0, by = vy - Y0, bz = vz - Z0;
        for (int dx = -R; dx <= R; dx++) for (int dy = -R; dy <= R; dy++) for (int dz = -R; dz <= R; dz++)
            s += (S[bx + dx][by + dy][bz + dz] == 1 || S[bx + dx][by + dy][bz + dz] == 2) ? 1 : 0;
        const bool shore = onShore([&](int ax, int ay, int az) { return S[ax][ay][az]; }, bx, by, bz);
        return S[bx][by][bz] == 2 && !shore ? (float)(int)holdIn((float)s) : (float)s;   // (as the mesher: ground held in)
    };
    for (int i = 0; i < 9; i++) {
        int qx, qz;
        groundColumn(i, fx, fz, qx, qz);
        // where this column crosses from inside to out: the top one at or under yhi
        int k = yhi;
        float dk1 = dens(qx, k + 1, qz);
        for (; k >= ylo; k--) {
            const float dk = dens(qx, k, qz);
            if (dk > ISO && dk1 <= ISO) break;
            dk1 = dk;
        }
        if (k < ylo) continue;
        // drawn as skin? (the mesher's rule: the inside voxel smooth ground, or
        // air the averaging filled with smooth ground beside or under it)
        bool ok = false;
        if (solid(qx, k, qz)) ok = smoothAt(qx, k, qz) || (solid(qx, k - 1, qz) && smoothAt(qx, k - 1, qz));   // bottom course can close a gap
        else {
            for (int dy = 1; dy <= 3 && !ok; dy++) {
                if (!solid(qx, k - dy, qz)) continue;
                ok = smoothAt(qx, k - dy, qz);
                break;
            }
            static const int N5[5][3] = { {-1,0,0}, {1,0,0}, {0,0,-1}, {0,0,1}, {0,1,0} };
            for (const auto& o : N5) if (!ok && solid(qx + o[0], k + o[1], qz + o[2]) && smoothAt(qx + o[0], k + o[1], qz + o[2])) ok = true;
        }
        // skin with a cube block sitting on it is hidden inside the block (its
        // skirt): the ground there is the block's top, not this
        if (ok && S[qx - X0][k - Y0][qz - Z0] == 1 &&
            (floorInterior(qx,k,qz,[&](int x,int y,int z){return S[x-X0][y-Y0][z-Z0]==1;}) ||
             flatBlockTop(qx, k, qz, dens))) ok = false;
        if (ok && solid(qx, k + 1, qz) && !smoothAt(qx, k + 1, qz)) ok = false;
        if (!ok) continue;
        // the quad's 4 vertices: cubes (qx-1 .. qx, k, qz-1 .. qz), in the mesher's order
        static const int ORD[4][2] = { {-1,-1}, {0,-1}, {0,0}, {-1,0} };      // (z, x) offsets
        GroundQuad& g = out[i];
        for (int q = 0; q < 4 && ok; q++) {
            const int cz = qz + ORD[q][0], cx = qx + ORD[q][1];
            float d[8];
            for (int c = 0; c < 8; c++) d[c] = dens(cx + (c & 1), k + ((c >> 1) & 1), cz + ((c >> 2) & 1));
            glm::vec3 in;
            if (!cubeVertex(d, in, g.N[q])) { ok = false; break; }
            g.V[q] = glm::vec3((float)cx, (float)k, (float)cz) + in + 0.5f;
        }
        g.ok = ok;
    }
    return true;
}
// The point (x, z) under the quads: each tried in order, the one holding it wins
inline bool pickGround(const GroundQuad* const q[9], float x, float z, float& h, glm::vec3* normal = nullptr) {
    float best = -1e9f;
    for (int i = 0; i < 9; i++) {
        if (best >= -1e-4f) break;                       // (held already)
        if (!q[i] || !q[i]->ok) continue;
        const glm::vec3* V = q[i]->V;
        const glm::vec3* N = q[i]->N;
        // split along the shorter diagonal as the mesher does; the triangle under the point
        const bool diag02 = glm::dot(V[0] - V[2], V[0] - V[2]) <= glm::dot(V[1] - V[3], V[1] - V[3]);
        const int T[2][3] = { { 0, 1, diag02 ? 2 : 3 }, { diag02 ? 0 : 1, 2, 3 } };
        for (const auto& t : T) {
            const glm::vec3 &a = V[t[0]], &b = V[t[1]], &c = V[t[2]];
            const float den = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
            if (std::fabs(den) < 1e-6f) continue;
            float l1 = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / den;
            float l2 = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / den;
            float l3 = 1.0f - l1 - l2;
            const float out = std::min(l1, std::min(l2, l3));      // how far outside (negative)
            if (out <= best) continue;
            best = out;
            // (a point just off every quad: held to the nearest one's edge)
            l1 = std::max(l1, 0.0f); l2 = std::max(l2, 0.0f); l3 = std::max(l3, 0.0f);
            const float sum = l1 + l2 + l3;
            l1 /= sum; l2 /= sum; l3 /= sum;
            h = l1 * a.y + l2 * b.y + l3 * c.y;
            if (normal) *normal = glm::normalize(N[t[0]] * l1 + N[t[1]] * l2 + N[t[2]] * l3);
        }
    }
    return best > -1e8f;
}
// The rows a query at height y looks through (reach: how far up and down)
inline void groundRows(float y, int reach, int& ylo, int& yhi) { ylo = (int)std::floor(y) - reach - 1; yhi = (int)std::floor(y) + reach; }

template <class SolidFn, class SmoothFn, class WaterFn = NoWater>
inline bool groundHeight(const SolidFn& solid, const SmoothFn& smoothAt, float x, float y, float z,
                         float& h, glm::vec3* normal = nullptr, int reach = 3, const WaterFn& waterAt = WaterFn()) {
    const int fx = (int)std::floor(x), fz = (int)std::floor(z);
    int ylo, yhi;
    groundRows(y, reach, ylo, yhi);
    GroundQuad q[9];
    if (!groundQuads(solid, smoothAt, waterAt, fx, fz, ylo, yhi, q)) return false;
    const GroundQuad* p[9];
    for (int i = 0; i < 9; i++) p[i] = &q[i];
    return pickGround(p, x, z, h, normal);
}

} // namespace smooth
