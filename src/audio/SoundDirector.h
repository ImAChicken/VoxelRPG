#pragma once
#include "AudioEngine.h"
#include "../game/WorldActions.h"
#include "../game/ItemRegistry.h"
#include "../npc/NpcManager.h"
#include "../sim/Simulation.h"
#include "../render/Wind.h"
#include <glm/glm.hpp>
#include <cmath>
#include <functional>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// SoundDirector — what the world sounds like, each frame
// ══════════════════════════════════════════════════════════
// Watches the bodies and the events and plays the sounds, each from
// where it happens (audio/AudioEngine.h places and muffles them):
//
//   footsteps   every stride a body takes on the ground, by what's
//               under the foot (and the grass it walks through);
//               quieter crouched, louder sprinting. A slime squelches
//               where it lands
//   landings    a jump or fall coming down, harder the faster
//   water       a body falling in, a stroke, wading, the head going under
//               and coming up; the sea serpent breaking the surface; with
//               the ears under, a low bed and all else dull (inWater, serpent)
//   swings      a blade cutting the air as its hit window opens; a
//               spell's whoosh as it leaves the hand
//   spells      as one's cast, where it lands, and while it's held (a beam):
//               its own sound, else its school's
//   hits        a thump where a blow lands; a guard clanks or knocks
//               (a shield is wood, a blade is metal)
//   the world   blocks breaking and going down, doors, chops, blasts,
//               from the voxel (onRequest: the player's own edits)
//   barks       NPCs speak short lines in their own voices (npcs.toml
//               voice / barks): spot, hurt, die, greet, idle. From the
//               mouth, no box; the face's mouth moves with it
//   the wind    a bed of wind, louder on open high ground, quiet in
//               a forest, a valley or indoors (the baked sky light)
//
// Voices come from npcs.toml (a type's voice, a little different for
// each NPC) or, for people without one and for players, their look's
// own voice (the character creator's Voice tab).
namespace sound {

class SoundDirector {
public:
    // A spoken line from a body (it follows them; their mouth moves)
    void say(uint64_t who, const Voice& v, const std::string& line, glm::vec3 at);
    // The character creator's test line: not in the world (a menu),
    // but following PREVIEW so the preview's face moves with it
    static constexpr uint64_t PREVIEW = ~0ull;
    void sayPreview(const Voice& v, const std::string& line) {
        PlayDesc d;
        d.inWorld = false;
        d.follow = PREVIEW;
        gAudio.speak(gLines.get(v, line), d);
    }

    Voice voiceOf(const Npc& n) const {
        if (n.type && n.type->hasVoice) return n.type->voice.varied((uint32_t)(n.uuid * 2654435761u), n.type->voiceVary);
        return n.appearance.voice;
    }
    // Where a body's voice comes from
    static glm::vec3 mouthOf(const Human& h) {
        if (h.noRagdoll) return h.position + glm::vec3(0.0f, h.height * 0.6f, 0.0f);    // a blob: its middle
        return h.position + glm::vec3(0.0f, h.eyeHeight - 1.6f, 0.0f) + h.facing * 1.2f;
    }

    // An NPC says one of its type's lines for 'when' (spot, hurt, die,
    // greet, idle), not too often
    void bark(const Npc& n, const std::string& when, float chance = 1.0f);

    // The player's own edits (PlayerInteraction::onRequest): typeBefore
    // is what was at q.pos before it happened
    void onRequest(const WorldRequest& q, uint16_t typeBefore, uint16_t placed);

    // Each frame. blockAt: the world (for what's underfoot). exposure:
    // 0 .. 1 how open to the sky the ears are (the wind bed)
    void frame(float dt, Simulation& sim, NpcManager& npcs, const Player& self, const std::vector<SimEvent>& events,
               const std::function<uint16_t(int, int, int)>& blockAt, float exposure, double seconds, glm::vec4 coast = glm::vec4(0),
               bool earsUnder = false);

    // Where a voice is now (AudioEngine::update's 'where')
    bool where(uint64_t who, glm::vec3& at, Simulation& sim) const {
        if (who == PREVIEW) { at = glm::vec3(0.0f); return true; }
        if (const Human* h = sim.find(who)) { at = mouthOf(*h); return true; }
        return false;
    }

private:
    struct Body {
        bool  grounded = true;
        float fall = 0.0f;
        float stride = 0.0f;
        float attackT = -1.0f;
        float lastBark = -100.0f, lastSpot = -100.0f, nextIdle = 0.0f;
        bool  phased = false, shaken = false;                 // a boss's second phase: its roar, once
        float seen = 0.0f;
        std::string state;
        // in water
        bool  wet = false, under = false, met = false;       // met: seen before (nobody splashes for coming into view)
        float stroke = 0.0f, tread = 0.0f, lastPlunge = -100.0f;
        uint32_t channel = 0; float channelGain = 0.0f; std::string channelOf;      // a spell held on: its loop
        std::vector<uint8_t> over;                           // a chain body: its joints over the water
    };
    void inWater(const Human& h, Body& b, float dt, bool person, bool heard);
    void serpent(const Npc& n, Body& b, float dt);
    void viper(const Npc& n, Body& b, float dt, float speed);
    void wisp(const Npc& n, Body& b, float dt);
    void spell(const SimEvent& e, const Player& self);
    void channel(const Human& h, Body& b, float dt, bool heard);
    // a spell's recording for this: its own by id, else its school's; "" none
    std::string spellSet(sfx::Kind k, const spell::Def& s, const std::string& after = std::string()) const;
    std::unordered_map<int, float> spellAt;                  // (when each spell last sounded, landing: a fan of sparks is one)
    std::unordered_map<uint64_t, Body> bodies;
    float clock = 0.0f;
    uint32_t coastId[4]{};
    float coastGain[4]{};
    uint32_t underId = 0;
    float underGain = 0.0f;
    uint32_t windId = 0;
    float windGain = 0.0f;
    std::mt19937 rng{ 1234567u };
    float unit() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }

    // What's under the feet: the block below, or the one under that
    static std::string underfoot(const Human& h, const std::function<uint16_t(int, int, int)>& blockAt);
};

inline SoundDirector gSounds;

} // namespace sound
