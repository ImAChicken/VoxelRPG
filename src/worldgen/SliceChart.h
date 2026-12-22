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
    int extent = MAP_CHUNKS;                        // chunks: the island's square in the middle (Vertical Slice 3: less than the map)
    float lakeDeep = 0.0f;                          // (Slice 3) how far down the lakes go past wading depth
    bool thinBeach = false;                         // (Slice 3) sand along the water only, no beach sections but the spawn's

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

Chart build(const Params& P);

} // namespace slice
