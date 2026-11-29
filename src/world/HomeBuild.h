#pragma once
// ══════════════════════════════════════════════════════════
// HomeBuild — a generated home (game/HomeGen.h) put in a world
// ══════════════════════════════════════════════════════════
// The plan goes to the PlanManager (walls, doors, windows, floors,
// stair, roofs: rebuildable like anything made with the hammer); the
// furniture is placed as structures inside it (a bed in each bedroom,
// the kitchen's hearth, the workshop's forge), so they're the plan's
// hand edits and stay through its rebuilds. Headless (tests/home_test.cpp).
// (Claude, 2026-11-27)
#include "../game/HomeGen.h"
#include "PlanManager.h"
#include "StructureManager.h"
#include <string>

namespace homegen {

// Which way a structure faces when turned: the side of its box its top
// layer leans to (a bed's headboard), as N E S W; -1 even
inline int leanOf(const VoxelVolume& v) {
    glm::vec2 sum(0.0f); int n = 0;
    const int y = v.size.y - 1;
    for (int z = 0; z < v.size.z; z++) for (int x = 0; x < v.size.x; x++)
        if (v.at(x, y, z) != BLOCK_AIR) { sum += glm::vec2((float)x + 0.5f, (float)z + 0.5f); n++; }
    if (!n) return -1;
    glm::vec2 c = sum / (float)n - glm::vec2(v.size.x, v.size.z) * 0.5f;
    if (std::fabs(c.x) < 0.75f && std::fabs(c.y) < 0.75f) return -1;
    if (std::fabs(c.x) > std::fabs(c.y)) return c.x > 0 ? 1 : 3;
    return c.y > 0 ? 2 : 0;
}

// The furniture, placed in a plan made from 'h' (already built). Returns how many went in
inline int furnish(const Home& h, const plan::Plan& p, StructureManager& sm, EditSource src = EditSource::Command) {
    const int G = plan::GRID;
    int placed = 0;
    for (size_t lv = 0; lv < h.floors.size(); lv++) {
        const Floor& fl = h.floors[lv];
        const int y = p.levelY((int)lv);
        for (const Furn& f : fl.furn) {
            const std::string name = f.kind;
            uint16_t type = gStructures.find(name);
            if (!type) continue;
            // the turn: a bed's head (its tall end) to the wall; the others long side along it
            int rot = 0, best = -1;
            for (int r = 0; r < 4; r++) {
                StructureInstance probe; probe.type = type; probe.rot = r;
                const VoxelVolume& v = StructureManager::shapeOf(probe, 0);
                int score;
                if (name == "bed") score = leanOf(v) == f.face ? 2 : 0;
                else { bool alongX = f.face == 0 || f.face == 2; score = (alongX ? v.size.x >= v.size.z : v.size.z >= v.size.x) ? 1 : 0; }
                if (score > best) { best = score; rot = r; }
            }
            StructureInstance probe; probe.type = type; probe.rot = rot;
            const VoxelVolume& v = StructureManager::shapeOf(probe, 0);
            // the squares' free columns (plan-local), the walls on the grid lines
            const int x0 = f.cells.x * G + 2, x1 = (f.cells.x + f.cells.w) * G - 2;
            const int z0 = f.cells.y * G + 2, z1 = (f.cells.y + f.cells.h) * G - 2;
            int lx = (x0 + x1 + 1) / 2 - v.size.x / 2, lz = (z0 + z1 + 1) / 2 - v.size.z / 2;
            if (f.face == 0) lz = z0; else if (f.face == 2) lz = z1 - v.size.z + 1;
            else if (f.face == 1) lx = x1 - v.size.x + 1; else lx = x0;
            // a bed is a column wider than its square: lean it to the side the room goes on
            const int cellW = (f.face == 0 || f.face == 2) ? x1 - x0 + 1 : z1 - z0 + 1;
            const int sizeW = (f.face == 0 || f.face == 2) ? v.size.x : v.size.z;
            if (sizeW > cellW) {
                const int room = fl.cell[(size_t)(f.cells.y * h.W + f.cells.x)];
                auto inRoom = [&](int x, int yy) { return x >= 0 && yy >= 0 && x < h.W && yy < h.H && fl.cell[(size_t)(yy * h.W + x)] == room; };
                if (f.face == 0 || f.face == 2) {
                    bool rightFree = inRoom(f.cells.x + f.cells.w, f.cells.y), leftFree = inRoom(f.cells.x - 1, f.cells.y);
                    lx = rightFree ? x0 : leftFree ? x1 - v.size.x + 1 : lx;
                } else {
                    bool downFree = inRoom(f.cells.x, f.cells.y + f.cells.h), upFree = inRoom(f.cells.x, f.cells.y - 1);
                    lz = downFree ? z0 : upFree ? z1 - v.size.z + 1 : lz;
                }
            }
            glm::ivec3 low(p.origin.x + lx, y, p.origin.z + lz);
            if (sm.place(type, low + v.anchor, rot, src, 0)) placed++;
        }
    }
    return placed;
}

// Build a home: the plan, then its furniture. origin: the world voxel of
// square (0, 0)'s corner (snapped here to the 3 ft grid). Returns the plan's id
inline uint32_t build(const Home& h, glm::ivec3 origin, const std::string& palette, PlanManager& plans, StructureManager* sm,
                      int* furniture = nullptr, PlanLook look = {}) {
    const int G = plan::GRID;
    origin.x = (int)std::floor((float)origin.x / G) * G;
    origin.z = (int)std::floor((float)origin.z / G) * G;
    plan::Plan p = toPlan(h, origin, palette, look);
    uint32_t id = plans.addPlan(std::move(p));
    int n = 0;
    if (id && sm) if (const plan::Plan* built = plans.get(id)) n = furnish(h, *built, *sm);
    if (furniture) *furniture = n;
    return id;
}

} // namespace homegen
