#pragma once
#include "../world/ValleyPlan.h"
#include "../world/TrailSpawns.h"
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
#include "../world/Corruption.h"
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
    std::unique_ptr<GroundItems>      ground;      // every item lying about (world/GroundItems.h, drops.dat)
    std::function<void(const std::string&)> log = [](const std::string&) {};
    std::string recovered;      // what begin() did about an interrupted save ("" = nothing)

    bool open() const { return (bool)world; }
    const std::string& folder() const { return path; }

    // ── Opening ───────────────────────────────────────────
    bool begin(const std::string& name, bool dev);
    // A new world: made on disk, then opened like any other
    bool beginNew(const std::string& name, uint64_t seed, GameMode mode, WorldType type, int size, int biome,
                  TerrainStyle terrain, const WorldGenParams& params, const FlatOptions& flat, bool dev);
    void buildGenerator() {
        gen = makeGenerator(info.getWorldType(), info.getSeed(), info.getWorldSize(),
                            info.getWorldBiome(), info.getTerrainStyle(), path + "/terrain.bake",
                            info.getGenParams(), info.getFlatOptions(), info.getValleyStyle(), info.getFlushBanks());
        gen->setLandPlants(info.getLandPlants());
        if (auto* pg = dynamic_cast<PocketGenerator*>(gen.get())) pg->setCourse(info.getCourse());
        planValley(gen.get(), info.getPlannedSites());   // (a planned valley: its sites and trails in its land)
    }
    // the name it was opened by ("<world>" or "<world>/instances/<id>")
    const std::string& name() const { return worldName; }
    // a client's copy of a server's world (filled by a ClientWorld)
    void nameRemote(const std::string& n) { worldName = n; }
    void attach();

    // A server's world, mirrored (client/ClientWorld.h builds gen,
    // world, physics, editor and structs here): the local simulation
    // runs on it for this player's own prediction. Nothing is saved.
    void attachRemote(const std::string& cacheFolder);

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

    // The safe islands: the Starter fish island and the Caribbean. Played with a character, no enemies turn up on them
    // (Eddie, 2026-12-22: "The starter Island and Caribbean island should have mobs turned off in our character selected
    // mode"); a World Generator world keeps what its Enemies row says. Asked every frame, done once each time the world's
    // opened, so the console's `roaming on` still works till then. chosen: over the world's own setting too (a character's
    // island made before this has it on); a server keeps a setting its owner made
    bool safeIsland() const { return info.getWorldType() == WorldType::Starter || info.getWorldType() == WorldType::Caribbean; }
    void keepPeace(bool chosen) {
        if (!peaceDue) return;
        peaceDue = false;
        if (!safeIsland() || (!chosen && info.roamingChosen())) return;
        sim.roaming.enabled = false;
        sim.roaming.clear(sim.npcs());                          // (and those that were about when it was saved)
    }
    bool peaceDue = false;                                      // attached, not settled yet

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
        tickCorruption(dt);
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
    void tickFarms(float dt);

    void tickVillages(const std::vector<glm::vec3>& players, const std::function<void(const std::string&)>& say = nullptr);
    // ── The sky world's bowl (worldgen/SkyGenerator.h Sites) ──
    // Once a player comes near and the ground has loaded: the bonfire is
    // built just inside the pass, and the Mushroom King set in front of
    // the mine's mouth. When he falls, the boards across the mine come
    // down (ROADMAP Mushroom Islands phase 1, steps 6 and 7). Kept in
    // sky.dat. Not on a client: its server does it.
    struct SkyState { bool bonfire = false, kingSpawned = false, kingDown = false; uint64_t kingId = 0;
                      bool moonSpawned = false, moonDown = false; uint64_t moonId = 0;    // (the moon serpent: tickMoon)
                      bool home = false, starterBonfire = false, market = false, bankChest = false, tradeChest = false, radio = false, cookingPot = false; uint32_t homePlan = 0;   // (the starter island's: tickStarter)
                      uint32_t valleyPlaced = 0;                   // (the River Valley's climb: one bit per ValleyGenerator site placed)
                      uint32_t slicePlaced = 0;
                      std::vector<trails::Live> trails; };                 // (the Vertical Slice: one bit per SliceGenerator place built)
    SkyState sky;
    void tickSky(const std::vector<glm::vec3>& players, const std::function<void(const std::string&)>& say = nullptr);
    // ── The starter island (worldgen/StarterGenerator.h) ──
    // Once its ground has loaded: the bonfire by the spawn, and the home
    // by the lake (homegen: a small one, its door to the lake; built as
    // a plan, so the hammer can change it later). Kept in sky.dat. Not
    // on a client: its server does it.
    // The Caribbean's bonfire, on its beach, whenever it isn't there (worlds from before it had one too)
    void tickCoast();
    bool coastFire = false;
    void tickStarter();
    // ── The River Valley's climb (worldgen/ValleyGenerator.h sites) ──
    // Each site, once a player comes near and its ground has loaded: a
    // bonfire at the start of each tier, slime dens low down, bandit
    // camps by the water (harder the higher), graves up high. Kept in
    // sky.dat. Not on a client: its server does it.
    void tickValley(const std::vector<glm::vec3>& players);
    // ── The Vertical Slice's places (worldgen/SliceGenerator.h placeSites) ──
    // Each once a player comes near and its ground has loaded: a bonfire by
    // every lake, the fishing shack (the fish market) on the starter lake's
    // ring road, a stone post at each landmark (placeholders). Kept in sky.dat.
    // Not on a client: its server does it. (Claude, 2026-12-04)
    void tickSlice(const std::vector<glm::vec3>& players);
    // ── The Mushroom King's clearing (Claude, 2026-12-20; Eddie: "yeah build the clearing with the
    // mushroom king") ── On landmark 4's site (SliceGenerator::kingSpot, levelled): giant glowing
    // mushrooms round the edge, two standing stones either side of the way in from the road, and the
    // King in the middle, facing it (kept in sky.dat like the sky world's: kingId, kingDown: once
    // beaten he stays dead). What he leaves is his npcs.toml `prize`.
    void placeClearing(const SliceGenerator& sg, const SliceGenerator::Site& st);
    void tickKing(const SliceGenerator& sg, const std::vector<glm::vec3>& players);
    // ── The moon serpent (Claude, 2026-12-22; Eddie: "another serpent like this would be good") ── In the
    // mystery lake, once a player comes near and it has loaded: calm unless it's hurt (npc/Serpent.h), so it's
    // there to be met, not beaten; beaten, it's gone (sky.dat moon, moon_down)
    void tickMoon(const SliceGenerator& sg, const std::vector<glm::vec3>& players);
    // ── Who waits along the trails (world/TrailSpawns.h, trail_spawns.toml) ── (Claude, 2026-12-20)
    // Each group once a player comes within TRAIL_WAKE (past where bodies are drawn) and its ground
    // has loaded; all fallen: back after its respawn, once nobody is near. Changed in the file: the
    // old one goes, the new one comes. Kept in sky.dat.
    static constexpr float TRAIL_WAKE = 300.0f, TRAIL_UNSEEN = 240.0f;
    void tickTrails(const SliceGenerator& sg, const std::vector<glm::vec3>& players);
    std::vector<trails::Trail> trailList; std::vector<trails::Placed> trailPlaces;
    int trailRevision = -1, trailResets = 0; float trailAt = -1.0f;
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
    ShackPlan planShack(const SliceGenerator& sg, const SliceGenerator::Site& st, const Blueprint& bp) const;
    bool placeShack(const SliceGenerator& sg, const SliceGenerator::Site& st);
    // The pier as a blueprint of its own made here: one plank floor 4 ft wide and the pier's
    // length, and posts from the ground (or the lake's bed) up to it every 4 ft along each side
    void placePier(const SliceGenerator& sg, const ShackPlan& P);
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
    static TowerPlan towerPlan();
    // Where the tower goes: its low corner, its turn and the way its door faces (toward the road).
    struct TowerSite { glm::ivec3 lo{ 0 }; int q = 0; glm::ivec2 out{ 0, 1 }; };
    static TowerSite planTower(const SliceGenerator& sg, const SliceGenerator::Site& st, const Blueprint& bp);
    // a point in the tower's own (unturned) frame to the world, as Blueprint::plan turns
    static glm::ivec3 towerToWorld(const TowerSite& W, glm::ivec3 l);
    bool placeTower(const SliceGenerator& sg, const SliceGenerator::Site& st);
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
    std::unique_ptr<corruption::Spread> corruptSpread;     // (the copying while it spreads)
    std::vector<glm::ivec2> corruptOrder;                  // (the chunks, in the spiral's order)
    size_t corruptNext = 0;                                // (the next one to start)
    std::string corruptFolder;                             // (the pocket's folder)
    bool instanceFinished = false;
    std::string instanceFinishedWhy;
    // A chest opened (E on it, here or by a client on a server): if it's a world's loot chest never opened before,
    // everything it holds floats out round it as treasure, and true (Eddie, 2026-12-20: chest finds as treasure;
    // "Everything floats out"). One a player built, or opened before, opens as a chest (false)
    bool burstChest(uint32_t id);
    void finishInstance(const std::string& why) { if (!instanceFinished) { instanceFinished = true; instanceFinishedWhy = why; } }
    // ── The corruption (world/Corruption.h) ───────────────
    // Here: the golden pole touched, the ground round it copied into a
    // pocket world. In a pocket: the world it came from, its boss
    corruption::State corruption;
    // Start it: 's' says where, how big and which pocket (its instance made
    // already, its folder 'pocketFolder'); false if one's already begun here
    //   course  the pocket's far island (worldgen/PocketCourse.h): its door's platform and lane go into the copy
    // The pocket opened from here has closed, its sky with it: the hour it leaves behind (portals.toml ends_at)
    void pocketSkyEnds();
    bool beginCorruption(const corruption::State& s, const std::string& pocketFolder, const pocket::Course& course = pocket::Course());
    // In a pocket with a far island: its course (null: none), the door kept standing, its portal there while it's
    // open, falls from the stones caught
    const pocket::Course* course() const {
        const auto* g = dynamic_cast<const PocketGenerator*>(gen.get());
        return g && g->course.on ? &g->course : nullptr;
    }
    void tickCourse(float dt);
    // ... and its second door's sky rooms (worldgen/PocketArena.h): the door, the portals from room to room as each
    // is won, the fights (portals.toml `arena`), started when someone comes in and put back when everyone's gone,
    // and the prize in the last
    void tickArena(float dt);
    struct ArenaRun { int wave = -1; float wait = 0.0f, empty = 0.0f; bool resting = false; std::vector<EntityId> alive; };
    std::vector<ArenaRun> arenaRuns, duelRuns;
    // one set of rooms (the sky rooms, or the duel's one: isDuel), every 0.1 s
    void tickRooms(const pocket::Arena& a, bool isDuel, float step);
    float arenaCheck = 0.0f;
    // The fountain's doors (docs/world/corruption.md "Choosing a door"): door 'which' (1 the far island, 2 the sky
    // rooms, 3 the duel) standing at 'at'. Its offering (one of 'prizes', by 'seed') said as someone first comes near;
    // the first opened is chosen and any other opened is shut again. True: it stands open (and may)
    bool doorChoice(int which, const StructureInstance* d, glm::ivec3 at, const std::vector<std::string>& prizes, uint32_t seed);
    // A door's gift taken from where it waited ('at'): the pocket's won. It closes a moment later, the fountain spent
    void giftTaken(int which, glm::vec3 at);
    uint32_t giftId[4] = { 0, 0, 0, 0 };                   // (each door's gift's GroundItems record, by door: 0 not known yet)
    std::vector<int> offered, gifted;                      // (the doors whose offering has been said, whose gift was taken)
    float pocketWin = -1.0f;                               // (won: s until it closes)
    // What's said to everyone in this world (the sky rooms' waves): main.cpp and RealmServer take them
    std::vector<std::string> notices;
    // the door in an arch at 'door' facing 'dir' (PocketCourse.h), put there if it isn't; null until its ground's here
    const StructureInstance* archDoor(glm::ivec3 door, glm::ivec2 dir);
    pocket::Course corruptCourse;                          // (the spread's: what beginCorruption was given)
    std::unordered_map<EntityId, std::pair<int, float>> courseStood;   // (the stone each player last stood by, and how high)
    float courseCheck = 0.0f;
    // Set once the spread is done (main.cpp takes it: the pocket opens, those inside go in)
    bool corruptionOpened = false;
    bool pocketFixture = false;                            // (a pocket with no boss: its fountain found or made)
    // The spread's copying, and the pocket's boss
    void tickCorruption(float dt);
    const std::vector<TerrainGenerator::VillageSite>& villageSites() const { return sites; }
    bool villageBuilt(size_t i) const { return i < sitesBuilt.size() && sitesBuilt[i]; }

    // ── Saving ────────────────────────────────────────────
    // extra(folder): anything else to write into the same
    // staging folder (the game's player file and far-view
    // memory; the server's player files)
    bool save(bool commit, const std::function<void(const std::string& stageFolder)>& extra = nullptr);

    // Let go of the world without saving (save first if wanted)
    void close();

private:
    std::string path, worldName;
    std::vector<Spawners::Placed> placed;
    std::vector<glm::vec3> built;              // every piece anyone built (syncSpawners), for roaming spawns
    std::vector<TerrainGenerator::VillageSite> sites;   // the generator's village sites
    std::vector<uint32_t> pendingShops; // generated fitting IDs awaiting loaded terrain
    uint32_t shopCheck = 0;             // (tickVillages calls: the queue is tried every 60th)
    std::vector<bool> sitesBuilt;                        // … built yet (villages.dat)
    std::unique_ptr<dungeon::Run> dungeonRun;            // a Dungeon world's markers (dungeon.dat)
};
