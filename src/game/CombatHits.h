#pragma once
#include "Combat.h"
#include "HitShapes.h"
#include "../entity/Human.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

// ══════════════════════════════════════════════════════════
// CombatHits — who an attack hits (game/Combat.h)
// ══════════════════════════════════════════════════════════
// Run once per physics tick, after every body has moved and
// been posed, over every fighting body: the player, enemies,
// anything Human.
//
// Each attack in its active window moves its weapon from where
// the posed wrist held it last tick to where it holds it now, in
// small steps (an inch or so of blade travel each). At each step
// the weapon's boxes (its voxels, grown by hit_margin: game/
// HitShapes.h) are tested against every other body's limb boxes;
// the first one touched, by a body it hasn't hit yet, is hit
// there, unless a solid voxel is between the attacker's chest
// and that point. Nothing else counts: not reach, arc or height
// band.
//
// Without a pose or a weapon model (an unarmed NPC, a far body,
// a headless test with no models) and for the plunge's slam
// (an area hit) the old rule stands: the slice of the attack's
// arc covered since the last tick, in reach and in the height
// band.
//
// A body hit:
//   rolling or dodging (i-frames)   nothing
//   guard raised within PARRY_WINDOW, facing the attacker:
//                                   PARRIED. No damage; the
//                                   attacker's swing is knocked
//                                   aside and it's EXPOSED for
//                                   EXPOSED_TIME (can't attack or
//                                   guard). Not the plunge's slam
//   exposed (was parried)           a RIPOSTE: RIPOSTE_DAMAGE ×,
//                                   knocked down, no guard
//   guarding, facing the attacker   GUARD_KEEP of the damage,
//                                   stamina pays for the rest;
//                                   out of stamina = guard broken
//   otherwise                       full damage and poise damage
//                                   (poiseHit): a flinch while
//                                   poise holds; broken = stagger
//                                   or knockdown, attack interrupted
// Health at zero: dead. The body goes limp and stays down.
namespace combat {

struct HitEvent {
    uint64_t   attacker = 0;      // Entity::uuid
    uint64_t   target   = 0;
    AttackKind kind     = AttackKind::None;
    float      damage   = 0.0f;   // what got through
    bool       blocked  = false;
    bool       guardBroken = false;
    bool       parried  = false;       // the target parried: the ATTACKER is exposed, nothing landed
    bool       riposte  = false;       // the target was exposed: a critical hit
    bool       poiseBroken = false;    // staggered (or knocked down)
    bool       knockedDown = false;
    bool       killed   = false;
    glm::vec3  point{0.0f};
    int        bone     = -1;         // the limb the blade touched (-1: the old arc rule)
    // for whoever listens (damage numbers, the debug view, sounds …)
    React      react    = React::None;   // what it did to the body (None: it shrugged it off)
    float      hitstun  = 0.0f;       // s the body is stuck reacting
    glm::vec3  dir{0.0f};             // the way it pushed the body
    bool       crit     = false;      // it landed on a chain body's head (entity/ChainBody.h)
    int        combo    = 0;          // the attacker's hits in a row, this one included
    float      charge   = 0.0f;       // 0..1: how charged the attack was
    int        focus    = 0;          // focus pips the attack spent
    int        window   = 0;          // which of the swing's hit windows
    bool       wall     = false;      // (Simulation) knocked into a wall and pinned
    bool       perfectDodge = false;  // nothing landed: the target dodged at the last moment
};

// Where a blade touched a body
struct Contact {
    glm::vec3 point{0.0f};            // on the limb
    glm::vec3 dir{0.0f};              // the blade's travel there (voxels this step)
    int       bone = -1;
};

// What the simulation knows of a body's pose (BodyPoses::posed)
using PoseFn = std::function<bool(const Human&, hitshape::Posed&)>;

// true when nothing solid is between the two points
using ClearFn = std::function<bool(glm::vec3, glm::vec3)>;

// Invulnerable right now? (rolls, backsteps, air dodges)
bool invulnerable(const Human& h);

// A dodge just begun (within PERFECT_WINDOW) that a hit would have
// met: a perfect dodge, once per dodge
bool perfectDodge(Human& h);
inline void dodged(Human& a, Human& b, std::vector<HitEvent>& out) {
    if (!perfectDodge(b)) return;
    HitEvent ev; ev.attacker = a.uuid; ev.target = b.uuid; ev.kind = a.attack.kind; ev.perfectDodge = true;
    ev.point = b.bodyPoint(0.6f);
    out.push_back(ev);
}

// Angle (degrees, positive to the left) of a horizontal offset
// around a facing
float sideAngle(glm::vec3 facing, glm::vec3 d);

// Would this attack, swept over (t0, t1], reach body b?
bool sweeps(const Human& a, const Human& b, float t0, float t1);

// A chain body (entity/ChainBody.h): the share of a hit's damage for where it lands, and what it's marked with (ev.bone,
// ev.crit). `bone` from a blade's contact, else by the point. 1 for any other body
float chainShare(Human& b, glm::vec3 point, HitEvent& ev, int bone = -1);

// A body with no pose: its standing capsule as one upright box
hitshape::OBB standingBox(const Human& b);

// The limbs of a body for this tick (world boxes, with their bones)
void limbBoxes(const Human& b, const hitshape::Posed* pb,
                      std::vector<std::pair<int, hitshape::OBB>>& out);

// Does a's weapon touch body b during the part (s0..s1) of this
// tick's motion? First contact in time. 'limbs' from limbBoxes.
bool bladeContact(const hitshape::Posed& pa, float s0, float s1,
                         const std::vector<std::pair<int, hitshape::OBB>>& limbs, Contact& c);

// How a hit lands on a body, after guard and damage: poise
// decides between a flinch, a stagger and a knockdown. Shared by
// weapons and tools (the axe), so everything breaks poise the
// same way.
//   poiseDmg   poise damage of the hit
//   knock      vox/s the attack would give on a stagger
//   knockdown  a break knocks down
// Returns what happened (sets ev.poiseBroken / ev.knockedDown).
float poiseHit(Human& b, float poiseDmg, float knock, bool knockdown, HitEvent& ev);

// The reaction an attack gives when its def doesn't say
React defaultReact(AttackKind k);

// Put a body into a reaction: interrupted, stuck for its hitstun,
// thrown by it (the shove and lift wait for the hit-stop to end;
// physics plays them out). A knockdown is the ragdoll's: returns
// the knock to give it (0 for the rest)
float startReaction(Human& b, React r, glm::vec3 push, glm::vec3 point, float stunOverride, float charge, HitEvent& ev);

// Give the body its knock: a speed change of 'knock' vox/s
// whatever its mass (poise already accounts for toughness)
inline void knockBody(Human& b, glm::vec3 point, glm::vec3 dir, float lift, float knock) {
    if (knock <= 0.0f) return;
    glm::vec3 J = glm::normalize(dir + glm::vec3(0.0f, lift, 0.0f)) * knock * b.mass;
    b.hit(point, J);
}

constexpr float RIDE_BONUS = 0.75f;   // a swing at an ATV's top speed: +75%
// Apply one landed hit (at a blade contact, if there is one)
HitEvent land(Human& a, Human& b, const Contact* contact = nullptr);

// A shot (an arrow) landing on a body: as land() but from a flying
// thing, so no attacker body is needed (it may be gone). A guard
// held facing the shot takes it (stamina, no damage; no parry); a
// rolling body it passes through (returns false). 'r' is what it
// does to the body (a full draw: Stumble), against the body's
// armor like a swing; poise still wears down.
// unavoidable: no guard or roll saves the body (a ground effect's lightning strike); only
// the moment after getting up does
bool shotHit(Human& b, uint64_t attacker, float dmg, float poiseDmg, float knock, React r,
                    float charge, glm::vec3 point, glm::vec3 dir, HitEvent& ev, bool unavoidable = false);

// Every attack in its active window against every other body
// canHit(attacker, target): false skips the pair (an NPC's swing
// passes through its friends)
using CanHitFn = std::function<bool(const Human&, const Human&)>;
// targetPose(attacker, target, out): where to check the target's
// limbs for this attacker (lag compensation: as the attacker saw
// it); null: as it is now (poseOf)
using TargetPoseFn = std::function<bool(const Human&, const Human&, hitshape::Posed&)>;
// defer: a hit a moment from being judged (true: it's taken, not landed
// now; Simulation's pending hits: a player on a server, whose guard
// may already be up on their screen)
using DeferFn = std::function<bool(Human& a, Human& b, const Contact* c)>;
void resolveHits(const std::vector<Human*>& bodies, const ClearFn& clear, std::vector<HitEvent>& out,
                        const CanHitFn& canHit = nullptr, const PoseFn& poseOf = nullptr,
                        const TargetPoseFn& targetPose = nullptr, const DeferFn& defer = nullptr);

// Bodies don't pass through each other: any two standing ones
// that overlap are pushed apart (by mass), where there is room.
// fits(position) says a body could stand there.
void separate(const std::vector<Human*>& bodies, const std::function<bool(glm::vec3)>& fits);

} // namespace combat
