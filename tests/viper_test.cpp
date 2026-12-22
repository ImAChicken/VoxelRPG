// The ground viper (npc/Viper.h; Eddie, 2026-12-22: "a ground viper as well. Not a swimming creature. Not as big. A smaller
// snake that attacks from the ground"): an NPC with a monster's brain and swings, its line of bones laid after its body.
//   it lies coiled till you're near, then comes slithering, coils again and strikes; its bite is poison
//   its bones keep their lengths, on the ground, and its head is really at you when the bite lands
//   a guard takes the bite; a sword reaches it though it's low; killed, it goes limp on the ground
// (Claude, 2026-12-22)
#include "TestWorld.h"
#include "character/ChainSkin.h"
#include "npc/NpcManager.h"
#include "npc/Viper.h"
#include <cstdio>
#include <cstdlib>
#include <map>
using namespace testworld;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml");
    gMonsters.load("data/models/monsters");
    const NpcType* ty = gNpcTypes.find("ground_viper");
    const MonsterModel* m = gMonsters.find("ground_viper");
    check(ty && ty->chain.on() && ty->chain.land && m, "its type and its model");
    if (!ty || !m) return 1;
    int spine = 0; for (const auto& b : m->bones) spine += b.name[0] == 's' && b.name.size() <= 3;
    check(spine == ty->chain.joints && m->verts.size() / 3 < 3000, "a bone a joint (" + std::to_string(spine) + "), low poly (" + std::to_string(m->verts.size() / 3) + " triangles)");
    const float len = ty->chain.step * (float)(ty->chain.joints - 1);
    check(len < 70.0f && ty->chain.girth < 2.0f, "smaller than the serpents: " + std::to_string((int)(len / 3)) + " ft long");
    bool poison = true; for (const auto& s : ty->swings) poison = poison && s.status == spell::Status::Poison;
    check(poison && ty->swings.size() >= 3, "every bite is poison");

    World w;
    w.sim.attachWorld(&w.physics, nullptr, nullptr);
    Npc* n = w.sim.npcs().spawn("ground_viper", glm::vec3(200, GROUND, 200), glm::vec3(0, 0, 1));
    Player& p = w.player(glm::vec3(200, GROUND, 290));
    if (!n || !n->chain || !n->viper) { check(false, "spawned, a snake on the land"); return 1; }
    ChainBody& c = *n->chain; Viper& v = *n->viper; const float hp = p.health;
    float worst = 0, sunk = 0, high = -1e9f, jump = 0, bent = 1, neck = 1; int bad = 0, bites = 0; std::string jumpIn, bentIn; float bend = 0, slid = 0;
    float gap = 1e9f; int poisoned = 0; bool fight = false; std::map<std::string, float> doing;
    auto step = [&](const std::function<void()>& each) {
        each(); const bool was = n->swingDone; const int sw = n->swing;
        w.sim.step(DT);
        const std::string at = (n->swing >= 0 ? "swing " + ty->swings[(size_t)n->swing].id + " " + std::to_string(n->swingT) : v.coil > 0 ? "coil " + std::to_string(v.coil) : std::string("slither")) + " joint ";
        doing[n->swing >= 0 ? ty->swings[(size_t)n->swing].id : v.coil > 0 ? "coiled" : "slithering"] += DT;
        if (sw >= 0 && !was && n->swingDone) { const glm::vec3 a = p.bodyPoint(0.35f); gap = std::min(gap, 1e9f); const float g = glm::length(hitshape::closest(combat::standingBox(p), c.at[0] + c.look * c.def.headAhead) - c.at[0] - c.look * c.def.headAhead); (void)a; doing["gap at the blow"] = std::max(doing["gap at the blow"], p.health < hp ? g : 0.0f); }
        if (p.health < hp) { bites++; if (p.has(spell::Status::Poison)) poisoned++; p.health = hp; }
        p.statuses.clear(); p.ragdoll.reset(); p.hitstun = 0;
        for (int j = 0; j < (int)c.at.size(); j++) {
            const glm::vec3 q = c.at[(size_t)j]; const std::string J = at + std::to_string(j);
            if (!std::isfinite(q.x + q.y + q.z)) { bad++; continue; }
            if (j) worst = std::max(worst, std::fabs(glm::length(q - c.at[(size_t)j - 1]) - c.def.step));
            sunk = std::max(sunk, (float)GROUND - (q.y - c.thick(j))); high = std::max(high, q.y - GROUND);
            if (j > 1) if (const float e = glm::dot(glm::normalize(c.at[(size_t)j - 2] - c.at[(size_t)j - 1]), glm::normalize(c.at[(size_t)j - 1] - q)); e < bent) { bent = e; bentIn = J; }
            if (const float s = glm::length(q - c.was[(size_t)j]) / DT; s > jump) { jump = s; jumpIn = J; }
        }
        neck = std::min(neck, glm::dot(c.look, glm::normalize(c.at[0] - c.at[1])));
        if (v.coil <= 0 && glm::length(n->velocity) > 8.0f) {                  // how far its line bows from straight as it goes
            const glm::vec3 a = c.at.front(), d = glm::normalize(glm::vec3(c.at.back().x - a.x, 0, c.at.back().z - a.z));
            for (const glm::vec3& q : c.at) { const glm::vec3 o(q.x - a.x, 0, q.z - a.z); bend = std::max(bend, glm::length(o - d * glm::dot(o, d))); }
            slid += DT;
        }
        fight = fight || n->stateName == "combat";
        if (std::getenv("VERBOSE")) { static int k = 0; if (++k % 15 == 0) std::printf("   %s coil %.2f v %.0f  %s %.2f  to them %.0f head up %.1f\n", n->stateName.c_str(), v.coil, glm::length(n->velocity), n->swing >= 0 ? ty->swings[(size_t)n->swing].id.c_str() : "-", n->swingT, glm::length(p.position - n->position), c.at[0].y - GROUND); }
    };
    auto run = [&](float s, const std::function<void()>& each) { for (int i = 0; i < (int)(s / DT); i++) step(each); };
    auto wide = [&] { float r = 0; for (const glm::vec3& q : c.at) r = std::max(r, glm::length(glm::vec2(q.x - n->position.x, q.z - n->position.z))); return r; };

    std::printf("lying in wait\n");
    run(3, [&] { p.position = glm::vec3(200, GROUND, 290); p.velocity = glm::vec3(0); });
    check(v.coil > 0.95f && wide() < 10.0f, "coiled up, within " + std::to_string((int)wide()) + " of its middle");
    check(high < 8.0f && !fight, "  low in the grass (" + std::to_string(high) + " at the highest), and it hasn't seen someone 30 ft off");
    std::printf("someone comes near\n");
    run(25, [&] { p.position = glm::vec3(200, GROUND, 232); p.velocity = glm::vec3(0); });
    check(fight, "it's seen them");
    check(slid > 0.3f && bend > 1.5f, "  it slithers up, its line bowed " + std::to_string(bend) + " from straight");
    std::string t; for (auto& [k, s] : doing) { char b[64]; std::snprintf(b, sizeof b, "%s %.1f, ", k.c_str(), s); t += b; }
    check(doing["strike"] > 0 && bites > 3 && poisoned == bites, "  strikes from its coil, " + std::to_string(bites) + " bites, each poison (" + t + ")");
    check(doing["gap at the blow"] < 5.0f, "  its head at them as it lands, " + std::to_string(doing["gap at the blow"]) + " off at the most");
    check(high > 6.0f && high < 14.0f, "  its head rears up to " + std::to_string(high) + ", no higher than a chest");
    std::printf("someone who keeps moving\n");
    float a = 0;
    run(40, [&] { a += DT * 0.5f; p.position = glm::vec3(200 + std::cos(a) * 45, GROUND, 230 + std::sin(a) * 45); p.velocity = glm::vec3(0); });
    check(bad == 0 && worst < 0.6f, "every bone its length (at most " + std::to_string(worst) + " off)");
    check(sunk < 0.6f, "  none of it in the ground (" + std::to_string(sunk) + ")");
    check(bent > -0.6f, "  never folded back on itself, tightly as it winds (" + std::to_string((int)glm::degrees(std::acos(std::clamp(bent, -1.0f, 1.0f)))) + " degrees, " + bentIn + ")");
    check(neck > 0.05f, "  its head never turned round on its neck");
    check(jump < 700.0f, "  no bone jumps (" + std::to_string((int)jump) + ", " + jumpIn + ")");

    std::printf("a guard, and a sword\n");
    {
        const uint16_t sword = gItems.find("iron_sword");
        p.inventory.add(sword, 1); p.inventory.equipFrom(p.inventory.find(sword), EquipSlot::Weapon1); p.refreshWeapon();
        const float before = p.stamina; int through = 0, blocked = 0; w.sim.takeEvents();
        for (int i = 0; i < 60 * 14; i++) {
            step([&] { p.position = glm::vec3(n->position.x, GROUND, n->position.z + 10); p.velocity = glm::vec3(0); p.facing = glm::vec3(0, 0, -1); p.stamina = p.maxStamina; HumanIntent in; in.guard = true; w.sim.setIntent(p.uuid, in); });
            for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.b == p.uuid) { if (e.blocked) blocked++; else through++; }
        }
        (void)before; check(blocked > 0 && through == 0, "a guard facing it takes the bite (" + std::to_string(blocked) + " blocked, " + std::to_string(through) + " through)");
        p.guarding = false;
        int landed = 0, swings = 0;
        for (; swings < 12; swings++)
            for (int i = 0; i < 60; i++) {
                n->health = n->maxHealth; const glm::vec3 from = n->position + glm::vec3(0, 0, 10);
                p.position = glm::vec3(from.x, GROUND, from.z); p.velocity = glm::vec3(0); p.facing = glm::vec3(0, 0, -1); p.grounded = true;
                HumanIntent in; in.attackLight = i == 0; w.sim.setIntent(p.uuid, in); w.sim.step(DT); p.health = hp; p.hitstun = 0; p.ragdoll.reset();
                for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid && e.b == n->uuid) landed++;
            }
        check(landed >= swings / 2, "a sword reaches it, low as it is (" + std::to_string(landed) + " of " + std::to_string(swings) + " swings)");
    }
    std::printf("killed\n");
    n->health = 0; w.run(2.5f);
    high = 0; for (const glm::vec3& q : c.at) high = std::max(high, q.y - GROUND);
    check(high < 3.0f, "limp on the ground (" + std::to_string(high) + " at the highest)");
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
