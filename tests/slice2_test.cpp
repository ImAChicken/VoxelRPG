// Vertical Slice 2 (worldgen/SliceChart2.h, SliceGenerator version 2; Eddie, 2026-12-13: "I think it
// may be worth implementing this now as vertical slice 2. Landmarks from the first map carry over.
// We should have an option to open the world normally or open the glimmer portal which should step
// through seeds and open a portal in the center of the glimmer").
//   the chart      the same world as the browser preview (tools/vertical_slice2_map.html) on the
//                  same seed: its places, lakes, rivers, roads and heights (numbers from the preview,
//                  run in node)
//   the ground     the sea, lakes, rivers, cliffs and biomes as the chart has them
//   the places     the first slice's carried over; the shack by the sea, its pier over it
//   the Glimmer    the Glimmer portal start: the first seed up with a meadow, the gate in it
// Run from the repo root (it reads data/). (Claude, 2026-12-13)
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "game/Trade.h"
#include "game/Palettes.h"
#include "worldgen/SliceChart2.h"
#include <cstdio>
#include <filesystem>
using namespace testworld;
namespace fs = std::filesystem;

namespace {
struct Ref {                    // the preview's own numbers (node: make({...defaults, seed}))
    int seed, start, portal, shack, rare, desolate, trails; double hsum; int road, trail;
    std::vector<std::pair<int, int>> lakes;     // level, area: Lake 1, big, mystery, Lake 2, Lake 3
    std::vector<int> rivers;                    // samples along each
};
const Ref REFS[] = {
    { 7, 200313, 211554, 222806, -1, 130129, 0, 58081659.257, 2586, 0,
      { { 266, 259 }, { 363, 1299 }, { 303, 469 }, { 304, 342 }, { 327, 49 } }, { 71, 91, 78, 75, 43 } },
    { 4, 82593, 71315, 64113, 185078, 60204, 1, 52741229.880, 3012, 133,
      { { 271, 348 }, { 354, 1153 }, { 305, 386 }, { 303, 208 }, { 312, 345 } }, { 79, 89, 64, 52, 72 } },
};
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    gStructures.load("data/registry/structures.toml");
    gStructures.addDecorTrees(*decor::current());
    gBlueprints.load(); gBuildPalettes.load();
    trade::gTraders.load();
    const int G = slice::G;

    std::printf("the chart, as the preview draws it\n");
    for (const Ref& R : REFS) {
        slice2::Params P; P.seed = R.seed; P.parkW = 0;           // (no ATV park: landmark 1 stays where the preview puts it)
        slice2::Build bi;
        const slice::Chart C = slice2::build(P, &bi);
        double hs = 0; for (float h : C.height) hs += h;
        int rd = 0, tr = 0; for (uint8_t r : C.road) rd += r; for (uint8_t t : C.trail) tr += t;
        const std::string s = "seed " + std::to_string(R.seed) + ": ";
        check(C.start == R.start && C.portal == R.portal && C.shack == R.shack, s + "the start, the portal and the fishing shack where the preview has them");
        check(C.rare == R.rare && C.desolate == R.desolate && bi.trails == R.trails, s + "the rare landmark (" + std::to_string(C.rare) + "), the desolate point, the trails");
        check(std::fabs(hs - R.hsum) < 0.05, s + "the ground's heights, summed: " + std::to_string(hs) + " (the preview " + std::to_string(R.hsum) + ")");
        check(rd == R.road && tr == R.trail, s + "the roads' and trails' samples (" + std::to_string(rd) + ", " + std::to_string(tr) + ")");
        bool lakes = C.lakes.size() == R.lakes.size();
        for (size_t i = 0; lakes && i < R.lakes.size(); i++) lakes = (int)C.lakes[i].level == R.lakes[i].first && C.lakes[i].area == R.lakes[i].second;
        check(lakes, s + "the lakes' levels and sizes");
        bool rivers = C.rivers.size() == R.rivers.size();
        for (size_t i = 0; rivers && i < R.rivers.size(); i++) rivers = (int)C.rivers[i].pts.size() == R.rivers[i];
        check(rivers, s + "the rivers");
        check(C.lakes.size() > 2 && C.lakes[1].key == "big" && C.lakes[2].key == "mystery" && C.lakes[0].name == "Lake 1",
              s + "the lakes in the first slice's order (Lake 1, the big lake, the mystery lake)");
    }

    std::printf("the ground\n");
    {
        SliceGenerator g(4, slice::MAP_CHUNKS, 2);
        const slice::Chart& C = g.map();
        check(g.second() && g.seaLevel() == slice2::SEA, "a second-slice generator, the sea at y " + std::to_string(slice2::SEA));
        const glm::ivec3 sp = g.spawnPoint(0, 0);
        const TerrainColumn spc = g.column(sp.x, sp.z);
        check(spc.waterLevel <= spc.ground && spc.ground > slice2::SEA, "the start: dry, above the sea (y " + std::to_string(spc.ground) + ")");
        {
            const TerrainColumn c = g.column(40, 40);
            check(c.waterLevel == slice2::SEA && c.ground < slice2::SEA, "the sea round the island (floor y " + std::to_string(c.ground) + ")");
        }
        int lakesOk = 0, lakesAll = 0;
        for (const slice::Lake& L : C.lakes) {
            if (!L.area) continue;
            lakesAll++;
            for (int k = 0; k < G * G; k++) {
                if (!C.water[(size_t)k] || C.lakeAt(k) != (int)(&L - &C.lakes[0]) || C.shore[(size_t)k]) continue;
                bool deep = true; for (int m : { k - 2, k + 2, k - 2 * G, k + 2 * G }) deep = deep && C.water[(size_t)m];
                if (!deep) continue;
                const glm::vec2 p = slice::Chart::world(k);
                const TerrainColumn c = g.column((int)p.x, (int)p.y);
                if (c.waterLevel == (int)L.level && c.ground < c.waterLevel) lakesOk++;
                break;
            }
        }
        check(lakesOk == lakesAll, "every lake's water at its level (" + std::to_string(lakesOk) + " of " + std::to_string(lakesAll) + ")");
        int riversOk = 0, riversAll = 0; bool flows = true;
        for (const slice::Chart::River& r : C.rivers) {
            for (size_t q = r.pts.size() / 3; q < r.pts.size(); q++) {
                const int k = (int)r.pts[q].y * G + (int)r.pts[q].x;
                if (C.water[(size_t)k] || C.road[(size_t)k] || C.trail[(size_t)k]) continue;
                riversAll++;
                const glm::vec2 p = slice::Chart::world(r.pts[q]);
                const TerrainColumn c = g.column((int)p.x, (int)p.y);
                if (c.waterLevel > c.ground && std::abs(c.waterLevel - (int)r.lv[q]) <= 3) riversOk++;
                flows = flows && glm::length(g.flowAt((int)p.x, (int)p.y)) > 0.1f;
                break;
            }
        }
        check(riversAll > 0 && riversOk == riversAll, "the rivers cut in, their water at the chart's (" + std::to_string(riversOk) + " of " + std::to_string(riversAll) + ")");
        check(flows, "  running downstream (flowAt)");
        int cliffs = 0, rock = 0;
        for (int k = 0; k < G * G && cliffs < 40; k += 7) {
            if (!C.cliff[(size_t)k]) continue;
            cliffs++;
            const glm::vec2 p = slice::Chart::world(k);
            const TerrainColumn c = g.column((int)p.x, (int)p.y);
            rock += c.top == BLOCK_STONE || c.top == gRegistry.getIDByName("lichen_stone") || c.top == BLOCK_SAND || c.waterLevel > c.ground;
        }
        check(cliffs > 0 && rock * 10 >= cliffs * 8, "the cliffs bare rock (" + std::to_string(rock) + " of " + std::to_string(cliffs) + ")");
        int same = 0, tried = 0;
        for (size_t c = 0; c < C.sites.size(); c += 9) {
            const glm::vec2 s = C.sites[c];
            const int k = C.sampleOf((int)s.x, (int)s.y);
            if (C.cellOf[(size_t)k] != (int)c || C.water[(size_t)k] || C.gap[(size_t)k] < 96.0f) continue;
            tried++;
            same += g.biomeAt((int)s.x, (int)s.y) == C.biome[c];
        }
        check(tried > 20 && same == tried, "each section's biome the chart's (" + std::to_string(same) + " of " + std::to_string(tried) + ")");
        check(C.biome[(size_t)C.cellOf[(size_t)C.rare]] == island::Glimmer, "the rare landmark's section the Glimmer meadow");
        {
            const glm::vec2 sea = slice::Chart::world(40 / slice::SAMPLE * G + 1);
            check(g.waterKindAt(sea.x, sea.y) == "sea" && g.lakeKeyAt(sea.x, sea.y).empty(), "fishing: the sea is the sea");
            const glm::vec2 lk = slice::Chart::world(glm::vec2(C.lakes[1].cx, C.lakes[1].cy));
            check(g.waterKindAt(lk.x, lk.y) == "lake" && g.lakeKeyAt(lk.x, lk.y) == "big", "  the big lake its own fish");
        }
    }

    std::printf("the places carry over\n");
    {
        const char* NAME = "_slice2_test";
        std::error_code ec;
        fs::remove_all(std::string("saves/") + NAME, ec);
        Simulation sim;
        GameSession session(sim);
        check(session.beginNew(NAME, 4, GameMode::Survival, WorldType::Slice2, 0, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false),
              "a Vertical Slice 2 world (seed 4)");
        session.buildGenerator();
        session.attach();
        sim.roaming.enabled = false;
        const auto* sg = dynamic_cast<const SliceGenerator*>(session.gen.get());
        check(sg && sg->second(), "  its generator");
        if (!sg) return 1;
        int fires = 0, landmarks = 0, shacks = 0; bool tower = false;
        const SliceGenerator::Site* shack = nullptr;
        for (const auto& s : sg->placeSites()) {
            fires += s.kind == SliceGenerator::Site::Bonfire;
            landmarks += s.kind == SliceGenerator::Site::Landmark;
            if (s.kind == SliceGenerator::Site::Shack) { shacks++; shack = &s; }
            tower = tower || std::string(SliceGenerator::siteStructure(s)) == "bandit_tower";
        }
        const slice::Chart& C = sg->map();
        check(fires == (int)C.fires.size() && fires >= 5, "  a bonfire at the start and by each lake (" + std::to_string(fires) + ")");
        check(shacks == 1 && tower, "  the fishing shack and the bandit tower");
        check(C.park.on && landmarks == (int)C.landmarks.size(), "  the ATV park at landmark 1, posts at the rest, and the rare landmark (" + std::to_string(landmarks) + " placed)");
        if (shack) {
            const glm::vec3 site((float)shack->at.x, (float)shack->at.y, (float)shack->at.z);
            ChunkKeeper keeper(*session.world, session.chunkSource());
            std::vector<glm::vec3> around;
            for (int dz = -2; dz <= 2; dz++) for (int dx = -2; dx <= 2; dx++) around.push_back(site + glm::vec3(dx * 100.0f, 0, dz * 100.0f));
            keeper.loadNow(around);
            const GameSession::ShackPlan P = session.planShack(*sg, *shack, *gBlueprints.find("fishing_shack"));
            check(P.shore > 0 && P.pierLen > P.shore, "  the shack by the sea, facing it: the water " + std::to_string(P.shore) + " voxels from its door, a pier " + std::to_string(P.pierLen) + " long");
            check(P.floorY > slice2::SEA + 2, "  on the beach, its floor above the sea (y " + std::to_string(P.floorY) + ")");
            const size_t s0 = session.structs->count();
            session.tickSlice({ site });
            int fishers = 0;
            for (auto& n : sim.npcs().all()) fishers += n->typeId == "fisherman";
            check(fishers == 1 && session.structs->count() - s0 >= 15, "  built whole (" + std::to_string(session.structs->count() - s0) + " pieces), the fisherman on his pier");
        }
        session.close();
        fs::remove_all(std::string("saves/") + NAME, ec);
    }

    std::printf("the Glimmer portal\n");
    {
        const char* NAME = "_slice2_glimmer_test";
        std::error_code ec;
        fs::remove_all(std::string("saves/") + NAME, ec);
        const int want = slice2::glimmerSeed(1);
        check(want >= 1, "the first seed up from 1 with a Glimmer meadow: " + std::to_string(want));
        Simulation sim;
        GameSession session(sim);
        check(session.beginNew(NAME, 1, GameMode::Survival, WorldType::Slice2Glimmer, 0, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false),
              "a Glimmer portal world from seed 1");
        check((int)session.info.getSeed() == want, "  saved with that seed (" + std::to_string(session.info.getSeed()) + ")");
        session.buildGenerator();
        const auto* sg = dynamic_cast<const SliceGenerator*>(session.gen.get());
        check(sg && sg->glimmerStart(), "  arriving by the Glimmer portal");
        if (sg) {
            const slice::Chart& C = sg->map();
            glm::ivec3 gate; int axis = 0;
            check(sg->gateSite(gate, axis) && C.glimmer >= 0 && glm::length(glm::vec2((float)gate.x, (float)gate.z) - slice::Chart::world(C.glimmer)) < 1.0f,
                  "  the gate home in the meadow's middle");
            check(sg->biomeAt(gate.x, gate.z) == island::Glimmer, "  in the Glimmer meadow");
            const glm::ivec3 sp = sg->spawnPoint(0, 0);
            check(glm::length(glm::vec2((float)(sp.x - gate.x), (float)(sp.z - gate.z))) < 16.0f && std::abs(sp.y - gate.y) < 4,
                  "  you arrive by it (" + std::to_string(sp.x) + ", " + std::to_string(sp.y) + ", " + std::to_string(sp.z) + ")");
            check(worldTypeFromKey(worldTypeKey(WorldType::Slice2Glimmer)) == WorldType::Slice2Glimmer && worldTypeFromKey("slice2") == WorldType::Slice2,
                  "  saved as 'slice2_glimmer' ('slice2' at the beach)");
        }
        int blooms = 0;
        for (const auto& d : decor::current()->defs) blooms += (d.name == "glimmer_bloom" || d.name == "glimmer_bell");
        check(blooms == 2 && gRegistry.get(gRegistry.getIDByName("glimmer_bloom")).glows(), "its glowing flowers (decorations.toml glimmer_bloom, glimmer_bell)");
        session.close();
        fs::remove_all(std::string("saves/") + NAME, ec);
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
