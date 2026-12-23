#pragma once
#include <algorithm>
#include <string>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include "../chunk/Chunk.h"
#include "../chunk/ChunkManager.h"
#include "../chunk/ChunkLoader.h"
#include "../game/GameMode.h"
#include "../worldgen/WorldType.h"
#include <functional>
#include <ostream>

// Worlds live in one of two folders:
//   saves/       ordinary worlds; saved every few minutes
//                (Settings → Auto save) and on leaving
//   devworlds/   dev worlds: stages for showcases and tests
//                (enemies, items, spawners). Never saved by
//                themselves: Esc → Save keeps what's there,
//                Quit without saving throws the visit away.
//                They can be copied into new worlds (New World
//                → Start: Copy a dev world).
class WorldSaveManager {
public:
    static const char* rootFor(bool dev) { return dev ? "devworlds" : "saves"; }

    // The worlds in a folder (folders holding a world.vxrp), sorted
    static std::vector<std::string> list(bool dev);
    // 'name', or 'name 2', 'name 3' … if that's taken in the folder
    static std::string uniqueName(bool dev, const std::string& name) {
        std::string n = name;
        for (int i = 2; std::filesystem::exists(std::string(rootFor(dev)) + "/" + n); i++)
            n = name + " " + std::to_string(i);
        return n;
    }
    // A whole world copied to a new one (another folder or name):
    // its chunks, structures, NPCs, player and all. Returns false
    // with a reason if it can't.
    static bool copyWorld(bool srcDev, const std::string& src, bool dstDev, const std::string& dst, std::string& why);

    bool isDevWorld() const { return worldDev; }

    // Start a brand new world. If a save with this name
    // already exists its chunk files are removed — they
    // belong to the old world and would otherwise be loaded
    // into the new one.
    //   mode — the game mode players start in whenever this
    //          world is opened
    //   type, size — world type and its size in chunks
    bool createWorld(const std::string& name, uint64_t seed,
                     GameMode mode, WorldType type, int size, int biome = -1,
                     TerrainStyle terrain = TerrainStyle::GuidedRivers,
                     const WorldGenParams& params = WorldGenParams(),
                     const FlatOptions& flat = FlatOptions(), bool dev = false);

    bool loadWorld(const std::string& name, bool dev = false);

    // A world's settings from any folder holding its world.vxrp
    // (a client keeps the server's in servercache/<server>/)
    bool loadFolder(const std::string& folder);

    // Only chunks the player has changed are written. Every
    // other chunk is rebuilt from the seed on load, so a save
    // stays small no matter how much of the world was visited.
    void saveDirtyChunks(ChunkManager& world);

    // ── Player file ───────────────────────────────────────
    // saves/<world>/player.dat — plain "key=value" lines:
    // position, mode, health, both inventories, dev tool
    // settings. 'write' fills the file; 'read' is handed
    // each key and value. Written to a temporary file first
    // and then renamed, so a crash mid-save cannot leave a
    // half-written player file behind.
    bool savePlayer(const std::function<void(std::ostream&)>& write) const;

    // Returns false if this world has no player file yet
    // (a new world, or one saved before player files existed)
    bool loadPlayer(const std::function<void(const std::string&,
                                             const std::string&)>& read) const;

    // Folder of the open world, e.g. "saves/myworld" or "devworlds/arena"
    const std::string& getWorldPath() const { return worldPath; }

    // Where a chunk's save file lives. Static and takes the
    // world folder by value so worker threads can call it.
    static std::filesystem::path chunkPath(
            const std::string& worldFolder, int cx, int cz) {
        return worldFolder + "/chunks/c_"
            + std::to_string(cx) + "_0_"
            + std::to_string(cz) + ".vxrp";
    }

    uint64_t    getSeed()  const { return worldSeed; }
    GameMode    getDefaultMode() const { return defaultMode; }
    WorldType   getWorldType() const { return worldType; }
    // Roaming enemy spawns (sim/Roaming.h): "roaming=on|off" in
    // world.vxrp; left out, on for a shaped or classic world, off for a
    // flat one or a dev world (a stage). Console `roaming on|off`
    bool getRoamingSpawns() const {
        if (worldRoaming >= 0) return worldRoaming == 1;
        return !worldDev && worldType != WorldType::Flat && worldType != WorldType::Dungeon && worldType != WorldType::Starter && worldType != WorldType::Slice && !isSlice2(worldType)
            && worldType != WorldType::Pocket;   // (the starter island: a safe hub; the slice: no mobs yet; a corrupted pocket: its boss alone, and roamers spawned past its island hung in the void)
    }
    bool roamingChosen() const { return worldRoaming >= 0; }     // someone set it (else it's the type's)
    bool setRoamingSpawns(bool on) { worldRoaming = on ? 1 : 0; return saveDescriptor(); }
    // Planned sites and trails (worldgen/ValleyGenerator.h plan): "plan=on|off"
    // in world.vxrp. On for a valley made since 2026-12-02 (portals.toml
    // `plan` can say no); left out (older saves), off: their sites are placed
    // at runtime as before, so none is ever half stamped. Console `valleyplan`
    bool getPlannedSites() const { return worldPlan == 1; }
    bool setPlannedSites(bool on) { worldPlan = on ? 1 : 0; return saveDescriptor(); }
    // A valley's style (worldgen/ValleyChart.h Style): "valley=northeast|canyon"
    // in world.vxrp; a new valley's by its seed (valley::styleForSeed); left
    // out (a valley from before styles), the Northeast, as it was made
    int  getValleyStyle() const { return worldValley < 0 ? valley::STYLE_NORTHEAST : worldValley; }
    // A valley's banks: "banks=flush" in world.vxrp (made since 2026-12-03: a bank's lip at its
    // water's top); left out (older), a voxel over it, as they were made
    bool getFlushBanks() const { return worldBanks == 1; }
    // Plants, bushes, logs and stones on dry land (TerrainGenerator::setLandPlants): "landplants=off" in
    // world.vxrp leaves them out; not said, on. New World > Extras > Plants, portals.toml land_plants, console
    // `landplants on|off` (from the next time the world is opened: chunks changed by hand keep theirs)
    bool getLandPlants() const { return worldLandPlants != 0; }
    bool setLandPlants(bool on) { worldLandPlants = on ? 1 : 0; return saveDescriptor(); }
    // A pocket world's far island and its course (worldgen/PocketCourse.h): "course=<numbers>" ("": none)
    const std::string& getCourse() const { return worldCourse; }
    bool setCourse(const std::string& c) { worldCourse = c; return saveDescriptor(); }
    // A portal by the spawn (game/Gate.h, world/Realm.h): "portal=on|off"
    // in world.vxrp; left out, on for any world but a dungeon (an
    // instance has its own gates) or a dev world. New World > Portal
    bool getSpawnPortal() const {
        if (worldPortal >= 0) return worldPortal == 1;
        return !worldDev && worldType != WorldType::Dungeon;
    }
    bool setSpawnPortal(bool on) { worldPortal = on ? 1 : 0; return saveDescriptor(); }
    int         getWorldBiome() const { return worldBiome; }
    TerrainStyle getTerrainStyle() const { return worldTerrain; }
    const WorldGenParams& getGenParams() const { return worldParams; }
    const FlatOptions& getFlatOptions() const { return worldFlat; }
    int         getWorldSize() const { return worldSize; }
    std::string getName()  const { return worldName; }
    bool        isLoaded() const { return !worldPath.empty(); }

private:
    std::string worldPath;
    std::string worldName;
    uint64_t    worldSeed = 42;
    GameMode    defaultMode = GameMode::Survival;
    WorldType   worldType   = WorldType::Classic;
    int         worldSize   = CLASSIC_WORLD_SIZE;
    int         worldBiome  = -1;     // single-biome worlds
    TerrainStyle worldTerrain = TerrainStyle::GuidedRivers;
    WorldGenParams worldParams;
    FlatOptions    worldFlat;          // flat worlds
    bool           worldDev = false;   // in devworlds/
    int            worldRoaming = -1;  // roaming spawns: 1 on, 0 off, -1 the type's default
    int            worldPortal = -1;   // a portal at the spawn: 1 on, 0 off, -1 the default
    int            worldPlan = -1;     // planned sites and trails: 1 on, 0 off, -1 not said (off)
    int            worldValley = -1;   // a valley's style (valley::Style), -1 not said (the Northeast)
    int            worldBanks = -1;    // a valley's banks: 1 flush with the water, 0 or -1 (not said) a voxel over

    std::string    worldCourse;
    int            worldLandPlants = -1;   // plants and decor on dry land: 0 none, 1 or -1 (not said) as usual

    bool saveDescriptor();

    bool loadDescriptor();
};

// (no global one: every open world has its own, GameSession::info)
