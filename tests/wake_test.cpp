// Where a character is when the game opens on them (game/Wake.h; Eddie, 2026-12-23: "the last characters last opened world
// should be opened behind the start menu. Either sitting at the last bonfire in that world, or the first bonfire if they have
// never accessed one ... Saving in corrupted instances without a bonfire should send them back to the previous worlds bonfire").
//   which world: the one they were in if it's open and has a bonfire, else the one it was opened from, up to the main one
//   the fire: every world the game puts them in has a first one, it's really built there, and there's a place to sit by it
//   what's remembered: a fire for each world, the world last opened, a home island made before its owner had a name
// Run from the repo root. (Claude, 2026-12-23)
#include "TestWorld.h"
#include "game/Characters.h"
#include "game/Palettes.h"
#include "game/Trade.h"
#include "game/Wake.h"
#include "server/ChunkKeeper.h"
#include "server/GameSession.h"
#include "world/Realm.h"
#include <cstdio>
#include <filesystem>
#include <sstream>
using namespace testworld;
namespace fs = std::filesystem;

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    gStructures.load("data/registry/structures.toml"); gStructures.addDecorTrees(*decor::current());
    gBlueprints.load(); gBuildPalettes.load(); trade::gTraders.load(); realm::gDungeonKinds.load();
    std::error_code ec;

    std::printf("a fire for each world\n");
    {
        respawn::Points p;
        p.restedAt({ "home-A", { 1, 2, 3 }, "Bonfire", false });
        p.restedAt({ "home-A/instances/vertical slice", { 4, 5, 6 }, "Bonfire", false });
        p.restedAt({ "home-A", { 7, 8, 9 }, "Bonfire", false });
        check(p.fires.size() == 2 && p.fireIn("home-A") && p.fireIn("home-A")->pos.x == 7 && p.bonfire.world == "home-A" && !p.fireIn("elsewhere"), "the last one in each, and the last of all");
        std::ostringstream o; p.write(o);
        respawn::Points q; characters::readLines(o.str(), [&](const std::string& k, const std::string& v) { check(q.read(k, v) && characters::placeKey(k), "  " + k + " read back, kept with the world"); });
        check(q.fires.size() == 2 && q.fireIn("home-A/instances/vertical slice") && q.fireIn("home-A/instances/vertical slice")->pos.y == 5, "  as they were");
        for (int i = 0; i < 40; i++) p.restedAt({ "w" + std::to_string(i), { 0, 0, 0 }, "", false });
        check(p.fires.size() == respawn::Points::FIRES && p.fireIn("w39") && !p.fireIn("home-A"), "  the oldest forgotten first");
        respawn::Points old; old.read("respawn_bonfire", "1 2 3 home-B");
        check(old.fireIn("home-B") != nullptr, "  a save from before it: its one bonfire counts");
    }
    std::printf("which world\n");
    {
        realm::Realm r; r.main = "home-A";
        auto add = [&](const char* id, const char* kind, const char* parent, float left) { realm::Instance i; i.id = id; i.kind = kind; i.parent = parent; i.left = left; r.instances.push_back(i); };
        add("slice", "vertical_slice_3", "", 1000); add("pocket", "corrupted_pocket", "slice", 1000); add("crypt", "crypt", "", 1000); add("isle", "caribbean", "", 1000); add("gone", "vertical_slice", "", 0);
        respawn::Points none;
        auto in = [&](const char* id, const respawn::Points& p, bool away = true) { r.here = id; return wake::worldFor(r, p, away); };
        check(in("slice", none) == "slice" && in("isle", none) == "isle", "the slice, the Caribbean: they're there still");
        check(in("pocket", none) == "slice", "a corrupted pocket: the world it was opened from");
        check(in("crypt", none) == "" , "a crypt has no bonfire: home");
        respawn::Points c; c.restedAt({ "home-A/instances/crypt", { 1, 1, 1 }, "", false });
        check(in("crypt", c) == "crypt", "  unless they've rested in it");
        check(in("gone", none) == "" && in("nowhere", none) == "" && in("slice", none, false) == "", "a world that's closed or gone, or left by its gate: home");
    }
    std::printf("the first bonfire, and a seat by it\n");
    for (WorldType t : { WorldType::Starter, WorldType::Caribbean, WorldType::Slice3, WorldType::Slice, WorldType::Slice2, WorldType::Valley, WorldType::Flat }) {
        const std::string N = "_wake_test"; fs::remove_all("saves/" + N, ec);
        GameSession g;
        g.beginNew(N, 5, GameMode::Survival, t, t == WorldType::Flat ? 32 : worldSizeFor(t, 0), -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false);
        g.info.setRoamingSpawns(false); g.buildGenerator(); g.attach();
        glm::vec3 fire(0.0f);
        const bool has = wake::firstFire(g, fire); const std::string what = worldTypeKey(t);
        if (t == WorldType::Flat) { check(!has && !wake::hasFires(t), "  flat: none"); g.close(); continue; }
        check(has && wake::hasFires(t), "  " + what + ": it has one");
        if (!has) { g.close(); continue; }
        ChunkKeeper keeper(*g.world, g.chunkSource());
        const glm::vec3 sp = glm::vec3(g.gen->spawnPoint(g.world->sizeX(), g.world->sizeZ()));
        keeper.loadNow({ fire, fire + glm::vec3(60, 0, 60), fire - glm::vec3(60, 0, 60) });
        for (int i = 0; i < 20; i++) { g.tickStarter(); g.tickValley({ fire }); g.tickSky({ fire }, nullptr); }
        glm::vec3 real(0.0f), seat(0.0f);
        check(wake::fireNear(g, fire, 24.0f, real), "    it's built there (" + std::to_string((int)glm::length(glm::vec2(sp.x - fire.x, sp.z - fire.z))) + " from the spawn)");
        const bool ok = wake::seat(g, real, sp, seat);
        const float d = glm::length(glm::vec2(seat.x - real.x, seat.z - real.z));
        const int x = (int)std::floor(seat.x), y = (int)seat.y, z = (int)std::floor(seat.z);
        check(ok && d > 6.0f && d < 14.0f && std::fabs(seat.y - real.y) < 6.0f && gRegistry.get(g.world->typeAtVoxel(x, y - 1, z)).isSolid() && !gRegistry.get(g.world->typeAtVoxel(x, y, z)).isSolid(),
              "    a seat on the ground beside it, " + std::to_string((int)d) + " off");
        int fires = 0; const uint16_t type = gStructures.find("bonfire");
        for (int i = 0; i < 5; i++) g.tickStarter();
        g.structs->forEachInstance([&](const StructureInstance& si) { fires += si.type == type && glm::length(glm::vec3(si.origin) - real) < 40.0f; });
        check(fires == 1, "    only one");
        keeper.stop(); g.close();
        fs::remove_all("saves/" + N, ec);
    }
    std::printf("what's kept with a character\n");
    {
        const char *root = characters::ROOT, *last = characters::LAST, *worlds = characters::WORLDS;
        characters::WORLDS = "saves/_wake_test_worlds/"; fs::remove_all(characters::WORLDS, ec);     // (never the real ones)
        characters::ROOT = "saves/_wake_test_chars"; characters::LAST = "saves/_wake_test_last.txt"; fs::remove_all(characters::ROOT, ec);
        const std::string fresh = characters::freshHome();
        check(fresh == "home-fresh-1" && characters::freshHome() == fresh, "an island for nobody yet, the same one till it's somebody's");
        characters::create("Ann", "", "starter"); characters::create("Bo", "", "starter"); characters::setHome("Bo", fresh);
        check(characters::homeWorld("Ann") == "home-Ann" && characters::homeWorld("Bo") == fresh && characters::freshHome() == "home-fresh-2", "  theirs once they're named; the next is another");
        check(characters::lastWorld("Ann").world == "home-Ann" && !characters::lastWorld("Ann").dev, "the world last in: home to start with");
        characters::setLastWorld("Ann", "My World", false); check(characters::lastWorld("Ann").world == "My World", "  then the one they were in");
        characters::setLastWorld("Ann", "stage", true); check(characters::lastWorld("Ann").world == "stage" && characters::lastWorld("Ann").dev, "  a dev world too");
        characters::setLastWorld("Nobody", "x", false); check(!fs::exists(characters::folder("Nobody"), ec), "  nothing made for nobody");
        check(!characters::nameTrouble("bo").empty(), "a name's taken whatever its island's called");
        fs::create_directories(characters::WORLDS + fresh, ec); characters::setHome("Bo", fresh); characters::remove("Bo");
        check(characters::freshHome() != fresh, "deleted: their island's still never given to somebody new"); fs::remove_all(characters::WORLDS, ec);
        fs::remove_all(characters::ROOT, ec); characters::ROOT = root; characters::LAST = last; characters::WORLDS = worlds;
    }
    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
