// VoxelPhysics.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "VoxelPhysics.h"

auto VoxelPhysics::init(ChunkManager& w) -> bool {
        world = &w;

        // Which blocks stop a body. Comes from the "solid"
        // flag in blocks.toml — leaves, water, fire and
        // torches are not solid, so you pass through them.
        solid.assign(std::max<size_t>(gRegistry.size(), 1), 0);
        for (size_t id = 1; id < gRegistry.size(); id++)
            solid[id] = gRegistry.get((uint16_t)id).isSolid()
                        ? 1 : 0;
        // what can be swum in: fluids that don't burn (lava glows)
        swimmable.assign(solid.size(), 0);
        for (size_t id = 1; id < gRegistry.size(); id++) {
            const auto& d = gRegistry.get((uint16_t)id);
            swimmable[id] = d.isFluid() && !d.emitsLight() ? 1 : 0;
        }

        std::cout << "VoxelPhysics initialized\n";
        return true;
    }

auto VoxelPhysics::updateGrade(Human& h, float dt) -> void {
        glm::vec3 d = h.position - h.gradeFrom;
        float run = glm::length(glm::vec2(d.x, d.z));
        bool both = h.grounded && h.gradeGrounded;
        h.gradeFrom = h.position;
        h.gradeGrounded = h.grounded;
        if (run > 6.0f || std::fabs(d.y) > 8.0f) { h.gradeRise = h.gradeRun = h.grade = 0.0f; return; }   // a teleport
        if (!both) return;
        float k = std::min(1.0f, dt / 0.4f);
        h.gradeRise += (d.y - h.gradeRise) * k;
        h.gradeRun  += (run - h.gradeRun) * k;
        h.grade = h.gradeRun > 0.02f ? h.gradeRise / h.gradeRun : 0.0f;
    }

auto VoxelPhysics::moveHuman(Human& h, const HumanIntent& intent,
                   float dt) -> void {
        if (!world) return;
        h.waitingForWorld = false;
        // a perfect dodge against it: its time runs slow for a while
        if (h.slowed > 0.0f) { h.slowed -= dt; dt *= combat::PERFECT_RATE; }
        h.getUpGrace = std::max(0.0f, h.getUpGrace - dt);
        h.sinceLanded += dt;
        if (h.sinceLanded > 1.5f) h.combo = 0;
        if (!h.dead()) h.mana = std::min(h.maxMana, h.mana + h.manaRegen * dt);   // (mana: very slowly)
        h.manaShort = std::max(0.0f, h.manaShort - dt);
        h.focusIdle += dt;                                   // (unspent focus holds a while, then drains)
        if (h.focusIdle > combat::FOCUS_HOLD) h.focus = std::max(0.0f, h.focus - combat::FOCUS_DRAIN * dt);

        // ── Knocked down ──────────────────────────────────
        // Limp: the ragdoll carries the body (stepRagdoll moves
        // the capsule). Getting up: gravity, but no steering.
        if (h.ragdoll.isLimp() && !intent.fly) {
            h.velocity = glm::vec3(0.0f);
            h.grapple = GrappleState();                  // (knocked down: the rope's dropped)
            return;
        }
        // getting up: a dodge rolls out of it
        if (intent.dodge && !h.dead() && h.ragdoll.canRollOut()) h.ragdoll.rollOut();
        HumanIntent locked;
        locked.fly = intent.fly; locked.flyMove = intent.flyMove; locked.flyFast = intent.flyFast;
        // down, getting up, dead or reeling from a hit: no say in it
        // (what's pressed meanwhile is dropped, not saved for later)
        HumanIntent in = (h.ragdoll.controlsLocked() || h.dead() || h.hitstun > 0.0f) ? locked : intent;
        // spells on it (sim/SpellSystem.h): frozen, it can't move or act;
        // slowed or hasted, it goes slower or faster
        if (!h.statuses.empty() && !in.fly) {
            float k = h.statusSpeed();
            if (k <= 0.0f) { HumanIntent still; in = still; }
            else in.speedScale *= k;
        }
        if (h.dead()) h.attack = AttackState();

        // ── Fly mode: no gravity, no collision ────────────
        if (in.fly) {
            h.grapple = GrappleState();
            flyTick(h, in, dt);
            return;
        }
        if (h.flying) {
            // Just left fly mode — start from a standstill
            h.flying = false;
            h.resetMotion();
        }

        // ── Wait for the ground to exist ──────────────────
        // Chunks stream in on background threads. Until the
        // ones under the body arrive they read as empty air,
        // and moving now would mean falling through the world.
        if (!groundLoaded(h)) {
            h.waitingForWorld = true;
            return;
        }

        // ── Below the bottom of the world ─────────────────
        if (h.position.y < killY) {
            h.fellOutOfWorld = true;
            return;
        }

        // Inside solid ground (noclip flight, mode switch,
        // a block placed on top of you) → pop up and out
        unstick(h);

        // ── Hit-stop: a hit just landed (on it or by it) ──
        // The body holds still, its attack's clock too, for a few
        // hundredths of a second (game/CombatHits.h); then the
        // hit's shove, if any, carries it
        if (h.hitStop > 0.0f) {
            h.hitStop -= dt;
            if (h.attack.active()) h.attack.held = h.attack.kind == AttackKind::Cast ? (in.castHeld || in.heavyHeld) : in.heavyHeld;
            combat::queueCombo(h, in);                   // (a press as the hit lands: kept)
            if (h.hitStop > 0.0f) return;
            h.hitStop = 0.0f;
        }
        if (glm::dot(h.pendingShove, h.pendingShove) > 1e-4f || h.pendingLift != 0.0f) {
            h.velocity.x = h.pendingShove.x;
            h.velocity.z = h.pendingShove.z;
            if (h.pendingLift != 0.0f) { h.velocity.y = h.pendingLift; h.grounded = false; }
            h.pendingShove = glm::vec3(0.0f);
            h.pendingLift = 0.0f;
            h.shoveTime = h.pendingSlide > 0.0f ? h.pendingSlide : combat::SHOVE_TIME;
            h.pendingSlide = 0.0f;
        }
        // reeling: stuck until it runs out (held while in the air, so a
        // body in a juggle stays in it until it lands)
        if (h.hitstun > 0.0f) {
            h.reactAge += dt;
            h.hitstun = h.grounded ? h.hitstun - dt : std::max(h.hitstun - dt, 0.12f);
            if (h.hitstun <= 0.0f) { h.hitstun = 0.0f; h.react = React::None; }
        }

        updateCrouch(h, in, dt);

        // ── In the water ─────────────────────────────────
        probeWater(h);
        // (pulled out onto a bank: on its way up, not swimming; falling back, it swims again)
        if (h.climbedOut && (h.grounded || h.velocity.y < -2.0f || h.waterDepth <= 0.0f)) h.climbedOut = false;
        if (h.swimming && !h.climbedOut && !h.flier && !h.grapple.active() && h.freeze == Human::Freeze::None) {
            HumanIntent sw = in;
            if (!h.isPlayer() && !h.dead()) sw.jumpHeld = true;      // NPCs and beasts keep afloat on their own
            swimTick(h, sw, dt);
            // (swings drag through the water; the air's combos go on even with the feet on the bottom, where only a
            // plunge that got there counts as landed)
            const bool stands = h.grounded;
            if (h.attack.kind != AttackKind::AirHeavy) h.grounded = false;
            combat::advanceAttack(h, dt * Human::SWIM_ATTACK_RATE);
            h.grounded = stands;
            combat::regainStamina(h, dt);
            combat::regainPoise(h, dt);
            return;
        }

        // ── A flier (a flying monster): no gravity while alive ──
        if (h.flier && !h.dead()) {
            flierTick(h, in, dt);
            combat::regainPoise(h, dt);
            return;
        }

        // ── The grapple (game/Grapple.h): on the rope, it moves the body ──
        if (grappleTick(h, in, dt)) {
            combat::advanceAttack(h, dt);
            combat::regainStamina(h, dt);
            combat::regainPoise(h, dt);
            return;
        }

        // ── Freeze: hang in the air, momentum stored ──────
        // An attack breaks the freeze (the window it was made for)
        if (h.freeze != Human::Freeze::None) {
            h.freezeTimer -= dt;
            bool attack = h.moveset && ((in.attackLight && h.hasAirAttack) || in.attackHeavy);   // (the plunge: any time)
            if (h.freezeTimer > TIMER_EPSILON && !attack) return;
            releaseFreeze(h);
        }

        // ── One-shot requests ─────────────────────────────
        bool busy = (h.move == Human::Move::Roll ||
                     h.move == Human::Move::Backstep);

        // ── Attacks (game/Combat.h) ───────────────────────
        if (!combat::runCharge(h, in, dt)) combat::startAttack(h, in);
        bool attacking = h.attack.active();
        if (attacking) h.attack.held = h.attack.kind == AttackKind::Cast ? (in.castHeld || in.heavyHeld) : in.heavyHeld;
        h.guarding = in.guard && !attacking && h.grounded && h.move == Human::Move::None &&
                     (h.weaponDamage > 0.0f || h.guardStyle.shield) && h.exposed <= 0.0f;
        h.guardTime = h.guarding ? h.guardTime + dt : 0.0f;     // a hit just after raising it is parried

        // A dodge (or a jump) cancels a light attack any time but its hit window
        // (wind-up or recovery); a heavy, a plunge, a cast only from
        // their cancel_from (committed)
        auto dodgeCancels = [&]() {
            const AttackState& a = h.attack;
            const AttackDef& d = a.def();
            if (a.t >= d.cancelFrom) return true;
            if (a.kind == AttackKind::Light || a.kind == AttackKind::AirLight) return a.t < d.activeStart || a.t > d.activeEnd;
            return false;
        };
        bool canDodge = h.move == Human::Move::None && (!attacking || dodgeCancels());
        // a jump cancels the same way (out of a light's recovery into the air)
        if (in.jump && attacking && h.grounded && !busy && !h.hop.on && dodgeCancels() &&
            h.attack.kind != AttackKind::AirHeavy) { h.attack = AttackState(); attacking = false; }
        if (in.jump && !busy && !attacking && !h.hop.on) {
            if (h.grounded) {
                h.velocity.y = launchSpeed(Human::JUMP_HEIGHT);
                h.grounded   = false;
                // just after a launch: leap after it, to peak beside it
                // (Settings > Chase jump)
                if (combat::gChaseJump && h.chaseTime > 0.0f) {
                    const float rise = std::clamp(h.chaseAt.y + combat::CHASE_ABOVE - h.position.y, Human::JUMP_HEIGHT * 0.6f, Human::JUMP_HEIGHT * 2.0f);
                    h.velocity.y = launchSpeed(rise);
                    const float up = h.velocity.y / Human::GRAVITY;          // s to the peak
                    glm::vec2 to(h.chaseAt.x - h.position.x, h.chaseAt.z - h.position.z);
                    const float dist = glm::length(to), stop = Human::RADIUS * 2.0f + 3.0f;
                    if (dist > stop) { glm::vec2 v = to / dist * ((dist - stop) / up); h.velocity.x = v.x; h.velocity.z = v.y; }
                    h.chaseTime = 0.0f;
                }
                // a jump in a combo shows in the combo display
                if (!h.comboInputs.empty() && h.comboIdle < Human::COMBO_DROP && h.comboInputs.size() < 12) { h.comboInputs += 'J'; h.comboIdle = 0.0f; }
            } else if (h.canDoubleJump && h.hasDoubleJump) {
                h.hasDoubleJump = false;
                startFreeze(h, Human::Freeze::DoubleJump,
                            Human::DOUBLE_JUMP_FREEZE);
                return;
            }
        }

        if (in.dodge && canDodge) {
            glm::vec2 wish = wishDir(in);
            bool moving = (wish.x != 0.0f || wish.y != 0.0f);
            float cost = !h.grounded ? combat::AIRDODGE_STAMINA
                       : moving      ? combat::ROLL_STAMINA : combat::BACKSTEP_STAMINA;
            bool allowed = (h.grounded || h.hasAirDodge) && h.spend(cost);
            if (allowed && attacking) { h.attack = AttackState(); attacking = false; }

            if (!allowed) {
                // out of stamina: nothing
            } else if (h.grounded) {
                if (moving) {
                    // Roll the way you are moving
                    h.move      = Human::Move::Roll;
                    h.moveTimer = Human::ROLL_TIME;
                    h.moveDir   = glm::vec3(wish.x, 0, wish.y);
                    // across where it faces: a side hop; else a somersault
                    const glm::vec2 f = horizontal(h.facing), w = glm::normalize(wish);
                    const float ahead = glm::dot(w, f), side = glm::dot(w, glm::vec2(-f.y, f.x));
                    h.dodgeSide = std::abs(side) > std::abs(ahead) * 1.2f ? (side > 0.0f ? 1 : -1) : 0;
                } else {
                    // Standing still → hop straight back
                    glm::vec2 back = -horizontal(h.facing);
                    h.move      = Human::Move::Backstep;
                    h.moveTimer = Human::BACKSTEP_TIME;
                    h.moveDir   = glm::vec3(back.x, 0, back.y);
                }
            } else if (h.hasAirDodge) {
                // Aerial dodge: freeze first, burst after.
                // No direction held → straight up.
                h.hasAirDodge = false;
                h.moveDir = moving
                    ? glm::vec3(wish.x, 0, wish.y)
                    : glm::vec3(0, 1, 0);
                startFreeze(h, Human::Freeze::AirDodge,
                            Human::AIR_DODGE_FREEZE);
                return;
            }
        }

        // ── Horizontal velocity ───────────────────────────
        glm::vec2 wish  = wishDir(in);
        bool moving     = (wish.x != 0.0f || wish.y != 0.0f);
        updateGrade(h, dt);
        float speed     = (h.crouching ? Human::CROUCH_SPEED
                        : in.sprint   ? Human::SPRINT_SPEED
                                      : Human::WALK_SPEED) * in.speedScale
                          * (h.guarding ? combat::GUARD_SPEED : 1.0f)
                          * slopeFactor(h);
        // wading: slower the deeper (to the chest, where swimming starts)
        if (h.waterDepth > 0.0f && h.grounded)
            speed *= 1.0f - (1.0f - Human::WADE_SLOW) * std::clamp(h.waterDepth / (Human::SWIM_DEPTH * h.standHeight), 0.0f, 1.0f);
        h.sprinting = in.sprint && moving && !h.crouching && in.speedScale >= 1.0f;

        glm::vec2 vh(h.velocity.x, h.velocity.z);

        if (h.shoveTime > 0.0f && h.grounded) {
            // Shoved by a hit: sliding, easing out, no say in it
            h.shoveTime -= dt;
            vh *= std::exp(-dt * (h.hitstun > 0.0f ? combat::REACT_DECAY : combat::SHOVE_DECAY));   // a reaction slides further
        } else if (h.hop.on && !attacking) {
            // A hopper: still on the ground, moving only in the air
            hopTick(h, in, vh, dt);
        } else if (attacking) {
            // Committed: the attack moves the body
            const AttackDef& d = h.attack.def();
            glm::vec2 dir2(h.attack.dir.x, h.attack.dir.z);
            if (h.attack.kind == AttackKind::AirLight) {
                if (h.attack.t < d.activeEnd + 0.05f && !h.grounded && h.attack.hasAim) {
                    // homing in on a body (Simulation::aimAttacks): to the
                    // blade's reach of it, and level with it
                    glm::vec2 to(h.attack.aim.x - h.position.x, h.attack.aim.z - h.position.z);
                    const float dist = glm::length(to), stop = Human::RADIUS * 2.0f + d.reach * h.scale * 0.35f;
                    const float left = std::max(d.activeStart - h.attack.t, 0.08f);       // arrive as the blade does
                    vh = dist > stop ? to / dist * std::min((dist - stop) / left, combat::AIR_HOME_SPEED) : glm::vec2(0.0f);
                    h.velocity.y = std::clamp((h.attack.aim.y - h.position.y) / left, -combat::AIR_HOME_RISE, combat::AIR_HOME_RISE);
                } else if (h.attack.t < d.activeEnd + 0.05f && !h.grounded) vh = dir2 * combat::LURCH_SPEED;   // the lurch
                else vh *= std::exp(-dt * (h.grounded ? 12.0f : 3.0f));                             // then it slows
            } else if (h.attack.kind == AttackKind::AirHeavy) {
                vh = glm::vec2(0.0f);                                                   // straight down
            } else if (h.grounded && d.effect == "arrow") {
                // a bow drawn or loosed: it can still walk, slowly
                glm::vec2 target = wish * Human::WALK_SPEED * combat::BOW_MOVE * std::clamp(in.speedScale, 0.0f, 1.0f);
                vh += (target - vh) * std::min(1.0f, dt * 12.0f);
            } else if (h.grounded) {
                // root motion: the step, fast at first and stopping sharp
                // (its length: the attack's own, or to the target: aimAttacks)
                AttackState& a = h.attack;
                float span = d.lungeTo - d.lungeFrom;
                float S = a.stepLen >= 0.0f ? a.stepLen : d.stepDistance() * h.scale;   // (a giant's steps are longer)
                float v = 0.0f;
                if (span > 1e-3f && a.t >= d.lungeFrom && a.t <= d.lungeTo && !a.charging()) {
                    float u = (a.t - d.lungeFrom) / span, p = std::max(0.0f, d.stepCurve);
                    v = S / span * (p + 1.0f) * std::pow(1.0f - u, p) * a.speed;
                }
                vh = dir2 * v + a.carry;                                                // a sprint's speed carries on
                a.carry *= std::exp(-dt * combat::CARRY_DECAY);
                // Give movement back through recovery without overriding the strike.
                const bool light = a.kind == AttackKind::Light;
                if (h.isPlayer() && d.blade && (light || a.kind == AttackKind::Heavy)) {
                    float start = std::max(d.activeEnd, d.lungeTo);
                    float spanLeft = d.duration - start;
                    if (spanLeft > 0.001f && a.t > start) {
                        float u = (a.t - start) / spanLeft;
                        float regain = glm::smoothstep(light ? 0.0f : 0.38f, 1.0f, u);
                        vh = glm::mix(vh, wish * speed, regain);
                    }
                }
            }
        } else if (h.move == Human::Move::Roll ||
            h.move == Human::Move::Backstep) {
            // Committed direction until roll recovery. A roll bursts
            // off and eases out (the same distance on average)
            float moveSpeed = Human::BACKSTEP_DISTANCE / Human::BACKSTEP_TIME;
            if (h.move == Human::Move::Roll) {
                const float u = std::clamp(1.0f - h.moveTimer / Human::ROLL_TIME, 0.0f, 1.0f);
                // Integrate the speed curve over this tick, including a partial last tick.
                const float end = std::min(1.0f, u + dt / Human::ROLL_TIME);
                const float exponent = Human::ROLL_EASE + 1.0f;
                moveSpeed = Human::ROLL_DISTANCE * (std::pow(1.0f - u, exponent) -
                            std::pow(1.0f - end, exponent)) / std::max(dt, 1e-6f);
            }
            vh = glm::vec2(h.moveDir.x, h.moveDir.z) * moveSpeed;
            if (h.isPlayer() && h.move == Human::Move::Roll && moving) {
                // Commit through the invulnerable part, then blend into the held direction.
                float u = 1.0f - h.moveTimer / Human::ROLL_TIME;
                float blend = glm::smoothstep(combat::ROLL_IFRAME_TO, 1.0f, u);
                vh = glm::mix(vh, wish * speed, blend);
            }

        } else if (h.grounded) {
            // On the ground: head for the wanted velocity,
            // quickly. Also what brings you to a stop.
            glm::vec2 target = wish * speed;
            glm::vec2 diff   = target - vh;
            float len  = glm::length(diff);
            float step = h.groundAccel * dt;
            vh = (len <= step) ? target
                               : vh + diff * (step / len);

        } else if (moving) {
            // In the air: input can add speed in a direction
            // but never takes momentum away, so a dodge burst
            // or a running jump carries.
            float along = glm::dot(vh, wish);
            float add   = speed - along;
            if (add > 0.0f)
                vh += wish * std::min(Human::AIR_ACCEL * dt, add);
        }

        // ── Vertical velocity ─────────────────────────────
        // Exact for constant gravity, so a jump peaks at
        // exactly JUMP_HEIGHT whatever the tick rate
        float dy = 0.0f;
        float gravity = Human::GRAVITY;
        bool plunge = false;
        if (h.attack.kind == AttackKind::AirLight && h.attack.t < h.attack.def().activeEnd + 0.05f)
            gravity *= combat::LURCH_GRAVITY;                   // the lurch carries
        if (h.hitstun > 0.0f && !h.grounded && h.velocity.y < 12.0f && h.react != React::Slam)
            gravity *= combat::juggleGravity(h.juggles);        // knocked into the air: it hangs (less, the longer the juggle)
        if (h.attack.kind == AttackKind::AirHeavy && !h.attack.landed) {
            gravity = 0.0f;
            plunge = h.attack.plunging;
            h.velocity.y = plunge ? -combat::PLUNGE_SPEED : 0.0f;   // hang, then straight down
        }
        if (h.grounded && !(plunge && h.velocity.y > 0.0f)) {
            h.velocity.y = 0.0f;
        } else {
            dy = h.velocity.y * dt
               - 0.5f * gravity * dt * dt;
            h.velocity.y -= gravity * dt;
            if (h.velocity.y < -Human::MAX_FALL_SPEED && !plunge)
                h.velocity.y = -Human::MAX_FALL_SPEED;
        }

        glm::vec3 delta(vh.x * dt, dy, vh.y * dt);

        // Aerial dodge burst rides on top of normal motion
        if (h.move == Human::Move::AirDodge) {
            delta += h.moveDir * (Human::AIR_DODGE_DISTANCE /
                                  Human::AIR_DODGE_TIME * dt);
        }

        // ── Move, colliding with the world ────────────────
        bool wasGrounded = h.grounded;
        float fallSpeed = -h.velocity.y;
        h.velocity.x = vh.x;
        h.velocity.z = vh.y;
        float flatBefore = glm::length(vh);
        moveAndCollide(h, delta);
        // knocked into a wall: pinned to it a moment (a wall splat)
        if (h.hitstun > 0.0f && flatBefore > combat::WALL_SPEED &&
            glm::length(glm::vec2(h.velocity.x, h.velocity.z)) < flatBefore * 0.4f) {
            h.velocity.x = h.velocity.z = 0.0f;
            h.shoveTime = 0.0f;
            h.hitstun = std::max(h.hitstun, combat::WALL_PIN);
            h.wallHit = true;
        }

        // ── Stay on the ground going down small steps ─────
        if (wasGrounded && h.grounded) followGround(h);

        // ── Landing refills the air moves ─────────────────
        if (h.grounded) {
            h.hasDoubleJump = true;
            h.hasAirDodge   = true;
            h.hasAirAttack  = true;
            if (!wasGrounded && h.react == React::Slam && fallSpeed > 30.0f) {
                // driven into the ground: it bounces, still reeling
                h.velocity.y = combat::SLAM_BOUNCE;
                h.grounded = false;
                h.react = React::Stumble;
                h.hitstun = std::max(h.hitstun, 0.6f);
                h.wallHit = true;                                // (the same thud as a wall)
            }
            if (h.hitstun <= 0.0f) h.juggles = 0;
            if (h.attack.kind == AttackKind::AirHeavy && h.attack.plunging) {
                // the plunge lands: the slam (its hit window) starts now
                h.attack.plunging = false;
                h.attack.landed   = true;
                h.attack.t = h.attack.prevT = combat::SLAM_AT;
            }
        }

        // ── Finish a committed move ───────────────────────
        if (h.move != Human::Move::None) {
            h.moveTimer -= dt;
            if (h.moveTimer <= TIMER_EPSILON) {
                if (h.move != Human::Move::AirDodge) {
                    // Come out of a roll at normal speed, so
                    // it covers its distance and no more
                    h.velocity.x = wish.x * speed;
                    h.velocity.z = wish.y * speed;
                }
                h.move      = Human::Move::None;
                h.moveTimer = 0.0f;
            }
        }

        combat::advanceAttack(h, dt);
        combat::regainStamina(h, dt);
        combat::regainPoise(h, dt);
    }

auto VoxelPhysics::stepRagdoll(Human& h, float dt) -> void {
        Ragdoll& rd = h.ragdoll;
        if (h.slowed > 0.0f) dt *= combat::PERFECT_RATE;
        if (h.hitStop > 0.0f && !rd.simulating()) return;   // hit-stop: the knock waits till it ends
        if (!world || h.flying) {           // no body to knock about
            h.hits.clear();
            rd.reset();
            return;
        }
        if (h.noRagdoll) {                  // a blob: a hit is only a push
            h.mass = h.body.total();
            for (const Human::Hit& hit : h.hits) {
                h.velocity += hit.impulse / std::max(h.mass, 1.0f);
                if (hit.impulse.y > 0.0f) h.grounded = false;
            }
            h.hits.clear();
            rd.reset();
            return;
        }
        rd.setMass(h.body);
        h.mass = h.body.total();
        for (const Human::Hit& hit : h.hits) {
            // the capsule takes the push too (the ragdoll shows
            // it), unless the body is already down
            if (!rd.controlsLocked() && !hit.visual) {
                h.velocity += hit.impulse / std::max(h.mass, 1.0f);
                if (hit.impulse.y > 0.0f) h.grounded = false;
            }
            rd.hit(hit.point, hit.impulse, h.mass);
        }
        h.hits.clear();

        rd.step(dt, [this](int x, int y, int z) { return isSolid(x, y, z); }, drawnGround);

        if (rd.isLimp()) {
            // the capsule lies under the body, so the camera and
            // anything looking for the player follow it
            glm::vec3 p = rd.point(RP_PELVIS);
            h.position = glm::vec3(p.x, rd.bottom(), p.z);
            h.velocity = glm::vec3(0.0f);
            h.grounded = true;
            if (p.y < killY) {              // tumbled out of the world
                rd.reset();
                h.fellOutOfWorld = true;
            }
        }
        if (rd.takeStandUp()) {
            // back on its feet where it lies (or as near as fits)
            glm::vec3 p = rd.point(RP_PELVIS), spot;
            if (findStandingSpot(p.x, p.z, Human::RADIUS, Human::STAND_HEIGHT, spot))
                h.position = spot;
            h.velocity = glm::vec3(0.0f);
            h.getUpGrace = rd.recoverTime() + combat::GETUP_GRACE;   // untouchable getting up, and a moment after
        }
    }

auto VoxelPhysics::raycast(glm::vec3 origin,
                          glm::vec3 direction,
                          float maxDist) const -> RaycastResult {
        RaycastResult result;
        if (!world) return result;
        float len = glm::length(direction);
        if (len < 1e-6f) return result;
        glm::vec3 dir = direction / len;

        glm::ivec3 cell((int)std::floor(origin.x),
                        (int)std::floor(origin.y),
                        (int)std::floor(origin.z));
        glm::ivec3 step(0);
        glm::vec3  tMax(1e30f), tDelta(1e30f);

        for (int a = 0; a < 3; a++) {
            if (dir[a] > 0.0f) {
                step[a]   = 1;
                tDelta[a] = 1.0f / dir[a];
                tMax[a]   = ((float)cell[a] + 1.0f - origin[a])
                            / dir[a];
            } else if (dir[a] < 0.0f) {
                step[a]   = -1;
                tDelta[a] = -1.0f / dir[a];
                tMax[a]   = ((float)cell[a] - origin[a])
                            / dir[a];
            }
        }

        // from inside water, water doesn't stop it (else an eye under the surface aims at its own water, and the
        // third-person camera is pulled into the head); from outside, its surface does
        const bool inWater = waterAt(cell.x, cell.y, cell.z);
        float     t = 0.0f;
        glm::vec3 normal(0.0f);
        while (t <= maxDist) {
            uint16_t id = world->typeAtVoxel(
                cell.x, cell.y, cell.z);
            if (id != BLOCK_AIR && !(inWater && id < swimmable.size() && swimmable[id])) {
                result.hit      = true;
                result.blockPos = cell;
                result.blockID  = id;
                result.distance = t;
                result.position = origin + dir * t;
                result.normal   = normal;
                return result;
            }
            // Step into whichever neighbour the ray reaches first
            int a = (tMax.x < tMax.y)
                  ? (tMax.x < tMax.z ? 0 : 2)
                  : (tMax.y < tMax.z ? 1 : 2);
            t        = tMax[a];
            tMax[a] += tDelta[a];
            cell[a] += step[a];
            normal   = glm::vec3(0.0f);
            normal[a] = (float)-step[a];
        }
        return result;
    }

auto VoxelPhysics::findStandingSpot(float x, float z,
                          float radius, float height,
                          glm::vec3& out) const -> bool {
        if (!world) return false;
        static const float OFFSETS[9][2] = {
            {0,0}, {8,0}, {-8,0}, {0,8}, {0,-8},
            {8,8}, {-8,8}, {8,-8}, {-8,-8} };

        bool  found = false;
        for (const auto& o : OFFSETS) {
            float px = x + o[0], pz = z + o[1];
            int   vx = (int)std::floor(px);
            int   vz = (int)std::floor(pz);
            if (!world->isColumnLoaded(vx, vz)) continue;

            // Climb from the bottom of the world to the top
            // of the ground
            int y = 0;
            while (y < WORLD_HEIGHT && isSolid(vx, y, vz)) y++;
            if (y == 0) continue;   // nothing to stand on

            // Then up until the whole body fits
            glm::vec3 p(px, (float)y, pz);
            while (p.y < (float)WORLD_HEIGHT &&
                   overlaps(p, radius, height)) p.y += 1.0f;

            if (!found || p.y < out.y) {
                out   = p;
                found = true;
            }
        }
        return found;
    }

auto VoxelPhysics::hopTick(Human& h, const HumanIntent& in, glm::vec2& vh, float dt) -> void {
        Human::Hopper& hp = h.hop;
        // a jump asked for (its path: a ledge) is kept a moment: it
        // may come mid-hop or while it waits
        if (in.jump) hp.climbFor = 0.6f;
        hp.climbFor -= dt;
        if (!h.grounded) {                                // flying where it was thrown
            if (hp.climbing) vh = glm::vec2(hp.carryX, hp.carryZ);   // up a ledge: over the edge once clear of it
            return;
        }
        hp.climbing = false;
        if (hp.lunging) { hp.lunging = false; hp.wait = std::max(hp.wait, hp.every * 1.5f); }   // landed: a breath
        vh *= std::exp(-dt * 18.0f);
        hp.wait -= dt;
        float want = std::min(1.0f, glm::length(in.move));
        bool climb = hp.climbFor > 0.0f;
        if ((want < 0.2f && !climb) || hp.wait > 0.0f) return;
        if (climb) hp.climbFor = 0.0f;
        glm::vec2 dir = want > 1e-3f ? in.move / glm::length(in.move) : glm::vec2(0.0f);
        bool lunge = in.sprint && want >= 0.2f;
        float up = lunge ? hp.lungeHeight : climb ? hp.climb : hp.height;
        float along = lunge ? hp.lungeSpeed
                            : hp.speed * want * std::clamp(in.speedScale, 0.2f, 1.0f) * slopeFactor(h);
        vh = dir * along;
        h.velocity.y = launchSpeed(up);
        h.grounded = false;
        hp.wait = hp.every;
        hp.lunging = lunge;
        hp.climbing = climb && !lunge;
        hp.carryX = vh.x; hp.carryZ = vh.y;
        hp.hops++;
    }

auto VoxelPhysics::overlaps(glm::vec3 pos, float radius,
                  float height) const -> bool {
        int x0 = (int)std::floor(pos.x - radius);
        int x1 = (int)std::floor(pos.x + radius);
        int z0 = (int)std::floor(pos.z - radius);
        int z1 = (int)std::floor(pos.z + radius);
        int y0 = (int)std::floor(pos.y + SKIN);
        int y1 = (int)std::floor(pos.y + height - SKIN);
        float r2 = (radius - SKIN) * (radius - SKIN);

        for (int x = x0; x <= x1; x++)
        for (int z = z0; z <= z1; z++) {
            float nx = std::max((float)x,
                       std::min(pos.x, (float)x + 1.0f));
            float nz = std::max((float)z,
                       std::min(pos.z, (float)z + 1.0f));
            float dx = pos.x - nx, dz = pos.z - nz;
            if (dx * dx + dz * dz >= r2) continue;

            for (int y = y0; y <= y1; y++)
                if (isSolid(x, y, z)) return true;
        }
        return false;
    }

auto VoxelPhysics::groundLoaded(const Human& h) const -> bool {
        float m  = h.radius() + 2.0f;
        int   x0 = (int)std::floor(h.position.x - m);
        int   x1 = (int)std::floor(h.position.x + m);
        int   z0 = (int)std::floor(h.position.z - m);
        int   z1 = (int)std::floor(h.position.z + m);
        return world->isColumnLoaded(x0, z0) &&
               world->isColumnLoaded(x1, z0) &&
               world->isColumnLoaded(x0, z1) &&
               world->isColumnLoaded(x1, z1);
    }

auto VoxelPhysics::flierTick(Human& h, const HumanIntent& in, float dt) -> void {
        h.grapple = GrappleState();
        float top = in.sprint ? h.flyFast : h.flySpeed;
        glm::vec3 want = in.flyMove;
        float len = glm::length(want);
        if (len > 1.0f) want /= len;
        want *= top * std::clamp(in.speedScale, 0.0f, 1.0f);
        if (h.hitstun > 0.0f) want *= 0.2f;                  // knocked about: it drifts a moment
        glm::vec3 diff = want - h.velocity;
        float d = glm::length(diff), step = FLIER_ACCEL * dt;
        h.velocity = d <= step ? want : h.velocity + diff * (step / d);
        // a hit's shove carries it off its line for a moment
        if (glm::dot(h.pendingShove, h.pendingShove) > 1e-4f || h.pendingLift != 0.0f) {
            h.velocity += h.pendingShove + glm::vec3(0.0f, h.pendingLift, 0.0f);
            h.pendingShove = glm::vec3(0.0f); h.pendingLift = 0.0f;
        }
        h.grounded = false;
        moveAndCollide(h, h.velocity * dt);
        h.grounded = false;
        h.crouching = false;
        h.height = h.standHeight;
        if (h.attack.active()) combat::advanceAttack(h, dt);
    }

auto VoxelPhysics::playQueued(Human& h, const GrappleState& g) -> void {
        if (!(g.queuedLight || g.queuedHeavy || g.queuedItem)) return;
        HumanIntent q;
        q.attackLight = g.queuedLight && !g.queuedHeavy;
        q.attackHeavy = g.queuedHeavy;
        q.useItem = g.queuedItem;
        combat::startAttack(h, q);
    }

auto VoxelPhysics::grappleTick(Human& h, const HumanIntent& in, float dt) -> bool {
        GrappleState& g = h.grapple;
        // ── a throw ──
        if (in.grapple && h.grappleReach > 0.0f && !h.dead() && h.hitstun <= 0.0f && !h.lying &&
            glm::length(in.grappleAt - grapple::hand(h)) <= h.grappleReach * 1.1f) {
            g = GrappleState();
            g.phase = GrappleState::Phase::Throw;
            g.anchor = in.grappleAt;
            g.from = grapple::hand(h);
            g.on = in.grappleOn;
            g.swingable = !in.grappleOn || in.grappleSwing;
            g.speed = h.grappleSpeed > 0.0f ? h.grappleSpeed : 90.0f;
            g.reach = h.grappleReach;
            g.held = true;
            h.attack = AttackState();
            h.move = Human::Move::None;
            h.freeze = Human::Freeze::None;
        }
        if (!g.active()) return false;
        g.t += dt;
        if (h.dead() || h.hitstun > 0.0f || h.lying) { g = GrappleState(); return false; }
        if (!in.grappleHeld) g.held = false;
        // presses on the way: kept for the arrival (a lunge)
        if (in.attackLight) g.queuedLight = true;
        if (in.attackHeavy) g.queuedHeavy = true;
        if (in.useItem) {
            // a spell that may be cast mid-pull (when = grappling) goes now;
            // anything else waits for the arrival
            const ItemDef& it = gItems.get(in.useItem);
            const spell::Def* sd = it.spell.empty() ? nullptr : gSpells.find(it.spell);
            if (sd && (sd->when & spell::WHEN_GRAPPLE) && g.phase != GrappleState::Phase::Throw) combat::startAttack(h, in);
            else g.queuedItem = in.useItem;
        }
        glm::vec3 handAt = grapple::hand(h);
        glm::vec3 to = g.anchor - handAt;
        float d = glm::length(to);
        if (d > g.reach * grapple::SNAP) { g = GrappleState(); return false; }      // stretched past its reach
        glm::vec3 dir = d > 1e-3f ? to / d : glm::vec3(0, 1, 0);
        glm::vec2 flat(dir.x, dir.z);
        if (glm::length(flat) > 1e-3f) { flat = glm::normalize(flat); h.facing = glm::vec3(flat.x, 0.0f, flat.y); }

        // jump: let go, with a hop
        if (in.jump && g.phase != GrappleState::Phase::Throw) {
            releaseGrapple(h);
            h.velocity.y = std::max(h.velocity.y, 0.0f) + launchSpeed(Human::JUMP_HEIGHT * 0.7f);
            h.grounded = false;
            return false;
        }
        // a dodge: let go and dodge (the normal moves do it)
        if (in.dodge && g.phase != GrappleState::Phase::Throw) { releaseGrapple(h); return false; }

        switch (g.phase) {
        case GrappleState::Phase::Throw: {
            // the hook flies out; the body carries on as it was going
            // (no steering, no attacks: those wait for the arrival)
            float flight = glm::length(g.anchor - g.from) / grapple::THROW_SPEED;
            if (g.t < flight) {
                if (!h.grounded) h.velocity.y = std::max(h.velocity.y - Human::GRAVITY * dt, -Human::MAX_FALL_SPEED);
                else h.velocity *= std::exp(-dt * 10.0f);
                moveAndCollide(h, h.velocity * dt);
                return true;
            }
            g.phase = GrappleState::Phase::Zip;
            g.t = 0.0f;
            h.grounded = false;
            [[fallthrough]];
        }
        case GrappleState::Phase::Zip: {
            // held past a tap, from something it can swing from: a swing
            // (and clear of the ground: near it, it keeps pulling you up first)
            if (g.held && in.grappleHeld && g.swingable && g.t >= grapple::TAP && !h.grounded && !groundWithin(h, grapple::SWING_CLEAR)) {
                g.phase = GrappleState::Phase::Swing;
                g.length = std::max(d, grapple::SWING_MIN);
                // the rope goes taut now: only the speed across it is kept
                // (what was pulling it in is gone; no slack to fall through)
                h.velocity -= dir * glm::dot(h.velocity, dir);
                return swingStep(h, in, dt);
            }
            if (g.pull <= 0.0f) g.pull = std::max(0.0f, glm::dot(h.velocity, dir));   // (from how it was going that way)
            float speed = g.pull = std::min(g.speed, g.pull + grapple::ZIP_ACCEL * dt);
            // there? A point: the hand at it. A body: beside it (flat
            // distance; it's as tall as it is), in reach to hit it
            bool there;
            if (g.on) {
                float flatD = glm::length(glm::vec2(to.x, to.z));
                there = flatD - speed * dt <= grapple::LUNGE_STOP + h.radius() && std::fabs(to.y) < h.height;
            } else there = d - speed * dt <= grapple::ARRIVE;
            if (there) {
                // there
                if (!g.on) moveAndCollide(h, dir * std::max(0.0f, d - grapple::ARRIVE));
                GrappleState done = g;
                releaseGrapple(h);
                if (done.on) {
                    // a lunge: it stops short, in reach, and the attack pressed comes out
                    h.velocity = glm::vec3(flat.x, 0.0f, flat.y) * 10.0f + glm::vec3(0.0f, 4.0f, 0.0f);
                    playQueued(h, done);
                } else {
                    // a point: up over it with a hop, on the way you came
                    h.velocity = glm::vec3(flat.x, 0.0f, flat.y) * grapple::ARRIVE_CARRY +
                                 glm::vec3(0.0f, launchSpeed(grapple::ARRIVE_HOP), 0.0f);
                }
                h.grounded = false;
                return true;
            }
            h.velocity = dir * speed;
            glm::vec3 before = h.position;
            h.grounded = false;
            moveAndCollide(h, h.velocity * dt);
            float moved = glm::length(h.position - before);
            g.stuck = moved < speed * dt * 0.3f ? g.stuck + dt : 0.0f;
            if (g.stuck > grapple::STUCK_TIME) { releaseGrapple(h); h.velocity = glm::vec3(0.0f); return true; }
            return true;
        }
        case GrappleState::Phase::Swing:
            return swingStep(h, in, dt);
        default:
            return false;
        }
    }

auto VoxelPhysics::swingStep(Human& h, const HumanIntent& in, float dt) -> bool {
        GrappleState& g = h.grapple;
        if (!in.grappleHeld) { releaseGrapple(h); return false; }        // let go: off with its speed
        if (in.crouch) g.length = std::max(grapple::SWING_MIN, g.length - grapple::CLIMB_SPEED * dt);
        glm::vec3 v = h.velocity;
        v.y -= Human::GRAVITY * dt;
        glm::vec2 wish = wishDir(in);
        v += glm::vec3(wish.x, 0.0f, wish.y) * grapple::SWING_PUMP * dt;
        v *= 1.0f - grapple::SWING_DRAG * dt;
        const float up = h.height * grapple::HAND_UP;
        glm::vec3 c = h.position + glm::vec3(0.0f, up, 0.0f) + v * dt;
        glm::vec3 r = c - g.anchor;
        float rl = glm::length(r);
        if (rl > g.length && rl > 1e-3f) {
            glm::vec3 n = r / rl;
            c = g.anchor + n * g.length;
            float out = glm::dot(v, n);
            if (out > 0.0f) v -= n * out;                              // the rope takes what pulls away
        }
        float sp = glm::length(v);
        if (sp > grapple::MAX_SPEED) v *= grapple::MAX_SPEED / sp;
        h.velocity = v;
        h.grounded = false;
        moveAndCollide(h, c - glm::vec3(0.0f, up, 0.0f) - h.position);
        // feet down: still holding, it pulls you up off the ground again
        if (h.grounded) { g.phase = GrappleState::Phase::Zip; g.pull = 0.0f; g.t = 0.0f; }
        return true;
    }

auto VoxelPhysics::flyTick(Human& h, const HumanIntent& in, float dt) -> void {
        if (!h.flying) {
            h.flying = true;
            h.resetMotion();
        }
        float speed = in.flyFast ? Human::FLY_SPEED_FAST
                                 : Human::FLY_SPEED;
        float len = glm::length(in.flyMove);
        h.velocity = (len > 1e-6f)
            ? in.flyMove * (speed / len) : glm::vec3(0.0f);
        h.position += h.velocity * dt;
        h.grounded  = false;
        h.crouching = false;
        h.height    = h.standHeight;
        easeEye(h, dt);
    }

auto VoxelPhysics::unstick(Human& h) -> void {
        if (!overlaps(h, h.position)) return;
        glm::vec3 p = h.position;
        p.y = std::floor(p.y);
        for (int i = 0; i < VOXEL_DIM * 2; i++) {
            p.y += 1.0f;
            if (!overlaps(h, p)) {
                h.position = p;
                h.resetMotion();
                return;
            }
        }
    }

auto VoxelPhysics::updateCrouch(Human& h, const HumanIntent& in,
                      float dt) -> void {
        if (h.hop.on) {                                 // a hopper (a slime): no crouching
            h.crouching = false;
            h.height = h.standHeight;
            return;
        }
        if (in.crouch) {
            h.crouching = true;
            h.height    = Human::CROUCH_HEIGHT;
        } else if (h.crouching) {
            // Only stand up if there is headroom
            if (!overlaps(h.position, h.radius(),
                          h.standHeight)) {
                h.crouching = false;
                h.height    = h.standHeight;
            }
        }
        easeEye(h, dt);
    }

auto VoxelPhysics::easeEye(Human& h, float dt) -> void {
        float target = (h.crouching ? Human::eyeCrouch()
                                    : Human::eyeStand) * h.scale;
        float step = 40.0f * dt;
        float diff = target - h.eyeHeight;
        h.eyeHeight = (std::fabs(diff) <= step)
            ? target
            : h.eyeHeight + (diff > 0 ? step : -step);
    }

auto VoxelPhysics::releaseFreeze(Human& h) -> void {
        h.velocity = h.storedVelocity;

        if (h.freeze == Human::Freeze::DoubleJump) {
            // The boost REPLACES vertical speed, so the best
            // moment to press is the top of the jump (15 + 20
            // = 35 voxels). Horizontal momentum carries on.
            // Exception: already rising faster than the boost
            // (launched by something) → the boost is added.
            float boost = launchSpeed(Human::DOUBLE_JUMP_HEIGHT);
            if (h.storedVelocity.y > boost)
                h.velocity.y = h.storedVelocity.y + boost;
            else
                h.velocity.y = boost;

        } else if (h.freeze == Human::Freeze::AirDodge) {
            // Stored momentum resumes; the burst runs on top
            // of it for AIR_DODGE_TIME (moveDir already set)
            h.move      = Human::Move::AirDodge;
            h.moveTimer = Human::AIR_DODGE_TIME;
        }

        h.freeze      = Human::Freeze::None;
        h.freezeTimer = 0.0f;
    }

auto VoxelPhysics::moveAndCollide(Human& h, glm::vec3 delta) -> void {
        float biggest = std::max(std::fabs(delta.x),
                        std::max(std::fabs(delta.y),
                                 std::fabs(delta.z)));
        int steps = std::max(1,
            (int)std::ceil(biggest / MAX_SUBSTEP));
        glm::vec3 part = delta / (float)steps;

        for (int i = 0; i < steps; i++) {
            if (part.x != 0.0f) moveHorizontal(h, 0, part.x);
            if (part.z != 0.0f) moveHorizontal(h, 2, part.z);
            if (part.y != 0.0f) moveVertical(h, part.y);
        }
    }

auto VoxelPhysics::moveHorizontal(Human& h, int axis, float amount) -> void {
        glm::vec3 target = h.position;
        target[axis] += amount;

        if (!overlaps(h, target)) {
            h.position = target;
            return;
        }

        // Blocked. On the ground, try stepping up onto it:
        // rise one voxel at a time until the way is clear.
        if (h.grounded) {
            for (float rise = 1.0f; rise <= Human::STEP_UP;
                 rise += 1.0f) {
                glm::vec3 up = h.position;
                up.y += rise;
                if (overlaps(h, up)) break;   // ceiling in the way

                glm::vec3 over = up;
                over[axis] += amount;
                if (!overlaps(h, over)) {
                    h.position  = over;
                    h.stepJolt += rise;
                    return;
                }
            }
        }

        // A wall. Close the remaining gap, then stop.
        h.position = closest(h, h.position, target);
        h.velocity[axis] = 0.0f;
    }

auto VoxelPhysics::moveVertical(Human& h, float amount) -> void {
        glm::vec3 target = h.position;
        target.y += amount;

        if (!overlaps(h, target)) {
            h.position = target;
            if (amount > 0.0f) h.grounded = false;
            return;
        }

        h.position   = closest(h, h.position, target);
        h.velocity.y = 0.0f;

        if (amount < 0.0f) {
            // Landed. Voxel tops are whole numbers — rest
            // exactly on one.
            glm::vec3 snapped = h.position;
            snapped.y = std::floor(snapped.y + 0.5f);
            if (std::fabs(snapped.y - h.position.y) < 0.1f &&
                !overlaps(h, snapped))
                h.position = snapped;
            h.grounded = true;
        }
        // amount > 0: bumped your head — velocity is zeroed,
        // gravity takes over next tick
    }

auto VoxelPhysics::closest(const Human& h, glm::vec3 from,
                      glm::vec3 to) const -> glm::vec3 {
        for (int i = 0; i < 6; i++) {
            glm::vec3 mid = (from + to) * 0.5f;
            if (overlaps(h, mid)) to = mid;
            else                  from = mid;
        }
        return from;
    }

auto VoxelPhysics::followGround(Human& h) -> void {
        if (supported(h.position, h.height, h.radius())) return;

        for (float drop = 1.0f; drop <= Human::STEP_DOWN;
             drop += 1.0f) {
            glm::vec3 lower = h.position;
            lower.y -= drop;
            if (overlaps(h, lower)) break;
            if (supported(lower, h.height, h.radius())) {
                h.position  = lower;
                h.stepJolt -= drop;
                return;
            }
        }
        h.grounded = false;
    }

// ── Water (Eddie, 2026-12-21: "players should have to hold a in order not to sink") ──

auto VoxelPhysics::probeWater(Human& h) const -> void {
        h.waterDepth = 0.0f;
        if (!world || swimmable.empty()) { h.swimming = false; return; }
        const int x = (int)std::floor(h.position.x), z = (int)std::floor(h.position.z);
        const int feet = (int)std::floor(h.position.y + 0.05f);
        // water at the feet (or just under them: afloat between voxels), then up to its surface
        int y = feet;
        if (!waterAt(x, y, z)) {
            if (!waterAt(x, y - 1, z)) { h.swimming = false; return; }
            y--;
        }
        const int top = feet + 200;                          // (a deep lake's: the camera and the light go by it)
        while (y < top && waterAt(x, y + 1, z)) y++;
        if (y + 1 >= top) {                                  // under it all the way up: deep under
            h.waterTop = (float)top;
        } else {
            h.waterTop = (float)(y + 1);
        }
        h.waterDepth = std::max(0.0f, h.waterTop - h.position.y);
        // in over the chest: swimming; it stays so (a little shallower) until it stands on the bottom
        const float deep = Human::SWIM_DEPTH * h.standHeight;
        h.swimming = h.waterDepth > deep || (h.swimming && !h.grounded && h.waterDepth > deep - 2.5f);
    }

auto VoxelPhysics::swimTick(Human& h, const HumanIntent& in, float dt) -> void {
        // (an attack under way goes on in the water, a plunge from the air too: it slows, below)
        h.move = Human::Move::None; h.moveTimer = 0.0f;
        h.freeze = Human::Freeze::None;
        h.crouching = false; h.height = h.standHeight;
        h.sprinting = false; h.guarding = false;
        h.hasDoubleJump = h.hasAirDodge = h.hasAirAttack = true;

        // strokes: eased toward the way it means to go (the water drags)
        const glm::vec2 wish = wishDir(in);
        const float top = (in.sprint ? Human::SWIM_SPRINT : Human::SWIM_SPEED) * std::clamp(in.speedScale, 0.0f, 1.0f);
        glm::vec2 vh(h.velocity.x, h.velocity.z);
        vh += (wish * top - vh) * std::min(1.0f, dt * 3.5f);

        // up and down: holding the button keeps it afloat (head and shoulders out), else it sinks
        const float floatY = h.waterTop - Human::FLOAT_DEPTH * h.standHeight;
        float vy = h.velocity.y;
        if (in.jumpHeld) {
            const float want = std::clamp((floatY - h.position.y) * 4.0f, -Human::SINK_SPEED, Human::RISE_SPEED);
            vy += (want - vy) * std::min(1.0f, dt * 6.0f);
        } else {
            vy += (-Human::SINK_SPEED - vy) * std::min(1.0f, dt * 2.0f);
        }
        // a plunge (its slam not landed yet): it hangs, then drives down, slowing by how far it has come through the
        // water (Eddie, 2026-12-21: it "should slow then stop if it goes deep enough in water"). In from the air it
        // keeps the speed it had; begun afloat it starts at SWIM_PLUNGE. Under PLUNGE_STOP it's spent, with no slam;
        // on the bottom before that, it slams as on land (advanceAttack)
        if (h.attack.kind == AttackKind::AirHeavy && !h.attack.landed) {
            vh = glm::vec2(0.0f);
            if (!h.attack.plunging) vy = 0.0f;
            else {
                const float was = -h.velocity.y;
                const float v = was < 1.0f ? Human::SWIM_PLUNGE : was * std::exp(-was * dt / Human::PLUNGE_DRAG);
                vy = -v;
                if (v < Human::PLUNGE_STOP) h.attack = AttackState();
            }
        }
        h.velocity = glm::vec3(vh.x, vy, vh.y);

        // attacks in the water are the air's (Eddie: "make the swimming combat set the same as the air combat set.
        // Limited moves. More expected outcomes"): light the air lights, heavy the plunge, spells as cast in the air;
        // their clock runs at SWIM_ATTACK_RATE (moveHuman). NPCs only cut: a plunge would take them to the bottom
        if (in.attackLight || in.attackHeavy || in.useItem || in.special) {
            HumanIntent at = in;
            if (!h.isPlayer() && at.attackHeavy) { at.attackHeavy = false; at.attackLight = true; }
            const glm::vec3 v = h.velocity; const bool g = h.grounded;
            h.grounded = false;
            combat::startAttack(h, at);
            h.grounded = g;
            h.velocity = h.attack.kind == AttackKind::AirHeavy && !h.attack.landed && !h.attack.plunging ? glm::vec3(0.0f) : v;   // (no lurch up out of the water)
        }
        if (h.attack.active()) h.attack.held = h.attack.kind == AttackKind::Cast ? (in.castHeld || in.heavyHeld) : in.heavyHeld;

        // (on the bottom it stays grounded, so it steps up a ledge as it would on land)
        const glm::vec3 from = h.position;
        moveAndCollide(h, h.velocity * dt);
        if (h.grounded && !supported(h.position, h.height, h.radius())) h.grounded = false;     // (off a ledge down there)

        // climbing out (Eddie: "there's no easy transition out of the water"): swimming into a bank or a step,
        // getting less than half as far as it meant to. Afloat: anything up to CLIMB_OUT over the water; under it,
        // only a step it could walk up (STEP_OUT)
        const float meant = glm::dot(vh, wish) * dt;
        const float got = glm::dot(glm::vec2(h.position.x - from.x, h.position.z - from.z), wish);
        const bool blocked = glm::length(wish) > 0.1f && meant > 1e-4f && got < meant * 0.5f;
        const bool afloat = h.position.y > floatY - 1.5f;
        if (blocked) {
            const glm::vec2 ahead = glm::vec2(h.position.x, h.position.z) + wish * (h.radius() + 1.0f);
            const int ax = (int)std::floor(ahead.x), az = (int)std::floor(ahead.y);
            const int hi = afloat ? (int)std::floor(h.waterTop + Human::CLIMB_OUT) : (int)std::floor(h.position.y + Human::STEP_OUT);
            const int lo = (int)std::floor(h.position.y);
            for (int y = hi; y >= lo; y--) {
                if (!isSolid(ax, y, az)) continue;
                // the bank's top, with room to stand on it
                bool room = true;
                for (int k = 1; k <= (int)std::ceil(h.standHeight * 0.5f); k++) room = room && !isSolid(ax, y + k, az);
                if (room) {
                    const float rise = (float)(y + 1) - h.position.y + 1.0f;
                    h.velocity.y = launchSpeed(std::max(rise, 1.0f));
                    h.velocity.x = wish.x * Human::WALK_SPEED * 0.5f;
                    h.velocity.z = wish.y * Human::WALK_SPEED * 0.5f;
                    h.swimming = false;
                    h.climbedOut = true;
                }
                break;
            }
        }
    }
