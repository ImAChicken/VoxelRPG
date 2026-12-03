#pragma once
#include <cstdint>
#include "chunk/ChunkManager.h"

// ══════════════════════════════════════════════════════════
// A short memory of voxel lookups (Claude, 2026-12-03)
// ══════════════════════════════════════════════════════════
// Asking where the drawn ground is (smooth::groundHeight: feet and
// ragdolls) reads some 1200 voxels round a point, each up to three times
// (solid? smooth? water?), and both feet of a body read nearly the same
// box. Each read of a packed chunk walks its runs. This keeps the last
// few thousand answers; begin() forgets them all (each frame, so edits
// show at once). One per thread: not shared.
struct VoxelMemo {
    struct E { int x = 0, y = 0, z = 0; uint16_t t = 0; uint32_t stamp = 0; };
    static constexpr uint32_t SIZE = 8192;   // (a power of two)
    E e[SIZE];
    uint32_t stamp = 1;
    const ChunkManager* world = nullptr;
    void begin(const ChunkManager* w) { world = w; if (++stamp == 0) { for (E& q : e) q.stamp = 0; stamp = 1; } }
    uint16_t at(int x, int y, int z) {
        const uint32_t h = ((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u) ^ ((uint32_t)z * 83492791u);
        E& q = e[(h ^ (h >> 13)) & (SIZE - 1)];
        if (q.stamp == stamp && q.x == x && q.y == y && q.z == z) return q.t;
        q.x = x; q.y = y; q.z = z; q.stamp = stamp;
        q.t = world ? world->typeAtVoxel(x, y, z) : (uint16_t)0;
        return q.t;
    }
};
