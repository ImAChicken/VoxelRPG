// WorldStreamer.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "WorldStreamer.h"

WorldStreamer::WorldStreamer(ChunkManager& world,
                  ChunkSource source,
                  std::shared_ptr<const BlockRenderTable> table,
                  std::shared_ptr<const light::LightTable> lights,
                  int workerThreads) : world(world)
        , source(std::move(source))
        , table(std::move(table))
        , lightTable(std::move(lights)) {
        slots.resize((size_t)world.sizeX() * world.sizeZ());
        // (every slot starts wanting a mesh: a world that was already
        // running in the background, server/Worlds.h, gets its loaded
        // columns meshed like new ones)

        setWorkers(workerThreads);
    }

auto WorldStreamer::setWorkers(int count) -> void {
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

WorldStreamer::~WorldStreamer() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        wake.notify_all();
        for (std::thread& t : workers) t.join();
        for (Slot& s : slots) { s.cleanupMeshes(); s.freeLight(); }
        for (auto& [v, t] : uniformTex) glDeleteTextures(1, &t);
    }

auto WorldStreamer::setCuts(const std::vector<MeshCut>& c) -> void {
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

auto WorldStreamer::getLightTexture(int cx, int sy, int cz) -> GLuint {
        if (!world.inWorld(cx, cz) || sy < 0 || sy >= SECTIONS) return 0;
        Slot& s = slots[(size_t)world.index(cx, cz)];
        if (!s.hasLight) return 0;
        if (s.lightTex[sy]) return s.lightTex[sy];
        return uniformTexture(s.lightValue[sy]);
    }

auto WorldStreamer::lightAt(float wx, float wy, float wz) const -> uint16_t {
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

auto WorldStreamer::canopyAt(float wx, float wy, float wz) const -> float {
        int cx = ChunkManager::chunkCoord((int)std::floor(wx)), cz = ChunkManager::chunkCoord((int)std::floor(wz));
        if (!world.inWorld(cx, cz)) return 0.0f;
        const Slot& s = slots[(size_t)world.index(cx, cz)];
        if (s.canopyCpu.empty()) return 0.0f;
        int tx = ((int)std::floor(wx) - cx * VOXEL_DIM) / 2 + 1, tz = ((int)std::floor(wz) - cz * VOXEL_DIM) / 2 + 1;
        const uint16_t* c = &s.canopyCpu[((size_t)tz * light::TEX + tx) * 3];
        return light::canopyShade(c[0], c[1], c[2], wy * 0.5f);
    }

auto WorldStreamer::setRenderTable(
            std::shared_ptr<const BlockRenderTable> newTable) -> void {
        table = std::move(newTable);
        for (Slot& s : slots) {
            s.version++;
            s.needMask = 0xFF;
        }
    }

auto WorldStreamer::stats(glm::vec2 pos, glm::vec2 dir) const -> Stats {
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

auto WorldStreamer::uniformTexture(uint16_t v) -> GLuint {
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

auto WorldStreamer::bakeFlow(int cx, int cz, light::ColumnLight& L) const -> void {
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

auto WorldStreamer::uploadLight(Slot& s, int cx, int cz, const light::ColumnLight& L) -> void {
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
        s.scheduled = L.scheduled;
        s.hasLight = true;
        ColumnInfo ci;
        ci.emitters = L.emitters;
        auto sum = std::make_shared<light::ColumnLight>();
        sum->topY = L.topY; sum->topId = L.topId;
        ci.summary = sum;
        info[world.index(cx, cz)] = std::move(ci);
        infoVersion++;
    }

auto WorldStreamer::workerLoop(int index) -> void {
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

auto WorldStreamer::collectResults(int pcx, int pcz) -> void {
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
                if (skipLoad && skipLoad(r.cx, r.cz)) continue;        // (the server's, since: its own copy comes, or came)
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

auto WorldStreamer::collectEdits() -> void {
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

auto WorldStreamer::unloadFarMeshes(int pcx, int pcz) -> void {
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
            if (skipLoad && skipLoad(cx, cz)) continue;                // (sent once: it couldn't be had again)
            world.setChunk(cx, cz, nullptr);
        }
    }

auto WorldStreamer::neighboursLoaded(int cx, int cz) const -> bool {
        static const int OFF[8][2] = {{-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1}};
        for (const auto& o : OFF) {
            int nx = cx + o[0], nz = cz + o[1];
            if (world.inWorld(nx, nz) &&
                !world.isLoaded(nx, nz))
                return false;
        }
        return true;
    }

auto WorldStreamer::scheduleWork(int pcx, int pcz) -> void {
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
                job.version = s.version;
                fillMeshJob(job);
                // Mesh cuts and render-table changes preserve the resident light volume.
                if(s.hasMesh && !s.needLight) job.lights.reset();
                s.needLight = false;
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

auto WorldStreamer::fillMeshJob(Job& job) -> void {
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
