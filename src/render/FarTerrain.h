#pragma once
#include "app/Threads.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "Wind.h"
#include "../game/Settings.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "Shader.h"
#include "../chunk/TerrainGenerator.h"
#include "Sky.h"
#include "TerrainLight.h"
#include "../world/LightBake.h"
#include "../world/Decorations.h"
#include "TreeImpostors.h"
#include "ResourcePack.h"
#include <array>
#include <unordered_map>

// ══════════════════════════════════════════════════════════
// FarTerrain — the distant view
// ══════════════════════════════════════════════════════════
// Real voxel chunks are only drawn MESH_DISTANCE chunks out.
// Everything past that is drawn from here: a coloured height
// map built straight from the world generator, so it costs no
// voxel memory and shows the whole island from anywhere.
//
//   regions   the world is cut into squares of 8 × 8 chunks
//             (1024 voxels). Each is one mesh.
//   detail    a region near the camera samples the ground
//             every 4 voxels; further out every 8, 16, 32,
//             then 64. Regions rebuild on worker threads as
//             the camera moves, keeping the old mesh on screen
//             until the new one is ready.
//   skirts    each region hangs a short wall down from its
//             edges, so the small gaps where a fine region
//             meets a coarse one never show the sky.
//   colour    the top block's average atlas colour, tinted
//             toward leaves where there is forest (and raised
//             by the canopy) past the regions with trees of
//             their own (under those, the ground, a little
//             shaded), shaded by slope so steep ground
//             reads like the voxels' darker side faces. Each
//             biome's plants and trees (data/registry/
//             decorations.toml) colour it too: the grass takes
//             on its flowers and tufts as much as they cover
//             it, the forest its trees' own leaves (pink
//             blossom, autumn reds), so the colour doesn't
//             change where the voxel chunks begin (makeLook).
//   ocean     a world type with a sea gets a flat ocean from
//             the edge of the world out to the horizon.
//
// Drawn BEFORE the voxel chunks, with its own near and far
// planes, then the depth buffer is cleared: the voxels always
// draw over it. Where a chunk is drawn from voxels, the far
// terrain sinks well below the ground (the "near mask", see
// shaders/far.vert), so it never pokes through the real
// ground, and its edge hangs down as a curtain that hides any
// gap where the two meet.
//
// Not yet: player edits do not show in the far view (it is
// rebuilt from the seed).
class FarTerrain {
public:
    static constexpr int   REGION_CHUNKS = 8;
    static constexpr int   REGION        = REGION_CHUNKS * VOXEL_DIM;   // voxels
    static constexpr float NEAR_PLANE    = 16.0f;
    static constexpr float FAR_PLANE     = 120000.0f;
    static constexpr float OCEAN_EXTENT  = 100000.0f;

    // Per block ID: its colour seen from far away (0..255)
    using ColorTable = std::vector<glm::u8vec3>;
    // The painted ground far off (Settings > Ground look: Painted; shaders/far.frag):
    // the colours the far land is built from that are a painted material's (each
    // smooth block's top tile average, with its paint class 1-5), so the shader can
    // tell a far grassland from its colour and paint it as the near ground is.
    // Set by main.cpp with the paint classes (OpenGLRenderer::setGroundPaint)
    struct PaintKey { glm::vec3 rgb; int cls; };
    static constexpr int MAX_PAINT_KEYS = 16;
    static inline std::vector<PaintKey> paintKeys;

    FarTerrain(const TerrainGenerator& gen, int chunksX, int chunksZ,
               std::shared_ptr<const ColorTable> colors);

    ~FarTerrain();

    FarTerrain(const FarTerrain&) = delete;
    FarTerrain& operator=(const FarTerrain&) = delete;

    // Main thread, with the GL context current
    bool initGL();

    // Which chunks are drawn from voxels this frame
    // (index cz * chunksX + cx, 1 = voxels)
    void setNearMask(const std::vector<uint8_t>& m);

    // How far out the distant terrain reaches, in voxels
    // (0 = the whole world). Regions past it are not built,
    // and their meshes are freed. Settings -> Render distance.
    void setMaxDistance(float voxels) { maxDistance = std::max(0.0f, voxels); }
    float getMaxDistance() const { return maxDistance; }

    // Once per frame: take finished regions, ask for new ones
    void update(glm::vec3 cam);

    // Draw everything. The caller clears the depth buffer
    // afterwards and draws the voxel chunks on top.
    // ── Real ground for chunks that have been loaded ──────
    // Low-res copies (top voxel of every 4 × 4) of chunks the
    // player has been near. Where one exists the far view draws
    // it instead of the generator's ground, so edits show in the
    // distance. 'changed' lists the chunks (cz * chunksX + cx)
    // whose copy is new, so their regions are rebuilt.
    using Summaries = std::unordered_map<int, std::shared_ptr<const light::ColumnLight>>;
    void setSummaries(std::shared_ptr<const Summaries> sums, const std::vector<int>& changed);

    void draw(const glm::mat4& view, float fovDeg, float aspect, glm::vec3 cam,
              glm::vec3 fogColor, float fogDensity);

    // where the voxel chunks are drawn (one texel a chunk, R8UI: 1 near), and the world's size in
    // chunks: the distant grass splits itself by them (OpenGLRenderer::drawGrassDistant)
    GLuint nearMaskTexture() const { return maskTex; }
    glm::ivec2 worldChunks() const { return glm::ivec2(chunksX, chunksZ); }

    // the frame's light, fog and paint, for the far terrain's program and the far trees' cards
    static void frameUniforms(GLuint p);

    int regionsDrawn() const { return drawn; }
    int regionCount()  const { return (int)regions.size(); }
    int pending()      const { return inFlight; }

private:
    static constexpr int MAX_IN_FLIGHT = 4;
    int farForestWas = -1;
    std::unique_ptr<TreeImpostors> pictures;        // the far trees' pictures (null: none baked, or they failed)
    std::vector<glm::vec4> reach;                   // per tree kind: its pictures' middle from its base, their reach (0: none)
    std::atomic<bool> picturesReady{ false };       // (set once, before the regions are built again: the workers read reach)
    std::shared_ptr<const Summaries> summaries;
    float maxDistance = 0.0f;

    struct Vertex {
        float   x, y, z;
        uint8_t r, g, b, a;
    };

    // One mesh on the GPU
    struct GpuMesh {
        GLuint  vao = 0, vbo = 0, ebo = 0;
        GLsizei count = 0;

        void upload(const std::vector<Vertex>& v, const std::vector<uint32_t>& idx) {
            if (v.empty() || idx.empty()) { release(); return; }
            if (!vao) {
                glGenVertexArrays(1, &vao);
                glGenBuffers(1, &vbo);
                glGenBuffers(1, &ebo);
            }
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER, vbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(Vertex)), v.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(uint32_t)), idx.data(), GL_STATIC_DRAW);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, x));
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (void*)offsetof(Vertex, r));
            glEnableVertexAttribArray(1);
            glBindVertexArray(0);
            count = (GLsizei)idx.size();
        }
        void draw() const {
            glBindVertexArray(vao);
            glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
        }
        void release() {
            if (vao) glDeleteVertexArrays(1, &vao);
            if (vbo) glDeleteBuffers(1, &vbo);
            if (ebo) glDeleteBuffers(1, &ebo);
            vao = vbo = ebo = 0;
            count = 0;
        }
    };

    struct Region {
        GpuMesh gpu;
        TreeImpostors::Batch cards;     // its far trees' picture cards (Settings > Far forest: Pictures)
        int   step = 0;         // detail on screen (0 = nothing yet)
        bool  dirty = false;    // its chunks' real ground changed
        int   wanted = 0;
        bool  building = false;
        float minY = 0, maxY = 0;
    };

    struct Job { int index, step; };
    struct Result {
        int index = 0, step = 0;
        std::vector<Vertex>   verts;
        std::vector<uint32_t> indices;
        std::vector<TreeImpostors::Instance> cards;
        float minY = 0, maxY = 0;
    };

    const TerrainGenerator& gen;
    std::unique_ptr<terrainlight::Map> light;     // sun and shade from the land (its own thread)
    int chunksX, chunksZ, regionsX = 0, regionsZ = 0;
    std::shared_ptr<const ColorTable> colors;
    std::vector<Region> regions;
    int inFlight = 0, drawn = 0;

    Shader  shader;
    GLint   locViewProj = -1, locCamPos = -1, locMask = -1, locWorld = -1,
            locFogColor = -1, locFogDensity = -1;
    GLuint  maskTex = 0;
    std::vector<uint8_t> mask;
    GpuMesh ocean;
    glm::vec4 frustum[6];

    std::vector<std::thread> workers;
    mutable std::mutex               mutex;
    std::condition_variable  wake;
    std::deque<Job>          jobs;
    std::vector<Result>      results;
    bool                     stopping = false;

    // Ground spacing by distance (voxels)
    static int stepFor(float d);

    // From the camera to the nearest point of a region (3D,
    // so flying high lowers the detail below)
    float distanceTo(int rx, int rz, glm::vec3 cam) const;

public:
    // The land's sun and shade (render/TerrainLight.h): update it each frame
    terrainlight::Map& lightMap() { return *light; }
private:
    // Per biome, how its plants and trees look from far away
    struct Look {
        glm::vec3 plant{ 0.0f }; float plantMix = 0.0f;   // the plants' average colour, how much of the ground they hide
        std::vector<uint16_t> on;                          // the ground they grow on
        glm::vec3 leaf{ 0.0f };  bool  hasLeaf = false;    // its trees' leaves (by their shares)
    };
    std::array<Look, decor::BIOMES> looks{};
    static constexpr float PLANT_COVER = 0.9f;    // a plant per square (density 1) hides this much of it
    static constexpr float PLANT_MAX   = 0.55f;   // the ground still shows through at least this much
    void makeLook(const decor::Set& set);

    glm::u8vec3 colorOf(uint16_t id) const {
        if (colors && id < colors->size()) return (*colors)[id];
        return { 128, 128, 128 };
    }

    // ── Worker ────────────────────────────────────────────
    void workerLoop();

    // One region's mesh. Samples a grid one point wider on
    // every side than the mesh, so slopes on the edges shade
    // the same as in the middle.
    void buildRegion(int rx, int rz, int step, Result& out) const;

    // ── The forest's trees far off (Settings > Far forest: Trees) ──
    // Every tree the generator would plant (TerrainGenerator::farTree: the
    // same cells, the same trees) as a crown: a six-sided double cone in its
    // leaves' colour, lit from above, standing on the ground (shaded a little
    // under them: buildRegion). Near and middle regions get every tree; the far ones
    // (step 32) every other, a little bigger; past that the canopy's colour
    // alone. Alpha 120 marks a crown (far.vert / far.frag: swaying, not
    // painted as ground). Sinks with the ground under voxel chunks (the near
    // mask), so it never stands in the real forest. Eddie, 2026-12-04: "The
    // renderer also probably will need a far tree fix" (Claude)
    static constexpr uint8_t CROWN_ALPHA = 120;
    void trees(int rx, int rz, int step, Result& out) const;

    // Flat sea from the edge of the world to the horizon:
    // four quads framing the world square
    void buildOcean();

    void extractFrustum(const glm::mat4& m);
    bool boxInFrustum(glm::vec3 lo, glm::vec3 hi) const;
};
