#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include <glm/glm.hpp>

// ══════════════════════════════════════════════════════════
// The crown's soft middle (Settings > Leaves: Cards)
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-02; Eddie: "I'm still a bit upset by the inner leaf voxels
// showing too prominently up close ... Just put a green gradient behind our
// billboards instead?") Under the leaf cards, each crown's leaves are drawn as
// one rounded blob instead of their cubes: a surface-nets skin over the leaf
// voxels, smoothed (a 5 x 5 x 5 count) and pulled about a voxel inward, so it
// sits inside the cards and never pokes out past them; where a crown is only a
// voxel or two thick there's no blob, only cards. Shaded as a soft gradient
// (shaders/crown.*: lighter up top and toward the sun, darker under and in the
// middle), no texture, no edges. Real geometry, so it hides what's behind it:
// the cards on a crown's far side, the trunk inside, the ground behind (the
// depth test throws those pixels away before they're shaded) and sections
// behind a wall of trees (the occlusion queries see it).
//
// The leaves stay voxels (chopping, collision, light); the cubes of leaf blocks
// under cards are still meshed, for the far look past the cards' reach
// (shaders/chunk.frag drops them nearer than that).

namespace crown {

constexpr int R = 2;                         // the count's reach (5 x 5 x 5)
constexpr int HALO = R + 2;                  // voxels read past the section each way (R + the grid's step, at most 2)
constexpr float ISO = 80.0f;                 // of 125: higher than half, so the skin sits inside the leaves
constexpr float POS_SCALE = 128.0f, POS_BIAS = 8.0f;

// 12 bytes
struct Vertex {
    uint16_t x = 0, y = 0, z = 0;            // (voxels from the section's corner + POS_BIAS) * POS_SCALE
    int8_t   nx = 0, ny = 127, nz = 0;       // out of the blob
    uint8_t  tileX = 0, tileY = 0;           // the nearest leaf block's tile (its colour: the tile's average)
    uint8_t  pad = 0;
};
static_assert(sizeof(Vertex) == 10 || sizeof(Vertex) == 12, "crown vertex is small");

struct Mesh {
    std::vector<Vertex>   verts;
    std::vector<uint32_t> idx;
    void clear() { verts.clear(); idx.clear(); }
};
inline glm::vec3 position(const Vertex& v) { return glm::vec3(v.x, v.y, v.z) / POS_SCALE - POS_BIAS; }

// Where the surface crosses a cube (corner k at (k & 1, k >> 1 & 1, k >> 2 & 1)):
// the average of its edges' crossings; the normal from the corners (pointing
// out: toward lower counts)
inline bool cubeVertex(const float d[8], glm::vec3& at, glm::vec3& n) {
    int mask = 0;
    for (int k = 0; k < 8; k++) if (d[k] > ISO) mask |= 1 << k;
    if (mask == 0 || mask == 255) return false;
    static const int E[12][2] = { {0,1},{2,3},{4,5},{6,7}, {0,2},{1,3},{4,6},{5,7}, {0,4},{1,5},{2,6},{3,7} };
    glm::vec3 sum(0.0f); int c = 0;
    for (const auto& e : E) {
        const bool a = (mask >> e[0]) & 1, b = (mask >> e[1]) & 1;
        if (a == b) continue;
        const float t = std::clamp((ISO - d[e[0]]) / (d[e[1]] - d[e[0]]), 0.0f, 1.0f);
        const glm::vec3 pa((float)(e[0] & 1), (float)((e[0] >> 1) & 1), (float)((e[0] >> 2) & 1));
        const glm::vec3 pb((float)(e[1] & 1), (float)((e[1] >> 1) & 1), (float)((e[1] >> 2) & 1));
        sum += pa + (pb - pa) * t;
        c++;
    }
    at = sum / (float)c;
    glm::vec3 g(0.0f);
    for (int k = 0; k < 8; k++) {
        g.x += (k & 1) ? d[k] : -d[k];
        g.y += ((k >> 1) & 1) ? d[k] : -d[k];
        g.z += ((k >> 2) & 1) ? d[k] : -d[k];
    }
    n = glm::length(g) > 1e-4f ? -glm::normalize(g) : glm::vec3(0.0f, 1.0f, 0.0f);
    return true;
}

// The blob for one section of D voxels. leafAt(x, y, z): a leaf voxel with
// cards there (section voxels, -HALO .. D + HALO - 1); tileOf(x, y, z, tx, ty):
// its tile. Only the cubes whose low corner is in the section are made here
// (the next section makes the rest: they meet exactly)
// step: the grid the skin is made on: 1 every voxel, 2 every other (Settings >
// Crown blobs: Coarse: a quarter of the triangles, the same rounded shape; the
// count is still taken at every voxel)
// (2026-12-07, Claude; Eddie: "things pop in as i approach. Is there a way to make chunk
// loading faster?" This was 42% of a column's meshing in the slice's forests.) The same
// blob, made quicker: every leaf read once into one grid, the counts as running sums along
// each line, the density padded so nothing is bounds-checked. buildPlain below is the way
// it was, kept for tests/smooth_test.cpp to see the two make the very same bytes
inline bool plain = false;     // (tests: build as buildPlain does)
template <class LeafFn, class TileFn>
void buildPlain(int D, const LeafFn& leafAt, const TileFn& tileOf, Mesh& out, int step);
template <class LeafFn, class TileFn>
void build(int D, const LeafFn& leafAt, const TileFn& tileOf, Mesh& out, int step = 1) {
    if (plain) { buildPlain(D, leafAt, tileOf, out, step); return; }
    const int S = step == 2 ? 2 : 1;
    out.clear();
    const int H = R + S;                          // (read this far past the section: HALO at step 1)
    // every leaf from -H to D + H - 1 each way, read once
    const int W = D + 2 * H;
    static thread_local std::vector<uint8_t> F;
    F.assign((size_t)W * W * W, 0);
    auto fi = [&](int x, int y, int z) { return ((size_t)(y + H) * W + (size_t)(x + H)) * W + (size_t)(z + H); };
    for (int y = -H; y < D + H; y++) for (int x = -H; x < D + H; x++) {
        uint8_t* row = &F[fi(x, y, -H)];
        for (int z = -H; z < D + H; z++) row[z + H] = leafAt(x, y, z) ? 1 : 0;
    }
    auto leaf = [&](int x, int y, int z) -> bool { return F[fi(x, y, z)] != 0; };
    // the leaves' extent (with the voxel round the section)
    int lo[3] = { D, D, D }, hi[3] = { -1, -1, -1 };
    for (int y = -S; y < D + S; y++) for (int x = -S; x < D + S; x++) {
        const uint8_t* row = &F[fi(x, y, 0)];
        for (int z = -S; z < D + S; z++)
            if (row[z]) {
                lo[0] = std::min(lo[0], x); hi[0] = std::max(hi[0], x);
                lo[1] = std::min(lo[1], y); hi[1] = std::max(hi[1], y);
                lo[2] = std::min(lo[2], z); hi[2] = std::max(hi[2], z);
            }
    }
    if (hi[0] < lo[0]) return;
    // the grid read: the extent and HALO round it, within what can be read
    int g0[3], gn[3];
    for (int a = 0; a < 3; a++) { g0[a] = std::max(-H, lo[a] - H); gn[a] = std::min(D + H - 1, hi[a] + H) - g0[a] + 1; }
    const int NX = gn[0], NY = gn[1], NZ = gn[2];
    auto gi = [&](int x, int y, int z) { return ((size_t)(y - g0[1]) * NX + (size_t)(x - g0[0])) * NZ + (size_t)(z - g0[2]); };
    static thread_local std::vector<uint8_t> sz, sxz;
    sz.assign((size_t)NX * NY * NZ, 0); sxz.assign(sz.size(), 0);
    // the 5 x 5 x 5 counts, one axis at a time (outside the grid: no leaves): running sums along each line
    std::vector<int> P((size_t)std::max(NX, std::max(NY, NZ)) + 1);
    auto line = [&](int n, auto get, auto put) {
        P[0] = 0;
        for (int i = 0; i < n; i++) P[(size_t)i + 1] = P[(size_t)i] + get(i);
        for (int i = 0; i < n; i++) put(i, P[(size_t)std::min(n, i + R + 1)] - P[(size_t)std::max(0, i - R)]);
    };
    for (int y = g0[1]; y < g0[1] + NY; y++) for (int x = g0[0]; x < g0[0] + NX; x++) {
        const uint8_t* src = &F[fi(x, y, g0[2])];
        uint8_t* dst = &sz[gi(x, y, g0[2])];
        line(NZ, [&](int i) { return (int)src[i]; }, [&](int i, int v) { dst[i] = (uint8_t)v; });
    }
    for (int y = 0; y < NY; y++) for (int z = 0; z < NZ; z++) {
        const size_t base = (size_t)y * NX * NZ + (size_t)z;
        line(NX, [&](int i) { return (int)sz[base + (size_t)i * NZ]; }, [&](int i, int v) { sxz[base + (size_t)i * NZ] = (uint8_t)v; });
    }
    // the density, padded by 2 each way with no leaves (the quads read a step past the grid)
    constexpr int PD = 2;
    const int QX = NX + 2 * PD, QY = NY + 2 * PD, QZ = NZ + 2 * PD;
    static thread_local std::vector<uint8_t> dens;
    dens.assign((size_t)QX * QY * QZ, 0);
    auto di = [&](int x, int y, int z) { return ((size_t)(y - g0[1] + PD) * QX + (size_t)(x - g0[0] + PD)) * QZ + (size_t)(z - g0[2] + PD); };
    for (int x = 0; x < NX; x++) for (int z = 0; z < NZ; z++) {
        const size_t base = (size_t)x * NZ + (size_t)z;
        const size_t dbase = di(g0[0] + x, g0[1], g0[2] + z);
        const size_t dstride = (size_t)QX * QZ, sstride = (size_t)NX * NZ;
        line(NY, [&](int i) { return (int)sxz[base + (size_t)i * sstride]; }, [&](int i, int v) { dens[dbase + (size_t)i * dstride] = (uint8_t)v; });
    }

    // a vertex in every cube the surface crosses (cubes with low corner -S .. D - S,
    // on the S grid: this section's quads need the cubes just outside it too)
    auto down = [&](int v) { return v >= 0 ? v / S * S : -((-v + S - 1) / S) * S; };   // (to the grid, rounding down)
    int c0[3], c1[3];
    for (int a = 0; a < 3; a++) {
        c0[a] = std::max(-S, down(g0[a]) + (down(g0[a]) < g0[a] ? S : 0));
        c1[a] = std::min(D - S, down(g0[a] + (a == 0 ? NX : a == 1 ? NY : NZ) - 1 - S));
    }
    if (c1[0] < c0[0] || c1[1] < c0[1] || c1[2] < c0[2]) return;
    const int CX = (c1[0] - c0[0]) / S + 1, CY = (c1[1] - c0[1]) / S + 1, CZ = (c1[2] - c0[2]) / S + 1;
    static thread_local std::vector<int32_t> cv;
    cv.assign((size_t)CX * CY * CZ, -1);
    auto ci = [&](int x, int y, int z) { return ((size_t)((y - c0[1]) / S) * CX + (size_t)((x - c0[0]) / S)) * CZ + (size_t)((z - c0[2]) / S); };
    auto cubeAt = [&](int x, int y, int z) -> int32_t {
        if (x < c0[0] || y < c0[1] || z < c0[2] || x > c1[0] || y > c1[1] || z > c1[2]) return -1;
        return cv[ci(x, y, z)];
    };
    // (the 8 corners as offsets from the cube's low corner in the density: one row pointer, no index sums)
    const size_t sx = (size_t)QZ, sy = (size_t)QX * QZ;
    size_t corner[8];
    for (int k = 0; k < 8; k++) corner[k] = (size_t)S * ((k & 1) * sx + ((k >> 1) & 1) * sy + ((k >> 2) & 1));
    for (int y = c0[1]; y <= c1[1]; y += S) for (int x = c0[0]; x <= c1[0]; x += S) {
      const uint8_t* rowD = &dens[di(x, y, c0[2])];
      for (int z = c0[2]; z <= c1[2]; z += S) {
        const uint8_t* pd = rowD + (z - c0[2]);
        float d[8];
        for (int k = 0; k < 8; k++) d[k] = (float)pd[corner[k]];
        {   // (all one side: no surface; the quick test before cubeVertex's)
            bool above = d[0] > ISO, mixed = false;
            for (int k = 1; k < 8 && !mixed; k++) mixed = (d[k] > ISO) != above;
            if (!mixed) continue;
        }
        glm::vec3 at, n;
        if (!cubeVertex(d, at, n)) continue;
        Vertex v;
        const glm::vec3 p = (glm::vec3((float)x, (float)y, (float)z) + 0.5f + at * (float)S + POS_BIAS) * POS_SCALE;     // (voxel centres at + 0.5)
        v.x = (uint16_t)std::clamp((int)std::lround(p.x), 0, 65535);
        v.y = (uint16_t)std::clamp((int)std::lround(p.y), 0, 65535);
        v.z = (uint16_t)std::clamp((int)std::lround(p.z), 0, 65535);
        v.nx = (int8_t)std::lround(n.x * 127.0f); v.ny = (int8_t)std::lround(n.y * 127.0f); v.nz = (int8_t)std::lround(n.z * 127.0f);
        // the colour of a leaf at one of its corners (the most inside)
        int best = -1; float bd = -1.0f;
        for (int k = 0; k < 8; k++) if (d[k] > bd && leaf(x + S * (k & 1), y + S * ((k >> 1) & 1), z + S * ((k >> 2) & 1))) { bd = d[k]; best = k; }
        if (best < 0) {                                   // (no leaf at a corner: the nearest round it)
            for (int dy = -1; dy <= S + 1 && best < 0; dy++) for (int dx = -1; dx <= S + 1 && best < 0; dx++) for (int dz = -1; dz <= S + 1 && best < 0; dz++)
                if (leaf(x + dx, y + dy, z + dz)) { tileOf(x + dx, y + dy, z + dz, v.tileX, v.tileY); best = 0; }
        } else tileOf(x + S * (best & 1), y + S * ((best >> 1) & 1), z + S * ((best >> 2) & 1), v.tileX, v.tileY);
        cv[ci(x, y, z)] = (int32_t)out.verts.size();
        out.verts.push_back(v);
      }
    }
    // a quad across every edge the surface crosses, between two voxel centres
    // both in this section (or the low one in it), joining the 4 cubes round it
    const size_t along[3] = { (size_t)S * sx, (size_t)S * sy, (size_t)S };    // (a step along x, y, z in the density)
    // (only where the grid is: the in() test of before)
    for (int y = 0; y < D; y += S) {
      if (y < g0[1] || y >= g0[1] + NY) continue;
      for (int x = 0; x < D; x += S) {
        if (x < g0[0] || x >= g0[0] + NX) continue;
        const int zLo = g0[2], zHi = g0[2] + NZ;
        const uint8_t* rowD = &dens[di(x, y, zLo)];
        for (int z = 0; z < D; z += S) {
        if (z < zLo || z >= zHi) continue;
        const uint8_t* pd = rowD + (z - zLo);
        const bool a = (float)pd[0] > ISO;
        for (int ax = 0; ax < 3; ax++) {
            if (((float)pd[along[ax]] > ISO) == a) continue;
            // the 4 cubes round the edge: low corners offset -1 / 0 in the other two axes
            int32_t q[4];
            const int u = (ax + 1) % 3, w = (ax + 2) % 3;
            static const int OFF[4][2] = { {-1,-1}, {0,-1}, {0,0}, {-1,0} };
            bool ok = true;
            for (int k = 0; k < 4 && ok; k++) {
                int p[3] = { x, y, z };
                p[u] += OFF[k][0] * S; p[w] += OFF[k][1] * S;
                q[k] = cubeAt(p[0], p[1], p[2]);
                ok = q[k] >= 0;
            }
            if (!ok) continue;
            // facing out of the blob: toward the edge's open end
            const glm::vec3 P0 = position(out.verts[(size_t)q[0]]), P1 = position(out.verts[(size_t)q[1]]),
                            P2 = position(out.verts[(size_t)q[2]]), P3 = position(out.verts[(size_t)q[3]]);
            glm::vec3 dir(0.0f); dir[ax] = a ? 1.0f : -1.0f;
            const bool ccw = glm::dot(glm::cross(P2 - P0, P3 - P1), dir) > 0.0f;
            if (ccw) out.idx.insert(out.idx.end(), { (uint32_t)q[0], (uint32_t)q[1], (uint32_t)q[2], (uint32_t)q[0], (uint32_t)q[2], (uint32_t)q[3] });
            else     out.idx.insert(out.idx.end(), { (uint32_t)q[0], (uint32_t)q[2], (uint32_t)q[1], (uint32_t)q[0], (uint32_t)q[3], (uint32_t)q[2] });
        }
        }
      }
    }
}

// The way build was before 2026-12-07 (the same bytes, slower)
template <class LeafFn, class TileFn>
void buildPlain(int D, const LeafFn& leafAt, const TileFn& tileOf, Mesh& out, int step) {
    const int S = step == 2 ? 2 : 1;
    out.clear();
    // the leaves' extent (with the voxel round the section)
    int lo[3] = { D, D, D }, hi[3] = { -1, -1, -1 };
    const int H = R + S;                          // (read this far past the section: HALO at step 1)
    for (int y = -S; y < D + S; y++) for (int x = -S; x < D + S; x++) for (int z = -S; z < D + S; z++)
        if (leafAt(x, y, z)) {
            lo[0] = std::min(lo[0], x); hi[0] = std::max(hi[0], x);
            lo[1] = std::min(lo[1], y); hi[1] = std::max(hi[1], y);
            lo[2] = std::min(lo[2], z); hi[2] = std::max(hi[2], z);
        }
    if (hi[0] < lo[0]) return;
    // the grid read: the extent and HALO round it, within what can be read
    int g0[3], gn[3];
    for (int a = 0; a < 3; a++) { g0[a] = std::max(-H, lo[a] - H); gn[a] = std::min(D + H - 1, hi[a] + H) - g0[a] + 1; }
    const int NX = gn[0], NY = gn[1], NZ = gn[2];
    auto gi = [&](int x, int y, int z) { return ((size_t)(y - g0[1]) * NX + (size_t)(x - g0[0])) * NZ + (size_t)(z - g0[2]); };
    std::vector<uint8_t> occ((size_t)NX * NY * NZ), sz(occ.size()), sxz(occ.size()), dens(occ.size());
    for (int y = g0[1]; y < g0[1] + NY; y++) for (int x = g0[0]; x < g0[0] + NX; x++) for (int z = g0[2]; z < g0[2] + NZ; z++)
        occ[gi(x, y, z)] = leafAt(x, y, z) ? 1 : 0;
    auto in = [&](int x, int y, int z) {
        return x >= g0[0] && y >= g0[1] && z >= g0[2] && x < g0[0] + NX && y < g0[1] + NY && z < g0[2] + NZ;
    };
    // the 5 x 5 x 5 counts, one axis at a time (outside the grid: no leaves)
    for (int y = g0[1]; y < g0[1] + NY; y++) for (int x = g0[0]; x < g0[0] + NX; x++) for (int z = g0[2]; z < g0[2] + NZ; z++) {
        int s = 0;
        for (int k = -R; k <= R; k++) if (in(x, y, z + k)) s += occ[gi(x, y, z + k)];
        sz[gi(x, y, z)] = (uint8_t)s;
    }
    for (int y = g0[1]; y < g0[1] + NY; y++) for (int x = g0[0]; x < g0[0] + NX; x++) for (int z = g0[2]; z < g0[2] + NZ; z++) {
        int s = 0;
        for (int k = -R; k <= R; k++) if (in(x + k, y, z)) s += sz[gi(x + k, y, z)];
        sxz[gi(x, y, z)] = (uint8_t)s;
    }
    for (int y = g0[1]; y < g0[1] + NY; y++) for (int x = g0[0]; x < g0[0] + NX; x++) for (int z = g0[2]; z < g0[2] + NZ; z++) {
        int s = 0;
        for (int k = -R; k <= R; k++) if (in(x, y + k, z)) s += sxz[gi(x, y + k, z)];
        dens[gi(x, y, z)] = (uint8_t)s;
    }
    auto D_ = [&](int x, int y, int z) -> float { return in(x, y, z) ? (float)dens[gi(x, y, z)] : 0.0f; };

    // a vertex in every cube the surface crosses (cubes with low corner -S .. D - S,
    // on the S grid: this section's quads need the cubes just outside it too)
    auto down = [&](int v) { return v >= 0 ? v / S * S : -((-v + S - 1) / S) * S; };   // (to the grid, rounding down)
    int c0[3], c1[3];
    for (int a = 0; a < 3; a++) {
        c0[a] = std::max(-S, down(g0[a]) + (down(g0[a]) < g0[a] ? S : 0));
        c1[a] = std::min(D - S, down(g0[a] + (a == 0 ? NX : a == 1 ? NY : NZ) - 1 - S));
    }
    if (c1[0] < c0[0] || c1[1] < c0[1] || c1[2] < c0[2]) return;
    const int CX = (c1[0] - c0[0]) / S + 1, CY = (c1[1] - c0[1]) / S + 1, CZ = (c1[2] - c0[2]) / S + 1;
    std::vector<int32_t> cv((size_t)CX * CY * CZ, -1);
    auto ci = [&](int x, int y, int z) { return ((size_t)((y - c0[1]) / S) * CX + (size_t)((x - c0[0]) / S)) * CZ + (size_t)((z - c0[2]) / S); };
    auto cubeAt = [&](int x, int y, int z) -> int32_t {
        if (x < c0[0] || y < c0[1] || z < c0[2] || x > c1[0] || y > c1[1] || z > c1[2]) return -1;
        return cv[ci(x, y, z)];
    };
    for (int y = c0[1]; y <= c1[1]; y += S) for (int x = c0[0]; x <= c1[0]; x += S) for (int z = c0[2]; z <= c1[2]; z += S) {
        float d[8];
        for (int k = 0; k < 8; k++) d[k] = D_(x + S * (k & 1), y + S * ((k >> 1) & 1), z + S * ((k >> 2) & 1));
        glm::vec3 at, n;
        if (!cubeVertex(d, at, n)) continue;
        Vertex v;
        const glm::vec3 p = (glm::vec3((float)x, (float)y, (float)z) + 0.5f + at * (float)S + POS_BIAS) * POS_SCALE;     // (voxel centres at + 0.5)
        v.x = (uint16_t)std::clamp((int)std::lround(p.x), 0, 65535);
        v.y = (uint16_t)std::clamp((int)std::lround(p.y), 0, 65535);
        v.z = (uint16_t)std::clamp((int)std::lround(p.z), 0, 65535);
        v.nx = (int8_t)std::lround(n.x * 127.0f); v.ny = (int8_t)std::lround(n.y * 127.0f); v.nz = (int8_t)std::lround(n.z * 127.0f);
        // the colour of a leaf at one of its corners (the most inside)
        int best = -1; float bd = -1.0f;
        for (int k = 0; k < 8; k++) if (d[k] > bd && leafAt(x + S * (k & 1), y + S * ((k >> 1) & 1), z + S * ((k >> 2) & 1))) { bd = d[k]; best = k; }
        if (best < 0) {                                   // (no leaf at a corner: the nearest round it)
            for (int dy = -1; dy <= S + 1 && best < 0; dy++) for (int dx = -1; dx <= S + 1 && best < 0; dx++) for (int dz = -1; dz <= S + 1 && best < 0; dz++)
                if (leafAt(x + dx, y + dy, z + dz)) { tileOf(x + dx, y + dy, z + dz, v.tileX, v.tileY); best = 0; }
        } else tileOf(x + S * (best & 1), y + S * ((best >> 1) & 1), z + S * ((best >> 2) & 1), v.tileX, v.tileY);
        cv[ci(x, y, z)] = (int32_t)out.verts.size();
        out.verts.push_back(v);
    }
    // a quad across every edge the surface crosses, between two voxel centres
    // both in this section (or the low one in it), joining the 4 cubes round it
    for (int y = 0; y < D; y += S) for (int x = 0; x < D; x += S) for (int z = 0; z < D; z += S) {
        if (!in(x, y, z)) continue;
        const bool a = D_(x, y, z) > ISO;
        for (int ax = 0; ax < 3; ax++) {
            const int ex = x + S * (ax == 0), ey = y + S * (ax == 1), ez = z + S * (ax == 2);
            if ((D_(ex, ey, ez) > ISO) == a) continue;
            // the 4 cubes round the edge: low corners offset -1 / 0 in the other two axes
            int32_t q[4];
            const int u = (ax + 1) % 3, w = (ax + 2) % 3;
            static const int OFF[4][2] = { {-1,-1}, {0,-1}, {0,0}, {-1,0} };
            bool ok = true;
            for (int k = 0; k < 4 && ok; k++) {
                int p[3] = { x, y, z };
                p[u] += OFF[k][0] * S; p[w] += OFF[k][1] * S;
                q[k] = cubeAt(p[0], p[1], p[2]);
                ok = q[k] >= 0;
            }
            if (!ok) continue;
            // facing out of the blob: toward the edge's open end
            const glm::vec3 P0 = position(out.verts[(size_t)q[0]]), P1 = position(out.verts[(size_t)q[1]]),
                            P2 = position(out.verts[(size_t)q[2]]), P3 = position(out.verts[(size_t)q[3]]);
            glm::vec3 dir(0.0f); dir[ax] = a ? 1.0f : -1.0f;
            const bool ccw = glm::dot(glm::cross(P2 - P0, P3 - P1), dir) > 0.0f;
            if (ccw) out.idx.insert(out.idx.end(), { (uint32_t)q[0], (uint32_t)q[1], (uint32_t)q[2], (uint32_t)q[0], (uint32_t)q[2], (uint32_t)q[3] });
            else     out.idx.insert(out.idx.end(), { (uint32_t)q[0], (uint32_t)q[2], (uint32_t)q[1], (uint32_t)q[0], (uint32_t)q[3], (uint32_t)q[2] });
        }
    }
}

} // namespace crown
