#pragma once
#include "../physics/RigidVoxelBody.h"
#include "../voxel/VoxelRegistry.h"
#include <cmath>
#include <vector>

// ══════════════════════════════════════════════════════════
// The ATV's voxels (sim/Atv.h; drawn by render/PropRenderer.h)
// ══════════════════════════════════════════════════════════
// Built in code like the held models: the body (frame, red
// fenders, a black seat, handlebars, racks) in the ATV's own space
// (x forward, y up, z right; 0 at the middle of the chassis at axle
// height), and one wheel (a 6-voxel tyre round a hub, 3 wide) drawn
// four times, steered and spun. 1 voxel = 4 in. (Claude, 2026-12-01)
namespace atvmodel {

inline std::vector<VoxelPiece> body() {
    std::vector<VoxelPiece> v;
    auto id = [](const char* n, uint16_t fb) { uint16_t i = gRegistry.getIDByName(n); return i ? i : fb; };
    const uint16_t metal = id("iron_block", BLOCK_STONE), red = id("wool_red", BLOCK_STONE),
                   black = id("obsidian", BLOCK_STONE), glass = id("glass", BLOCK_STONE);
    auto box = [&](int x0, int x1, int y0, int y1, int z0, int z1, uint16_t b) {
        for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) for (int z = z0; z <= z1; z++) v.push_back({ { x, y, z }, b });
    };
    box(-7, 6, 0, 0, -3, 2, metal);          // the frame
    box(-2, 1, 0, 0, -6, 5, metal);          // footrests
    box(-1, 4, 1, 3, -2, 1, metal);          // the engine
    box(0, 4, 4, 4, -3, 2, red);             // the tank
    box(-6, 0, 4, 5, -2, 1, black);          // the seat
    box(3, 9, 3, 3, -6, 5, red);             // front fenders and nose
    box(6, 9, 4, 4, -2, 1, red);
    box(-9, -3, 3, 3, -6, 5, red);           // rear fenders
    box(8, 9, 5, 5, -4, 3, metal);           // the front rack
    box(-9, -8, 4, 4, -4, 3, metal);         // the rear rack
    box(3, 3, 5, 7, -1, 0, metal);           // the steering stem
    box(3, 3, 7, 7, -6, 5, metal);           // the handlebars
    box(3, 3, 7, 7, -7, -6, black);          // grips
    box(3, 3, 7, 7, 5, 6, black);
    box(10, 10, 3, 3, -3, -2, glass);        // headlights
    box(10, 10, 3, 3, 1, 2, glass);
    return v;
}
// A wheel round its middle: x forward, y up, 3 wide in z (from -1 to 1)
inline std::vector<VoxelPiece> wheel() {
    std::vector<VoxelPiece> v;
    uint16_t black = gRegistry.getIDByName("obsidian"), metal = gRegistry.getIDByName("iron_block");
    if (!black) black = BLOCK_STONE;
    if (!metal) metal = BLOCK_STONE;
    for (int x = -3; x <= 2; x++)
        for (int y = -3; y <= 2; y++) {
            const float cx = x + 0.5f, cy = y + 0.5f, r = std::sqrt(cx * cx + cy * cy);
            if (r > 3.1f) continue;
            for (int z = -1; z <= 1; z++) v.push_back({ { x, y, z }, r < 1.3f ? metal : black });
        }
    return v;
}

} // namespace atvmodel
