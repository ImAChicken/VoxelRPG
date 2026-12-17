#pragma once
// ══════════════════════════════════════════════════════════
// Growing a dungeon from tiles (docs/world/dungeons.md, step 2)
// ══════════════════════════════════════════════════════════
// The dungeon is laid out on a 3D grid of half cells (16 voxels).
// Every tile placed must agree with everything around it, the rule
// wave function collapse works by: each of its outside face squares
// meets the same socket on the other side (a door meets a door, a
// wall a wall or untouched rock). Among the tiles and turns that fit
// a spot, one is picked by weight; when nothing fits, that stretch is
// undone and tried another way, and when the whole attempt can't be
// finished, it starts again with the next seed.
//
// In order:
//   1. the portal room, in the middle of the top level
//   2. the main path: from it, 1-3 corridors then a room, again and
//      again (MAIN rooms), going down a stair halfway, ending at the
//      boss's arena. Each step leaves by the door furthest from the
//      start, so the path wanders outward
//   3. side rooms: off the main path's spare doors, a corridor or
//      two and a room with one way in (SIDE of them)
//   4. caps: every door still open gets a dead end; one with no room
//      even for that is sealed (filled with wall when stamped)
//   5. checks: everything reachable from the portal room
// The same tiles and the same seed always give the same dungeon.

#include "Tile.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <random>
#include <string>
#include <vector>

namespace dungeon {

struct LayoutParams {
    glm::ivec3 grid{ 112, 20, 112 };    // half cells (1792 x 320 x 1792 voxels)
    int  topFloor  = 9;                 // grid y of the first level's floor
    int  levelStep = 2;                 // half cells down per level (a stair's drop)
    int  levels    = 2;
    int  mainMin = 7, mainMax = 9;      // rooms on the main path (the stair counts as one)
    int  sideMin = 3, sideMax = 5;
    int  corridorMin = 1, corridorMax = 3;   // corridors between main path rooms
    int  attempts = 60;
};

struct PlacedTile {
    int        variant = -1;            // index into TileSet::allVariants()
    glm::ivec3 at{0};                   // grid half cell of its low corner
    std::string role;                   // portal, main, corridor, stair, boss, side, cap
    int        level = 0;
    int        pathIndex = -1;          // order along the main path (-1: off it)
};

// A doorway left open: a socket on a placed tile facing an empty cell
struct OpenDoor { glm::ivec3 cell; int face = 0; int owner = -1; std::string type; };

class Layout {
public:
    LayoutParams p;
    uint64_t seed = 0;
    int attemptsUsed = 0;
    std::vector<PlacedTile> tiles;
    std::vector<OpenDoor> sealed;       // doors nothing could be put behind: walled up when stamped
    std::vector<int> mainPath;          // tile indices from the portal room to the boss, in order
    int portal = -1, boss = -1;
    int mainRooms = 0, sideRooms = 0;
    std::string failure;                // why the last attempt gave up (when generate fails)

    const TileVariant& variantOf(const PlacedTile& t) const { return set->allVariants()[(size_t)t.variant]; }
    const TileSet* tileSet() const { return set; }

    // ── Generating ─────────────────────────────────────────
    bool generate(const TileSet& tiles_, uint64_t seed_, const LayoutParams& params = LayoutParams());

    // Which tile is at a grid cell (-1: rock)
    int tileAt(glm::ivec3 c) const {
        if (!inGrid(c)) return -1;
        return occ[index(c)];
    }
    bool inGrid(glm::ivec3 c) const {
        return c.x >= 0 && c.y >= 0 && c.z >= 0 && c.x < p.grid.x && c.y < p.grid.y && c.z < p.grid.z;
    }
    // Tiles joined to a tile through doorways
    std::vector<int> neighbours(int t) const;
    // Every tile reachable from the portal room
    int reachable() const;
    int levelOf(int gridY) const { return std::max(0, (p.topFloor - gridY + p.levelStep - 1) / p.levelStep); }

private:
    const TileSet* set = nullptr;
    std::mt19937 rng;
    std::vector<int> occ;               // per grid cell: the tile there, -1 rock
    std::vector<int> used;              // per Tile (by its index in the set): how many placed

    size_t index(glm::ivec3 c) const { return ((size_t)c.y * p.grid.z + c.z) * p.grid.x + c.x; }
    float rand01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
    int randInt(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); }
    int tileIndex(const Tile* t) const {
        const auto& all = set->all();
        for (size_t i = 0; i < all.size(); i++) if (all[i].get() == t) return (int)i;
        return -1;
    }

    // ── Placing and taking away ───────────────────────────
    bool fits(const TileVariant& v, glm::ivec3 at) const;
    int place(int variant, glm::ivec3 at, const std::string& role);
    void undoTo(size_t count);
    // The doors of a tile that face empty cells
    std::vector<OpenDoor> openDoorsOf(int t) const;

    // Every way to put a tile of these kinds behind an open door
    struct Option { int variant; glm::ivec3 at; float weight; };
    std::vector<Option> options(const OpenDoor& door, const std::vector<std::string>& kinds, bool goingDown = false,
                                int maxDoors = 99, int exactDoors = -1) const;
    int pick(const std::vector<Option>& o, const std::function<float(const Option&)>& bias = nullptr);

    glm::vec3 centreOf(int t) const {
        const PlacedTile& pt = tiles[(size_t)t];
        return glm::vec3(pt.at) + glm::vec3(variantOf(pt).cells) * 0.5f;
    }
    // The open door of a tile that leads furthest from the start (with
    // a little chance), for the path to carry on through
    int onwardDoor(const std::vector<OpenDoor>& ds, glm::vec3 from);

    // A run of corridors then one tile of 'kinds' from an open door.
    // Returns the last tile placed, -1 when it couldn't (nothing left placed)
    int segment(OpenDoor from, int corridors, const std::vector<std::string>& kinds, const std::string& role,
                bool goingDown, glm::vec3 start, int maxDoorsEnd = 99, int exactDoorsEnd = -1);

    bool attempt();
    std::vector<const Tile*> requiredTiles() const {
        std::vector<const Tile*> out;
        for (auto& t : set->all()) if (t->info.minCount > 0) out.push_back(t.get());
        return out;
    }
};

} // namespace dungeon
