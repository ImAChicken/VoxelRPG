// The viper swarm (npc/ViperSwarm.h; Eddie, 2026-12-22: "each snake should be individual. They should attack as a swarm with one
// snake taking the head position and the rest running after breadcrumbs it places and attacking a player in range. If the head is
// attacked another will become the head. This should effectively be a slithering swarm of snakes, but have a cohesive element").
//   twenty fall in behind one; as it goes they stream along its trail, close together, none on another's back
//   near someone they circle and run through them, a few at a time breaking off to bite and falling in again
//   the head killed, or only struck, another leads on; one hit kills any of them; the last is a snake on its own
//   out of sight a while, they give up and go home together
// (Claude, 2026-12-22)
#include "TestWorld.h"
#include "npc/NpcManager.h"
#include "npc/Viper.h"
#include "npc/ViperSwarm.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
using namespace testworld;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml");
    const NpcType* ty = gNpcTypes.find("viper_swarm");
    check(ty && ty->chain.swarm == 20 && !ty->chain.ball && ty->health <= 1.0f, "its type: twenty snakes, each killed by one hit");
    if (!ty) return 1;
    World w; w.sim.attachWorld(&w.physics, nullptr, nullptr);
    Player& p = w.player(glm::vec3(40, GROUND, 40)); p.infiniteStamina = true; const float hp = p.health;
    std::vector<EntityId> ids;
    for (int i = 0; i < 20; i++) if (Npc* n = w.sim.npcs().spawn("viper_swarm", glm::vec3(230 + std::cos(i * 2.4f) * 7 * std::sqrt((float)i), GROUND, 230 + std::sin(i * 2.4f) * 7 * std::sqrt((float)i)), glm::vec3(0, 0, 1))) ids.push_back(n->uuid);
    auto alive = [&] { std::vector<Npc*> v; for (EntityId id : ids) if (Npc* n = w.sim.npcs().find(id); n && !n->dead()) v.push_back(n); return v; };
    int bites = 0; float hurt = 0; std::set<EntityId> biters; int bad = 0; float worst = 0; int mostOut = 0;
    auto step = [&] {
        std::map<EntityId, bool> done; for (Npc* n : alive()) done[n->uuid] = n->swingDone;
        w.sim.step(DT);
        if (p.health < hp) { bites++; hurt += hp - p.health; for (Npc* n : alive()) if (n->swing >= 0 && n->swingDone && !done[n->uuid]) biters.insert(n->uuid); p.health = hp; } p.statuses.clear(); p.ragdoll.reset(); p.hitstun = 0;
        int out = 0; for (Npc* n : alive()) { out += n->swing >= 0; const ChainBody& c = *n->chain; for (size_t j = 0; j < c.at.size(); j++) { if (!std::isfinite(c.at[j].x + c.at[j].y + c.at[j].z)) bad++; else if (j) worst = std::max(worst, std::fabs(glm::length(c.at[j] - c.at[j - 1]) - c.def.step)); } } mostOut = std::max(mostOut, out);
    };
    auto run = [&](float s, const std::function<void()>& each = nullptr) { for (int i = 0; i < (int)(s / DT); i++) { if (each) each(); step(); } };
    auto stand = [&](glm::vec3 at) { return [&p, at] { p.position = at; p.velocity = glm::vec3(0); }; };
    const auto far = stand(glm::vec3(40, GROUND, 40));
    auto sw = [&]() -> const ViperSwarm& { return w.sim.swarmList.front(); };
    auto head = [&] { return w.sim.npcs().find(sw().head); };
    // how far each is from the next one to it, on the whole; and how far the furthest is from the rest's middle
    auto shape = [&](float& apart, float& spread, float& onTop) {
        auto v = alive(); glm::vec3 mid(0); for (Npc* n : v) mid += n->position / (float)v.size(); apart = spread = 0; onTop = 1e9f;
        for (Npc* n : v) { float best = 1e9f; for (Npc* o : v) if (o != n) best = std::min(best, glm::length(o->position - n->position)); apart += best / (float)v.size(); onTop = std::min(onTop, best); spread = std::max(spread, glm::length(n->position - mid)); }
    };

    std::printf("set down\n");
    run(1, far); check(w.sim.swarmList.size() == 1 && sw().size() == 20, "one swarm of twenty, one of them its head");
    float walked = 0, apart = 0, spread = 0, onTop = 0, wide = 0; glm::vec3 last = head()->position;
    run(40, [&] { far(); if (w.sim.swarmList.empty()) return; const float d = glm::length(head()->position - last); if (d < 5) walked += d; last = head()->position; shape(apart, spread, onTop); wide = std::max(wide, spread); });
    check(walked > 20 && wide < 75, "at peace they wander together, " + std::to_string((int)walked) + " in 40 s, never further than " + std::to_string((int)wide) + " from their middle");
    std::printf("led off\n");
    {   // straight away after someone who keeps ahead of them
        glm::vec3 at = head()->position + glm::vec3(42, 0, 0); at.y = GROUND; run(1.5f, stand(at)); check(sw().fight && sw().prey == p.uuid, "someone near them: the whole swarm's after them");
        float off = 0; int k = 0; const glm::vec3 from = head()->position; float t = 0;
        run(5, [&] { t += DT; at.x += 32 * DT; if (at.x > 380) at.x = 380; stand(at)(); if (t < 2) return;
            for (size_t i = 0; i < sw().line.size(); i++) if (Npc* n = w.sim.npcs().find(sw().line[i]); n && n->swing < 0 && n->swarmRun < w.sim.now()) { const glm::vec3 q = sw().along(head()->position, ViperSwarm::backOf((int)i), 0); off += glm::length(glm::vec2(n->position.x - q.x, n->position.z - q.z)); k++; } });
        check(glm::length(head()->position - from) > 60, "it goes after them (" + std::to_string((int)glm::length(head()->position - from)) + ")");
        check(off / std::max(k, 1) < 11.0f, "  the rest along its trail, " + std::to_string(off / std::max(k, 1)) + " from the middle of it on the whole");
        shape(apart, spread, onTop); check(apart > 2.0f && apart < 14 && spread < 60, "  close together and not on top of each other (" + std::to_string(apart) + " to the next one)");
    }
    std::printf("on someone standing still\n");
    { glm::vec3 at = p.position; bites = 0; hurt = 0; biters.clear(); mostOut = 0; std::set<EntityId> near; bool round[8] = {};
      run(20, [&] { stand(at)(); for (Npc* n : alive()) if (glm::length(n->position - at) < 30) near.insert(n->uuid); const glm::vec3 d = head()->position - at; round[(int)((std::atan2(d.z, d.x) + 3.14159f) / 6.2832f * 7.99f)] = true; });
      int r = 0; for (bool b : round) r += b;
      check(near.size() >= 16, "  they all pour round them (" + std::to_string(near.size()) + " of 20 come within 10 ft)"); check(r == 8, "  from every side");
      check(bites > 8 && biters.size() >= 6, "  bitten " + std::to_string(bites) + " times by " + std::to_string(biters.size()) + " different snakes, " + std::to_string(hurt / 20) + " a second");
      check(mostOut <= ViperSwarm::BITERS, "  never more than " + std::to_string(mostOut) + " at once");
      shape(apart, spread, onTop); check(spread < 60, "  still one swarm, all within " + std::to_string((int)spread) + " of its middle"); }
    check(bad == 0 && worst < 1.0f, "every bone of every one its length (at most " + std::to_string(worst) + " off)");
    std::printf("the head\n");
    { const EntityId was = sw().head; Npc* h = head(); h->health = 0; h->lastHitBy = p.uuid; const glm::vec3 at = p.position, there = h->position; run(0.1f, stand(at));
      check(sw().head != was && sw().fight && sw().size() == 19, "killed: another leads, the fight going on"); check(glm::length(head()->position - there) < 30, "  one from right behind it");
      bool all = true; for (Npc* n : alive()) all = all && w.sim.encounters().of(n->uuid); check(all, "  every one of them in the fight, so it isn't won with the head");
      const EntityId now = sw().head; head()->pendingShove = glm::vec3(20, 0, 0); run(0.1f, stand(at)); check(sw().head != now && sw().size() == 19 && w.sim.npcs().find(now) && !w.sim.npcs().find(now)->dead(), "only struck: it falls back, and another leads"); }
    std::printf("out of sight\n");
    { const int x = 300, z = 130; w.wall(x - 14, x + 14, z - 14, z - 14, 40); w.wall(x - 14, x + 14, z + 14, z + 14, 40); w.wall(x - 14, x - 14, z - 14, z + 14, 40); w.wall(x + 14, x + 14, z - 14, z + 14, 40);
      run(16, stand(glm::vec3(x, GROUND, z))); if (std::getenv("VERBOSE")) std::printf("   swarms %d size %d fight %d unseen %.1f prey there %d\n", (int)w.sim.swarmList.size(), sw().size(), (int)sw().fight, sw().unseen, (int)(sw().prey == p.uuid)); check(!sw().fight && sw().size() == 19, "they give up, and go off together"); }
    std::printf("a sword\n");
    { const uint16_t sword = gItems.find("iron_sword"); p.inventory.add(sword, 1); p.inventory.equipFrom(p.inventory.find(sword), EquipSlot::Weapon1); p.refreshWeapon();
      glm::vec3 at = head()->position + glm::vec3(20, 0, 0); at.y = GROUND; int swings = 0, most = 0, was = (int)alive().size(); bool one = true; std::set<EntityId> heads;
      while (alive().size() > 1 && swings < 120) { for (int i = 0; i < 40; i++) { Npc* t = nullptr; float b = 1e9f; for (Npc* n : alive()) if (const float d = glm::length(n->position - at); d < b) { b = d; t = n; }
              if (!t) break;
              if (b > 40) at = t->position + glm::vec3(14, 0, 0); at.y = GROUND; stand(at)(); const glm::vec3 f = t->position - at; p.facing = glm::normalize(glm::vec3(f.x, 0, f.z) + glm::vec3(1e-3f)); p.grounded = true;
              HumanIntent in; in.attackLight = i == 0; w.sim.setIntent(p.uuid, in); step(); if (!w.sim.swarmList.empty()) heads.insert(sw().head); for (Npc* n : alive()) one = one && n->health == n->maxHealth; } swings++; most = std::max(most, was - (int)alive().size()); was = (int)alive().size(); }
      check(alive().size() <= 1 && one, "cut down to one in " + std::to_string(swings) + " swings, one hit each, " + std::to_string(most) + " at most by one"); check(most <= ViperSwarm::LIGHT_CUTS, "  never the whole of them at a stroke"); check(heads.size() > 2, "  " + std::to_string(heads.size()) + " of them having led");
      run(0.3f, stand(at)); check(w.sim.swarmList.empty() && (alive().empty() || !alive()[0]->swarm), "  the last a snake on its own"); }
    { for (int i = 0; i < 20; i++) w.sim.npcs().spawn("viper_swarm", glm::vec3(230 + i % 5 * 6, GROUND, 230 + i / 5 * 6), glm::vec3(0, 0, 1));
      const auto at = stand(glm::vec3(250, GROUND, 265)); run(3, at); const auto a = std::chrono::steady_clock::now(); for (int i = 0; i < 300; i++) { at(); w.sim.step(DT); p.health = hp; } const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count() / 300.0;
      check(ms < 5.0, "a tick with one fighting takes " + std::to_string(ms) + " ms"); }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
