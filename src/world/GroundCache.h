#pragma once
#include <cstdint>
#include <unordered_map>
#include <glm/glm.hpp>
#include "chunk/ChunkManager.h"
#include "render/SmoothMesher.h"
#include "world/VoxelMemo.h"

// ══════════════════════════════════════════════════════════
// Where the drawn ground is, kept (Claude, 2026-12-03)
// ══════════════════════════════════════════════════════════
// smooth::groundHeight works out the smooth skin's quads over the 9
// columns round a point from some 1,200 voxels; feet, ragdolls (and
// anything else that should sit on the drawn ground) asked it again and
// again for the same few columns. This keeps each column's quad (per
// height band asked from) and only works one out again when the voxels
// round it may have changed: each kept quad carries the stamps of the
// chunks its reads reached (ChunkManager::groundStampAt), and a stamp that
// moved on throws it out. A hit is 9 lookups and a little arithmetic.
// The same answers as groundHeight, bit for bit (tested). Not shared
// between threads: one per user (main.cpp has one for the feet, the
// ragdolls their own). The block facts come from the caller (what's
// solid, what's smooth ground: the render table on a client).
struct GroundCache {
    struct Kept {
        smooth::GroundQuad quad;
        uint32_t stamp = 0;         // (the chunks' stamps combined, when it was made)
    };
    std::unordered_map<uint64_t, Kept> kept;
    VoxelMemo memo;                 // (the voxels read while making them)
    size_t limit = 60000;           // kept quads at most (about 7 MB); past it, start again
    int hits = 0, misses = 0;       // (since made: for F3 and tests)

    static uint64_t key(int qx, int qz, int yhi, int reach) {
        return ((uint64_t)(uint32_t)(qx + 1048576) << 43) ^ ((uint64_t)(uint32_t)(qz + 1048576) << 22)
             ^ ((uint64_t)(uint32_t)(yhi + 4096) << 8) ^ (uint64_t)(uint32_t)reach;
    }
    // the stamps of the chunks a column's quad reads (its column, 2 + R + 1 voxels each way)
    static uint32_t stampOf(const ChunkManager& w, int qx, int qz) {
        const int r = 2 + smooth::R + 1;
        const int cx0 = (int)std::floor((float)(qx - r) / VOXEL_DIM), cx1 = (int)std::floor((float)(qx + r) / VOXEL_DIM);
        const int cz0 = (int)std::floor((float)(qz - r) / VOXEL_DIM), cz1 = (int)std::floor((float)(qz + r) / VOXEL_DIM);
        uint32_t s = 2166136261u;
        for (int cx = cx0; cx <= cx1; cx++) for (int cz = cz0; cz <= cz1; cz++) { s ^= w.groundStampAt(cx, cz) + 0x9E3779B9u; s *= 16777619u; }
        return s;
    }

    // As smooth::groundHeight; solid / smoothAt / waterAt take a block id
    template <class SolidId, class SmoothId, class WaterId>
    bool height(const ChunkManager& w, const SolidId& solidId, const SmoothId& smoothId, const WaterId& waterId,
                float x, float y, float z, float& h, glm::vec3* normal = nullptr, int reach = 3) {
        const int fx = (int)std::floor(x), fz = (int)std::floor(z);
        int ylo, yhi;
        smooth::groundRows(y, reach, ylo, yhi);
        const smooth::GroundQuad* p[9];
        uint32_t st[9];
        bool all = true;
        for (int i = 0; i < 9; i++) {
            int qx, qz;
            smooth::groundColumn(i, fx, fz, qx, qz);
            st[i] = stampOf(w, qx, qz);
            auto it = kept.find(key(qx, qz, yhi, reach));
            if (it != kept.end() && it->second.stamp == st[i]) p[i] = &it->second.quad;
            else { p[i] = nullptr; all = false; }
        }
        if (!all) {
            misses++;
            memo.begin(&w);
            auto solid = [&](int a, int b, int c) { return solidId(memo.at(a, b, c)); };
            auto smoothAt = [&](int a, int b, int c) { return smoothId(memo.at(a, b, c)); };
            auto waterAt = [&](int a, int b, int c) { return waterId(memo.at(a, b, c)); };
            smooth::GroundQuad q[9];
            if (!smooth::groundQuads(solid, smoothAt, waterAt, fx, fz, ylo, yhi, q)) return false;
            if (kept.size() + 9 > limit) kept.clear();
            for (int i = 0; i < 9; i++) {
                int qx, qz;
                smooth::groundColumn(i, fx, fz, qx, qz);
                Kept& k = kept[key(qx, qz, yhi, reach)];
                k.quad = q[i]; k.stamp = st[i];
            }
            for (int i = 0; i < 9; i++) {      // (the pointers, after every insert: a rehash moves them)
                int qx, qz;
                smooth::groundColumn(i, fx, fz, qx, qz);
                p[i] = &kept[key(qx, qz, yhi, reach)].quad;
            }
        } else hits++;
        return smooth::pickGround(p, x, z, h, normal);
    }
};
