#pragma once
#include "Blueprint.h"
#include "Palettes.h"
#include "../world/StructureManager.h"
#include "../world/TerrainOps.h"
#include "../world/WorldEditor.h"
#include "../world/Chests.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cstdint>
#include <random>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Village — a village laid out from blueprints
// ══════════════════════════════════════════════════════════
// Two steps, so each can be swapped or driven by hand later:
//   plan()   decides: a square in the middle (a blueprint
//            tagged "plaza"), roads running out from it, lanes
//            branching off them, a church facing the square (a
//            blueprint tagged "church"), and buildings along both
//            sides of every road and lane, turned so their fronts
//            (doors) face it; a well by the square, lantern posts
//            along the roads, a path from each door to its road.
//            Reads the ground, changes nothing.
//   build()  carries a plan out: levels each lot and places the
//            building (Blueprint::paste), then lays the roads and
//            paths (TerrainOps) following the ground, then sets
//            the well and lanterns on it.
// Every building is an ordinary blueprint, so anything a player
// copies with the hammer (tag it "house", "work" …) can show up
// in villages. A style dresses the whole village alike (stone
// walls and tile roofs here, plank and thatch there).
//
// Console: village [seed] [roads] (game/Commands.h). Later the
// world generator calls the same two functions.
namespace village {

struct Options {
    uint32_t seed      = 1;
    int      roads     = 3;          // 1–4 roads out of the square
    int      roadLen   = 110;        // voxels, from the square's edge
    int      roadWidth = 9;          // 3 ft
    int      setback   = 4;          // gap between a road and a building
    int      gap       = 14;         // gap between buildings (over 4 ft: foundations further apart than that needn't line up)
    int      maxSlope  = 30;         // a lot whose ground varies more than this is skipped (the
                                     // foundations take up to their own height; more is cut and filled)
    float    roadGrade = 0.34f;      // the steepest a road climbs (rise per voxel: 1 in 3)
    int      roadSmooth = 12;        // voxels either way its level is averaged over
    int      verge     = 4;          // each side of a road or path slopes back to the ground this wide
    uint16_t roadBlock = BLOCK_GRAVEL;
    // Keep lots off this spot (the player starting there), within 'clearRadius'
    glm::ivec2 keepClear{ 0 };
    int        clearRadius = 0;
    BlueprintStyle style = sunk();   // applied to every building (foundations 2 ft into the ground)
                                     // and its palette: one for the whole village (pickPalette)
    static BlueprintStyle sunk() { BlueprintStyle s; s.sink = 6; return s; }
    // How often each kind of building comes up (by tag)
    std::vector<std::pair<std::string, int>> weights = {
        { "house", 6 }, { "storage", 2 }, { "work", 2 }, { "smithy", 1 }, { "hall", 1 } };
    int  lanes     = 2;              // side lanes off the roads (0: none)
    int  laneLen   = 70;             // voxels
    bool church    = true;           // one church facing the square, if a blueprint is tagged "church"
    bool well      = true;           // a well beside the square
    int  lightEvery = 42;            // a lantern post this far apart along the roads (0: none)
    bool paths     = true;           // a path from each front door to its road
    int  pathWidth = 3;
};

// One of the curated palettes for a village, by its seed (game/Palettes.h):
// every wall, post and door in it is made the same way
void pickPalette(Options& o, const std::string& name = "");

struct Lot {
    const Blueprint* bp = nullptr;
    glm::ivec3 lo{ 0 };              // low corner (y: the foundations' underside)
    int rot = 0;
    glm::ivec3 size{ 0 };            // turned
    int floor = 0;                   // the floor: the foundations' top (a path starts here)
};

// A single piece set on the ground (a well, a lantern post): low
// corner x/z, turn; its height is found when it's built (after the
// roads level the ground)
struct Decor {
    std::string type;
    glm::ivec2  lo{ 0 };
    int rot = 0;
};

// An axis-aligned strip: from a to b (one axis equal), 'width' wide
struct Road {
    glm::ivec2 a{ 0 }, b{ 0 };
    int width = 9;
    int startLevel = -1;             // >= 0: its first step at this level (a road off the square, a path at a door)
    glm::ivec2 lo() const { int h = width / 2; return glm::min(a, b) - glm::ivec2(h); }
    glm::ivec2 hi() const { int h = width / 2; return glm::max(a, b) + glm::ivec2(h); }
};

struct Plan {
    glm::ivec3 center{ 0 };
    std::vector<Lot>  lots;          // lots[0] is the square, if there is one
    std::vector<Road> roads;         // the roads first, then the lanes off them
    std::vector<Road> paths;         // from front doors to the roads (laid like roads, narrow)
    std::vector<int>  pathOf;        // per lot: its path (index into paths), -1 none
    std::vector<int>  pathRoad;      // per path: the road it meets
    std::vector<Decor> decor;
    int mainRoads = 0;               // roads[0 .. mainRoads) come out of the square
};

// Where a piece's +x side points after q quarter turns (the way the
// shapes are turned: VoxelVolume::rotatedY)
glm::ivec2 plusXTurned(int q);

// The palette for one kind of building: one tagged with any of its
// tags ("church": Chapel Stone), or "" for the village's own
inline std::string paletteFor(const Blueprint& bp) {
    for (const BuildPalette& p : gBuildPalettes.list())
        for (const std::string& t : p.tags)
            if (bp.hasTag(t)) return p.name;
    return "";
}

// Where a lot's front door is (the middle of its doorway on the
// ground, x/z), from its placed pieces; false if it has none
bool doorOf(const Lot& l, glm::ivec2& out);

// Ground level near (x, z), looking down from 'from'
inline int groundAt(const ChunkManager& w, int x, int z, int from) {
    return terrain::groundLevel(w, x, z, from, from);
}

Plan plan(const ChunkManager& w, const BlueprintLibrary& lib, glm::ivec3 center, const Options& o);

// Lay one road or path (TerrainOps strips): its level along it
// averaged from the ground and kept to an even grade, its start
// pinned where it leaves the square or a doorstep, its end on the
// ground it meets (a path: the road), verges sloping back to the
// ground either side
EditBatch layRoad(const ChunkManager& w, const StructureManager& sm, const Road& r, const Options& o,
                         int probe, EditSource src, bool path = false);

// Which way a door opens out, once built: not always the lot's
// front (a smithy's door opens onto its open-sided forge). Inside is
// the side walled in all round: from a step in on each side, look
// each way for a wall. c: the door's middle; reach: how far out to
// look from; y: body height; prefer: the front, on a tie
glm::ivec2 doorFacing(const ChunkManager& w, glm::ivec2 c, int reach, int y, glm::ivec2 prefer);

// A doorstep: the floor sits above the ground (a foundation sunk only
// part way), so a ramp of the path's stuff runs down from the door
// sill to the ground — or, where the lot's path leaves from this
// side, level out to where the path starts
void layDoorstep(const Plan& p, size_t li, const std::vector<uint32_t>& made, StructureManager& sm,
                        WorldEditor& editor, const Options& o, EditSource src);

struct Built {
    int buildings = 0, pieces = 0, failed = 0, roads = 0, paths = 0, decor = 0, decorSkipped = 0;
    std::string why;
    std::vector<std::vector<uint32_t>> made;        // per lot (as Plan::lots): the pieces it put down
};

// Carry out a plan. Buildings first (each levels its own lot),
// then the roads, which keep clear of what was built.
Built build(const Plan& p, StructureManager& sm, WorldEditor& editor, ChestStore* chests,
                   const Options& o, EditSource src);

} // namespace village
