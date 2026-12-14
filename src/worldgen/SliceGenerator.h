#pragma once
#include "../chunk/TerrainGenerator.h"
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
// landmark beside the trail (a post, on worlds that have one). The Glimmer portal
// start (glimmerStart): the gate home in the middle of the Glimmer meadow, and you
// arrive by it
class SliceGenerator : public TerrainGenerator {
public:
    static constexpr int SIZE_CHUNKS = slice::MAP_CHUNKS;
    static constexpr int Y0 = 200;                      // the plain's middle height
    static constexpr float LIP = 0.0f;                  // banks flush with their water

    // A place on the map (GameSession::tickSlice places its structure)
    struct Site { enum Kind : uint8_t { Bonfire, Shack, Landmark } kind; int index = 0; glm::ivec3 at{ 0 }; int r = 6; };
    static constexpr int TOWER_LANDMARK = 2;     // landmark 2 (by road from the start) is the bandit tower
    static const char* siteStructure(const Site& s) {
        if (s.kind == Site::Landmark && s.index == TOWER_LANDMARK) return "bandit_tower";   // (GameSession::placeTower)
        return s.kind == Site::Bonfire ? "bonfire" : s.kind == Site::Shack ? "fish_market" : "stone_pillar";
    }

    explicit SliceGenerator(uint64_t seed, int sizeChunks = SIZE_CHUNKS, int version = 1, bool glimmerStart = false)
        : TerrainGenerator((int)(seed % 1000000)), size(sizeChunks), fine((uint32_t)(seed * 2654435761u + 77u)) {
        if (version == 2) {
            slice2::Params P2;
            P2.seed = (int)(seed % 1000000007ull);
            if (!P2.seed) P2.seed = (int)slice2::DEFAULT_SEED;
            park = atvpark::load();
            P2.parkW = park.w; P2.parkD = park.d;
            chart = slice2::build(P2);
            glimmer = glimmerStart && chart.glimmer >= 0;
            fields2();
            roadsIn();
            riversIn();
            sitesIn();
            landmarkScale = 0.0f;
            return;
        }
        slice::Params P;
        P.seed = (uint32_t)(seed % 1000000007ull);
        if (!P.seed) P.seed = slice::DEFAULT_SEED;
        park = atvpark::load();
        P.parkW = park.w; P.parkD = park.d;
        chart = slice::build(P);
        fields();
        roadsIn();
        sitesIn();
        landmarkScale = 0.0f;                           // (its landmarks are its own)
    }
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
    std::string waterKindAt(float wx, float wz) const {
        if (second()) {
            float y = 0;
            if (at(seaF, (int)wx, (int)wz) > 0.3f || column2((int)wx, (int)wz).eco == island::Ocean) return "sea";
            if (riverAt(wx, wz, y) < RIVER_HALF + 3.0f) return "river";
        }
        return "lake";
    }
    std::string lakeKeyAt(float wx, float wz) const {
        if (second() && waterKindAt(wx, wz) != "lake") return std::string();
        const int L = lakeNear[(size_t)chart.sampleOf((int)wx, (int)wz)];
        return L >= 0 ? chart.lakes[(size_t)L].key : std::string();
    }
    std::string lakeNameAt(float wx, float wz) const {
        const int L = lakeNear[(size_t)chart.sampleOf((int)wx, (int)wz)];
        return L >= 0 ? chart.lakes[(size_t)L].name : std::string();
    }

    TerrainColumn column(int wx, int wz) const override {
        if (second()) return column2(wx, wz);
        TerrainColumn c;
        c.subDepth = DIRT_DEPTH;
        c.top = BLOCK_GRASS; c.sub = BLOCK_DIRT; c.deep = BLOCK_STONE;
        const int k = chart.sampleOf(wx, wz);
        // the section's kind (its edge jittered a little, so it doesn't step with the samples)
        const int jx = wx + (int)(fine.n2(wx / 23.0f, wz / 23.0f) * 14.0f), jz = wz + (int)(fine.n2(wx / 23.0f + 7.7f, wz / 23.0f - 3.1f) * 14.0f);
        const int kind = kindAt(chart.sampleOf(jx, jz));
        float ground = landAt(wx, wz);
        const float mount = at(mountF, wx, wz);
        const int L = lakeNear[(size_t)k];
        // the lakes: water where the softened mask is over half (its shore wobbled), the bed
        // deeper towards the middle; dry land near one never lower than its water
        bool wet = false, shore = false;
        if (L >= 0) {
            const float lv = (float)chart.lakes[(size_t)L].level;
            const float wob = 0.08f * fine.n2(wx / 19.0f + 1.3f, wz / 19.0f - 2.2f);
            const float w = at(waterF, wx, wz) + wob;
            if (w > 0.5f) {
                const float deep = std::min(1.0f, at(depthF, wx, wz) / 4.0f);
                ground = std::min(ground, lv - (2.0f + std::min(1.0f, (w - 0.5f) * 3.0f) * deep * 13.0f));
                c.waterLevel = (int)lv; wet = true;
            } else {
                ground = std::max(ground, lv + LIP);
                shore = w > 0.22f;
            }
        }
        // the places' pads and the roads, graded in (dry ground only)
        bool onRoad = false, onPad = false;
        if (!wet) {
            for (const Site& s : siteList) {
                const float d = glm::length(glm::vec2((float)(wx - s.at.x), (float)(wz - s.at.z)));
                if (d > (float)s.r + 24.0f) continue;
                const float allow = std::max(0.0f, d - (float)s.r);
                ground = (float)s.at.y + std::clamp(ground - (float)s.at.y, -allow, allow);
                onPad = onPad || d <= (float)s.r;
            }
            float ry = 0.0f;
            const float rd = roadAt((float)wx + 0.5f, (float)wz + 0.5f, ry);
            if (rd < slice::ROAD_HALF + ROAD_BANK) {
                const float allow = std::max(0.0f, rd - slice::ROAD_HALF) * 1.0f;
                ground = ry + std::clamp(ground - ry, -allow, allow);
                onRoad = rd < slice::ROAD_HALF - 0.5f + fine.n2(wx / 7.0f, wz / 7.0f) * 1.5f;
            }
        }
        // the ATV park: its lot shaped (atvpark::at), graded out round it; its driveway to the road
        int parkMat = -1;
        if (!wet && chart.park.on) {
            const glm::vec2 wp((float)wx + 0.5f, (float)wz + 0.5f);
            const slice::Park& pk = chart.park;
            if (pk.contains(wp, PARK_BANK)) {
                const glm::vec2 lp = pk.toLot(wp);
                if (lp.x >= 0 && lp.y >= 0 && lp.x <= (float)pk.w && lp.y <= (float)pk.d) {
                    const atvpark::Sample S = atvpark::at(park, lp.x, lp.y);
                    ground = (float)parkY + S.h;
                    parkMat = S.mat;
                    onRoad = false;
                } else {
                    const glm::vec2 lo = pk.lo(), hi = pk.hi();
                    const float out = std::max(std::max(lo.x - wp.x, wp.x - hi.x), std::max(lo.y - wp.y, wp.y - hi.y));
                    ground = (float)parkY + std::clamp(ground - (float)parkY, -out, out);
                }
            }
            if (drive) {
                const glm::vec2 ab = driveB - driveA;
                const float L2 = glm::dot(ab, ab), t = L2 > 0 ? std::clamp(glm::dot(wp - driveA, ab) / L2, 0.0f, 1.0f) : 0.0f;
                const float d = glm::length(wp - (driveA + ab * t)), y = driveYa + (driveYb - driveYa) * t;
                if (d < slice::ROAD_HALF + ROAD_BANK && parkMat < 0) {
                    ground = y + std::clamp(ground - y, -std::max(0.0f, d - slice::ROAD_HALF), std::max(0.0f, d - slice::ROAD_HALF));
                    onRoad = onRoad || d < slice::ROAD_HALF - 0.5f + fine.n2(wx / 7.0f, wz / 7.0f) * 1.5f;
                }
            }
        }
        c.ground = (int)std::floor(ground);
        if (wet && c.waterLevel <= c.ground) c.waterLevel = c.ground + 1;
        // what grows: the section's biome
        using namespace island;
        switch (kind) {
        case slice::PLAINS:   c.eco = Plains; break;
        case slice::WOODS:    c.eco = AutumnUplands; break;
        case slice::MAPLE:    c.eco = MapleForest; break;
        case slice::HOLLOW:   c.eco = Hollow; break;
        case slice::LAKE:     c.eco = Plains; break;
        case slice::MOUNTAIN: c.eco = MidMountain; break;
        default: c.eco = Plains; break;
        }
        // top blocks
        const float rn = fine.n2(wx / 6.0f + 3.3f, wz / 6.0f - 1.7f);
        if (mount > 4.0f || kind == slice::MOUNTAIN) {
            const float steep = slopeAt(wx, wz);
            if (mount > 12.0f || steep > 0.9f) { c.top = rn > 0.3f ? rockLichen() : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2; }
            else if (rn > 0.4f) c.top = BLOCK_GRAVEL;
        } else if (kind == slice::HOLLOW) {
            const float d = fine.n2(wx / 9.0f - 4.1f, wz / 9.0f + 2.6f);
            if (d > 0.35f) c.top = BLOCK_DIRT;
            else if (d < -0.55f) c.top = BLOCK_MUD;
        } else if (kind == slice::MAPLE && fine.n2(wx / 11.0f, wz / 11.0f) > 0.55f) {
            c.top = BLOCK_DIRT;
        }
        if (wet) {
            c.eco = PlainsLake;
            c.top = c.waterLevel - c.ground > 3 ? (rn > 0.2f ? BLOCK_GRAVEL : BLOCK_SAND) : BLOCK_SAND;
            c.sub = BLOCK_GRAVEL; c.subDepth = 2;
        } else if (shore && !onRoad && !onPad) {
            c.eco = Riparian;
            c.top = at(waterF, wx, wz) > 0.36f ? BLOCK_SAND : (rn > 0.25f ? BLOCK_GRAVEL : c.top);
        }
        if (!wet && (onRoad || onPad)) {
            // packed dirt (blocks.toml dirt_path: its pebbles and wear are its pattern, Settings > Ground
            // detail; Eddie, 2026-12-07: "create a dirt path block for our roads"). It was gravel and
            // dirt in blotches
            c.top = pathBlock;
            c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
        }
        if (parkMat >= 0) {                                 // the lot: packed dirt, mud, a pond's water
            c.top = parkMat == atvpark::MUD ? parkMud : parkGround;
            c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
            if (parkMat == atvpark::WATER) { c.top = BLOCK_MUD; c.waterLevel = std::max(c.ground + 1, parkY); }
        }
        return c;
    }
    int getSurfaceY(int wx, int wz) const override { return column(wx, wz).ground; }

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
    bool gateSite(glm::ivec3& at, int& axis) const override {
        const int k = glimmer ? chart.glimmer : chart.portal;
        if (k < 0) return false;
        const glm::vec2 p = slice::Chart::world(k);
        at = glm::ivec3((int)p.x, glimmer ? glimmerY : portalY, (int)p.y);
        const glm::ivec2 sp = spawnXZ();
        axis = std::fabs((float)sp.x - p.x) > std::fabs((float)sp.y - p.y) ? 1 : 0;
        return true;
    }

    bool treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const override {
        const int margin = 5, span = TREE_CELL - margin * 2;
        wx = cellX * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 1) * (float)span);
        wz = cellZ * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 2) * (float)span);
        if (!inside(wx, wz, 8)) return false;
        if (keptClear(wx, wz, 16.0f)) return false;   // (a maple's crown reaches out well past its trunk)
        if (second()) return treeInCell2(cellX, cellZ, wx, wz, type);
        const int kind = kindAt(chart.sampleOf(wx, wz));
        const float share = treeShare(kind) * (0.7f + 0.6f * (0.5f + 0.5f * fine.fbm(wx / 160.0f, wz / 160.0f, 2)));
        if (cellRandom(cellX, cellZ, 3) > share) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.top == BLOCK_SAND || c.top == BLOCK_STONE || c.top == BLOCK_GRAVEL || c.eco == island::Riparian) return false;
        if (lakeNear[(size_t)chart.sampleOf(wx, wz)] >= 0 && at(waterF, wx, wz) > 0.1f) return false;
        const float roll = cellRandom(cellX, cellZ, 4);
        type = kind == slice::HOLLOW ? (roll < 0.7f ? TREE_DEAD : TREE_OAK) : (roll < 0.85f ? TREE_OAK : TREE_PINE);
        type = replaceTree(type, cellX, cellZ);
        if (decorSet && !firstTreeOfDef.empty() && c.eco < decor::BIOMES) {   // the biome's own trees (decorations.toml): maples, snags, birches
            float r2 = cellRandom(cellX, cellZ, 5), acc = 0.0f;
            for (const auto& [di, sh] : decorSet->list(decor::Layer::Tree, c.eco)) {
                acc += sh;
                if (r2 >= acc) continue;
                const int first = firstTreeOfDef[(size_t)di];
                const int nv = (int)decorSet->defs[(size_t)di].variants.size();
                if (first >= 0 && nv > 0) type = first + (int)(cellRandom(cellX, cellZ, 6) * nv) % nv;
                break;
            }
        }
        if (c.ground + trees[(size_t)type].height > WORLD_HEIGHT) type = TREE_DEAD;
        return c.ground + trees[(size_t)type].height <= WORLD_HEIGHT;
    }
    // Bushes, logs and stones: the biome's [[decor]] entries, on dry ground off the roads
    bool decorInCell(int cellX, int cellZ, DecorPlace& out) const override {
        if (!decorSet || largeScale <= 0.0f) return false;
        const int margin = 1, span = DECOR_CELL - margin * 2;
        const float roll = cellRandom(cellX, cellZ, 31) / largeScale;
        if (roll > 0.6f) return false;
        const int wx = cellX * DECOR_CELL + margin + (int)(cellRandom(cellX, cellZ, 32) * span);
        const int wz = cellZ * DECOR_CELL + margin + (int)(cellRandom(cellX, cellZ, 33) * span);
        if (!inside(wx, wz, 4) || keptClear(wx, wz, 4.0f)) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.eco >= decor::BIOMES) return false;
        const auto& list = decorSet->list(decor::Layer::Large, c.eco);
        float acc = 0.0f; int pick = -1;
        for (const auto& [di, dens] : list) { acc += dens; if (roll < acc) { pick = di; break; } }
        if (pick < 0) return false;
        const decor::Def& d = decorSet->defs[(size_t)pick];
        if (d.variants.empty() || std::find(d.on.begin(), d.on.end(), c.top) == d.on.end()) return false;
        const int var = (int)(cellRandom(cellX, cellZ, 35) * d.variants.size()) % (int)d.variants.size();
        out.shape = &d.variants[(size_t)var];
        out.wx = wx; out.wz = wz; out.wy = c.ground;
        return out.wy + out.shape->top <= WORLD_HEIGHT;
    }

    // The ground before the lakes, pads and roads: the land's own height (world y)
    float landAt(int wx, int wz) const {
        if (second()) {             // (Slice 2: the chart's heights, fine noise on top; more on the mountains)
            const float b = at(mountF, wx, wz);
            return at(heightF, wx, wz) + fine.fbm(wx / 40.0f, wz / 40.0f, 3) * (1.6f + 2.4f * b)
                 + (fine.ridged(wx / 60.0f, wz / 60.0f, 3) - 0.5f) * 10.0f * b;
        }
        const float amp = at(ampF, wx, wz), off = at(offF, wx, wz), mount = at(mountF, wx, wz);
        float y = (float)Y0 + off + amp * at(roughF, wx, wz)
                + fine.fbm(wx / 40.0f, wz / 40.0f, 3) * (1.2f + 0.1f * amp);
        if (mount > 0.0f) y += mount + (fine.ridged(wx / 70.0f, wz / 70.0f, 3) - 0.5f) * std::min(60.0f, mount * 0.5f);
        return y;
    }

private:
    int size;
    slice::Chart chart;
    bool glimmer = false;                               // (Slice 2) the Glimmer portal start
    int glimmerY = 0;
    std::vector<float> heightF, seaF;                   // (Slice 2) per sample: the chart's ground; the sea, softened
    static constexpr float RIVER_HALF = 10.0f;          // (Slice 2) voxels: a river 20 wide
    static constexpr float RIVER_BANK = 72.0f;          // voxels past its edge a gorge's walls are graded back
    valley::Noise fine;
    std::vector<float> ampF, offF, mountF, roughF, waterF, depthF;   // per sample
    std::vector<int> lakeNear;                                       // per sample: the lake whose water this is or is by (-1)
    std::vector<Site> siteList;
    int portalY = 0;
    // the ATV park (worldgen/AtvPark.h): its layout, the lot's height, its driveway, its props
    atvpark::Layout park;
    int parkY = 0;
    bool drive = false;
    glm::vec2 driveA{ 0.0f }, driveB{ 0.0f };
    float driveYa = 0, driveYb = 0;
    uint16_t parkGround = BLOCK_DIRT, parkMud = BLOCK_MUD;
    uint16_t pathBlock = [] { const uint16_t i = gRegistry.getIDByName("dirt_path"); return i ? i : BLOCK_DIRT; }();   // the roads' and pads' top
    struct Prop { int wx, wz, up; uint16_t id; };
    std::vector<Prop> parkProps;
    static constexpr float PARK_BANK = 24.0f;           // voxels past the lot's edge its grading reaches
    static constexpr float ROAD_BANK = 22.0f;           // voxels past a road's edge its grading reaches

    // a sample's section kind; the mystery lake's own sections are the Hollow's (its shores, its trees)
    int kindAt(int k) const {
        const int kind = chart.kindAt(k);
        return kind == slice::LAKE && chart.lakeAt(k) == slice::Chart::MYST ? (int)slice::HOLLOW : kind;
    }
    bool inside(int wx, int wz, int m) const { const int W = size * VOXEL_DIM; return wx >= m && wz >= m && wx < W - m && wz < W - m; }
    // a field bilinear between sample middles
    float at(const std::vector<float>& f, int wx, int wz) const {
        const float x = (wx + 0.5f) / slice::SAMPLE - 0.5f, z = (wz + 0.5f) / slice::SAMPLE - 0.5f;
        const int x0 = std::clamp((int)std::floor(x), 0, slice::G - 1), z0 = std::clamp((int)std::floor(z), 0, slice::G - 1);
        const int x1 = std::min(x0 + 1, slice::G - 1), z1 = std::min(z0 + 1, slice::G - 1);
        const float tx = std::clamp(x - (float)x0, 0.0f, 1.0f), tz = std::clamp(z - (float)z0, 0.0f, 1.0f);
        auto v = [&](int a, int b) { return f[(size_t)(b * slice::G + a)]; };
        return (v(x0, z0) * (1 - tx) + v(x1, z0) * tx) * (1 - tz) + (v(x0, z1) * (1 - tx) + v(x1, z1) * tx) * tz;
    }
    float slopeAt(int wx, int wz) const {
        return std::max(std::fabs(landAt(wx + 3, wz) - landAt(wx - 3, wz)), std::fabs(landAt(wx, wz + 3) - landAt(wx, wz - 3))) / 6.0f;
    }
    static void blur(std::vector<float>& f, int r, int passes) {
        const int G = slice::G;
        std::vector<float> t(f.size());
        for (int p = 0; p < passes; p++) {
            for (int z = 0; z < G; z++) for (int x = 0; x < G; x++) {
                float s = 0; int n = 0;
                for (int d = -r; d <= r; d++) { const int a = std::clamp(x + d, 0, G - 1); s += f[(size_t)(z * G + a)]; n++; }
                t[(size_t)(z * G + x)] = s / (float)n;
            }
            for (int z = 0; z < G; z++) for (int x = 0; x < G; x++) {
                float s = 0; int n = 0;
                for (int d = -r; d <= r; d++) { const int b = std::clamp(z + d, 0, G - 1); s += t[(size_t)(b * G + x)]; n++; }
                f[(size_t)(z * G + x)] = s / (float)n;
            }
        }
    }
    static float treeShare(int kind) {
        switch (kind) {
        case slice::MAPLE: return 0.72f; case slice::WOODS: return 0.28f; case slice::HOLLOW: return 0.3f;
        case slice::PLAINS: return 0.025f; case slice::LAKE: return 0.02f;
        default: return 0.0f;
        }
    }
    static uint16_t rockLichen() { static uint16_t id = 0; if (!id) { id = gRegistry.getIDByName("lichen_stone"); if (!id) id = BLOCK_STONE; } return id; }

    // ── The fields: the ground's amplitude by kind, the Hollow's dip, the mountains, the lakes ──
    void fields() {
        const int G = slice::G, GG = G * G;
        ampF.assign((size_t)GG, 0); offF.assign((size_t)GG, 0); mountF.assign((size_t)GG, 0);
        roughF.assign(chart.rough.begin(), chart.rough.end());
        for (int k = 0; k < GG; k++) {
            switch (kindAt(k)) {
            case slice::PLAINS: case slice::LAKE: ampF[(size_t)k] = 8; break;
            case slice::WOODS: ampF[(size_t)k] = 12; break;
            case slice::HOLLOW: ampF[(size_t)k] = 6; offF[(size_t)k] = -7; break;
            default: ampF[(size_t)k] = 16; break;
            }
        }
        blur(ampF, 3, 2); blur(offF, 3, 2);
        {   // the mountains: samples into their sections, rising steeply to a wall
            std::vector<int> d((size_t)GG, -1), q;
            for (int k = 0; k < GG; k++) if (chart.kindAt(k) != slice::MOUNTAIN) { d[(size_t)k] = 0; q.push_back(k); }
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && d[(size_t)m] < 0) { d[(size_t)m] = d[(size_t)k] + 1; q.push_back(m); }
            }
            for (int k = 0; k < GG; k++) mountF[(size_t)k] = d[(size_t)k] > 0 ? std::min(260.0f, 24.0f + (float)d[(size_t)k] * 22.0f) : 0.0f;
            blur(mountF, 1, 2);
        }
        // the lakes: which water a sample is, or is beside (out to a ring road and a little more)
        waterF.assign((size_t)GG, 0); depthF.assign((size_t)GG, 0); lakeNear.assign((size_t)GG, -1);
        {
            std::vector<int> q, d((size_t)GG, -1);
            for (int k = 0; k < GG; k++) if (chart.water[(size_t)k]) { waterF[(size_t)k] = 1; lakeNear[(size_t)k] = chart.lakeAt(k); d[(size_t)k] = 0; q.push_back(k); }
            const int reach = (int)std::ceil((chart.P.ring + 3 * slice::SAMPLE) / slice::SAMPLE) + 2;
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                if (d[(size_t)k] >= reach) continue;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && d[(size_t)m] < 0) { d[(size_t)m] = d[(size_t)k] + 1; lakeNear[(size_t)m] = lakeNear[(size_t)k]; q.push_back(m); }
            }
            // depth: samples in from the shore
            std::vector<int> e((size_t)GG, -1); q.clear();
            for (int k = 0; k < GG; k++) if (!chart.water[(size_t)k]) { e[(size_t)k] = 0; q.push_back(k); }
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && e[(size_t)m] < 0) { e[(size_t)m] = e[(size_t)k] + 1; q.push_back(m); }
            }
            for (int k = 0; k < GG; k++) depthF[(size_t)k] = (float)std::max(0, e[(size_t)k]);
        }
        blur(waterF, 1, 2);
        // each lake's level: a voxel under the lowest of the land round its water's edge
        for (size_t li = 0; li < chart.lakes.size(); li++) {
            float lo = 1e9f; int n = 0;
            for (int k = G; k < GG - G; k++) {
                if (chart.water[(size_t)k] || lakeNear[(size_t)k] != (int)li) continue;
                if (!(chart.water[(size_t)k - 1] || chart.water[(size_t)k + 1] || chart.water[(size_t)(k - G)] || chart.water[(size_t)(k + G)])) continue;
                const glm::vec2 p = slice::Chart::world(k);
                lo = std::min(lo, landAt((int)p.x, (int)p.y)); n++;
            }
            chart.lakes[li].level = n ? std::floor(lo) - 1.0f : (float)Y0;
        }
    }

    // ══ Vertical Slice 2 ══════════════════════════════════════
    // The fields: the chart's ground; the lakes (their water only: the sea is apart), as the
    // first slice's; the sea softened; how mountainous each sample is (0..1: its detail)
    void fields2() {
        const int G = slice::G, GG = G * G;
        heightF = chart.height;
        ampF.assign((size_t)GG, 0); offF.assign((size_t)GG, 0); roughF.assign((size_t)GG, 0);
        mountF.assign((size_t)GG, 0);
        for (int k = 0; k < GG; k++) {
            switch (chart.biome[(size_t)chart.cellOf[(size_t)k]]) {
            case island::Foothills: case island::HighlandMoor: mountF[(size_t)k] = 0.35f; break;
            case island::LowMountain: mountF[(size_t)k] = 0.6f; break;
            case island::MidMountain: case island::HighMountain: case island::Peak: mountF[(size_t)k] = 1.0f; break;
            default: break;
            }
        }
        blur(mountF, 2, 2);
        seaF.assign((size_t)GG, 0);
        for (int k = 0; k < GG; k++) seaF[(size_t)k] = chart.sea[(size_t)k] ? 1.0f : 0.0f;
        blur(seaF, 1, 2);
        waterF.assign((size_t)GG, 0); depthF.assign((size_t)GG, 0); lakeNear.assign((size_t)GG, -1);
        auto lakeWater = [&](int k) { return chart.water[(size_t)k] && !chart.sea[(size_t)k]; };
        {
            std::vector<int> q, d((size_t)GG, -1);
            for (int k = 0; k < GG; k++) if (lakeWater(k)) { waterF[(size_t)k] = 1; lakeNear[(size_t)k] = chart.lakeAt(k); d[(size_t)k] = 0; q.push_back(k); }
            const int reach = (int)std::ceil((chart.P.ring + 3 * slice::SAMPLE) / slice::SAMPLE) + 2;
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                if (d[(size_t)k] >= reach) continue;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && d[(size_t)m] < 0 && !chart.sea[(size_t)m]) { d[(size_t)m] = d[(size_t)k] + 1; lakeNear[(size_t)m] = lakeNear[(size_t)k]; q.push_back(m); }
            }
            std::vector<int> e((size_t)GG, -1); q.clear();
            for (int k = 0; k < GG; k++) if (!lakeWater(k)) { e[(size_t)k] = 0; q.push_back(k); }
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && e[(size_t)m] < 0) { e[(size_t)m] = e[(size_t)k] + 1; q.push_back(m); }
            }
            for (int k = 0; k < GG; k++) depthF[(size_t)k] = (float)std::max(0, e[(size_t)k]);
        }
        blur(waterF, 1, 2);
        // (each lake's level is the chart's: its place on the climb)
    }
    // The rivers, in world voxels, bucketed: smoothed once (Chaikin), their water's top along them
    void riversIn() {
        for (const slice::Chart::River& r : chart.rivers) {
            if (r.pts.size() < 2) continue;
            std::vector<glm::vec2> p; std::vector<float> y;
            for (size_t i = 0; i < r.pts.size(); i++) { p.push_back(slice::Chart::world(r.pts[i])); y.push_back(r.lv[i]); }
            {
                std::vector<glm::vec2> sp{ p.front() }; std::vector<float> sy{ y.front() };
                for (size_t i = 0; i + 1 < p.size(); i++) {
                    sp.push_back(p[i] * 0.75f + p[i + 1] * 0.25f); sy.push_back(y[i] * 0.75f + y[i + 1] * 0.25f);
                    sp.push_back(p[i] * 0.25f + p[i + 1] * 0.75f); sy.push_back(y[i] * 0.25f + y[i + 1] * 0.75f);
                }
                sp.push_back(p.back()); sy.push_back(y.back());
                p.swap(sp); y.swap(sy);
            }
            for (size_t i = 0; i + 1 < p.size(); i++) {
                const int id = (int)rsegs.size();
                rsegs.push_back({ p[i], p[i + 1], y[i], y[i + 1], RIVER_HALF });
                const float reach = RIVER_HALF + RIVER_BANK + 2.0f;
                const int x0 = (int)std::floor((std::min(p[i].x, p[i + 1].x) - reach) / BUCKET), x1 = (int)std::floor((std::max(p[i].x, p[i + 1].x) + reach) / BUCKET);
                const int z0 = (int)std::floor((std::min(p[i].y, p[i + 1].y) - reach) / BUCKET), z1 = (int)std::floor((std::max(p[i].y, p[i + 1].y) + reach) / BUCKET);
                for (int bx = x0; bx <= x1; bx++) for (int bz = z0; bz <= z1; bz++) rbuckets[key(bx, bz)].push_back(id);
            }
        }
    }
    // The sea's nearest water to a sample (world x, z): what the shack faces, what the start's bonfire turns from
    glm::vec2 seaNear(int k0) const {
        if (k0 < 0) return glm::vec2(0.0f);
        const int G = slice::G, x0 = k0 % G, y0 = k0 / G;
        int best = -1, bd = 1 << 30;
        for (int b = -40; b <= 40; b++) for (int a = -40; a <= 40; a++) {
            const int X = x0 + a, Y = y0 + b;
            if (X < 0 || Y < 0 || X >= G || Y >= G || !chart.sea[(size_t)(Y * G + X)]) continue;
            if (a * a + b * b < bd) { bd = a * a + b * b; best = Y * G + X; }
        }
        return best >= 0 ? slice::Chart::world(best) : slice::Chart::world(k0) + glm::vec2(0.0f, 1.0f);
    }
    static float treeShare2(int b) {
        using namespace island;
        switch (b) {
        case MapleForest: return 0.72f; case Forest: return 0.6f; case AutumnUplands: return 0.3f; case Hollow: return 0.3f;
        case Foothills: return 0.16f; case LowMountain: return 0.14f; case MidMountain: return 0.06f; case HighMountain: return 0.015f;
        case Plateau: return 0.05f; case HighlandMoor: return 0.03f; case Grassland: return 0.04f; case Plains: return 0.025f;
        case Glimmer: return 0.0f;
        default: return 0.0f;
        }
    }
    bool treeInCell2(int cellX, int cellZ, int wx, int wz, int& type) const {
        const int b = biomeAt(wx, wz);
        const float share = treeShare2(b) * (0.7f + 0.6f * (0.5f + 0.5f * fine.fbm(wx / 160.0f, wz / 160.0f, 2)));
        if (cellRandom(cellX, cellZ, 3) > share) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.top == BLOCK_SAND || c.top == BLOCK_STONE || c.top == BLOCK_GRAVEL || c.top == BLOCK_SNOW || c.eco == island::Riparian) return false;
        if (c.top == rockLichen() || slopeAt(wx, wz) > 1.1f) return false;
        if (lakeNear[(size_t)chart.sampleOf(wx, wz)] >= 0 && at(waterF, wx, wz) > 0.1f) return false;
        const float roll = cellRandom(cellX, cellZ, 4);
        using namespace island;
        const bool high = b == Foothills || b == LowMountain || b == MidMountain || b == HighMountain || b == Plateau || b == HighlandMoor;
        type = b == Hollow ? (roll < 0.7f ? TREE_DEAD : TREE_OAK) : high ? (roll < 0.8f ? TREE_PINE : TREE_OAK) : (roll < 0.85f ? TREE_OAK : TREE_PINE);
        type = replaceTree(type, cellX, cellZ);
        if (decorSet && !firstTreeOfDef.empty() && c.eco < decor::BIOMES) {
            float r2 = cellRandom(cellX, cellZ, 5), acc = 0.0f;
            for (const auto& [di, sh] : decorSet->list(decor::Layer::Tree, c.eco)) {
                acc += sh;
                if (r2 >= acc) continue;
                const int first = firstTreeOfDef[(size_t)di];
                const int nv = (int)decorSet->defs[(size_t)di].variants.size();
                if (first >= 0 && nv > 0) type = first + (int)(cellRandom(cellX, cellZ, 6) * nv) % nv;
                break;
            }
        }
        if (c.ground + trees[(size_t)type].height > WORLD_HEIGHT) type = TREE_DEAD;
        return c.ground + trees[(size_t)type].height <= WORLD_HEIGHT;
    }
    // A column of the second slice
    TerrainColumn column2(int wx, int wz) const {
        TerrainColumn c;
        c.subDepth = DIRT_DEPTH;
        c.top = BLOCK_GRASS; c.sub = BLOCK_DIRT; c.deep = BLOCK_STONE;
        const int k = chart.sampleOf(wx, wz);
        const int b = biomeAt(wx, wz);
        float ground = landAt(wx, wz);
        const float seaW = at(seaF, wx, wz);
        if (seaW < 0.15f) ground = std::max(ground, (float)slice2::SEA + 1.0f);   // (no sea puddles inland on the beach)
        const int L = lakeNear[(size_t)k];
        bool wet = false, shore = false;
        if (L >= 0) {
            const float lv = (float)chart.lakes[(size_t)L].level;
            const float wob = 0.08f * fine.n2(wx / 19.0f + 1.3f, wz / 19.0f - 2.2f);
            const float w = at(waterF, wx, wz) + wob;
            if (w > 0.5f) {
                const float deep = std::min(1.0f, at(depthF, wx, wz) / 4.0f);
                ground = std::min(ground, lv - (2.0f + std::min(1.0f, (w - 0.5f) * 3.0f) * deep * 13.0f));
                c.waterLevel = (int)lv; wet = true;
            } else {
                ground = std::max(ground, lv + LIP);
                shore = w > 0.22f;
            }
        }
        bool onRoad = false, onPad = false;
        if (!wet) {
            for (const Site& s : siteList) {
                const float d = glm::length(glm::vec2((float)(wx - s.at.x), (float)(wz - s.at.z)));
                if (d > (float)s.r + 24.0f) continue;
                const float allow = std::max(0.0f, d - (float)s.r);
                ground = (float)s.at.y + std::clamp(ground - (float)s.at.y, -allow, allow);
                onPad = onPad || d <= (float)s.r;
            }
            float ry = 0.0f, rh = slice::ROAD_HALF;
            const float rd = roadAt((float)wx + 0.5f, (float)wz + 0.5f, ry, &rh);
            if (rd < rh + ROAD_BANK) {
                const float allow = std::max(0.0f, rd - rh);
                ground = ry + std::clamp(ground - ry, -allow, allow);
                onRoad = rd < rh - 0.5f + fine.n2(wx / 7.0f, wz / 7.0f) * 1.5f;
            }
        }
        int parkMat = -1;
        if (!wet && chart.park.on) {
            const glm::vec2 wp((float)wx + 0.5f, (float)wz + 0.5f);
            const slice::Park& pk = chart.park;
            if (pk.contains(wp, PARK_BANK)) {
                const glm::vec2 lp = pk.toLot(wp);
                if (lp.x >= 0 && lp.y >= 0 && lp.x <= (float)pk.w && lp.y <= (float)pk.d) {
                    const atvpark::Sample S = atvpark::at(park, lp.x, lp.y);
                    ground = (float)parkY + S.h; parkMat = S.mat; onRoad = false;
                } else {
                    const glm::vec2 lo = pk.lo(), hi = pk.hi();
                    const float out = std::max(std::max(lo.x - wp.x, wp.x - hi.x), std::max(lo.y - wp.y, wp.y - hi.y));
                    ground = (float)parkY + std::clamp(ground - (float)parkY, -out, out);
                }
            }
            if (drive) {
                const glm::vec2 ab = driveB - driveA;
                const float L2 = glm::dot(ab, ab), t = L2 > 0 ? std::clamp(glm::dot(wp - driveA, ab) / L2, 0.0f, 1.0f) : 0.0f;
                const float d = glm::length(wp - (driveA + ab * t)), y = driveYa + (driveYb - driveYa) * t;
                if (d < slice::ROAD_HALF + ROAD_BANK && parkMat < 0) {
                    ground = y + std::clamp(ground - y, -std::max(0.0f, d - slice::ROAD_HALF), std::max(0.0f, d - slice::ROAD_HALF));
                    onRoad = onRoad || d < slice::ROAD_HALF - 0.5f + fine.n2(wx / 7.0f, wz / 7.0f) * 1.5f;
                }
            }
        }
        // the rivers: cut in, their water's top falling along them; a gorge's walls graded back
        bool river = false, riverBank = false;
        {
            float ry = 0.0f;
            const float d = riverAt((float)wx + 0.5f, (float)wz + 0.5f, ry);
            if (d < RIVER_HALF + RIVER_BANK) {
                const float wall = ry + 1.0f + std::max(0.0f, d - RIVER_HALF) * 1.4f;
                if (ground > wall) ground = wall;
                if (d < RIVER_HALF) {
                    const float u = d / RIVER_HALF;
                    ground = std::min(ground, ry - 2.0f - 3.0f * (1.0f - u * u));
                    c.waterLevel = std::max(c.waterLevel, (int)std::floor(ry));
                    river = true; onRoad = false;
                } else riverBank = d < RIVER_HALF + 8.0f;
            }
        }
        c.ground = (int)std::floor(ground);
        // the sea
        bool inSea = false;
        if (!wet && c.ground < slice2::SEA && c.waterLevel <= c.ground) { c.waterLevel = slice2::SEA; inSea = true; }
        if (wet && c.waterLevel <= c.ground) c.waterLevel = c.ground + 1;
        // what grows: the section's biome; the top by it and by the slope
        using namespace island;
        c.eco = (uint8_t)b;
        const float rn = fine.n2(wx / 6.0f + 3.3f, wz / 6.0f - 1.7f);
        const bool cliffy = chart.cliff[(size_t)k] != 0;
        const float steep = (onRoad || onPad || parkMat >= 0) ? 0.0f : slopeAt(wx, wz);
        switch (b) {
        case Ocean: case Beach:
            c.top = BLOCK_SAND; c.sub = BLOCK_SAND; c.subDepth = 4; break;
        case Peak:
            c.top = steep > 1.0f ? BLOCK_STONE : BLOCK_SNOW; c.sub = BLOCK_STONE; c.subDepth = 2; break;
        case HighMountain:
            c.top = steep > 0.8f || rn > 0.2f ? (rn > 0.5f ? rockLichen() : BLOCK_STONE) : BLOCK_GRAVEL; c.sub = BLOCK_STONE; c.subDepth = 2; break;
        case MidMountain:
            if (steep > 0.9f) { c.top = rn > 0.3f ? rockLichen() : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2; }
            else if (rn > 0.45f) c.top = BLOCK_GRAVEL;
            break;
        case LowMountain: case Foothills: case Plateau:
            if (steep > 1.0f) { c.top = rn > 0.3f ? rockLichen() : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2; }
            else if (rn > 0.6f) c.top = BLOCK_GRAVEL;
            break;
        case HighlandMoor:
            if (steep > 1.0f) { c.top = BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2; }
            else if (fine.n2(wx / 9.0f, wz / 9.0f) > 0.4f) c.top = BLOCK_DIRT;
            break;
        case Hollow: {
            const float d = fine.n2(wx / 9.0f - 4.1f, wz / 9.0f + 2.6f);
            if (d > 0.35f) c.top = BLOCK_DIRT; else if (d < -0.55f) c.top = BLOCK_MUD;
            break; }
        case MapleForest:
            if (fine.n2(wx / 11.0f, wz / 11.0f) > 0.55f) c.top = BLOCK_DIRT;
            break;
        default: break;
        }
        if (b != Ocean && b != Beach && b != Peak && b != HighMountain && (cliffy || steep > 1.4f)) {   // (sheer ground: bare rock)
            c.top = rn > 0.4f ? rockLichen() : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2;
        }
        if (wet) {
            c.eco = PlainsLake;
            c.top = c.waterLevel - c.ground > 3 ? (rn > 0.2f ? BLOCK_GRAVEL : BLOCK_SAND) : BLOCK_SAND;
            c.sub = BLOCK_GRAVEL; c.subDepth = 2;
        } else if (river) {
            c.eco = Riparian;
            c.top = rn > 0.1f ? BLOCK_GRAVEL : BLOCK_SAND; c.sub = BLOCK_GRAVEL; c.subDepth = 2;
        } else if (inSea) {
            c.eco = Ocean;
            c.top = slice2::SEA - c.ground > 8 && rn > 0.3f ? BLOCK_GRAVEL : BLOCK_SAND; c.sub = BLOCK_SAND; c.subDepth = 4;
        } else if ((shore || riverBank) && !onRoad && !onPad && c.top != BLOCK_STONE && c.top != rockLichen()) {
            c.eco = Riparian;
            if (shore) c.top = at(waterF, wx, wz) > 0.36f ? BLOCK_SAND : (rn > 0.25f ? BLOCK_GRAVEL : c.top);
        }
        if (!wet && !river && (onRoad || onPad)) {
            c.top = pathBlock; c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
        }
        if (parkMat >= 0) {
            c.top = parkMat == atvpark::MUD ? parkMud : parkGround;
            c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
            if (parkMat == atvpark::WATER) { c.top = BLOCK_MUD; c.waterLevel = std::max(c.ground + 1, parkY); }
        }
        return c;
    }

    // ── The roads, in world voxels, bucketed; each point's height eased along it ──
    struct Seg { glm::vec2 a, b; float ya, yb; float half = slice::ROAD_HALF; };
    std::vector<Seg> segs;
    std::unordered_map<int64_t, std::vector<int>> buckets;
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
    void roadsIn() {
        for (const slice::Road& r : chart.roads) {
            if (r.pts.size() < 2) continue;
            // smoothed (Chaikin, twice): the 16-direction steps become curves
            std::vector<glm::vec2> p;
            for (const glm::vec2& q : r.pts) p.push_back(slice::Chart::world(q));
            for (int it = 0; it < 2; it++) {
                std::vector<glm::vec2> s{ p.front() };
                for (size_t i = 0; i + 1 < p.size(); i++) { s.push_back(p[i] * 0.75f + p[i + 1] * 0.25f); s.push_back(p[i] * 0.25f + p[i + 1] * 0.75f); }
                s.push_back(p.back());
                p.swap(s);
            }
            // its height: the ground along it, averaged over about 120 voxels, then no steeper than 1 in 4
            std::vector<float> y(p.size()), m(p.size());
            for (size_t i = 0; i < p.size(); i++) y[i] = bedAt(p[i].x, p[i].y);
            for (size_t i = 0; i < p.size(); i++) {
                float s = 0, w = 0, along = 0;
                for (size_t j = i; j > 0 && along < 60.0f; j--) { along += glm::length(p[j] - p[j - 1]); s += y[j - 1]; w += 1; }
                along = 0;
                for (size_t j = i; j + 1 < p.size() && along < 60.0f; j++) { along += glm::length(p[j + 1] - p[j]); s += y[j + 1]; w += 1; }
                m[i] = (s + y[i]) / (w + 1);
            }
            for (int pass = 0; pass < 2; pass++) {
                for (size_t i = 1; i < p.size(); i++) m[i] = std::clamp(m[i], m[i - 1] - glm::length(p[i] - p[i - 1]) * 0.25f, m[i - 1] + glm::length(p[i] - p[i - 1]) * 0.25f);
                for (size_t i = p.size() - 1; i > 0; i--) m[i - 1] = std::clamp(m[i - 1], m[i] - glm::length(p[i] - p[i - 1]) * 0.25f, m[i] + glm::length(p[i] - p[i - 1]) * 0.25f);
            }
            for (size_t i = 0; i + 1 < p.size(); i++) {
                const int id = (int)segs.size();
                segs.push_back({ p[i], p[i + 1], m[i], m[i + 1], r.trail ? slice2::TRAIL_HALF : slice::ROAD_HALF });
                const float reach = slice::ROAD_HALF + ROAD_BANK + 2.0f;
                const int x0 = (int)std::floor((std::min(p[i].x, p[i + 1].x) - reach) / BUCKET), x1 = (int)std::floor((std::max(p[i].x, p[i + 1].x) + reach) / BUCKET);
                const int z0 = (int)std::floor((std::min(p[i].y, p[i + 1].y) - reach) / BUCKET), z1 = (int)std::floor((std::max(p[i].y, p[i + 1].y) + reach) / BUCKET);
                for (int bx = x0; bx <= x1; bx++) for (int bz = z0; bz <= z1; bz++) buckets[key(bx, bz)].push_back(id);
            }
        }
    }
public:
    // voxels from the nearest road's middle (1e9 none near), and the road's height there
    float roadAt(float wx, float wz, float& y, float* half = nullptr) const {
        auto it = buckets.find(key((int)std::floor(wx / BUCKET), (int)std::floor(wz / BUCKET)));
        if (it == buckets.end()) return 1e9f;
        float best = 1e9f;
        const glm::vec2 q(wx, wz);
        for (int id : it->second) {
            const Seg& s = segs[(size_t)id];
            const glm::vec2 ab = s.b - s.a;
            const float L2 = glm::dot(ab, ab);
            const float t = L2 > 0 ? std::clamp(glm::dot(q - s.a, ab) / L2, 0.0f, 1.0f) : 0.0f;
            const float d = glm::length(q - (s.a + ab * t));
            if (d < best) { best = d; y = s.ya + (s.yb - s.ya) * t; if (half) *half = s.half; }
        }
        return best;
    }
    // (Slice 2) voxels from the nearest river's middle (1e9 none near), its water's top there, its way downstream
    float riverAt(float wx, float wz, float& y, glm::vec2* dir = nullptr) const {
        auto it = rbuckets.find(key((int)std::floor(wx / BUCKET), (int)std::floor(wz / BUCKET)));
        if (it == rbuckets.end()) return 1e9f;
        float best = 1e9f;
        const glm::vec2 q(wx, wz);
        for (int id : it->second) {
            const Seg& s = rsegs[(size_t)id];
            const glm::vec2 ab = s.b - s.a;
            const float L2 = glm::dot(ab, ab);
            const float t = L2 > 0 ? std::clamp(glm::dot(q - s.a, ab) / L2, 0.0f, 1.0f) : 0.0f;
            const float d = glm::length(q - (s.a + ab * t));
            if (d < best) { best = d; y = s.ya + (s.yb - s.ya) * t; if (dir) *dir = L2 > 0 ? ab / std::sqrt(L2) : glm::vec2(0.0f); }
        }
        return best;
    }
    // (Slice 2) its rivers run downstream (the chunk shader moves their surface)
    glm::vec2 flowAt(int wx, int wz) const override {
        if (!second()) return glm::vec2(0.0f);
        float y = 0; glm::vec2 d(0.0f);
        return riverAt((float)wx + 0.5f, (float)wz + 0.5f, y, &d) < RIVER_HALF + 2.0f ? d * 0.6f : glm::vec2(0.0f);
    }
    // (Slice 2) the section's biome here (an island::Biome), its edge jittered as the first slice's kinds
    int biomeAt(int wx, int wz) const {
        const int jx = wx + (int)(fine.n2(wx / 23.0f, wz / 23.0f) * 14.0f), jz = wz + (int)(fine.n2(wx / 23.0f + 7.7f, wz / 23.0f - 3.1f) * 14.0f);
        return chart.biome[(size_t)chart.cellOf[(size_t)chart.sampleOf(jx, jz)]];
    }
private:
    // ── The places: a pad each, level with the ground at its middle ──
    glm::ivec2 spawnXZ() const {
        if (glimmer) { const glm::vec2 p = slice::Chart::world(chart.glimmer); return { (int)p.x + 8, (int)p.y }; }   // (by the Glimmer portal)
        if (chart.start < 0) return { slice::WORLD / 2, slice::WORLD / 2 };
        const glm::vec2 p = slice::Chart::world(chart.start);
        return { (int)p.x, (int)p.y };
    }
    void sitesIn() {
        auto padAt = [&](glm::vec2 p, int r) {
            float ry = 0.0f;
            const float rd = roadAt(p.x, p.y, ry);
            return rd < slice::ROAD_HALF + r + 6.0f ? ry : bedAt(p.x, p.y);   // (by a road: level with it)
        };
        auto add = [&](Site::Kind k, int index, glm::vec2 p, int r) {
            Site s; s.kind = k; s.index = index; s.r = r;
            s.at = glm::ivec3((int)p.x, (int)std::floor(padAt(p, r)), (int)p.y);
            siteList.push_back(s);
        };
        // the starter lake's bonfire: a few steps up the shore from the start, away from the water
        if (!chart.fires.empty() && chart.start >= 0) {
            glm::vec2 p = slice::Chart::world(chart.start);
            glm::vec2 away = p - (second() ? seaNear(chart.start) : slice::Chart::world(glm::vec2(chart.lakes[0].cx, chart.lakes[0].cy)));
            away = glm::length(away) > 0 ? glm::normalize(away) : glm::vec2(1, 0);
            add(Site::Bonfire, 0, p + away * 10.0f, 5);
        }
        for (size_t i = 1; i < chart.fires.size(); i++) add(Site::Bonfire, (int)i, slice::Chart::world(chart.fires[i]), 5);
        if (chart.shack >= 0) {
            glm::vec2 p = slice::Chart::world(chart.shack);
            if (second()) {     // (Slice 2: its chart sample is on the sea's edge; the site a way up the beach, the shack walked back down to the water)
                const glm::vec2 away = p - seaNear(chart.shack);
                if (glm::length(away) > 0.0f) p += glm::normalize(away) * 56.0f;
            }
            add(Site::Shack, 0, p, 10);
        }
        for (size_t i = 0; i < chart.landmarks.size(); i++) {
            if (i == 0 && chart.park.on) continue;          // (landmark 1 is the ATV park)
            add(Site::Landmark, (int)i + 1, slice::Chart::world(chart.landmarks[i].k), 4);
        }
        if (second() && chart.rare >= 0)                    // (Slice 2: the rare landmark beside the trail; a post for now)
            add(Site::Landmark, (int)chart.landmarks.size() + 1, slice::Chart::world(chart.rare), 4);
        if (chart.park.on) parkIn();
        if (glimmer) {                                      // (the Glimmer portal's pad: its gate is Portals')
            const glm::vec2 p = slice::Chart::world(chart.glimmer);
            glimmerY = (int)std::floor(padAt(p, 10));
            Site s; s.kind = Site::Landmark; s.index = -1; s.r = 10; s.at = glm::ivec3((int)p.x, glimmerY, (int)p.y);
            siteList.push_back(s);
        }
        if (chart.portal >= 0) {   // (the portal's pad: levelled, nothing placed on it; its gate is Portals')
            const glm::vec2 p = slice::Chart::world(chart.portal);
            portalY = (int)std::floor(padAt(p, 10));
            Site s; s.kind = Site::Landmark; s.index = -1; s.r = 10; s.at = glm::ivec3((int)p.x, portalY, (int)p.y);
            siteList.push_back(s);
        }
        placeable.clear();
        for (const Site& s : siteList) if (s.index >= 0) placeable.push_back(s);
    }
    std::vector<Site> placeable;
    // The ATV park: the lot's level (the ground's average over it, never under a
    // lake's water), its driveway (from the gate straight out to the road), its props
    void parkIn() {
        const slice::Park& pk = chart.park;
        float sum = 0; int n = 0;
        for (int z = 16; z < pk.d; z += 32) for (int x = 16; x < pk.w; x += 32) {
            const glm::vec2 p = pk.toWorld(glm::vec2((float)x, (float)z));
            sum += bedAt(p.x, p.y); n++;
        }
        parkY = n ? (int)std::floor(sum / (float)n) : Y0;
        auto id = [](const std::string& name, uint16_t def) { const uint16_t i = gRegistry.getIDByName(name); return i ? i : def; };
        parkGround = id(park.ground, BLOCK_DIRT); parkMud = id(park.mud, BLOCK_MUD);
        const uint16_t post = id(park.post, BLOCK_LOG_Y), rail = id(park.rail, BLOCK_PLANKS), bale = id(park.bale, BLOCK_PLANKS);
        // the driveway: out of the gate until it's on the road
        const glm::vec2 out = pk.out();
        float ry = 0.0f;
        for (int t = 0; t < 8 * slice::SAMPLE; t++) {
            const glm::vec2 p = pk.gate + out * (float)t;
            if (roadAt(p.x, p.y, ry) < slice::ROAD_HALF * 0.5f) {
                drive = true; driveA = pk.gate - out * 8.0f; driveB = p; driveYa = (float)parkY; driveYb = ry;
                break;
            }
        }
        parkProps.clear();
        atvpark::props(park, [&](int x, int z, int up, int what) {
            const glm::vec2 p = pk.toWorld(glm::vec2((float)x + 0.5f, (float)z + 0.5f));
            parkProps.push_back({ (int)std::floor(p.x), (int)std::floor(p.y), up, what == 0 ? post : what == 1 ? rail : bale });
        });
    }
    // trees and decorations keep off the roads, the pads, the portal and the ATV park
    bool keptClear(int wx, int wz, float margin) const {
        if (chart.park.on && chart.park.contains(glm::vec2((float)wx, (float)wz), margin + 4.0f)) return true;
        if (drive) {
            const glm::vec2 p((float)wx, (float)wz), ab = driveB - driveA;
            const float L2 = glm::dot(ab, ab), t = L2 > 0 ? std::clamp(glm::dot(p - driveA, ab) / L2, 0.0f, 1.0f) : 0.0f;
            if (glm::length(p - (driveA + ab * t)) < slice::ROAD_HALF + margin) return true;
        }
        for (const Site& s : siteList)
            if (glm::length(glm::vec2((float)(wx - s.at.x), (float)(wz - s.at.z))) < (float)s.r + margin) return true;
        float y;
        if (second() && riverAt((float)wx + 0.5f, (float)wz + 0.5f, y) < RIVER_HALF + margin) return true;
        return roadAt((float)wx + 0.5f, (float)wz + 0.5f, y) < slice::ROAD_HALF + margin;
    }
protected:
    // The ATV park's fence and hay bales, stamped in with the chunks (into air: a
    // column's own ground under each, so they follow the lot's shapes)
    void carveSection(uint16_t* vox, int x0, int z0, int y0, const std::vector<TerrainColumn>& cols) const override {
        if (parkProps.empty()) return;
        const int D = VOXEL_DIM;
        const glm::vec2 lo = chart.park.lo() - 2.0f, hi = chart.park.hi() + 2.0f;
        if (hi.x < (float)x0 || lo.x >= (float)(x0 + D) || hi.y < (float)z0 || lo.y >= (float)(z0 + D)) return;
        for (const Prop& p : parkProps) {
            const int lx = p.wx - x0, lz = p.wz - z0;
            if (lx < 0 || lz < 0 || lx >= D || lz >= D) continue;
            const int ly = cols[(size_t)lx * D + lz].ground + p.up - y0;
            if (ly < 0 || ly >= D) continue;
            uint16_t& v = vox[((size_t)ly * D + lx) * D + lz];
            if (v == BLOCK_AIR) v = p.id;
        }
    }
    int partsTop(int cx, int cz) const override {
        if (parkProps.empty()) return 0;
        const int D = VOXEL_DIM;
        const glm::vec2 lo = chart.park.lo() - 2.0f, hi = chart.park.hi() + 2.0f;
        if (hi.x < (float)(cx * D) || lo.x >= (float)(cx * D + D) || hi.y < (float)(cz * D) || lo.y >= (float)(cz * D + D)) return 0;
        float top = 0.0f;
        for (const atvpark::Feature& f : park.features) top = std::max(top, f.h + f.rim);
        return parkY + (int)std::ceil(top) + 20;            // (the tallest shape, a fence or a bale stack on it)
    }
public:
    // The places to put a structure on (GameSession::tickSlice): bonfires, the shack, the landmarks' posts
    const std::vector<Site>& placeSites() const { return placeable; }
};
