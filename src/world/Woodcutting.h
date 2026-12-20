#pragma once
#include "../physics/RigidVoxelBody.h"
#include "../physics/VoxelBall.h"
#include "../entity/Player.h"
#include "../game/ItemRegistry.h"
#include "../game/DropKinds.h"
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
//   5. Wood on the ground falls, settles, and is picked up by
//      walking near it (it slides toward you from a few feet).
//      Any item can be dropped, and lie there or hang glowing
//      over the ground (game/DropKinds.h, drops.toml).
//
// Particles (leaves, wood chips) are only for show.
// Logs and drops are saved per world (logs.dat, drops.dat).
// Headless: the world is reached only through the solid test.
class Woodcutting {
public:
    // ── Tuning ────────────────────────────────────────────
    static constexpr int   STUMP_HEIGHT  = 2;       // voxels of trunk left standing
    static constexpr float LOG_HEALTH    = 0.75f;   // a log's health, as a share of its tree's
    static constexpr float HURT_SPEED    = 10.0f;   // vox/s: a falling log this fast hurts
    static constexpr float HURT_MAX      = 6000.0f; // kg·vox/s most impulse one blow passes on
    static constexpr float DROP_RADIUS   = 0.6f;
    static constexpr float DROP_GRAVITY  = 80.0f;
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
    struct ItemDrop {
        glm::vec3 pos{0}, vel{0};
        uint16_t  item = 0;
        int       count = 0;
        float     age = 0.0f;
        bool      resting = false;
        uint8_t   kind = 0;         // game/DropKinds.h (0: ground)
        uint32_t  id = 0;
        float     probe = 0.0f;     // (one that hangs: s until it looks for the ground again)
        glm::vec3 target{0};        // (mirrored: where the server has it)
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
    //   player: may be hit by falling logs and picks up drops
    //   bodies:  every body a falling log can hit
    //   pickers: the players who pick up drops (the nearest takes it)
    void tick(float dt, const SolidFn& worldSolid,
              const std::vector<Human*>& bodies, const std::vector<Player*>& pickers);
    // One player (tests, single player)
    void tick(float dt, const SolidFn& worldSolid, Player* player) {
        std::vector<Human*> b; std::vector<Player*> p;
        if (player) { b.push_back(player); p.push_back(player); }
        tick(dt, worldSolid, b, p);
    }
    // Who picked up what since last asked (Simulation turns these
    // into events)
    struct Pickup { uint64_t player; uint16_t item; int count; };
    std::vector<Pickup> takePickups() { std::vector<Pickup> p; p.swap(pickups); return p; }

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

    // Something dropped on the ground
    // kind: how it behaves (drops.toml); "": the item's own (items.toml drop_as), else on the ground
    void drop(uint16_t item, int count, glm::vec3 at, glm::vec3 away, const std::string& kind = "");
    // A client's copy of a server's world: the drops are the server's (Msg::Drops), only shown here
    bool mirrored = false;
    void mirrorDrops(const std::vector<ItemDrop>& now);

    // ── For the renderer and the HUD ──────────────────────
    const std::vector<std::unique_ptr<Log>>& allLogs() const { return logs; }
    const std::vector<ItemDrop>& itemDrops() const { return drops; }
    const std::vector<Particle>& allParticles() const { return particles; }
    size_t logCount() const { return logs.size(); }
    std::string lastPickup;          // "+3 Log" when wood is picked up
    std::vector<Pickup> pickups;
    float       lastPickupAge = 99.0f;

    // ── Save / load ───────────────────────────────────────
    // A log: its voxels as they were in the tree, and its pose
    bool save(const std::string& folder) const;
    void load(const std::string& folder);

private:
    std::vector<std::unique_ptr<Log>> logs;
    std::vector<ItemDrop> drops;
    std::vector<Particle> particles;
    uint32_t nextId = 1, nextDrop = 1;
    uint32_t seed = 12345u;

    uint32_t rng() { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
    float frand(float a, float b) { return a + (b - a) * (float)(rng() & 0xFFFF) / 65535.0f; }

    static uint16_t mainBlock(const std::vector<VoxelPiece>& v);

    // A falling log meeting a body: the blow goes to the
    // ragdoll (Human::hit), by the log's speed and weight
    void hurt(Log& t, Human& player, float dt);

    void tickDrops(float dt, const SolidFn& solid, const std::vector<Player*>& pickers);
    void hang(ItemDrop& d, const ::drops::Kind& k, float dt, const SolidFn& solid);

    void tickParticles(float dt, const SolidFn& solid);
};
