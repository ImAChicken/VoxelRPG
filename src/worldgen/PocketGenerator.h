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
#include "../chunk/TerrainGenerator.h"

class PocketGenerator : public TerrainGenerator {
public:
    PocketGenerator(uint64_t seed, int sizeChunks) : TerrainGenerator((int)seed), size(sizeChunks) {}
    // no ground anywhere (floor at or over ground: the column is air)
    TerrainColumn column(int wx, int wz) const override {
        (void)wx; (void)wz;
        TerrainColumn c;
        c.ground = 1; c.floor = 1; c.subDepth = 0; c.top = BLOCK_AIR; c.sub = BLOCK_AIR; c.deep = BLOCK_AIR;
        return c;
    }
    int getSurfaceY(int wx, int wz) const override { (void)wx; (void)wz; return 0; }
    float forestCover(int wx, int wz) const override { (void)wx; (void)wz; return 0.0f; }
    // (where the disc is comes from the pocket's own file: GameSession::corruption)
    glm::ivec3 spawnPoint(int worldSizeX, int worldSizeZ) const override {
        return glm::ivec3(worldSizeX * VOXEL_DIM / 2, 300, worldSizeZ * VOXEL_DIM / 2);
    }
    bool treeInCell(int, int, int&, int&, int&) const override { return false; }
    bool decorInCell(int, int, DecorPlace&) const override { return false; }
    bool rockInCell(int, int, RockPlace&) const override { return false; }
private:
    int size;
};
