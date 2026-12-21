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
// Three maps (Eddie, 2026-12-03: "the close grass blades probably need to be
// drawn 3x or 4x further. And the lower res panels probably need to go twice
// as far as that"):
//   gGrass      a cell a voxel, 240 wide: the near blades, in a circle (and the plants up close)
//   gGrassMid   a cell every 2 voxels, 192 wide: the blades further out, fewer
//               and wider (OpenGLRenderer::drawGrass, its rings), and the
//               plants up close past the near map (a plant on any of a cell's columns)
//   gGrassFar   a cell every 4 voxels, 192 wide: the grass cards past the blades
// Each cell reads the voxel column in its middle. The big ones fill in a
// budget of cells a frame, the rows nearest the camera first (no hitch when a
// world loads: a cell not read yet has no grass), and say which rows changed
// (the renderer sends only those).

struct GrassField {
    static constexpr int N = 96;             // the near map's width (cells)
    static constexpr int SCAN_UP = 24, SCAN_DOWN = 140;   // (down: as far as an eye can rise and still have near blades, Full: 115 + 24)   // how far above / below the camera a column is read
    static constexpr int REFRESH_ROWS = 3;   // rows re-read each frame (edits, chunks arriving)

    struct Col { float top = 0.0f, flags = 0.0f, wx = 1e9f, wz = 1e9f; };   // (as the texture: RGBA32F)
    int size = N;                            // this map's width (cells)
    int step = 1;                            // voxels a cell
    std::vector<Col> cols;
    struct Coverage { int x=0,z=0; bool complete=false; };
    std::vector<Coverage> coverage;
    std::vector<uint8_t> rowDirty;           // rows read since the renderer last sent them (no GL here)
    bool dirty = true;                       // (any row)
    int refreshRow = 0;
    unsigned int tex = 0;                    // the renderer's texture of it (no GL here; 0: none yet)
    glm::ivec2 centre{ 0, 0 };               // (in cells: voxels / step)
    int scanY = 0;                           // the height the columns were last read from (the renderer's tiles: their height span)
    int scanUp = SCAN_UP, scanDown = SCAN_DOWN, refreshRows = REFRESH_ROWS;
    int budget = 1 << 30;                    // cells read a frame, at most (refreshed rows aside)

    explicit GrassField(int cellStep = 1, int width = N) : size(width), step(cellStep),
        cols((size_t)width * width), coverage(width), rowDirty((size_t)width, 1) {
        if (step > 1) { scanUp = 16 + 8 * step; scanDown = 200; refreshRows = 1; budget = 6000; }   // (down: the mid blades and the cards, seen from up high)
        else if (width > N) { refreshRows = 2; budget = 12000; }
    }

    // Read the columns that changed: those now in the square round 'cam'
    // that weren't, and a few rows to catch edits. kindAt(x, y, z): 0 air or
    // see-through, 1 grass ground, 2 other solid ground, 3 water, 4 a short
    // grass plant block (tufts), 5 leaves, 6 a tall grass plant, 7 ground with
    // a little grass through it (leaf litter: flags + 128, sparse), 8 + c a
    // flower of colour c (0-7: shaders/grass.vert FLOWER). Plants are kept
    // in the column (flags / 4: 0 none, 1 short grass, 2 tall grass, 3 + c a
    // flower): Settings > Plants up close draws them with the blades (and
    // with Sprites, no blades under placed grass, as before)
    template <class KindFn>
    void update(glm::vec3 cam, const KindFn& kindAt) {
        centre = glm::ivec2((int)std::floor(cam.x / (float)step), (int)std::floor(cam.z / (float)step));
        const int x0 = centre.x - size / 2, z0 = centre.y - size / 2;
        const int camY = (int)std::floor(cam.y);
        scanY = camY;
        int left = budget;
        // rows outward from the camera's: the near ones first when the budget runs out
        for (int r = 0; r < size; r++) {
            const int dz = size / 2 + ((r & 1) ? -((r + 1) / 2) : r / 2);
            if (dz < 0 || dz >= size) continue;
            const int wz = z0 + dz;
            const int row = ((wz % size) + size) % size;
            const bool refresh = row >= refreshRow && row < refreshRow + refreshRows;
            auto& span=coverage[row];
            if(!refresh && span.complete && span.x==x0 && span.z==wz) continue;
            span={x0,wz,true};
            for (int dx = 0; dx < size; dx++) {
                const int wx = x0 + dx;
                Col& c = at(wx, wz);
                const bool stale = c.wx != (float)wx || c.wz != (float)wz;
                if (!stale && !refresh) continue;
                if (stale && !refresh && left <= 0) { span.complete=false; break; }
                read(c, wx, wz, wx * step + step / 2, wz * step + step / 2, camY, scanUp, scanDown, kindAt);
                if (step > 1) plantsAround(c, wx * step, wz * step, kindAt);
                if (stale) left--;
                rowDirty[(size_t)row] = 1;
                dirty = true;
            }
        }
        refreshRow = (refreshRow + refreshRows) % size;
    }

    Col& at(int wx, int wz) { return cols[(size_t)(((wz % size) + size) % size) * size + (size_t)(((wx % size) + size) % size)]; }

    template <class KindFn>
    static void read(Col& c, int cx, int cz, int wx, int wz, int camY, int up, int down, const KindFn& kindAt) {
        c.wx = (float)cx; c.wz = (float)cz;                 // (the cell: the voxel column itself in the blades' map)
        c.top = 0.0f; c.flags = 0.0f;
        bool shade = false;
        int above = 0;                                  // the kind just over the one being looked at
        int stack = 0;                                  // how many plant voxels in a row just over it (a plant's height)
        for (int y = camY + up; y >= camY - down; y--) {
            const int k = kindAt(wx, y, wz);
            if (k == 5) { shade = true; above = k; stack = 0; continue; }
            if (k == 0) { above = k; stack = 0; continue; }
            if (k == 4 || k == 6 || k >= 8) { stack = above == k ? stack + 1 : 1; above = k; continue; }
            if (k == 3) return;                         // (water: no blades)
            // the ground: blades only on grass (or leaf litter, sparse) with open air (or a plant) over it
            if ((k == 1 || k == 7) && (above == 0 || above == 4 || above == 6 || above >= 8)) {
                const int plant = above == 4 ? 1 : above == 6 ? 2 : above >= 8 ? 3 + std::min(above - 8, 7) : 0;
                c.top = (float)(y + 1);
                // 1 blades, 2 under leaves, 4 x the plant, 256 x its height (voxels: a sprite is as tall as its stack)
                c.flags = 1.0f + (shade ? 2.0f : 0.0f) + 4.0f * (float)plant + (k == 7 ? 128.0f : 0.0f) + 256.0f * (float)(plant ? std::min(stack, 15) : 0);
            } else {
                c.top = (float)(y + 1);                 // (its height still: the blades next to it blend to it)
                c.flags = 0.0f;
            }
            return;
        }
    }

    // A coarse cell: a placed plant on any of its columns (not only the middle
    // one), at the middle one's height: the grass shader draws the plants up
    // close out past the near map from it (Settings > Plants up close)
    template <class KindFn>
    void plantsAround(Col& c, int x0, int z0, const KindFn& kindAt) const {
        if (std::fmod(c.flags, 2.0f) < 0.5f || std::fmod(c.flags, 128.0f) >= 4.0f) return;   // (no grass, or a plant already)
        const int y = (int)c.top;
        for (int dz = 0; dz < step; dz++)
        for (int dx = 0; dx < step; dx++) {
            const int k = kindAt(x0 + dx, y, z0 + dz);
            if (k == 4 || k == 6 || k >= 8) {
                const int plant = k == 4 ? 1 : k == 6 ? 2 : 3 + std::min(k - 8, 7);
                int h = 1;
                while (h < 15 && kindAt(x0 + dx, y + h, z0 + dz) == k) h++;
                c.flags += 4.0f * (float)plant + 256.0f * (float)h;
                return;
            }
        }
    }

    // A forgotten world (a new one, a portal): read everything again
    void reset() { for(auto& span:coverage) span.complete=false; for (Col& c : cols) c = Col{}; std::fill(rowDirty.begin(), rowDirty.end(), (uint8_t)1); dirty = true; }

};

inline GrassField gGrass(1, 240);           // the near map: 240 wide (the circle of every blade, 115 at Full)
inline GrassField gGrassMid(2, 192);         // the further blades' map: a cell every 2 voxels, 192 round
inline GrassField gGrassFar(4, 192);         // the grass cards' map: a cell every 4 voxels, 384 round
