#pragma once
// ══════════════════════════════════════════════════════════
// RoadVillage — the second kind of village: landmarks, road tiles
// on the chunk grid, generated homes
// ══════════════════════════════════════════════════════════
// (Claude, 2026-11-27; Eddie: "Go ahead and try building a new village
// type with these structures and the road we discussed. Let's not
// depreciate the old kind in code yet." Worked out first in the
// browser: the Village Road Lab and the Home Plan Lab.)
// The old kind (game/Village.h, console `village`) is untouched.
//
// The village is a grid of cells, one chunk each (128 voxels), and:
//   ground      each cell's height (the ground averaged over it) and
//               whether it's water; and finer heights every 8 voxels
//               for painting
//   landmarks   first: the square on the flattest ground near the
//               middle, the church on high ground by it, the tavern
//               by it, the smithy towards a gate, the fishery (and a
//               mill) by water; gates on the edges. Only where a road
//               could reach them from the square within the max climb
//   road tiles  the set of directions a cell's road goes, of 8 (N NE
//               E SE S SW W NW): straight (diagonals too), 45° and 90°
//               bends, T, crossroads (45° branches if allowed); the
//               square a plaza (any ways at least 90° apart); a door
//               or a gate a dead end, nowhere else. Every cell checks
//               all 8 neighbours (each way it goes, the neighbour comes
//               back), two diagonals may not cross at a corner, and
//               two cells joined may differ in height by at most the
//               max climb (× 1.41 diagonally)
//   trunk       each landmark and gate joined to the network by a path
//               search over those rules (climbing and turning cost,
//               90° most), the cheapest first, so it all connects;
//               then a collapse (wave function collapse) fills the
//               rest: the trunk's cells may grow branches, the extra
//               roads setting weighs how many. Loops that touch no
//               landmark are pruned
//   painting    the tiles say which way; each link between two cells
//               finds its own line over the ground inside them (gentle
//               grades cost little), then it's smoothed; the level
//               along it is the ground averaged, its grade kept even,
//               pinned where roads meet to the cell's own height
// Headless to here (tests/village2_test.cpp): it reads the ground
// through a Sampler. build() (below) lays the roads, puts generated
// homes (game/HomeGen.h) on the cells along them facing the road,
// the landmarks' buildings (the old village's blueprints: church,
// hall, store, the square; the smithy a generated smith's home), a
// well, lanterns and a path to each front door.
// Console: village2 [seed] [size] [palette] (game/Commands.h).
#include "HomeGen.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <vector>

namespace roadvillage {

constexpr int CELL = 128;                // voxels a cell (a chunk)
constexpr int FR = 16;                   // fine samples a cell side, for painting
constexpr int FV = CELL / FR;            // voxels between them

static const int DX8[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, DZ8[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };   // N NE E SE S SW W NW
inline int opp(int d) { return (d + 4) & 7; }
inline bool has(uint8_t m, int d) { return (m >> (d & 7)) & 1; }
inline int popcount8(uint8_t m) { int c = 0; while (m) { m &= (uint8_t)(m - 1); c++; } return c; }
inline int sep(int a, int b) { int s = std::abs(a - b) & 7; return std::min(s, 8 - s); }

enum class Cls : uint8_t { Empty, Stub, Straight, Bend45, Bend90, Sharp, Tee, Wye, Fork, Cross, Star, Many, Plaza };
inline const char* clsName(Cls c) {
    static const char* N[] = { "empty", "door/gate", "straight", "45 bend", "90 bend", "sharp", "T", "45 branch", "fork", "crossroads", "star", "many", "square" };
    return N[(int)c];
}
Cls classify(uint8_t m);
// a plaza's: roads in from any ways at least 90° apart
inline bool plazaOK(uint8_t m) {
    std::vector<int> b; for (int d = 0; d < 8; d++) if (has(m, d)) b.push_back(d);
    for (size_t i = 0; i < b.size(); i++) for (size_t j = i + 1; j < b.size(); j++) if (sep(b[i], b[j]) < 2) return false;
    return !b.empty();
}

// The tiles and which may sit beside which
struct Tiles {
    std::vector<uint8_t> mask;
    std::vector<Cls> cls;
    std::array<std::vector<uint8_t>, 8> compat;    // [d][t * T + u]: u may be the neighbour of t in direction d
    int T = 0;
    Tiles();
};
inline const Tiles& tiles() { static Tiles t; return t; }

struct Options {
    uint32_t seed = 1;
    int size = 8;                        // cells a side
    int climb = 40;                      // the most two joined cells' heights may differ (voxels)
    int extra = 25;                      // extra roads beyond the trunk, 0..100
    int gates = 3;
    bool allow90 = true, allowCross = true, allowWye = false;
    bool church = true, smithy = true, fishery = true, tavern = true, mill = false;
    // the main roads (2026-11-28: wider and edged, Eddie: "I may want the main
    // path blocks to be a wider more defined road"): the road's own blocks
    // come from the palette's road / curb roles (Palettes.h), else these
    int roadWidth = 13, verge = 4;
    bool curb = true;                    // a row of edge stones each side
    std::string roadBlock = "gravel", curbBlock = "cobblestone";
    int pathWidth = 3;                   // a front door's path
    // the plots between the roads (game/RoadPlots.h: recursive splitting)
    int   lotSize = 90, lotDepth = 100;  // voxels: about 30 ft square, 33 ft back from a road (HomeGen's homes are 45-81 voxels a side)
    float diagonal = 0.0f;               // share of cuts across a road tilted (wedge lots)
    bool  fillBlocks = false;            // also cut up blocks the roads close in
    float yardTrees = 0.33f;             // share of the trees in yards and spare ground that stay
    // farms (world/Farms.h) on spare plots and plots left without a home, a
    // storehouse with the village's seeds (2026-11-28)
    bool  farms = true;
    int   farmMax = 4;                   // a farm's most cells each way
    // how much farmland: about this many plots for each home (a home eats
    // about one food a day; a wheat plot makes about one bread a day), plus
    // farmSpare; the farms nearest the square first. The rest of the spare
    // ground is left as meadow and yard (2026-11-28: 24 farms in one village
    // was far more than it ate)
    int   farmPlotsPerHome = 4, farmSpare = 8;
    // the ground softened before the roads (world/TerrainOps.h smoothArea)
    bool  smooth = true;
    int   smoothRadius = 10, smoothMax = 6;
    float roadGrade = 0.34f;             // the painted road's steepest (rise per voxel)
};

enum class Kind : uint8_t { Land, Water, Square, Landmark, Gate };
enum class Mark : uint8_t { Square, Church, Smithy, Fishery, Tavern, Mill, Gate };
inline const char* markName(Mark m) { static const char* N[] = { "square", "church", "smithy", "fishery", "tavern", "mill", "gate" }; return N[(int)m]; }

// The ground, read from the world (or made up, in tests): ground level
// (the first air above the ground) and whether there's water there
struct Sampler {
    std::function<int(int, int)> ground;
    std::function<bool(int, int)> water;
};

struct Line { std::vector<glm::vec2> pts; std::vector<int> level; };   // world x/z, the road's level at each

struct Layout {
    int S = 0;
    glm::ivec2 origin{ 0 };              // world x/z of cell (0, 0)'s corner (a chunk corner)
    std::vector<float> ch;               // S * S: each cell's height
    std::vector<uint8_t> wet;
    int F = 0;                           // fine samples a side (S * FR)
    std::vector<int> fh;                 // F * F
    std::vector<uint8_t> fw;             // F * F: water there
    std::vector<Kind> kind;
    std::map<int, Mark> marks;           // cell → landmark
    int square = -1;
    std::map<int, int> gateOut;          // gate cell → the way out (N E S W as 0 2 4 6)
    std::vector<uint8_t> reach;          // reachable from the square within the climb
    std::vector<uint8_t> mask;           // the road tiles
    std::vector<uint8_t> trunk;          // the trunk's part of each
    std::vector<int> failed;             // landmarks no road could join
    int attempts = 0, contradictions = 0, pruned = 0;
    bool ok = false;
    std::string why;
    std::vector<Line> lines;             // painted
    float maxGrade = 0.0f;
    glm::vec2 cellMid(int i) const { return glm::vec2((float)(origin.x + (i % S) * CELL + CELL / 2), (float)(origin.y + (i / S) * CELL + CELL / 2)); }
    bool joined(int i) const;
};

// mulberry32, as the labs
struct Rng {
    uint32_t a;
    explicit Rng(uint32_t s) : a(s) {}
    float operator()() { a += 0x6D2B79F5u; uint32_t t = a; t = (t ^ (t >> 15)) * (t | 1u); t ^= t + (t ^ (t >> 7)) * (t | 61u); return (float)((t ^ (t >> 14)) / 4294967296.0); }
};

// ── The ground ────────────────────────────────────────────
void readGround(Layout& L, const Sampler& s);

// ── Landmarks and gates ───────────────────────────────────
void placeLandmarks(Layout& L, const Options& o);

// ── Which tiles a cell may hold ───────────────────────────
inline bool tileAllowed(Cls c, const Options& o) {
    if (c == Cls::Bend90 && !o.allow90) return false;
    if (c == Cls::Cross && !o.allowCross) return false;
    if (c == Cls::Wye && !o.allowWye) return false;
    return true;
}
std::vector<uint8_t> cellTiles(const Layout& L, int i, const Options& o);

// ── Wave function collapse over 8 neighbours ──────────────
bool collapse(const Layout& L, std::vector<uint8_t> dom, const std::vector<float>& wts, Rng& R, std::vector<uint8_t>& maskOut, bool& initial);

// Is this road tile one this kind of cell may have?
inline bool validFor(Kind k, uint8_t m, const Options& o) {
    Cls c = classify(m);
    if (k == Kind::Square) return plazaOK(m);
    if (!tileAllowed(c, o)) return false;
    return c == Cls::Straight || c == Cls::Bend45 || c == Cls::Bend90 || c == Cls::Tee || c == Cls::Cross || c == Cls::Wye;
}

// ── The trunk: each landmark and gate joined, the cheapest first ──
void trunk(Layout& L, const Options& o);

// Road pieces with no landmark or gate on them lead nowhere: out
int prune(Layout& L);



// ── The roads: trunk, then the collapse ───────────────────
void roads(Layout& L, const Options& o);

// ── Painting ──────────────────────────────────────────────
void paint(Layout& L, const Options& o);

// All of it: the ground read, the landmarks, the roads, the painting.
// center: world x/z the village is round (its square near there)
Layout layout(const Sampler& s, glm::ivec2 center, const Options& o);

} // namespace roadvillage
