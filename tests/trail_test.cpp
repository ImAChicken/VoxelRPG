// The enemies along the Vertical Slices' trails (world/TrailSpawns.h, trail_spawns.toml,
// GameSession::tickTrails). Eddie, 2026-12-20: "Instead of roaming enemies, I want to place
// spawns along the trail. We should be able to tweak spawns per trail as we go forward."
//   the names    every trail its own, its spots on it
//   the file     its spawns name real trails and NPCs, on dry ground, off the landmarks; adding
//                and removing one leaves the rest of it as it was
//   the world    a group comes as you come near, once; beaten, it stays away while you're there
//                and comes back later; changed in the file, it's swapped; kept over a save
// Run from the repo root. `trail_test list` prints every trail and what's beside it.
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "game/Trade.h"
#include "game/Palettes.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
using namespace testworld;
namespace fs = std::filesystem;
using Site = SliceGenerator::Site;

static std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf();
    std::string t = s.str(), o; for (char c : t) if (c != '\r') o += c;
    return o;
}

int main(int argc, char** argv) {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    gStructures.load("data/registry/structures.toml");
    gStructures.addDecorTrees(*decor::current());
    gBlueprints.load(); gBuildPalettes.load();
    trade::gTraders.load();
    trails::Table T;
    const bool read = T.load();
    check(read && !T.spawns.empty(), "trail_spawns.toml loads (" + std::to_string(T.spawns.size()) + " spawns)");
    const bool list = argc > 1 && std::string(argv[1]) == "list";

    // the two slices as their portals open them (portals.toml)
    for (auto [v, seed] : { std::pair<int, int>{ 1, 7 }, { 2, 4 } }) {
        const std::string world = v == 1 ? "slice" : "slice2";
        std::printf("%s\n", world.c_str());
        SliceGenerator g((uint64_t)seed, SliceGenerator::SIZE_CHUNKS, v);
        const auto all = trails::of(g.map());
        std::set<std::string> ids; for (const auto& t : all) ids.insert(t.id);
        check(ids.size() == all.size() && all.size() == g.map().roads.size(), "  every trail has a name of its own (" + std::to_string(all.size()) + ")");
        bool back = true;
        for (const auto& t : all) for (float s : { 0.1f, 0.35f, 0.8f }) {
            glm::vec2 way; const glm::vec2 p = t.at(s, &way) + glm::vec2(-0.0f, 0.0f);
            float sh = 0, sd = 0; const float d = t.nearest(p, sh, sd);
            back = back && d < 0.5f && (t.id.find("ring") != std::string::npos || std::fabs(sh - s) < 0.02f);
        }
        check(back, "  a place along one is found again from where it is");
        const auto placed = trails::resolve(T, all, world);
        std::string wrong;
        for (const auto& s : T.spawns) {
            const bool here = !s.worlds.empty() && s.worlds[0] == world;
            if (here && s.trail != "*" && !ids.count(s.trail)) wrong += " " + s.trail;
            for (auto& [id, n] : s.npcs) if (!gNpcTypes.find(id)) wrong += " " + id;
        }
        check(wrong.empty(), "  the file names only trails and NPCs there are" + wrong);
        std::set<std::string> covered, keys; int wolves = 0, others = 0; std::string bad;
        for (const auto& p : placed) {
            keys.insert(p.key); covered.insert(p.key.substr(0, p.key.find('@')));
            for (auto& [id, n] : p.spawn->npcs) (id.compare(0, 4, "wolf") == 0 ? wolves : others) += id == "viper_swarm" ? 1 : n;      // (a viper swarm's one enemy, of twenty)
            const TerrainColumn c = g.column((int)p.pos.x, (int)p.pos.y);
            if (c.waterLevel > c.ground) bad += " " + p.key + " (wet)";
            for (const Site& st : g.placeSites()) {
                const float d = glm::length(p.pos - glm::vec2(st.at.x, st.at.z));
                if (d < (float)st.r + 60.0f) bad += " " + p.key + " (" + SliceGenerator::siteStructure(st) + std::to_string(st.index) + ", " + std::to_string((int)d) + ")";
            }
        }
        check(keys.size() == placed.size(), "  " + std::to_string(placed.size()) + " groups on " + std::to_string(covered.size()) + " trails, " + std::to_string(wolves) + " wolves, " + std::to_string(others) + " others");
        check(bad.empty(), "  on dry ground, none on top of a bonfire or a landmark" + bad);
        check(wolves > others * 4, "  wolves are the main enemy");
        if (list) for (const auto& t : all) {
            std::printf("    %-16s %6.0f vox", t.id.c_str(), t.length);
            for (const Site& s : g.placeSites()) { float sh = 0, sd = 0; const float d = t.nearest({ (float)s.at.x, (float)s.at.z }, sh, sd); if (d < 220) std::printf("  [%s %d: %.2f, %.0f off]", SliceGenerator::siteStructure(s), s.index, sh, d); }
            std::printf("\n");
        }
    }

    std::printf("adding and removing (the trail command)\n");
    {
        const std::string F = "trail_spawns_test.toml";
        const std::string was = slurp(trails::Table::PATH);
        { std::ofstream o(F, std::ios::binary); o << was; }
        trails::Table E; E.load(F);
        const size_t n = E.spawns.size();
        trails::Spawn s; s.worlds = { "slice" }; s.trail = "lake2-big"; s.at = 0.4567f; s.side = -14.0f; s.npcs = { { "wolf", 3 }, { "wolf_blade", 1 } };
        check(E.add(s, F) && E.spawns.size() == n + 1, "  one more");
        const trails::Spawn& q = E.spawns.back();
        check(q.trail == "lake2-big" && std::fabs(q.at - 0.457f) < 0.001f && q.side == -14.0f && q.npcs.size() == 2, "    as it was given");
        check(slurp(F).compare(0, was.size() - 1, was, 0, was.size() - 1) == 0, "    the rest of the file untouched, comments too");
        check(E.remove(E.spawns.size() - 1, F) && E.spawns.size() == n, "  and out again");
        const std::string third = E.spawns[2].trail; const float at3 = E.spawns[2].at;
        check(E.remove(1, F) && E.spawns.size() == n - 1 && E.spawns[1].trail == third && E.spawns[1].at == at3 && slurp(F).find("# side ") != std::string::npos, "  one from the middle: only that one");
        std::error_code ec; fs::remove(F, ec);
    }

    std::printf("in the world\n");
    {
        const std::string NAME = "_trail_test";
        std::error_code ec; fs::remove_all("saves/" + NAME, ec);
        // a table of its own: one group, and a quiet rest
        auto& G = trails::gTable;
        G.spawns.clear(); G.loaded = true; G.revision++;
        trails::Spawn s; s.trail = "starter-lake2"; s.at = 0.4f; s.npcs = { { "wolf", 2 }, { "wolf_blade", 1 } }; s.respawn = 30.0f;
        G.spawns.push_back(s);
        auto wolves = [](Simulation& sim) { int n = 0; for (auto& k : sim.npcs().all()) n += k->typeId.compare(0, 4, "wolf") == 0 && !k->dead(); return n; };
        glm::vec3 c(0.0f), off(0.0f);
        auto load = [&](ChunkKeeper& keeper) { keeper.loadNow({ c, c + glm::vec3(60, 0, 60), c - glm::vec3(60, 0, 60) }); };
        auto run = [&](GameSession& g, glm::vec3 at, float secs) {
            Player& p = *g.sim.players()[0];
            for (float t = 0; t < secs; t += DT) { p.position = at; p.velocity = glm::vec3(0); p.health = p.maxHealth; g.sim.step(DT); g.tickSlice({ at }); }
        };
        {
            GameSession g;
            check(g.beginNew(NAME, 7, GameMode::Survival, WorldType::Slice, 0, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false), "  a slice");
            g.buildGenerator(); g.attach(); g.sim.roaming.enabled = false;
            const auto* sg = dynamic_cast<const SliceGenerator*>(g.gen.get());
            const auto placed = trails::resolve(G, trails::of(sg->map()), "slice");
            check(placed.size() == 1, "  one group in it");
            if (placed.size() != 1) return 1;
            c = glm::vec3(placed[0].pos.x, (float)sg->getSurfaceY((int)placed[0].pos.x, (int)placed[0].pos.y), placed[0].pos.y);
            off = c + glm::vec3(0, 60, 260);                       // (in reach of the group, out of sight and hearing: up in the air)
            ChunkKeeper keeper(*g.world, g.chunkSource());
            load(keeper);
            g.sim.addPlayer();
            run(g, c + glm::vec3(0, 60, 500), 1.0f);
            check(wolves(g.sim) == 0, "  nobody while you're far");
            run(g, off, 2.0f);
            check(wolves(g.sim) == 3, "  they're there as you come near (" + std::to_string(wolves(g.sim)) + " of 3)");
            float apart = 1e9f; bool ground = true;
            for (auto& a : g.sim.npcs().all()) {
                ground = ground && std::fabs(a->position.y - (float)sg->getSurfaceY((int)a->position.x, (int)a->position.z)) < 3.0f;
                for (auto& b : g.sim.npcs().all()) if (a != b) apart = std::min(apart, glm::length(a->position - b->position));
            }
            check(apart > 4.0f && ground, "    on the ground, apart");
            run(g, off, 5.0f);
            check(wolves(g.sim) == 3, "    once");
            // changed while the world runs: swapped
            G.spawns[0].npcs = { { "wolf", 1 } }; G.revision++;
            run(g, off, 1.5f);
            check(wolves(g.sim) == 1, "  changed in the file: the new group in place of the old (" + std::to_string(wolves(g.sim)) + ")");
            for (auto& k : g.sim.npcs().all()) k->health = 0.0f;
            run(g, off - glm::vec3(0, 0, 120), 33.0f);
            check(wolves(g.sim) == 0, "  beaten: not back while you're near, its time up or not");
            g.save(true);
        }
        {
            GameSession g;
            check(g.begin(NAME, false), "  saved and opened again");
            g.buildGenerator(); g.attach(); g.sim.roaming.enabled = false;
            ChunkKeeper keeper(*g.world, g.chunkSource());
            load(keeper);
            g.sim.addPlayer();
            run(g, off - glm::vec3(0, 0, 120), 2.0f);
            check(wolves(g.sim) == 0, "    still beaten");
            run(g, off, 2.0f);
            check(wolves(g.sim) == 1, "    back once you've gone off and come near again");
            g.save(true);
        }
        {
            GameSession g;
            g.begin(NAME, false); g.buildGenerator(); g.attach(); g.sim.roaming.enabled = false;
            ChunkKeeper keeper(*g.world, g.chunkSource());
            load(keeper);
            g.sim.addPlayer();
            run(g, off, 2.0f);
            check(wolves(g.sim) == 1, "    saved alive: the same one, not a second");
            G.spawns.clear(); G.revision++;
            run(g, off, 1.5f);
            check(wolves(g.sim) == 0, "  taken out of the file: gone");
        }
        fs::remove_all("saves/" + NAME, ec);
    }
    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
