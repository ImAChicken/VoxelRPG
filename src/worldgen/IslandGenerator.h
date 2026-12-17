#pragma once
#include "IslandChart.h"
#include "BiomeCollapse.h"
#include "BiomeTable.h"
#include "TerrainBake.h"
#include "WorldGenParams.h"
#include <chrono>
#include <string>
#include <iostream>
#include "../chunk/TerrainGenerator.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

// ══════════════════════════════════════════════════════════
// IslandGenerator — the "Island" world type
// ══════════════════════════════════════════════════════════
// Turns an IslandChart (one cell per chunk, made by the biome
// collapse in BiomeCollapse.h) into voxels. The chart decides
// WHAT each chunk is; this decides how it looks up close:
//
//   height     each cell's chart height, blended smoothly
//              between cell centres (Catmull-Rom), then each
//              biome's own relief (BiomeTable.h): plains mostly
//              flat with scattered hills, forest rolling,
//              mountains ridged … blended across the borders.
//              Steep sea cliffs, and valleys cut along the rivers
//   edges      where two biomes meet, their surfaces mix in a
//              ragged band whose width depends on the biomes
//              (wide for swamp and forest, narrow for ash);
//              beaches follow the height of the ground instead
//   coastline  the blend crosses sea level between land and
//              sea cells; a gentle domain warp keeps it from
//              following the chunk grid
//   materials  from the nearest cell's biome (sand on beaches,
//              ash in the volcanic quarter …), bare rock on
//              steep slopes and snow above the snow line
//   water      sea level everywhere below it; lakes at their
//              own level; rivers cut as channels along the
//              chart's river cells
//   roads      gravel along the chart's road, plank bridges
//              where it crosses water
//   features   village plazas, hot spring pools, lava pools,
//              cave mouths
//   trees      density and kind by biome
//
// Heights: sea level 160 (53 ft of ocean below it), the
// summit around 950 — roughly 260 ft above the waves, in a
// world 1024 voxels (341 ft) tall.
// World options (New World screen, saved with the world)
struct IslandOptions {
    std::string bakeCache;      // where to keep the bake (world folder); "" = don't
    WorldGenParams params;      // the New World screen's sliders
    bool erosion      = true;   // bake the ground with erosion (TerrainBake.h)
    bool guidedRivers = true;   // the chart's designed river leads; streams join it.
                                // Off: rivers go wherever the water runs
};

class IslandGenerator : public TerrainGenerator {
    struct Shape;
public:
    static constexpr int   SEA_LEVEL   = 160;   // water surface
    static constexpr int   PEAK_HEIGHT = 900;   // chart height 1.0, before crags
    static constexpr int   MAX_GROUND  = 1000;  // nothing rises above this
    static constexpr float WARP        = 40.0f; // coastline wobble (voxels)
    static constexpr float SNOW_LINE   = SEA_LEVEL + 0.70f * (PEAK_HEIGHT - SEA_LEVEL);

    using Options = IslandOptions;
    static inline int dbgOff = 0;   // testing: 1 bank settle, 2 bank slope, 4 lake rim
    // Bump when the chart, relief or anything feeding the bake
    // changes what a world looks like (cached bakes rebuild)
    static constexpr int GEN_VERSION = 6;   // 5: canyons  6: two canyons, mesa, rivers end at canyons

    //   singleBiome  ≥ 0: a single-biome world of that biome
    IslandGenerator(int seed, int chartSize, int singleBiome = -1, Options opt = Options());

    const island::Chart& getChart() const { return chart; }

    // ── Column ────────────────────────────────────────────
    TerrainColumn column(int wx, int wz) const override;

    int getSurfaceY(int wx, int wz) const override {
        return column(wx, wz).ground;
    }

    glm::ivec3 spawnPoint(int, int) const override;

    // The chart's villages (markers of kind "village"), at their cell's
    // middle: the plaza the generator levels there
    std::vector<VillageSite> villageSites() const override;

protected:
    // Trees by biome: how likely a tree cell is filled, and
    // which kinds grow there
    bool treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const override;

public:
    // A single-biome world has no sea around it
    int seaLevel() const override { return chart.singleBiome >= 0 ? -1 : SEA_LEVEL; }

    // Rivers run from the high end of their segments to the low
    // (lines are traced from the source, so a level stretch runs on
    // the way the line goes); faster where they drop. Canyon rivers
    // too. Anything else: still.
    glm::vec2 flowAt(int wx, int wz) const override;

    float forestCover(int wx, int wz) const override {
        float chance = 0.0f;
        int type;
        if (!biomeTrees(ecoAt(wx, wz, (float)shape(wx, wz).h), 0.5f, chance, type)) return 0.0f;
        return chance;
    }

protected:
    // Which trees grow in a biome: how likely a tree cell is
    // filled, and (from a 0..1 roll) which kind
    bool biomeTrees(int biome, float roll, float& chance, int& type) const;

    // The biome at a world position: the nearest chart cell
    // to the warped point
    int biomeAt(int wx, int wz) const {
        float u = (wx + warpX.GetNoise((float)wx, (float)wz) * WARP) / (float)VOXEL_DIM;
        float v = (wz + warpZ.GetNoise((float)wx, (float)wz) * WARP) / (float)VOXEL_DIM;
        return chart.at(std::clamp((int)std::floor(u), 0, chart.size - 1),
                        std::clamp((int)std::floor(v), 0, chart.size - 1));
    }

    // ── The biome that decides surface blocks and trees ──
    // A cell's land biome, or the overlay where that changes
    // the ground (banks, villages, springs, caves, lakes)
    int ecoCell(int idx) const;

    // Where biomes meet, which one a column belongs to. Each
    // biome sets how wide a band it mixes over (TileDef::edge);
    // inside the band a column picks one side by a ragged noise.
    // Beaches and the sea follow height instead: sand wherever
    // the ground is near the water, sea floor below it.
    int ecoAt(int wx, int wz, float h) const;

    // Block ids by name (0 → the fallback, e.g. before the registry loads)
    static uint16_t blockId(const char* name, uint16_t fallback) {
        uint16_t id = gRegistry.getIDByName(name);
        return id ? id : fallback;
    }

    // Canyon walls in layered rock (limestone, sandstone in the canyon
    // country), grass or red sand on the ledges, gravel and grass on
    // the floor
    void canyonSurface(const Shape& sh, int eco, int wx, int wz, float m, TerrainColumn& c) const;

    // The look of the four upland surfaces, on top of materials()
    void surfaceDetail(int eco, int wx, int wz, float h, float m, TerrainColumn& c) const;

    // Surfaces that don't come from the chart: ground near a lava lake
    // is ashlands, and big patches of the canyon country are autumn
    // uplands instead (golden woods on the gentler ground)
    int surfaceBiome(int pick, int wx, int wz) const;

    // ── After the bake ────────────────────────────────────
    // Biome and cell from the chart; height and lakes from the bake
    void bakedShape(int wx, int wz, Shape& out) const;

    // How easily the ground at a world point erodes
    float erodibilityAt(int wx, int wz) const;

    void bakeTerrain();

    // ── River banks ───────────────────────────────────────
    // A river is held one voxel below its banks. Where the land
    // beside it dips lower than the water, the bank would be a thin
    // wall with the river perched on it. Each such dip is settled
    // on the bake's grid, one of two ways:
    //   enclosed (a hollow next to the river)  it fills with water
    //       at the river's level: a pond opening off the river, a
    //       wider bend
    //   open (the river runs along a slope, or the dip runs off)
    //       the ground is built up into a sloped embankment, flat
    //       by the water and falling away at about 1 in 2
    void settleRiverBanks(const std::vector<TerrainBake::RiverLine>& lines);

    // ── Rock formations ───────────────────────────────────
    // Made once from noise; placed by rockInCell() below
    enum RockKind { RockBoulder, RockBigBoulder, RockOutcrop, RockSpire, RockLedge, ROCK_KINDS };
    enum RockStone { StonePlain, StoneVolcanic, StoneMossy, StoneLimestone, StoneSandstone, ROCK_STONES };
    static constexpr int ROCK_VARIANTS = 4;    // per kind and stone (ledges: one per direction)
    int rockIndex(int stone, int kind, int variant) const {
        return (stone * ROCK_KINDS + kind) * ROCK_VARIANTS + variant;
    }

    void buildRocks();

    // Steepness at a point (rise over run)
    float slopeAt(int wx, int wz) const {
        if (baked) return bake.slope((float)wx, (float)wz);
        float h = shape(wx, wz).h;
        return std::max(std::fabs(shape(wx + 3, wz).h - h), std::fabs(shape(wx, wz + 3).h - h)) / 3.0f;
    }

    // Where rocks stand: outcrops and overhanging ledges on steep
    // ground (the cliff mask), boulders on scree, and a few loose
    // boulders, spires and outcrops by biome
    bool rockInCell(int cellX, int cellZ, RockPlace& out) const override;

    // ── Overhangs and alcoves ─────────────────────────────
    // On steep rock faces, pockets are hollowed into the face a
    // few voxels below the top, under a solid lip: the lip hangs
    // out over them. Only voxels near the open side of the face
    // are taken, so nothing is left floating.
    void carveSection(uint16_t* vox, int x0, int z0, int y0,
                      const std::vector<TerrainColumn>& cols) const override;

    // ── Decorations (world/Decorations.h) ─────────────────
    // Bushes, logs, stones and the like: which one a 10-voxel
    // cell holds, from decorations.toml's [[decor]] entries
    bool decorInCell(int cellX, int cellZ, DecorPlace& out) const override;

    // Landmarks keep off roads, villages and other set pieces
    bool landmarkSpotOk(int wx, int wz) const override;

    // The spawn willow: a few steps from where players appear, on
    // the first dry, level spot in a ring around it
    bool spawnLandmarkSpot(int& wx, int& wz) const override;

public:
    // Canyon river segments (x0, z0, x1, z1, floor0, floor1), for tests and tools
    std::vector<std::array<float, 6>> canyonLines() const;
    const TerrainBake& getBake() const { return bake; }
    bool isBaked() const { return baked; }

private:
    WorldGenParams gp;
    island::Chart chart;
    FastNoiseLite warpX, warpZ, detail, mix, hills, ridges, reliefN, overhangN, autumnN;
    std::vector<glm::vec2> lavaCells;    // centres of lava lake cells (world voxels)
    Options options;
    TerrainBake bake;
    bool baked = false;

    // The ground levelled round each village site (column()): worked
    // out once, the first time it's asked for (worker threads too)
    static constexpr float VILLAGE_FLAT = 110.0f, VILLAGE_EASE = 60.0f;
    struct VillageGround { float x, z, flat; };
    mutable std::once_flag villageOnce;
    mutable std::vector<VillageGround> villageGroundList;
    const std::vector<VillageGround>& villageGround() const;
    std::vector<TerrainBake::RiverLine> guideLines;   // designed rivers, smoothed
    struct Fall { float x, z, dx, dz, top, bottom, hw; };
    std::vector<Fall> falls;
    std::vector<std::vector<int>> fallTable;           // per chart cell: falls nearby


    // Per chart cell
    std::vector<float> cellHeight;   // ground height (voxels)
    std::vector<float> lakeLevel;    // lake surface, or -1

    // Line segments (world voxels) for rivers and roads,
    // listed under every chart cell they pass near
    struct Seg { float ax, az, bx, bz, halfWidth, ha, hb; };   // ha/hb: valley floor at each end
    std::vector<std::vector<Seg>> riverSegs, roadSegs;
    // Canyons: their rivers' paths, listed under nearby cells like
    // riverSegs, but kept after the bake (the ground is cut along
    // them every time a column is built)
    std::vector<std::vector<Seg>> canyonSegs;
    size_t canyonGuides = 0;                 // the first guideLines are the canyons' rivers
    std::vector<uint8_t> mesaCell;           // chart cells between the two canyons
    static constexpr float CANYON_REACH = 110.0f;   // furthest a canyon wall reaches from its river

    int cellIndex(int ci, int cj) const {
        ci = std::clamp(ci, 0, chart.size - 1);
        cj = std::clamp(cj, 0, chart.size - 1);
        return cj * chart.size + ci;
    }

    static bool isRiver(int b) {
        using namespace island;
        return b == MountainRiver || b == LowlandRiver || b == SwampRiver ||
               b == Delta || b == RiverFork;
    }
    static bool isLake(int b) {
        using namespace island;
        return b == MountainLake || b == LowMountainLake || b == PlainsLake ||
               b == ForestLake || b == LavaLake;
    }
    static bool isRoad(int b) {
        using namespace island;
        return b == Road || b == Bridge || b == MountainPass;
    }
    static bool isSea(int b) {
        using namespace island;
        return b == DeepOcean || b == Ocean || b == Shallows ||
               b == RockyShallows || b == SwampShallows;
    }
    static bool flatBiome(int b) {
        using namespace island;
        return b == Village || b == PlainsVillage || b == Beach || b == SwampBeach ||
               b == MarshBeach || b == Swamp || b == Marsh || isLake(b) || isRiver(b);
    }
    static bool mountainBiome(int b) {
        using namespace island;
        return b == LowMountain || b == MidMountain || b == HighMountain ||
               b == Plateau || b == Peak || b == SeaCliffs;
    }

    // Chart height (0..1) → voxels. Low ground stays low, so
    // coasts are gentle and the mountain rises steeply.
    static float landHeight(float e) {
        return SEA_LEVEL + 2.0f + std::pow(std::max(e, 0.0f), 1.6f) *
               (float)(PEAK_HEIGHT - SEA_LEVEL - 2);
    }

    static float smooth01(float a, float b, float x) {
        float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // ── The shape of the ground ──────────────────────────
    // Everything about a column's height that does not depend
    // on its materials. Also used at neighbouring points to
    // measure the slope.
    struct Shape {
        float h = 0;                       // ground height (voxels)
        int   ni = 0, nj = 0, biome = 0;   // nearest chart cell
        float lakeW = 0, lakeLvl = -1;
        uint16_t lakeFluid = BLOCK_WATER;
        float canyon = 0;                  // how far a canyon cut the ground down here (voxels)
        uint8_t canyonPart = 0;            // 0 outside, 1 floor, 2 wall, 3 ledge
    };

    //   forBake  the ground before erosion: no fine bumps, and
    //            (guided rivers) only a shallow guide channel
    Shape shape(int wx, int wz, bool forBake = false) const;

    void prepare();

    // ── Canyons ───────────────────────────────────────────
    // Up to three canyons through the uplands of the volcanic
    // quadrant (karst, canyon country, moor): each starts high, near
    // the middle of the island, and runs to the sea along the cheapest
    // mostly-downhill route over the chart. Returned as cell paths
    // with the floor height at each cell: cut deep in the middle
    // (up to ~55 voxels below the land), coming out at sea level.
    std::vector<std::pair<std::vector<int>, std::vector<float>>> planCanyons(const std::vector<float>& landH) const;

    // A lake that a canyon cuts through can't hold its water: drained
    // (it becomes a dry hollow beside the canyon)
    void drainCanyonLakes();

    // Would water at this height, here, be running over a canyon
    // (above its floor, inside its walls)?
    //   margin  extra room (a river's own width, so its water stops short of the rim)
    bool crossesCanyon(float x, float z, float surface, float margin = 0.0f) const;

    // The land between the two canyons: the canyon mesa, with a
    // village at its heart. Cells no more than a few cells from both
    // canyons and lying between them (the two distances add up to
    // little more than the gap between the canyons).
    void planMesa(const std::vector<std::pair<std::vector<int>, std::vector<float>>>& canyons);

    // Cut the ground at (wx, wz) down to the canyon profile: a flat
    // floor either side of the river, then walls of steep rock with a
    // ledge every 13 voxels of height. coarse: a plain slope instead
    // (before erosion, at the bake's 8-voxel spacing). Returns the new
    // height; 'cut' gets how far it went down.
    float canyonCut(int wx, int wz, int ci, int cj, float h, bool coarse, float& cut, uint8_t* part = nullptr) const;

    // Distance from a point to a segment; t = where along it
    static float segDistance(const Seg& s, float x, float z, float& t);

    // Distance to the nearest segment listed under chart cell
    // (ci, cj); also returns that segment's half width and its
    // valley floor height at the nearest point
    bool nearestSegment(const std::vector<std::vector<Seg>>& table, float x, float z,
                        int ci, int cj, float& dist, float& halfWidth, float& floorH) const;

    static std::vector<int> neighbors(int S, int i) { return island::neighbors(S, i, true); }

    // Surface blocks by biome
    static void materials(int biome, float m, TerrainColumn& c);
};
