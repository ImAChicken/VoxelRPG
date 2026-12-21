// Headless checks for ground effects (game/GroundEffects.h, Simulation::leaveGround /
// runGroundEffects; docs/engine/ground-effects.md): the definitions load, the slams
// leave theirs, a ring grows from its age and hits each body once as its front passes,
// only inside its arc and its full size, then ends; a short-lived one goes with its
// ground. Run from the repo root. (Claude, 2026-12-17)
#include "TestWorld.h"
#include <cstdio>
#include <map>
#include "game/CombatKit.h"
#include "character/HeldItemModel.h"
#include "sim/SpellSystem.h"

using namespace testworld;

static Npc* dummyAt(World& w, glm::vec3 at) {
    Npc* d = w.sim.npcs().spawn("dummy", at, glm::vec3(0, 0, -1));
    if (d) { d->maxHealth = d->health = 5000.0f; d->healthSeen = d->health; }
    return d;
}

// step for some seconds, counting the owner's hits on each body and when the first landed
struct Hits { std::map<EntityId, int> count; std::map<EntityId, float> first; };
static Hits run(World& w, float seconds, EntityId owner) {
    Hits h;
    float t = 0.0f;
    for (int i = 0; i < (int)(seconds / DT + 0.5f); i++) {
        w.sim.step(DT);
        t += DT;
        for (const SimEvent& e : w.sim.takeEvents())
            if (e.kind == SimEvent::Kind::Hit && e.a == owner) {
                if (!h.count[e.b]) h.first[e.b] = t;
                h.count[e.b]++;
            }
    }
    return h;
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gHeldModels.loadDir("data/models/held");

    std::printf("the definitions\n");
    {
        const ground::Def* e = gGroundEffects.find("earthshaker");
        const ground::Def* g = gGroundEffects.find("greatsword_slam");
        check(e && e->built && e->shape == ground::Shape::Ring && e->trigger == ground::Trigger::Front,
              "earthshaker: a ring acting on its front");
        check(e && e->growTo == 24.0f && e->growSpeed == 60.0f && e->arc == 180.0f && e->damage == 14.0f && e->react == React::Knockdown,
              "  the numbers the warhammer's shockwave had (24 vox at 60/s, all round, 14, knockdown)");
        check(g && g->built && g->growTo == 56.0f && g->growSpeed == 75.0f && g->arc == 32.0f && g->react == React::Stumble,
              "greatsword_slam: 56 vox at 75/s, 32 degrees either side, stumble");
        for (const char* atk : { "wh_quake", "gs_slam" }) {
            const AttackDef* d = gMovesets.attack(atk);
            check(d && d->grounds.size() == 1 && gGroundEffects.find(d->grounds[0].id) && d->groundAt(d->grounds[0]) == d->activeStart
                      && d->blade && d->effect.empty() && !d->bladeOnly(),
                  std::string("  ") + atk + " leaves it at the strike, and still hits with the blade");
        }
        // the spells' zones are ground effects too (step 2): one per area, wall and rune spell, from spells.toml
        int zones = 0, spellsWith = 0;
        for (const auto& s : gSpells.all())
            if (s->delivery == spell::Delivery::Area || s->delivery == spell::Delivery::Rune || (s->delivery == spell::Delivery::Wall && !s->effects.empty())) {
                spellsWith++;
                const ground::Def* z = gGroundEffects.find(ground::Registry::spellId(s->id));
                zones += z && z->built && z->spell == s->id && z->radius == (s->delivery == spell::Delivery::Wall ? 2.0f : s->radius);
            }
        check(spellsWith > 0 && zones == spellsWith, "every area, wall and rune spell has its zone (" + std::to_string(zones) + " of " + std::to_string(spellsWith) + ")");
        const ground::Def* rune = gGroundEffects.find("spell:frost_rune");
        const ground::Def* cloud = gGroundEffects.find("spell:spore_cloud");
        const ground::Def* nova = gGroundEffects.find("spell:frost_nova");
        check(rune && rune->trigger == ground::Trigger::Enter && rune->telegraph > 0.0f && rune->endsTriggers == 1, "  a rune: armed after a moment, the first in it sets it off");
        check(cloud && cloud->trigger == ground::Trigger::Every && cloud->endsSeconds == gSpells.find("spore_cloud")->duration,
              "  a lasting area: every so often, for its duration");
        check(nova && nova->trigger == ground::Trigger::Once, "  an area with no duration: once");
    }

    World w;
    const glm::vec3 C(256.0f, (float)GROUND, 256.0f);
    Player& p = w.player(C + glm::vec3(0, 0, -6));
    w.run(0.5f);

    std::printf("a ring all round\n");
    {
        Npc* ahead = dummyAt(w, C + glm::vec3(0, 0, 15));
        Npc* behind = dummyAt(w, C + glm::vec3(0, 0, -15));
        Npc* far = dummyAt(w, C + glm::vec3(35, 0, 0));
        w.run(0.5f);
        w.sim.takeEvents();
        check(w.sim.leaveGround("earthshaker", p.uuid, C, glm::vec3(0, 0, 1)), "left");
        check(w.sim.groundEffects().size() == 1, "  one on the ground");
        Hits h = run(w, 1.0f, p.uuid);
        check(h.count[ahead->uuid] == 1 && h.count[behind->uuid] == 1, "  it hits the bodies ahead and behind, once each");
        check(h.count[far->uuid] == 0, "  not one past its full size (35 voxels)");
        float t = h.first[ahead->uuid];
        check(t > 0.12f && t < 0.32f, "  as its front passes (15 voxels at 60/s: " + std::to_string(t).substr(0, 4) + " s)");
        check(w.sim.groundEffects().empty(), "  and it's gone once grown");
        for (Npc* n : { ahead, behind, far }) n->health = 0.0f;
        w.run(0.2f);
    }

    std::printf("an arc ahead\n");
    {
        Npc* ahead = dummyAt(w, C + glm::vec3(0, 0, 30));
        Npc* side = dummyAt(w, C + glm::vec3(30, 0, 0));
        w.run(0.5f);
        w.sim.takeEvents();
        w.sim.leaveGround("greatsword_slam", p.uuid, C, glm::vec3(0, 0, 1));
        Hits h = run(w, 1.2f, p.uuid);
        check(h.count[ahead->uuid] == 1, "the greatsword's slam hits the body ahead");
        check(h.count[side->uuid] == 0, "  not one off to the side (outside 32 degrees)");
        for (Npc* n : { ahead, side }) n->health = 0.0f;
        w.run(0.2f);
    }

    std::printf("what isn't left\n");
    {
        check(!w.sim.leaveGround("no_such_effect", p.uuid, C, glm::vec3(0, 0, 1)), "an unknown one is refused");
        check(w.sim.groundEffects().empty(), "  nothing on the ground");
    }

    std::printf("gone with its ground\n");
    {
        const glm::vec3 at(440.0f, (float)GROUND, 440.0f);           // in chunk (3, 3), away from everyone
        w.sim.leaveGround("greatsword_slam", p.uuid, at, glm::vec3(1, 0, 0));
        w.chunks.setChunk(3, 3, nullptr);
        w.run(0.05f);
        check(w.sim.groundEffects().empty(), "a short-lived one goes when its chunk unloads");
    }

    std::printf("the lightning strike\n");
    {
        const ground::Def* L = gGroundEffects.find("lightning_strike");
        check(L && L->built && L->shape == ground::Shape::Circle && L->trigger == ground::Trigger::Once && L->telegraph == 3.0f && L->unavoidable,
              "a circle that strikes once, 3 s after it's left, and can't be guarded or rolled");
        Npc* in = dummyAt(w, C + glm::vec3(12, 0, 0));
        Npc* guard = dummyAt(w, C + glm::vec3(-8, 0, 6));
        Npc* out = dummyAt(w, C + glm::vec3(0, 0, 26));
        w.run(0.5f);
        w.sim.takeEvents();
        w.sim.leaveGround("lightning_strike", p.uuid, C, glm::vec3(0, 0, 1));
        Hits early;
        bool acted = false; int actedHits = -1;
        float t = 0.0f;
        for (; t < 2.9f; t += DT) {
            guard->guarding = true;                                       // facing the strike, guarding: no use
            guard->facing = glm::normalize(C - guard->position);
            w.sim.step(DT);
            for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid) early.count[e.b]++;
        }
        check(early.count.empty() && w.sim.groundEffects().size() == 1, "  nothing in the first 2.9 s: time to run");
        Hits late;
        for (; t < 3.5f; t += DT) {
            guard->guarding = true;
            guard->facing = glm::normalize(C - guard->position);
            w.sim.step(DT);
            for (const SimEvent& e : w.sim.takeEvents()) {
                if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid) late.count[e.b]++;
                if (e.kind == SimEvent::Kind::GroundActed) { acted = true; actedHits = e.count; }
            }
        }
        check(acted && actedHits == 2, "  then it strikes (" + std::to_string(actedHits) + " bodies)");
        check(late.count[in->uuid] == 1, "  the one standing in it is hit");
        check(late.count[guard->uuid] == 1 && guard->health < guard->maxHealth, "  guarding doesn't save you");
        check(late.count[out->uuid] == 0, "  the one who got out isn't");
        check(w.sim.groundEffects().empty(), "  and it's gone");
        for (Npc* n : { in, guard, out }) n->health = 0.0f;
        w.run(0.2f);
    }

    std::printf("the Storm Warhammer\n");
    {
        const uint16_t HAM = gItems.find("storm_warhammer"), SHIELD = gItems.find("wooden_shield");
        const ItemDef& h = gItems.get(HAM);
        check(HAM && h.twoHanded && h.spell == "call_lightning" && h.moveset == "storm_warhammer" && gHeldModels.find(h.heldModel),
              "two hands, Call Lightning, its moveset and its model");
        CombatKit kit;
        kit.sets[0].off = SHIELD;
        uint16_t cast = 0;
        check(kit.special(HAM, &cast) == CombatKit::Special::Cast && cast == HAM, "  LT casts its spell, even with a shield in the loadout's off hand");
        check(kit.special(gItems.find("iron_warhammer"), &cast) == CombatKit::Special::Guard, "  (the iron one still guards with the shield)");
        const spell::Def* sp = gSpells.find("call_lightning");
        check(sp && sp->delivery == spell::Delivery::Ground && sp->ground == "lightning_strike" && sp->attack &&
              sp->attack->nextLight == gMovesets.attack("sw_thunder_swing") && sp->attack->nextHeavy == gMovesets.attack("sw_stormfall") &&
              sp->attack->comboFrom > 0.0f, "  Call Lightning leaves the strike, and chains into Thunder Swing and Stormfall");

        // cast it, looking down a little, then press heavy: Stormfall, and its ring
        p.inventory.add(HAM, 1);
        p.inventory.equipFrom(p.inventory.find(HAM), EquipSlot::Weapon1);
        p.combatStance = true;
        p.infiniteStamina = true;
        p.mana = p.maxMana;
        w.run(0.3f);
        p.refreshWeapon();
        check(p.moveset == gMovesets.find("storm_warhammer"), "  drawn");
        p.facing = glm::vec3(0, 0, 1);
        p.aimPitch = -20.0f;
        w.sim.takeEvents();
        HumanIntent use; use.useItem = HAM;
        w.sim.setIntent(p.uuid, use);
        w.sim.step(DT);
        w.sim.setIntent(p.uuid, HumanIntent());
        check(p.attack.active() && p.attack.kind == AttackKind::Cast && p.attack.def().spell == "call_lightning", "  LT: the cast");
        bool struck = false, ringLeft = false; glm::vec3 where(0.0f);
        bool pressed = false;
        std::string chained;
        for (float tt = 0.0f; tt < 2.0f; tt += DT) {
            HumanIntent in;
            if (!pressed && p.attack.active() && p.attack.kind == AttackKind::Cast && p.attack.t > 0.3f) { in.attackHeavy = true; pressed = true; }
            w.sim.setIntent(p.uuid, in);
            w.sim.step(DT);
            if (p.attack.active() && p.attack.kind != AttackKind::Cast && chained.empty()) chained = p.attack.def().id;
            for (const SimEvent& e : w.sim.takeEvents())
            {
                if (e.kind == SimEvent::Kind::Quake && e.ground == gGroundEffects.indexOf("lightning_strike")) { struck = true; where = e.at; }
                if (e.kind == SimEvent::Kind::Quake && e.ground == gGroundEffects.indexOf("storm_ring")) ringLeft = true;
            }
        }
        float ahead = glm::dot(where - p.position, glm::vec3(0, 0, 1));
        check(struck, "  the strike is left on the ground");
        check(ahead > 8.0f && ahead < 75.0f, "  ahead, where you look (" + std::to_string((int)ahead) + " voxels)");
        check(chained == "sw_stormfall", "  RT during the cast: " + (chained.empty() ? std::string("nothing") : chained));
        check(ringLeft, "  Stormfall leaves its crackling ring");

        // the second phase of lightning: bolts round the slam, 2 more for every focus pip it spends
        const int BOLT = gGroundEffects.indexOf("storm_bolt");
        auto slam = [&](float pips, std::vector<float>* strikeTimes, Npc* target, bool* targetHit) {
            w.run(4.5f);                                                   // (the spell's cooldown)
            w.sim.takeEvents();
            p.attack = AttackState();
            p.mana = p.maxMana;
            p.focus = pips;
            p.facing = glm::vec3(0, 0, 1);
            HumanIntent u; u.useItem = HAM;
            w.sim.setIntent(p.uuid, u);
            w.sim.step(DT);
            int bolts = 0, struck = 0;
            bool hit = false, heavyPressed = false;
            for (float tt = 0.0f; tt < 3.0f; tt += DT) {
                HumanIntent in;
                if (!heavyPressed && p.attack.active() && p.attack.kind == AttackKind::Cast && p.attack.t > 0.3f) { in.attackHeavy = true; heavyPressed = true; }
                w.sim.setIntent(p.uuid, in);
                w.sim.step(DT);
                for (const SimEvent& e : w.sim.takeEvents()) {
                    if (e.kind == SimEvent::Kind::Quake && e.ground == BOLT) bolts++;
                    if (e.kind == SimEvent::Kind::GroundActed && e.ground == BOLT) { struck++; if (strikeTimes) strikeTimes->push_back(tt); }
                    if (target && e.kind == SimEvent::Kind::GroundActed && e.ground == BOLT && e.count > 0 &&
                        glm::length(glm::vec2(e.at.x - target->position.x, e.at.z - target->position.z)) < 9.0f) hit = true;   // that bolt, on it
                }
            }
            if (targetHit) *targetHit = hit;
            return std::make_pair(bolts, struck);
        };
        auto [b0, s0] = slam(0.0f, nullptr, nullptr, nullptr);
        check(b0 == 2 && s0 == 2 && !p.attack.active(), "  Stormfall with no focus: a second phase of 2 bolts round you (" + std::to_string(b0) + ")");
        // a dummy 22 voxels ahead of where the slam lands: the first bolt falls straight ahead
        Npc* front = dummyAt(w, p.position + glm::vec3(0, 0, 4.0f + p.radius() + 22.0f));
        std::vector<float> times;
        bool aheadHit = false;
        auto [b3, s3] = slam(3.0f, &times, front, &aheadHit);
        check(b3 == 8 && s3 == 8, "  with 3 pips: 8 bolts (" + std::to_string(b3) + ")");
        check(p.focus < 1.0f, "  the pips are spent");
        const float spanS = times.size() > 1 ? times.back() - times.front() : 0.0f;
        check(spanS > 0.7f && spanS < 1.0f, "  falling one after another, round you (" + std::to_string(spanS).substr(0, 4) + " s first to last)");
        check(aheadHit, "  and the bolt in front hits what's there");
        front->health = 0.0f;

        // RB during the cast: Thunder Swing, a forward swing that throws lightning, again and again until the stamina runs out
        {
            const int THROWN = gSpells.find("thrown_lightning") ? gSpells.find("thrown_lightning")->index : -1;
            Npc* target = dummyAt(w, p.position + glm::vec3(0, 0, 45));
            w.run(4.5f);
            w.sim.takeEvents();
            p.attack = AttackState();
            p.infiniteStamina = false;
            p.stamina = p.maxStamina;
            p.mana = p.maxMana;
            p.facing = glm::vec3(0, 0, 1);
            p.aimPitch = 0.0f;
            HumanIntent u; u.useItem = HAM;
            w.sim.setIntent(p.uuid, u);
            w.sim.step(DT);
            const float manaAfterCast = p.mana;
            int throws = 0, swings = 0, bolts = 0;
            bool hitFar = false;
            std::string last;
            float staminaAtEnd = -1.0f;
            for (float tt = 0.0f; tt < 12.0f; tt += DT) {
                HumanIntent in;
                in.attackLight = p.attack.active();            // RB, again and again (only while it's going: a fresh press would start a plain swing)
                w.sim.setIntent(p.uuid, in);
                w.sim.step(DT);
                if (!p.attack.active() && swings > 0 && staminaAtEnd < 0.0f) staminaAtEnd = p.stamina;
                if (p.attack.active() && p.attack.def().id != last) {
                    last = p.attack.def().id;
                    if (last.rfind("sw_thunder_swing", 0) == 0) swings++;
                }
                for (const SimEvent& e : w.sim.takeEvents()) {
                    if (e.kind == SimEvent::Kind::Spell && e.spell == THROWN && e.stage == SpellSystem::Cast) throws++;
                    if (e.kind == SimEvent::Kind::Quake && e.ground != gGroundEffects.indexOf("lightning_strike")) bolts++;   // (not the cast's own strike)
                    if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid && e.b == target->uuid && e.attack == AttackKind::Cast) hitFar = true;
                }
            }
            check(swings >= 4 && throws == swings, "  RB during it: Thunder Swings, each throwing lightning (" + std::to_string(swings) + " swings, " + std::to_string(throws) + " throws)");
            check(bolts == 0, "  no ground effects of its own");
            check(hitFar, "  thrown forward: it hits a body 45 voxels ahead");
            check(staminaAtEnd >= 0.0f && staminaAtEnd < 18.0f, "  until the stamina runs out (" + std::to_string((int)staminaAtEnd) + " left when it stopped)");
            check(p.mana >= manaAfterCast, "  the throws cost no mana");
            target->health = 0.0f;
            p.infiniteStamina = true;
        }

        // RT at the end of the Thunder Swings: Thunder Slam: the ground at once (thrown up), then lightning, and a
        // lightning wolf on your side for each focus pip
        auto thunderSlam = [&](float pips, Npc* target, float* rose, bool* struck, std::string* chainedTo) {
            w.run(4.5f);
            w.sim.takeEvents();
            p.attack = AttackState();
            p.mana = p.maxMana;
            p.facing = glm::vec3(0, 0, 1);
            HumanIntent u; u.useItem = HAM;
            w.sim.setIntent(p.uuid, u);
            w.sim.step(DT);
            const int WOLF = gGroundEffects.indexOf("wolf_call");
            bool rb = false, rt = false;
            float groundY = target ? target->position.y : 0.0f, top = 0.0f;
            for (float tt = 0.0f; tt < 4.0f; tt += DT) {
                HumanIntent in;
                if (!rb && p.attack.active() && p.attack.kind == AttackKind::Cast && p.attack.t > 0.3f) { in.attackLight = true; rb = true; }
                if (rb && !rt && p.attack.active() && p.attack.def().id == "sw_thunder_swing" && p.attack.t > 0.4f) {
                    p.focus = pips;                                  // (whatever its hits built: exactly these)
                    in.attackHeavy = true; rt = true;
                }
                if (rt && p.attack.active() && p.attack.def().id == "sw_thunder_swing") { p.focus = pips; p.focusIdle = 0.0f; }   // (as if just earned by hits: focus drains when idle)
                w.sim.setIntent(p.uuid, in);
                w.sim.step(DT);
                if (rt && chainedTo && chainedTo->empty() && p.attack.active() && p.attack.def().id != "sw_thunder_swing") *chainedTo = p.attack.def().id;
                for (const SimEvent& e : w.sim.takeEvents())
                    if (e.kind == SimEvent::Kind::GroundActed && e.ground == WOLF) { if (struck) *struck = true; if (rose) *rose = top; }
                if (target) top = std::max(top, target->position.y - groundY);
            }
            int wolves = 0;
            for (auto& np : w.sim.npcs().all())
                if (np->summoner == p.uuid && !np->dead() && np->type && np->type->id == "wolf_rune_storm") {
                    wolves++;
                    if (w.sim.hostile(*np, p) || np->pack.loot != "") wolves += 100;   // (on your side, with nothing to loot)
                    np->health = 0.0f;
                }
            return wolves;
        };
        Npc* near = dummyAt(w, p.position + glm::vec3(4, 0, 6));
        float rose = 0.0f; bool fell = false; std::string to;
        const int w2 = thunderSlam(2.0f, near, &rose, &fell, &to);
        check(to == "sw_thunder_slam", "  RT after a Thunder Swing: " + (to.empty() ? std::string("nothing") : to));
        check(rose > 3.0f, "  the ground hit at once throws what's near up (" + std::to_string(rose).substr(0, 4) + " voxels before the lightning)");
        check(fell, "  then the lightning strikes");
        check(w2 == 2, "  with 2 pips: 2 lightning wolves (" + std::to_string(w2) + ")");
        near->health = 0.0f;
        const int w0 = thunderSlam(0.0f, nullptr, nullptr, nullptr, nullptr);
        const int w3 = thunderSlam(3.0f, nullptr, nullptr, nullptr, nullptr);
        check(w0 == 0 && w3 == 3, "  none with no focus, 3 with 3 pips (" + std::to_string(w0) + ", " + std::to_string(w3) + ")");

        // the storm hammer's own swings: like the iron ones, linked into the lightning, each heavy its own pattern
        {
            const AttackDef* r = gMovesets.attack("sw_rising"); const AttackDef* wr = gMovesets.attack("wh_rising");
            check(r && wr && r->pose == "wh_rising" && r->damage == wr->damage && r->duration == wr->duration && r->react == wr->react,
                  "  the storm swings are the iron ones (like): Rising Thunder has Rising Smash's pose and numbers");
            auto link = [&](const char* a, bool light, const char* to) {
                const AttackDef* d = gMovesets.attack(a);
                const AttackDef* n = d ? (light ? d->nextLight : d->nextHeavy) : nullptr;
                return n && n->id == to;
            };
            const Moveset* sm = gMovesets.find("storm_warhammer");
            check(sm && sm->heavy && sm->heavy->id == "sw_hammerfall" && sm->airHeavy && sm->airHeavy->id == "sw_meteor" &&
                  link("sw_swing", false, "sw_rising") && link("sw_rising", true, "sw_thunder_swing") &&
                  link("sw_overhead", false, "sw_earthshaker") && link("sw_hammerfall", false, "sw_earthshaker") &&
                  link("sw_earthshaker", true, "sw_thunder_swing") && link("sw_meteor", true, "sw_thunder_swing"),
                  "  links: Rising Thunder, Storm Earthshaker and Thunder Meteor chain into Thunder Swing");
            // what each heavy lays down: the bolts' spots, from the one who swung
            auto pattern = [&](const char* id, AttackKind k, float pips, bool air) {
                w.run(3.0f);
                w.sim.takeEvents();
                p.attack = AttackState();
                p.facing = glm::vec3(0, 0, 1);
                if (air) { p.position.y += 14.0f; p.velocity = glm::vec3(0); p.grounded = false; }
                p.focus = pips; p.focusIdle = 0.0f;
                combat::beginAttack(p, k, 0, gMovesets.attack(id));
                const glm::vec3 from0 = p.position;
                std::vector<glm::vec2> at;
                glm::vec3 from = from0;
                for (float tt = 0.0f; tt < 3.0f; tt += DT) {
                    w.sim.setIntent(p.uuid, HumanIntent());
                    w.sim.step(DT);
                    for (const SimEvent& e : w.sim.takeEvents())
                        if (e.kind == SimEvent::Kind::Quake && e.ground == BOLT) { if (at.empty()) from = p.position; at.push_back(glm::vec2(e.at.x - from.x, e.at.z - from.z)); }
                }
                return at;
            };
            auto lineUp = pattern("sw_rising", AttackKind::Heavy, 2.0f, false);
            bool ahead = lineUp.size() == 5;
            for (size_t i = 0; i < lineUp.size(); i++) ahead = ahead && std::fabs(lineUp[i].x) < 3.0f && lineUp[i].y > 0.0f && (i == 0 || lineUp[i].y > lineUp[i - 1].y + 5.0f);
            check(ahead, "  Rising Thunder: a line racing out ahead, 3 + 1 a pip (" + std::to_string(lineUp.size()) + " with 2)");
            auto crown = pattern("sw_hammerfall", AttackKind::Heavy, 1.0f, false);
            check(crown.size() == 4, "  Storm Hammerfall: a crown round the impact, 3 + 1 a pip (" + std::to_string(crown.size()) + " with 1)");
            auto spokes = pattern("sw_earthshaker", AttackKind::Heavy, 2.0f, false);
            float far = 0.0f; for (auto v : spokes) far = std::max(far, glm::length(v));
            check(spokes.size() == 18 && far > 25.0f, "  Storm Earthshaker: spokes walking out, (4 + 1 a pip) x 3 (" + std::to_string(spokes.size()) + " with 2, out to " + std::to_string((int)far) + ")");
            auto spiral = pattern("sw_meteor", AttackKind::AirHeavy, 3.0f, true);
            bool outward = spiral.size() == 12;
            for (size_t i = 1; i < spiral.size(); i++) outward = outward && glm::length(spiral[i]) >= glm::length(spiral[i - 1]) - 1.0f;
            check(outward && !spiral.empty() && glm::length(spiral.back()) > 28.0f, "  Thunder Meteor: a spiral winding out from the landing, 6 + 2 a pip (" + std::to_string(spiral.size()) + " with 3)");
        }
    }

    std::printf("Rimeheart Staff\n");
    {
        World ice;
        Player& user = ice.player(C);
        const auto staff = gItems.find("ice_staff");
        const Moveset* m = gMovesets.find("ice_staff");
        const auto& item = gItems.get(staff);
        check(staff && item.twoHanded && gHeldModels.find(item.heldModel), "Rimeheart model and grip");
        bool chain = m && m->light.size() == 5 && m->heavy;
        for (int i = 0; chain && i < 5; ++i)
            chain = m->light[i] && m->light[i]->nextHeavy && (i == 3 ? m->light[i]->nextHeavy == m->heavy : m->light[i]->nextHeavy->id.rfind("rim_", 0) == 0) &&
                    (i == 4 || m->light[i]->nextLight == m->light[i+1]);
        check(chain, "five strikes, the whirl's heavy Glacier Break, the others' each the staff's own, in frost");
        user.inventory.add(staff, 1);
        user.inventory.equipFrom(user.inventory.find(staff), EquipSlot::Weapon1);
        user.combatStance = true;
        user.infiniteStamina = true;
        user.mana = user.maxMana;
        ice.run(0.5f);
        user.facing = glm::vec3(0,0,1);
        Npc* target = dummyAt(ice, C + glm::vec3(0,0,10));
        HumanIntent cast;
        cast.useItem = staff;
        ice.sim.setIntent(user.uuid, cast);
        ice.sim.step(DT);
        bool frozen = false, sent = false;
        int shots = 0;
        const auto* lance = gSpells.find("rime_lance");
        for (float t = 0; t < 2; t += DT) {
            HumanIntent input;
            if (!sent && user.attack.kind == AttackKind::Cast && user.attack.t > 0.38f)
                input.attackLight = sent = true;
            ice.sim.setIntent(user.uuid, input);
            ice.sim.step(DT);
            for (const auto& status : target->statuses)
                frozen |= status.kind == spell::Status::Freeze;
            for (const auto& e : ice.sim.takeEvents())
                if (lance && e.kind == SimEvent::Kind::Spell && e.spell == lance->index && e.stage == SpellSystem::Cast) ++shots;
        }
        check(frozen && shots == 1, "Frostbind freezes and chains into one Ice Lance");
        user.focus = 3;
        user.focusIdle = 0;
        combat::beginAttack(user, AttackKind::Heavy, 0, gMovesets.attack("rim_smash"));
        int marks = 0;
        for (float t = 0; t < 2; t += DT) {
            ice.sim.setIntent(user.uuid, HumanIntent());
            ice.sim.step(DT);
            for (const auto& e : ice.sim.takeEvents())
                if (e.kind == SimEvent::Kind::Quake && e.ground == gGroundEffects.indexOf("rime_fracture")) ++marks;
        }
        check(marks == 6, "Glacier Break creates six fractures at full focus");
    }

    std::printf("the Inferno Blade\n");
    {
        const uint16_t SWORD = gItems.find("inferno_blade");
        const ItemDef& it = gItems.get(SWORD);
        check(SWORD && it.twoHanded && it.spell == "call_inferno" && it.burnDps > 0.0f && gHeldModels.find(it.heldModel), "two hands, Call Inferno, it burns, its model");
        const Moveset* ms = gMovesets.find("inferno_blade");
        check(ms && ms->light.size() == 3 && ms->heavy && ms->heavy->id == "ib_flamefall", "  its moveset");
        for (const char* id : { "ib_rising", "ib_eruption", "ib_plunge" }) {
            const AttackDef* a = gMovesets.attack(id);
            check(a && a->nextLight == gMovesets.attack("ib_wave") && a->comboFrom > 0.0f && !a->grounds.empty(), std::string("  ") + id + ": its flames, and on into Flame Wave");
        }
        for (const char* id : { "inferno_strike", "inferno_ring", "inferno_pillar", "inferno_quake", "ember_call", "inferno_eye", "inferno_rain" })
            check(gGroundEffects.find(id) && gGroundEffects.find(id)->built, std::string("  ground effect ") + id);
        check(gGroundEffects.find("inferno_pillar")->pillar && !gGroundEffects.find("inferno_pillar")->bolt, "  a pillar of fire, not a bolt");
        const spell::Def* sp = gSpells.find("call_inferno");
        check(sp && sp->attack && sp->attack->nextLight == gMovesets.attack("ib_wave") && sp->attack->nextHeavy == gMovesets.attack("ib_firefall"), "  Call Inferno chains into Flame Wave and Firefall");

        p.inventory.add(SWORD, 1);
        p.inventory.equipFrom(p.inventory.find(SWORD), EquipSlot::Weapon1);
        p.combatStance = true; p.infiniteStamina = true; p.mana = p.maxMana;
        w.run(0.3f);
        p.refreshWeapon();
        check(p.moveset == ms, "  drawn");
        p.facing = glm::vec3(0, 0, 1);
        p.aimPitch = -20.0f;
        // the cast, then light or heavy during it: what it chains into, what's left on the ground, whether a body ahead burns
        auto chain = [&](bool heavy, std::string& into, int& marks, int& throws, bool& burning, Npc* target) {
            w.run(4.5f);
            w.sim.takeEvents();
            p.attack = AttackState(); p.mana = p.maxMana; p.facing = glm::vec3(0, 0, 1);
            HumanIntent u; u.useItem = SWORD;
            w.sim.setIntent(p.uuid, u);
            w.sim.step(DT);
            bool pressed = false;
            for (float tt = 0.0f; tt < 2.5f; tt += DT) {
                HumanIntent in;
                if (!pressed && p.attack.active() && p.attack.kind == AttackKind::Cast && p.attack.t > 0.3f) { (heavy ? in.attackHeavy : in.attackLight) = true; pressed = true; }
                w.sim.setIntent(p.uuid, in);
                w.sim.step(DT);
                if (p.attack.active() && p.attack.kind != AttackKind::Cast && into.empty()) into = p.attack.def().id;
                for (const SimEvent& e : w.sim.takeEvents()) {
                    if (e.kind == SimEvent::Kind::Quake && e.ground == gGroundEffects.indexOf("inferno_pillar")) marks++;
                    if (e.kind == SimEvent::Kind::Spell && e.spell == gSpells.find("flame_wave")->index && e.stage == SpellSystem::Cast) throws++;
                }
                burning = burning || target->health < target->maxHealth;
            }
        };
        Npc* ahead = dummyAt(w, p.position + glm::vec3(0, 0, 4.0f + p.radius() + 22.0f));
        std::string into; int marks = 0, throws = 0; bool hurt = false;
        chain(true, into, marks, throws, hurt, ahead);
        check(into == "ib_firefall" && marks == 2, "  RT during the cast: Firefall and its 2 pillars (" + into + ", " + std::to_string(marks) + ")");
        check(hurt, "  one of them on the body ahead");
        bool alight = false;
        for (const auto& st : ahead->statuses) alight = alight || st.kind == spell::Status::Burn;
        check(alight, "  and it's burning");
        into.clear(); marks = throws = 0; hurt = false;
        chain(false, into, marks, throws, hurt, ahead);
        check(into == "ib_wave" && throws == 1, "  RB during it: Flame Wave, thrown once (" + into + ", " + std::to_string(throws) + ")");
        ahead->health = 0.0f;
        w.run(0.5f);
    }

    std::printf("\n%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
