#pragma once
// ══════════════════════════════════════════════════════════
// ValleyChart — the plan of a Headwater Valley world
// ══════════════════════════════════════════════════════════
// Eddie, 2026-11-29: "draw mountains around the edge of our map
// encompassing a valley. The main key landmark here is a river flowing
// from the low end to a high lake ... the main goal is to follow the
// river upwards." The game's short-term scope: fight up the river to a
// good fishing spot. Mocked up first in the browser (the "Headwater
// Valley Lab" artifact); this is the same generation in C++.
//
// A chart of G x G samples over the whole world (headless, no voxels):
//   land       a rounded-square ring of ridged mountains round a valley
//              whose floor rises north in benches (flat reaches, then a
//              step); a gap in the rim in the south where the river
//              leaves; a shallow basin in the north for the lake
//   lake       flooded out from the basin, lowest ground first, until
//              it's `lake` of the map: it takes the land's own shape
//   river      a least-cost path from the gate (the gap) up to the lake
//              (the lake's shore nearest the gate): height costs, and it
//              likes the zero lines of a noise field, which wind. Its
//              level falls from the lake and never rises: flat where the
//              land holds it, a waterfall where a bench drops away
//   tributaries from high ground on the rim down to the river or lake
//   cells      biome cells: Voronoi seeds evened out by Lloyd passes;
//              each cell's biome from its height, a moisture field and
//              how near water it is
//   tiers      danger by how far up the river a place is (1 at the gate)
//
// world/ValleyGenerator.h turns it into columns. (Claude, 2026-11-29)
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <queue>
#include <vector>

namespace valley {

struct Params {
    uint32_t seed = 1;
    float rimW = 0.3f, rimH = 1.0f, tilt = 0.6f, rough = 0.5f;
    int   benches = 4;
    float lake = 0.035f, wind = 0.55f;
    int   tribs = 3;
    float falls = 0.05f;          // a drop this big (chart height) over a short stretch is a waterfall
    int   cells = 120, lloyd = 3, tiers = 5;
    // erosion (Eddie, 2026-12-01: "a bit more real looking"): water
    // running off the land cuts gullies and gorges, steep slopes slump
    float erosion = 1.0f;         // 0: none; how hard each drop cuts
    float rain = 1.0f;            // how many drops (1: 0.6 a chart sample)
};

enum Biome : uint8_t { LAKE, PEAK, CRAG, HEATH, PINE, OLDWOOD, BIRCH, MEADOW, SCRUB, FEN, SHORE, BIOMES };
inline const char* biomeName(int b) {
    static const char* N[BIOMES] = { "Lake", "Snow peaks", "Crags", "Highland heath", "Pine forest", "Old wood",
                                     "Birch glade", "Meadow", "Dry scrub", "Fen", "Lakeshore" };
    return b >= 0 && b < BIOMES ? N[b] : "?";
}

// ── Numbers and noise (the same as the lab's) ─────────────
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1) {}
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s / 4294967296.0); }
};
class Noise {
public:
    explicit Noise(uint32_t seed) {
        Rng R(seed * 7919u + 13u);
        std::array<uint8_t, 256> p{};
        for (int i = 0; i < 256; i++) p[(size_t)i] = (uint8_t)i;
        for (int i = 255; i > 0; i--) { int j = (int)(R() * (float)(i + 1)); std::swap(p[(size_t)i], p[(size_t)j]); }
        for (int i = 0; i < 512; i++) perm[(size_t)i] = p[(size_t)(i & 255)];
        for (int i = 0; i < 256; i++) { float a = R() * 6.2831853f; gx[(size_t)i] = std::cos(a); gy[(size_t)i] = std::sin(a); }
    }
    float n2(float x, float y) const {
        const float fx = std::floor(x), fy = std::floor(y), xf = x - fx, yf = y - fy;
        const int X = (int)fx & 255, Y = (int)fy & 255;
        auto g = [&](int i, int j, float dx, float dy) { int h = perm[(size_t)(perm[(size_t)(X + i)] + Y + j)]; return gx[(size_t)h] * dx + gy[(size_t)h] * dy; };
        auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
        const float u = fade(xf), v = fade(yf);
        const float a = g(0, 0, xf, yf), b = g(1, 0, xf - 1, yf), c = g(0, 1, xf, yf - 1), d = g(1, 1, xf - 1, yf - 1);
        return (a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v) * 1.4f;
    }
    float fbm(float x, float y, int oct = 4) const {
        float s = 0, a = 0.5f, f = 1, n = 0;
        for (int o = 0; o < oct; o++) { s += a * n2(x * f, y * f); n += a; a *= 0.5f; f *= 2.03f; }
        return s / n;
    }
    float ridged(float x, float y, int oct = 4) const {
        float s = 0, a = 0.5f, f = 1, n = 0;
        for (int o = 0; o < oct; o++) { s += a * (1 - std::fabs(n2(x * f + 31.7f, y * f - 12.1f))); n += a; a *= 0.5f; f *= 2.1f; }
        return s / n;
    }
private:
    std::array<uint8_t, 512> perm{};
    std::array<float, 256> gx{}, gy{};
};
inline float smooth(float a, float b, float x) { float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }

struct Line {
    std::vector<glm::vec2> pts;       // chart samples (x, y), downstream order
    std::vector<float> level;         // water level (chart height) at each point
    std::vector<float> arc;           // distance along it (samples)
    std::vector<float> width;         // half width (samples)
};
struct Fall { glm::vec2 at; float drop = 0; float t = 0; };

struct Chart {
    static constexpr int G = 256, A = 128;
    Params P;
    std::vector<float> H;             // G * G: the land (the lake's floor included; the rivers not cut in)
    std::vector<uint8_t> lake;        // G * G
    float lakeLevel = 0;
    glm::vec2 lakeMid{ 0 }, gate{ 0 }, outlet{ 0 };
    Line river;                       // lake (index 0) to the gate
    std::vector<Line> tribs;          // each from its source down to the river or lake
    std::vector<Fall> falls;
    std::vector<int16_t> cell;        // G * G: its biome cell
    std::vector<uint8_t> cellBiome;   // per cell
    std::vector<float> prog;          // G * G: how far down the river (0 lake .. 1 gate)
    float exitX = 0.5f;

    float at(const std::vector<float>& f, float x, float y) const {   // bilinear, clamped
        x = std::clamp(x - 0.5f, 0.0f, (float)G - 1.001f); y = std::clamp(y - 0.5f, 0.0f, (float)G - 1.001f);
        const int ix = (int)x, iy = (int)y; const float fx = x - ix, fy = y - iy;
        const float a = f[(size_t)(iy * G + ix)], b = f[(size_t)(iy * G + ix + 1)], c = f[(size_t)((iy + 1) * G + ix)], d = f[(size_t)((iy + 1) * G + ix + 1)];
        return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
    }
    int tierAt(int i) const { const float p = prog[(size_t)i]; return 1 + std::min(P.tiers - 1, (int)std::floor((1 - p) * (float)P.tiers)); }
    int biomeAt(int i) const { return cellBiome[(size_t)cell[(size_t)i]]; }
};

// ── Erosion ───────────────────────────────────────────────
// Rain, one droplet at a time (the "droplet" method): each falls
// somewhere, runs downhill with a little momentum, picks up soil where
// it speeds up (more on soft ground: a noise field of harder and softer
// rock, so some holds out as ledges and knobs) and drops it where it
// slows, until it dries up. Thousands of them cut branching gullies
// that join into ravines and gorges, sharpen the ridges between, and
// fan silt out where the slope eases. Then anything steeper than the
// talus slope slumps a little (scree at the feet of cliffs).
inline void erode(std::vector<float>& H, const Params& P, const Noise& N) {
    if (P.erosion <= 0.0f || P.rain <= 0.0f) return;
    constexpr int G = Chart::G;
    const int n = G * G;
    std::vector<float> hard((size_t)n);
    for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) {
        const float r = N.fbm(x / 23.0f + 17.3f, y / 23.0f - 5.1f, 3);
        hard[(size_t)(y * G + x)] = 0.3f + 0.7f * smooth(-0.3f, 0.3f, -r);
    }
    const float inertia = 0.05f, capF = 4.0f, minCap = 0.0005f, depo = 0.3f, eros = 0.3f * P.erosion, evap = 0.012f, grav = 4.0f;
    const int life = 48, radius = 2;
    // the brush: soil taken from a small round patch, nearest most
    std::vector<std::pair<int, float>> brush;
    { float tot = 0; for (int y = -radius; y <= radius; y++) for (int x = -radius; x <= radius; x++) { const float d = std::sqrt((float)(x * x + y * y)); if (d <= radius) { brush.push_back({ y * G + x, 1 - d / (radius + 0.5f) }); tot += 1 - d / (radius + 0.5f); } }
      for (auto& b : brush) b.second /= tot; }
    auto hgrad = [&](float px, float py, float& gx, float& gy) {
        const int x = (int)px, y = (int)py; const float u = px - x, v = py - y; const int i = y * G + x;
        const float a = H[(size_t)i], b = H[(size_t)i + 1], c = H[(size_t)(i + G)], d = H[(size_t)(i + G + 1)];
        gx = (b - a) * (1 - v) + (d - c) * v; gy = (c - a) * (1 - u) + (d - b) * u;
        return a * (1 - u) * (1 - v) + b * u * (1 - v) + c * (1 - u) * v + d * u * v;
    };
    const std::vector<float> H0 = H;          // (the valley's shape: erosion only carves the detail into it)
    Rng R(P.seed * 977u + 3u);
    const int drops = (int)(0.6f * (float)n * P.rain);
    for (int k = 0; k < drops; k++) {
        float px = 1 + R() * (G - 3), py = 1 + R() * (G - 3), dx = 0, dy = 0, vel = 1, water = 1, sed = 0;
        for (int step = 0; step < life; step++) {
            const int ix = (int)px, iy = (int)py; const float u = px - ix, v = py - iy; const int i = iy * G + ix;
            float gx, gy; const float h0 = hgrad(px, py, gx, gy);
            dx = dx * inertia - gx * (1 - inertia); dy = dy * inertia - gy * (1 - inertia);
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1e-7f) { const float a = R() * 6.2831853f; dx = std::cos(a); dy = std::sin(a); } else { dx /= len; dy /= len; }
            px += dx; py += dy;
            if (px < 1 || py < 1 || px >= G - 2 || py >= G - 2) break;
            float g2x, g2y; const float h1 = hgrad(px, py, g2x, g2y);
            const float dh = h1 - h0;
            const float cap = std::max(-dh * vel * water * capF, minCap);
            if (sed > cap || dh > 0) {                                     // slowed or uphill: drop some
                const float drop = dh > 0 ? std::min(dh, sed) : (sed - cap) * depo;
                sed -= drop;
                H[(size_t)i] += drop * (1 - u) * (1 - v); H[(size_t)i + 1] += drop * u * (1 - v);
                H[(size_t)(i + G)] += drop * (1 - u) * v; H[(size_t)(i + G + 1)] += drop * u * v;
            } else {                                                       // fast: take some
                const float take = std::min((cap - sed) * eros * hard[(size_t)i], -dh);
                for (const auto& [o, w] : brush) {
                    const int j = i + o;
                    if (j < 0 || j >= n) continue;
                    const float t = std::min(H[(size_t)j], take * w);
                    H[(size_t)j] -= t; sed += t;
                }
            }
            vel = std::sqrt(std::max(0.0f, vel * vel - dh * grav));
            water *= 1 - evap;
        }
    }
    // cut at most this deep, filled at most this much (silt doesn't bury the valley or its lake basin)
    const float maxCut = 0.07f, maxFill = 0.006f;
    for (int i = 0; i < n; i++) H[(size_t)i] = std::clamp(H[(size_t)i], H0[(size_t)i] - maxCut, H0[(size_t)i] + maxFill);
    // slumping: steeper than the talus slope, a share of the excess slides down
    const float talus = 0.05f;
    const int ox[4] = { 1, -1, 0, 0 }, oy[4] = { 0, 0, 1, -1 };
    for (int it = 0; it < 6; it++) {
        std::vector<float> d((size_t)n, 0.0f);
        for (int y = 1; y < G - 1; y++) for (int x = 1; x < G - 1; x++) {
            const int i = y * G + x;
            for (int k = 0; k < 4; k++) {
                const int j = (y + oy[k]) * G + x + ox[k];
                const float ex = H[(size_t)i] - H[(size_t)j] - talus * (0.6f + 0.8f * hard[(size_t)i]);
                if (ex > 0) { d[(size_t)i] -= ex * 0.1f; d[(size_t)j] += ex * 0.1f; }
            }
        }
        for (int i = 0; i < n; i++) H[(size_t)i] += d[(size_t)i];
    }
}

// ── Paths ─────────────────────────────────────────────────
inline std::vector<int> astar(int W, int start, const std::function<bool(int)>& goal, const std::function<float(int)>& cost, const std::function<float(int)>& h) {
    const int n = W * W;
    std::vector<float> g((size_t)n, 1e30f);
    std::vector<int> from((size_t)n, -1);
    std::vector<uint8_t> done((size_t)n, 0);
    using Q = std::pair<float, int>;
    std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
    g[(size_t)start] = 0; open.push({ h(start), start });
    static const int D[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
    int end = -1;
    while (!open.empty()) {
        const int i = open.top().second; open.pop();
        if (done[(size_t)i]) continue;
        done[(size_t)i] = 1;
        if (i != start && goal(i)) { end = i; break; }
        const int x = i % W, y = i / W;
        for (int k = 0; k < 8; k++) {
            const int X = x + D[k][0], Y = y + D[k][1];
            if (X < 0 || Y < 0 || X >= W || Y >= W) continue;
            const int j = Y * W + X;
            if (done[(size_t)j]) continue;
            const float ng = g[(size_t)i] + (k < 4 ? 1.0f : 1.414f) * cost(j);
            if (ng < g[(size_t)j]) { g[(size_t)j] = ng; from[(size_t)j] = i; open.push({ ng + h(j), j }); }
        }
    }
    std::vector<int> path;
    if (end < 0) return { start };
    for (int i = end; i >= 0; i = from[(size_t)i]) path.push_back(i);
    std::reverse(path.begin(), path.end());
    return path;
}
inline std::vector<glm::vec2> chaikin(const std::vector<glm::vec2>& p) {
    if (p.size() < 3) return p;
    std::vector<glm::vec2> out{ p.front() };
    for (size_t k = 0; k + 1 < p.size(); k++) { out.push_back(p[k] * 0.75f + p[k + 1] * 0.25f); out.push_back(p[k] * 0.25f + p[k + 1] * 0.75f); }
    out.push_back(p.back());
    return out;
}
inline void measure(Line& l) {
    l.arc.assign(l.pts.size(), 0.0f);
    for (size_t k = 1; k < l.pts.size(); k++) l.arc[k] = l.arc[k - 1] + glm::length(l.pts[k] - l.pts[k - 1]);
}

// ── Building it ───────────────────────────────────────────
inline Chart build(const Params& P) {
    constexpr int G = Chart::G, A = Chart::A;
    Chart C; C.P = P;
    const Noise N(P.seed), N2(P.seed + 101u);
    Rng R(P.seed * 31u + 7u);
    const int n = G * G;
    C.exitX = 0.3f + R() * 0.4f;
    const float lakeX = 0.28f + R() * 0.44f, lakeY = 0.16f + R() * 0.08f;
    // ── the land
    C.H.assign((size_t)n, 0.0f);
    for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) {
        const float u = (x + 0.5f) / G, v = (y + 0.5f) / G;
        const float wu = u + 0.07f * N.fbm(u * 2.5f, v * 2.5f, 3), wv = v + 0.07f * N.fbm(u * 2.5f + 9.1f, v * 2.5f + 3.3f, 3);
        const float ex = std::fabs(2 * wu - 1), ey = std::fabs(2 * wv - 1);
        const float d = std::pow(std::pow(ex, 4.0f) + std::pow(ey, 4.0f), 0.25f);
        float rim = smooth(1 - P.rimW * 1.25f, 1.02f, d);
        const float gap = std::exp(-std::pow((u - C.exitX) / 0.06f, 2.0f)) * smooth(0.6f, 0.97f, v);
        rim *= 1 - 0.9f * gap;
        const float ridges = N.ridged(u * 5, v * 5, 5);
        const float r = std::clamp((1 - v) + 0.05f * N2.fbm(u * 4 + 3, v * 2 - 5, 3) + 0.09f * N.fbm(u * 1.7f - 7.7f, v * 1.3f + 4.4f, 3), 0.0f, 1.0f);
        const float q = r * (float)P.benches, fq = q - std::floor(q);
        const float terr = (std::floor(q) + smooth(0.82f, 1.0f, fq)) / (float)P.benches;
        float h = 0.08f + P.tilt * terr * 0.55f;
        h += rim * (0.5f + 0.45f * ridges) * P.rimH;
        h += (0.05f + 0.1f * P.rough) * N.fbm(u * 6 + 4, v * 6 - 2, 5);
        const float ld = std::hypot(u - lakeX, (v - lakeY) * 1.15f) / (0.06f + P.lake * 1.6f);
        h -= 0.07f * std::exp(-ld * ld * 1.5f);
        // foothills: spurs off the rim reaching into the valley, and rolling ground between
        // (for erosion to carve into ravines; the floor was a flat plain)
        { const float hills = 0.17f;
          const float spur = N2.ridged(wu * 7.0f + 2.1f, wv * 7.0f - 8.4f, 4);
          h += hills * (0.35f + 0.65f * rim) * (spur * 0.8f + 0.4f * N.fbm(u * 11 - 6, v * 11 + 2, 3)) * (1.0f - 0.6f * smooth(0.0f, 0.12f, gap)) * smooth(0.9f, 2.2f, ld); }
        C.H[(size_t)(y * G + x)] = h;
    }
    // ── the lake: flooded out from the basin's lowest point
    C.lake.assign((size_t)n, 0);
    int lakeArea = 0;
    {
        const int target = (int)std::lround(P.lake * n);
        std::vector<uint8_t> seen((size_t)n, 0);
        using Q = std::pair<float, int>;
        std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
        int best = -1; float bh = 1e9f;
        const int cx = (int)std::lround(lakeX * G), cy = (int)std::lround(lakeY * G);
        for (int y = cy - 10; y <= cy + 10; y++) for (int x = cx - 10; x <= cx + 10; x++) { const int i = y * G + x; if (C.H[(size_t)i] < bh) { bh = C.H[(size_t)i]; best = i; } }
        open.push({ C.H[(size_t)best], best }); seen[(size_t)best] = 1;
        while (!open.empty() && lakeArea < target) {
            const auto [hv, i] = open.top(); open.pop();
            C.lake[(size_t)i] = 1; lakeArea++; C.lakeLevel = std::max(C.lakeLevel, hv);
            const int x = i % G, y = i / G;
            const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (auto& o : nb) {
                const int X = x + o[0], Y = y + o[1];
                if (X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1) continue;
                const int j = Y * G + X;
                if (!seen[(size_t)j]) { seen[(size_t)j] = 1; open.push({ C.H[(size_t)j], j }); }
            }
        }
        glm::vec2 m(0);
        for (int i = 0; i < n; i++) if (C.lake[(size_t)i]) { C.H[(size_t)i] = std::min(C.H[(size_t)i], C.lakeLevel - 0.004f); m += glm::vec2(i % G + 0.5f, i / G + 0.5f); }
        C.lakeMid = m / (float)std::max(1, lakeArea);
    }
    // ── erosion, round the lake (its water and floor as they are)
    { const std::vector<float> keep = C.H;
      erode(C.H, P, N2);
      for (int i = 0; i < n; i++) if (C.lake[(size_t)i]) C.H[(size_t)i] = keep[(size_t)i]; }
    // the outlet: the lake's shore nearest the gate, weighted to the south
    int outlet = 0; { float ob = -1e9f;
        for (int i = 0; i < n; i++) if (C.lake[(size_t)i]) { const int x = i % G, y = i / G; const float s = (float)y - std::fabs((float)x - C.exitX * G) * 0.35f; if (s > ob) { ob = s; outlet = i; } } }
    C.outlet = { outlet % G + 0.5f, outlet / G + 0.5f };
    // ── the river: from the gate up to the lake over the coarse grid
    std::vector<float> Ha((size_t)(A * A));
    for (int y = 0; y < A; y++) for (int x = 0; x < A; x++) {
        float s = 0; for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++) s += C.H[(size_t)((y * 2 + dy) * G + x * 2 + dx)];
        Ha[(size_t)(y * A + x)] = s / 4;
    }
    std::vector<uint8_t> lakeA((size_t)(A * A), 0);
    for (int i = 0; i < n; i++) if (C.lake[(size_t)i]) lakeA[(size_t)(((i / G) >> 1) * A + ((i % G) >> 1))] = 1;
    auto channel = [&](int x, int y, float off) { return std::fabs(N2.fbm(x / (float)A * 3.2f + off, y / (float)A * 3.2f - off, 3)); };
    auto riverCost = [&](int i) {
        const int x = i % A, y = i / A;
        const float floor = 0.08f + P.tilt * (1 - y / (float)A) * 0.55f;
        return 1 + 60 * std::pow(std::max(0.0f, Ha[(size_t)i] - floor - 0.04f), 1.5f) + P.wind * 26 * std::min(1.0f, channel(x, y, 0) * 3);
    };
    const int gateA = (A - 1) * A + (int)std::lround(C.exitX * A);
    const int outA = ((outlet / G) >> 1) * A + ((outlet % G) >> 1);
    std::vector<int> pa = astar(A, gateA, [&](int i) { return i == outA || lakeA[(size_t)i]; }, riverCost,
                                [&](int i) { return std::hypot((float)(i % A - outA % A), (float)(i / A - outA / A)); });
    std::vector<glm::vec2> rp;
    for (auto it = pa.rbegin(); it != pa.rend(); ++it) rp.push_back({ (*it % A + 0.5f) * 2, (*it / A + 0.5f) * 2 });
    C.river.pts = chaikin(chaikin(rp));
    C.gate = C.river.pts.back();
    measure(C.river);
    const float total = std::max(1.0f, C.river.arc.back());
    {   // its level: down from the lake, never rising
        float L = C.lakeLevel - 0.004f;
        for (size_t k = 0; k < C.river.pts.size(); k++) {
            const glm::vec2 q = C.river.pts[k];
            const float h = C.H[(size_t)(std::min(G - 1, (int)q.y) * G + std::min(G - 1, (int)q.x))];
            L = std::min(L - 0.00018f, h - 0.006f);
            C.river.level.push_back(L);
            C.river.width.push_back(1.2f + 3.6f * (C.river.arc[k] / total));
        }
        for (size_t k = 0; k < C.river.pts.size(); k++) {
            size_t j = k; while (j + 1 < C.river.pts.size() && C.river.arc[j + 1] - C.river.arc[k] < 10) j++;
            const float drop = C.river.level[k] - C.river.level[j];
            if (drop > P.falls && (C.falls.empty() || C.river.arc[k] - C.falls.back().t * total > 22))
                C.falls.push_back({ C.river.pts[k], drop, C.river.arc[k] / total });
        }
    }
    // ── tributaries
    {
        std::vector<uint8_t> onRiver((size_t)(A * A), 0);
        for (const glm::vec2& q : C.river.pts) onRiver[(size_t)(std::min(A - 1, (int)(q.y / 2)) * A + std::min(A - 1, (int)(q.x / 2)))] = 1;
        int tries = 0;
        while ((int)C.tribs.size() < P.tribs && tries++ < 200) {
            const float a = R() * 6.2831853f, r = 0.36f + R() * 0.08f;
            const int sx = (int)std::lround((0.5f + std::cos(a) * r) * A), sy = (int)std::lround((0.5f + std::sin(a) * r) * A);
            if (sx < 3 || sy < 3 || sx >= A - 3 || sy >= A - 3) continue;
            const int si = sy * A + sx;
            if (Ha[(size_t)si] < 0.42f || lakeA[(size_t)si] || sy > A * 0.85f) continue;
            bool close = false;
            for (const Line& t : C.tribs) if (glm::length(t.pts.front() / 2.0f - glm::vec2((float)sx, (float)sy)) < A * 0.18f) close = true;
            if (close) continue;
            const float off = 17.3f + C.tribs.size() * 5.0f;
            std::vector<int> p = astar(A, si, [&](int i) { return onRiver[(size_t)i] || lakeA[(size_t)i]; },
                [&](int i) { return 1 + 30 * std::pow(std::max(0.0f, Ha[(size_t)i] - 0.1f), 1.5f) + P.wind * 20 * std::min(1.0f, channel(i % A, i / A, off) * 3); },
                [](int) { return 0.0f; });
            if (p.size() < 6) continue;
            Line t;
            for (int i : p) t.pts.push_back({ (i % A + 0.5f) * 2, (i / A + 0.5f) * 2 });
            t.pts = chaikin(t.pts);
            measure(t);
            const glm::vec2 end = t.pts.back();
            const float jh = C.H[(size_t)(std::min(G - 1, (int)end.y) * G + std::min(G - 1, (int)end.x))];
            float L = 1e9f;
            for (const glm::vec2& q : t.pts) {
                const float h = C.H[(size_t)(std::min(G - 1, (int)q.y) * G + std::min(G - 1, (int)q.x))];
                L = std::min(L - 0.0005f, h - 0.004f);
                t.level.push_back(std::max(L, jh - 0.02f));
                t.width.push_back(0.7f);
            }
            C.tribs.push_back(std::move(t));
        }
    }
    // ── progress down the river for every sample (chamfer from the river)
    C.prog.assign((size_t)n, 1.0f);
    std::vector<float> nd((size_t)n, 1e9f);
    {
        std::vector<int> near((size_t)n, -1);
        for (size_t k = 0; k < C.river.pts.size(); k++) {
            const int i = std::min(G - 1, (int)C.river.pts[k].y) * G + std::min(G - 1, (int)C.river.pts[k].x);
            nd[(size_t)i] = 0; near[(size_t)i] = (int)k;
        }
        auto relax = [&](int i, int j, float c) { if (nd[(size_t)j] + c < nd[(size_t)i]) { nd[(size_t)i] = nd[(size_t)j] + c; near[(size_t)i] = near[(size_t)j]; } };
        for (int pass = 0; pass < 2; pass++) {
            for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { const int i = y * G + x; if (x > 0) relax(i, i - 1, 1); if (y > 0) { relax(i, i - G, 1); if (x > 0) relax(i, i - G - 1, 1.414f); if (x < G - 1) relax(i, i - G + 1, 1.414f); } }
            for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) { const int i = y * G + x; if (x < G - 1) relax(i, i + 1, 1); if (y < G - 1) { relax(i, i + G, 1); if (x < G - 1) relax(i, i + G + 1, 1.414f); if (x > 0) relax(i, i + G - 1, 1.414f); } }
        }
        for (int i = 0; i < n; i++) C.prog[(size_t)i] = C.lake[(size_t)i] ? 0.0f : near[(size_t)i] >= 0 ? C.river.arc[(size_t)near[(size_t)i]] / total : 1.0f;
    }
    // near any water (tributaries too), for moisture
    std::vector<float> wd = nd;
    {
        for (const Line& t : C.tribs) for (const glm::vec2& q : t.pts) wd[(size_t)(std::min(G - 1, (int)q.y) * G + std::min(G - 1, (int)q.x))] = 0;
        for (int i = 0; i < n; i++) if (C.lake[(size_t)i]) wd[(size_t)i] = 0;
        auto relax = [&](int i, int j, float c) { if (wd[(size_t)j] + c < wd[(size_t)i]) wd[(size_t)i] = wd[(size_t)j] + c; };
        for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { const int i = y * G + x; if (x > 0) relax(i, i - 1, 1); if (y > 0) relax(i, i - G, 1); }
        for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) { const int i = y * G + x; if (x < G - 1) relax(i, i + 1, 1); if (y < G - 1) relax(i, i + G, 1); }
    }
    // ── biome cells: Voronoi, Lloyd relaxed (on a half-size grid, then G)
    {
        const int S = G / 2, cnt = std::max(4, P.cells);
        std::vector<float> sx((size_t)cnt), sy((size_t)cnt);
        for (int k = 0; k < cnt; k++) { sx[(size_t)k] = R() * S; sy[(size_t)k] = R() * S; }
        const int B = 8, bw = (S + B - 1) / B;
        auto assign = [&](int W, float scale, std::vector<int16_t>& id) {
            id.assign((size_t)(W * W), 0);
            std::vector<std::vector<int>> bucket((size_t)(bw * bw));
            for (int k = 0; k < cnt; k++) bucket[(size_t)(std::min(bw - 1, (int)(sy[(size_t)k] / B)) * bw + std::min(bw - 1, (int)(sx[(size_t)k] / B)))].push_back(k);
            for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) {
                const float px = (x + 0.5f) / scale, py = (y + 0.5f) / scale;
                const int bx = (int)(px / B), by = (int)(py / B);
                float best = 1e30f; int bk = 0;
                for (int r = 0; r <= bw; r++) {
                    if (r > 1 && std::pow((r - 1) * (float)B, 2.0f) > best) break;
                    for (int qy = by - r; qy <= by + r; qy++) for (int qx = bx - r; qx <= bx + r; qx++) {
                        if (std::max(std::abs(qx - bx), std::abs(qy - by)) != r || qx < 0 || qy < 0 || qx >= bw || qy >= bw) continue;
                        for (int k : bucket[(size_t)(qy * bw + qx)]) { const float d = (sx[(size_t)k] - px) * (sx[(size_t)k] - px) + (sy[(size_t)k] - py) * (sy[(size_t)k] - py); if (d < best) { best = d; bk = k; } }
                    }
                }
                id[(size_t)(y * W + x)] = (int16_t)bk;
            }
        };
        std::vector<int16_t> id;
        for (int it = 0; it < P.lloyd; it++) {
            assign(S, 1.0f, id);
            std::vector<double> ax((size_t)cnt, 0), ay((size_t)cnt, 0), c((size_t)cnt, 0);
            for (int i = 0; i < S * S; i++) { const int k = id[(size_t)i]; ax[(size_t)k] += i % S + 0.5; ay[(size_t)k] += i / S + 0.5; c[(size_t)k]++; }
            for (int k = 0; k < cnt; k++) if (c[(size_t)k] > 0) { sx[(size_t)k] = (float)(ax[(size_t)k] / c[(size_t)k]); sy[(size_t)k] = (float)(ay[(size_t)k] / c[(size_t)k]); }
        }
        assign(G, (float)G / S, C.cell);
        // each cell's biome
        struct Acc { double h = 0, x = 0, y = 0; int n = 0, lake = 0; float d = 1e9f; };
        std::vector<Acc> acc((size_t)cnt);
        for (int i = 0; i < n; i++) {
            Acc& a = acc[(size_t)C.cell[(size_t)i]];
            a.h += C.H[(size_t)i]; a.n++; a.x += i % G; a.y += i / G;
            if (C.lake[(size_t)i]) a.lake++;
            a.d = std::min(a.d, wd[(size_t)i]);
        }
        C.cellBiome.assign((size_t)cnt, MEADOW);
        for (int k = 0; k < cnt; k++) {
            Acc& a = acc[(size_t)k];
            if (!a.n) continue;
            const float h = (float)(a.h / a.n), u = (float)(a.x / a.n) / G, v = (float)(a.y / a.n) / G;
            const float moist = std::clamp(0.5f + 0.55f * N2.fbm(u * 3 + 20, v * 3 - 7, 3) + (a.d < 10 ? 0.22f : a.d < 24 ? 0.1f : 0.0f) + (a.lake ? 0.15f : 0.0f) - std::max(0.0f, h - 0.45f) * 0.6f, 0.0f, 1.0f);
            uint8_t b;
            if (a.lake > a.n / 2) b = LAKE;
            else if (h > 0.86f) b = PEAK;
            else if (h > 0.66f) b = CRAG;
            else if (h > 0.5f) b = HEATH;
            else if (a.lake > 0) b = SHORE;
            else if (a.d < 9 && h < 0.3f && moist > 0.62f) b = FEN;
            else if (moist > 0.62f) b = h > 0.33f ? PINE : OLDWOOD;
            else if (moist > 0.48f) b = BIRCH;
            else if (moist > 0.33f) b = MEADOW;
            else b = SCRUB;
            C.cellBiome[(size_t)k] = b;
        }
    }
    return C;
}

} // namespace valley
