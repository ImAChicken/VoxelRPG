#pragma once
// ══════════════════════════════════════════════════════════
// PlanManager — a world's buildings kept as plans
// ══════════════════════════════════════════════════════════
// The hammer's Build tab (game/BuildPlan.h) edits plans; this keeps
// them, makes their voxels, and keeps what hands do to them:
//   rebuild     a plan's voxels made again; only the ones that differ
//               from what's standing are written (one EditBatch,
//               label "plan"). Raise a wall, drop the floor: the rest
//               of the building isn't touched
//   overrides   any other edit inside a plan (a block broken out of a
//               wall, a torch on it, a chest on the floor) is kept, in
//               the building's own frame (x, z from its origin, y from
//               its floor), and laid over the plan whenever it's made,
//               so it rises with the floor and survives every change
//   undo        the Build tab's own: the plans before each change
//   doors       a door in an opening is a door piece (StructureManager:
//               it opens and closes like any door); the plan places,
//               moves and removes its own (straight walls only: a
//               door piece turns in quarter turns)
// The grid is the world's (3 ft cells from world 0), so plans side by
// side line up and a foundation laid against one joins it.
// Saved as plans.dat in the world folder (GameSession). Single player
// and the host for now: a server's clients can't send plan edits yet.
// (Claude, 2026-11-25)
#include "../game/BuildPlan.h"
#include "../game/Palettes.h"
#include "../chunk/ChunkManager.h"
#include "WorldEditor.h"
#include "TerrainOps.h"
#include "StructureManager.h"
#include <fstream>
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>

class PlanManager {
public:
    static constexpr size_t UNDO_MAX = 40;
    static constexpr int LEVEL_CLEAR = 36;          // a new foundation clears this much ground over its floor
    static constexpr const char* LABEL = "plan";
    static constexpr const char* LEVEL_LABEL = "plan-level";

    PlanManager(ChunkManager& w, WorldEditor& e, StructureManager* s = nullptr) : world(w), editor(e), structs(s) {}
    StructureManager* structs = nullptr;            // where doors go (none: openings stay open)
    std::string defaultDoor = "plank_ledged_door";

    const std::vector<plan::Plan>& all() const { return plans; }
    plan::Plan* get(uint32_t id) { for (plan::Plan& p : plans) if (p.id == id) return &p; return nullptr; }
    const plan::Plan* get(uint32_t id) const { for (const plan::Plan& p : plans) if (p.id == id) return &p; return nullptr; }
    size_t overrideCount(uint32_t id) const { auto it = overrides.find(id); return it == overrides.end() ? 0 : it->second.size(); }
    size_t builtCount(uint32_t id) const { auto it = built.find(id); return it == built.end() ? 0 : it->second.size(); }

    // ── The grid ──────────────────────────────────────────
    static int gridOf(int voxel) { return (int)std::floor((voxel + plan::GRID * 0.5f) / plan::GRID); }   // nearest grid point
    static int cellOf(int voxel) { return (int)std::floor((float)voxel / plan::GRID); }                  // the cell it's in
    static glm::ivec2 gridPoint(glm::vec3 p) { return { gridOf((int)std::floor(p.x)), gridOf((int)std::floor(p.z)) }; }
    static glm::ivec2 cell(glm::vec3 p) { return { cellOf((int)std::floor(p.x)), cellOf((int)std::floor(p.z)) }; }
    // a plan's local grid ↔ the world's
    static glm::ivec2 toLocal(const plan::Plan& p, glm::ivec2 worldGrid) { return worldGrid - glm::ivec2(p.origin.x, p.origin.z) / plan::GRID; }
    static glm::ivec2 toWorld(const plan::Plan& p, glm::ivec2 localGrid) { return localGrid + glm::ivec2(p.origin.x, p.origin.z) / plan::GRID; }

    // ── Finding ───────────────────────────────────────────
    // The plan whose footprint (foundations, walls) a world voxel column is over
    plan::Plan* planOver(int x, int z, int y = INT32_MIN);
    // The wall a world voxel is part of: its plan, its index, the side
    // of it the voxel is on (or the point is near)
    struct WallHit { plan::Plan* plan = nullptr; int wall = -1; int side = 0; };
    WallHit wallAt(glm::vec3 at);

    // ── Editing (each is one undo step) ───────────────────
    // A foundation over world cells a..b (inclusive), on ground at groundY.
    // Joins the plan it touches (overlaps or shares an edge with), else
    // makes a new one. Returns the plan's id (0: refused)
    uint32_t addFoundation(glm::ivec2 cellA, glm::ivec2 cellB, int groundY, int floor, const std::string& palette);
    // A whole plan made elsewhere (game/HomeGen.h: a generated home),
    // its origin already on the world's 3 ft grid. The ground over its
    // foundations is cleared up to its top. One undo step. Returns its id
    uint32_t addPlan(plan::Plan np);
    // A wall between world voxel columns a and b (the tools snap them:
    // the grid, or a part) on the plan under it, or a new plan on the
    // ground at groundY. Returns the plan's id (0: none made)
    // On a level over the ground floor it needs a plan there already.
    // height: its own (0 or its level's: it follows the level's)
    uint32_t addWall(glm::ivec2 a, glm::ivec2 b, int groundY, int height, int thick, const std::string& palette, int level = 0);
    // Four walls round a rectangle (world voxel columns at its corners)
    // Upstairs it gets a deck under it (its floor) where there's none
    uint32_t addRoom(glm::ivec2 a, glm::ivec2 b, int groundY, int height, int thick, const std::string& palette, int level = 0);
    // A pillar at a world voxel column: through any wall there
    uint32_t addPillar(glm::ivec2 at, int groundY, int size, bool round, int height, const std::string& palette, int level = 0);

    // ── Storeys, stairs, fences ───────────────────────────
    // A level's wall height: every wall on it that follows it changes,
    // and every level over it moves up or down with it
    bool setLevelHeight(uint32_t id, int level, int height);
    // A plan's own railings round its stairwells and open deck edges, on or off
    bool setRails(uint32_t id, bool on);
    // ... every plan's, and new plans' (one undo step)
    bool railsDefault = true;
    void setRailsAll(bool on);
    // A floor on an upper level over world cells a..b (the plan under them)
    uint32_t addDeck(glm::ivec2 cellA, glm::ivec2 cellB, int level);
    // A stair up from a level at a world column, climbing toward dir
    // (0 +x, 1 +z, 2 -x, 3 -z)
    // An L, U or spiral turns toward 'turn' (+1: toward plan::Stair::side())
    uint32_t addStair(glm::ivec2 at, int dir, int width, int level, int groundY = 0, const std::string& palette = "",
                      plan::StairShape shape = plan::StairShape::Straight, int turn = 1);
    // A fence or railing between world columns (on the plan there, or a
    // new one on the ground: a garden fence)
    uint32_t addFence(glm::ivec2 a, glm::ivec2 b, int groundY, plan::FenceStyle style, int height, int level = 0,
                      const std::string& palette = "", uint16_t block = 0);

    // ── Farms (game/Farms.h keeps what grows in them) ─────
    // A fenced farm over grid cells a to b, on the ground at groundY (the
    // ground under it levelled to that), its gate on side `gate` (0 N,
    // 1 E, 2 S, 3 W). Always a plan of its own. Returns its plan id.
    static constexpr int FARM_MAX_CELLS = 400;
    uint32_t addFarm(glm::ivec2 cellA, glm::ivec2 cellB, int groundY, int gate, const std::string& palette = "");
    // The farm plot under a point, if any: its plan, farm and cell, and
    // the world voxel at its soil's first corner (the plot's key)
    struct PlotHit { const plan::Plan* plan = nullptr; int farm = -1; glm::ivec2 cell{ 0 }; glm::ivec3 corner{ 0 }; };
    PlotHit plotAt(glm::ivec3 pos) const;
    // every plot of every farm (its soil's first corner)
    template <class F> void forEachPlot(F fn) const {
        for (const plan::Plan& p : plans)
            for (size_t i = 0; i < p.farms.size(); i++) {
                const plan::Farm& f = p.farms[i];
                for (int cz = f.lo().y; cz <= f.hi().y; cz++)
                    for (int cx = f.lo().x; cx <= f.hi().x; cx++)
                        fn(glm::ivec3(p.origin.x + cx * plan::GRID + 1, p.origin.y - 1, p.origin.z + cz * plan::GRID + 1), p, (int)i);
            }
    }

    // ── Snapping (the tools' cursor) ──────────────────────
    // The world voxel column a wall or pillar end goes to, near a point:
    // a part of a plan close by (a wall's end or middle, a pillar, a
    // foundation's corner) or another point given (an old build piece's
    // corner), else the grid's nearest point. free: none of it, the
    // column under the point
    static constexpr float SNAP_R = 4.0f;           // vox: how close a part pulls
    struct Snap { glm::ivec2 at{ 0 }; int kind = 0; };   // kind: 0 grid, 1 a part, 2 free
    Snap snap(glm::vec3 p, bool free, const std::vector<glm::ivec2>& extra = {}) const;

    bool setWallHeight(uint32_t id, int wall, int height);
    bool setFloor(uint32_t id, int floor);
    bool paint(uint32_t id, int wall, int side, uint16_t block);
    bool setPalette(uint32_t id, const std::string& palette);
    // ── Roofs ─────────────────────────────────────────────
    // A roof over world wall columns a..b (the plan under them gets it;
    // none: 0). axis -1: the ridge along the longer side. Returns the plan
    uint32_t addRoof(glm::ivec2 a, glm::ivec2 b, plan::RoofStyle style, int axis, int peak, int overhang, uint16_t block = 0, int level = 0);
    // A roof over a plan's walls (all of them: their outside line)
    uint32_t roofPlan(uint32_t id, plan::RoofStyle style, int axis, int peak, int overhang, uint16_t block = 0, int level = 0);
    // A roof over the room a world column is in (its walls' lines); not in
    // a room: over all the plan's walls
    uint32_t roofRoom(glm::ivec2 col, plan::RoofStyle style, int axis, int peak, int overhang, uint16_t block = 0, int level = 0);
    struct RoofHit { plan::Plan* plan = nullptr; int roof = -1; };
    // The roof a world voxel is in (or just on / under)
    RoofHit roofAt(glm::vec3 at);
    // Change a roof (its peak, style, ridge, overhang, block): one undo step
    bool setRoof(uint32_t id, int roof, const plan::Roof& to);
    static constexpr int MAX_PEAK = 60;

    // ── Openings (frames, doors, windows) ─────────────────
    // A frame in a wall, centred 'along' voxels from its first end (a
    // door at least as big as a door piece goes). One already there,
    // or overlapping, is replaced. Kept off the wall's ends and under
    // its top (a lintel stays). -1: no room for it
    int addOpening(uint32_t id, int wall, int along, int width, int height, int sill, plan::Fill fill, const std::string& door = "");
    // What fills an opening: nothing, a door, a window
    bool setOpeningFill(uint32_t id, int wall, int hole, plan::Fill fill);

    // Take away what's at a world voxel: a wall, else the foundation
    // under it. An empty plan goes. true: something went
    bool removeAt(glm::vec3 at);

    // ── Undo (the Build tab's) ────────────────────────────
    bool undoLast();
    size_t undoCount() const { return undo.size(); }

    // ── Hands on a plan's voxels ──────────────────────────
    // Every edit that isn't the plan's own: inside a plan, it's kept.
    // (WorldEditor::onEdit; GameSession hooks it up)
    void noteEdit(glm::ivec3 pos, uint16_t id, const std::string& label);

    // ── Making the voxels ─────────────────────────────────
    plan::Looks looksFor(const plan::Plan& p) const;
    // What the plan stands as: its voxels with what hands did laid over
    plan::Voxels target(const plan::Plan& p) const;
    // Make it again: only what's different from what stands is written
    void rebuild(plan::Plan& p) {
        std::vector<DoorWant> want = doorsWanted(p);
        dropDoors(p.id, &want);                     // before: a door that moves leaves its old place clear first
        writeDiff(p);
        placeDoors(p, want);                        // after: into the holes just cut
    }
    void writeDiff(const plan::Plan& p);
    // Every plan written out whole again (what stands made to match its
    // plans: an old save, or a world edited outside the game)
    void refreshAll() {
        for (plan::Plan& p : plans) { built[p.id].clear(); rebuild(p); }
    }
    size_t lastWritten = 0;                         // voxels the last rebuild wrote (tests)
    uint64_t revision() const { return rev; }       // changes whenever a plan's made again (the roof renderer)
    uint64_t rev = 1;

    // ── Saving (plans.dat) ────────────────────────────────
    void save(const std::string& path) const;
    // Read back; what stands is taken as made (the chunks were saved with it)
    void load(const std::string& path);
    // The same as text (a server's plans to its clients: Msg::Plans; a client's copy is never built from)
    void write(std::ostream& out) const;
    void read(std::istream& in);
    // Every block number in the plans through f (a client's copy: the server's numbers to its own)
    template <class F> void mapBlocks(F f) {
        for (plan::Plan& p : plans) {
            for (plan::Wall& w : p.walls) { w.paint[0] = f(w.paint[0]); w.paint[1] = f(w.paint[1]); }
            for (auto& q : p.pillars) q.block = f(q.block);
            for (auto& r : p.roofs) r.block = f(r.block);
            for (auto& t : p.stairs) t.block = f(t.block);
            for (auto& n : p.fences) n.block = f(n.block);
        }
        ++rev;
    }

    std::string defaultPalette = "tudor";

private:
    ChunkManager& world;
    WorldEditor& editor;
    std::vector<plan::Plan> plans;
    std::map<uint32_t, plan::Voxels> built;                                  // what each plan stands as
    std::map<uint32_t, std::unordered_map<int64_t, uint16_t>> overrides;     // hands' edits, in each building's frame
    std::vector<std::vector<plan::Plan>> undo;
    uint32_t nextId = 0;

    void snapshot() {
        undo.push_back(plans);
        if (undo.size() > UNDO_MAX) undo.erase(undo.begin());
    }
    bool planTouches(const plan::Plan& q, glm::ivec2 lo, glm::ivec2 hi) const;
    static glm::ivec2 local(const plan::Plan& p, glm::ivec2 worldVoxel) { return worldVoxel - glm::ivec2(p.origin.x, p.origin.z); }
    // the plan a wall (or pillar) between world voxel columns goes on: the
    // one whose foundation it's on, else one on the ground it touches,
    // else a new one on the ground
public:
    // the plan under world columns a..b, for building upstairs (none: 0)
    plan::Plan* planUpstairs(glm::ivec2 a, glm::ivec2 b);
    // a new wall's own height: none (0) when it's its level's; a level
    // built on for the first time takes it as its height
    static int ownHeight(plan::Plan& p, int level, int height);
private:
    plan::Plan* planFor(glm::ivec2 a, glm::ivec2 b, int groundY, const std::string& palette);
    // a new foundation's ground cleared above its floor (hills inside
    // the house), once; not part of the plan
    void clearOver(const plan::Plan& p, const plan::Foundation& f, int height = LEVEL_CLEAR);
    void unbuild(uint32_t id);
    void dropIfEmpty(uint32_t id);

    // ── Doors (door pieces in openings) ───────────────────
    std::map<uint32_t, std::vector<uint32_t>> doors;     // plan → the door pieces it placed
    std::set<std::string> quiet;                          // their edits' labels (not hand edits)
    struct DoorWant { uint16_t type = 0; glm::ivec3 spot{ 0 }; int rot = 0; std::string spec; size_t wall = 0, hole = 0; };
    std::vector<DoorWant> doorsWanted(const plan::Plan& p) const;
    static bool sameDoor(const StructureInstance& s, const DoorWant& d) {
        return s.type == d.type && s.origin == d.spot && s.rot == d.rot && s.spec == d.spec;
    }
    // Remove the plan's doors that aren't wanted any more (keep: what
    // is; null: all of them)
    void dropDoors(uint32_t id, const std::vector<DoorWant>* keep);
    void placeDoors(plan::Plan& p, const std::vector<DoorWant>& want);
};
