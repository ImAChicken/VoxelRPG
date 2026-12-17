#pragma once
#include "Village.h"
#include "../npc/NpcManager.h"
#include "../npc/Pathfinder.h"
#include "../physics/VoxelPhysics.h"
#include "../npc/VillageLife.h"
#include "../world/StructureManager.h"
#include "../world/TerrainOps.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Villagers — the people a village is built with
// ══════════════════════════════════════════════════════════
// After village::build, populate() finds the village's beds,
// workplaces and haunts in the buildings it made and spawns a
// villager per sleeper (data/registry/villagers.toml): each gets a
// name, a job (a workplace) or none, and its places as a
// VillageLife, which the "routine" state (npc/Routine.h) lives by.
struct VillagerJob {
    std::string id, title, building;   // building: the blueprint tag of its workplace
};

class VillagerRegistry {
public:
    std::string npcType = "villager";
    std::string guardType = "guard";       // npcs.toml type of the village's guards
    int villagersPerGuard = 3;             // a guard for every this many villagers (at least 1, at most maxGuards)
    int maxGuards = 3;
    std::vector<std::string> names, hauntTags = { "plaza", "church", "hall" };
    std::vector<VillagerJob> jobs;

    bool load(const std::string& path = "data/registry/villagers.toml");
};
inline VillagerRegistry gVillagers;

namespace villagers {

// Room to stand, as the pathfinder sees it (npc/Pathfinder.h
// standAt): solid under the feet, a body's height of air over the
// middle, and out to 2 voxels round it above a low step
bool standable(const ChunkManager& w, int x, int y, int z);
// The nearest spot with room to stand, on the same floor (or a
// step up or down), within 'r'; the spot itself if none
glm::vec3 roomToStand(const ChunkManager& w, glm::vec3 p, int r = 8);

// Where a lot's door is and the spots either side of it
struct Doorway {
    uint32_t  door = 0;
    glm::vec3 out{ 0.0f }, in{ 0.0f };
    glm::ivec2 front{ 0, 1 };
};

bool doorwayOf(const village::Lot& l, const std::vector<uint32_t>& made, const StructureManager& sm,
                      const ChunkManager& w, Doorway& out);

// The middle of the lot, at its floor
inline glm::vec3 middleOf(const village::Lot& l) {
    return glm::vec3(l.lo.x + l.size.x * 0.5f, (float)l.floor, l.lo.z + l.size.z * 0.5f);
}

// Where to stand to work: in front of the lot's work station (a
// forge, a workbench … not the hearth) or a piece tagged
// "workspot" (an altar), facing it; else further in from the door
// The first of these spots (in order of liking) a body can walk to
// from 'from' (the inside of the door), given room to stand; 'fallback'
// if none
glm::vec3 firstReachable(const nav::Pathfinder* pf, const ChunkManager& w, glm::vec3 from,
                                const std::vector<glm::vec3>& spots, glm::vec3 fallback);
// Spots around a box, nearest the given way first
std::vector<glm::vec3> spotsAround(glm::vec3 c, float r, glm::vec2 first, float y);

LifePlace workPlace(const village::Lot& l, const std::vector<uint32_t>& made, const StructureManager& sm,
                           const ChunkManager& w, const Doorway& d, const nav::Pathfinder* pf = nullptr);

// The sleeping places in a lot's beds (two in a double bed): where
// to stand beside it, and where the feet go lying down (its head on
// the pillow: StructureManager::outsideDir turned the unturned +z
// headboard). heightVoxels: the sleeper's height
struct Sleeper { LifePlace place; uint32_t bed = 0; int side = 0; };
std::vector<Sleeper> bedsIn(const village::Lot& l, const std::vector<uint32_t>& made, const StructureManager& sm,
                                   const ChunkManager& w, const Doorway& d, const nav::Pathfinder* pf = nullptr);

// Where the feet go for a body of this height lying with its head at
// the headboard: the body pivots about its hips (0.35 of its height
// up), so the feet sit that far below the mattress and the hips that
// far from the head end
inline glm::vec3 lieFeet(const LifePlace& p, int heightVoxels) {
    float H = (float)heightVoxels, mid = 0.35f * H;
    glm::vec3 toFeet(p.facing.x, 0, p.facing.z);
    glm::vec3 hips = p.lieAt + toFeet * (H - mid + 0.5f);
    return glm::vec3(hips.x, p.lieAt.y + 1.2f - mid, hips.z);
}

// The way from outside a lot's door to the square: down its path to
// the road, along the road to where it starts (a lane: on along the
// road it leaves)
std::vector<glm::vec3> wayToSquare(const village::Plan& p, size_t lot, const ChunkManager& w);

struct Populated;
inline void postGuards(const village::Plan& p, const ChunkManager& w, NpcManager& npcs, std::mt19937& rng, int& nameAt, Populated& out);

struct Populated {
    int villagers = 0, jobs = 0, homes = 0;
    std::vector<std::string> who;         // "Name the Title: bed x y z" (for the village command)
    int guards = 0;
};

// Spawn the village's people. made: village::Built::made
Populated populate(const village::Plan& p, const village::Built& b, const StructureManager& sm,
                          const ChunkManager& w, NpcManager& npcs, uint32_t seed);

// The village's guards: one for every few villagers, each walking a
// round from the square out along a road to its end and back, then
// the next road. Their faction defends villagers (a hurt villager
// calls the guards near: NpcManager::callForHelp)
void postGuards(const village::Plan& p, const ChunkManager& w, NpcManager& npcs, std::mt19937& rng, int& nameAt, Populated& out);

} // namespace villagers
