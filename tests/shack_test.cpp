// The Vertical Slice's fishing shack, its pier and the fisherman (GameSession::placeShack;
// Eddie, 2026-12-08: "design a fishing shack and pier to spawn along the starter lake. Put in
// a fisherman NPC type that opens the trade interface when interacting").
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "game/Trade.h"
#include "game/Palettes.h"
#include <cstdio>
#include <filesystem>
using namespace testworld;
namespace fs = std::filesystem;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    gStructures.load("data/registry/structures.toml");
    gStructures.addDecorTrees(*decor::current());
    gBlueprints.load(); gBuildPalettes.load();
    trade::gTraders.load();
    const char* NAME = "_shack_test";
    std::error_code ec;
    fs::remove_all(std::string("saves/") + NAME, ec);

    std::printf("the fisherman\n");
    {
        const NpcType* t = gNpcTypes.find("fisherman");
        check(t && t->trader == "fishing" && trade::gTraders.find(t->trader), "an NPC type with a trader: talking to him opens the Tackle & Trade menu");
        check(t && t->menuProtected, "  a hit doesn't make him leave the menu");
        const Blueprint* bp = gBlueprints.find("fishing_shack");
        check(bp && bp->front == 2 && !bp->hasTag("village"), "the fishing shack blueprint (not one a village builds)");
    }

    std::printf("on the starter lake\n");
    Simulation sim;
    GameSession session(sim);
    check(session.beginNew(NAME, 7, GameMode::Survival, WorldType::Slice, 0, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false),
          "a Vertical Slice world (seed 7)");
    session.buildGenerator();
    session.attach();
    sim.roaming.enabled = false;
    const auto* sg = dynamic_cast<const SliceGenerator*>(session.gen.get());
    check(sg != nullptr, "  its generator");
    if (!sg) return 1;
    const SliceGenerator::Site* shack = nullptr;
    for (const auto& s : sg->placeSites()) if (s.kind == SliceGenerator::Site::Shack) shack = &s;
    check(shack != nullptr, "  a shack site");
    if (!shack) return 1;
    const glm::vec3 site((float)shack->at.x, (float)shack->at.y, (float)shack->at.z);
    ChunkKeeper keeper(*session.world, session.chunkSource());
    std::vector<glm::vec3> around;
    for (int dz = -2; dz <= 2; dz++) for (int dx = -2; dx <= 2; dx++) around.push_back(site + glm::vec3(dx * 100.0f, 0, dz * 100.0f));
    keeper.loadNow(around);

    const Blueprint* bp = gBlueprints.find("fishing_shack");
    const GameSession::ShackPlan P = session.planShack(*sg, *shack, *bp);
    check(P.shore >= 0 && P.pierLen > P.shore, "  the water " + std::to_string(P.shore) + " voxels out from the door: a pier " + std::to_string(P.pierLen) + " long");
    const size_t npcsBefore = sim.npcs().all().size();
    const size_t structsBefore = session.structs->count();
    session.tickSlice({ site });
    const size_t made = session.structs->count() - structsBefore;
    check(made >= 15, "  the shack and pier built (" + std::to_string(made) + " pieces)");
    Npc* fisher = nullptr;
    for (auto& n : sim.npcs().all()) if (n->typeId == "fisherman") fisher = n.get();
    check(fisher && sim.npcs().all().size() == npcsBefore + 1, "  the fisherman on the pier");

    // the pier: plank floor under the fisherman's feet, the shack's floor level, over the water at its end
    const uint16_t planks = gRegistry.getIDByName("weathered_boards");   // (the pier and shack in the detailed boards since 2026-12-12)
    const glm::ivec2 end = P.door + P.out * (P.pierLen - 3);
    const glm::ivec2 mid = P.door + P.out * (P.pierLen / 2);
    auto at = [&](glm::ivec2 c, int y) { return session.world->typeAtVoxel(c.x, y, c.y); };
    check(at(end, P.floorY - 1) == planks && at(mid, P.floorY - 1) == planks, "  its planks at the shack's floor (" + std::to_string(P.floorY) + "), to its end");
    {
        int y = P.floorY - 2;
        while (y > 0 && (at(end, y) == BLOCK_AIR || at(end, y) == planks)) y--;
        check(at(end, y) == BLOCK_WATER, "  over the water at its end");
    }
    // the door: open air from inside the shack out onto the pier
    check(at(P.door, P.floorY) == BLOCK_AIR && at(P.door, P.floorY + 6) == BLOCK_AIR, "  nothing in the way at the door");
    if (fisher) {
        for (int i = 0; i < 120; i++) { sim.step(1.0f / 60.0f); session.tickWorld(1.0f / 60.0f); }
        const glm::ivec2 f((int)std::floor(fisher->position.x), (int)std::floor(fisher->position.z));
        check(std::fabs(fisher->position.y - (float)P.floorY) < 1.5f && at(f, P.floorY - 1) == planks,
              "  he stands on it (y " + std::to_string(fisher->position.y).substr(0, 5) + ", planks under him)");
    }
    session.tickSlice({ site });
    int fishers = 0;
    for (auto& n : sim.npcs().all()) fishers += n->typeId == "fisherman";
    check(fishers == 1, "  only once");

    std::printf("the bandit tower\n");
    {
        const SliceGenerator::Site* tw = nullptr;
        for (const auto& s : sg->placeSites())
            if (s.kind == SliceGenerator::Site::Landmark && sg->siteStructure(s) == std::string("bandit_tower")) tw = &s;
        check(tw != nullptr, "  landmark " + std::to_string(SliceGenerator::TOWER_LANDMARK) + " is the bandit tower");
        if (tw) {
            using P = GameSession::TowerPlan;
            const glm::vec3 c((float)tw->at.x, (float)tw->at.y, (float)tw->at.z);
            std::vector<glm::vec3> ar;
            for (int dz = -2; dz <= 2; dz++) for (int dx = -2; dx <= 2; dx++) ar.push_back(c + glm::vec3(dx * 100.0f, 0, dz * 100.0f));
            keeper.loadNow(ar);
            const P T = GameSession::towerPlan();
            const GameSession::TowerSite W = GameSession::planTower(*sg, *tw, T.bp);
            const size_t n0 = sim.npcs().all().size(), s0 = session.structs->count();
            session.tickSlice({ c });
            const size_t made = session.structs->count() - s0;
            check(made >= T.bp.parts.size() * 9 / 10, "  built (" + std::to_string(made) + " of " + std::to_string(T.bp.parts.size()) + " pieces)");
            auto at = [&](glm::ivec3 l) { const glm::ivec3 w = GameSession::towerToWorld(W, l); return session.world->typeAtVoxel(w.x, w.y, w.z); };
            // each room: open from floor to ceiling in the middle and by the walls (a double jump with a sword up)
            bool open = true, floors = true;
            for (int st = 0; st < P::STORIES; st++) {
                const int F = P::FOUND + st * P::STORY;
                for (glm::ivec2 xz : { glm::ivec2(36, 36), glm::ivec2(30, 8), glm::ivec2(40, 62) }) {
                    if (at({ xz.x, F - 1, xz.y }) == BLOCK_AIR) { floors = false; std::printf("    no floor: story %d at %d,%d (y %d)\n", st, xz.x, xz.y, F - 1); }
                    for (int y = F; y < F + P::WALL; y++) open &= at({ xz.x, y, xz.y }) == BLOCK_AIR;
                }
            }
            check(floors, "  three floors");
            check(open, "  " + std::to_string(P::WALL) + " voxels (20 ft) of headroom in every room");
            // the stairs: every tread solid, 3 up from the last, open over it to the floor above's gap
            bool treads = true, climb = true;
            for (int st = 0; st < P::STORIES; st++) {
                const int F = P::FOUND + st * P::STORY, x = P::stripX(st) + P::STRIP_W / 2;
                for (int k = 1; k <= P::TREADS; k++) {
                    const int z = P::STRIP_LO + P::STRIP_LEN - 3 * k + 1;
                    treads &= at({ x, F + 3 * k - 1, z }) != BLOCK_AIR;
                    for (int y = F + 3 * k; y < F + 3 * k + 20; y++) climb &= at({ x, y, z }) == BLOCK_AIR;
                }
            }
            check(treads, "  stairs: treads 3 voxels apart (less than a step-up's 5)");
            check(climb, "  room over every tread for a body");
            // the doorway: open to the road
            bool door = true;
            for (int y = P::FOUND; y < P::FOUND + 20; y++) door &= at({ 54, y, P::S - 1 }) == BLOCK_AIR;
            check(door, "  its doorway open");
            int crew = 0, captain = 0;
            for (auto& n : sim.npcs().all()) {
                crew += n->typeId.rfind("bandit", 0) == 0;
                captain += n->typeId == "bandit_captain";
            }
            check(sim.npcs().all().size() - n0 == T.crew.size() && captain == 1, "  its crew of " + std::to_string(T.crew.size()) + ", the captain on the roof");
            if (const Npc* cap = [&]() -> const Npc* { for (auto& n : sim.npcs().all()) if (n->typeId == "bandit_captain") return n.get(); return nullptr; }()) {
                for (int i = 0; i < 120; i++) { sim.step(1.0f / 60.0f); session.tickWorld(1.0f / 60.0f); }
                const int R = W.lo.y + P::FOUND + P::STORIES * P::STORY;
                check(std::fabs(cap->position.y - (float)R) < 1.5f, "  he stands on it (y " + std::to_string((int)cap->position.y) + ", roof " + std::to_string(R) + ")");
            }
            session.tickSlice({ c });
            int again = 0;
            for (auto& n : sim.npcs().all()) again += n->typeId == "bandit_captain";
            check(again == 1, "  only once");
            (void)crew;
        }
    }

    session.close();
    fs::remove_all(std::string("saves/") + NAME, ec);
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
