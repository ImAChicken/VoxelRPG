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
    void tick(Npc& n, NpcWorld& w, float dt) override;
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
    void tick(Npc& n, NpcWorld& w, float dt) override;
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
    void tick(Npc& n, NpcWorld& w, float) override;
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

    bool slips = false;                     // (a viper, its strike done: off to the side, or it stays coiled)
    enum class Sub : uint8_t { Approach, Circle, Attack, Guard, Recover };

    const char* name() const override { return "combat"; }
    void enter(Npc& n, NpcWorld& w) override {
        sub = Sub::Approach; subTime = 0; comboLeft = 0; gapTry = -1; side = n.rand01() < 0.5f ? 1.0f : -1.0f;
        if (n.target) w.joinFight(n, n.target);
    }
    void exit(Npc& n, NpcWorld& w) override {
        w.releaseAttack(n);
        if (onSidearm) { wield(n, n.mainWeapon); onSidearm = false; }   // the bow again, out of the fight
        drawFor = 0.0f; shaken = 0.0f; n.shaken = false; rushing = slipping = finishing = false;
    }
    void tick(Npc& n, NpcWorld& w, float dt) override;
    bool onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) override;
    std::string debug(const Npc& n) const override;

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
    float shaken = 0.0f;                // s its nerve's gone (its leader's just fallen): it backs off and doesn't attack
    bool  rushing = false, finishing = false, slipping = false, hiding = true;   // running in; its combo ends in a heavy; rolls away after; behind its guard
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
    bool castSpell(Npc& n, const Human& t, float dist, float dt);

    // style "caster": its distance kept as an archer keeps it, a spell of its own when it may. false: caught close, its weapon
    bool casterFight(Npc& n, NpcWorld& w, const Human& t, float dist, glm::vec2 dir, glm::vec2 left, float dt);

    // ── A flier (npcs.toml fly: the Hywirl) ────────────────
    // Circles over its target out of reach, turning now and then; on
    // its turn to attack it dives straight in, fast, swings (Headbutt,
    // Punch: its swings) as it gets there, and climbs away again. Its
    // grapple point is how you get at it (game/Grapple.h).
    float orbit = 0.0f;
    static constexpr float FLY_RING = 18.0f;        // vox from the target it circles at
    void flyerFight(Npc& n, NpcWorld& w, const Human& t, float dt);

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
    void bossFight(Npc& n, NpcWorld& w, const Human& t, float dist, glm::vec2 dir, float dt);

    static constexpr float CORNERED = 7.0f;     // vox: this close, sidearm at once
    static constexpr float STUCK_AFTER = 0.6f;  // s backing off without moving: cornered
    bool rangedFight(Npc& n, NpcWorld& w, const Human& t, float dist, glm::vec2 dir, glm::vec2 left, float dt);

    // a hunter in its ring, when it isn't its turn (fight)
    enum class Quirk : uint8_t { None, Stare, Feint } quirk = Quirk::None;
    float quirkFor = 1.5f;
    void to(Sub s, float time) { sub = s; subTime = time; }

    void fight(Npc& n, NpcWorld& w, const Human& t, float dt);
};

// ── search ────────────────────────────────────────────────
class Search : public NpcState {
public:
    static constexpr float LOOK_AROUND = 8.0f;   // s looking about once there
    const char* name() const override { return "search"; }
    void enter(Npc&, NpcWorld&) override { arrived = false; lookFor = 0.0f; trailTime = -1.0f; trailSteps = 0; }
    void tick(Npc& n, NpcWorld& w, float dt) override;
    bool onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) override;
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
    void tick(Npc& n, NpcWorld& w, float) override;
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
    void tick(Npc& n, NpcWorld& w, float) override;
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

void registerBuiltinStates();
