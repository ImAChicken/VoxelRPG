#pragma once
#include "../world/ValleyPlan.h"
#include "SaveStaging.h"
#include "../chunk/ChunkLoader.h"
#include "../chunk/ChunkManager.h"
#include "../physics/VoxelPhysics.h"
#include "../sim/Simulation.h"
#include "../world/Chests.h"
#include "../world/DayClock.h"
#include "../world/StructureManager.h"
#include "../dungeon/Run.h"
#include "../world/Woodcutting.h"
#include "../world/WorldEditor.h"
#include "../world/PlanManager.h"
#include "../world/HomeBuild.h"
#include "../world/Farms.h"
#include "../world/VillageEconomy.h"
#include "../world/WorldSaveManager.h"
#include "../world/TerrainOps.h"
#include "../game/Village.h"
#include "../game/Villagers.h"
#include "../worldgen/WorldType.h"
#include <cmath>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// GameSession — one open world, with no graphics
// ══════════════════════════════════════════════════════════
// Everything a world is made of while it runs: the generator,
// the voxels (ChunkManager), physics, the editor, structures,
// chests and other containers, felled trees and wood on the
// ground, and the Simulation (players, NPCs, spawners, fights).
// The headless server (server/ServerMain.cpp) runs one; so does
// the game, for single player — the same code, so a world plays
// the same either way.
//
// What the session does NOT own: anything drawn (meshes, the far
// view, the sky), and how chunks get loaded (the game's
// WorldStreamer around the camera, the server's ChunkKeeper
// around every player). Both load through chunkSource().
//
// Opening is three steps so the slow one can run on a worker
// thread while the game shows a progress screen:
//   begin(name, dev)    read world.vxrp (and finish or set
//                       aside an interrupted save)
//   buildGenerator()    the generator (island worlds: the erosion
//                       bake, seconds the first time)
//   attach()            everything else, loaded from the folder
//
// Saving (server/SaveStaging.h): save(commit) writes the world
// into its staging folder; commit = true puts it in place. A
// server checkpoints (commit = false) and commits on shutdown
// or a forced save; single player commits every time.
// Every session is one world with everything of its own: its settings
// (world.vxrp: 'info'), its size, its clock (sim.day), its simulation.
// Several can be open at once (server/Worlds.h).
class GameSession {
public:
    // its own simulation
    GameSession() : ownSim(std::make_unique<Simulation>()), sim(*ownSim) {}
    // a simulation kept by the caller (the tests, the old way)
    explicit GameSession(Simulation& s) : sim(s) {}
    ~GameSession() { close(); }

private:
    std::unique_ptr<Simulation> ownSim;
public:
    Simulation& sim;
    // This world's settings (world.vxrp): type, seed, size, mode,
    // roaming, portal … read by begin() / made by beginNew()
    WorldSaveManager info;
    std::unique_ptr<TerrainGenerator> gen;
    std::unique_ptr<ChunkManager>     world;
    std::unique_ptr<IPhysics>         physics;
    std::unique_ptr<WorldEditor>      editor;
    std::unique_ptr<StructureManager> structs;
    std::unique_ptr<PlanManager>      plans;      // buildings kept as plans (the hammer's Build tab; plans.dat)
    std::unique_ptr<FarmStore>        farms;      // what grows in the plans' farms (world/Farms.h; farms.dat)
    economy::Economy                  economy;    // road villages' daily work (world/VillageEconomy.h; economy.dat)
    ChestStore                        chests;
    PortalLinks                       portals;     // this world's portals (world/PortalLinks.h)
    std::unique_ptr<Woodcutting>      wood;
    std::function<void(const std::string&)> log = [](const std::string&) {};
    std::string recovered;      // what begin() did about an interrupted save ("" = nothing)

    bool open() const { return (bool)world; }
    const std::string& folder() const { return path; }

    // ── Opening ───────────────────────────────────────────
    bool begin(const std::string& name, bool dev) {
        close();
        if (!info.loadWorld(name, dev)) return false;
        path = info.getWorldPath();
        worldName = name;
        recovered = savestage::recover(path);
        if (!recovered.empty()) std::cout << name << ": " << recovered << "\n";
        return true;
    }
    // A new world: made on disk, then opened like any other
    bool beginNew(const std::string& name, uint64_t seed, GameMode mode, WorldType type, int size, int biome,
                  TerrainStyle terrain, const WorldGenParams& params, const FlatOptions& flat, bool dev) {
        close();
        if (type == WorldType::Slice2Glimmer) {          // (the Glimmer portal start: the first seed up with a Glimmer meadow, saved as the world's)
            const uint64_t s2 = slice2GlimmerSeed(seed);
            if (s2 != seed) std::cout << "Vertical Slice 2: seed " << seed << " has no Glimmer meadow; seed " << s2 << " does\n";
            seed = s2;
        }
        if (!info.createWorld(name, seed, mode, type, size, biome, terrain, params, flat, dev)) return false;
        path = info.getWorldPath();
        worldName = name;
        return true;
    }
    void buildGenerator() {
        gen = makeGenerator(info.getWorldType(), info.getSeed(), info.getWorldSize(),
                            info.getWorldBiome(), info.getTerrainStyle(), path + "/terrain.bake",
                            info.getGenParams(), info.getFlatOptions(), info.getValleyStyle(), info.getFlushBanks());
        planValley(gen.get(), info.getPlannedSites());   // (a planned valley: its sites and trails in its land)
    }
    // the name it was opened by ("<world>" or "<world>/instances/<id>")
    const std::string& name() const { return worldName; }
    // a client's copy of a server's world (filled by a ClientWorld)
    void nameRemote(const std::string& n) { worldName = n; }
    void attach() {
        world = std::make_unique<ChunkManager>(info.getWorldSize(), info.getWorldSize());
        sim.sizeXChunks = world->sizeX(); sim.sizeZChunks = world->sizeZ();
        physics = std::make_unique<VoxelPhysics>();
        physics->init(*world);
        editor = std::make_unique<WorldEditor>(*world);
        structs = std::make_unique<StructureManager>(*world, *editor, *gen);
        structs->log = log;
        structs->load(path);
        plans = std::make_unique<PlanManager>(*world, *editor, structs.get());
        plans->load(path + "/plans.dat");
        farms = std::make_unique<FarmStore>(*plans, *editor);
        farms->load(path + "/farms.dat");
        economy.load(path + "/economy.dat");
        editor->onEdit = [this](glm::ivec3 p, uint16_t id, const std::string& label) { if (plans) plans->noteEdit(p, id, label); };
        chests.worldSeed = (uint32_t)info.getSeed();
        chests.load(path);
        wood = std::make_unique<Woodcutting>();
        wood->load(path);
        // a chest (anything with storage) that goes (broken,
        // removed, collapsed) spills what it held as pickups —
        // its loot rolled now if it was never opened
        structs->onRemoved = [this](const StructureInstance& si) {
            const StructureType* t = gStructures.get(si.type);
            glm::vec3 at = glm::vec3(si.origin) + glm::vec3(0.5f, 2.0f, 0.5f);
            for (auto& [item, n] : chests.take(si.id, t)) wood->drop(item, n, at, glm::vec3(0.0f));
        };
        // one a player builds starts empty (no loot from building
        // chests); a command or the world rolls its loot table
        structs->onPlaced = [this](const StructureInstance& si, EditSource src) {
            const StructureType* t = gStructures.get(si.type);
            if (ChestStore::holds(t) && (src == EditSource::Player || src == EditSource::Dev)) chests.makeEmpty(si.id, *t);
        };
        // bodies collide with fallen logs; raycasts hit them
        physics->setLooseSolids([this](int x, int y, int z) { return wood && wood->solidAt(x, y, z); });
        sim.attachWorld(physics.get(), wood.get());
        // the sky world: below its void you die (worldgen/SkyGenerator.h)
        if (auto* sky = dynamic_cast<const SkyGenerator*>(gen.get())) {
            if (auto* vp = dynamic_cast<VoxelPhysics*>(physics.get())) vp->setKillY(sky->voidY());
            sim.setVoidKills(true);
        }
        // portals: bodies cross them, and walk into the wall behind one
        sim.portals = &portals;
        if (auto* vp = dynamic_cast<VoxelPhysics*>(physics.get())) vp->setPassable([this](int x, int y, int z) { return portals.passable(x, y, z); });
        // NPCs open and shut doors (villagers going home)
        sim.doorHook = [this](uint32_t id, bool open, const std::function<bool(glm::ivec3)>& bodyBlocks) {
            StructureInstance* d = structs ? structs->get(id) : nullptr;
            if (!d) return false;
            if ((d->state != 0) == open) return true;
            return structs->toggleDoor(*d, EditSource::Script, bodyBlocks).empty();
        };
        // roaming spawns (sim/Roaming.h): on or off is the world's
        // setting; the world says what biome a spot is and whether
        // it's no place for one (water, near anything built, a villager)
        sim.roaming.enabled = info.getRoamingSpawns();
        sim.roaming.resetTimers();
        sim.roaming.worldSpawn = glm::vec3(gen->spawnPoint(world->sizeX(), world->sizeZ()));
        sim.roaming.hasWorldSpawn = true;
        sim.roaming.worldKey = worldTypeKey(info.getWorldType());
        sim.roaming.biomeAt = [this](int x, int z) {
            int e = gen ? (int)gen->column(x, z).eco : -1;
            return e == 255 ? -1 : e;
        };
        sim.roaming.spotBlocked = [this](glm::vec3 p) -> std::string {
            int x = (int)std::floor(p.x), y = (int)std::floor(p.y), z = (int)std::floor(p.z);
            for (int dy : { 0, -1, 1 }) {
                uint16_t id = world ? world->typeAtVoxel(x, y + dy, z) : 0;
                if (id == BLOCK_WATER || id == BLOCK_LAVA) return "in water";
            }
            float r = gRoaming.settings.safeRadius, r2 = r * r;
            for (const glm::vec3& b : built) {
                float dx = b.x - p.x, dz = b.z - p.z;
                if (dx * dx + dz * dz < r2) return "near something built";
            }
            for (auto& n : sim.npcs().all()) {
                if (n->dead() || !(n->life.on || n->typeId == "guard")) continue;
                float dx = n->position.x - p.x, dz = n->position.z - p.z;
                if (dx * dx + dz * dz < r2) return "near a villager";
            }
            return "";
        };
        if (int n = sim.npcs().load(path + "/npcs.dat")) std::cout << n << " NPCs loaded\n";
        // the world's village sites, and the ones already built
        sites = gen->villageSites();
        sitesBuilt.assign(sites.size(), false);
        {
            std::ifstream vf(path + "/villages.dat");
            int x, z;
            while (vf >> x >> z)
                for (size_t i = 0; i < sites.size(); i++)
                    if (sites[i].at == glm::ivec2(x, z)) sitesBuilt[i] = true;
        }
        // the sky world's bowl: what's been done there (sky.dat)
        sky = SkyState();
        {
            std::ifstream sf(path + "/sky.dat");
            std::string k;
            while (sf >> k) {
                if (k == "bonfire") sky.bonfire = true;
                else if (k == "king") { sf >> sky.kingId; sky.kingSpawned = true; }
                else if (k == "king_down") sky.kingDown = true;
                else if (k == "home") sky.home = true;
                else if (k == "starter_bonfire") sky.starterBonfire = true;
                else if (k == "market") sky.market = true;
                else if (k == "bank_chest") sky.bankChest = true;
                else if (k == "trade_chest") sky.tradeChest = true;
                else if (k == "radio") sky.radio = true;
                else if (k == "cooking_pot") sky.cookingPot = true;
                else if (k == "valley") sf >> sky.valleyPlaced;
                else if (k == "slice") sf >> sky.slicePlaced;
            }
        }
        // a Dungeon world: its markers come alive as players get to them
        dungeonRun.reset();
        if (auto* dg = dynamic_cast<const DungeonGenerator*>(gen.get()); dg && dg->generated()) {
            dungeonRun = std::make_unique<dungeon::Run>(*dg);
            dungeonRun->load(path);
        }
        std::ifstream tf(path + "/time.txt");
        float t; sim.day.time = (tf >> t) ? std::fmod(std::fabs(t), 1.0f) : 0.35f;
        int d; sim.day.day = (tf >> d) ? std::max(0, d) : 0;
    }

    // A server's world, mirrored (client/ClientWorld.h builds gen,
    // world, physics, editor and structs here): the local simulation
    // runs on it for this player's own prediction. Nothing is saved.
    void attachRemote(const std::string& cacheFolder) {
        path = cacheFolder;
        chests.clear();
        wood = std::make_unique<Woodcutting>();
        physics->setLooseSolids([this](int x, int y, int z) { return wood && wood->solidAt(x, y, z); });
        sim.attachWorld(physics.get(), wood.get());
        // a server's portals (its RealmState links): you cross here as you
        // do there, the same moment (main.cpp's remoteTick)
        sim.portals = &portals;
        if (auto* vp = dynamic_cast<VoxelPhysics*>(physics.get())) vp->setPassable([this](int x, int y, int z) { return portals.passable(x, y, z); });
        sim.roaming.enabled = false;            // the server spawns them
        sim.roaming.biomeAt = nullptr;
        sim.roaming.spotBlocked = nullptr;
    }

    // Where a chunk's voxels come from (worker threads may call
    // it): its saved file (a staged one first), else the seed
    std::function<ChunkPtr(int, int)> chunkSource() const {
        const TerrainGenerator* g = gen.get();
        std::string folder = path;
        return [g, folder](int cx, int cz) -> ChunkPtr {
            std::filesystem::path rel = WorldSaveManager::chunkPath("", cx, cz).relative_path();
            std::filesystem::path p = savestage::readPath(folder, rel);
            std::error_code ec;
            if (std::filesystem::exists(p, ec)) {
                ChunkPtr saved = makeChunk();
                if (ChunkLoader::load(p, *saved)) return saved;
            }
            return g->generateChunk(cx, cz);
        };
    }

    // ── Running ───────────────────────────────────────────
    // The spawner structures placed in the world, for the
    // simulation to run (sim/Spawners.h). Every frame.
    void syncSpawners() {
        if (!structs) return;
        placed.clear();
        built.clear();
        structs->forEachInstance([this](const StructureInstance& si) {
            const StructureType* t = gStructures.get(si.type);
            if (t && t->kind == StructureKind::Spawner)
                placed.push_back({ si.id, si.type, glm::vec3(si.origin) + glm::vec3(0.5f, 0.0f, 0.5f) });
            if (!si.natural) built.push_back(glm::vec3(si.origin));     // (no roaming spawns near these)
        });
        sim.syncSpawners(placed);
    }
    // The world's own changes, every tick or frame (not on a
    // client: its server does them):
    //   where spells hit the ground, what they leave (a spell's ice:
    //   effect_place in movesets.toml), set down on the ground there
    //   unless a body is in the way;
    //   structures with a lifetime (structures.toml lifetime) aged,
    //   and taken away when it's up
    int tickWorld(float dt) {
        int placedNow = 0;
        for (const Simulation::Landing& l : sim.takeLandings()) {
            if (!structs) continue;
            uint16_t type = gStructures.find(l.place);
            const StructureType* t = gStructures.get(type);
            if (!t) continue;
            if (placeEffect(type, *t, l)) placedNow++;
        }
        if (structs) structs->tick(dt);
        return placedNow;
    }
    // Queued edits a few milliseconds a frame
    void updateEdits(float budgetMs = 4.0f) { if (editor) editor->update(budgetMs); }

    // A spell's leavings at a landing: on the ground under where it
    // hit (a wall: the ground at its foot); up a voxel or two if
    // that's what it takes to fit. Not
    // where it would shut a body in
    bool placeEffect(uint16_t type, const StructureType& t, const Simulation::Landing& l) {
        glm::ivec3 at((int)std::floor(l.at.x), (int)std::floor(l.at.y), (int)std::floor(l.at.z));
        for (int i = 0; i < 12 && at.y > 0 && !physics->solidAt(at.x, at.y - 1, at.z); i++) at.y--;   // down to the ground
        if (!physics->solidAt(at.x, at.y - 1, at.z)) return false;                                     // nothing to stand on
        const VoxelVolume& v = t.shape(0, 0);
        for (int up = 0; up <= 2; up++) {
            glm::ivec3 o = at + glm::ivec3(0, up, 0);
            if (!structs->checkPlace(type, o, l.rot, false).empty()) continue;
            glm::vec3 lo = glm::vec3(o - v.anchor), hi = lo + glm::vec3(v.size);
            bool body = false;
            for (Human* b : sim.bodies()) {
                if (b->dead()) continue;
                if (b->position.x + Human::RADIUS > lo.x && b->position.x - Human::RADIUS < hi.x &&
                    b->position.z + Human::RADIUS > lo.z && b->position.z - Human::RADIUS < hi.z &&
                    b->position.y < hi.y && b->position.y + b->height > lo.y) { body = true; break; }
            }
            if (body) return false;
            structs->place(type, o, l.rot, EditSource::Command, 0);
            return true;
        }
        return false;
    }

    // ── Villages at the world's sites ─────────────────────
    // The generator's village sites (TerrainGenerator::villageSites:
    // the island's villages and hamlets) are built from blueprints
    // (game/Village.h) with their people (game/Villagers.h) the first
    // time a player comes within SITE_NEAR, once the ground round the
    // site has loaded (a lot over unloaded ground would be skipped).
    // Remembered in villages.dat, so each is built once. Not on a
    // client: its server builds them. 'say' hears what was built.
    static constexpr float SITE_NEAR = 420.0f;
    static constexpr int   SITE_REACH = 200;   // ground that must be loaded round the square
    // Farms (world/Farms.h): a new day's growth at midnight, and the
    // plots' crops and wet soil drawn where their chunks are loaded
    float farmSync = 0.0f;
    void tickFarms(float dt) {
        if (!farms) return;
        farms->advanceTo(sim.day.day);
        if (structs) economy.work(sim.day.day, *farms, *plans, *structs, chests);   // each village's day: farms, baker, innkeeper
        if ((farmSync -= dt) > 0.0f) return;
        farmSync = 0.25f;
        farms->sync();
    }

    void tickVillages(const std::vector<glm::vec3>& players, const std::function<void(const std::string&)>& say = nullptr) {
        if (!world || !structs || !editor || !gen) return;
        for (size_t i = 0; i < sites.size(); i++) {
            if (sitesBuilt[i]) continue;
            const glm::ivec2 at = sites[i].at;
            float nearest = 1e9f;
            glm::vec3 who(0.0f);
            for (const glm::vec3& p : players) {
                float d = glm::length(glm::vec2(p.x - at.x, p.z - at.y));
                if (d < nearest) { nearest = d; who = p; }
            }
            if (nearest > SITE_NEAR) continue;
            auto loaded = [&](int dx, int dz) { return world->isColumnLoaded(at.x + dx, at.y + dz); };
            const int R = SITE_REACH;
            if (!(loaded(0, 0) && loaded(R, 0) && loaded(-R, 0) && loaded(0, R) && loaded(0, -R) &&
                  loaded(R, R) && loaded(-R, -R) && loaded(R, -R) && loaded(-R, R))) continue;
            int y = terrain::groundLevel(*world, at.x, at.y, 400, 400);
            if (y < 0) continue;
            sitesBuilt[i] = true;
            // a few layouts (seeds, road lengths: hilly ground takes
            // shorter roads); the one with the most buildings is built
            village::Options vo;
            village::Plan vp;
            for (int attempt = 0; attempt < 6; attempt++) {
                village::Options o;
                o.seed = (uint32_t)info.getSeed() * 2654435761u + 977u * (uint32_t)(i + 1) + 7919u * (uint32_t)attempt;
                if (sites[i].small) { o.roads = 2 + attempt % 2; o.roadLen = 110 - 10 * (attempt / 2); o.lanes = 2; }
                else { o.roads = 3 + (int)(o.seed % 2); o.roadLen = 100 - 10 * (attempt / 2); }
                if (nearest < 160.0f) { o.keepClear = { (int)who.x, (int)who.z }; o.clearRadius = 15; }   // not on top of anyone
                village::pickPalette(o);
                village::Plan p = village::plan(*world, gBlueprints, glm::ivec3(at.x, y, at.y), o);
                if (attempt == 0 || p.lots.size() > vp.lots.size()) { vp = p; vo = o; }
                if (vp.lots.size() >= (sites[i].small ? 6u : 10u)) break;
            }
            village::Built vb = village::build(vp, *structs, *editor, &chests, vo, EditSource::Script);
            villagers::Populated pop = villagers::populate(vp, vb, *structs, *world, sim.npcs(), vo.seed);
            std::string line = sites[i].name + ": " + std::to_string(vb.buildings) + " buildings, " + std::to_string(pop.villagers) +
                               " villagers" + (pop.guards ? ", " + std::to_string(pop.guards) + " guards" : std::string());
            std::cout << "village built at " << at.x << " " << y << " " << at.y << ": " << line << " (" << vp.lots.size() << " lots, " << vp.roads.size()
                      << " roads" << (vb.failed ? ", " + std::to_string(vb.failed) + " didn't fit: " + vb.why : std::string()) << ")\n";
            if (say) say(line);
        }
    }
    // ── The sky world's bowl (worldgen/SkyGenerator.h Sites) ──
    // Once a player comes near and the ground has loaded: the bonfire is
    // built just inside the pass, and the Mushroom King set in front of
    // the mine's mouth. When he falls, the boards across the mine come
    // down (ROADMAP Mushroom Islands phase 1, steps 6 and 7). Kept in
    // sky.dat. Not on a client: its server does it.
    struct SkyState { bool bonfire = false, kingSpawned = false, kingDown = false; uint64_t kingId = 0;
                      bool home = false, starterBonfire = false, market = false, bankChest = false, tradeChest = false, radio = false, cookingPot = false; uint32_t homePlan = 0;   // (the starter island's: tickStarter)
                      uint32_t valleyPlaced = 0;                   // (the River Valley's climb: one bit per ValleyGenerator site placed)
                      uint32_t slicePlaced = 0; };                 // (the Vertical Slice: one bit per SliceGenerator place built)
    SkyState sky;
    void tickSky(const std::vector<glm::vec3>& players, const std::function<void(const std::string&)>& say = nullptr) {
        const auto* sg = dynamic_cast<const SkyGenerator*>(gen.get());
        if (!sg || !world || !structs || !editor) return;
        const SkyGenerator::Sites& S = sg->bowlSites();
        if (!S.ok) return;
        auto nearAny = [&](glm::vec3 p, float r) {
            for (const glm::vec3& q : players) if (glm::length(glm::vec2(q.x - p.x, q.z - p.z)) < r) return true;
            return false;
        };
        auto loadedRound = [&](glm::vec3 p, int r) {
            return world->isColumnLoaded((int)p.x, (int)p.z) && world->isColumnLoaded((int)p.x + r, (int)p.z) &&
                   world->isColumnLoaded((int)p.x - r, (int)p.z) && world->isColumnLoaded((int)p.x, (int)p.z + r) &&
                   world->isColumnLoaded((int)p.x, (int)p.z - r);
        };
        // the bonfire
        if (!sky.bonfire && nearAny(S.bonfire, 400.0f) && loadedRound(S.bonfire, 16)) {
            uint16_t type = gStructures.find("bonfire");
            if (type) {
                int y = terrain::groundLevel(*world, (int)S.bonfire.x, (int)S.bonfire.z, 1000, 1000);
                if (y > 0) structs->place(type, glm::ivec3((int)S.bonfire.x, y, (int)S.bonfire.z), 0, EditSource::Script, 0);
            }
            sky.bonfire = true;
        }
        // the Mushroom King at the mine
        if (!sky.kingSpawned && nearAny(S.king, 360.0f) && loadedRound(S.king, 24)) {
            glm::vec3 face = glm::normalize(glm::vec3(-std::cos(S.mineAngle), 0.0f, -std::sin(S.mineAngle)));   // toward the bowl
            int y = terrain::groundLevel(*world, (int)S.king.x, (int)S.king.z, 1000, 1000);
            if (Npc* k = sim.npcs().spawn("mushroom_king", glm::vec3(S.king.x, (float)std::max(y, 1), S.king.z), face)) {
                sky.kingId = k->uuid;
                sky.kingSpawned = true;
            }
        }
        // he's fallen: the boards come down
        if (sky.kingSpawned && !sky.kingDown) {
            Npc* k = sim.npcs().find(sky.kingId);
            if (!k || k->dead()) {
                sky.kingDown = true;
                EditBatch b; b.source = EditSource::Script; b.label = "the mine opens"; b.undoable = false;
                for (int x = S.sealLo.x; x <= S.sealHi.x; x++)
                for (int y = S.sealLo.y; y <= S.sealHi.y; y++)
                for (int z = S.sealLo.z; z <= S.sealHi.z; z++)
                    if (world->typeAtVoxel(x, y, z) == BLOCK_PLANKS && y > S.sealLo.y) b.set(x, y, z, BLOCK_AIR);
                editor->submit(std::move(b));
                if (say) say("The Mushroom King falls. The boards across the mine come down.");
            }
        }
    }
    // ── The starter island (worldgen/StarterGenerator.h) ──
    // Once its ground has loaded: the bonfire by the spawn, and the home
    // by the lake (homegen: a small one, its door to the lake; built as
    // a plan, so the hammer can change it later). Kept in sky.dat. Not
    // on a client: its server does it.
    void tickStarter() {
        const auto* sg = dynamic_cast<const StarterGenerator*>(gen.get());
        if (!sg || !world || !structs || !editor || !plans || !sg->places().ok) return;
        if (sky.home && sky.starterBonfire && sky.market && sky.bankChest && sky.tradeChest && sky.radio && sky.cookingPot) return;
        auto loadedRound = [&](glm::ivec3 p, int r) {
            return world->isColumnLoaded(p.x, p.z) && world->isColumnLoaded(p.x + r, p.z) && world->isColumnLoaded(p.x - r, p.z) &&
                   world->isColumnLoaded(p.x, p.z + r) && world->isColumnLoaded(p.x, p.z - r);
        };
        const glm::ivec3 b = sg->bonfireAt(), h = sg->homeAt();
        if (!sky.starterBonfire && loadedRound(b, 8)) {
            if (uint16_t type = gStructures.find("bonfire"))
                structs->place(type, glm::ivec3(b.x, b.y, b.z), 0, EditSource::Script, 0);
            sky.starterBonfire = true;
        }
        if (!sky.home && loadedRound(h, 40)) {
            homegen::Options ho;
            ho.kind = homegen::Kind::Single; ho.lot = 0; ho.tries = 30;
            ho.seed = (uint32_t)(info.getSeed() * 2654435761u) ^ 0x5EEDu;
            homegen::Result res = homegen::generate(ho);
            if (!res.homes.empty()) {
                const homegen::Home home = homegen::turned(res.homes[0], 3);         // its front to the east: the lake
                const int G = plan::GRID;
                const glm::ivec3 origin(h.x - home.W * G / 2, h.y, h.z - home.H * G / 2);
                int furniture = 0;
                uint32_t id = homegen::build(home, origin, sg->places().palette, *plans, structs.get(), &furniture);
                std::cout << "Starter island: the home " << (id ? "built" : "failed") << " (" << furniture << " furnishings)\n";
                // the bank chest: the first free spot on its ground floor
                if (const plan::Plan* p = id ? plans->get(id) : nullptr)
                    if (uint16_t chestT = gStructures.find("bank_chest")) {
                        const int fy = p->levelY(0);
                        const int w = home.W * G, d = home.H * G;
                        for (int z = origin.z + 5; z <= origin.z + d - 14 && !sky.bankChest; z += 3)
                            for (int x = origin.x + w - 18; x >= origin.x + 5 && !sky.bankChest; x -= 3)
                                for (int rot = 0; rot < 4 && !sky.bankChest; rot++)
                                    if (structs->checkPlace(chestT, { x, fy, z }, rot, false).empty() &&
                                        structs->place(chestT, { x, fy, z }, rot, EditSource::Script, 0))
                                        sky.bankChest = true;
                        if (!sky.bankChest) std::cout << "Starter island: no room for the bank chest in the home\n";
                    }
            }
            sky.home = true;
            sky.bankChest = true;                                   // (tried once)
        }
        // the fish market, on the grass by the lake south of the dock
        if (!sky.market) {
            const glm::vec2 m = sg->marketSpot();
            const glm::ivec3 at((int)m.x, 0, (int)m.y);
            if (loadedRound(at, 24)) {
                if (uint16_t t = gStructures.find("fish_market")) {
                    const int y = sg->getSurfaceY(at.x, at.z);
                    if (!structs->place(t, glm::ivec3(at.x, y, at.z), 0, EditSource::Script, 0))
                        std::cout << "Starter island: the fish market didn't fit\n";
                }
                sky.market = true;
            }
        }
        // a trade chest beside the fish market (on the dry side: the first spot it fits)
        if (!sky.tradeChest && sky.market) {
            const glm::vec2 m = sg->marketSpot();
            const glm::ivec3 at((int)m.x, 0, (int)m.y);
            if (loadedRound(at, 40)) {
                if (uint16_t t = gStructures.find("trade_chest")) {
                    bool done = false;
                    for (glm::ivec2 o : { glm::ivec2(33, 4), glm::ivec2(-14, 4), glm::ivec2(10, 22), glm::ivec2(33, 14), glm::ivec2(-14, 14) }) {
                        const glm::ivec3 p(at.x + o.x, 0, at.z + o.y);
                        const int y = sg->getSurfaceY(p.x, p.z);
                        if (structs->place(t, glm::ivec3(p.x, y, p.z), 0, EditSource::Script, 0)) { done = true; break; }
                    }
                    if (!done) std::cout << "Starter island: the trade chest didn't fit\n";
                }
                sky.tradeChest = true;
            }
        }
        // a radio by the bonfire (pair the MP3 player with it: game/MusicPlayer.h)
        if (!sky.radio && sky.starterBonfire) {
            const glm::ivec3 b = sg->bonfireAt();
            if (loadedRound(b, 24)) {
                if (uint16_t t = gStructures.find("radio")) {
                    bool done = false;
                    for (glm::ivec2 o : { glm::ivec2(-12, -4), glm::ivec2(12, -4), glm::ivec2(-12, 6), glm::ivec2(12, 6), glm::ivec2(0, -14) }) {
                        const glm::ivec3 p(b.x + o.x, 0, b.z + o.y);
                        if (structs->place(t, glm::ivec3(p.x, sg->getSurfaceY(p.x, p.z), p.z), 0, EditSource::Script, 0)) { done = true; break; }
                    }
                    if (!done) std::cout << "Starter island: the radio didn't fit\n";
                }
                sky.radio = true;
            }
        }
        // a cooking pot by the bonfire (game/Cooking.h: broth and stews from the catch;
        // Eddie, 2026-12-03: "make sure one spawns on the main island"). An island made
        // before it gets one too, the first time it's loaded since
        if (!sky.cookingPot && sky.starterBonfire) {
            const glm::ivec3 b = sg->bonfireAt();
            if (loadedRound(b, 24)) {
                if (uint16_t t = gStructures.find("cooking_pot")) {
                    bool done = false;
                    for (glm::ivec2 o : { glm::ivec2(-4, 10), glm::ivec2(6, 10), glm::ivec2(-14, 0), glm::ivec2(4, -14), glm::ivec2(14, -10), glm::ivec2(-14, 12) }) {
                        const glm::ivec3 p(b.x + o.x, 0, b.z + o.y);
                        if (structs->place(t, glm::ivec3(p.x, sg->getSurfaceY(p.x, p.z), p.z), 0, EditSource::Script, 0)) {
                            std::cout << "Starter island: the cooking pot at " << p.x << " " << p.z << "\n";
                            done = true; break;
                        }
                    }
                    if (!done) std::cout << "Starter island: the cooking pot didn't fit\n";
                }
                sky.cookingPot = true;
            }
        }
    }
    // ── The River Valley's climb (worldgen/ValleyGenerator.h sites) ──
    // Each site, once a player comes near and its ground has loaded: a
    // bonfire at the start of each tier, slime dens low down, bandit
    // camps by the water (harder the higher), graves up high. Kept in
    // sky.dat. Not on a client: its server does it.
    void tickValley(const std::vector<glm::vec3>& players) {
        tickSlice(players);                                  // (the Vertical Slice's places, on the same calls)
        const auto* vg = dynamic_cast<const ValleyGenerator*>(gen.get());
        if (!vg || !world || !structs) return;
        const auto& list = vg->sites();
        for (size_t i = 0; i < list.size() && i < 32; i++) {
            if (sky.valleyPlaced & (1u << i)) continue;
            const ValleyGenerator::Site& st = list[i];
            bool near = false;
            for (const glm::vec3& q : players) near = near || glm::length(glm::vec2(q.x - st.at.x, q.z - st.at.z)) < 260.0f;
            if (!near) continue;
            const int r = 16;
            if (!(world->isColumnLoaded(st.at.x, st.at.z) && world->isColumnLoaded(st.at.x + r, st.at.z) && world->isColumnLoaded(st.at.x - r, st.at.z) &&
                  world->isColumnLoaded(st.at.x, st.at.z + r) && world->isColumnLoaded(st.at.x, st.at.z - r))) continue;
            const char* what = ValleyGenerator::siteStructure(st);
            if (vg->isPlanned() && i < vg->plannedSites().size()) {
                // planned: its voxels came with its chunks; make its record (what lives
                // there: its spawner) if it still stands. Broken up before you got here:
                // left as it is, never put back (destroyed stays destroyed)
                const ValleyGenerator::Planned& p = vg->plannedSites()[i];
                const bool stands = p.type && structs->adopt(p.type, p.origin, 0);
                std::cout << "River Valley: the " << what << " (" << ValleyGenerator::tierName(st.tier) << ") "
                          << (stands ? "stands at " : "is gone from ") << p.origin.x << " " << p.origin.y << " " << p.origin.z << "\n";
                sky.valleyPlaced |= 1u << i;
                continue;
            }
            if (uint16_t t = gStructures.find(what)) {
                bool done = false;
                for (glm::ivec2 o : { glm::ivec2(0, 0), glm::ivec2(4, 0), glm::ivec2(-4, 0), glm::ivec2(0, 4), glm::ivec2(0, -4), glm::ivec2(6, 6), glm::ivec2(-6, -6) }) {
                    const glm::ivec3 p(st.at.x + o.x, 0, st.at.z + o.y);
                    if (structs->place(t, glm::ivec3(p.x, gen->getSurfaceY(p.x, p.z), p.z), 0, EditSource::Script, 0)) { done = true; break; }
                }
                std::cout << "River Valley: the " << what << " (" << ValleyGenerator::tierName(st.tier) << ") " << (done ? "at " : "didn't fit at ")
                          << st.at.x << " " << st.at.y << " " << st.at.z << "\n";
            }
            sky.valleyPlaced |= 1u << i;
        }
    }
    // ── The Vertical Slice's places (worldgen/SliceGenerator.h placeSites) ──
    // Each once a player comes near and its ground has loaded: a bonfire by
    // every lake, the fishing shack (the fish market) on the starter lake's
    // ring road, a stone post at each landmark (placeholders). Kept in sky.dat.
    // Not on a client: its server does it. (Claude, 2026-12-04)
    void tickSlice(const std::vector<glm::vec3>& players) {
        const auto* sg = dynamic_cast<const SliceGenerator*>(gen.get());
        if (!sg || !world || !structs) return;
        const auto& list = sg->placeSites();
        for (size_t i = 0; i < list.size() && i < 32; i++) {
            if (sky.slicePlaced & (1u << i)) continue;
            const SliceGenerator::Site& st = list[i];
            bool close = false;
            for (const glm::vec3& q : players) close = close || glm::length(glm::vec2(q.x - st.at.x, q.z - st.at.z)) < 260.0f;
            if (!close) continue;
            const int r = 16;
            if (!(world->isColumnLoaded(st.at.x, st.at.z) && world->isColumnLoaded(st.at.x + r, st.at.z) && world->isColumnLoaded(st.at.x - r, st.at.z) &&
                  world->isColumnLoaded(st.at.x, st.at.z + r) && world->isColumnLoaded(st.at.x, st.at.z - r))) continue;
            const char* what = SliceGenerator::siteStructure(st);
            bool done = false;
            if (st.kind == SliceGenerator::Site::Shack && gBlueprints.find("fishing_shack")) {
                what = "fishing_shack";
                done = placeShack(*sg, st);
            } else if (std::string(what) == "bandit_tower") {
                done = placeTower(*sg, st);
            } else if (uint16_t t = gStructures.find(what))
                for (glm::ivec2 o : { glm::ivec2(0, 0), glm::ivec2(3, 0), glm::ivec2(-3, 0), glm::ivec2(0, 3), glm::ivec2(0, -3) }) {
                    const glm::ivec3 p(st.at.x + o.x, 0, st.at.z + o.y);
                    if (structs->place(t, glm::ivec3(p.x, gen->getSurfaceY(p.x, p.z), p.z), 0, EditSource::Script, 0)) { done = true; break; }
                }
            std::cout << "Vertical Slice: the " << what << " " << st.index << (done ? " at " : " didn't fit at ")
                      << st.at.x << " " << st.at.y << " " << st.at.z << "\n";
            sky.slicePlaced |= 1u << i;
        }
    }
    // ── The fishing shack, its pier and the fisherman (Claude, 2026-12-08; Eddie: "design a
    // fishing shack and pier to spawn along the starter lake. Put in a fisherman NPC type that
    // opens the trade interface when interacting") ──
    // The shack (data/blueprints/fishing_shack.toml) on its site, its door turned to the
    // starter lake (the nearest of the four ways); from the door a plank pier, 4 ft wide, at
    // the shack's floor, out over the water 12 ft past the shore (posts down to the ground or
    // the lake bed under it, the ground cut away under it); the fisherman (npcs.toml) on it
    // by the door, facing it. False if the shack didn't fit.
    struct ShackPlan { glm::ivec3 lo{ 0 }; int q = 0; glm::ivec2 out{ 0, 1 }; int floorY = 0; glm::ivec2 door{ 0 };
                       int pierLen = 0; int shore = -1; };
    static int dirIndex(glm::ivec2 d) { return d.y < 0 ? 0 : d.x > 0 ? 1 : d.y > 0 ? 2 : 3; }   // (0 north -z, 1 east, 2 south +z, 3 west)
    ShackPlan planShack(const SliceGenerator& sg, const SliceGenerator::Site& st, const Blueprint& bp) const {
        ShackPlan P;
        const glm::vec2 toLake = sg.starterLakeMiddle() - glm::vec2((float)st.at.x, (float)st.at.z);
        P.out = std::fabs(toLake.x) > std::fabs(toLake.y) ? glm::ivec2(toLake.x > 0 ? 1 : -1, 0) : glm::ivec2(0, toLake.y > 0 ? 1 : -1);
        P.q = (dirIndex(P.out) - bp.front) & 3;            // (the front turned to face the lake)
        const glm::ivec3 sz = bp.sizeTurned(P.q);
        constexpr int SINK = 9;                            // (its foundation 1 ft out of the ground, as a village's)
        // down the shore from its site (by the ring road) to 8 voxels short of the water
        const int deep = P.out.x != 0 ? sz.x : sz.z;      // (the shack's depth along the way out)
        glm::ivec2 c(st.at.x, st.at.z);
        for (int d = 0; d <= 320; d += 2) {
            const glm::ivec2 q = glm::ivec2(st.at.x, st.at.z) + P.out * d;
            const TerrainColumn col = sg.column(q.x, q.y);
            if (col.waterLevel > col.ground) { c = glm::ivec2(st.at.x, st.at.z) + P.out * std::max(0, d - 8 - deep / 2); break; }
        }
        // its level: the ground's highest under it (cut down to it, never stood on stilts)
        int level = -1;
        for (int dz = -sz.z / 2; dz <= sz.z / 2; dz += 4) for (int dx = -sz.x / 2; dx <= sz.x / 2; dx += 4)
            level = std::max(level, sg.column(c.x + dx, c.y + dz).ground + 1);
        P.lo = glm::ivec3(c.x - sz.x / 2, level - SINK, c.y - sz.z / 2);
        P.floorY = P.lo.y + 12;                            // (the foundation's top: the floor you walk in on)
        // the door's side, its middle: where the pier starts
        const glm::ivec2 mid(P.lo.x + sz.x / 2, P.lo.z + sz.z / 2);
        P.door = mid;                                      // (then just outside the box, on the door's side)
        if (P.out.x > 0) P.door.x = P.lo.x + sz.x; else if (P.out.x < 0) P.door.x = P.lo.x - 1;
        if (P.out.y > 0) P.door.y = P.lo.z + sz.z; else if (P.out.y < 0) P.door.y = P.lo.z - 1;
        // out from the door to the water, and 12 ft past its edge (at most 120 voxels)
        for (int d = 0; d <= 120; d += 3) {
            const glm::ivec2 c = P.door + P.out * d;
            const TerrainColumn col = sg.column(c.x, c.y);
            if (col.waterLevel > col.ground + 1) { P.shore = d; break; }
        }
        P.pierLen = P.shore < 0 ? 0 : std::min(120, (P.shore + 36 + 2) / 3 * 3);
        return P;
    }
    bool placeShack(const SliceGenerator& sg, const SliceGenerator::Site& st) {
        const Blueprint* bp = gBlueprints.find("fishing_shack");
        if (!bp || !editor) return false;
        ShackPlan P = planShack(sg, st, *bp);
        BlueprintStyle style; style.sitePrep = true; style.sink = 0;
        auto placements = bp->plan(P.lo, P.q, &style);
        if (!Blueprint::check(*structs, placements, true).empty()) return false;
        std::string why;
        if (bp->paste(*structs, *editor, &chests, placements, EditSource::Script, &style, &why).empty()) return false;
        if (!why.empty()) std::cout << "Vertical Slice: the fishing shack: " << why << "\n";
        if (P.pierLen > 0) placePier(sg, P);
        // the fisherman, out on the pier a little way from the door (or at the door, no pier), facing the shack
        const glm::ivec2 at = P.door + P.out * (P.pierLen > 15 ? 15 : P.pierLen > 0 ? P.pierLen / 2 : 3);   // (clear of the door)
        sim.npcs().spawn("fisherman", glm::vec3((float)at.x + 0.5f, (float)P.floorY, (float)at.y + 0.5f),
                         glm::vec3((float)-P.out.x, 0.0f, (float)-P.out.y));
        return true;
    }
    // The pier as a blueprint of its own made here: one plank floor 4 ft wide and the pier's
    // length, and posts from the ground (or the lake's bed) up to it every 4 ft along each side
    void placePier(const SliceGenerator& sg, const ShackPlan& P) {
        const int W = 12, L = P.pierLen, top = P.floorY;              // (its top: the shack's floor)
        const glm::ivec2 side(-P.out.y, P.out.x);                     // (across the pier)
        auto world2 = [&](int across, int along) { return P.door + side * across + P.out * along; };
        // its box in the world, x and z
        glm::ivec2 a = world2(-W / 2, 0), b = world2(W / 2 - 1, L - 1);
        const glm::ivec2 lo2 = glm::min(a, b), hi2 = glm::max(a, b);
        // the ground cut down under it (never filled: the lake stays)
        terrain::FlattenOptions o;
        o.clearAbove = 24; o.maxFill = 0; o.feather = 0;
        o.keep = [this](glm::ivec3 p) { const StructureInstance* s = structs->instanceAt(p); return s && !s->natural; };
        editor->submit(terrain::flatten(*world, lo2, hi2, top - 3, o, EditSource::Script, "under the pier"));
        editor->flush();
        // the pieces, in the world's own frame (a blueprint unturned at the box's corner)
        Blueprint pier;
        pier.name = "pier"; pier.front = 2;
        pier.size = glm::ivec3(hi2.x - lo2.x + 1, 120, hi2.y - lo2.y + 1);
        const bool alongX = P.out.x != 0;
        const int floorLen = L, floorW = W;
        {   BlueprintPart f;
            f.type = "weathered_boards_floor_8";   // (the detailed boards, as the shack)
            PieceSpec ps; ps.w = alongX ? floorLen : floorW; ps.d = alongX ? floorW : floorLen;
            f.spec = ps.text();
            f.at = glm::ivec3(0, top - 2, 0); f.rot = 0;
            pier.parts.push_back(f); }
        for (int along = 3; along < L; along += 12)
            for (int across : { -W / 2, W / 2 - 3 }) {
                const glm::ivec2 c = world2(across, along);
                const TerrainColumn col = sg.column(c.x + 1, c.y + 1);
                const int base = std::min(col.ground + 1, top - 3) ;
                const int h = (top - 2) - base;
                if (h < 3) continue;
                BlueprintPart p;
                p.type = "wood_post";
                PieceSpec ps; ps.w = 3; ps.h = std::min(h, 90);
                p.spec = ps.text();
                const glm::ivec2 pl = glm::min(c, c + side * 2 + P.out * 2);
                p.at = glm::ivec3(pl.x - lo2.x, top - 2 - ps.h, pl.y - lo2.y); p.rot = 0;
                pier.parts.push_back(p);
            }
        BlueprintStyle style; style.sitePrep = false;
        auto placements = pier.plan(glm::ivec3(lo2.x, 0, lo2.y), 0, &style);
        {   // the lake's water out of the posts' way (a piece can't go where water is)
            EditBatch b; b.source = EditSource::Script; b.label = "the pier's posts"; b.undoable = false;
            b.onlyReplace = BLOCK_WATER;
            for (const BlueprintPlacement& pl : placements)
                if (pier.parts[pl.part].type == "wood_post")
                    for (int y = pl.lo.y; y <= pl.hi.y; y++) for (int z = pl.lo.z; z <= pl.hi.z; z++) for (int x = pl.lo.x; x <= pl.hi.x; x++)
                        b.set(x, y, z, BLOCK_AIR);
            editor->submit(std::move(b));
            editor->flush();
        }
        std::string why;
        auto made = pier.paste(*structs, *editor, nullptr, placements, EditSource::Script, &style, &why);
        std::cout << "Vertical Slice: the pier, " << L << " long, " << made.size() << " of " << placements.size() << " pieces"
                  << (why.empty() ? std::string() : " (" + why + ")") << "\n";
    }
    // ── The bandit tower (Claude, 2026-12-08; Eddie: "make sure rooms in the tower have enough
    // headroom for combat to not feel clunky. Other than that, we just need a decent challenge") ──
    // A stone tower 24 ft square on landmark 2's site, its doorway toward the nearest road: three
    // rooms one over the other, each 20 ft to the ceiling (a jump is 15 voxels, a double jump 35,
    // a body 18: walls 60 high, the most a wall piece is), a stair of plank treads up one side
    // of each (3 up and 3 along each, under a gap in the floor above), windows on the upper
    // rooms, and a roof with a parapet and the captain's stash. Its crew (npcs.toml): bandits on
    // the ground floor; bandits and an archer on the second; a brute, a bandit and an archer on
    // the third; the captain and an archer on the roof. Built from pieces as one blueprint made
    // here (TowerPlan); trees and plants in its way cleared first.
    struct TowerPlan {
        static constexpr int S = 72, STORY = 62, WALL = 60, STORIES = 3, FOUND = 12, PARAPET = 12;
        static constexpr int STRIP_W = 12, STRIP_LO = 3, STRIP_LEN = 63, TREADS = 20;
        Blueprint bp;
        std::vector<std::pair<std::string, glm::ivec3>> crew;   // (type, local x, floor top, local z)
        glm::ivec3 stash{ 0 };                                   // the stash's low corner (local)
        static int stripX(int story) { return (story & 1) ? S - STRIP_LO - STRIP_W : STRIP_LO; }   // the stair's side: west, then east
    };
    static TowerPlan towerPlan() {
        TowerPlan T;
        using P = TowerPlan;
        Blueprint& b = T.bp;
        // (2026-12-12: the detailed materials: grey ashlar walls, paver floors, weathered board treads,
        // a river stone foundation; Eddie: "switch the structures to new materials")
        b.name = "bandit_tower"; b.display = "Bandit Tower"; b.front = 2;
        b.size = glm::ivec3(P::S, P::FOUND + P::STORIES * P::STORY + 2 + P::PARAPET, P::S);
        auto part = [&](const std::string& type, glm::ivec3 at, int rot, PieceSpec ps = PieceSpec()) {
            BlueprintPart p; p.type = type; p.at = at; p.rot = rot; p.spec = ps.text(); b.parts.push_back(p);
        };
        auto spec = [](int w, int h, int d = 0) { PieceSpec ps; ps.w = w; ps.h = h; ps.d = d; return ps; };
        // the foundation: its top the ground floor
        const int half = P::S / 2;                              // (36: two wall pieces a side)
        for (int k = 0; k < 4; k++)                             // (a foundation is at most 60 a side: four)
            part("river_stone_foundation", { (k & 1) * half, 0, (k >> 1) * half }, 0, spec(half, P::FOUND, half));
        for (int s = 0; s < P::STORIES; s++) {
            const int F = P::FOUND + s * P::STORY;              // this room's floor top
            for (int k = 0; k < 2; k++) {
                const int a = k * half;
                // the front (south): the ground floor's doorway, windows above
                const bool door = s == 0 && k == 1;        // (east of the stair's foot)
                // a wide doorway; tall slit windows (archers shoot out of them), sills at 6 ft
                auto win = [&]() { PieceSpec ps = spec(half, P::WALL); ps.openW = 12; ps.openH = 30; ps.sill = 15; return ps; };
                auto doorway = [&]() { PieceSpec ps = spec(half, P::WALL); ps.openW = 18; ps.openH = 33; return ps; };
                part(door ? "grey_ashlar_doorway_8" : s > 0 ? "grey_ashlar_window_8" : "grey_ashlar_wall_8", { a, F, P::S - 2 }, 0,
                     door ? doorway() : s > 0 ? win() : spec(half, P::WALL));
                part(s > 0 && k == 1 ? "grey_ashlar_window_8" : "grey_ashlar_wall_8", { a, F, 0 }, 0, s > 0 && k == 1 ? win() : spec(half, P::WALL));       // north
                part(s > 0 && k == 0 ? "grey_ashlar_window_8" : "grey_ashlar_wall_8", { 0, F, a }, 1, s > 0 && k == 0 ? win() : spec(half, P::WALL));       // west
                part(s > 0 && k == 1 ? "grey_ashlar_window_8" : "grey_ashlar_wall_8", { P::S - 2, F, a }, 1, s > 0 && k == 1 ? win() : spec(half, P::WALL)); // east
            }
            // lit: eight lantern posts in a ring, the middle left open to fight in (a light reaches 30 voxels,
            // LightBake.h: one on the ceiling would leave the floor dark)
            for (glm::ivec2 c : { glm::ivec2(22, 14), glm::ivec2(36, 14), glm::ivec2(50, 14), glm::ivec2(22, 36),
                                  glm::ivec2(50, 36), glm::ivec2(22, 58), glm::ivec2(36, 58), glm::ivec2(50, 58) }) {
                BlueprintPart l; l.type = "lantern_post"; l.at = { c.x, F, c.y }; l.rot = c.y < 36 ? 2 : 0; b.parts.push_back(l);
            }
            // the floor above (the last: the roof), with the stair's gap on this room's side
            const int top = F + P::WALL, sx = TowerPlan::stripX(s);
            const int r0 = P::STRIP_LO, r1 = P::STRIP_LO + P::STRIP_LEN;     // (the gap along z)
            if (sx == P::STRIP_LO) {          // west: the wall's top, the gap, the rest
                part("grey_pavers_floor_8", { 0, top, r0 }, 0, spec(3, 0, P::STRIP_LEN));
                part("grey_pavers_floor_8", { sx + P::STRIP_W, top, 0 }, 0, spec(P::S - sx - P::STRIP_W, 0, P::S));
                part("grey_pavers_floor_8", { 0, top, 0 }, 0, spec(sx + P::STRIP_W, 0, r0));
                part("grey_pavers_floor_8", { 0, top, r1 }, 0, spec(sx + P::STRIP_W, 0, P::S - r1));
            } else {                           // east, mirrored
                part("grey_pavers_floor_8", { P::S - 3, top, r0 }, 0, spec(3, 0, P::STRIP_LEN));
                part("grey_pavers_floor_8", { 0, top, 0 }, 0, spec(sx, 0, P::S));
                part("grey_pavers_floor_8", { sx, top, 0 }, 0, spec(P::S - sx, 0, r0));
                part("grey_pavers_floor_8", { sx, top, r1 }, 0, spec(P::S - sx, 0, P::S - r1));
            }
            // the stair: plank treads from the floor's far end up to the gap's near end
            for (int t = 1; t <= P::TREADS; t++)
                part("weathered_boards_floor_8", { sx, F + 3 * t - 2, r1 - 3 * t }, 0, spec(P::STRIP_W, 0, 3));
        }
        // the roof's parapet: a low wall round its edge
        const int R = P::FOUND + P::STORIES * P::STORY;          // the roof's top
        for (int k = 0; k < 2; k++) {
            const int a = k * half;
            part("grey_ashlar_wall_8", { a, R, 0 }, 0, spec(half, P::PARAPET));
            part("grey_ashlar_wall_8", { a, R, P::S - 2 }, 0, spec(half, P::PARAPET));
            part("grey_ashlar_wall_8", { 0, R, a }, 1, spec(half, P::PARAPET));
            part("grey_ashlar_wall_8", { P::S - 2, R, a }, 1, spec(half, P::PARAPET));
        }
        T.stash = glm::ivec3(P::S / 2 + 8, R, 8);
        // the crew: away from the stairs and the posts, facing the way in
        const int G = P::FOUND, F2 = G + P::STORY, F3 = G + 2 * P::STORY;
        T.crew = {
            { "bandit", { 30, G, 30 } }, { "bandit", { 50, G, 20 } }, { "bandit", { 46, G, 50 } },
            { "bandit", { 34, F2, 20 } }, { "bandit", { 30, F2, 48 } }, { "bandit_archer", { 20, F2, 10 } },
            { "bandit_brute", { 36, F3, 36 } }, { "bandit", { 26, F3, 20 } }, { "bandit_archer", { 46, F3, 60 } },
            { "bandit_captain", { 36, R, 40 } }, { "bandit_archer", { 60, R, 60 } },
        };
        return T;
    }
    // Where the tower goes: its low corner, its turn and the way its door faces (toward the road).
    struct TowerSite { glm::ivec3 lo{ 0 }; int q = 0; glm::ivec2 out{ 0, 1 }; };
    static TowerSite planTower(const SliceGenerator& sg, const SliceGenerator::Site& st, const Blueprint& bp) {
        using P = TowerPlan;
        TowerSite W;
        float best = 1e30f;
        for (glm::ivec2 d : { glm::ivec2(0, -1), glm::ivec2(1, 0), glm::ivec2(0, 1), glm::ivec2(-1, 0) }) {
            float ry = 0.0f;
            const float r = sg.roadAt((float)(st.at.x + d.x * 80), (float)(st.at.z + d.y * 80), ry);
            if (r < best) { best = r; W.out = d; }
        }
        W.q = (dirIndex(W.out) - bp.front) & 3;
        int level = -1;
        for (int dz = -P::S / 2; dz <= P::S / 2; dz += 6) for (int dx = -P::S / 2; dx <= P::S / 2; dx += 6)
            level = std::max(level, sg.column(st.at.x + dx, st.at.z + dz).ground + 1);
        W.lo = glm::ivec3(st.at.x - P::S / 2, level - 9, st.at.z - P::S / 2);     // (its foundation 1 ft out of the ground)
        return W;
    }
    // a point in the tower's own (unturned) frame to the world, as Blueprint::plan turns
    static glm::ivec3 towerToWorld(const TowerSite& W, glm::ivec3 l) {
        const int S = TowerPlan::S;
        glm::ivec2 t;
        switch (W.q & 3) {
        case 1:  t = { S - 1 - l.z, l.x }; break;
        case 2:  t = { S - 1 - l.x, S - 1 - l.z }; break;
        case 3:  t = { l.z, S - 1 - l.x }; break;
        default: t = { l.x, l.z }; break;
        }
        return glm::ivec3(W.lo.x + t.x, W.lo.y + l.y, W.lo.z + t.y);
    }
    bool placeTower(const SliceGenerator& sg, const SliceGenerator::Site& st) {
        if (!editor || !structs) return false;
        TowerPlan T = towerPlan();
        using P = TowerPlan;
        const TowerSite W = planTower(sg, st, T.bp);
        const glm::ivec3 lo = W.lo; const int q = W.q; const glm::ivec2 out = W.out;
        const int level = lo.y + 9;
        BlueprintStyle style; style.sitePrep = true;
        auto placements = T.bp.plan(lo, q, &style);
        {   // trees and plants out of its way (anything not ground inside its box, and a little round it)
            glm::ivec3 a, b;
            Blueprint::extent(placements, a, b);
            EditBatch e; e.source = EditSource::Script; e.label = "clear for the tower"; e.undoable = false;
            for (int y = lo.y; y <= b.y + 24; y++)
                for (int z = a.z - 4; z <= b.z + 4; z++) for (int x = a.x - 4; x <= b.x + 4; x++) {
                    const bool inside = x >= a.x && x <= b.x && z >= a.z && z <= b.z;
                    if (!inside && y < lo.y + P::FOUND) continue;
                    const uint16_t id = world->typeAtVoxel(x, y, z);
                    if (id == BLOCK_AIR) continue;
                    if (!inside && terrain::isGround(id) && y < level + 2) continue;   // (the ground round it stays; under it the foundation goes in)
                    e.set(x, y, z, BLOCK_AIR);
                }
            editor->submit(std::move(e));
            editor->flush();
        }
        std::string why;
        const auto made = T.bp.paste(*structs, *editor, &chests, placements, EditSource::Script, &style, &why);
        std::cout << "Vertical Slice: the bandit tower, " << made.size() << " of " << placements.size() << " pieces"
                  << (why.empty() ? std::string() : " (" + why + ")") << "\n";
        if (made.size() < placements.size() * 9 / 10) return true;    // (cleared already: not again every tick)
        auto toWorld = [&](glm::ivec3 l) { return towerToWorld(W, l); };
        // the captain's stash on the roof (bandit_stash: its loot rolls when it's first opened)
        if (uint16_t t = gStructures.find("bandit_stash")) {
            const glm::ivec3 w = toWorld(T.stash);
            structs->place(t, w, q, EditSource::Script, 0);
        }
        const glm::vec3 face((float)out.x, 0.0f, (float)out.y);
        for (const auto& [type, l] : T.crew) {
            const glm::ivec3 w = toWorld(l);
            sim.npcs().spawn(type, glm::vec3((float)w.x + 0.5f, (float)w.y, (float)w.z + 0.5f), face);
        }
        return true;
    }
    // A Dungeon world's markers (dungeon/Run.h): spawners, coffins, the
    // boss, chests, secret walls. Every tick; not on a client. What it
    // returns is for the game to show (particles, a line)
    std::vector<dungeon::Run::Effect> tickDungeon(const std::vector<Human*>& players, float dt = 1.0f / 60.0f) {
        if (!dungeonRun || !world || !structs || !editor) return {};
        return dungeonRun->tick(players, sim, *world, *structs, chests, *editor, dt);
    }
    const dungeon::Run* dungeon() const { return dungeonRun.get(); }
    // A world trigger that ends an instance the way a dungeon's boss does (Realm::beaten: what's left of its
    // clock drops to portals.toml `after_boss` minutes). For the slice's golden pole and anything like it:
    // call it once the thing is done; PortalDirector::tick picks it up. 'why' is said first ("The pole is
    // yours. ").
    bool instanceFinished = false;
    std::string instanceFinishedWhy;
    void finishInstance(const std::string& why) { if (!instanceFinished) { instanceFinished = true; instanceFinishedWhy = why; } }
    const std::vector<TerrainGenerator::VillageSite>& villageSites() const { return sites; }
    bool villageBuilt(size_t i) const { return i < sitesBuilt.size() && sitesBuilt[i]; }

    // ── Saving ────────────────────────────────────────────
    // extra(folder): anything else to write into the same
    // staging folder (the game's player file and far-view
    // memory; the server's player files)
    bool save(bool commit, const std::function<void(const std::string& stageFolder)>& extra = nullptr) {
        if (!world) return false;
        if (editor) editor->flush();
        std::string stage = savestage::stageDir(path).string();
        std::filesystem::create_directories(stage);
        int chunks = 0;
        for (int cx = 0; cx < world->sizeX(); cx++)
            for (int cz = 0; cz < world->sizeZ(); cz++) {
                if (!world->isDirty(cx, cz)) continue;
                Chunk* c = world->getChunk(cx, cz);
                if (!c) continue;
                std::filesystem::path rel = WorldSaveManager::chunkPath("", cx, cz).relative_path();
                ChunkLoader::save(*c, savestage::writePath(path, rel), cx, 0, cz);
                world->clearDirty(cx, cz);
                chunks++;
            }
        bool ok = true;
        if (structs) ok = structs->save(stage) && ok;
        ok = chests.save(stage) && ok;
        if (wood) ok = wood->save(stage) && ok;
        sim.npcs().save(stage + "/npcs.dat");
        { std::ofstream tf(stage + "/time.txt"); tf << sim.day.time << " " << sim.day.day << "\n"; }
        if (plans) plans->save(stage + "/plans.dat");          // buildings kept as plans
        if (farms) farms->save(stage + "/farms.dat");          // what grows in their farms
        economy.save(stage + "/economy.dat");                   // road villages' daily work
        if (dynamic_cast<const SkyGenerator*>(gen.get()) || dynamic_cast<const ValleyGenerator*>(gen.get()) ||
            dynamic_cast<const SliceGenerator*>(gen.get())) {   // the sky world's bowl; the valley's climb; the slice's places
            std::ofstream sf(stage + "/sky.dat");
            if (sky.bonfire) sf << "bonfire\n";
            if (sky.kingSpawned) sf << "king " << sky.kingId << "\n";
            if (sky.kingDown) sf << "king_down\n";
            if (sky.home) sf << "home\n";
            if (sky.starterBonfire) sf << "starter_bonfire\n";
            if (sky.market) sf << "market\n";
            if (sky.bankChest) sf << "bank_chest\n";
            if (sky.tradeChest) sf << "trade_chest\n";
            if (sky.radio) sf << "radio\n";
            if (sky.cookingPot) sf << "cooking_pot\n";
            if (sky.valleyPlaced) sf << "valley " << sky.valleyPlaced << "\n";
            if (sky.slicePlaced) sf << "slice " << sky.slicePlaced << "\n";
        }
        {   // the village sites built so far
            std::ofstream vf(stage + "/villages.dat");
            for (size_t i = 0; i < sites.size(); i++) if (sitesBuilt[i]) vf << sites[i].at.x << " " << sites[i].at.y << "\n";
        }
        if (dungeonRun) ok = dungeonRun->save(stage) && ok;
        if (extra) extra(stage);
        if (chunks) std::cout << "Saved " << chunks << " chunks" << (commit ? "" : " (checkpoint)") << "\n";
        if (commit) ok = savestage::commit(path) && ok;
        return ok;
    }

    // Let go of the world without saving (save first if wanted)
    void close() {
        if (world || physics) sim.detachWorld();
        wood.reset();
        dungeonRun.reset();
        structs.reset();
        plans.reset();
        chests.clear();
        if (editor) editor->onEdit = nullptr;
        editor.reset();
        physics.reset();
        world.reset();
        gen.reset();
        path.clear();
        worldName.clear();
        portals.clear();
        sim.portals = nullptr;
    }

private:
    std::string path, worldName;
    std::vector<Spawners::Placed> placed;
    std::vector<glm::vec3> built;              // every piece anyone built (syncSpawners), for roaming spawns
    std::vector<TerrainGenerator::VillageSite> sites;   // the generator's village sites
    std::vector<bool> sitesBuilt;                        // … built yet (villages.dat)
    std::unique_ptr<dungeon::Run> dungeonRun;            // a Dungeon world's markers (dungeon.dat)
};
