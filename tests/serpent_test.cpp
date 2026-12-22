// The sea serpent (entity/ChainBody.h, npc/Serpent.h; Eddie, 2026-12-21: "moved as a line with bones ... Each bone
// should probably get its own hitbox and damage to do critical to the boss").
//   the model has a bone a joint; the line keeps its lengths and never breaks or stands on its head, whatever it does
//   it finds its lake and stays in it, swims, rears, strikes, dives and leaps
//   a blade, an arrow, a spell each hurt it by the bone they meet: the head most, more with its mouth open
//   it bites and slams; a roll saves you; its poise broken, it reels; killed, it sinks
// SERPENT_DUMP=<dir> writes its mesh at moments of a strike (triangles, a corner a line). (Claude, 2026-12-21)
#include "TestWorld.h"
#include "app/Screenshot.h"
#include "character/ChainSkin.h"
#include "npc/Serpent.h"
#include "npc/NpcManager.h"
#include "world/GroundItems.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
using namespace testworld;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml");
    gMonsters.load("data/models/monsters");
    const NpcType* ty = gNpcTypes.find("sea_serpent");
    const MonsterModel* m = gMonsters.find("sea_serpent");
    check(ty && ty->chain.on() && m, "its type and its model");
    if (!ty || !m) return 1;
    int spine = 0; for (const auto& b : m->bones) spine += b.name[0] == 's';
    check(spine == ty->chain.joints && m->bones.size() <= 64, "a bone a joint (" + std::to_string(spine) + "), and few enough for the shader (" + std::to_string(m->bones.size()) + ")");
    check(m->verts.size() / 3 < 3000, "low poly: " + std::to_string(m->verts.size() / 3) + " triangles");

    World w;
    const uint16_t water = gRegistry.getIDByName("water");
    const glm::vec3 mid(232.0f, 0, 232.0f); const float R = 130.0f;       // (its bed slopes down from the shore, 16 deep from 100 in, as the slice's lakes)
    for (int x = 60; x < 404; x++) for (int z = 60; z < 404; z++) {
        const float in = R - std::hypot(x + .5f - mid.x, z + .5f - mid.z);
        if (in < 0) continue;
        const int DEEP = 3 + (int)(13.0f * std::min(1.0f, in / 100.0f));
        if (Chunk* c = w.chunks.getChunk(x / VOXEL_DIM, z / VOXEL_DIM)) for (int y = GROUND - DEEP; y < GROUND; y++) c->setBlock(x % VOXEL_DIM, y, z % VOXEL_DIM, water);
    }
    drops::gDropKinds.load("data/registry/drops.toml");
    GroundItems left;                                                    // (what it leaves when it dies)
    left.water = [&](int x, int y, int z) { return w.physics.waterAt(x, y, z); };
    w.sim.attachWorld(&w.physics, nullptr, &left);
    std::printf("its lake\n");
    Npc* n = w.sim.npcs().spawn("sea_serpent", glm::vec3(230, GROUND, 150), glm::vec3(1, 0, 0));
    Player& p = w.player(glm::vec3(20, GROUND, 20));
    if (!n || !n->chain || !n->serpent) { check(false, "spawned, with a chain"); return 1; }
    // (near enough to be ticked, too far to hunt)
    p.position = glm::vec3(20, GROUND, 20); p.infiniteStamina = true;
    ChainBody& c = *n->chain; Serpent& s = *n->serpent;
    w.run(0.1f);
    check(s.found && glm::length(glm::vec2(s.middle.x - mid.x, s.middle.z - mid.z)) < 25.0f && s.reach > 100.0f && s.middle.y == (float)GROUND, "found: its middle, " + std::to_string((int)s.reach) + " across from it, the water's top");

    std::string jumpIn, bentIn, gapIn, sunkIn; float sunk = -1e9f, gap = 1e9f, neckBend = 1; float worst = 0, bent = 1, away = 0, jump = 0; int bad = 0; bool humps = false; std::map<std::string, int> seen;
    std::string lastMove; const char* dump = std::getenv("SERPENT_DUMP"); int dumped = 0;
    auto watch = [&](float secs, const std::function<void()>& each = nullptr) {
        for (int i = 0; i < (int)(secs / DT); i++) {
            if (each) each();
            w.sim.step(DT);
            int over = 0, runs = 0; bool was = false;
            for (int j = 0; j < (int)c.at.size(); j++) {
                const glm::vec3 q = c.at[(size_t)j];
                if (!std::isfinite(q.x + q.y + q.z)) bad++;
                if (j) worst = std::max(worst, std::fabs(glm::length(q - c.at[(size_t)j - 1]) - c.def.step));
                if (j > 1) { const float e = glm::dot(glm::normalize(c.at[(size_t)j - 2] - c.at[(size_t)j - 1]), glm::normalize(c.at[(size_t)j - 1] - q)); if (e < bent) { bent = e; bentIn = std::string(Serpent::name(s.move)) + " joint " + std::to_string(j) + " at " + std::to_string(s.t); } }
                const float v = glm::length(q - c.was[(size_t)j]) / DT;
                if (v > jump) { jump = v; jumpIn = std::string(Serpent::name(s.move)) + " joint " + std::to_string(j) + " at " + std::to_string(s.t); }
                if ((s.move == Serpent::Move::Swim && s.t > 1.5f) || s.move == Serpent::Move::Breach) away = std::max(away, glm::length(glm::vec2(c.at[0].x - s.middle.x, c.at[0].z - s.middle.z)) - s.reach);
                const bool up = q.y > s.middle.y + 2; over += up; runs += up && !was; was = up;
            }
            const bool up = s.move == Serpent::Move::Rise || s.move == Serpent::Move::Sway || s.move == Serpent::Move::Rear || s.move == Serpent::Move::Strike || s.move == Serpent::Move::Rest || s.move == Serpent::Move::Reel;
            for (int j = 3; up && j < (int)c.at.size(); j++) if (const float g = c.fromHead(j) - c.thick(j) - c.def.head.x; g < gap) { gap = g; gapIn = std::string(Serpent::name(s.move)) + " joint " + std::to_string(j) + " at " + std::to_string(s.t); }
            neckBend = std::min(neckBend, glm::dot(c.look, glm::normalize(c.at[0] - c.at[1])));
            for (int j = 0; j < (int)c.at.size(); j++) {      // (how deep in the ground its skin is)
                const glm::vec3 q = c.at[(size_t)j]; const float in = R - std::hypot(q.x - mid.x, q.z - mid.z);
                const float g = in < 0 ? (float)GROUND : (float)GROUND - 3 - (float)(int)(13.0f * std::min(1.0f, in / 100.0f));
                if (const float d = g - (q.y - c.thick(j)); d > sunk) { sunk = d; sunkIn = std::string(Serpent::name(s.move)) + " joint " + std::to_string(j); }
            }
            humps = humps || runs >= 2;
            const std::string mv = Serpent::name(s.move); seen[mv]++;
            if (dump && (std::getenv("SERPENT_LAND") ? s.ashore && up : up && s.move != Serpent::Move::Rise) && ++dumped % 12 == 0 && dumped < 400) {
                std::vector<glm::mat4> sk; chainSkin(c, *m, 1.0f, 0.0f, sk);
                std::string f = std::to_string(1000 + dumped / 12); std::ofstream o(std::string(dump) + "/" + f.substr(1) + "_" + mv + ".txt");
                const glm::vec3 fw = glm::normalize(glm::vec3(c.look.x, 0, c.look.z)), rt(fw.z, 0, -fw.x);
                for (const MonsterVertex& v : m->verts) {
                    glm::mat4 M(0.0f), N(0.0f); for (int k = 0; k < 4; k++) M += sk[v.bone[k]] * (v.weight[k] / 255.0f);
                    const glm::vec3 q = glm::vec3(M * glm::vec4(v.x, v.y, v.z, 1)) - glm::vec3(c.at[0].x, s.middle.y, c.at[0].z), nn = glm::mat3(M) * glm::vec3(v.nx, v.ny, v.nz) / 127.0f;
                    o << glm::dot(q, rt) << ' ' << q.y << ' ' << glm::dot(q, fw) << ' ' << glm::dot(nn, rt) << ' ' << nn.y << ' ' << glm::dot(nn, fw) << ' ' << (int)v.r << ' ' << (int)v.g << ' ' << (int)v.b << '\n';
                }
            }
            lastMove = mv;
        }
    };
    std::printf("swimming alone\n");
    watch(20);
    check(seen.size() == 1 && seen.count("swim"), "no one near: it swims");
    check(humps, "  in humps, two or more out of the water at once");
    check(worst < 1.6f && bad == 0, "  every bone keeps its length (at most " + std::to_string(worst) + " off)");

    std::printf("hunting someone on the shore\n");
    const glm::vec3 shore(mid.x + R + 6.0f, (float)GROUND, mid.z);
    const float hp = p.health; int bites = 0; float hurt = 0, nearest = 1e9f;
    watch(70, [&] { if (s.move == Serpent::Move::Strike) nearest = std::min(nearest, glm::length(hitshape::closest(c.box(0), shore + glm::vec3(0, 8, 0)) - shore - glm::vec3(0, 8, 0))); p.position = shore; p.velocity = glm::vec3(0); if (p.health < hp) { bites++; hurt = std::max(hurt, hp - p.health); p.health = hp; } p.ragdoll.reset(); p.hitstun = 0; });
    std::string mv; for (auto& [k, v] : seen) mv += k + " " + std::to_string((int)(v * DT)) + "s, ";
    check(seen.count("rise") && seen.count("sway") && seen.count("rear") && seen.count("strike") && seen.count("rest"), "it rears up, warns, strikes and lies open (" + mv + ")");
    if (std::getenv("SERPENT_DUMP")) std::printf("    (nearest its mouth came: %.1f)\n", nearest);
    check(bites > 0, "  its bite lands on someone standing still (" + std::to_string(bites) + " hits, " + std::to_string((int)hurt) + ")");
    std::printf("hunting someone in the water\n");
    bites = 0;
    watch(70, [&] { p.position = mid + glm::vec3(20, (float)GROUND - 12, 0); p.velocity = glm::vec3(0); if (p.health < hp) { bites++; p.health = hp; } p.ragdoll.reset(); p.hitstun = 0; });
    check(seen.count("dive") && seen.count("breach"), "it dives, and leaps over them");
    check(bites > 0, "  and hits them (" + std::to_string(bites) + ")");
    check(worst < 3.0f && bad == 0, "  every bone still its length (at most " + std::to_string(worst) + " off)");
    check(bent > -0.25f, "  never folded back on itself (the sharpest bend " + std::to_string((int)glm::degrees(std::acos(std::clamp(bent, -1.0f, 1.0f)))) + " degrees, " + bentIn + ")");
    check(gap > -1.5f, "  reared up, its neck never through its own head (" + std::to_string(gap) + " between them at the least, " + gapIn + ")");
    check(neckBend > 0.2f, "  its head never turned round on its neck (" + std::to_string((int)glm::degrees(std::acos(std::clamp(neckBend, -1.0f, 1.0f)))) + " degrees at most)");
    check(away < 12.0f, "  its head never out over the land by more than " + std::to_string((int)away));
    check(jump < 850.0f, "  no bone jumps (the fastest " + std::to_string((int)jump) + " voxels a second, " + jumpIn + ")");

    check(sunk < 3.1f, "  none of it in the bed or the shore, but for the bank's lip (at most " + std::to_string(sunk) + ", " + sunkIn + ")");
    check(!seen.count("launch"), "  and all of it in the water, its first phase");

    std::printf("its second phase, someone walking about ashore\n");
    seen.clear(); bites = 0; n->health = n->maxHealth * 0.45f; sunk = -1e9f; bent = 1; worst = 0; gap = 1e9f; jump = 0;
    float inland = 0, clock = 0; bool allOut = false; int lands = 0; bool wasOut = false;
    watch(150, [&] {
        clock += DT; const float a = clock * 0.12f;
        p.position = mid + glm::vec3(std::cos(a) * (R + 26.0f), (float)GROUND, std::sin(a) * (R + 26.0f)); p.velocity = glm::vec3(0);
        if (p.health < hp) { bites++; p.health = hp; } p.ragdoll.reset(); p.hitstun = 0; n->health = n->maxHealth * 0.45f;
        int out = 0; for (const glm::vec3& q : c.at) out += std::hypot(q.x - mid.x, q.z - mid.z) > R;
        inland = std::max(inland, std::hypot(c.at[0].x - mid.x, c.at[0].z - mid.z) - R);
        allOut = allOut || out >= (int)c.at.size() * 3 / 4; if (s.ashore && !wasOut) lands++; wasOut = s.ashore;
    });
    mv.clear(); for (auto& [k, v] : seen) mv += k + " " + std::to_string((int)(v * DT)) + "s, ";
    check(seen.count("launch") && lands > 0, "it launches out of the water after them (" + std::to_string(lands) + " times: " + mv + ")");
    check(seen.count("slither") && inland > 25.0f, "  and slithers over the land, " + std::to_string((int)inland) + " in");
    check(allOut, "  most of it out of the water");
    check(bites > 2, "  biting and slamming (" + std::to_string(bites) + ")");
    check(worst < 0.6f && bad == 0, "  every bone still its length (at most " + std::to_string(worst) + " off)");
    check(sunk < 3.1f, "  none of it in the ground, but for the lip of the bank as it goes over (at most " + std::to_string(sunk) + ", " + sunkIn + ")");
    check(bent > -0.25f, "  never folded back on itself (" + std::to_string((int)glm::degrees(std::acos(std::clamp(bent, -1.0f, 1.0f)))) + " degrees, " + bentIn + ")");
    check(gap > -4.0f, "  its head never through itself, at most brushing a coil (" + std::to_string(gap) + ", " + gapIn + ")");
    check(jump < 1100.0f, "  no bone jumps (" + std::to_string((int)jump) + ", " + jumpIn + ")");

    std::printf("led away, then lost\n");
    {
        w.wall(436, 484, 436, 440, 70); w.wall(436, 440, 436, 484, 70); w.wall(480, 484, 436, 484, 70); w.wall(436, 484, 480, 484, 70);   // (walls to hide in)
        const glm::vec2 from(mid.x + (R + 20) * 0.7071f, mid.z + (R + 20) * 0.7071f), to(410, 410);
        float along = 0, far = 0; bool fought = true; std::string end;
        n->health = n->maxHealth * 0.45f;
        auto keepUp = [&] { if (p.health < hp) p.health = hp; p.ragdoll.reset(); p.hitstun = 0; p.velocity = glm::vec3(0); n->health = n->maxHealth * 0.45f; };
        watch(75, [&] {
            const float d = glm::length(glm::vec2(c.at[0].x - p.position.x, c.at[0].z - p.position.z));
            if (s.ashore && d < 90.0f) along = std::min(1.0f, along + DT * 40.0f / glm::length(to - from));      // (kept just ahead of it)
            const glm::vec2 q = glm::mix(from, to, along); p.position = glm::vec3(q.x, GROUND, q.y); keepUp();
            far = std::max(far, std::hypot(c.at[0].x - mid.x, c.at[0].z - mid.z) - R);
            fought = fought && s.hunting && w.sim.encounters().of(n->uuid) != nullptr;
        });
        check(far > 90.0f && fought, "it comes along after you, " + std::to_string((int)far) + " from its shore, the fight still on");
        bool looked = false; float gone = -1, T = 0; const float already = s.unseen;
        watch(30, [&] { T += DT; p.position = glm::vec3(460, GROUND, 460); keepUp(); looked = looked || n->stateName == "search"; if (gone < 0 && !s.hunting) gone = T; });
        check(looked && gone > c.def.forget - already - 0.5f, "hidden behind a wall: it looks for you a while, then it's lost you (" + std::to_string(gone) + " s)");
        check(w.sim.encounters().of(n->uuid) == nullptr && n->target == 0, "  and only then the fight's over");
        watch(60, [&] { p.position = glm::vec3(460, GROUND, 460); keepUp(); });
        check(!s.ashore && glm::length(glm::vec2(c.at[0].x - mid.x, c.at[0].z - mid.z)) < R, "  home to its lake");
    }

    std::printf("where it's hit\n");
    {
        p.position = glm::vec3(20, GROUND, 20);
        auto hit = [&](int joint, float jaw) {
            c.jaw = jaw; n->health = n->maxHealth = 100000; n->poise = n->maxPoise = 1e9f;
            combat::HitEvent ev;
            const glm::vec3 at = c.box(joint).c;
            combat::shotHit(*n, p.uuid, 10.0f, 0.0f, 0.0f, React::Flinch, 0.0f, at, glm::vec3(1, 0, 0), ev);
            return std::pair<float, bool>(ev.damage, ev.crit);
        };
        const auto head = hit(0, 0), open = hit(0, 1), neck = hit(4, 0), body = hit(14, 0), tail = hit(24, 0);
        char b[160]; std::snprintf(b, sizeof b, "10 of damage does %.0f to the head, %.0f in its open mouth, %.0f to the neck, %.0f to the body, %.0f to the tail", head.first, open.first, neck.first, body.first, tail.first);
        check(head.first == 20 && open.first == 30 && neck.first == 10 && body.first == 6 && tail.first == 4, b);
        check(head.second && open.second && !neck.second && !body.second, "  the head's marked critical");
        // boxes: every bone's own, laid along it
        bool own = true; for (int i = 1; i < (int)c.at.size(); i++) own = own && hitshape::contains(c.box(i), c.at[(size_t)i]) && glm::length(c.box(i).c - c.at[(size_t)i]) < 0.1f;
        check(own, "  a box a bone, each its own place");
        // a real sword, swung at a coil
        const uint16_t sword = gItems.find("iron_sword");
        p.inventory.add(sword, 1); p.inventory.equipFrom(p.inventory.find(sword), EquipSlot::Weapon1); p.refreshWeapon();
        int landed = 0; std::map<int, int> where; w.sim.takeEvents();
        for (int tryN = 0; tryN < 14; tryN++) {
            const int j = 10 + tryN % 4;
            for (int i = 0; i < 60; i++) {
                const glm::vec3 side(0, 0, 1);
                p.position = c.at[(size_t)j] + side * 9.0f - glm::vec3(0, 9, 0); p.velocity = glm::vec3(0); p.facing = -side; p.grounded = true;
                HumanIntent in; in.attackLight = i == 0; w.sim.setIntent(p.uuid, in); w.sim.step(DT);
                for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid && e.b == n->uuid) { landed++; where[ChainBody::jointOf(e.bone)]++; }
            }
        }
        check(landed >= 3 && !where.count(-1), "  a sword's swings land on it, each on a bone (" + std::to_string(landed) + ")");
    }
    std::printf("reeling and dying\n");
    n->health = n->maxHealth = 900; n->poise = 1.0f; n->maxPoise = 200;
    for (int i = 0; i < 60 * 12 && s.move == Serpent::Move::Breach; i++) w.sim.step(DT);
    { combat::HitEvent ev; combat::shotHit(*n, p.uuid, 1.0f, 50.0f, 0.0f, React::Flinch, 0.0f, c.at[0], glm::vec3(1, 0, 0), ev); }
    p.position = glm::vec3(20, GROUND, 20);
    w.run(0.1f);
    check(s.move == Serpent::Move::Reel, "its poise broken, it reels");
    w.run(2.0f);
    check(std::fabs(c.at[0].y - s.middle.y) < 12.0f, "  its head down at the water");
    n->health = 0; w.run(9.0f);
    float high = -1e9f; for (const auto& q : c.at) high = std::max(high, q.y);
    check(s.move == Serpent::Move::Dead && high < s.middle.y + 7.0f, "killed, it sinks and lies on the bed (its highest bone " + std::to_string((int)(s.middle.y - high)) + " under)");
    {   // what it leaves (npcs.toml prize; Eddie, 2026-12-21: "it should drop 20 legendary serpent meat and legendary serpent head")
        GroundItems* g = w.sim.dropped();
        int meat = 0, heads = 0; float low = 1e9f, hi = -1e9f;
        if (g) for (const auto& it : g->all()) {
            if (it.item == gItems.find("serpent_meat")) meat += it.count; else if (it.item == gItems.find("serpent_head")) heads += it.count; else continue;
            low = std::min(low, it.pos.y); hi = std::max(hi, it.pos.y);
        }
        check(meat == 20 && heads == 1, "it leaves 20 meat and its head (" + std::to_string(meat) + ", " + std::to_string(heads) + ")");
        check(low > s.middle.y && hi < s.middle.y + 6.0f, "  floating just over the water, in a swimmer's reach (" + std::to_string(low - s.middle.y) + " to " + std::to_string(hi - s.middle.y) + ")");
    }
    std::printf("hooked\n");
    {
        w.sim.npcs().removeIf([&](const Npc& q) { return q.uuid == n->uuid; });
        p.position = mid + glm::vec3(0, (float)GROUND, -(R + 12.0f)); p.health = p.maxHealth;
        const glm::vec3 bobber = mid + glm::vec3(6, (float)GROUND, -(R - 34.0f));
        Npc* h = w.sim.landMonster("sea_serpent", bobber, p);
        check(h && h->serpent, "off the line");
        if (h) {
            ChainBody& b = *h->chain; float up = -1e9f, off = 0; bool rose = false, wet = true;
            for (int i = 0; i < 100; i++) {
                w.sim.step(DT); p.health = p.maxHealth;
                if (i == 1) { off = glm::length(glm::vec2(b.at[0].x - bobber.x, b.at[0].z - bobber.z)); for (const glm::vec3& q : b.at) wet = wet && std::hypot(q.x - mid.x, q.z - mid.z) < R + 2.0f; }
                rose = rose || h->serpent->move == Serpent::Move::Rise; up = std::max(up, b.at[0].y);
            }
            check(off < 8.0f && wet, "  from under the bobber (" + std::to_string(off) + " off), all of it in the water");
            check(rose && up > h->serpent->middle.y + 30.0f, "  up out of it, " + std::to_string((int)(up - h->serpent->middle.y)) + " over the water in a second and a half");
            check(h->target == p.uuid && h->serpent->hunting && glm::dot(h->chain->look, glm::normalize(p.position - b.at[0])) > 0.6f, "  at whoever hooked it");
        }
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
