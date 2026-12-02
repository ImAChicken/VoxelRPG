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
//   - ground too thin to survive the averaging (a 1-wide dirt wall, a
//     pillar): still cubes, so nothing built of dirt disappears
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
    uint8_t  pad = 0;
    uint8_t  w[8] = {};           // weight of each of the section's material slots (sum 255)
    uint8_t  pad2[2] = {};        // (a 4-byte stride)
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
    std::vector<int32_t> cubeVert;                   // a cube's vertex (index into verts), -1 none yet, -2 none
    struct CV { glm::vec3 p, n; uint8_t tile[4]; };
    std::vector<CV> verts;

    static int sidx(int x, int y, int z) { return ((y + HALO) * SN + (x + HALO)) * SN + (z + HALO); }
    static int didx(int x, int y, int z) { return ((y + 1) * DN + (x + 1)) * DN + (z + 1); }
    static int cidx(int x, int y, int z) { return ((y + 1) * (DN - 1) + (x + 1)) * (DN - 1) + (z + 1); }   // cubes -1 .. D-1

    uint8_t density(int x, int y, int z) const { return dens[(size_t)didx(x, y, z)]; }
    bool    inside(int x, int y, int z) const { return dens[(size_t)didx(x, y, z)] > ISO; }

    // 1. The density over the section and one voxel round it. 'vol' is the
    //    mesher's padded volume (the section, cuts made; pidx gives the index)
    template <class PIdx>
    void density(const uint16_t* vol, PIdx pidx, const Around& around, bool bottomOfWorld, const Tables& t) {
        const std::vector<uint8_t>& sol = *t.solid;
        auto solidId = [&](uint16_t id) -> uint8_t { return id < sol.size() ? sol[id] : 0; };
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
        // the 5 x 5 x 5 sums, one axis at a time
        sumZ.assign(solidG.size(), 0);
        for (int y = -HALO; y < D + HALO; y++)
        for (int x = -HALO; x < D + HALO; x++)
        for (int z = -1; z <= D; z++) {
            int s = 0;
            for (int k = -R; k <= R; k++) s += solidG[(size_t)sidx(x, y, z + k)];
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
                dens[(size_t)didx(x, y, z)] = (uint8_t)s;
                in += s > ISO ? 1 : 0;
            }
            // the layer: all outside (0), all inside (1), or the surface goes through it (2)
            layer[(size_t)(y + 1)] = in == 0 ? 0 : in == DN * DN ? 1 : 2;
        }
    }
    uint8_t layer[DN] = {};       // per density layer (y + 1): 0 all out, 1 all in, 2 mixed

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
            if (isSolid(id)) return 0;                       // a cube block: drawn as one
            static const int N[6][3] = { {0,-1,0}, {-1,0,0}, {1,0,0}, {0,0,-1}, {0,0,1}, {0,1,0} };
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
            int mask = 0;
            for (int k = 0; k < 8; k++) {
                d[k] = density(x + (k & 1), y + ((k >> 1) & 1), z + ((k >> 2) & 1));
                if (d[k] > ISO) mask |= 1 << k;
            }
            if (mask == 0 || mask == 255) return -1;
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
            const glm::vec3 p = glm::vec3((float)x, (float)y, (float)z) + sum / (float)n + 0.5f;   // (+0.5: voxel centres)
            glm::vec3 g(0.0f);
            for (int k = 0; k < 8; k++) {
                g.x += (k & 1) ? d[k] : -d[k];
                g.y += ((k >> 1) & 1) ? d[k] : -d[k];
                g.z += ((k >> 2) & 1) ? d[k] : -d[k];
            }
            const glm::vec3 nrm = glm::length(g) > 1e-4f ? -glm::normalize(g) : glm::vec3(0.0f, 1.0f, 0.0f);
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

} // namespace smooth
