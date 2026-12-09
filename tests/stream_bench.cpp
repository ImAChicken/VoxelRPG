// A profile, not a test: what one chunk column of the Vertical Slice costs the
// world streamer's workers (world/WorldStreamer.h), piece by piece, with the
// Recommended look (smooth ground, leaf cards, round trunks). Eddie, 2026-12-07:
// "When running full speed along the path or on the atv, things pop in as i
// approach. Is there a way to make chunk loading faster?"
// Run from the repo root: stream_bench [columns]
#include "TestWorld.h"
#include "worldgen/WorldType.h"
#include "world/LightBake.h"
#include "render/Mesher.h"
#include "world/StreamOrder.h"
#include <deque>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace testworld;

static double msSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}


// The streamer's loop with made-up workers (as tests/atv_test.cpp's streamDrive), riding
// straight at a speed: the nearest column ahead (within 45 degrees of the way you go, in the
// mesh radius) still without a mesh, at its worst and on average once settled, in chunks
struct Drive { float worstAhead = 1e9f, meanAhead = 0; };
static Drive drive(int workers, float loadMs, float meshMs, int meshR, float speed) {
    const int N = 160;
    std::vector<uint8_t> loaded(N * N, 0), meshed(N * N, 0), busy(N * N, 0);
    auto in = [&](int x, int z) { return x >= 0 && z >= 0 && x < N && z < N; };
    auto at = [&](int x, int z) { return (size_t)(z * N + x); };
    struct Job { bool load; int cx, cz; float left; };
    std::deque<Job> queue; std::vector<Job> running;
    int inFlight = 0;
    glm::vec2 pos(20.5f * 128, 80.5f * 128), vel(0.0f);
    const float dt = 1.0f / 60.0f, settle = 20.0f, ride = 60.0f;
    Drive r; int samples = 0;
    for (float t = 0; t < settle + ride; t += dt) {
        if (t >= settle) { vel = glm::vec2(speed, 0.0f); pos += vel * dt; }
        const int pcx = (int)std::floor(pos.x / 128), pcz = (int)std::floor(pos.y / 128);
        for (Job& j : running) j.left -= dt * 1000.0f;
        for (size_t i = 0; i < running.size();) {
            if (running[i].left > 0) { i++; continue; }
            const Job j = running[i];
            (j.load ? loaded : meshed)[at(j.cx, j.cz)] = 1; busy[at(j.cx, j.cz)] = 0; inFlight--;
            running.erase(running.begin() + (long)i);
        }
        // (behind you, past the radius: let go, as WorldStreamer does)
        for (int z = 0; z < N; z++) for (int x = 0; x < N; x++)
            if (meshed[at(x, z)] && stream::ringDistance(x, z, pcx, pcz) > meshR + 1) meshed[at(x, z)] = 0;
        while ((int)running.size() < workers && !queue.empty()) { running.push_back(queue.front()); queue.pop_front(); }
        stream::View v;
        v.inWorld = in;
        v.loaded = [&](int x, int z) { return loaded[at(x, z)] != 0; };
        v.busy = [&](int x, int z) { return busy[at(x, z)] != 0; };
        v.wantsMesh = [&](int x, int z) { return !meshed[at(x, z)]; };
        v.neighboursLoaded = [&](int x, int z) {
            for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) if (in(x + dx, z + dz) && !loaded[at(x + dx, z + dz)]) return false;
            return true;
        };
        stream::Motion m; m.pos = pos; m.vel = vel;
        for (const stream::Want& w : stream::rank({ { glm::ivec2(pcx, pcz), meshR } }, m, v)) {
            if (inFlight >= workers * 2) break;
            busy[at(w.cx, w.cz)] = 1; inFlight++;
            const Job j{ w.kind == stream::Kind::Load, w.cx, w.cz, w.kind == stream::Kind::Load ? loadMs : meshMs };
            if (j.load) queue.push_front(j); else queue.push_back(j);
        }
        if (t < settle + 5.0f) continue;
        float nearest = (float)meshR + 1.0f;
        for (int dz = -meshR; dz <= meshR; dz++) for (int dx = 0; dx <= meshR; dx++) {
            if (std::abs(dz) > dx) continue;                    // (45 degrees either side)
            if (!meshed[at(pcx + dx, pcz + dz)]) nearest = std::min(nearest, std::sqrt((float)(dx * dx + dz * dz)));
        }
        r.worstAhead = std::min(r.worstAhead, nearest); r.meanAhead += nearest; samples++;
    }
    r.meanAhead /= (float)std::max(1, samples);
    return r;
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "drive") {
        // drive W meshMs: at a sprint (60) and the ATV's top speed (140), chunk distances 8, 13, 16
        const int W = argc > 2 ? std::atoi(argv[2]) : 7;
        const float M = argc > 3 ? (float)std::atof(argv[3]) : 160.0f;
        for (int R : { 8, 13, 16 }) for (float v : { 60.0f, 140.0f }) {
            const Drive d = drive(W, 11.0f, M, R, v);
            std::printf("  %d workers, %3.0f ms a mesh, chunk distance %2d, %3.0f vox/s: nearest unmeshed ahead worst %4.1f, mean %4.1f chunks\n", W, M, R, v, d.worstAhead, d.meanAhead);
        }
        return 0;
    }
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    ResourcePackManager packs;
    // STREAM_BENCH=plain: the crowns' blobs the old way; nocards: no leaf cards (nor blobs); cubes: no round trunks
    const char* how = std::getenv("STREAM_BENCH");
    const std::string mode = how ? how : "";
    if (mode == "plain") { crown::plain = true; leafcards::plain = true; }
    if (mode == "plaincards") leafcards::plain = true;
    auto table  = BlockRenderTable::build(gRegistry, packs, true, true, false, mode != "nocards", 1, mode != "cubes", mode != "keepcubes");   // (keepcubes: the leaf cubes under cards kept)
    auto lights = light::LightTable::build(gRegistry);
    auto gen = makeGenerator(WorldType::Slice, 7, worldSizeFor(WorldType::Slice, 0));
    // along the path, the maple forest, the plains, the woods (chunk columns)
    std::vector<glm::ivec2> cols = { { 43, 110 }, { 90, 86 }, { 60, 90 }, { 93, 22 }, { 22, 105 }, { 70, 70 } };
    const int n = argc > 1 ? std::min(std::atoi(argv[1]), (int)cols.size()) : (int)cols.size();
    double genMs = 0, treeMs = 0, lightMs = 0, meshMs = 0, worst = 0;
    double secMs[SECTIONS] = {};
    int secMeshed[SECTIONS] = {};
    for (int k = 0; k < n; k++) {
        const glm::ivec2 c = cols[(size_t)k];
        std::array<std::array<std::array<std::shared_ptr<const RleData>, SECTIONS>, 3>, 3> snap;
        double g = 0;
        for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
            auto t0 = std::chrono::steady_clock::now();
            ChunkPtr ch = gen->generateChunk(c.x + dx, c.y + dz);
            ch->compress();
            g += msSince(t0);
            for (int sy = 0; sy < SECTIONS; sy++) snap[(size_t)(dz + 1)][(size_t)(dx + 1)][(size_t)sy] = ch->snapshot(sy);
        }
        genMs += g / 9.0;
        auto t0 = std::chrono::steady_clock::now();
        auto places = std::make_shared<trees::Places>();
        gen->treesNear(c.x * VOXEL_DIM - 2, c.y * VOXEL_DIM - 2, c.x * VOXEL_DIM + VOXEL_DIM + 1, c.y * VOXEL_DIM + VOXEL_DIM + 1, *places);
        const double tr = msSince(t0);
        treeMs += tr;
        light::Snap9 nine{};
        for (int dz = 0; dz < 3; dz++) for (int dx = 0; dx < 3; dx++) nine[(size_t)dz][(size_t)dx] = &snap[(size_t)dz][(size_t)dx];
        light::ColumnLight lit;
        t0 = std::chrono::steady_clock::now();
        light::Baker::bake(nine, *lights, c.x, c.y, lit);
        const double li = msSince(t0);
        lightMs += li;
        double me = 0;
        size_t colBytes = 0; size_t kb[3] = {}; size_t vk[4] = {};
        for (int sy = 0; sy < SECTIONS; sy++) {
            MeshInput in;
            in.trees = places;
            in.center = snap[1][1][(size_t)sy]; in.west = snap[1][0][(size_t)sy]; in.east = snap[1][2][(size_t)sy];
            in.south = snap[0][1][(size_t)sy]; in.north = snap[2][1][(size_t)sy];
            in.above = sy + 1 < SECTIONS ? snap[1][1][(size_t)sy + 1] : nullptr; in.below = sy > 0 ? snap[1][1][(size_t)sy - 1] : nullptr;
            in.bottomOfWorld = sy == 0; in.table = table; in.origin = glm::ivec3(c.x * VOXEL_DIM, sy * VOXEL_DIM, c.y * VOXEL_DIM);
            auto around = std::make_shared<smooth::Around>();
            for (int dy = -1; dy <= 1; dy++) {
                const int y = sy + dy;
                if (y < 0 || y >= SECTIONS) continue;
                for (int dx = 0; dx < 3; dx++) for (int dz = 0; dz < 3; dz++) (*around)[(size_t)((dy + 1) * 9 + dx * 3 + dz)] = snap[(size_t)dz][(size_t)dx][(size_t)y];
            }
            in.around = around;
            ChunkMeshData out;
            t0 = std::chrono::steady_clock::now();
            ChunkMesher::build(in, out);
            const double s = msSince(t0);
            me += s; secMs[sy] += s;
            if (!out.vertices.empty()) secMeshed[sy]++;
            vk[0] += out.opaqueCount; vk[1] += out.plantCount; vk[2] += out.cardLeafCount;
            vk[3] += (size_t)out.vertices.size() - out.opaqueCount - out.plantCount - out.cardLeafCount;
            kb[0] += out.vertices.size() * sizeof(ChunkVertex); kb[1] += out.cards.size() * sizeof(leafcards::Vertex);
            kb[2] += out.crown.verts.size() * sizeof(crown::Vertex) + out.crown.idx.size() * sizeof(uint32_t);
            colBytes += out.vertices.size() * sizeof(ChunkVertex) + out.cards.size() * sizeof(leafcards::Vertex) +
                        out.crown.verts.size() * sizeof(crown::Vertex) + out.crown.idx.size() * sizeof(uint32_t);
        }
        meshMs += me;
        worst = std::max(worst, tr + li + me);
        std::printf("column %d,%d: generate %.0f ms (each of 9), trees %.0f, light %.0f, mesh %.0f ms, %.1f MB to upload\n", c.x, c.y, g / 9.0, tr, li, me, (double)colBytes / (1 << 20));
        std::printf("    blocks %.1f MB (%zu B a vertex), leaf cards %.1f MB (%zu B, %zu cards), crowns %.1f MB\n", kb[0] / 1048576.0, sizeof(ChunkVertex), kb[1] / 1048576.0, sizeof(leafcards::Vertex), kb[1] / sizeof(leafcards::Vertex) / 6, kb[2] / 1048576.0);
        std::printf("    block vertices: solid %zu, plants %zu, leaf cubes under cards %zu, other %zu\n", vk[0], vk[1], vk[2], vk[3]);
    }
    std::printf("\nper column (mean of %d): generate %.0f ms, trees %.0f, light %.0f, mesh %.0f; a mesh job's worst %.0f ms\n",
                n, genMs / n, treeMs / n, lightMs / n, meshMs / n, worst);
    for (int sy = 0; sy < SECTIONS; sy++) std::printf("  section %d: %.1f ms mean, with faces in %d of %d\n", sy, secMs[sy] / n, secMeshed[sy], n);
    return 0;
}
