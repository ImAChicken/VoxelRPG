#pragma once
// ══════════════════════════════════════════════════════════
// SliceChart — the plan of the Vertical Slice world
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-04: a test map to lay all our features out on, built
// step by step. Mocked up first in the browser (tools/vertical_slice_map.html,
// the "Vertical Slice Map" artifact); this is the same set of rules in
// C++ (the same rules, not the same numbers: its own noise and random).
// Headless: a chart of G x G samples (SAMPLE voxels each) over the large
// island's 128 chunks, read by worldgen/SliceGenerator.h and drawn on
// the New World screen.
//
//   sections   Voronoi cells on a jittered grid (one point a CELL chunks),
//              their edges warped by noise so they wander
//   border     first, before anything else: every section touching the
//              map's edge is mountains, every section touching those is
//              maple forest. Nothing later overwrites them
//   lakes      the starter lake (3 sections) near one corner, the big lake
//              (bigLake sections) in the opposite one, the mystery lake (3)
//              in one of the two left, inside the Hollow (every section
//              within two of it); three more lakes of 1-3 sections, kept
//              apart and a few sections clear of the Hollow. No lake is in
//              or touches a border section. Shores pulled in from their
//              sections' edges, unevenly
//   roads      a minimum spanning tree of the lakes plus one more link (a
//              loop), the mystery lake left out of both: it gets one road,
//              to its nearest lake. A* over the ground, 16 directions, each
//              step its length times 1 + (steepness * 6) squared (the
//              valley's trail rule); never across water or the mountains.
//              ROAD_HALF * 2 voxels wide (three ATVs side by side)
//   rings      a ring road round every lake, RING voxels out from its shore,
//              smoothed so it cuts across inlets; the roads between lakes
//              start and end on them
//   kinds      sections a road crosses or that touch a lake are plains; the
//              rest collapse outward towards maple forest (more likely the
//              further from the plains and the more forest round them),
//              open woodland usually between
//   places     the start on the starter lake's shore (its bonfire); the
//              portal in a plains section by the starter lake, with a road
//              to the nearest road; the fishing shack on the starter lake's
//              ring road, lake side, away from the portal and the junctions;
//              landmarks 1-4 beside the four longest roads between lakes
//              (not the mystery lake's), landmark 5 outside the big lake's
//              ring road; a bonfire by every other lake, beside the road
//              you arrive on from the starter lake
//   numbers    Lakes 1-3 and landmarks 1-4 numbered by distance from the
//              starter lake along the roads (not by air)
//   ATV park   landmark 1 (the first by road) is the ATV park's: a clear
//              rectangle of its size (worldgen/AtvPark.h, Params park) within 24
//              samples of it, turned so its gate faces a road within 8 samples: no
//              road, water, shore, mountain or Hollow in it or a sample round
//              it. Nothing after it (the shack, the bonfires) goes in it
// (Claude, 2026-12-04)
#include "ValleyChart.h"            // (valley::Noise, valley::Rng)
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>
#include <string>
#include <vector>

namespace slice {

constexpr int MAP_CHUNKS = 128;                 // the large island's size
constexpr int SAMPLE = 32;                      // voxels a chart sample
constexpr int WORLD = MAP_CHUNKS * 128;         // voxels across
constexpr int G = WORLD / SAMPLE;               // samples across (512)
constexpr float ROAD_HALF = 18.0f;              // voxels: a road 36 wide (three ATVs)
constexpr uint32_t DEFAULT_SEED = 7;            // the slice everyone tests on (portals.toml seed)

// A section's kind
enum Kind : uint8_t { NONE = 0, MOUNTAIN, MAPLE, LAKE, PLAINS, WOODS, HOLLOW };

struct Params {
    uint32_t seed = DEFAULT_SEED;
    int   cell = 4;                 // chunks a section point
    int   bigLake = 7;              // the big lake's sections
    float ring = 64.0f;             // voxels from a lake's shore to its ring road (0: none)
    float pull = 0.55f;             // how hard the forest closes in (0..1)
    int   parkW = 640, parkD = 448; // the ATV park's lot (voxels; 0: none), its gate on the side at +d
};

struct Lake {
    std::string key, name;          // fish.toml lakes: starter, big, mystery, lake1..3
    std::vector<int> cells;
    float cx = 0, cy = 0;           // its water's middle (samples)
    int area = 0;                   // samples of water
    float roadDist = 0;             // voxels from the starter lake by road
    float level = 0;                // its water's top above the base (voxels, set by the generator's rule: levelOf)
};
struct Road {
    int a = -1, b = -1;             // the lakes it joins (a ring: its lake twice; Slice 2: -1 the spawn)
    bool ring = false, spur = false, mystery = false;
    bool trail = false;             // Slice 2: a trail beside a river between lakes no road joins (TRAIL_HALF)
    std::vector<glm::vec2> pts;     // sample coordinates (a sample's middle is its index)
    float length() const { float l = 0; for (size_t i = 1; i < pts.size(); i++) l += glm::length(pts[i] - pts[i - 1]); return l * SAMPLE; }
};
struct Landmark { int k = -1; int road = -1; int q = 0; bool ring = false; float roadDist = 0; };
// The ATV park's lot: its middle (voxels), its turn in quarters (0: its gate side
// faces +z; 1: -x; 2: -z; 3: +x), its size; and the road its gate faces (voxels)
struct Park {
    bool on = false;
    glm::vec2 centre{ 0.0f };
    int q = 0, w = 0, d = 0;
    glm::vec2 gate{ 0.0f }, road{ 0.0f };           // the gate's middle; the road sample it faces
    glm::vec2 out() const { static const glm::vec2 O[4] = { { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 0 } }; return O[q & 3]; }
    // world (voxels) to lot coordinates (0..w, 0..d) and back
    glm::vec2 toLot(glm::vec2 p) const {
        const glm::vec2 r = p - centre;
        const glm::vec2 l = q == 0 ? r : q == 1 ? glm::vec2(r.y, -r.x) : q == 2 ? -r : glm::vec2(-r.y, r.x);
        return l + glm::vec2((float)w, (float)d) * 0.5f;
    }
    glm::vec2 toWorld(glm::vec2 l) const {
        const glm::vec2 a = l - glm::vec2((float)w, (float)d) * 0.5f;
        const glm::vec2 r = q == 0 ? a : q == 1 ? glm::vec2(-a.y, a.x) : q == 2 ? -a : glm::vec2(a.y, -a.x);
        return centre + r;
    }
    // its footprint in the world, as a box (voxels)
    glm::vec2 lo() const { const glm::vec2 h = (q & 1) ? glm::vec2((float)d, (float)w) * 0.5f : glm::vec2((float)w, (float)d) * 0.5f; return centre - h; }
    glm::vec2 hi() const { const glm::vec2 h = (q & 1) ? glm::vec2((float)d, (float)w) * 0.5f : glm::vec2((float)w, (float)d) * 0.5f; return centre + h; }
    bool contains(glm::vec2 p, float margin = 0.0f) const { const glm::vec2 a = lo() - margin, b = hi() + margin; return p.x >= a.x && p.y >= a.y && p.x < b.x && p.y < b.y; }
};

struct Chart {
    Params P;
    int n = 0;                                      // section points a side
    std::vector<glm::vec2> sites;                   // voxels
    std::vector<int> cellOf, second;                // per sample: the nearest section, the next
    std::vector<float> gap;                         // per sample: voxels to the nearest section edge
    std::vector<std::vector<int>> nb;               // sections' neighbours
    std::vector<float> rough;                       // per sample: the ground's noise, -1..1
    std::vector<uint8_t> fixed;                     // per section: MOUNTAIN / MAPLE / NONE
    std::vector<uint8_t> mystic;                    // per section: the Hollow
    std::vector<int> lakeOf;                        // per section: its lake, or -1
    std::vector<uint8_t> kind;                      // per section
    std::vector<uint8_t> water, shore, road;        // per sample
    std::vector<Lake> lakes;
    std::vector<Road> roads;
    std::vector<std::vector<std::vector<glm::vec2>>> rings;   // per lake: its ring road's pieces
    int start = -1, portal = -1, shack = -1;        // samples
    std::vector<int> fires;                         // samples: the starter lake's first
    std::vector<Landmark> landmarks;                // 1..5 in order
    Park park;                                      // the ATV park, by landmark 1
    static constexpr int MYST = 2;                  // the mystery lake's index

    // ── Vertical Slice 2 only (worldgen/SliceChart2.h); empty on the first slice ──
    int version = 1;
    std::vector<float> height;                      // per sample: the ground (world y), eroded; lakes' beds and the sea's floor in it
    std::vector<uint8_t> sea, cliff, trail;         // per sample
    std::vector<uint8_t> biome;                     // per section: an island::Biome
    std::vector<uint8_t> spawnBeach;                // per section
    struct River { int from = -1, to = -1, link = -1; std::vector<glm::vec2> pts; std::vector<float> lv, cut; };
    std::vector<River> rivers;                      // lake indices; to -1 the sea, -2 another river (joined)
    int rare = -1, desolate = -1;                   // samples: the rare landmark (only on a world with a trail), the desolate point
    int glimmer = -1;                               // sample: the middle of the Glimmer meadow (the rare landmark's section), or -1
    float seaY = 0.0f;                              // the sea's surface (world y)

    int sampleOf(int wx, int wz) const {
        return std::clamp(wz / SAMPLE, 0, G - 1) * G + std::clamp(wx / SAMPLE, 0, G - 1);
    }
    static glm::vec2 world(int k) { return glm::vec2(((float)(k % G) + 0.5f) * SAMPLE, ((float)(k / G) + 0.5f) * SAMPLE); }
    static glm::vec2 world(glm::vec2 p) { return (p + 0.5f) * (float)SAMPLE; }
    int kindAt(int k) const { return kind[(size_t)cellOf[(size_t)k]]; }
    int lakeAt(int k) const { return lakeOf[(size_t)cellOf[(size_t)k]]; }
};

namespace detail {
inline float hash2(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffff) / (float)0xffffff;
}
}

inline Chart build(const Params& P) {
    Chart C;
    C.P = P;
    const int GG = G * G;
    const uint32_t seed = P.seed ? P.seed : 1;
    valley::Rng R(seed * 7919u + 13u);
    const valley::Noise N(seed), Nw(seed * 31u + 5u), Ns(seed * 131u + 40u);
    const float S = (float)(P.cell * 128);
    // ── the ground's noise (its amplitude comes later, by kind: the generator) ──
    C.rough.assign((size_t)GG, 0.0f);
    for (int j = 0; j < G; j++) for (int i = 0; i < G; i++)
        C.rough[(size_t)(j * G + i)] = std::clamp(0.8f * N.fbm(i * SAMPLE / 1400.0f, j * SAMPLE / 1400.0f, 4) * 1.6f
                                                + 0.35f * N.fbm(i * SAMPLE / 380.0f + 17.0f, j * SAMPLE / 380.0f - 9.0f, 3) * 1.6f, -1.0f, 1.0f);
    // ── sections: a jittered grid of points, the edges warped ──
    C.n = (int)std::ceil(WORLD / S);
    const int n = C.n;
    for (int b = 0; b < n; b++) for (int a = 0; a < n; a++)
        C.sites.push_back(glm::vec2((a + 0.15f + 0.7f * R()) * S, (b + 0.15f + 0.7f * R()) * S));
    const int NS = (int)C.sites.size();
    C.cellOf.assign((size_t)GG, 0); C.second.assign((size_t)GG, 0); C.gap.assign((size_t)GG, 0.0f);
    for (int j = 0; j < G; j++) for (int i = 0; i < G; i++) {
        float x = (i + 0.5f) * SAMPLE, y = (j + 0.5f) * SAMPLE;
        const float wx = Nw.fbm(x / 700.0f, y / 700.0f, 3) * 0.5f * S * 0.5f, wy = Nw.fbm(x / 700.0f + 9.3f, y / 700.0f - 4.1f, 3) * 0.5f * S * 0.5f;
        x += wx; y += wy;
        const int ca = (int)std::floor(x / S), cb = (int)std::floor(y / S);
        float d1 = 1e18f, d2 = 1e18f; int c1 = 0, c2 = 0;
        for (int b = cb - 2; b <= cb + 2; b++) for (int a = ca - 2; a <= ca + 2; a++) {
            if (a < 0 || b < 0 || a >= n || b >= n) continue;
            const glm::vec2 s = C.sites[(size_t)(b * n + a)];
            const float d = (s.x - x) * (s.x - x) + (s.y - y) * (s.y - y);
            if (d < d1) { d2 = d1; c2 = c1; d1 = d; c1 = b * n + a; } else if (d < d2) { d2 = d; c2 = b * n + a; }
        }
        const size_t k = (size_t)(j * G + i);
        C.cellOf[k] = c1; C.second[k] = c2; C.gap[k] = (std::sqrt(d2) - std::sqrt(d1)) * 0.5f;
    }
    C.nb.assign((size_t)NS, {});
    auto link = [&](int a, int b) {
        if (a == b) return;
        auto& v = C.nb[(size_t)a]; if (std::find(v.begin(), v.end(), b) == v.end()) v.push_back(b);
        auto& w = C.nb[(size_t)b]; if (std::find(w.begin(), w.end(), a) == w.end()) w.push_back(a);
    };
    for (int j = 0; j < G - 1; j++) for (int i = 0; i < G - 1; i++) {
        const int k = j * G + i;
        link(C.cellOf[(size_t)k], C.cellOf[(size_t)(k + 1)]);
        link(C.cellOf[(size_t)k], C.cellOf[(size_t)(k + G)]);
    }
    // ── the border, first: mountains, then a ring of maple ──
    C.fixed.assign((size_t)NS, NONE);
    for (int t = 0; t < G; t++)
        for (int k : { t, (G - 1) * G + t, t * G, t * G + G - 1 }) C.fixed[(size_t)C.cellOf[(size_t)k]] = MOUNTAIN;
    for (int c = 0; c < NS; c++) {
        if (C.fixed[(size_t)c]) continue;
        for (int o : C.nb[(size_t)c]) if (C.fixed[(size_t)o] == MOUNTAIN) { C.fixed[(size_t)c] = MAPLE; break; }
    }
    C.mystic.assign((size_t)NS, 0);
    auto offLimits = [&](int c) {
        if (C.fixed[(size_t)c] || C.mystic[(size_t)c]) return true;
        for (int o : C.nb[(size_t)c]) if (C.fixed[(size_t)o]) return true;
        return false;
    };
    auto nearest = [&](float x, float y) {
        int best = 0; float bd = 1e18f;
        for (int i = 0; i < NS; i++) {
            const float d = (C.sites[(size_t)i].x - x) * (C.sites[(size_t)i].x - x) + (C.sites[(size_t)i].y - y) * (C.sites[(size_t)i].y - y);
            if (d < bd && !offLimits(i)) { bd = d; best = i; }
        }
        return best;
    };
    // ── lakes ──
    C.lakeOf.assign((size_t)NS, -1);
    auto nearLake = [&](int c) { for (int o : C.nb[(size_t)c]) if (C.lakeOf[(size_t)o] >= 0) return true; return false; };
    auto grow = [&](int start, int count, int id) {
        std::vector<int> cells{ start }, front{ start };
        C.lakeOf[(size_t)start] = id;
        while ((int)cells.size() < count && !front.empty()) {
            const size_t fi = (size_t)(R() * (float)front.size()) % front.size();
            const int f = front[fi];
            std::vector<int> opts;
            for (int o : C.nb[(size_t)f]) {
                if (C.lakeOf[(size_t)o] >= 0 || offLimits(o)) continue;
                bool other = false;
                for (int q : C.nb[(size_t)o]) other = other || (C.lakeOf[(size_t)q] >= 0 && C.lakeOf[(size_t)q] != id);
                if (!other) opts.push_back(o);
            }
            if (opts.empty()) { front.erase(front.begin() + (long)fi); continue; }
            const int o = opts[(size_t)(R() * (float)opts.size()) % opts.size()];
            C.lakeOf[(size_t)o] = id; cells.push_back(o); front.push_back(o);
        }
        return cells;
    };
    const float W = (float)WORLD;
    const bool corner = R() < 0.5f;                 // which pair of corners
    const glm::vec2 st = corner ? glm::vec2(W * 0.17f, W * 0.83f) : glm::vec2(W * 0.17f, W * 0.17f);
    const glm::vec2 bg = corner ? glm::vec2(W * 0.83f, W * 0.17f) : glm::vec2(W * 0.83f, W * 0.83f);
    auto addLake = [&](const char* key, const char* name, int start, int count) {
        Lake L; L.key = key; L.name = name;
        const int id = (int)C.lakes.size();
        C.lakes.push_back(L);
        C.lakes.back().cells = grow(start, count, id);
    };
    addLake("starter", "Starter lake", nearest(st.x, st.y), 3);
    addLake("big", "Big lake", nearest(bg.x, bg.y), P.bigLake);
    {   // the mystery lake: one of the two corners left, inside the Hollow two sections deep
        const glm::vec2 rest[2] = { corner ? glm::vec2(W * 0.17f, W * 0.17f) : glm::vec2(W * 0.83f, W * 0.17f),
                                    corner ? glm::vec2(W * 0.83f, W * 0.83f) : glm::vec2(W * 0.17f, W * 0.83f) };
        const glm::vec2 mc = rest[R() < 0.5f ? 0 : 1];
        addLake("mystery", "Mystery lake", nearest(mc.x, mc.y), 3);
    }
    std::vector<int> mDist((size_t)NS, -1);
    {
        std::vector<int> q(C.lakes[Chart::MYST].cells);
        for (int c : q) mDist[(size_t)c] = 0;
        for (size_t i = 0; i < q.size(); i++)
            for (int o : C.nb[(size_t)q[i]]) if (mDist[(size_t)o] < 0) { mDist[(size_t)o] = mDist[(size_t)q[i]] + 1; q.push_back(o); }
        for (int c = 0; c < NS; c++)
            if (mDist[(size_t)c] >= 1 && mDist[(size_t)c] <= 2 && !C.fixed[(size_t)c] && C.lakeOf[(size_t)c] < 0) C.mystic[(size_t)c] = 1;
    }
    for (int t = 0, made = 0; made < 3 && t < 1200; t++) {
        const int c = (int)(R() * (float)NS) % NS;
        const glm::vec2 s = C.sites[(size_t)c];
        if (C.lakeOf[(size_t)c] >= 0 || offLimits(c) || nearLake(c)) continue;
        const float apart = W * 0.24f * (1.0f - 0.7f * std::min(1.0f, t / 1000.0f));   // (spread out; closer if room is short)
        bool spread = true;
        for (const Lake& L : C.lakes) spread = spread && glm::length(C.sites[(size_t)L.cells[0]] - s) > apart;
        if (!spread) continue;
        if (mDist[(size_t)c] >= 0 && mDist[(size_t)c] < (t < 800 ? 5 : 3)) continue;   // (well clear of the Hollow)
        const std::string key = "lake" + std::to_string(made + 1);
        addLake(key.c_str(), key.c_str(), c, 1 + (int)(R() * 3.0f) % 3);
        made++;
    }
    // ── water: a lake section's samples, the shore pulled in from where it meets dry ground ──
    C.water.assign((size_t)GG, 0); C.shore.assign((size_t)GG, 0);
    for (int k = 0; k < GG; k++) {
        const int L = C.lakeOf[(size_t)C.cellOf[(size_t)k]];
        if (L < 0) continue;
        const bool same = C.lakeOf[(size_t)C.second[(size_t)k]] == L;
        const float inset = same ? -1.0f : SAMPLE * 1.2f + (0.5f + 0.5f * Ns.fbm((k % G) / 9.0f, (k / G) / 9.0f, 3)) * S * 0.22f;
        if (C.gap[(size_t)k] > inset) C.water[(size_t)k] = 1;
        else if (C.gap[(size_t)k] > inset - SAMPLE * 1.4f) C.shore[(size_t)k] = 1;
    }
    for (int pass = 0; pass < 3; pass++)        // (slivers of shore inside a lake, where its sections meet a dry one: water)
        for (int k = G; k < GG - G; k++)
            if (C.shore[(size_t)k] && C.water[(size_t)k - 1] + C.water[(size_t)k + 1] + C.water[(size_t)(k - G)] + C.water[(size_t)(k + G)] >= 3) {
                C.shore[(size_t)k] = 0; C.water[(size_t)k] = 1;
            }
    for (size_t li = 0; li < C.lakes.size(); li++) {
        double sx = 0, sy = 0; int c = 0;
        for (int k = 0; k < GG; k++)
            if (C.water[(size_t)k] && C.lakeOf[(size_t)C.cellOf[(size_t)k]] == (int)li) { sx += k % G; sy += k / G; c++; }
        C.lakes[li].cx = (float)(sx / std::max(1, c)); C.lakes[li].cy = (float)(sy / std::max(1, c)); C.lakes[li].area = c;
    }
    auto isMountain = [&](int k) { return C.fixed[(size_t)C.cellOf[(size_t)k]] == MOUNTAIN; };
    // the ground the roads see (the generator's own rule, near enough: rolling, 16 voxels)
    auto groundAt = [&](int k) { return 16.0f * C.rough[(size_t)k]; };
    // ── A* over the samples, 16 directions ──
    static const int DIR[16][2] = { {1,0},{0,1},{-1,0},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1},{2,1},{1,2},{-1,2},{-2,1},{-2,-1},{-1,-2},{1,-2},{2,-1} };
    auto astar = [&](int s, int g) {
        std::vector<float> cost((size_t)GG, 1e30f);
        std::vector<int> from((size_t)GG, -1);
        std::vector<uint8_t> done((size_t)GG, 0);
        using QE = std::pair<float, int>;
        std::priority_queue<QE, std::vector<QE>, std::greater<QE>> open;
        const int gx = g % G, gy = g / G;
        auto h = [&](int k) { return std::hypot((float)(k % G - gx), (float)(k / G - gy)); };
        cost[(size_t)s] = 0; open.push({ h(s), s });
        while (!open.empty()) {
            const int k = open.top().second; open.pop();
            if (done[(size_t)k]) continue;
            done[(size_t)k] = 1;
            if (k == g) break;
            const int x = k % G, y = k / G;
            for (const auto& d : DIR) {
                const int X = x + d[0], Y = y + d[1];
                if (X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1) continue;
                const int m = Y * G + X;
                if (done[(size_t)m] || C.water[(size_t)m] || isMountain(m)) continue;
                if (std::abs(d[0]) + std::abs(d[1]) == 3 && C.water[(size_t)((y + d[1] / 2) * G + x + d[0] / 2)]) continue;
                const float len = std::hypot((float)d[0], (float)d[1]);
                const float steep = std::fabs(groundAt(m) - groundAt(k)) / (len * SAMPLE);
                const float c = len * (1.0f + (steep * 6.0f) * (steep * 6.0f)) + (C.shore[(size_t)m] ? 0.6f : 0.0f);
                if (cost[(size_t)k] + c < cost[(size_t)m]) { cost[(size_t)m] = cost[(size_t)k] + c; from[(size_t)m] = k; open.push({ cost[(size_t)m] + h(m), m }); }
            }
        }
        std::vector<glm::vec2> out;
        if (from[(size_t)g] < 0 && s != g) return out;
        for (int k = g; k >= 0; k = from[(size_t)k]) out.push_back(glm::vec2((float)(k % G), (float)(k / G)));
        std::reverse(out.begin(), out.end());
        return out;
    };
    auto shoreStart = [&](int L, float tx, float ty) {
        int best = -1; float bd = 1e18f;
        for (int k = G; k < GG - G; k++) {
            if (C.water[(size_t)k] || C.lakeOf[(size_t)C.cellOf[(size_t)k]] != L) continue;
            if (!(C.water[(size_t)k - 1] || C.water[(size_t)k + 1] || C.water[(size_t)(k - G)] || C.water[(size_t)(k + G)])) continue;
            const float d = (k % G - tx) * (k % G - tx) + (k / G - ty) * (k / G - ty);
            if (d < bd) { bd = d; best = k; }
        }
        return best;
    };
    // ── the links: a spanning tree of the lakes (the mystery lake left out), one more, then its one road ──
    struct Edge { float d; int a, b; };
    std::vector<Edge> edges, links;
    const int NL = (int)C.lakes.size();
    for (int a = 0; a < NL; a++) for (int b = a + 1; b < NL; b++)
        if (a != Chart::MYST && b != Chart::MYST)
            edges.push_back({ std::hypot(C.lakes[(size_t)a].cx - C.lakes[(size_t)b].cx, C.lakes[(size_t)a].cy - C.lakes[(size_t)b].cy), a, b });
    std::sort(edges.begin(), edges.end(), [](const Edge& p, const Edge& q) { return p.d < q.d; });
    {
        std::vector<int> in{ 0 };
        auto has = [&](int x) { return std::find(in.begin(), in.end(), x) != in.end(); };
        std::vector<uint8_t> used(edges.size(), 0);
        while ((int)in.size() < NL - 1) {
            size_t e = 0;
            for (; e < edges.size(); e++) if (!used[e] && has(edges[e].a) != has(edges[e].b)) break;
            if (e == edges.size()) break;
            used[e] = 1; links.push_back(edges[e]); in.push_back(has(edges[e].a) ? edges[e].b : edges[e].a);
        }
        for (size_t e = 0; e < edges.size(); e++) if (!used[e]) { links.push_back(edges[e]); break; }
        Edge best{ 1e30f, Chart::MYST, -1 };
        for (int i = 0; i < NL; i++) {
            if (i == Chart::MYST) continue;
            const float d = std::hypot(C.lakes[(size_t)i].cx - C.lakes[Chart::MYST].cx, C.lakes[(size_t)i].cy - C.lakes[Chart::MYST].cy);
            if (d < best.d) best = { d, Chart::MYST, i };
        }
        if (best.b >= 0) links.push_back(best);
    }
    // ── ring roads: round each lake, RING out from its shore, smoothed ──
    const float ring = P.ring / SAMPLE;
    C.rings.assign((size_t)NL, {});
    for (int li = 0; li < NL && ring > 0; li++) {
        const Lake& L = C.lakes[(size_t)li];
        const int A = 240;
        std::vector<float> need((size_t)A);
        for (int a = 0; a < A; a++) {
            const float th = a / (float)A * 6.2831853f, dx = std::cos(th), dy = std::sin(th);
            float last = 0;
            for (float r = 0; r < G; r += 0.5f) {
                const int X = (int)std::lround(L.cx + dx * r), Y = (int)std::lround(L.cy + dy * r);
                if (X < 0 || Y < 0 || X >= G || Y >= G) break;
                const int k = Y * G + X;
                if ((C.water[(size_t)k] || C.shore[(size_t)k]) && C.lakeOf[(size_t)C.cellOf[(size_t)k]] == li) last = r;
            }
            need[(size_t)a] = last + ring;
        }
        std::vector<float> rad(need);
        for (int it = 0; it < 6; it++) {
            std::vector<float> nr((size_t)A);
            for (int a = 0; a < A; a++) {
                float s = 0; for (int w = -8; w <= 8; w++) s += rad[(size_t)((a + w + A) % A)];
                nr[(size_t)a] = std::max(need[(size_t)a], s / 17.0f);
            }
            rad.swap(nr);
        }
        std::vector<std::vector<glm::vec2>> segs(1);
        for (int a = 0; a <= A; a++) {
            const float th = (a % A) / (float)A * 6.2831853f, r = rad[(size_t)(a % A)];
            const float x = L.cx + std::cos(th) * r, y = L.cy + std::sin(th) * r;
            const int X = (int)std::lround(x), Y = (int)std::lround(y);
            const bool bad = X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1 || C.water[(size_t)(Y * G + X)] || isMountain(Y * G + X);
            if (bad) { if (!segs.back().empty()) segs.emplace_back(); }
            else segs.back().push_back(glm::vec2(x, y));
        }
        for (auto& s : segs) if (s.size() > 1) C.rings[(size_t)li].push_back(s);
    }
    auto ringNear = [&](int li, float tx, float ty) {
        int best = -1; float bd = 1e18f;
        for (const auto& s : C.rings[(size_t)li])
            for (const glm::vec2& p : s) {
                const float d = (p.x - tx) * (p.x - tx) + (p.y - ty) * (p.y - ty);
                if (d < bd) { bd = d; best = (int)std::lround(p.y) * G + (int)std::lround(p.x); }
            }
        return best;
    };
    auto endAt = [&](int li, float tx, float ty) { return C.rings[(size_t)li].empty() ? shoreStart(li, tx, ty) : ringNear(li, tx, ty); };
    for (const Edge& e : links) {
        Road r; r.a = e.a; r.b = e.b; r.mystery = e.a == Chart::MYST || e.b == Chart::MYST;
        const int s = endAt(e.a, C.lakes[(size_t)e.b].cx, C.lakes[(size_t)e.b].cy), g = endAt(e.b, C.lakes[(size_t)e.a].cx, C.lakes[(size_t)e.a].cy);
        if (s >= 0 && g >= 0) r.pts = astar(s, g);
        C.roads.push_back(r);
    }
    for (int li = 0; li < NL; li++)
        for (const auto& s : C.rings[(size_t)li]) { Road r; r.a = r.b = li; r.ring = true; r.pts = s; C.roads.push_back(r); }
    // where the roads run (their width), per sample
    C.road.assign((size_t)GG, 0);
    const float half = ROAD_HALF / SAMPLE;
    auto stamp = [&](const Road& r) {
        for (size_t q = 1; q < r.pts.size(); q++) {
            const glm::vec2 p0 = r.pts[q - 1], p1 = r.pts[q];
            const int steps = std::max(1, (int)std::ceil(glm::length(p1 - p0) * 2.0f));
            for (int t = 0; t <= steps; t++) {
                const glm::vec2 p = p0 + (p1 - p0) * ((float)t / (float)steps);
                const int rr = (int)std::ceil(half + 0.5f);
                for (int b = -rr; b <= rr; b++) for (int a = -rr; a <= rr; a++) {
                    const int X = (int)std::lround(p.x + a), Y = (int)std::lround(p.y + b);
                    if (X < 0 || Y < 0 || X >= G || Y >= G) continue;
                    if (std::hypot(X - p.x, Y - p.y) <= half + 0.5f && !C.water[(size_t)(Y * G + X)]) C.road[(size_t)(Y * G + X)] = 1;
                }
            }
        }
    };
    for (const Road& r : C.roads) stamp(r);
    // ── kinds: plains by the roads and lakes, then outward towards maple ──
    C.kind.assign((size_t)NS, NONE);
    for (int c = 0; c < NS; c++)
        C.kind[(size_t)c] = C.lakeOf[(size_t)c] >= 0 ? LAKE : C.fixed[(size_t)c] ? C.fixed[(size_t)c] : C.mystic[(size_t)c] ? HOLLOW : NONE;
    std::vector<uint8_t> roadIn((size_t)NS, 0);
    for (int k = 0; k < GG; k++) if (C.road[(size_t)k]) roadIn[(size_t)C.cellOf[(size_t)k]] = 1;
    std::vector<int> dist((size_t)NS, -1), queue;
    for (int c = 0; c < NS; c++) {
        if (C.kind[(size_t)c]) continue;
        bool byLake = false;
        for (int o : C.nb[(size_t)c]) byLake = byLake || C.lakeOf[(size_t)o] >= 0;
        if (roadIn[(size_t)c] || byLake) { C.kind[(size_t)c] = PLAINS; dist[(size_t)c] = 0; queue.push_back(c); }
    }
    for (size_t q = 0; q < queue.size(); q++)
        for (int o : C.nb[(size_t)queue[q]])
            if (dist[(size_t)o] < 0 && !C.kind[(size_t)o]) { dist[(size_t)o] = dist[(size_t)queue[q]] + 1; queue.push_back(o); }
    for (int c : queue) {
        if (dist[(size_t)c] <= 0) continue;
        int fr = 0; for (int o : C.nb[(size_t)c]) fr += C.kind[(size_t)o] == MAPLE;
        const float frac = (float)fr / (float)std::max<size_t>(1, C.nb[(size_t)c].size());
        const float p = std::min(1.0f, (dist[(size_t)c] - 1) * (0.35f + P.pull * 0.5f) + frac * P.pull * 0.6f + 0.05f);
        C.kind[(size_t)c] = R() < p ? MAPLE : (dist[(size_t)c] == 1 || R() < 0.5f ? WOODS : MAPLE);
    }
    for (int c = 0; c < NS; c++) if (!C.kind[(size_t)c]) C.kind[(size_t)c] = MAPLE;
    // ── the start: on the starter lake's shore, towards the middle of the world ──
    C.start = shoreStart(0, G / 2.0f, G / 2.0f);
    // ── the portal: a plains section by the starter lake, a road to the nearest road ──
    {
        std::vector<int> pick;
        for (int pass = 0; pass < 2; pass++)
            for (int c = 0; c < NS; c++) {
                if (C.kind[(size_t)c] != PLAINS || (pass == 0) == (bool)roadIn[(size_t)c]) continue;
                bool by = false; for (int o : C.nb[(size_t)c]) by = by || C.lakeOf[(size_t)o] == 0;
                if (by) pick.push_back(c);
            }
        for (int c : pick) {
            const glm::vec2 s = C.sites[(size_t)c];
            const int i = std::clamp((int)(s.x / SAMPLE), 1, G - 2), j = std::clamp((int)(s.y / SAMPLE), 1, G - 2);
            int k = j * G + i;
            if (C.water[(size_t)k] || C.shore[(size_t)k] || C.cellOf[(size_t)k] != c) {
                float bd = 1e18f;
                for (int m = 0; m < GG; m++)
                    if (C.cellOf[(size_t)m] == c && !C.water[(size_t)m] && !C.shore[(size_t)m]) {
                        const float d = (float)((m % G - i) * (m % G - i) + (m / G - j) * (m / G - j));
                        if (d < bd) { bd = d; k = m; }
                    }
            }
            if (C.water[(size_t)k]) continue;
            C.portal = k; break;
        }
        if (C.portal >= 0 && !C.road[(size_t)C.portal]) {
            int g = -1; float bd = 1e18f;
            const int px = C.portal % G, py = C.portal / G;
            for (int m = 0; m < GG; m++)
                if (C.road[(size_t)m]) {
                    const float d = (float)((m % G - px) * (m % G - px) + (m / G - py) * (m / G - py));
                    if (d < bd) { bd = d; g = m; }
                }
            if (g >= 0) { Road r; r.a = r.b = 0; r.spur = true; r.pts = astar(C.portal, g); C.roads.push_back(r); stamp(r); }
        }
    }
    // ── distance by road from the starter lake; the other lakes numbered by it ──
    std::vector<float> dRoad((size_t)NL, 1e30f);
    std::vector<int> via((size_t)NL, -1);
    {
        std::vector<uint8_t> done((size_t)NL, 0);
        dRoad[0] = 0;
        for (;;) {
            int u = -1;
            for (int i = 0; i < NL; i++) if (!done[(size_t)i] && dRoad[(size_t)i] < 1e29f && (u < 0 || dRoad[(size_t)i] < dRoad[(size_t)u])) u = i;
            if (u < 0) break;
            done[(size_t)u] = 1;
            for (size_t ri = 0; ri < C.roads.size(); ri++) {
                const Road& r = C.roads[ri];
                if (r.ring || r.spur || r.pts.empty()) continue;
                const float L = r.length();
                if (r.a == u && dRoad[(size_t)u] + L < dRoad[(size_t)r.b]) { dRoad[(size_t)r.b] = dRoad[(size_t)u] + L; via[(size_t)r.b] = (int)ri; }
                if (r.b == u && dRoad[(size_t)u] + L < dRoad[(size_t)r.a]) { dRoad[(size_t)r.a] = dRoad[(size_t)u] + L; via[(size_t)r.a] = (int)ri; }
            }
        }
        for (int i = 0; i < NL; i++) C.lakes[(size_t)i].roadDist = dRoad[(size_t)i];
        std::vector<int> others;
        for (int i = Chart::MYST + 1; i < NL; i++) others.push_back(i);
        std::sort(others.begin(), others.end(), [&](int a, int b) { return dRoad[(size_t)a] < dRoad[(size_t)b]; });
        for (size_t i = 0; i < others.size(); i++) {
            C.lakes[(size_t)others[i]].key = "lake" + std::to_string(i + 1);
            C.lakes[(size_t)others[i]].name = "Lake " + std::to_string(i + 1);
        }
    }
    // ── landmarks 1-4: beside the four longest roads between lakes (not the mystery lake's) ──
    {
        std::vector<int> order;
        for (size_t ri = 0; ri < C.roads.size(); ri++) {
            const Road& r = C.roads[ri];
            if (!r.ring && !r.spur && !r.mystery && r.pts.size() > 8) order.push_back((int)ri);
        }
        std::sort(order.begin(), order.end(), [&](int a, int b) { return C.roads[(size_t)a].length() > C.roads[(size_t)b].length(); });
        if (order.size() > 4) order.resize(4);
        std::vector<int> used;
        for (int ri : order) {
            const Road& r = C.roads[(size_t)ri];
            const int mid = (int)r.pts.size() / 2;
            bool placed = false;
            for (int o = 0; o < mid && !placed; o++)
                for (int q : { mid + o, mid - o }) {
                    if (placed || q < 0 || q >= (int)r.pts.size()) continue;
                    const int x = (int)r.pts[(size_t)q].x, y = (int)r.pts[(size_t)q].y, c = C.cellOf[(size_t)(y * G + x)];
                    if (std::find(used.begin(), used.end(), c) != used.end() || C.lakeOf[(size_t)c] >= 0) continue;
                    int best = -1, bd = 1 << 30;
                    for (int b = -6; b <= 6; b++) for (int a = -6; a <= 6; a++) {
                        const int X = x + a, Y = y + b;
                        if (X < 3 || Y < 3 || X >= G - 3 || Y >= G - 3) continue;
                        const int k = Y * G + X;
                        if (C.cellOf[(size_t)k] != c || C.road[(size_t)k] || C.water[(size_t)k] || C.shore[(size_t)k]) continue;
                        bool close = false;
                        for (int m : { k - 1, k + 1, k - G, k + G, k - 2, k + 2, k - 2 * G, k + 2 * G }) close = close || C.road[(size_t)m];
                        if (close) continue;
                        if (a * a + b * b < bd) { bd = a * a + b * b; best = k; }
                    }
                    if (best < 0) continue;
                    used.push_back(c);
                    Landmark L; L.k = best; L.road = ri; L.q = q;
                    float toQ = 0; for (int i = 1; i <= q; i++) toQ += glm::length(r.pts[(size_t)i] - r.pts[(size_t)i - 1]) * SAMPLE;
                    L.roadDist = std::min(dRoad[(size_t)r.a] + toQ, dRoad[(size_t)r.b] + r.length() - toQ);
                    C.landmarks.push_back(L);
                    placed = true;
                }
        }
        std::sort(C.landmarks.begin(), C.landmarks.end(), [](const Landmark& p, const Landmark& q) { return p.roadDist < q.roadDist; });
    }
    // ── the ATV park: by landmark 1, a clear rectangle with its gate facing the road ──
    if (P.parkW > 0 && P.parkD > 0 && !C.landmarks.empty()) {
        const int k0 = C.landmarks[0].k, x0 = k0 % G, y0 = k0 / G;
        auto bad = [&](int k) {
            return C.road[(size_t)k] || C.water[(size_t)k] || C.shore[(size_t)k] || isMountain(k) || C.mystic[(size_t)C.cellOf[(size_t)k]] ||
                   C.kindAt(k) == MOUNTAIN || C.kindAt(k) == HOLLOW;
        };
        float best = 1e18f;
        for (int q = 0; q < 4; q++) {
            const int hw = (int)std::ceil(((q & 1) ? P.parkD : P.parkW) / 2.0f / SAMPLE), hd = (int)std::ceil(((q & 1) ? P.parkW : P.parkD) / 2.0f / SAMPLE);
            static const int OX[4] = { 0, -1, 0, 1 }, OY[4] = { 1, 0, -1, 0 };
            const int half = (q & 1) ? hw : hd;                  // samples from the middle to the gate side
            for (int b = -24; b <= 24; b++) for (int a = -24; a <= 24; a++) {
                const int cx = x0 + a, cy = y0 + b;
                if (cx - hw - 2 < 2 || cy - hd - 2 < 2 || cx + hw + 2 >= G - 2 || cy + hd + 2 >= G - 2) continue;
                // the gate must face a road within eight samples
                int roadK = -1, steps = 0;
                for (int t = half + 1; t <= half + 8 && roadK < 0; t++) {
                    const int k = (cy + OY[q] * t) * G + (cx + OX[q] * t);
                    if (C.road[(size_t)k]) { roadK = k; steps = t - half; }
                }
                if (roadK < 0) continue;
                const float score = (float)(steps * steps) * 40.0f + (float)(a * a + b * b);
                if (score >= best) continue;
                bool clear = true;
                for (int y = cy - hd - 1; y <= cy + hd && clear; y++)
                    for (int x = cx - hw - 1; x <= cx + hw && clear; x++) clear = !bad(y * G + x);
                if (C.portal >= 0) { const int px = C.portal % G, py = C.portal / G; if (std::abs(px - cx) <= hw + 4 && std::abs(py - cy) <= hd + 4) clear = false; }
                if (C.start >= 0) { const int sx = C.start % G, sy = C.start / G; if (std::abs(sx - cx) <= hw + 2 && std::abs(sy - cy) <= hd + 2) clear = false; }
                for (size_t li = 1; li < C.landmarks.size() && clear; li++) {
                    const int lx = C.landmarks[li].k % G, ly = C.landmarks[li].k / G;
                    if (std::abs(lx - cx) <= hw + 2 && std::abs(ly - cy) <= hd + 2) clear = false;
                }
                if (!clear) continue;
                best = score;
                Park& pk = C.park;
                pk.on = true; pk.q = q; pk.w = P.parkW; pk.d = P.parkD;
                pk.centre = glm::vec2((float)cx * SAMPLE, (float)cy * SAMPLE);   // (a sample's corner: the lot sits on whole samples)
                pk.gate = pk.toWorld(glm::vec2(P.parkW * 0.5f, (float)P.parkD));
                pk.road = Chart::world(roadK);
            }
        }
        if (C.park.on) C.landmarks[0].k = C.sampleOf((int)C.park.centre.x, (int)C.park.centre.y);
    }
    // the roads' sample points that join a ring (to keep things away from the junctions)
    std::vector<glm::vec2> joins;
    for (const Road& r : C.roads) if (!r.ring) for (size_t q = 0; q < r.pts.size(); q += 3) joins.push_back(r.pts[q]);
    auto farFrom = [&](const std::vector<glm::vec2>& pts, float X, float Y) {
        float sc = 1e18f; for (const glm::vec2& p : pts) sc = std::min(sc, (p.x - X) * (p.x - X) + (p.y - Y) * (p.y - Y)); return sc;
    };
    // ── landmark 5: just outside the big lake's ring road, farthest from where roads join it ──
    {
        int best = -1; float bs = -1;
        for (const auto& seg : C.rings.size() > 1 ? C.rings[1] : std::vector<std::vector<glm::vec2>>{})
            for (size_t q = 0; q < seg.size(); q += 2) {
                const glm::vec2 p = seg[q], u = p - glm::vec2(C.lakes[1].cx, C.lakes[1].cy);
                const float ul = std::max(1e-3f, glm::length(u));
                const int X = (int)std::lround(p.x + u.x / ul * 3), Y = (int)std::lround(p.y + u.y / ul * 3);
                if (X < 3 || Y < 3 || X >= G - 3 || Y >= G - 3) continue;
                const int k = Y * G + X;
                if (C.road[(size_t)k] || C.water[(size_t)k] || C.shore[(size_t)k] || isMountain(k) || C.kindAt(k) == HOLLOW) continue;
                bool close = false;
                for (int m : { k - 1, k + 1, k - G, k + G, k - 2, k + 2, k - 2 * G, k + 2 * G }) close = close || C.road[(size_t)m];
                if (close) continue;
                const float sc = farFrom(joins, (float)X, (float)Y);
                if (sc > bs) { bs = sc; best = k; }
            }
        if (best >= 0) { Landmark L; L.k = best; L.ring = true; L.roadDist = dRoad[1]; C.landmarks.push_back(L); }
    }
    // ── the fishing shack: on the starter lake's ring, lake side, not in the portal's section ──
    {
        std::vector<glm::vec2> away(joins);
        if (C.portal >= 0) away.push_back(glm::vec2((float)(C.portal % G), (float)(C.portal / G)));
        float bs = -1;
        for (const auto& seg : C.rings.empty() ? std::vector<std::vector<glm::vec2>>{} : C.rings[0])
            for (size_t q = 0; q < seg.size(); q += 2) {
                const glm::vec2 p = seg[q], u = glm::vec2(C.lakes[0].cx, C.lakes[0].cy) - p;
                const float ul = std::max(1e-3f, glm::length(u));
                for (float o : { 1.2f, 1.6f, 2.0f }) {
                    const int X = (int)std::lround(p.x + u.x / ul * o), Y = (int)std::lround(p.y + u.y / ul * o), k = Y * G + X;
                    if (C.road[(size_t)k] || C.water[(size_t)k] || (C.portal >= 0 && C.cellOf[(size_t)k] == C.cellOf[(size_t)C.portal])) continue;
                    if (C.park.on && C.park.contains(Chart::world(k), 48.0f)) continue;
                    const float sc = farFrom(away, (float)X, (float)Y);
                    if (sc > bs) { bs = sc; C.shack = k; }
                    break;
                }
            }
    }
    // ── bonfires: the start's, then each lake's beside the road you arrive on from the starter lake ──
    if (C.start >= 0) C.fires.push_back(C.start);
    {
        std::vector<int> taken;
        for (int k : { C.portal, C.shack }) if (k >= 0) taken.push_back(C.cellOf[(size_t)k]);
        for (const Landmark& L : C.landmarks) taken.push_back(C.cellOf[(size_t)L.k]);
        for (int li = 1; li < NL; li++) {
            if (via[(size_t)li] < 0) continue;
            const Road& r = C.roads[(size_t)via[(size_t)li]];
            if (r.pts.empty()) continue;
            const glm::vec2 j = r.b == li ? r.pts.back() : r.pts.front();
            int best = -1, bd = 1 << 30;
            for (int b = -8; b <= 8; b++) for (int a = -8; a <= 8; a++) {
                const int X = (int)j.x + a, Y = (int)j.y + b;
                if (X < 2 || Y < 2 || X >= G - 2 || Y >= G - 2) continue;
                const int k = Y * G + X;
                if (C.road[(size_t)k] || C.water[(size_t)k] || isMountain(k) ||
                    std::find(taken.begin(), taken.end(), C.cellOf[(size_t)k]) != taken.end()) continue;
                if (C.road[(size_t)k - 1] || C.road[(size_t)k + 1] || C.road[(size_t)(k - G)] || C.road[(size_t)(k + G)]) continue;
                if (C.park.on && C.park.contains(Chart::world(k), 48.0f)) continue;
                const int d = a * a + b * b;
                if (d < 4) continue;
                if (d < bd) { bd = d; best = k; }
            }
            if (best >= 0) C.fires.push_back(best);
        }
    }
    return C;
}

} // namespace slice
