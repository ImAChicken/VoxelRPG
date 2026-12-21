#pragma once
#include "IPhysics.h"
#include "../game/CombatMoves.h"
#include "../game/Grapple.h"
#include "../chunk/ChunkManager.h"
#include "../entity/Human.h"
#include "../voxel/VoxelRegistry.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

// ══════════════════════════════════════════════════════════
// VoxelPhysics — moves humans through the voxel world
// ══════════════════════════════════════════════════════════
// Deterministic: (state, intent, dt) always gives the same
// next state. Safe to run on a client and a server alike.
//
// The body is an upright cylinder (RADIUS wide, 'height'
// tall) standing on 'position'. Round, so it slides around
// corners instead of catching on them.
class VoxelPhysics : public IPhysics {
public:
    bool init(ChunkManager& w) override;

    void shutdown() override { world = nullptr; }

    void setWorld(ChunkManager& w) override { world = &w; }

    // ── One tick of movement ──────────────────────────────
    // ── Slopes ────────────────────────────────────────────
    // Walking uphill is slower, for every body (players and NPCs
    // alike). The grade is how much it has risen per voxel walked
    // over the last ~0.4 s, measured only while on the ground (a
    // jump up a ledge isn't a climb; steps up are). Each body's
    // 'climb' scales it: a goat could have 0.2, a heavy brute 1.5.
    static void updateGrade(Human& h, float dt);
    static float slopeFactor(const Human& h) {
        if (h.grade > 0.0f)
            return std::max(Human::MIN_CLIMB_SPEED, 1.0f / (1.0f + h.grade * h.climb * Human::CLIMB_COST));
        return 1.0f + std::min(-h.grade, 1.0f) * Human::DOWNHILL_BONUS;
    }

    uint16_t blockAt(int x, int y, int z) const override { return world ? world->typeAtVoxel(x, y, z) : (uint16_t)0; }

    void moveHuman(Human& h, const HumanIntent& intent,
                   float dt) override;

    // ── The body: hits and the ragdoll ────────────────────
    void stepRagdoll(Human& h, float dt) override;

    bool solidAt(int x, int y, int z) const override {
        return world && isSolid(x, y, z);
    }
    bool worldSolidAt(int x, int y, int z) const override {
        return world && isWorldSolid(x, y, z);
    }
    void setLooseSolids(std::function<bool(int, int, int)> fn) override { loose = std::move(fn); }

    bool isGrounded(const Human& h) const override {
        return world && supported(h.position, h.height, h.radius());
    }

    bool isOnWall(const Human& h) const override {
        // TODO — ledge grab phase
        (void)h;
        return false;
    }

    // ── Raycast ───────────────────────────────────────────
    // Walks the ray voxel by voxel (no voxel can be skipped,
    // however thin), stopping at the first non-air block.
    RaycastResult raycast(glm::vec3 origin,
                          glm::vec3 direction,
                          float maxDist) const override;

    // Voxels bodies walk through though they're there (behind a
    // portal's opening: world/PortalLinks.h passable)
    void setPassable(std::function<bool(int, int, int)> f) { passable = std::move(f); }

    bool columnLoaded(int x, int z) const override { return world && world->isColumnLoaded(x, z); }

    bool capsuleIsClear(glm::vec3 position,
                        float radius,
                        float height) const override {
        return world && !overlaps(position, radius, height);
    }

    // Tries the spot itself and a ring of spots around it,
    // and picks the lowest — so asking for a spot that is
    // inside a tree gives the ground beside it, not the top
    // of the trunk.
    bool findStandingSpot(float x, float z,
                          float radius, float height,
                          glm::vec3& out) const override;

    void applyExplosion(glm::vec3 center,
                        float radius,
                        float force) override {
        // TODO — combat phase
        (void)center; (void)radius; (void)force;
    }

private:
    ChunkManager*        world = nullptr;
public:
    // The drawn ground (Settings > Ground: Smooth): ragdolls lie on it, not on
    // the voxels' tops (Ragdoll::GroundFn). Set by the game each frame; empty: off
    Ragdoll::GroundFn drawnGround;
private:
    std::vector<uint8_t> solid;   // indexed by block ID

    // Body fell this far below the world → respawn
    static constexpr float KILL_Y = -64.0f;
    // Below this a body has left the world (the sky world: its void,
    // worldgen/SkyGenerator.h; GameSession sets it)
    float killY = KILL_Y;
public:
    void setKillY(float y) { killY = y; }
private:

    // Largest move tested in one go. Smaller than a voxel so
    // a fast body cannot pass through a one-voxel wall.
    static constexpr float MAX_SUBSTEP = 0.4f;

    // Bodies rest this far from a surface at most
    static constexpr float SKIN = 0.001f;

    // How close below the feet counts as "standing on it"
    static constexpr float GROUND_PROBE = 0.05f;

    // Timers count down in float seconds; this absorbs the
    // rounding so 0.15 s is always the same number of ticks
    static constexpr float TIMER_EPSILON = 1e-4f;

    // ── Helpers ───────────────────────────────────────────
    static glm::vec2 horizontal(glm::vec3 v) {
        glm::vec2 h(v.x, v.z);
        float len = glm::length(h);
        return (len > 1e-6f) ? h / len : glm::vec2(0, -1);
    }

    static glm::vec2 wishDir(const HumanIntent& in) {
        float len = glm::length(in.move);
        return (len > 1e-6f) ? in.move / len : glm::vec2(0);
    }

    // ── Hopping (slimes: Human::Hopper) ───────────────────
    // On the ground it sticks where it lands and waits 'every';
    // then, if it wants to go somewhere, it hops that way: its
    // whole move happens in the air, where it can't steer. A
    // jump in the intent (its path: a ledge) is a higher hop;
    // sprint is the lunge at its target.
    void hopTick(Human& h, const HumanIntent& in, glm::vec2& vh, float dt);

    // Upward speed that peaks exactly 'height' voxels higher
    static float launchSpeed(float height) {
        return std::sqrt(2.0f * Human::GRAVITY * height);
    }

    bool isWorldSolid(int wx, int wy, int wz) const {
        uint16_t id = world->typeAtVoxel(wx, wy, wz);
        if (id == BLOCK_AIR) return false;
        if (passable && passable(wx, wy, wz)) return false;    // the hole behind a portal (world/PortalLinks.h)
        return id < solid.size() ? solid[id] != 0 : true;
    }
    std::function<bool(int, int, int)> passable;    // (setPassable)
    // The world, and loose objects in it (fallen logs)
    bool isSolid(int wx, int wy, int wz) const {
        return isWorldSolid(wx, wy, wz) || (loose && loose(wx, wy, wz));
    }
    std::function<bool(int, int, int)> loose;

    // Does an upright cylinder at 'pos' touch a solid voxel?
    // Exact test: for every voxel column the cylinder's
    // square bounds cover, measure from the cylinder's axis
    // to the nearest point of that column.
    bool overlaps(glm::vec3 pos, float radius,
                  float height) const;

    bool overlaps(const Human& h, glm::vec3 pos) const {
        return overlaps(pos, h.radius(), h.height);
    }

    // Is there solid ground directly under the feet?
    bool supported(glm::vec3 pos, float height, float radius = Human::RADIUS) const {
        return overlaps(pos - glm::vec3(0, GROUND_PROBE, 0),
                        radius, height);
    }

    // Are the chunks under and around the body loaded?
    bool groundLoaded(const Human& h) const;

    // ── A flier (npcs.toml fly): where intent.flyMove points ──
    // Its length is how fast (1: flySpeed; sprint: flyFast); it eases
    // to that velocity and slides along what it bumps into
    static constexpr float FLIER_ACCEL = 70.0f;
    void flierTick(Human& h, const HumanIntent& in, float dt);
public:
    // ── Water (Eddie, 2026-12-21) ─────────────────────────
    // Where the water's surface is at the body: sets waterDepth, waterTop and swimming (also for bodies others
    // move: a client's copies of the server's, for their swim clips and foam)
    void probeWater(Human& h) const override;
    bool waterAt(int x, int y, int z) const {
        uint16_t id = world->typeAtVoxel(x, y, z);
        return id < swimmable.size() && swimmable[id];
    }
private:
    // Swimming: afloat while the jump button's held, sinking when not; slow strokes; climbs out at a low bank.
    // No attacks, rolls or jumps in the water
    void swimTick(Human& h, const HumanIntent& in, float dt);
    std::vector<uint8_t> swimmable;   // by block id: water (fluids that aren't lava)

    // ── The grapple (game/Grapple.h) ──────────────────────
    // true: the rope moved the body this tick (the rest of moveHuman
    // is skipped)
    static void releaseGrapple(Human& h) {
        h.grapple = GrappleState();
        h.hasDoubleJump = true;                    // off the rope: the air moves come back
        h.hasAirDodge = true;
        h.hasAirAttack = true;
    }
    // Pressed on the way in: it comes out now (a lunge's arrival)
    static void playQueued(Human& h, const GrappleState& g);
    bool grappleTick(Human& h, const HumanIntent& in, float dt);
    // A pendulum: gravity, the rope holding the body at its length,
    // steering pumping it
    bool swingStep(Human& h, const HumanIntent& in, float dt);
    // Ground under the body's feet within 'depth' voxels?
    bool groundWithin(const Human& h, float depth) const {
        int x = (int)std::floor(h.position.x), z = (int)std::floor(h.position.z);
        for (float d = 0.5f; d <= depth; d += 1.0f)
            if (worldSolidAt(x, (int)std::floor(h.position.y - d), z)) return true;
        return false;
    }

    void flyTick(Human& h, const HumanIntent& in, float dt);

    // If the body is inside something solid, lift it to the
    // first free space above
    void unstick(Human& h);

    void updateCrouch(Human& h, const HumanIntent& in,
                      float dt);

    // The eye glides between standing and crouching height
    static void easeEye(Human& h, float dt);

    void startFreeze(Human& h, Human::Freeze kind,
                     float seconds) {
        h.freeze         = kind;
        h.freezeTimer    = seconds;
        h.storedVelocity = h.velocity;
        h.velocity       = glm::vec3(0.0f);
    }

    void releaseFreeze(Human& h);

    // ── Collision ─────────────────────────────────────────
    // Move by 'delta', one axis at a time, in pieces small
    // enough that nothing can be skipped over.
    void moveAndCollide(Human& h, glm::vec3 delta);

    // Slide along X (axis 0) or Z (axis 2)
    void moveHorizontal(Human& h, int axis, float amount);

    void moveVertical(Human& h, float amount);

    // Furthest free point on the way from 'from' (free) to
    // 'to' (blocked), found by halving the gap
    glm::vec3 closest(const Human& h, glm::vec3 from,
                      glm::vec3 to) const;

    // Walked off an edge? If the ground is only a small step
    // below, drop onto it and stay grounded — this is what
    // makes walking down terraced hills smooth. Otherwise the
    // body is airborne.
    void followGround(Human& h);
};
