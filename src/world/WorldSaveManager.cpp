// WorldSaveManager.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "WorldSaveManager.h"

auto WorldSaveManager::list(bool dev) -> std::vector<std::string> {
        std::vector<std::string> out;
        std::error_code ec;
        if (!std::filesystem::exists(rootFor(dev), ec)) return out;
        for (auto& e : std::filesystem::directory_iterator(rootFor(dev), ec))
            if (e.is_directory() && std::filesystem::exists(e.path() / "world.vxrp"))
                out.push_back(e.path().filename().string());
        std::sort(out.begin(), out.end());
        return out;
    }

auto WorldSaveManager::copyWorld(bool srcDev, const std::string& src, bool dstDev, const std::string& dst, std::string& why) -> bool {
        std::filesystem::path from = std::string(rootFor(srcDev)) + "/" + src;
        std::filesystem::path to   = std::string(rootFor(dstDev)) + "/" + dst;
        std::error_code ec;
        if (!std::filesystem::exists(from / "world.vxrp")) { why = "no world '" + src + "'"; return false; }
        if (std::filesystem::exists(to)) { why = "'" + dst + "' already exists"; return false; }
        std::filesystem::create_directories(to.parent_path(), ec);
        std::filesystem::copy(from, to, std::filesystem::copy_options::recursive, ec);
        if (ec) { why = ec.message(); return false; }
        // its own name in its descriptor
        std::ifstream in(to / "world.vxrp");
        std::vector<std::string> lines;
        for (std::string l; std::getline(in, l);) lines.push_back(l.rfind("name=", 0) == 0 ? "name=" + dst : l);
        in.close();
        std::ofstream out(to / "world.vxrp");
        for (auto& l : lines) out << l << "\n";
        return true;
    }

auto WorldSaveManager::createWorld(const std::string& name, uint64_t seed,
                     GameMode mode, WorldType type, int size, int biome,
                     TerrainStyle terrain,
                     const WorldGenParams& params,
                     const FlatOptions& flat, bool dev) -> bool {
        worldParams = params;
        worldFlat   = flat;
        worldDev    = dev;
        worldRoaming = -1;                // its type's default (getRoamingSpawns)
        worldPortal = -1;
        worldCourse.clear();
        worldLandPlants = -1;
        worldPlan   = type == WorldType::Valley ? 1 : -1;   // (a new valley is planned; old saves have no line: off)
        worldValley = type == WorldType::Valley ? valley::styleForSeed(seed) : -1;   // (its style by its seed; old saves: the Northeast)
        worldBanks  = type == WorldType::Valley ? 1 : -1;   // (a new valley's banks are flush with its water; old saves: a voxel over)
        worldName   = name;
        worldBiome  = biome;
        worldTerrain = terrain;
        worldSeed   = seed;
        defaultMode = mode;
        worldType   = type;
        worldSize   = worldSizeFor(type, size);
        worldPath = std::string(rootFor(dev)) + "/" + name;
        std::error_code ec;
        std::filesystem::path chunkDir = worldPath + "/chunks";
        std::filesystem::create_directories(chunkDir, ec);

        // Remove only chunk files (*.vxrp) — nothing else
        std::vector<std::filesystem::path> stale;
        for (auto& e : std::filesystem::directory_iterator(
                           chunkDir, ec)) {
            if (e.is_regular_file() &&
                e.path().extension() == ".vxrp")
                stale.push_back(e.path());
        }
        for (auto& f : stale) std::filesystem::remove(f, ec);
        // …and the old world's player and structures
        std::filesystem::remove(worldPath + "/player.dat", ec);
        std::filesystem::remove(worldPath + "/structures.dat", ec);

        return saveDescriptor();
    }

auto WorldSaveManager::loadWorld(const std::string& name, bool dev) -> bool {
        worldDev  = dev;
        worldPath = std::string(rootFor(dev)) + "/" + name;
        worldName = name;
        // Saves made before worlds had a mode have no
        // "mode=" line and open in Survival
        defaultMode = GameMode::Survival;
        // Saves from before world types are Classic
        worldType = WorldType::Classic;
        worldSize = CLASSIC_WORLD_SIZE;
        worldBiome = -1;
        // worlds from before erosion keep their old ground
        worldTerrain = TerrainStyle::NoErosion;
        worldParams.reset();
        worldFlat = FlatOptions();
        worldRoaming = -1;
        worldPortal = -1;
        return loadDescriptor();
    }

auto WorldSaveManager::loadFolder(const std::string& folder) -> bool {
        worldDev = false;
        worldPath = folder;
        worldName = std::filesystem::path(folder).filename().string();
        defaultMode = GameMode::Survival;
        worldType = WorldType::Classic;
        worldSize = CLASSIC_WORLD_SIZE;
        worldBiome = -1;
        worldTerrain = TerrainStyle::NoErosion;
        worldParams.reset();
        worldFlat = FlatOptions();
        worldRoaming = -1;
        worldPortal = -1;
        return loadDescriptor();
    }

auto WorldSaveManager::saveDirtyChunks(ChunkManager& world) -> void {
        int saved = 0;
        for (int cx = 0; cx < world.sizeX(); cx++)
        for (int cz = 0; cz < world.sizeZ(); cz++) {
            if (!world.isDirty(cx, cz)) continue;
            Chunk* chunk = world.getChunk(cx, cz);
            if (!chunk) continue;
            ChunkLoader::save(*chunk,
                chunkPath(worldPath, cx, cz), cx, 0, cz);
            world.clearDirty(cx, cz);
            saved++;
        }
        if (saved > 0)
            std::cout << "Saved " << saved << " chunks\n";
    }

auto WorldSaveManager::savePlayer(const std::function<void(std::ostream&)>& write) const -> bool {
        if (worldPath.empty()) return false;
        std::filesystem::path path = worldPath + "/player.dat";
        std::filesystem::path tmp  = worldPath + "/player.dat.tmp";
        {
            std::ofstream f(tmp);
            if (!f) return false;
            write(f);
            if (!f) return false;
        }
        std::error_code ec;
        std::filesystem::rename(tmp, path, ec);
        if (ec) {   // some systems refuse to rename over a file
            std::filesystem::remove(path, ec);
            std::filesystem::rename(tmp, path, ec);
        }
        return !ec;
    }

auto WorldSaveManager::loadPlayer(const std::function<void(const std::string&,
                                             const std::string&)>& read) const -> bool {
        std::ifstream f(worldPath + "/player.dat");
        if (!f) return false;
        std::string line;
        while (std::getline(f, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            read(line.substr(0, eq), line.substr(eq + 1));
        }
        return true;
    }

auto WorldSaveManager::saveDescriptor() -> bool {
        std::ofstream f(worldPath + "/world.vxrp");
        if (!f) return false;
        f << "name="    << worldName << "\n";
        f << "seed="    << worldSeed << "\n";
        f << "mode="    << gameModeKey(defaultMode) << "\n";
        f << "type="    << worldTypeKey(worldType) << "\n";
        f << "size="    << worldSize << "\n";
        if (worldBiome >= 0) f << "biome=" << island::biomeInfo(worldBiome).name << "\n";
        if (worldType == WorldType::Flat) worldFlat.write(f);
        if (worldTypeShaped(worldType)) {
            f << "terrain=" << terrainStyleKey(worldTerrain) << "\n";
            worldParams.write(f, [](int b) { return island::biomeInfo(b).name; }, island::BIOME_COUNT);
        }
        if (worldType == WorldType::Slice3)
            f << "slice.size=" << slice2::size3(worldParams.sliceSize).key << "\nslice.trails=" << slice2::wind3(worldParams.sliceTrails).key << "\n";
        if (worldRoaming >= 0) f << "roaming=" << (worldRoaming ? "on" : "off") << "\n";
        if (worldPortal >= 0) f << "portal=" << (worldPortal ? "on" : "off") << "\n";
        if (worldPlan >= 0) f << "plan=" << (worldPlan ? "on" : "off") << "\n";
        if (worldValley >= 0) f << "valley=" << valley::styleName(worldValley) << "\n";
        if (worldBanks >= 0) f << "banks=" << (worldBanks ? "flush" : "raised") << "\n";
        if (!worldCourse.empty()) f << "course=" << worldCourse << "\n";
        if (worldLandPlants >= 0) f << "landplants=" << (worldLandPlants ? "on" : "off") << "\n";
        f << "version=" << 2        << "\n";
        return true;
    }

auto WorldSaveManager::loadDescriptor() -> bool {
        std::ifstream f(worldPath + "/world.vxrp");
        if (!f) return false;
        worldPlan = -1;                   // (only what this world's file says: an old save stays unplanned)
        worldValley = -1;                 // (and keeps its style: the Northeast)
        worldLandPlants = -1;
        worldCourse.clear();
        worldBanks = -1;                  // (and its banks a voxel over the water)
        std::string line;
        while (std::getline(f, line)) {
            if (line.substr(0,5) == "seed=")
                worldSeed = std::stoull(line.substr(5));
            if (line.substr(0,5) == "name=")
                worldName = line.substr(5);
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            if (line.substr(0,5) == "type=")
                worldType = worldTypeFromKey(line.substr(5));
            if (line.substr(0,5) == "size=")
                worldSize = std::atoi(line.substr(5).c_str());
            {
                size_t eq = line.find('=');
                if (eq != std::string::npos && worldFlat.read(line.substr(0, eq), line.substr(eq + 1))) continue;
                if (eq != std::string::npos)
                    worldParams.read(line.substr(0, eq), line.substr(eq + 1),
                                     [](int b) { return island::biomeInfo(b).name; }, island::BIOME_COUNT);
            }
            if (line.rfind("slice.size=", 0) == 0) worldParams.sliceSize = slice2::sizeFromKey3(line.substr(11));
            if (line.rfind("slice.trails=", 0) == 0) worldParams.sliceTrails = slice2::windFromKey3(line.substr(13));
            if (line.substr(0,8) == "roaming=")
                worldRoaming = line.substr(8) == "off" ? 0 : 1;
            if (line.substr(0,7) == "portal=")
                worldPortal = line.substr(7) == "off" ? 0 : 1;
            if (line.substr(0,5) == "plan=")
                worldPlan = line.substr(5) == "off" ? 0 : 1;
            if (line.substr(0,7) == "valley=")
                worldValley = valley::styleFromName(line.substr(7));
            if (line.substr(0,7) == "course=")
                worldCourse = line.substr(7);
            if (line.substr(0,11) == "landplants=")
                worldLandPlants = line.substr(11) == "off" ? 0 : 1;
            if (line.substr(0,6) == "banks=")
                worldBanks = line.substr(6) == "flush" ? 1 : 0;
            if (line.substr(0,8) == "terrain=")
                worldTerrain = terrainStyleFromKey(line.substr(8));
            if (line.substr(0,6) == "biome=") {
                std::string bn = line.substr(6);
                for (int b = 0; b < island::BIOME_COUNT; b++)
                    if (bn == island::biomeInfo(b).name) worldBiome = b;
            }
            if (line.substr(0,5) == "mode=") {
                std::string key = line.substr(5);
                // Tolerate Windows line endings
                while (!key.empty() &&
                       (key.back() == '\r' || key.back() == ' '))
                    key.pop_back();
                defaultMode = gameModeFromKey(key, defaultMode);
            }
        }
        // Preserve the original cove terrain and lot coordinates in existing saves.
        if (worldType != WorldType::Caribbean || worldSize != 16)
            worldSize = worldSizeFor(worldType, worldSize);
        return true;
    }
