// The Mushroom King's clearing in the Vertical Slices (SliceGenerator::kingSpot,
// GameSession::placeClearing / tickKing) and what he leaves (npcs.toml `prize`,
// Simulation::prizes). Eddie, 2026-12-20: "yeah build the clearing with the mushroom king".
// Run from the repo root.
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "game/Trade.h"
#include "game/Palettes.h"
#include <cstdio>
#include <filesystem>
using namespace testworld;
namespace fs = std::filesystem;
using Site = SliceGenerator::Site;

static const Site* kingSite(const SliceGenerator& g) {
    for (const Site& s : g.placeSites()) if (SliceGenerator::isKing(s)) return &s;
    return nullptr;
}

// The ground it stands on: dry, level, off the road, its edge not a cliff
static void groundAt(const SliceGenerator& g, const Site& s, const std::string& name) {
    int wet = 0, uneven = 0, n = 0, step = 0;
    for (int dz = -60; dz <= 60; dz += 4) for (int dx = -60; dx <= 60; dx += 4) {
        if (dx * dx + dz * dz > 60 * 60) continue;
        const TerrainColumn c = g.column(s.at.x + dx, s.at.z + dz);
        n++; wet += c.waterLevel > c.ground; uneven += std::abs(c.ground - s.at.y) > 1;
    }
    for (int k = 0; k < 64; k++) {                            // out over the edge: never a wall
        const float a = 6.2831853f * (float)k / 64.0f;
        int last = -1;
        for (float r = 56.0f; r < 92.0f; r += 1.0f) {
            const int y = g.column(s.at.x + (int)(std::cos(a) * r), s.at.z + (int)(std::sin(a) * r)).ground;
            if (last >= 0) step = std::max(step, std::abs(y - last));
            last = y;
        }
    }
    check(wet == 0 && uneven * 50 <= n, name + ": dry and level (" + std::to_string(uneven) + " of " + std::to_string(n) + " uneven, " + std::to_string(wet) +
          " wet; steepest step at its edge " + std::to_string(step) + ")");
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    gStructures.load("data/registry/structures.toml");
    gStructures.addDecorTrees(*decor::current());
    gBlueprints.load(); gBuildPalettes.load();
    trade::gTraders.load();
    std::error_code ec;

    std::printf("where it goes\n");
    for (int v : { 1, 2 }) {
        int have = 0, all = 0;
        for (uint64_t seed : { 1, 2, 3, 4, 7 }) {
            SliceGenerator g(seed, SliceGenerator::SIZE_CHUNKS, v);
            const Site* s = kingSite(g);
            all++;
            if (!s) { std::printf("    slice %d seed %d: no landmark 4 of its own\n", v, (int)seed); continue; }
            have++;
            groundAt(g, *s, "  slice " + std::to_string(v) + " seed " + std::to_string(seed));
        }
        check(have * 2 > all, "  most maps have it (" + std::to_string(have) + " of " + std::to_string(all) + ")");
    }

    for (WorldType type : { WorldType::Slice, WorldType::Slice2 }) {
        const std::string NAME = type == WorldType::Slice ? "_king_test" : "_king_test2";
        std::printf("%s\n", type == WorldType::Slice ? "the first slice" : "the second");
        fs::remove_all("saves/" + NAME, ec);
        glm::vec3 c(0.0f);
        uint64_t id = 0;
        const uint16_t PRIZE = gItems.find("book_call_mushnubs");
        auto treasure = [&](GameSession& s) { int n = 0; for (const auto& d : s.wood->itemDrops()) n += d.item == PRIZE; return n; };
        auto kings = [](Simulation& sim) { int n = 0; for (auto& k : sim.npcs().all()) n += k->typeId == "mushroom_king" && !k->dead(); return n; };
        auto load = [&](GameSession& s, ChunkKeeper& keeper) {
            std::vector<glm::vec3> ar;
            for (int dz = -2; dz <= 2; dz++) for (int dx = -2; dx <= 2; dx++) ar.push_back(c + glm::vec3(dx * 100.0f, 0, dz * 100.0f));
            keeper.loadNow(ar); (void)s;
        };
        {
            GameSession s;
            check(s.beginNew(NAME, 7, GameMode::Survival, type, 0, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false), "  a world (seed 7)");
            s.buildGenerator(); s.attach(); s.sim.roaming.enabled = false;
            const auto* sg = dynamic_cast<const SliceGenerator*>(s.gen.get());
            const Site* st = sg ? kingSite(*sg) : nullptr;
            if (!st) { check(false, "  with a clearing"); continue; }
            c = glm::vec3((float)st->at.x, (float)st->at.y, (float)st->at.z);
            ChunkKeeper keeper(*s.world, s.chunkSource());
            load(s, keeper);
            s.tickSlice({ c }); s.tickSlice({ c });
            check(kings(s.sim) == 1, "  the King stands in it, once");
            id = s.sky.kingId;
            // the ring: caps up over the edge all round but the way in; the middle clear
            const uint16_t STEM = gRegistry.getIDByName("shroom_stem"), B = gRegistry.getIDByName("glowcap_blue"), G = gRegistry.getIDByName("glowcap_green");
            int capped = 0, gateCaps = 0, middle = 0;
            const glm::vec2 gate = sg->kingGate(*st);
            for (int k = 0; k < 48; k++) {
                const float a = 6.2831853f * (float)k / 48.0f;
                const glm::vec2 d(std::cos(a), std::sin(a));
                bool any = false;
                for (int r = st->r; r < st->r + 20; r += 2) for (int y = 4; y < 50; y += 2) {
                    const uint16_t v = s.world->typeAtVoxel(st->at.x + (int)(d.x * r), st->at.y + y, st->at.z + (int)(d.y * r));
                    any = any || v == STEM || v == B || v == G;
                }
                if (glm::dot(d, gate) > 0.97f) gateCaps += any; else capped += any;
                for (int r = 2; r < st->r - 12; r += 4) for (int y = 2; y < 30; y += 4)
                    middle += s.world->typeAtVoxel(st->at.x + (int)(d.x * r), st->at.y + y, st->at.z + (int)(d.y * r)) != BLOCK_AIR;
            }
            check(capped >= 32 && gateCaps == 0, "  giant mushrooms all round (" + std::to_string(capped) + " of 48 ways), none across the way in (" + std::to_string(gateCaps) + ")");
            check(middle == 0, "  and nothing in the way inside");
            // it wakes when you walk in, not from the road
            Npc* k = s.sim.npcs().find(id);
            Player& p = s.sim.addPlayer();
            auto stand = [&](float r) {
                const glm::vec2 q = glm::vec2(c.x, c.z) + gate * r;
                p.position = glm::vec3(q.x, (float)s.gen->getSurfaceY((int)q.x, (int)q.y), q.y); p.velocity = glm::vec3(0);
            };
            stand((float)st->r + 40.0f);
            for (int i = 0; i < 180; i++) { s.sim.step(DT); p.health = p.maxHealth; }
            const bool slept = k && k->stateName == "idle";
            stand(40.0f);
            bool woke = false;
            for (int i = 0; i < 240 && !woke; i++) { s.sim.step(DT); p.health = p.maxHealth; woke = k && k->stateName == "combat" && k->swing >= 0; }
            check(slept && woke, std::string("  he minds his own business out by the road") + (slept ? "" : " (he doesn't!)") + ", and opens with a roar when you walk in");
            // down: the prize, once; and it's there after a save
            if (k) k->health = 0.0f;
            stand((float)st->r + 40.0f);
            for (int i = 0; i < 120; i++) { s.sim.step(DT); s.tickSlice({ c }); }
            int kind = 0; for (const auto& d : s.wood->itemDrops()) kind += d.item == PRIZE && d.kind == drops::gDropKinds.find("treasure");
            check(treasure(s) == 1 && kind == 1, "  beaten, he leaves his prize floating, once (" + std::to_string(treasure(s)) + ")");
            check(s.sky.kingDown && kings(s.sim) == 0, "  and no new one comes");
            s.save(true);
        }
        {
            GameSession s;
            check(s.begin(NAME, false), "  opened again");
            s.buildGenerator(); s.attach(); s.sim.roaming.enabled = false;
            ChunkKeeper keeper(*s.world, s.chunkSource());
            load(s, keeper);
            for (int i = 0; i < 5; i++) { s.sim.step(DT); s.tickSlice({ c }); }
            check(s.sky.kingDown && kings(s.sim) == 0 && treasure(s) == 1, "  he's still dead, his prize still there");
        }
        fs::remove_all("saves/" + NAME, ec);
    }
    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
