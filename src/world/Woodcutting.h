#pragma once
#include "../physics/RigidVoxelBody.h"
#include "../physics/VoxelBall.h"
#include "../entity/Player.h"
#include "../game/ItemRegistry.h"
#include "GroundItems.h"
#include "../voxel/VoxelRegistry.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// ══════════════════════════════════════════════════════════
// Woodcutting — felled trees (logs) and wood on the ground
// ══════════════════════════════════════════════════════════
// What happens after an axe takes a tree's health to zero:
//
//   1. The tree comes out of the world (StructureManager::fell):
//      its wood becomes a LOG, a heavy rigid body (physics/
//      RigidVoxelBody.h, 0.6 kg a voxel: an oak is a few hundred
//      kilograms to tonnes) that turns over the cut away from
//      the axe, falls, lands and settles. A short stump stays
//      standing. The leaves break off: falling leaf particles.
//   2. A falling log that hits a body knocks it about through
//      the ragdoll (Human::hit), by its weight and speed.
//   3. The log stays a loose object for good: it is never
//      written back into the world's voxels. Bodies, dropped
//      items and other logs collide with it (solidAt), the axe
//      hits it, and it is drawn textured and lit like the world
//      (render/PropRenderer.h).
//   4. Chopping the log drops wood on the ground, a share of the
//      tree's wood per hit, by damage; the last hit breaks it up.
//   5. The wood goes on the ground (world/GroundItems.h, the
//      world's register of items lying about), where it falls,
//      settles, and is picked up by walking near it.
//
// Particles (leaves, wood chips) are only for show.
// Logs are saved per world (logs.dat).
// Headless: the world is reached only through the solid test.
class Woodcutting {
public:
    // ── Tuning ────────────────────────────────────────────
    static constexpr int   STUMP_HEIGHT  = 2;       // voxels of trunk left standing
    static constexpr float LOG_HEALTH    = 0.75f;   // a log's health, as a share of its tree's
    static constexpr float HURT_SPEED    = 10.0f;   // vox/s: a falling log this fast hurts
    static constexpr float HURT_MAX      = 6000.0f; // kg·vox/s most impulse one blow passes on
    static constexpr int   MAX_LEAVES    = 220;     // leaf particles per tree

    struct TreeInfo {
        std::string name;           // "Oak"
        uint16_t    dropItem = 0;   // the wood it gives
        int         dropCount = 0;  // in all
        float       health = 40.0f; // the tree's; its log gets LOG_HEALTH of it
    };
    // A felled tree: falling, then lying as a log
    struct Log {
        uint32_t       id = 0;
        RigidVoxelBody body;
        std::string    name;        // "Fallen Oak"
        uint16_t       block = 0;   // its main wood block (chips, drops' look)
        float    health = 0.0f, maxHealth = 1.0f;
        uint16_t dropItem = 0;
        int      totalWood = 0;     // all it gives
        int      woodLeft = 0;      // still to drop
        float    owed = 0.0f;       // part of a piece earned by damage
        float    hurtCooldown = 0.0f;
        uint32_t moved = 0;         // counts pose changes, so the renderer relights
    };
    struct Particle {
        glm::vec3 p{0}, v{0};
        uint16_t  block = 0;        // drawn as a little piece of this block
        float life = 0.0f, maxLife = 1.0f, size = 0.5f, spin = 0.0f, drag = 0.0f;
    };
    struct LogHit {
        bool  broken = false;       // the log is gone
        int   dropped = 0;          // pieces of wood dropped
    };

    // ── Felling ───────────────────────────────────────────
    // A tree's voxels have been taken out (StructureManager::fell).
    // push: the way it should fall; pivot: the cut.
    void fellTree(std::vector<VoxelPiece> wood, const std::vector<VoxelPiece>& foliage,
                  glm::vec3 push, glm::vec3 pivot, const TreeInfo& info);

    // ── One physics tick ──────────────────────────────────
    //   worldSolid: the world's voxels only
    //   bodies:  every body a falling log can hit
    void tick(float dt, const SolidFn& worldSolid, const std::vector<Human*>& bodies);
    // One body (tests); its ground items too, if there are any here
    void tick(float dt, const SolidFn& worldSolid, Player* player) {
        std::vector<Human*> b;
        if (player) b.push_back(player);
        tick(dt, worldSolid, b);
        if (ground) ground->tick(dt, [&](int x, int y, int z) { return worldSolid(x, y, z) || solidAt(x, y, z); }, player);
    }
    // Where the wood goes when it's chopped (the world's GroundItems; none: it's lost)
    GroundItems* ground = nullptr;

    // ── Logs as solid things ──────────────────────────────
    // Is voxel (x, y, z) filled by a log (its centre inside one)?
    // skip: a body to leave out (itself, when it moves)
    bool solidAt(int x, int y, int z, const RigidVoxelBody* skip = nullptr) const {
        glm::vec3 p(x + 0.5f, y + 0.5f, z + 0.5f);
        for (const auto& lg : logs)
            if (&lg->body != skip && lg->body.occupies(p)) return true;
        return false;
    }
    // The log a world point is in (or within half a voxel of)
    Log* logAt(glm::vec3 p);
    Log* logAt(glm::ivec3 v) { return logAt(glm::vec3(v) + 0.5f); }

    // An axe hit on a log: health down by dmg, wood out in
    // proportion (dropped at 'point', thrown back along -dir).
    // instant: Test Play, breaks it in one go.
    LogHit hitLog(Log& log, float dmg, glm::vec3 point, glm::vec3 dir, bool instant);

    // Wood chips (or any splinters) flying from a hit
    void chips(glm::vec3 at, uint16_t block, int n, glm::vec3 away);


    // ── For the renderer and the HUD ──────────────────────
    const std::vector<std::unique_ptr<Log>>& allLogs() const { return logs; }
    const std::vector<Particle>& allParticles() const { return particles; }
    size_t logCount() const { return logs.size(); }

    // ── Save / load ───────────────────────────────────────
    // A log: its voxels as they were in the tree, and its pose
    bool save(const std::string& folder) const;
    void load(const std::string& folder);

private:
    std::vector<std::unique_ptr<Log>> logs;
    std::vector<Particle> particles;
    uint32_t nextId = 1;
    uint32_t seed = 12345u;

    uint32_t rng() { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
    float frand(float a, float b) { return a + (b - a) * (float)(rng() & 0xFFFF) / 65535.0f; }

    static uint16_t mainBlock(const std::vector<VoxelPiece>& v);

    // A falling log meeting a body: the blow goes to the
    // ragdoll (Human::hit), by the log's speed and weight
    void hurt(Log& t, Human& player, float dt);


    void tickParticles(float dt, const SolidFn& solid);
};
