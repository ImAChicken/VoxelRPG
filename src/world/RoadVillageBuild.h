#pragma once
// ══════════════════════════════════════════════════════════
// RoadVillageBuild — a road village (game/RoadVillage.h) put in a world
// ══════════════════════════════════════════════════════════
// Planned first (nothing in the world changes until it's worked out):
//   plots      the land between the roads cut into lots (game/RoadPlots.h,
//              recursive splitting); a generated home in each lot on a
//              road (game/HomeGen.h: a family's, a single villager's, a
//              townhouse), the biggest that fits, its front to the road,
//              as near the road as it fits
//   landmarks  each landmark's own building on its cell, facing the
//              nearest road: the church, the tavern hall and the fishery
//              store from the blueprints; the smithy a smith's home
// Then, in order:
//   trees      the generated trees (StructureManager::clearTrees) gone
//              from the roads, their verges, the square and every
//              building with a ring round it; in yards and spare ground
//              only some stay (yardTrees); the wood beyond is left
//   smoothing  the village's ground softened (terrain::smoothArea), not
//              round the trees that stay
//   roads      the painted lines laid: every column within half the
//              road's width of a line goes to that line's level (the
//              nearest line where they meet), topped with the palette's
//              road block, curb stones along each edge; a verge beyond
//              slopes back to the ground
//   buildings  each on the ground levelled under it, its edges sloped
//              back to the ground round it
//   the square the plaza blueprint on the square's cell, a well by it
//   paths      from each home's front door straight out to the road
//   lanterns   along the roads, on the verge
// (Claude, 2026-11-27; plots, trees and smoothing 2026-11-28)
#include "../game/RoadVillage.h"
#include "../game/RoadPlots.h"
#include "Farms.h"
#include "../game/Village.h"
#include "HomeBuild.h"
#include "TerrainOps.h"
#include <unordered_map>

namespace roadvillage {

struct Built {
    int homes = 0, landmarks = 0, roadColumns = 0, paths = 0, lanterns = 0, wells = 0, skipped = 0, trees = 0;
    std::vector<uint32_t> plans;         // the homes' plan ids
    std::string why;
    std::string palette;
    uint16_t roadBlock = 0, curbBlock = 0;
    int plots = 0, plotHomes = 0, emptyPlots = 0, treesKept = 0, smoothed = 0;
    int decorCleared = 0;                       // bushes, fallen logs and stones taken out with the trees
    int farms = 0, plots_planted = 0;           // farms laid (world/Farms.h), their plots planted
    std::vector<uint32_t> farmPlans;            // their plan ids
    bool storehouse = false, storeBuilt = false; // a storehouse planned, built (its chests stocked)
    bool bakery = false, inn = false;           // the baker's home (an oven), the inn (the tavern hall)
    std::vector<uint32_t> storeChests, bakeryChests, innChests;   // for the village's daily work (world/VillageEconomy.h)
    glm::ivec3 center{ 0 };                     // the square
    std::vector<glm::ivec3> pathStarts;     // just outside each front door, at its floor
};

// The roads as a raster: per column near a road, how far to the nearest
// line and that line's level there
struct RoadMap {
    glm::ivec2 lo{ 0 }; int W = 0, H = 0;
    std::vector<uint8_t> dist;           // 255: far
    std::vector<int16_t> level;
    bool in(int x, int z) const { return x >= lo.x && z >= lo.y && x < lo.x + W && z < lo.y + H; }
    int d(int x, int z) const { return in(x, z) ? dist[(size_t)((z - lo.y) * W + x - lo.x)] : 255; }
    int lv(int x, int z) const { return in(x, z) ? level[(size_t)((z - lo.y) * W + x - lo.x)] : -1; }
};
RoadMap rasterRoads(const Layout& L, int reach);

// Lay the roads from the raster, a cell at a time
int layRoads(const Layout& L, const RoadMap& m, const Options& o, uint16_t roadId, uint16_t curbId,
                    WorldEditor& editor, const StructureManager& sm, EditSource src);

// The storehouse's chests (a blueprint tagged "storage"): the village's
// seeds, a watering can or two, a start of produce. Seeds come only from
// villages for now (Eddie, 2026-11-28); villagers will draw on and fill
// this (the supply chain: farmers, the baker, the innkeeper)
int stockStore(const std::vector<uint32_t>& made, StructureManager& sm, ChestStore* chests, uint32_t seed);

Built build(const Layout& L, const Options& o, const std::string& paletteWanted, WorldEditor& editor, StructureManager& sm,
                   PlanManager& plans, const BlueprintLibrary& lib, ChestStore* chests, EditSource src, FarmStore* farms = nullptr);

} // namespace roadvillage
