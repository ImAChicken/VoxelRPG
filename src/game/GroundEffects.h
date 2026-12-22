#pragma once
// ══════════════════════════════════════════════════════════
// Ground effects as data (data/registry/ground_effects.toml)
// ══════════════════════════════════════════════════════════
// A ground effect is anything left on the ground that does
// something and has a condition for being destroyed: a hammer's
// shockwave running out along the ground, a fire left burning, a
// trap, a spot marked for a lightning strike, a summoning circle
// (docs/engine/ground-effects.md; Eddie, 2026-12-17, first called
// "runes"). It doesn't have to be magic.
//
// A placed one is stateless: which definition, where, which way it
// faces, who left it, when, how strong. Everything it does at any
// moment comes from those and its age (Simulation::GroundEffect).
//
// A definition:
//   shape    circle, ring (growing outward), strip (a line `width` long
//            across its facing, `radius` either side of it), arc
//   grow     from, to (vox), speed (vox/s): its size over its life
//   arc      degrees either side of its facing (180: all round)
//   trigger  front (as a growing ring's edge passes a body), enter (the
//            first body in it, once its telegraph is over), every
//            (everyone in it each `every` s), once
//   touches  enemies, allies, all, none (a look and a shake only); ground_only: not a body in the air
//   effects  damage, poise, knock, react: what it does to a body
//   radius   a circle's size (vox)
//   water    left on the water's top: a ring is a wave, a circle with pull a whirlpool; core: how near its middle it hurts
//   telegraph s it shows before it can act (a `once` acts when it ends)
//   unavoidable  a guard or a roll doesn't save you: only being out of it
//   emit     summon (npcs.toml type) when it acts, on its owner's side: count, plus
//            per_pip for each focus pip the attack that left it spent; life (s),
//            spread (vox round it)
//   ends     grown (a ring at its full size), seconds, triggers (times it acted)
//   look     particles (particles.toml, along a ring's front or a mark's
//            edge), shake (the camera, within shake_reach), color, mark
//            (a ring on the ground through the telegraph), bolt (a bolt
//            from the sky when it acts), act (particles where it acts)
//   persistent  saved with its chunk (else gone when the chunk unloads)
//
// Built so far (docs/engine/ground-effects.md "Built so far"): rings
// that act on their front (the shockwaves), circles that act once
// when their telegraph ends (the lightning strike), circles and strips
// acting every so often or on the first body to enter. The rest of
// the format is read and warned about until it's built.
// Spells' zones are ground effects too (step 2, 2026-12-21): every
// spells.toml spell delivered as an area, a wall or a rune gets one
// made here, `spell:<id>`, its shape and times from the spell, what it
// does the spell's own effects (SpellSystem::apply), who it touches the
// spell's targets. Nothing to write in ground_effects.toml for them.
// (Claude, 2026-12-17)
#include "Combat.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace ground {

enum class Shape : uint8_t { Circle, Ring, Strip, Arc };
enum class Trigger : uint8_t { Front, Enter, Every, Once };
enum class Touches : uint8_t { Enemies, Allies, All, None };

struct Def {
    std::string id;
    Shape   shape = Shape::Ring;
    float   growFrom = 0.0f, growTo = 20.0f, growSpeed = 60.0f;   // vox, vox, vox/s
    float   arc = 180.0f;                // degrees either side of its facing
    Trigger trigger = Trigger::Front;
    Touches touches = Touches::Enemies;
    bool    groundOnly = true;           // a body in the air isn't touched (jump a shockwave)
    float   radius = 6.0f;               // vox: a circle's size; a strip's reach either side of its line
    float   width = 12.0f;               // vox: a strip's length, across its facing
    float   every = 0.5f;                // s between an `every`'s goes
    std::string spell;                   // spells.toml id: what it does is that spell's (a spell's zone, `spell:<id>`)
    float   telegraph = 0.0f;            // s it shows before it can act
    bool    unavoidable = false;         // no guard or roll saves you (combat::shotHit's unavoidable)
    float   frontWidth = 3.0f;           // vox: how deep a ring's front is
    bool    water = false;               // on the water's top (left there): a ring is a wave, meeting swimmers at the surface too (dived under,
                                         // or jumped, it passes); a circle reaches whoever's in the water, down to reach_height
    float   pull = 0.0f;                 // vox/s a circle draws swimmers in with (a whirlpool)
    float   core = 0.0f;                 // > 0: only this near its middle (vox) does it hurt
    float   reachHeight = 4.0f;          // vox above or below where it was left that it still meets feet
    // what it does to each body it reaches (combat::shotHit: a guard facing it takes it, a roll lets it pass)
    float   damage = 0.0f, poise = 0.0f, knock = 0.0f;
    React   react = React::Stumble;
    // when it ends (any one)
    bool    endsGrown = true;            // a ring past its full size
    float   endsSeconds = 0.0f;          // 0: not by time
    int     endsTriggers = 0;            // > 0: when it has acted that many times
    bool    persistent = false;          // saved with its chunk (not built yet: step 1 has only short-lived ones)
    // what it brings into the world when it acts (a circle's once): summons on its owner's side
    std::string emitSummon;
    int     emitCount = 0, emitPerPip = 0;
    float   emitLife = 30.0f, emitSpread = 6.0f;
    // how it looks
    std::string particles;               // particles.toml emitter thrown up along a ring's front
    float   shake = 0.0f, shakeReach = 90.0f;   // the camera's shake when it acts (a ring: when it's left), and how near you must be
    glm::vec3 color{ 1.0f };             // the mark's and the bolt's
    bool    mark = false;                // a ring on the ground through its telegraph, closing in as it runs out
    bool    bolt = false;                // a bolt from the sky when it acts
    bool    pillar = false;              // a pillar of fire out of the ground when it acts
    std::string actParticles;            // particles.toml emitter where it acts
    bool    built = true;                // false: uses parts not built yet (it's read, but never placed)
};

class Registry {
public:
    // (the spells' zones are added from gSpells: load spells.toml first)
    bool load(const char* path = "data/registry/ground_effects.toml");
    // the id of a spell's zone (an area, wall or rune spell)
    static std::string spellId(const std::string& spell) { return "spell:" + spell; }
    static constexpr float RUNE_ARM = 0.6f;      // s before a rune can go off
    const Def* find(const std::string& id) const {
        auto it = byId.find(id);
        return it == byId.end() ? nullptr : &list[it->second];
    }
    int indexOf(const std::string& id) const { auto it = byId.find(id); return it == byId.end() ? -1 : (int)it->second; }
    const Def* at(int i) const { return i >= 0 && i < (int)list.size() ? &list[(size_t)i] : nullptr; }
    size_t size() const { return list.size(); }
private:
    std::vector<Def> list;
    std::unordered_map<std::string, size_t> byId;
};

const char* shapeName(Shape s);
const char* triggerName(Trigger t);

} // namespace ground

inline ground::Registry gGroundEffects;
