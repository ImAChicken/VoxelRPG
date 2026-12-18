#pragma once
// ══════════════════════════════════════════════════════════
// Spells as data (data/registry/spells.toml)
// ══════════════════════════════════════════════════════════
// A spell is put together from parts (ROADMAP "Spells"):
//   delivery  how it reaches what it touches: self, touch, cone,
//             projectile, beam, area, wall, rune, summon, ground (leaves
//             a ground effect where it aims: ground_effects.toml `ground`)
//   use       how the button works: tap, cast, charge, channel, toggle
//   when      where it can be cast: ground, air, sprinting, grappling,
//             rolling
//   shape     range, radius, width, arc, duration, count, speed …
//   effects   what it does to each body it reaches: damage (a type
//             against resistances), push / pull, poise, a status
//             (burn, slow, freeze, poison, silence, haste), heal, ward,
//             place (a structure, like the ice), blink, light
//   triggers  on_hit / on_expire start another spell where it happened
//             (spells chain); 'every' repeats an area, a beam, an aura
//   look      colour and particles (particles.toml), the cast pose
//             (anim_map.toml [casts]), one or two hands, tags
//   cost      mana (a player's: Human::mana; NPCs cast free), stamina (none unless given), cooldown, drain (mana a second)
// The effects are C++ written once (sim/SpellSystem.h); a new spell
// is a new entry here, no code. Each spell gets an attack of its own
// (AttackDef, id "spell:<id>") for the cast's timing, stamina,
// charge and animation, so it plays like any other attack.
// Spellbooks (items.toml spell = "<id>") cast it; a combat slot holds
// the book for now (a spell id later, from a skill tree).
// (Claude, 2026-11-25, ROADMAP "Then: spell groundwork")
#include "Combat.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace spell {

enum class Delivery : uint8_t { Self, Touch, Cone, Projectile, Beam, Area, Wall, Rune, Summon, Ground };
enum class Use : uint8_t { Tap, Cast, Charge, Channel, Toggle };
enum class EffectKind : uint8_t { Damage, Push, Poise, Status, Heal, Ward, Place, Blink, Light };
enum class Status : uint8_t { None, Burn, Slow, Freeze, Poison, Silence, Haste, Regen, Vigor, COUNT };
// (Regen: amount health a second; Vigor: stamina comes back 1 + amount times as fast. Food gives them: game/Farms.h)
// who its effects reach
enum class Targets : uint8_t { Enemies, Allies, All, Self };

// where it can be cast (when = [...])
constexpr uint8_t WHEN_GROUND = 1, WHEN_AIR = 2, WHEN_SPRINT = 4, WHEN_GRAPPLE = 8, WHEN_ROLL = 16;

// damage types (schools, and plain): resistances are per type
enum class Element : uint8_t { Physical, Fire, Frost, Shock, Arcane, Wind, Nature, COUNT };
Element elementFrom(const std::string& s);
inline const char* elementName(Element e) {
    static const char* N[] = { "physical", "fire", "frost", "shock", "arcane", "wind", "nature" };
    return N[(int)e < (int)Element::COUNT ? (int)e : 0];
}
Status statusFrom(const std::string& s);
inline const char* statusName(Status s) {
    static const char* N[] = { "none", "burn", "slow", "freeze", "poison", "silence", "haste", "regen", "vigor" };
    return N[(int)s < (int)Status::COUNT ? (int)s : 0];
}

// One thing a spell does to a body it reaches
struct Effect {
    EffectKind kind = EffectKind::Damage;
    float amount = 0.0f;           // damage, push speed (vox/s; < 0 pulls), poise, heal, ward, blink distance, a status's strength
    float time = 0.0f;             // s: a status, a ward, a light
    float lift = 0.2f;             // push: share of it that goes up
    float falloff = 1.0f;          // cone / area: what's left at the edge (1: no falloff)
    bool  knockdown = false;       // poise: a poise break knocks down
    Element element = Element::Physical;   // damage
    Status status = Status::None;
    std::string place;             // place: a structure (structures.toml), set down where it lands
};

struct Look {
    glm::vec3 color{ 1.0f };       // the projectile, the beam, the area's glow
    std::string cast, trail, hit, tick;   // particles.toml emitters (default: spell_<school>_cast / _trail / _hit / _tick)
    float light = 0.0f;            // > 0: it glows (a projectile's size of light)
};

struct Def {
    std::string id, name, school = "arcane";
    Delivery delivery = Delivery::Projectile;
    Use use = Use::Cast;
    uint8_t when = WHEN_GROUND | WHEN_AIR;
    int hands = 1;
    std::string anim = "push";     // a cast pose (anim_map.toml [casts])
    std::vector<std::string> tags;
    Targets targets = Targets::Enemies;
    // cost
    float mana = 15.0f, stamina = 0.0f, cooldown = 0.0f;
    float castTime = 0.35f, recover = 0.35f;   // s: the wind-up, the time after
    float drain = 0.0f;            // mana a second (channel, toggle); an NPC's: stamina
    // charge: held up to this long, a full one × chargePower
    float chargeTime = 1.0f, chargePower = 2.0f;
    // shape
    float range = 40.0f;           // vox: how far it reaches (a projectile: flies; a wall / area / rune: how far out it goes)
    float radius = 6.0f;           // vox: an area, a rune's trigger, an aura, a projectile's splash on its body
    float width = 12.0f, height = 6.0f;   // a wall
    float arc = 45.0f;             // degrees either side: a cone, a touch
    float duration = 0.0f;         // s: an area, a wall, a rune, a summon, a channel's longest
    float every = 0.5f;            // s between an area's / aura's / channel's ticks
    float speed = 60.0f, gravity = 0.0f;   // a projectile
    float homing = 0.0f;           // degrees a second it turns toward an enemy ahead
    int   count = 1;               // projectiles (a fan), summons
    float spread = 12.0f;          // degrees between a fan's projectiles
    int   bounces = 0, pierce = 0; // a projectile: off walls, through bodies
    float assist = 12.0f;          // degrees: turns toward an enemy this close to its line
    bool  atSelf = false;          // an area: round the caster, not out where it aims
    // what it does, and what it starts
    std::vector<Effect> effects;
    std::string onHit, onExpire;   // spells cast where it hits / where it ends
    std::string summon;            // npcs.toml type it calls up (count of them)
    std::string ground;            // delivery ground: the ground effect it leaves (ground_effects.toml)
    // its cast's follow-ups (movesets.toml attacks): a light or heavy pressed during it chains on
    // from combo_from (s into the cast; < 0: none), as in an attack's combo
    std::string nextLight, nextHeavy;
    float comboFrom = -1.0f;
    std::string place;             // a wall: the structure set across the way (effect kind, with its lifetime)
    Look look;

    const AttackDef* attack = nullptr;   // its cast (filled at load)
    int index = -1;                // in the registry (events carry it)

    bool has(const std::string& tag) const { return std::find(tags.begin(), tags.end(), tag) != tags.end(); }
    // Can it be cast in this situation (one WHEN_ bit: the body's
    // main one, grappling > rolling > air > sprinting > ground)? A
    // spell for the ground can be cast from a sprint (the sprint ends)
    bool castable(uint8_t situation) const {
        if (situation == WHEN_SPRINT) return (when & (WHEN_SPRINT | WHEN_GROUND)) != 0;
        return (when & situation) != 0;
    }
};

Delivery deliveryFrom(const std::string& s, bool& ok);
inline const char* deliveryName(Delivery d) {
    static const char* N[] = { "self", "touch", "cone", "projectile", "beam", "area", "wall", "rune", "summon", "ground" };
    return N[(int)d];
}
Use useFrom(const std::string& s, bool& ok);
inline const char* useName(Use u) {
    static const char* N[] = { "tap", "cast", "charge", "channel", "toggle" };
    return N[(int)u];
}

class Registry {
public:
    static constexpr const char* PATH = "data/registry/spells.toml";

    bool load(const char* path = PATH);

    const Def* find(const std::string& id) const {
        auto it = byId.find(id);
        return it == byId.end() ? nullptr : it->second;
    }
    const Def* at(int index) const { return index >= 0 && index < (int)list.size() ? list[(size_t)index].get() : nullptr; }
    // the spell an attack casts (its AttackDef::spell), if any
    const Def* of(const AttackDef& a) const { return a.spell.empty() ? nullptr : find(a.spell); }
    const AttackDef* attack(const std::string& id) const { const Def* d = find(id); return d ? d->attack : nullptr; }
    const std::vector<std::unique_ptr<Def>>& all() const { return list; }
    size_t size() const { return list.size(); }

private:
    std::vector<std::unique_ptr<Def>> list;
    std::vector<std::unique_ptr<AttackDef>> attacks;
    std::vector<std::unique_ptr<Def>> retiredDefs;
    std::vector<std::unique_ptr<AttackDef>> retiredAtks;
    std::unordered_map<std::string, Def*> byId;
};

} // namespace spell

inline spell::Registry gSpells;
