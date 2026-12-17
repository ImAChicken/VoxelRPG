#pragma once
#include "BiomeTable.h"
#include "IslandChart.h"
#include "WorldGenParams.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// BiomeCollapse — the island chart by wave function collapse
// ══════════════════════════════════════════════════════════
// Replaces the old pass-by-pass chart (generateIsland). One
// cell is one chunk. The steps:
//
//   outline     the island mask (same shape as before)
//   quadrants   mountain = seed % 4, plains opposite, volcanic
//               and forest on the sides; blended along a warped
//               angle so the borders aren't straight
//   pinned      the ocean edge, the peak (deepest land in the
//               mountain quarter), the swamp (forest coast,
//               nearest the plains)
//   collapse    lowest entropy first; neighbours (diagonals too)
//               must fit the tile rules in BiomeTable.h. Weights
//               come from a target level per cell — coast versus
//               peak distance, shaped by quarter — and each tile's
//               own patch noise, so look-alikes form patches
//   elevation   each cell starts at its target height and is
//               smoothed while staying inside its biome's range
//   water       mountain lake → low mountain lake → swamp; a
//               branch forks at mid height through a plains lake
//               to a delta. Climbing is so costly that rivers
//               follow the land down. Banks become riparian
//   sites       forest lake, lava lake, hot springs, caves,
//               clifftop village, spawn, plains hamlet, and the
//               road village → mountain pass → hamlet
//
// Rivers, lakes, roads and settlements go into chart.biomes
// over the land (so older code still reads them); the land
// itself stays in chart.base.
//
// The browser preview (Island Collapse Lab) follows the same
// rules, but its random numbers differ, so the same seed gives
// a different island there.
namespace island {

namespace collapse_detail {

// mulberry32, as in the preview
struct Rng {
    uint32_t a;
    explicit Rng(uint32_t s) : a(s) {}
    double operator()() {
        a += 0x6D2B79F5u;
        uint32_t t = a;
        t = (t ^ (t >> 15)) * (t | 1u);
        t ^= t + (t ^ (t >> 7)) * (t | 61u);
        return (double)(t ^ (t >> 14)) / 4294967296.0;
    }
};

inline int popcount(uint32_t m) { int c = 0; while (m) { m &= m - 1; c++; } return c; }
inline int lowestBit(uint32_t m) { int t = 0; while (!(m & 1u)) { m >>= 1; t++; } return t; }

static const int N8[8][2] = {{-1,-1},{0,-1},{1,-1},{-1,0},{1,0},{-1,1},{0,1},{1,1}};

// May a's neighbour be b? (checked both ways)
bool sideOK(int a, int b);

// For each tile, the tiles allowed next to it (bit masks)
const std::vector<uint32_t>& compat();

std::vector<int> bfsDist(int S, const std::function<bool(int)>& from);

// A* (Dijkstra with a goal test) over the chart, 8-way
std::vector<int> path(int S, const std::vector<int>& starts, const std::function<bool(int)>& goal,
                             const std::function<double(int, int, double)>& cost);

// The collapse itself. Returns false on a contradiction.
bool runCollapse(int S, const std::vector<uint32_t>& domain0, const std::vector<float>& weights,
                        Rng& rand, std::vector<uint8_t>& out, bool& initialFail);

inline float levelToHeight(float L) {
    static const float mid[11] = { 70, 122, 152, 165, 190, 250, 350, 480, 630, 780, 925 };   // levels -2 … 8
    float f = std::clamp(L, -2.0f, 8.0f) + 2.0f;
    int lo = std::min(9, (int)std::floor(f));
    return mid[lo] + (mid[lo + 1] - mid[lo]) * (f - lo);
}

} // namespace collapse_detail

// ══════════════════════════════════════════════════════════
Chart collapseIsland(int seed, int S, const WorldGenParams& gp = WorldGenParams());

// ══════════════════════════════════════════════════════════
// A single-biome world: the Classic size, one biome all over,
// with the features that belong to that biome
Chart singleBiomeChart(int seed, int biome, int S = 32);

} // namespace island
