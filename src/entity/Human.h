#pragma once
#include "Entity.h"
#include "BodyMass.h"
#include "../physics/Ragdoll.h"
#include "../game/Combat.h"
#include "../game/GrappleState.h"
#include "../game/Spells.h"
#include <memory>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>

// ══════════════════════════════════════════════════════════
// Human — a two-legged body: player, NPC, enemy
// ══════════════════════════════════════════════════════════
// All numbers are in voxels (1 voxel = 4 inches) and seconds.
// This file is the single place to tune how movement feels.

// ── What a human is trying to do this physics tick ────────
// Filled in by a controller: PlayerController reads the
// keyboard, an AI would write the same struct, and a server
// receives it over the network. Physics turns
// (state + intent) into the next state — nothing else goes
// in, which is what keeps it deterministic.
struct HumanIntent {
    // Desired direction of travel on the ground plane (x, z).
    // Zero = no movement input. Length is ignored.
    glm::vec2 move   = {0, 0};

    bool sprint = false;   // held
    bool crouch = false;   // held
    float speedScale = 1.0f;   // < 1: held back (swinging an axe)

    // One-shot requests. The controller sets them, physics
    // consumes them on the next tick, then they are cleared.
    bool jump  = false;    // ground: jump   air: double jump
    bool jumpHeld = false; // the jump button held: a swimmer keeps afloat (VoxelPhysics swimTick)
    bool dodge = false;    // ground: roll (moving) or backstep
                           // (still)   air: aerial dodge

    // Fly mode (dev): no gravity, no collision
    bool      fly     = false;
    glm::vec3 flyMove = {0, 0, 0};   // full 3D direction
    bool      flyFast = false;

    // Combat (game/Combat.h): one-shots like jump, and the
    // guard, held
    bool attackLight = false;
    bool attackHeavy = false;
    bool heavyHeld   = false;  // the heavy button held: a heavy charges (game/Combat.h charge)
    bool castHeld    = false;  // a spell's button held: a charge powers up, a channel goes on (game/Spells.h)
    bool guard       = false;
    // Use an item (one-shot): a spell from an X / Y / B slot or the
    // off hand (game/CombatKit.h); plays the item's 'cast' attack.
    // The simulation checks the player really carries it.
    uint16_t useItem = 0;
    // An attack by name from the moveset's specials (one-shot; NPCs:
    // a boss's charge). Not sent over the network
    const AttackDef* special = nullptr;

    // The grapple (game/Grapple.h): thrown (one-shot) at a point or a
    // body, worked out where the player aims (the game: grapple::aim),
    // checked by the simulation (it has to carry one, in reach); held
    // past a tap, it swings instead of pulling all the way
    bool      grapple     = false;
    bool      grappleHeld = false;
    glm::vec3 grappleAt{ 0.0f };
    uint64_t  grappleOn   = 0;         // a body's id (0: the block at grappleAt)
    bool      grappleSwing = true;     // that body can be swung from (a flyer's grapple point). Not sent: the server works it out

    // Riding an ATV (sim/Atv.h): the stick's sideways for steering and
    // forward / back for leaning (back with gas: reverse; back alone:
    // brake; in the air: nose up / down), gas (A / W) and the hop (held:
    // LB / Space). Only read while riding
    float rideSteer = 0.0f, rideLean = 0.0f;
    bool  rideGas = false, rideHop = false;
    bool  rideTrick = false;   // one-shot: the trick / emote button (L3 / Ctrl)

    void clearOneShots() { rideTrick = false; jump = false; dodge = false; attackLight = false; attackHeavy = false; useItem = 0; special = nullptr; grapple = false; }
};

class Human : public Entity {
public:
    // ── Body ──────────────────────────────────────────────
    static constexpr float RADIUS         = 1.5f;   // 6 in
    static constexpr float STAND_HEIGHT   = 17.0f;  // 5'8"
    static constexpr float CROUCH_HEIGHT  = 10.0f;  // 3'4"
    static constexpr float STAND_EYE      = 16.0f;  // default eye height, 5'4"
    static constexpr float CROUCH_EYE     = 8.0f;
    // The eye height in use (Settings: Eye height); crouching
    // lowers the eyes by the same amount whatever it is
    static inline float eyeStand = STAND_EYE;
    static float eyeCrouch() { return eyeStand - (STAND_EYE - CROUCH_EYE); }

    // ── Ground movement ───────────────────────────────────
    static constexpr float WALK_SPEED     = 30.0f;
    static constexpr float SPRINT_SPEED   = 60.0f;  // twice a walk (Eddie, 2026-11-20: was 50, not felt enough)
    static constexpr float CROUCH_SPEED   = 15.0f;
    static constexpr float GROUND_ACCEL   = 900.0f; // how fast you reach speed / stop
    static constexpr float AIR_ACCEL      = 30.0f;  // steering while airborne
    static constexpr float STEP_UP        = 5.0f;   // climbed without jumping
    // Slopes (VoxelPhysics::slopeFactor): walking up a grade g
    // (rise over run) goes at 1 / (1 + g * climb * CLIMB_COST) of
    // the flat speed, never below MIN_CLIMB_SPEED; downhill a
    // little faster, up to DOWNHILL_BONUS
    static constexpr float CLIMB_COST      = 1.0f;
    static constexpr float MIN_CLIMB_SPEED = 0.35f;
    static constexpr float DOWNHILL_BONUS  = 0.10f;
    static constexpr float STEP_DOWN      = 2.0f;   // stay glued going down small steps

    // ── Gravity ───────────────────────────────────────────
    static constexpr float GRAVITY        = 40.0f;
    static constexpr float MAX_FALL_SPEED = 80.0f;

    // ── Jump ──────────────────────────────────────────────
    // Swimming (VoxelPhysics::swimTick): shares of the body's height, vox/s
    static constexpr float SWIM_DEPTH   = 0.62f;   // water this deep (over the chest): swimming
    static constexpr float FLOAT_DEPTH  = 0.74f;   // afloat: the feet this far under the surface (head and shoulders out)
    static constexpr float WADE_SLOW    = 0.55f;   // walking in water to the waist: the speed kept, at its deepest
    static constexpr float SWIM_SPEED   = 16.0f;
    static constexpr float SWIM_SPRINT  = 24.0f;
    static constexpr float SINK_SPEED   = 7.0f;    // not holding the button: down this fast
    static constexpr float RISE_SPEED   = 14.0f;   // holding it, under the surface: up this fast
    static constexpr float CLIMB_OUT    = 5.0f;    // a bank up to this high over the water: climbed out onto (swimming into it)
    static constexpr float STEP_OUT     = 4.0f;    // under the surface, a step up to this high: climbed onto
    static constexpr float SWIM_PLUNGE  = 60.0f;   // a plunge begun in the water: down this fast (from the air: combat::PLUNGE_SPEED)
    static constexpr float PLUNGE_DRAG  = 12.0f;   // … its speed down to a third every this many voxels of water
    static constexpr float PLUNGE_STOP  = 12.0f;   // … and slower than this it's over
    static constexpr float SWIM_ATTACK_RATE = 0.6f; // a swing's clock in the water (Eddie: "Maybe at a slower rate")
    static constexpr float JUMP_HEIGHT        = 15.0f;
    static constexpr float DOUBLE_JUMP_HEIGHT = 20.0f;  // 35 total from the peak
    static constexpr float DOUBLE_JUMP_FREEZE = 0.15f;

    // ── Dodges ────────────────────────────────────────────
    // Each covers a fixed distance in a fixed time
    static constexpr float ROLL_DISTANCE      = 20.0f;
    static constexpr float ROLL_TIME          = 0.5f;
    static constexpr float ROLL_EASE          = 0.6f;   // speed ∝ (1-u)^ROLL_EASE: a burst, easing out
    static constexpr float BACKSTEP_DISTANCE  = 10.0f;
    static constexpr float BACKSTEP_TIME      = 0.3f;
    static constexpr float AIR_DODGE_DISTANCE = 12.0f;
    static constexpr float AIR_DODGE_TIME     = 0.15f;
    static constexpr float AIR_DODGE_FREEZE   = 0.12f;

    // ── Fly mode ──────────────────────────────────────────
    static constexpr float FLY_SPEED      = 22.0f;
    static constexpr float FLY_SPEED_FAST = 240.0f;   // 4x: crossing a big island

    // ── Health ────────────────────────────────────────────
    static constexpr float MAX_HEALTH = 100.0f;

    // ── State ─────────────────────────────────────────────
    float height    = STAND_HEIGHT;   // current collision height
    float eyeHeight = STAND_EYE;      // eases between stand and crouch

    // Health lives here rather than on Player because
    // enemies and NPCs are humans too. Nothing deals damage
    // yet; game modes that track health just display it.
    float health    = MAX_HEALTH;
    float maxHealth = MAX_HEALTH;

    bool grounded  = false;
    bool crouching = false;
    bool sprinting = false;
    bool flying    = false;
    // In water (VoxelPhysics::probeWater, each tick; Eddie, 2026-12-21: "players should have to hold a in order not
    // to sink"): waterDepth is how far its surface is over the feet (0: dry), waterTop the surface's height;
    // swimming once it's over the chest (Human::SWIM_DEPTH of the body's height)
    bool  swimming   = false;
    float waterDepth = 0.0f;
    float waterTop   = 0.0f;
    bool  climbedOut = false;      // pulled out onto a bank: the swim's left until it lands (no swimming back at once)
    bool lying     = false;   // lying down (a villager asleep in bed): drawn on its back, not moved by physics

    // Air moves — each usable once, both refill on landing
    bool hasDoubleJump = true;
    bool hasAirDodge   = true;

    // The freeze: momentum is paused and stored, gravity is
    // off, and a short window opens (later: for an attack).
    enum class Freeze : uint8_t { None, DoubleJump, AirDodge };
    Freeze    freeze         = Freeze::None;
    float     freezeTimer    = 0.0f;
    glm::vec3 storedVelocity = {0, 0, 0};

    // A committed move in progress
    enum class Move : uint8_t { None, Roll, Backstep, AirDodge };
    Move      move      = Move::None;
    float     moveTimer = 0.0f;       // seconds left
    glm::vec3 moveDir   = {0, 0, 0};  // unit direction
    // A roll's look, from its direction against where the body faces:
    // 0 a somersault (forward or back: the body turns into it), -1 / +1
    // a hop to the left / right (the body keeps facing)
    int dodgeSide = 0;

    // ── Set by physics for whoever is watching ────────────
    // How far a step up/down just moved the body vertically.
    // The camera uses it to glide over steps instead of
    // snapping. Whoever reads it resets it to zero.
    float stepJolt = 0.0f;
    // A server corrected where this body is by this much (minus):
    // the camera and the drawn body ease over it instead of jumping
    // (client/ClientWorld.h reconcile). Whoever reads it resets it.
    glm::vec3 renderOffset = { 0.0f, 0.0f, 0.0f };

    // ── Body shape (npcs.toml body) ───────────────────────
    // People are the default. A slime is short, a little wider
    // to hit, has no ragdoll (hits just push it) and gets about
    // by hopping (VoxelPhysics::hopTick)
    float standHeight = STAND_HEIGHT;  // collision height standing
    // How big the body is against an ordinary person (a giant boss:
    // 1.6). Its collision width and height, eyes, model and weapon
    // all grow with it (Appearance::scale is the look's side of it)
    float scale = 1.0f;
    float attackSpeed = 1.0f;          // × how fast its attacks play (a boss's second phase)
    // Portals (world/PortalLinks.h): its middle before this tick's move,
    // and the last trip through one (the game turns the camera by it)
    glm::vec3 portalPrev{ 0.0f };
    bool      portalPrevSet = false;
    uint32_t  portalTrips = 0;
    glm::mat4 lastPortal{ 1.0f };
    // the face it last came out of (centre, normal; normal 0: none yet),
    // and the world it went in from ("": the same one): its trailing
    // half is still drawn going in there (main.cpp's portal bodies)
    glm::vec3 lastExitCentre{ 0.0f }, lastExitNormal{ 0.0f };
    // a puppet's axe swing as the server says (seconds in, < 0 none): its pose
    float puppetSwing = -1.0f;
    // An activity played as a clip (fishing: game/Fishing.h): the clip
    // (AnimClips id, -1 none) and the time into it (s; the caller wraps
    // a loop). Drawn and posed for hits alike (character/HumanAnim.h)
    // its kind's own animation set (character/AnimMap.h gAnimSets: a zombie's walk …), -1: the shared clips
    int   animSet = -1;
    // rising as it first appears (a zombie out of the ground; NpcManager::rise): s left of riseFor.
    // It can't act meanwhile (npc/Brain.h)
    float rising = 0.0f, riseFor = 0.0f;
    int   activityClip = -1;
    float activityTime = 0.0f;
    std::string lastPortalFrom;
    float radius() const { return RADIUS * scale; }
    void setScale(float s) {
        scale = s;
        standHeight = height = STAND_HEIGHT * s;
        hitRadius = RADIUS * s;
        eyeHeight = STAND_EYE * s;
    }
    std::shared_ptr<struct ChainBody> chain;   // a body that's a line of bones, each with its own box (entity/ChainBody.h); else none
    float hitRadius   = RADIUS;        // half width of its hit box when it has no limbs
    float hitHeight   = 0.0f;          // how tall that box is (0: its height). A slime's is taller than
                                       // it is: swings at a person's height still meet it
    bool  noRagdoll   = false;         // nothing goes limp: a knock is only a push
    struct Hopper {
        bool  on = false;
        float every = 0.45f;           // s on the ground between hops
        float speed = 18.0f;           // vox/s along the ground while in the air
        float height = 3.0f;           // vox: an ordinary hop
        float climb = 9.0f;            // vox: a hop up a ledge (when its path says jump)
        float lungeSpeed = 15.0f;      // the lunge at its target (intent.sprint while hopping)
        float lungeHeight = 5.0f;
        float wait = 0.0f;             // s left before the next hop
        bool  lunging = false;         // in the air on a lunge
        float climbFor = 0.0f;         // s a jump asked for is still waiting to be the next hop
        bool  climbing = false;        // in the air on a hop up a ledge: it keeps pushing on over the edge
        float carryX = 0.0f, carryZ = 0.0f;   // that hop's way along the ground
        int   hops = 0;                // hops made (tests, the squash when drawn)
    } hop;
    // A flier (npcs.toml fly = { … }): no gravity while alive; it
    // goes where intent.flyMove points (its length: how fast, up to
    // flySpeed; sprint: flyFast), colliding with the world
    // (VoxelPhysics::flierTick). Dead, it falls.
    bool  flier = false;
    float flySpeed = 20.0f, flyFast = 40.0f;
    // ── Spells on this body (sim/SpellSystem.h) ───────────
    // Statuses (spell::Status): burn and poison hurt each second,
    // slow and haste change its speed, freeze holds it still, silence
    // stops its casts. A ward soaks up damage until it's gone or its
    // time is up. An aura: a toggle spell kept on. Cooldowns by spell.
    // Resistances by damage type (spell::Element): 0.5 takes half.
    struct StatusOn {
        spell::Status kind = spell::Status::None;
        float left = 0.0f, amount = 0.0f, tick = 0.0f;
        uint64_t from = 0;
    };
    std::vector<StatusOn> statuses;
    // ── Food (like Valheim; Eddie, 2026-11-30) ─────────────
    // What's eaten raises the body's max health and stamina for a
    // while, with health back over time; near its end it fades. Up to
    // FOOD_SLOTS at once, never the same twice (items.toml food =
    // { health, stamina, regen, stamina_regen, duration }). The base maxes are kept
    // while any food is on, and come back when it's all gone
    struct FoodOn { uint16_t item = 0; float health = 0, stamina = 0, regen = 0, total = 1, left = 0, staminaRegen = 0; };
    static constexpr float FOOD_REGEN_SECONDS = 15.0f;
    static constexpr int FOOD_SLOTS = 4;
    static constexpr float FOOD_FADE = 0.3f;     // the last part of its time it fades over
    std::vector<FoodOn> foods;
    float baseMaxHealth = -1.0f, baseMaxStamina = -1.0f;
    static float foodFade(const FoodOn& f) {
        const float u = f.left / std::max(f.total, 1e-3f);
        return u >= FOOD_FADE ? 1.0f : std::max(0.0f, u / FOOD_FADE);
    }
    // Eat one: "" if it went down, else why not
    std::string eatFood(uint16_t item, float health, float stamina, float regen, float duration, float staminaRegen = 0.0f) {
        for (const FoodOn& f : foods) if (f.item == item) return "you've just had that";
        if ((int)foods.size() >= FOOD_SLOTS) {
            // full: a slot fading out makes room
            auto worst = std::min_element(foods.begin(), foods.end(), [](const FoodOn& a, const FoodOn& b) { return a.left / a.total < b.left / b.total; });
            if (foodFade(*worst) >= 1.0f) return "you're full";
            foods.erase(worst);
        }
        if (baseMaxHealth < 0.0f) { baseMaxHealth = maxHealth; baseMaxStamina = maxStamina; }
        FoodOn f; f.item = item; f.health = health; f.stamina = stamina; f.regen = regen; f.total = f.left = std::max(1.0f, duration); f.staminaRegen = staminaRegen;
        foods.push_back(f);
        applyFood();
        return "";
    }
    // Each tick (SpellSystem::statusTick): time runs out, health comes
    // back, the maxes follow what's still on
    void tickFood(float dt) {
        if (foods.empty()) return;
        for (FoodOn& f : foods) {
            // Use the saved meal age so loading cannot restart healing.
            const float cutoff = std::max(0.0f, f.total - FOOD_REGEN_SECONDS);
            const float healingTime = std::min(dt, f.left - cutoff);
            if (!dead() && healingTime > 0.0f)
                health = std::min(maxHealth, health + f.regen * foodFade(f) * healingTime);
            // stamina: all the while it lasts, whatever you're doing (over what resting gives: combat::regainStamina)
            if (!dead() && f.staminaRegen > 0.0f && stamina < maxStamina)
                stamina = std::min(maxStamina, stamina + f.staminaRegen * foodFade(f) * dt);
            f.left -= dt;
        }
        foods.erase(std::remove_if(foods.begin(), foods.end(), [](const FoodOn& f) { return f.left <= 0.0f; }), foods.end());
        applyFood();
    }
    void applyFood() {
        if (baseMaxHealth < 0.0f) return;
        float hp = 0.0f, st = 0.0f;
        for (const FoodOn& f : foods) { const float k = foodFade(f); hp += f.health * k; st += f.stamina * k; }
        maxHealth = baseMaxHealth + hp;
        maxStamina = baseMaxStamina + st;
        health = std::min(health, maxHealth);
        stamina = std::min(stamina, maxStamina);
        if (foods.empty()) { baseMaxHealth = baseMaxStamina = -1.0f; }
    }
    float ward = 0.0f, wardLeft = 0.0f;
    const spell::Def* aura = nullptr;
    float auraTick = 0.0f;
    float resist[(int)spell::Element::COUNT] = {};
    std::vector<std::pair<const spell::Def*, float>> cooldowns;
    bool has(spell::Status s) const { for (const StatusOn& x : statuses) if (x.kind == s && x.left > 0.0f) return true; return false; }
    float statusAmount(spell::Status s) const { float a = 0.0f; for (const StatusOn& x : statuses) if (x.kind == s && x.left > 0.0f) a = std::max(a, x.amount); return a; }
    float cooldownOf(const spell::Def* d) const { for (auto& c : cooldowns) if (c.first == d) return c.second; return 0.0f; }
    // Damage taken: a ward soaks it up first. Returns what got through
    float takeDamage(float dmg) {
        if (ward > 0.0f && dmg > 0.0f) { float soak = std::min(ward, dmg); ward -= soak; dmg -= soak; }
        health = std::max(0.0f, health - dmg);
        return dmg;
    }
    // How fast it moves (statuses): 0 frozen
    float statusSpeed() const {
        if (has(spell::Status::Freeze)) return 0.0f;
        float k = 1.0f;
        if (has(spell::Status::Slow)) k *= std::clamp(1.0f - statusAmount(spell::Status::Slow), 0.2f, 1.0f);
        if (has(spell::Status::Haste)) k *= 1.0f + std::clamp(statusAmount(spell::Status::Haste), 0.0f, 1.0f);
        return k;
    }

    // The grapple on this body (game/Grapple.h), and the one it
    // carries: how far it reaches and how fast it pulls (0: none;
    // Player::refreshGrapple)
    GrappleState grapple;
    float grappleReach = 0.0f, grappleSpeed = 0.0f;

    // ── Slopes ────────────────────────────────────────────
    float climb = 1.0f;               // how much slopes slow this body (NPC types: npcs.toml climb)
    float groundAccel = GROUND_ACCEL; // vox/s² on the ground: how fast it gets going, stops and comes round (npcs.toml body.accel)
    float grade = 0.0f;               // the recent rise over run while walking (+ up, - down)
    float gradeRise = 0.0f, gradeRun = 0.0f;   // their running averages
    glm::vec3 gradeFrom = { 0.0f, 0.0f, 0.0f };   // where it was last tick
    bool  gradeGrounded = false;

    // Chunks under the body are not loaded yet — holding still
    bool waitingForWorld = false;

    // Fell below the bottom of the world — needs a respawn
    bool fellOutOfWorld = false;

    // ── Combat (game/Combat.h) ────────────────────────────
    // Any human fights the same way: the player, an enemy.
    //   weaponDamage  the weapon in hand (0: nothing to attack with)
    //   stamina       spent by attacks, dodges and blocking;
    //                 comes back after a short pause
    float       weaponDamage = 0.0f;
    // degrees up (+) or down the body aims (a player: the camera's
    // pitch; bows shoot along it). NPCs aim at their target instead
    float       aimPitch = 0.0f;
    const Moveset* moveset = nullptr;      // the weapon's (game/Combat.h); nullptr: can't attack
    float       weaponWeight = 0.0f;       // kg, bends the moveset (combat::weightScales)
    float       weaponBurn = 0.0f, weaponBurnTime = 0.0f;   // the weapon's burn (items.toml burn): dps, s; 0 none
    // poise: hits wear it down; broken = stagger / knockdown
    float       poise = combat::POISE_BASE, maxPoise = combat::POISE_BASE;
    float       sincePoiseHit = 99.0f;
    bool        canDoubleJump = false;     // an ability, off by default
    float       stamina = combat::MAX_STAMINA, maxStamina = combat::MAX_STAMINA;
    // Mana (Eddie, 2026-12-13): a player's spells cost it (spells.toml cost.mana) and it comes
    // back slowly, manaRegen a second (game/Combat.h MANA_*); an Energy Drink gives some back.
    // NPCs cast without it
    float       mana = combat::MAX_MANA, maxMana = combat::MAX_MANA, manaRegen = combat::MANA_REGEN;
    float       manaShort = 0.0f;          // s the HUD's mana bar flashes: a cast it couldn't pay for
    float       staminaWait = 0.0f;
    bool        infiniteStamina = false;   // Test Play
    bool        guarding = false;          // set by physics from the intent
    float       guardTime = 0.0f;          // s the guard has been up (a hit early on is parried)
    // How its guard holds (CombatHits::land): a weapon's, or a
    // shield's (items.toml shield = { … }) when one is in the off hand
    struct GuardStyle {
        bool  shield = false;                  // a shield is up: guarding needs no weapon
        float keep   = combat::GUARD_KEEP;     // damage that gets through
        float cost   = 1.0f;                   // × stamina per point blocked (GUARD_COST)
        float facing = combat::GUARD_FACING;   // cos of the half-angle it covers
        float parry  = combat::PARRY_WINDOW;   // s after raising it that a hit is parried
    } guardStyle;
    void setGuard(float keep, float cost, float arcDeg, float parry, bool shield) {
        guardStyle.shield = shield; guardStyle.keep = keep; guardStyle.cost = cost;
        guardStyle.facing = std::cos(arcDeg * 0.0174533f); guardStyle.parry = parry;
    }
    void weaponGuard() { guardStyle = GuardStyle(); }
    float       exposed = 0.0f;            // s left open to a riposte, after being parried
    float       hitStop = 0.0f;            // s frozen by a hit landing (both bodies: game/CombatHits.h)
    glm::vec3   pendingShove{0.0f};        // a hit's shove, given when the hit-stop ends
    float       shoveTime = 0.0f;          // s still sliding from a shove
    // ── Reacting to hits (game/Combat.h React) ────────────
    float       hitstun = 0.0f;            // s stuck reacting: no control (a flinch, a stumble, a launch …)
    React react = React::None;   // the reaction playing (for the animation and the debug view)
    glm::vec3   reactDir{0.0f};            // the way the hit pushed it
    float       reactAge = 0.0f;           // s since it began
    int         reactBone = -1;            // the limb the hit landed on (B_HEAD: a high hit; -1 unknown)
    bool        guardBroke = false;        // the reaction is a broken guard (its own clip)
    // Every hit that lands (blocked, shrugged off or reacting) kicks
    // the body's lean spring (character/CharacterAnimator.h): the
    // animator sees hurtCount change and reads the rest
    uint16_t    hurtCount = 0;
    glm::vec3   hurtDir{0.0f};             // the way it pushed (world)
    glm::vec3   hurtPoint{0.0f};           // where it landed (world voxels)
    float       hurtSize = 0.0f;           // how hard: 0.3 a blocked hit … 1.6 a launch
    void hurt(glm::vec3 point, glm::vec3 dir, float size) {
        if (size <= 0.0f) return;
        hurtCount++; hurtPoint = point; hurtDir = dir; hurtSize = size;
        rising = 0.0f;                     // (hit while rising: it's up, and reacts)
    }
    float       pendingLift = 0.0f;        // vox/s up, given with the shove (a launch, a juggle pop, a slam)
    float       pendingSlide = 0.0f;       // s the shove slides before control returns to the legs
    int         juggles = 0;               // hits taken in the air since it last stood (JUGGLE_MAX)
    int         armor = 0;                 // reactions up to this tier don't move it (npcs.toml armor; 0: all do)
    bool        wallHit = false;           // set by physics when a knock pins it to a wall (Simulation turns it into an event)
    float       getUpGrace = 0.0f;         // s untouchable after standing up
    float       slowed = 0.0f;             // s its time runs slow (a perfect dodge against it)
    bool        perfectUsed = false;       // this dodge already made a perfect dodge
    int         combo = 0;                 // hits it has landed in a row (reset when it's hit or 1.5 s pass)
    float       sinceLanded = 9.0f;        // s since it last landed a hit
    bool stunned() const { return hitstun > 0.0f; }
    bool        hasAirAttack = true;       // one per jump, back on landing
    AttackState attack;
    // The combo so far (the combo display, ui/ComboView.h): the buttons
    // pressed in this chain ('L' light, 'H' heavy, 'J' a jump), the hits it has
    // landed, whether it has launched one, and how long since the last
    // attack ended (a pause of COMBO_DROP ends the combo)
    // A launch to chase (game/Combat.h CHASE_*): the body just launched,
    // where it is (Simulation::trackChases), how long a jump still
    // leaps after it
    float     runCharge = -1.0f;   // s a running heavy has been held (game/CombatMoves.h runCharge), -1: none
    uint64_t  chaseId = 0;
    glm::vec3 chaseAt{0.0f};
    float     chaseTime = 0.0f;
    std::string comboInputs;
    int   comboHits = 0;
    bool  comboLaunched = false;
    float comboIdle = 99.0f;
    static constexpr float COMBO_DROP = 1.0f;
    // Focus (game/Combat.h FOCUS_*): pips, 0..FOCUS_MAX, built by a player's hits and perfect
    // dodges and spent by their heavies; s since it last grew (it drains after FOCUS_HOLD)
    float focus = 0.0f;
    float focusIdle = 0.0f;
    void gainFocus(float f) {
        focus = std::min(combat::FOCUS_MAX, focus + f);
        focusIdle = 0.0f;
    }
    float       sinceHurt = 99.0f;         // s since last damaged (HUD)
    uint64_t    lastHitBy = 0;

    bool dead() const { return health <= 0.0f; }
    virtual bool isPlayer() const { return false; }
    // Dead but a heal still brings it back up (a player, for a while after dying: game/Respawn.h)
    virtual bool canRevive() const { return false; }
    bool spend(float s) {                  // false if out of stamina
        if (infiniteStamina) return true;
        if (stamina <= 0.0f) return false;
        stamina = std::max(stamina - s, -20.0f);   // the last action may overdraw a little
        staminaWait = combat::STAMINA_DELAY;
        return true;
    }

    // ── Weight and the active ragdoll ─────────────────────
    // body     how heavy each part is, flesh plus gear
    //          (entity/BodyMass.h); 'mass' (Entity) is its total
    // ragdoll  the physical body drawn over the animation when
    //          hit (physics/Ragdoll.h); while it is limp or
    //          getting up, the body cannot be steered
    // hits     waiting to be applied by physics on its next tick
    //          (IPhysics::stepRagdoll), so anything — a command,
    //          an explosion, later a sword — just queues one
    struct Hit {
        glm::vec3 point;      // where it lands, world voxels
        glm::vec3 impulse;    // kg·voxels/s
        bool visual = false;  // only shakes the limbs (a reaction moves the capsule itself)
    };
    BodyMass         body;
    Ragdoll          ragdoll;
    std::vector<Hit> hits;

    // A shove of 'speed' voxels/s on an average (70 kg) body;
    // heavier bodies are moved less, lighter ones more
    static constexpr float REFERENCE_MASS = 70.0f;
    float rideSpeed = 0.0f;   // vox/s it's riding at (an ATV: its swings hit harder; game/CombatHits.h)

    void hit(glm::vec3 point, glm::vec3 impulse, bool visual = false) { hits.push_back({ point, impulse, visual }); }

    // A point on the body by height: 0 feet, 1 top of the head
    glm::vec3 bodyPoint(float frac) const {
        return position + glm::vec3(0.0f, height * frac, 0.0f);
    }

    void setBodyMass(float bodyKg) {
        body.setBody(bodyKg);
        mass = body.total();
    }

    glm::vec3 eyePosition() const {
        return position + glm::vec3(0.0f, eyeHeight, 0.0f);
    }

    // Stop dead and clear every move in progress
    // (respawn, teleport, switching game mode)
    void resetMotion() {
        velocity       = {0, 0, 0};
        storedVelocity = {0, 0, 0};
        freeze         = Freeze::None;
        freezeTimer    = 0.0f;
        move           = Move::None;
        moveTimer      = 0.0f;
        hasDoubleJump  = true;
        hasAirDodge    = true;
        grounded       = false;
        sprinting      = false;
        stepJolt       = 0.0f;
        fellOutOfWorld = false;
        hits.clear();
        ragdoll.reset();
        attack = AttackState();
        guarding = false;
        guardTime = 0.0f;
        exposed = 0.0f;
        hitStop = 0.0f; pendingShove = glm::vec3(0.0f); shoveTime = 0.0f;
        hitstun = 0.0f; react = React::None; reactBone = -1; guardBroke = false; pendingLift = 0.0f; pendingSlide = 0.0f;
        juggles = 0; wallHit = false; getUpGrace = 0.0f; slowed = 0.0f; perfectUsed = false;
    }
};
