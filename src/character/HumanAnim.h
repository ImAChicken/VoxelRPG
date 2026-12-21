#pragma once
#include "CharacterAnimator.h"
#include "AnimMap.h"
#include "../entity/Human.h"
#include <cmath>

// ══════════════════════════════════════════════════════════
// What any human is doing, as the animator's input
// ══════════════════════════════════════════════════════════
// One function for the renderer (main.cpp: what is drawn) and the
// simulation (sim/BodyPoses.h: where blades and limbs are for
// hits), so both pose a body from exactly the same state.
//   combat   the fighting stance (a drawn or held weapon; NPCs)
//   pitch    the camera's pitch, for the head (0 for NPCs and in
//            the simulation)
inline AnimInput animInputFor(const Human& h, bool combat, float pitch) {
    AnimInput in;
    in.velocity     = h.velocity;
    glm::vec3 f     = h.attack.active() ? h.attack.dir : h.facing;   // an attack faces its swing
    in.facingYawDeg = glm::degrees(std::atan2(f.z, f.x));
    in.lookPitchDeg = pitch;
    if (h.puppetSwing >= 0.0f) in.swing = h.puppetSwing;       // (another player's axe swing, on a server)
    if (h.activityClip >= 0) { in.activityClip = h.activityClip; in.activityTime = h.activityTime; }
    in.grounded     = h.grounded;
    in.crouching    = h.crouching;
    in.sprinting    = h.sprinting;
    in.flying       = h.flying;
    in.swimming     = h.swimming;
    in.swimSpeed    = Human::SWIM_SPEED;
    in.lying        = h.lying;
    in.combat       = combat;
    in.frozen       = h.freeze != Human::Freeze::None;
    in.stopped      = h.hitStop > 0.0f;
    in.walkSpeed    = Human::WALK_SPEED;
    in.sprintSpeed  = Human::SPRINT_SPEED;
    in.attack       = h.attack.active() ? h.attack.d : nullptr;
    in.attackT      = h.attack.t;
    in.guard        = h.guarding;
    in.shield       = h.guardStyle.shield;
    // hit reactions (game/CombatHits.h decides them; the animator shows them)
    in.react       = h.react;
    in.reactAge    = h.reactAge;
    in.reactLeft   = h.hitstun;
    in.reactDir    = h.reactDir;
    in.reactHigh   = h.reactBone == B_HEAD;
    in.guardBroken = h.guardBroke;
    in.exposed     = h.exposed;
    in.exposedFull = combat::EXPOSED_TIME;
    in.hurtCount   = h.hurtCount;
    in.hurtDir     = h.hurtDir;
    in.hurtOffset  = h.hurtPoint - h.position;
    in.hurtSize    = h.hurtSize;
    in.dead        = h.dead();
    if (h.ragdoll.isLimp()) in.down = h.ragdoll.limpTime();
    if (h.ragdoll.gettingUpFaceUp()) {
        in.getUp = h.ragdoll.recoverProgress();
        in.facingYawDeg = h.ragdoll.upYawDeg();          // the clip lies feet first, head behind
    }
    in.set = gAnimSets.get(h.animSet);
    if (h.rising > 0.0f && h.riseFor > 0.0f) in.rise = 1.0f - h.rising / h.riseFor;
    if (h.runCharge >= 0.0f && h.moveset) in.runCharge = h.moveset->runHeavyCharged ? h.moveset->runHeavyCharged : h.moveset->runHeavy;
    switch (h.move) {
    case Human::Move::Roll:
        in.move = AnimInput::Move::Roll;
        in.moveProgress = 1.0f - h.moveTimer / Human::ROLL_TIME;
        in.dodgeSide = h.dodgeSide;
        in.moveYawDeg = glm::degrees(std::atan2(h.moveDir.z, h.moveDir.x)); break;
    case Human::Move::Backstep:
        in.move = AnimInput::Move::Backstep;
        in.moveProgress = 1.0f - h.moveTimer / Human::BACKSTEP_TIME; break;
    case Human::Move::AirDodge:
        in.move = AnimInput::Move::AirDodge;
        in.moveProgress = 1.0f - h.moveTimer / Human::AIR_DODGE_TIME; break;
    default: break;
    }
    return in;
}
