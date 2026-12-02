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
//   land       a rounded-square ring of ridged mountains round a valley,
//              closed all round (2026-12-02: it had a gap the river left
//              by), whose floor rises north in benches (flat reaches, then
//              a step); a shallow hollow in the north for the lake, and
//              one in the south for the basin lake
//   lake       flooded out from the basin, lowest ground first, until
//              it's `lake` of the map: it takes the land's own shape
//   river      a least-cost path (16 directions on the full chart) from
//              the basin lake up to the high lake: height costs, and it
//              likes the zero lines of a noise field, which wind; then
//              smoothed, meandering (wide on the floor, tight in gorges)
//              and its width varying. Its level falls from the lake and
//              never rises, down to the basin's: flat where the land holds
//              it, a waterfall where a bench drops away
//   basin      the basin lake at the low end the river runs into (the
//              first of the ponds: its own level)
//   tributaries from high ground on the rim down to the river, the lake
//              or the basin, meandering a little
//   ponds      ponds and small lakes in hollows of the floor, each its own
//              still water, kept clear of the rest (addPonds)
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
#include <string>

namespace valley {

struct Params {
    uint32_t seed = 1;
    float rimW = 0.3f, rimH = 1.0f, tilt = 0.6f, rough = 0.5f;
    int   benches = 4;
    float benchEdge = 0.82f;      // where in each bench its rise starts (nearer 1: flatter benches, steeper risers)
    int   style = 0;              // the valley's style: STYLE_NORTHEAST or STYLE_CANYON (styleFor)
    float lake = 0.035f, wind = 0.55f;
    int   tribs = 4;              // (Eddie, 2026-12-02: a few more water sources, no more than four)
    int   ponds = 3;              // ponds and small lakes on the valley floor, each its own water (at most)
    float basin = 0.012f;         // the basin lake at the low end the river runs down into (share of the map)
    float falls = 0.05f;          // a drop this big (chart height) over a short stretch is a waterfall
    int   cells = 120, lloyd = 3, tiers = 5;
    // erosion (Eddie, 2026-12-01: "a bit more real looking"): water
    // running off the land cuts gullies and gorges, steep slopes slump
    float erosion = 1.0f;         // 0: none; how hard each drop cuts
    float rain = 1.0f;            // how many drops (1: 0.6 a chart sample)
    // the voxel scale the water is settled for (ValleyGenerator sets these):
    // world y = y0 + height * yScale, a chart sample is cellVox voxels across
    float yScale = 520.0f, cellVox = 12.0f;
    // how much of a line's width is cut as water (the lab's widths are generous)
    float riverCut = 0.55f, streamCut = 0.6f;
};

// ── A valley's style (Eddie's two: the Northeast and Montana) ──
//   Northeast  worn granite, mixed woods, rounded benches
//   Canyon     limestone canyon country: more benches, flat-topped with
//              steep risers, the walls banded rock, drier and more open
//              (ponderosa pine more than broadleaf)
// Picked by the seed for a new world (styleForSeed); a world's file keeps
// it (WorldSaveManager: valley=), and a world from before styles is the
// Northeast (Claude, 2026-12-02)
enum Style : int { STYLE_NORTHEAST = 0, STYLE_CANYON = 1, STYLES };
inline const char* styleName(int s) { return s == STYLE_CANYON ? "canyon" : "northeast"; }
inline int styleFromName(const std::string& n) { return n == "canyon" ? STYLE_CANYON : STYLE_NORTHEAST; }
inline int styleForSeed(uint64_t seed) { return (int)(((seed * 0x9E3779B97F4A7C15ull) >> 40) & 1u); }
inline void applyStyle(Params& P, int style) {
    P.style = style;
    if (style == STYLE_CANYON) { P.benches = 6; P.benchEdge = 0.9f; P.rough = 0.4f; }
}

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
    // step[k]: segment k (point k to k+1) drops as one step (a waterfall
    // or a cascade's ledge) just below point k, held by a rock lip; other
    // segments slope 0.2 voxels per voxel at most (settleLine, settleSteps)
    std::vector<uint8_t> step;
    static constexpr float STEP_AT = 0.12f;    // where along a step segment the water drops
    float levelAt(size_t k, float t) const {   // the water's level on segment k at t (0..1)
        if (k + 1 >= level.size()) return level.back();
        if (k < step.size() && step[k]) return t < STEP_AT ? level[k] : level[k + 1];
        return level[k] + (level[k + 1] - level[k]) * t;
    }
};
struct Fall { glm::vec2 at; float drop = 0; float t = 0; };

static constexpr float BASIN_V = 0.72f;   // how far south the basin lake lies (0 north .. 1 south)
struct Chart {
    static constexpr int G = 256, A = 128;
    Params P;
    std::vector<float> H;             // G * G: the land (the lake's floor included; the rivers not cut in)
    std::vector<uint8_t> lake;        // G * G
    struct Pond { glm::vec2 mid{ 0 }; float level = 0; int area = 0; };
    std::vector<Pond> ponds;          // ponds and small lakes: still water of their own, away from the rivers
    std::vector<int8_t> pond;         // G * G: which pond a sample is in (-1: none)
    float lakeLevel = 0;
    glm::vec2 lakeMid{ 0 }, gate{ 0 }, outlet{ 0 };
    Line river;                       // lake (index 0) to the gate
    std::vector<Line> tribs;          // each from its source down to the river or lake
    std::vector<Fall> falls;          // the big ones (gorges round them; the preview)
    std::vector<glm::vec2> steps;     // every step in the water, big or small (samples)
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
// A* with 16 directions (one out and one aside, two out and one aside):
// paths turn at any of 16 angles, not only at 45 degrees (Eddie, 2026-12-02:
// "the river path looks pretty angular"). A step costs its length times what
// the cell it lands on costs (and the cell a long step passes over)
inline std::vector<int> astar16(int W, int start, const std::function<bool(int)>& goal, const std::function<float(int)>& cost, const std::function<float(int)>& h) {
    const int n = W * W;
    std::vector<float> g((size_t)n, 1e30f);
    std::vector<int> from((size_t)n, -1);
    std::vector<uint8_t> done((size_t)n, 0);
    using Q = std::pair<float, int>;
    std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
    g[(size_t)start] = 0; open.push({ h(start), start });
    static const int D[16][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 },
                                  { 2, 1 }, { 1, 2 }, { -1, 2 }, { -2, 1 }, { -2, -1 }, { -1, -2 }, { 1, -2 }, { 2, -1 } };
    int end = -1;
    while (!open.empty()) {
        const int i = open.top().second; open.pop();
        if (done[(size_t)i]) continue;
        done[(size_t)i] = 1;
        if (i != start && goal(i)) { end = i; break; }
        const int x = i % W, y = i / W;
        for (const auto& d : D) {
            const int X = x + d[0], Y = y + d[1];
            if (X < 0 || Y < 0 || X >= W || Y >= W) continue;
            const int j = Y * W + X;
            if (done[(size_t)j]) continue;
            const float len = std::sqrt((float)(d[0] * d[0] + d[1] * d[1]));
            float c = len * cost(j);
            if (std::abs(d[0]) + std::abs(d[1]) == 3) c = len * 0.5f * (cost(j) + cost((y + d[1] / 2) * W + x + d[0] / 2));
            const float ng = g[(size_t)i] + c;
            if (ng < g[(size_t)j]) { g[(size_t)j] = ng; from[(size_t)j] = i; open.push({ ng + h(j), j }); }
        }
    }
    std::vector<int> path;
    if (end < 0) return { start };
    for (int i = end; i >= 0; i = from[(size_t)i]) path.push_back(i);
    std::reverse(path.begin(), path.end());
    return path;
}
// A path's small wiggles smoothed away: each point moved toward the average
// of its neighbours within `r` points, `passes` times (the ends stay). A
// trace's grid steps leave kinks every sample or so; on a river wider than
// that, columns on a kink's inside flip between the stretches either side
inline std::vector<glm::vec2> smoothPath(std::vector<glm::vec2> p, int r, int passes) {
    if (p.size() < 3) return p;
    for (int it = 0; it < passes; it++) {
        std::vector<glm::vec2> q = p;
        for (size_t k = 1; k + 1 < p.size(); k++) {
            const int a = std::max(0, (int)k - r), b = std::min((int)p.size() - 1, (int)k + r);
            const int rr = std::min((int)k - a, b - (int)k);          // (symmetric: the ends don't pull it)
            glm::vec2 sum(0); int cnt = 0;
            for (int j = (int)k - rr; j <= (int)k + rr; j++) { sum += p[(size_t)j]; cnt++; }
            q[k] = sum / (float)cnt;
        }
        p.swap(q);
    }
    return p;
}
// Evenly spaced points (every `step` samples) along a path
inline std::vector<glm::vec2> resample(const std::vector<glm::vec2>& p, float step) {
    if (p.size() < 2) return p;
    std::vector<glm::vec2> out{ p.front() };
    float carry = 0.0f;
    for (size_t k = 1; k < p.size(); k++) {
        const glm::vec2 a = p[k - 1], b = p[k];
        const float L = glm::length(b - a);
        float t = step - carry;
        while (t <= L) { out.push_back(a + (b - a) * (t / L)); t += step; }
        carry = L - (t - step);
    }
    if (glm::length(out.back() - p.back()) > step * 0.3f) out.push_back(p.back()); else out.back() = p.back();
    return out;
}
// Meanders: each point pushed aside along the path's normal by a smooth
// wave (noise along its length), `amp(k)` samples at most there; the
// ends stay where they are. Then smoothed again
inline std::vector<glm::vec2> meander(const std::vector<glm::vec2>& p, const Noise& N, float wavelength, const std::function<float(size_t, glm::vec2)>& amp) {
    if (p.size() < 8) return p;
    std::vector<glm::vec2> out = p;
    float arc = 0.0f;
    for (size_t k = 1; k + 1 < p.size(); k++) {
        arc += glm::length(p[k] - p[k - 1]);
        const size_t a = k >= 3 ? k - 3 : 0, b = std::min(p.size() - 1, k + 3);
        glm::vec2 t = p[b] - p[a];
        if (glm::length(t) < 1e-4f) continue;
        t = glm::normalize(t);
        const glm::vec2 nrm(-t.y, t.x);
        const float wave = N.fbm(arc / wavelength + 41.7f, 3.3f, 3) * 1.8f;
        out[k] = p[k] + nrm * std::clamp(wave, -1.0f, 1.0f) * amp(k, p[k]);
    }
    return chaikin(out);
}

// ── The water: one owner ──────────────────────────────────
// Every level is settled here, once, from the lake down, and the land is
// made to hold it (Eddie, 2026-12-01: "one owner for water"; the tabled
// bug: the lake at 257 and its river leaving at 243, streams joining 14
// up, water beside lower dry ground):
//   the lake    its level as flooded; the land round it rises to it (a
//               gentle ramp), so its shore holds it all the way round
//   the river   leaves the lake at the lake's level; downstream its level
//               never rises, and never stands more than FILL above the
//               land under it (the generator banks it up that much)
//   streams     from their source down, the same; they end in the river
//               (or the lake) at exactly that water's level
//   steps       where a line drops faster than 0.2 voxels per voxel, the
//               drop is one step (a waterfall, or a cascade's ledge on a
//               steep stream) held by a rock lip; anywhere else the water
//               slopes a voxel at most from one column to the next
// The generator then cuts the beds and banks the shores to these levels.
// (lakeShore, settleLine, settleStream, streamClearOfLake, finishWater)
// (Claude, 2026-12-01)
inline void lakeShore(Chart& C) {
    constexpr int G = Chart::G;
    const int n = G * G;
    std::vector<float> d((size_t)n, 1e6f);
    for (int i = 0; i < n; i++) if (C.lake[(size_t)i]) d[(size_t)i] = 0;
    auto relax = [&](int i, int j, float c) { if (d[(size_t)j] + c < d[(size_t)i]) d[(size_t)i] = d[(size_t)j] + c; };
    for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { const int i = y * G + x; if (x > 0) relax(i, i - 1, 1); if (y > 0) { relax(i, i - G, 1); if (x > 0) relax(i, i - G - 1, 1.414f); if (x < G - 1) relax(i, i - G + 1, 1.414f); } }
    for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) { const int i = y * G + x; if (x < G - 1) relax(i, i + 1, 1); if (y < G - 1) { relax(i, i + G, 1); if (x < G - 1) relax(i, i + G + 1, 1.414f); if (x > 0) relax(i, i + G - 1, 1.414f); } }
    const float ramp = 70.0f / C.P.cellVox;                  // samples: about 70 voxels of shore
    const float top = C.lakeLevel + 1.5f / C.P.yScale;       // a voxel and a half above the water
    for (int i = 0; i < n; i++) {
        if (C.lake[(size_t)i] || d[(size_t)i] > ramp + 1) continue;
        const float g = 1.0f - smooth(0.0f, 1.0f, (d[(size_t)i] - 0.5f) / ramp);
        if (C.H[(size_t)i] < top) C.H[(size_t)i] += (top - C.H[(size_t)i]) * g;
    }
}
// A line's steps: where a segment drops faster than SLOPE_MAX along it
inline void settleSteps(Line& l, const Chart& C) {
    constexpr float SLOPE_MAX = 0.2f;
    const size_t n = l.pts.size();
    l.step.assign(n, 0);
    for (size_t k = 0; k + 1 < n; k++) {
        const float drop = (l.level[k] - l.level[k + 1]) * C.P.yScale;
        const float len = glm::length(l.pts[k + 1] - l.pts[k]) * C.P.cellVox;
        if (drop > 0.5f && drop > len * SLOPE_MAX) l.step[k] = 1;
    }
}
// A line's levels: from `start` down, never rising, never more than FILL
// over the land under it; if `end` is given (a stream's join) never below
// it, and ending on it. Then its steps
inline void settleLine(Line& l, const Chart& C, float start, bool fromStart, float end, bool toEnd,
                       const std::function<float(glm::vec2)>& waterAt = {}, float cut = 0.55f) {
    const float margin = 1.5f / C.P.yScale, fill = 4.0f / C.P.yScale;
    const size_t n = l.pts.size();
    l.level.assign(n, 0.0f);
    float L = fromStart ? start : 1e9f;
    auto inLake = [&](glm::vec2 q) {   // (in the lake or at its edge: its floor isn't the land under the water)
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            const int x = std::clamp((int)q.x + dx, 0, Chart::G - 1), y = std::clamp((int)q.y + dy, 0, Chart::G - 1);
            if (C.lake[(size_t)(y * Chart::G + x)]) return true;
        }
        return false;
    };
    for (size_t k = 0; k < n; k++) {
        const float under = inLake(l.pts[k]) ? std::max(C.lakeLevel, C.at(C.H, l.pts[k].x, l.pts[k].y) - margin)
                                             : C.at(C.H, l.pts[k].x, l.pts[k].y) - margin;
        if (!(fromStart && k == 0)) L = std::min(L, under + fill);
        l.level[k] = L;
    }
    // Through a bend tighter than the water is wide, the level holds: on the
    // inside of it, columns side by side belong to stretches of the line far
    // apart along it, and no slope is gentle enough there. What it would have
    // dropped, it drops after the bend (a step, if that's steep)
    if (n > 8 && !l.width.empty()) {
        std::vector<uint8_t> tight(n, 0);
        for (size_t k = 3; k + 3 < n; k++) {
            const glm::vec2 a = l.pts[k] - l.pts[k - 3], b = l.pts[k + 3] - l.pts[k];
            const float la = glm::length(a), lb = glm::length(b);
            if (la <= 0 || lb <= 0) continue;
            const float ang = std::acos(std::clamp(glm::dot(a, b) / (la * lb), -1.0f, 1.0f));
            const float radius = ang > 1e-4f ? (la + lb) * 0.5f / ang : 1e9f;
            if (radius < l.width[k] * cut * 1.4f + 1.0f) for (size_t j = k - 3; j <= k + 3; j++) tight[j] = 1;
        }
        // and a line that folds back near itself (a hairpin, a loop's neck): two
        // stretches whose water touches though far apart along it hold one level
        for (size_t i = 0; i < n; i++)
            for (size_t j = i + 4; j < n && l.arc[j] - l.arc[i] < 60.0f; j++) {
                const float d = glm::length(l.pts[j] - l.pts[i]);
                const float reach = (l.width[i] + l.width[j]) * cut + 3.0f / C.P.cellVox;
                if (d < reach && l.arc[j] - l.arc[i] > d * 1.6f + reach) for (size_t k = i; k <= j; k++) tight[k] = 1;
            }
        for (size_t k = 1; k < n; k++) if (tight[k]) l.level[k] = l.level[k - 1];
    }
    if (toEnd) {
        // inside the water it joins it's that water, at that water's level right there
        // (a stream entering a river at a slant, or running along inside its edge,
        // meets it at several levels); upstream of where it first meets it, never below that
        size_t first = n;
        std::vector<float> there(n, -1e9f);
        if (waterAt) for (size_t k = 0; k < n; k++) { there[k] = waterAt(l.pts[k]); if (there[k] > -1e8f && first == n) first = k; }
        if (first < n) end = there[first];
        for (size_t k = 0; k < n; k++) {
            if (k < first) l.level[k] = std::max(l.level[k], end);
            else l.level[k] = there[k] > -1e8f ? there[k] : std::max(std::min(l.level[k], l.level[k - 1]), end);
        }
        if (first == n) l.level.back() = end;
    }
    // steps: a segment dropping faster than SLOPE_MAX along it drops all at once.
    // (Gentle water slopes; on the inside of a tight bend the columns crowd
    // together along the line, up to four or five to one, so a gentle slope
    // there is still at most a voxel from one column to the next)
    settleSteps(l, C);
}
// A stream's levels: down to the water it runs into (the lake, or the
// river where it joins: settle the river first), at that water's level
inline void settleStream(Line& t, const Chart& C) {
    const glm::vec2 e = t.pts.back();
    float into = C.lakeLevel;
    const size_t ei = (size_t)(std::min(Chart::G - 1, (int)e.y) * Chart::G + std::min(Chart::G - 1, (int)e.x));
    if (!C.pond.empty() && C.pond[ei] == 0) into = C.ponds[0].level;                       // (the basin)
    else if (!C.lake[ei]) {
        float best = 1e9f;
        for (size_t k = 0; k < C.river.pts.size(); k++) { const float d = glm::length(C.river.pts[k] - e); if (d < best) { best = d; into = C.river.level[k]; } }
    }
    // (and the stream's own width out from it: a stream point that near has its water
    // touching the river's, so stands at the river's level; 2026-12-02, a canyon seed's
    // stream held a bench's level right up beside the river)
    float reachOut = 0.0f;
    for (size_t k = t.width.size() > 6 ? t.width.size() - 6 : 0; k < t.width.size(); k++) reachOut = std::max(reachOut, t.width[k] * C.P.streamCut);
    // in the water it joins, and that water's level there: the lake (a sample of it, or
    // next to one), or within the river as cut (and a voxel): the river's level at the
    // nearest point of its line, as the generator reads it. -1e9: not in it
    auto waterAt = [&](glm::vec2 q) -> float {
        const int G = Chart::G;
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            const int x = std::clamp((int)q.x + dx, 0, G - 1), y = std::clamp((int)q.y + dy, 0, G - 1);
            if (C.lake[(size_t)(y * G + x)] && glm::length(glm::vec2(x + 0.5f, y + 0.5f) - q) < 1.2f) return C.lakeLevel;
            if (!C.pond.empty() && C.pond[(size_t)(y * G + x)] == 0 && glm::length(glm::vec2(x + 0.5f, y + 0.5f) - q) < 1.2f) return C.ponds[0].level;
        }
        float best = 1e9f, lv = -1e9f;
        for (size_t k = 0; k + 1 < C.river.pts.size(); k++) {
            const glm::vec2 a = C.river.pts[k], ab = C.river.pts[k + 1] - a;
            const float L2 = glm::dot(ab, ab);
            const float u = L2 > 0 ? std::clamp(glm::dot(q - a, ab) / L2, 0.0f, 1.0f) : 0.0f;
            const float w = (C.river.width[k] + (C.river.width[k + 1] - C.river.width[k]) * u) * C.P.riverCut + 1.0f / C.P.cellVox + reachOut;
            const float d = glm::length(a + ab * u - q);
            if (d < w && d - w < best) { best = d - w; lv = C.river.levelAt(k, u); }
        }
        return lv;
    };
    settleLine(t, C, 0, false, into, true, waterAt, C.P.streamCut);
}
// A stream may not run past the lake lower than the lake's water (the
// lake would spill into it): none of its points within two samples of the
// lake below the lake's level, but where it runs into the lake
inline bool streamClearOfLake(const Line& t, const Chart& C) {
    const int G = Chart::G;
    for (size_t k = 0; k < t.pts.size(); k++) {
        if (t.level[k] >= C.lakeLevel - 0.5f / C.P.yScale) continue;
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
            const int x = std::clamp((int)t.pts[k].x + dx, 0, G - 1), y = std::clamp((int)t.pts[k].y + dy, 0, G - 1);
            if (C.lake[(size_t)(y * G + x)]) return false;
        }
    }
    return true;
}
// Streams don't cross or touch each other (each runs on its own to the
// river or the lake): none of its water near another's but where both are
// in the river or lake they run into
inline bool streamClearOfStreams(const Line& t, const Chart& C) {
    auto inBig = [&](glm::vec2 q) {   // (in or at the lake, or within the river as cut)
        const int G = Chart::G;
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
            const int x = std::clamp((int)q.x + dx, 0, G - 1), y = std::clamp((int)q.y + dy, 0, G - 1);
            if (C.lake[(size_t)(y * G + x)]) return true;
        }
        for (size_t k = 0; k + 1 < C.river.pts.size(); k++) {
            const glm::vec2 a = C.river.pts[k], ab = C.river.pts[k + 1] - a;
            const float L2 = glm::dot(ab, ab);
            const float u = L2 > 0 ? std::clamp(glm::dot(q - a, ab) / L2, 0.0f, 1.0f) : 0.0f;
            if (glm::length(a + ab * u - q) < C.river.width[k] * C.P.riverCut + 3.0f / C.P.cellVox) return true;
        }
        return false;
    };
    for (const Line& o : C.tribs)
        for (const glm::vec2& p : t.pts)
            for (const glm::vec2& q : o.pts) {
                const float reach = (t.width.empty() ? 0.7f : t.width[0]) * C.P.streamCut * 2.0f + 4.0f / C.P.cellVox;
                if (glm::length(p - q) < reach && !inBig(p) && !inBig(q)) return false;
            }
    return true;
}
// Every step in the water, and the big falls among them (a drop over
// P.falls within a short way)
inline void finishWater(Chart& C) {
    const float total = std::max(1.0f, C.river.arc.back());
    C.steps.clear(); C.falls.clear();
    auto stepsOf = [&](const Line& l) {
        for (size_t k = 0; k + 1 < l.pts.size(); k++) if (l.step[k]) C.steps.push_back(l.pts[k] + (l.pts[k + 1] - l.pts[k]) * Line::STEP_AT);
    };
    stepsOf(C.river);
    for (const Line& t : C.tribs) stepsOf(t);
    const Line& r = C.river;
    for (size_t k = 0; k < r.pts.size(); k++) {
        size_t j = k; while (j + 1 < r.pts.size() && r.arc[j + 1] - r.arc[k] < 10) j++;
        const float drop = r.level[k] - r.level[j];
        if (drop > C.P.falls && (C.falls.empty() || r.arc[k] - C.falls.back().t * total > 22))
            C.falls.push_back({ r.pts[k], drop, r.arc[k] / total });
    }
}

// ── Ponds and small lakes ─────────────────────────────────
// Eddie (2026-12-02): "give us some more lakes and ponds". Each sits in a
// hollow of the valley floor, flooded out from its lowest point to its
// size like the big lake, with its own level; its floor deepened a little
// and its shore raised gently to hold it (as lakeShore). They're kept
// well away from the river, the streams, the big lake and each other
// (nothing runs in or out: still water), so no water meets water at
// another level. Placed after the water's settled. (Claude, 2026-12-02)
// Flood a pond out from sample `start` to `target` samples, lowest ground
// first, and make it: its level, its floor deepened, its shore raised
// gently to hold it. ok(c): may it reach sample c. noSpill: refuse one
// that would spill (ground beside it more than a couple of voxels lower
// than its water). False: not made
inline bool floodPond(Chart& C, int start, int target, const std::function<bool(int)>& ok, bool noSpill = false) {
    constexpr int G = Chart::G;
    const int n = G * G;
    std::vector<int> cells;
    std::vector<uint8_t> seen((size_t)n, 0);
    using Q = std::pair<float, int>;
    std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
    open.push({ C.H[(size_t)start], start }); seen[(size_t)start] = 1;
    float level = 0.0f;
    while (!open.empty() && (int)cells.size() < target) {
        const auto [hv, c] = open.top(); open.pop();
        if ((ok && !ok(c)) || C.lake[(size_t)c] || C.pond[(size_t)c] >= 0) return false;
        cells.push_back(c); level = std::max(level, hv);
        const int cx = c % G, cy = c / G;
        const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        for (auto& o : nb) {
            const int X = cx + o[0], Y = cy + o[1];
            if (X < 2 || Y < 2 || X >= G - 2 || Y >= G - 2) return false;
            const int j = Y * G + X;
            if (!seen[(size_t)j]) { seen[(size_t)j] = 1; open.push({ C.H[(size_t)j], j }); }
        }
    }
    if ((int)cells.size() < target) return false;
    const int8_t id = (int8_t)C.ponds.size();
    std::vector<uint8_t> in((size_t)n, 0);
    for (int c : cells) in[(size_t)c] = 1;
    if (noSpill)
        for (int c : cells) {
            const int cx = c % G, cy = c / G;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                const int j = (cy + dy) * G + cx + dx;
                if (!in[(size_t)j] && C.H[(size_t)j] < level - 2.5f / C.P.yScale) return false;   // (a low lip the shore raises a little: fine)
            }
        }
    Chart::Pond pd;
    pd.level = level; pd.area = (int)cells.size();
    glm::vec2 m(0);
    for (int c : cells) {
        C.pond[(size_t)c] = id;
        C.H[(size_t)c] = std::min(C.H[(size_t)c], level - 0.004f);   // (its floor under the water)
        m += glm::vec2(c % G + 0.5f, c / G + 0.5f);
    }
    pd.mid = m / (float)cells.size();
    C.ponds.push_back(pd);
    // its shore rises gently to hold it (as the lake's)
    std::vector<float> pdist((size_t)n, 1e6f);
    for (int c : cells) pdist[(size_t)c] = 0;
    auto relax = [&](int i, int j, float cc) { if (pdist[(size_t)j] + cc < pdist[(size_t)i]) pdist[(size_t)i] = pdist[(size_t)j] + cc; };
    for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { const int i = y * G + x; if (x > 0) relax(i, i - 1, 1); if (y > 0) { relax(i, i - G, 1); if (x > 0) relax(i, i - G - 1, 1.414f); if (x < G - 1) relax(i, i - G + 1, 1.414f); } }
    for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) { const int i = y * G + x; if (x < G - 1) relax(i, i + 1, 1); if (y < G - 1) { relax(i, i + G, 1); if (x < G - 1) relax(i, i + G + 1, 1.414f); if (x > 0) relax(i, i + G - 1, 1.414f); } }
    const float ramp = 70.0f / C.P.cellVox;
    const float top = level + 1.5f / C.P.yScale;
    for (int k = 0; k < n; k++) {
        if (in[(size_t)k] || pdist[(size_t)k] > ramp + 1) continue;
        const float g = 1.0f - smooth(0.0f, 1.0f, (pdist[(size_t)k] - 0.5f) / ramp);
        if (C.H[(size_t)k] < top) C.H[(size_t)k] += (top - C.H[(size_t)k]) * g;
    }
    return true;
}
inline void addPonds(Chart& C, Rng& R) {
    constexpr int G = Chart::G;
    const int n = G * G;
    if (C.pond.size() != (size_t)n) C.pond.assign((size_t)n, -1);
    // how far from running water, the big lake and the basin (samples)
    std::vector<float> d((size_t)n, 1e6f);
    auto mark = [&](glm::vec2 q) { const int x = std::clamp((int)q.x, 0, G - 1), y = std::clamp((int)q.y, 0, G - 1); d[(size_t)(y * G + x)] = 0; };
    for (const glm::vec2& q : C.river.pts) mark(q);
    for (const Line& t : C.tribs) for (const glm::vec2& q : t.pts) mark(q);
    for (int i = 0; i < n; i++) if (C.lake[(size_t)i] || C.pond[(size_t)i] >= 0) d[(size_t)i] = 0;
    auto chamfer = [&](std::vector<float>& f) {
        auto relax = [&](int i, int j, float c) { if (f[(size_t)j] + c < f[(size_t)i]) f[(size_t)i] = f[(size_t)j] + c; };
        for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { const int i = y * G + x; if (x > 0) relax(i, i - 1, 1); if (y > 0) { relax(i, i - G, 1); if (x > 0) relax(i, i - G - 1, 1.414f); if (x < G - 1) relax(i, i - G + 1, 1.414f); } }
        for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) { const int i = y * G + x; if (x < G - 1) relax(i, i + 1, 1); if (y < G - 1) { relax(i, i + G, 1); if (x < G - 1) relax(i, i + G + 1, 1.414f); if (x > 0) relax(i, i + G - 1, 1.414f); } }
    };
    chamfer(d);
    const float ramp = 70.0f / C.P.cellVox;                  // (its shore, as the lake's)
    const float clear = ramp + 6.0f;                         // samples from other water, shore and all
    int tries = 0;
    const int want = (int)C.ponds.size() + C.P.ponds;     // (the basin is already the first)
    while ((int)C.ponds.size() < want && tries++ < 600) {
        int x = 12 + (int)(R() * (G - 24)), y = 12 + (int)(R() * (G - 24));
        int i = y * G + x;
        if (d[(size_t)i] < clear + 6.0f || C.H[(size_t)i] > 0.5f) continue;     // (the floor and low benches, not the mountains)
        // down to the lowest point near
        for (int step = 0; step < 12; step++) {
            int best = i;
            for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                const int j = std::clamp(i / G + dy, 1, G - 2) * G + std::clamp(i % G + dx, 1, G - 2);
                if (C.H[(size_t)j] < C.H[(size_t)best]) best = j;
            }
            if (best == i) break;
            i = best;
        }
        if (d[(size_t)i] < clear) continue;
        bool nearOther = false;
        for (const Chart::Pond& o : C.ponds) nearOther = nearOther || glm::length(o.mid - glm::vec2(i % G + 0.5f, i / G + 0.5f)) < 2.0f * clear;
        if (nearOther) continue;
        // flood it out to its size (a pond to a small lake), lowest ground first; given up if it
        // reaches towards other water, or spills (a pond sits in a hollow that holds it: nothing
        // round it lower than its water, so no shore needs raising to hold it)
        const int target = 14 + (int)(R() * 80.0f);
        floodPond(C, i, target, [&](int c) { return d[(size_t)c] >= clear; }, true);
    }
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
        // (no gap in the rim: Eddie, 2026-12-02: "the final outlet ... something besides a big
        // cliff. Maybe a basin lake. Having it all walled off is good". The river ends in a
        // basin lake at the valley's low end, inside the ring)
        const float gap = 0.0f;
        const float bd = std::hypot(u - C.exitX, (v - BASIN_V) * 1.2f) / (0.05f + P.basin * 2.2f);
        const float ridges = N.ridged(u * 5, v * 5, 5);
        const float r = std::clamp((1 - v) + 0.05f * N2.fbm(u * 4 + 3, v * 2 - 5, 3) + 0.09f * N.fbm(u * 1.7f - 7.7f, v * 1.3f + 4.4f, 3), 0.0f, 1.0f);
        const float q = r * (float)P.benches, fq = q - std::floor(q);
        const float terr = (std::floor(q) + smooth(P.benchEdge, 1.0f, fq)) / (float)P.benches;
        float h = 0.08f + P.tilt * terr * 0.55f;
        h += rim * (0.5f + 0.45f * ridges) * P.rimH;
        h += (0.05f + 0.1f * P.rough) * N.fbm(u * 6 + 4, v * 6 - 2, 5);
        const float ld = std::hypot(u - lakeX, (v - lakeY) * 1.15f) / (0.06f + P.lake * 1.6f);
        h -= 0.07f * std::exp(-ld * ld * 1.5f);
        h -= 0.06f * std::exp(-bd * bd * 1.5f);         // (the basin's hollow)
        // foothills: spurs off the rim reaching into the valley, and rolling ground between
        // (for erosion to carve into ravines; the floor was a flat plain)
        { const float hills = 0.17f;
          const float spur = N2.ridged(wu * 7.0f + 2.1f, wv * 7.0f - 8.4f, 4);
          h += hills * (0.35f + 0.65f * rim) * (spur * 0.8f + 0.4f * N.fbm(u * 11 - 6, v * 11 + 2, 3)) * (1.0f - 0.6f * smooth(0.0f, 0.12f, gap)) * smooth(0.9f, 2.2f, ld) * smooth(0.9f, 2.0f, bd); }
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
        // (canyon country's benches are flat: flooded lowest first, the lake ran a long way
        // down one, eating the river; there it stays in its hollow, about as far out as that goes)
        const float reach = P.style == STYLE_CANYON ? (0.06f + P.lake * 1.6f) * G : 1e9f;
        auto key = [&](int j) { return C.H[(size_t)j]; };
        open.push({ key(best), best }); seen[(size_t)best] = 1;
        float spill = 1e9f;   // (the lowest ground past its reach: filled higher, it would spill there)
        while (!open.empty() && lakeArea < target) {
            const int i = open.top().second;
            if (C.H[(size_t)i] > spill && lakeArea > target / 4) break;
            open.pop();
            C.lake[(size_t)i] = 1; lakeArea++; C.lakeLevel = std::max(C.lakeLevel, C.H[(size_t)i]);
            const int x = i % G, y = i / G;
            const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (auto& o : nb) {
                const int X = x + o[0], Y = y + o[1];
                if (X < 1 || Y < 1 || X >= G - 1 || Y >= G - 1) continue;
                const int j = Y * G + X;
                if (seen[(size_t)j]) continue;
                if (std::hypot((float)(X - cx), (float)(Y - cy) * 1.15f) >= reach) { spill = std::min(spill, C.H[(size_t)j]); continue; }
                seen[(size_t)j] = 1; open.push({ key(j), j });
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
    lakeShore(C);                                   // (the shore holds the lake all round)
    // ── the basin lake: where the river ends, at the valley's low end (the first of the ponds)
    C.pond.assign((size_t)n, -1); C.ponds.clear();
    {
        const int cx = std::clamp((int)std::lround(C.exitX * G), 8, G - 9), cy = (int)std::lround(BASIN_V * G);
        int best = cy * G + cx; float bh = 1e9f;
        // the lowest ground round there, inside the map (a column off its edge would wrap round)
        // and well clear of the high lake (on some seeds it reaches a long way south)
        // (40 samples, about 480 voxels, from it: a real climb between them)
        std::vector<float> ld((size_t)n, 1e6f);
        for (int i = 0; i < n; i++) if (C.lake[(size_t)i]) ld[(size_t)i] = 0;
        { auto relax = [&](int i, int j, float c) { if (ld[(size_t)j] + c < ld[(size_t)i]) ld[(size_t)i] = ld[(size_t)j] + c; };
          for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { const int i = y * G + x; if (x > 0) relax(i, i - 1, 1); if (y > 0) { relax(i, i - G, 1); if (x > 0) relax(i, i - G - 1, 1.414f); if (x < G - 1) relax(i, i - G + 1, 1.414f); } }
          for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) { const int i = y * G + x; if (x < G - 1) relax(i, i + 1, 1); if (y < G - 1) { relax(i, i + G, 1); if (x < G - 1) relax(i, i + G + 1, 1.414f); if (x > 0) relax(i, i + G - 1, 1.414f); } } }
        float clearOf = 40.0f;
        for (int tries = 0; tries < 4 && bh > 1e8f; tries++, clearOf *= 0.75f)
            for (int reach = 12; reach <= 72 && bh > 1e8f; reach += 12)
                for (int y = std::max(3, cy - reach); y <= std::min(G - 4, cy + reach); y++)
                    for (int x = std::max(3, cx - reach); x <= std::min(G - 4, cx + reach); x++) {
                        const int i = y * G + x;
                        if (ld[(size_t)i] > clearOf && C.H[(size_t)i] < bh) { bh = C.H[(size_t)i]; best = i; }
                    }
        // (it must be there: if its flood would reach the lake or the edge, smaller)
        int target = (int)std::lround(P.basin * n);
        while (!floodPond(C, best, target, {}) && target > 3) target = std::max(3, target * 2 / 3);
        if (C.ponds.empty()) { Chart::Pond pd; pd.level = C.H[(size_t)best] + 0.002f; pd.area = 1; pd.mid = { best % G + 0.5f, best / G + 0.5f }; C.ponds.push_back(pd); C.pond[(size_t)best] = 0; }
    }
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
    // the river: traced on the full chart with 16 directions (Eddie, 2026-12-02: "the river path
    // looks pretty angular and consistently wide": it was traced on the half grid with 8, then
    // rounded twice), then meandering and its width varying (pools and narrows)
    auto riverCostG = [&](int i) {
        const int x = i % G, y = i / G;
        const float floor = 0.08f + P.tilt * (1 - y / (float)G) * 0.55f;
        return 1 + 60 * std::pow(std::max(0.0f, C.H[(size_t)i] - floor - 0.04f), 1.5f)
                 + P.wind * 26 * std::min(1.0f, std::fabs(N2.fbm(x / (float)G * 3.2f, y / (float)G * 3.2f, 3)) * 3);
    };
    // (from the basin lake up to the high lake: the basin's sample nearest the outlet)
    int fromG = 0; { float bb = 1e9f;
        for (int i = 0; i < n; i++) if (C.pond[(size_t)i] == 0) { const float d = std::hypot((float)(i % G - outlet % G), (float)(i / G - outlet / G)); if (d < bb) { bb = d; fromG = i; } } }
    std::vector<int> pg = astar16(G, fromG, [&](int i) { return i == outlet || C.lake[(size_t)i]; }, riverCostG,
                                  [&](int i) { return std::hypot((float)(i % G - outlet % G), (float)(i / G - outlet / G)); });
    std::vector<glm::vec2> rp;
    for (auto it = pg.rbegin(); it != pg.rend(); ++it) {          // (lake first; it ends where it reaches the basin)
        rp.push_back({ *it % G + 0.5f, *it / G + 0.5f });
        if (C.pond[(size_t)*it] == 0) break;
    }
    rp = smoothPath(resample(chaikin(chaikin(chaikin(rp))), 0.5f), 6, 4);
    {   // meanders: wide on the flat floor, tight where the land is steep (a gorge), none
        // at the lake or the gate; never into the lake or off the map
        const float total0 = (float)rp.size() * 0.5f;
        rp = meander(rp, N2, 9.0f, [&](size_t k, glm::vec2 q) {
            const float along = (float)k * 0.5f;
            const float ends = smooth(2.0f, 10.0f, along) * smooth(2.0f, 10.0f, total0 - along);
            const float gx = C.at(C.H, q.x + 1, q.y) - C.at(C.H, q.x - 1, q.y), gy = C.at(C.H, q.x, q.y + 1) - C.at(C.H, q.x, q.y - 1);
            const float steep = std::sqrt(gx * gx + gy * gy) * 0.5f * P.yScale / P.cellVox;   // voxels a voxel
            float a = (0.6f + 2.6f * (1.0f - smooth(0.08f, 0.5f, steep))) * ends;
            for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) {
                const int x = std::clamp((int)q.x + dx, 0, G - 1), y = std::clamp((int)q.y + dy, 0, G - 1);
                if (C.lake[(size_t)(y * G + x)] || C.pond[(size_t)(y * G + x)] == 0) a = std::min(a, std::max(0.0f, std::hypot((float)dx, (float)dy) - 2.0f) * 0.4f);
            }
            return std::min(a, std::min(q.x, (float)G - q.x) - 3.0f);
        });
        rp = smoothPath(resample(rp, 0.5f), 4, 3);
        rp = resample(rp, 0.5f);
    }
    C.river.pts = rp;
    C.gate = C.river.pts.back();
    measure(C.river);
    const float total = std::max(1.0f, C.river.arc.back());
    for (size_t k = 0; k < C.river.pts.size(); k++) {   // wider downstream; pools and narrows along it
        const float vary = 1.0f + 0.38f * std::clamp(N.fbm(C.river.arc[k] / 7.0f + 63.1f, 9.4f, 2) * 1.8f, -1.0f, 1.0f);
        C.river.width.push_back((1.2f + 3.6f * (C.river.arc[k] / total)) * vary);
    }
    {   // its level: from the lake's down, ending at the basin's (inside the basin it's the basin)
        const float basinLevel = C.ponds[0].level;
        // (where its water touches the basin's: within its own cut width and the basin's softened
        // shore of a basin sample; from there on it's at the basin's level, even meandering along it)
        auto inBasin = [&](glm::vec2 q) -> float {
            float best = 1e9f; size_t kk = 0;
            for (size_t k = 0; k < C.river.pts.size(); k++) { const float d = glm::length(C.river.pts[k] - q); if (d < best) { best = d; kk = k; } }
            const float reach = C.river.width[kk] * P.riverCut + 2.0f;
            const int r = (int)std::ceil(reach);
            for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) {
                const int x = std::clamp((int)q.x + dx, 0, G - 1), y = std::clamp((int)q.y + dy, 0, G - 1);
                if (C.pond[(size_t)(y * G + x)] == 0 && glm::length(glm::vec2(x + 0.5f, y + 0.5f) - q) < reach) return basinLevel;
            }
            return -1e9f;
        };
        settleLine(C.river, C, C.lakeLevel, true, basinLevel, true, inBasin, P.riverCut);
    }
    // ── tributaries
    {
        std::vector<uint8_t> onRiver((size_t)(A * A), 0), byLake((size_t)(A * A), 0), byStream((size_t)(A * A), 0), basinA((size_t)(A * A), 0);
        for (int i = 0; i < n; i++) if (C.pond[(size_t)i] == 0) basinA[(size_t)(((i / G) >> 1) * A + ((i % G) >> 1))] = 1;   // (streams may end in the basin too)
        for (int y = 0; y < A; y++) for (int x = 0; x < A; x++) {      // (the lake's shore on the coarse grid: two cells round it)
            if (lakeA[(size_t)(y * A + x)]) continue;
            for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) {
                const int X = std::clamp(x + dx, 0, A - 1), Y = std::clamp(y + dy, 0, A - 1);
                if (lakeA[(size_t)(Y * A + X)]) byLake[(size_t)(y * A + x)] = 1;
            }
        }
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
            // traced, settled and checked; if it runs past the lake below the lake's
            // level, traced again keeping off the lake's shore (to the river), else dropped
            Line t;
            bool ok = false;
            for (int pass = 0; pass < 2 && !ok; pass++) {
            const bool shy = pass == 1;
            std::vector<int> p = astar(A, si, [&](int i) { return onRiver[(size_t)i] || basinA[(size_t)i] || (!shy && lakeA[(size_t)i]); },
                [&](int i) { return (shy && (byLake[(size_t)i] || lakeA[(size_t)i]) ? 1e4f : 0.0f) + (byStream[(size_t)i] && !onRiver[(size_t)i] ? 1e4f : 0.0f) + 1 + 30 * std::pow(std::max(0.0f, Ha[(size_t)i] - 0.1f), 1.5f) + P.wind * 20 * std::min(1.0f, channel(i % A, i / A, off) * 3); },
                [](int) { return 0.0f; });
            if (p.size() < 6) break;
            t = Line();
            for (int i : p) t.pts.push_back({ (i % A + 0.5f) * 2, (i / A + 0.5f) * 2 });
            t.pts = smoothPath(resample(chaikin(chaikin(chaikin(t.pts))), 0.5f), 4, 3);
            {   // a little meander, none at its ends
                const float total0 = (float)t.pts.size() * 0.5f;
                t.pts = resample(meander(t.pts, N, 5.0f, [&](size_t k, glm::vec2) {
                    const float along = (float)k * 0.5f;
                    return 0.7f * smooth(1.0f, 5.0f, along) * smooth(1.0f, 5.0f, total0 - along);
                }), 0.5f);
            }
            // it ends in the water it joins: in the lake (its nearest sample, when it stopped at
            // the lake on the coarse grid), else on the river's own line (not just its grid cell)
            {   const glm::vec2 e = t.pts.back();
                const int eA = std::min(A - 1, (int)(e.y / 2)) * A + std::min(A - 1, (int)(e.x / 2));
                if (!C.lake[(size_t)(std::min(G - 1, (int)e.y) * G + std::min(G - 1, (int)e.x))]) {
                    float best = 1e9f; glm::vec2 on = e;
                    if (lakeA[(size_t)eA] || basinA[(size_t)eA]) {
                        for (int y = std::max(0, (int)e.y - 4); y <= std::min(G - 1, (int)e.y + 4); y++)
                            for (int x = std::max(0, (int)e.x - 4); x <= std::min(G - 1, (int)e.x + 4); x++)
                                if (lakeA[(size_t)eA] ? C.lake[(size_t)(y * G + x)] != 0 : C.pond[(size_t)(y * G + x)] == 0) { const glm::vec2 c(x + 0.5f, y + 0.5f); const float d = glm::length(c - e); if (d < best) { best = d; on = c; } }
                    } else
                        for (const glm::vec2& q : C.river.pts) { const float d = glm::length(q - e); if (d < best) { best = d; on = q; } }
                    if (best < 6.0f) t.pts.push_back(on);
                } }
            measure(t);
            t.width.assign(t.pts.size(), 0.7f);
            settleStream(t, C);
            ok = streamClearOfLake(t, C) && streamClearOfStreams(t, C);
            }
            if (ok) {
                // (its cells, and the cells round them: later streams keep off them)
                for (const glm::vec2& q : t.pts) {
                    const int x = (int)(q.x / 2), y = (int)(q.y / 2);
                    for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++)
                        byStream[(size_t)(std::clamp(y + dy, 0, A - 1) * A + std::clamp(x + dx, 0, A - 1))] = 1;
                }
                C.tribs.push_back(std::move(t));
            }
        }
    }
    // Where a stream joins the river, the river holds one level for a stretch either
    // side (a stream coming in at a slant meets the river's edge along a stretch of
    // it: one level there, no step at the meeting); then the streams settle again
    if (!C.tribs.empty()) {
        Line& r = C.river;
        std::vector<uint8_t> hold(r.pts.size(), 0);
        for (const Line& t : C.tribs) {
            const glm::vec2 e = t.pts.back();
            {   // (one that ends in the lake or the basin doesn't join the river)
                const size_t ei = (size_t)(std::min(G - 1, (int)e.y) * G + std::min(G - 1, (int)e.x));
                if (C.lake[ei] || C.pond[ei] == 0) continue;
            }
            size_t kj = 0; float best = 1e9f;
            for (size_t k = 0; k < r.pts.size(); k++) { const float d = glm::length(r.pts[k] - e); if (d < best) { best = d; kj = k; } }
            if (best > r.width[kj] * P.riverCut + 2.0f) continue;          // (it ran into the lake)
            const float span = r.width[kj] * P.riverCut + 2.0f + 20.0f / P.cellVox;   // samples either side
            for (size_t k = 0; k < r.pts.size(); k++) if (std::fabs(r.arc[k] - r.arc[kj]) < span) hold[k] = 1;
        }
        const float basinLevel = C.ponds.empty() ? -1e9f : C.ponds[0].level;
        for (size_t k = 1; k < r.pts.size(); k++) if (hold[k] && r.level[k] > basinLevel + 1e-6f) r.level[k] = r.level[k - 1];   // (never where it's the basin's)
        settleSteps(r, C);
        for (Line& t : C.tribs) settleStream(t, C);
    }
    finishWater(C);
    addPonds(C, R);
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
        for (int i = 0; i < n; i++) if (C.lake[(size_t)i] || C.pond[(size_t)i] >= 0) wd[(size_t)i] = 0;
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
            if (C.lake[(size_t)i] || C.pond[(size_t)i] >= 0) a.lake++;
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
