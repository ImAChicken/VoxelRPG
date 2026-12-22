#pragma once
#include "../chunk/TerrainGenerator.h"
#include "GradedRoads.h"
#include "SliceChart.h"
#include "SliceChart2.h"
#include "IslandChart.h"
#include "AtvPark.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// The Vertical Slice world
// ══════════════════════════════════════════════════════════
// A test map to lay all our features out on (Eddie, 2026-12-04), the large
// island's size (128 chunks), planned by worldgen/SliceChart.h. This turns
// the chart into columns:
//   ground     rolling: a gentle ±8 voxels on the plains, ±12 in the open
//              woods, ±16 in the maple forest (the amplitude blended across
//              section edges), the Hollow sunk a few voxels; fine noise on top
//   border     mountains: rising steeply from their sections' edge to a wall
//              a couple of hundred voxels high, ridged. Not meant to be crossed
//   lakes      each its own level (from the ground round its shore); its bed
//              sloping from the shore to 12-16 voxels deep, sand and gravel;
//              the land by it never lower than its water (banks flush with it)
//   roads      36 voxels wide, levelled across, eased along (no step a car
//              would notice), packed dirt and gravel; banks a voxel a voxel
//   pads       the ground under each place (bonfires, the shack, the portal,
//              the landmarks) levelled, kept clear of trees
//   biomes     plains, open woodland (autumn uplands), maple forest and the
//              Hollow (bare snags, birches, fog later) for what grows
//              (decorations.toml); the mountains bare rock, lichened
//   places     placed whole by GameSession::tickSlice as you come near: a
//              bonfire by every lake (the starter lake's at the start; no
//              cooking pot: roasting is the easy food here), the fishing shack
//              (the fish market) on the starter lake's ring road, a post at
//              each landmark (placeholders); the portal home is its gate
//              (gateSite: Portals tripGate)
//   fishing    lakeKeyAt: which lake (fish.toml `lakes`)
//   ATV park   landmark 1's place (SliceChart park): the lot levelled at the
//              ground's average, its jumps, berms, bowl, pond and mud shaped in
//              (worldgen/AtvPark.h from data/registry/atv_park.toml), its edges
//              graded out like a pad's, a driveway from its gate to the road; the
//              fence and the hay bales stamped in with the chunks (carveSection).
//              No trees, bushes or plants on it; no post at landmark 1
// No roaming spawns (WorldSaveManager: off for this type). (Claude, 2026-12-04)
//
// Vertical Slice 2 (version 2; worldgen/SliceChart2.h, Eddie 2026-12-13): the same
// class, its chart from the second slice's rules: an island in the sea. The ground is
// the chart's own eroded heights (fine noise on top); the sea at SEA all round; the
// cliffs sheer, bare rock; the rivers cut in (RIVER_HALF wide, their water falling
// along them, gorge walls graded back where they run deep), their banks riparian;
// the trails half a road wide; each section's biome from the chart. The places carry
// over: bonfires, the fishing shack (by the sea, its pier out over it), the ATV park
// at landmark 1, the bandit tower at landmark 2, posts at the rest, and the rare
// landmark beside the trail (the second golden pole, on worlds that have one). The Glimmer portal
// start (glimmerStart): the gate home in the middle of the Glimmer meadow, and you
// arrive by it
class SliceGenerator : public TerrainGenerator {
public:
    static constexpr int SIZE_CHUNKS = slice::MAP_CHUNKS;
    static constexpr int Y0 = 200;                      // the plain's middle height
    static constexpr float LIP = 0.0f;                  // banks flush with their water

    // A place on the map (GameSession::tickSlice places its structure)
    struct Site { enum Kind : uint8_t { Bonfire, Shack, Landmark } kind; int index = 0; glm::ivec3 at{ 0 }; int r = 6;
                  bool ring = false;      // the landmark outside the big lake's ring road, the golden pole's
                  bool rare = false; };   // (Slice 2) the rare landmark beside the trail, the second golden pole's
    static constexpr int TOWER_LANDMARK = 2;     // landmark 2 (by road from the start) is the bandit tower
    // The golden pole (world/Corruption.h) stands at the big lake's landmark (the chart's `ring` one): the last
    // landmark, but not always number 5 (a map with fewer roads between lakes has fewer road landmarks before it)
    static bool isPole(const Site& s) { return s.kind == Site::Landmark && s.ring; }
    // A second golden pole, with a boss and a purple-skied pocket of its own (Eddie, 2026-12-19: "The rare landmark
    // that sometimes spawns when an extra road is spawned in slice 2"): only on Slice 2 maps with a trail
    static bool isPole2(const Site& s) { return s.kind == Site::Landmark && s.rare; }
    // The shrine's fountain (Eddie, 2026-12-20: "one of our remaining landmarks be a fountain"), with a pocket island
    static constexpr int FOUNTAIN_LANDMARK = 3;
    static bool isFountain(const Site& s) { return s.kind == Site::Landmark && !s.ring && !s.rare && s.index == FOUNTAIN_LANDMARK; }
    // The Mushroom King's clearing (Eddie, 2026-12-20: "yeah build the clearing with the mushroom king"): a round
    // of open ground this big, levelled, ringed by GameSession::placeClearing. Beside the road, not on it: its middle
    // is the best ground near the landmark (kingSpot)
    static constexpr int KING_LANDMARK = 4, KING_R = 62;
    static bool isKing(const Site& s) { return s.kind == Site::Landmark && !s.ring && !s.rare && s.index == KING_LANDMARK; }
    glm::vec2 kingSpot(glm::vec2 landmark) const;
    // the way into it from the middle: to the nearest road
    glm::vec2 kingGate(const Site& s) const;
    static const char* siteStructure(const Site& s) {
        if (isKing(s)) return "king_clearing";              // (GameSession::placeClearing)
        if (isPole(s)) return "golden_pole";
        if (isPole2(s)) return "golden_pole_ember";
        if (isFountain(s)) return "shrine_fountain";
        if (s.kind == Site::Landmark && s.index == TOWER_LANDMARK) return "bandit_tower";   // (GameSession::placeTower)
        return s.kind == Site::Bonfire ? "bonfire" : s.kind == Site::Shack ? "fish_market" : "stone_pillar";
    }

    explicit SliceGenerator(uint64_t seed, int sizeChunks = SIZE_CHUNKS, int version = 1, bool glimmerStart = false,
                            const slice2::Params* plan = nullptr);     // (plan: Slice 3's, slice2::params3)
    bool third() const { return second() && chart.thinBeach; }   // Vertical Slice 3
    const slice::Chart& map() const { return chart; }
    bool second() const { return chart.version == 2; }       // Vertical Slice 2
    bool glimmerStart() const { return glimmer; }             // (Slice 2) arrived by the Glimmer portal
    int seaLevel() const override { return second() ? slice2::SEA : -1; }
    // The starter lake's middle (world x, z): the fishing shack faces it (GameSession::placeShack)
    glm::vec2 starterLakeMiddle() const {
        if (second()) return seaNear(chart.shack);           // (Slice 2: the shack faces the sea)
        if (chart.lakes.empty()) return glm::vec2(0.0f);
        return slice::Chart::world(glm::vec2(chart.lakes[0].cx, chart.lakes[0].cy));
    }
    const atvpark::Layout& parkLayout() const { return park; }
    int parkLevel() const { return parkY; }

    // ── For fishing (game/Fishing.h Spot::lake): which lake's water this is ("" none) ──
    // The kind of water here (main.cpp fishWaterKind): Slice 2's sea and rivers, else a lake
    std::string waterKindAt(float wx, float wz) const;
    std::string lakeKeyAt(float wx, float wz) const {
        if (second() && waterKindAt(wx, wz) != "lake") return std::string();
        const int L = lakeNear[(size_t)chart.sampleOf((int)wx, (int)wz)];
        return L >= 0 ? chart.lakes[(size_t)L].key : std::string();
    }
    // A lake by its key: its water's middle (x, z), how far it reaches from there, its water's top. False: none here
    bool lakeCircle(const std::string& key, glm::vec4& out) const {
        for (size_t i = 0; i < chart.lakes.size() && i < circles.size(); i++) if (chart.lakes[i].key == key && chart.lakes[i].area > 0) { out = circles[i]; return true; }
        return false;
    }
    // Is this open water of that lake?
    bool lakeWaterAt(const std::string& key, float wx, float wz) const {
        const int k = chart.sampleOf((int)wx, (int)wz), L = lakeNear[(size_t)k];
        return L >= 0 && chart.water[(size_t)k] && chart.lakes[(size_t)L].key == key;
    }
    std::string lakeNameAt(float wx, float wz) const {
        const int L = lakeNear[(size_t)chart.sampleOf((int)wx, (int)wz)];
        return L >= 0 ? chart.lakes[(size_t)L].name : std::string();
    }

    TerrainColumn column(int wx, int wz) const override;
    int getSurfaceY(int wx, int wz) const override { const TerrainColumn c = column(wx, wz); return std::max(c.ground, c.deckY + 1); }   // (a bridge's deck: what's put there stands on it)

    float forestCover(int wx, int wz) const override {
        if (chart.park.on && chart.park.contains(glm::vec2((float)wx, (float)wz), 8.0f)) return 0.0f;
        if (second()) return treeShare2(biomeAt(wx, wz));
        return treeShare(kindAt(chart.sampleOf(wx, wz)));
    }

    glm::ivec3 spawnPoint(int, int) const override {
        const glm::ivec2 p = spawnXZ();
        return { p.x, getSurfaceY(p.x, p.y), p.y };
    }
    // The portal (a trip from the starter island: Portals tripGate; or a main
    // world's gate): on its pad, in the plains by the starter lake
    bool gateSite(glm::ivec3& at, int& axis) const override;

    bool treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const override;
    // Bushes, logs and stones: the biome's [[decor]] entries, on dry ground off the roads
    bool decorInCell(int cellX, int cellZ, DecorPlace& out) const override;

    // The ground before the lakes, pads and roads: the land's own height (world y)
    float landAt(int wx, int wz) const;

private:
    int size;
    slice::Chart chart;
    bool glimmer = false;                               // (Slice 2) the Glimmer portal start
    int glimmerY = 0;
    std::vector<float> shoreF;                          // (Slice 3) samples from the sea
    static constexpr float SAND_WIDE = 4.0f;            // samples: how wide the spawn's sand is
    std::vector<float> heightF, seaF;                   // (Slice 2) per sample: the chart's ground; the sea, softened
    static constexpr float RIVER_HALF = 10.0f;          // (Slice 2) voxels: a river 20 wide
    static constexpr float RIVER_BANK = 72.0f;          // voxels past its edge a gorge's walls are graded back
    valley::Noise fine;
    std::vector<float> ampF, offF, mountF, roughF, waterF, depthF;   // per sample
    std::vector<int> lakeNear;                                       // per sample: the lake whose water this is or is by (-1)
    std::vector<Site> siteList;
    std::vector<glm::vec4> circles;                                  // each lake's (lakeCircle)
    int portalY = 0;
    // the ATV park (worldgen/AtvPark.h): its layout, the lot's height, its driveway, its props
    atvpark::Layout park;
    int parkY = 0;
    bool drive = false;
    glm::vec2 driveA{ 0.0f }, driveB{ 0.0f };
    float driveYa = 0, driveYb = 0;
    uint16_t parkGround = BLOCK_DIRT, parkMud = BLOCK_MUD;
    uint16_t kingMat = [] { const uint16_t i = gRegistry.getIDByName("mycelium"); return i ? i : BLOCK_DIRT; }();     // the King's clearing's
    uint16_t pathBlock = [] { const uint16_t i = gRegistry.getIDByName("dirt_path"); return i ? i : BLOCK_DIRT; }();   // the roads' and pads' top
    static uint16_t blockOr(const char* n, uint16_t def) { const uint16_t i = gRegistry.getIDByName(n); return i ? i : def; }
    uint16_t bridgePlank = blockOr("planks", BLOCK_PLANKS), bridgeBeam = blockOr("dark_planks", BLOCK_PLANKS),
             bridgePost = blockOr("dark_log", BLOCK_LOG_Y), bridgeStone = blockOr("cobblestone", BLOCK_STONE);
    struct Prop { int wx, wz, up; uint16_t id; };
    std::vector<Prop> parkProps;
    static constexpr float PARK_BANK = 24.0f;           // voxels past the lot's edge its grading reaches
    static constexpr float ROAD_BANK = GradedRoads::BANK;           // voxels past a road's edge its grading reaches

    // a sample's section kind; the mystery lake's own sections are the Hollow's (its shores, its trees)
    int kindAt(int k) const {
        const int kind = chart.kindAt(k);
        return kind == slice::LAKE && chart.lakeAt(k) == slice::Chart::MYST ? (int)slice::HOLLOW : kind;
    }
    bool inside(int wx, int wz, int m) const { const int W = size * VOXEL_DIM; return wx >= m && wz >= m && wx < W - m && wz < W - m; }
    // a field bilinear between sample middles
    float at(const std::vector<float>& f, int wx, int wz) const;
    float slopeAt(int wx, int wz) const {
        return std::max(std::fabs(landAt(wx + 3, wz) - landAt(wx - 3, wz)), std::fabs(landAt(wx, wz + 3) - landAt(wx, wz - 3))) / 6.0f;
    }
    static void blur(std::vector<float>& f, int r, int passes);
    static float treeShare(int kind);
    static uint16_t rockLichen() { static uint16_t id = 0; if (!id) { id = gRegistry.getIDByName("lichen_stone"); if (!id) id = BLOCK_STONE; } return id; }

    // ── The fields: the ground's amplitude by kind, the Hollow's dip, the mountains, the lakes ──
    void fields();

    // ══ Vertical Slice 2 ══════════════════════════════════════
    // The fields: the chart's ground; the lakes (their water only: the sea is apart), as the
    // first slice's; the sea softened; how mountainous each sample is (0..1: its detail)
    void fields2();
    // The rivers, in world voxels, bucketed: smoothed once (Chaikin), their water's top along them
    void riversIn();
    // The sea's nearest water to a sample (world x, z): what the shack faces, what the start's bonfire turns from
    glm::vec2 seaNear(int k0) const;
    static float treeShare2(int b);
    bool treeInCell2(int cellX, int cellZ, int wx, int wz, int& type) const;
    // A column of the second slice
    TerrainColumn column2(int wx, int wz) const;

    // ── The roads, in world voxels, bucketed; each point's height eased along it ──
    struct Seg { glm::vec2 a, b; float ya, yb; float half = slice::ROAD_HALF; };
    GradedRoads roads;
    std::vector<Seg> rsegs;                             // (Slice 2) the rivers, as the roads
    std::unordered_map<int64_t, std::vector<int>> rbuckets;
    static constexpr float BUCKET = 64.0f;
    static int64_t key(int x, int z) { return ((int64_t)x << 32) ^ (uint32_t)z; }
    // the ground a road runs over, before it's graded: the land, raised by a lake to its water
    float bedAt(float wx, float wz) const {
        float y = landAt((int)wx, (int)wz);
        const int L = lakeNear[(size_t)chart.sampleOf((int)wx, (int)wz)];
        if (L >= 0) y = std::max(y, chart.lakes[(size_t)L].level + 1.0f);
        return y;
    }
    void roadsIn();
public:
    // voxels from the nearest road's middle (1e9 none near), and the road's height there
    float roadAt(float wx, float wz, float& y, float* half = nullptr, GradedRoads::Where* where = nullptr) const;
    // ── Bridges (Eddie, 2026-12-21: "We need bridges over the rivers that cut through roads") ──
    // Wherever a road or trail comes over a river: a deck of planks at the road's own height, as wide as it and a rail
    // each side, on beams and posts down to the bed. The road is raised to clear the water (roadsIn), and its bank kept
    // up to the water's edge (column2), so every span is short. (column2: TerrainColumn::deckY; carveSection: the rest)
    static constexpr float BRIDGE_CLEAR = 6.0f;         // voxels from the water's top to the deck, at least
    static constexpr float BRIDGE_EDGE = 2.0f;          // voxels of deck past the road each side, for the rail
    static constexpr float BRIDGE_ABUT = 2.0f;          // voxels past the river's edge the deck goes, onto the bank
    static constexpr int   RAIL_H = 10;                 // voxels: the rail's top over the deck (a person is 17)
    struct Bridge { glm::vec3 at{ 0.0f }; float half = 0; glm::vec2 way{ 1, 0 }; };      // its middle on the deck, half its width, the road's way
    const std::vector<Bridge>& bridges() const { return bridgeList; }
private:
    std::vector<Bridge> bridgeList;
    std::unordered_map<int64_t, int> bridgeTops;        // per chunk: the highest a bridge's rail is
public:
    // (Slice 2) voxels from the nearest river's middle (1e9 none near), its water's top there, its way downstream
    float riverAt(float wx, float wz, float& y, glm::vec2* dir = nullptr) const;
    // (Slice 2) its rivers run downstream (the chunk shader moves their surface)
    glm::vec2 flowAt(int wx, int wz) const override {
        if (!second()) return glm::vec2(0.0f);
        float y = 0; glm::vec2 d(0.0f);
        return riverAt((float)wx + 0.5f, (float)wz + 0.5f, y, &d) < RIVER_HALF + 2.0f ? d * 0.6f : glm::vec2(0.0f);
    }
    // (Slice 2) the section's biome here (an island::Biome), its edge jittered as the first slice's kinds
    int biomeAt(int wx, int wz) const {
        const int jx = wx + (int)(fine.n2(wx / 23.0f, wz / 23.0f) * 14.0f), jz = wz + (int)(fine.n2(wx / 23.0f + 7.7f, wz / 23.0f - 3.1f) * 14.0f);
        const int b = chart.biome[(size_t)chart.cellOf[(size_t)chart.sampleOf(jx, jz)]];
        // (Slice 3: the spawn's beach is sand only near the water, meadow behind it. Eddie: "too much open beach with
        // nothing to do")
        if (b == island::Beach && !shoreF.empty() && at(shoreF, wx, wz) > SAND_WIDE + 1.2f * fine.n2(wx / 60.0f + 5.0f, wz / 60.0f)) return island::Plains;
        return b;
    }
private:
    // ── The places: a pad each, level with the ground at its middle ──
    glm::ivec2 spawnXZ() const {
        if (glimmer) { const glm::vec2 p = slice::Chart::world(chart.glimmer); return { (int)p.x + 8, (int)p.y }; }   // (by the Glimmer portal)
        if (chart.start < 0) return { slice::WORLD / 2, slice::WORLD / 2 };
        const glm::vec2 p = slice::Chart::world(chart.start);
        return { (int)p.x, (int)p.y };
    }
    void sitesIn();
    std::vector<Site> placeable;
    // The ATV park: the lot's level (the ground's average over it, never under a
    // lake's water), its driveway (from the gate straight out to the road), its props
    void parkIn();
    // trees and decorations keep off the roads, the pads, the portal and the ATV park
    bool keptClear(int wx, int wz, float margin) const;
protected:
    // The ATV park's fence and hay bales, stamped in with the chunks (into air: a
    // column's own ground under each, so they follow the lot's shapes)
    void carveSection(uint16_t* vox, int x0, int z0, int y0, const std::vector<TerrainColumn>& cols) const override;
    int partsTop(int cx, int cz) const override;
public:
    // The places to put a structure on (GameSession::tickSlice): bonfires, the shack, the landmarks' posts
    const std::vector<Site>& placeSites() const { return placeable; }
};
