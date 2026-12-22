#pragma once
// ══════════════════════════════════════════════════════════
// Viper — a snake on the land: how its line of bones lies
// ══════════════════════════════════════════════════════════
// (Eddie, 2026-12-22: "I want a ground viper as well. Not a swimming creature. Not as big. A smaller snake that attacks from the
// ground.") The other way round from the serpents (npc/Serpent.h), which move themselves: a viper is an NPC like the
// wolves. Its brain, paths, its place in a fight and its swings (npcs.toml `swings`) move and time a small body as they do
// theirs, and this only lays the line (entity/ChainBody.h) to suit, so the blades meet each bone where it's drawn:
//
//   slithering   its head leads, weaving; every bone behind goes where the head went
//   coiled       still, it winds itself up under its head: low and flat at rest, its head up and swaying once it's seen you
//   striking     in a swing: the head drawn back, mouth open (the warning), thrown at you along the ground, and back
//   dead         it goes limp where it lies
//
// Used for a server's copies too: all it needs is what's sent of any body. (Claude, 2026-12-22)
#include "../entity/ChainBody.h"
#include <deque>
#include <functional>

struct Viper {
    struct In {
        glm::vec3 pos{ 0.0f }, facing{ 0, 0, 1 }, vel{ 0.0f };      // the body's feet, the way it faces
        bool  fighting = false, dead = false, air = false;
        float strike = -1.0f, hitAt = 0.5f, length = 1.0f;          // s into its swing (under 0: none), the blow, the swing's end
        bool  springs = false;                                      // this one takes all of it along (a leap)
        glm::vec3 at{ 0.0f };                                       // what it's striking at
        float reach = 14.0f;                                        // how far its head's thrown at most (vox)
        std::function<float(glm::vec3)> ground;                     // the top of the ground at a point
    };
    float coil = 0.0f;                      // 0 stretched out, 1 wound up
    float tongue = 0.0f;                    // how far out (0..1)
    void tick(ChainBody& b, const In& in, float dt);
    // its line taken over as it lies (out of a ball of them: npc/ViperBall.h)
    void adopt() { begun = true; track.clear(); coil = still = wound = 0.0f; }

private:
    struct Mark { glm::vec3 p; bool down; };        // … and whether it's on the ground yet
    std::deque<Mark> track;                 // where the joint that leads has been (its head, or coiling the root of its neck), newest first
    float swum = 0.0f, still = 0.0f, time = 0.0f, wind = 1.0f, wound = 0.0f, lift = 0.0f;
    glm::vec3 heading{ 0, 0, 1 };           // the way it's going, turned no faster than it can bend
    glm::vec3 root{ 0.0f };                 // the joint its neck rises from, wound up
    glm::vec3 centre{ 0.0f };               // where it wound itself up (it's thrown from there)
    bool  begun = false;
};
