// The bandits' seven (npcs.toml; Eddie, 2026-12-22: "sword, sword and shield, hammer, martial staff, ice staff, flame fists, and
// bow"): each fights as its weapon asks (npc/NpcTypes.h Fight, npc/States.cpp), and together they're a gang.
//   each is set against someone who stands there, someone who swings at it, and the numbers of how it goes about it compared
//   the leader killed, the rest lose their nerve a while
// (Claude, 2026-12-22)
#include "TestWorld.h"
#include "npc/NpcManager.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
using namespace testworld;

struct Seen { std::map<std::string, int> moves; float dist = 0, guard = 0, atk = 0, time = 0, dealt = 0, near = 1e9f, burnt = 0, slowed = 0; int rolls = 0, runs = 0, combo = 0, heavies = 0, swings = 0, casts = 0, bows = 0; float held = 0; bool alive = true; };

static Seen fight(const std::string& id, float from, float secs, bool swinging, uint32_t off = 0) {
    World w; w.sim.attachWorld(&w.physics, nullptr, nullptr);
    const glm::vec3 at(256, GROUND, 256);
    Player& p = w.player(at); p.infiniteStamina = true; const float hp = p.health = p.maxHealth = 100000.0f;
    for (uint32_t i = 0; i < off; i++) w.sim.npcs().spawn("dummy", glm::vec3(20 + i * 8, GROUND, 20), glm::vec3(0, 0, 1));
    Npc* n = w.sim.npcs().spawn(id, at + glm::vec3(0, 0, from), glm::vec3(0, 0, -1));
    Seen s; if (!n) { s.alive = false; return s; }
    n->maxHealth = n->health = 100000;
    const AttackDef* last = nullptr; bool rolling = false; int chain = 0; float idle = 0;
    if (swinging) { const uint16_t sword = gItems.find("iron_sword"); p.inventory.add(sword, 1); p.inventory.equipFrom(p.inventory.find(sword), EquipSlot::Weapon1); p.refreshWeapon(); }
    for (int i = 0; i < (int)(secs / DT); i++) {
        p.position = at; p.velocity = glm::vec3(0); const glm::vec3 d = n->position - at; p.facing = glm::normalize(glm::vec3(d.x, 0, d.z) + glm::vec3(1e-4f)); p.grounded = true;
        if (swinging) { HumanIntent in; in.attackLight = i % 70 == 0; w.sim.setIntent(p.uuid, in); }
        w.sim.step(DT); p.ragdoll.reset(); p.hitstun = 0; n->stamina = std::max(n->stamina, 60.0f);
        if (p.has(spell::Status::Burn)) s.burnt += DT; if (p.has(spell::Status::Slow) || p.has(spell::Status::Freeze)) s.slowed += DT;
        if (n->stateName != "combat") continue;
        s.time += DT; const float dist = glm::length(glm::vec2(d.x, d.z)); s.dist += dist * DT; s.near = std::min(s.near, dist);
        if (n->guarding) s.guard += DT; if (n->attack.active()) s.atk += DT;
        const bool roll = n->move != Human::Move::None; if (roll && !rolling) s.rolls++; rolling = roll;
        const AttackDef* a = n->attack.active() ? n->attack.d : nullptr;
        idle = a ? 0 : idle + DT; if (idle > 0.4f) chain = 0;
        if (a && a != last) { s.moves[a->id]++; if (a->spell.empty() && n->attack.kind != AttackKind::Cast) { chain++; s.combo = std::max(s.combo, chain); s.swings++; } else s.casts++; if (n->attack.kind == AttackKind::Heavy) s.heavies++; if (a->id.find("run") != std::string::npos || a->id.find("dash") != std::string::npos || a->id.find("vault") != std::string::npos) s.runs++; if (a->id.find("bow") != std::string::npos) s.bows++; }
        if (a) s.held = std::max(s.held, n->attack.t > 0 && n->attack.held ? s.held + DT : 0.0f);
        last = a;
    }
    s.dealt = hp - p.health; s.dist /= std::max(s.time, 0.01f);
    return s;
}

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml");
    const char* SEVEN[] = { "bandit", "bandit_shield", "bandit_brute", "bandit_staff", "bandit_frost", "bandit_fist", "bandit_archer" };
    std::map<std::string, Seen> still, hit;
    for (const char* id : SEVEN) {
        const NpcType* t = gNpcTypes.find(id); check(t && gItems.find(t->weapon) && (t->offhand.empty() || gItems.find(t->offhand)), std::string(id) + ": there, and armed"); if (!t) continue;
        for (const auto& c : t->casts) check(gSpells.attack(c.spell), "  its " + c.spell);
        Seen a = fight(id, 46, 45, false); hit[id] = fight(id, 20, 45, true); still[id] = a; const Seen& h = hit[id];
        std::string m; for (auto& [k, n] : a.moves) m += k + " x" + std::to_string(n) + "  ";
        std::printf("    %.0f off on the whole; %d swings (%d heavy, %d running), %d casts, best string %d; %.0f%% guarding; dealt %.0f (%.1f a second); swung at: %d rolls, %.0f%% guarding\n      %s\n",
                    a.dist, a.swings, a.heavies, a.runs, a.casts, a.combo, 100 * a.guard / std::max(a.time, 0.1f), a.dealt, a.dealt / 45, h.rolls, 100 * h.guard / std::max(h.time, 0.1f), m.c_str());
        check(a.dealt > 40, "  it gets at you");
    }
    auto& S = still; auto& H = hit;
    std::printf("each its own way\n");
    check(S["bandit_shield"].guard / S["bandit_shield"].time > 0.4f && S["bandit"].guard / S["bandit"].time < 0.25f, "the shieldbearer's behind its shield most of the time");
    check(H["bandit_shield"].rolls == 0 && H["bandit_fist"].rolls >= 2, "  and never rolls; the fists do");
    check(S["bandit_brute"].heavies * 2 >= S["bandit_brute"].swings - 2 && S["bandit_brute"].swings < S["bandit_staff"].swings, "the hammer: heavy blows, and few of them");
    check(S["bandit_staff"].combo >= 4, "the staff: strings of strikes (" + std::to_string(S["bandit_staff"].combo) + ")");
    check(S["bandit_fist"].runs > 2 && S["bandit_fist"].burnt > 5, "the fists run in, and set you alight");
    check(S["bandit_frost"].casts > 8 && S["bandit_frost"].dist > 22 && S["bandit_frost"].slowed > 10, "the ice staff keeps back, casts, and slows you");
    check(S["bandit_archer"].dist > 22 && S["bandit"].dist < 24, "the bow keeps back too; the sword doesn't");
    bool even = true; for (auto& [k, v] : S) even = even && v.dealt / 45 < 16.0f; check(even, "none of them deals out of all proportion");

    std::printf("a gang\n");
    {
        World w; w.sim.attachWorld(&w.physics, nullptr, nullptr); const glm::vec3 at(256, GROUND, 256);
        Player& p = w.player(at); p.maxHealth = p.health = 100000;
        std::vector<Npc*> gang; int k = 0; for (const char* id : { "bandit", "bandit_shield", "bandit_frost", "bandit_archer", "bandit_fist", "bandit_captain" }) { const float a = k++ * 0.35f - 0.9f; gang.push_back(w.sim.npcs().spawn(id, at + glm::vec3(std::sin(a) * 40, 0, std::cos(a) * 40), glm::vec3(0, 0, -1))); }
        float shield = 0, back = 0; int most = 0; std::set<std::string> struck;
        auto run = [&](float s, const std::function<void()>& each) { for (int i = 0; i < (int)(s / DT); i++) { p.position = at; p.velocity = glm::vec3(0); w.sim.step(DT); p.ragdoll.reset(); p.hitstun = 0; for (Npc* n : gang) if (!n->dead()) { n->health = n->maxHealth; } each(); } };
        int ticks = 0; run(25, [&] { int now = 0; for (Npc* n : gang) if (n->attack.active()) { struck.insert(n->typeId); if (n->type->style != "ranged" && n->type->style != "caster") now++; } most = std::max(most, now); shield += glm::length(gang[1]->position - at); back += (glm::length(gang[2]->position - at) + glm::length(gang[3]->position - at)) * 0.5f; ticks++; });
        check(struck.size() == 6, "every one of them attacks (" + std::to_string(struck.size()) + " of 6)"); check(most <= 3, "  never more than " + std::to_string(most) + " up close at once");
        check(shield / ticks < back / ticks - 6, "  the shield in front (" + std::to_string((int)(shield / ticks)) + " off), bow and ice behind (" + std::to_string((int)(back / ticks)) + ")");
        Npc* cap = gang[5]; cap->health = 0; cap->lastHitBy = p.uuid; int began = 0; int lost = 0;
        w.run(0.3f); for (Npc* n : gang) lost += n->shaken; std::map<Npc*, bool> on; for (Npc* n : gang) on[n] = n->attack.active();
        run(3, [&] { for (Npc* n : gang) { if (n->attack.active() && !on[n]) began++; on[n] = n->attack.active(); } });
        check(lost == 5 && began <= 1, "the captain killed: all five lose their nerve (" + std::to_string(lost) + "), and don't attack for a while"); began = 0;
        run(12, [&] { for (Npc* n : gang) { if (n->attack.active() && !on[n]) began++; on[n] = n->attack.active(); } }); check(began > 3, "  then they're at it again");
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
