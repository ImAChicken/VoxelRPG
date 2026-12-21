#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>
#include "../chunk/Chunk.h"
#include "../voxel/VoxelRegistry.h"

// ══════════════════════════════════════════════════════════
// LightBake — the baked light layer
// ══════════════════════════════════════════════════════════
// Light is kept apart from the voxels, on a grid of 2 × 2 × 2
// voxel cells (8 inches). Each cell holds four 0–15 values:
//
//   sky       how much open sky reaches it. Stored as an
//             amount, not a colour: the shader multiplies it by
//             the sun or moon of the moment, so day and night
//             never need a rebake
//   r, g, b   light from glowing blocks (blocks.toml "light"),
//             spread one level fainter per cell, each colour on
//             its own, so red and blue lamps mix to violet
//
// A column is baked with a 16-cell (32-voxel) margin taken
// from its eight neighbours, which is as far as a 15 light can
// reach. So each column's light stands on its own and can be
// baked on any worker thread in any order.
//
// Cells block at 5 of 8 opaque voxels in Classic, 4 in Architectural;
// otherwise it passes light, dimmed by the dimmest voxel in it
// (leaves, water). It glows with the brightest voxel in it.
//
// Packed per cell as RGBA4 for the GPU: r<<12 | g<<8 | b<<4 | sky.
namespace light {

constexpr int CELL    = 2;                       // voxels per cell side
constexpr int SC      = VOXEL_DIM / CELL;        // 64 cells across a section
#ifndef LIGHT_MARGIN
#define LIGHT_MARGIN 16
#endif
constexpr int MARGIN  = LIGHT_MARGIN;                      // cells taken from neighbours
constexpr int RX      = SC + 2 * MARGIN;         // 96
constexpr int RY      = WORLD_HEIGHT / CELL;     // 512
constexpr int TEX     = SC + 2;                  // 66: a section's cells plus one either side

inline uint16_t pack(int sky, int r, int g, int b) {
    return (uint16_t)((r << 12) | (g << 8) | (b << 4) | sky);
}
inline int skyOf(uint16_t v) { return v & 15; }
inline int rOf(uint16_t v)   { return (v >> 12) & 15; }
inline int gOf(uint16_t v)   { return (v >> 8) & 15; }
inline int bOf(uint16_t v)   { return (v >> 4) & 15; }

// One section's light, ready for a 3D texture (TEX³ cells,
// x fastest, then y, then z — GL's order). A section that is the
// same everywhere (open sky, solid rock) keeps one value.
struct SectionLight {
    bool     uniform = true;
    uint16_t value   = pack(15, 0, 0, 0);
    std::vector<uint16_t> cells;      // TEX³ when not uniform
    // The colour the sky light here came through (window glass,
    // blocks.toml filter): RGBA4 like the cells, r, g, b what's left
    // of each colour (15: all of it), a 15. TEX³, or empty when the
    // section's sky came through no glass (the shader takes white)
    std::vector<uint16_t> tint;
    static size_t at(int x, int y, int z) { return ((size_t)z * TEX + y) * TEX + x; }
};

// A filter as RGBA4 (r, g, b 0-15, a 15), and two filters one after the other
constexpr uint16_t CLEAR = 0xFFFF;
inline uint16_t filterOf(const float f[3]) {
    auto q = [](float v) { return std::clamp((int)std::lround(v * 15.0f), 0, 15); };
    return (uint16_t)((q(f[0]) << 12) | (q(f[1]) << 8) | (q(f[2]) << 4) | 15);
}
inline uint16_t through(uint16_t a, uint16_t b) {
    if (a == CLEAR) return b;
    if (b == CLEAR) return a;
    auto m = [&](int sh) { return (((a >> sh) & 15) * ((b >> sh) & 15) + 7) / 15; };
    return (uint16_t)((m(12) << 12) | (m(8) << 8) | (m(4) << 4) | 15);
}

// A glowing spot, for distant lights: world position of the
// cell's centre and its colour
struct Emitter { int x, y, z; uint8_t r, g, b; };

struct ColumnLight {
    bool scheduled = false; // a timed fixture in this column or its bake margin
    std::array<SectionLight, SECTIONS> sections;
    std::vector<Emitter> emitters;    // in this column only
    // Low-res copy for the far view: the top voxel of each 4 × 4
    // voxel square (height and block), 32 × 32
    static constexpr int SUM = VOXEL_DIM / 4;
    std::array<uint16_t, SUM * SUM> topY{};
    std::array<uint16_t, SUM * SUM> topId{};
    // The canopy over each cell column (TEX × TEX, the section's
    // cells plus a border, index z * TEX + x), 3 values each:
    // leaf cells the sky crosses on its way down, and the lowest
    // and highest of them (cell y, whole column). Leaves don't
    // block the sky: the shader tints the light under them green
    // by this instead. Empty when the column has no leaves.
    std::vector<uint16_t> canopy;
    // Which way the water runs over each cell column (TEX × TEX,
    // like the canopy; x, z as signed bytes, 127 = full speed).
    // Empty when nothing flows here (TerrainGenerator::flowAt)
    std::vector<int8_t> flow;
};

// How much canopy shades a point at cell height cy (0..1). Same
// sum as the chunk shader: the leaf cells above it, five or more
// is full shade.
inline float canopyShade(int count, int bottom, int top, float cy) {
    if (!count || cy >= top + 1) return 0.0f;
    float above = cy < bottom ? (float)count : count * (top + 1 - cy) / std::max(1.0f, (float)(top + 1 - bottom));
    return std::clamp(above / 5.0f, 0.0f, 1.0f);
}

// What the baker needs per block ID (built once from the registry)
struct LightTable {
    std::vector<uint8_t>  pass;       // 0 clear … 15 blocks
    std::vector<uint16_t> glow;       // packed r<<8|g<<4|b
    std::vector<uint8_t>  skipTop;    // left out of the ground summary: plants, leaves, trunks
    std::vector<uint8_t>  leaf;       // leaves of any kind: filter the sky (green) instead of blocking it
    std::vector<uint16_t> filter;     // window glass: what of each colour gets through (CLEAR: all)
    // Land floating far over other land doesn't leave it in the dark: after this many open cells under something, the
    // sky is whole again (0: never, so a tall cave stays dark). Set for a pocket whose course hangs over its island
    bool outdoorLights = true;
    bool architectural = false;
    std::vector<uint8_t> fixtures; // 1 downlight, 2 pane, 3 timed lantern
    int skyGap = 0;
    static std::shared_ptr<const LightTable> build(const VoxelRegistry& reg, int skyGap = 0, bool architectural = false, bool outdoorLights = true);
};

// The nine columns around the one being baked: [dz+1][dx+1]
using Snap  = std::array<std::shared_ptr<const RleData>, SECTIONS>;
using Snap9 = std::array<std::array<const Snap*, 3>, 3>;

class Baker {
public:
    // cx, cz: the column (for emitter world positions)
    // (light_bench / smooth_test set it to bake every layer, as before, and compare)
    static inline bool fullHeight = false;
    static void bake(const Snap9& cols, const LightTable& lt, int cx, int cz, ColumnLight& out);

private:
    // filt / T (with glass near): the sky takes on each glass's colour
    // as it spreads through it, and keeps it
    template <class Get, class Set, class CI>
    static void spread(int Rb, std::vector<int>& q, const std::vector<uint8_t>& passv, std::vector<uint16_t>& L,
                       Get get, Set set, CI ci,
                       const std::vector<uint16_t>* filt = nullptr, std::vector<uint16_t>* T = nullptr) {
        static const int N6[6][3] = {{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{0,1,0},{0,-1,0}};
        for (size_t h = 0; h < q.size(); h++) {
            int c = q[h];
            int z = c % RX, x = (c / RX) % RX, y = c / (RX * RX);
            int v = get(L[(size_t)c]);
            if (v <= 1) continue;
            for (auto& o : N6) {
                int nx = x + o[0], ny = y + o[1], nz = z + o[2];
                if (nx < 0 || nz < 0 || nx >= RX || nz >= RX || ny < 0 || ny >= Rb) continue;
                size_t n = ci(nx, ny, nz);
                int p = passv[n];
                if (p >= 15) continue;
                int nv = v - 1 - p;
                if (nv > get(L[n])) {
                    L[n] = set(L[n], nv);
                    if (T) (*T)[n] = through((*T)[(size_t)c], (*filt)[n]);
                    q.push_back((int)n);
                }
            }
        }
    }
    // filt (with glass near): a lamp's light through coloured glass
    // keeps only what the glass lets through of each colour
    template <class CI>
    static void spreadRGB(int Rb, std::vector<int>& q, const std::vector<uint8_t>& passv, std::vector<uint16_t>& L, CI ci,
                          const std::vector<uint16_t>* filt = nullptr) {
        static const int N6[6][3] = {{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{0,1,0},{0,-1,0}};
        for (size_t h = 0; h < q.size(); h++) {
            int c = q[h];
            int z = c % RX, x = (c / RX) % RX, y = c / (RX * RX);
            uint16_t v = L[(size_t)c];
            int r = rOf(v), g = gOf(v), b = bOf(v);
            if (r <= 1 && g <= 1 && b <= 1) continue;
            for (auto& o : N6) {
                int nx = x + o[0], ny = y + o[1], nz = z + o[2];
                if (nx < 0 || nz < 0 || nx >= RX || nz >= RX || ny < 0 || ny >= Rb) continue;
                size_t n = ci(nx, ny, nz);
                int p = passv[n];
                if (p >= 15) continue;
                uint16_t w = L[n];
                int fr = r - 1 - p, fg = g - 1 - p, fb = b - 1 - p;
                if (filt && (*filt)[n] != CLEAR) {
                    uint16_t f = (*filt)[n];
                    fr = fr * ((f >> 12) & 15) / 15; fg = fg * ((f >> 8) & 15) / 15; fb = fb * ((f >> 4) & 15) / 15;
                }
                int nr = std::max(rOf(w), fr), ng = std::max(gOf(w), fg), nb = std::max(bOf(w), fb);
                if (nr != rOf(w) || ng != gOf(w) || nb != bOf(w)) {
                    L[n] = pack(skyOf(w), nr, ng, nb);
                    q.push_back((int)n);
                }
            }
        }
    }
};

} // namespace light
