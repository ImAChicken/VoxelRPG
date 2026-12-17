#pragma once
// ══════════════════════════════════════════════════════════
// BuildPlan — a building kept as a plan (the hammer's Build tab)
// ══════════════════════════════════════════════════════════
// Sims-style building (Eddie, 2026-11-25; ROADMAP "Build mode"):
// a building is kept as what it's made of, not just its voxels:
//   foundations   rectangles of grid cells (a 3 ft grid), all at the
//                 plan's floor height (its 'floor' voxels over the
//                 ground it was set on)
//   walls         segments between grid points, on the floor: any
//                 angle the tools allow (straight, 45°, the 2-to-1
//                 "22.5°"), 3 voxels thick by default, their own height,
//                 a paint for each side
// The voxels are made from it (voxels()): change a wall's height or
// the floor's and only that is made again; the rest stands. What a
// hand does to the building's voxels (a block broken out of a wall,
// a chest set on the floor) is kept as an override, laid over the
// plan every time it's made (world/PlanManager.h), so nothing done
// by hand is lost when the plan changes.
//
// Inside and outside: the walls' footprint is flood-filled from
// outside; the ground it can't reach is inside a room. A wall voxel
// beside outside ground is the outer face (the palette's wall block,
// "fill"), beside a room the inner face (the palette's inside
// "paint"), else the core ("fill"). A wall between two rooms has two
// inside faces. Each side of each wall can be painted its own block.
// The foundation's top under a room is the palette's floor.
//
// Coordinates: plan-local voxels, x and z from the plan's origin (a
// world voxel on the 3 ft grid, at the ground the plan was set on),
// grid point k at voxel k * GRID: a wall on a grid line is centred on
// that voxel column, so a 3-thick wall takes the column and one each
// side. A wall's ends are voxel columns (on the grid unless snapped to
// a part off it). Pillars stand through walls, in their place.
// Headless. (Claude, 2026-11-25)
#include "../voxel/Voxel.h"
#include "../voxel/VoxelRegistry.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <glm/glm.hpp>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace plan {

constexpr int GRID = 9;          // voxels per grid cell (3 ft)
constexpr int THICK = 3;         // a wall's thickness (voxels)
constexpr int WALL_H = 30;       // a wall's height (10 ft)
constexpr int FLOOR = 3;         // a foundation's height over the ground (1 ft)
constexpr int SINK = 2;          // how far a foundation goes into the ground under it
constexpr int MAX_WALL_H = 90;
constexpr int MAX_FLOOR = 24;
constexpr int DECK = 2;          // an upper floor's thickness (the deck on the walls below)
constexpr int MAX_LEVELS = 6;

// The blocks a plan is made of: a palette's roles (game/Palettes.h)
struct Looks {
    uint16_t fill = 0;           // a wall's outside face and core
    uint16_t paint = 0;          // a wall's inside face
    uint16_t base = 0;           // a foundation
    uint16_t floor = 0;          // a foundation's top inside a room
    uint16_t post = 0;           // pillars
    uint16_t frame = 0;          // round a door or window (the palette's beam)
    uint16_t glass = 0;          // a window's pane (0: none, left open)
    uint16_t roof = 0;           // roofs
    uint16_t farmland = 0, path = 0;   // farms: plots' soil, the paths between
};

struct Foundation {
    glm::ivec2 a{ 0 }, b{ 0 };   // grid cells, both corners (inclusive)
    glm::ivec2 lo() const { return glm::min(a, b); }
    glm::ivec2 hi() const { return glm::max(a, b); }
    // voxel bounds (plan-local, x and z): from the first cell's grid
    // line to the last's, plus half a wall either side
    glm::ivec2 vlo() const { return lo() * GRID - glm::ivec2(THICK / 2); }
    glm::ivec2 vhi() const { return (hi() + glm::ivec2(1)) * GRID + glm::ivec2(THICK / 2); }
    bool covers(glm::ivec2 v) const { glm::ivec2 l = vlo(), h = vhi(); return v.x >= l.x && v.x <= h.x && v.y >= l.y && v.y <= h.y; }
};

// A farm (2026-11-28, Eddie: "The build hammer will designate a fenced
// area with interactive farm plots"): grid cells a to b, on the ground
// (the plan's origin height). Each cell is a plot: its 7 x 7 middle is
// farmland, a path voxel round it; a picket fence runs round the whole
// with a gap for a gate in the middle of side `gate` (0 north -z,
// 1 east +x, 2 south +z, 3 west -x). What grows in the plots is kept
// by game/Farms.h, not here.
struct Farm {
    glm::ivec2 a{ 0 }, b{ 0 };   // grid cells, both corners (inclusive)
    int gate = 2;
    glm::ivec2 lo() const { return glm::min(a, b); }
    glm::ivec2 hi() const { return glm::max(a, b); }
    glm::ivec2 vlo() const { return lo() * GRID; }
    glm::ivec2 vhi() const { return (hi() + glm::ivec2(1)) * GRID - glm::ivec2(1); }
    bool covers(glm::ivec2 v) const { glm::ivec2 l = vlo(), h = vhi(); return v.x >= l.x && v.x <= h.x && v.y >= l.y && v.y <= h.y; }
    // the plot (cell) a plan-local column is in
    glm::ivec2 cellOf(glm::ivec2 v) const { return glm::ivec2((int)std::floor(v.x / (float)GRID), (int)std::floor(v.y / (float)GRID)); }
    // a column of a cell: on its path ring, or in its soil
    static bool soil(glm::ivec2 v) { int x = ((v.x % GRID) + GRID) % GRID, z = ((v.y % GRID) + GRID) % GRID; return x >= 1 && x <= GRID - 2 && z >= 1 && z <= GRID - 2; }
};

// A hole in a wall (a frame): 'along' voxels from the wall's first end
// to its middle, 'width' across, 'height' up from 'sill' over the
// floor. What's in it: nothing, a door (a door piece, placed by the
// PlanManager: 'door' is its type, 'doorId' the one standing) or a
// window (the palette's glass in the wall's middle)
enum class Fill : uint8_t { Open = 0, Door = 1, Window = 2 };
struct Opening {
    int along = 0, width = 10, height = 24, sill = 0;
    Fill fill = Fill::Open;
    std::string door;            // a door's type name ("": the plan's default)
    uint32_t doorId = 0;         // the door piece standing in it (StructureManager)
    int lo() const { return along - width / 2; }                    // its first column along the wall
    bool holds(float t, int y) const { return t >= lo() - 0.5f && t < lo() + width - 0.5f && y >= sill && y < sill + height; }
    // the frame round it: a voxel's width at the sides and over it (and under a window)
    bool frames(float t, int y) const {
        bool side = t >= lo() - 1.5f && t < lo() + width + 0.5f;
        bool rise = y >= sill - (sill > 0 ? 1 : 0) && y <= sill + height;
        return side && rise && !holds(t, y);
    }
    bool overlaps(const Opening& o) const { return lo() - 1 < o.lo() + o.width + 1 && o.lo() - 1 < lo() + width + 1; }
};

struct Wall {
    std::vector<Opening> openings;
    int level = 0;               // which storey it stands on (0: the ground floor)
    glm::ivec2 a{ 0 }, b{ 0 };   // its ends: voxel columns (plan-local; on the grid, k * GRID, unless snapped to a part)
    int height = 0;              // its own height; 0: its level's (Plan::levelHeight)
    int thick = THICK;
    uint16_t paint[2] = { 0, 0 };   // a block for each side (0: the palette's): [0] left of a→b, [1] right
    // its ends' column centres
    glm::vec2 va() const { return glm::vec2(a) + glm::vec2(0.5f); }
    glm::vec2 vb() const { return glm::vec2(b) + glm::vec2(0.5f); }
    float length() const { return glm::length(glm::vec2(b - a)); }
    // how far a voxel column's centre is from the wall's line (its capsule)
    float distance(glm::vec2 p) const {
        glm::vec2 A = va(), B = vb(), ab = B - A;
        float l2 = glm::dot(ab, ab);
        float u = l2 > 1e-6f ? std::clamp(glm::dot(p - A, ab) / l2, 0.0f, 1.0f) : 0.0f;
        return glm::length(p - (A + ab * u));
    }
    bool covers(glm::vec2 p) const { return distance(p) <= thick * 0.5f + 0.01f; }
    // which side a point is on: 0 left of a→b, 1 right
    int side(glm::vec2 p) const {
        glm::vec2 A = va(), ab = vb() - A, ap = p - A;
        return ab.x * ap.y - ab.y * ap.x > 0.0f ? 0 : 1;
    }
    bool sameAs(const Wall& o) const { return (a == o.a && b == o.b) || (a == o.b && b == o.a); }
    // how far along it a column centre is, from the first end (voxels)
    float along(glm::vec2 p) const {
        glm::vec2 ab = vb() - va();
        float l = glm::length(ab);
        return l > 1e-4f ? glm::dot(p - va(), ab / l) : 0.0f;
    }
    bool straight() const { return a.x == b.x || a.y == b.y; }       // along x or z (a door piece fits)
    // the opening at a point along it (with its frame), or -1
    int openingAt(float t, int y = -1) const;
};

// A pillar: a post standing on the plan, through any wall there (it
// takes the wall's place where it stands): square or round, 'size'
// voxels across, its own height (0: the tallest wall it's in, else a
// wall's), its own block (0: the palette's posts)
struct Pillar {
    glm::ivec2 at{ 0 };          // its middle column (plan-local)
    int level = 0;
    int size = 5;
    bool round = false;
    int height = 0;
    uint16_t block = 0;
    bool covers(glm::ivec2 v) const {
        glm::vec2 d = glm::vec2(v - at);
        float r = size * 0.5f;
        return round ? glm::length(d) <= r - 0.25f + 0.01f : std::fabs(d.x) <= (float)(size / 2) && std::fabs(d.y) <= (float)(size / 2);
    }
};

// A roof over a rectangle of wall lines (its eaves on them), like
// Sims 4's: gable (a ridge, two slopes, the end walls carried up to
// it), hip (four slopes), shed (one slope, low side to high) or flat;
// 'peak' how far the ridge rises over the eaves (adjustable after),
// 'axis' which way the ridge runs (0 along x, 1 along z; a shed rises
// across it), 'overhang' past the walls. Its eaves sit on the walls
// under it ('base' over the floor; 0: the tallest of them)
enum class RoofStyle : uint8_t { Gable, Hip, Shed, Flat, COUNT };
inline const char* roofStyleName(RoofStyle s) {
    static const char* N[] = { "gable", "hip", "shed", "flat" };
    return N[(int)s < (int)RoofStyle::COUNT ? (int)s : 0];
}
struct Roof {
    glm::ivec2 a{ 0 }, b{ 0 };   // the corners' wall columns (plan-local)
    RoofStyle style = RoofStyle::Gable;
    int axis = 0;                // gable: 0 / 1; shed: 0..3 (which way it rises)
    int peak = 15;
    int overhang = 3;
    int thick = 2;
    int base = 0;
    int level = 0;               // the storey whose walls carry it
    uint16_t block = 0;          // 0: the palette's roof
    glm::ivec2 lo() const { return glm::min(a, b); }
    glm::ivec2 hi() const { return glm::max(a, b); }
    bool over(glm::ivec2 v) const {
        glm::ivec2 l = lo() - glm::ivec2(overhang), h = hi() + glm::ivec2(overhang);
        return v.x >= l.x && v.y >= l.y && v.x <= h.x && v.y <= h.y;
    }
    bool inside(glm::ivec2 v, int margin = 0) const {
        glm::ivec2 l = lo() - glm::ivec2(margin), h = hi() + glm::ivec2(margin);
        return v.x >= l.x && v.y >= l.y && v.x <= h.x && v.y <= h.y;
    }
    // Its slopes, each a plane over the eaves: a * x + b * z + c (plan-local,
    // continuous: a column's centre is v + 0.5). The roof is the lowest of
    // them everywhere (a gable's two meet at the ridge, a hip's four at
    // the ridge and the hips)
    std::vector<glm::vec3> facets() const;
    static float at(const std::vector<glm::vec3>& f, glm::vec2 c) {
        float r = 1e9f;
        for (const glm::vec3& q : f) r = std::min(r, q.x * c.x + q.y * c.y + q.z);
        return r;
    }
    // the top's height over the eaves at a column (below 0 out in the overhang)
    float rise(glm::ivec2 v) const { return at(facets(), glm::vec2(v) + 0.5f); }
    // its top voxel at a column, over the eaves
    int top(glm::ivec2 v) const { return (int)std::floor(rise(v) + 1e-3f); }
};

// An upper floor: grid cells like a foundation's, on top of the walls
// of the level under it (DECK thick, its top the level's floor)
struct Deck : Foundation {
    int level = 1;
};

// A stair from one level's floor up to the next's, 'width' across,
// steps of STEP along and at most STEP up (each under the height a body
// climbs without jumping). It cuts its way through the deck above.
// Shapes:
//   straight  one flight
//   L         a flight, a square landing, a flight turned a quarter
//   U         a flight, a landing twice as wide, a flight back beside it
//   spiral    round a post, 'width' out from it, a full turn
// 'turn' is the way an L, U or spiral turns: +1 toward side(), -1 away
enum class StairShape : uint8_t { Straight, L, U, Spiral, COUNT };
inline const char* stairShapeName(StairShape s) {
    static const char* N[] = { "straight", "L", "U", "spiral" };
    return N[(int)s < (int)StairShape::COUNT ? (int)s : 0];
}
struct Stair {
    static constexpr int STEP = 4;
    glm::ivec2 at{ 0 };          // the bottom step's first column, in the middle of its width (a spiral's post) (plan-local)
    int dir = 0;                 // the way it climbs first: 0 +x, 1 +z, 2 -x, 3 -z
    int width = 9;
    int level = 0;               // from this level up to the next
    uint16_t block = 0;          // 0: the palette's floor
    StairShape shape = StairShape::Straight;
    int turn = 1;
    glm::ivec2 fwd() const { static const glm::ivec2 D[4] = { {1, 0}, {0, 1}, {-1, 0}, {0, -1} }; return D[dir & 3]; }
    glm::ivec2 side() const { glm::ivec2 f = fwd(); return { -f.y, f.x }; }
    static int steps(int rise) { return std::max(1, (rise + STEP - 1) / STEP); }
    static int length(int rise) { return steps(rise) * STEP; }
    // the top of the column i along a straight one, over its level's floor (the last is the floor above)
    static int topAt(int i, int rise) { int n = steps(rise); return (int)std::lround((double)(i / STEP + 1) * rise / n); }

    // ── Any shape: its steps, numbered from the bottom ───
    int count(int rise) const;
    // a step's top over its level's floor (the last: the floor above)
    int top(int step, int rise) const { return (int)std::lround((double)(step + 1) * rise / count(rise)); }
    int jlo() const { return -width / 2; }
    int jhi() const { return width - width / 2 - 1; }
    // plan-local column of (i along the first flight, j across it, mirrored by turn)
    glm::ivec2 toPlan(int i, int j) const {
        if (turn < 0 && shape != StairShape::Straight) j = jlo() + jhi() - j;
        return at + fwd() * i + side() * j;
    }
    // which step a column is (-1: none)
    int stepAt(glm::ivec2 v, int rise) const;
    bool covers(glm::ivec2 v, int rise) const { return stepAt(v, rise) >= 0; }
    // the way off its top step (a spiral: none, -1)
    int exitDir() const;
    // its plan-local bounds (x z, inclusive)
    void box(int rise, glm::ivec2& lo, glm::ivec2& hi) const;
};

// A fence or railing: one voxel wide, from column a to b (any angle),
// 'height' tall, on its level's floor (on a stair's steps where it runs
// over one, so a stair gets its handrail). Styles:
//   picket   pickets with a gap between each, two rails, posts every 8
//   rail     posts every 6 with two rails between (open, a farm fence)
//   panel    solid boards, posts every 8 (a privacy fence)
//   baluster a top rail on balusters with a gap between each (stairs, balconies)
enum class FenceStyle : uint8_t { Picket, Rail, Panel, Baluster, COUNT };
inline const char* fenceStyleName(FenceStyle s) {
    static const char* N[] = { "picket", "rail", "panel", "baluster" };
    return N[(int)s < (int)FenceStyle::COUNT ? (int)s : 0];
}
struct Fence {
    glm::ivec2 a{ 0 }, b{ 0 };   // its ends' columns (plan-local)
    int level = 0;
    FenceStyle style = FenceStyle::Picket;
    int height = 9;              // 3 ft
    uint16_t block = 0;          // 0: the palette's beam (rails, pickets) and post
    // its columns, in order from a (a line one voxel wide)
    std::vector<glm::ivec2> columns() const;
    // which voxels of column i (of n) are solid, y from its foot: post, rail / picket, or gap
    // returns 0 air, 1 post, 2 board
    int at(int i, int n, int y) const;
};

// The directions a wall may run, by the tools: along the grid, 45°,
// and the 2-to-1 ("22.5°") between them
glm::ivec2 snapDirection(glm::vec2 d);
// A wall from grid point a toward where the cursor is (grid units):
// along the nearest allowed direction, as many steps as come closest
// step: the steps come in multiples of it (GRID keeps a wall from a grid
// point ending on one; 1 for a free end)
glm::ivec2 snapEnd(glm::ivec2 a, glm::vec2 to, int step = 1);
// Does a → b run along one of the allowed directions?
inline bool allowedRun(glm::ivec2 a, glm::ivec2 b) {
    glm::ivec2 d = b - a;
    if (d == glm::ivec2(0)) return false;
    glm::ivec2 s = snapDirection(glm::vec2(d));
    return d.x * s.y - d.y * s.x == 0 && (d.x * s.x + d.y * s.y) > 0;
}

struct Plan {
    uint32_t id = 0;
    glm::ivec3 origin{ 0 };      // world voxel of grid point (0, 0), at the ground it was set on
    int floor = FLOOR;           // the foundation's height (voxels over origin.y); walls stand on it
    std::string palette;         // its blocks (game/Palettes.h); "": the default
    std::vector<Foundation> foundations;
    std::vector<Wall> walls;
    std::vector<Pillar> pillars;
    std::vector<Roof> roofs;
    std::vector<Deck> decks;
    std::vector<Stair> stairs;
    std::vector<Fence> fences;
    std::vector<Farm> farms;
    std::vector<int> levelH;     // each storey's wall height (0 or missing: WALL_H); [0] the ground floor
    bool rails = true;           // railings of their own round stairwells and along open deck edges
    static constexpr int RAIL_H = 10;
    bool hasFoundation() const { return !foundations.empty(); }
    int floorY() const { return origin.y + (hasFoundation() ? floor : 0); }
    bool empty() const { return foundations.empty() && walls.empty() && pillars.empty() && roofs.empty() && decks.empty() && stairs.empty() && fences.empty() && farms.empty(); }

    // ── Storeys ───────────────────────────────────────────
    int levelHeight(int k) const { return k >= 0 && k < (int)levelH.size() && levelH[(size_t)k] > 0 ? levelH[(size_t)k] : WALL_H; }
    // a storey's floor over the ground floor's: the storeys under it and their decks
    int levelBase(int k) const { int b = 0; for (int j = 0; j < k; j++) b += levelHeight(j) + DECK; return b; }
    int levelY(int k) const { return floorY() + levelBase(k); }
    int heightOf(const Wall& w) const { return w.height > 0 ? w.height : levelHeight(w.level); }
    // how far a stair from level k climbs
    int stairRise(int k) const { return levelHeight(k) + DECK; }
    int levelCount() const;
    // where a fence's column stands: its level's floor, or the step under it
    int footAt(int k, glm::ivec2 v) const {
        int y = 0;
        for (const Stair& t : stairs)
            if (t.level == k) { int s = t.stepAt(v, stairRise(k)); if (s >= 0) y = std::max(y, t.top(s, stairRise(k))); }
        return y;
    }
    // is a column of level k's deck cut out for a stair coming up through it?
    bool stairwell(int k, glm::ivec2 v) const {
        for (const Stair& t : stairs) if (t.level + 1 == k && t.covers(v, stairRise(t.level))) return true;
        return false;
    }
    // level k's own railing: deck columns round its stairwells (but the
    // way off a stair's top) and along its decks' open edges (but where a
    // wall stands). Each: a post (1, at ends and corners) or a rail (2)
    std::vector<std::pair<glm::ivec2, int>> railColumns(int k) const;
    // is a wall along a roof's edge (an eave, or an end it carries a gable up from)?
    static bool alongEdge(const Wall& w, const Roof& r) {
        glm::ivec2 l = r.lo(), h = r.hi();
        return (w.a.x == w.b.x && (w.a.x == l.x || w.a.x == h.x)) || (w.a.y == w.b.y && (w.a.y == l.y || w.a.y == h.y));
    }
    // a wall's top at one of its columns: its height, or up to a roof's
    // underside where it's a gable end
    int wallTop(const Wall& wl, glm::ivec2 v) const {
        int t = heightOf(wl);
        for (const Roof& rf : roofs)
            if (rf.level == wl.level && alongEdge(wl, rf) && rf.inside(v, wl.thick / 2)) t = std::max(t, roofBase(rf) + rf.top(v) - rf.thick + 1);
        return t;
    }
    // a roof's eaves over the floor: its own, else the tallest wall along its edges
    int roofBase(const Roof& r) const {
        if (r.base > 0) return r.base;
        int b = 0;
        for (const Wall& w : walls) if (w.level == r.level && alongEdge(w, r) && r.over(w.a) && r.over(w.b)) b = std::max(b, heightOf(w));
        return b > 0 ? b : levelHeight(r.level);
    }

    // plan-local bounds of everything (voxels, x z), with a margin
    void bounds(glm::ivec2& lo, glm::ivec2& hi, int margin = 2) const;
    int topY() const;
    // a pillar's height: its own, else the tallest wall through its middle, else a wall's
    int pillarHeight(const Pillar& q) const;
    bool onFoundation(glm::ivec2 v) const { for (const Foundation& f : foundations) if (f.covers(v)) return true; return false; }

    // ── As text (plans.dat) ───────────────────────────────
    void write(std::ostream& o) const;
    // the lines after "plan …" up to "end"
    static bool read(std::istream& in, const std::string& head, Plan& p);
};

// ── Voxels from a plan ────────────────────────────────────
inline int64_t key(int x, int y, int z) {
    return ((int64_t)(x & 0x3FFFFF) << 42) | ((int64_t)(y & 0xFFFFF) << 22) | (int64_t)(z & 0x3FFFFF);
}
inline glm::ivec3 unkey(int64_t k) {
    auto s = [](int64_t v, int bits) { int64_t m = 1ll << (bits - 1); return (int)((v ^ m) - m); };
    return { s((k >> 42) & 0x3FFFFF, 22), s((k >> 22) & 0xFFFFF, 20), s(k & 0x3FFFFF, 22) };
}
using Voxels = std::unordered_map<int64_t, uint16_t>;   // world voxel → block

// What's inside a room: the plan's footprint, flood-filled from
// outside around its walls. inside[(z - lo.y) * w + (x - lo.x)]
struct Rooms {
    glm::ivec2 lo{ 0 }, hi{ 0 };
    int w = 0, h = 0;
    std::vector<uint8_t> cell;    // 0 outside, 1 wall, 2 inside a room
    uint8_t at(glm::ivec2 v) const {
        if (v.x < lo.x || v.y < lo.y || v.x > hi.x || v.y > hi.y) return 0;
        return cell[(size_t)((v.y - lo.y) * w + (v.x - lo.x))];
    }
    int roomCells() const { int n = 0; for (uint8_t c : cell) n += c == 2; return n; }
};
Rooms rooms(const Plan& p, int level = 0);

// Every voxel the plan makes (world positions), its blocks from looks
Voxels voxels(const Plan& p, const Looks& L);

} // namespace plan
