#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

// ══════════════════════════════════════════════════════════
// Will-o'-wisps (Eddie, 2026-12-22: "Will o wisps is good. Let's do that")
// ══════════════════════════════════════════════════════════
// A light by the trail at night. It does nothing to you there. Come near and it drifts off into the dark, keeps a little
// ahead, waits when you fall behind, and goes home if you leave it be. Follow it to its haunt and it turns: its colour
// goes, and echoes of it light up all round you.
//
//   Wait     hangs about its home, off the trail
//   Lead     ahead of whoever came near, to its haunt
//   Turn     a moment of flaring; the echoes light up one after another
//   Fight    they drift round you. One at a time (the group's clock: `next`) flares, then darts straight through you or throws
//            a flame; its move done it hangs there spent, then goes out, and lights again somewhere else round you
//
// Lit, it can be hit; gone out, it can't (Npc::untouchable). A dart is a swing of its type's (npcs.toml `dart`), so a guard
// or a roll meets it like any other: Simulation holds the swing's clock until it reaches somebody. Put out the one that led
// you and the echoes go out with it. Struck by the trail, it turns there.
//
// An echo is the same type with less health, never saved. A server's clients see all this from what every body says of
// itself: in a fight (F_COMBAT: its colour), gone out (F_CROUCH), its swing (it flares), its health (an echo's smaller).
// Run by Simulation::wispTick (sim/SimulationWisp.cpp); npcs.toml `wisp = { … }`. docs/engine/wisps.md
// (Claude, 2026-12-22)

// npcs.toml wisp = { echoes, echo_health, notice, haunt, ring, every }
struct WispDef {
    bool  on = false;
    int   echoes = 3;                 // how many light up with it
    float echoHealth = 0.3f;          // of its own
    float notice = 36.0f;             // vox: this near, it starts away
    float haunt = 300.0f;             // vox: how far off its home it leads
    float ring = 24.0f;               // vox: how far off they drift round you
    float every[2] = { 1.1f, 2.0f };  // s from one's move to the next one's
};

struct Wisp {
    enum class Phase : uint8_t { Wait, Lead, Turn, Fight };
    enum class Act : uint8_t { Drift, Flare, Dart, Throw, Spent, Out };

    static constexpr float AHEAD    = 30.0f;   // vox: how far ahead of you it keeps
    static constexpr float WAITS    = 52.0f;   // … further back than this, it stops for you
    static constexpr float FORGETS  = 120.0f;  // … and this far, it goes home after LOST s
    static constexpr float LOST     = 6.0f;
    static constexpr float TURNING  = 1.3f;    // s
    static constexpr float KEEP     = 130.0f;  // vox from its haunt: gone further, they let you go
    static constexpr float FLARE    = 0.6f;    // s: the warning before a dart
    static constexpr float DART     = 78.0f;   // vox/s
    static constexpr float DART_FOR = 0.85f;   // s at most
    static constexpr float SPENT    = 0.75f;   // s it hangs there after (the moment to hit it)
    static constexpr float DARK     = 0.8f;    // s gone out

    uint64_t  lead = 0;                        // whose echo it is (0: it's the one that leads)
    // the one that leads
    Phase     phase = Phase::Wait;
    float     t = 0.0f;                        // s in it
    uint64_t  prey = 0;
    glm::vec3 haunt{ 0.0f };
    bool      found = false;                   // … somewhere to lead to
    float     lost = 0.0f, next = 0.0f;        // s without anybody; s to the next one's move
    std::vector<uint64_t> echoes;
    int       lit = 0;                         // … how many have lit up so far
    // any of them, fighting
    Act       act = Act::Drift;
    float     actT = 0.0f;
    float     angle = 0.0f, way = 1.0f;        // where on the ring, which way round it goes
    glm::vec3 aim{ 0.0f, 0.0f, 1.0f };
    bool      led() const { return lead == 0; }
};
