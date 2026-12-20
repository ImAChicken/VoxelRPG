#pragma once
#include <unordered_set>
#include <glm/glm.hpp>
#include "Chunk.h"
#include "StructureGenerator.h"
#include "../noise/FastNoiseLite.h"
#include "../world/Decorations.h"
#include "../world/TreeSkeleton.h"
#include <mutex>
#include <unordered_map>
#include <algorithm>
#include <functional>
#include <cmath>
#include <string>
#include <vector>

// ── TerrainGenerator ──────────────────────────────────────
// Builds one chunk at a time from noise. Fully deterministic:
// the same seed and chunk coordinates always give the same
// chunk, so unedited chunks never need to be saved.
//
// generateChunk() is const and touches no shared state, so
// worker threads can call it in parallel.
//
// This class is also the BASE for other world types
// (worldgen/IslandGenerator.h). A world type overrides:
//   column()       what one column of the world is made of
//   getSurfaceY()  ground height (spawning, structures)
//   treeInCell()   where trees grow and which kind
//   spawnPoint()   where new players appear
// and inherits chunk building and tree stamping from here.
//
// The base behaviour is the CLASSIC world: rolling hills.

// One vertical column of the world, bottom to top:
//   deep  below  (ground - 1 - subDepth)
//   sub   the next subDepth voxels
//   top   the voxel at ground - 1
//   fluid from ground up to waterLevel (water / lava), if any
//   deck  one optional layer above that (bridges)
struct TerrainColumn {
    int      ground     = 0;           // first voxel above solid ground
    uint16_t top        = BLOCK_GRASS;
    uint16_t sub        = BLOCK_DIRT;
    int      subDepth   = 6;
    uint16_t deep       = BLOCK_STONE;
    int      waterLevel = 0;           // fluid fills ground..waterLevel-1
    uint16_t fluid      = BLOCK_WATER;
    int      deckY      = -1;          // -1 = no deck
    uint16_t deck       = BLOCK_PLANKS;
    uint8_t  eco        = decor::ECO_NONE;   // biome for decorations (island::Biome)
    // Layered rock: the sub and deep layers take a block by height
    // instead (canyon walls show bands). strataOff tilts the bands.
    uint8_t  strata     = 0;                  // 0 none, 1 sandstone, 2 limestone
    int8_t   strataOff  = 0;
    // A floating column (the sky world, worldgen/SkyGenerator.h): the
    // ground starts at 'floor', air below it. 'under' is the block of
    // its bottom 'underDepth' voxels (the rock seen from below)
    int      floor      = 0;
    uint16_t under      = 0;                  // 0: the deep block
    int      underDepth = 0;
};

// Sandstone bands by height: a repeating 37-voxel sequence of beds
// of different thickness (red, orange, cream, a thin dark seam)
// Limestone (kind 2): thick pale beds with thinner grey ones
uint16_t strataBlock(int y, int kind = 1);

class TerrainGenerator {
public:
    // ── Tuning knobs ──────────────────────────────────────
    static constexpr int   BASE_HEIGHT   = 40;    // average ground level (voxels)
    static constexpr float HILL_HEIGHT   = 30.0f; // hills rise/fall this far from base
    static constexpr int   MIN_SURFACE   = 8;
    static constexpr int   MAX_SURFACE   = 72;
    static constexpr int   DIRT_DEPTH    = 6;     // voxels of dirt under the grass (2 ft)
    static constexpr int   TREE_CELL     = 32;    // one possible tree per 32×32 voxels
    static constexpr float TREE_DENSITY  = 0.05f; // lower = more forest, higher = more clearings

    virtual ~TerrainGenerator() = default;

    TerrainGenerator(int seed = 42);

    // ── Natural trees as objects ──────────────────────────
    // Plants, bushes, logs and stones on dry land: on, or left off (a bare world, to see the ground
    // and its grass blades by themselves: WorldSaveManager getLandPlants). Trees, landmarks and what
    // grows in water stay. Set before the first chunk is made, never after
    void setLandPlants(bool on) { landPlants = on; }
    bool hasLandPlants() const { return landPlants; }

    // A tree the generator grew. Not stored anywhere — it can
    // be found again from the seed at any time.
    struct NaturalTree {
        int cellX = 0, cellZ = 0;   // its grid cell (unique key)
        glm::ivec3 base = {0, 0, 0}; // trunk base, world voxels
        const char* typeName = "";  // structure registry name
    };

    // The tree the generator grows in grid cell (cellX, cellZ), if any
    // (cells are TREE_CELL voxels): for tools that clear an area
    bool naturalTreeInCell(int cellX, int cellZ, NaturalTree& out) const;
    static constexpr int treeCell() { return TREE_CELL; }
    // ── The tree kinds, for their far pictures (tests/tree_impostors.cpp) ──
    // Every kind the generator grows: the built-in four, then each variant of
    // each decorations.toml tree (<name>_<variant>); FarTree::kind indexes them
    int treeKindCount() const { return (int)trees.size(); }
    const std::string& treeKindName(int k) const { return treeNames[(size_t)k]; }
    std::shared_ptr<const ::trees::Skeleton> treeKindSkeleton(int k) const { return trees[(size_t)k].skeleton; }
    // its voxels from its base: x, y, z and the block
    void treeKindVoxels(int k, std::vector<glm::ivec4>& out) const {
        for (const TreeVoxel& v : trees[(size_t)k].voxels) out.push_back(glm::ivec4(v.dx, v.dy, v.dz, v.id));
    }
    static bool woodBlock(uint16_t id) { return isWood(id); }
    // The trees grown near a box of world columns [x0, x1] x [z0, z1], with
    // their recipes' rods (round trunks, world/TreeSkeleton.h; a built-in
    // tree has none and is left out). Thread-safe, as generating is
    virtual void treesNear(int x0, int z0, int x1, int z1, ::trees::Places& out) const {
        const int R = maxTreeRadius;
        for (int cx = floorDiv(x0 - R, TREE_CELL); cx <= floorDiv(x1 + R, TREE_CELL); cx++)
        for (int cz = floorDiv(z0 - R, TREE_CELL); cz <= floorDiv(z1 + R, TREE_CELL); cz++) {
            int wx, wz, type;
            if (!treeInCell(cx, cz, wx, wz, type)) continue;
            const TreeShape& t = trees[(size_t)type];
            if (!t.skeleton) continue;
            if (wx + t.skeleton->hi.x < x0 || wx + t.skeleton->lo.x > x1 || wz + t.skeleton->hi.z < z0 || wz + t.skeleton->lo.z > z1) continue;
            out.push_back({ t.skeleton, glm::ivec3(wx, getSurfaceY(wx, wz), wz) });
        }
        if (!decorSet || decorSkeletons.empty()) return;
        auto add = [&](const decor::Shape* sh, int wx, int wy, int wz) {
            auto it = decorSkeletons.find(sh);
            if (it == decorSkeletons.end() || !it->second) return;
            const ::trees::Skeleton& k = *it->second;
            if (wx + k.hi.x < x0 || wx + k.lo.x > x1 || wz + k.hi.z < z0 || wz + k.lo.z > z1) return;
            out.push_back({ it->second, glm::ivec3(wx, wy, wz) });
        };
        std::vector<LandmarkPlace> lms;
        landmarksNear(x0 - decorSet->maxLandmarkRadius, z0 - decorSet->maxLandmarkRadius, x1 + decorSet->maxLandmarkRadius, z1 + decorSet->maxLandmarkRadius, lms);
        for (const LandmarkPlace& lm : lms) add(lm.shape, lm.wx, lm.wy, lm.wz);
        const int RR = decorSet->maxLargeRadius;
        for (int cx = floorDiv(x0 - RR, DECOR_CELL); cx <= floorDiv(x1 + RR, DECOR_CELL); cx++)
        for (int cz = floorDiv(z0 - RR, DECOR_CELL); cz <= floorDiv(z1 + RR, DECOR_CELL); cz++) {
            DecorPlace dp;
            if (decorAt(cx, cz, dp) && dp.shape) add(dp.shape, dp.wx, dp.wy, dp.wz);
        }
    }
    // The bush, fallen log or stone the generator stamps in decor cell
    // (cellX, cellZ), if any (cells are decor::LARGE_CELL voxels)
    bool largeDecorInCell(int cellX, int cellZ, const decor::Shape*& shape, glm::ivec3& at) const {
        DecorPlace dp;
        if (!decorAt(cellX, cellZ, dp) || !dp.shape) return false;
        shape = dp.shape; at = { dp.wx, dp.wy, dp.wz };
        return true;
    }

    // Takes the generated trees, bushes, fallen logs and stones whose foot 'gone' says yes to out of a chunk made
    // (or edited) already: only where the chunk still holds their own block, and not what a tree that stays shares
    // with them. Thread-safe, as generating is (a pocket's clearing: world/Corruption.h)
    void clearTrees(Chunk& chunk, int cx, int cz, const std::function<bool(int, int)>& gone) const;

    // Is world voxel p part of the wood of a generated tree?
    // (Leaves are not checked: chopping is done on wood.)
    bool naturalTreeAt(glm::ivec3 p, NaturalTree& out) const {
        int R = maxTreeRadius;
        for (int cx = floorDiv(p.x - R, TREE_CELL); cx <= floorDiv(p.x + R, TREE_CELL); cx++)
        for (int cz = floorDiv(p.z - R, TREE_CELL); cz <= floorDiv(p.z + R, TREE_CELL); cz++) {
            int wx, wz, type;
            if (!treeInCell(cx, cz, wx, wz, type)) continue;
            int gy = getSurfaceY(wx, wz);
            int dx = p.x - wx, dy = p.y - gy, dz = p.z - wz;
            if (std::abs(dx) > 127 || std::abs(dz) > 127 || dy < -32 || dy > 223) continue;
            if (!woodAt[(size_t)type].count(packOffset(dx, dy, dz))) continue;
            out.cellX = cx; out.cellZ = cz;
            out.base = { wx, gy, wz };
            out.typeName = treeNames[(size_t)type].c_str();
            return true;
        }
        return false;
    }

    // Returns the finished chunk, already RLE compressed.
    // The column is built one 128³ section at a time in a
    // per-thread scratch buffer, so generating never needs
    // the whole 32 MB column uncompressed. Sections that are
    // all air, or entirely below the ground in one rock type,
    // are written as a single run without touching voxels.
    ChunkPtr generateChunk(int cx, int cz) const {
        ChunkPtr chunk = makeChunk();

        const int D  = VOXEL_DIM;
        const int x0 = cx * D;     // world coords of this chunk's corner
        const int z0 = cz * D;

        // ── Step 1 — what each column is made of ──────────
        std::vector<TerrainColumn> cols((size_t)D * D);
        int highest = 0;
        int highestFloor = 0;              // (floating ground: air under it)
        int lowestRock = WORLD_HEIGHT;     // lowest top of the 'deep' layer
        uint16_t deepId = 0;
        bool oneDeep = true;
        for (int x = 0; x < D; x++)
        for (int z = 0; z < D; z++) {
            TerrainColumn c = column(x0 + x, z0 + z);
            c.ground     = std::clamp(c.ground, 1, WORLD_HEIGHT);
            c.waterLevel = std::min(c.waterLevel, WORLD_HEIGHT);
            cols[(size_t)x * D + z] = c;
            highest = std::max({ highest, c.ground, c.waterLevel,
                                 c.deckY >= 0 ? c.deckY + 1 : 0 });
            lowestRock = std::min(lowestRock, c.ground - 1 - c.subDepth);
            highestFloor = std::max(highestFloor, c.floor + c.underDepth);
            if (x == 0 && z == 0) deepId = c.deep;
            else if (c.deep != deepId) oneDeep = false;
        }

        // ── Trees that reach into this column ─────────────
        // Tree positions come from a world-wide grid of cells,
        // not from this chunk, so a tree standing near a chunk
        // edge is stamped into both chunks and its canopy
        // carries across the seam instead of being cut off.
        struct Placed { const TreeShape* shape; int lx, ly, lz; };
        std::vector<Placed> placed;
        int R = maxTreeRadius;
        int cellX0 = floorDiv(x0 - R,         TREE_CELL);
        int cellX1 = floorDiv(x0 + D - 1 + R, TREE_CELL);
        int cellZ0 = floorDiv(z0 - R,         TREE_CELL);
        int cellZ1 = floorDiv(z0 + D - 1 + R, TREE_CELL);
        int treeTop = 0;
        for (int cellX = cellX0; cellX <= cellX1; cellX++)
        for (int cellZ = cellZ0; cellZ <= cellZ1; cellZ++) {
            int wx, wz, type;
            if (!treeInCell(cellX, cellZ, wx, wz, type)) continue;
            int gy = getSurfaceY(wx, wz);
            placed.push_back({ &trees[type], wx - x0, gy, wz - z0 });
            treeTop = std::max(treeTop, gy + trees[type].height);
        }
        // ── Rock formations (world types that have them) ──
        // Same idea as trees: one possible rock per ROCK_CELL
        // square of the world, stamped into every chunk it reaches
        if (!rockShapes.empty()) {
            int RR = maxRockRadius;
            int rx0 = floorDiv(x0 - RR, ROCK_CELL), rx1 = floorDiv(x0 + D - 1 + RR, ROCK_CELL);
            int rz0 = floorDiv(z0 - RR, ROCK_CELL), rz1 = floorDiv(z0 + D - 1 + RR, ROCK_CELL);
            for (int cellX = rx0; cellX <= rx1; cellX++)
            for (int cellZ = rz0; cellZ <= rz1; cellZ++) {
                RockPlace rp;
                if (!rockInCell(cellX, cellZ, rp)) continue;
                const TreeShape& sh = rockShapes[(size_t)rp.shape];
                placed.push_back({ &sh, rp.wx - x0, rp.wy, rp.wz - z0 });
                treeTop = std::max(treeTop, rp.wy + sh.height);
            }
        }
        // ── Decorations (world/Decorations.h) ─────────────
        // Landmarks and bushes / logs / stones: stamped like trees,
        // from world-wide grids, into every chunk they reach
        struct DPlaced { const decor::Shape* shape; int lx, ly, lz; };
        std::vector<DPlaced> dplaced;
        std::vector<LandmarkPlace> landmarks;
        if (decorSet) {
            int LR = decorSet->maxLandmarkRadius + 40;      // + meadows
            landmarksNear(x0 - LR, z0 - LR, x0 + D - 1 + LR, z0 + D - 1 + LR, landmarks);
            for (const LandmarkPlace& lm : landmarks) {
                int r = lm.shape->radius;
                if (lm.wx + r < x0 || lm.wx - r >= x0 + D || lm.wz + r < z0 || lm.wz - r >= z0 + D) continue;
                dplaced.push_back({ lm.shape, lm.wx - x0, lm.wy, lm.wz - z0 });
                treeTop = std::max(treeTop, lm.wy + lm.shape->top);
            }
            int RR = decorSet->maxLargeRadius;
            int dx0 = floorDiv(x0 - RR, DECOR_CELL), dx1 = floorDiv(x0 + D - 1 + RR, DECOR_CELL);
            int dz0 = floorDiv(z0 - RR, DECOR_CELL), dz1 = floorDiv(z0 + D - 1 + RR, DECOR_CELL);
            for (int cellX = dx0; cellX <= dx1; cellX++)
            for (int cellZ = dz0; cellZ <= dz1; cellZ++) {
                DecorPlace dp;
                if (!decorAt(cellX, cellZ, dp) || !dp.shape) continue;
                dplaced.push_back({ dp.shape, dp.wx - x0, dp.wy, dp.wz - z0 });
                treeTop = std::max(treeTop, dp.wy + dp.shape->top);
            }
            groundPatches(cols, x0, z0);
        }
        std::vector<PlantPlace> plants;
        if (decorSet) placePlants(cols, x0, z0, landmarks, plants, treeTop);
        int contentTop = std::max({ highest, treeTop, partsTop(cx, cz) });
        const int lowFloor = lowestFloor(cols);

        // ── Step 2 — each section ─────────────────────────
        static thread_local std::vector<uint16_t> scratch;
        for (int sy = 0; sy < SECTIONS; sy++) {
            int y0 = sy * D, y1 = y0 + D;
            ChunkSection& sec = chunk->section(sy);
            if (y0 >= contentTop) {                       // open sky
                sec.setRle(ChunkSection::allAirShared());
                continue;
            }
            if (oneDeep && y1 <= lowestRock && y0 >= highestFloor && !carvesInto(cx, cz, sy)) {   // solid rock
                auto r = std::make_shared<RleData>();
                r->ends.push_back((uint32_t)VOXEL_COUNT);
                r->types.push_back(deepId);
                sec.setRle(r);
                continue;
            }

            if (scratch.size() != (size_t)VOXEL_COUNT) scratch.resize((size_t)VOXEL_COUNT);
            uint16_t* vox = scratch.data();
            // fill terrain one horizontal slice at a time
            // (Y-major, so this writes in memory order)
            for (int y = y0; y < y1; y++) {
                uint16_t* slice = vox + (size_t)(y - y0) * D * D;
                if (y >= highest || y < lowFloor) {
                    std::memset(slice, 0, (size_t)D * D * sizeof(uint16_t));
                    continue;
                }
                for (int x = 0; x < D; x++)
                for (int z = 0; z < D; z++) {
                    const TerrainColumn& c = cols[(size_t)x * D + z];
                    int h = c.ground;
                    uint16_t id;
                    if (y >= h) {
                        if (y < c.waterLevel)  id = c.fluid;
                        else if (y == c.deckY) id = c.deck;
                        else                   id = BLOCK_AIR;
                    }
                    else if (y < c.floor)             id = BLOCK_AIR;        // under floating ground
                    else if (y == h - 1)              id = c.top;
                    else if (c.under && y < c.floor + c.underDepth) id = c.under;
                    else if (c.strata)                id = strataBlock(y + c.strataOff, c.strata);
                    else if (y >= h - 1 - c.subDepth) id = c.sub;
                    else                              id = c.deep;
                    slice[x * D + z] = id;
                }
            }
            carveSection(vox, x0, z0, y0, cols);
            for (const Placed& p : placed)
                stampTree(vox, *p.shape, p.lx, p.ly - y0, p.lz);
            for (const DPlaced& p : dplaced)
                decor::stamp(vox, *p.shape, p.lx, p.ly - y0, p.lz, false);
            stampPlants(vox, plants, y0);
            sec.setRle(RleData::build(vox));
        }
        return chunk;
    }

    // What a column of the world is made of (classic hills)
    virtual TerrainColumn column(int wx, int wz) const {
        TerrainColumn c;
        c.ground   = getSurfaceY(wx, wz);
        c.subDepth = DIRT_DEPTH;
        // decorations: forest under the trees, plains elsewhere
        c.eco = forestCover(wx, wz) > 0.5f ? 12 /* Forest */ : 9 /* Plains */;
        return c;
    }

    // Floating ground: shapes standing above every column's ground
    // in this chunk (arches, rings; the sky world), so those sections
    // aren't skipped as open sky. 0: none
    virtual int partsTop(int cx, int cz) const { (void)cx; (void)cz; return 0; }
    // The lowest floor of any column with ground (sections all below
    // it are air). Columns with no ground (floor >= ground) don't count
    static int lowestFloor(const std::vector<TerrainColumn>& cols) {
        int lo = WORLD_HEIGHT;
        for (const TerrainColumn& c : cols) if (c.ground > c.floor || c.waterLevel > c.floor) lo = std::min(lo, c.floor);
        return lo == WORLD_HEIGHT ? 0 : lo;
    }

    // Where new players appear (world voxels, feet)
    // Where the main world's portal gate stands, if this world type
    // places it (game/Portals.h tickMainGate; else it picks a spot by
    // the spawn): its base (the first air) and its axis
    virtual bool gateSite(glm::ivec3& at, int& axis) const { (void)at; (void)axis; return false; }
    // How far up a climb a place is (the River Valley: 1 at the gate ..
    // 4 at the headwaters; 0 elsewhere). What bites (game/Fishing.h Spot)
    virtual int climbTier(int wx, int wz) const { (void)wx; (void)wz; return 0; }
    virtual glm::ivec3 spawnPoint(int worldSizeX, int worldSizeZ) const {
        int x = worldSizeX * VOXEL_DIM / 2, z = worldSizeZ * VOXEL_DIM / 2;
        return { x, getSurfaceY(x, z), z };
    }

    // Where villages stand (world x, z of the square; GameSession
    // builds one from blueprints at each, game/Village.h, when a player
    // first comes near). small: a hamlet. None by default
    struct VillageSite { glm::ivec2 at{ 0 }; std::string name; bool small = false; };
    virtual std::vector<VillageSite> villageSites() const { return {}; }

    // ── For the distant terrain (render/FarTerrain.h) ─────
    // Water surface around the world, or -1 for none: the
    // far view draws an ocean out to the horizon at this height
    virtual int seaLevel() const { return -1; }

    // Which way the water runs here, and how fast (x, z; length
    // 0..1): rivers downstream, still water (lakes, the sea) zero.
    // The chunk shader moves the water's surface along it
    // (world/LightBake.h flow). Called from worker threads.
    virtual glm::vec2 flowAt(int wx, int wz) const { (void)wx; (void)wz; return glm::vec2(0.0f); }

    // 0..1: how much of the ground near here is under trees.
    // The far view tints and raises forests by this.
    virtual float forestCover(int wx, int wz) const {
        float forest = treeNoise.GetNoise((float)wx, (float)wz);
        return std::clamp((forest - TREE_DENSITY) * 2.5f + 0.35f, 0.0f, 1.0f);
    }

    // First air voxel above the ground at a world position
    virtual int getSurfaceY(int wx, int wz) const;

    // ── A tree for the far view (render/FarTerrain.h) ─────
    // The one in a tree cell, if there is one: its trunk's foot, how
    // tall it is and how far its crown reaches, and its leaves' block
    // (the shape's commonest block that isn't wood; 0: no leaves, a
    // snag). Thread-safe, as treeInCell is
    struct FarTree { glm::ivec3 at{ 0 }; int height = 0, radius = 0; uint16_t leaf = 0; int kind = 0; };
    bool farTree(int cellX, int cellZ, FarTree& t) const;

protected:
    enum { TREE_OAK, TREE_PINE, TREE_DEAD, TREE_ANCIENT, TREE_COUNT };

    // One solid voxel of a tree, relative to the trunk base
    struct TreeVoxel {
        int8_t   dx, dz;
        int16_t  dy;       // a little below the base too (roots, a flared foot)
        uint16_t id;
        uint8_t  wood = 0; // trunks and roots also push water aside (trees standing in a swamp)
    };

    struct TreeShape {
        std::vector<TreeVoxel> voxels;
        std::shared_ptr<const ::trees::Skeleton> skeleton;   // the recipe's rods (round trunks; null: a built-in tree)
        int height = 0;   // tallest voxel + 1
        int radius = 0;   // furthest reach from the trunk
    };

    int seed;
    FastNoiseLite heightNoise;
    FastNoiseLite detailNoise;
    FastNoiseLite treeNoise;
    FastNoiseLite typeNoise;

    std::vector<TreeShape>   trees;        // TREE_COUNT built in, then decorations.toml trees
    std::unordered_map<const decor::Shape*, std::shared_ptr<const ::trees::Skeleton>> decorSkeletons;   // wooden decorations' rods (treesNear)
    std::vector<std::string> treeNames;    // structure registry names
    std::vector<int>         firstTreeOfDef;   // decor def → its first tree kind (-1: not a tree)
    std::vector<int>         replacedBy;       // built-in kind → decor def that grows instead (-1: none)

    // A built-in tree kind swapped for the decorations.toml tree that
    // replaces it, if there is one (a variant picked per cell)
    int replaceTree(int type, int cellX, int cellZ) const {
        if (type < 0 || type >= (int)replacedBy.size() || replacedBy[(size_t)type] < 0) return type;
        int di = replacedBy[(size_t)type];
        int nv = (int)decorSet->defs[(size_t)di].variants.size();
        return firstTreeOfDef[(size_t)di] + (int)(cellRandom(cellX, cellZ, 7) * nv) % nv;
    }

    // Rock formations: shapes made by the world type, placed by
    // rockInCell() on a grid of ROCK_CELL voxels. Stamped like
    // trees, filling only air, so a rock's base can sit sunk in
    // the ground and a ledge can jut out over a drop.
    static constexpr int ROCK_CELL = 20;
    std::vector<TreeShape> rockShapes;
    int maxRockRadius = 0;
    struct RockPlace { int shape = 0; int wx = 0, wy = 0, wz = 0; };
    // A world type may hollow out the filled terrain of a section
    // (overhangs, alcoves) before trees and rocks go in.
    //   vox  the section, Y-major (Chunk::index)   y0  its bottom
    // A world type that carves deep down (the Dungeon type) says which
    // sections it reaches, so those aren't written as solid rock unseen
    virtual bool carvesInto(int cx, int cz, int sy) const { (void)cx; (void)cz; (void)sy; return false; }
    virtual void carveSection(uint16_t* vox, int x0, int z0, int y0,
                              const std::vector<TerrainColumn>& cols) const {
        (void)vox; (void)x0; (void)z0; (void)y0; (void)cols;
    }

    // ── Decorations (world/Decorations.h) ─────────────────
    // The registry this world was opened with, and how dense each
    // layer is (World Settings)
    std::shared_ptr<const decor::Set> decorSet = decor::current();
    float plantScale = 1.0f, largeScale = 1.0f, landmarkScale = 1.0f;
    bool  landPlants = true;                  // (setLandPlants)

    // Bushes, logs and stones: one possible piece per DECOR_CELL
    // square, chosen by the world type
    static constexpr int DECOR_CELL = decor::LARGE_CELL;
    struct DecorPlace { const decor::Shape* shape = nullptr; int wx = 0, wy = 0, wz = 0; };
    // ... as asked for everywhere: none in a world without land plants
    bool decorAt(int cellX, int cellZ, DecorPlace& out) const { return landPlants && decorInCell(cellX, cellZ, out); }
    virtual bool decorInCell(int cellX, int cellZ, DecorPlace& out) const {
        (void)cellX; (void)cellZ; (void)out;
        return false;
    }

    // ── Landmarks ─────────────────────────────────────────
    struct LandmarkPlace {
        int def = -1;
        const decor::Shape* shape = nullptr;
        int wx = 0, wy = 0, wz = 0;
        float meadow = 0.0f;
    };
    // Can a landmark stand here? (world types rule out roads, villages …)
    virtual bool landmarkSpotOk(int wx, int wz) const { (void)wx; (void)wz; return true; }
    // Where the spawn landmark grows, if this world type has a spawn
    virtual bool spawnLandmarkSpot(int& wx, int& wz) const { (void)wx; (void)wz; return false; }

    // Does this landmark cell hold a landmark? Cached: a world has
    // few landmark cells and each is asked about many times.
    bool landmarkInCell(int cellX, int cellZ, LandmarkPlace& out) const;

    // Every landmark whose cell overlaps the box (world voxels), plus
    // the spawn landmark if it is near
    void landmarksNear(int xa, int za, int xb, int zb, std::vector<LandmarkPlace>& out) const;

    // Is (wx, wz) within a landmark's reach (its shape plus pad, or
    // its meadow)? Trees and bushes keep clear of landmarks.
    bool nearLandmark(int wx, int wz, int pad) const;

    LandmarkPlace spawnLandmark() const;

    // ── Plants ────────────────────────────────────────────
    struct PlantPlace {
        const decor::Shape* shape; int lx, ly, lz;
        decor::Water water;
        int8_t ok;              // -1 not decided yet, 0 no room, 1 grows
    };

    // Ground patches: another top block where the patch noise is high
    void groundPatches(std::vector<TerrainColumn>& cols, int x0, int z0) const;

    // One possible plant per PLANT_CELL square, kept inside it
    void placePlants(const std::vector<TerrainColumn>& cols, int x0, int z0,
                     const std::vector<LandmarkPlace>& landmarks,
                     std::vector<PlantPlace>& out, int& top) const;

    // Write the plants into a section. Whether a plant has room is
    // decided in the section holding its base (sections go bottom
    // up), so a plant never comes out half grown across a seam.
    static void stampPlants(uint16_t* vox, std::vector<PlantPlace>& plants, int y0);

    mutable std::mutex lmMutex;
    mutable std::unordered_map<int64_t, LandmarkPlace> lmCache;
    mutable std::once_flag spawnOnce;
    mutable LandmarkPlace spawnLm;

    LandmarkPlace findLandmark(int cellX, int cellZ) const;

    virtual bool rockInCell(int cellX, int cellZ, RockPlace& out) const {
        (void)cellX; (void)cellZ; (void)out;
        return false;
    }
    std::vector<std::unordered_set<uint32_t>> woodAt;

    // Logs, or any block the registry calls wood (safe before it loads)
    // A tree's bark on the round trunks: decorations.toml's (bark, bark_color,
    // bark_tones), else its wood block's (blocks.toml bark, color)
    static ::trees::Bark barkOf(const decor::Def& d, const decor::Shape& sh);
    static bool isWood(uint16_t id) {
        if (id == BLOCK_LOG_Y || id == BLOCK_LOG_X || id == BLOCK_LOG_Z) return true;
        return id < gRegistry.size() && gRegistry.get(id).material == "wood";
    }
    static uint32_t packOffset(int dx, int dy, int dz) {
        return ((uint32_t)(dx + 128) << 16) | ((uint32_t)(dz + 128) << 8) | (uint32_t)((dy + 32) & 0xFF);
    }
    int       maxTreeRadius = 0;

    static int floorDiv(int a, int b) {
        return (a >= 0) ? a / b : -((-a + b - 1) / b);
    }

    // Deterministic 0..1 random number for a grid cell
    float cellRandom(int cellX, int cellZ, uint32_t salt) const;

    // Does this cell hold a tree? If so: where, and what kind.
    virtual bool treeInCell(int cellX, int cellZ,
                            int& wx, int& wz, int& type) const;

    // Reduce a structure chunk to a list of its solid voxels
    static TreeShape makeTreeShape(const Chunk& src);

    // Write a tree into the chunk with its trunk base at local
    // (lx, ly, lz). The base may lie outside this chunk — only
    // the voxels that fall inside are written.
    static void stampTree(uint16_t* vox, const TreeShape& tree,
                          int lx, int ly, int lz);
};
