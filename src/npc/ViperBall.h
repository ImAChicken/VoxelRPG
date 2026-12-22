#pragma once
// ══════════════════════════════════════════════════════════
// ViperBall — a rat king of snakes: many vipers knotted in one ball
// ══════════════════════════════════════════════════════════
// (Eddie, 2026-12-22: "a viper swarm. 20 or so snakes that become this snake rat King ball. All the hairs should move
// together in one clump if peices are broken or moved, they should return to the clump. Individual vipers can be killed with a
// single hit.")
//
// Every snake is an NPC of its own (npcs.toml viper_ball, chain.ball: 1 health), so each is hit, killed and counted by itself. What makes
// them one is only this: the ones near each other knot together round one of them, its *heart*. The heart keeps the
// brain, the body that walks and the swings; the rest have none while they're in it. Each lies along a path of its own
// round the ball, which rolls as it goes, and creeps along it, so the whole of it writhes and yet moves as one.
//
//   the heart dies          the snake nearest it takes over, with the same prey
//   some are knocked loose  they fly, land, and slither back (npc/Viper.h lays them) and are drawn in again
//   under KNOT of them      too few to hold: they come apart, each a small viper with a brain of its own
//
// Nothing's saved: loaded apart, they find each other again. The Simulation runs it (ballTick). A server's clients knot
// the copies they're sent the same way (`seen`), from where they are. (Claude, 2026-12-22)
#include "../entity/ChainBody.h"
#include <cstdint>
#include <glm/gtc/quaternion.hpp>

struct ViperBall {
    static constexpr int   KNOT = 4;            // fewer than this don't hold together
    static constexpr int   MOST = 30;           // … nor more in one
    static constexpr int   LIGHT_CUTS = 2, HEAVY_CUTS = 4;      // snakes one swing of a blade gets through, at most (the rest are knocked loose)
    static constexpr float GATHER = 110.0f;     // voxels: they come to a heart from this far
    uint64_t  heart = 0;
    glm::vec3 foot{ 0.0f }, vel{ 0.0f };        // where the ball stands, and how it's moving
    glm::vec3 centre{ 0.0f };
    glm::vec3 slope{ 0, 1, 0 };                 // the ground under it (its normal), and how high
    float     floor = 0.0f;
    float     radius = 5.0f, time = 0.0f;
    glm::quat turned{ 1, 0, 0, 0 };             // how it has rolled
    int       count = 0, peak = 0;              // snakes knotted now; the most there have been
    bool      fighting = false;
    glm::vec3 prey{ 0.0f };
    float     lash = -1.0f, hitAt = 0.5f, length = 1.0f, reach = 14.0f;    // its swing: s into it (under 0: none) …
    bool      rolling = false;                  // … and whether it's the one where all of it goes

    static float sizeOf(int n) { return 2.9f * std::cbrt((float)std::max(n, 1)); }
    // The ball a tick on: its size, its roll
    void tick(float dt);
    // One snake's line in it: `seed` is its own (its uuid); grip 0..1, how far it's been drawn in
    void lay(ChainBody& b, uint64_t seed, float grip, float dt) const;
};
