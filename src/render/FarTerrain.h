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
               std::shared_ptr<const ColorTable> colors)
        : gen(gen), chunksX(chunksX), chunksZ(chunksZ), colors(std::move(colors)) {
        makeLook(*decor::current());
        light = std::make_unique<terrainlight::Map>(gen, chunksX, chunksZ);
        regionsX = (chunksX + REGION_CHUNKS - 1) / REGION_CHUNKS;
        regionsZ = (chunksZ + REGION_CHUNKS - 1) / REGION_CHUNKS;
        regions.resize((size_t)regionsX * regionsZ);
        for (int i = 0; i < 2; i++)
            workers.emplace_back([this] { threads::belowNormal(); workerLoop(); });     // (the main thread first)
    }

    ~FarTerrain() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        for (auto& t : workers) t.join();
        for (auto& r : regions) { r.gpu.release(); r.cards.release(); }
        ocean.release();
        if (maskTex) glDeleteTextures(1, &maskTex);
    }

    FarTerrain(const FarTerrain&) = delete;
    FarTerrain& operator=(const FarTerrain&) = delete;

    // Main thread, with the GL context current
    bool initGL() {
        if (!shader.load("shaders/far.vert", "shaders/far.frag")) return false;
        locViewProj   = glGetUniformLocation(shader.id, "uViewProj");
        locCamPos     = glGetUniformLocation(shader.id, "uCamPos");
        locMask       = glGetUniformLocation(shader.id, "uNearMask");
        locWorld      = glGetUniformLocation(shader.id, "uWorldChunks");
        locFogColor   = glGetUniformLocation(shader.id, "uFogColor");
        locFogDensity = glGetUniformLocation(shader.id, "uFogDensity");

        mask.assign((size_t)chunksX * chunksZ, 0);
        glGenTextures(1, &maskTex);
        glBindTexture(GL_TEXTURE_2D, maskTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, chunksX, chunksZ, 0,
                     GL_RED_INTEGER, GL_UNSIGNED_BYTE, mask.data());
        glBindTexture(GL_TEXTURE_2D, 0);

        buildOcean();
        // the far trees' pictures (Settings > Far forest: Pictures; tests/tree_impostors.cpp
        // bakes them): without them, Pictures draws the crowns
        pictures = std::make_unique<TreeImpostors>();
        if (pictures->load([](const std::string& n) { return gResourcePacks.textureFile(n).string(); }, gen,
                           [this](uint16_t id) { return glm::vec3(colorOf(id)) / 255.0f; })) {
            reach.assign((size_t)gen.treeKindCount(), glm::vec4(0.0f));
            for (int k = 0; k < gen.treeKindCount(); k++) reach[(size_t)k] = pictures->reachOf(k);
            picturesReady = true;
            for (Region& g : regions) g.dirty = true;
        } else pictures.reset();
        return true;
    }

    // Which chunks are drawn from voxels this frame
    // (index cz * chunksX + cx, 1 = voxels)
    void setNearMask(const std::vector<uint8_t>& m) {
        if (m == mask || !maskTex) return;
        mask = m;
        glBindTexture(GL_TEXTURE_2D, maskTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, chunksX, chunksZ,
                        GL_RED_INTEGER, GL_UNSIGNED_BYTE, mask.data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    // How far out the distant terrain reaches, in voxels
    // (0 = the whole world). Regions past it are not built,
    // and their meshes are freed. Settings -> Render distance.
    void setMaxDistance(float voxels) { maxDistance = std::max(0.0f, voxels); }
    float getMaxDistance() const { return maxDistance; }

    // Once per frame: take finished regions, ask for new ones
    void update(glm::vec3 cam) {
        if (farForestWas != gSettings.farForest) {          // (Settings > Far forest changed: every region again)
            if (farForestWas >= 0) for (Region& g : regions) g.dirty = true;
            farForestWas = gSettings.farForest;
        }
        std::vector<Result> done;
        {
            std::lock_guard<std::mutex> lock(mutex);
            done.swap(results);
        }
        for (Result& r : done) {
            Region& reg = regions[(size_t)r.index];
            reg.building = false;
            inFlight--;
            if (r.step != reg.wanted && !reg.dirty) continue;      // camera moved on
            reg.gpu.upload(r.verts, r.indices);
            if (pictures) pictures->upload(reg.cards, r.cards);
            reg.step = r.step;
            reg.minY = r.minY;
            reg.maxY = r.maxY;
        }

        // Pick the detail each region should have, nearest first
        struct Cand { float d; int index, step; };
        std::vector<Cand> cands;
        for (int rz = 0; rz < regionsZ; rz++)
        for (int rx = 0; rx < regionsX; rx++) {
            int i = rz * regionsX + rx;
            Region& reg = regions[(size_t)i];
            float d = distanceTo(rx, rz, cam);
            if (maxDistance > 0.0f && d > maxDistance) {      // past the render distance
                reg.wanted = 0;
                if (reg.step && !reg.building) { reg.gpu.release(); reg.cards.release(); reg.step = 0; }
                continue;
            }
            int want = stepFor(d);
            // Hysteresis: stay at the current detail while
            // the camera is near a boundary
            if (reg.step > 0 && reg.step >= stepFor(d - 150.0f) && reg.step <= stepFor(d + 150.0f))
                want = reg.step;
            reg.wanted = want;
            if ((want != reg.step || reg.dirty) && !reg.building) { reg.dirty = false; cands.push_back({ d, i, want }); }
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });

        std::vector<Job> jobsOut;
        for (const Cand& c : cands) {
            if (inFlight >= MAX_IN_FLIGHT) break;
            regions[(size_t)c.index].building = true;
            inFlight++;
            jobsOut.push_back({ c.index, c.step });
        }
        if (!jobsOut.empty()) {
            std::lock_guard<std::mutex> lock(mutex);
            for (auto& j : jobsOut) jobs.push_back(j);
            wake.notify_all();
        }
    }

    // Draw everything. The caller clears the depth buffer
    // afterwards and draws the voxel chunks on top.
    // ── Real ground for chunks that have been loaded ──────
    // Low-res copies (top voxel of every 4 × 4) of chunks the
    // player has been near. Where one exists the far view draws
    // it instead of the generator's ground, so edits show in the
    // distance. 'changed' lists the chunks (cz * chunksX + cx)
    // whose copy is new, so their regions are rebuilt.
    using Summaries = std::unordered_map<int, std::shared_ptr<const light::ColumnLight>>;
    void setSummaries(std::shared_ptr<const Summaries> sums, const std::vector<int>& changed) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            summaries = std::move(sums);
        }
        for (int c : changed) {
            int cx = c % chunksX, cz = c / chunksX;
            int rx = cx / REGION_CHUNKS, rz = cz / REGION_CHUNKS;
            if (rx >= 0 && rz >= 0 && rx < regionsX && rz < regionsZ) regions[(size_t)(rz * regionsX + rx)].dirty = true;
        }
    }

    void draw(const glm::mat4& view, float fovDeg, float aspect, glm::vec3 cam,
              glm::vec3 fogColor, float fogDensity) {
        if (!shader.id) return;
        glm::mat4 proj = glm::perspective(glm::radians(fovDeg), aspect, NEAR_PLANE, FAR_PLANE);
        glm::mat4 vp = proj * view;
        extractFrustum(vp);

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        // Two-sided: skirts face every way, and a height map
        // hides its own underside with the depth test anyway
        glDisable(GL_CULL_FACE);

        shader.use();
        glUniformMatrix4fv(locViewProj, 1, GL_FALSE, glm::value_ptr(vp));
        glUniform3f(locCamPos, cam.x, cam.y, cam.z);
        glUniform2i(locWorld, chunksX, chunksZ);
        (void)fogColor; (void)fogDensity;
        frameUniforms(shader.id);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, maskTex);
        glUniform1i(locMask, 1);

        drawn = 0;
        for (int rz = 0; rz < regionsZ; rz++)
        for (int rx = 0; rx < regionsX; rx++) {
            const Region& reg = regions[(size_t)(rz * regionsX + rx)];
            if (!reg.gpu.count) continue;
            if (maxDistance > 0.0f && distanceTo(rx, rz, cam) > maxDistance) continue;
            glm::vec3 lo((float)(rx * REGION), reg.minY, (float)(rz * REGION));
            glm::vec3 hi(lo.x + REGION, reg.maxY, lo.z + REGION);
            if (!boxInFrustum(lo, hi)) continue;
            reg.gpu.draw();
            drawn++;
        }
        if (ocean.count) ocean.draw();
        // the far trees' picture cards (Settings > Far forest: Pictures), a batch a region
        if (pictures && gSettings.farForest == 2) {
            pictures->begin(vp, cam, [](GLuint p) { frameUniforms(p); });
            glUniform2i(glGetUniformLocation(pictures->program(), "uWorldChunks"), chunksX, chunksZ);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, maskTex);
            for (int rz = 0; rz < regionsZ; rz++)
            for (int rx = 0; rx < regionsX; rx++) {
                const Region& reg = regions[(size_t)(rz * regionsX + rx)];
                if (!reg.cards.count) continue;
                if (maxDistance > 0.0f && distanceTo(rx, rz, cam) > maxDistance) continue;
                glm::vec3 lo((float)(rx * REGION), reg.minY, (float)(rz * REGION));
                glm::vec3 hi(lo.x + REGION, reg.maxY, lo.z + REGION);
                if (!boxInFrustum(lo, hi)) continue;
                pictures->draw(reg.cards);
            }
        }

        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
    }

    // where the voxel chunks are drawn (one texel a chunk, R8UI: 1 near), and the world's size in
    // chunks: the distant grass splits itself by them (OpenGLRenderer::drawGrassDistant)
    GLuint nearMaskTexture() const { return maskTex; }
    glm::ivec2 worldChunks() const { return glm::ivec2(chunksX, chunksZ); }

    // the frame's light, fog and paint, for the far terrain's program and the far trees' cards
    static void frameUniforms(GLuint p) {
        {
            const FrameLight& fl = gFrameLight;
            auto v3 = [&](const char* n, glm::vec3 v) { glUniform3f(glGetUniformLocation(p, n), v.x, v.y, v.z); };
            auto f1 = [&](const char* n, float v) { glUniform1f(glGetUniformLocation(p, n), v); };
            // the wind in the forests far off (shaders/far.vert; Settings > Leaves: Soft)
            {
                const double now = glfwGetTime();
                const wind::Now w = wind::at(now);
                f1("uTime", (float)std::fmod(now, 3600.0));
                glUniform3f(glGetUniformLocation(p, "uWind"), w.dir.x, w.dir.y, gSettings.leafStyle == 1 ? w.strength : 0.0f);
            }
            v3("uSkyLight", fl.sky.skyLight); v3("uAmbient", fl.sky.ambient);
            v3("uFogHorizon", fl.sky.horizon); v3("uFogSunGlow", fl.sky.sunGlow); v3("uSunDir", fl.sky.sunDir);
            f1("uFogDensity", fl.fogDensity); f1("uSeamStart", fl.seamStart); f1("uSeamEnd", fl.seamEnd);
            f1("uSeamHaze", fl.seamHaze); f1("uNight", fl.sky.night);
            v3("uLightDir", fl.sky.lightDir());
            // far water as the near water's toon look averages to (Settings > Water: Waves, Water look: Toon)
            glUniform1i(glGetUniformLocation(p, "uWaterToon"), gSettings.waterStyle == 2 && gSettings.waterLook >= 1 ? 1 : 0);
            // the painted ground's palette far off (Settings > Ground look)
            {
                const int n = std::min((int)paintKeys.size(), MAX_PAINT_KEYS);
                glUniform1i(glGetUniformLocation(p, "uGroundPaint"), gSettings.groundPaint == 1 && n > 0 ? 1 : 0);
                glUniform1i(glGetUniformLocation(p, "uGrassFarLook"), gSettings.grassFarLook);
                glUniform1i(glGetUniformLocation(p, "uPaintKeyCount"), n);
                for (int i = 0; i < n; i++) {
                    const std::string k = "uPaintKey[" + std::to_string(i) + "]", c = "uPaintKeyClass[" + std::to_string(i) + "]";
                    glUniform3f(glGetUniformLocation(p, k.c_str()), paintKeys[(size_t)i].rgb.x, paintKeys[(size_t)i].rgb.y, paintKeys[(size_t)i].rgb.z);
                    glUniform1i(glGetUniformLocation(p, c.c_str()), paintKeys[(size_t)i].cls);
                }
            }
            terrainlight::bindFrame(p);
        }
    }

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
    static int stepFor(float d) {
        if (d < 1200.0f)  return 4;
        if (d < 2600.0f)  return 8;
        if (d < 5500.0f)  return 16;
        if (d < 11000.0f) return 32;
        return 64;
    }

    // From the camera to the nearest point of a region (3D,
    // so flying high lowers the detail below)
    float distanceTo(int rx, int rz, glm::vec3 cam) const {
        float x0 = (float)(rx * REGION), z0 = (float)(rz * REGION);
        float dx = std::max({ x0 - cam.x, 0.0f, cam.x - (x0 + REGION) });
        float dz = std::max({ z0 - cam.z, 0.0f, cam.z - (z0 + REGION) });
        float dy = std::max(0.0f, cam.y - 400.0f) * 0.5f;
        return std::sqrt(dx * dx + dz * dz + dy * dy);
    }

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
    void makeLook(const decor::Set& set) {
        for (int b = 0; b < decor::BIOMES; b++) {
            Look& L = looks[(size_t)b];
            glm::vec3 sum(0.0f); float w = 0.0f;
            for (auto [i, dens] : set.list(decor::Layer::Plant, b)) {
                const decor::Def* d = set.get(i);
                if (!d || d->blocks.empty() || dens <= 0.0f) continue;
                glm::vec3 c(0.0f);
                for (uint16_t id : d->blocks) c += glm::vec3(colorOf(id));
                sum += c / (float)d->blocks.size() * dens; w += dens;
                for (uint16_t g : d->on) if (std::find(L.on.begin(), L.on.end(), g) == L.on.end()) L.on.push_back(g);
            }
            if (w > 0.0f) { L.plant = sum / w; L.plantMix = std::min(PLANT_MAX, w * PLANT_COVER); }
            sum = glm::vec3(0.0f); w = 0.0f;
            for (auto [i, share] : set.list(decor::Layer::Tree, b)) {
                const decor::Def* d = set.get(i);
                if (!d || d->blocks.size() < 2 || share <= 0.0f) continue;
                glm::vec3 c(0.0f);                     // (the first block is the wood)
                for (size_t k = 1; k < d->blocks.size(); k++) c += glm::vec3(colorOf(d->blocks[k]));
                sum += c / (float)(d->blocks.size() - 1) * share; w += share;
            }
            // the rest of the biome's trees are the built-in oak ("replaces")
            if (w > 0.0f && w < 1.0f) { sum += glm::vec3(colorOf(BLOCK_LEAVES)) * (1.0f - w); w = 1.0f; }
            if (w > 0.0f) { L.leaf = sum / w; L.hasLeaf = true; }
        }
    }

    glm::u8vec3 colorOf(uint16_t id) const {
        if (colors && id < colors->size()) return (*colors)[id];
        return { 128, 128, 128 };
    }

    // ── Worker ────────────────────────────────────────────
    void workerLoop() {
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this] { return stopping || !jobs.empty(); });
                if (stopping) return;
                job = jobs.front();
                jobs.pop_front();
            }
            Result r;
            r.index = job.index;
            r.step  = job.step;
            buildRegion(job.index % regionsX, job.index / regionsX, job.step, r);
            {
                std::lock_guard<std::mutex> lock(mutex);
                results.push_back(std::move(r));
            }
        }
    }

    // One region's mesh. Samples a grid one point wider on
    // every side than the mesh, so slopes on the edges shade
    // the same as in the middle.
    void buildRegion(int rx, int rz, int step, Result& out) const {
        const int N  = REGION / step;          // quads per side
        const int G  = N + 3;                  // samples per side, with the ring
        const int x0 = rx * REGION, z0 = rz * REGION;

        std::vector<float>       h((size_t)G * G);
        std::vector<glm::u8vec3> col((size_t)G * G);
        std::vector<uint8_t>     glow((size_t)G * G, 0);
        std::vector<uint8_t>     wet((size_t)G * G, 0);        // water's top (not lava): drawn as the near water's toon look averages to (shaders/far.frag)
        std::vector<uint8_t>     forest((size_t)G * G, 0);     // how much forest (0..120): the canopy sways in the wind (shaders/far.vert)
        std::shared_ptr<const Summaries> sums;
        {
            std::lock_guard<std::mutex> lock(mutex);
            sums = summaries;
        }
        const glm::u8vec3 leaf  = colorOf(BLOCK_LEAVES);
        const glm::u8vec3 water = colorOf(BLOCK_WATER);
        const glm::u8vec3 lava  = colorOf(BLOCK_LAVA);

        for (int j = 0; j < G; j++)
        for (int i = 0; i < G; i++) {
            int wx = x0 + (i - 1) * step, wz = z0 + (j - 1) * step;
            TerrainColumn c = gen.column(wx, wz);
            float y;
            glm::vec3 rgb;
            // a loaded chunk's real ground, where we have it
            if (sums && wx >= 0 && wz >= 0 && wx < chunksX * VOXEL_DIM && wz < chunksZ * VOXEL_DIM) {
                int ccx = wx / VOXEL_DIM, ccz = wz / VOXEL_DIM;
                auto it = sums->find(ccz * chunksX + ccx);
                if (it != sums->end()) {
                    int lx = (wx - ccx * VOXEL_DIM) / 4, lz = (wz - ccz * VOXEL_DIM) / 4;
                    int k = lz * light::ColumnLight::SUM + lx;
                    uint16_t ty = it->second->topY[(size_t)k], tid = it->second->topId[(size_t)k];
                    if (ty > 0) {
                        bool fluid = tid == BLOCK_WATER || tid == BLOCK_LAVA;
                        c.ground = fluid ? std::min(c.ground, (int)ty - 1) : (int)ty;
                        c.waterLevel = fluid ? (int)ty : 0;
                        c.fluid = tid;
                        if (!fluid) c.top = tid;
                    }
                }
            }
            if (c.top == BLOCK_LAVA || (c.waterLevel > c.ground && c.fluid == BLOCK_LAVA)) glow[(size_t)j * G + i] = 1;
            if (c.waterLevel > c.ground) {
                y = (float)c.waterLevel;
                glm::u8vec3 w = c.fluid == BLOCK_LAVA ? lava : water;
                rgb = glm::vec3(w);
                if (c.fluid != BLOCK_LAVA) wet[(size_t)j * G + i] = 1;
            } else {
                y = (float)c.ground;
                rgb = glm::vec3(colorOf(c.top));
                const Look* L = c.eco < decor::BIOMES ? &looks[c.eco] : nullptr;
                if (L && L->plantMix > 0.0f && (L->on.empty() || std::find(L->on.begin(), L->on.end(), c.top) != L->on.end())) rgb = glm::mix(rgb, L->plant, L->plantMix);
                float cover = gen.forestCover(wx, wz);
                if (cover > 0.0f && gSettings.farForest >= 1 && step <= 32) {
                    // the trees stand here as crowns or pictures of their own (trees()): the ground
                    // under them is the ground, as in the voxel chunks (its grass, and the distant
                    // grass on it), only a little shaded. Eddie, 2026-12-07: far grass "not
                    // rendering under the trees ... only in the furthest lod chunks": it was under
                    // the canopy's raised leaf colour
                    rgb *= 1.0f - 0.12f * std::min(1.0f, cover);
                } else if (cover > 0.0f) {
                    // canopy: darker leaf colour, raised (no trees of their own here: Far forest off,
                    // or past the regions that get them)
                    glm::vec3 lc = (L && L->hasLeaf) ? L->leaf : glm::vec3(leaf);
                    rgb = glm::mix(rgb, lc * 0.85f, std::min(1.0f, cover * 1.1f));
                    y  += cover * (gSettings.farForest >= 1 ? 12.0f : 40.0f);   // (with crowns of their own further in: the canopy's colour lower)
                    forest[(size_t)j * G + i] = (uint8_t)std::lround(std::min(1.0f, cover) * 120.0f);
                }
            }
            h[(size_t)j * G + i]   = y;
            col[(size_t)j * G + i] = glm::u8vec3(glm::clamp(rgb, glm::vec3(0), glm::vec3(255)));
        }

        // Soften the colours a little (3 × 3 average): fine
        // patterns like mixed sand and dirt would otherwise
        // alias into stripes at this spacing
        {
            std::vector<glm::u8vec3> soft = col;
            for (int j = 1; j < G - 1; j++)
            for (int i = 1; i < G - 1; i++) {
                glm::vec3 sum(0.0f);
                for (int dj = -1; dj <= 1; dj++)
                    for (int di = -1; di <= 1; di++)
                        sum += glm::vec3(col[(size_t)(j + dj) * G + (i + di)]) * ((di == 0 && dj == 0) ? 2.0f : 1.0f);
                soft[(size_t)j * G + i] = glm::u8vec3(sum / 10.0f);
            }
            col.swap(soft);
        }

        // Vertices for the inner (N+1)² grid, shaded by slope
        auto H = [&](int i, int j) { return h[(size_t)j * G + i]; };
        out.verts.reserve((size_t)(N + 1) * (N + 1) + 4 * (N + 1));
        out.minY = 1e9f; out.maxY = -1e9f;
        for (int j = 0; j <= N; j++)
        for (int i = 0; i <= N; i++) {
            int gi = i + 1, gj = j + 1;
            glm::vec3 n = glm::normalize(glm::vec3(H(gi - 1, gj) - H(gi + 1, gj),
                                                   2.0f * step,
                                                   H(gi, gj - 1) - H(gi, gj + 1)));
            // Flat ground = top-face brightness, cliffs = side
            // faces, with a little light from the south-west
            float shade = 0.70f + 0.30f * n.y * n.y + 0.08f * (n.x * 0.6f + n.z * 0.4f);
            glm::vec3 c = glm::vec3(col[(size_t)gj * G + gi]) * std::clamp(shade, 0.4f, 1.05f);
            float y = H(gi, gj);
            out.verts.push_back({ (float)(x0 + i * step), y, (float)(z0 + j * step),
                                  (uint8_t)std::min(255.0f, c.r), (uint8_t)std::min(255.0f, c.g),
                                  (uint8_t)std::min(255.0f, c.b),
                                  // alpha: 0 glowing (lava), 64 water, else 255 less the forest's cover (0..120)
                                  (uint8_t)(glow[(size_t)(j + 1) * G + (i + 1)] ? 0 : wet[(size_t)(j + 1) * G + (i + 1)] ? 64
                                            : 255 - forest[(size_t)(j + 1) * G + (i + 1)]) });
            out.minY = std::min(out.minY, y);
            out.maxY = std::max(out.maxY, y);
        }
        auto vid = [&](int i, int j) { return (uint32_t)(j * (N + 1) + i); };
        out.indices.reserve((size_t)N * N * 6 + 4 * N * 6);
        for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            uint32_t a = vid(i, j), b = vid(i + 1, j), c = vid(i + 1, j + 1), d = vid(i, j + 1);
            // counter-clockwise seen from above (+Y)
            out.indices.insert(out.indices.end(), { a, d, c, a, c, b });
        }

        // Skirts: a copy of each edge row pushed down, joined
        // to the edge, facing outward
        float drop = step * 3.0f + 8.0f;
        auto skirt = [&](int i0, int j0, int di, int dj, bool flip) {
            uint32_t base = (uint32_t)out.verts.size();
            for (int k = 0; k <= N; k++) {
                Vertex v = out.verts[vid(i0 + di * k, j0 + dj * k)];
                v.y -= drop;
                v.r = (uint8_t)(v.r * 0.8f); v.g = (uint8_t)(v.g * 0.8f); v.b = (uint8_t)(v.b * 0.8f);
                out.verts.push_back(v);
            }
            for (int k = 0; k < N; k++) {
                uint32_t t0 = vid(i0 + di * k, j0 + dj * k), t1 = vid(i0 + di * (k + 1), j0 + dj * (k + 1));
                uint32_t b0 = base + k, b1 = base + k + 1;
                if (flip) out.indices.insert(out.indices.end(), { t0, b1, b0, t0, t1, b1 });
                else      out.indices.insert(out.indices.end(), { t0, b0, b1, t0, b1, t1 });
            }
        };
        skirt(0, 0, 1, 0, false);   // south edge (z = z0), faces -Z
        skirt(0, N, 1, 0, true);    // north edge, faces +Z
        skirt(0, 0, 0, 1, true);    // west edge, faces -X
        skirt(N, 0, 0, 1, false);   // east edge, faces +X
        out.minY -= drop;
        if (gSettings.farForest >= 1) trees(rx, rz, step, out);
    }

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
    void trees(int rx, int rz, int step, Result& out) const {
        if (step > 32) return;
        const int TC = TerrainGenerator::TREE_CELL;
        const int x0 = rx * REGION, z0 = rz * REGION;
        const float scale = step >= 32 ? 1.35f : 1.0f;
        for (int cz = z0 / TC; cz < (z0 + REGION) / TC; cz++)
            for (int cx = x0 / TC; cx < (x0 + REGION) / TC; cx++) {
                if (step >= 32 && ((cx ^ cz) & 1)) continue;
                TerrainGenerator::FarTree t;
                if (!gen.farTree(cx, cz, t) || t.height < 6) continue;
                if (t.at.x < x0 || t.at.z < z0 || t.at.x >= x0 + REGION || t.at.z >= z0 + REGION) continue;
                // its pictures, where it has them (Settings > Far forest: Pictures)
                if (gSettings.farForest == 2 && picturesReady && t.kind >= 0 && t.kind < (int)reach.size() && reach[(size_t)t.kind].w > 0.0f) {
                    const glm::vec4 rc = reach[(size_t)t.kind];
                    out.cards.push_back({ (float)t.at.x, (float)t.at.y, (float)t.at.z, (float)t.kind, scale });
                    out.minY = std::min(out.minY, (float)t.at.y + (rc.y - rc.w) * scale);
                    out.maxY = std::max(out.maxY, (float)t.at.y + (rc.y + rc.w) * scale);
                    continue;
                }
                if (!t.leaf) continue;                                                     // (a snag: no crown)
                const uint32_t hsh = (uint32_t)(cx * 73856093) ^ (uint32_t)(cz * 19349663);
                const float jit = 0.92f + 0.16f * (float)(hsh & 255) / 255.0f, turn = (float)((hsh >> 8) & 255) / 255.0f * 1.047f;
                // a rounded crown: a cap, two rings (the upper one narrower, turned half a
                // step), an underside; its top at the tree's top, its bottom two fifths up
                const float h = (float)t.height, rad = std::max(2.5f, (float)t.radius * 0.6f) * scale;   // (its reach counts its longest branch: the crown reads narrower)
                const float up = h * 0.36f * scale, down = h * 0.22f * scale;
                const glm::vec3 c((float)t.at.x + 0.5f, (float)t.at.y + h * 0.62f, (float)t.at.z + 0.5f);
                const glm::vec3 leaf = glm::vec3(colorOf(t.leaf)) * jit * 0.7f;        // (darker than the leaf's average: a crown's own shade)
                auto put = [&](glm::vec3 p, float shade) {
                    const glm::vec3 k = glm::clamp(leaf * shade, glm::vec3(0.0f), glm::vec3(255.0f));
                    out.verts.push_back({ p.x, p.y, p.z, (uint8_t)k.r, (uint8_t)k.g, (uint8_t)k.b, CROWN_ALPHA });
                    out.minY = std::min(out.minY, p.y); out.maxY = std::max(out.maxY, p.y);
                };
                const uint32_t base = (uint32_t)out.verts.size();
                put(c + glm::vec3(0.0f, up, 0.0f), 1.05f);                                 // base + 0: the top
                put(c - glm::vec3(0.0f, down, 0.0f), 0.5f);                                // base + 1: the underside
                for (int k = 0; k < 6; k++) {                                              // base + 2..7: the upper ring
                    const float a = turn + (float)k * 1.0472f;
                    put(c + glm::vec3(std::cos(a) * rad * 0.72f, up * 0.5f, std::sin(a) * rad * 0.72f), 0.95f + 0.06f * std::cos(a - 2.4f));
                }
                for (int k = 0; k < 6; k++) {                                              // base + 8..13: the wide ring
                    const float a = turn + 0.5236f + (float)k * 1.0472f;
                    put(c + glm::vec3(std::cos(a) * rad, 0.0f, std::sin(a) * rad), 0.78f + 0.1f * std::cos(a - 2.4f));   // (a little light from the south-west)
                }
                for (int k = 0; k < 6; k++) {
                    const uint32_t a = base + 2 + (uint32_t)k, an = base + 2 + (uint32_t)((k + 1) % 6);
                    const uint32_t b = base + 8 + (uint32_t)k, bp = base + 8 + (uint32_t)((k + 5) % 6);
                    out.indices.insert(out.indices.end(), { base, an, a,           // the cap
                                                            a, an, b, a, b, bp,    // between the rings
                                                            base + 1, b, (uint32_t)(base + 8 + (uint32_t)((k + 1) % 6)) });   // the underside
                }
            }
    }

    // Flat sea from the edge of the world to the horizon:
    // four quads framing the world square
    void buildOcean() {
        int sea = gen.seaLevel();
        if (sea < 0) return;
        float y  = (float)sea + 1.0f;
        float W  = (float)(chunksX * VOXEL_DIM), D = (float)(chunksZ * VOXEL_DIM);
        float E  = OCEAN_EXTENT;
        glm::u8vec3 c = colorOf(BLOCK_WATER);
        std::vector<Vertex> v;
        std::vector<uint32_t> idx;
        auto quad = [&](float xa, float za, float xb, float zb) {
            uint32_t b = (uint32_t)v.size();
            v.push_back({ xa, y, za, c.r, c.g, c.b, 255 });
            v.push_back({ xb, y, za, c.r, c.g, c.b, 255 });
            v.push_back({ xb, y, zb, c.r, c.g, c.b, 255 });
            v.push_back({ xa, y, zb, c.r, c.g, c.b, 255 });
            idx.insert(idx.end(), { b, b + 3, b + 2, b, b + 2, b + 1 });
        };
        quad(-E, -E, W + E, 0);        // south strip
        quad(-E, D, W + E, D + E);     // north strip
        quad(-E, 0, 0, D);             // west
        quad(W, 0, W + E, D);          // east
        ocean.upload(v, idx);
    }

    void extractFrustum(const glm::mat4& m) {
        glm::vec4 r0(m[0][0], m[1][0], m[2][0], m[3][0]);
        glm::vec4 r1(m[0][1], m[1][1], m[2][1], m[3][1]);
        glm::vec4 r2(m[0][2], m[1][2], m[2][2], m[3][2]);
        glm::vec4 r3(m[0][3], m[1][3], m[2][3], m[3][3]);
        frustum[0] = r3 + r0; frustum[1] = r3 - r0;
        frustum[2] = r3 + r1; frustum[3] = r3 - r1;
        frustum[4] = r3 + r2; frustum[5] = r3 - r2;
    }
    bool boxInFrustum(glm::vec3 lo, glm::vec3 hi) const {
        for (const glm::vec4& p : frustum) {
            glm::vec3 v(p.x >= 0 ? hi.x : lo.x, p.y >= 0 ? hi.y : lo.y, p.z >= 0 ? hi.z : lo.z);
            if (p.x * v.x + p.y * v.y + p.z * v.z + p.w < 0) return false;
        }
        return true;
    }
};
