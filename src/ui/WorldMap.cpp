// WorldMap.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "WorldMap.h"

auto worldmap::slice2Colours(const slice::Chart& C, int S) -> std::vector<uint32_t> {
    int from, span; slice2View(C, from, span);
    const int G = slice::G, st = std::max(1, span / S);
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
        const int x = from + i * span / S, y = from + j * span / S, k = y * G + x;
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

auto worldmap::slice2Map(const SliceGenerator& g) -> Map {
    const slice::Chart& C = g.map();
    const int G = slice::G, S = G / 2;
    Map m;
    m.title = g.third() ? "Vertical Slice 3" : "Vertical Slice 2";
    m.n = S; m.cols = slice2Colours(C, S);
    int from, span; slice2View(C, from, span);
    m.lo = glm::vec2((float)(from * slice::SAMPLE)); m.size = (float)(span * slice::SAMPLE);
    auto mark = [&](int k, uint32_t c, const std::string& label, float r = 4.0f) {
        if (k < 0) return;
        Mark mk; mk.at = slice::Chart::world(k); setCol(mk.col, c); mk.label = label; mk.r = r;
        m.marks.push_back(mk);
    };
    for (int f : C.fires) mark(f, 0xff9a1f, "", 3.5f);
    for (size_t i = 0; i < C.landmarks.size(); i++)
        mark(C.landmarks[i].k, 0xffd23f, i == 0 && C.park.on ? std::string("ATV park")
                                         : C.landmarks[i].ring ? std::string("Golden pole")
                                         : (int)i + 1 == SliceGenerator::TOWER_LANDMARK ? std::string("Bandit tower") :
                                         (int)i + 1 == SliceGenerator::FOUNTAIN_LANDMARK ? std::string("Fountain") :
                                         (int)i + 1 == SliceGenerator::KING_LANDMARK ? std::string("Mushroom clearing") : "Landmark " + std::to_string(i + 1), 4.5f);
    mark(C.rare, 0xff5cf0, "Golden pole", 4.5f);          // (the rare landmark, in the Glimmer meadow)
    mark(C.shack, 0xffffff, "Fishing shack");
    if (g.glimmerStart()) { mark(C.glimmer, 0x7cf2e0, "Gate home", 5.0f); mark(C.portal, 0x7cf2e0, "Portal pad", 3.5f); }
    else mark(C.portal, 0x7cf2e0, "Gate home", 5.0f);
    for (const slice::Lake& L : C.lakes) if (L.area) m.labels.push_back({ slice::Chart::world(glm::vec2(L.cx, L.cy)), L.name });
    m.legend = "cyan: gate   white: fishing shack   orange: bonfires   yellow: landmarks   pink: Glimmer meadow";
    addLayers(m, LAYER_N, [&](int x, int z) { return sampleOf(g, x, z); });
    return m;
}

auto worldmap::slice(const SliceGenerator& g) -> Map {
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
                                         : C.landmarks[i].ring ? std::string("Golden pole")
                                         : (int)i + 1 == SliceGenerator::TOWER_LANDMARK ? std::string("Bandit tower") :
                                         (int)i + 1 == SliceGenerator::FOUNTAIN_LANDMARK ? std::string("Fountain") :
                                         (int)i + 1 == SliceGenerator::KING_LANDMARK ? std::string("Mushroom clearing") : "Landmark " + std::to_string(i + 1), 4.5f);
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

auto worldmap::valleyMap(const ValleyGenerator& g, float worldVox) -> Map {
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

auto worldmap::starter(const StarterGenerator& g) -> Map {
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

auto worldmap::sampled(const TerrainGenerator& g, float worldVox, const std::string& title, int N) -> Map {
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
