#pragma once
#include "WorldEditor.h"
#include "../chunk/ChunkManager.h"
#include "../voxel/VoxelRegistry.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

// ══════════════════════════════════════════════════════════
// TerrainOps — shaping the ground (flatten, level, feather)
// ══════════════════════════════════════════════════════════
// Plain functions that build an EditBatch and touch nothing
// else, so every tool can share them: the blueprint paste's
// site prep, the village generator, the dev console (flatten),
// a dev brush and, later, the player's hoe. The caller submits
// the batch with its own EditSource (Player / Dev / Generator),
// which decides undo and cost.
//
// Heights are "ground level": the first air voxel above the
// ground. Flattening to level y leaves solid ground at y-1 and
// air from y up.
namespace terrain {

struct FlattenOptions {
    int      clearAbove = 40;   // how far up to clear above the level (voxels)
    int      maxFill    = 24;   // how far down to fill holes under it
    int      feather    = 0;    // a ring this wide around the patch that slopes back to the old ground
    uint16_t surface    = 0;    // the top block (0: keep each column's own top, else grass)
    uint16_t under      = BLOCK_DIRT;   // what fills below the top
    // Voxels that must not change (structures, say). Empty: none
    std::function<bool(glm::ivec3)> keep;
};

// Is this voxel ground the level rests on? (not plants, leaves
// or water)
inline bool isGround(uint16_t id) {
    if (id == BLOCK_AIR || id == BLOCK_LEAVES || id == BLOCK_WATER) return false;
    const VoxelTypeDef& d = gRegistry.get(id);
    return d.isSolid() && !d.sprite;
}

// Ground level of a column: the first air voxel above the top
// ground voxel, looking down from 'from'. -1: none within 'depth'
inline int groundLevel(const ChunkManager& w, int x, int z, int from, int depth = 256) {
    for (int y = from; y >= std::max(0, from - depth); y--)
        if (isGround(w.typeAtVoxel(x, y, z))) return y + 1;
    return -1;
}

// One column to level y: fill below, clear above
void levelColumn(const ChunkManager& w, EditBatch& b, int x, int z, int y,
                        const FlattenOptions& o);

// Level the box [lo, hi] (x and z, inclusive) to ground level y
EditBatch flatten(const ChunkManager& w, glm::ivec2 lo, glm::ivec2 hi, int y,
                         const FlattenOptions& o, EditSource src,
                         const std::string& label = "flatten");

// ── Smoothing an area ────────────────────────────────────
// Softens the ground of the box [lo, hi] (x, z) without flattening it:
// each column moves towards the average height around it (two box
// blurs of `radius`, close to a gaussian), by at most `maxChange`, and
// the change eases off to nothing over `ease` voxels inside the box's
// edge so there's no rim. Hills stay hills; bumps, pits and little
// steps go. Water and the ground within `shore` of it stay as they
// are, and so does anything `keep` says (buildings). Columns keep
// their own top block. For villages (before roads and lots, so they
// need less cut and fill) and the console's `smooth`.
struct SmoothOptions {
    int   radius = 10, maxChange = 6, ease = 32, shore = 3;
    // a column's weight 0..1 on top of the edge's ease (empty: 1)
    std::function<float(int, int)> weight;
    std::function<bool(glm::ivec3)> keep;
    int   probe = -1;   // where to look down from for the first column (-1: the top of the world)
    // top blocks turned into another wherever it smooths (weight > 0), moved
    // or not: a village's leaf litter back to grass
    std::vector<std::pair<uint16_t, uint16_t>> retop;
};
struct SmoothResult { EditBatch batch; int columns = 0, raised = 0, lowered = 0; };
SmoothResult smoothArea(const ChunkManager& w, glm::ivec2 lo, glm::ivec2 hi, const SmoothOptions& o,
                               EditSource src, const std::string& label = "smooth");

// A round flatten brush: level a disc of radius r around
// (cx, cz) to level y (the hoe and the dev brush)
EditBatch flattenDisc(const ChunkManager& w, int cx, int cz, float r, int y,
                             const FlattenOptions& o, EditSource src);

// Raise (delta > 0) or lower (delta < 0) the ground in a disc,
// full height in the middle, fading to nothing at the edge (the
// hoe's raise and lower)
EditBatch shiftDisc(const ChunkManager& w, int cx, int cz, float r, int delta, int probeFrom,
                           const FlattenOptions& o, EditSource src,
                           int lowest = -1, int highest = WORLD_HEIGHT);

// Top a disc of ground with another block, where it lies (the
// hoe's path)
EditBatch paintDisc(const ChunkManager& w, int cx, int cz, float r, uint16_t top, int probeFrom,
                           const FlattenOptions& o, EditSource src);

// ── Seating a building on sloping ground ──────────────────
// A building's footprint [lo, hi] (x/z) is not levelled flat:
// ground above 'top' (its floor, the foundations' top) is cut down
// to it, ground below 'bottom' (the foundations' underside) is
// filled up to it, and anything between is left alone: the
// foundations sink into it (uphill they are buried, downhill they
// show). A ring 'feather' wide blends any cut or fill back into the
// ground around.
EditBatch seat(const ChunkManager& w, glm::ivec2 lo, glm::ivec2 hi, int bottom, int top,
                      const FlattenOptions& o, EditSource src, const std::string& label = "seat a building");

// ── Strips: roads and paths ───────────────────────────────
// A level for each step along a straight strip from a to b (along
// x or z), from the ground under it: averaged across its width,
// smoothed over 'window' steps either way, and its grade kept to
// 'maxGrade' (rise per voxel along it) so a road climbs a hill in
// an even slope instead of steps. startLevel / endLevel >= 0 pin
// the ends (a path starts at a doorstep).
std::vector<int> stripProfile(const ChunkManager& w, glm::ivec2 a, glm::ivec2 b, int width, int probe,
                                     int window, float maxGrade, int startLevel = -1, int endLevel = -1);

// Lay a strip at those levels: 'width' wide, topped with
// o.surface, and a 'feather' wide verge each side that slopes back
// to the ground (no cliff beside a road cut into a hill, no bank
// beside one built up over a dip)
EditBatch layStrip(const ChunkManager& w, glm::ivec2 a, glm::ivec2 b, int width, const std::vector<int>& level,
                          int feather, const FlattenOptions& o, EditSource src, const std::string& label = "road");

} // namespace terrain
