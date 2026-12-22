#pragma once
// ══════════════════════════════════════════════════════════
// ViperSwarm — many snakes, each its own, going about as one
// ══════════════════════════════════════════════════════════
// (Eddie, 2026-12-22: "each snake should be individual. They should attack as a swarm with one snake taking the head position
// and the rest running after breadcrumbs it places and attacking a player in range. If the head is attacked another will become
// the head. This should effectively be a slithering swarm of snakes, but have a cohesive element to them.")
//
//   the head     goes where the swarm's going, and leaves a breadcrumb every few voxels. In a fight it circles its prey and
//                runs through them, over and over, so the whole stream pours round and over them. At peace it's an NPC like
//                any, and wanders
//   the rest     run after the crumbs, three abreast, each its own way back along them. Whoever has the prey in range and
//                hasn't bitten lately breaks off, springs at them (its own swing: npcs.toml), and falls in again
//   head hit     killed or only struck, the next in line leads, along the same trail
//   lying still  they nest round their head, coiled
//
// Nobody but the head has a brain while it's in one, and in a fight not even that: they see for each other, and go after whoever
// any of them can see. Each is an ordinary body and an ordinary snake (npc/Viper.h), so blades, spells and a server's clients
// need nothing more. Nothing's saved: near each other, they fall in again. Run by Simulation::swarmTick (sim/SimulationSwarm.cpp).
// Not to be taken for the viper ball (npc/ViperBall.h), the same snakes in a knot. (Claude, 2026-12-22)
#include <glm/glm.hpp>
#include <cstdint>
#include <deque>
#include <vector>

struct ViperSwarm {
    static constexpr float CRUMB  = 2.5f;       // voxels between two crumbs
    static constexpr int   CRUMBS = 90;         // … kept
    static constexpr int   ABREAST = 3;
    static constexpr float GATHER = 90.0f;      // one on its own joins a swarm this near
    static constexpr int   MOST   = 32;
    static constexpr float NOTICE = 46.0f;      // any of them sees you from this near it
    static constexpr float RANGE  = 32.0f;      // … breaks off to bite from
    static constexpr float KEEP   = 115.0f;     // … and they keep after you while one is this near and sees you
    static constexpr float FORGET = 8.0f;       // s unseen till they give up
    static constexpr int   LIGHT_CUTS = 3, HEAVY_CUTS = 5;      // one swing of a blade gets through at most
    static constexpr int   BITERS = 5;          // at once
    static constexpr float EVERY  = 0.32f;      // s between two breaking off

    uint64_t head = 0;
    std::vector<uint64_t> line;                 // the rest, the first of them next to lead
    std::deque<glm::vec3> crumbs;               // newest first
    int      peak = 0;                          // the most there have been
    bool     fight = false;
    uint64_t prey = 0;
    glm::vec3 seenAt{ 0.0f };                   // where the prey was last seen
    float    unseen = 0.0f, look = 0.0f, nextBite = 0.0f;
    float    t = 0.0f, side = 1.0f, still = 0.0f;                 // s into circling (or running through), and which way round
    bool     through = false;
    glm::vec3 beyond{ 0.0f };                   // running through: where to, past them
    int      led = 0;                           // how many have led it

    int  size() const { return (int)line.size() + 1; }
    void drop(glm::vec3 at);                    // the head's here: a crumb, if it has gone far enough
    // The place `back` voxels behind the head along its crumbs, `aside` of the way they run (+: to its right)
    glm::vec3 along(glm::vec3 headAt, float back, float aside) const;
    // The k-th in line's place on the trail; and where it lies when they nest
    static float backOf(int k) { return 4.0f + (float)(k / ABREAST) * 7.6f + (float)(k % ABREAST) * 2.4f; }
    static float asideOf(int k) { return (float)((k + 1) % ABREAST - 1) * 5.8f; }
    static glm::vec3 nestOf(int k);
};
