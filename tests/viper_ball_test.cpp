// The viper ball (npc/ViperBall.h; Eddie, 2026-12-22: "20 or so snakes that become this snake rat King ball. All the hairs
// should move together in one clump if peices are broken or moved, they should return to the clump. Individual vipers can be
// killed with a single hit"; kept as an alternate to the swarm).
//   twenty set down apart find each other and knot into a ball; it moves as one, every snake writhing in it
//   one hit kills a snake, never the ball at a stroke; others are knocked loose, and come back to it
//   its heart killed, another takes over; down to a few, it comes apart
// (Claude, 2026-12-22)
#include "TestWorld.h"
#include "character/ChainSkin.h"
#include "npc/NpcManager.h"
#include "npc/Viper.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
using namespace testworld;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml");
    gMonsters.load("data/models/monsters");
    const NpcType* ty = gNpcTypes.find("viper_ball"); const MonsterModel* m = gMonsters.find("swarm_viper");
    check(ty && ty->chain.land && ty->chain.ball == 20 && ty->health <= 1.0f && m, "its type: a snake that's killed by one hit, twenty to a ball; its model");
    if (!ty || !m) return 1;
    check(m->verts.size() / 3 < 1100, "few triangles each (" + std::to_string(m->verts.size() / 3) + ")");
    World w; w.sim.attachWorld(&w.physics, nullptr, nullptr);
    Player& p = w.player(glm::vec3(60, GROUND, 60)); p.infiniteStamina = true; const float hp = p.health;
    std::vector<EntityId> ids;
    for (int i = 0; i < 20; i++) if (Npc* n = w.sim.npcs().spawn("viper_ball", glm::vec3(220 + std::cos(i * 2.4f) * 10 * std::sqrt((float)i), GROUND, 220 + std::sin(i * 2.4f) * 10 * std::sqrt((float)i)), glm::vec3(0, 0, 1))) ids.push_back(n->uuid);
    auto alive = [&] { std::vector<Npc*> v; for (EntityId id : ids) if (Npc* n = w.sim.npcs().find(id); n && !n->dead()) v.push_back(n); return v; };
    auto in = [&] { int k = 0; for (Npc* n : alive()) k += n->chain->clump; return k; };
    float worst = 0, jump = 0, sunk = 0; int bad = 0, bites = 0; std::string jumpIn;
    auto step = [&] {
        w.sim.step(DT);
        if (p.health < hp) { bites++; p.health = hp; } p.statuses.clear(); p.ragdoll.reset(); p.hitstun = 0;
        for (Npc* n : alive()) { const ChainBody& c = *n->chain;
            for (int j = 0; j < (int)c.at.size(); j++) { const glm::vec3 q = c.at[(size_t)j]; if (!std::isfinite(q.x + q.y + q.z)) { bad++; continue; }
                if (j) worst = std::max(worst, std::fabs(glm::length(q - c.at[(size_t)j - 1]) - c.def.step)); sunk = std::max(sunk, (float)GROUND - q.y);
                if (c.was.size() == c.at.size()) if (const float v = glm::length(q - c.was[(size_t)j]) / DT; v > jump) { jump = v; jumpIn = (c.clump ? "in the ball" : "loose") + std::string(" joint ") + std::to_string(j) + " grip " + std::to_string(n->grip) + " loose for " + std::to_string(n->looseFor); } } }
    };
    auto run = [&](float s, const std::function<void()>& each = nullptr) { for (int i = 0; i < (int)(s / DT); i++) { if (each) each(); step(); } };
    auto far = [&] { p.position = glm::vec3(60, GROUND, 60); p.velocity = glm::vec3(0); };

    std::printf("set down apart\n");
    run(0.3f, far); check(w.sim.ballList.size() == 1, "they've a heart among them");
    float t = 0; while (t < 12 && in() < 20) { run(0.25f, far); t += 0.25f; }
    check(in() == 20, "all twenty knotted together in " + std::to_string(t) + " s");
    run(3, far);
    if (w.sim.ballList.empty()) return 1;
    auto ball = [&]() -> const ViperBall& { return w.sim.ballList.front(); };
    auto spread = [&] { float r = 0; int k = 0; for (Npc* n : alive()) if (n->chain->clump) for (size_t j = 8; j < n->chain->at.size(); j++) { r += glm::length(n->chain->at[j] - ball().centre); k++; } return r / std::max(k, 1); };
    check(ball().radius > 6.5f && spread() < ball().radius * 1.15f, "a ball " + std::to_string((int)(ball().radius * 2 / 3)) + " ft across, its bodies " + std::to_string(spread()) + " from its middle");
    {   // writhing: each bone moves against the ball, and none of them the same
        const Npc* a = alive()[3]; const glm::vec3 was = a->chain->at[12] - ball().centre; run(1.5f, far); const float moved = glm::length(a->chain->at[12] - ball().centre - was);
        check(moved > 0.8f, "  every snake creeping in it (" + std::to_string(moved) + " in a second and a half)");
    }
    if (const char* dir = std::getenv("BALL_DUMP")) {
        std::ofstream o(std::string(dir) + "/ball.txt");
        for (Npc* n : alive()) { std::vector<glm::mat4> sk; chainSkin(*n->chain, *m, 1.0f, 0.0f, sk);
            for (const MonsterVertex& v : m->verts) { glm::mat4 M(0.0f); for (int k = 0; k < 4; k++) M += sk[v.bone[k]] * (v.weight[k] / 255.0f); const glm::vec3 q = glm::vec3(M * glm::vec4(v.x, v.y, v.z, 1)) - ball().centre, nn = glm::mat3(M) * glm::vec3(v.nx, v.ny, v.nz) / 127.0f;
                o << q.x << ' ' << q.y << ' ' << q.z << ' ' << nn.x << ' ' << nn.y << ' ' << nn.z << ' ' << (int)v.r << ' ' << (int)v.g << ' ' << (int)v.b << '\n'; } }
    }
    std::printf("after someone\n");
    float went = 0, apart = 0; glm::vec3 last = ball().foot; std::map<std::string, int> did;
    run(25, [&] { p.position = glm::vec3(220 + 40, GROUND, 220 + 30); p.velocity = glm::vec3(0); went += glm::length(ball().foot - last); last = ball().foot;
        float r = spread(); apart = std::max(apart, r / ball().radius); if (Npc* h = w.sim.npcs().find(ball().heart); h && h->swing >= 0) did[ty->swings[(size_t)h->swing].id]++; });
    std::string moves; for (auto& [k, v] : did) moves += k + " ";
    check(went > 25 && in() == 20 && apart < 1.25f, "it goes " + std::to_string((int)went) + " after them, all in one clump (never more than " + std::to_string(apart) + " of its size)");
    check(did.count("lash") && did.count("roll") && !did.count("bite") && bites > 4, "  lashes out and rolls at them (" + moves + "; " + std::to_string(bites) + " hurts)");
    check(bad == 0 && worst < 0.5f, "  every bone its length (at most " + std::to_string(worst) + " off)"); check(sunk < 0.7f, "  not in the ground (" + std::to_string(sunk) + ")");
    check(jump < 540.0f, "  none jumps (" + std::to_string((int)jump) + ", " + jumpIn + ")");

    std::printf("a sword\n");
    const uint16_t sword = gItems.find("iron_sword"); p.inventory.add(sword, 1); p.inventory.equipFrom(p.inventory.find(sword), EquipSlot::Weapon1); p.refreshWeapon();
    int swings = 0, mostAt1 = 0, loose = 0, back = 0; bool heartDied = false, one = true; std::set<EntityId> knocked;
    auto swing = [&](bool heavy) {
        const int before = (int)alive().size(); const EntityId heart = w.sim.ballList.empty() ? 0 : ball().heart;
        for (int i = 0; i < 50; i++) {
            if (!w.sim.ballList.empty()) { const glm::vec3 b = ball().foot; p.position = b + glm::vec3(0, 0, ball().radius + 4.0f); }
            else if (!alive().empty()) p.position = alive()[0]->position + glm::vec3(0, 0, 6);
            p.position.y = GROUND; p.velocity = glm::vec3(0); p.facing = glm::vec3(0, 0, -1); p.grounded = true;
            HumanIntent it; it.attackLight = i == 0 && !heavy; it.attackHeavy = i == 0 && heavy; w.sim.setIntent(p.uuid, it); step();
            for (Npc* n : alive()) if (n->ball && n->looseFor >= 0) knocked.insert(n->uuid); else if (knocked.count(n->uuid) && n->chain->clump) { back++; knocked.erase(n->uuid); }
            for (Npc* n : alive()) one = one && n->health == n->maxHealth;
        }
        loose = std::max(loose, (int)knocked.size()); const int killed = before - (int)alive().size(); mostAt1 = std::max(mostAt1, killed); swings++;
        if (heart && !w.sim.ballList.empty() && ball().heart != heart) heartDied = true;
        return killed;
    };
    int killed = 0; for (int k = 0; k < 4; k++) killed += swing(false);
    check(killed >= 3 && one, "its swings kill snakes outright, " + std::to_string(killed) + " in " + std::to_string(swings) + ", none left hurt");
    check(mostAt1 <= ViperBall::HEAVY_CUTS, "  never many at once (" + std::to_string(mostAt1) + " at the most)");
    check(loose > 0, "  and knock others loose (" + std::to_string(loose) + " at one time)");
    const int left = (int)alive().size(); run(7, far);
    check(in() == (int)alive().size() && in() == left, "left alone a moment, the loose ones are all back in it (" + std::to_string(in()) + ")"); (void)back;
    if (!w.sim.ballList.empty()) {
        Npc* h = w.sim.npcs().find(ball().heart); const glm::vec3 foot = ball().foot; h->health = 0; h->lastHitBy = p.uuid; run(0.5f, far);
        check(w.sim.ballList.size() == 1 && ball().heart != h->uuid && glm::length(ball().foot - foot) < 40.0f, "its heart killed, another has it, there and then"); heartDied = true;
        // a gust: pushed, not hurt
        Npc* g = nullptr; for (Npc* n : alive()) if (n->chain->clump && n->uuid != ball().heart) g = n;
        if (g) { g->pendingShove = glm::vec3(30, 0, 0); w.sim.step(DT); const bool out = g->looseFor >= 0; run(6, far); check(out && g->chain->clump && !g->dead(), "one blown out of it comes back too"); }
        const int whole = (int)alive().size(); p.position = ball().foot + glm::vec3(0, 0, 17); p.position.y = GROUND; p.facing = glm::vec3(0, 0, -1);
        if (const spell::Def* gust = gSpells.find("windburst")) w.sim.spells().castFrom(p, *gust, 1.0f);
        w.sim.step(DT); w.sim.step(DT); int out = 0; for (Npc* n : alive()) out += n->ball && n->looseFor >= 0; const int still = (int)alive().size(); run(8, far);
        check(out >= 3 && still == whole && in() == whole, "a Windburst blows it apart, " + std::to_string(out) + " of " + std::to_string(whole) + ", kills none, and they knot up again");
    }
    std::printf("to the last\n");
    int more = 0; while (more++ < 60 && (int)alive().size() >= ViperBall::KNOT) swing(more % 3 == 0);
    check(heartDied && swings >= 5 && swings < 40, "cut down to under " + std::to_string(ViperBall::KNOT) + " in " + std::to_string(swings) + " swings");
    run(0.5f, far); bool own = w.sim.ballList.empty(); for (Npc* n : alive()) own = own && !n->ball && !n->chain->clump;
    check(own, "the last few come apart, each on its own (" + std::to_string(alive().size()) + ")");
    more = 0; while (more++ < 30 && !alive().empty()) swing(false);
    check(alive().empty() && bad == 0, "and all of them can be killed");
    {   // what it costs
        for (int i = 0; i < 20; i++) w.sim.npcs().spawn("viper_ball", glm::vec3(220 + i % 5 * 5, GROUND, 220 + i / 5 * 5), glm::vec3(0, 0, 1));
        w.run(6); const auto a = std::chrono::steady_clock::now(); w.run(3); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count() / 180.0;
        check(ms < 4.0, "a tick with one in it takes " + std::to_string(ms) + " ms");
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
