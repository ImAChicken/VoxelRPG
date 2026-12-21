// Headless checks for portals and instances (docs/world/dungeons.md step 6,
// first version): the realm (world/Realm.h: instances in the save, their
// clocks, saving), gates (game/Gate.h), and the portal logic
// (game/Portals.h): the main world's gate placed and built by the
// spawn, its menu opening a crypt, walking into it asking for the trip,
// the instance's own gate, the boss shortening its clock, closing and
// deleting. The trip itself (the fade, reopening the world) is the
// game's (main.cpp); here the far world is opened by hand the same way.
// Makes saves/_portal_test and deletes it. Run from the repo root.
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "game/Portals.h"
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace testworld;
namespace fs = std::filesystem;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gStructures.load("data/registry/structures.toml");
    decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");   // (before any generator: what grows)
    const char* NAME = "_portal_test";
    std::error_code ec;
    fs::remove_all(std::string("saves/") + NAME, ec);

    std::printf("dungeons a gate can open\n");
    check(realm::gDungeonKinds.load() && realm::gDungeonKinds.find("crypt") &&
          std::fabs(realm::gDungeonKinds.find("crypt")->minutes - 60.0f) < 0.01f, "portals.toml: the Undead Crypt, an hour");
    check(gRegistry.getIDByName("portal_veil") && !gRegistry.get(gRegistry.getIDByName("portal_veil")).isSolid(), "the veil: a block you walk through");

    const auto* beach=realm::gDungeonKinds.find("vertical_slice_2");
    check(beach && beach->menu && beach->type==WorldType::Slice2 && beach->seed==4 &&
          beach->minutes==240 && beach->closeWarn==30,"Vertical Slice 2 is a four-hour beach trip at the gate");
    const auto* bare = realm::gDungeonKinds.find("vertical_slice_2_bare");
    check(bare && bare->menu && bare->type == WorldType::Slice2 && bare->seed == beach->seed && !bare->landPlants && beach->landPlants,
          "  and again with no plants on its land");
    PortalDirector P;
    std::vector<std::string> said;
    auto say = [&](const std::string& s) { said.push_back(s); };
    std::string instName, instId;

    std::printf("the main world's gate\n");
    {
        Simulation sim;
        GameSession session(sim);
        FlatOptions flat; flat.plants = false;
        session.beginNew(NAME, 5, GameMode::Survival, WorldType::Flat, 32, -1, TerrainStyle::NoErosion, WorldGenParams(), flat, false);
        check(session.info.getSpawnPortal(), "a new world has a portal at its spawn (world.vxrp portal, New World > Portal)");
        session.buildGenerator();
        session.attach();
        sim.roaming.enabled = false;
        ChunkKeeper keeper(*session.world, session.chunkSource());
        glm::vec3 spawn = glm::vec3(session.gen->spawnPoint(session.world->sizeX(), session.world->sizeZ()));
        keeper.loadNow({ spawn, spawn + glm::vec3(60, 0, 0), spawn + glm::vec3(-60, 0, 0), spawn + glm::vec3(0, 0, 60), spawn + glm::vec3(0, 0, -60) });
        Player& p = sim.addPlayer();
        p.setMode(GameMode::Survival);
        p.position = spawn;
        P.realm.load(NAME, false);
        auto tick = [&](int n) { for (int i = 0; i < n; i++) { sim.step(DT); P.tick(DT, session, p, session.info.getSpawnPortal(), say); session.updateEdits(50.0f); } };
        tick(10);
        Gate g = P.mainGate();
        check(P.realm.hasGate && P.realm.gateBuilt && g.isBuilt(*session.world), "built by the spawn once its ground is in (" +
              std::to_string((int)glm::length(glm::vec2(g.base.x - spawn.x, g.base.z - spawn.z))) + " voxels off)");
        check(!g.isOpen(*session.world), "  dark: nothing open yet");
        glm::vec3 toSpawn = spawn - g.arrival(); toSpawn.y = 0;
        check(glm::dot(glm::normalize(toSpawn), g.normal()) > 0.3f, "  you come out of it facing the spawn");
        // Close a slice at the starter gate after both poles have been used.
        {
            PortalDirector trips;
            auto& r = trips.realm;
            r.load(NAME, false);
            auto open = [&](const std::string& kind, const std::string& parent, bool gate = false) {
                auto* made = r.create(kind, 42, nullptr, 32, parent);
                check(made != nullptr, "test instance " + kind);
                const std::string id = made ? made->id : std::string();
                if (gate) r.connect(realm::Realm::MAIN, id);      // (opened at the starter gate: paired with it)
                return id;
            };
            const auto slice = open("vertical_slice_2", "", true);
            const auto red = open("corrupted_pocket", slice);
            const auto purple = open("ember_pocket", slice);
            const auto nested = open("corrupted_pocket", red);
            const auto unrelated = open("crypt", "");
            std::vector<std::string> released;
            trips.beforeRemove = [&](const std::string& name){ released.push_back(name); };
            trips.options = {{"Close", "close"}};
            trips.choose(0);
            check(released.size() == 4 && r.instances.size() == 1 && r.find(unrelated),
                  "manual close releases both pockets and grandchild, keeping unrelated trip");
            for (auto& id : {slice, red, purple, nested})
                check(!fs::exists(r.folder() + "/instances/" + id), "closed folder gone " + id);
            r.remove(unrelated);
            r.load(NAME, false);
            check(!r.gateInstance() && r.instances.empty(), "starter gate stays dark after reload");
            const auto again = open("vertical_slice_2", "", true);
            const auto pocket = open("corrupted_pocket", again);
            check(r.gateInstance() && r.gateInstance()->id == again, "reopened gate leads to the slice");
            r.here = pocket;
            check(!r.remove(again), "cannot delete the occupied branch before travel");
            r.find(again)->left = 0.01f; r.find(again)->cleared = true;    // (both counting: their clocks wait otherwise, paired and lived in)
            r.find(pocket)->left = 0.01f; r.find(pocket)->cleared = true;
            std::reverse(r.instances.begin(), r.instances.end());
            bool sentBack = false;
            trips.closeHere = [&](const std::string&){ sentBack = true; return true; };
            trips.tick(1.f, session, p, true, say);
            check(!sentBack && trips.travel.pending && trips.travel.world == NAME &&
                  trips.travel.thenRemove == again, "simultaneous pocket expiry heads home");
            glm::vec3 facing;
            const auto safe = trips.arrival(session, facing);
            trips.arrived();
            check(glm::length(safe - g.arrival()) < 0.01f && r.instances.empty(),
                  "arrive by home gate before deleting the expired branch");
            const auto stale = open("corrupted_pocket", "missing-parent");
            r.here = stale;
            r.save();
            check(!r.gateInstance(), "an orphan is never a gate destination");
            r.load(NAME, false);
            check(!r.gateInstance() && r.here.empty() && r.instances.empty(),
                  "legacy orphan cannot resume into the void");
            const auto pole = open("ember_pocket", "");
            check(!r.gateInstance(), "a pole opened in the main world stays off the gate");
            r.remove(pole);
        }
        // its menu
        p.position = g.arrival();
        check(P.interact(session, p) && P.menuOpen, "close to it, Interact opens its menu");
        int open = -1;
        for (size_t i = 0; i < P.options.size(); i++) if (P.options[i].action == "open:crypt") open = (int)i;
        check(open >= 0, "  offering the Undead Crypt");
        std::string r = P.choose(open);
        realm::Instance* in = P.realm.gateInstance();
        check(in && fs::exists(P.realm.instanceFolder(*in) + "/world.vxrp") && r.find("opens") != std::string::npos,
              "  picked: an instance is made in the save (" + (in ? P.realm.instanceFolder(*in) : std::string("-")) + ")");
        tick(3);
        check(g.isOpen(*session.world), "  and the gate opens");
        // walking in
        p.position = glm::vec3(g.base) + glm::vec3(0.5f, 0.0f, 0.5f) + g.normal() * 3.0f;
        tick(1);
        check(!P.travel.pending, "  standing in front of it: nothing");
        p.position = glm::vec3(g.base) + glm::vec3(0.5f, 0.0f, 0.5f);
        tick(1);
        check(P.travel.pending && P.travel.toEntry && in && P.travel.world == P.realm.worldName(*in), "  walking into the veil: the trip into the crypt");
        instName = P.travel.world; instId = in ? in->id : "";
        // saved: the realm knows its instance and gate
        P.realm.save();
        realm::Realm again; again.load(NAME, false);
        check(again.instances.size() == 1 && again.hasGate && again.gateBuilt && again.gate == P.realm.gate, "the realm is saved (realm.dat)");
        session.close();
    }

    std::printf("inside the instance\n");
    {
        Simulation sim;
        GameSession session(sim);
        check(session.begin(instName, false), "the instance opens like any world");
        session.buildGenerator();
        session.attach();
        check(session.dungeon() && session.dungeon()->hasEntryGate(), "  a crypt, with a gate in its portal room");
        glm::vec3 facing(0.0f);
        glm::vec3 at = P.arrival(session, facing);
        P.arrived();
        check(P.realm.here == instId && P.inInstance(), "  you're in it");
        ChunkKeeper keeper(*session.world, session.chunkSource());
        keeper.loadNow({ at, at + glm::vec3(40, 0, 0), at + glm::vec3(-40, 0, 0), at + glm::vec3(0, 0, 40), at + glm::vec3(0, 0, -40) });
        Player& p = sim.addPlayer();
        p.setMode(GameMode::Survival);
        p.position = at;
        auto tick = [&](int n) {
            for (int i = 0; i < n; i++) {
                sim.step(DT);
                session.tickDungeon({ &p }, DT);
                P.tick(DT, session, p, session.info.getSpawnPortal(), say);
                session.updateEdits(50.0f);
            }
        };
        tick(5);
        const Gate& eg = session.dungeon()->entryGate();
        check(eg.isBuilt(*session.world) && eg.isOpen(*session.world), "  its gate is built, open: the way home");
        check(session.world->typeAtVoxel((int)at.x, (int)at.y, (int)at.z) == BLOCK_AIR &&
              session.world->typeAtVoxel((int)at.x, (int)at.y - 1, (int)at.z) != BLOCK_AIR, "  you arrive standing in front of it");
        check(!P.travel.pending, "  and don't go straight back");
        check(P.timerText().empty(), "  no clock while you're in it: it waits (and the main gate is paired with it)");
        {
            realm::Instance* in = P.realm.current();
            const float left = in ? in->left : 0.0f;
            tick(60);
            check(in && in->left == left, "  a second inside: not a second off it");
        }
        // the boss falls: a shorter clock
        for (auto& n : sim.npcs().all()) (void)n;
        realm::Instance* in = P.realm.current();
        P.realm.beaten(instId);
        check(in && in->cleared && in->left <= 300.0f, "  the boss beaten: it closes in 5 minutes");
        const std::string clk = P.timerText();
        check(clk.find("Undead Crypt") != std::string::npos && clk.find("cleared") != std::string::npos, "  the clock for the HUD, counting now: " + clk);
        // close it early from inside
        P.openMenu();
        int close = -1;
        for (size_t i = 0; i < P.options.size(); i++) if (P.options[i].action == "close:" + instId) close = (int)i;
        check(close >= 0, "  its gate's menu: close it now");
        P.choose(close);
        check(in && in->closing && in->left <= 30.0f, "  closed: everyone out in 30 s");
        // the clock runs out: the trip home, then it goes
        for (int i = 0; i < 60 * 31 && !P.travel.pending; i++) tick(1);
        check(P.travel.pending && !P.travel.toEntry && P.travel.thenRemove == instId && P.travel.world == NAME, "  at zero: pulled back out to the main world");
        // what's left lying in it comes out of the gate home as it goes (Eddie: "they should just spit out the portal")
        {
            Simulation msim;
            GameSession home(msim);
            home.begin(NAME, false);
            home.buildGenerator();
            home.attach();
            const uint16_t PL = gItems.find("planks");
            session.ground->drop(PL, 5, at + glm::vec3(6.0f, 2.0f, 0.0f), glm::vec3(0.0f));
            const int moved = P.rescueGround(instName, [&](const std::string& n) { return n == instName ? &session : n == NAME ? &home : nullptr; });
            int out = 0, near_ = 0;
            for (const auto& d : home.ground->all()) if (d.item == PL) { out += d.count; near_ += glm::length(d.pos - P.mainGate().arrival()) < 12.0f; }
            check(moved > 0 && out == 5 && near_ == moved && session.ground->size() == 0,
                  "  what was left on its floor comes out of the main gate (" + std::to_string(out) + " planks, " + std::to_string(moved) + " pieces)");
            home.close();
        }
        session.close();
    }

    std::printf("back home\n");
    {
        Simulation sim;
        GameSession session(sim);
        session.begin(NAME, false);
        session.buildGenerator();
        session.attach();
        glm::vec3 f(0.0f);
        glm::vec3 at = P.arrival(session, f);
        std::string folder = P.realm.folder() + "/instances/" + instId;
        P.arrived();
        check(!P.inInstance() && glm::length(at - P.mainGate().arrival()) < 0.01f, "out in front of the main world's gate");
        check(P.realm.instances.empty() && !fs::exists(folder), "the closed instance is deleted (" + folder + ")");
        session.close();
    }

    std::printf("Vertical Slice 2 with plants and without (world.vxrp landplants)\n");
    {
        // the same spots generated from an instance of each: the ground and the trees the same, the plants gone
        PortalDirector A;
        A.realm.load(NAME, false);
        std::unique_ptr<TerrainGenerator> g[2];
        std::string ids[2];
        for (int k = 0; k < 2; k++) {
            realm::Instance* i = A.realm.create(k ? "vertical_slice_2_bare" : "vertical_slice_2", 1);
            check(i != nullptr, k ? "  opened without plants" : "  opened with plants");
            if (!i) continue;
            ids[k] = i->id;
            WorldSaveManager w;                                  // (read back from its folder, as a save opened again or a client's copy)
            check(w.loadFolder(A.realm.instanceFolder(*i)) && w.getLandPlants() == (k == 0), "    its folder says so");
            g[k] = makeGenerator(w.getWorldType(), w.getSeed(), w.getWorldSize());
            g[k]->setLandPlants(w.getLandPlants());
        }
        if (g[0] && g[1]) {
            int plants[2] = { 0, 0 }, ground = 0, wood[2] = { 0, 0 }, decor[2] = { 0, 0 }, chunks = 0;
            const glm::ivec3 sp = g[0]->spawnPoint(0, 0);
            const int mid = worldSizeFor(WorldType::Slice2, 0) / 2;
            for (int n = 0; n < 6; n++) {                        // from the beach to the island's middle
                const int cx = sp.x / VOXEL_DIM + (mid - sp.x / VOXEL_DIM) * n / 5, cz = sp.z / VOXEL_DIM + (mid - sp.z / VOXEL_DIM) * n / 5;
                ChunkPtr c[2];
                for (int k = 0; k < 2; k++) c[k] = g[k]->generateChunk(cx, cz);
                chunks++;
                for (int x = 0; x < VOXEL_DIM; x += 1) for (int z = 0; z < VOXEL_DIM; z += 1) {
                    const TerrainColumn col = g[0]->column(cx * VOXEL_DIM + x, cz * VOXEL_DIM + z);
                    for (int k = 0; k < 2; k++) {
                        const uint16_t id = c[k]->typeAt(x, col.ground, z);
                        if (col.waterLevel <= col.ground && id != BLOCK_AIR) (gRegistry.get(id).isPlant() ? plants : decor)[k]++;
                    }
                    if (c[0]->typeAt(x, col.ground - 1, z) != c[1]->typeAt(x, col.ground - 1, z)) ground++;
                }
                for (int tx = cx * VOXEL_DIM / TerrainGenerator::treeCell(); tx < (cx + 1) * VOXEL_DIM / TerrainGenerator::treeCell(); tx++)
                    for (int tz = cz * VOXEL_DIM / TerrainGenerator::treeCell(); tz < (cz + 1) * VOXEL_DIM / TerrainGenerator::treeCell(); tz++)
                        for (int k = 0; k < 2; k++) { TerrainGenerator::NaturalTree t; wood[k] += g[k]->naturalTreeInCell(tx, tz, t); }
            }
            std::printf("    %d chunks: plants %d / %d, other blocks on the ground %d / %d, trees %d / %d\n", chunks, plants[0], plants[1], decor[0], decor[1], wood[0], wood[1]);
            check(plants[0] > 1000 && plants[1] == 0, "  plants on the land, and none");
            check(decor[1] < decor[0], "  its bushes, logs and stones gone (tree trunks left)");
            check(ground == 0 && wood[0] == wood[1] && wood[0] > 0, "  the same ground and the same trees");
        }
        for (const std::string& id : ids) if (!id.empty()) A.realm.remove(id);
    }

    std::printf("saved mid-run, opened again\n");
    {
        // the game saved inside an instance (realm.dat: here, its clock); opened again from the menu
        std::string id;
        {
            PortalDirector A;
            A.realm.load(NAME, false);
            realm::Instance* i = A.realm.create("vertical_slice", 7);
            check(i != nullptr, "  the Vertical Slice opened");
            if (i) { id = i->id; i->left = 1234.0f; }
            A.realm.here = id;
            A.realm.save();
        }
        PortalDirector B;
        B.realm.load(NAME, false);
        realm::Instance* i = B.realm.find(id);
        check(i && std::fabs(i->left - 1234.0f) < 1.0f && B.realm.here == id, "  the instance is still there, its clock where it was, you in it");
        check(i && fs::exists(B.realm.instanceFolder(*i) + "/world.vxrp"), "  its world on disk");
        if (i) {
            B.realm.here.clear();                               // (main.cpp: the main world opens first)
            B.resume(*i, glm::vec3(4400.0f, 260.0f, 10400.0f), glm::vec3(1, 0, 0));
            check(B.travel.pending && B.travel.world == B.realm.worldName(*i) && B.travel.here == id, "  straight back in");
            Simulation sim;
            GameSession session(sim);
            glm::vec3 f(0.0f);
            glm::vec3 at = B.arrival(session, f);
            B.arrived();
            check(glm::length(at - glm::vec3(4400.0f, 260.0f, 10400.0f)) < 0.01f && f.x > 0.99f && B.realm.here == id,
                  "  where you stood, facing the same way");
            session.finishInstance("Done. ");
            check(session.instanceFinished && session.instanceFinishedWhy == "Done. ", "  a world trigger to end it (GameSession::finishInstance)");
            B.realm.here.clear();
            B.removeInstance(id);
        }
    }

    std::printf("the clocks\n");
    {
        realm::Realm R;
        R.load(NAME, false);
        realm::Instance* i = R.create("crypt", 77);
        check(i && std::fabs(i->left - 3600.0f) < 1.0f, "a new instance: an hour");
        std::string id = i->id;
        std::vector<std::string> warn;
        bool closed = false;
        for (int s = 0; s < 3600 + 5 && !closed; s++)
            for (auto& e : R.tick(1.0f)) {
                if (e.kind == realm::Realm::Event::Kind::Warning) warn.push_back(e.text);
                else closed = true;
            }
        check(warn.size() == 2 && warn[0].find("10 minutes") != std::string::npos && warn[1].find("1 minute") != std::string::npos,
              "warnings at 10 minutes and 1 minute");
        check(closed, "  and closed at an hour");
        check(R.remove(id) && R.instances.empty(), "  removed");
        check(!R.create("no_such_dungeon", 1), "an unknown dungeon isn't made");
    }

    fs::remove_all(std::string("saves/") + NAME, ec);
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
