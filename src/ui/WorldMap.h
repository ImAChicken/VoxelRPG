#pragma once
#include "../chunk/TerrainGenerator.h"
#include "../worldgen/SliceGenerator.h"
#include "../worldgen/ValleyGenerator.h"
#include "../worldgen/StarterGenerator.h"
#include "../worldgen/IslandChart.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <glm/glm.hpp>

// ══════════════════════════════════════════════════════════
// WorldMap — a world from above, for the in-game map (ui/MapScreen.h)
// ══════════════════════════════════════════════════════════
// The New World screen's previews (ui/MainMenuScreen.h) made from the
// world's own generator: the Vertical Slice and the River Valley from
// their charts, the starter island from its preview; any other world
// sampled column by column (its biomes' colours, its water, shaded by
// height). With the places a player looks for marked, and the slice's
// lakes named. (Claude, 2026-12-08; Eddie: "We should use our world
// generator preview maps as a base. They may be good enough as it is")
namespace worldmap {

struct Mark {
    glm::vec2 at{ 0.0f };               // world x, z
    float col[4] = { 255, 255, 255, 255 };
    std::string label;                  // "" none
    float r = 4.0f;                     // half its size (pixels)
};
struct Label { glm::vec2 at{ 0.0f }; std::string text; };
// One way to colour the map (Eddie, 2026-12-09: altitude, water, biomes; "for worlds with simpler features the map
// can have substitutes", so the slice's water layer is its lakes' depth: it has no rivers). The places and the
// lakes' names are drawn over every layer. No wind layer: the wind is one over the world (render/Wind.h).
struct Key { uint32_t col = 0; std::string text; };       // a swatch under the map
struct Arrow { glm::vec2 at{ 0.0f }, dir{ 0.0f }; };     // world x, z; the way (length 0..1: how fast)
struct Layer {
    std::string name;
    int n = 0;                          // n x n (0: the Map's own cols)
    std::vector<uint32_t> cols;         // n x n, as Map::cols ("" none: the Map's own)
    std::string legend;
    std::vector<Key> keys;
    std::vector<Arrow> arrows;
};
struct Map {
    std::string title;
    int n = 0;                          // n x n colours (0xRRGGBB), row by row (z), north up
    std::vector<uint32_t> cols;
    glm::vec2 lo{ 0.0f };               // the world x, z at the map's top left
    float size = 1.0f;                  // world voxels across it
    std::vector<Mark> marks;
    std::vector<Label> labels;
    std::string legend;                 // a line under it
    std::vector<Layer> layers;          // [0] the places (cols, legend), then altitude, biomes, forest, water
    bool ok() const { return n > 0 && !cols.empty(); }
    glm::vec2 toMap(glm::vec2 world) const { return (world - lo) / size; }   // 0..1
};

inline uint32_t rgb(float r, float g, float b) {
    return ((uint32_t)std::clamp(r, 0.0f, 255.0f) << 16) | ((uint32_t)std::clamp(g, 0.0f, 255.0f) << 8) | (uint32_t)std::clamp(b, 0.0f, 255.0f);
}
inline uint32_t shade(uint32_t c, float s) { return rgb(((c >> 16) & 255) * s, ((c >> 8) & 255) * s, (c & 255) * s); }
inline void setCol(float out[4], uint32_t c) { out[0] = (float)((c >> 16) & 255); out[1] = (float)((c >> 8) & 255); out[2] = (float)(c & 255); out[3] = 255; }

// ── The layers, from the generator's own columns ──────────
// What a column gives the map: its ground, its water's top (<= ground: none), its biome's colour and name,
// how wooded it is around (0..1), its water's flow (x, z; 0..1)
struct Sample { int ground = 0, water = 0; uint32_t biome = 0x96c460; const char* biomeName = ""; float forest = 0.0f; glm::vec2 flow{ 0.0f }; };

inline uint32_t mix(uint32_t a, uint32_t b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto ch = [&](int sh) { return (float)((a >> sh) & 255) * (1.0f - t) + (float)((b >> sh) & 255) * t; };
    return rgb(ch(16), ch(8), ch(0));
}
// a ramp through several colours (t 0..1)
inline uint32_t ramp(const std::vector<uint32_t>& stops, float t) {
    t = std::clamp(t, 0.0f, 1.0f) * (float)(stops.size() - 1);
    const int i = std::min((int)t, (int)stops.size() - 2);
    return mix(stops[(size_t)i], stops[(size_t)i + 1], t - (float)i);
}

// Altitude, Biomes, Forest, Water over the map's square (N x N samples of 'at', which takes world x, z).
// 'water' may be set by the caller after (the valley stamps its river in).
template <class F>
inline void addLayers(Map& m, int N, F&& at) {
    std::vector<Sample> S((size_t)N * N);
    const float step = m.size / (float)N;
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++)
        S[(size_t)(j * N + i)] = at((int)(m.lo.x + (i + 0.5f) * step), (int)(m.lo.y + (j + 0.5f) * step));
    auto wet = [&](const Sample& c) { return c.water > c.ground; };
    int lo = 1 << 30, hi = -(1 << 30);
    for (const Sample& c : S) if (!wet(c) && c.ground > 0) { lo = std::min(lo, c.ground); hi = std::max(hi, c.ground); }
    if (lo > hi) { lo = 0; hi = 1; }
    auto h = [&](int i, int j) { i = std::clamp(i, 0, N - 1); j = std::clamp(j, 0, N - 1); return (float)S[(size_t)(j * N + i)].ground; };
    auto relief = [&](int i, int j, float k) { return std::clamp(1.0f + (h(i - 1, j - 1) - h(i + 1, j + 1)) / step * k, 0.6f, 1.35f); };

    Layer alt; alt.name = "Altitude"; alt.cols.resize(S.size()); alt.n = N;
    Layer bio; bio.name = "Biomes"; bio.cols.resize(S.size()); bio.n = N;
    Layer forest; forest.name = "Forest"; forest.cols.resize(S.size()); forest.n = N;
    Layer water; water.name = "Water"; water.cols.resize(S.size()); water.n = N;
    const std::vector<uint32_t> HYPS = { 0x5a9a4c, 0x9ab85a, 0xd8c87a, 0xb08a5a, 0x8a7a70, 0xf4f4f4 };
    const float span = (float)std::max(1, hi - lo);
    const int contour = span > 400 ? 64 : span > 120 ? 32 : 16;          // voxels between contour lines
    int deepest = 1;
    for (const Sample& c : S) if (wet(c)) deepest = std::max(deepest, c.water - c.ground);
    // the altitude ramp by how much of the land is lower (half), and by height (half): a rim of mountains doesn't
    // leave the rest of the map one colour
    std::vector<int> sorted;
    for (const Sample& c : S) if (!wet(c) && c.ground > 0) sorted.push_back(c.ground);
    std::sort(sorted.begin(), sorted.end());
    auto rank = [&](int g) {
        if (sorted.empty()) return 0.0f;
        return (float)(std::lower_bound(sorted.begin(), sorted.end(), g) - sorted.begin()) / (float)sorted.size();
    };
    std::vector<std::pair<uint32_t, std::string>> seen;
    bool moving = false;
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        const size_t k = (size_t)(j * N + i);
        const Sample& c = S[k];
        const bool w = wet(c);
        const float depth = w ? (float)(c.water - c.ground) / (float)deepest : 0.0f;
        const uint32_t sea = mix(0x8cc4e8, 0x1c4c8c, std::sqrt(depth));
        // altitude: a ramp low to high, shaded, contour lines
        uint32_t a = w ? mix(0x9cb4c8, 0x5c7488, depth) : shade(ramp(HYPS, 0.5f * rank(c.ground) + 0.5f * ((float)c.ground - lo) / span), relief(i, j, 1.2f));
        if (!w && i + 1 < N && j + 1 < N && ((int)h(i, j) / contour != (int)h(i + 1, j) / contour || (int)h(i, j) / contour != (int)h(i, j + 1) / contour))
            a = shade(a, 0.72f);
        alt.cols[k] = a;
        // biomes: flat colours
        bio.cols[k] = w ? 0x3c78c8 : c.biome;
        if (!w && c.biomeName && *c.biomeName && std::none_of(seen.begin(), seen.end(), [&](auto& p) { return p.second == c.biomeName; }))
            seen.push_back({ c.biome, c.biomeName });
        // forest: open ground pale, woods dark green
        forest.cols[k] = w ? 0x7c9cbc : shade(mix(0xe2d8a8, 0x1e5a2a, c.forest), relief(i, j, 0.6f));
        // water: still water by depth, running water by its speed, the land grey
        const float run = glm::length(c.flow);
        if (w && run > 0.02f) { water.cols[k] = mix(0x48a8e8, 0x14e0f0, run); moving = true; }
        else water.cols[k] = w ? sea : shade(mix(0xb4b2a8, 0xc8c6bc, rank(c.ground)), relief(i, j, 0.5f));      // (the land quiet: grey, a little relief)
    }
    alt.legend = "low to high: lines every " + std::to_string(contour) + " voxels (" + std::to_string(contour / 3) + " ft)";
    alt.keys = { { HYPS[0], std::to_string(lo / 3) + " ft" }, { HYPS[2], "" }, { HYPS[4], "" }, { HYPS[5], std::to_string(hi / 3) + " ft" } };
    std::sort(seen.begin(), seen.end(), [](auto& a, auto& b) { return a.second < b.second; });
    for (auto& [c, n] : seen) bio.keys.push_back({ c, n });
    bio.keys.push_back({ 0x3c78c8, "Water" });
    forest.keys = { { 0xe2d8a8, "open" }, { mix(0xe2d8a8, 0x1e5a2a, 0.5f), "" }, { 0x1e5a2a, "deep woods" } };
    water.keys = { { 0x8cc4e8, "shallow" }, { 0x1c4c8c, "deep (" + std::to_string(deepest / 3) + " ft)" } };
    if (moving) {
        water.keys.push_back({ 0x48a8e8, "running" });
        water.keys.push_back({ 0x14e0f0, "fast" });
        // arrows the way it runs, on a coarse grid
        const int A = std::max(2, N / 28);
        for (int j = A / 2; j < N; j += A) for (int i = A / 2; i < N; i += A) {
            const Sample& c = S[(size_t)(j * N + i)];
            if (wet(c) && glm::length(c.flow) > 0.05f)
                water.arrows.push_back({ m.lo + glm::vec2((i + 0.5f) * step, (j + 0.5f) * step), c.flow });
        }
        water.legend = "arrows: the way it runs";
    }
    Layer places; places.name = "Places"; places.legend = m.legend;
    m.layers = { places, alt, bio, forest, water };
}
// The generator's column as a Sample (its biome from island::Biome, the generator's forest and flow)
inline Sample sampleOf(const TerrainGenerator& g, int x, int z) {
    const TerrainColumn c = g.column(x, z);
    Sample s;
    s.ground = c.ground; s.water = c.waterLevel;
    if (c.eco < island::BIOME_COUNT) { s.biome = island::biomeInfo(c.eco).color; s.biomeName = island::biomeInfo(c.eco).name; }
    s.forest = g.forestCover(x, z);
    s.flow = s.water > s.ground ? g.flowAt(x, z) : glm::vec2(0.0f);
    return s;
}
constexpr int LAYER_N = 128;            // samples a side for the layers (a column each: about a second for a valley)

// ── Vertical Slice 2: its chart coloured by biome (worldgen/SliceChart2.h) ──
// S x S colours (every G / S samples): the sea by depth, lakes, rivers, cliffs dark,
// roads and trails, the rest its section's biome shaded by the ground's relief, the
// sections' edges a shade darker. The New World preview draws the same
std::vector<uint32_t> slice2Colours(const slice::Chart& C, int S);
// The square of the chart its map shows (samples: the corner, the side): all of it, or a smaller island (Slice 3) and
// the sea near it
inline void slice2View(const slice::Chart& C, int& from, int& span) {
    span = std::min(slice::G, (C.extent + 8) * 128 / slice::SAMPLE);
    from = (slice::G - span) / 2;
}
Map slice2Map(const SliceGenerator& g);

// ── The Vertical Slice: its chart, as the New World preview draws it ──
Map slice(const SliceGenerator& g);

// ── The River Valley: its chart, its river and streams, its falls ──
Map valleyMap(const ValleyGenerator& g, float worldVox);

// ── The starter island: its own preview ──
Map starter(const StarterGenerator& g);

// ── Anything else: the generator's columns, N x N over the world ──
Map sampled(const TerrainGenerator& g, float worldVox, const std::string& title, int N = 160);

// The map for a world: by its generator's kind (worldVox: the world's width in voxels)
inline Map forWorld(const TerrainGenerator& g, float worldVox, const std::string& title) {
    if (const auto* s = dynamic_cast<const SliceGenerator*>(&g)) return slice(*s);
    if (const auto* v = dynamic_cast<const ValleyGenerator*>(&g)) return valleyMap(*v, worldVox);
    if (const auto* st = dynamic_cast<const StarterGenerator*>(&g)) return starter(*st);
    return sampled(g, worldVox, title);
}

} // namespace worldmap
