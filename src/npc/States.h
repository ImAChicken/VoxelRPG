#pragma once
#include "Brain.h"
#include "../game/Combat.h"
#include <algorithm>
#include <cmath>
#include <string>

// ══════════════════════════════════════════════════════════
// The built-in brain states (npc/Brain.h explains the system)
// ══════════════════════════════════════════════════════════
//   idle         stands (facing where it was put) or wanders
//                about home, by type; waits for something
//   unavailable  in a menu with a player: stands, faces them.
//                Attacked: "protected" types ignore it (hits
//                don't land), others drop the menu and react
//   patrol       walks its waypoints around home, pausing at each
//   alert        has noticed something: stops, faces it, and
//                after its alert time decides — fight (crying for
//                help first, if it can), look for it, or flee
//   combat       fights its target (game/Combat.h moveset):
//                closes in, circles, attacks, guards, rolls away.
//                Loses sight for long → search; past its leash →
//                return
//   search       goes to where the target was last known and
//                looks around; gives up → return
//   return       walks home and starts over (ignores enemies
//                until back inside its territory)
//   flee         runs from the threat, then returns (a shell for
//                now: friendly NPCs and spells will use it)
//   dead         nothing
//
// Register more with npcStates().add(name, factory) before the
// first NPC spawns (registerBuiltinStates shows how).
namespace npcstates {

using K = NpcEvent::Kind;

// ── idle ──────────────────────────────────────────────────
class Idle : public NpcState {
public:
    const char* name() const override { return "idle"; }
    void enter(Npc& n, NpcWorld&) override { wait = n.randRange(1.0f, 4.0f); going = false; }
    void tick(Npc& n, NpcWorld& w, float dt) override {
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
    std::string debug(const Npc&) const override { return going ? "idle (wander)" : "idle"; }
private:
    float wait = 2.0f;
    bool going = false;
    glm::vec3 goal{0};
};

// ── unavailable (in a menu) ───────────────────────────────
class Unavailable : public NpcState {
public:
    const char* name() const override { return "unavailable"; }
    void enter(Npc& n, NpcWorld&) override { n.untouchable = n.type && n.type->menuProtected; }
    void exit(Npc& n, NpcWorld&) override { n.untouchable = false; n.menuWith = 0; }
    void tick(Npc& n, NpcWorld& w, float) override {
        Human* p = w.find(n.menuWith);
        if (!p || p->dead() || glm::length(p->position - n.position) > 24.0f) { brain::change(n, w, brain::startState(n)); return; }
        n.face(p->position);
    }
    bool onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) override {
        if (e.kind == K::MenuClosed) { brain::change(n, w, brain::startState(n)); return true; }
        if (e.kind == K::Damaged) return n.untouchable;          // protected: ignore; else defaults (fight / flee)
        return e.kind != K::Damaged;                            // busy: sees and hears nothing
    }
};

// ── patrol ────────────────────────────────────────────────
class Patrol : public NpcState {
public:
    const char* name() const override { return "patrol"; }
    void enter(Npc& n, NpcWorld&) override { pause = 0.0f; if (n.patrol.empty()) n.patrol.push_back(n.home); }
    void tick(Npc& n, NpcWorld& w, float dt) override {
        if (pause > 0.0f) { pause -= dt; return; }
        glm::vec3 to = n.patrol[(size_t)n.patrolAt % n.patrol.size()];
        if (n.walkTo(w, to, 0.5f) < 2.0f || n.inState > 30.0f) {
            n.patrolAt = (n.patrolAt + 1) % (int)n.patrol.size();
            pause = n.randRange(1.0f, 3.0f);
            n.inState = 0;
        }
    }
private:
    float pause = 0.0f;
};

// ── alert ─────────────────────────────────────────────────
class Alert : public NpcState {
public:
    const char* name() const override { return "alert"; }
    void enter(Npc& n, NpcWorld&) override {
        decideIn = n.type ? n.randRange(n.type->alertMin, n.type->alertMax) : 0.8f;
    }
    void tick(Npc& n, NpcWorld& w, float) override {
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
    bool onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) override {
        if (e.kind == K::SawEnemy) { brain::know(n, w, e.who, e.at); return true; }   // keeps deciding
        return false;
    }
    std::string debug(const Npc& n) const override {
        char b[48]; std::snprintf(b, sizeof(b), "alert %.1f/%.1f", n.inState, decideIn); return b;
    }
private:
    float decideIn = 0.8f;
};

// ── combat ────────────────────────────────────────────────
// Sub-states: approach, circle, attack, guard, recover.
class Combat : public NpcState {
public:
    static constexpr float FIGHT_RANGE = 13.0f;   // vox: close enough to swing
    static constexpr float GAP_CLOSER_CHANCE = 0.6f; // a swinger's turn out of reach: how often it springs a gap closer (NpcType::Swing range min over 0) rather than walking in
    static constexpr float STEER_RANGE = 24.0f;   // vox from its spot: closer than this, context steering takes over from paths
    static constexpr float KEEP_RANGE  = 16.0f;   // vox: circles at about this distance
    static constexpr float LOSE_AFTER  = 3.0f;    // s out of sight → search

    enum class Sub : uint8_t { Approach, Circle, Attack, Guard, Recover };

    const char* name() const override { return "combat"; }
    void enter(Npc& n, NpcWorld& w) override {
        sub = Sub::Approach; subTime = 0; comboLeft = 0; gapTry = -1; side = n.rand01() < 0.5f ? 1.0f : -1.0f;
        if (n.target) w.joinFight(n, n.target);
    }
    void exit(Npc& n, NpcWorld& w) override {
        w.releaseAttack(n);
        if (onSidearm) { wield(n, n.mainWeapon); onSidearm = false; }   // the bow again, out of the fight
        drawFor = 0.0f;
    }
    void tick(Npc& n, NpcWorld& w, float dt) override {
        Human* t = w.find(n.target);
        if (!t || t->dead() || !w.hostile(n, *t)) { n.target = 0; brain::change(n, w, "return"); return; }
        if (!n.seesTarget && w.now() - n.lastSeenAt > LOSE_AFTER) { brain::change(n, w, "search"); return; }
        if (n.type && n.type->leash > 0.0f &&
            glm::length(glm::vec2(n.position.x - n.home.x, n.position.z - n.home.z)) > n.type->leash) {
            n.target = 0; brain::change(n, w, "return"); return;
        }
        fight(n, w, *t, dt);
    }
    bool onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) override {
        if (e.kind == K::Damaged) {
            // hit by an enemy: that's who it's after now (not by a friend's stray swing)
            if (Human* h = w.find(e.who); h && w.hostile(n, *h)) brain::know(n, w, e.who, h->position);
            return true;
        }
        if (e.kind == K::SawEnemy || e.kind == K::HeardNoise || e.kind == K::AllyDied) return true;   // busy
        return false;
    }
    std::string debug(const Npc& n) const override {
        static const char* S[] = { "approach", "circle", "attack", "guard", "recover" };
        if (n.type && n.type->style == "boss")
            return std::string("combat: boss") + (n.phaseTwo ? " phase 2" : " phase 1") + (sub == Sub::Recover && subTime > 0.0f ? " (waiting)" : "") +
                   (chargeWait > 0.0f ? " charge in " + std::to_string((int)std::ceil(chargeWait)) + "s" : " charge ready");
        if (n.type && n.type->style == "ranged" && !onSidearm)
            return std::string("combat: ranged ") + (drawFor > 0.0f ? "drawing" : backing > 0.0f ? "backing off" : "shooting");
        return std::string("combat: ") + S[(int)sub] + (onSidearm ? " (sidearm)" : "");
    }

private:
    Sub sub = Sub::Approach;
    float subTime = 0.0f, side = 1.0f;
    int comboLeft = 0;
    int gapTry = -1;                    // a swinger's turn: -1 undecided, 1 it tries a gap closer from out of reach, 0 it walks in
    bool wasAttacking = false;
    // the target's swing it last sized up (once per swing, not every tick)
    const AttackDef* readDef = nullptr;
    float readT = 0.0f;
    // ranged: the draw it holds (s left), the wait for the next shot,
    // how long it's been backing off without getting anywhere, on
    // its sidearm
    float drawFor = 0.0f, shotWait = 0.6f, backing = 0.0f, stuckFor = 0.0f;
    bool  onSidearm = false;

    // ── A ranged fighter (style "ranged": the skeleton archer) ─
    // Keeps between range_min and range_max of its target, with a
    // clear line to it: closes in when too far or out of sight,
    // backs off when too close, drifts sideways between shots. A
    // shot is the bow's heavy held for 'draw' s (the outline's
    // charge glow is the telegraph: a full draw stumbles), now and
    // then a quick light. Too close and nowhere to back off to (or
    // caught very close): out comes the sidearm, and it fights like
    // anyone (false: the melee code takes this tick) until it has
    // room again.
    // ── Spells (npcs.toml casts): now and then, when the target's
    // at a range one of them suits, it casts it (the same spells the
    // player has: game/Spells.h). true: it's casting this tick
    bool castSpell(Npc& n, const Human& t, float dist, float dt) {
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

    // ── A flier (npcs.toml fly: the Hywirl) ────────────────
    // Circles over its target out of reach, turning now and then; on
    // its turn to attack it dives straight in, fast, swings (Headbutt,
    // Punch: its swings) as it gets there, and climbs away again. Its
    // grapple point is how you get at it (game/Grapple.h).
    float orbit = 0.0f;
    static constexpr float FLY_RING = 18.0f;        // vox from the target it circles at
    void flyerFight(Npc& n, NpcWorld& w, const Human& t, float dt) {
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
                n.swing = k; n.swingT = 0.0f; n.swingDone = false; n.swingLeapt = false;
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

    // ── A boss (style "boss": the Crypt Lord) ──────────────
    // Never guards or rolls; picks its move by how far the target is:
    //   close (its reach)   a sweep (sometimes back again), or the slam
    //   middling            the slam: its shockwave runs out to you
    //   far (CHARGE_FROM+)  the charge (every CHARGE_EVERY s at most)
    // and walks at you in between, slowly. Below its type's 'phase' of
    // health: a roar (it stands, poise full), then faster (phase_speed)
    // with shorter pauses and more combos.
    static constexpr float CHARGE_FROM = 36.0f, CHARGE_EVERY = 6.0f, SLAM_UPTO = 46.0f, ROAR = 1.4f;
    float chargeWait = 0.5f;
    void bossFight(Npc& n, NpcWorld& w, const Human& t, float dist, glm::vec2 dir, float dt) {
        HumanIntent& in = n.intent;
        const NpcType& ty = *n.type;
        in.guard = false; in.dodge = false; in.sprint = false;
        chargeWait -= dt;
        if (!n.phaseTwo && n.health < n.maxHealth * ty.phase) {
            n.phaseTwo = true;
            n.attackSpeed = ty.phaseSpeed;
            n.poise = n.maxPoise;
            n.attack = AttackState();
            to(Sub::Recover, ROAR);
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
                if (r < 0.62f) { in.attackLight = true; comboLeft = (p2 || n.rand01() < 0.45f) ? 1 : 0; }
                else in.attackHeavy = true;
                went = true;
            } else if (dist >= CHARGE_FROM && chargeWait <= 0.0f && n.moveset && n.moveset->special("gs_charge")) {
                in.special = n.moveset->special("gs_charge");
                chargeWait = CHARGE_EVERY * (p2 ? 0.7f : 1.0f);
                went = true;
            } else if (dist <= SLAM_UPTO && r < (p2 ? 0.035f : 0.02f)) {        // now and then from out there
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

    static constexpr float CORNERED = 7.0f;     // vox: this close, sidearm at once
    static constexpr float STUCK_AFTER = 0.6f;  // s backing off without moving: cornered
    bool rangedFight(Npc& n, NpcWorld& w, const Human& t, float dist, glm::vec2 dir, glm::vec2 left, float dt) {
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

    void to(Sub s, float time) { sub = s; subTime = time; }

    void fight(Npc& n, NpcWorld& w, const Human& t, float dt) {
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
            float now = std::atan2(n.facing.z, n.facing.x), want = std::atan2(dir.y, dir.x);
            float diff = std::remainder(want - now, 6.2831853f);
            if (glm::length(glm::vec2(n.facing.x, n.facing.z)) < 1e-3f) { diff = want - now; turn = 10.0f; }
            now += std::clamp(diff, -turn, turn);
            n.facing = glm::vec3(std::cos(now), 0.0f, std::sin(now));
        }
        subTime -= dt;
        if (n.type && n.type->style == "ranged" && rangedFight(n, w, t, dist, dir, left, dt)) return;
        if (n.type && n.type->style == "boss") { bossFight(n, w, t, dist, dir, dt); return; }
        if (n.type && !n.type->casts.empty() && castSpell(n, t, dist, dt)) return;
        if (n.flier) { flyerFight(n, w, t, dt); return; }
        // a hopper (a slime): no weapon, no guard, no rolls. Its
        // attack is a lunge, a long hop at the target; it hurts by
        // touching (Simulation::contactDamage). The lunge decides
        // its fighting range
        const bool hopper = n.hop.on;
        // a swinger (a monster model with swings): no weapon, no guard,
        // no rolls; it swings what it has (Simulation::swingTick)
        const bool swinger = n.type && !n.type->swings.empty();
        float reach = hopper && n.type ? std::max(6.0f, n.type->lungeRange * 0.85f) : FIGHT_RANGE * n.scale;
        if (swinger) {
            // (closes to its melee swings' reach: the gap closers, range
            // min over 0, are picked on the way in)
            reach = 0.0f;
            for (const NpcType::Swing& sw : n.type->swings) if (sw.rangeMin <= 0.0f) reach = std::max(reach, sw.reach);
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
        if (!hopper && !swinger && !busy && t.attack.active() && dist < FIGHT_RANGE + 4.0f && n.seesTarget) {
            const AttackDef& d = t.attack.def();
            bool fresh = readDef != &d || t.attack.t < readT;
            float until = d.activeStart - t.attack.t;
            float reaction = n.type ? n.type->reaction : 0.3f;
            if (fresh && until > 0.0f && t.attack.t >= reaction && sub != Sub::Guard) {
                readDef = &d;
                float r = n.rand01(), chance = n.type ? n.type->readChance : 0.6f;
                if (r < chance * 0.5f && n.stamina > combat::ROLL_STAMINA) {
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
            if (comboLeft > 0 && d.comboFrom >= 0.0f && n.attack.t >= d.activeEnd && !n.attack.queuedLight) {
                in.attackLight = true;
                comboLeft--;
            }
            return;
        }
        // how far it is from where it should be
        glm::vec2 toSpot(spot.x - n.position.x, spot.z - n.position.z);
        float offSpot = glm::length(toSpot);
        // a swinger's gap closer (a swing with range min over 0: the
        // wolves' pounce) from where it is, if the distance suits one and
        // it may attack now. true: sprung
        auto gapCloser = [&]() -> bool {
            if (!swinger || n.swing >= 0 || !n.seesTarget || targetDown) return false;
            const auto& sws = n.type->swings;
            auto suits = [&](const NpcType::Swing& sw) { return sw.rangeMin > 0.0f && dist >= sw.rangeMin && dist <= sw.maxRange(); };
            float total = 0.0f;
            for (const NpcType::Swing& sw : sws) if (suits(sw)) total += sw.weight;
            if (total <= 0.0f || !w.requestAttack(n)) return false;
            float r = n.rand01() * total;
            int k = -1;
            for (int i = 0; i < (int)sws.size(); i++) {
                if (!suits(sws[i])) continue;
                k = i;
                if (r < sws[i].weight) break;
                r -= sws[i].weight;
            }
            n.facing = glm::vec3(dir.x, 0, dir.y);
            n.swing = k; n.swingT = 0.0f; n.swingDone = false; n.swingLeapt = false;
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
            if ((slotted && offSpot > 12.0f) || (!slotted && dist > reach + 12.0f)) { to(Sub::Approach, 0); break; }
            if (subTime <= 0.0f) {
                float r = n.rand01();
                if (n.stamina < 35.0f && !hopper && !horde && !swinger) to(Sub::Guard, 1.0f);
                else if (!targetDown && r < aggression && w.requestAttack(n)) to(Sub::Attack, hopper ? 4.0f : 2.0f);   // its turn (a hopper's hops take longer)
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
                auto fits = [&](const NpcType::Swing& sw) {
                    if (closing && sw.rangeMin <= 0.0f) return false;
                    return dist >= sw.rangeMin && dist <= sw.maxRange();
                };
                int pool[16]; int np = 0;
                for (int i = 0; i < (int)sws.size() && np < 16; i++) if (fits(sws[i])) pool[np++] = i;
                if (np == 0) {
                    if (closing) { n.walkTo(w, tp, 1.0f, false, reach - 2.0f); n.facing = glm::vec3(dir.x, 0, dir.y); break; }
                    for (int i = 0; i < (int)sws.size() && np < 16; i++) if (sws[i].rangeMin <= 0.0f) pool[np++] = i;   // (none fits: any melee one)
                }
                if (np == 0) pool[np++] = 0;
                float total = 0.0f;
                for (int i = 0; i < np; i++) total += sws[pool[i]].weight;
                float r = n.rand01() * total;
                int k = pool[np - 1];
                for (int i = 0; i < np; i++) { if (r < sws[pool[i]].weight) { k = pool[i]; break; } r -= sws[pool[i]].weight; }
                n.facing = glm::vec3(dir.x, 0, dir.y);
                n.swing = k; n.swingT = 0.0f; n.swingDone = false; n.swingLeapt = false;
                wasAttacking = true;
                gapTry = -1;
                to(Sub::Recover, hunter ? n.randRange(0.9f, 1.4f) : n.randRange(0.4f, 0.9f));
                break;
            }
            if (dist > reach - 2.0f) { n.walkTo(w, tp, 1.0f, false, reach - 3.0f); n.facing = glm::vec3(dir.x, 0, dir.y); break; }
            if (n.rand01() < 0.25f) in.attackHeavy = true;
            else { in.attackLight = true; comboLeft = n.rand01() < 0.5f ? 1 : 0; }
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
            if (subTime <= 0.0f) to(Sub::Circle, n.randRange(0.3f, 0.9f));
            break;
        }
    }
};

// ── search ────────────────────────────────────────────────
class Search : public NpcState {
public:
    static constexpr float LOOK_AROUND = 8.0f;   // s looking about once there
    const char* name() const override { return "search"; }
    void enter(Npc&, NpcWorld&) override { arrived = false; lookFor = 0.0f; trailTime = -1.0f; trailSteps = 0; }
    void tick(Npc& n, NpcWorld& w, float dt) override {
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
    bool onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) override {
        if (e.kind == K::SawEnemy) { brain::know(n, w, e.who, e.at); brain::change(n, w, "combat"); return true; }
        if (e.kind == K::HeardNoise && e.noise.kind != Noise::Kind::Step) {
            n.lastKnown = e.noise.kind == Noise::Kind::BattleCry ? e.noise.aboutAt : e.at;
            arrived = false; lookFor = 0; n.inState = 0;
            return true;
        }
        return false;
    }
    std::string debug(const Npc&) const override { return arrived ? "search (looking)" : "search (going)"; }
private:
    static constexpr int MAX_TRAIL = 20;      // crumbs a tracker follows
    bool arrived = false;
    float lookFor = 0.0f;
    float trailTime = -1.0f;
    int trailSteps = 0;
    glm::vec3 peek{0};
    void next(Npc& n) {
        float a = n.randRange(0.0f, 6.2832f), r = n.randRange(4.0f, 12.0f);
        peek = n.lastKnown + glm::vec3(std::cos(a) * r, 0, std::sin(a) * r);
    }
};

// ── return ────────────────────────────────────────────────
class Return : public NpcState {
public:
    const char* name() const override { return "return"; }
    void tick(Npc& n, NpcWorld& w, float) override {
        glm::vec3 to = n.patrol.empty() ? n.home : n.patrol[(size_t)n.patrolAt % n.patrol.size()];
        if (n.walkTo(w, to, 0.6f) < 2.0f || n.inState > 40.0f) {
            n.health = std::max(n.health, n.type ? n.type->health : n.maxHealth);   // reset, like souls enemies
            n.grudges.clear();
            brain::change(n, w, brain::startState(n));
        }
    }
    bool onEvent(Npc& n, NpcWorld&, const NpcEvent& e) override {
        // leashed: ignores enemies until back inside its territory
        float r = n.type && n.type->territoryRadius > 0.0f ? n.type->territoryRadius * 0.5f : 1e9f;
        bool far = glm::length(glm::vec2(n.position.x - n.home.x, n.position.z - n.home.z)) > r;
        return far && (e.kind == K::SawEnemy || e.kind == K::HeardNoise);
    }
};

// ── flee (shell) ──────────────────────────────────────────
class Flee : public NpcState {
public:
    const char* name() const override { return "flee"; }
    void tick(Npc& n, NpcWorld& w, float) override {
        glm::vec3 from = n.lastKnown;
        if (Human* t = w.find(n.target)) from = t->position;
        glm::vec3 away = n.position - from; away.y = 0;
        away = glm::length(away) > 1e-3f ? glm::normalize(away) : glm::vec3(1, 0, 0);
        n.walkTo(w, n.position + away * 10.0f, 1.0f, true, 0.0f);
        if (n.inState > 6.0f && glm::length(n.position - from) > 40.0f) { n.target = 0; brain::change(n, w, "return"); }
    }
    bool onEvent(Npc&, NpcWorld&, const NpcEvent& e) override { return e.kind != K::MenuOpened; }
};

// ── dead ──────────────────────────────────────────────────
class Dead : public NpcState {
public:
    const char* name() const override { return "dead"; }
    void tick(Npc& n, NpcWorld&, float) override { n.intent = HumanIntent(); }
    bool onEvent(Npc&, NpcWorld&, const NpcEvent&) override { return true; }
};

} // namespace npcstates

inline void registerBuiltinStates() {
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
