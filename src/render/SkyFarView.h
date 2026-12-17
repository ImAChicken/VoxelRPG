#pragma once
#include "Shader.h"
#include "Sky.h"
#include "../chunk/Chunk.h"
#include "../chunk/TerrainGenerator.h"
#include "../world/SkyCells.h"
#include "../world/SurfaceNets.h"
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

// ══════════════════════════════════════════════════════════
// SkyFarView — the sky world seen from far away
// ══════════════════════════════════════════════════════════
// The height map far view (render/FarTerrain.h) can't draw islands
// that float: one ground per spot, no undersides. This keeps a coarse
// voxel copy of the world instead (ROADMAP "Mushroom Islands", step 2;
// Claude, 2026-11-25):
//
//   cells    one cell per 8 × 8 × 8 voxels, each solid or not, with a
//            colour (the top voxel's, so the grass shows from above)
//            and a glow flag (glowing blocks: drawn bright day and
//            night). Kept per chunk as runs up each column of cells.
//   source   places never visited: the generator, sampled at each
//            cell column's middle (cheap: no chunk is built). Chunks
//            that have been loaded: their real voxels, shrunk into
//            cells when their light is baked (so edits show: paint
//            one side of an island and it's that colour from afar),
//            and saved with the world (skyfar.dat).
//   regions  4 × 4 chunks a mesh. Near regions draw every cell; further
//            out cells merge 2 × 2 × 2 (16, 32, 64 voxels), a merged
//            cell solid if any of its cells is, so small islands stay
//            visible. Only the faces between solid and open cells.
//   near     where real chunks are drawn, the coarse copy steps aside
//            (a chunk mask, as the height map far view does).
//   smooth   (2026-11-27) the cells aren't drawn as cubes but skinned
//            with surface nets (world/SurfaceNets.h): a merged cell's
//            density is how much of it is solid, so a big coarse cell
//            half full comes out as a gentle slope, not a 64-voxel
//            step. Regions read a cell past their edges so their
//            seams meet. Settings > Sky far shape: Smooth / Blocky.
//   setting  Settings > Sky far view: Full / Tops only (only the faces
//            looking up: cheap) / Off.
// Glowing mushrooms' light reaching the ground round them, and sun
// shadows from this copy, come later (ROADMAP).
class SkyFarView {
public:
    static constexpr int CELL = skycells::CELL;             // voxels a cell
    static constexpr int CPC  = skycells::CPC;              // cells a chunk side (16)
    static constexpr int CY   = skycells::CY;               // cells up (128)
    static constexpr int REGION_CHUNKS = 4;
    static constexpr float NEAR_PLANE = 16.0f, FAR_PLANE = 120000.0f;

    using BlockLook = skycells::BlockLook;
    using LookTable = skycells::LookTable;
    using Run = skycells::Run;
    using ChunkCells = skycells::ChunkCells;

    SkyFarView(const TerrainGenerator& gen, int chunksX, int chunksZ, std::shared_ptr<const LookTable> looks);
    ~SkyFarView();
    SkyFarView(const SkyFarView&) = delete;
    SkyFarView& operator=(const SkyFarView&) = delete;

    bool initGL();

    // 0 off, 1 tops only, 2 full (Settings)
    void setMode(int m) {
        m = std::clamp(m, 0, 2);
        if (m == mode) return;
        mode = m;
        for (Region& r : regions) r.dirty = true;
    }
    int getMode() const { return mode; }
    // surface nets (true) or the cells as cubes (Settings > Sky far shape)
    void setSmooth(bool on) {
        if (on == smooth) return;
        smooth = on;
        for (Region& r : regions) r.dirty = true;
    }
    bool getSmooth() const { return smooth; }
    void setMaxDistance(float v) { maxDistance = std::max(0.0f, v); }

    // Which chunks are drawn from voxels this frame (cz * chunksX + cx)
    void setNearMask(const std::vector<uint8_t>& mk);

    // A chunk's real voxels, after it's been built or changed (main
    // thread: takes its sections, shrinks them on the worker)
    void chunkChanged(int cx, int cz, Chunk& c);

    // Once a frame: hand finished meshes to the GPU, ask for the ones
    // the camera's distance now wants
    void update(glm::vec3 cam);

    void draw(const glm::mat4& view, float fovDeg, float aspect, glm::vec3 cam);

    // How many chunks' cells are known (from the generator or voxels), of all
    int known() const { return knownCount.load(); }
    int total() const { return chunksX * chunksZ; }
    int regionsDrawn() const { return drawn; }

    // A chunk's cells (tests; null: not made yet)
    std::shared_ptr<const ChunkCells> cellsOf(int cx, int cz) const {
        std::lock_guard<std::mutex> l(m);
        return cells[(size_t)cz * chunksX + cx];
    }
    // Wait until every chunk's cells are known (tests)
    void waitKnown() const { while (knownCount.load() < chunksX * chunksZ) std::this_thread::yield(); }

    // ── Saving: the chunks made from real voxels ──────────
    void save(const std::string& path) const;
    void load(const std::string& path);

    static std::shared_ptr<ChunkCells> fromGenerator(const TerrainGenerator& g, const LookTable& L, int cx, int cz) { return skycells::fromGenerator(g, L, cx, cz); }
    static std::shared_ptr<ChunkCells> fromVoxels(const std::array<std::shared_ptr<const RleData>, SECTIONS>& secs, const LookTable& L) { return skycells::fromVoxels(secs, L); }

private:
    const TerrainGenerator& gen;
    int chunksX, chunksZ, regionsX = 0, regionsZ = 0;
    std::shared_ptr<const LookTable> looks;
    std::vector<std::shared_ptr<const ChunkCells>> cells;
    std::atomic<int> knownCount{ 0 };
    int mode = 2;
    bool smooth = true;
    float maxDistance = 0.0f;
    int drawn = 0;
    Shader shader;
    GLuint maskTex = 0;
    std::vector<uint8_t> mask;

    struct Vertex { float x, y, z; uint8_t r, g, b, a; int8_t nx, ny, nz, pad; int16_t cx, cz; };
    struct Built { int index = 0, level = 0; uint32_t stamp = 0; std::vector<Vertex> verts; std::vector<uint32_t> idx; };
    struct Region {
        GLuint vao = 0, vbo = 0, ebo = 0;
        GLsizei count = 0;
        int level = -1;
        bool building = false, dirty = false;
        uint32_t stamp = 0;                  // bumped when its cells change
        void upload(const Built& b) {
            if (!vao) { glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ebo); }
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER, vbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(b.verts.size() * sizeof(Vertex)), b.verts.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(b.idx.size() * 4), b.idx.data(), GL_STATIC_DRAW);
            const GLsizei st = sizeof(Vertex);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, st, (void*)offsetof(Vertex, x));
            glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(Vertex, r));
            glVertexAttribPointer(2, 3, GL_BYTE, GL_TRUE, st, (void*)offsetof(Vertex, nx));
            glVertexAttribIPointer(3, 2, GL_SHORT, st, (void*)offsetof(Vertex, cx));
            for (int i = 0; i < 4; i++) glEnableVertexAttribArray(i);
            glBindVertexArray(0);
            count = (GLsizei)b.idx.size();
        }
        void release() {
            if (vao) glDeleteVertexArrays(1, &vao);
            if (vbo) glDeleteBuffers(1, &vbo);
            if (ebo) glDeleteBuffers(1, &ebo);
            vao = vbo = ebo = 0; count = 0;
        }
    };
    std::vector<Region> regions;

    struct Job { int cx = 0, cz = 0; std::array<std::shared_ptr<const RleData>, SECTIONS> sections; };
    struct Mesh { int index = 0, level = 0, mode = 2; uint32_t stamp = 0; bool smooth = true; };
    mutable std::mutex m;
    std::condition_variable wake;
    std::deque<Job> jobs;
    std::deque<Mesh> meshJobs;
    std::vector<Built> built;
    bool stopping = false;
    std::thread worker;
    int genNext = 0;                         // next chunk the generator fills in (nearest first would be nicer)

    float distanceTo(int rx, int rz, glm::vec3 cam) const;
    bool filledRegion(int rx, int rz) const;
    void touched(int cx, int cz) {
        Region& r = regions[(size_t)((cz / REGION_CHUNKS) * regionsX + cx / REGION_CHUNKS)];
        r.stamp++;
        r.dirty = true;
    }

    void work();

    // One region's mesh at a level (cells 8 << level voxels)
    Built buildMesh(const Mesh& job) const { return job.smooth ? buildSmooth(job) : buildBlocky(job); }

    // ── Smooth: the cells as densities, skinned with surface nets ──
    // The grid is the region's coarse cells and one more all round
    // (from the neighbouring chunks; nothing below the bottom or over
    // the top), a coarse cell's density 0 if empty, else 0.5 and up
    // to 1 as more of its fine cells are solid. The iso level sits
    // under 0.5, so a coarse cell with any solid in it still shows (a
    // small island stays a small lump, as the cubes kept it).
    static constexpr float ISO = 0.4f;
    Built buildSmooth(const Mesh& job) const;

    // ── Blocky: each cell's open faces (Settings > Sky far shape) ──
    Built buildBlocky(const Mesh& job) const;
    template <class Cell>
    static void face(Built& out, int x, int y, int z, int d, float S, float ox, float oz, const Cell& c, int rx, int rz, int F) {
        // the cell's corners
        float x0 = ox + x * S, x1 = x0 + S, y0 = y * S, y1 = y0 + S, z0 = oz + z * S, z1 = z0 + S;
        glm::vec3 q[4];
        switch (d) {
        case 0: q[0] = {x1,y0,z0}; q[1] = {x1,y1,z0}; q[2] = {x1,y1,z1}; q[3] = {x1,y0,z1}; break;
        case 1: q[0] = {x0,y0,z1}; q[1] = {x0,y1,z1}; q[2] = {x0,y1,z0}; q[3] = {x0,y0,z0}; break;
        case 2: q[0] = {x0,y1,z0}; q[1] = {x0,y1,z1}; q[2] = {x1,y1,z1}; q[3] = {x1,y1,z0}; break;
        case 3: q[0] = {x0,y0,z0}; q[1] = {x1,y0,z0}; q[2] = {x1,y0,z1}; q[3] = {x0,y0,z1}; break;
        case 4: q[0] = {x1,y0,z1}; q[1] = {x1,y1,z1}; q[2] = {x0,y1,z1}; q[3] = {x0,y0,z1}; break;
        default:q[0] = {x0,y0,z0}; q[1] = {x0,y1,z0}; q[2] = {x1,y1,z0}; q[3] = {x1,y0,z0}; break;
        }
        static const int8_t NRM[6][3] = { {127,0,0}, {-127,0,0}, {0,127,0}, {0,-127,0}, {0,0,127}, {0,0,-127} };
        // which chunk it's in (the near mask)
        int16_t cx = (int16_t)(rx * REGION_CHUNKS + (x * F) / CPC), cz = (int16_t)(rz * REGION_CHUNKS + (z * F) / CPC);
        uint32_t base = (uint32_t)out.verts.size();
        for (int k = 0; k < 4; k++)
            out.verts.push_back({ q[k].x, q[k].y, q[k].z, c.r, c.g, c.b, (uint8_t)(c.glow ? 0 : 255),
                                  NRM[d][0], NRM[d][1], NRM[d][2], 0, cx, cz });
        out.idx.insert(out.idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
};
