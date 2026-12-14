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
inline std::vector<uint32_t> slice2Colours(const slice::Chart& C, int S) {
    const int G = slice::G, st = std::max(1, G / S);
    std::vector<uint32_t> out((size_t)S * S, 0);
    if (C.height.empty()) return out;
    std::vector<uint8_t> river((size_t)G * G, 0);
    for (const slice::Chart::River& r : C.rivers)
        for (const glm::vec2& p : r.pts) {
            const int k = (int)p.y * G + (int)p.x;
            if (!C.water[(size_t)k]) river[(size_t)k] = 1;
        }
    auto H = [&](int x, int y) { x = std::clamp(x, 0, G - 1); y = std::clamp(y, 0, G - 1); return C.height[(size_t)(y * G + x)]; };
    for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
        const int x = i * st, y = j * st, k = y * G + x;
        bool riv = false;
        for (int b = 0; b < st && !riv; b++) for (int a = 0; a < st && !riv; a++) riv = river[(size_t)((y + b) * G + x + a)];
        uint32_t c;
        if (C.sea[(size_t)k]) c = mix(0x3c82c8, 0x163e70, std::clamp((C.seaY - C.height[(size_t)k]) / 34.0f, 0.0f, 1.0f));
        else if (C.water[(size_t)k]) c = 0x347cbe;
        else if (riv) c = 0x60beff;
        else if (C.road[(size_t)k]) c = 0xf2deaa;
        else if (C.trail[(size_t)k]) c = 0xd6aa78;
        else if (C.cliff[(size_t)k]) c = 0x2a2a2a;
        else {
            c = island::biomeInfo(C.biome[(size_t)C.cellOf[(size_t)k]]).color;
            c = shade(c, std::clamp(1.0f + (H(x - st, y - st) - H(x + st, y + st)) / (float)(st * slice::SAMPLE) * 0.9f, 0.62f, 1.32f));
            if (i < S - 1 && j < S - 1 && (C.cellOf[(size_t)k] != C.cellOf[(size_t)k + st] || C.cellOf[(size_t)k] != C.cellOf[(size_t)(k + st * G)]))
                c = shade(c, 0.85f);
        }
        out[(size_t)(j * S + i)] = c;
    }
    return out;
}
inline Map slice2Map(const SliceGenerator& g) {
    const slice::Chart& C = g.map();
    const int G = slice::G, S = G / 2;
    Map m;
    m.title = "Vertical Slice 2";
    m.n = S; m.cols = slice2Colours(C, S);
    m.lo = glm::vec2(0.0f); m.size = (float)(G * slice::SAMPLE);
    auto mark = [&](int k, uint32_t c, const std::string& label, float r = 4.0f) {
        if (k < 0) return;
        Mark mk; mk.at = slice::Chart::world(k); setCol(mk.col, c); mk.label = label; mk.r = r;
        m.marks.push_back(mk);
    };
    for (int f : C.fires) mark(f, 0xff9a1f, "", 3.5f);
    for (size_t i = 0; i < C.landmarks.size(); i++)
        mark(C.landmarks[i].k, 0xffd23f, i == 0 && C.park.on ? std::string("ATV park")
                                         : (int)i + 1 == SliceGenerator::TOWER_LANDMARK ? std::string("Bandit tower") : "Landmark " + std::to_string(i + 1), 4.5f);
    mark(C.rare, 0xff5cf0, "Glimmer meadow", 4.5f);
    mark(C.shack, 0xffffff, "Fishing shack");
    if (g.glimmerStart()) { mark(C.glimmer, 0x7cf2e0, "Gate home", 5.0f); mark(C.portal, 0x7cf2e0, "Portal pad", 3.5f); }
    else mark(C.portal, 0x7cf2e0, "Gate home", 5.0f);
    for (const slice::Lake& L : C.lakes) if (L.area) m.labels.push_back({ slice::Chart::world(glm::vec2(L.cx, L.cy)), L.name });
    m.legend = "cyan: gate   white: fishing shack   orange: bonfires   yellow: landmarks   pink: Glimmer meadow";
    addLayers(m, LAYER_N, [&](int x, int z) { return sampleOf(g, x, z); });
    return m;
}

// ── The Vertical Slice: its chart, as the New World preview draws it ──
inline Map slice(const SliceGenerator& g) {
    if (g.second()) return slice2Map(g);
    const slice::Chart& C = g.map();
    const int G = slice::G, S = G / 2;
    Map m;
    m.title = "Vertical Slice";
    m.n = S; m.cols.assign((size_t)S * S, 0);
    m.lo = glm::vec2(0.0f); m.size = (float)(G * slice::SAMPLE);
    for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
        const int k = (j * 2) * G + i * 2;
        uint32_t c = 0;
        if (C.water[(size_t)k]) c = 0x347cbe;
        else if (C.road[(size_t)k]) c = 0xf2deaa;
        else if (C.shore[(size_t)k]) c = 0xd6c48c;
        else switch (C.kindAt(k)) {
            case slice::MOUNTAIN: c = 0x8a8480; break;
            case slice::MAPLE:    c = 0xb0482c; break;
            case slice::PLAINS:   c = 0x96c460; break;
            case slice::WOODS:    c = 0xbabe5c; break;
            case slice::HOLLOW:   c = 0x9268c4; break;
            default:              c = 0x96c460; break;
        }
        if (!C.water[(size_t)k] && i < S - 1 && j < S - 1 && (C.cellOf[(size_t)k] != C.cellOf[(size_t)k + 2] || C.cellOf[(size_t)k] != C.cellOf[(size_t)(k + 2 * G)]))
            c = shade(c, 0.8f);                        // (the sections' edges a shade darker)
        m.cols[(size_t)(j * S + i)] = c;
    }
    auto mark = [&](int k, uint32_t c, const std::string& label, float r = 4.0f) {
        if (k < 0) return;
        Mark mk; mk.at = slice::Chart::world(k); setCol(mk.col, c); mk.label = label; mk.r = r;
        m.marks.push_back(mk);
    };
    for (int f : C.fires) mark(f, 0xff9a1f, "", 3.5f);
    for (size_t i = 0; i < C.landmarks.size(); i++)
        mark(C.landmarks[i].k, 0xffd23f, i == 0 && C.park.on ? std::string("ATV park")
                                         : (int)i + 1 == SliceGenerator::TOWER_LANDMARK ? std::string("Bandit tower") : "Landmark " + std::to_string(i + 1), 4.5f);
    mark(C.shack, 0xffffff, "Fishing shack");
    mark(C.portal, 0x7cf2e0, "Gate home", 5.0f);
    for (const slice::Lake& L : C.lakes) m.labels.push_back({ slice::Chart::world(glm::vec2(L.cx, L.cy)), L.name });
    m.legend = "cyan: gate   white: fishing shack   orange: bonfires   yellow: landmarks";
    addLayers(m, LAYER_N, [&](int x, int z) {
        Sample s = sampleOf(g, x, z);
        const int ci = std::clamp(x / slice::SAMPLE, 0, G - 1), cj = std::clamp(z / slice::SAMPLE, 0, G - 1);
        switch (C.kindAt(cj * G + ci)) {
            case slice::MOUNTAIN: s.biome = 0x8a8480; s.biomeName = "Mountains"; break;
            case slice::MAPLE:    s.biome = 0xb0482c; s.biomeName = "Maple forest"; break;
            case slice::WOODS:    s.biome = 0xbabe5c; s.biomeName = "Woods"; break;
            case slice::HOLLOW:   s.biome = 0x9268c4; s.biomeName = "The Hollow"; break;
            default:              s.biome = 0x96c460; s.biomeName = "Plains"; break;
        }
        return s;
    });
    return m;
}

// ── The River Valley: its chart, its river and streams, its falls ──
inline Map valleyMap(const ValleyGenerator& g, float worldVox) {
    const valley::Chart& C = g.map();
    const int G = valley::Chart::G, S = G / 2;
    static const uint32_t COL[valley::BIOMES] = { 0x3c78c8, 0xeef2f6, 0x8a8a86, 0x9a8a5a, 0x2f6a3e, 0x3e7a34,
                                                  0x8fbf5a, 0xa6cc62, 0xb8a868, 0x6a8a5a, 0xd8cc94 };
    Map m;
    m.title = "River Valley";
    m.n = S; m.cols.assign((size_t)S * S, 0);
    m.lo = glm::vec2(0.0f); m.size = worldVox;
    for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
        const int x2 = i * 2, y2 = j * 2, k = y2 * G + x2;
        const bool still = C.lake[(size_t)k] || (!C.pond.empty() && C.pond[(size_t)k] >= 0);
        uint32_t c = still ? COL[valley::LAKE] : COL[C.biomeAt(k)];
        auto el = [&](int a, int b) { a = std::clamp(a, 0, G - 1); b = std::clamp(b, 0, G - 1); return C.H[(size_t)(b * G + a)]; };
        const float s = still ? 1.0f : std::clamp(1.0f + (el(x2 - 2, y2 - 2) - el(x2 + 2, y2 + 2)) * 6.0f, 0.6f, 1.35f);
        m.cols[(size_t)(j * S + i)] = shade(c, s);
    }
    // the river and its streams, stamped in (chart samples: half a map cell each)
    auto line = [&](const valley::Line& L, float widen) {
        for (size_t n = 0; n < L.pts.size(); n++) {
            const float r = std::max(0.5f, L.width[n] * widen) * 0.5f;
            const glm::vec2 p = L.pts[n] * 0.5f;
            for (int dy = (int)std::floor(p.y - r); dy <= (int)std::ceil(p.y + r); dy++)
                for (int dx = (int)std::floor(p.x - r); dx <= (int)std::ceil(p.x + r); dx++)
                    if (dx >= 0 && dy >= 0 && dx < S && dy < S && glm::length(glm::vec2((float)dx + 0.5f, (float)dy + 0.5f) - p) <= r + 0.5f)
                        m.cols[(size_t)(dy * S + dx)] = 0x3c82dc;
        }
    };
    for (const valley::Line& t : C.tribs) line(t, 0.6f);
    line(C.river, 0.8f);
    const float V = worldVox / (float)G;               // voxels a chart sample
    for (const valley::Fall& f : C.falls) { Mark mk; mk.at = f.at * V; setCol(mk.col, 0xffffff); mk.r = 3.0f; m.marks.push_back(mk); }
    if (!C.river.pts.empty()) { Mark mk; mk.at = C.river.pts.back() * V; setCol(mk.col, 0xf0c83c); mk.label = "Gate"; mk.r = 5.0f; m.marks.push_back(mk); }
    m.legend = "yellow: the gate   white: waterfalls";
    addLayers(m, LAYER_N, [&](int x, int z) {
        Sample s = sampleOf(g, x, z);
        const int ci = std::clamp((int)(x / V), 0, G - 1), cj = std::clamp((int)(z / V), 0, G - 1);
        const int b = C.biomeAt(cj * G + ci);
        s.biome = COL[b]; s.biomeName = valley::biomeName(b);
        return s;
    });
    {   // the river and its streams on the water layer too, by their width (narrower than a sample)
        Layer& W = m.layers[4];
        const float k = (float)W.n / (float)G;
        auto stamp = [&](const valley::Line& L, uint32_t col) {
            for (size_t n = 0; n < L.pts.size(); n++) {
                const glm::vec2 p = L.pts[n] * k;
                const float r = std::max(0.5f, L.width[n] * k);           // (width: half)
                for (int dy = (int)std::floor(p.y - r); dy <= (int)std::ceil(p.y + r); dy++)
                    for (int dx = (int)std::floor(p.x - r); dx <= (int)std::ceil(p.x + r); dx++)
                        if (dx >= 0 && dy >= 0 && dx < W.n && dy < W.n && glm::length(glm::vec2((float)dx + 0.5f, (float)dy + 0.5f) - p) <= r + 0.5f)
                            W.cols[(size_t)(dy * W.n + dx)] = col;
            }
        };
        for (const valley::Line& t : C.tribs) stamp(t, 0x48a8e8);
        stamp(C.river, 0x20c8f0);
        // arrows down the river (the way its points run: source to the gate)
        for (size_t n = 8; n + 1 < C.river.pts.size(); n += std::max<size_t>(8, C.river.pts.size() / 24)) {
            const glm::vec2 d = C.river.pts[n + 1] - C.river.pts[n];
            if (glm::length(d) > 0.0f) W.arrows.push_back({ C.river.pts[n] * V, glm::normalize(d) * 0.8f });
        }
        if (W.keys.size() < 4) { W.keys.push_back({ 0x48a8e8, "streams" }); W.keys.push_back({ 0x20c8f0, "the river" }); }
        W.legend = "arrows: the way the river runs";
    }
    return m;
}

// ── The starter island: its own preview ──
inline Map starter(const StarterGenerator& g) {
    Map m;
    m.title = "Starter Island";
    constexpr int N = 160;
    float lo = 0.0f, box = 1.0f;
    m.cols = g.preview(N, lo, box);
    m.n = N;
    const StarterGenerator::Island* is = g.island("start");
    const float zLo = is ? is->z - box * 0.5f : 0.0f;
    m.lo = glm::vec2(lo, zLo); m.size = box;
    const auto& P = g.places();
    auto mark = [&](glm::vec2 at, uint32_t c, const char* label) { Mark mk; mk.at = at; setCol(mk.col, c); mk.label = label ? label : ""; m.marks.push_back(mk); };
    mark(P.bonfire, 0xffffff, "Bonfire");
    mark(P.home, 0xc46a3a, "Home");
    mark(P.gate, 0x8f6fe0, "Portal");
    m.legend = "white: bonfire   purple: portal";
    addLayers(m, LAYER_N, [&](int x, int z) { return sampleOf(g, x, z); });
    return m;
}

// ── Anything else: the generator's columns, N x N over the world ──
inline Map sampled(const TerrainGenerator& g, float worldVox, const std::string& title, int N = 160) {
    Map m;
    m.title = title;
    m.n = N; m.cols.assign((size_t)N * N, 0);
    m.lo = glm::vec2(0.0f); m.size = worldVox;
    const float step = worldVox / (float)N;
    std::vector<int> h((size_t)N * N, 0);
    std::vector<uint8_t> wet((size_t)N * N, 0);
    std::vector<uint32_t> base((size_t)N * N, 0x96c460);
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        const int x = (int)((i + 0.5f) * step), z = (int)((j + 0.5f) * step);
        const TerrainColumn c = g.column(x, z);
        const size_t k = (size_t)(j * N + i);
        h[k] = c.ground;
        wet[k] = c.waterLevel > c.ground;
        if (c.ground <= 0 && !wet[k]) base[k] = 0x9cc4e4;                        // (open sky: a sky world's gaps)
        else if (wet[k]) base[k] = c.waterLevel - c.ground > 6 ? 0x2c6cb0 : 0x3c82c8;
        else if (c.eco < island::BIOME_COUNT) base[k] = island::biomeInfo(c.eco).color;
    }
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        const size_t k = (size_t)(j * N + i);
        auto at = [&](int a, int b) { a = std::clamp(a, 0, N - 1); b = std::clamp(b, 0, N - 1); return (float)h[(size_t)(b * N + a)]; };
        const float s = wet[k] ? 1.0f : std::clamp(1.0f + (at(i - 1, j - 1) - at(i + 1, j + 1)) / step * 1.5f, 0.65f, 1.3f);
        m.cols[k] = shade(base[k], s);
    }
    addLayers(m, std::min(N, LAYER_N), [&](int x, int z) { return sampleOf(g, x, z); });
    return m;
}

// The map for a world: by its generator's kind (worldVox: the world's width in voxels)
inline Map forWorld(const TerrainGenerator& g, float worldVox, const std::string& title) {
    if (const auto* s = dynamic_cast<const SliceGenerator*>(&g)) return slice(*s);
    if (const auto* v = dynamic_cast<const ValleyGenerator*>(&g)) return valleyMap(*v, worldVox);
    if (const auto* st = dynamic_cast<const StarterGenerator*>(&g)) return starter(*st);
    return sampled(g, worldVox, title);
}

} // namespace worldmap
