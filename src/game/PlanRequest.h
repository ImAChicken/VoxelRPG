#pragma once
// PlanRequest — the hammer's Build tab (plans: game/BuildPlan.h,
// world/PlanManager.h) as one line of text per edit, so the same edit
// runs in your own world and on a server (Eddie, 2026-12-17: "Fix the
// rest of the multiplayer issues").
//
//   PlayerInteraction::planKeys works out what the player means (the
//   aim, the drag, the snapping) and makes a line; offline run() does it
//   at once, on a server it goes as WorldRequest Op::Plan (the line in
//   `name`) and ServerHost::plan runs it there, `from` the player's body
//   (anything farther than REACH is refused). What it says (laid, or why
//   not) comes back as a Notice. The server sends its plans to everyone
//   (Msg::Plans: PlanManager::write), so the cursor, the snapping and the
//   roofs drawn smooth see the same plans on every client.
//
//   undo                                            the last plan edit (anyone's, on a server)
//   rails <0|1>                                     railings on every plan (and new ones)
//   railsdef <0|1>                                  railings on new ones only
//   deck  ax az bx bz level                         a floor upstairs (cells)
//   found ax az bx bz y floor palette               a foundation (cells)
//   farm  ax az bx bz y gate palette                a fenced farm (cells)
//   pillar x z y size round level palette           (voxels)
//   room / wall ax az bx bz y height thick palette level
//   open  plan wall along width height sill fill door
//   roof  plan roof style peak overhang axis block  a roof made again as this
//   roofroom x z style peak overhang level          a roof over the room there
//   roofrect ax az bx bz style peak overhang level  … over a rectangle
//   stair x z dir width level y palette shape turn
//   fence ax az bx bz y style height level palette
//   paint plan wall side block
//   wallh plan wall height / levelh plan level height / floor plan floor
//   remove x y z                                    what's of a plan there
//
// Names, not numbers, for blocks ("-": none / the palette's), and "-" for
// an empty palette or door, so a line reads the same on every machine.
#include "BuildPlan.h"
#include "../world/PlanManager.h"
#include "../voxel/VoxelRegistry.h"
#include <glm/glm.hpp>
#include <cmath>
#include <sstream>
#include <string>

namespace planreq {

inline constexpr float REACH = 256.0f;          // voxels from the body (the build camera looks from above)

inline std::string word(const std::string& s) { return s.empty() ? std::string("-") : s; }
inline std::string unword(const std::string& s) { return s == "-" ? std::string() : s; }
inline std::string blockName(uint16_t b) { return b ? word(gRegistry.get(b).name) : std::string("-"); }
inline uint16_t blockId(const std::string& s) { return s == "-" ? 0 : gRegistry.getIDByName(s); }

// Make a line: planreq::line("found", a.x, a.y, ...)
inline void put(std::ostringstream&) {}
template <class T, class... R> void put(std::ostringstream& o, const T& v, const R&... rest) { o << " " << v; put(o, rest...); }
template <class... A> std::string line(const char* op, const A&... args) { std::ostringstream o; o.precision(9); o << op; put(o, args...); return o.str(); }

// Do it: what to tell the player ("" nothing). With `from`, refused
// farther than REACH from there (a server's check)
inline std::string run(PlanManager& plans, const std::string& text, const glm::vec3* from = nullptr) {
    std::istringstream in(text);
    std::string op; in >> op;
    const int G = plan::GRID;
    auto far = [&](glm::vec2 xz) { return from && glm::length(glm::vec2(from->x, from->z) - xz) > REACH; };
    auto farCells = [&](glm::ivec2 a) { return far(glm::vec2(a) * (float)G); };
    auto farPlan = [&](uint32_t id) -> plan::Plan* {
        plan::Plan* p = plans.get(id);
        if (!p) return nullptr;
        return far(glm::vec2(p->origin.x, p->origin.z)) ? nullptr : p;
    };
    const char* tooFar = "too far away to build there";
    if (op == "undo") return plans.undoLast() ? "undone" : "nothing to undo";
    if (op == "rails" || op == "railsdef") {
        int on = 0; in >> on;
        plans.railsDefault = on != 0;
        if (op == "railsdef") return "";
        plans.setRailsAll(on != 0);
        return on ? "railings round stairwells and open floor edges" : "no railings of their own (the fence tool still makes them)";
    }
    if (op == "deck") {
        glm::ivec2 a, b; int lv = 0;
        if (!(in >> a.x >> a.y >> b.x >> b.y >> lv)) return "";
        if (farCells(a)) return tooFar;
        return plans.addDeck(a, b, lv) ? "" : "a floor goes over a building";
    }
    if (op == "found" || op == "farm") {
        glm::ivec2 a, b; int y = 0, k = 0; std::string pal;
        if (!(in >> a.x >> a.y >> b.x >> b.y >> y >> k >> pal)) return "";
        if (farCells(a)) return tooFar;
        const glm::ivec2 n = glm::abs(b - a) + glm::ivec2(1);
        if (op == "found") {
            if (n.x * n.y > 400) return "a foundation of at most 400 cells (60 x 60 ft)";
            return plans.addFoundation(a, b, y, k, unword(pal)) ? "foundation " + std::to_string(n.x * 3) + " x " + std::to_string(n.y * 3) + " ft" : "";
        }
        if (n.x * n.y > PlanManager::FARM_MAX_CELLS) return "a farm of at most 400 plots (60 x 60 ft)";
        return plans.addFarm(a, b, y, k & 3, unword(pal))
             ? "farm " + std::to_string(n.x * 3) + " x " + std::to_string(n.y * 3) + " ft, " + std::to_string(n.x * n.y) + " plots" : "";
    }
    if (op == "pillar") {
        glm::ivec2 at; int y = 0, size = 0, round = 0, lv = 0; std::string pal;
        if (!(in >> at.x >> at.y >> y >> size >> round >> lv >> pal)) return "";
        if (far(glm::vec2(at))) return tooFar;
        plans.addPillar(at, y, size, round != 0, 0, unword(pal), lv);
        return "";
    }
    if (op == "room" || op == "wall") {
        glm::ivec2 a, b; int y = 0, h = 0, thick = 0, lv = 0; std::string pal;
        if (!(in >> a.x >> a.y >> b.x >> b.y >> y >> h >> thick >> pal >> lv)) return "";
        if (far(glm::vec2(a))) return tooFar;
        const uint32_t id = op == "room" ? plans.addRoom(a, b, y, h, thick, unword(pal), lv) : plans.addWall(a, b, y, h, thick, unword(pal), lv);
        return id ? "" : op == "room" ? "a room needs width and depth" : "drag to where the wall ends";
    }
    if (op == "open") {
        uint32_t id = 0; int wall = 0, along = 0, w = 0, h = 0, sill = 0, fill = 0; std::string door;
        if (!(in >> id >> wall >> along >> w >> h >> sill >> fill >> door)) return "";
        if (!farPlan(id)) return tooFar;
        return plans.addOpening(id, wall, along, w, h, sill, (plan::Fill)std::clamp(fill, 0, 2), unword(door)) < 0 ? "no room for that in this wall" : "";
    }
    if (op == "roof") {
        uint32_t id = 0; int idx = 0, style = 0, peak = 0, over = 0, axis = 0; std::string block;
        if (!(in >> id >> idx >> style >> peak >> over >> axis >> block)) return "";
        plan::Plan* p = farPlan(id);
        if (!p) return tooFar;
        if (idx < 0 || idx >= (int)p->roofs.size()) return "";
        plan::Roof r = p->roofs[(size_t)idx];
        r.style = (plan::RoofStyle)std::clamp(style, 0, 3); r.peak = std::max(0, peak); r.overhang = std::max(0, over); r.axis = axis & 3;
        r.block = blockId(block);
        plans.setRoof(id, idx, r);
        return "";
    }
    if (op == "roofroom" || op == "roofrect") {
        glm::ivec2 a, b; int style = 0, peak = 0, over = 0, lv = 0;
        if (op == "roofroom") { if (!(in >> a.x >> a.y >> style >> peak >> over >> lv)) return ""; }
        else if (!(in >> a.x >> a.y >> b.x >> b.y >> style >> peak >> over >> lv)) return "";
        if (far(glm::vec2(a))) return tooFar;
        const plan::RoofStyle st = (plan::RoofStyle)std::clamp(style, 0, 3);
        const uint32_t made = op == "roofroom" ? plans.roofRoom(a, st, -1, peak, over, 0, lv) : plans.addRoof(a, b, st, -1, peak, over, 0, lv);
        return made ? "" : "a roof goes over a building's walls";
    }
    if (op == "stair") {
        glm::ivec2 at; int dir = 0, w = 0, lv = 0, y = 0, shape = 0, turn = 1; std::string pal;
        if (!(in >> at.x >> at.y >> dir >> w >> lv >> y >> pal >> shape >> turn)) return "";
        if (far(glm::vec2(at))) return tooFar;
        return plans.addStair(at, dir & 3, w, lv, y, unword(pal), (plan::StairShape)std::clamp(shape, 0, 3), turn >= 0 ? 1 : -1)
             ? "" : "a stair upstairs goes in a building";
    }
    if (op == "fence") {
        glm::ivec2 a, b; int y = 0, style = 0, h = 0, lv = 0; std::string pal;
        if (!(in >> a.x >> a.y >> b.x >> b.y >> y >> style >> h >> lv >> pal)) return "";
        if (far(glm::vec2(a))) return tooFar;
        return plans.addFence(a, b, y, (plan::FenceStyle)style, h, lv, unword(pal)) ? "" : "drag to where it ends";
    }
    if (op == "paint") {
        uint32_t id = 0; int wall = 0, side = 0; std::string block;
        if (!(in >> id >> wall >> side >> block)) return "";
        if (!farPlan(id)) return tooFar;
        plans.paint(id, wall, side, blockId(block));
        return "";
    }
    if (op == "wallh" || op == "levelh" || op == "floor") {
        uint32_t id = 0; int k = 0, to = 0;
        if (op == "floor") { if (!(in >> id >> to)) return ""; }
        else if (!(in >> id >> k >> to)) return "";
        if (!farPlan(id)) return tooFar;
        if (op == "wallh") plans.setWallHeight(id, k, to);
        else if (op == "levelh") plans.setLevelHeight(id, k, to);
        else plans.setFloor(id, to);
        return "";
    }
    if (op == "remove") {
        glm::vec3 at;
        if (!(in >> at.x >> at.y >> at.z)) return "";
        if (far(glm::vec2(at.x, at.z))) return tooFar;
        return plans.removeAt(at) ? "" : "nothing of a plan there";
    }
    return "";
}

} // namespace planreq
