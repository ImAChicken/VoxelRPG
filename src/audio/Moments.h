#pragma once
#include "AudioEngine.h"
#include "../sim/Atv.h"
#include "../ui/NavCue.h"
#include "../world/Corruption.h"
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// Moments — the sounds that aren't a body's or a block's
// ══════════════════════════════════════════════════════════
// SoundDirector plays what bodies and edits do. This plays the rest
// (Eddie, 2026-12-22: "Anything else with missing sounds"):
//
//   the menus       a move, a click, a way back, a slider, a choice
//                   (ui/PadNav.h says which, mouse or pad), opening
//                   and closing; coins changing hands
//   finds           picking something up, more of a sound the rarer
//   the ATVs        each one ridden has an engine: it revs with its
//                   speed through four gears, and in the air
//   the golden pole touched, the red spreading, the wall of mist
//                   rising, crossing over, the pocket's own rumble,
//                   the boss's fall; home again the red fading out,
//                   and the lake lighting up
//
// It watches states and plays on a change, so one player's world and
// a server's (whose state arrives in pieces) sound the same. Which
// recordings: data/audio/sounds.toml [ui.*], [cue.*], [engine.*];
// the pole's are made in code (audio/Sfx.h Omen, Rumble, Mist, Shimmer).
namespace sound {

class Moments {
public:
    // On you, not in the world
    void ui(const char* cue, float gain = 1.0f, float pitch = 1.0f);
    // From a place in it
    uint32_t cue(const char* name, glm::vec3 at, float gain = 1.0f, float pitch = 1.0f);

    // Light arriving somewhere (the Spectral ATV called up); something heavy coming apart
    void light(glm::vec3 at, float gain = 1.0f, float pitch = 1.0f) { make(sfx::Kind::Shimmer, at, false, gain, pitch); }
    void wreck(glm::vec3 at) {
        PlayDesc d; d.pos = at;
        if (gAudio.ok()) { gAudio.play(gSfx.get(sfx::Kind::Blast, "stone", n++, 0.8f), d); gAudio.play(gSfx.get(sfx::Kind::Block, "metal", n++, 2.0f), d); }
    }

    // Each frame. did: what the menus' stand-in mouse did (gNav.takeCue); menu: one's up; chest: it's a chest's
    void menus(float dt, NavCue did, const std::string& label, bool menu, bool chest);
    // Coins carried now, while at a counter (-1: not at one)
    void coins(int now);
    void pickup(int rarity);

    void atvs(float dt, const std::vector<std::unique_ptr<Atv>>& all, glm::vec3 ear);

    // Where the golden pole's story is, as main.cpp draws it. blood: how red its ground turns (0: the fountain, a gentler
    // thing). fading: home from it, 1 .. 0 as the red goes. lake: the one that turns to light (its middle x, z, how far
    // across, its water), size 0 none
    struct Pole { std::string world; const corruption::State* state = nullptr; float blood = 1.0f, fading = 0.0f; glm::vec4 lake{ 0.0f }; glm::vec3 you{ 0.0f }; };
    void pole(float dt, const Pole& p);

    void stopLoops();                       // back at the main menu

private:
    struct Engine { uint32_t id = 0; float rev = 0.0f, gain = 0.0f, speed = 0.0f, air = 0.0f; glm::vec3 last{ 0.0f }; bool on = false, seen = false; };
    std::unordered_map<uint32_t, Engine> engines;
    float clock = 0.0f, lastBack = -9.0f, lastPick = -9.0f, lastMove = -9.0f, opened = -9.0f;
    bool  wasMenu = false, wasChest = false;
    int   lastCoins = -1;
    uint32_t n = 1;
    std::string world;
    corruption::Phase phase = corruption::Phase::None;
    bool  pocket = false, known = false;
    float ring = 0.0f, lastFade = 0.0f, rumbleGain = 0.0f;
    uint32_t rumble = 0;
    void make(sfx::Kind k, glm::vec3 at, bool here, float gain, float pitch = 1.0f);
};
inline Moments gMoments;

} // namespace sound
