#pragma once
// ══════════════════════════════════════════════════════════
// A corrupted pocket world: nothing but sky
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-17; ROADMAP "The golden pole and the corrupted
// pocket world".) A pocket world's land is never generated: every chunk
// it has was copied out of the world it came from while the corruption
// spread (world/Corruption.h), cut round into a floating disc, and saved
// in its folder. Anything else is open air over a void, so the disc
// floats in a red sky. Its chunks line up voxel for voxel with the world
// it came from, so crossing between the two is near seamless.
// What it can have besides: a far island and a course of stones
// (worldgen/PocketCourse.h) and a second door's sky rooms (worldgen/PocketArena.h),
// made here from world.vxrp `course=`.
#include "../chunk/TerrainGenerator.h"
#include "PocketCourse.h"

class PocketGenerator : public TerrainGenerator {
public:
    PocketGenerator(uint64_t seed, int sizeChunks) : TerrainGenerator((int)seed), size(sizeChunks) {}
    pocket::Course course;        // (set before any chunk is made: setCourse)
    void setCourse(const std::string& text) { course.read(text); }
    // no ground but the course's (floor at or over ground: the column is air)
    TerrainColumn column(int wx, int wz) const override {
        TerrainColumn c;
        c.ground = 1; c.floor = 1; c.subDepth = 0; c.top = BLOCK_AIR; c.sub = BLOCK_AIR; c.deep = BLOCK_AIR;
        course.column(wx, wz, c);
        course.arena.column(wx, wz, c);
        course.duel.column(wx, wz, c);
        return c;
    }
    int getSurfaceY(int wx, int wz) const override { const TerrainColumn c = column(wx, wz); return c.ground > c.floor ? c.ground : 0; }
    // the far island's arch, the door's other end; the sky rooms' walls, pillars and arches (PocketArena.h)
    int partsTop(int cx, int cz) const override {
        return std::max({ archIn(cx, cz) ? course.arrive.y + pocket::Course::OPEN_H + 5 : 0, course.arena.partsIn(cx, cz) ? course.arena.partsTop() : 0,
                          course.duel.partsIn(cx, cz) ? course.duel.partsTop() : 0 });
    }
    void carveSection(uint16_t* vox, int x0, int z0, int y0, const std::vector<TerrainColumn>&) const override {
        if (course.arena.partsIn(x0 / VOXEL_DIM, z0 / VOXEL_DIM)) course.arena.parts(vox, x0, z0, y0);
        if (course.duel.partsIn(x0 / VOXEL_DIM, z0 / VOXEL_DIM)) course.duel.parts(vox, x0, z0, y0);
        if (!archIn(x0 / VOXEL_DIM, z0 / VOXEL_DIM)) return;
        course.arch(course.arrive, [&](glm::ivec3 p, uint16_t id) {
            if (p.x >= x0 && p.x < x0 + VOXEL_DIM && p.z >= z0 && p.z < z0 + VOXEL_DIM && p.y >= y0 && p.y < y0 + VOXEL_DIM)
                vox[(size_t)Chunk::index(p.x - x0, p.y - y0, p.z - z0)] = id;
        });
    }
    float forestCover(int wx, int wz) const override { (void)wx; (void)wz; return 0.0f; }
    // (where the disc is comes from the pocket's own file: GameSession::corruption)
    glm::ivec3 spawnPoint(int worldSizeX, int worldSizeZ) const override {
        return glm::ivec3(worldSizeX * VOXEL_DIM / 2, 300, worldSizeZ * VOXEL_DIM / 2);
    }
    bool treeInCell(int, int, int&, int&, int&) const override { return false; }
    bool decorInCell(int, int, DecorPlace&) const override { return false; }
    bool rockInCell(int, int, RockPlace&) const override { return false; }
private:
    bool archIn(int cx, int cz) const {
        if (!course.on) return false;
        const int r = 10, x = course.arrive.x, z = course.arrive.z, D = VOXEL_DIM;
        return x + r >= cx * D && x - r < (cx + 1) * D && z + r >= cz * D && z - r < (cz + 1) * D;
    }
    int size;
};
