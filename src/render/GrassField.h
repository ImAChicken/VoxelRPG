#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// ══════════════════════════════════════════════════════════
// Grass blades round the camera (Settings > Grass)
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-03; ROADMAP "Rendering: the look" step 8. Eddie, after an
// anime grass tutorial: "We may want to implement something like this. With
// lod so we don't draw everything", and "the grass blades shouldn't be drawn
// under our placed grass".)
//
// A field of thin blades over grass blocks near the camera, made on the
// graphics card each frame from a small map of the ground round the camera:
// nothing kept in the chunk meshes. The map (this file) holds, for each voxel
// column in a square round the camera, the top of its grass block (where the
// blades root), and whether blades grow there: not where a plant block
// already stands (tall grass, tufts: the placed grass stays as it is; round
// flowers they grow as anywhere),
// not on paths or anything but grass, not under water; darker under leaves.
// It follows the camera a column at a time (only the columns coming into the
// square are read) and re-reads a few rows a frame (edits show within a
// second). shaders/grass.vert makes the blades from it: a few per voxel near,
// thinning with distance and none past the field's edge (the ground's own
// colour carries on); bending with the wind; lit as one soft mass, two greens
// mixed by noise, darker at the roots. They cast no shadows.
//
// Short: 32 voxels round, 7 blades a voxel; Full: 46 round, 12 a voxel.
//
// A second, coarser map (gGrassFar: a cell every 'step' voxels, the column in
// its middle read) feeds the grass cards past the blades (Settings > Grass
// far: shaders/grasscard.*); the same reading, its cells counted in steps.

struct GrassField {
    static constexpr int N = 96;             // the map's width (voxel columns)
    static constexpr int SCAN_UP = 24, SCAN_DOWN = 48;   // how far above / below the camera a column is read
    static constexpr int REFRESH_ROWS = 3;   // rows re-read each frame (edits, chunks arriving)

    struct Col { float top = 0.0f, flags = 0.0f, wx = 1e9f, wz = 1e9f; };   // (as the texture: RGBA32F)
    std::vector<Col> cols = std::vector<Col>((size_t)N * N);
    bool dirty = true;                       // (the renderer sends the map again: OpenGLRenderer::drawGrass; no GL here)
    int refreshRow = 0;
    glm::ivec2 centre{ 0, 0 };               // (in cells: voxels / step)
    int step = 1;                            // voxels a cell (1 the blades' map; the cards' coarser)

    int scanUp = SCAN_UP, scanDown = SCAN_DOWN, refreshRows = REFRESH_ROWS;   // (the coarser map reads further, re-reads fewer)

    explicit GrassField(int cellStep = 1) : step(cellStep) {
        if (step > 1) { scanUp = 40; scanDown = 72; refreshRows = 1; }
    }

    // Read the columns that changed: those now in the square round 'cam'
    // that weren't, and a few rows to catch edits. kindAt(x, y, z): 0 air or
    // see-through, 1 grass ground, 2 other solid ground, 3 water, 4 a short
    // grass plant block (tufts), 5 leaves, 6 a tall grass plant, 8 + c a
    // flower of colour c (0-7: shaders/grass.vert FLOWER). Plants are kept
    // in the column (flags / 4: 0 none, 1 short grass, 2 tall grass, 3 + c a
    // flower): Settings > Plants up close draws them with the blades (and
    // with Sprites, no blades under placed grass, as before)
    template <class KindFn>
    void update(glm::vec3 cam, const KindFn& kindAt) {
        centre = glm::ivec2((int)std::floor(cam.x / (float)step), (int)std::floor(cam.z / (float)step));
        const int x0 = centre.x - N / 2, z0 = centre.y - N / 2;
        const int camY = (int)std::floor(cam.y);
        for (int dz = 0; dz < N; dz++)
        for (int dx = 0; dx < N; dx++) {
            const int wx = x0 + dx, wz = z0 + dz;
            Col& c = at(wx, wz);
            const bool stale = c.wx != (float)wx || c.wz != (float)wz;
            const bool refresh = ((wz % N) + N) % N >= refreshRow && ((wz % N) + N) % N < refreshRow + refreshRows;
            if (!stale && !refresh) continue;
            read(c, wx, wz, wx * step + step / 2, wz * step + step / 2, camY, scanUp, scanDown, kindAt);
            dirty = true;
        }
        refreshRow = (refreshRow + refreshRows) % N;
    }

    Col& at(int wx, int wz) { return cols[(size_t)(((wz % N) + N) % N) * N + (size_t)(((wx % N) + N) % N)]; }

    template <class KindFn>
    static void read(Col& c, int cx, int cz, int wx, int wz, int camY, int up, int down, const KindFn& kindAt) {
        c.wx = (float)cx; c.wz = (float)cz;                 // (the cell: the voxel column itself in the blades' map)
        c.top = 0.0f; c.flags = 0.0f;
        bool shade = false;
        int above = 0;                                  // the kind just over the one being looked at
        for (int y = camY + up; y >= camY - down; y--) {
            const int k = kindAt(wx, y, wz);
            if (k == 5) { shade = true; above = k; continue; }
            if (k == 0) { above = k; continue; }
            if (k == 4 || k == 6 || k >= 8) { above = k; continue; }
            if (k == 3) return;                         // (water: no blades)
            // the ground: blades only on grass with open air (or a plant) over it
            if (k == 1 && (above == 0 || above == 4 || above == 6 || above >= 8)) {
                const int plant = above == 4 ? 1 : above == 6 ? 2 : above >= 8 ? 3 + std::min(above - 8, 7) : 0;
                c.top = (float)(y + 1);
                c.flags = 1.0f + (shade ? 2.0f : 0.0f) + 4.0f * (float)plant;   // 1 blades, 2 under leaves, 4 x the plant
            } else {
                c.top = (float)(y + 1);                 // (its height still: the blades next to it blend to it)
                c.flags = 0.0f;
            }
            return;
        }
    }

    // A forgotten world (a new one, a portal): read everything again
    void reset() { for (Col& c : cols) c = Col{}; dirty = true; }

};

inline GrassField gGrass;
inline GrassField gGrassFar(3);              // the grass cards' map: a cell every 3 voxels, 144 round
