#pragma once
#include "Wisp.h"
#include "../game/Spells.h"
#include "../audio/Voice.h"
#include "../character/Appearance.h"
#include "../character/MonsterAnim.h"
#include "../entity/ChainBody.h"
#include <toml++/toml.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// NpcTypes — kinds of NPC (data/registry/npcs.toml) and how
// they look (data/characters/presets.toml)
// ══════════════════════════════════════════════════════════
// Everything about an NPC that isn't code: faction, look,
// weapon, toughness, senses, territory, which brain states it
// may use and how it fights. See npcs.toml for each field.

// Places around a target in a fight (npc/Encounter.h)
enum class Slot : uint8_t { Front, FrontLeft, FrontRight, Left, Right, RearLeft, RearRight, RearFlank, Ring, Count };
Slot slotFromName(const std::string& n);
inline const char* slotName(Slot s) {
    static const char* N[] = { "front", "front_left", "front_right", "left", "right", "rear_left", "rear_right", "rear_flank", "ring", "?" };
    return N[(int)s];
}

// The rune glyphs (npcs.toml body.rune), painted on a rune model's forehead
// canvas (tools/import_monster.py --runes; render/CharacterRenderer.h
// monBody): 7 x 7, a row each, top (toward the back of the head) first,
// bit i = column i from the left
inline const char* const RUNE_NAMES[] = { "fire", "frost", "storm", "nature" };
inline constexpr int RUNE_COUNT = 4;
namespace runeglyph {
constexpr uint8_t row(const char* r) { uint8_t b = 0; for (int i = 0; i < 7; i++) if (r[i] == '#') b |= uint8_t(1u << i); return b; }
}
inline constexpr uint8_t RUNE_GLYPHS[RUNE_COUNT][7] = {
    { runeglyph::row("...#..."), runeglyph::row("..###.."), runeglyph::row("..#.#.."), runeglyph::row(".##.##."),
      runeglyph::row(".#...#."), runeglyph::row("##.#.##"), runeglyph::row("#######") },   // fire: a flame
    { runeglyph::row("#..#..#"), runeglyph::row(".#.#.#."), runeglyph::row("..###.."), runeglyph::row("#######"),
      runeglyph::row("..###.."), runeglyph::row(".#.#.#."), runeglyph::row("#..#..#") },   // frost: a snowflake
    { runeglyph::row("....##."), runeglyph::row("...##.."), runeglyph::row("..##..."), runeglyph::row(".#####."),
      runeglyph::row("...##.."), runeglyph::row("..##..."), runeglyph::row(".##....") },   // storm: a bolt
    { runeglyph::row("...#..."), runeglyph::row("..###.."), runeglyph::row(".##.##."), runeglyph::row(".#.#.#."),
      runeglyph::row(".##.##."), runeglyph::row("..###.."), runeglyph::row("...#...") },   // nature: a leaf
};
// Which way a target's hunters (style "hunt") run round it: +1 / -1,
// from its id (npc/Encounters.h huntSpot, npc/States.h)
inline float huntWay(uint64_t target) { return (target & 1) ? 1.0f : -1.0f; }

inline int runeIndex(const std::string& s) {
    for (int i = 0; i < RUNE_COUNT; i++) if (s == RUNE_NAMES[i]) return i;
    return -1;
}

struct NpcType {
    std::string id, name;
    std::string faction;
    std::string look;
    std::string animSet;               // anim_map.toml [sets.<name>]: its own walk, run, idle … (a zombie's); "" the shared clips
    std::string weapon;
    std::string offhand;               // left hand: a shield (items.toml shield = …) it guards with
    // A second weapon it switches to when an enemy is on top of it
    // (an archer's dagger: style "ranged")
    std::string sidearm;
    // How it sounds (audio/Voice.h): npcs.toml voice = { … }. Each NPC
    // of the type a little different (voice_vary). None given: a person
    // uses their look's voice. barks: short lines it says on its own —
    // spot (it sees an enemy), hurt, die, greet (talked to), idle
    bool  hasVoice = false;
    Voice voice;
    float voiceVary = 0.08f;
    std::map<std::string, std::vector<std::string>> barks;
    const std::vector<std::string>* barksFor(const std::string& when) const {
        auto it = barks.find(when);
        return it == barks.end() || it->second.empty() ? nullptr : &it->second;
    }
    float health = 100.0f, poise = 35.0f;
    int   armor = 0;                   // reactions it shrugs off: 0 none, 1 flinches, 2 stumbles too, 3 launches too (game/Combat.h React)
    float climb = 1.0f;                // how much slopes slow it (0: not at all; Human::climb)
    std::vector<std::string> states;
    std::string start;
    bool  wander = false;
    float wanderRadius = 16.0f;
    float territoryRadius = 0.0f;      // 0: none
    float leash = 0.0f;                // 0: no limit
    int   patrolPoints = 0;
    float sightRange = 60.0f, sightFov = 140.0f;
    float hearing = 1.0f;
    float alertMin = 0.6f, alertMax = 1.2f;
    float cryRange = 0.0f, cryCooldown = 20.0f;   // cryRange 0: no battle cry
    std::vector<Slot> slots;
    float aggression = 0.7f;
    // how quick it is in a fight (npc/States.h Combat): the wind-up it
    // must see before it can answer an attack (s), the odds it does
    // (rolls away or guards), and how fast it turns to follow (deg/s)
    float reaction = 0.3f, readChance = 0.6f, turnSpeed = 540.0f;
    // how it fights in a group (npc/Encounters.h): style sets the
    // rest unless npcs.toml says otherwise
    //   duelist  one attacks at a time, a pause between turns, the
    //            rest stand back watching (bandits, guards)
    //   pack     two at a time, quick turns (wolves)
    //   horde    many at once, no turns, pressing in close (undead)
    //   ranged   keeps its distance and shoots (a bow); backs off from
    //            anyone too close, and with its back to a wall (or
    //            caught very close) fights with its sidearm
    //   caster   keeps its distance like ranged and casts its spells (casts),
    //            one that suits by chance; caught close, its weapon
    std::string style = "duelist";
    // How it handles its weapon (fight = { … }; Eddie, 2026-12-22: the bandits' seven). As a sword's, unless it says
    struct Fight {
        float reach = 13.0f;                 // vox: close enough to swing
        float heavy = 0.25f;                 // how often it opens with a heavy
        float hold = 0.0f;                   // s it holds a heavy that charges (the telegraph; 0: lets go at once)
        int   combo = 1;                     // presses after the first, at most …
        float comboChance = 0.5f;            // … and how often it goes on at all
        float finish = 0.0f;                 // how often the last of them's a heavy
        float roll = 0.5f;                   // of the attacks it answers, how many it rolls from (the rest it guards)
        float guard = 0.0f;                  // how much of its waiting it spends behind its guard, closing in too
        float slip = 0.0f;                   // how often it rolls away once its attack's done
        float rushMin = 0.0f, rushMax = 0.0f, rush = 0.0f;   // from this far off, how often its turn's a run in and its running attack (movesets.toml run_heavy)
    } fightWith;
    bool  leader = false;                    // killed, those with it lose their nerve a while (npc/States.h Combat::shaken)
    // ranged: the distance it shoots from (vox), how long it holds
    // the draw (s: the telegraph; a full draw is about 1.5) and the
    // pause between shots
    float rangeMin = 22.0f, rangeMax = 70.0f;
    // A boss (boss = true: a health bar while you fight it; style
    // "boss" picks its moves by distance): below 'phase' of its health
    // its second phase (phase_speed × its attack speed; the arena's
    // phase-two coffins open: dungeon/Run.h)
    bool  boss = false;
    float phase = 0.5f, phaseSpeed = 1.25f;
    float phaseThree=0, phaseThreeSpeed=1, stamina=100, openingRoar=0;
    bool openingHeavy=false;
    std::string stormStrike,stormRain;
    float stormWindup=1.f,stormInterval=.5f;
    int stormCount=8;
    float drawMin = 0.8f, drawMax = 1.5f;
    float shotGapMin = 0.8f, shotGapMax = 1.8f;
    int   attackers = 1;                     // how many of its style attack one target at once
    float gapMin = 0.8f, gapMax = 1.5f;      // s after an attack ends before the next may start
    float engageDist = 9.0f, holdDist = 24.0f;   // vox from the target: attacking, waiting a turn
    // style "hunt" (the wolves): the pack runs a ring round its prey,
    // holdDist out, spaced evenly and going round together at this many
    // rad/s (hunt_orbit), one darting in at a time, then back out to the
    // ring (npc/Encounters.h huntSpot, npc/States.h)
    bool  hunt = false;
    float huntOrbit = 0.45f;
    bool  menuProtected = false;
    float healsAfter = 0.0f;           // > 0: back to full health after this long unhurt
    bool  tracks = false;              // follows a trail of breadcrumbs past where it lost you
    float xp = -1.0f;                  // XP for killing it (< 0: health / 4)
    int   pack = 0;                    // slots it carries (0: none; game/Container.h)
    // prize = [{ item, count }]: what it leaves where it falls, floating (data/registry/drops.toml
    // treasure): a boss's reward, once, whoever killed it (Simulation::prizes)
    struct Prize { std::string item; int count = 1; };
    std::vector<Prize> prize;
    // coins = [6, 10]: that many, by chance, scattered where it falls (drops.toml `coins`; a boss's float, as its prize does)
    int coinsLeast = 0, coinsMost = 0;
    std::string loot;                  // loot table its pack is rolled from when first searched
    std::string trader;                // traders.toml id: talking to it opens that trade menu (a shopkeeper: the fisherman)
    std::vector<std::string> wear;     // worn items shown on it (items.toml: gear)

    // ── Its body (body = { … }; left out: a person) ───────
    std::string shape = "human";       // "human", or "slime": a hopping blob (no skeleton)
    float bodyHeight = 0.0f;           // vox (0: a person's)
    float bodyWidth = 0.0f;            // vox across, for hits and drawing (0: a person's)
    float hitHeight = 0.0f;            // vox: how tall its hit box is (0: its height)
    float bodyKg = 0.0f;               // its weight (0: from its look)
    float accel = 0.0f;               // body.accel: vox/s² along the ground (0: a person's, at once)
    glm::vec3 color{ 0.4f, 0.8f, 0.4f };
    // drawn as a model with its own skeleton and clips instead of the
    // shape (data/models/monsters/<model>.vmon; character/MonsterModel.h)
    std::string model;
    MonsterClipNames clips;            // body.clips = { idle, walk, run, jump, attack, attack2, hit, death, walk_speed, run_speed }
    // body.rune = "fire" (RUNE_NAMES), rune_color = [r, g, b]: the glyph shown on
    // its forehead (a model made with tools/import_monster.py --runes carries all
    // of them; the rest are hidden), glowing faintly in that colour, its eyes
    // lighting up in it as it casts (render/CharacterRenderer.h monBody)
    int rune = -1;
    glm::vec3 lights{ 0.0f };          // body.lights: the colour its own lights shine in at night (the moon serpent's; none: 0)
    glm::vec3 runeColor{ 1.0f, 0.5f, 0.2f };
    // where on its model the glyph is painted (rest pose, model units; the
    // same as the model was made with: import_monster.py --rune-at,
    // --rune-axes, --rune-cell). Defaults: the wolf's forehead
    glm::vec3 runeAt{ 0.0f, 2.47f, 1.95f }, runeRight{ 1, 0, 0 }, runeUp{ 0.0f, 0.2240f, -0.9746f };
    float runeCell = 0.05f;
    // spawn_pack = { size = [min, max], with = { wolf = 3, wolf_blade = 1 },
    // rest = { wolf_rune_fire = 1, … } }: the pack the spawnpack command
    // makes of it (npc/NpcManager.h spawnPack): always the ones in 'with'
    // (the one it has fewest of leads, in the middle), the rest up to the size picked
    // by weight from 'rest'. No 'with': it and the rest
    int packMin = 0, packMax = 0;
    std::vector<std::pair<std::string, int>>   packWith;
    std::vector<std::pair<std::string, float>> packNpcs;   // ('rest')
    // ── Hopping (hop = { … }; physics/VoxelPhysics.h hopTick)
    bool  hops = false;
    float hopEvery = 0.45f, hopSpeed = 18.0f, hopHeight = 3.0f, hopClimb = 9.0f;
    float lungeSpeed = 15.0f, lungeHeight = 5.0f;
    // ── Contact damage (contact = { … }; Simulation::contactDamage):
    // whatever not on its side it touches is hurt, once every 'every' s
    float contactDamage = 0.0f, contactPoise = 0.0f, contactKnock = 0.0f, contactEvery = 0.8f;
    float lungeRange = 0.0f;           // vox: how far its lunge carries (worked out at load)
    // ── Swings (swings = [ { … } ]; Simulation::swingTick): a body
    // with no weapon of its own (a monster model) still swings: one
    // of these, picked by weight, played as its clip; at hit_at (s into
    // the clip) everything in front of it within reach and the arc is
    // hit once. speed: how fast the clip plays (under 1: a slower,
    // easier to read wind-up). A guard raised toward it blocks.
    struct Swing {
        std::string clip;
        float damage = 20.0f, poise = 30.0f, knock = 18.0f;
        float reach = 10.0f, arc = 70.0f;          // vox from its middle; degrees either side of where it faces
        float hitAt = 0.33f, length = 0.87f, speed = 1.0f, weight = 1.0f;
        bool  knockdown = false;
        spell::Status status = spell::Status::None; // left on whoever its blow lands on (a viper's poison): status = { status, amount, time }
        float statusAmount = 0.0f, statusTime = 3.0f;
        int  least = 0, most = 999;                // how many must be knotted with it (npc/ViperBall.h; one alone: 0)
        std::string spell;                         // a spell cast at hit_at instead of a blow (spells.toml)
        // range = [min, max]: how far the target may be for this swing to be
        // picked (default [0, reach]); a swing whose min is over 0 is a gap
        // closer, picked from out of reach (a pounce, a dash)
        float rangeMin = 0.0f, rangeMax = -1.0f;
        // leap = { at, speed, lift, aim }: at 'at' s into the clip it springs:
        // 'speed' vox/s along the way it faces (under 0: back), 'lift' up; aim
        // (default true for a forward leap): no faster than lands it at the target
        float leapAt = -1.0f, leapSpeed = 0.0f, leapLift = 0.0f;
        bool  leapAim = true;
        bool  hits = true;                         // hit_at < 0: a move with no blow (a hop back)
        // leap.slam: vox/s it's driven down at the top of its leap; land = true: the
        // blow falls as it lands (its clock waits at hit_at until then)
        float leapSlam = 0.0f;
        bool  land = false;
        float track = 99.0f;                       // s it keeps turning to its target; then its way is set
        std::string ground;                        // a ground effect left at the blow (ground_effects.toml), ground_at vox ahead
        float groundAt = 0.0f;
        std::string id, next;                      // next: the swing it may go on into at next_at s, with next_chance
        float nextAt = -1.0f, nextChance = 0.5f;
        float below = 1.0f;                        // only once its health is under this share
        float every = 0.0f;                        // s before it may be picked again
        bool  opening = false;                     // what it does first in a fight (a roar); never picked after
        std::vector<MonsterKey> poses;             // posed by hand (character/MonsterAnim.h); else 'clip' runs
        float maxRange() const { return rangeMax >= 0.0f ? rangeMax : reach; }
    };
    std::vector<Swing> swings;
    // ── Spells (casts = [ { spell, range = [min, max], every } ]):
    // in a fight it casts one now and then, when the target's that far
    // (npc/States.h); resist = { fire = 0.5 }: less of that damage type
    struct Cast { std::string spell; float rangeMin = 0.0f, rangeMax = 60.0f, every = 4.0f; };
    std::vector<Cast> casts;
    float resist[(int)spell::Element::COUNT] = {};
    // ── Flying (fly = { … }; VoxelPhysics::flierTick, npc/States.h
    // flyerFight): no gravity, it goes where it likes at 'speed' (vox/s;
    // 'fast' darting in), keeping 'hover' vox over the ground when it
    // wanders and about that over its target when it fights.
    // grapple_point = [x, y, z]: where on it a grapple can catch (vox
    // from its feet, x forward), to swing from it (game/Grapple.h)
    bool  flies = false;
    float flySpeed = 20.0f, flyFast = 42.0f, hover = 18.0f;
    bool  grapplePoint = false;
    glm::vec3 grappleAt{ 0.0f };

    // chain = { … }: its body is a line of bones, each its own hit box and share of the damage (entity/ChainBody.h),
    // moved by npc/Serpent.h: it lives in water
    ChainDef chain;
    WispDef  wisp;                     // a will-o'-wisp (wisp = { … }; npc/Wisp.h)

    bool person() const { return shape == "human"; }

    bool has(const std::string& state) const {
        return state == "dead" || std::find(states.begin(), states.end(), state) != states.end();
    }
};

// ── Appearance presets ────────────────────────────────────
struct LookPreset {
    std::unique_ptr<Appearance> creatorLook;
    std::string id;
    bool random = true;
    std::vector<std::pair<std::string, std::string>> keys;               // look_* = value
    std::vector<std::pair<std::string, std::vector<std::string>>> choices; // look key → one of
    std::string textureSet;

    Appearance make(uint32_t seed) const;
};

class NpcTypeRegistry {
public:
    bool load(const char* typesPath, const char* presetsPath);
    const NpcType* find(const std::string& id) const { auto it = types.find(id); return it == types.end() ? nullptr : it->second.get(); }
    const LookPreset* look(const std::string& id) const { auto it = presets.find(id); return it == presets.end() ? nullptr : it->second.get(); }
    std::vector<std::string> ids() const {
        std::vector<std::string> v;
        for (auto& [k, x] : types) v.push_back(k);
        std::sort(v.begin(), v.end());
        return v;
    }

private:
    std::unordered_map<std::string, std::unique_ptr<NpcType>> types;
    std::unordered_map<std::string, std::unique_ptr<LookPreset>> presets;
    std::vector<std::unique_ptr<NpcType>> retired;
};
inline NpcTypeRegistry gNpcTypes;
