#pragma once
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
constexpr float TRAIL_HALF = 9.0f;              // voxels: a trail 18 wide
constexpr uint32_t DEFAULT_SEED = 7;

// The preview's sliders (their defaults)
struct Params {
    int seed = (int)DEFAULT_SEED;
    double irr = 65, round = 2.5, cliffs = 67, erode = 75;
    int cell = 4, big = 7;
    double spawn = 28, rise = 220, mtn = 80, rough = 16, blend = 45, ring = 64, rugged = 50;
    int parkW = 640, parkD = 448;               // the ATV park's lot (voxels; 0: none), as the first slice
};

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
    std::pair<double, int> pop() {
        const auto top = h[0]; const auto last = h.back(); h.pop_back();
        if (!h.empty()) {
            h[0] = last; size_t i = 0;
            for (;;) { const size_t l = 2 * i + 1, r = l + 1; size_t m = i;
                if (l < h.size() && h[l].first < h[m].first) m = l;
                if (r < h.size() && h[r].first < h[m].first) m = r;
                if (m == i) break; std::swap(h[m], h[i]); i = m; }
        }
        return top;
    }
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
inline uint8_t kindOf(int b) {
    switch (b) {
    case B_PLAINS: case B_GRASSLAND: case B_GLIMMER: return slice::PLAINS;
    case B_AUTUMN: case B_FOREST: return slice::WOODS;
    case B_MAPLE: return slice::MAPLE;
    case B_HOLLOW: return slice::HOLLOW;
    case B_OCEAN: case B_BEACH: return slice::NONE;
    default: return slice::MOUNTAIN;
    }
}

struct Build {          // what build() makes besides the chart (for the test and the menu)
    int trails = 0;
    double ms = 0;
};

inline slice::Chart build(const Params& opt, Build* info = nullptr) {
    using namespace js;
    constexpr int VOX = 128, SAMPLE = slice::SAMPLE;
    const double N = 128.0 * VOX;
    const int G = (int)jround(N / SAMPLE), GG = G * G;
    const double seed = (double)toInt32((double)opt.seed);
    Rng R(seed * 7919 + 13);
    slice::Chart C;
    C.version = 2;
    C.P.seed = (uint32_t)opt.seed; C.P.cell = opt.cell; C.P.bigLake = opt.big; C.P.ring = (float)opt.ring;
    C.P.parkW = opt.parkW; C.P.parkD = opt.parkD;
    // ── sections: a jittered grid of points, the edges warped ──
    const double S = (double)opt.cell * VOX;
    const int n = (int)std::ceil(N / S);
    std::vector<double> sx, sy;
    for (int b = 0; b < n; b++) for (int a = 0; a < n; a++) { const double x = (a + .15 + .7 * R()) * S; const double y = (b + .15 + .7 * R()) * S; sx.push_back(x); sy.push_back(y); }
    const int NS = (int)sx.size();
    std::vector<int> cellOf((size_t)GG), second((size_t)GG);
    std::vector<float> gap((size_t)GG);
    for (int j = 0; j < G; j++) for (int i = 0; i < G; i++) {
        double x = (i + .5) * SAMPLE, y = (j + .5) * SAMPLE;
        x += (fbm(x / 700, y / 700, seed + 5) - .5) * S * .5; y += (fbm(x / 700, y / 700, seed + 6) - .5) * S * .5;
        const int ca = (int)std::floor(x / S), cb = (int)std::floor(y / S);
        double d1 = 1e18, d2 = 1e18; int c1 = 0, c2 = 0;
        for (int b = cb - 2; b <= cb + 2; b++) for (int a = ca - 2; a <= ca + 2; a++) {
            if (a < 0 || b < 0 || a >= n || b >= n) continue;
            const int si = b * n + a; const double d = (sx[(size_t)si] - x) * (sx[(size_t)si] - x) + (sy[(size_t)si] - y) * (sy[(size_t)si] - y);
            if (d < d1) { d2 = d1; c2 = c1; d1 = d; c1 = si; } else if (d < d2) { d2 = d; c2 = si; }
        }
        const int k = j * G + i; cellOf[(size_t)k] = c1; second[(size_t)k] = c2; gap[(size_t)k] = f32((std::sqrt(d2) - std::sqrt(d1)) * .5 / SAMPLE);
    }
    std::vector<std::vector<int>> nb((size_t)NS);                     // (a Set each: insertion order)
    auto addNb = [&](int a, int b) { auto& v = nb[(size_t)a]; if (std::find(v.begin(), v.end(), b) == v.end()) v.push_back(b); };
    for (int j = 0; j < G - 1; j++) for (int i = 0; i < G - 1; i++) {
        const int k = j * G + i;
        for (int m : { k + 1, k + G }) if (cellOf[(size_t)k] != cellOf[(size_t)m]) { addNb(cellOf[(size_t)k], cellOf[(size_t)m]); addNb(cellOf[(size_t)m], cellOf[(size_t)k]); }
    }
    // ── the island's outline ──
    std::vector<uint8_t> role((size_t)NS, R_NONE);
    const double cx0 = N / 2, cy0 = N / 2, pw = opt.round, irr = opt.irr / 100;
    auto coastR = [&](double th) { const double cx = std::cos(th), cy = std::sin(th);
        const double lobes = (fbm(cx * 1.3 + 3, cy * 1.3 + 3, seed + 21) - .5) * 2, bumps = (fbm(cx * 3.6 + 7, cy * 3.6 + 7, seed + 23) - .5) * 2;
        return N * .47 * (0.9 - irr * .08 + (0.1 + irr * .22) * lobes + irr * .1 * bumps); };
    auto shapeR = [&](double x, double y) { const double dx = (x - cx0) / (N / 2), dy = (y - cy0) / (N / 2);
        return std::pow(std::pow(std::fabs(dx), pw) + std::pow(std::fabs(dy), pw), 1 / pw) * (N / 2); };
    auto inside = [&](double x, double y) {
        const double wx = x + irr * N * .09 * (fbm(x / 3200 + 11, y / 3200, seed + 25) - .5) * 2;
        const double wy = y + irr * N * .09 * (fbm(x / 3200, y / 3200 + 11, seed + 27) - .5) * 2;
        return shapeR(wx, wy) < coastR(std::atan2(wy - cy0, wx - cx0)); };
    for (int c = 0; c < NS; c++) if (!inside(sx[(size_t)c], sy[(size_t)c])) role[(size_t)c] = R_OCEAN;
    for (int t = 0; t < G; t++) for (int k : { t, (G - 1) * G + t, t * G, t * G + G - 1 }) role[(size_t)cellOf[(size_t)k]] = R_OCEAN;
    std::vector<int> oceanD((size_t)NS, -1);
    { std::vector<int> q; for (int c = 0; c < NS; c++) if (role[(size_t)c] == R_OCEAN) { oceanD[(size_t)c] = 0; q.push_back(c); }
      for (size_t i = 0; i < q.size(); i++) { const int c = q[i]; for (int o : nb[(size_t)c]) if (oceanD[(size_t)o] < 0) { oceanD[(size_t)o] = oceanD[(size_t)c] + 1; q.push_back(o); } } }
    for (int c = 0; c < NS; c++) if (!role[(size_t)c] && oceanD[(size_t)c] >= 1 && oceanD[(size_t)c] <= 2) role[(size_t)c] = R_BEACH;
    // the corners
    auto coastAt = [&](double dx, double dy) { double r = 0; while (r < N && inside(cx0 + dx * r, cy0 + dy * r)) r += 16; return glm::dvec2(cx0 + dx * r, cy0 + dy * r); };
    const double SQ2 = 1.4142135623730951;
    const glm::dvec2 diag[4] = { { -1 / SQ2, -1 / SQ2 }, { 1 / SQ2, 1 / SQ2 }, { 1 / SQ2, -1 / SQ2 }, { -1 / SQ2, 1 / SQ2 } };
    const bool p01 = R() < .5; const int pairI[2] = { p01 ? 0 : 2, p01 ? 1 : 3 };
    const bool flip = R() < .5;
    const int sI = flip ? pairI[1] : pairI[0], bI = flip ? pairI[0] : pairI[1];
    const int restA = pairI[0] == 0 ? 2 : 0, mI = R() < .5 ? restA : restA + 1;
    const glm::dvec2 spawnC = coastAt(diag[sI].x, diag[sI].y), bigC = coastAt(diag[bI].x, diag[bI].y), mystC = coastAt(diag[mI].x, diag[mI].y);
    auto toward = [&](glm::dvec2 c, double f) { return glm::dvec2(c.x + (cx0 - c.x) * f, c.y + (cy0 - c.y) * f); };
    const double spawnR = opt.spawn * VOX;
    std::vector<uint8_t> spawnBeach((size_t)NS, 0);
    for (int c = 0; c < NS; c++) { if (role[(size_t)c] == R_OCEAN) continue;
        const double dx = sx[(size_t)c] - spawnC.x, dy = sy[(size_t)c] - spawnC.y, wob = 0.75 + 0.5 * fbm(std::atan2(dy, dx) * 2 + 9, 3, seed + 33);
        if (std::hypot(dx, dy) < spawnR * wob) { role[(size_t)c] = R_BEACH; spawnBeach[(size_t)c] = 1; } }
    const double ax = bigC.x - spawnC.x, ay = bigC.y - spawnC.y, aL = ax * ax + ay * ay;
    auto along = [&](double x, double y) { return std::max(0.0, std::min(1.0, ((x - spawnC.x) * ax + (y - spawnC.y) * ay) / aL)); };
    auto heightAt = [&](double t) { return BEACH + 14 + opt.rise * (0.12 + 0.88 * t); };
    // ── lakes ──
    struct L2 { std::string name; std::vector<int> cells; bool cliff = false; double cx = 0, cy = 0; int area = 0; double level = 0; double roadDist = 0; };
    std::vector<L2> lakes;
    std::vector<int> lakeOf((size_t)NS, -1);
    std::vector<uint8_t> mystic((size_t)NS, 0);
    const int LAKE_OFF = 3;
    std::vector<int> coastD((size_t)NS, -1);
    { std::vector<int> q; for (int c = 0; c < NS; c++) if (role[(size_t)c] == R_BEACH || role[(size_t)c] == R_OCEAN) { coastD[(size_t)c] = 0; q.push_back(c); }
      for (size_t i = 0; i < q.size(); i++) { const int c = q[i]; for (int o : nb[(size_t)c]) if (coastD[(size_t)o] < 0) { coastD[(size_t)o] = coastD[(size_t)c] + 1; q.push_back(o); } } }
    auto offLimits = [&](int c) { return role[(size_t)c] == R_OCEAN || role[(size_t)c] == R_BEACH || coastD[(size_t)c] < LAKE_OFF || mystic[(size_t)c]; };
    auto nearest = [&](double x, double y) { int best = -1; double bd = 1e18;
        for (int i = 0; i < NS; i++) { const double d = (sx[(size_t)i] - x) * (sx[(size_t)i] - x) + (sy[(size_t)i] - y) * (sy[(size_t)i] - y);
            if (d < bd && !offLimits(i) && lakeOf[(size_t)i] < 0) { bd = d; best = i; } }
        return best; };
    auto grow = [&](int start, int count, int id) {
        std::vector<int> cells; if (start < 0) return cells;
        cells.push_back(start); lakeOf[(size_t)start] = id; std::vector<int> front{ start };
        while ((int)cells.size() < count && !front.empty()) {
            const int f = front[(size_t)std::floor(R() * (double)front.size())];
            std::vector<int> op;
            for (int o : nb[(size_t)f]) {
                if (lakeOf[(size_t)o] >= 0 || offLimits(o)) continue;
                bool other = false; for (int q : nb[(size_t)o]) other = other || (lakeOf[(size_t)q] >= 0 && lakeOf[(size_t)q] != id);
                if (!other) op.push_back(o);
            }
            if (op.empty()) { front.erase(std::find(front.begin(), front.end(), f)); continue; }
            const int o = op[(size_t)std::floor(R() * (double)op.size())]; lakeOf[(size_t)o] = id; cells.push_back(o); front.push_back(o);
        }
        return cells; };
    const int BIG = 0, MYST = 1;
    { const glm::dvec2 bp = toward(bigC, .14 * 1.25), mp = toward(mystC, .14 * 1.25);
      L2 b; b.name = "Big lake"; b.cliff = true; b.cells = grow(nearest(bp.x, bp.y), opt.big, BIG); lakes.push_back(b);
      L2 m; m.name = "Mystery lake"; m.cliff = true; m.cells = grow(nearest(mp.x, mp.y), 3, MYST); lakes.push_back(m); }
    {
        std::vector<int> mDist((size_t)NS, -1), mq(lakes[MYST].cells); for (int c : mq) mDist[(size_t)c] = 0;
        for (size_t q = 0; q < mq.size(); q++) { const int c = mq[q]; for (int o : nb[(size_t)c]) if (mDist[(size_t)o] < 0) { mDist[(size_t)o] = mDist[(size_t)c] + 1; mq.push_back(o); } }
        for (int c = 0; c < NS; c++) if (mDist[(size_t)c] >= 1 && mDist[(size_t)c] <= 2 && role[(size_t)c] != R_OCEAN && role[(size_t)c] != R_BEACH && lakeOf[(size_t)c] < 0) mystic[(size_t)c] = 1;
        auto near = [&](int c) { for (int o : nb[(size_t)c]) if (lakeOf[(size_t)o] >= 0) return true; return false; };
        for (int t = 0, made = 0; made < 3 && t < 2000; t++) {
            const int c = (int)std::floor(R() * NS);
            if (lakeOf[(size_t)c] >= 0 || offLimits(c) || near(c)) continue;
            const double spread = N * .24 * (1 - .7 * std::min(1.0, t / 1500.0));
            bool far = true;
            for (const L2& L : lakes) if (!L.cells.empty() && !(std::hypot(sx[(size_t)L.cells[0]] - sx[(size_t)c], sy[(size_t)L.cells[0]] - sy[(size_t)c]) > spread)) { far = false; break; }
            far = far && std::hypot(sx[(size_t)c] - spawnC.x, sy[(size_t)c] - spawnC.y) > spawnR + S;
            if (!far) continue;
            if (mDist[(size_t)c] >= 0 && mDist[(size_t)c] < (t < 1200 ? 5 : 3)) continue;
            L2 L; L.name = "Lake " + std::to_string(made + 1);
            const int cnt = 1 + (int)std::floor(R() * 3);
            L.cells = grow(c, cnt, (int)lakes.size());
            lakes.push_back(L); made++;
        }
    }
    const int NL = (int)lakes.size();
    // ── water ──
    std::vector<uint8_t> water((size_t)GG, 0), shore((size_t)GG, 0), sea((size_t)GG, 0);
    std::vector<int16_t> lakeAt((size_t)GG, -1);
    for (int k = 0; k < GG; k++) {
        const int c = cellOf[(size_t)k];
        if (role[(size_t)c] == R_OCEAN) {
            const bool o2 = role[(size_t)second[(size_t)k]] == R_OCEAN;
            if (o2 || gap[(size_t)k] > 1.5 + fbm((k % G) / 7.0, (k / G) / 7.0, seed + 44) * 3) { sea[(size_t)k] = 1; water[(size_t)k] = 1; }
            continue;
        }
        const int L = lakeOf[(size_t)c]; if (L < 0) continue;
        const bool other = lakeOf[(size_t)second[(size_t)k]] == L;
        const double ins = other ? -1 : 1.2 + fbm((k % G) / 9.0, (k / G) / 9.0, seed + 40) * (S / SAMPLE) * .22;
        if (gap[(size_t)k] > ins) { water[(size_t)k] = 1; lakeAt[(size_t)k] = (int16_t)L; } else if (gap[(size_t)k] > ins - 1.4) shore[(size_t)k] = 1;
    }
    for (int pass = 0; pass < 3; pass++) for (int k = G; k < GG - G; k++)
        if (shore[(size_t)k] && water[(size_t)k - 1] + water[(size_t)k + 1] + water[(size_t)(k - G)] + water[(size_t)(k + G)] >= 3) { shore[(size_t)k] = 0; water[(size_t)k] = 1; lakeAt[(size_t)k] = (int16_t)lakeOf[(size_t)cellOf[(size_t)k]]; }
    for (int li = 0; li < NL; li++) { double ssx = 0, ssy = 0; int c = 0;
        for (int k = 0; k < GG; k++) if (lakeAt[(size_t)k] == li) { ssx += k % G; ssy += k / G; c++; }
        L2& L = lakes[(size_t)li]; L.cx = ssx / std::max(1, c); L.cy = ssy / std::max(1, c); L.area = c;
        L.level = jround(heightAt(along((L.cx + .5) * SAMPLE, (L.cy + .5) * SAMPLE))); }
    // ── ring roads ──
    const double ring = opt.ring / SAMPLE;
    std::vector<std::vector<std::vector<glm::dvec2>>> rings((size_t)NL);
    for (int li = 0; li < NL; li++) {
        const L2& L = lakes[(size_t)li];
        if (!ring || !L.area) continue;
        const int A = 240; std::vector<float> need((size_t)A);
        for (int a = 0; a < A; a++) { const double th = (double)a / A * PI_D * 2, dx = std::cos(th), dy = std::sin(th); double last = 0;
            for (double r = 0; r < G; r += .5) { const int X = (int)jround(L.cx + dx * r), Y = (int)jround(L.cy + dy * r); if (X < 0 || Y < 0 || X >= G || Y >= G) break; const int k = Y * G + X;
                if ((lakeAt[(size_t)k] == li || shore[(size_t)k]) && lakeOf[(size_t)cellOf[(size_t)k]] == li) last = r; }
            need[(size_t)a] = f32(last + ring); }
        std::vector<float> rad(need);
        for (int it = 0; it < 6; it++) { std::vector<float> nr((size_t)A);
            for (int a = 0; a < A; a++) { double s = 0; for (int w = -8; w <= 8; w++) s += rad[(size_t)((a + w + A) % A)]; nr[(size_t)a] = f32(std::max((double)need[(size_t)a], s / 17)); }
            rad.swap(nr); }
        std::vector<std::vector<glm::dvec2>> segs(1);
        for (int a = 0; a <= A; a++) { const double th = (double)(a % A) / A * PI_D * 2, x = L.cx + std::cos(th) * rad[(size_t)(a % A)], y = L.cy + std::sin(th) * rad[(size_t)(a % A)];
            const int X = (int)jround(x), Y = (int)jround(y);
            const bool bad = X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1 || water[(size_t)(Y * G + X)] || role[(size_t)cellOf[(size_t)(Y * G + X)]] == R_OCEAN || role[(size_t)cellOf[(size_t)(Y * G + X)]] == R_BEACH;
            if (bad) { if (!segs.back().empty()) segs.emplace_back(); } else segs.back().push_back(glm::dvec2(x, y)); }
        for (auto& s : segs) if (s.size() > 1) rings[(size_t)li].push_back(s);
    }
    std::vector<int> ringOf((size_t)NS, -1);
    for (int li = 0; li < NL; li++) for (const auto& seg : rings[(size_t)li]) for (const glm::dvec2& p : seg) {
        const int c = cellOf[(size_t)((int)jround(p.y) * G + (int)jround(p.x))];
        if (lakeOf[(size_t)c] < 0 && role[(size_t)c] != R_BEACH && role[(size_t)c] != R_OCEAN && ringOf[(size_t)c] < 0) ringOf[(size_t)c] = li; }
    // ── each section's height ──
    std::vector<float> cellH((size_t)NS, 0.0f);
    std::vector<uint8_t> fixedS((size_t)NS, 0);
    std::vector<int> plateau((size_t)NS, -1);
    for (int c = 0; c < NS; c++) {
        if (role[(size_t)c] == R_OCEAN) { cellH[(size_t)c] = (float)(SEA - 14); fixedS[(size_t)c] = 1; }
        else if (role[(size_t)c] == R_BEACH) { cellH[(size_t)c] = (float)BEACH; fixedS[(size_t)c] = 1; }
        else if (lakeOf[(size_t)c] >= 0) { role[(size_t)c] = R_LAKE; cellH[(size_t)c] = f32(lakes[(size_t)lakeOf[(size_t)c]].level); fixedS[(size_t)c] = 1; }
        else if (ringOf[(size_t)c] >= 0) { role[(size_t)c] = R_RING; cellH[(size_t)c] = f32(std::max(lakes[(size_t)ringOf[(size_t)c]].level + 3, heightAt(along(sx[(size_t)c], sy[(size_t)c])))); fixedS[(size_t)c] = 1; }
        else role[(size_t)c] = R_MOUNTAIN;
        const int li = lakeOf[(size_t)c] >= 0 ? lakeOf[(size_t)c] : ringOf[(size_t)c];
        if (li >= 0 && lakes[(size_t)li].cliff) plateau[(size_t)c] = li;
    }
    for (int c = 0; c < NS; c++) if (!fixedS[(size_t)c]) cellH[(size_t)c] = f32(heightAt(along(sx[(size_t)c], sy[(size_t)c])));
    auto isCoast = [&](int c) { return role[(size_t)c] == R_BEACH || role[(size_t)c] == R_OCEAN; };
    const double spawnAng = std::atan2(spawnC.y - cy0, spawnC.x - cx0), gentle = PI_D * (1 - opt.cliffs / 100);
    std::vector<uint8_t> topOf((size_t)NS, 0);
    for (int c = 0; c < NS; c++) {
        bool t;
        if (isCoast(c)) t = false; else if (plateau[(size_t)c] >= 0) t = true;
        else { double d = std::fabs(std::atan2(sy[(size_t)c] - cy0, sx[(size_t)c] - cx0) - spawnAng); if (d > PI_D) d = 2 * PI_D - d; t = d > gentle; }
        topOf[(size_t)c] = t ? 1 : 0;
    }
    auto cliffBetween = [&](int a, int b) { return (topOf[(size_t)a] && isCoast(b)) || (topOf[(size_t)b] && isCoast(a)); };
    std::vector<float> H((size_t)GG), base((size_t)GG), raw((size_t)GG);
    std::vector<uint8_t> cliff((size_t)GG, 0), side((size_t)GG, 0);
    for (int k = 0; k < GG; k++) { const int c = cellOf[(size_t)k]; raw[(size_t)k] = cellH[(size_t)c]; side[(size_t)k] = isCoast(c) ? 1 : topOf[(size_t)c] ? 2 : 0;
        if (cliffBetween(c, second[(size_t)k]) && gap[(size_t)k] < 1.2) cliff[(size_t)k] = 1; }
    const int rad = std::max(1, (int)jround(opt.blend / 100 * (S / SAMPLE)));
    auto blur = [&](const std::vector<float>& val, const std::vector<float>& wt, std::vector<float>& v, std::vector<float>& w) {
        v.resize((size_t)GG); w = wt;
        for (int k = 0; k < GG; k++) v[(size_t)k] = f32((double)val[(size_t)k] * wt[(size_t)k]);
        std::vector<float> tmpV((size_t)GG), tmpW((size_t)GG);
        for (int pass = 0; pass < 2; pass++) for (int hz = 0; hz < 2; hz++) {
            const bool horiz = hz == 0;
            for (int line = 0; line < G; line++) {
                double sv = 0, sw = 0;
                auto at = [&](int t) { return horiz ? line * G + t : t * G + line; };
                for (int t = -rad; t <= rad; t++) { const int q = std::max(0, std::min(G - 1, t)); sv += v[(size_t)at(q)]; sw += w[(size_t)at(q)]; }
                for (int t = 0; t < G; t++) { tmpV[(size_t)at(t)] = f32(sv); tmpW[(size_t)at(t)] = f32(sw);
                    const int add = std::min(G - 1, t + rad + 1), sub = std::max(0, t - rad);
                    sv += (double)v[(size_t)at(add)] - (double)v[(size_t)at(sub)]; sw += (double)w[(size_t)at(add)] - (double)w[(size_t)at(sub)]; }
            }
            v = tmpV; w = tmpW;
        }
    };
    std::vector<float> one((size_t)GG, 1.0f), notPlat((size_t)GG), notCoast((size_t)GG);
    for (int k = 0; k < GG; k++) { notPlat[(size_t)k] = side[(size_t)k] == 2 ? 0.0f : 1.0f; notCoast[(size_t)k] = side[(size_t)k] == 1 ? 0.0f : 1.0f; }
    std::vector<float> vA, wA, vP, wP, vC, wC;
    blur(raw, one, vA, wA); blur(raw, notPlat, vP, wP); blur(raw, notCoast, vC, wC);
    std::vector<float> farD((size_t)GG, 1e9f);
    { std::vector<int> q; for (int k = 0; k < GG; k++) if (fixedS[(size_t)cellOf[(size_t)k]]) { farD[(size_t)k] = 0; q.push_back(k); }
      static const double N8[8][3] = { {1,0,1},{-1,0,1},{0,1,1},{0,-1,1},{1,1,1.41},{-1,1,1.41},{1,-1,1.41},{-1,-1,1.41} };
      for (size_t i = 0; i < q.size(); i++) { const int k = q[i], x = k % G, y = k / G;
          for (const auto& d : N8) { const int X = x + (int)d[0], Y = y + (int)d[1]; if (X < 0 || Y < 0 || X >= G || Y >= G) continue; const int m = Y * G + X;
              if ((double)farD[(size_t)m] > (double)farD[(size_t)k] + d[2]) { farD[(size_t)m] = f32((double)farD[(size_t)k] + d[2]); q.push_back(m); } } } }
    const double span = 1.6 * (S / SAMPLE);
    for (int k = 0; k < GG; k++) {
        base[(size_t)k] = f32(side[(size_t)k] == 1 ? (double)vP[(size_t)k] / std::max(1e-6, (double)wP[(size_t)k]) : side[(size_t)k] == 2 ? (double)vC[(size_t)k] / std::max(1e-6, (double)wC[(size_t)k]) : (double)vA[(size_t)k] / std::max(1e-6, (double)wA[(size_t)k]));
        if (!fixedS[(size_t)cellOf[(size_t)k]]) { const double t = std::min(1.0, farD[(size_t)k] / span), x = (k % G) * SAMPLE, y = (k / G) * SAMPLE;
            base[(size_t)k] = f32((double)base[(size_t)k] + opt.mtn * t * t * (3 - 2 * t) * (.55 + .7 * fbm(x / 2600, y / 2600, seed + 61))); }
    }
    for (int k = 0; k < GG; k++) {
        const int i = k % G, j = k / G, c = cellOf[(size_t)k]; const double x = i * SAMPLE, y = j * SAMPLE;
        double h = base[(size_t)k];
        const double rough = role[(size_t)c] == R_OCEAN ? .3 : role[(size_t)c] == R_BEACH ? .25 : 1;
        h += opt.rough * rough * ((fbm(x / 1400, y / 1400, seed) - .5) * 2 + .35 * (fbm(x / 380, y / 380, seed + 99) - .5) * 2);
        if (role[(size_t)c] == R_MOUNTAIN) { const double lift = std::max(0.0, (double)base[(size_t)k] - BEACH - 40); h += (ridged(x / 900, y / 900, seed + 77) - .45) * std::min(140.0, lift * .6); }
        if (lakeAt[(size_t)k] >= 0) h = lakes[(size_t)lakeAt[(size_t)k]].level - 2 - std::min(18.0, (double)gap[(size_t)k] * 3);
        if (sea[(size_t)k]) h = std::min(h, SEA - 4 - std::min(30.0, (double)gap[(size_t)k] * 4));
        if (lakeOf[(size_t)c] >= 0 && !water[(size_t)k]) h = std::max(h, lakes[(size_t)lakeOf[(size_t)c]].level + 1);
        H[(size_t)k] = f32(h);
    }
    // ── erosion ──
    std::vector<uint8_t> pinned((size_t)GG, 0);
    for (int k = 0; k < GG; k++) { const int c = cellOf[(size_t)k]; pinned[(size_t)k] = (role[(size_t)c] != R_MOUNTAIN || water[(size_t)k] || cliff[(size_t)k]) ? 1 : 0; }
    static const double N8[8][3] = { {1,0,1},{-1,0,1},{0,1,1},{0,-1,1},{1,1,1.414},{-1,1,1.414},{1,-1,1.414},{-1,-1,1.414} };
    if (opt.erode > 0) {
        { std::vector<uint8_t> done((size_t)GG, 0); Heap heap;
          for (int k = 0; k < GG; k++) { const int x = k % G, y = k / G; if (pinned[(size_t)k] || x == 0 || y == 0 || x == G - 1 || y == G - 1) { done[(size_t)k] = 1; heap.push(H[(size_t)k], k); } }
          static const int D8[8][2] = { {1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1} };
          while (!heap.empty()) { const auto [h, k] = heap.pop(); const int x = k % G, y = k / G;
              for (const auto& d : D8) { const int X = x + d[0], Y = y + d[1]; if (X < 0 || Y < 0 || X >= G || Y >= G) continue; const int m = Y * G + X; if (done[(size_t)m]) continue;
                  done[(size_t)m] = 1; if ((double)H[(size_t)m] < h + .05) H[(size_t)m] = f32(h + .05); heap.push(H[(size_t)m], m); } } }
        std::vector<int> recv((size_t)GG), indeg((size_t)GG), order((size_t)GG);
        std::vector<float> rdist((size_t)GG, 0.0f), area((size_t)GG);
        const double K = opt.erode / 100 * 0.12; const int ITER = 14;
        for (int it = 0; it < ITER; it++) {
            for (int k = 0; k < GG; k++) { recv[(size_t)k] = -1; if (pinned[(size_t)k]) continue; const int x = k % G, y = k / G; double best = 0;
                for (const auto& d : N8) { const int X = x + (int)d[0], Y = y + (int)d[1]; if (X < 0 || Y < 0 || X >= G || Y >= G) continue; const int m = Y * G + X;
                    const double sl = ((double)H[(size_t)k] - H[(size_t)m]) / d[2]; if (sl > best) { best = sl; recv[(size_t)k] = m; rdist[(size_t)k] = f32(d[2]); } } }
            std::fill(indeg.begin(), indeg.end(), 0); for (int k = 0; k < GG; k++) if (recv[(size_t)k] >= 0) indeg[(size_t)recv[(size_t)k]]++;
            int cnt = 0; for (int k = 0; k < GG; k++) if (!indeg[(size_t)k]) order[(size_t)cnt++] = k;
            std::fill(area.begin(), area.end(), 1.0f);
            for (int i = 0; i < cnt; i++) { const int k = order[(size_t)i], r = recv[(size_t)k]; if (r < 0) continue; area[(size_t)r] = f32((double)area[(size_t)r] + area[(size_t)k]); if (--indeg[(size_t)r] == 0) order[(size_t)cnt++] = r; }
            for (int i = cnt - 1; i >= 0; i--) { const int k = order[(size_t)i], r = recv[(size_t)k]; if (r < 0) continue;
                const double F = K * std::sqrt((double)area[(size_t)k]) / rdist[(size_t)k]; H[(size_t)k] = f32(((double)H[(size_t)k] + F * H[(size_t)r]) / (1 + F)); }
            const double talus = SAMPLE * 1.1;
            for (int k = 0; k < GG; k++) { if (pinned[(size_t)k]) continue; const int r = recv[(size_t)k]; if (r < 0) continue;
                const double over = (double)H[(size_t)k] - H[(size_t)r] - talus * rdist[(size_t)k];
                if (over > 0) { H[(size_t)k] = f32((double)H[(size_t)k] - over * .3); if (!pinned[(size_t)r]) H[(size_t)r] = f32((double)H[(size_t)r] + over * .3); } }
        }
    }
    // ── A* (the preview's: 16 directions, several starts, its heap) ──
    static const int DIR[16][2] = { {1,0},{0,1},{-1,0},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1},{2,1},{1,2},{-1,2},{-2,1},{-2,-1},{-1,-2},{1,-2},{2,-1} };
    const double CLIFF_STEP = 0.9;
    auto astar = [&](const std::vector<int>& starts, const std::vector<int>& goals, const std::function<double(int, int, int, int)>& stepCost) {
        std::vector<float> cost((size_t)GG, 1e30f); std::vector<int> from((size_t)GG, -1); std::vector<uint8_t> done((size_t)GG, 0), gset((size_t)GG, 0);
        Heap heap;
        for (int g : goals) gset[(size_t)g] = 1;
        const int g0 = goals.empty() ? 0 : goals[0], gx = g0 % G, gy = g0 / G;
        const bool many = goals.size() > 1;
        auto h = [&](int k) { return many ? 0.0 : std::hypot((double)(k % G - gx), (double)(k / G - gy)); };
        for (int s0 : starts) { cost[(size_t)s0] = 0; heap.push(h(s0), s0); }
        int end = -1;
        while (!heap.empty()) { const int k = heap.pop().second; if (done[(size_t)k]) continue; done[(size_t)k] = 1;
            if (gset[(size_t)k]) { end = k; break; }
            const int x = k % G, y = k / G;
            for (const auto& d : DIR) { const int X = x + d[0], Y = y + d[1]; if (X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1) continue; const int m = Y * G + X; if (done[(size_t)m]) continue;
                const double c = stepCost(k, m, d[0], d[1]); if (!(c < 1e20)) continue;
                if ((double)cost[(size_t)k] + c < (double)cost[(size_t)m]) { cost[(size_t)m] = f32((double)cost[(size_t)k] + c); from[(size_t)m] = k; heap.push((double)cost[(size_t)m] + h(m), m); } } }
        std::vector<int> out; if (end < 0) return out;
        for (int k = end; k >= 0; k = from[(size_t)k]) out.push_back(k);
        std::reverse(out.begin(), out.end()); return out; };
    auto roadStep = [&](int k, int m, int dx, int dy) -> double {
        if (water[(size_t)m]) return 1e30;
        if (std::abs(dx) + std::abs(dy) == 3 && water[(size_t)((k / G + dy / 2) * G + k % G + dx / 2)]) return 1e30;
        const double len = std::hypot((double)dx, (double)dy), steep = std::fabs((double)H[(size_t)m] - H[(size_t)k]) / (len * SAMPLE);
        if (steep > CLIFF_STEP) return 1e30;
        return len * (1 + (steep * 6) * (steep * 6)) + (shore[(size_t)m] ? .6 : 0); };
    // ── the start, the nodes, the links ──
    int spawnK = -1;
    { const double dC = std::hypot(cx0 - spawnC.x, cy0 - spawnC.y); const glm::dvec2 sp = toward(spawnC, std::min(.9, spawnR * .5 / dC));
      double bd = 1e18; const double tx = sp.x / SAMPLE, ty = sp.y / SAMPLE;
      for (int k = 0; k < GG; k++) { if (water[(size_t)k] || !spawnBeach[(size_t)cellOf[(size_t)k]]) continue;
          const double d = (k % G - tx) * (k % G - tx) + (k / G - ty) * (k / G - ty); if (d < bd) { bd = d; spawnK = k; } } }
    struct Node { std::string name; bool spawn = false; int lake = -1; double cx, cy; };
    std::vector<Node> nodes;
    nodes.push_back({ "Spawn", true, -1, (double)(spawnK % G), (double)(spawnK / G) });
    for (int li = 0; li < NL; li++) nodes.push_back({ lakes[(size_t)li].name, false, li, lakes[(size_t)li].cx, lakes[(size_t)li].cy });
    const int MN = MYST + 1, NN = (int)nodes.size();
    struct Edge { double d; int a, b; int id; };
    std::vector<Edge> edges, links;
    for (int a = 0; a < NN; a++) for (int b = a + 1; b < NN; b++) if (a != MN && b != MN)
        edges.push_back({ std::hypot(nodes[(size_t)a].cx - nodes[(size_t)b].cx, nodes[(size_t)a].cy - nodes[(size_t)b].cy), a, b, (int)edges.size() });
    std::stable_sort(edges.begin(), edges.end(), [](const Edge& p, const Edge& q) { return p.d < q.d; });
    {
        std::vector<int> inTree{ 0 };
        auto has = [&](int x) { return std::find(inTree.begin(), inTree.end(), x) != inTree.end(); };
        while ((int)inTree.size() < NN - 1) {
            const Edge* e = nullptr; for (const Edge& q : edges) if (has(q.a) != has(q.b)) { e = &q; break; }
            if (!e) break; links.push_back(*e); inTree.push_back(has(e->a) ? e->b : e->a);
        }
        for (const Edge& q : edges) { bool in = false; for (const Edge& l : links) in = in || l.id == q.id; if (!in) { links.push_back(q); break; } }
        bool any = false; Edge best{ 0, MN, -1, -1 };
        for (int i = 0; i < NN; i++) { if (i == MN) continue; const double d = std::hypot(nodes[(size_t)i].cx - nodes[(size_t)MN].cx, nodes[(size_t)i].cy - nodes[(size_t)MN].cy);
            if (!any || d < best.d) { best = { d, MN, i, -2 }; any = true; } }
        if (any) links.push_back(best);
    }
    auto ringNear = [&](int li, double tx, double ty) { int best = -1; double bd = 1e18;
        for (const auto& s : rings[(size_t)li]) for (const glm::dvec2& p : s) { const double d = (p.x - tx) * (p.x - tx) + (p.y - ty) * (p.y - ty);
            if (d < bd) { bd = d; best = (int)jround(p.y) * G + (int)jround(p.x); } }
        return best; };
    auto shoreStart = [&](int li, double tx, double ty) { int best = -1; double bd = 1e18;
        for (int k = 0; k < GG; k++) { if (water[(size_t)k] || lakeOf[(size_t)cellOf[(size_t)k]] != li) continue;
            bool by = false; for (int m : { k - 1, k + 1, k - G, k + G }) by = by || (m >= 0 && m < GG && lakeAt[(size_t)m] == li);
            if (!by) continue; const double d = (k % G - tx) * (k % G - tx) + (k / G - ty) * (k / G - ty); if (d < bd) { bd = d; best = k; } }
        return best; };
    auto endAt = [&](int ni, double tx, double ty) { if (nodes[(size_t)ni].spawn) return spawnK; const int li = nodes[(size_t)ni].lake;
        return rings[(size_t)li].empty() ? shoreStart(li, tx, ty) : ringNear(li, tx, ty); };
    struct R2 { int a = 0, b = 0; bool mystery = false, ring = false, spur = false, shack = false, trail = false; std::vector<glm::dvec2> pts; };
    std::vector<R2> roads;
    auto toPts = [&](const std::vector<int>& path) { std::vector<glm::dvec2> o; for (int k : path) o.push_back(glm::dvec2(k % G, k / G)); return o; };
    for (const Edge& e : links) { R2 r; r.a = e.a; r.b = e.b; r.mystery = e.a == MN || e.b == MN;
        const int s = endAt(e.a, nodes[(size_t)e.b].cx, nodes[(size_t)e.b].cy), g = endAt(e.b, nodes[(size_t)e.a].cx, nodes[(size_t)e.a].cy);
        if (s >= 0 && g >= 0) r.pts = toPts(astar({ s }, { g }, roadStep));
        roads.push_back(r); }
    for (int li = 0; li < NL; li++) for (const auto& p : rings[(size_t)li]) { R2 r; r.a = r.b = li + 1; r.ring = true; r.pts = p; roads.push_back(r); }
    std::vector<uint8_t> road((size_t)GG, 0);
    const double half = 18.0 / SAMPLE;
    auto stamp = [&](const R2& r) {
        for (size_t q = 1; q < r.pts.size(); q++) { const glm::dvec2 p0 = r.pts[q - 1], p1 = r.pts[q];
            const int steps = std::max(1, (int)std::ceil(std::hypot(p1.x - p0.x, p1.y - p0.y) * 2));
            for (int t = 0; t <= steps; t++) { const double x = p0.x + (p1.x - p0.x) * t / steps, y = p0.y + (p1.y - p0.y) * t / steps; const int rr = (int)std::ceil(half + .5);
                for (int b = -rr; b <= rr; b++) for (int a = -rr; a <= rr; a++) { const int X = (int)jround(x + a), Y = (int)jround(y + b); if (X < 0 || Y < 0 || X >= G || Y >= G) continue;
                    if (std::hypot(X - x, Y - y) <= half + .5 && !water[(size_t)(Y * G + X)]) road[(size_t)(Y * G + X)] = 1; } } } };
    for (const R2& r : roads) stamp(r);
    // ── the portal ──
    int portal = -1;
    { double bd = 1e18; const int px0 = spawnK % G, py0 = spawnK / G, startCell = spawnK >= 0 ? cellOf[(size_t)spawnK] : -1;
      for (int c = 0; c < NS; c++) { if (!spawnBeach[(size_t)c] || oceanD[(size_t)c] != 2 || c == startCell) continue;
          const int ci = std::max(1, std::min(G - 2, (int)std::floor(sx[(size_t)c] / SAMPLE))), cj = std::max(1, std::min(G - 2, (int)std::floor(sy[(size_t)c] / SAMPLE)));
          int k = cj * G + ci;
          if (water[(size_t)k] || road[(size_t)k] || cellOf[(size_t)k] != c) { int md = 1 << 30; k = -1;
              for (int b = -10; b <= 10; b++) for (int a = -10; a <= 10; a++) { const int X = ci + a, Y = cj + b; if (X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1) continue; const int m = Y * G + X;
                  if (cellOf[(size_t)m] != c || water[(size_t)m] || road[(size_t)m]) continue; const int dd = a * a + b * b; if (dd < md) { md = dd; k = m; } } }
          if (k < 0) continue; const double d = std::hypot((double)(k % G - px0), (double)(k / G - py0)); if (d < bd) { bd = d; portal = k; } }
      if (portal >= 0) { int g = -1; double gd = 1e18; const int px = portal % G, py = portal / G;
          for (int m = 0; m < GG; m++) if (road[(size_t)m]) { const double d = (double)(m % G - px) * (m % G - px) + (double)(m / G - py) * (m / G - py); if (d < gd) { gd = d; g = m; } }
          if (g >= 0 && gd > 4) { R2 r; r.spur = true; r.pts = toPts(astar({ portal }, { g }, roadStep)); roads.push_back(r); stamp(roads.back()); } } }
    auto plen = [&](const R2& r, int upTo) { double l = 0; for (int q = 1; q <= upTo; q++) l += std::hypot(r.pts[(size_t)q].x - r.pts[(size_t)q - 1].x, r.pts[(size_t)q].y - r.pts[(size_t)q - 1].y); return l; };
    auto plenAll = [&](const R2& r) { return plen(r, (int)r.pts.size() - 1); };
    // ── distance from the spawn by road; the plain lakes numbered by it ──
    const double INF = std::numeric_limits<double>::infinity();
    std::vector<double> dRoad((size_t)NN, INF); std::vector<int> viaRoad((size_t)NN, -1);
    { std::vector<uint8_t> doneN((size_t)NN, 0); dRoad[0] = 0;
      for (;;) { int u = -1; for (int i = 0; i < NN; i++) if (!doneN[(size_t)i] && dRoad[(size_t)i] < INF && (u < 0 || dRoad[(size_t)i] < dRoad[(size_t)u])) u = i;
          if (u < 0) break; doneN[(size_t)u] = 1;
          for (size_t ri = 0; ri < roads.size(); ri++) { const R2& r = roads[ri]; if (r.ring || r.spur || r.pts.empty()) continue; const double L = plenAll(r);
              if (r.a == u && dRoad[(size_t)u] + L < dRoad[(size_t)r.b]) { dRoad[(size_t)r.b] = dRoad[(size_t)u] + L; viaRoad[(size_t)r.b] = (int)ri; }
              if (r.b == u && dRoad[(size_t)u] + L < dRoad[(size_t)r.a]) { dRoad[(size_t)r.a] = dRoad[(size_t)u] + L; viaRoad[(size_t)r.a] = (int)ri; } } } }
    for (int li = 0; li < NL; li++) lakes[(size_t)li].roadDist = dRoad[(size_t)li + 1] * SAMPLE;
    { std::vector<int> others; for (int i = MYST + 1; i < NL; i++) others.push_back(i);
      std::stable_sort(others.begin(), others.end(), [&](int a, int b) { return dRoad[(size_t)a + 1] < dRoad[(size_t)b + 1]; });
      for (size_t k = 0; k < others.size(); k++) { lakes[(size_t)others[k]].name = "Lake " + std::to_string(k + 1); nodes[(size_t)others[k] + 1].name = lakes[(size_t)others[k]].name; } }
    // ── landmarks ──
    struct LM { int k = -1; int r = -1; int q = 0; bool ring = false; double roadDist = 0; };
    std::vector<LM> landmarks;
    {
        std::vector<int> order; for (size_t ri = 0; ri < roads.size(); ri++) { const R2& r = roads[ri]; if (!r.ring && !r.spur && !r.mystery && r.pts.size() > 8) order.push_back((int)ri); }
        std::stable_sort(order.begin(), order.end(), [&](int p, int q) { return plenAll(roads[(size_t)q]) < plenAll(roads[(size_t)p]); });
        if (order.size() > 4) order.resize(4);
        std::vector<int> used;
        for (int ri : order) { const R2& r = roads[(size_t)ri]; const int mid = (int)r.pts.size() >> 1; bool placed = false;
            for (int o = 0; o < mid && !placed; o++) for (int q : { mid + o, mid - o }) { if (placed || q < 0 || q >= (int)r.pts.size()) continue;
                const int x = (int)r.pts[(size_t)q].x, y = (int)r.pts[(size_t)q].y, c = cellOf[(size_t)(y * G + x)];
                if (std::find(used.begin(), used.end(), c) != used.end() || lakeOf[(size_t)c] >= 0 || role[(size_t)c] == R_BEACH) continue;
                int best = -1, bd = 1 << 30;
                for (int b = -6; b <= 6; b++) for (int a = -6; a <= 6; a++) { const int X = x + a, Y = y + b; if (X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1) continue; const int k = Y * G + X;
                    if (cellOf[(size_t)k] != c || road[(size_t)k] || water[(size_t)k] || shore[(size_t)k] || cliff[(size_t)k]) continue;
                    bool close = false; for (int m : { k - 1, k + 1, k - G, k + G, k - 2, k + 2, k - 2 * G, k + 2 * G }) close = close || (m >= 0 && m < GG && road[(size_t)m]);
                    if (close) continue; const int d = a * a + b * b; if (d < bd) { bd = d; best = k; } }
                if (best < 0) continue; used.push_back(c); LM L; L.k = best; L.r = ri; L.q = q; landmarks.push_back(L); placed = true; } }
        for (LM& L : landmarks) { const R2& r = roads[(size_t)L.r]; const double toQ = plen(r, L.q), tot = plenAll(r);
            L.roadDist = std::min(dRoad[(size_t)r.a] + toQ, dRoad[(size_t)r.b] + tot - toQ) * SAMPLE; }
        std::stable_sort(landmarks.begin(), landmarks.end(), [](const LM& p, const LM& q) { return p.roadDist < q.roadDist; });
        std::vector<glm::dvec2> joins; for (const R2& r : roads) if (!r.ring) for (size_t q = 0; q < r.pts.size(); q++) if (q % 3 == 0) joins.push_back(r.pts[q]);
        int best = -1; double bs = -1;
        for (const auto& seg : rings[BIG]) for (size_t q = 0; q < seg.size(); q += 2) { const double x = seg[q].x, y = seg[q].y, ux = x - lakes[BIG].cx, uy = y - lakes[BIG].cy;
            double ul = std::hypot(ux, uy); if (ul == 0) ul = 1;
            const int X = (int)jround(x + ux / ul * 3), Y = (int)jround(y + uy / ul * 3); if (X < 2 || Y < 2 || X >= G - 2 || Y >= G - 2) continue; const int k = Y * G + X;
            if (road[(size_t)k] || water[(size_t)k] || shore[(size_t)k] || cliff[(size_t)k] || role[(size_t)cellOf[(size_t)k]] == R_BEACH || role[(size_t)cellOf[(size_t)k]] == R_OCEAN || mystic[(size_t)cellOf[(size_t)k]]) continue;
            bool close = false; for (int m : { k - 1, k + 1, k - G, k + G, k - 2, k + 2, k - 2 * G, k + 2 * G }) close = close || road[(size_t)m];
            if (close) continue;
            double sc = 1e18; for (const glm::dvec2& jp : joins) { const double d = (jp.x - X) * (jp.x - X) + (jp.y - Y) * (jp.y - Y); if (d < sc) sc = d; }
            if (sc > bs) { bs = sc; best = k; } }
        if (best >= 0) { LM L; L.k = best; L.ring = true; L.roadDist = lakes[BIG].roadDist; landmarks.push_back(L); }
    }
    // ── the fishing shack: on the spawn beach by the sea; the portal's road on to it ──
    int shack = -1;
    { double bs = -1e9;
      for (int k = G; k < GG - G; k++) { if (water[(size_t)k] || road[(size_t)k] || !spawnBeach[(size_t)cellOf[(size_t)k]]) continue;
          if (!(sea[(size_t)k - 1] || sea[(size_t)k + 1] || sea[(size_t)(k - G)] || sea[(size_t)(k + G)])) continue;
          const double dp = portal >= 0 ? std::hypot((double)(k % G - portal % G), (double)(k / G - portal / G)) : 99, ds = std::hypot((double)(k % G - spawnK % G), (double)(k / G - spawnK / G));
          if (ds > spawnR / SAMPLE) continue; const double sc = std::min(dp, 24.0) - ds * .4; if (sc > bs) { bs = sc; shack = k; } } }
    if (shack >= 0 && portal >= 0) {
        const R2* spur = nullptr; for (const R2& r : roads) if (r.spur) { spur = &r; break; }
        const int shx = shack % G, shy = shack / G;
        int from = -1; double fd = 1e18;
        for (int m : { shack - 1, shack + 1, shack - G, shack + G, shack - G - 1, shack - G + 1, shack + G - 1, shack + G + 1 }) { if (water[(size_t)m]) continue;
            const double d = std::hypot((double)(m % G - portal % G), (double)(m / G - portal / G)); if (d < fd) { fd = d; from = m; } }
        int to = portal; double td = 1e18;
        std::vector<glm::dvec2> tp = spur ? spur->pts : std::vector<glm::dvec2>{ glm::dvec2(portal % G, portal / G) };
        for (const glm::dvec2& p : tp) { const double d = (p.x - shx) * (p.x - shx) + (p.y - shy) * (p.y - shy); if (d < td) { td = d; to = (int)p.y * G + (int)p.x; } }
        if (from >= 0 && to != from) { const std::vector<int> pts = astar({ from }, { to }, roadStep);
            if (!pts.empty()) { R2 r; r.spur = true; r.shack = true; r.pts = toPts(pts); roads.push_back(r); stamp(roads.back()); } }
    }
    // ── bonfires ──
    std::vector<int> fires;
    if (spawnK >= 0) fires.push_back(spawnK);
    { std::vector<int> taken; for (int k : { portal, shack }) if (k >= 0) taken.push_back(cellOf[(size_t)k]);
      for (const LM& L : landmarks) if (L.k >= 0) taken.push_back(cellOf[(size_t)L.k]);
      for (int ni = 1; ni < NN; ni++) { const int ri = viaRoad[(size_t)ni]; if (ri < 0 || roads[(size_t)ri].pts.empty()) continue; const R2& r = roads[(size_t)ri];
          const glm::dvec2 jp = r.b == ni ? r.pts.back() : r.pts.front(); const int jx = (int)jp.x, jy = (int)jp.y; int best = -1, bd = 1 << 30;
          for (int b = -8; b <= 8; b++) for (int a = -8; a <= 8; a++) { const int X = jx + a, Y = jy + b; if (X < 2 || Y < 2 || X >= G - 2 || Y >= G - 2) continue; const int k = Y * G + X;
              if (road[(size_t)k] || water[(size_t)k] || cliff[(size_t)k] || std::find(taken.begin(), taken.end(), cellOf[(size_t)k]) != taken.end()) continue;
              if (road[(size_t)k - 1] || road[(size_t)k + 1] || road[(size_t)(k - G)] || road[(size_t)(k + G)]) continue;
              const int d = a * a + b * b; if (d < 4) continue; if (d < bd) { bd = d; best = k; } }
          if (best >= 0) fires.push_back(best); } }
    // ── rivers ──
    std::vector<float> roadDistS((size_t)GG, 1e9f);
    { std::vector<int> q; for (int k = 0; k < GG; k++) if (road[(size_t)k]) { roadDistS[(size_t)k] = 0; q.push_back(k); }
      for (size_t i = 0; i < q.size(); i++) { const int k = q[i], x = k % G, y = k / G;
          for (const auto& d : { std::pair<int,int>{1,0}, {-1,0}, {0,1}, {0,-1} }) { const int X = x + d.first, Y = y + d.second; if (X < 0 || Y < 0 || X >= G || Y >= G) continue; const int m = Y * G + X;
              if ((double)roadDistS[(size_t)m] > (double)roadDistS[(size_t)k] + 1) { roadDistS[(size_t)m] = roadDistS[(size_t)k] + 1; q.push_back(m); } } } }
    std::vector<uint8_t> edgeRow((size_t)NS, 0); for (int c = 0; c < NS; c++) edgeRow[(size_t)c] = topOf[(size_t)c] && coastD[(size_t)c] == 1 ? 1 : 0;
    std::vector<float> toSpawn((size_t)GG);
    { const int s0x = spawnK % G, s0y = spawnK / G; for (int k = 0; k < GG; k++) toSpawn[(size_t)k] = f32(std::hypot((double)(k % G - s0x), (double)(k / G - s0y))); }
    auto roadLinked = [&](int p, int q) { for (const Edge& e : links) { const int la = nodes[(size_t)e.a].lake, lb = nodes[(size_t)e.b].lake;
        if ((la == p && lb == q && la >= 0) || (la == q && lb == p && la >= 0)) return true; } return false; };
    struct Rv { int from, to, dest, link, joins, joinAt; std::vector<int> path; std::vector<double> lv, cut; };
    std::vector<Rv> rivers;
    std::vector<int> rAtRi((size_t)GG, -1), rAtQ((size_t)GG, 0), rOrder;                  // riverAt (a Map: insertion order)
    auto rSet = [&](int k, int ri, int q) { if (rAtRi[(size_t)k] < 0) rOrder.push_back(k); rAtRi[(size_t)k] = ri; rAtQ[(size_t)k] = q; };
    std::vector<int> asc; for (int i = 0; i < NL; i++) if (lakes[(size_t)i].area) asc.push_back(i);
    std::stable_sort(asc.begin(), asc.end(), [&](int a, int b) { return lakes[(size_t)a].level < lakes[(size_t)b].level; });
    enum GT : uint8_t { G_NONE = 0, G_SEA, G_SECTION, G_JOIN, G_LAKE };
    std::vector<uint8_t> gType((size_t)GG); std::vector<int> gA((size_t)GG), gB((size_t)GG), gAt((size_t)GG);
    for (int li : asc) {
        const double lv0 = lakes[(size_t)li].level;
        std::vector<int> starts;
        for (int k = 0; k < GG; k++) { if (lakeAt[(size_t)k] != li) continue; bool dry = false;
            for (int m : { k - 1, k + 1, k - G, k + G }) dry = dry || (m >= 0 && m < GG && !water[(size_t)m]); if (dry) starts.push_back(k); }
        if (starts.empty()) continue;
        std::fill(gType.begin(), gType.end(), (uint8_t)G_NONE);
        std::vector<int> goalKeys;
        for (int k = 0; k < GG; k++) { const int S2 = lakeOf[(size_t)cellOf[(size_t)k]];
            if (S2 >= 0 && S2 != li) { if (lakes[(size_t)S2].level < lv0 - 2) { gType[(size_t)k] = G_SECTION; gA[(size_t)k] = S2; goalKeys.push_back(k); } }
            else if (sea[(size_t)k]) { gType[(size_t)k] = G_SEA; goalKeys.push_back(k); } }
        for (int k : rOrder) { const int ri = rAtRi[(size_t)k], q = rAtQ[(size_t)k];
            if (rivers[(size_t)ri].lv[(size_t)q] < lv0 - 2 && role[(size_t)cellOf[(size_t)k]] != R_BEACH && lakeOf[(size_t)cellOf[(size_t)k]] < 0) {
                if (!gType[(size_t)k]) goalKeys.push_back(k); gType[(size_t)k] = G_JOIN; gA[(size_t)k] = ri; gB[(size_t)k] = q; } }
        auto step = [&](int k, int m, int dx, int dy) -> double {
            const int Sm = lakeOf[(size_t)cellOf[(size_t)m]];
            if (Sm >= 0 && Sm != li && !gType[(size_t)m]) return 1e30;
            if (water[(size_t)m] && lakeAt[(size_t)m] != li && !gType[(size_t)m]) return 1e30;
            if (cliff[(size_t)m] || (side[(size_t)k] == 2 && side[(size_t)m] == 1) || (side[(size_t)k] == 1 && side[(size_t)m] == 2)) return 1e30;
            if (edgeRow[(size_t)cellOf[(size_t)m]] && lakeAt[(size_t)m] != li) return 1e30;
            if (std::fabs((double)H[(size_t)m] - H[(size_t)k]) / (std::hypot((double)dx, (double)dy) * SAMPLE) > CLIFF_STEP && !water[(size_t)m] && !water[(size_t)k]) return 1e30;
            if (rAtRi[(size_t)m] >= 0 && !gType[(size_t)m]) return 1e30;
            const double len = std::hypot((double)dx, (double)dy), above = std::max(0.0, (double)H[(size_t)m] - lv0), climb = std::max(0.0, (double)H[(size_t)m] - H[(size_t)k]);
            const double rd = roadDistS[(size_t)m], beside = rd == 0 ? 1.5 : rd <= 8 ? 0 : std::min(.4, (rd - 8) * .03);
            const double away = role[(size_t)cellOf[(size_t)m]] == R_BEACH ? 0 : std::max(0.0, (double)toSpawn[(size_t)m] - toSpawn[(size_t)k]) * 1.2;
            const double rim = coastD[(size_t)cellOf[(size_t)m]] == 1 ? 3 : 0;
            return len * (1 + above * .4 + climb * .7 + beside + rim) + away; };
        std::vector<int> path = astar(starts, goalKeys, step);
        if (path.empty()) continue;
        int gt = gType[(size_t)path.back()], ga = gA[(size_t)path.back()], gb = gB[(size_t)path.back()], gat = -1;
        if (gt == G_SECTION) {
            const int S2 = ga;
            std::vector<uint8_t> fType((size_t)GG, 0); std::vector<int> fKeys, fRi((size_t)GG), fQ((size_t)GG);
            for (int k = 0; k < GG; k++) if (lakeAt[(size_t)k] == S2) { fType[(size_t)k] = G_LAKE; fKeys.push_back(k); }
            for (int k : rOrder) { const int ri = rAtRi[(size_t)k]; if (rivers[(size_t)ri].from == S2 && lakeOf[(size_t)cellOf[(size_t)k]] == S2) {
                if (!fType[(size_t)k]) fKeys.push_back(k); fType[(size_t)k] = G_JOIN; fRi[(size_t)k] = ri; fQ[(size_t)k] = rAtQ[(size_t)k]; } }
            auto inStep = [&](int k, int m, int dx, int dy) -> double {
                if (lakeOf[(size_t)cellOf[(size_t)m]] != S2) return 1e30; if (water[(size_t)m] && !fType[(size_t)m]) return 1e30; if (rAtRi[(size_t)m] >= 0 && !fType[(size_t)m]) return 1e30;
                return std::hypot((double)dx, (double)dy) * (1 + std::max(0.0, (double)H[(size_t)m] - H[(size_t)k]) * .3); };
            const int last = path.back();
            std::vector<int> tail = fType[(size_t)last] ? std::vector<int>{ last } : astar({ last }, fKeys, inStep);
            if (!tail.empty()) { path.insert(path.end(), tail.begin() + 1, tail.end()); const int e = path.back();
                if (fType[(size_t)e] == G_LAKE) { gt = G_LAKE; ga = S2; } else { gt = G_JOIN; ga = fRi[(size_t)e]; gb = fQ[(size_t)e]; gat = S2; } }
            else { gt = G_LAKE; ga = S2; }
        }
        const bool toSea = gt == G_SEA, toLake = gt == G_LAKE, joined = gt == G_JOIN;
        const double endAt2 = toSea ? SEA : toLake ? lakes[(size_t)ga].level : rivers[(size_t)ga].lv[(size_t)gb];
        const int dest = toSea ? -1 : toLake ? ga : rivers[(size_t)ga].dest;
        const int link = toLake ? ga : gat >= 0 ? gat : dest;
        Rv rv; rv.from = li; rv.to = toSea ? -1 : toLake ? ga : -2; rv.dest = dest; rv.link = link; rv.joins = joined ? ga : -1; rv.joinAt = joined ? gb : -1; rv.path = path;
        double w = lv0;
        for (int k : path) { w = std::max(endAt2, std::min(w, (double)H[(size_t)k] - 1)); rv.lv.push_back(w); rv.cut.push_back(std::max(0.0, (double)H[(size_t)k] - 1 - w)); }
        const int ri = (int)rivers.size();
        rivers.push_back(rv);
        for (size_t q = 0; q < path.size(); q++) if (!water[(size_t)path[q]]) rSet(path[q], ri, (int)q);
    }
    // ── trails ──
    std::vector<uint8_t> trail((size_t)GG, 0);
    for (const Rv& r : rivers) {
        if (r.link < 0 || roadLinked(r.from, r.link)) continue;
        std::vector<int> alongP(r.path); const Rv* cur = &r; int guard = 0;
        while (cur->joins >= 0 && cur->link == r.link && rivers[(size_t)cur->joins].from != r.link && guard++ < 8) {
            const Rv& nx = rivers[(size_t)cur->joins]; alongP.insert(alongP.end(), nx.path.begin() + cur->joinAt, nx.path.end()); cur = &nx; }
        std::vector<float> rd((size_t)GG, 1e9f); std::vector<int> q;
        for (int k : alongP) if (rd[(size_t)k] > 0) { rd[(size_t)k] = 0; q.push_back(k); }
        for (size_t i = 0; i < q.size(); i++) { const int k = q[i], x = k % G, y = k / G; if (rd[(size_t)k] >= 12) continue;
            for (const auto& d : { std::pair<int,int>{1,0}, {-1,0}, {0,1}, {0,-1} }) { const int X = x + d.first, Y = y + d.second; if (X < 0 || Y < 0 || X >= G || Y >= G) continue; const int m = Y * G + X;
                if ((double)rd[(size_t)m] > (double)rd[(size_t)k] + 1) { rd[(size_t)m] = rd[(size_t)k] + 1; q.push_back(m); } } }
        const int a = r.from, b = r.link;
        const int s0 = rings[(size_t)a].size() ? ringNear(a, lakes[(size_t)b].cx, lakes[(size_t)b].cy) : shoreStart(a, lakes[(size_t)b].cx, lakes[(size_t)b].cy);
        const int g0 = rings[(size_t)b].size() ? ringNear(b, lakes[(size_t)a].cx, lakes[(size_t)a].cy) : shoreStart(b, lakes[(size_t)a].cx, lakes[(size_t)a].cy);
        if (s0 < 0 || g0 < 0) continue;
        auto step = [&](int k, int m, int dx, int dy) -> double { const double c = roadStep(k, m, dx, dy); if (!(c < 1e20)) return c;
            const double d = rd[(size_t)m], beside = d < 1.5 ? 2 : d <= 5 ? 0 : std::min(3.0, (d - 5) * .3);
            return c + std::hypot((double)dx, (double)dy) * beside; };
        const std::vector<int> path = astar({ s0 }, { g0 }, step);
        if (path.empty()) continue;
        R2 t; t.a = a + 1; t.b = b + 1; t.trail = true; t.pts = toPts(path); roads.push_back(t);
        const double h2 = TRAIL_HALF / SAMPLE;
        for (size_t i = 1; i < t.pts.size(); i++) { const glm::dvec2 p0 = t.pts[i - 1], p1 = t.pts[i]; const int nn = std::max(1, (int)std::ceil(std::hypot(p1.x - p0.x, p1.y - p0.y) * 2));
            for (int t2 = 0; t2 <= nn; t2++) { const double x = p0.x + (p1.x - p0.x) * t2 / nn, y = p0.y + (p1.y - p0.y) * t2 / nn;
                for (int bb = -1; bb <= 1; bb++) for (int aa = -1; aa <= 1; aa++) { const int X = (int)jround(x + aa), Y = (int)jround(y + bb); if (X < 0 || Y < 0 || X >= G || Y >= G) continue;
                    if (std::hypot(X - x, Y - y) <= h2 + .5 && !water[(size_t)(Y * G + X)]) trail[(size_t)(Y * G + X)] = 1; } } }
    }
    // ── the desolate point; the rare landmark ──
    std::vector<float> lonely((size_t)GG, 1e9f);
    { std::vector<int> q; for (int k = 0; k < GG; k++) if (lakeAt[(size_t)k] >= 0) { lonely[(size_t)k] = 0; q.push_back(k); }
      for (const LM& L : landmarks) { lonely[(size_t)L.k] = 0; q.push_back(L.k); }
      for (size_t i = 0; i < q.size(); i++) { const int k = q[i], x = k % G, y = k / G;
          for (const auto& d : N8) { const int X = x + (int)d[0], Y = y + (int)d[1]; if (X < 0 || Y < 0 || X >= G || Y >= G) continue; const int m = Y * G + X;
              if ((double)lonely[(size_t)m] > (double)lonely[(size_t)k] + d[2]) { lonely[(size_t)m] = f32((double)lonely[(size_t)k] + d[2]); q.push_back(m); } } } }
    auto freeSpot = [&](int k) { const int c = cellOf[(size_t)k];
        return !(water[(size_t)k] || road[(size_t)k] || trail[(size_t)k] || cliff[(size_t)k] || role[(size_t)c] == R_BEACH || role[(size_t)c] == R_OCEAN || coastD[(size_t)c] == 1 || rAtRi[(size_t)k] >= 0); };
    int desolate = -1;
    { double bs = -1; for (int k = 0; k < GG; k++) if (freeSpot(k) && lonely[(size_t)k] > bs) { bs = lonely[(size_t)k]; desolate = k; } }
    int rare = -1, trails = 0;
    for (const R2& r : roads) if (r.trail && !r.pts.empty()) trails++;
    if (trails) {
        int at = -1; double bs = -1;
        for (const R2& r : roads) if (r.trail) for (const glm::dvec2& p : r.pts) { const int k = (int)p.y * G + (int)p.x; if (lonely[(size_t)k] > bs) { bs = lonely[(size_t)k]; at = k; } }
        if (at >= 0) { const int axx = at % G, ayy = at / G; int bd = 1 << 30;
            for (int b = -5; b <= 5; b++) for (int a = -5; a <= 5; a++) { const int X = axx + a, Y = ayy + b; if (X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1) continue; const int k = Y * G + X;
                if (!freeSpot(k)) continue; bool by = false; for (int m : { k - 1, k + 1, k - G, k + G }) by = by || trail[(size_t)m] || road[(size_t)m]; if (by) continue;
                const int d = a * a + b * b; if (d >= 4 && d < bd) { bd = d; rare = k; } } }
    }
    // ── biomes ──
    std::vector<uint8_t> biome((size_t)NS, 0), firstRoad((size_t)NS, 0);
    { int l1 = -1; for (int i = 0; i < NL; i++) if (lakes[(size_t)i].name == "Lake 1") { l1 = i; break; }
      int nn = l1 >= 0 ? l1 + 1 : -1, guard = 0;
      while (nn > 0 && viaRoad[(size_t)nn] >= 0 && guard++ < 20) { const R2& r = roads[(size_t)viaRoad[(size_t)nn]];
          for (const glm::dvec2& p : r.pts) firstRoad[(size_t)cellOf[(size_t)((int)p.y * G + (int)p.x)]] = 1; nn = r.a == nn ? r.b : r.a; }
      if (l1 >= 0) for (int c = 0; c < NS; c++) if (lakeOf[(size_t)c] == l1) firstRoad[(size_t)c] = 1; }
    { std::vector<double> sum((size_t)NS, 0); std::vector<int> cnt((size_t)NS, 0);
      for (int k = 0; k < GG; k++) if (!water[(size_t)k]) { sum[(size_t)cellOf[(size_t)k]] += H[(size_t)k]; cnt[(size_t)cellOf[(size_t)k]]++; }
      const double top = lakes[BIG].level, spn = std::max(40.0, top - BEACH), rugK = opt.rugged / 100;
      for (int c = 0; c < NS; c++) {
          if (role[(size_t)c] == R_OCEAN) { biome[(size_t)c] = B_OCEAN; continue; }
          if (role[(size_t)c] == R_BEACH) { biome[(size_t)c] = B_BEACH; continue; }
          bool byMyst = false; for (int o : nb[(size_t)c]) byMyst = byMyst || lakeOf[(size_t)o] == MYST;
          if (lakeOf[(size_t)c] == MYST || (mystic[(size_t)c] && byMyst)) { biome[(size_t)c] = B_HOLLOW; continue; }
          const double h = cnt[(size_t)c] ? sum[(size_t)c] / cnt[(size_t)c] : cellH[(size_t)c], rug = std::max(0.0, h - cellH[(size_t)c]);
          const double jit = (hash2(c, 3, seed + 71) - .5) * .1, roll = hash2(c, 9, seed + 73);
          const double along01 = std::max(0.0, std::min(1.0, (((double)cellH[(size_t)c] - BEACH - 14) / std::max(1.0, opt.rise) - .12) / .88));
          const double e = along01 + jit + rugK * rug / spn * 1.6;
          if (firstRoad[(size_t)c]) { biome[(size_t)c] = B_PLAINS; continue; }
          if ((plateau[(size_t)c] == BIG || lakeOf[(size_t)c] == BIG || ringOf[(size_t)c] == BIG) && rug < spn * .12) { biome[(size_t)c] = B_PLATEAU; continue; }
          biome[(size_t)c] = e < .35 ? (roll < .3 ? B_FOREST : B_GRASSLAND) : e < .62 ? B_MAPLE : e < .72 ? B_AUTUMN : e < .82 ? B_FOOTHILLS
                          : e < .97 ? (roll < .35 ? B_MOOR : B_LOWMTN) : e < 1.12 ? B_MIDMTN : e < 1.27 ? B_HIGHMTN : B_PEAK; } }
    if (rare >= 0) biome[(size_t)cellOf[(size_t)rare]] = B_GLIMMER;

    // ══ Into the chart ══════════════════════════════════════
    // the lakes in the first slice's order: [0] Lake 1, [1] big, [2] mystery, then Lakes 2, 3 (and any more)
    std::vector<int> toC((size_t)NL, -1);
    {   int l[3] = { -1, -1, -1 };
        for (int i = MYST + 1; i < NL; i++) for (int t = 0; t < 3; t++) if (lakes[(size_t)i].name == "Lake " + std::to_string(t + 1)) l[t] = i;
        std::vector<int> order;
        if (l[0] >= 0) order.push_back(l[0]);
        order.push_back(BIG); order.push_back(MYST);
        if (l[0] < 0) order.insert(order.begin(), -1);          // (no Lake 1: keep the big and mystery lakes at 1, 2)
        for (int t = 1; t < 3; t++) if (l[t] >= 0) order.push_back(l[t]);
        for (int i = 0; i < NL; i++) if (std::find(order.begin(), order.end(), i) == order.end()) order.push_back(i);
        C.lakes.assign(order.size(), slice::Lake());
        for (size_t ci = 0; ci < order.size(); ci++) {
            slice::Lake& L = C.lakes[ci];
            const int j = order[ci];
            if (j < 0) { L.key = "lake1"; L.name = "Lake 1"; continue; }
            toC[(size_t)j] = (int)ci;
            const L2& s = lakes[(size_t)j];
            L.name = s.name;
            L.key = j == BIG ? "big" : j == MYST ? "mystery" : "lake" + s.name.substr(5);
            L.cells = s.cells; L.cx = (float)s.cx; L.cy = (float)s.cy; L.area = s.area;
            L.roadDist = (float)s.roadDist; L.level = (float)s.level;
        }
    }
    auto lakeC = [&](int j) { return j >= 0 && j < NL ? toC[(size_t)j] : j; };
    C.n = n;
    for (int c = 0; c < NS; c++) C.sites.push_back(glm::vec2((float)sx[(size_t)c], (float)sy[(size_t)c]));
    C.cellOf = cellOf; C.second = second;
    C.gap.resize((size_t)GG); for (int k = 0; k < GG; k++) C.gap[(size_t)k] = gap[(size_t)k] * SAMPLE;
    C.nb = nb;
    C.rough.assign((size_t)GG, 0.0f);
    C.fixed.assign((size_t)NS, slice::NONE);
    C.mystic = mystic;
    C.lakeOf.resize((size_t)NS); for (int c = 0; c < NS; c++) C.lakeOf[(size_t)c] = lakeC(lakeOf[(size_t)c]);
    C.biome.resize((size_t)NS); C.kind.resize((size_t)NS);
    for (int c = 0; c < NS; c++) {
        C.biome[(size_t)c] = islandBiome(biome[(size_t)c]);
        C.kind[(size_t)c] = lakeOf[(size_t)c] >= 0 && lakeOf[(size_t)c] != MYST ? (uint8_t)slice::LAKE : kindOf(biome[(size_t)c]);
    }
    C.water = water; C.shore = shore; C.road = road;
    C.height = H; C.sea = sea; C.cliff = cliff; C.trail = trail; C.spawnBeach = spawnBeach;
    C.seaY = (float)SEA;
    auto nodeLake = [&](int ni) { return ni <= 0 ? -1 : lakeC(nodes[(size_t)ni].lake); };
    std::vector<int> roadC(roads.size(), -1);
    for (size_t ri = 0; ri < roads.size(); ri++) {
        const R2& r = roads[ri]; slice::Road o;
        o.a = r.spur ? -1 : nodeLake(r.a); o.b = r.spur ? -1 : nodeLake(r.b);
        o.ring = r.ring; o.spur = r.spur; o.mystery = r.mystery; o.trail = r.trail;
        for (const glm::dvec2& p : r.pts) o.pts.push_back(glm::vec2((float)p.x, (float)p.y));
        roadC[ri] = (int)C.roads.size(); C.roads.push_back(o);
    }
    C.rings.assign(C.lakes.size(), {});
    for (int li = 0; li < NL; li++) for (const auto& s : rings[(size_t)li]) { std::vector<glm::vec2> o; for (const glm::dvec2& p : s) o.push_back(glm::vec2((float)p.x, (float)p.y)); C.rings[(size_t)lakeC(li)].push_back(o); }
    C.start = spawnK; C.portal = portal; C.shack = shack; C.fires = fires;
    for (const LM& L : landmarks) { slice::Landmark o; o.k = L.k; o.road = L.r >= 0 ? roadC[(size_t)L.r] : -1; o.q = L.q; o.ring = L.ring; o.roadDist = (float)L.roadDist; C.landmarks.push_back(o); }
    for (const Rv& r : rivers) { slice::Chart::River o; o.from = lakeC(r.from); o.to = r.to >= 0 ? lakeC(r.to) : r.to; o.link = r.link >= 0 ? lakeC(r.link) : r.link;
        for (int k : r.path) o.pts.push_back(glm::vec2((float)(k % G), (float)(k / G)));
        for (double v : r.lv) o.lv.push_back((float)v); for (double v : r.cut) o.cut.push_back((float)v);
        C.rivers.push_back(o); }
    C.rare = rare; C.desolate = desolate;
    if (rare >= 0) {       // the Glimmer meadow's middle: its section's point, or the dry free sample of it nearest that
        const int c = cellOf[(size_t)rare];
        const int ci = std::clamp((int)(sx[(size_t)c] / SAMPLE), 1, G - 2), cj = std::clamp((int)(sy[(size_t)c] / SAMPLE), 1, G - 2);
        int best = -1, bd = 1 << 30;
        for (int k = 0; k < GG; k++) { if (cellOf[(size_t)k] != c || !freeSpot(k)) continue;
            bool by = false; for (int m : { k - 1, k + 1, k - G, k + G, k - 2, k + 2, k - 2 * G, k + 2 * G }) by = by || (m >= 0 && m < GG && (trail[(size_t)m] || road[(size_t)m] || water[(size_t)m]));
            if (by || k == rare) continue;
            const int d = (k % G - ci) * (k % G - ci) + (k / G - cj) * (k / G - cj); if (d < bd) { bd = d; best = k; } }
        C.glimmer = best;
    }
    // ── the ATV park: by landmark 1, as the first slice (a clear, fairly level lot, its gate facing a road) ──
    if (C.P.parkW > 0 && C.P.parkD > 0 && !C.landmarks.empty()) {
        const int k0 = C.landmarks[0].k, x0 = k0 % G, y0 = k0 / G;
        auto bad = [&](int k) { const int c = cellOf[(size_t)k];
            return road[(size_t)k] || trail[(size_t)k] || water[(size_t)k] || shore[(size_t)k] || cliff[(size_t)k] || rAtRi[(size_t)k] >= 0 ||
                   C.kind[(size_t)c] == slice::MOUNTAIN || C.kind[(size_t)c] == slice::HOLLOW || role[(size_t)c] == R_OCEAN; };
        float best = 1e18f;
        for (int q = 0; q < 4; q++) {
            const int hw = (int)std::ceil(((q & 1) ? C.P.parkD : C.P.parkW) / 2.0f / SAMPLE), hd = (int)std::ceil(((q & 1) ? C.P.parkW : C.P.parkD) / 2.0f / SAMPLE);
            static const int OX[4] = { 0, -1, 0, 1 }, OY[4] = { 1, 0, -1, 0 };
            const int hh = (q & 1) ? hw : hd;
            for (int b = -24; b <= 24; b++) for (int a = -24; a <= 24; a++) {
                const int cx = x0 + a, cy = y0 + b;
                if (cx - hw - 2 < 2 || cy - hd - 2 < 2 || cx + hw + 2 >= G - 2 || cy + hd + 2 >= G - 2) continue;
                int roadK = -1, steps = 0;
                for (int t = hh + 1; t <= hh + 8 && roadK < 0; t++) { const int k = (cy + OY[q] * t) * G + (cx + OX[q] * t); if (road[(size_t)k]) { roadK = k; steps = t - hh; } }
                if (roadK < 0) continue;
                const float score = (float)(steps * steps) * 40.0f + (float)(a * a + b * b);
                if (score >= best) continue;
                bool clear = true; float lo = 1e9f, hi = -1e9f;
                for (int y = cy - hd - 1; y <= cy + hd && clear; y++) for (int x = cx - hw - 1; x <= cx + hw && clear; x++) {
                    clear = !bad(y * G + x); lo = std::min(lo, H[(size_t)(y * G + x)]); hi = std::max(hi, H[(size_t)(y * G + x)]); }
                if (hi - lo > 40.0f) clear = false;                      // (fairly level: the lot is graded flat)
                if (C.portal >= 0) { const int px = C.portal % G, py = C.portal / G; if (std::abs(px - cx) <= hw + 4 && std::abs(py - cy) <= hd + 4) clear = false; }
                if (C.start >= 0) { const int spx = C.start % G, spy = C.start / G; if (std::abs(spx - cx) <= hw + 2 && std::abs(spy - cy) <= hd + 2) clear = false; }
                for (size_t li = 1; li < C.landmarks.size() && clear; li++) { const int lx = C.landmarks[li].k % G, ly = C.landmarks[li].k / G;
                    if (std::abs(lx - cx) <= hw + 2 && std::abs(ly - cy) <= hd + 2) clear = false; }
                if (C.rare >= 0) { const int rx = C.rare % G, ry = C.rare / G; if (std::abs(rx - cx) <= hw + 4 && std::abs(ry - cy) <= hd + 4) clear = false; }
                if (!clear) continue;
                best = score;
                slice::Park& pk = C.park;
                pk.on = true; pk.q = q; pk.w = C.P.parkW; pk.d = C.P.parkD;
                pk.centre = glm::vec2((float)cx * SAMPLE, (float)cy * SAMPLE);
                pk.gate = pk.toWorld(glm::vec2(C.P.parkW * 0.5f, (float)C.P.parkD));
                pk.road = slice::Chart::world(roadK);
            }
        }
        if (C.park.on) C.landmarks[0].k = C.sampleOf((int)C.park.centre.x, (int)C.park.centre.y);
    }
    if (info) info->trails = trails;
    return C;
}

// The first seed from `seed` up whose world has a Glimmer meadow (a rare landmark), for a
// world opened at the Glimmer portal (Eddie, 2026-12-13: "open the glimmer portal which should
// step through seeds and open a portal in the center of the glimmer"). At most `tries` seeds;
// -1 if none had one. `out` gets that world's chart
inline int glimmerSeed(int seed, slice::Chart* out = nullptr, int tries = 200, Params P = Params()) {
    for (int t = 0; t < tries; t++) {
        P.seed = seed + t;
        slice::Chart C = build(P);
        if (C.rare >= 0 && C.glimmer >= 0) { if (out) *out = std::move(C); return P.seed; }
    }
    return -1;
}

} // namespace slice2
