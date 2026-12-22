// The moon serpent (npc/Serpent.h; Eddie, 2026-12-22, from a painting: "another serpent like this would be good"): the sea
// serpent's line of bones with another manner.
//   its model has a bone a joint and silks that hang from them; they stay by their joints however it swims
//   it means nobody harm: it comes to look at whoever's by its lake, and never touches them
//   hurt, it fights whoever did it, with the water: a jet, a wave, its tail, a whirlpool; and goes calm again
//   a wave's jumped or dived under; a whirlpool draws a swimmer in, and one swimming hard gets out
// (Claude, 2026-12-22)
#include "TestWorld.h"
#include "character/ChainSkin.h"
#include "npc/NpcManager.h"
#include "npc/Serpent.h"
#include "world/GroundItems.h"
#include <cstdio>
#include <cstdlib>
#include <map>
using namespace testworld;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml");
    gMonsters.load("data/models/monsters");
    const NpcType* ty = gNpcTypes.find("moon_serpent");
    const MonsterModel* m = gMonsters.find("moon_serpent");
    check(ty && ty->chain.on() && ty->chain.calm && ty->chain.water() && m, "its type and its model");
    if (!ty || !m) return 1;
    int spine = 0, silks = 0; for (const auto& b : m->bones) { spine += b.name[0] == 's'; silks += b.name[0] == 'w'; }
    check(spine == ty->chain.joints && m->bones.size() <= 64 && silks > 20, "a bone a joint (" + std::to_string(spine) + "), " + std::to_string(silks) + " of silk, few enough for the shader (" + std::to_string(m->bones.size()) + ")");
    check(m->verts.size() / 3 < 3500, "low poly: " + std::to_string(m->verts.size() / 3) + " triangles");
    check(gSpells.find(ty->chain.jet) && gGroundEffects.find(ty->chain.wave) && gGroundEffects.find(ty->chain.whirl), "its jet, wave and whirlpool are there");

    World w;
    const uint16_t water = gRegistry.getIDByName("water");
    const glm::vec3 mid(232.0f, 0, 232.0f); const float R = 130.0f;
    for (int x = 60; x < 404; x++) for (int z = 60; z < 404; z++) {
        const float in = R - std::hypot(x + .5f - mid.x, z + .5f - mid.z);
        if (in < 0) continue;
        const int DEEP = 3 + (int)(21.0f * std::min(1.0f, in / 100.0f));
        if (Chunk* c = w.chunks.getChunk(x / VOXEL_DIM, z / VOXEL_DIM)) for (int y = GROUND - DEEP; y < GROUND; y++) c->setBlock(x % VOXEL_DIM, y, z % VOXEL_DIM, water);
    }
    w.sim.attachWorld(&w.physics, nullptr, nullptr);
    Npc* n = w.sim.npcs().spawn("moon_serpent", glm::vec3(230, GROUND, 200), glm::vec3(1, 0, 0));
    Player& p = w.player(glm::vec3(20, GROUND, 20));
    if (!n || !n->chain || !n->serpent) { check(false, "spawned, with a chain"); return 1; }
    p.infiniteStamina = true;
    ChainBody& c = *n->chain; Serpent& s = *n->serpent;
    const float hp = p.health;

    std::map<std::string, float> seen; float worst = 0, bent = 1, jump = 0, sunk = -1e9f, silkOff = 0, gap = 1e9f; std::string jumpIn, bentIn, sunkIn, gapIn; int bad = 0, hits = 0; float most = 0;
    std::map<std::string, int> by;
    auto watch = [&](float secs, const std::function<void()>& each) {
        for (int i = 0; i < (int)(secs / DT); i++) {
            each(); w.sim.step(DT);
            if (std::getenv("VERBOSE") && i % 60 == 0) { const glm::vec3 q = c.at[0]; std::printf("    %s %.1f  head %.0f %.0f %.0f  from them %.0f  company %d hunting %d sees %d unseen %.1f  hurt %.1f\n", Serpent::name(s.move), s.t, q.x - mid.x, q.y - s.middle.y, q.z - mid.z, glm::length(q - p.position), (int)s.company, (int)s.hunting, (int)s.sees, s.unseen, n->sinceHurt); }
            const std::string mv = Serpent::name(s.move), at = mv + " joint "; seen[mv] += DT;
            if (p.health < hp) { hits++; most = std::max(most, hp - p.health); by[mv]++; p.health = hp; }
            p.ragdoll.reset(); p.hitstun = 0;
            for (int j = 0; j < (int)c.at.size(); j++) {
                const glm::vec3 q = c.at[(size_t)j]; const std::string J = at + std::to_string(j) + " at " + std::to_string(s.t);
                if (!std::isfinite(q.x + q.y + q.z)) bad++;
                if (j) worst = std::max(worst, std::fabs(glm::length(q - c.at[(size_t)j - 1]) - c.def.step));
                if (j > 1) if (const float e = glm::dot(glm::normalize(c.at[(size_t)j - 2] - c.at[(size_t)j - 1]), glm::normalize(c.at[(size_t)j - 1] - q)); e < bent) { bent = e; bentIn = J; }
                if (const float v = glm::length(q - c.was[(size_t)j]) / DT; v > jump) { jump = v; jumpIn = J; }
                const float in = R - std::hypot(q.x - mid.x, q.z - mid.z), g = in < 0 ? (float)GROUND : (float)GROUND - 3 - (float)(int)(21.0f * std::min(1.0f, in / 100.0f));
                if (const float d = g - (q.y - c.thick(j)); d > sunk) { sunk = d; sunkIn = J; }
                if (j > 2 && (mv == "watch" || mv == "sway" || mv == "rear" || mv == "jet" || mv == "surge" || mv == "rest")) if (const float f = c.fromHead(j) - c.thick(j) - c.def.head.x; f < gap) { gap = f; gapIn = J; }
            }
            if (i % 20 == 0) {
                std::vector<glm::mat4> sk; chainSkin(c, *m, 1.0f, i * DT, sk);
                for (size_t b = 0; b < m->bones.size(); b++) {
                    if (m->bones[b].name[0] != 'w' || m->bones[(size_t)m->bones[b].parent].name[0] != 's') continue;
                    const glm::vec3 r = -glm::vec3(m->bones[b].invBind[3]), root(sk[b] * glm::vec4(r, 1)); const int j = m->bones[b].parent;
                    silkOff = std::max(silkOff, std::fabs(glm::length(root - c.at[(size_t)j]) - glm::length(r - glm::vec3(0, 0, -c.def.step * (float)j))));
                }
            }
        }
    };
    auto sound = [&](const char* when, float jumpMost) {
        check(bad == 0 && worst < 1.0f, std::string("  ") + when + ": every bone its length (at most " + std::to_string(worst) + " off)");
        check(bent > -0.25f, "    never folded back on itself (" + std::to_string((int)glm::degrees(std::acos(std::clamp(bent, -1.0f, 1.0f)))) + " degrees, " + bentIn + ")");
        check(gap > -2.5f, "    its neck never through its head (" + std::to_string(gap) + ", " + gapIn + ")");
        check(sunk < 3.1f, "    not in the ground (" + std::to_string(sunk) + ", " + sunkIn + ")");
        check(jump < jumpMost, "    no bone jumps (" + std::to_string((int)jump) + ", " + jumpIn + ")");
        check(silkOff < 0.05f, "    its silks by their joints");
    };
    auto moves = [&] { std::string t; for (auto& [k, v] : seen) t += k + " " + std::to_string((int)v) + "s "; return t; };

    std::printf("someone by its lake\n");
    const glm::vec3 shore(mid.x + R + 5.0f, (float)GROUND, mid.z);
    w.run(0.1f); check(s.found, "it finds its lake");
    bool ever = false; float lookAt = -1;
    watch(70, [&] { p.position = shore; p.velocity = glm::vec3(0); ever = ever || s.hunting || n->target != 0; if (s.move == Serpent::Move::Watch && s.t > 2) lookAt = std::max(lookAt, glm::dot(c.look, glm::normalize(shore + glm::vec3(0, 11, 0) - c.at[0]))); });
    check(seen.count("watch") && lookAt > 0.9f, "it puts its head out and looks at them (" + moves() + ")");
    check(!ever && hits == 0, "  and does them no harm");
    check(w.sim.encounters().of(n->uuid) == nullptr && n->stateName == "idle", "  no fight on");
    std::printf("swimming with it\n");
    watch(50, [&] { p.position = mid + glm::vec3(60, (float)GROUND - 11, 0); p.velocity = glm::vec3(0); ever = ever || s.hunting; });
    check(!ever && hits == 0, "it swims round them, and does them no harm");
    sound("at peace", 420.0f);

    std::printf("hurt from the shore\n");
    auto strike = [&](float dmg) { combat::HitEvent ev; combat::shotHit(*n, p.uuid, dmg, 0.0f, 0.0f, React::Flinch, 0.0f, c.box(6).c, glm::vec3(1, 0, 0), ev); n->sinceHurt = 0; n->lastHitBy = p.uuid; };
    seen.clear(); worst = jump = 0; bent = 1; gap = 1e9f; sunk = -1e9f; hits = 0;
    int waves = 0, bolts = 0; uint32_t lastG = 0;
    p.position = shore; w.sim.step(DT); strike(30);
    watch(100, [&] {
        p.position = shore; p.velocity = glm::vec3(0); p.grounded = true; n->health = n->maxHealth * 0.8f;
        bolts = std::max(bolts, (int)w.sim.spells().bolts().size());
        for (const auto& g : w.sim.groundEffects()) if (g.id > lastG) { lastG = g.id; if (gGroundEffects.at(g.def)->id == "serpent_wave") waves++; }
    });
    std::string hb; for (auto& [k, v] : by) hb += k + " " + std::to_string(v) + " ";
    check(s.hunting && n->target == p.uuid, "now it's after them");
    check(seen.count("jet") && seen.count("surge") && seen.count("sweep"), "  a jet, a wave, its tail (" + moves() + ")");
    check(bolts > 6 && waves > 1, "  the stream " + std::to_string(bolts) + " drops long, " + std::to_string(waves) + " waves");
    check(hits > 5, "  and they land on someone standing still (" + std::to_string(hits) + " hits, the hardest " + std::to_string((int)most) + "; during " + hb + ")");
    check(!s.ashore && !seen.count("launch"), "  it stays in its lake");
    sound("fighting", 950.0f);

    std::printf("in the water with it, angry\n");
    seen.clear(); worst = jump = 0; bent = 1; gap = 1e9f; sunk = -1e9f; hits = 0; float nearest = 1e9f; bool whirled = false;
    watch(90, [&] {
        n->health = n->maxHealth * 0.4f; n->sinceHurt = 0; n->lastHitBy = p.uuid;
        const ground::Def* G = nullptr; glm::vec3 o(0.0f); float age = 0;
        for (const auto& g : w.sim.groundEffects()) if (gGroundEffects.at(g.def)->id == "serpent_whirl") { G = gGroundEffects.at(g.def); o = g.origin; age = w.sim.groundAge(g); }
        if (!G || age < 0.0f) { p.position = mid + glm::vec3(20, (float)GROUND - 11, 10); p.velocity = glm::vec3(0); }
        else { whirled = true; if (age < 0.1f) p.position = o + glm::vec3(24, -11, 0); if (age > 4.0f) nearest = std::min(nearest, glm::length(glm::vec2(p.position.x - o.x, p.position.z - o.z))); }
        HumanIntent in; in.jumpHeld = true; w.sim.setIntent(p.uuid, in);
    });
    check(seen.count("whirl") && whirled, "it swims round and round under them (" + moves() + ")");
    check(nearest < 12.0f, "  and the whirlpool draws them in, to " + std::to_string((int)nearest) + " from its middle");
    check(seen.count("breach"), "  and it leaps up out of the deep after"); check(hits > 3, "  hurting (" + std::to_string(hits) + ")");
    sound("in its anger", 1000.0f);

    std::printf("a wave, and a whirlpool, got away from\n");
    {
        n->serpent->hunting = false; n->target = 0; n->lastHitBy = 0;
        auto wave = [&](glm::vec3 feet, bool grounded) {
            w.run(3.0f); p.health = hp; const float top = s.middle.y; const glm::vec3 from = feet - glm::vec3(30, 0, 0);
            w.sim.leaveGround("serpent_wave", n->uuid, glm::vec3(from.x, top, from.z), glm::vec3(1, 0, 0));
            for (int i = 0; i < 90; i++) { p.position = feet; p.velocity = glm::vec3(0); p.grounded = grounded; p.swimming = !grounded && feet.y < top; n->lastHitBy = 0; HumanIntent in; in.jumpHeld = true; w.sim.setIntent(p.uuid, in); if (feet.y > top + 3.0f) p.flying = false; w.sim.step(DT); }
            p.ragdoll.reset(); p.hitstun = 0;
            return hp - p.health;
        };
        const float on = wave(shore + glm::vec3(4, 0, 0), true), over = wave(shore + glm::vec3(4, 7, 0), false);
        const float swim = wave(mid + glm::vec3(20, (float)GROUND - 11, 60), false), under = wave(mid + glm::vec3(20, (float)GROUND - 23, 10), false);
        check(on > 5 && swim > 5, "a wave hits whoever stands on the shore (" + std::to_string((int)on) + "), or swims at the top (" + std::to_string((int)swim) + ")");
        check(over == 0 && under == 0, "  but not someone jumping it, or dived under it (" + std::to_string(over) + ", " + std::to_string(under) + ")");
        w.run(2.0f);
        const glm::vec3 o = mid + glm::vec3(20, (float)GROUND, 60); p.position = o + glm::vec3(22, -11, 0); p.velocity = glm::vec3(0);
        w.sim.leaveGround("serpent_whirl", n->uuid, o, glm::vec3(1, 0, 0)); float far = 0;
        for (int i = 0; i < 60 * 5; i++) { HumanIntent in; in.jumpHeld = true; in.sprint = true; in.move = { 1, 0 }; w.sim.setIntent(p.uuid, in); w.sim.step(DT); p.health = hp; far = glm::length(glm::vec2(p.position.x - o.x, p.position.z - o.z)); }
        check(far > 34.0f, "a whirlpool: swimming hard gets you out (" + std::to_string((int)far) + " off)");
    }
    std::printf("left alone again\n");
    n->health = n->maxHealth * 0.5f; n->sinceHurt = 0; n->lastHitBy = p.uuid; p.position = shore; w.run(1.0f);
    const bool on = s.hunting;
    w.wall(4, 40, 40, 40, 70); w.wall(40, 40, 4, 40, 70);              // (somewhere to hide)
    p.position = glm::vec3(20, GROUND, 20); n->lastHitBy = 0;
    watch(45, [&] { p.position = glm::vec3(20, GROUND, 20); });
    check(on && !s.hunting && n->health > n->maxHealth * 0.9f, "gone from its sight a while, it's calm, and it heals (" + std::to_string((int)n->health) + ")");
    p.position = shore; hits = 0; watch(20, [&] { p.position = shore; });
    check(!s.hunting && hits == 0, "  and bears them no grudge");
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
