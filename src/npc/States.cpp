// States.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "States.h"

auto npcstates::Idle::tick(Npc& n, NpcWorld& w, float dt) -> void {
        if (!n.type || !n.type->wander) {
            // stand; drift back home if pushed away
            if (glm::length(glm::vec2(n.position.x - n.home.x, n.position.z - n.home.z)) > 3.0f) n.walkTo(w, n.home, 0.5f);
            else n.face(n.position + n.homeFacing);
            return;
        }
        if (going) {
            if (n.walkTo(w, goal, 0.45f) < 1.5f || n.inState > 12.0f) { going = false; wait = n.randRange(2.0f, 6.0f); n.inState = 0; }
            return;
        }
        wait -= dt;
        if (wait <= 0.0f) {
            float a = n.randRange(0.0f, 6.2832f), r = n.randRange(0.3f, 1.0f) * n.type->wanderRadius;
            goal = n.home + glm::vec3(std::cos(a) * r, 0, std::sin(a) * r);
            going = true;
            n.inState = 0;
        }
    }

auto npcstates::Patrol::tick(Npc& n, NpcWorld& w, float dt) -> void {
        if (pause > 0.0f) { pause -= dt; return; }
        glm::vec3 to = n.patrol[(size_t)n.patrolAt % n.patrol.size()];
        if (n.walkTo(w, to, 0.5f) < 2.0f || n.inState > 30.0f) {
            n.patrolAt = (n.patrolAt + 1) % (int)n.patrol.size();
            pause = n.randRange(1.0f, 3.0f);
            n.inState = 0;
        }
    }

auto npcstates::Alert::tick(Npc& n, NpcWorld& w, float) -> void {
        n.face(n.lastKnown);
        if (n.inState < decideIn) return;
        // decide
        Human* t = w.find(n.target);
        bool sees = n.seesTarget && t && !t->dead();
        if (!n.hasState("combat")) { brain::change(n, w, sees && n.hasState("flee") ? "flee" : "return"); return; }
        if (sees) {
            // a battle cry first, if it has one and it's ready
            if (n.type && n.type->cryRange > 0.0f && w.now() >= n.cryReadyAt) {
                Noise c;
                c.kind = Noise::Kind::BattleCry;
                c.at = n.position;
                c.range = n.type->cryRange;
                c.source = n.uuid;
                c.faction = n.faction;
                c.about = n.target;
                c.aboutAt = n.lastKnown;
                w.latestCrumb(n.target, c.aboutAt);              // where the player is now (their last breadcrumb)
                w.makeNoise(c);
                n.cryReadyAt = w.now() + n.type->cryCooldown;
            }
            brain::change(n, w, "combat");
        } else brain::change(n, w, "search");
    }

auto npcstates::Combat::tick(Npc& n, NpcWorld& w, float dt) -> void {
        Human* t = w.find(n.target);
        if (!t || t->dead() || !w.hostile(n, *t)) { n.target = 0; brain::change(n, w, "return"); return; }
        if (!n.seesTarget && w.now() - n.lastSeenAt > LOSE_AFTER) { brain::change(n, w, "search"); return; }
        if (n.type && n.type->leash > 0.0f &&
            glm::length(glm::vec2(n.position.x - n.home.x, n.position.z - n.home.z)) > n.type->leash) {
            n.target = 0; brain::change(n, w, "return"); return;
        }
        if (!n.openedCombat && n.type && n.type->openingRoar>0) {
            n.openedCombat=true;
            n.roarLeft=n.type->openingRoar;
        }
        if (n.roarLeft>0) {
            n.intent=HumanIntent{};
            auto d=t->position-n.position;
            d.y=0;
            if (glm::dot(d,d)>.001f) n.facing=glm::normalize(d);
            return;
        }
        fight(n, w, *t, dt);
    }

auto npcstates::Combat::onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) -> bool {
        if (e.kind == K::Damaged) {
            // hit by an enemy: that's who it's after now (not by a friend's stray swing)
            if (Human* h = w.find(e.who); h && w.hostile(n, *h)) brain::know(n, w, e.who, h->position);
            return true;
        }
        if (e.kind == K::AllyDied) {
            // their leader: those with it lose their nerve a while
            if (const Human* d = w.find(e.who); d && !d->isPlayer() && static_cast<const Npc*>(d)->type && static_cast<const Npc*>(d)->type->leader && !(n.type && n.type->leader)) {
                shaken = n.randRange(4.0f, 7.0f); w.releaseAttack(n); n.shaken = true;
            }
            return true;
        }
        if (e.kind == K::SawEnemy || e.kind == K::HeardNoise) return true;   // busy
        return false;
    }

auto npcstates::Combat::debug(const Npc& n) const -> std::string {
        static const char* S[] = { "approach", "circle", "attack", "guard", "recover" };
        if (n.type && n.type->style == "boss")
            return std::string("combat: boss") + (n.phaseThree ? " phase 3" : n.phaseTwo ? " phase 2" : " phase 1") + (sub == Sub::Recover && subTime > 0.0f ? " (waiting)" : "") +
                   (chargeWait > 0.0f ? " charge in " + std::to_string((int)std::ceil(chargeWait)) + "s" : " charge ready");
        if (n.type && n.type->style == "ranged" && !onSidearm)
            return std::string("combat: ranged ") + (drawFor > 0.0f ? "drawing" : backing > 0.0f ? "backing off" : "shooting");
        return std::string("combat: ") + S[(int)sub] + (onSidearm ? " (sidearm)" : "");
    }

auto npcstates::Combat::castSpell(Npc& n, const Human& t, float dist, float dt) -> bool {
        n.castWait -= dt;
        if (n.castWait > 0.0f || !n.seesTarget || n.attack.active() || n.swing >= 0) return false;
        for (const NpcType::Cast& c : n.type->casts) {
            if (dist < c.rangeMin || dist > c.rangeMax) continue;
            const AttackDef* a = gSpells.attack(c.spell);
            if (!a) continue;
            n.castWait = c.every * n.randRange(0.7f, 1.3f);
            n.face(t.position);
            n.intent.special = a;
            n.intent.move = glm::vec2(0.0f);
            n.intent.flyMove = glm::vec3(0.0f);
            return true;
        }
        n.castWait = 0.5f;
        return false;
    }

auto npcstates::Combat::flyerFight(Npc& n, NpcWorld& w, const Human& t, float dt) -> void {
        HumanIntent& in = n.intent;
        glm::vec3 tp = (n.seesTarget ? t.position : n.lastKnown) + glm::vec3(0.0f, t.height * 0.5f, 0.0f);
        glm::vec3 off = tp - (n.position + glm::vec3(0.0f, n.height * 0.5f, 0.0f));
        float d3 = glm::length(off);
        glm::vec2 flat(off.x, off.z);
        if (glm::length(flat) > 1e-3f) { flat = glm::normalize(flat); n.facing = glm::vec3(flat.x, 0.0f, flat.y); }
        if (n.swing >= 0) { in.flyMove = glm::vec3(0.0f); return; }       // mid-swing: it hangs there
        float reach = 8.0f;
        if (n.type) for (const NpcType::Swing& sw : n.type->swings) reach = std::max(reach, sw.reach);
        float hover = n.type ? n.type->hover * 0.6f : 10.0f;
        auto toward = [&](glm::vec3 goal, float ease) {
            glm::vec3 d = goal - n.position;
            float l = glm::length(d);
            in.flyMove = l > 1e-3f ? d / std::max(l, ease) : glm::vec3(0.0f);
        };
        bool attackingNow = n.swing >= 0 || sub == Sub::Attack;
        if (!attackingNow && wasAttacking) w.releaseAttack(n);
        wasAttacking = attackingNow;
        in.sprint = false;
        in.speedScale = 1.0f;
        switch (sub) {
        case Sub::Approach:
        case Sub::Circle:
        case Sub::Guard: {
            orbit += side * 0.5f * dt;
            glm::vec3 ring(std::cos(orbit), 0.0f, std::sin(orbit));
            if (sub == Sub::Approach) {                   // first: round to where it is now
                glm::vec3 fromT = n.position - tp; fromT.y = 0.0f;
                if (glm::length(fromT) > 1e-3f) orbit = std::atan2(fromT.z, fromT.x);
                to(Sub::Circle, n.randRange(1.5f, 3.0f));
            }
            toward(tp + ring * FLY_RING + glm::vec3(0.0f, hover, 0.0f), 8.0f);
            in.speedScale = 0.8f;
            if (subTime <= 0.0f) {
                float aggression = n.type ? n.type->aggression : 0.7f;
                if (n.seesTarget && n.rand01() < aggression && w.requestAttack(n)) to(Sub::Attack, 3.0f);
                else { if (n.rand01() < 0.35f) side = -side; to(Sub::Circle, n.randRange(1.0f, 2.5f)); }
            }
            break;
        }
        case Sub::Attack: {
            // the dive: straight at it, fast
            if (subTime <= 0.0f) { w.releaseAttack(n); to(Sub::Recover, 1.0f); break; }
            toward(tp, 1.0f);
            in.sprint = true;
            if (d3 <= reach * 0.75f && n.type && !n.type->swings.empty()) {
                const auto& sws = n.type->swings;
                float total = 0.0f;
                for (const NpcType::Swing& sw : sws) total += sw.weight;
                float r = n.rand01() * total;
                int k = 0;
                for (; k + 1 < (int)sws.size(); k++) { if (r < sws[k].weight) break; r -= sws[k].weight; }
                n.startSwing(k, w.now());
                in.flyMove = glm::vec3(0.0f);
                n.velocity *= 0.3f;
                to(Sub::Recover, n.randRange(1.0f, 1.6f));
            }
            break;
        }
        case Sub::Recover:
            // climbs away to circle again
            toward(n.position + glm::vec3(-flat.x * 10.0f, 12.0f, -flat.y * 10.0f), 6.0f);
            in.speedScale = 0.9f;
            if (subTime <= 0.0f) to(Sub::Circle, n.randRange(1.0f, 2.0f));
            break;
        }
    }

auto npcstates::Combat::bossFight(Npc& n, NpcWorld& w, const Human& t, float dist, glm::vec2 dir, float dt) -> void {
        HumanIntent& in = n.intent;
        const NpcType& ty = *n.type;
        in.guard = false; in.dodge = false; in.sprint = false;
        chargeWait -= dt;
        bool finalPhase=ty.phaseThree>0 && n.health<=n.maxHealth*ty.phaseThree;
        if ((!n.phaseTwo && (ty.phaseThree>0 ? n.health<=n.maxHealth*ty.phase : n.health<n.maxHealth*ty.phase))
            || (!n.phaseThree && finalPhase)) {
            bool storm=!n.phaseTwo && !ty.stormStrike.empty();
            if (storm) {
                finalPhase=false;
                n.stormAge=0;
                n.stormMarker=0;
                n.nextRain=0;
                n.untouchable=true;
                n.velocity=glm::vec3(0);
                n.intent=HumanIntent{};
                n.hitstun=0;
                n.react=React::None;
                n.pendingLift=n.pendingSlide=0;
            }
            n.phaseTwo = true;
            n.phaseThree=finalPhase;
            n.attackSpeed=finalPhase ? ty.phaseThreeSpeed : ty.phaseSpeed;
            comboLeft=0;
            n.poise = n.maxPoise;
            n.attack = AttackState();
            to(Sub::Recover, storm ? 0.f : ROAR);
            in.move = glm::vec2(0.0f);
            return;
        }
        // mid-swing: maybe the combo's second cut
        if (n.attack.active()) {
            const AttackDef& d = n.attack.def();
            if (comboLeft > 0 && d.comboFrom >= 0.0f && n.attack.t >= d.activeEnd && !n.attack.queuedLight) { in.attackLight = true; comboLeft--; }
            in.move = glm::vec2(0.0f);
            return;
        }
        if (n.move != Human::Move::None || n.hitstun > 0.0f) return;
        const float reach = FIGHT_RANGE * n.scale;
        const bool targetDown = t.ragdoll.controlsLocked() || t.getUpGrace > 0.0f;
        glm::vec3 tp = n.seesTarget ? t.position : n.lastKnown;
        // between moves: a slow walk at it
        if (sub == Sub::Recover && subTime > 0.0f) {
            if (dist > reach * 0.8f && subTime < ROAR - 0.2f) { n.walkTo(w, tp, 0.45f, false, reach * 0.7f); }
            else in.move = glm::vec2(0.0f);
            return;
        }
        const glm::vec3 eye = n.position + glm::vec3(0.0f, n.height * 0.6f, 0.0f);
        const bool line = n.seesTarget && w.clearLine(eye, t.position + glm::vec3(0.0f, t.height * 0.5f, 0.0f));
        const bool p2 = n.phaseTwo;
        const float r = n.rand01();
        bool went = false;
        if (!targetDown && line) {
            if (dist <= reach) {
                if (n.openingHeavy) {
                    in.attackHeavy=true;
                    n.openingHeavy=false;
                    comboLeft=0;
                } else if (r < 0.62f) { in.attackLight = true; comboLeft = (p2 || n.rand01() < 0.45f) ? 1 : 0; }
                else in.attackHeavy = true;
                went = true;
            } else if (dist >= CHARGE_FROM && chargeWait <= 0.0f && n.moveset && n.moveset->special("gs_charge")) {
                in.special = n.moveset->special("gs_charge");
                chargeWait = CHARGE_EVERY * (p2 ? 0.7f : 1.0f);
                went = true;
            } else if (!n.openingHeavy && dist <= SLAM_UPTO && r < (p2 ? 0.035f : 0.02f)) {        // now and then from out there
                in.attackHeavy = true;
                went = true;
            }
        }
        if (went) {
            in.move = glm::vec2(0.0f);
            n.facing = glm::vec3(dir.x, 0.0f, dir.y);
            to(Sub::Recover, p2 ? n.randRange(0.25f, 0.7f) : n.randRange(0.6f, 1.3f));
            return;
        }
        // closing in
        if (dist > reach * 0.85f) n.walkTo(w, tp, 0.55f, false, reach * 0.7f);
        else in.move = glm::vec2(0.0f);
    }

auto npcstates::Combat::rangedFight(Npc& n, NpcWorld& w, const Human& t, float dist, glm::vec2 dir, glm::vec2 left, float dt) -> bool {
        HumanIntent& in = n.intent;
        const NpcType& ty = *n.type;
        const bool busy = n.attack.active() || n.move != Human::Move::None;
        const bool hasSide = !ty.sidearm.empty();
        // sidearm out, or back to the bow
        if (!busy && hasSide) {
            if (!onSidearm && (dist < CORNERED || stuckFor > STUCK_AFTER)) {
                wield(n, ty.sidearm); onSidearm = true; stuckFor = 0.0f; drawFor = 0.0f;
                to(Sub::Attack, 2.0f);
            } else if (onSidearm && dist > ty.rangeMin * 0.8f) {
                wield(n, n.mainWeapon); onSidearm = false; shotWait = n.randRange(0.2f, 0.6f);
            }
        }
        if (onSidearm) return false;
        in.guard = false;
        in.heavyHeld = false;
        // drawing: hold it, then let go
        if (n.attack.active()) {
            if (n.attack.d && n.attack.d->chargeAt >= 0.0f && drawFor > 0.0f) {
                drawFor -= dt;
                in.heavyHeld = drawFor > 0.0f;
            }
            in.move = glm::vec2(0.0f);
            return true;
        }
        drawFor = 0.0f;
        if (busy) return true;
        const glm::vec3 eye = n.position + glm::vec3(0.0f, n.height * 0.78f, 0.0f);
        const glm::vec3 aimAt = t.position + glm::vec3(0.0f, t.height * 0.55f, 0.0f);
        const bool line = n.seesTarget && w.clearLine(eye, aimAt);
        const bool targetDown = t.ragdoll.controlsLocked() || t.getUpGrace > 0.0f;
        shotWait -= dt;
        // too far, or no shot from here: closer
        if (!line || dist > ty.rangeMax) {
            glm::vec3 tp = n.seesTarget ? t.position : n.lastKnown;
            n.walkTo(w, tp, 1.0f, dist > ty.rangeMax * 1.5f && n.stamina > 40.0f, std::min(ty.rangeMin, dist * 0.7f));
            backing = stuckFor = 0.0f;
            return true;
        }
        if (dist < ty.rangeMin) {
            // too close: back off (sideways a little), and notice a wall behind
            in.move = -dir * 0.9f + left * side * 0.3f;
            in.speedScale = 1.0f;
            in.sprint = false;
            backing += dt;
            float moving = glm::length(glm::vec2(n.velocity.x, n.velocity.z));
            stuckFor = moving < 3.0f && backing > 0.2f ? stuckFor + dt : std::max(0.0f, stuckFor - dt);
            // close enough to shoot anyway when it's had a moment
            if (dist > CORNERED * 1.6f && shotWait <= 0.0f && !targetDown && n.rand01() < 0.02f) {
                in.attackLight = true;
                shotWait = n.randRange(ty.shotGapMin, ty.shotGapMax);
            }
            return true;
        }
        backing = stuckFor = 0.0f;
        // in range: drift sideways, now and then the other way
        in.move = left * side * 0.45f;
        in.speedScale = 0.5f;
        in.sprint = false;
        if (subTime <= 0.0f) { if (n.rand01() < 0.4f) side = -side; subTime = n.randRange(0.8f, 2.0f); }
        if (shotWait <= 0.0f && !targetDown) {
            if (n.rand01() < 0.2f) in.attackLight = true;                    // a quick one
            else { in.attackHeavy = true; in.heavyHeld = true; drawFor = n.randRange(ty.drawMin, ty.drawMax); }
            in.move = glm::vec2(0.0f);
            shotWait = n.randRange(ty.shotGapMin, ty.shotGapMax);
        }
        return true;
    }

auto npcstates::Combat::casterFight(Npc& n, NpcWorld& w, const Human& t, float dist, glm::vec2 dir, glm::vec2 left, float dt) -> bool {
        HumanIntent& in = n.intent;
        const NpcType& ty = *n.type;
        if (n.attack.active() && n.attack.kind == AttackKind::Cast) { in.move = glm::vec2(0.0f); return true; }      // (casting)
        if (n.attack.active() || n.move != Human::Move::None) return true;
        const glm::vec3 eye = n.position + glm::vec3(0.0f, n.height * 0.78f, 0.0f);
        const bool line = n.seesTarget && w.clearLine(eye, t.position + glm::vec3(0.0f, t.height * 0.55f, 0.0f));
        const bool down = t.ragdoll.controlsLocked() || t.getUpGrace > 0.0f;
        n.castWait -= dt;
        if (!line || dist > ty.rangeMax) {
            n.walkTo(w, n.seesTarget ? t.position : n.lastKnown, 1.0f, dist > ty.rangeMax * 1.5f && n.stamina > 40.0f, std::min(ty.rangeMin, dist * 0.7f));
            backing = stuckFor = 0.0f;
            return true;
        }
        if (n.castWait <= 0.0f && !down && shaken <= 0.0f) {
            const NpcType::Cast* can[8]; int k = 0;
            for (const NpcType::Cast& c : ty.casts) if (k < 8 && dist >= c.rangeMin && dist <= c.rangeMax && gSpells.attack(c.spell)) can[k++] = &c;
            if (k) {
                const NpcType::Cast& c = *can[std::min(k - 1, (int)(n.rand01() * (float)k))];
                n.castWait = c.every * n.randRange(0.75f, 1.25f);
                n.face(t.position); in.special = gSpells.attack(c.spell); in.move = glm::vec2(0.0f);
                return true;
            }
            n.castWait = 0.3f;
        }
        // caught close: its weapon, till there's room again
        if (dist < ty.fightWith.reach + 1.0f || (onSidearm && dist < ty.rangeMin * 0.8f) || stuckFor > STUCK_AFTER) { onSidearm = true; stuckFor = std::max(0.0f, stuckFor - dt); return false; }
        onSidearm = false;
        if (dist < ty.rangeMin) {
            in.move = -dir * 0.9f + left * side * 0.35f; in.speedScale = 1.0f; in.sprint = false;
            backing += dt;
            const float moving = glm::length(glm::vec2(n.velocity.x, n.velocity.z));
            stuckFor = moving < 3.0f && backing > 0.2f ? stuckFor + dt : std::max(0.0f, stuckFor - dt);
            return true;
        }
        backing = stuckFor = 0.0f;
        in.move = left * side * 0.45f; in.speedScale = 0.5f; in.sprint = false;
        if (subTime <= 0.0f) { if (n.rand01() < 0.4f) side = -side; subTime = n.randRange(0.8f, 2.0f); }
        return true;
    }

auto npcstates::Combat::fight(Npc& n, NpcWorld& w, const Human& t, float dt) -> void {
        HumanIntent& in = n.intent;
        // it goes by what it knows: where it sees the target, or
        // where it last saw it
        glm::vec3 tp = n.seesTarget ? t.position : n.lastKnown;
        glm::vec2 off(tp.x - n.position.x, tp.z - n.position.z);
        float dist = glm::length(off);
        glm::vec2 dir = dist > 1e-3f ? off / dist : glm::vec2(0, -1);
        glm::vec2 left(dir.y, -dir.x);
        // turns to face the target, at its own speed: a quick sidestep
        // round it gets you a moment at its flank (an attack locks its own way)
        {
            float turn = glm::radians((n.type ? n.type->turnSpeed : 540.0f) * dt);
            if (n.swing >= 0 && n.type && n.swing < (int)n.type->swings.size() && n.swingT > n.type->swings[n.swing].track) turn = 0.0f;   // (its way is set: step out of it)
            float now = std::atan2(n.facing.z, n.facing.x), want = std::atan2(dir.y, dir.x);
            float diff = std::remainder(want - now, 6.2831853f);
            if (glm::length(glm::vec2(n.facing.x, n.facing.z)) < 1e-3f) { diff = want - now; turn = 10.0f; }
            now += std::clamp(diff, -turn, turn);
            n.facing = glm::vec3(std::cos(now), 0.0f, std::sin(now));
        }
        subTime -= dt;
        static const NpcType::Fight PLAIN;
        const NpcType::Fight& how = n.type ? n.type->fightWith : PLAIN;
        // its leader's down: it gives ground and doesn't attack, till it has its nerve back
        if (shaken > 0.0f && !n.attack.active()) {
            shaken -= dt; n.shaken = shaken > 0.0f;
            in.guard = dist < 24.0f && n.weaponDamage > 0.0f;
            in.move = dist < 34.0f ? -dir + left * side * 0.3f : left * side * 0.3f; in.speedScale = 0.8f; in.sprint = false;
            return;
        }
        if (n.type && n.type->style == "caster" && casterFight(n, w, t, dist, dir, left, dt)) return;
        if (n.type && n.type->style == "ranged" && rangedFight(n, w, t, dist, dir, left, dt)) return;
        if (n.type && n.type->style == "boss") { bossFight(n, w, t, dist, dir, dt); return; }
        // a fight opens with its opening move, if it has one (a roar)
        if (n.type && !n.openedCombat && !n.type->swings.empty() && n.swing < 0 && n.seesTarget) {
            n.openedCombat = true;
            for (int i = 0; i < (int)n.type->swings.size(); i++)
                if (n.type->swings[i].opening) { n.startSwing(i, w.now()); in.move = glm::vec2(0.0f); return; }
        }
        if (n.type && !n.type->casts.empty() && n.type->style != "caster" && castSpell(n, t, dist, dt)) return;
        if (n.flier) { flyerFight(n, w, t, dt); return; }
        // a hopper (a slime): no weapon, no guard, no rolls. Its
        // attack is a lunge, a long hop at the target; it hurts by
        // touching (Simulation::contactDamage). The lunge decides
        // its fighting range
        const bool hopper = n.hop.on;
        // a swinger (a monster model with swings): no weapon, no guard,
        // no rolls; it swings what it has (Simulation::swingTick)
        const bool swinger = n.type && !n.type->swings.empty();
        float reach = hopper && n.type ? std::max(6.0f, n.type->lungeRange * 0.85f) : how.reach * n.scale;
        if (swinger) {
            // (closes to its melee swings' reach: the gap closers, range
            // min over 0, are picked on the way in)
            reach = 0.0f;
            for (int i = 0; i < (int)n.type->swings.size(); i++) if (const NpcType::Swing& sw = n.type->swings[(size_t)i]; sw.rangeMin <= 0.0f && n.swingCounts(i)) reach = std::max(reach, sw.reach);
            if (reach <= 0.0f) for (const NpcType::Swing& sw : n.type->swings) reach = std::max(reach, sw.reach);
            reach *= 0.8f;
        }
        if (hopper) in.sprint = false;                 // (sprint is its lunge: only the attack asks)
        if (swinger && n.swing >= 0) { in.move = glm::vec2(0.0f); return; }   // mid-swing: planted
        bool busy = n.attack.active() || n.move != Human::Move::None || n.hop.lunging;
        float aggression = n.type ? n.type->aggression : 0.7f;
        const bool horde = n.type && n.type->style == "horde";
        const bool hunter = n.type && n.type->hunt;      // (style "hunt": rings its prey, darts in, back out)
        // the target is down (or just getting up): leave it be
        const bool targetDown = t.ragdoll.controlsLocked() || t.getUpGrace > 0.0f;
        if (targetDown && sub == Sub::Attack && !busy) { w.releaseAttack(n); to(Sub::Circle, 0.6f); }
        // its place in the fight (npc/Encounters.h): where to stand,
        // and whether it holds an attack token (may close in)
        glm::vec3 spot = tp;
        bool engage = true;
        bool slotted = n.seesTarget && w.slotSpot(n, t, spot, engage, dt);
        bool attackingNow = n.attack.active() || n.hop.lunging || n.swing >= 0;
        if (!attackingNow && wasAttacking) { w.releaseAttack(n); }
        wasAttacking = attackingNow;

        // the target winds up close by → maybe roll away or guard.
        // Like a person: it has to see the swing coming for a moment
        // first (reaction: a quick light is on it before it can), and
        // it sizes each swing up once (read_chance), not every tick
        if (!hopper && !swinger && !busy && t.attack.active() && dist < std::max(FIGHT_RANGE, how.reach) + 4.0f && n.seesTarget) {
            const AttackDef& d = t.attack.def();
            bool fresh = readDef != &d || t.attack.t < readT;
            float until = d.activeStart - t.attack.t;
            float reaction = n.type ? n.type->reaction : 0.3f;
            if (fresh && until > 0.0f && t.attack.t >= reaction && sub != Sub::Guard) {
                readDef = &d;
                float r = n.rand01(), chance = n.type ? n.type->readChance : 0.6f;
                if (r < chance * how.roll && n.stamina > combat::ROLL_STAMINA) {
                    in.move = (n.rand01() < 0.5f ? left : -left) * 0.7f - dir * 0.7f;
                    in.dodge = true;
                    to(Sub::Recover, 0.5f);
                    return;
                }
                if (r < chance) to(Sub::Guard, n.randRange(0.6f, 1.2f));
            }
            if (readDef == &d) readT = t.attack.t;
        } else if (!t.attack.active()) readDef = nullptr;
        // chain the combo: press again once the swing is active
        if (n.attack.active()) {
            const AttackDef& d = n.attack.def();
            if (drawFor > 0.0f) { drawFor -= dt; in.heavyHeld = drawFor > 0.0f && d.chargeAt >= 0.0f; }      // (a heavy held back, charging)
            if (comboLeft > 0 && d.comboFrom >= 0.0f && n.attack.t >= d.activeEnd && !n.attack.queuedLight && !n.attack.queuedHeavy) {
                if (comboLeft == 1 && finishing) { in.attackHeavy = true; finishing = false; }
                else in.attackLight = true;
                comboLeft--;
            }
            return;
        }
        drawFor = 0.0f;
        // done with its attack, and the target still on it: away, to one side
        if (slipping && !busy) {
            slipping = false;
            if (dist < how.reach + 5.0f && n.stamina > combat::ROLL_STAMINA) { in.move = -dir * 0.8f + left * side * 0.6f; in.dodge = true; to(Sub::Recover, 0.5f); return; }
        }
        // behind its guard: most of the time it's waiting, and on its way in (a shield)
        if (how.guard > 0.0f && sub != Sub::Attack && sub != Sub::Recover && !busy && dist < 42.0f) in.guard = hiding;
        // how far it is from where it should be
        glm::vec2 toSpot(spot.x - n.position.x, spot.z - n.position.z);
        float offSpot = glm::length(toSpot);
        // a swinger's gap closer (a swing with range min over 0: the
        // wolves' pounce) from where it is, if the distance suits one and
        // it may attack now. true: sprung
        auto gapCloser = [&]() -> bool {
            if (!swinger || n.swing >= 0 || !n.seesTarget || targetDown) return false;
            const auto& sws = n.type->swings;
            auto suits = [&](int i) { const NpcType::Swing& sw = sws[i]; return sw.rangeMin > 0.0f && dist >= sw.rangeMin && dist <= sw.maxRange() && n.swingPick(i, w.now()); };
            float total = 0.0f;
            for (int i = 0; i < (int)sws.size(); i++) if (suits(i)) total += sws[i].weight;
            if (total <= 0.0f || !w.requestAttack(n)) return false;
            float r = n.rand01() * total;
            int k = -1;
            for (int i = 0; i < (int)sws.size(); i++) {
                if (!suits(i)) continue;
                k = i;
                if (r < sws[i].weight) break;
                r -= sws[i].weight;
            }
            n.facing = glm::vec3(dir.x, 0, dir.y);
            n.startSwing(k, w.now());
            wasAttacking = true;
            gapTry = -1;
            to(Sub::Recover, n.randRange(0.5f, 1.0f));
            return true;
        };
        switch (sub) {
        case Sub::Approach:
            // running in: a swinger may open with its gap closer (decided
            // once). Not a hunter: it rings its prey first, and springs on its turn
            if (swinger && !hunter) {
                if (gapTry < 0) gapTry = n.rand01() < GAP_CLOSER_CHANCE ? 1 : 0;
                if (gapTry == 1 && gapCloser()) break;
            }
            // (close enough and still not on its spot after a while, the
            // crowd in the way: it gets on with the fight from where it is)
            if (slotted && offSpot > 4.0f && !(engage && dist <= reach) && !(subTime < -1.5f && dist < reach + 12.0f)) {
                // far, or up something too high to step onto: a path (it says where to jump)
                if (offSpot > STEER_RANGE || spot.y - n.position.y > Human::STEP_UP - 0.5f)
                    n.walkTo(w, spot, 1.0f, offSpot > 30.0f && n.stamina > 40.0f, 2.0f);
                else {
                    // near: context steering for the last stretch (npc/ContextSteering.h)
                    in.move = w.contextSteer(n, spot, t, engage, reach, 0.0f);
                    in.speedScale = 1.0f;
                    in.sprint = false;
                }
                break;
            }
            if (!slotted && dist > reach) {
                n.walkTo(w, tp, 1.0f, dist > 40.0f && n.stamina > 40.0f, reach - 1.0f);
                break;
            }
            to(Sub::Circle, n.randRange(0.4f, 1.3f));
            side = n.rand01() < 0.5f ? 1.0f : -1.0f;
            gapTry = -1;
            [[fallthrough]];
        case Sub::Circle: {
            // hold its place: drift around it, keep facing the target
            if (slotted && hunter) {
                // the hunting ring: its place goes round the prey, so it
                // runs to keep it (the way the ring turns), watching
                side = huntWay(t.uuid);
                in.move = w.contextSteer(n, spot, t, engage, reach, side);
                in.speedScale = std::clamp(0.45f + offSpot * 0.06f, 0.45f, 1.0f);
                // not its turn: now and then it stops and snarls, or darts at you and breaks off
                // (never in step with the rest), then runs to catch its place up again
                quirkFor -= dt;
                if (quirkFor <= 0.0f) {
                    const float r = n.rand01();
                    quirk = quirk != Quirk::None ? Quirk::None : r < 0.45f ? Quirk::Feint : Quirk::Stare;
                    quirkFor = quirk == Quirk::None ? n.randRange(1.6f, 4.5f) : quirk == Quirk::Feint ? n.randRange(0.35f, 0.5f) : n.randRange(0.6f, 1.3f);
                }
                if (engage) quirk = Quirk::None;
                if (quirk == Quirk::Stare) in.move = glm::vec2(0.0f);
                else if (quirk == Quirk::Feint && dist > reach + 5.0f) { in.move = glm::normalize(dir + left * side * 0.25f); in.speedScale = 1.0f; }
            } else if (slotted) {
                // hold its place: steered to its spot, circling a little,
                // clear of the others and out of the target's swing
                in.move = w.contextSteer(n, spot, t, engage, reach, side);
                in.speedScale = 0.6f * std::clamp(glm::length(in.move) * 1.5f, 0.3f, 1.0f);   // eases in as it settles
            } else {
                glm::vec2 keep = dir * std::clamp((dist - KEEP_RANGE) * 0.2f, -0.6f, 0.6f);
                in.move = left * side * 0.35f + keep;
                in.speedScale = 0.6f;
            }
            const bool snake = n.viper && !n.ballSize;                 // (one by itself: a ball of them goes about it as any monster)
            if (snake && dist < 9.5f) { in.move = -dir + left * side * 0.4f; in.speedScale = 0.8f; }      // (you're on top of it: room to strike)
            else if (snake && dist < reach + 5.0f) in.move = glm::vec2(0.0f);       // (near enough: coiled, waiting for its moment)
            else if (snake) { in.move = dir + left * side * 0.3f; in.speedScale = 0.7f; }
            if ((slotted && !snake && offSpot > 12.0f) || (!slotted && dist > reach + 12.0f)) { to(Sub::Approach, 0); break; }
            if (subTime <= 0.0f) {
                float r = n.rand01();
                hiding = how.guard > 0.0f && n.rand01() < how.guard;
                if (n.stamina < 35.0f && !hopper && !horde && !swinger) to(Sub::Guard, 1.0f);
                else if (!targetDown && r < aggression && w.requestAttack(n)) { to(Sub::Attack, hopper ? 4.0f : 2.0f); rushing = !hopper && !swinger && dist > how.rushMin && dist < how.rushMax + 8.0f && n.rand01() < how.rush; }   // its turn (a hopper's hops take longer)
                else if (hopper || horde || swinger) to(Sub::Circle, n.randRange(0.2f, 0.6f));
                else if (n.rand01() < 0.25f) to(Sub::Guard, n.randRange(0.5f, 1.0f));
                else {
                    // not its turn: keeps moving round, watching (now
                    // and then the other way)
                    if (n.rand01() < 0.4f) side = -side;
                    to(Sub::Circle, n.randRange(0.4f, 1.0f));
                }
            }
            break;
        }
        case Sub::Attack:
            if (subTime <= 0.0f) { w.releaseAttack(n); gapTry = -1; to(Sub::Circle, 0.5f); break; }   // took too long
            if (hopper) {
                // the lunge: straight at the target with the next hop
                if (n.hop.lunging) { wasAttacking = true; to(Sub::Recover, n.randRange(0.7f, 1.2f)); break; }
                if (dist > reach) {
                    // closing in: hops short enough not to land on it
                    // before it can lunge (a hop carries hopDist at full
                    // speed)
                    float hopDist = n.hop.speed * 2.0f * std::sqrt(2.0f * n.hop.height / Human::GRAVITY);
                    n.walkTo(w, tp, std::clamp((dist - reach * 0.7f) / std::max(hopDist, 1.0f), 0.25f, 1.0f), false, reach - 1.0f);
                    break;
                }
                in.move = dir;
                in.speedScale = 1.0f;
                in.sprint = true;
                break;
            }
            if (swinger) {
                // close in, then one of its swings that suits the distance,
                // picked by weight. Out of reach, now and then one of its gap
                // closers (range min over 0: a pounce) from where it is
                const auto& sws = n.type->swings;
                const bool closing = dist > reach;
                if (gapTry < 0) gapTry = closing && n.rand01() < GAP_CLOSER_CHANCE ? 1 : 0;   // (decided once a turn)
                if (closing && gapTry == 0) { n.walkTo(w, tp, 1.0f, false, reach - 2.0f); n.facing = glm::vec3(dir.x, 0, dir.y); break; }
                auto fits = [&](int i) {
                    const NpcType::Swing& sw = sws[i];
                    if (!n.swingPick(i, w.now())) return false;
                    if (closing && sw.rangeMin <= 0.0f) return false;
                    return dist >= sw.rangeMin && dist <= sw.maxRange();
                };
                int pool[16]; int np = 0;
                for (int i = 0; i < (int)sws.size() && np < 16; i++) if (fits(i)) pool[np++] = i;
                if (np == 0) {
                    if (closing) { n.walkTo(w, tp, 1.0f, false, reach - 2.0f); n.facing = glm::vec3(dir.x, 0, dir.y); break; }
                    for (int i = 0; i < (int)sws.size() && np < 16; i++) if (sws[i].rangeMin <= 0.0f && n.swingPick(i, w.now())) pool[np++] = i;   // (none fits: any melee one)
                }
                if (np == 0) pool[np++] = 0;
                float total = 0.0f;
                for (int i = 0; i < np; i++) total += sws[pool[i]].weight;
                float r = n.rand01() * total;
                int k = pool[np - 1];
                for (int i = 0; i < np; i++) { if (r < sws[pool[i]].weight) { k = pool[i]; break; } r -= sws[pool[i]].weight; }
                n.facing = glm::vec3(dir.x, 0, dir.y);
                n.startSwing(k, w.now());
                wasAttacking = true;
                gapTry = -1;
                slips = n.rand01() < 0.35f;
                to(Sub::Recover, hunter ? n.randRange(0.9f, 1.4f) : n.randRange(0.4f, 0.9f));
                break;
            }
            if (rushing) {
                // a run in, and the running attack (a dash punch, a dash slash) as it gets there
                if (dist > reach + 5.0f || !n.sprinting) { n.walkTo(w, tp, 1.0f, true, reach * 0.5f); if (dist <= reach) rushing = false; break; }
                in.move = dir; in.sprint = true; in.speedScale = 1.0f;
            }
            if (!rushing && dist > reach - 2.0f) { n.walkTo(w, tp, 1.0f, false, reach - 3.0f); n.facing = glm::vec3(dir.x, 0, dir.y); in.guard = how.guard > 0.0f && dist > reach + 3.0f; break; }
            comboLeft = n.rand01() < how.comboChance ? 1 + std::min(how.combo - 1, (int)(n.rand01() * (float)how.combo)) : 0;
            if (how.combo <= 0) comboLeft = 0;
            if (rushing && n.moveset && n.moveset->runHeavy) { in.special = n.moveset->runHeavy; comboLeft = 0; }
            else if (n.rand01() < how.heavy) {
                in.attackHeavy = true; comboLeft = 0;
                if (how.hold > 0.0f) { drawFor = how.hold * n.randRange(0.6f, 1.2f); in.heavyHeld = true; }
            } else in.attackLight = true;
            finishing = comboLeft > 0 && n.rand01() < how.finish;
            slipping = n.rand01() < how.slip;
            rushing = false;
            wasAttacking = true;
            to(Sub::Recover, n.randRange(0.3f, 0.8f));
            break;
        case Sub::Guard:
            if (hopper || horde || swinger) { to(Sub::Circle, 0.3f); break; }
            in.guard = true;
            in.move = left * side * 0.4f;
            if (subTime <= 0.0f) to(Sub::Circle, n.randRange(0.4f, 1.0f));
            break;
        case Sub::Recover:
            if (hunter) {
                // hit and run: back out to the ring at a run, curving the way it goes round
                in.move = glm::normalize(-dir + left * huntWay(t.uuid) * 0.5f);
                in.speedScale = 1.0f;
                if (subTime <= 0.0f || dist > n.type->holdDist * 0.9f) to(Sub::Circle, n.randRange(0.6f, 1.2f));
                break;
            }
            in.move = -dir * 0.4f + left * side * 0.3f;
            in.speedScale = 0.6f;
            if (n.viper && n.ballSize) {}
            else if (n.viper && !slips && dist > 8.0f) in.move = glm::vec2(0.0f);       // (coiled up again where it is, for another)
            else if (n.viper) in.speedScale = 0.9f;
            if (subTime <= 0.0f) to(Sub::Circle, n.randRange(0.3f, 0.9f));
            break;
        }
    }

auto npcstates::Search::tick(Npc& n, NpcWorld& w, float dt) -> void {
        if (!arrived) {
            if (n.walkTo(w, n.lastKnown, 0.8f, false, 2.5f) < 2.5f || n.inState > 25.0f) { arrived = true; n.inState = 0; next(n); }
            return;
        }
        // trackers follow the trail of breadcrumbs past where it lost you
        if (n.type && n.type->tracks && n.target && trailSteps < MAX_TRAIL) {
            glm::vec3 c; float when;
            if (w.crumbAfter(n.target, trailTime < 0.0f ? n.lastSeenAt : trailTime, c, when)) {
                trailTime = when; trailSteps++;
                n.lastKnown = c; arrived = false; lookFor = 0.0f; n.inState = 0;
                return;
            }
        }
        lookFor += dt;
        if (lookFor > LOOK_AROUND) { n.target = 0; brain::change(n, w, "return"); return; }
        if (n.walkTo(w, peek, 0.45f) < 1.5f) next(n);
    }

auto npcstates::Search::onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) -> bool {
        if (e.kind == K::SawEnemy) { brain::know(n, w, e.who, e.at); brain::change(n, w, "combat"); return true; }
        if (e.kind == K::HeardNoise && e.noise.kind != Noise::Kind::Step) {
            n.lastKnown = e.noise.kind == Noise::Kind::BattleCry ? e.noise.aboutAt : e.at;
            arrived = false; lookFor = 0; n.inState = 0;
            return true;
        }
        return false;
    }

auto npcstates::Return::tick(Npc& n, NpcWorld& w, float) -> void {
        glm::vec3 to = n.patrol.empty() ? n.home : n.patrol[(size_t)n.patrolAt % n.patrol.size()];
        if (n.walkTo(w, to, 0.6f) < 2.0f || n.inState > 40.0f) {
            n.health = std::max(n.health, n.type ? n.type->health : n.maxHealth);   // reset, like souls enemies
            n.grudges.clear();
            brain::change(n, w, brain::startState(n));
        }
    }

auto npcstates::Flee::tick(Npc& n, NpcWorld& w, float) -> void {
        glm::vec3 from = n.lastKnown;
        if (Human* t = w.find(n.target)) from = t->position;
        glm::vec3 away = n.position - from; away.y = 0;
        away = glm::length(away) > 1e-3f ? glm::normalize(away) : glm::vec3(1, 0, 0);
        n.walkTo(w, n.position + away * 10.0f, 1.0f, true, 0.0f);
        if (n.inState > 6.0f && glm::length(n.position - from) > 40.0f) { n.target = 0; brain::change(n, w, "return"); }
    }

auto registerBuiltinStates() -> void {
    static bool done = false;
    if (done) return;
    done = true;
    StateRegistry& r = npcStates();
    r.add("idle",        [] { return std::make_unique<npcstates::Idle>(); });
    r.add("unavailable", [] { return std::make_unique<npcstates::Unavailable>(); });
    r.add("patrol",      [] { return std::make_unique<npcstates::Patrol>(); });
    r.add("alert",       [] { return std::make_unique<npcstates::Alert>(); });
    r.add("combat",      [] { return std::make_unique<npcstates::Combat>(); });
    r.add("search",      [] { return std::make_unique<npcstates::Search>(); });
    r.add("return",      [] { return std::make_unique<npcstates::Return>(); });
    r.add("flee",        [] { return std::make_unique<npcstates::Flee>(); });
    r.add("dead",        [] { return std::make_unique<npcstates::Dead>(); });
}
