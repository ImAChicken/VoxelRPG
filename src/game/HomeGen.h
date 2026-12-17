#pragma once
// ══════════════════════════════════════════════════════════
// HomeGen — villager homes generated as build plans
// ══════════════════════════════════════════════════════════
// (Claude, 2026-11-27; Eddie: "We may want new villager homes built
// from our new build tool first", "go ahead with the game version".
// Worked out first in the browser: the Home Plan Lab.)
//
// A home is laid out on the hammer's 3 ft grid (one square: 9 voxels,
// plan::GRID), the street at +y (+z in the world, before it's turned):
//   footprint   a rectangle, an L or a T (a wing on the back), or for
//               the smith a workshop wing on one side; sizes from the
//               household and the lot
//   rooms       the household's list, each a share of the floor; a
//               wing takes one room. Sometimes a 1-square hall runs
//               front to back; a townhouse has a 2-square hall with
//               the stair, the landing over it upstairs
//   split       like a treemap: two groups of about equal area, the
//               part cut across its longer side in that ratio, down
//               to one room each; no room under 2 squares across; the
//               main room's group kept to the street
//   doors       the front door into the hall or main room; every other
//               room a door to a room it may open from (a bedroom never
//               through a bedroom, unless there's no other way: that
//               costs), on a shared wall at least 2 squares
//               long (a door is 9 voxels wide), in its middle. A room
//               with no way in rules the layout out
//   windows     on outside walls by room type, never beside a door,
//               spread apart; mirrored about the front door if asked
//   furniture   a bed in each bedroom (3 squares long: a bed is 18
//               voxels), head to a wall, clear of doors, far from the
//               door; a hearth in the kitchen, a forge in the workshop
//               (2 × 2 squares, against an outside wall)
//   scoring     room areas off target, long thin rooms, doors, rooms
//               with no window, a kitchen away from the main room,
//               bedrooms with no bed: many candidates, the lowest wins
// toPlan() makes the plan: a foundation per part, a wall for every
// straight run of room edges (each level), doors and windows as the
// walls' openings, the upper floor's deck, the stair, and a gable over
// each part; a wing's roof runs on into the main roof up to its ridge,
// and where two roofs overlap the higher one shows (BuildPlan.h's
// roofs), so they meet in valleys. furnish() (world/PlanManager.h's
// caller) sets the beds, hearth and forge as structures.
// Headless (tests/home_test.cpp). The console's `home` builds one.
#include "BuildPlan.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace homegen {

enum class Kind : uint8_t { Single, Family, Smith, Town, Bakery, COUNT };   // (Bakery: the smith's layout, an oven in the workshop: world/VillageEconomy.h)
inline const char* kindName(Kind k) { static const char* N[] = { "single", "family", "smith", "town", "bakery" }; return N[(int)k < (int)Kind::COUNT ? (int)k : 0]; }
inline bool kindFrom(const std::string& s, Kind& k) {
    for (int i = 0; i < (int)Kind::COUNT; i++) if (s == kindName((Kind)i)) { k = (Kind)i; return true; }
    if (s == "townhouse") { k = Kind::Town; return true; }
    return false;
}

enum class Room : uint8_t { Main, Kitchen, Bed, Hall, Landing, Workshop, Storage, COUNT };
struct RoomInfo { const char* name; int winLo, winHi; bool light; uint8_t via; };   // via: bits of the rooms it may open from
constexpr uint8_t B(Room r) { return (uint8_t)(1u << (int)r); }
inline const RoomInfo& info(Room r) {
    static const RoomInfo I[] = {
        { "main room", 2, 3, true,  B(Room::Hall) },
        { "kitchen",   1, 2, true,  (uint8_t)(B(Room::Main) | B(Room::Hall)) },
        { "bedroom",   1, 2, true,  (uint8_t)(B(Room::Main) | B(Room::Hall) | B(Room::Landing)) },
        { "hall",      0, 1, false, 0 },
        { "landing",   0, 1, false, 0 },
        { "workshop",  2, 2, true,  (uint8_t)(B(Room::Main) | B(Room::Kitchen)) },
        { "store",     0, 0, false, (uint8_t)(B(Room::Kitchen) | B(Room::Hall) | B(Room::Main) | B(Room::Landing)) },
    };
    return I[(int)r];
}

static const int DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };    // N E S W (S: the street)

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};
struct RoomBox : Rect { Room type = Room::Main; float share = 0.0f; int id = 0; int windows = 0; bool bed = false; };
struct Edge { int x = 0, y = 0, d = 0; };             // side d of square (x, y)
struct Door { std::vector<Edge> run; int a = 0, b = -1; bool front = false, wide = false; };   // b -1: outside
struct Window { Edge e; int room = 0; };
struct Furn { std::string kind; Rect cells; int face = 0; };   // face: the wall it's against (a bed: its head)
struct Floor {
    std::vector<RoomBox> rooms;
    std::vector<int> cell;                              // W * H: a room, -1 none
    std::vector<Door> doors;
    std::vector<Window> windows;
    std::vector<Furn> furn;
};
struct Part : Rect { bool wing = false; };
struct Score { float area = 0, shape = 0, doors = 0, light = 0, kitchen = 0, beds = 0, through = 0, total = 0; };
struct Home {
    Kind kind = Kind::Single;
    int W = 0, H = 0;
    std::vector<Part> parts;
    std::vector<uint8_t> inFp;
    std::vector<Floor> floors;
    bool hasStair = false;
    Rect stair;                                         // 1 square wide
    int stairUp = 2;                                    // the way it climbs (N E S W)
    Score score;
    int n = 0;                                          // which candidate
    int front = 2;                                      // the street side (after turning)
    int through = 0;                                    // bedrooms reached only through a kitchen or another bedroom
    bool fp(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H && inFp[(size_t)(y * W + x)]; }
};
struct Options {
    Kind kind = Kind::Family;
    int lot = 1;                                        // 0 small, 1 medium, 2 large
    uint32_t seed = 1;
    int tries = 40;
    bool wings = true, hall = true, sym = false;
};

// mulberry32, as in the lab
struct Rng {
    uint32_t a;
    explicit Rng(uint32_t s) : a(s) {}
    float operator()() {
        a += 0x6D2B79F5u;
        uint32_t t = a;
        t = (t ^ (t >> 15)) * (t | 1u);
        t ^= t + (t ^ (t >> 7)) * (t | 61u);
        return (float)((t ^ (t >> 14)) / 4294967296.0);
    }
    int range(int lo, int hi) { return lo + (int)std::floor((*this)() * (float)(hi - lo + 1)); }
};

namespace detail {

struct Want { Room type; float share; };

// Split a rectangle among rooms like a treemap
bool treemap(Rect r, std::vector<Want> rooms, Rng& R, std::vector<RoomBox>& out);

Score scoreOf(const Home& h);

} // namespace detail

// One candidate; why: the reason it didn't work ("" if it did)
Home candidate(const Options& o, Rng& R, std::string& why);

// Many candidates, best first; 'bad' counts why the rest didn't work
struct Result { std::vector<Home> homes; std::map<std::string, int> bad; };
Result generate(const Options& o);

// ── Turning: a quarter turn clockwise (seen from above, +x east, +y the street) ──
Home turned(const Home& h, int quarters);

// ── As a build plan ──────────────────────────────────────
// Plan-local voxels: square (x, y) runs from x * GRID to (x + 1) * GRID
// (its walls on the grid lines). origin: the world voxel of square
// (0, 0)'s corner, on the 3 ft grid, at the ground.
struct PlanLook { int wallH = plan::WALL_H; float pitch = 0.75f; };
plan::Plan toPlan(const Home& h, glm::ivec3 origin, const std::string& palette, PlanLook look = {});

} // namespace homegen
