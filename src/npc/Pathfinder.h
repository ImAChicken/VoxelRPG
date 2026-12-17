#pragma once
#include "../physics/IPhysics.h"
#include "../entity/Human.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <queue>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// Pathfinder — walking routes over the voxels
// ══════════════════════════════════════════════════════════
// A* over standing spots on a 2-voxel grid. From a spot, each of
// the 8 neighbours is reachable if there is ground to stand on
// there that a body fits on (IPhysics::capsuleIsClear) within:
//   up    STEP_UP (walks up) … CLIMB (needs a jump)
//   down  DROP (walks / falls down)
// Diagonals need both sides open (no cutting corners). Costs:
// distance, plus extra for climbing and more for a jump. The
// search is bounded (MAX_NODES), so an unreachable goal costs a
// fixed amount and returns the closest place it got to.
//
// No caching of the world: chunks change (digging, building,
// felled logs), and a search of a few hundred nodes is cheap.
// Callers spread searches over ticks (Simulation::steerToward).
namespace nav {

constexpr int   CELL      = 2;          // voxels per grid step
constexpr float STEP_UP   = Human::STEP_UP;
constexpr int   CLIMB     = 12;         // highest step a jump gets up (JUMP_HEIGHT 15 less a margin)
constexpr int   DROP      = 14;         // highest drop it walks off
constexpr float BUMP      = 4.5f;       // ledges this high inside the body's radius don't block a spot (a stair's 16 in step; under STEP_UP: it steps up them)
constexpr int   MAX_NODES = 2500;
constexpr float MAX_RANGE = 160.0f;     // goals farther than this are steered at in a straight line

struct Result {
    std::vector<glm::vec3> points;      // standing spots, from the first step to the goal (or closest)
    bool reached = false;
    int  expanded = 0;
};

class Pathfinder {
public:
    explicit Pathfinder(const IPhysics& p) : phys(p) {}
    // What a voxel of climbing costs, in voxels of walking: the
    // body's own slowdown uphill (Human::climb x CLIMB_COST), so a
    // longer switchback wins when it's quicker
    float climbCost = Human::CLIMB_COST;
    // how many spots a search may look at (a partial path toward the
    // goal when it runs out)
    int maxNodes = MAX_NODES;

    // Highest place to stand in column (x, z) between y-DROP and
    // y+CLIMB; false if none. Standing = solid below the feet and
    // room for the body.
    bool standAt(int x, int z, int y, int& out) const;

    // ── What's solid, cached by column ────────────────────
    // A search asks about the same voxels again and again (a spot's
    // room is a 4 x 4 x 13 block; neighbours share most of it), and
    // each ask of the world is a look-up in compressed runs. So each
    // column it touches is read in 16-voxel pieces, once each, as
    // bits (COLUMN_SPAN voxels from yBase; anything outside is asked
    // of the world). The world doesn't change during a search
    static constexpr int COLUMN_SPAN = 128, PIECE = 16, PIECES = COLUMN_SPAN / PIECE;
    struct ColumnBits { uint16_t bits[PIECES]; uint8_t read; };
    // the columns within WINDOW of where a search starts are kept in
    // a flat array (a search of a few thousand spots stays inside it);
    // any further out in a map
    static constexpr int WINDOW = 256;
    void cacheFrom(int x, int y, int z) const {
        yBase = y - 64;
        wx0 = x - WINDOW / 2; wz0 = z - WINDOW / 2;
        window.assign((size_t)WINDOW * WINDOW, ColumnBits{});
        columns.clear();
    }
    ColumnBits& column(int x, int z) const;
    uint16_t piece(ColumnBits& c, int x, int z, int p) const;
    bool solid(int x, int y, int z) const {
        int i = y - yBase;
        if (yBase == INT32_MIN || i < 0 || i >= COLUMN_SPAN) return phys.solidAt(x, y, z);
        return (piece(column(x, z), x, z, i / PIECE) >> (i % PIECE)) & 1u;
    }
    // VoxelPhysics::overlaps (an upright cylinder against the voxels), on the cache
    bool clear(glm::vec3 pos, float radius, float height) const;

    Result find(glm::vec3 from, glm::vec3 to) const;

private:
    struct Node { int x, z, y; };
    struct Info { Node n; float g; int64_t parent; bool closed; };
    static int64_t key(const Node& n) {
        return ((int64_t)(n.x & 0xFFFFF) << 40) | ((int64_t)(n.z & 0xFFFFF) << 20) | (int64_t)(n.y & 0xFFFFF);
    }
    const IPhysics& phys;
    mutable int yBase = INT32_MIN;                                  // (the column cache: none until a search)
    mutable std::unordered_map<int64_t, ColumnBits> columns;
    mutable std::vector<ColumnBits> window;
    mutable int wx0 = 0, wz0 = 0;
};

} // namespace nav
