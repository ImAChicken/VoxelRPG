#pragma once
#include "../chunk/TerrainGenerator.h"
#include "../voxel/VoxelRegistry.h"
#include "BiomeTable.h"
#include "ValleyChart.h"
#include "ErosionFilter.h"
#include "../world/VoxelVolume.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// Headwater Valley worlds
// ══════════════════════════════════════════════════════════
// A valley ringed by mountains, one river winding up from the gate in
// the south to a high lake in the north (worldgen/ValleyChart.h plans
// it; Eddie, 2026-11-29). This turns the chart into columns:
//   ground     the chart's height (bilinear between samples, 12 voxels
//              apart in a 24-chunk world) on a world y scale, with fine
//              noise on top: a little on the valley floor, a lot on the
//              mountains
//   the lake   its samples (smoothed) hold water at the lake's level,
//              deeper towards the middle, a sandy shore round it
//   rivers     cut in exactly, per column, from the river's line (not the
//              chart's samples): water within its half width (wider
//              downstream) at its level, the bed deeper in the middle, the
//              banks sloping up to the land; waterfalls where its level
//              steps down. Tributaries the same, narrower
//   biomes     the chart's cells: their top blocks, and the island
//              world's biome for what grows (decorations.toml trees,
//              plants, bushes): pine forest, old wood, birch glades,
//              meadow, scrub, fen, lakeshore, heath, crags, snow peaks
//   spawn      by the river just inside the gate
// The climb (Eddie, 2026-12-01): four tiers by how far up the river a
// place is (Chart::tierAt): 1 Foothills at the gate, 2 Woods, 3
// Highlands, 4 Headwaters (the upper river and the lake). Better fish
// higher up (fish.toml tiers), a bonfire at the start of each tier (rest
// there: it's where you come back), camps and dens by the water, harder
// the higher (sites(); GameSession::tickValley places them).
// Erosion carves the land (ValleyChart erode), and the river runs
// through rocky gorges round its waterfalls and here and there higher
// up; steep ground shows bare rock, mossy in the woods, lichened up high.
// The water is the chart's (ValleyChart.h "one owner": every level settled
// there); this only cuts beds and banks to it, after everything else.
// The erosion filter (ErosionFilter.h, erosionAt) carves gullies and ridges
// at 6..90 voxels into every column. A planned valley (plan(); world.vxrp
// plan=on) has its sites' pads and voxels and its trails in the land.
// (Claude, 2026-11-29; the climb and erosion 2026-12-01; the water, the
// filter and the plan 2026-12-01/02)
class ValleyGenerator : public TerrainGenerator {
public:
    static constexpr int SIZE_CHUNKS = 24;
    float lipUp = 0.0f;    // (the banks' lips over their water's top: 0 flush, 1 a voxel over (older worlds))
    static constexpr int Y0 = 100, YS = 520;    // world y = Y0 + chart height * YS
    static constexpr float RIVER_WIDTH = 0.55f;  // the river as cut: this share of the chart's width
    static constexpr float STREAM_WIDTH = 0.6f;  // and the streams

    // style: valley::STYLE_NORTHEAST or STYLE_CANYON (a new world's comes from
    // valley::styleForSeed; the world's file keeps it)
    // flushBanks: a bank's lip at its water's top (a world made since 2026-12-03, WorldSaveManager
    // banks=flush), or a voxel over it (older worlds keep their shores)
    ValleyGenerator(uint64_t seed, int sizeChunks, int style = valley::STYLE_NORTHEAST, bool flushBanks = true);
    static constexpr int TIERS = 4;
    static const char* tierName(int t) {
        static const char* N[] = { "", "the Foothills", "the Woods", "the Highlands", "the Headwaters" };
        return t >= 1 && t <= TIERS ? N[t] : "";
    }
    int climbTier(int wx, int wz) const override { return chart.tierAt(sampleAt(wx, wz)); }
    // What water's here, for fishing: the lake, else the river (and its tributaries)
    std::string waterKindAt(float wx, float wz) const {
        return chart.at(lakeF, wx / V, wz / V) > 0.35f || (!chart.ponds.empty() && chart.at(pondF, wx / V, wz / V) > 0.35f) ? "lake" : "river";
    }

    // ── The climb's places ────────────────────────────────
    //   Bonfire  the start of each tier, by the river (rest: come back here)
    //   Camp     a bandit camp on good water (tiers 2..4, harder higher)
    //   Den      slimes by the water (tiers 1..2)
    //   Grave    the restless dead (tiers 3..4)
    struct Site { enum Kind : uint8_t { Bonfire, Camp, Den, Grave, Lookout } kind; int tier = 1; glm::ivec3 at{ 0 }; };
    const std::vector<Site>& sites() const { return siteList; }
    // The structure each site is (structures.toml): GameSession::tickValley places or adopts it
    static const char* siteStructure(const Site& st) {
        return st.kind == Site::Bonfire ? "bonfire" : st.kind == Site::Den ? "slime_den" : st.kind == Site::Grave ? "grave"
             : st.kind == Site::Lookout ? "lake_lookout"
             : st.tier >= 4 ? "headwaters_camp" : st.tier == 3 ? "highland_camp" : "bandit_camp";
    }

    // ── Planned: sites and trails in the land (Eddie, 2026-12-01) ──
    // Off (old saves, or a world type that says so): the land as before,
    // and GameSession::tickValley places each site whole at runtime as you
    // come near. On (plan(): new valleys): the plan says where, and the
    // land is made with it, once, when each chunk is first made:
    //   pads     the ground under each site levelled, no trees on it
    //   sites    the site's voxels stamped in with the chunk (carveSection);
    //            what lives there (bandits, a lit bonfire) is runtime:
    //            tickValley adopts the site only if it still stands
    //   trails   paths from the gate up past each bonfire, and out to the
    //            camps, dens and graves: A* over the chart, steepness
    //            squared in the cost and 16 directions (runevision's
    //            natural paths), graded into the ground, packed dirt
    // A saved chunk is never made again, so what's destroyed stays
    // destroyed; and every chunk of a planned world is made from the same
    // plan, so no site is ever half there.
    struct Planned { uint16_t type = 0; const VoxelVolume* shape = nullptr; glm::ivec3 origin{ 0 }; int r = 0; };
    struct Bridge { glm::vec2 a{ 0 }, b{ 0 }; int y = 0; };   // a planned footbridge (y: the first air above its deck)
    using ShapeOf = std::function<std::pair<uint16_t, const VoxelVolume*>(const Site&)>;
    void plan(const ShapeOf& shapeOf);
    bool isPlanned() const { return planned; }
    size_t plungePools() const { return pools.size(); }   // (waterfalls as places: how many pools)
    glm::vec3 plungePool(size_t i) const { return glm::vec3(pools[i].c.x, (float)waterTop(pools[i].level), pools[i].c.y); }   // (its middle, its water's top)
    const std::vector<Planned>& plannedSites() const { return planList; }
    // the trails, as world voxels (x, the trail's ground, z), each from its start
    const std::vector<std::vector<glm::vec3>>& trails() const { return trailList; }
    const std::vector<Bridge>& bridges() const { return bridgeList; }
    // How far (voxels) from the nearest trail's middle, and its ground there
    float trailAt(float wx, float wz, float& y) const;
    static constexpr float TRAIL_HALF = 2.2f;    // voxels: a trail about 4 wide (a person is 2)

    const valley::Chart& map() const { return chart; }
    static int yOf(float h) { return Y0 + (int)std::lround(h * YS); }
    // A water level (chart height) as the column's water top: the first air above the water
    static int waterTop(float level) { return (int)std::floor((float)Y0 + level * YS) + 1; }
    float voxelsPerSample() const { return V; }

    // ── What's near the water ─────────────────────────────
    struct WaterHit { float d = 1e9f; float level = 0; float w = 0; bool trib = false; glm::vec2 dir{ 0 }; float t = 0;
                      float lip = -1e9f;      // the highest water level within a few voxels (a bank's lip stands above it)
                      bool atStep = false;    // by a step in the water of 2 voxels or more (a waterfall's or cascade's rock lip)
                      float pool = 0.0f;      // in a plunge pool: 1 at its middle .. 0 at its rim
                      // the river's own nearest stretch, whichever water is nearest (canyon
                      // country's gorges are measured from the river, through any stream mouth)
                      float rd = 1e9f, rw = 0.0f, rlevel = 0.0f, rt = 0.0f; };
    WaterHit nearestWater(float wx, float wz) const;

    // The chart's slope averaged round a point (the plain one steps at every sample's
    // edge, and banks cut by it showed the chart's squares)
    float smoothSlope(float cx, float cz) const;
    // A pond near a column: how much of it the column is in (0..1, over 0.5 water),
    // which one (-1 none) and its water's top
    struct PondHit { float k = 0.0f; int id = -1; int top = 0; };
    PondHit pondAt(int wx, int wz) const;
    // How much of the lake a column is in (0..1; over 0.5 is water): the softened
    // mask, its shore wobbled a little by noise (none in its middle or far out)
    float lakeAt(int wx, int wz) const {
        const float lk = chart.at(lakeF, (wx + 0.5f) / V, (wz + 0.5f) / V);
        if (lk <= 0.0f || lk >= 1.0f) return lk;
        return std::clamp(lk + fine.fbm(wx / 38.0f + 5.3f, wz / 38.0f - 2.1f, 3) * 1.1f * lk * (1.0f - lk), 0.0f, 1.0f);
    }
    // ── The erosion filter (worldgen/ErosionFilter.h) ─────
    // Gullies and ridges at 6..90 voxels, where the chart (12 voxels a sample)
    // and the fine noise left nothing (Eddie, 2026-12-01: "wide as an ocean,
    // shallow as a puddle"). Faded by what the chart knows, not plain height:
    //   fade target  ridges up high (the rim), creases down low, and a crease
    //                along every river, stream and the lake's shore, so the
    //                gullies run down to the water and the floor by it stays clean
    //   strength     gentle on the valley floor, full on the mountains, none
    //                at the water's edge (the chart owns the water: the filter
    //                only shapes the land round it, the water's cuts come after)
    // Its level shift (towards the fade target on flat ground) is taken off:
    // the valley keeps its heights, the gullies are carved into it
    static constexpr float ERO_UNIT = 600.0f;   // voxels a filter unit: its biggest gullies about 90 voxels
    // voxels from the nearest water's edge (the lake's, a pond's, a river's or a stream's)
    float waterGap(int wx, int wz, float lk, const WaterHit& w) const;
    float erosionAt(int wx, int wz, float yBase, float h, float gx, float gz, float dw) const;
    // ── Canyon country (style canyon): the land stepped into beds ──
    // flat benches and steep risers TERRACE voxels apart, the beds tilted
    // a little (an offset that wanders over a few hundred voxels); on the
    // mountains and steep ground, none by the water (as the erosion: the
    // chart owns the water, the cuts come after). share: how stepped (0..1),
    // riser: on a riser steep enough to stand as a bare wall
    static constexpr float TERRACE = 12.0f;
    float terraceAt(int wx, int wz, float y, float h, float slope, float dw, float& share, bool& riser) const;
public:
    bool canyon = false;            // the valley's style is canyon country (valley::STYLE_CANYON)
    float canyonGorge(float t) const { return canyonGorgeAt(t); }   // (how much the river is in a gorge at t: canyon country)
    bool erosionOn = true;          // (off: the land as before the filter; for tests and comparing)
    erosion::Params eroParams;
    // Near a step in the water of any size (the chart's: a riffle, a cascade's ledge, a waterfall)
    bool nearStep(float wx, float wz) const;

    TerrainColumn column(int wx, int wz) const override;
    int getSurfaceY(int wx, int wz) const override { return column(wx, wz).ground; }

    float forestCover(int wx, int wz) const override {
        const int si = sampleAt(wx, wz);
        return treeShare(chart.biomeAt(si));
    }
    glm::vec2 flowAt(int wx, int wz) const override {
        const WaterHit w = nearestWater((float)wx + 0.5f, (float)wz + 0.5f);
        if (w.d >= w.w + 1.0f) return glm::vec2(0.0f);
        return w.dir * (w.trib ? 0.45f : 0.6f);
    }
    // by the river, a little way in from the gate, on its drier bank
    glm::vec3 spawnSpot() const;
    // Where the climb starts: on the river a little way up from where it reaches the
    // basin lake (about 50 voxels; it used to leave the map by the gate, 7% from its end)
    size_t startIndex() const;
    // The portal gate home (a trip from a hub: Portals tripGate): a few
    // steps down the river from the spawn, back from the water, so you
    // step out of it facing up the valley. Its arch across the river's way
    bool gateSite(glm::ivec3& at, int& axis) const override {
        if (!hasGate) return false;
        at = gateAt; axis = gateAxis;
        return true;
    }
private:
    std::vector<Site> siteList;
    // A flat dry spot beside the river at t (0 lake .. 1 gate), `back`
    // voxels or so from the water: the ground under a footprint of
    // radius r as level as can be
    bool riverSpot(float t, float back, int r, glm::ivec3& out) const;
    void findSites();
    // Where the lookout stands: dry ground a little back from the high lake's shore (one to
    // two samples out), clear of the river and streams, nearest the last bonfire; level
    // with the highest ground under it, as riverSpot does
    bool lookoutSpot(glm::ivec3& out) const;
    // ── Planning: trails ──────────────────────────────────
    bool planned = false;
    std::vector<Planned> planList;
    std::vector<std::vector<glm::vec3>> trailList;
    struct TrailSeg { glm::vec2 a, b; float ya, yb; };
    std::vector<TrailSeg> trailSegs;
    std::unordered_map<int64_t, std::vector<int>> trailBuckets;
    static constexpr float TRAIL_REACH = 26.0f;   // voxels from a trail its grading reaches (banks a voxel a voxel)
    static constexpr float TRAIL_STEEP = 6.0f;    // steepness multiplier (runevision: 3 straight .. 15 winding)
    // A trail between two places (world voxels): A* over the chart's samples,
    // 16 directions (one out and one aside, and two out and one aside, for
    // smooth turns), each step costing its length times 1 + (steepness *
    // TRAIL_STEEP) squared, so it winds up hills rather than straight up
    // them; the lake it can't cross, the river and streams it fords (a
    // little dearer than dry ground: not a long way round to keep dry). Returns sample middles in world voxels, start to end
    std::vector<glm::vec2> trailPath(glm::vec2 from, glm::vec2 to, const std::vector<float>& wetCost) const;
    // ── Bridges where trails cross the river (2026-12-02, Claude; ROADMAP "landmarks:
    // a ruined bridge") ─────────────────────────────────────
    // Each run of the river's water along a trail is spanned by a plank footbridge:
    // its deck two voxels over the water (or at the lower bank, if that's higher), rails
    // and posts along its edges, log supports down to the bed; the trail graded up to
    // the deck at each end. Stamped with the chunks, like the sites (carveSection).
    // Streams stay fords (a few steps in shallow water)
    std::vector<Bridge> bridgeList;
    static constexpr float BRIDGE_HALF = 2.0f;   // voxels either side of its middle: about 4 wide
    void planBridges();
    void planTrails();
    bool hasGate = false;
    glm::ivec3 gateAt{ 0 };
    int gateAxis = 0;
    static constexpr float GATE_CLEAR = 18.0f;  // vox round the gate home no tree stands
    bool findGate(glm::ivec3& at, int& axis) const;
public:
    glm::ivec3 spawnPoint(int worldSizeX, int worldSizeZ) const override;

protected:
    // Trees: thick in the forests, scattered in the open, none in water,
    // on the steepest ground or above the tree line. The biome's own
    // trees (decorations.toml) where it has them
    // planned: each site's voxels, stamped into the sections it reaches (rot 0, as tickValley places them)
    void carveSection(uint16_t* vox, int x0, int z0, int y0, const std::vector<TerrainColumn>& cols) const override;
    int partsTop(int cx, int cz) const override;
    // planned: no tree, bush or stone on a pad or a trail
    bool keptClear(int wx, int wz, float margin) const;
    bool treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const override;
    // Bushes, logs and stones: the biome's [[decor]] entries, on dry ground
    bool decorInCell(int cellX, int cellZ, DecorPlace& out) const override;

private:
    // Canyon country's gorges: how much the river runs in one at t (0 lake .. 1 gate):
    // two or three long stretches through the middle of the valley, none near the lake,
    // the basin or a waterfall (the falls have their own rocky gorges)
    static constexpr float GORGE_TOP = 40.0f, GORGE_FADE = 95.0f;   // voxels out from the water: flat top, then down to the land
    float canyonGorgeAt(float t) const {
        if (!canyon) return 0.0f;
        float g = valley::smooth(0.1f, 0.18f, t) * (1.0f - valley::smooth(0.82f, 0.9f, t));
        for (const valley::Fall& f : chart.falls) g *= valley::smooth(0.03f, 0.07f, std::fabs(t - f.t));
        return g * valley::smooth(-0.05f, 0.2f, fine.fbm(t * 5.0f + 11.5f, 4.1f, 2));
    }
    // How much of a gorge the river is in at t (0 lake .. 1 gate): round
    // each waterfall, and here and there through the woods and highlands
    float gorgeAt(float t, int wx, int wz) const;
    static uint16_t rockMoss() { static uint16_t id = 0; if (!id) { id = gRegistry.getIDByName("moss_stone"); if (!id) id = BLOCK_STONE; } return id; }
    static uint16_t rockLichen() { static uint16_t id = 0; if (!id) { id = gRegistry.getIDByName("lichen_stone"); if (!id) id = BLOCK_STONE; } return id; }
    int size;
    valley::Chart chart;
    valley::Noise fine;
    float V = 12.0f;
    std::vector<float> lakeF;
    std::vector<float> lakeD;                  // G * G: samples to the nearest lake sample (chamfer)
    std::vector<float> pondF, pondD;           // the ponds: softened mask, samples to the nearest pond
    void pondFields();
    static constexpr float SHORE_RAMP = 70.0f;
    void lakeDistance();
    int lakeY = 0;

    bool inside(int wx, int wz, int m) const { const int W = size * VOXEL_DIM; return wx >= m && wz >= m && wx < W - m && wz < W - m; }
    int sampleAt(int wx, int wz) const {
        const int G = valley::Chart::G;
        return std::clamp((int)(wz / V), 0, G - 1) * G + std::clamp((int)(wx / V), 0, G - 1);
    }
    // The island world's biome for what grows (decorations.toml)
    static uint8_t ecoOf(int b);
    static float treeShare(int b);

    // ── The rivers' segments, in world voxels, bucketed ───
    struct Seg { glm::vec2 a, b; float la, lb, wa, wb, ta, tb; bool trib; bool step; int line = 0; };
    std::vector<Seg> segs;
    std::unordered_map<int64_t, std::vector<int>> buckets;
    static constexpr float BUCKET = 64.0f, REACH = 110.0f;   // banks are cut this far out
    static int64_t key(int x, int z) { return ((int64_t)x << 32) ^ (uint32_t)z; }
    void indexWater();
    // ── Waterfalls as places (2026-12-02, Claude; ROADMAP "a pool at the foot, a ledge path
    // up the side") ─────────────────────────────────────────
    // Below every step of POOL_DROP voxels or more (a waterfall, a cascade's big ledge) a
    // round plunge pool: at the lower water's level, wider than the river there, deeper
    // in the middle, its bed rock; rock round its rim and on the lip above. Where a trail
    // passes a fall of LEDGE_DROP or more it runs on rock: the ledge path up beside it
    struct Pool { glm::vec2 c{ 0 }, at{ 0 }; float r = 0, w = 0, level = 0, depth = 0, drop = 0; };
    std::vector<Pool> pools;
    std::unordered_map<int64_t, std::vector<int>> poolBuckets;
    static constexpr float POOL_DROP = 4.0f, LEDGE_DROP = 6.0f;
    // The pool a column is in or by: distance from its middle (voxels), else nullptr
    const Pool* poolAt(float wx, float wz, float& d) const;
};
