#pragma once
#include "../npc/NpcManager.h"
#include "../npc/Pathfinder.h"
#include "../physics/IPhysics.h"
#include "../worldgen/IslandChart.h"
#include <toml++/toml.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

// ══════════════════════════════════════════════════════════
// Roaming — enemies that turn up out in the world
// ══════════════════════════════════════════════════════════
// Every so often, for each player with a body, a group from
// data/registry/roaming.toml (the ones whose biome, time of day and
// distance from the world's spawn fit) appears out of sight around
// them: past min_distance from every player, under open sky, on
// dry ground, away from anything built and from villagers. A
// roaming NPC far from every player for a while goes again. Their brains are their types' own (bandits patrol where
// they appeared, the dead and slimes wander).
//
// A world setting (WorldSaveManager::roamingSpawns, console
// `roaming on|off`); the Simulation runs it when it's on. The world
// answers what it can't know through hooks (GameSession sets them):
// the biome of a column, and whether a spot is no place for one
// (water, buildings near).

struct RoamGroupDef {
    std::string id;
    std::vector<std::string> biomes;                 // keys (lower case), groups (capitalised), or "any"
    std::vector<std::string> worlds;                 // world type keys it comes in ("sky"); empty: any
    std::vector<std::pair<std::string, float>> npcs; // type, weight
    int   minSize = 1, maxSize = 1;
    float weight = 1.0f;
    enum class Time : uint8_t { Any, Day, Night } time = Time::Any;
    float fromSpawnMin = 0.0f, fromSpawnMax = 0.0f;  // 0: no limit
    float spread = 6.0f;
};

struct RoamSettings {
    float checkEvery = 6.0f, chance = 0.45f;
    float cooldownMin = 60.0f, cooldownMax = 120.0f, nightCooldownMin = 35.0f, nightCooldownMax = 75.0f;
    int   maxNear = 6, maxNearNight = 9;
    float countRadius = 180.0f, minDistance = 70.0f, maxDistance = 120.0f, ahead = 0.6f;
    float openSky = 48.0f, safeRadius = 64.0f, spawnSafe = 160.0f;
    float despawnDistance = 260.0f, despawnAfter = 30.0f;
    float nightFrom = 20.0f, nightTo = 6.0f;
};

class RoamingTable {
public:
    static constexpr const char* PATH = "data/registry/roaming.toml";
    RoamSettings settings;
    std::vector<RoamGroupDef> groups;
    bool loaded = false;

    bool load(const char* path = PATH);

    // Does a biome (island::Biome id; -1 or 255: unknown) match a list?
    static bool biomeMatches(const RoamGroupDef& g, int biome);
    // Biomes nothing roams in: open water and the villages
    static bool barren(int biome);
    static std::string key(int biome) {
        std::string s = island::biomeInfo(biome).name;
        for (char& c : s) c = c == ' ' ? '_' : (char)std::tolower((unsigned char)c);
        return s;
    }
    static std::string lower(std::string s) {
        for (char& c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    }
};
inline RoamingTable gRoaming;

class Roaming {
public:
    bool enabled = false;
    // the world's answers (GameSession): the biome of a column (-1:
    // unknown), and why a spot is no place for one ("" if it's fine)
    std::function<int(int, int)> biomeAt;
    std::string worldKey;                          // the world's type key (worldTypeKey): groups with 'worlds' only come in theirs
    std::function<std::string(glm::vec3)> spotBlocked;
    glm::vec3 worldSpawn{ 0.0f };
    bool hasWorldSpawn = false;

    struct Who { uint64_t id; glm::vec3 pos; glm::vec3 heading; };   // a player with a body
    struct PlayerState { uint64_t id = 0; float check = 0.0f, cooldown = 0.0f; std::string why; };

    // what it has done (for `roaming`)
    int groupsMade = 0, npcsMade = 0, npcsGone = 0;
    std::string lastGroup;
    // the spots it tried lately (the debug overlay's "spawns" layer):
    // where, why it was turned down ("" = a group came), how long ago
    struct Try { glm::vec3 at; std::string why; float age = 0.0f; };
    std::vector<Try> tries;
    static constexpr float TRY_KEEP = 20.0f;

    void tick(float dt, const IPhysics& phys, NpcManager& npcs, const std::vector<Who>& players, float hour);

    // Try a group for this player now, cooldown and caps aside
    // (`roaming now`). What came, or why nothing did
    std::string forceFor(const IPhysics& phys, NpcManager& npcs, const Who& w, const std::vector<Who>& players, float hour);

    // Every roaming NPC goes (`roaming clear`)
    int clear(NpcManager& npcs) {
        int n = npcs.removeIf([](const Npc& x) { return x.roamGroup != 0; });
        npcsGone += n;
        return n;
    }

    bool isNight(float hour) const {
        const RoamSettings& s = gRoaming.settings;
        return s.nightFrom > s.nightTo ? (hour >= s.nightFrom || hour < s.nightTo) : (hour >= s.nightFrom && hour < s.nightTo);
    }
    int nearCount(NpcManager& npcs, glm::vec3 p) const {
        int c = 0;
        for (auto& n : npcs.all())
            if (n->roamGroup && !n->dead() && flat(n->position - p) <= gRoaming.settings.countRadius) c++;
        return c;
    }
    int alive(NpcManager& npcs) const {
        int c = 0;
        for (auto& n : npcs.all()) c += n->roamGroup && !n->dead();
        return c;
    }
    const PlayerState* stateFor(uint64_t id) const {
        for (const PlayerState& p : state) if (p.id == id) return &p;
        return nullptr;
    }
    void resetTimers() { state.clear(); }

private:
    std::vector<PlayerState> state;
    uint32_t rng = 0x6d2b79f5u;
    uint32_t nextGroup = 1;

    static float flat(glm::vec3 v) { return std::sqrt(v.x * v.x + v.z * v.z); }
    float rand01() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (rng & 0xFFFFFF) / (float)0x1000000; }

    void note(glm::vec3 at, const std::string& why) {
        if (tries.size() >= 96) tries.erase(tries.begin());
        tries.push_back({ at, why, 0.0f });
    }

    PlayerState& stateOf(uint64_t id);

    // Far from everyone for a while: gone (even mid-fight: one with
    // another faction far off, or a chase the player outran — and
    // out there it's frozen, so it would never stop on its own)
    void despawn(float dt, NpcManager& npcs, const std::vector<Who>& players);

    // Pick a spot round the player and a group that fits it; spawn
    // it. The group's description, or "" with why not
    std::string trySpawn(const IPhysics& phys, NpcManager& npcs, const Who& w, const std::vector<Who>& players,
                         float hour, std::string& why);

    // Ground to stand on at column (x, z), looking down from above
    // the player: open sky over it, dry, nothing built near, out of
    // every player's reach. "" and the spot, or why not
    std::string place(const IPhysics& phys, const nav::Pathfinder& pf, int x, int z, float aroundY,
                      const std::vector<Who>& players, glm::vec3& spot) const;

    int spawnGroup(const RoamGroupDef& g, const IPhysics& phys, const nav::Pathfinder& pf, NpcManager& npcs, glm::vec3 at,
                   const std::vector<Who>& players, glm::vec3 forPlayer);
};
