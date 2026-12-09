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
struct Map {
    std::string title;
    int n = 0;                          // n x n colours (0xRRGGBB), row by row (z), north up
    std::vector<uint32_t> cols;
    glm::vec2 lo{ 0.0f };               // the world x, z at the map's top left
    float size = 1.0f;                  // world voxels across it
    std::vector<Mark> marks;
    std::vector<Label> labels;
    std::string legend;                 // a line under it
    bool ok() const { return n > 0 && !cols.empty(); }
    glm::vec2 toMap(glm::vec2 world) const { return (world - lo) / size; }   // 0..1
};

inline uint32_t rgb(float r, float g, float b) {
    return ((uint32_t)std::clamp(r, 0.0f, 255.0f) << 16) | ((uint32_t)std::clamp(g, 0.0f, 255.0f) << 8) | (uint32_t)std::clamp(b, 0.0f, 255.0f);
}
inline uint32_t shade(uint32_t c, float s) { return rgb(((c >> 16) & 255) * s, ((c >> 8) & 255) * s, (c & 255) * s); }
inline void setCol(float out[4], uint32_t c) { out[0] = (float)((c >> 16) & 255); out[1] = (float)((c >> 8) & 255); out[2] = (float)(c & 255); out[3] = 255; }

// ── The Vertical Slice: its chart, as the New World preview draws it ──
inline Map slice(const SliceGenerator& g) {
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
