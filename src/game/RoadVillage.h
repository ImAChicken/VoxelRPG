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
inline Cls classify(uint8_t m) {
    int n = popcount8(m);
    std::vector<int> b; for (int d = 0; d < 8; d++) if (has(m, d)) b.push_back(d);
    if (n == 0) return Cls::Empty;
    if (n == 1) return Cls::Stub;
    if (n == 2) { int s = sep(b[0], b[1]); return s == 4 ? Cls::Straight : s == 3 ? Cls::Bend45 : s == 2 ? Cls::Bend90 : Cls::Sharp; }
    if (n == 3) {
        for (int a : b) if (has(m, opp(a))) { int t = -1; for (int x : b) if (x != a && x != opp(a)) t = x; return sep(t, a) == 2 ? Cls::Tee : Cls::Wye; }
        return Cls::Fork;
    }
    if (n == 4) return m == 0x55 || m == 0xAA ? Cls::Cross : Cls::Star;
    return Cls::Many;
}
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
    Tiles() {
        for (int m = 0; m < 256; m++) {
            Cls c = classify((uint8_t)m);
            bool std_ = c == Cls::Empty || c == Cls::Stub || c == Cls::Straight || c == Cls::Bend45 || c == Cls::Bend90 || c == Cls::Tee || c == Cls::Wye || c == Cls::Cross;
            if (std_) { mask.push_back((uint8_t)m); cls.push_back(c); }
            else if (popcount8((uint8_t)m) >= 3 && plazaOK((uint8_t)m)) { mask.push_back((uint8_t)m); cls.push_back(Cls::Plaza); }
        }
        T = (int)mask.size();
        for (int d = 0; d < 8; d++) {
            compat[(size_t)d].assign((size_t)(T * T), 0);
            for (int t = 0; t < T; t++) for (int u = 0; u < T; u++) {
                uint8_t a = mask[(size_t)t], b = mask[(size_t)u];
                bool ok = has(a, d) == has(b, opp(d));
                if (ok && d % 2 == 0) {                   // no diagonals crossing at the corner
                    if (has(a, d + 1) && has(b, d + 3)) ok = false;
                    if (has(a, d + 7) && has(b, d + 5)) ok = false;
                }
                compat[(size_t)d][(size_t)(t * T + u)] = ok ? 1 : 0;
            }
        }
    }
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
inline void readGround(Layout& L, const Sampler& s) {
    const int S = L.S;
    L.F = S * FR;
    L.fh.assign((size_t)(L.F * L.F), 0);
    L.fw.assign((size_t)(L.F * L.F), 0);
    std::vector<uint8_t>& fw = L.fw;
    for (int z = 0; z < L.F; z++) for (int x = 0; x < L.F; x++) {
        int wx = L.origin.x + x * FV + FV / 2, wz = L.origin.y + z * FV + FV / 2;
        L.fh[(size_t)(z * L.F + x)] = s.ground(wx, wz);
        fw[(size_t)(z * L.F + x)] = s.water && s.water(wx, wz) ? 1 : 0;
    }
    // gaps (no ground found): from the neighbours
    for (int pass = 0; pass < 4; pass++)
        for (int z = 0; z < L.F; z++) for (int x = 0; x < L.F; x++) {
            int& h = L.fh[(size_t)(z * L.F + x)];
            if (h >= 0) continue;
            for (int k = 0; k < 8; k++) { int nx = x + DX8[k], nz = z + DZ8[k]; if (nx >= 0 && nz >= 0 && nx < L.F && nz < L.F && L.fh[(size_t)(nz * L.F + nx)] >= 0) { h = L.fh[(size_t)(nz * L.F + nx)]; break; } }
        }
    L.ch.assign((size_t)(S * S), 0.0f);
    L.wet.assign((size_t)(S * S), 0);
    for (int cz = 0; cz < S; cz++) for (int cx = 0; cx < S; cx++) {
        float sum = 0; int w = 0;
        for (int z = 0; z < FR; z++) for (int x = 0; x < FR; x++) {
            size_t k = (size_t)((cz * FR + z) * L.F + cx * FR + x);
            sum += (float)L.fh[k]; w += fw[k];
        }
        L.ch[(size_t)(cz * S + cx)] = sum / (float)(FR * FR);
        L.wet[(size_t)(cz * S + cx)] = w > FR * FR * 45 / 100 ? 1 : 0;
    }
}

// ── Landmarks and gates ───────────────────────────────────
inline void placeLandmarks(Layout& L, const Options& o) {
    const int S = L.S, n = S * S;
    Rng R(o.seed * 17u + 9u);
    L.kind.assign((size_t)n, Kind::Land);
    for (int i = 0; i < n; i++) if (L.wet[(size_t)i]) L.kind[(size_t)i] = Kind::Water;
    auto X = [&](int i) { return i % S; }; auto Z = [&](int i) { return i / S; };
    auto dist = [&](int a, int b) { return std::hypot((float)(X(a) - X(b)), (float)(Z(a) - Z(b))); };
    auto rough = [&](int i) { float s = 0; int c = 0; for (int k = 0; k < 8; k++) { int nx = X(i) + DX8[k], nz = Z(i) + DZ8[k]; if (nx < 0 || nz < 0 || nx >= S || nz >= S) continue; s += std::fabs(L.ch[(size_t)(nz * S + nx)] - L.ch[(size_t)i]); c++; } return c ? s / (float)c : 0.0f; };
    auto nearWater = [&](int i) { for (int k = 0; k < 8; k++) { int nx = X(i) + DX8[k], nz = Z(i) + DZ8[k]; if (nx >= 0 && nz >= 0 && nx < S && nz < S && L.wet[(size_t)(nz * S + nx)]) return true; } return false; };
    auto inner = [&](int i) { return X(i) >= 1 && Z(i) >= 1 && X(i) < S - 1 && Z(i) < S - 1; };
    bool reachReady = false;
    auto freeCell = [&](int i) {
        if (L.kind[(size_t)i] != Kind::Land || (reachReady && !L.reach[(size_t)i])) return false;
        for (auto& [j, m] : L.marks) if (dist(i, j) < 2.0f) return false;
        return true;
    };
    auto pick = [&](const std::function<bool(int)>& ok, const std::function<float(int)>& score) {
        int b = -1; float bs = -1e30f;
        for (int i = 0; i < n; i++) if (ok(i)) { float s = score(i) + R() * 0.01f; if (s > bs) { bs = s; b = i; } }
        return b;
    };
    auto put = [&](int i, Mark m) {
        if (i < 0) return -1;
        L.kind[(size_t)i] = m == Mark::Square ? Kind::Square : m == Mark::Gate ? Kind::Gate : Kind::Landmark;
        L.marks[i] = m;
        return i;
    };
    const float mid = (S - 1) * 0.5f;
    L.square = put(pick([&](int i) { return freeCell(i) && inner(i); },
                        [&](int i) { return -rough(i) * 0.06f - std::hypot(X(i) - mid, Z(i) - mid) * 0.9f; }), Mark::Square);
    if (L.square < 0) { L.why = "no dry ground for the square"; return; }
    // where a road could go from the square
    L.reach.assign((size_t)n, 0);
    L.reach[(size_t)L.square] = 1;
    std::queue<int> q; q.push(L.square);
    while (!q.empty()) {
        int i = q.front(); q.pop();
        for (int k = 0; k < 8; k++) {
            int nx = X(i) + DX8[k], nz = Z(i) + DZ8[k];
            if (nx < 0 || nz < 0 || nx >= S || nz >= S) continue;
            int j = nz * S + nx;
            if (L.reach[(size_t)j] || L.kind[(size_t)j] == Kind::Water) continue;
            if (std::fabs(L.ch[(size_t)j] - L.ch[(size_t)i]) > o.climb * (k % 2 ? 1.414f : 1.0f)) continue;
            L.reach[(size_t)j] = 1; q.push(j);
        }
    }
    reachReady = true;
    // gates: on the edges, spread round, on gentle ground
    auto borderDir = [&](int i) { return Z(i) == 0 ? 0 : X(i) == S - 1 ? 2 : Z(i) == S - 1 ? 4 : X(i) == 0 ? 6 : -1; };
    auto corner = [&](int i) { return (X(i) == 0 || X(i) == S - 1) && (Z(i) == 0 || Z(i) == S - 1); };
    int startSide = (int)(R() * 4.0f) & 3;
    static const int ORDER[4] = { 0, 2, 1, 3 };
    std::vector<int> gates;
    for (int k = 0; k < std::clamp(o.gates, 0, 4); k++) {
        int want = ((startSide + ORDER[k]) % 4) * 2;
        int g = pick([&](int i) {
            if (!freeCell(i) || borderDir(i) != want || corner(i)) return false;
            for (int j : gates) if (dist(i, j) < 3.0f) return false;
            return true;
        }, [&](int i) { return -rough(i) * 0.05f - std::fabs(L.ch[(size_t)i] - L.ch[(size_t)L.square]) * 0.004f; });
        if (g >= 0) { put(g, Mark::Gate); gates.push_back(g); L.gateOut[g] = borderDir(g); }
    }
    auto nearestGate = [&](int i) { float b = 99; for (int j : gates) b = std::min(b, dist(i, j)); return b; };
    const int sq = L.square;
    if (o.church)  put(pick([&](int i) { return freeCell(i) && inner(i) && dist(i, sq) <= 3.2f; }, [&](int i) { return L.ch[(size_t)i] * 0.02f - rough(i) * 0.03f; }), Mark::Church);
    if (o.tavern)  put(pick([&](int i) { return freeCell(i) && inner(i) && dist(i, sq) <= 3.0f; }, [&](int i) { return -rough(i) * 0.03f - dist(i, sq) * 0.5f; }), Mark::Tavern);
    if (o.smithy)  put(pick([&](int i) { return freeCell(i) && inner(i); }, [&](int i) { return -nearestGate(i) - std::fabs(dist(i, sq) - 3.5f) * 0.5f - rough(i) * 0.02f; }), Mark::Smithy);
    if (o.fishery) put(pick([&](int i) { return freeCell(i) && nearWater(i); }, [&](int i) { return -dist(i, sq) * 0.5f - rough(i) * 0.02f; }), Mark::Fishery);
    if (o.mill)    put(pick([&](int i) { return freeCell(i) && nearWater(i); }, [&](int i) { return -std::fabs(dist(i, sq) - 4.0f) - rough(i) * 0.02f; }), Mark::Mill);
}

// ── Which tiles a cell may hold ───────────────────────────
inline bool tileAllowed(Cls c, const Options& o) {
    if (c == Cls::Bend90 && !o.allow90) return false;
    if (c == Cls::Cross && !o.allowCross) return false;
    if (c == Cls::Wye && !o.allowWye) return false;
    return true;
}
inline std::vector<uint8_t> cellTiles(const Layout& L, int i, const Options& o) {
    const Tiles& TT = tiles();
    const int S = L.S, x = i % S, z = i / S;
    const Kind k = L.kind[(size_t)i];
    std::vector<uint8_t> out((size_t)TT.T, 0);
    for (int t = 0; t < TT.T; t++) {
        const uint8_t m = TT.mask[(size_t)t];
        const Cls c = TT.cls[(size_t)t];
        if (k == Kind::Water) { out[(size_t)t] = c == Cls::Empty; continue; }
        if (k == Kind::Square) { if (!plazaOK(m)) continue; }
        else if (c == Cls::Plaza) continue;
        else if (!tileAllowed(c, o)) continue;
        if (k == Kind::Landmark && c != Cls::Stub) continue;
        if (k == Kind::Gate) {
            int g = L.gateOut.at(i);
            if (!has(m, g) || popcount8(m) != 2 || !(c == Cls::Straight || c == Cls::Bend45 || c == Cls::Bend90)) continue;
        }
        if ((k == Kind::Land) && c == Cls::Stub) continue;
        bool ok = true;
        for (int d = 0; d < 8 && ok; d++) {
            if (!has(m, d)) continue;
            int nx = x + DX8[d], nz = z + DZ8[d];
            if (nx < 0 || nz < 0 || nx >= S || nz >= S) { ok = k == Kind::Gate && d == L.gateOut.at(i); continue; }
            int j = nz * S + nx;
            if (L.kind[(size_t)j] == Kind::Water) ok = false;
            else if (std::fabs(L.ch[(size_t)j] - L.ch[(size_t)i]) > o.climb * (d % 2 ? 1.414f : 1.0f)) ok = false;
        }
        out[(size_t)t] = ok ? 1 : 0;
    }
    return out;
}

// ── Wave function collapse over 8 neighbours ──────────────
inline bool collapse(const Layout& L, std::vector<uint8_t> dom, const std::vector<float>& wts, Rng& R, std::vector<uint8_t>& maskOut, bool& initial) {
    const Tiles& TT = tiles();
    const int S = L.S, n = S * S, T = TT.T;
    std::vector<int> cnt((size_t)n, 0);
    for (int i = 0; i < n; i++) for (int t = 0; t < T; t++) cnt[(size_t)i] += dom[(size_t)(i * T + t)];
    std::vector<int> stack;
    auto propagate = [&]() {
        while (!stack.empty()) {
            int i = stack.back(); stack.pop_back();
            int x = i % S, z = i / S;
            for (int d = 0; d < 8; d++) {
                int nx = x + DX8[d], nz = z + DZ8[d];
                if (nx < 0 || nz < 0 || nx >= S || nz >= S) continue;
                int j = nz * S + nx;
                const std::vector<uint8_t>& C = TT.compat[(size_t)d];
                bool changed = false;
                for (int u = 0; u < T; u++) {
                    if (!dom[(size_t)(j * T + u)]) continue;
                    bool ok = false;
                    for (int t = 0; t < T && !ok; t++) if (dom[(size_t)(i * T + t)] && C[(size_t)(t * T + u)]) ok = true;
                    if (!ok) { dom[(size_t)(j * T + u)] = 0; cnt[(size_t)j]--; changed = true; }
                }
                if (cnt[(size_t)j] == 0) return false;
                if (changed) stack.push_back(j);
            }
        }
        return true;
    };
    initial = true;
    for (int i = 0; i < n; i++) { if (!cnt[(size_t)i]) return false; stack.push_back(i); }
    if (!propagate()) return false;
    initial = false;
    for (;;) {
        int best = -1; float bestE = 1e30f;
        for (int i = 0; i < n; i++) {
            if (cnt[(size_t)i] <= 1) continue;
            float s = 0, sl = 0;
            for (int t = 0; t < T; t++) if (dom[(size_t)(i * T + t)]) { float w = wts[(size_t)(i * T + t)] + 1e-6f; s += w; sl += w * std::log(w); }
            float e = std::log(s) - sl / s + R() * 1e-3f;
            if (e < bestE) { bestE = e; best = i; }
        }
        if (best < 0) break;
        float total = 0;
        for (int t = 0; t < T; t++) if (dom[(size_t)(best * T + t)]) total += wts[(size_t)(best * T + t)] + 1e-6f;
        float r = R() * total; int pick = -1;
        for (int t = 0; t < T; t++) if (dom[(size_t)(best * T + t)]) { r -= wts[(size_t)(best * T + t)] + 1e-6f; pick = t; if (r <= 0) break; }
        for (int t = 0; t < T; t++) dom[(size_t)(best * T + t)] = t == pick ? 1 : 0;
        cnt[(size_t)best] = 1;
        stack.push_back(best);
        if (!propagate()) return false;
    }
    maskOut.assign((size_t)n, 0);
    for (int i = 0; i < n; i++) for (int t = 0; t < T; t++) if (dom[(size_t)(i * T + t)]) { maskOut[(size_t)i] = TT.mask[(size_t)t]; break; }
    return true;
}

// Is this road tile one this kind of cell may have?
inline bool validFor(Kind k, uint8_t m, const Options& o) {
    Cls c = classify(m);
    if (k == Kind::Square) return plazaOK(m);
    if (!tileAllowed(c, o)) return false;
    return c == Cls::Straight || c == Cls::Bend45 || c == Cls::Bend90 || c == Cls::Tee || c == Cls::Cross || c == Cls::Wye;
}

// ── The trunk: each landmark and gate joined, the cheapest first ──
inline void trunk(Layout& L, const Options& o) {
    const int S = L.S, n = S * S;
    L.trunk.assign((size_t)n, 0);
    std::vector<uint8_t> on((size_t)n, 0);
    on[(size_t)L.square] = 1;
    const int maxTurn = o.allow90 ? 2 : 1;
    static const float TURN[3] = { 0.0f, 0.35f, 1.2f };
    auto crosses = [&](int x, int z, int d) {
        if (d % 2 == 0) return false;
        int ax = x + DX8[d], az = z, bx = x, bz = z + DZ8[d];
        if (ax < 0 || az < 0 || ax >= S || az >= S || bx < 0 || bz < 0 || bx >= S || bz >= S) return false;
        int towards = -1;
        for (int k = 0; k < 8; k++) if (DX8[k] == bx - ax && DZ8[k] == bz - az) towards = k;
        return has(L.trunk[(size_t)(az * S + ax)], towards);
    };
    struct Found { float cost; std::vector<int> path; };
    auto search = [&](int start, Found& out) {
        const int N = n * 9;
        std::vector<float> g((size_t)N, 1e30f);
        std::vector<int> came((size_t)N, -1);
        std::vector<uint8_t> done((size_t)N, 0);
        using Q = std::pair<float, int>;
        std::priority_queue<Q, std::vector<Q>, std::greater<Q>> heap;
        auto gi = L.gateOut.find(start);
        int s0 = start * 9 + (gi != L.gateOut.end() ? opp(gi->second) : 8);
        g[(size_t)s0] = 0; heap.push({ 0.0f, s0 });
        while (!heap.empty()) {
            auto [cst, s] = heap.top(); heap.pop();
            if (done[(size_t)s]) continue;
            done[(size_t)s] = 1;
            int i = s / 9, inDir = s % 9, x = i % S, z = i / S;
            if (on[(size_t)i] && i != start) {
                out.cost = g[(size_t)s]; out.path.clear();
                for (int c = s; c >= 0; c = came[(size_t)c]) out.path.push_back(c / 9);
                std::reverse(out.path.begin(), out.path.end());
                return true;
            }
            for (int d = 0; d < 8; d++) {
                if (inDir < 8 && sep(d, inDir) > maxTurn) continue;
                int nx = x + DX8[d], nz = z + DZ8[d];
                if (nx < 0 || nz < 0 || nx >= S || nz >= S) continue;
                int j = nz * S + nx;
                Kind kj = L.kind[(size_t)j];
                if (kj == Kind::Water || ((kj == Kind::Landmark || kj == Kind::Gate) && !on[(size_t)j])) continue;
                float climb = std::fabs(L.ch[(size_t)j] - L.ch[(size_t)i]), lim = o.climb * (d % 2 ? 1.414f : 1.0f);
                if (climb > lim || crosses(x, z, d)) continue;
                if (inDir < 8 && i != start && !validFor(Kind::Land, (uint8_t)((1 << opp(inDir)) | (1 << d)), o)) continue;
                if (i == start && gi != L.gateOut.end() && !validFor(Kind::Land, (uint8_t)((1 << gi->second) | (1 << d)), o)) continue;
                float len = d % 2 ? 1.414f : 1.0f;
                float c = len * (1.0f + 1.6f * climb / (float)o.climb) + (inDir < 8 ? TURN[sep(d, inDir)] : 0.0f);
                if (on[(size_t)j]) {
                    if (kj == Kind::Landmark || kj == Kind::Gate) continue;
                    if (!validFor(kj, (uint8_t)(L.trunk[(size_t)j] | (1 << opp(d))), o)) continue;
                }
                int t = j * 9 + d;
                if (g[(size_t)s] + c < g[(size_t)t]) { g[(size_t)t] = g[(size_t)s] + c; came[(size_t)t] = s; heap.push({ g[(size_t)t], t }); }
            }
        }
        return false;
    };
    std::set<int> left;
    for (auto& [i, m] : L.marks) if (i != L.square) left.insert(i);
    while (!left.empty()) {
        Found best; best.cost = 1e30f; int bestI = -1;
        for (int i : left) { Found f; if (search(i, f) && f.cost < best.cost) { best = f; bestI = i; } }
        if (bestI < 0) { for (int i : left) L.failed.push_back(i); break; }
        for (size_t k = 0; k + 1 < best.path.size(); k++) {
            int a = best.path[k], b = best.path[k + 1];
            int d = -1;
            for (int e = 0; e < 8; e++) if (DX8[e] == b % S - a % S && DZ8[e] == b / S - a / S) d = e;
            L.trunk[(size_t)a] |= (uint8_t)(1 << d); L.trunk[(size_t)b] |= (uint8_t)(1 << opp(d));
            on[(size_t)a] = 1;
        }
        auto g = L.gateOut.find(bestI);
        if (g != L.gateOut.end()) L.trunk[(size_t)bestI] |= (uint8_t)(1 << g->second);
        left.erase(bestI);
    }
}

// Road pieces with no landmark or gate on them lead nowhere: out
inline int prune(Layout& L) {
    const int S = L.S;
    std::vector<int> comp((size_t)(S * S), -1);
    int removed = 0, c = 0;
    for (int s = 0; s < S * S; s++) {
        if (!L.mask[(size_t)s] || comp[(size_t)s] >= 0) continue;
        std::vector<int> q = { s }; comp[(size_t)s] = c; bool lm = false;
        for (size_t h = 0; h < q.size(); h++) {
            int i = q[h], x = i % S, z = i / S;
            if (L.marks.count(i)) lm = true;
            for (int d = 0; d < 8; d++) {
                if (!has(L.mask[(size_t)i], d)) continue;
                int nx = x + DX8[d], nz = z + DZ8[d];
                if (nx < 0 || nz < 0 || nx >= S || nz >= S) continue;
                int j = nz * S + nx;
                if (comp[(size_t)j] < 0 && L.mask[(size_t)j]) { comp[(size_t)j] = c; q.push_back(j); }
            }
        }
        if (!lm) { for (int i : q) L.mask[(size_t)i] = 0; removed += (int)q.size(); }
        c++;
    }
    return removed;
}

inline bool Layout::joined(int i) const {
    // on one network with the square?
    std::vector<uint8_t> seen((size_t)(S * S), 0);
    std::vector<int> q = { square }; seen[(size_t)square] = 1;
    for (size_t h = 0; h < q.size(); h++) {
        int a = q[h], x = a % S, z = a / S;
        for (int d = 0; d < 8; d++) {
            if (!has(mask[(size_t)a], d)) continue;
            int nx = x + DX8[d], nz = z + DZ8[d];
            if (nx < 0 || nz < 0 || nx >= S || nz >= S) continue;
            int j = nz * S + nx;
            if (!seen[(size_t)j] && has(mask[(size_t)j], opp(d))) { seen[(size_t)j] = 1; q.push_back(j); }
        }
    }
    return seen[(size_t)i] != 0;
}

// ── The roads: trunk, then the collapse ───────────────────
inline void roads(Layout& L, const Options& o) {
    const Tiles& TT = tiles();
    const int S = L.S, n = S * S, T = TT.T;
    trunk(L, o);
    std::vector<uint8_t> dom((size_t)(n * T));
    std::vector<float> wts((size_t)(n * T));
    const float extra = std::clamp(o.extra, 0, 100) / 100.0f;
    static const std::map<Cls, float> W = { { Cls::Empty, 1 }, { Cls::Straight, 1 }, { Cls::Bend45, 0.55f }, { Cls::Bend90, 0.3f },
                                            { Cls::Tee, 0.22f }, { Cls::Cross, 0.08f }, { Cls::Wye, 0.12f }, { Cls::Stub, 1 }, { Cls::Plaza, 1 } };
    std::set<int> failed(L.failed.begin(), L.failed.end());
    for (int i = 0; i < n; i++) {
        std::vector<uint8_t> ok = cellTiles(L, i, o);
        const uint8_t need = L.trunk[(size_t)i];
        const bool isTrunk = need || i == L.square;
        for (int t = 0; t < T; t++) {
            const uint8_t m = TT.mask[(size_t)t];
            const Cls c = TT.cls[(size_t)t];
            uint8_t allow = ok[(size_t)t];
            float w = W.at(c);
            if (failed.count(i)) { allow = c == Cls::Empty; w = 1; }
            else if (isTrunk) {
                if ((m & need) != need) allow = 0;
                else if (m == need && validFor(L.kind[(size_t)i], m, o)) allow = 1;   // the trunk decided it
                if (extra == 0.0f && m != need) allow = 0;
                w = m == need ? 40.0f : 1.0f;
            } else if (L.kind[(size_t)i] == Kind::Land) {
                if (extra == 0.0f && c != Cls::Empty) allow = 0;
                w = c == Cls::Empty ? 1.0f : w * extra * 0.25f;
            }
            dom[(size_t)(i * T + t)] = allow;
            wts[(size_t)(i * T + t)] = w;
        }
    }
    for (L.attempts = 1; L.attempts <= 40; L.attempts++) {
        Rng R(o.seed * 131u + (uint32_t)L.attempts);
        bool initial = false;
        if (collapse(L, dom, wts, R, L.mask, initial)) { L.ok = true; break; }
        if (initial) { L.why = "no road tile fits a cell"; break; }
        L.contradictions++;
    }
    if (!L.ok) {   // the trunk alone (it's valid by itself)
        L.mask = L.trunk; L.ok = true;
        if (L.why.empty()) L.why = "the extra roads didn't settle; just the trunk";
    }
    L.pruned = prune(L);
}

// ── Painting ──────────────────────────────────────────────
inline void paint(Layout& L, const Options& o) {
    const int S = L.S, F = L.F;
    const float maxGrade = (float)o.climb / (float)CELL;
    auto hAt = [&](int fx, int fz) { return (float)L.fh[(size_t)(std::clamp(fz, 0, F - 1) * F + std::clamp(fx, 0, F - 1))]; };
    auto centre = [&](int i) { return glm::ivec2((i % S) * FR + FR / 2, (i / S) * FR + FR / 2); };
    auto linkPath = [&](int a, int b, int d) {
        std::set<int> allowed = { a, b };
        if (d % 2) { allowed.insert((a / S) * S + b % S); allowed.insert((b / S) * S + a % S); }
        glm::ivec2 s = centre(a), gl = centre(b);
        std::map<int, float> g; std::map<int, int> came;
        using Q = std::pair<float, int>;
        std::priority_queue<Q, std::vector<Q>, std::greater<Q>> heap;
        int s0 = s.y * F + s.x, goal = gl.y * F + gl.x;
        g[s0] = 0; heap.push({ 0.0f, s0 });
        std::set<int> done;
        glm::vec2 u = glm::vec2(gl - s); float ul = std::max(1.0f, glm::length(u));
        while (!heap.empty()) {
            auto [c0, k] = heap.top(); heap.pop();
            if (done.count(k)) continue;
            done.insert(k);
            if (k == goal) break;
            int x = k % F, z = k / F;
            for (int e = 0; e < 8; e++) {
                int nx = x + DX8[e], nz = z + DZ8[e];
                if (nx < 0 || nz < 0 || nx >= F || nz >= F) continue;
                if (!allowed.count((nz / FR) * S + nx / FR)) continue;
                float len = (e % 2 ? 1.414f : 1.0f) * FV;
                float r = std::fabs(hAt(nx, nz) - hAt(x, z)) / len / maxGrade;
                float dev = std::fabs((nx - s.x) * u.y - (nz - s.y) * u.x) / ul * FV;
                float c = len * (1.0f + 3.0f * r * r + (r > 1.0f ? 25.0f * (r - 1.0f) : 0.0f) + dev * 0.012f);
                int t = nz * F + nx;
                float ng = g[k] + c;
                auto it = g.find(t);
                if (it == g.end() || ng < it->second) { g[t] = ng; came[t] = k; heap.push({ ng, t }); }
            }
        }
        std::vector<glm::vec2> p;
        for (int c = goal;;) {
            p.push_back(glm::vec2((float)(c % F) + 0.5f, (float)(c / F) + 0.5f));
            if (c == s0) break;
            auto it = came.find(c); if (it == came.end()) break;
            c = it->second;
        }
        std::reverse(p.begin(), p.end());
        return p;
    };
    auto isNode = [&](int i) { return popcount8(L.mask[(size_t)i]) != 2 || L.marks.count(i); };
    auto step = [&](int i, int d) { int x = i % S + DX8[d], z = i / S + DZ8[d]; return x < 0 || z < 0 || x >= S || z >= S ? -1 : z * S + x; };
    std::set<std::pair<int, int>> used;
    struct Chain { std::vector<glm::vec2> fine; int from = -1, to = -1; };   // fine-sample coordinates; the node cells it joins (-1: an edge)
    std::vector<Chain> chains;
    auto walk = [&](int start, int d0) {
        Chain ch; ch.from = start;
        int i = start, d = d0;
        for (int guard = 0; guard < S * S; guard++) {
            int j = step(i, d);
            if (j < 0) {   // a gate: on out to the edge
                glm::ivec2 c = centre(i);
                glm::vec2 a((float)c.x + 0.5f, (float)c.y + 0.5f), b = a + glm::vec2((float)DX8[d], (float)DZ8[d]) * (float)(FR / 2);
                if (ch.fine.empty()) ch.fine.push_back(a);
                ch.fine.push_back(b);
                ch.to = -1;
                break;
            }
            std::pair<int, int> key(std::min(i, j), std::max(i, j));
            if (used.count(key)) break;
            used.insert(key);
            std::vector<glm::vec2> seg = linkPath(i, j, d);
            if (ch.fine.empty()) ch.fine = seg; else ch.fine.insert(ch.fine.end(), seg.begin() + 1, seg.end());
            ch.to = j;
            if (isNode(j)) break;
            int nd = -1;
            for (int e = 0; e < 8; e++) if (has(L.mask[(size_t)j], e) && e != opp(d)) nd = e;
            if (nd < 0) break;
            i = j; d = nd;
        }
        return ch;
    };
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < S * S; i++) {
            if (!L.mask[(size_t)i] || (pass == 0 && !isNode(i))) continue;
            for (int d = 0; d < 8; d++) if (has(L.mask[(size_t)i], d)) { Chain c = walk(i, d); if (c.fine.size() > 1) chains.push_back(c); }
        }
    // where roads meet: the cell's own height (its ground averaged, what
    // the climb rule went by), so two joined cells are never further apart
    // than the max climb over at least a cell's length: within the grade
    auto nodeLevel = [&](int i) { return L.ch[(size_t)i]; };
    L.lines.clear();
    L.maxGrade = 0.0f;
    for (const Chain& ch : chains) {
        // smooth (Chaikin, the ends kept)
        std::vector<glm::vec2> p = ch.fine;
        for (int it = 0; it < 3 && p.size() > 2; it++) {
            std::vector<glm::vec2> q = { p.front() };
            for (size_t k = 0; k + 1 < p.size(); k++) { q.push_back(p[k] * 0.75f + p[k + 1] * 0.25f); q.push_back(p[k] * 0.25f + p[k + 1] * 0.75f); }
            q.push_back(p.back());
            p.swap(q);
        }
        // to the world, every voxel or so
        Line ln;
        for (size_t k = 0; k + 1 < p.size(); k++) {
            glm::vec2 a = glm::vec2(L.origin) + p[k] * (float)FV, b = glm::vec2(L.origin) + p[k + 1] * (float)FV;
            int steps = std::max(1, (int)std::ceil(glm::length(b - a)));
            for (int s2 = 0; s2 < steps; s2++) ln.pts.push_back(a + (b - a) * ((float)s2 / (float)steps));
        }
        ln.pts.push_back(glm::vec2(L.origin) + p.back() * (float)FV);
        // the level: the ground along it averaged, pinned at the nodes, its grade kept
        const int N = (int)ln.pts.size();
        std::vector<float> raw((size_t)N), lv((size_t)N);
        for (int k = 0; k < N; k++) {
            glm::vec2 fp = (ln.pts[(size_t)k] - glm::vec2(L.origin)) / (float)FV - 0.5f;
            int x0 = (int)std::floor(fp.x), z0 = (int)std::floor(fp.y); float fx = fp.x - x0, fz = fp.y - z0;
            float a = hAt(x0, z0), b = hAt(x0 + 1, z0), c = hAt(x0, z0 + 1), d = hAt(x0 + 1, z0 + 1);
            raw[(size_t)k] = a + (b - a) * fx + (c - a) * fz + (a - b - c + d) * fx * fz;
        }
        const int win = 12;
        for (int k = 0; k < N; k++) {
            float s = 0; int c = 0;
            for (int j = std::max(0, k - win); j <= std::min(N - 1, k + win); j++) { s += raw[(size_t)j]; c++; }
            lv[(size_t)k] = s / (float)c;
        }
        bool pinA = ch.from >= 0, pinB = ch.to >= 0;
        if (pinA) lv[0] = nodeLevel(ch.from);
        if (pinB) lv[(size_t)N - 1] = nodeLevel(ch.to);
        // (each step as long as it really is: the points bunch up near the ends)
        auto stepLen = [&](int k) { return glm::length(ln.pts[(size_t)k] - ln.pts[(size_t)k - 1]); };
        for (int k = 1; k < N; k++) { float g = o.roadGrade * stepLen(k); lv[(size_t)k] = std::clamp(lv[(size_t)k], lv[(size_t)k - 1] - g, lv[(size_t)k - 1] + g); }
        if (pinB) lv[(size_t)N - 1] = nodeLevel(ch.to);
        for (int k = N - 2; k >= 0; k--) { float g = o.roadGrade * stepLen(k + 1); lv[(size_t)k] = std::clamp(lv[(size_t)k], lv[(size_t)k + 1] - g, lv[(size_t)k + 1] + g); }
        if (pinA) lv[0] = nodeLevel(ch.from);
        ln.level.resize((size_t)N);
        for (int k = 0; k < N; k++) ln.level[(size_t)k] = (int)std::lround(lv[(size_t)k]);
        // the steepest, over 10-voxel stretches (a voxel's rounding would overstate it)
        for (int k = 10; k < N; k++) {
            float len = 0;
            for (int j = k - 9; j <= k; j++) len += glm::length(ln.pts[(size_t)j] - ln.pts[(size_t)j - 1]);
            if (len > 8.0f) L.maxGrade = std::max(L.maxGrade, std::max(0.0f, std::fabs((float)(ln.level[(size_t)k] - ln.level[(size_t)k - 10])) - 1.0f) / len);   // (a voxel of rounding)
        }
        L.lines.push_back(std::move(ln));
    }
    (void)maxGrade;
}

// All of it: the ground read, the landmarks, the roads, the painting.
// center: world x/z the village is round (its square near there)
inline Layout layout(const Sampler& s, glm::ivec2 center, const Options& o) {
    Layout L;
    L.S = std::clamp(o.size, 4, 16);
    // on the chunk grid
    int c0x = (int)std::floor((float)center.x / CELL) - L.S / 2, c0z = (int)std::floor((float)center.y / CELL) - L.S / 2;
    L.origin = glm::ivec2(c0x * CELL, c0z * CELL);
    readGround(L, s);
    placeLandmarks(L, o);
    if (L.square < 0) return L;
    roads(L, o);
    paint(L, o);
    return L;
}

} // namespace roadvillage
