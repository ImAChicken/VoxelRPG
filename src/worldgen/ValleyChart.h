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
    explicit Noise(uint32_t seed);
    float n2(float x, float y) const;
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
void erode(std::vector<float>& H, const Params& P, const Noise& N);

// ── Paths ─────────────────────────────────────────────────
std::vector<int> astar(int W, int start, const std::function<bool(int)>& goal, const std::function<float(int)>& cost, const std::function<float(int)>& h);
std::vector<glm::vec2> chaikin(const std::vector<glm::vec2>& p);
inline void measure(Line& l) {
    l.arc.assign(l.pts.size(), 0.0f);
    for (size_t k = 1; k < l.pts.size(); k++) l.arc[k] = l.arc[k - 1] + glm::length(l.pts[k] - l.pts[k - 1]);
}
// A* with 16 directions (one out and one aside, two out and one aside):
// paths turn at any of 16 angles, not only at 45 degrees (Eddie, 2026-12-02:
// "the river path looks pretty angular"). A step costs its length times what
// the cell it lands on costs (and the cell a long step passes over)
std::vector<int> astar16(int W, int start, const std::function<bool(int)>& goal, const std::function<float(int)>& cost, const std::function<float(int)>& h);
// A path's small wiggles smoothed away: each point moved toward the average
// of its neighbours within `r` points, `passes` times (the ends stay). A
// trace's grid steps leave kinks every sample or so; on a river wider than
// that, columns on a kink's inside flip between the stretches either side
std::vector<glm::vec2> smoothPath(std::vector<glm::vec2> p, int r, int passes);
// Evenly spaced points (every `step` samples) along a path
std::vector<glm::vec2> resample(const std::vector<glm::vec2>& p, float step);
// Meanders: each point pushed aside along the path's normal by a smooth
// wave (noise along its length), `amp(k)` samples at most there; the
// ends stay where they are. Then smoothed again
std::vector<glm::vec2> meander(const std::vector<glm::vec2>& p, const Noise& N, float wavelength, const std::function<float(size_t, glm::vec2)>& amp);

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
void lakeShore(Chart& C);
// A line's steps: where a segment drops faster than SLOPE_MAX along it
void settleSteps(Line& l, const Chart& C);
// A line's levels: from `start` down, never rising, never more than FILL
// over the land under it; if `end` is given (a stream's join) never below
// it, and ending on it. Then its steps
void settleLine(Line& l, const Chart& C, float start, bool fromStart, float end, bool toEnd,
                       const std::function<float(glm::vec2)>& waterAt = {}, float cut = 0.55f);
// A stream's levels: down to the water it runs into (the lake, or the
// river where it joins: settle the river first), at that water's level
void settleStream(Line& t, const Chart& C);
// A stream may not run past the lake lower than the lake's water (the
// lake would spill into it): none of its points within two samples of the
// lake below the lake's level, but where it runs into the lake
bool streamClearOfLake(const Line& t, const Chart& C);
// Streams don't cross or touch each other (each runs on its own to the
// river or the lake): none of its water near another's but where both are
// in the river or lake they run into
bool streamClearOfStreams(const Line& t, const Chart& C);
// Every step in the water, and the big falls among them (a drop over
// P.falls within a short way)
void finishWater(Chart& C);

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
bool floodPond(Chart& C, int start, int target, const std::function<bool(int)>& ok, bool noSpill = false);
void addPonds(Chart& C, Rng& R);
// ── Building it ───────────────────────────────────────────
Chart build(const Params& P);

} // namespace valley
