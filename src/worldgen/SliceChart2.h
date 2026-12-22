#pragma once
#include "GradedRoads.h"
// ══════════════════════════════════════════════════════════
// SliceChart2 — the plan of Vertical Slice 2
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-13: "I think it may be worth implementing this now as
// vertical slice 2. Landmarks from the first map carry over."
//
// The browser preview's generator (tools/vertical_slice2_map.html, make(),
// the "Vertical Slice 2 map" artifact) line for line: the same random
// numbers, noise, sorting and heap order, the same 32-bit float rounding
// where the preview stores in a Float32Array, so a seed makes the same
// world here as in the preview (to the last bit of the maths library's
// sin, cos, atan2 and pow, which can differ in their last place). Any
// change to the rules goes in both, and slice2_test compares them.
//
//   island     Voronoi sections (one point a CELL chunks, edges warped) inside
//              an irregular rounded outline: outside it ocean, two rows of
//              beach inside it. Four "corners" where the diagonals meet the
//              coast: the spawn's (a wide beach), the big lake's opposite, the
//              mystery lake's in one of the other two
//   lakes      the big and mystery lakes in their corners, three more apart,
//              every lake two whole sections clear of the beach; each at its
//              own level, climbing from the spawn to the big lake
//   heights    lake, ring-road, beach and ocean sections fixed; the rest the
//              same climb with mountains lifted on it (from how far they are
//              from anything fixed) and ridged noise. Two thirds of the coast
//              (all but the arc facing the spawn) ends in sheer cliffs. Then
//              erosion: stream power over the mountains only
//   roads      as the first slice (the spawn and the lakes in a spanning tree,
//              one more link, the mystery lake's one road, ring roads), never
//              up a step steeper than CLIFF_STEP. The portal on the spawn beach
//              two sections from the water, its road on to the fishing shack
//              by the sea
//   rivers     a network built from the bottom up: each lake flows to the
//              sea, a lower lake or a lower river; a river that comes into a
//              lake's section ends in that lake or on its outflowing river.
//              Never off a cliff nor along a cliff top
//   trails     where a river joins two lakes no road does, a trail beside it
//              (TRAIL_HALF), and the rare landmark beside it where it's most
//              desolate
//   biomes     per section: beach, the Hollow (the mystery lake and one ring),
//              plains along the first road (the spawn to Lake 1), the big
//              lake's plateau; the rest by where it sits on the climb plus its
//              ruggedness. The rare landmark's section is the Glimmer meadow
// Lakes are stored in the first slice's order: [0] Lake 1 (the first by
// road: the "starter" lake's role), [1] the big lake, [2] the mystery lake
// (Chart::MYST), then Lakes 2 and 3. (Claude, 2026-12-13)
#include "SliceChart.h"
#include "IslandChart.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

namespace slice2 {

constexpr double PI_D = 3.141592653589793;   // (Math.PI)
constexpr int SEA = 160;                        // sea level (world y), the island worlds'
constexpr int BEACH = SEA + 3;                  // the sand's height
constexpr float TRAIL_HALF = GradedRoads::TRAIL_HALF;              // voxels: a trail 18 wide
constexpr uint32_t DEFAULT_SEED = 7;

// The preview's sliders (their defaults)
struct Params {
    int seed = (int)DEFAULT_SEED;
    double irr = 65, round = 2.5, cliffs = 67, erode = 75;
    int cell = 4, big = 7;
    double spawn = 28, rise = 220, mtn = 80, rough = 16, blend = 45, ring = 64, rugged = 50;
    int parkW = 640, parkD = 448;               // the ATV park's lot (voxels; 0: none), as the first slice
    // Not the preview's: Vertical Slice 3's (below). As they stand here they change nothing
    double extent = 128;                        // chunks: the island's square, in the world's middle, sea round it
    bool thinBeach = false;                     // sand only by the spawn and as a strip along the water (else two rows of beach sections)
    double wander = 0;                          // how far the roads and trails stray to follow the ground's own lines (0: not)
    double hillShy = 6;                         // how hard they go round a slope rather than up it
    double wanderSize = 11;                     // … how wide that noise is (samples): smaller, more bends
    int lakeMin = 1, lakeMax = 3;               // a plain lake's sections
    double lakeDeep = 0;                        // voxels the lakes go down past wading depth (0: neck deep all over)
};

// ── Vertical Slice 3 (Eddie, 2026-12-21: "the vertical slice map is too big right now. Can we make slice 3 with a
// few size toggles? Also we need toggles for the windiness of the trails. Less beach") ──
// Slice 2's rules on a smaller island, its sections smaller with it, everything else in place. The world is as big as
// Slice 2's (the chart's samples are); past the island it's open sea. Kept in world.vxrp: slice.size, slice.trails
constexpr int SIZES3 = 3, WINDS3 = 4;
struct Size3 { const char* key; const char* name; double extent; int cell, big, lakeMax; double spawn, rise, mtn; };
inline const Size3& size3(int i) {
    static const Size3 T[SIZES3] = {
        { "small",  "Small",  56, 3, 4, 2, 4.5, 120, 50 },
        { "medium", "Medium", 72, 3, 5, 2, 5.0, 150, 60 },
        { "large",  "Large",  96, 4, 5, 3, 6.0, 180, 70 } };
    return T[std::clamp(i, 0, SIZES3 - 1)];
}
struct Wind3 { const char* key; const char* name; double wander, wanderSize, hillShy; };
inline const Wind3& wind3(int i) {
    static const Wind3 T[WINDS3] = {
        { "straight", "Straight", 0, 11, 2 }, { "gentle", "Gentle", 1.2, 13, 6 }, { "winding", "Winding", 6, 10, 6 }, { "twisty", "Twisty", 24, 7.5, 5 } };
    return T[std::clamp(i, 0, WINDS3 - 1)];
}
inline int sizeFromKey3(const std::string& k) { for (int i = 0; i < SIZES3; i++) if (k == size3(i).key) return i; return 1; }
inline int windFromKey3(const std::string& k) { for (int i = 0; i < WINDS3; i++) if (k == wind3(i).key) return i; return 2; }
inline Params params3(int seed, int size, int trails) {
    const Size3& s = size3(size); const Wind3& w = wind3(trails);
    Params P;
    P.seed = seed ? seed : (int)DEFAULT_SEED;
    P.extent = s.extent; P.cell = s.cell; P.big = s.big; P.lakeMin = 2; P.lakeMax = s.lakeMax;
    P.spawn = s.spawn; P.rise = s.rise; P.mtn = s.mtn;
    P.lakeDeep = 57;                            // (Eddie: "Maybe we can make the lakes deeper. We didn't have swimming before")
    P.thinBeach = true; P.wander = w.wander; P.wanderSize = w.wanderSize; P.hillShy = w.hillShy;
    return P;
}

// ── JavaScript's numbers, exactly ──────────────────────────
namespace js {
inline int32_t toInt32(double v) {
    if (!std::isfinite(v)) return 0;
    double m = std::fmod(std::trunc(v), 4294967296.0);
    if (m < 0) m += 4294967296.0;
    return (int32_t)(uint32_t)m;
}
inline uint32_t toUint32(double v) { return (uint32_t)toInt32(v); }
inline double jround(double x) { return std::floor(x + 0.5); }      // Math.round
inline float f32(double x) { return (float)x; }                       // a Float32Array store
struct Rng {                                                          // rng(seed): Park-Miller
    int64_t s;
    explicit Rng(double seed) { int64_t v = (int64_t)(toUint32(seed) % 2147483647u); if (v <= 0) v += 2147483646; s = v; }
    double operator()() { s = s * 16807 % 2147483647; return (double)s / 2147483647.0; }
};
inline double hash2(double x, double y, double seed) {
    const int32_t h0 = toInt32(x * 374761393.0 + y * 668265263.0 + seed * 1442695041.0);
    uint32_t h = (uint32_t)h0;
    h = (uint32_t)((h ^ (h >> 13)) * 1274126177u);                  // Math.imul
    return (double)(h ^ (h >> 16)) / 4294967295.0;
}
inline double vnoise(double x, double y, double seed) {
    const double xi = std::floor(x), yi = std::floor(y), xf = x - xi, yf = y - yi;
    const double u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
    const double a = hash2(xi, yi, seed), b = hash2(xi + 1, yi, seed), c = hash2(xi, yi + 1, seed), d = hash2(xi + 1, yi + 1, seed);
    return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
}
inline double fbm(double x, double y, double seed) {
    double s = 0, a = .5, f = 1;
    for (int i = 0; i < 4; i++) { s += a * vnoise(x * f, y * f, seed + i * 31); f *= 2.03; a *= .5; }
    return s / .9375;
}
inline double ridged(double x, double y, double seed) {
    double s = 0, a = .5, f = 1;
    for (int i = 0; i < 4; i++) { const double r = 1 - std::fabs(vnoise(x * f, y * f, seed + i * 17) * 2 - 1); s += a * (r * r); f *= 2.1; a *= .5; }
    return s / .9375;
}
// The preview's binary heap of [f, k] (its own tie order, which A* follows)
struct Heap {
    std::vector<std::pair<double, int>> h;
    bool empty() const { return h.empty(); }
    void push(double f, int k) {
        h.push_back({ f, k }); size_t i = h.size() - 1;
        while (i > 0) { const size_t p = (i - 1) >> 1; if (h[p].first <= h[i].first) break; std::swap(h[p], h[i]); i = p; }
    }
    std::pair<double, int> pop();
};
} // namespace js

// What a section is, as the preview's roles
enum Role : uint8_t { R_NONE = 0, R_OCEAN, R_BEACH, R_LAKE, R_RING, R_MOUNTAIN };
// The preview's biome order (biome colours, its B table)
enum PB : uint8_t { B_OCEAN = 0, B_BEACH, B_HOLLOW, B_PLAINS, B_GRASSLAND, B_FOREST, B_MAPLE, B_AUTUMN, B_FOOTHILLS,
                    B_LOWMTN, B_MOOR, B_MIDMTN, B_HIGHMTN, B_PEAK, B_PLATEAU, B_GLIMMER };
inline uint8_t islandBiome(int b) {
    using namespace island;
    static const uint8_t T[] = { Ocean, Beach, Hollow, Plains, Grassland, Forest, MapleForest, AutumnUplands, Foothills,
                                 LowMountain, HighlandMoor, MidMountain, HighMountain, Peak, Plateau, Glimmer };
    return T[std::clamp(b, 0, 15)];
}
// The first slice's section kinds for a biome (trees, the ATV park's ground)
uint8_t kindOf(int b);

struct Build {          // what build() makes besides the chart (for the test and the menu)
    int trails = 0;
    double ms = 0;
};

slice::Chart build(const Params& opt, Build* info = nullptr);

// The first seed from `seed` up whose world has a Glimmer meadow (a rare landmark), for a
// world opened at the Glimmer portal (Eddie, 2026-12-13: "open the glimmer portal which should
// step through seeds and open a portal in the center of the glimmer"). At most `tries` seeds;
// -1 if none had one. `out` gets that world's chart
int glimmerSeed(int seed, slice::Chart* out = nullptr, int tries = 200, Params P = Params());

} // namespace slice2
