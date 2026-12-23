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
                  int workerThreads = 0);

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
    void setWorkers(int count);

    // Stops the workers. Must run on the main thread while
    // the OpenGL context is still alive (it frees the meshes).
    ~WorldStreamer();

    WorldStreamer(const WorldStreamer&)            = delete;
    WorldStreamer& operator=(const WorldStreamer&) = delete;

    // Call once per frame with the chunk the player is in
    // Columns the streamer must not load itself: a client playing
    // on a server gets the ones the server has changed from it, whole and
    // once (ServerHost::sendChunks). So they're never dropped here either,
    // and a load begun before the server's word came is thrown away: with
    // neither, the ground by a gate was a hole after a ride away and back
    // (Eddie's laptops, 2026-12-23)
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
    void setCuts(const std::vector<MeshCut>& c);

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
    GLuint getLightTexture(int cx, int sy, int cz);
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
    uint16_t lightAt(float wx, float wy, float wz) const;
    // 0..1: how much canopy is over a world point (for characters)
    float canopyAt(float wx, float wy, float wz) const;
    // Glowing blocks found in each lit column, for distant lights
    // and the far view. Bumped whenever any column's list changes.
    struct ColumnInfo { std::vector<light::Emitter> emitters; std::shared_ptr<const light::ColumnLight> summary; };
    const std::unordered_map<int, ColumnInfo>& columnInfo() const { return info; }
    uint32_t columnInfoVersion() const { return infoVersion; }

    void updateLightMode(bool architectural, bool outdoorLights) {
        if (!lightTable || (lightTable->architectural==architectural && lightTable->outdoorLights==outdoorLights)) return;
        auto next=light::LightTable::build(gRegistry,lightTable->skyGap,architectural,outdoorLights);
        const bool all=lightTable->architectural!=architectural;
        lightTable=std::move(next);
        // A running job may contain a newly placed lamp. Discard stale
        // results through the normal version check, retaining pending edits.
        for (Slot& s:slots) if (s.meshing || (s.hasLight && (all || s.scheduled))) {
            ++s.version;
            s.needLight=true;
        }
    }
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
            std::shared_ptr<const BlockRenderTable> newTable);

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
    Stats stats(glm::vec2 pos, glm::vec2 dir) const;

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
        bool      scheduled = false;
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

    GLuint uniformTexture(uint16_t v);

    // The water's way over a column, cell by cell (2 voxels, with
    // a cell's border all round: light::TEX), from the generator.
    // Left empty where nothing in it flows
    void bakeFlow(int cx, int cz, light::ColumnLight& L) const;

    // light results onto the GPU (and a CPU copy for sampling)
    void uploadLight(Slot& s, int cx, int cz, const light::ColumnLight& L);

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
    void workerLoop(int index);

    // ── 1. Take finished work from the workers ────────────
    void collectResults(int pcx, int pcz);

    // ── 2. Notice chunks that were edited ─────────────────
    void collectEdits();

    // ── 3. Free meshes the player has left behind ─────────
    // One extra ring of slack so walking back and forth over
    // a chunk border does not rebuild the same meshes
    void unloadFarMeshes(int pcx, int pcz);

    // Rings beyond LOAD_DISTANCE before voxel data is freed
    static constexpr int UNLOAD_SLACK = 2;

    // ── 4. Hand out new work, nearest chunks first ────────
    struct Candidate {
        float   priority;
        JobKind kind;
        int     cx, cz;
    };

    bool neighboursLoaded(int cx, int cz) const;

    bool nearExtra(int cx, int cz, int r) const {
        for (const glm::ivec2& e : extras) if (ringDistance(cx, cz, e.x, e.y) <= r) return true;
        return false;
    }
    bool keepMesh(int cx, int cz, int pcx, int pcz) const {
        return ringDistance(cx, cz, pcx, pcz) <= meshR() + 1 || nearExtra(cx, cz, EXTRA_RADIUS + 1);
    }

    void scheduleWork(int pcx, int pcz);

    // Snapshot a column and its four neighbours for a worker
    void fillMeshJob(Job& job);
};
