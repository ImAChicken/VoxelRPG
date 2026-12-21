// Headless checks for the combat moveset (game/Combat.h,
// CombatMoves.h, CombatHits.h) and the enemy brain (Npcs.h).
// No world and no physics: bodies stand on flat ground and the
// attack clock is driven the way VoxelPhysics::moveHuman does.
//
//   cmake -DVOXELRPG_TESTS=ON ... && build/bin/combat_test
#include "game/CombatMoves.h"
#include "game/CombatHits.h"
#include <cmath>
#include <cstdio>
#include <string>

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failures++;
}

static const float DT = 1.0f / 60.0f;

static const Moveset* SWORD = nullptr;
static const AttackDef& atk(AttackKind k, int chain = 0) { return *SWORD->get(k, chain); }

// A body standing at (x, 0, z) facing f, holding a 12-damage
// sword at the moveset's own weight
static void stand(Human& h, glm::vec3 at, glm::vec3 f) {
    h.position = at;
    h.facing = glm::normalize(f);
    h.grounded = true;
    h.weaponDamage = 12.0f;
    h.moveset = SWORD;
    h.weaponWeight = SWORD->refWeight;
    h.health = h.maxHealth = 100.0f;
    h.stamina = h.maxStamina;
    h.poise = h.maxPoise = combat::POISE_BASE;
}
static HumanIntent press(bool light, bool heavy = false) {
    HumanIntent in; in.attackLight = light; in.attackHeavy = heavy; return in;
}
// One tick for everyone: start (from intents), advance, resolve
static std::vector<combat::HitEvent> tick(std::vector<Human*> bodies, std::vector<HumanIntent> ins = {}) {
    for (size_t i = 0; i < bodies.size(); i++) {
        HumanIntent in = i < ins.size() ? ins[i] : HumanIntent();
        combat::startAttack(*bodies[i], in);
        bodies[i]->guarding = in.guard && !bodies[i]->attack.active() && bodies[i]->exposed <= 0.0f;
        bodies[i]->guardTime = bodies[i]->guarding ? bodies[i]->guardTime + DT : 0.0f;   // as physics does
        combat::advanceAttack(*bodies[i], DT);
        combat::regainStamina(*bodies[i], DT);
        combat::regainPoise(*bodies[i], DT);
        if (bodies[i]->move != Human::Move::None) {
            bodies[i]->moveTimer -= DT;
            if (bodies[i]->moveTimer <= 0.0f) bodies[i]->move = Human::Move::None;
        }
    }
    std::vector<combat::HitEvent> ev;
    combat::resolveHits(bodies, nullptr, ev);
    return ev;
}
static std::vector<combat::HitEvent> runFor(float s, std::vector<Human*> bodies, std::vector<HumanIntent> first = {}) {
    std::vector<combat::HitEvent> all;
    for (int i = 0; i < (int)std::lround(s / DT); i++) {
        auto ev = tick(bodies, i == 0 ? first : std::vector<HumanIntent>{});
        all.insert(all.end(), ev.begin(), ev.end());
    }
    return all;
}
static float hitSpeed(const Human& h) {
    float best = 0.0f;
    for (const auto& x : h.hits) best = std::max(best, glm::length(x.impulse) / h.mass);
    return best;
}

int main() {
    if (!gMovesets.load("data/registry/movesets.toml") || !(SWORD = gMovesets.find("sword"))) {
        std::printf("run from the repo root (needs data/registry/movesets.toml)\n");
        return 1;
    }
    const glm::vec3 F(0, 0, -1);   // everyone attacks toward −z

    {
        float stop = 0, recoil = 0;
        for (float kg : {0.5f, 1.5f, 5.0f}) {
            Human a, b;
            stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
            a.weaponWeight = kg;
            for (int i = 0; i < 180 && !b.hurtCount; ++i)
                tick({&a, &b}, {press(i == 0)});
            check(a.hitStop > stop && b.hurtSize > recoil, "heavier blades increase hit-stop and flinch");
            check(std::fabs(b.health - 88.0f) < 0.01f, "impact scaling preserves damage");
            stop = a.hitStop;
            recoil = b.hurtSize;
        }
    }

    std::printf("light attack\n");
    {
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        auto ev = runFor(0.05f, {&a, &b}, {press(true)});
        check(a.attack.kind == AttackKind::Light && a.attack.chain == 0, "starts a light attack");
        check(std::fabs(a.stamina - (100.0f - atk(AttackKind::Light).stamina)) < 0.01f, "costs stamina");
        ev = runFor(1.0f, {&a, &b});
        check(ev.size() == 1, "hits the body in front exactly once (" + std::to_string(ev.size()) + ")");
        check(std::fabs(b.health - 88.0f) < 0.01f, "for the weapon's damage (" + std::to_string(b.health) + ")");
        float sp = hitSpeed(b);
        check(ev.size() == 1 && ev[0].react == React::Flinch && b.react == React::Flinch && b.hitstun > 0.2f,
              "a regular body reacts: a flinch, stuck in it (" + std::to_string(b.hitstun) + " s)");
        check(sp > 1.0f && sp < Ragdoll::KNOCKDOWN_DV, "its limbs give way, it doesn't fall (" + std::to_string(sp) + ")");
        check(std::fabs(b.poise - (combat::POISE_BASE - atk(AttackKind::Light).poise)) < 0.01f, "and wears poise down");
        check(!a.attack.active(), "and ends");
    }

    std::printf("reach and arc\n");
    {
        Human a, behind, far, high;
        stand(a, {0, 0, 0}, F);
        stand(behind, {0, 0, 7}, F);
        stand(far, {0, 0, -20}, F);
        stand(high, {3, 30, -6}, F);
        auto ev = runFor(1.0f, {&a, &behind, &far, &high}, {press(true)});
        check(ev.empty(), "misses behind, out of reach and far above");
    }

    std::printf("combo\n");
    {
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        tick({&a, &b}, {press(true)});
        while (a.attack.t < atk(AttackKind::Light).activeEnd) tick({&a, &b});
        tick({&a, &b}, {press(true)});
        check(a.attack.queuedLight, "a press once the swing is active is queued");
        while (a.attack.active() && a.attack.chain == 0) tick({&a, &b});
        check(a.attack.kind == AttackKind::Light && a.attack.chain == 1, "and chains into the backhand");
        check(a.attack.t < 0.05f, "cutting the recovery short");
        std::vector<combat::HitEvent> ev;
        ev = runFor(1.0f, {&a, &b});
        check(std::fabs(b.health - 76.0f) < 0.01f, "both swings hit (" + std::to_string(b.health) + ")");
        Human c;
        stand(c, {0, 0, 0}, F);
        tick({&c}, {press(true)});
        tick({&c}, {press(true)});          // too early: dropped
        runFor(1.0f, {&c});
        check(!c.attack.active(), "a press during the wind-up doesn't chain");
    }

    std::printf("branching combos (next_light / next_heavy)\n");
    {
        // play a chain: each press once the swing's hit window has opened
        auto chainOf = [](std::vector<bool> heavies, Human& a, Human& b) {
            std::vector<std::string> ids;
            tick({&a, &b}, {press(!heavies[0], heavies[0])});
            ids.push_back(a.attack.def().id);
            for (size_t k = 1; k < heavies.size(); k++) {
                while (a.attack.active() && a.attack.t < a.attack.def().activeStart) tick({&a, &b});
                tick({&a, &b}, {press(!heavies[k], heavies[k])});
                const int was = a.attack.chain;
                for (int i = 0; i < 200 && a.attack.active() && a.attack.chain == was; i++) tick({&a, &b});
                ids.push_back(a.attack.active() ? a.attack.def().id : std::string("-"));
            }
            return ids;
        };
        auto join = [](const std::vector<std::string>& v) { std::string o; for (auto& x : v) o += (o.empty() ? "" : " ") + x; return o; };
        {
            Human a, b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F); b.health = b.maxHealth = 1000.0f;
            auto ids = chainOf({false, false, false, false}, a, b);
            check(join(ids) == "sword_light1 sword_light2 sword_light3 sword_light1", "L L L L: three cuts, then round again (" + join(ids) + ")");
            check(a.comboInputs == "LLLL", "the combo display's inputs follow it (" + a.comboInputs + ")");
        }
        {
            Human a, b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F); b.health = b.maxHealth = 1000.0f;
            auto ids = chainOf({false, true}, a, b);
            check(join(ids) == "sword_light1 sword_rising", "L H: the Rising Cut (" + join(ids) + ")");
            runFor(1.0f, {&a, &b});
            check(b.react == React::Launch || b.pendingLift > 10.0f, "which launches");
            check(a.comboHits == 2 && a.comboLaunched, "two hits counted, the launch noted (" + std::to_string(a.comboHits) + ")");
        }
        {
            Human a, b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F); b.health = b.maxHealth = 1000.0f;
            auto ids = chainOf({false, false, true}, a, b);
            check(join(ids) == "sword_light1 sword_light2 sword_cleave", "L L H: Cleave (" + join(ids) + ")");
        }
        // the staffs branch as the sword does (Eddie, 2026-12-21: "as complete as the sword and hammer")
        for (const char* set : { "martial_staff", "ice_staff" }) {
            const Moveset* st = gMovesets.find(set);
            const bool ice = std::string(set) == "ice_staff";
            const std::string p = ice ? "rim_" : "ms_";
            const std::string s = ice ? "rim_" : "ms_strike";
            auto staffChain = [&](std::vector<bool> h) {
                Human a, b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -9}, -F); b.health = b.maxHealth = 1000.0f;
                a.moveset = st; a.weaponWeight = st ? st->refWeight : 1.0f;
                return st ? join(chainOf(h, a, b)) : std::string("no moveset");
            };
            check(staffChain({false, true}) == s + "1 " + p + "rising", std::string(set) + ": L H launches (" + staffChain({false, true}) + ")");
            check(staffChain({false, false, true}) == s + "1 " + s + "2 " + p + "sweep", std::string(set) + ": L L H the sweep (" + staffChain({false, false, true}) + ")");
            check(staffChain({false, false, false, true}) == s + "1 " + s + "2 " + s + "3 " + p + "drive", std::string(set) + ": L L L H the drive");
            check(staffChain({false, false, false, false, false, true}) == s + "1 " + s + "2 " + s + "3 " + s + "4 " + s + "5 " + p + "quake",
                  std::string(set) + ": five lights then H the quake (" + staffChain({false, false, false, false, false, true}) + ")");
            check(staffChain({true, true, true}) == p + "smash " + p + "drive " + p + "quake", std::string(set) + ": H H H smash, drive, quake (" + staffChain({true, true, true}) + ")");
        }
        {
            Human a, b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F); b.health = b.maxHealth = 1000.0f;
            auto ids = chainOf({true, true, true}, a, b);
            check(join(ids) == "sword_heavy sword_cleave sword_crush", "H H H: Heavy Slash, Cleave, Crushing Blow (" + join(ids) + ")");
            check(a.comboInputs == "HHH", "inputs HHH (" + a.comboInputs + ")");
        }
        {
            Human a, b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F); b.health = b.maxHealth = 1000.0f;
            auto ids = chainOf({false, true, false}, a, b);
            check(ids.size() == 3 && ids[2] == "-", "the Rising Cut ends the ground chain (jump to follow) (" + join(ids) + ")");
            runFor(2.0f, {&a, &b});
            tick({&a, &b}, {press(true)});
            check(a.comboInputs == "L", "after a pause, a new combo starts (" + a.comboInputs + ")");
        }
        {
            // in the air: Air Slash > Air Cross > Plunge
            Human a; stand(a, {0, 0, 0}, F); a.grounded = false; a.hasAirAttack = true;
            tick({&a}, {press(true)});
            check(a.attack.active() && a.attack.def().id == "sword_air_light", "in the air: the Air Slash");
            while (a.attack.active() && a.attack.t < a.attack.def().activeStart) tick({&a});
            tick({&a}, {press(true)});
            for (int i = 0; i < 200 && a.attack.active() && a.attack.chain == 0; i++) tick({&a});
            check(a.attack.active() && a.attack.def().id == "sword_air_light2", "light again: the Air Cross");
            while (a.attack.active() && a.attack.t < a.attack.def().activeStart) tick({&a});
            tick({&a}, {press(false, true)});
            for (int i = 0; i < 200 && a.attack.active() && a.attack.chain == 1; i++) tick({&a});
            check(a.attack.active() && a.attack.kind == AttackKind::AirHeavy, "heavy: the plunge");
        }
        {
            // Eddie: no plunge after an air light. The air swing is spent
            // once its chain is over, but heavy still plunges
            Human a; stand(a, {0, 0, 0}, F); a.grounded = false; a.hasAirAttack = true;
            tick({&a}, {press(true)});
            for (int i = 0; i < 200 && a.attack.active(); i++) { a.grounded = false; tick({&a}); }
            a.grounded = false;
            tick({&a}, {press(true)});
            check(!a.attack.active(), "a second air light in one jump: no");
            tick({&a}, {press(false, true)});
            check(a.attack.active() && a.attack.kind == AttackKind::AirHeavy, "but heavy after the air chain is over: the plunge");
        }
        {
            // an early press (before the hit window) is kept
            Human a, b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F); b.health = b.maxHealth = 1000.0f;
            tick({&a, &b}, {press(true)});
            tick({&a, &b});
            tick({&a, &b}, {press(false, true)});
            check(a.attack.t < a.attack.def().activeStart && a.attack.queuedHeavy, "a heavy pressed early in the Slash is kept");
            for (int i = 0; i < 200 && a.attack.active() && a.attack.chain == 0; i++) tick({&a, &b});
            check(a.attack.active() && a.attack.def().id == "sword_rising", "and goes: the Rising Cut");
        }
        check(gMovesets.attack("sword_rising") && gMovesets.attack("sword_rising")->display == "Rising Cut", "attacks carry their display names");
    }

    std::printf("heavy\n");
    {
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        auto ev = runFor(1.3f, {&a, &b}, {press(false, true)});
        check(a.attack.kind == AttackKind::None && ev.size() == 1, "one heavy, one hit");
        check(std::fabs(b.health - (100.0f - 12.0f * atk(AttackKind::Heavy).damage)) < 0.01f, "hits harder");
        check(b.react == React::Stumble && hitSpeed(b) < Ragdoll::KNOCKDOWN_DV,
              "the sword's heavy staggers a plain body (the launch is Slash > heavy)");
        Human c, t;
        stand(c, {0, 0, 0}, F); stand(t, {0, 0, -8}, -F);
        t.poise = t.maxPoise = 60.0f;                      // a tough one, armored against stumbles
        t.armor = 3;
        runFor(1.3f, {&c, &t}, {press(false, true)});
        check(hitSpeed(t) <= combat::FLINCH_KNOCK + 0.01f && t.poise > 0.0f && t.react == React::None,
              "an armored body with poise left shrugs it off: no reaction");
    }

    std::printf("poise\n");
    {
        // lights wear it down; the hit that breaks it staggers
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        a.infiniteStamina = true;
        int hits = 0; bool broke = false;
        const int need = (int)std::ceil(combat::POISE_BASE / atk(AttackKind::Light).poise - 1e-4f);
        for (int n = 0; n < need + 3 && !broke; n++) {
            auto ev = runFor(0.7f, {&a, &b}, {press(true)});
            for (auto& e : ev) { hits++; if (e.poiseBroken) broke = true; }
            if (!broke) check(hitSpeed(b) < Ragdoll::KNOCKDOWN_DV && b.react == React::Flinch, "hit " + std::to_string(hits) + ": a flinch");
            b.hitstun = 0.0f; b.react = React::None;
            b.hits.clear();
        }
        check(broke && hits == need, "light hits break a body's poise on the " + std::to_string(need) + "th (" + std::to_string(hits) + ")");
        check(b.poise == b.maxPoise, "which refills once broken");
        // after a while without hits it refills on its own
        b.poise = 5.0f; b.sincePoiseHit = 0.0f;
        runFor(combat::POISE_DELAY + 1.0f, {&b});
        check(b.poise == b.maxPoise, "and refills after a few seconds without hits");

        // hyper armour: a light hit on a heavy past armor_from doesn't break it
        Human c, d;
        stand(c, {0, 0, 0}, F); stand(d, {0, 0, -8}, -F);
        d.poise = 5.0f; d.sincePoiseHit = 0.0f;
        tick({&c, &d}, {HumanIntent(), press(false, true)});
        float lightHit = atk(AttackKind::Light).activeStart;
        float wait = atk(AttackKind::Heavy).armorFrom - lightHit + 0.02f;
        runFor(wait, {&c, &d});
        auto ev = runFor(lightHit + 0.1f, {&c, &d}, {press(true)});
        check(!ev.empty() && ev[0].target == d.uuid, "a light hit lands on the heavy");
        check(d.attack.kind == AttackKind::Heavy, "hyper armour: the heavy goes on with almost no poise");
        // without armour, the same hit breaks low poise and interrupts
        Human e2, f2;
        stand(e2, {0, 0, 0}, F); stand(f2, {0, 0, -8}, -F);
        f2.poise = 5.0f; f2.sincePoiseHit = 0.0f;
        tick({&e2, &f2}, {press(true), press(true)});
        ev = runFor(0.25f, {&e2, &f2});
        bool interrupted = false;
        for (auto& x : ev) if (x.target == f2.uuid && x.poiseBroken) interrupted = true;
        check(interrupted && !f2.attack.active(), "a swing without armour is interrupted when poise breaks");
    }

    std::printf("weapon weight\n");
    {
        Human light, heavy;
        stand(light, {0, 0, 0}, F); stand(heavy, {20, 0, 0}, F);
        heavy.weaponWeight = SWORD->refWeight + 4.0f;
        tick({&light, &heavy}, {press(true), press(true)});
        check(heavy.stamina < light.stamina, "a heavier sword costs more stamina");
        runFor(0.3f, {&light, &heavy});
        check(heavy.attack.t < light.attack.t, "and swings slower");
        check(heavy.attack.poiseScale > 1.0f, "and is harder on poise");
    }

    std::printf("guard\n");
    {
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        HumanIntent g; g.guard = true;
        std::vector<combat::HitEvent> ev;
        for (int i = 0; i < 60; i++) {
            auto e = tick({&a, &b}, {i == 0 ? press(true) : HumanIntent(), g});
            ev.insert(ev.end(), e.begin(), e.end());
        }
        check(ev.size() == 1 && ev[0].blocked, "blocked");
        check(std::fabs(b.health - (100.0f - 12.0f * combat::GUARD_KEEP)) < 0.01f, "a little gets through");
        check(b.stamina < 100.0f, "costs stamina");
        // from behind the guard does nothing
        Human c, d;
        stand(c, {0, 0, 0}, F); stand(d, {0, 0, -8}, F);  // d faces away
        ev.clear();
        for (int i = 0; i < 60; i++) {
            auto e = tick({&c, &d}, {i == 0 ? press(true) : HumanIntent(), g});
            ev.insert(ev.end(), e.begin(), e.end());
        }
        check(ev.size() == 1 && !ev[0].blocked, "not from behind");
        // out of stamina it breaks
        Human e, f;
        stand(e, {0, 0, 0}, F); stand(f, {0, 0, -8}, -F);
        f.stamina = 5.0f;
        ev.clear();
        for (int i = 0; i < 80; i++) {
            auto x = tick({&e, &f}, {i == 0 ? press(false, true) : HumanIntent(), g});
            ev.insert(ev.end(), x.begin(), x.end());
        }
        check(ev.size() == 1 && ev[0].guardBroken, "the guard breaks without stamina");
    }

    std::printf("parry\n");
    {
        // the guard goes up just before the blade arrives
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        HumanIntent g; g.guard = true;
        std::vector<combat::HitEvent> ev;
        float hitAt = atk(AttackKind::Light).activeStart;
        int raise = (int)std::lround((hitAt - 0.08f) / DT);
        for (int i = 0; i < 40; i++) {
            auto e = tick({&a, &b}, {i == 0 ? press(true) : HumanIntent(), i >= raise ? g : HumanIntent()});
            ev.insert(ev.end(), e.begin(), e.end());
        }
        check(ev.size() == 1 && ev[0].parried && ev[0].damage == 0.0f, "a guard raised just in time parries");
        check(b.health == 100.0f && b.stamina >= 99.0f, "nothing gets through, no stamina spent");
        check(!a.attack.active() && a.exposed > 0.0f, "the attacker's swing is knocked aside: exposed");
        tick({&a, &b}, {press(true)});
        check(!a.attack.active(), "exposed: can't attack");
        tick({&a, &b}, {g});
        check(!a.guarding, "nor guard");
        // a riposte while it reels
        ev.clear();
        for (int i = 0; i < 40 && ev.empty(); i++) {
            auto e = tick({&b, &a}, {i == 0 ? press(true) : HumanIntent()});
            ev.insert(ev.end(), e.begin(), e.end());
        }
        check(ev.size() == 1 && ev[0].riposte && ev[0].knockedDown, "a riposte on the exposed body: critical, knocked down");
        check(std::fabs(a.health - (100.0f - 12.0f * combat::RIPOSTE_DAMAGE)) < 0.01f, "for RIPOSTE_DAMAGE times the damage");
        check(a.exposed == 0.0f, "and it's no longer exposed");
        // too early (guard held long before) is an ordinary block
        Human c, d;
        stand(c, {0, 0, 0}, F); stand(d, {0, 0, -8}, -F);
        ev.clear();
        for (int i = 0; i < 20; i++) tick({&c, &d}, {HumanIntent(), g});
        for (int i = 0; i < 40; i++) {
            auto e = tick({&c, &d}, {i == 0 ? press(true) : HumanIntent(), g});
            ev.insert(ev.end(), e.begin(), e.end());
        }
        check(ev.size() == 1 && ev[0].blocked && !ev[0].parried, "a guard held up a while blocks (no parry)");
        // exposure wears off
        Human x, y;
        stand(x, {0, 0, 0}, F); stand(y, {0, 0, -40}, -F);
        x.exposed = combat::EXPOSED_TIME;
        runFor(combat::EXPOSED_TIME + 0.1f, {&x, &y});
        tick({&x, &y}, {press(true)});
        check(x.exposed == 0.0f && x.attack.active(), "exposure wears off: it can attack again");
    }

    std::printf("dodging\n");
    {
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        tick({&a, &b}, {press(true)});
        // b rolls just as the swing becomes active
        runFor(atk(AttackKind::Light).activeStart - 0.1f, {&a, &b});
        b.move = Human::Move::Roll; b.moveTimer = Human::ROLL_TIME;
        auto ev = runFor(atk(AttackKind::Light).activeEnd - atk(AttackKind::Light).activeStart + 0.15f, {&a, &b});
        bool landed = false; for (auto& e : ev) landed = landed || !e.perfectDodge;
        check(!landed && b.health == 100.0f, "a roll's i-frames dodge it");
        check(ev.size() == 1 && ev[0].perfectDodge, "rolled just as it came: a perfect dodge");
    }

    std::printf("stamina\n");
    {
        Human a;
        stand(a, {0, 0, 0}, F);
        a.stamina = 0.0f;
        tick({&a}, {press(true)});
        check(!a.attack.active(), "no stamina, no attack");
        runFor(combat::STAMINA_DELAY + 1.0f, {&a});
        check(a.stamina > 20.0f, "comes back after a pause");
        a.infiniteStamina = true;
        for (int i = 0; i < 20; i++) { tick({&a}, {press(true)}); runFor(0.7f, {&a}); }
        check(a.stamina == a.maxStamina, "infinite in Test Play");
    }

    std::printf("air attacks\n");
    {
        Human a, b;
        stand(a, {0, 6, 0}, F); a.grounded = false;
        stand(b, {0, 0, -8}, -F);
        tick({&a, &b}, {press(true)});
        check(a.attack.kind == AttackKind::AirLight, "light in the air: the lurch");
        check(a.velocity.y >= combat::LURCH_UP - 0.01f, "with a little lift");
        runFor(0.8f, {&a, &b});
        tick({&a, &b}, {press(true)});
        check(!a.attack.active(), "one air attack per jump");

        Human p, n1, n2;
        stand(p, {0, 8, 0}, F); p.grounded = false; p.hasAirAttack = true;
        stand(n1, {0, 0, -6}, -F); stand(n2, {0, 0, 6}, F);   // one in front, one behind
        tick({&p, &n1, &n2}, {HumanIntent(), HumanIntent(), HumanIntent()});
        tick({&p, &n1, &n2}, {press(false, true)});
        check(p.attack.kind == AttackKind::AirHeavy, "heavy in the air: the plunge");
        auto ev = runFor(0.5f, {&p, &n1, &n2});
        check(ev.empty() && p.attack.plunging, "hangs, then falls, hitting nothing on the way");
        p.position.y = 0.0f; p.grounded = true;               // lands
        ev = runFor(0.3f, {&p, &n1, &n2});
        check(p.attack.landed, "slams on landing");
        check(ev.size() == 2, "hits all around (" + std::to_string(ev.size()) + ")");
        check(hitSpeed(n2) >= Ragdoll::KNOCKDOWN_DV, "and knocks them down");
    }

    std::printf("every weapon's air set\n");
    {
        // (Eddie, 2026-12-13: "air attacks with the new weapons seem to be incomplete")
        for (const char* id : { "sword", "axe", "club", "spear", "martial_staff", "dagger", "warhammer", "greatsword" }) {
            const Moveset* ms = gMovesets.find(id);
            if (!ms) { check(false, std::string(id) + ": its moveset"); continue; }
            const AttackDef* al = ms->airLight;
            const AttackDef* ah = ms->airHeavy;
            bool chain = al && ah && al->nextHeavy == ah && (!al->nextLight || al->nextLight->nextHeavy == ah);
            bool own = ah && (std::string(id) == "sword" || ah->id != "sword_plunge");
            check(chain && own, std::string(id) + ": an air light" + (al && al->nextLight ? " (and a second)" : "") +
                  ", each going to its own plunge (" + (ah ? ah->id : std::string("none")) + ")");
            // in the air: light lands on one ahead, then heavy plunges and slams everyone round
            Human p, n1, n2;
            stand(p, {0, 8, 0}, F); p.grounded = false; p.hasAirAttack = true;
            p.moveset = ms; p.weaponWeight = ms->refWeight;
            stand(n1, {0, 8, -6}, -F); n1.grounded = false;
            stand(n2, {0, 0, 7}, F);
            tick({&p, &n1, &n2}, {press(true)});
            bool light = p.attack.active() && p.attack.kind == AttackKind::AirLight;
            auto ev = runFor(0.35f, {&p, &n1, &n2});
            tick({&p, &n1, &n2}, {press(false, true)});
            for (int i = 0; i < 90 && !(p.attack.active() && p.attack.kind == AttackKind::AirHeavy); i++) tick({&p, &n1, &n2}, {press(false, true)});
            bool plunge = p.attack.active() && p.attack.kind == AttackKind::AirHeavy;
            n1.position = glm::vec3(0, 0, -6); n1.grounded = true; n1.velocity = glm::vec3(0.0f);
            runFor(0.3f, {&p, &n1, &n2});
            p.position.y = 0.0f; p.grounded = true;
            n1.health = n2.health = 100.0f;
            auto slam = runFor(0.4f, {&p, &n1, &n2});
            check(light && plunge && slam.size() == 2,
                  std::string("  ") + id + ": air light, then the plunge; the slam hits both (" + std::to_string(slam.size()) + ")");
        }
    }

    std::printf("death\n");
    {
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        b.health = 5.0f;
        auto ev = runFor(1.0f, {&a, &b}, {press(true)});
        check(ev.size() == 1 && ev[0].killed && b.dead(), "dies at zero");
        check(b.ragdoll.stayDown, "and stays down");
        ev = runFor(1.0f, {&a, &b}, {press(true)});
        check(ev.empty(), "the dead aren't hit again");
    }

    std::printf("reactions and multi-hit swings\n");
    {
        // the martial staff's Whirl (its fourth light) spins through twice: two hits on one body
        const Moveset* staff = gMovesets.find("martial_staff");
        const AttackDef* l3 = staff ? staff->get(AttackKind::Light, 3) : nullptr;
        check(l3 && l3->windowCount() == 2, "the martial staff's Whirl has two hit windows");
        if (l3) {
            Human a, b;
            stand(a, {0, 0, 0}, F); stand(b, {0, 0, -7}, -F);
            a.moveset = staff;
            a.attack = AttackState(); a.attack.kind = AttackKind::Light; a.attack.chain = 3; a.attack.d = l3;
            a.attack.dir = F;
            std::vector<combat::HitEvent> ev;
            for (int i = 0; i < 60 && a.attack.active(); i++) {
                combat::advanceAttack(a, DT);
                combat::resolveHits({&a, &b}, nullptr, ev);
            }
            check(ev.size() == 2 && ev[0].window == 0 && ev[1].window == 1,
                  "it hits the same body once in each (" + std::to_string(ev.size()) + ")");
            check(ev.size() == 2 && ev[1].combo == 2, "and counts them as a combo");
        }
        // a guard's armor: lights only wear its poise
        Human a, g;
        stand(a, {0, 0, 0}, F); stand(g, {0, 0, -8}, -F);
        g.armor = 1; g.poise = g.maxPoise = 50.0f;
        auto ev = runFor(1.0f, {&a, &g}, {press(true)});
        check(ev.size() == 1 && ev[0].react == React::None && !g.stunned(), "armor 1: a light doesn't move it");
        // a hit gets everything a listener needs
        check(ev.size() == 1 && ev[0].damage > 0.0f && ev[0].combo == 1 && glm::length(ev[0].dir) > 0.5f,
              "the hit says its damage, combo and direction");
    }

    std::printf("line of sight\n");
    {
        Human a, b;
        stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
        std::vector<combat::HitEvent> ev;
        tick({&a, &b}, {press(true)});
        for (int i = 0; i < 60; i++) {
            combat::advanceAttack(a, DT);
            combat::resolveHits({&a, &b}, [](glm::vec3, glm::vec3) { return false; }, ev);
        }
        check(ev.empty(), "a wall in between stops it");
    }

    // enemies using these moves: tests/npc_test.cpp

    std::printf("guard crush (the warhammer: movesets.toml guard_crush)\n");
    {
        const Moveset* HAMMER = gMovesets.find("warhammer");
        check(HAMMER && HAMMER->light.size() == 3 && HAMMER->heavy, "the warhammer's moveset: three lights and a heavy");
        if (HAMMER) {
            check(HAMMER->light[0]->guardCrush > 1.0f && HAMMER->heavy->guardCrush > HAMMER->light[0]->guardCrush,
                  "its blows crush guards, the heavy most");
            // the same 12-damage light blocked: from a sword, then from the hammer
            auto blocked = [&](const Moveset* ms, float& lostHealth, float& lostStamina) {
                Human a, b;
                stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
                a.moveset = ms; a.weaponWeight = ms->refWeight;
                HumanIntent g; g.guard = true;
                int n = 0;
                for (int i = 0; i < 120; i++)
                    for (auto& e : tick({&a, &b}, {i == 0 ? press(true) : HumanIntent(), g})) n += e.blocked ? 1 : 0;
                lostHealth = 100.0f - b.health; lostStamina = b.maxStamina - b.stamina;
                return n;
            };
            float hs = 0, ss = 0, hh = 0, sh = 0;
            const int nb = blocked(SWORD, hs, ss), nh = blocked(HAMMER, hh, sh);
            check(nb == 1 && nh == 1, "both blocked");
            check(sh > ss * 1.5f, "blocking the hammer costs far more stamina (" + std::to_string(sh) + " vs " + std::to_string(ss) + ")");
            check(hh > hs, "and more of it gets through (" + std::to_string(hh) + " vs " + std::to_string(hs) + ")");
        }
    }

    std::printf("focus (every weapon: game/Combat.h FOCUS_*)\n");
    {
        struct P : Human { bool isPlayer() const override { return true; } };
        // a player's heavy spends every whole pip; an NPC's spends none
        {
            P a; Human b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
            a.focus = 2.6f;
            tick({&a, &b}, {press(false, true)});
            check(a.attack.active() && a.attack.focus == 2 && std::fabs(a.focus - 0.6f) < 1e-3f,
                  "a heavy spends every whole pip (2 of 2.6: " + std::to_string(a.attack.focus) + " spent)");
            Human n; stand(n, {0, 0, 0}, F); n.focus = 3.0f;
            tick({&n}, {press(false, true)});
            check(n.attack.focus == 0, "an NPC's doesn't");
            P l; stand(l, {0, 0, 0}, F); l.focus = 3.0f;
            tick({&l}, {press(true)});
            check(l.attack.focus == 0 && l.focus == 3.0f, "nor does a light");
        }
        // it hits harder, per pip
        auto heavyHit = [&](float focus) {
            P a; Human b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -8}, -F);
            b.poise = b.maxPoise = 1e6f;
            a.focus = focus;
            auto ev = runFor(1.6f, {&a, &b}, {press(false, true)});
            return ev.empty() ? 0.0f : ev[0].damage;
        };
        const float d0 = heavyHit(0.0f), d3 = heavyHit(3.0f);
        check(d0 > 0.0f && std::fabs(d3 / d0 - (1.0f + 3.0f * combat::FOCUS_DAMAGE)) < 0.02f,
              "three pips: " + std::to_string(d3 / d0) + "x the damage");
        // the weapon grows through the wind-up, stays through the hit, comes back after
        {
            for (auto kind : {AttackKind::Light, AttackKind::Heavy}) {
                AttackState swing;
                swing.kind = kind;
                swing.d = &atk(kind);
                check(swing.grow(true) == 1.0f, "weapon starts at resting length");
                swing.t = swing.d->activeStart;
                float expected = kind == AttackKind::Light ? 1.15f : 1.25f;
                check(std::fabs(swing.grow(true) - expected) < 0.001f && swing.grow(false) == 1.0f,
                      "only the player's melee strike gains reach");
                swing.t = swing.d->duration;
                check(swing.grow(true) == 1.0f, "base extension ends in recovery");
                swing.t = swing.d->activeStart;
                swing.kind = AttackKind::Cast;
                check(swing.grow(true) == 1.0f, "casting does not extend the weapon");
            }
            AttackState st; st.d = &atk(AttackKind::Heavy); st.focus = 3;
            st.t = 0.0f; const float g0 = st.grow();
            st.t = st.d->activeStart; const float g1 = st.grow();
            st.t = st.d->activeEnd + 0.4f; const float g2 = st.grow();
            check(g0 < 1.01f && std::fabs(g1 - (1.0f + 3.0f * combat::FOCUS_GROW)) < 0.01f && g2 < 1.01f,
                  "it grows to " + std::to_string(g1) + "x through the swing, then back");
            AttackState c; c.d = gMovesets.attack("ms_smash"); c.held = false;
            c.charged = c.d ? c.d->chargeTime : 0.0f; c.t = c.d ? c.d->activeStart : 0.0f;
            check(c.d && std::fabs(c.grow() - (1.0f + combat::CHARGE_GROW)) < 0.01f, "a full charge grows it too (" + std::to_string(c.grow()) + "x)");
        }
        // and reaches with it: a body past the heavy's reach is hit with three pips (the sweep, no posed blade)
        {
            const float far = atk(AttackKind::Heavy).reach * 1.8f;
            auto reaches = [&](float focus) {
                P a; Human b; stand(a, {0, 0, 0}, F); stand(b, {0, 0, -far}, -F);
                a.focus = focus;
                a.attack = AttackState(); a.attack.kind = AttackKind::Heavy; a.attack.d = &atk(AttackKind::Heavy); a.attack.dir = F; a.attack.focus = (int)focus;
                std::vector<combat::HitEvent> ev;
                for (int i = 0; i < 120 && a.attack.active(); i++) { combat::advanceAttack(a, DT); combat::resolveHits({&a, &b}, nullptr, ev); }
                return !ev.empty();
            };
            check(!reaches(0.0f) && reaches(3.0f), "a grown weapon reaches further (" + std::to_string((int)far) + " voxels out)");
        }
        // focused, the heavy has armour from its start
        {
            AttackState st; st.d = &atk(AttackKind::Heavy); st.focus = 1; st.kind = AttackKind::Heavy; st.t = 0.01f;
            check(st.armored(), "a focused heavy can't be staggered out of its wind-up");
        }
    }

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
