#pragma once
#include "../chunk/TerrainGenerator.h"
#include "../voxel/VoxelRegistry.h"
#include "IslandChart.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// The sky world: Mushroom Islands (ROADMAP "Mushroom Islands")
// ══════════════════════════════════════════════════════════
// Islands floating over a void. The layout is designed, the details
// come from the seed: data/worlds/mushroom_islands.toml lists the
// islands (their roles, rough places, sizes and heights); the seed
// shapes each one (its outline, its top, the rock hanging under it)
// and scatters small islands between them.
//
// An island is built from parts (Claude, 2026-11-25):
//   body     its ground: a top surface and an underside, from its
//            outline: thick under the middle, thinning to the rim,
//            the bottom ragged with hanging rock. A column of the
//            world holds the island above it as one span (floor ..
//            ground, chunk/TerrainGenerator.h TerrainColumn::floor)
//   shape    how its top rises by role: "start" and "brush" (small,
//            a gentle dome), "body" (rolling), "bowl" (a ring of
//            mountains round a low floor: phase 1 step 4)
// Later parts (arches, rings, spires, caves, the mine, the giant
// mushroom) are 3D shapes added or cut per chunk (partsTop /
// carveSection).
//
// Falling below the void height kills (Simulation: the sky world's
// void kills, it doesn't rescue).
class SkyGenerator : public TerrainGenerator {
public:
    struct Island {
        std::string id, role;          // role: start, brush, body, bowl, village …
        float x = 0, z = 0;            // middle (world voxels)
        float y = 400;                 // its ground's base height
        float radius = 60;             // reach of its outline (voxels)
        float rise = 8;                // how high its top rises over y
        float depth = 0;               // how far its rock hangs under the middle (0: from its size)
        uint32_t salt = 0;             // its own noise
        float wobble = 0.22f;          // how far its outline wanders (stones: little, so the gaps hold)
        float notch = 0.0f;            // a bowl: the angle its way in faces (radians, atan2(z, x))
        std::string chain;             // a stepping stone: the chain it's on ("start>bowl")
    };
    struct Chain { std::string from, to; float rLo = 9, rHi = 16, swing = 0.35f; };
    struct Scatter { int count = 0; float rLo = 8, rHi = 30, yLo = 250, yHi = 700, margin = 300; };
    struct Layout {
        int   size = 48;               // chunks a side
        float voidY = 150;             // falling below this kills
        std::vector<Island> islands;
        std::vector<Chain> chains;     // stepping stones (made with the island shapes: SkyGenerator)
        Scatter scatter;
        uint64_t seed = 0;
        bool  ok = false;
    };

    // The layout file: the default world, or another (tests)
    static Layout loadLayout(const std::string& path, uint64_t seed);

    // ── Stepping stones ───────────────────────────────────
    // How far a jump carries, from the player's real movement
    // (entity/Human.h): walking speed, jump height and gravity. A gap
    // between stones is at most COMFORT of what a walking jump clears
    // for its rise, so every one can be crossed without sprinting.
    static float jumpReach(float rise, float speed);
    static constexpr float WALK = 30.0f;                   // Human::WALK_SPEED
    static constexpr float COMFORT = 0.75f;

    static constexpr const char* LAYOUT_FILE = "data/worlds/mushroom_islands.toml";
    static int sizeChunks(const std::string& path = LAYOUT_FILE) {
        toml::table t;
        try { t = toml::parse_file(path); } catch (...) { return 48; }
        return std::clamp((int)t["size"].value_or(48), 8, 256);
    }

    SkyGenerator(uint64_t seed, int sizeChunks, const std::string& layoutPath = LAYOUT_FILE);

    const Layout& skyLayout() const { return layout; }
    bool ok() const { return layout.ok; }
    float voidY() const { return layout.voidY; }
    const Island* island(const std::string& id) const {
        for (const Island& is : layout.islands) if (is.id == id) return &is;
        return nullptr;
    }

    // The island over a column, if any: its top and its underside
    // (world voxels; ground = first air above it, floor = its lowest
    // solid voxel) and how far in from its rim (0 at the rim, 1 in the
    // middle)
    struct Span { int island = -1; float top = 0, bottom = 0, in = 0; };
    Span spanAt(float wx, float wz) const;

    TerrainColumn column(int wx, int wz) const override;
    int getSurfaceY(int wx, int wz) const override {
        Span s = spanAt((float)wx + 0.5f, (float)wz + 0.5f);
        return s.island < 0 ? 0 : (int)std::floor(s.top);
    }
    // ── Giant glowing mushrooms (phase 1 step 5) ──────────
    // Grown like trees (one possible per TREE_CELL square): on the
    // bowl's floor, thickest in a ring round the lake, thinner on the
    // other big islands. Kept off the road, the lake, the pass, the
    // bonfire and the mine's mouth.
    bool treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const override;

    // ── The bowl's places (phase 1 steps 6, 7) ────────────
    //   bonfire   just inside the pass: rest, heal, come back here
    //   mine      a tunnel through the mountains on the far side,
    //             toward the next island (the village); its inner mouth
    //             boarded up until the Mushroom King falls
    //   king      in front of the mine's mouth: the way on is his
    struct Sites {
        bool ok = false;
        glm::vec3 bonfire{0}, king{0}, mineIn{0}, mineOut{0};
        float mineAngle = 0.0f;
        // the boards across the mine (world voxels, inclusive)
        glm::ivec3 sealLo{0}, sealHi{0};
    };
    const Sites& bowlSites() const { return sites; }
    // The mine's tunnel and its boards (TerrainGenerator::carveSection)
    bool carvesInto(int cx, int cz, int sy) const override;
    void carveSection(uint16_t* vox, int x0, int z0, int y0, const std::vector<TerrainColumn>& cols) const override;
    float forestCover(int, int) const override { return 0.0f; }

    // By the portal on the start island (the first one with role start)
    glm::ivec3 spawnPoint(int, int) const override;

private:
    Layout layout;
    int side = 0, gridN = 1;
    static constexpr int GRID = 256;
    std::vector<std::vector<int>> grid;
    FastNoiseLite outline, surface, spikes, mottle, ridge;
    int seed_ = seed;
    uint16_t topId = 0, subId = 0, deepId = 0, underA = 0, underB = 0, rockTop = 0;
    uint16_t mycelium = 0, stemId = 0, grappleId = 0, lanternId = 0;
    uint16_t capIds[3] = { 0, 0, 0 };
    Sites sites;
    int mushFirst = -1;                              // the first giant mushroom's tree kind
    static constexpr int MUSH_VARIANTS = 3;
    static constexpr float MINE_W = 7.0f, MINE_H = 9.0f, MINE_FRAME = 10.0f, MINE_SEAL_AT = 3.0f;

    // Where the bowl's places go (after the islands are laid out)
    void findSites();

    // The giant mushrooms' shapes: three sizes × three cap colours ×
    // MUSH_VARIANTS, added to the generator's tree kinds
    void makeMushroomTrees();

    static uint16_t idOr(const char* name, uint16_t fallback) {
        uint16_t id = gRegistry.getIDByName(name);
        return id ? id : fallback;
    }
    static float hash01(uint32_t s, uint32_t k) {
        uint32_t h = s ^ (k * 0x9E3779B1u);
        h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
        return (float)(h & 0xFFFFFF) / (float)0x1000000;
    }

    // ── The bowl (ROADMAP phase 1 step 4) ─────────────────
    // A ring of mountains round a low floor. Across its radius t (0 the
    // middle, 1 the rim):
    //   floor     0 .. FLOOR_T: dipping gently to a lake near the middle
    //   foot      FLOOR_T .. RIDGE_T: rising to the mountains' foot,
    //             where the road runs round (ROAD_T)
    //   ridge     RIDGE_T .. OUTER_T: the mountains, sharp-crested
    //   outside   OUTER_T .. 1: falling steeply to a low rim
    // One notch through the ring faces the stepping stones: the way in
    static constexpr float BOWL_FLOOR_T = 0.50f, BOWL_ROAD_T = 0.575f, BOWL_RIDGE_T = 0.66f, BOWL_OUTER_T = 0.88f;
    static constexpr float BOWL_LAKE_R = 0.12f;            // × radius
    static constexpr float BOWL_ROAD_W = 4.0f;             // voxels either side of the road's middle
    static constexpr float BOWL_PASS_W = 34.0f;            // voxels: half the way in's width
    float bowlTop(const Island& is, float wx, float wz, float t, float n) const;
    // Is (wx, wz) on the bowl's ring road, and the road's height there
    bool bowlRoad(const Island& is, float wx, float wz, float t) const {
        return std::fabs(t - BOWL_ROAD_T) * is.radius < BOWL_ROAD_W;
    }

    // How far an island's ground reaches from its middle along a
    // direction (its real outline), and its top there
    float edgeAlong(const Island& is, glm::vec2 d, float& topThere) const;
    // A chain of stepping stones from one island to another
    void addChain(const Chain& ch, uint32_t salt);
    // Small islands scattered round everything, for the view
    void scatterIslands();

    // One island's span over (wx, wz), or island = -1 outside it
    Span shapeOf(const Island& is, float wx, float wz) const;
};
