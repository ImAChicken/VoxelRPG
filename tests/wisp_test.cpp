// The will-o'-wisps (npc/Wisp.h; Eddie, 2026-12-22: "Will o wisps is good. Let's do that").
//   alone it hangs about its home and does nothing to anyone
//   come near and it goes off ahead: never far in front, waiting when you stop, home again when you leave it
//   at its haunt it turns and its echoes light up all round; they dart and throw, out of reach while they're out
//   a guard stops a dart; the one that led put out, the rest go with it; struck by the trail it turns there
//   too far from its haunt they let you go. Its echoes are never saved
// (Claude, 2026-12-22)
#include "TestWorld.h"
#include "npc/NpcManager.h"
#include "world/GroundItems.h"
#include "npc/Wisp.h"
#include <cstdio>
#include <algorithm>
#include <fstream>
#include <functional>
#include <map>
#include <set>
using namespace testworld;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml");
    const NpcType* ty = gNpcTypes.find("will_o_wisp");
    check(ty && ty->wisp.on && ty->flies && !ty->person() && gSpells.find("wisp_flame"), "its type, its flame");
    if (!ty) return 1;
    auto flat = [](glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); };
    drops::gDropKinds.load("data/registry/drops.toml");
    GroundItems left;                                             // (what they leave)
    World w; w.sim.attachWorld(&w.physics, nullptr, &left);
    auto coins = [&] { int c = 0; for (const auto& d : left.all()) if (d.item == gItems.find("coin")) c += d.count; return c; };
    Player& p = w.player(glm::vec3(40, GROUND, 40)); p.infiniteStamina = true; const float hp = p.health;
    const glm::vec3 home(110, GROUND, 230);
    auto wisps = [&] { std::vector<Npc*> v; for (auto& n : w.sim.npcs().all()) if (n->wisp && !n->dead()) v.push_back(n.get()); return v; };
    int hurts = 0; float hurt = 0; float low = 1e9f, high = -1e9f;
    auto step = [&] {
        w.sim.step(DT);
        if (p.health < hp - 1e-3f) { hurts++; hurt += hp - p.health; p.health = hp; } p.statuses.clear(); p.ragdoll.reset(); p.hitstun = 0;
        for (Npc* n : wisps()) { low = std::min(low, n->position.y - GROUND); high = std::max(high, n->position.y - GROUND); }
    };
    auto run = [&](float s, const std::function<void()>& each = nullptr) { for (int i = 0; i < (int)(s / DT); i++) { if (each) each(); step(); } };
    auto stand = [&](glm::vec3 at) { return [&p, at] { p.position = at; p.velocity = glm::vec3(0); }; };
    auto spawn = [&] { return w.sim.npcs().spawn("will_o_wisp", home + glm::vec3(0, 7, 0), glm::vec3(1, 0, 0)); };

    std::printf("by the trail\n");
    Npc* n = spawn(); if (!n) { check(false, "a wisp"); return 1; }
    n->home = home;
    float far = 0; run(12, [&] { stand(glm::vec3(60, GROUND, 230))(); far = std::max(far, flat(n->position, home)); });
    check(wisps().size() == 1 && n->wisp->phase == Wisp::Phase::Wait && far < 14 && low > 2 && high < 18, "it hangs about its home (" + std::to_string((int)far) + " off at most, " + std::to_string((int)low) + " to " + std::to_string((int)high) + " up)");
    check(n->wisp->found && flat(n->wisp->haunt, home) > 180 && n->wisp->haunt.x > home.x, "  with somewhere in mind to lead to, away from the trail (" + std::to_string((int)flat(n->wisp->haunt, home)) + ")");

    std::printf("followed\n");
    glm::vec3 at = home + glm::vec3(-28, 0, 0);
    float gap = 0, most = 0, t = 0; int k = 0; hurts = 0;
    auto follow = [&](float speed) { const glm::vec3 d = n->position - at; const glm::vec2 v(d.x, d.z); const float l = glm::length(v); if (l > 14) { at.x += v.x / l * speed * DT; at.z += v.y / l * speed * DT; } stand(at)(); };
    run(1.0f, [&] { stand(at)(); });
    check(n->wisp->phase == Wisp::Phase::Lead && hurts == 0, "come near: it goes off, and you're not hurt");
    run(1.6f, [&] { follow(30); });
    {   // it waits for you
        const glm::vec3 was = n->position; run(5, [&] { stand(at)(); }); const float went = flat(n->position, was), off = flat(n->position, at);
        check(n->wisp->phase == Wisp::Phase::Lead && off < 75, "  stop, and it waits (" + std::to_string((int)went) + " further on, " + std::to_string((int)off) + " from you)");
    }
    while (n->wisp->phase == Wisp::Phase::Lead && t < 40) { follow(30); step(); t += DT; const float g = flat(n->position, at); gap += g; k++; most = std::max(most, g); }
    check(n->wisp->phase == Wisp::Phase::Turn && flat(n->position, n->wisp->haunt) < 20, "  walk after it and it takes you to its haunt (" + std::to_string((int)t) + " s)");
    check(gap / std::max(1, k) < 50 && most < 80, "    keeping " + std::to_string((int)(gap / std::max(1, k))) + " ahead, never more than " + std::to_string((int)most));
    check(hurts == 0 && wisps().size() == 1, "    alone, all the way");

    std::printf("turned\n");
    run(1.6f, [&] { stand(at)(); });
    auto all = wisps();
    check(all.size() == 4 && n->wisp->phase == Wisp::Phase::Fight && n->stateName == "combat", "it turns, and three echoes light up");
    { float widest = 0; std::vector<float> a; for (Npc* e : all) a.push_back(std::atan2(e->position.z - at.z, e->position.x - at.x)); std::sort(a.begin(), a.end()); for (size_t i = 0; i < a.size(); i++) widest = std::max(widest, i + 1 < a.size() ? a[i + 1] - a[i] : a[0] + 6.2832f - a.back()); check(widest < 3.0f, "  on every side of you"); }
    for (Npc* e : all) if (e != n) check(e->maxHealth < n->maxHealth * 0.5f, "  weaker than it");
    hurts = 0; hurt = 0; int acts = 0, atOnce = 0, dark = 0, lit = 0, reach = 0, darts = 0, flames = 0; std::map<EntityId, Wisp::Act> was;
    run(30, [&] { stand(at)(); int busy = 0; for (Npc* e : wisps()) { const Wisp::Act a = e->wisp->act; if (a != was[e->uuid]) { darts += a == Wisp::Act::Dart; flames += a == Wisp::Act::Throw; acts++; } was[e->uuid] = a; busy += a == Wisp::Act::Flare || a == Wisp::Act::Dart || a == Wisp::Act::Throw; (e->untouchable ? dark : lit)++; reach += !e->untouchable && flat(e->position, at) < 16; } atOnce = std::max(atOnce, busy); });
    check(darts >= 5 && flames >= 3, "standing still: " + std::to_string(darts) + " darts and " + std::to_string(flames) + " flames in 30 s, " + std::to_string(atOnce) + " at once at most");
    check(hurts > 6 && hurt / 30 > 1.5f && hurt / 30 < 9, "  it hurts: " + std::to_string(hurt / 30) + " a second, in " + std::to_string(hurts));
    check(atOnce <= 2, "  never all together");
    check(lit > dark * 3 && dark > 0, "  gone out, untouchable, " + std::to_string(100 * dark / (dark + lit)) + "% of the time");
    check(reach > 30 * 5, "  and within a sword's reach " + std::to_string((float)reach / 60 / 30) + " of one at any time");
    {   // a dart met with a guard
        const uint16_t SWORD = gItems.find("iron_sword"); p.inventory.add(SWORD, 1); p.inventory.equipFrom(p.inventory.find(SWORD), EquipSlot::Weapon1); p.combatStance = true; p.refreshWeapon(); w.sim.takeEvents(); int blocked = 0, through = 0;
        run(25, [&] { stand(at)(); for (Npc* e : wisps()) if (e->wisp->act == Wisp::Act::Flare || e->wisp->act == Wisp::Act::Dart) { const glm::vec3 d = e->position - at; p.facing = glm::normalize(glm::vec3(d.x, 0, d.z)); } p.stamina = p.maxStamina;
            HumanIntent in; in.guard = true; w.sim.setIntent(p.uuid, in); for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.b == p.uuid && e.attack != AttackKind::Cast) (e.blocked ? blocked : through)++; });
        check(blocked >= 2 && through <= blocked / 3, "  a guard toward it stops a dart (" + std::to_string(blocked) + " stopped, " + std::to_string(through) + " got through)");
        w.sim.setIntent(p.uuid, HumanIntent());
    }
    std::printf("saved in the middle of it\n");
    {
        w.sim.npcs().save("wisp_test_npcs.dat"); std::ifstream f("wisp_test_npcs.dat"); int lines = 0; for (std::string l; std::getline(f, l);) lines += l.rfind("will_o_wisp", 0) == 0; f.close(); std::remove("wisp_test_npcs.dat");
        check(lines == 1, "only the one that leads");
    }
    std::printf("run from\n");
    run(6, [&] { stand(glm::vec3(40, GROUND, 40))(); });
    check(wisps().size() == 1 && n->wisp->phase == Wisp::Phase::Wait && n->health == n->maxHealth && n->stateName != "combat", "far from its haunt they let you go: the echoes out, itself off home");
    run(20, [&] { stand(glm::vec3(40, GROUND, 40))(); });
    check(flat(n->position, home) < 16, "  home again");
    std::printf("struck by the trail\n");
    at = home + glm::vec3(-50, 0, 0);
    run(0.5f, stand(at)); n->health -= 5; n->sinceHurt = 0; n->lastHitBy = p.uuid;
    run(2.2f, stand(at));
    check(n->wisp->phase == Wisp::Phase::Fight && wisps().size() == 4 && flat(n->position, home) < 60, "it turns there and then");
    { Npc* e = nullptr; for (Npc* x : wisps()) if (x != n) e = x; e->health = 0; run(0.5f, stand(at)); check(wisps().size() == 3 && !n->dead(), "  one of its echoes put out: one fewer"); check(coins() == 0, "    and no coins for it"); }
    n->health = 0; run(0.5f, stand(at));
    check(wisps().empty(), "  itself put out: every one of them");
    check(left.all().size() <= 4 && coins() >= 6 && coins() <= 10, "  leaving a fish's worth of coins, once (" + std::to_string(coins()) + ")");
    {   // … on the whole, what a catch at the lakes sells for (3 a common one, 8 an uncommon one, 20 a rare one)
        int sum = 0, least = 99, most = 0; const int N = 40;
        for (int i = 0; i < N; i++) { const int was = coins(); Npc* k = spawn(); k->health = 0; run(0.1f, stand(glm::vec3(40, GROUND, 40))); const int got = coins() - was; sum += got; least = std::min(least, got); most = std::max(most, got); }
        check(least >= 6 && most <= 10 && most > least && sum / N >= 7 && sum / N <= 9, "    from " + std::to_string(least) + " to " + std::to_string(most) + " each, " + std::to_string(sum / N) + " on the whole");
    }
    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
