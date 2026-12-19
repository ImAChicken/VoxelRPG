#pragma once
#include "../character/CharacterModel.h"
#include <toml++/toml.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// Combat — a souls-like moveset, for any body, from data
// ══════════════════════════════════════════════════════════
// Every Human (the player, an enemy) attacks the same way. A
// controller (keyboard, AI, network) only asks through
// HumanIntent (attackLight / attackHeavy / guard); physics runs
// the attack (VoxelPhysics::moveHuman → game/CombatMoves.h:
// timing, stamina, movement) and the hits are found for every
// body against every other by game/CombatHits.h.
//
// WHAT an attack does comes from data/registry/movesets.toml:
// a weapon item names a moveset (items.toml: moveset = "sword"),
// the moveset fills the slots below with attacks, and each
// attack has its timing, damage, poise damage, stamina, reach,
// arc, knock and pose. A new weapon is a data entry (and a model
// file, data/models/held/), not code.
//
//   slot        input                    behaviour (code)
//   Light       left click, on the ground  the light chain:
//               (again during a swing → the next one)
//   Heavy       right click, on the ground
//   AirLight    left click in the air    lurches forward
//   AirHeavy    right click in the air   hangs, plunges, slams
//
// Each attack is committed: a wind-up, a hit window, recovery.
// Only a dodge from cancel_from cancels it.
//
// POISE: every body has a poise meter (Human::poise). Each hit
// takes the attack's poise damage off it. While it holds, a hit
// only flinches the body (a small ragdoll jolt) and its own
// attack goes on; when it breaks, the body staggers — or is
// knocked down, if the attack says so — and its attack is
// interrupted; then the meter refills. It also refills after a
// few seconds without hits. A hit during the attacker's hyper
// armour (armor_from) can't break its poise.
//
// Angles: degrees around the attacker's facing, positive to its
// left. Heights: voxels above its feet. Knock: vox/s given to the
// target's ragdoll.
enum class AttackKind : uint8_t { None, Light, Heavy, AirLight, AirHeavy, Cast, Shot };   // Cast: an item's (a spell's) own attack; Shot: an arrow's hit

// What a hit does to the body it lands on (DMC / Rising style: a
// regular enemy reacts to every hit). Ordered by strength: a body
// reacts only to what beats its armor (Human::armor, npcs.toml)
enum class React : uint8_t { None, Flinch, Stumble, Launch, Slam, Knockdown };
inline const char* reactName(React r) {
    switch (r) {
    case React::Flinch: return "flinch"; case React::Stumble: return "stumble"; case React::Launch: return "launch";
    case React::Slam: return "slam"; case React::Knockdown: return "knockdown"; default: return "none";
    }
}
inline React reactFromName(const std::string& s) {
    if (s == "flinch") return React::Flinch; if (s == "stumble") return React::Stumble; if (s == "launch") return React::Launch;
    if (s == "slam") return React::Slam; if (s == "knockdown") return React::Knockdown; return React::None;
}
// how strong a reaction is (armor 1 shrugs off flinches, 2 stumbles too …)
inline int reactTier(React r) {
    switch (r) {
    case React::Flinch: return 1; case React::Stumble: return 2; case React::Launch: case React::Slam: return 3;
    case React::Knockdown: return 4; default: return 0;
    }
}

struct AttackDef {
    std::string id, pose;
    std::string effect;                  // what happens when the active window opens instead of a blade hit ("windburst")
    float effectRange = 20.0f, effectArc = 60.0f;   // effect: voxels, half-angle in degrees
    // A projectile effect (ice_spike): what it does when it hits a
    // body, how it flies, and the structure it leaves where it hits
    // the ground (structures.toml)
    float effectDamage = 0.0f, effectPoise = 0.0f, effectKnock = 0.0f;
    float effectSpeed = 60.0f, effectGravity = 20.0f;   // vox/s, vox/s²
    std::string effectPlace;
    // blade: the swing hits too (an effect usually replaces it; a
    // boss's slam does both); effect_react: what the effect does to
    // a body it hits (a shockwave)
    bool  blade = true;
    React effectReact = React::None;
    // ground effects it leaves (ground_effects.toml; docs/engine/ground-effects.md):
    // `at` s into the swing (< 0: the strike, the start of its hit window), `where`
    // ahead of the attacker (offset vox past its body, × its size) or round it (at its feet).
    // Several: `count`, plus `per_pip` for each focus pip the swing spent (FOCUS_*), set
    // round that spot `spread` vox out (from the way it faces), each `stagger` s after the last
    struct GroundLeave {
        std::string id;
        float at = -1.0f;
        bool  round = false;
        float offset = 4.0f;
        int   count = 1, perPip = 0;
        float spread = 0.0f, stagger = 0.0f;
        // pattern: how a set is laid out round the spot (its look as lightning walks out):
        //   ring    count on a circle `spread` out (the default)
        //   line    count in a row straight ahead, `spacing` apart, from `spread` out
        //   spokes  count lines out from the spot, `steps` each, `spacing` apart, from `spread` out
        //   spiral  count along a spiral out from the spot to `spread`, a turn and a half
        // stagger is per point (ring, line, spiral) or per step out (spokes: every spoke at once)
        enum class Pattern : uint8_t { Ring, Line, Spokes, Spiral } pattern = Pattern::Ring;
        int   steps = 3;
        float spacing = 10.0f;
    };
    std::vector<GroundLeave> grounds;
    // cast_spell: a spell (spells.toml) the swing also casts at its strike, from the swinger
    // the way they face and aim (no mana: the swing's stamina is its cost)
    std::string castSpell;
    float groundAt(const GroundLeave& g) const { return g.at >= 0.0f ? g.at : activeStart; }
    // a plain blade swing: no effect and nothing left on the ground (slash trails, secret walls)
    bool bladeOnly() const { return effect.empty() && grounds.empty(); }   // (a swing that casts is still a blade swing)
    float duration = 0.5f;               // s, wind-up + active + recovery
    float activeStart = 0.2f, activeEnd = 0.3f;   // s: the hit window (all of them, when there are several)
    // several hits in one swing (a spin, a double thrust): each window
    // can hit the same body again. Empty: just [activeStart, activeEnd]
    std::vector<glm::vec2> windows;
    // what a hit does to a body that reacts (None: by kind: a light
    // flinches, a heavy stumbles, an air heavy slams); hitstun: s the
    // body is stuck in it (< 0: the reaction's own, REACT_STUN)
    React react = React::None;
    float hitstun = -1.0f;
    float damage = 1.0f;                 // × the weapon's damage
    float poise = 10.0f;                 // poise damage
    float stamina = 10.0f;               // cost
    float reach = 10.0f;                 // vox from the body's middle line
    float arcFrom = -60.0f, arcTo = 60.0f;   // degrees, swept over the active window
    float yLo = 0.0f, yHi = 16.0f;       // band it hits, above the feet
    float knock = 14.0f;                 // vox/s to the target's ragdoll when it staggers
    float lift = 0.15f;                  // share of the knock that goes up
    bool  knockdown = false;             // a poise break knocks down
    float lunge = 0.0f;                  // ground: forward speed during the lunge (vox/s) (old: step says it better)
    float lungeFrom = 0.0f, lungeTo = 0.0f;
    // Root motion: the step the attack carries the body, voxels over
    // lunge_time, fast at first and stopping sharply (step_curve: the
    // higher, the sharper). With a target in front it stretches or
    // shortens (up to STEP_STRETCH ×) to stop just inside its reach.
    // < 0: from lunge × lunge_time
    float step = -1.0f;
    float stepCurve = 1.5f;
    float hitstop = -1.0f;               // s both bodies freeze on a hit (< 0: by kind, HITSTOP_*)
    float track = 720.0f;                // deg/s it turns toward its target while winding up; locked from the hit window
    // a heavy held: the wind-up stops at charge_at while the button is
    // held, for up to charge_time s; a full charge gives these ×
    float chargeAt = -1.0f, chargeTime = 1.0f;
    float chargeDamage = 1.6f, chargePoise = 1.6f;
    float comboFrom = -1.0f;             // s: a queued light press chains from here (< 0: no chain);
                                         //    presses are taken (buffered) from activeStart on
    // Branching combos (Eddie, 2026-11-29): where a light or a heavy
    // pressed during this attack goes (from comboFrom on). No next_light:
    // the moveset's light list, in order; no next_heavy: a heavy can't
    // follow it. Resolved after loading (MovesetRegistry::load)
    std::string nextLightId, nextHeavyId;
    const AttackDef* nextLight = nullptr;
    const AttackDef* nextHeavy = nullptr;
    // its name and what it does, for the combo display and the move
    // list (ui/ComboView.h)
    std::string display, desc;
    float cancelFrom = 0.4f;             // s: a dodge cancels it from here
    float armorFrom = -1.0f;             // s: hyper armour from here to activeEnd (< 0: none)
    float guardCrush = 1.0f;             // x the stamina blocking it costs; above 1 also lets (crush - 1) x 10% more through (the warhammer)
    bool  thrust = false;                // grip = "thrust": the held item turns to point along the thrust
    // A spell's cast (game/Spells.h makes these: id "spell:<id>"):
    // the spell it casts, its cooldown (s), where it may be cast
    // (spell::WHEN_ bits; 0: anywhere), and a channel: held at its
    // active window while the button is down (up to channelMax s),
    // the spell repeating (sim/SpellSystem.h)
    std::string spell;
    float cooldown = 0.0f;
    uint8_t when = 0;
    bool  channel = false;
    float channelMax = 6.0f;

    float stepDistance() const { return step >= 0.0f ? step : lunge * std::max(0.0f, lungeTo - lungeFrom); }
    // the hit windows, always at least one
    int windowCount() const { return windows.empty() ? 1 : (int)windows.size(); }
    glm::vec2 window(int i) const { return windows.empty() ? glm::vec2(activeStart, activeEnd) : windows[(size_t)i]; }
};

struct Moveset {
    std::string id;
    float refWeight = 1.5f;
    std::vector<const AttackDef*> light;
    const AttackDef* heavy = nullptr;
    const AttackDef* airLight = nullptr;
    const AttackDef* airHeavy = nullptr;
    // a heavy started while running (Eddie, 2026-11-29): held, it charges
    // as the run goes on; let go, it strikes and the run stops. Let go
    // early (under RUN_CHARGE_MIN): the quick one, else the charged one
    const AttackDef* runHeavy = nullptr;
    const AttackDef* runHeavyCharged = nullptr;
    // attacks with no button: an NPC picks one by name
    // (HumanIntent::special: a boss's charge)
    std::vector<const AttackDef*> specials;
    const AttackDef* special(const std::string& id) const {
        for (const AttackDef* a : specials) if (a->id == id) return a;
        return nullptr;
    }

    const AttackDef* get(AttackKind k, int chain = 0) const;
};

namespace combat {

// ── Tuning ────────────────────────────────────────────────
constexpr float MAX_STAMINA     = 100.0f;
constexpr float MAX_MANA        = 100.0f;  // a player's mana (Human::mana): spells cost it
constexpr float MANA_REGEN      = 1.0f;    // per second: very slowly (Eddie: "about 1 per second")
constexpr float STAMINA_REGEN   = 38.0f;   // per second
constexpr float STAMINA_DELAY   = 0.7f;    // s after using it before it comes back
constexpr float ROLL_STAMINA    = 18.0f;
constexpr float BACKSTEP_STAMINA= 10.0f;
constexpr float AIRDODGE_STAMINA= 14.0f;
constexpr float GUARD_SPEED     = 0.5f;    // walking speed while guarding
constexpr float GUARD_KEEP      = 0.1f;    // damage that gets through a guard
constexpr float BOW_MOVE        = 0.4f;    // × walking speed while a bow is drawn or loosing (VoxelPhysics)
constexpr float GUARD_COST      = 2.5f;    // stamina per point of damage blocked
constexpr float HITSTOP         = 0.06f;   // s the attacker's swing pauses on a hit (old default)
// hit-stop: both bodies freeze this long on a hit (an attack's
// 'hitstop' overrides); a block shows less, a full charge more
constexpr float HITSTOP_LIGHT   = 0.07f;
constexpr float HITSTOP_HEAVY   = 0.13f;
constexpr float HITSTOP_BLOCKED = 0.6f;    // × on a block
constexpr float HITSTOP_PARRY   = 0.16f;
// knockback: a hit the target's poise holds still shoves it, a
// quick slide (the ragdoll is for a poise break); SHOVE × the
// attack's knock = the shove's speed (vox/s), easing out over
// SHOVE_TIME (it covers about speed / SHOVE_DECAY voxels)
constexpr float SHOVE           = 4.5f;
constexpr float SHOVE_DECAY     = 10.0f;
constexpr float SHOVE_TIME      = 0.25f;
constexpr float SHOVE_BLOCKED   = 0.6f;    // × behind a guard
// root motion
constexpr float STEP_STRETCH    = 1.6f;    // a step toward a target goes up to this × its own length
constexpr float AIM_CONE        = 0.5f;    // cos: a player's attack takes a target within ±60° of its facing
constexpr float NPC_TRACK       = 0.6f;    // × how fast an NPC's swing turns (they read you less perfectly)
// an NPC's step stops this far into its reach (x reach), never stretched
// (Simulation::aimAttacks): a crowd round you doesn't pile into you
constexpr float NPC_STOP = 0.8f;
// sprinting into an attack: its speed carries on, fading at this rate (1/s)
constexpr float CARRY_DECAY     = 3.5f;
constexpr float CARRY_KEEP      = 0.9f;
// parry: a hit that lands within PARRY_WINDOW of raising the guard
constexpr float PARRY_WINDOW    = 0.18f;   // s after the guard goes up
constexpr float GUARD_FACING    = 0.35f;   // cos: a weapon's guard covers ±70° in front
constexpr float PARRY_KNOCK     = 20.0f;   // vox/s the parried attacker is thrown back
constexpr float EXPOSED_TIME    = 1.1f;    // s the parried attacker is open (no attacks, no guard)
constexpr float RIPOSTE_DAMAGE  = 2.5f;    // × damage of a hit on an exposed body (and it falls)
// poise
// (Eddie, 2026-11-20: poise broke too often; every pool is 3x what it
// was, npcs.toml's too: POISE_SCALE at spawn. Hits' poise damage is
// unchanged, so it takes 3x the hits; refills in the same time)
constexpr float POISE_SCALE     = 3.0f;
constexpr float POISE_BASE      = 30.0f * POISE_SCALE;   // a body's poise with nothing worn
constexpr float POISE_PER_KG    = 1.5f * POISE_SCALE;    // … plus this per kg of worn gear
constexpr float POISE_DELAY     = 3.0f;    // s without hits before it refills
constexpr float POISE_REFILL    = 40.0f * POISE_SCALE;   // per second, once refilling
constexpr float FLINCH_KNOCK    = 5.0f;    // vox/s a hit gives a body whose poise holds
constexpr float STAGGER_MIN     = 14.0f;   // a poise break moves the body at least this much…
constexpr float KNOCKDOWN_KNOCK = 42.0f;   // …and a knockdown at least this (above Ragdoll::KNOCKDOWN_DV)
// air attacks
constexpr float LURCH_SPEED     = 46.0f;   // air light: forward
constexpr float LURCH_UP        = 10.0f;
constexpr float LURCH_GRAVITY   = 0.4f;    // gravity while lurching
constexpr float PLUNGE_HANG     = 0.18f;   // air heavy: s hanging before the plunge
constexpr float PLUNGE_SPEED    = 120.0f;  // vox/s straight down
constexpr float SLAM_AT         = 0.20f;   // s into the attack when it lands (the slam's window follows)
// reactions (React): s stuck in each, and how fast it throws the body
constexpr float REACT_STUN[6]  = { 0.0f, 0.38f, 0.65f, 0.9f, 0.8f, 0.0f };   // by React
constexpr float REACT_SHOVE[6] = { 0.0f, 16.0f, 30.0f, 6.0f, 0.0f, 0.0f };   // vox/s along the hit
constexpr float REACT_SLIDE[6] = { 0.0f, 0.2f, 0.45f, 0.0f, 0.0f, 0.0f };    // s it slides before it can stop
constexpr float REACT_DECAY    = 5.0f;     // 1/s: how fast a reaction's slide slows (a flinch ~3 voxels, a stumble ~6)
constexpr float LAUNCH_HEIGHT  = 16.0f;    // vox a launch throws a body up
constexpr float JUGGLE_POP     = 14.0f;    // vox/s up when hit in the air (kept aloft)
constexpr int   JUGGLE_MAX     = 5;        // air hits before it falls regardless
constexpr float JUGGLE_GRAVITY = 0.55f;    // × gravity on a body stuck in the air
// Juggling made easier (Eddie, 2026-11-29: "easier to hit and juggle
// enemies put in the air"):
constexpr float LAUNCH_SHOVE   = 0.15f;    // × the push away a launch gives (it goes up, not off)
constexpr float AIR_AIM_RANGE  = 24.0f;    // vox beyond its reach an air swing looks for a body …
constexpr float AIR_AIM_RISE   = 24.0f;    // … and up or down
constexpr float AIR_AIM_CONE   = 0.25f;    // cos: ±75° of the facing
constexpr float AIR_HOME_SPEED = 70.0f;    // vox/s at most, homing in on it (the lurch)
constexpr float AIR_HOME_RISE  = 40.0f;    // vox/s at most, up or down to its height
constexpr float AIR_HIT_POP    = 1.0f;     // × the body's pop: the attacker's own, on an air hit (rising together)
constexpr float CHASE_WINDOW   = 0.9f;     // s after a launch lands that a jump leaps after the body
constexpr float CHASE_ABOVE    = 2.0f;     // vox the chase jump peaks above it
inline bool gChaseJump = true;             // Settings > Chase jump (set by main.cpp)
// The running heavy (Moveset::runHeavy): a heavy pressed while running
// this fast charges instead (the run goes on); held under RUN_CHARGE_MIN
// it's the quick one, past it the charged one (its charge from there,
// to its charge time)
constexpr float RUN_CHARGE_SPEED = 18.0f;  // vox/s along the ground, at least
constexpr float RUN_CHARGE_MIN   = 0.35f;  // s
// A juggle runs down: each air hit pops it up less, and it hangs less
// (gravity climbs back toward 1× by JUGGLE_SINK a hit)
constexpr float JUGGLE_FADE    = 0.85f;    // × the pop, per air hit taken
constexpr float JUGGLE_SINK    = 0.09f;
inline float jugglePop(int juggles)     { return juggles >= JUGGLE_MAX ? 0.0f : JUGGLE_POP * std::pow(JUGGLE_FADE, (float)juggles); }
inline float juggleGravity(int juggles) { return std::min(1.0f, JUGGLE_GRAVITY + JUGGLE_SINK * (float)juggles); }
constexpr float SLAM_DOWN      = 90.0f;    // vox/s a slam drives an airborne body down
constexpr float SLAM_BOUNCE    = 18.0f;    // vox/s it bounces back up off the ground
constexpr float PLAYER_STUN    = 0.65f;    // × hitstun on a player (they get control back sooner)
constexpr float WALL_SPEED     = 20.0f;    // vox/s: a body knocked into a wall this fast is pinned
constexpr float WALL_PIN       = 0.6f;     // s pinned to it
// × the ragdoll's knockdown speed: how hard a reaction shakes the
// limbs. Small for flinches and stumbles: the animator's lean spring
// and reaction clips show those (character/CharacterAnimator.h); the
// ragdoll is for being thrown (Claude, 2026-11-21)
constexpr float REACT_WOBBLE[6] = { 0.0f, 0.12f, 0.22f, 0.55f, 0.55f, 0.0f };
// How hard each reaction kicks the lean spring (Human::hurt)
constexpr float HURT_SIZE[6]    = { 0.6f, 1.0f, 1.4f, 1.6f, 1.6f, 0.0f };
constexpr float HURT_BLOCKED    = 0.35f;   // a hit the guard took
constexpr float HURT_PARRIED    = 1.1f;    // the parried attacker
// getting up: s untouchable once on its feet
constexpr float GETUP_GRACE    = 0.6f;
// a perfect dodge: a hit that would land in the first this-many s of a
// roll or backstep slows the attacker (and foes near) for PERFECT_SLOW s
constexpr float PERFECT_WINDOW = 0.18f;
// ── Focus (Eddie, 2026-12-13: "Maybe we need the focus system on all our weapons. Same with
// the charged weapon growing") ─────────────────────────────
// A player's focus (Human::focus, 0..FOCUS_MAX pips) builds as their hits land and as they
// dodge at the last moment; a heavy (any weapon's, the running ones too) spends every whole
// pip: per pip it hits harder, breaks poise sooner, throws further, holds the hit longer, and
// the weapon grows along its length (its reach with it), on top of the growing a charge gives.
// Unspent, it holds for FOCUS_HOLD s after the last gain, then drains
constexpr float FOCUS_MAX       = 3.0f;    // pips
constexpr float FOCUS_PER_LIGHT = 0.34f;   // a light (or air light) landing: a pip in three
constexpr float FOCUS_PER_HEAVY = 0.15f;   // a heavy landing that spent none
constexpr float FOCUS_PERFECT   = 1.0f;    // a perfect dodge
constexpr float FOCUS_HOLD      = 12.0f;   // s it holds after the last gain
constexpr float FOCUS_DRAIN     = 0.25f;   // pips/s after that
constexpr float FOCUS_DAMAGE    = 0.45f;   // per pip spent: + this × damage
constexpr float FOCUS_POISE     = 0.5f;    //   + this × poise damage
constexpr float FOCUS_KNOCK     = 0.2f;    //   + this × knock
constexpr float FOCUS_STOP      = 0.25f;   //   + this × hit-stop
constexpr float FOCUS_GROW      = 0.5f;    //   + this × the weapon's length (3 pips: 2.5×)
constexpr float CHARGE_GROW     = 0.4f;    // a full charge: + this × its length
constexpr float PERFECT_SLOW   = 1.6f;
constexpr float PERFECT_RATE   = 0.3f;     // × their time while slowed
constexpr float PERFECT_RADIUS = 40.0f;
// i-frames: share of the move's time that is invulnerable
constexpr float ROLL_IFRAME_FROM = 0.08f, ROLL_IFRAME_TO = 0.72f;
constexpr float BACKSTEP_IFRAME_TO = 0.6f;

// How a weapon's weight bends its moveset: heavier than the
// moveset's ref_weight → slower, dearer, harder on poise
struct WeightScales { float speed = 1.0f, stamina = 1.0f, poise = 1.0f; };
WeightScales weightScales(const Moveset& m, float weightKg);

const char* kindName(AttackKind k);

// ── The registry (movesets.toml) ──────────────────────────
class MovesetRegistry {
public:
    bool load(const char* path);
    const Moveset* find(const std::string& id) const {
        auto it = movesets.find(id);
        return it == movesets.end() ? nullptr : it->second.get();
    }
    const AttackDef* attack(const std::string& id) const {
        auto it = attacks.find(id);
        return it == attacks.end() ? nullptr : it->second.get();
    }
    size_t size() const { return movesets.size(); }

private:
    std::unordered_map<std::string, std::unique_ptr<AttackDef>> attacks;
    std::unordered_map<std::string, std::unique_ptr<Moveset>> movesets;
    std::vector<std::unique_ptr<AttackDef>> retired;
    std::vector<std::unique_ptr<Moveset>> retiredSets;
};

} // namespace combat

inline combat::MovesetRegistry gMovesets;

// The attack a body is doing (on Human)
struct AttackState {
    AttackKind       kind = AttackKind::None;
    int              chain = 0;          // which swing of the light chain
    const AttackDef* d = nullptr;
    float      t = 0.0f;           // s into it
    float      prevT = 0.0f;       // where it was last tick (the hit sweep runs prevT → t)
    float      stop = 0.0f;        // hit-stop left
    float      speed = 1.0f;       // weapon weight: time runs this much faster
    float      poiseScale = 1.0f;  // weapon weight: × poise damage
    glm::vec3  dir{0, 0, -1};      // the way it swings (follows facing during the wind-up)
    bool       queuedLight = false;// a light press waiting to chain
    bool       queuedHeavy = false;// a heavy press waiting to chain (to the attack's next_heavy)
    bool       plunging = false;   // air heavy: falling
    bool       landed = false;     // air heavy: has slammed
    std::vector<uint64_t> hitIds;  // bodies this swing (this hit window) has hit already
    int        window = 0;         // which hit window the sweep is in (AttackDef::windows)
    uint16_t   item = 0;           // a cast: the item (spellbook) it came from, held while it plays
    // root motion and aim (Simulation::aimAttacks fills these)
    glm::vec3  aim{0.0f};          // the target's feet, while it has one
    bool       hasAim = false;
    uint64_t   aimId = 0;
    float      stepLen = -1.0f;    // the step it will take (< 0: its own length)
    glm::vec2  carry{0.0f};        // a sprint's speed, carried on (fading)
    // a charge (a heavy held)
    bool       held = false;       // the button is down (from the intent)
    float      charged = 0.0f;     // s held at charge_at
    float      channelled = 0.0f;  // s a channel has been held at its active window
    int        ticks = 0;          // a channel's repeats so far
    float      power = 1.0f;       // a spell's strength (a charge: up to its charge_power)
    int        focus = 0;          // focus pips this heavy spent (game/Combat.h FOCUS_*)
    float      charge() const { return d && d->chargeAt >= 0.0f ? std::clamp(charged / std::max(d->chargeTime, 1e-3f), 0.0f, 1.0f) : 0.0f; }
    bool       charging() const { return d && d->chargeAt >= 0.0f && held && t >= d->chargeAt && charged < d->chargeTime; }

    bool active() const { return kind != AttackKind::None && d; }
    const AttackDef& def() const { static const AttackDef NONE; return d ? *d : NONE; }
    const char* name() const { return d ? d->id.c_str() : "none"; }
    bool inWindow(float a, float b) const { return t >= a && t <= b; }
    bool armored() const { return d && (d->armorFrom >= 0.0f || focus > 0) && t >= (focus > 0 ? 0.0f : d->armorFrom) && t <= d->activeEnd; }   // (a focused heavy: from its start)
    // Player melee adds a short extension to existing focus and charge growth through
    // the wind-up, holds it through the hit, and draws it back in the recovery
    float grow(bool playerSwing = false) const;
};

// ── The pose of each attack ───────────────────────────────
// Upper-body joint angles (degrees) at key times, eased between,
// laid over the base pose like the axe swing (game/AxeSwing.h).
// Named by the attack's 'pose'; animation clips replace these
// later. Sword in the right hand; the plunge brings the left
// hand in.
namespace combatanim {

struct Key {
    float t;
    glm::vec3 spine, head, shR, elR, wrR, shL, elL;
    float hipL, kneeL, kneeR, drop;       // legs: a step, knees, how far the body sinks (inches)
};

const std::vector<Key>& keys(const std::string& pose);

// Lay the attack over the joint angles; rootDrop (inches) sinks
// the body (a slam's crouch)
void apply(const std::string& pose, float duration, float t, std::array<glm::vec3, BONE_COUNT>& rot, float& rootDrop);

} // namespace combatanim
