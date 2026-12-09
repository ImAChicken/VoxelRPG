#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <chrono>
#include "app/Threads.h"
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <set>
#include <vector>
#include "../chunk/ChunkManager.h"
#include "../render/ChunkMesh.h"
#include "../render/Mesher.h"
#include "LightBake.h"
#include "StreamOrder.h"
#include <glad/glad.h>
#include <unordered_map>

// ══════════════════════════════════════════════════════════
// WorldStreamer — loads and meshes chunks around the player
// ══════════════════════════════════════════════════════════
// Generating and meshing a 128³ chunk takes tens of
// milliseconds. Doing that for dozens of chunks on the main
// thread is what froze the window ("Not Responding").
//
// Here all the heavy work runs on background threads:
//
//   main thread                     worker threads
//   ───────────                     ──────────────
//   update(): pick the nearest      load or generate a chunk
//   chunks that need work    ──▶    build a chunk's mesh
//
//   update(): take finished  ◀──    hand back the result
//   chunks, upload meshes
//   to the GPU
//
// The main thread never waits for a worker. Chunks simply
// appear, nearest first, as they finish.
//
// Threading rules:
//   - ChunkManager is only ever touched by the main thread
//   - workers get immutable snapshots (shared_ptr<const RleData>)
//   - OpenGL is only ever called from the main thread
class WorldStreamer {
public:
    // Supplies the voxel data for one chunk — reads it from
    // the save folder or generates it from the seed.
    // Called on worker threads, so it must be thread-safe.
    using ChunkSource = std::function<ChunkPtr(int cx, int cz)>;

    // workerThreads = 0 picks a count from the CPU
    WorldStreamer(ChunkManager& world,
                  ChunkSource source,
                  std::shared_ptr<const BlockRenderTable> table,
                  std::shared_ptr<const light::LightTable> lights,
                  int workerThreads = 0)
        : world(world)
        , source(std::move(source))
        , table(std::move(table))
        , lightTable(std::move(lights))
    {
        slots.resize((size_t)world.sizeX() * world.sizeZ());
        // (every slot starts wanting a mesh: a world that was already
        // running in the background, server/Worlds.h, gets its loaded
        // columns meshed like new ones)

        setWorkers(workerThreads);
    }

    // The CPU's worth of workers (0 asks for it, Settings > Loading threads: Auto): its threads
    // less 2 (the main thread's, and the far view's and the terrain map's), at most 6. (Was
    // all but one, at most 8: on Eddie's machine 8 workers took each column twice as long as
    // one alone, and the frame rate dipped, 2026-12-07)
    static int defaultWorkers() {
        const int cores = (int)std::thread::hardware_concurrency();
        return std::clamp(cores - 2, 1, 6);
    }
    // How many workers take jobs (0: defaultWorkers). More are started as needed; fewer
    // park the rest (they sleep until asked for again). A portal's far side streams on 2;
    // walking through, its streamer becomes the main one and gets the full count, and the
    // world left behind drops to 2 (main.cpp switchFocus). Eddie, 2026-12-07, the slice
    // through its gate: "running makes the low res world approach" (its log: "2 workers")
    void setWorkers(int count) {
        if (count <= 0) count = defaultWorkers();
        {
            std::lock_guard<std::mutex> lock(mutex);
            active = count;
            // Only queue a little ahead of what the workers can
            // do, so the queue reacts quickly when the player
            // changes direction
            maxInFlight = count * 2;
        }
        while ((int)workers.size() < count) {
            const int index = (int)workers.size();
            workers.emplace_back([this, index] { workerLoop(index); });
        }
        wake.notify_all();
    }

    // Stops the workers. Must run on the main thread while
    // the OpenGL context is still alive (it frees the meshes).
    ~WorldStreamer() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        for (std::thread& t : workers) t.join();
        for (Slot& s : slots) { s.cleanupMeshes(); s.freeLight(); }
        for (auto& [v, t] : uniformTex) glDeleteTextures(1, &t);
    }

    WorldStreamer(const WorldStreamer&)            = delete;
    WorldStreamer& operator=(const WorldStreamer&) = delete;

    // Call once per frame with the chunk the player is in
    // Columns the streamer must not load itself: a client playing
    // on a server gets the ones the server has changed from it
    std::function<bool(int, int)> skipLoad;
    // Which way water runs at a world column (TerrainGenerator::
    // flowAt; worker threads call it). Unset: all water is still
    std::function<glm::vec2(int, int)> flowAt;
    // The trees the generator grew near a chunk column (TerrainGenerator::
    // treesNear; worker threads call it), for the round trunks. Unset: every
    // log is drawn as cubes
    std::function<std::shared_ptr<const trees::Places>(int, int)> treesAt;

    // More places to keep meshed, besides round the player: the far
    // side of a portal in view (world/PortalLinks.h). Chunk columns;
    // EXTRA_RADIUS round each
    static constexpr int EXTRA_RADIUS = 3;
    // Chunks round the centre to mesh (-1: the Settings' chunk distance,
    // MESH_DISTANCE). A portal's far world is streamed only a little way
    // round its far end
    int meshRadius = -1;
    int meshR() const { return meshRadius > 0 ? meshRadius : MESH_DISTANCE; }
    void setExtraCentres(std::vector<glm::ivec2> c) { extras = std::move(c); }

    // ── Cutaway ───────────────────────────────────────────
    // Boxes of world voxels meshed as air (the build camera's walls
    // down). Changing them remeshes the sections they touch, old and new
    void setCuts(const std::vector<MeshCut>& c) {
        const std::vector<MeshCut>& old = cuts ? *cuts : std::vector<MeshCut>();
        auto same = [](const MeshCut& a, const MeshCut& b) { return a.lo == b.lo && a.hi == b.hi; };
        if (old.size() == c.size() && std::equal(old.begin(), old.end(), c.begin(), same)) return;
        for (const std::vector<MeshCut>* list : { &old, &c })
            for (const MeshCut& b : *list) {
                uint8_t m = 0;
                for (int sy = 0; sy < SECTIONS; sy++)
                    if (b.hi.y + 1 >= sy * VOXEL_DIM && b.lo.y - 1 < (sy + 1) * VOXEL_DIM) m |= (uint8_t)(1u << sy);
                for (int cx = ChunkManager::chunkCoord(b.lo.x - 1); cx <= ChunkManager::chunkCoord(b.hi.x + 1); cx++)
                    for (int cz = ChunkManager::chunkCoord(b.lo.z - 1); cz <= ChunkManager::chunkCoord(b.hi.z + 1); cz++) {
                        if (!world.inWorld(cx, cz)) continue;
                        Slot& s = slot(cx, cz);
                        if (!s.hasMesh) continue;
                        s.version++;
                        s.needMask |= m;
                    }
            }
        cuts = c.empty() ? nullptr : std::make_shared<const std::vector<MeshCut>>(c);
    }

    // Where the player is going (world voxels, voxels a second): the work
    // ahead of them goes first (world/StreamOrder.h). Left unset: still
    void setMotion(glm::vec2 pos, glm::vec2 vel) { motion.pos = pos; motion.vel = vel; }

    void update(int playerCX, int playerCZ) {
        collectResults(playerCX, playerCZ);
        collectEdits();
        unloadFarMeshes(playerCX, playerCZ);
        scheduleWork(playerCX, playerCZ);
    }

    // Mesh for one section of a column, or nullptr if the
    // column is not meshed yet
    const ChunkMesh* getMesh(int cx, int sy, int cz) const {
        if (!world.inWorld(cx, cz) || sy < 0 || sy >= SECTIONS) return nullptr;
        const Slot& s = slots[(size_t)world.index(cx, cz)];
        return s.hasMesh ? &s.mesh[sy] : nullptr;
    }

    // ── Light ─────────────────────────────────────────────
    // The light texture for one section (a 66³ RGBA4 3D texture;
    // sections that are the same everywhere share a 1³ one), or
    // 0 if the column's light isn't baked yet
    GLuint getLightTexture(int cx, int sy, int cz) {
        if (!world.inWorld(cx, cz) || sy < 0 || sy >= SECTIONS) return 0;
        Slot& s = slots[(size_t)world.index(cx, cz)];
        if (!s.hasLight) return 0;
        if (s.lightTex[sy]) return s.lightTex[sy];
        return uniformTexture(s.lightValue[sy]);
    }
    // The sky's colour through window glass for one section
    // (light::SectionLight::tint), or 0 where it came through none
    GLuint getTintTexture(int cx, int sy, int cz) const {
        if (!world.inWorld(cx, cz) || sy < 0 || sy >= SECTIONS) return 0;
        return slots[(size_t)world.index(cx, cz)].tintTex[sy];
    }
    // The water flow texture for a column (light::ColumnLight::flow),
    // or 0 if nothing flows there
    GLuint getFlowTexture(int cx, int cz) const {
        if (!world.inWorld(cx, cz)) return 0;
        return slots[(size_t)world.index(cx, cz)].flowTex;
    }
    // The canopy texture for a column (see light::ColumnLight::canopy),
    // or 0 if it has no leaves
    GLuint getCanopyTexture(int cx, int cz) const {
        if (!world.inWorld(cx, cz)) return 0;
        return slots[(size_t)world.index(cx, cz)].canopyTex;
    }
    bool lightIsUniform(int cx, int sy, int cz) const {
        const Slot& s = slots[(size_t)world.index(cx, cz)];
        return !s.lightTex[sy];
    }
    // Light at a world point (for characters): packed sky/r/g/b,
    // or full sky if that column isn't lit yet
    uint16_t lightAt(float wx, float wy, float wz) const {
        int cx = ChunkManager::chunkCoord((int)std::floor(wx)), cz = ChunkManager::chunkCoord((int)std::floor(wz));
        int y = (int)std::floor(wy);
        if (!world.inWorld(cx, cz) || y < 0 || y >= WORLD_HEIGHT) return light::pack(15, 0, 0, 0);
        const Slot& s = slots[(size_t)world.index(cx, cz)];
        if (!s.hasLight) return light::pack(15, 0, 0, 0);
        int sy = y / VOXEL_DIM;
        if (s.lightCpu[sy].empty()) return s.lightValue[sy];
        int lx = (int)std::floor(wx) - cx * VOXEL_DIM, lz = (int)std::floor(wz) - cz * VOXEL_DIM, ly = y - sy * VOXEL_DIM;
        int tx = lx / 2 + 1, ty = ly / 2 + 1, tz = lz / 2 + 1;
        return s.lightCpu[sy][light::SectionLight::at(tx, ty, tz)];
    }
    // 0..1: how much canopy is over a world point (for characters)
    float canopyAt(float wx, float wy, float wz) const {
        int cx = ChunkManager::chunkCoord((int)std::floor(wx)), cz = ChunkManager::chunkCoord((int)std::floor(wz));
        if (!world.inWorld(cx, cz)) return 0.0f;
        const Slot& s = slots[(size_t)world.index(cx, cz)];
        if (s.canopyCpu.empty()) return 0.0f;
        int tx = ((int)std::floor(wx) - cx * VOXEL_DIM) / 2 + 1, tz = ((int)std::floor(wz) - cz * VOXEL_DIM) / 2 + 1;
        const uint16_t* c = &s.canopyCpu[((size_t)tz * light::TEX + tx) * 3];
        return light::canopyShade(c[0], c[1], c[2], wy * 0.5f);
    }
    // Glowing blocks found in each lit column, for distant lights
    // and the far view. Bumped whenever any column's list changes.
    struct ColumnInfo { std::vector<light::Emitter> emitters; std::shared_ptr<const light::ColumnLight> summary; };
    const std::unordered_map<int, ColumnInfo>& columnInfo() const { return info; }
    uint32_t columnInfoVersion() const { return infoVersion; }

    void setLightTable(std::shared_ptr<const light::LightTable> t) {
        lightTable = std::move(t);
        for (Slot& s : slots) { s.version++; s.needMask = 0xFF; s.needLight = true; }
    }

    // True once a column has meshes on the GPU
    bool hasMesh(int cx, int cz) const {
        if (!world.inWorld(cx, cz)) return false;
        return slots[(size_t)world.index(cx, cz)].hasMesh;
    }

    // Resource pack changed — every mesh needs new tile info
    void setRenderTable(
            std::shared_ptr<const BlockRenderTable> newTable) {
        table = std::move(newTable);
        for (Slot& s : slots) {
            s.version++;
            s.needMask = 0xFF;
        }
    }

    // True when nothing is queued or running
    bool isIdle()        const { return inFlight == 0 && idle; }
    int  jobsInFlight()  const { return inFlight; }
    int  workerCount()   const { return std::min(active, (int)workers.size()); }

    // ── How the streaming is keeping up (the window title, the log; Eddie, 2026-12-07:
    // "things pop in as i approach. Is there a way to make chunk loading faster?") ──
    struct Stats {
        float meshMs = 0;      // a column's light and meshes on a worker, lately (ms; a running average)
        int   waiting = 0;     // columns wanting a mesh, not yet handed to a worker
        int   uploads = 0;     // meshes done, waiting their turn to go to the GPU (MAX_UPLOADS_PER_FRAME)
        float gapAhead = 0;    // the nearest column without a mesh ahead (45 degrees either side of the way you're going), chunks; past the radius: all done
    };
    Stats stats(glm::vec2 pos, glm::vec2 dir) const {
        Stats st; st.meshMs = statMeshMs; st.waiting = statWaiting; st.uploads = (int)uploadQueue.size();
        const int R = meshR();
        const int pcx = (int)std::floor(pos.x / VOXEL_DIM), pcz = (int)std::floor(pos.y / VOXEL_DIM);
        const float L = glm::length(dir);
        st.gapAhead = (float)R + 1.0f;
        for (int dz = -R; dz <= R; dz++) for (int dx = -R; dx <= R; dx++) {
            if (!dx && !dz) continue;
            const glm::vec2 o((float)dx, (float)dz);
            if (L > 1e-3f && glm::dot(o, dir / L) < glm::length(o) * 0.7071f) continue;     // (not ahead)
            const int cx = pcx + dx, cz = pcz + dz;
            if (!world.inWorld(cx, cz) || slots[(size_t)world.index(cx, cz)].hasMesh) continue;
            st.gapAhead = std::min(st.gapAhead, glm::length(o));
        }
        return st;
    }

    int meshCount() const {
        int n = 0;
        for (const Slot& s : slots) if (s.hasMesh) n++;
        return n;
    }

private:
    // Uploading a mesh is a few MB copied to the GPU. Limit
    // how many happen per frame so a burst of finished
    // chunks cannot cause a hitch.
    static constexpr int MAX_UPLOADS_PER_FRAME = 4;
    static constexpr size_t UPLOAD_BYTES_PER_FRAME = 6u << 20;    // (6 MB; always at least one column)

    // Per-column bookkeeping (main thread only)
    struct Slot {
        ChunkMesh mesh[SECTIONS];     // one per section
        bool      hasMesh   = false;  // meshes are on the GPU
        uint8_t   needMask  = 0xFF;   // sections missing or out of date
        bool      loading   = false;  // a load job is running
        bool      meshing   = false;  // a mesh job is running
        uint32_t  version   = 0;      // bumped on every change
        // light (main thread copy)
        bool      hasLight  = false;
        bool      needLight = true;
        GLuint    lightTex[SECTIONS] = {};
        GLuint    tintTex[SECTIONS] = {};
        uint16_t  lightValue[SECTIONS] = {};
        std::array<std::vector<uint16_t>, SECTIONS> lightCpu;
        GLuint    canopyTex = 0;
        GLuint    flowTex = 0;
        std::vector<uint16_t> canopyCpu;

        void cleanupMeshes() { for (auto& m : mesh) m.cleanup(); }
        void freeLight() {
            for (GLuint& t : lightTex) if (t) { glDeleteTextures(1, &t); t = 0; }
            for (GLuint& t : tintTex) if (t) { glDeleteTextures(1, &t); t = 0; }
            for (auto& v : lightCpu) { v.clear(); v.shrink_to_fit(); }
            if (canopyTex) { glDeleteTextures(1, &canopyTex); canopyTex = 0; }
            if (flowTex) { glDeleteTextures(1, &flowTex); flowTex = 0; }
            canopyCpu.clear(); canopyCpu.shrink_to_fit();
            hasLight = false;
        }
    };

    using ColumnSnap = std::array<std::shared_ptr<const RleData>, SECTIONS>;

    enum class JobKind { Load, Mesh };

    struct Job {
        JobKind   kind = JobKind::Load;
        int       cx = 0, cz = 0;
        uint32_t  version = 0;
        // Mesh jobs only: which sections, and snapshots of the
        // column and its four neighbours
        uint8_t   mask = 0;
        ColumnSnap center, west, east, south, north;
        ColumnSnap nw, ne, sw, se;     // diagonals, for light
        std::shared_ptr<const BlockRenderTable> table;
        std::shared_ptr<const light::LightTable> lights;
        std::shared_ptr<const std::vector<MeshCut>> cuts;
    };

    struct Result {
        JobKind       kind = JobKind::Load;
        int           cx = 0, cz = 0;
        uint32_t      version = 0;
        ChunkPtr      chunk;          // Load results
        uint8_t       mask = 0;       // Mesh results
        std::array<ChunkMeshData, SECTIONS> meshes;
        std::shared_ptr<light::ColumnLight> lit;
        float         ms = 0.0f;      // Mesh results: how long the light and meshes took (stats)
    };

    ChunkManager& world;
    float statMeshMs = 0; int statMeshes = 0, statWaiting = 0;    // (stats)
    std::vector<glm::ivec2> extras;        // setExtraCentres
    ChunkSource   source;
    std::shared_ptr<const BlockRenderTable> table;
    std::shared_ptr<const light::LightTable> lightTable;
    std::shared_ptr<const std::vector<MeshCut>> cuts;   // setCuts
    std::unordered_map<uint16_t, GLuint> uniformTex;
    std::unordered_map<int, ColumnInfo> info;
    uint32_t infoVersion = 0;

    GLuint uniformTexture(uint16_t v) {
        auto it = uniformTex.find(v);
        if (it != uniformTex.end()) return it->second;
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_3D, t);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA4, 1, 1, 1, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, &v);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_3D, 0);
        uniformTex[v] = t;
        return t;
    }

    // The water's way over a column, cell by cell (2 voxels, with
    // a cell's border all round: light::TEX), from the generator.
    // Left empty where nothing in it flows
    void bakeFlow(int cx, int cz, light::ColumnLight& L) const {
        const int T = light::TEX;
        std::vector<int8_t> f((size_t)T * T * 2, 0);
        bool any = false;
        for (int tz = 0; tz < T; tz++)
            for (int tx = 0; tx < T; tx++) {
                int wx = cx * VOXEL_DIM + (tx - 1) * 2 + 1, wz = cz * VOXEL_DIM + (tz - 1) * 2 + 1;
                glm::vec2 v = flowAt(wx, wz);
                if (v.x == 0.0f && v.y == 0.0f) continue;
                any = true;
                f[((size_t)tz * T + tx) * 2 + 0] = (int8_t)std::clamp((int)std::lround(v.x * 127.0f), -127, 127);
                f[((size_t)tz * T + tx) * 2 + 1] = (int8_t)std::clamp((int)std::lround(v.y * 127.0f), -127, 127);
            }
        if (any) L.flow.swap(f);
    }

    // light results onto the GPU (and a CPU copy for sampling)
    void uploadLight(Slot& s, int cx, int cz, const light::ColumnLight& L) {
        for (int sy = 0; sy < SECTIONS; sy++) {
            const auto& sl = L.sections[(size_t)sy];
            s.lightValue[sy] = sl.value;
            if (sl.tint.empty()) {
                if (s.tintTex[sy]) { glDeleteTextures(1, &s.tintTex[sy]); s.tintTex[sy] = 0; }
            } else {
                if (!s.tintTex[sy]) glGenTextures(1, &s.tintTex[sy]);
                glBindTexture(GL_TEXTURE_3D, s.tintTex[sy]);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
                glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA4, light::TEX, light::TEX, light::TEX, 0, GL_RGBA,
                             GL_UNSIGNED_SHORT_4_4_4_4, sl.tint.data());
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
                glBindTexture(GL_TEXTURE_3D, 0);
            }
            if (sl.uniform) {
                if (s.lightTex[sy]) { glDeleteTextures(1, &s.lightTex[sy]); s.lightTex[sy] = 0; }
                s.lightCpu[sy].clear(); s.lightCpu[sy].shrink_to_fit();
                continue;
            }
            if (!s.lightTex[sy]) glGenTextures(1, &s.lightTex[sy]);
            glBindTexture(GL_TEXTURE_3D, s.lightTex[sy]);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
            glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA4, light::TEX, light::TEX, light::TEX, 0, GL_RGBA,
                         GL_UNSIGNED_SHORT_4_4_4_4, sl.cells.data());
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
            s.lightCpu[sy] = sl.cells;
        }
        glBindTexture(GL_TEXTURE_3D, 0);
        if (L.canopy.empty()) {
            if (s.canopyTex) { glDeleteTextures(1, &s.canopyTex); s.canopyTex = 0; }
            s.canopyCpu.clear();
        } else {
            if (!s.canopyTex) glGenTextures(1, &s.canopyTex);
            glBindTexture(GL_TEXTURE_2D, s.canopyTex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16UI, light::TEX, light::TEX, 0, GL_RGB_INTEGER,
                         GL_UNSIGNED_SHORT, L.canopy.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D, 0);
            s.canopyCpu = L.canopy;
        }
        if (L.flow.empty()) {
            if (s.flowTex) { glDeleteTextures(1, &s.flowTex); s.flowTex = 0; }
        } else {
            if (!s.flowTex) glGenTextures(1, &s.flowTex);
            glBindTexture(GL_TEXTURE_2D, s.flowTex);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8_SNORM, light::TEX, light::TEX, 0, GL_RG, GL_BYTE, L.flow.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        s.hasLight = true;
        ColumnInfo ci;
        ci.emitters = L.emitters;
        auto sum = std::make_shared<light::ColumnLight>();
        sum->topY = L.topY; sum->topId = L.topId;
        ci.summary = sum;
        info[world.index(cx, cz)] = std::move(ci);
        infoVersion++;
    }

    std::vector<Slot> slots;
    stream::Motion motion;                 // setMotion
    int  inFlight    = 0;
    int  maxInFlight = 2;
    int  active = 0;          // workers taking jobs (setWorkers; the rest parked)
    bool idle        = false;

    // Finished meshes waiting for their turn to upload
    std::deque<Result> uploadQueue;

    // ── Shared with the workers (guarded by 'mutex') ──────
    std::vector<std::thread> workers;
    std::mutex               mutex;
    std::condition_variable  wake;
    std::deque<Job>          jobs;
    std::vector<Result>      results;
    bool                     stopping = false;

    Slot& slot(int cx, int cz) {
        return slots[(size_t)world.index(cx, cz)];
    }

    // Distance in chunks — a square ring around the player
    static int ringDistance(int cx, int cz, int pcx, int pcz) {
        return std::max(std::abs(cx - pcx), std::abs(cz - pcz));
    }

    // ── Worker thread ─────────────────────────────────────
    void workerLoop(int index) {
        threads::belowNormal();       // (the main thread first: app/Threads.h)
        for (;;) {
            Job job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [this, index] {
                    return stopping || (!jobs.empty() && index < active);    // (past the count: parked, setWorkers)
                });
                if (stopping) return;
                job = std::move(jobs.front());
                jobs.pop_front();
            }

            Result result;
            result.kind    = job.kind;
            result.cx      = job.cx;
            result.cz      = job.cz;
            result.version = job.version;

            if (job.kind == JobKind::Load) {
                try {
                    result.chunk = source(job.cx, job.cz);
                } catch (...) {
                    result.chunk.reset();
                }
                // Never hand back a missing chunk — an empty
                // one keeps the world consistent
                if (!result.chunk) result.chunk = makeChunk();
                result.chunk->compress();
            } else {
                const auto meshT0 = std::chrono::steady_clock::now();
                result.mask = job.mask;
                if (job.lights) {
                    light::Snap9 s9 = {{ { &job.sw, &job.south, &job.se },
                                         { &job.west, &job.center, &job.east },
                                         { &job.nw, &job.north, &job.ne } }};
                    // missing neighbours (edge of the world) read as open air
                    for (auto& row : s9) for (auto*& p : row) {
                        bool any = false;
                        for (auto& sec : *p) if (sec) { any = true; break; }
                        if (!any && p != &job.center) p = nullptr;
                    }
                    result.lit = std::make_shared<light::ColumnLight>();
                    light::Baker::bake(s9, *job.lights, job.cx, job.cz, *result.lit);
                    if (flowAt) bakeFlow(job.cx, job.cz, *result.lit);
                }
                std::shared_ptr<const trees::Places> trees;
                if (treesAt && job.table && job.table->anyTube) trees = treesAt(job.cx, job.cz);
                for (int sy = 0; sy < SECTIONS; sy++) {
                    if (!(job.mask & (1u << sy))) continue;
                    MeshInput in;
                    in.trees  = trees;
                    in.center = job.center[sy];
                    in.west   = job.west[sy];
                    in.east   = job.east[sy];
                    in.south  = job.south[sy];
                    in.north  = job.north[sy];
                    in.above  = sy + 1 < SECTIONS ? job.center[sy + 1] : nullptr;
                    in.below  = sy > 0 ? job.center[sy - 1] : nullptr;
                    in.bottomOfWorld = sy == 0;
                    in.table  = job.table;
                    in.origin = glm::ivec3(job.cx * VOXEL_DIM, sy * VOXEL_DIM, job.cz * VOXEL_DIM);
                    in.cuts   = job.cuts;
                    // the smooth ground reads 3 voxels into all 26 neighbours
                    if (job.table && (job.table->anySmooth || job.table->leafCards || job.table->anyTube)) {     // (and the crowns' blobs: render/CrownMesher.h; the round trunks: render/TubeMesher.h)
                        auto around = std::make_shared<smooth::Around>();
                        const ColumnSnap* cols[3][3] = { { &job.sw, &job.west, &job.nw },        // [dx + 1][dz + 1]
                                                         { &job.south, &job.center, &job.north },
                                                         { &job.se, &job.east, &job.ne } };
                        for (int dy = -1; dy <= 1; dy++) {
                            const int y = sy + dy;
                            if (y < 0 || y >= SECTIONS) continue;
                            for (int dx = 0; dx < 3; dx++) for (int dz = 0; dz < 3; dz++)
                                (*around)[(size_t)((dy + 1) * 9 + dx * 3 + dz)] = (*cols[dx][dz])[(size_t)y];
                        }
                        in.around = around;
                    }
                    ChunkMesher::build(in, result.meshes[sy]);
                }
                result.ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - meshT0).count();
            }

            {
                std::lock_guard<std::mutex> lock(mutex);
                results.push_back(std::move(result));
            }
        }
    }

    // ── 1. Take finished work from the workers ────────────
    void collectResults(int pcx, int pcz) {
        std::vector<Result> done;
        {
            std::lock_guard<std::mutex> lock(mutex);
            done.swap(results);
        }

        for (Result& r : done) {
            inFlight--;
            Slot& s = slot(r.cx, r.cz);
            if (r.kind == JobKind::Load) {
                // New voxel data — cheap, apply right away
                s.loading = false;
                world.setChunk(r.cx, r.cz, std::move(r.chunk));
            } else {
                s.meshing = false;
                statMeshMs = statMeshes ? statMeshMs + (r.ms - statMeshMs) * 0.1f : r.ms;
                statMeshes++;
                uploadQueue.push_back(std::move(r));
            }
        }

        // Upload a few meshes per frame, and not much more than UPLOAD_BYTES_PER_FRAME of them
        // (a forest column's meshes run to megabytes: four of those in one frame is a hitch)
        int uploads = 0;
        size_t bytes = 0;
        while (!uploadQueue.empty() &&
               uploads < MAX_UPLOADS_PER_FRAME && (uploads == 0 || bytes < UPLOAD_BYTES_PER_FRAME)) {
            Result r = std::move(uploadQueue.front());
            uploadQueue.pop_front();

            Slot& s = slot(r.cx, r.cz);
            // Skip meshes that went out of date while they
            // were being built (chunk edited, pack reloaded)
            // or whose chunk the player has since left behind;
            // those sections are simply meshed again
            if (r.version != s.version || !keepMesh(r.cx, r.cz, pcx, pcz)) {
                s.needMask |= r.mask;
                s.needLight = true;
                continue;
            }

            for (int sy = 0; sy < SECTIONS; sy++)
                if (r.mask & (1u << sy)) {
                    const ChunkMeshData& m = r.meshes[sy];
                    bytes += m.vertices.size() * sizeof(ChunkVertex) + m.cards.size() * sizeof(leafcards::Vertex) +
                             m.crown.verts.size() * sizeof(crown::Vertex) + m.crown.idx.size() * sizeof(uint32_t);
                    s.mesh[sy].upload(m);
                }
            if (r.lit) uploadLight(s, r.cx, r.cz, *r.lit);
            s.hasMesh = true;
            uploads++;
        }
    }

    // ── 2. Notice chunks that were edited ─────────────────
    void collectEdits() {
        for (int cx = 0; cx < world.sizeX(); cx++)
        for (int cz = 0; cz < world.sizeZ(); cz++) {
            uint8_t m = world.meshDirtySections(cx, cz);
            if (!m) continue;
            world.clearMeshDirty(cx, cz);
            Slot& s = slot(cx, cz);
            s.version++;
            s.needMask |= m;
            s.needLight = true;
            // light reaches 32 voxels into the neighbours
            for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
                if ((!dx && !dz) || !world.inWorld(cx + dx, cz + dz)) continue;
                Slot& n = slot(cx + dx, cz + dz);
                if (n.hasMesh) { n.needLight = true; n.version++; n.needMask |= 0; }
            }
            // The old mesh stays on screen until the new
            // one is ready, so edits never flicker
        }
    }

    // ── 3. Free meshes the player has left behind ─────────
    // One extra ring of slack so walking back and forth over
    // a chunk border does not rebuild the same meshes
    void unloadFarMeshes(int pcx, int pcz) {
        for (int cx = 0; cx < world.sizeX(); cx++)
        for (int cz = 0; cz < world.sizeZ(); cz++) {
            Slot& s = slot(cx, cz);
            if (!s.hasMesh) continue;
            if (keepMesh(cx, cz, pcx, pcz)) continue;
            s.cleanupMeshes();
            s.freeLight();
            info.erase(world.index(cx, cz));
            infoVersion++;
            s.hasMesh  = false;
            s.needMask = 0xFF;
            s.needLight = true;
        }

        // Voxel data too, a little further out, so memory
        // stays flat however much of a big world is explored.
        // Chunks with unsaved edits stay until the next save
        // writes them; after that they reload from the save
        // file, and untouched chunks regenerate from the seed.
        for (int cx = 0; cx < world.sizeX(); cx++)
        for (int cz = 0; cz < world.sizeZ(); cz++) {
            if (!world.isLoaded(cx, cz)) continue;
            if (ringDistance(cx, cz, pcx, pcz) <= meshR() + 1 + stream::DATA_RINGS + UNLOAD_SLACK) continue;
            if (nearExtra(cx, cz, EXTRA_RADIUS + 1 + UNLOAD_SLACK)) continue;
            const Slot& s = slot(cx, cz);
            if (s.loading || s.meshing || world.isDirty(cx, cz)) continue;
            world.setChunk(cx, cz, nullptr);
        }
    }

    // Rings beyond LOAD_DISTANCE before voxel data is freed
    static constexpr int UNLOAD_SLACK = 2;

    // ── 4. Hand out new work, nearest chunks first ────────
    struct Candidate {
        float   priority;
        JobKind kind;
        int     cx, cz;
    };

    bool neighboursLoaded(int cx, int cz) const {
        static const int OFF[8][2] = {{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1}};
        for (const auto& o : OFF) {
            int nx = cx + o[0], nz = cz + o[1];
            if (world.inWorld(nx, nz) &&
                !world.isLoaded(nx, nz))
                return false;
        }
        return true;
    }

    bool nearExtra(int cx, int cz, int r) const {
        for (const glm::ivec2& e : extras) if (ringDistance(cx, cz, e.x, e.y) <= r) return true;
        return false;
    }
    bool keepMesh(int cx, int cz, int pcx, int pcz) const {
        return ringDistance(cx, cz, pcx, pcz) <= meshR() + 1 || nearExtra(cx, cz, EXTRA_RADIUS + 1);
    }

    void scheduleWork(int pcx, int pcz) {
        // round the player, then round each extra centre (a portal's far side);
        // the order is world/StreamOrder.h's (data ahead of meshes, your path first)
        std::vector<std::pair<glm::ivec2, int>> areas = { { glm::ivec2(pcx, pcz), meshR() } };
        for (const glm::ivec2& e : extras) areas.push_back({ e, EXTRA_RADIUS });
        stream::View v;
        v.inWorld = [this](int x, int z) { return world.inWorld(x, z); };
        v.loaded = [this](int x, int z) { return world.isLoaded(x, z); };
        v.busy = [this](int x, int z) { const Slot& s = slot(x, z); return s.loading || s.meshing; };
        v.wantsMesh = [this](int x, int z) { const Slot& s = slot(x, z); return s.needMask || s.needLight; };
        v.neighboursLoaded = [this](int x, int z) { return neighboursLoaded(x, z); };
        v.skipLoad = skipLoad;
        std::vector<Candidate> candidates;
        statWaiting = 0;
        for (const stream::Want& w : stream::rank(areas, motion, v)) {
            candidates.push_back({ w.priority, w.kind == stream::Kind::Load ? JobKind::Load : JobKind::Mesh, w.cx, w.cz });
            statWaiting += w.kind == stream::Kind::Mesh;
        }

        idle = candidates.empty() && uploadQueue.empty();

        int room = maxInFlight - inFlight;
        if (room <= 0 || candidates.empty()) return;

        if ((int)candidates.size() > room)
            candidates.resize((size_t)room);

        std::vector<Job> newJobs;
        for (const Candidate& c : candidates) {
            Slot& s = slot(c.cx, c.cz);
            Job job;
            job.kind = c.kind;
            job.cx   = c.cx;
            job.cz   = c.cz;

            if (c.kind == JobKind::Load) {
                s.loading = true;
            } else {
                s.meshing   = true;
                job.mask    = s.needMask;
                s.needMask  = 0;
                s.needLight = false;
                job.version = s.version;
                fillMeshJob(job);
            }
            newJobs.push_back(std::move(job));
        }

        inFlight += (int)newJobs.size();
        {
            std::lock_guard<std::mutex> lock(mutex);
            // (loads jump the queue: they're quick, and data is what you'd stall on)
            for (auto it = newJobs.rbegin(); it != newJobs.rend(); ++it)
                if (it->kind == JobKind::Load) jobs.push_front(std::move(*it));
            for (Job& j : newJobs) if (j.kind == JobKind::Mesh) jobs.push_back(std::move(j));
        }
        wake.notify_all();
    }

    // Snapshot a column and its four neighbours for a worker
    void fillMeshJob(Job& job) {
        auto snap = [this](int x, int z, ColumnSnap& out) {
            Chunk* c = world.getChunk(x, z);
            for (int sy = 0; sy < SECTIONS; sy++)
                out[sy] = c ? c->snapshot(sy) : nullptr;
        };
        snap(job.cx,     job.cz,     job.center);
        snap(job.cx - 1, job.cz,     job.west);
        snap(job.cx + 1, job.cz,     job.east);
        snap(job.cx,     job.cz - 1, job.south);
        snap(job.cx,     job.cz + 1, job.north);
        snap(job.cx - 1, job.cz + 1, job.nw);
        snap(job.cx + 1, job.cz + 1, job.ne);
        snap(job.cx - 1, job.cz - 1, job.sw);
        snap(job.cx + 1, job.cz - 1, job.se);
        job.table = table;
        job.lights = lightTable;
        job.cuts = cuts;
    }
};
