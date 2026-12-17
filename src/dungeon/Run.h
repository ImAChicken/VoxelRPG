#pragma once
// ══════════════════════════════════════════════════════════
// A dungeon coming alive (docs/world/dungeons.md, step 3)
// ══════════════════════════════════════════════════════════
// The markers in a Dungeon world's tiles, turned into the real thing
// as players get to them. Run by the game (or the server: whoever
// owns the world), never by a client.
//
//   spawner  its NPCs appear when its rule is met (once):
//              enter   a player steps into its tile
//              sight   a player comes within SIGHT voxels on its level
//              boss    the boss's arena is entered (with the boss)
//              wave    (for now) as enter
//            spawn = an npcs.toml type, count = "lo hi"
//   coffin   one of the dead bursts out when a player passes within
//            COFFIN_NEAR in its tile (rule boss: with the boss)
//   boss     the boss (spawn = its type), when its arena is entered.
//            While it lives and someone is in the arena, its doorways
//            are barred (iron bars; lifted if everyone's gone out, by
//            dying, for ARENA_LET_GO s). Coffins with rule "phase"
//            burst in its second phase (npcs.toml phase). When it
//            dies the dungeon is cleared: the bars lift for good, the
//            exit marker lights up (the way out: the portals, step 6)
//   chest    a wooden chest, put down once its ground is loaded
//            (empty for now: loot later), facing into the room
//   secret   every marker_secret block of a tile (cracked stone in
//            the world) is a wall that breaks: hit it with an attack
//            (BREAK_HITS lights, a heavy counts double) and it
//            crumbles, opening the way. A hit knocks bits out of it
//   portal   a gate (game/Gate.h), always open: the way home (the
//            game takes whoever walks into it back to the realm's
//            main world: main.cpp, world/Realm.h)
//   exit     a second gate, built open once the boss falls
//
// What has happened is kept in dungeon.dat in the world's folder, so
// a cleared room stays cleared.

#include "../worldgen/DungeonGenerator.h"
#include "../sim/Simulation.h"
#include "../world/StructureManager.h"
#include "../world/Chests.h"
#include "../world/WorldEditor.h"
#include "../game/Gate.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace dungeon {

class Run {
public:
    static constexpr float SIGHT       = 56.0f;
    static constexpr float COFFIN_NEAR = 22.0f;
    static constexpr int   BREAK_HITS  = 4;
    static constexpr float ARENA_LET_GO = 2.0f;    // s with nobody alive in the arena before its bars lift
    static constexpr float BOSS_LOST    = 5.0f;    // s with no boss at all (not even its body) before it may rise again

    struct Spot {
        int         tile = -1;
        Marker      m;
        glm::ivec3  world{0};       // the marker's voxel
        bool        done = false;   // spawned / placed
    };
    struct SecretWall {
        int tile = -1;
        std::vector<glm::ivec3> blocks;   // world voxels still standing
        glm::vec3 centre{0.0f};
        int  hits = 0;
        bool broken = false;
    };
    // Something to show (the game turns these into particles, sounds, a line)
    struct Effect { glm::vec3 at; std::string particle; float size = 1.0f; std::string line; };

    explicit Run(const DungeonGenerator& g);
    // The gates: the one in the portal room (always), the exit once
    // cleared. Built once their ground is loaded
    bool hasEntryGate() const { return hasEntry; }
    const Gate& entryGate() const { return entry; }
    bool exitOpen() const { return hasExit && cleared; }
    const Gate& exitGateRef() const { return exitGate; }

    // ── Saving: what has happened ─────────────────────────
    void load(const std::string& folder);
    bool save(const std::string& folder) const;

    // ── Every tick ────────────────────────────────────────
    std::vector<Effect> tick(const std::vector<Human*>& players, Simulation& sim, ChunkManager& world,
                             StructureManager& structs, ChestStore& chests, WorldEditor& editor, float dt = 1.0f / 60.0f);

    // The tile a point is in (-1: none)
    int tileAt(glm::vec3 p) const {
        glm::ivec3 c = glm::ivec3(glm::floor((p - glm::vec3(gen.gridOrigin())) / (float)HALF));
        return gen.dungeonLayout().tileAt(c);
    }
    const std::vector<Spot>& allSpots() const { return spots; }
    const std::vector<SecretWall>& allWalls() const { return walls; }
    bool wasEntered(int t) const { return entered.count(t) > 0; }
    bool isCleared() const { return cleared; }
    bool isBarred() const { return barred; }
    const std::vector<glm::ivec3>& barVoxels() const { return bars; }
    glm::vec3 exitPoint() const { return exitAt; }

private:
    const DungeonGenerator& gen;
    std::vector<Spot> spots;
    std::vector<SecretWall> walls;
    std::set<int> entered;
    std::set<int> swinging;
    // the boss and its arena
    std::vector<glm::ivec3> bars;       // where the bars go across the arena's doorways
    bool  barred = false, cleared = false, bossSeen = false, phaseTold = false, hasExit = false;
    float arenaEmpty = 99.0f, bossLost = 0.0f, exitGlow = 0.0f;
    std::string bossName;
    glm::vec3 exitAt{0.0f};
    Gate  entry, exitGate;
    bool  hasEntry = false;
    Spot* bossSpot() { for (Spot& s : spots) if (s.m.kind == "boss") return &s; return nullptr; }
    void setBars(bool on, ChunkManager& world, WorldEditor& editor, std::vector<Effect>& fx);
    std::mt19937 rng{ 12345u };

    glm::vec3 roomCentre(int tile) const {
        const Layout& L = gen.dungeonLayout();
        const PlacedTile& t = L.tiles[(size_t)tile];
        return glm::vec3(gen.worldOf(t)) + glm::vec3(L.variantOf(t).vol.size) * glm::vec3(0.5f, 0.0f, 0.5f);
    }

    void placeChest(Spot& s, ChunkManager& world, StructureManager& structs, ChestStore& chests);

    void hitWall(const Human& p, const AttackState& a, WorldEditor& editor, std::vector<Effect>& fx);
};

} // namespace dungeon
