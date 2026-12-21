#pragma once
#include "render/Particles.h"
#include "dungeon/StarterTiles.h"
#include "dungeon/Workshop.h"
#include "worldgen/DungeonGenerator.h"
#include "input/Rumble.h"
#include "DevTools.h"
#include "StructureRegistry.h"
#include "../world/StructureManager.h"
#include "../world/Chests.h"
#include "../world/TerrainOps.h"
#include "../world/Farms.h"
#include "../world/VillageEconomy.h"
#include "Blueprint.h"
#include "Village.h"
#include "Villagers.h"
#include "DevKit.h"
#include "GameMode.h"
#include "ItemRegistry.h"
#include "../entity/Player.h"
#include "../npc/NpcManager.h"
#include "../sim/Simulation.h"
#include "../render/OutlineFx.h"
#include "../npc/Factions.h"
#include "DebugLayers.h"
#include "../dungeon/Workshop.h"
#include "../worldgen/DungeonGenerator.h"
#include "../world/Woodcutting.h"
#include "Completion.h"
#include "../physics/IPhysics.h"
#include "../world/WorldSaveManager.h"
#include "../world/HomeBuild.h"
#include "../world/RoadVillageBuild.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Commands — typed console commands
// ══════════════════════════════════════════════════════════
// Open the console with ` (grave), type a command, Enter.
// The leading slash is optional. "help" lists everything.
//
// Commands are a thin layer: each one parses its words and
// calls the same DevTools / WorldEditor functions the tool
// items use. Scripts and the server will run commands
// through this same registry later.
//
// Coordinates are world voxels. "~" means the player's own
// position on that axis, "~5" means five voxels past it:
//   /pos1 ~ ~ ~        /fill ~-10 ~ ~-10 ~10 ~5 ~10 stone

// Everything a command may touch
struct CommandContext {
    Player&              player;
    DevTools&            dev;
    const RaycastResult& target;      // block under the crosshair
    StructureManager*    structs;     // nullptr outside a world
    std::function<void(GameMode)> changeMode;
    std::function<void()>         saveWorld;
    std::function<void(const std::string&)> log;
    NpcManager*          npcs = nullptr;  // nullptr outside a world
    Simulation*          sim = nullptr;
    ChestStore*          chests = nullptr;  // structures' containers (nullptr outside a world)
    const TerrainGenerator* gen = nullptr;  // the world's generator (nullptr outside a world)
    std::function<void(const std::vector<std::string>&)> portal;   // the game's portals (game/Portals.h)
    std::function<void(const std::vector<std::string>&)> character;   // who plays this world (game/Characters.h; main.cpp)
    WorldSaveManager*    info = nullptr;  // the world's settings (world.vxrp; nullptr outside a world)
    std::function<void(const std::vector<std::string>&)> portalGun;   // the portal gun (game/PortalGun.h)
    PlanManager*         plans = nullptr; // the world's buildings kept as plans (nullptr outside a world)
    FarmStore*           farms = nullptr; // what grows in their farms (world/Farms.h)
    economy::Economy*    economy = nullptr; // road villages' daily work (world/VillageEconomy.h)
};

class CommandRegistry {
public:
    using Args = std::vector<std::string>;
    using Fn   = std::function<void(CommandContext&, const Args&)>;

    struct Command {
        std::string usage;   // "fill <x y z> <x y z> <block>"
        std::string help;    // one line
        Fn          fn;
    };

    void add(const std::string& name, const std::string& usage,
             const std::string& help, Fn fn) {
        commands[name] = { usage, help, std::move(fn) };
    }

    // Run one typed line. Returns false if the command does
    // not exist.
    bool run(const std::string& line, CommandContext& ctx);

    const std::map<std::string, Command>& all() const { return commands; }

    // ── Tab in the console (game/Completion.h) ────────────
    // A list of names for <name> in usage lines: argList("item", …) completes every <item>
    void argList(const std::string& name, completion::List fn) { lists[name] = std::move(fn); }
    completion::Result complete(const std::string& line) const;

    // ── Parsing helpers for command bodies ────────────────
    static Args split(const std::string& line);

    // One coordinate: "12", "~", "~-4"
    static bool coord(const std::string& s, float base, int& out);

    // Three coordinates starting at args[i]
    static bool point(const Args& a, size_t i, glm::vec3 base, glm::ivec3& out) {
        return a.size() >= i + 3 &&
               coord(a[i],     base.x, out.x) &&
               coord(a[i + 1], base.y, out.y) &&
               coord(a[i + 2], base.z, out.z);
    }

    // Block by name ("air" works). 0xFFFF if unknown.
    static uint16_t block(const std::string& name) {
        if (name == "air") return BLOCK_AIR;
        uint16_t id = gRegistry.getIDByName(name);
        return id ? id : 0xFFFF;
    }

private:
    std::map<std::string, Command> commands;   // sorted for help
    completion::Lists              lists;
};

// ── The built-in commands ─────────────────────────────────
void registerDefaultCommands(CommandRegistry& reg);
