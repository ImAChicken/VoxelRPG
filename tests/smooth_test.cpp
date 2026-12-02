// Headless checks for the smooth ground (render/SmoothMesher.h): the
// skin sits where the cube tops were on the flat, neighbouring sections'
// skins meet without a crack, its triangles face out, thin ground and
// built blocks stay cubes, and with the setting off nothing changes.
// Run from the repo root.
#include "TestWorld.h"
#include "render/Mesher.h"
#include "chunk/ChunkManager.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <tuple>
#include <vector>

using namespace testworld;

static std::string f1(float v) { char b[32]; std::snprintf(b, sizeof(b), "%.2f", v); return b; }

// one section of a world given by a function of world voxel coords
static std::shared_ptr<const RleData> section(int sx, int sy, int sz, const std::function<uint16_t(int, int, int)>& f) {
    std::vector<uint16_t> m((size_t)VOXEL_COUNT);
    for (int y = 0; y < VOXEL_DIM; y++) for (int x = 0; x < VOXEL_DIM; x++) for (int z = 0; z < VOXEL_DIM; z++)
        m[(size_t)Chunk::index(x, y, z)] = f(sx * VOXEL_DIM + x, sy * VOXEL_DIM + y, sz * VOXEL_DIM + z);
    return RleData::build(m.data());
}

static ChunkMeshData meshAt(int sx, int sy, int sz, const std::function<uint16_t(int, int, int)>& f,
                            std::shared_ptr<const BlockRenderTable> table, double* ms = nullptr) {
    MeshInput in;
    auto around = std::make_shared<smooth::Around>();
    for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++)
        (*around)[(size_t)((dy + 1) * 9 + (dx + 1) * 3 + (dz + 1))] = sy + dy < 0 ? nullptr : section(sx + dx, sy + dy, sz + dz, f);
    in.center = (*around)[13];
    in.west = (*around)[9 + 0 + 1]; in.east = (*around)[9 + 6 + 1];
    in.south = (*around)[9 + 3 + 0]; in.north = (*around)[9 + 3 + 2];
    in.above = (*around)[18 + 4]; in.below = (*around)[4];
    in.bottomOfWorld = sy == 0;
    in.table = table;
    in.around = around;
    in.origin = glm::ivec3(sx, sy, sz) * VOXEL_DIM;
    ChunkMeshData out;
    auto t0 = std::chrono::steady_clock::now();
    ChunkMesher::build(in, out);
    if (ms) *ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return out;
}

static int topFaces(const ChunkMeshData& m) { return (int)(m.faceStart[1] - m.faceStart[0]) / 6; }

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    const uint16_t GRASS = gRegistry.getIDByName("grass"), DIRT = gRegistry.getIDByName("dirt"),
                   STONE = gRegistry.getIDByName("stone"), BRICK = gRegistry.getIDByName("bricks"),
                   SAND = gRegistry.getIDByName("sand");
    check(gRegistry.get(GRASS).smooth && gRegistry.get(STONE).smooth && !gRegistry.get(BRICK).smooth,
          "grass and stone are smooth ground (blocks.toml), bricks aren't");
    ResourcePackManager packs;
    // (no texture pack here: every block its own made-up tiles, to see materials blend)
    auto smoothT = [&]() {
        auto t = std::make_shared<BlockRenderTable>(*BlockRenderTable::build(gRegistry, packs, true, true));
        for (size_t id = 0; id < t->groundTiles.size(); id++) t->groundTiles[id] = { (uint8_t)id, (uint8_t)(id >> 8), (uint8_t)id, 1 };
        return std::shared_ptr<const BlockRenderTable>(t);
    }();
    auto cubeT = BlockRenderTable::build(gRegistry, packs, true, false);

    std::printf("flat ground\n");
    {
        auto flat = [&](int, int y, int) -> uint16_t { return y < 37 ? STONE : y < 39 ? DIRT : y < 40 ? GRASS : BLOCK_AIR; };
        ChunkMeshData m = meshAt(0, 0, 0, flat, smoothT);
        float lo = 1e9f, hi = -1e9f, minNy = 1.0f;
        for (const SmoothVertex& v : m.smooth.verts) {
            const glm::vec3 p = smooth::position(v);
            lo = std::min(lo, p.y); hi = std::max(hi, p.y); minNy = std::min(minNy, v.ny / 127.0f);
        }
        check(!m.smooth.empty() && topFaces(m) == 0, "the grass is one skin, no cube tops (" + std::to_string(m.smooth.idx.size() / 3) + " triangles)");
        check(lo > 39.99f && hi < 40.01f && minNy > 0.99f, "  exactly where the cube tops were, facing straight up (y " + f1(lo) + " to " + f1(hi) + ")");
        ChunkMeshData c = meshAt(0, 0, 0, flat, cubeT);
        check(c.smooth.empty() && topFaces(c) > 0, "Ground: Blocks: cubes as before, no skin");
    }

    std::printf("hills\n");
    auto hills = [&](int x, int y, int z) -> uint16_t {
        const float h = 60.0f + 14.0f * std::sin(x * 0.045f) + 10.0f * std::cos(z * 0.06f) + (x + z) * 0.08f;
        if (y >= (int)h) return BLOCK_AIR;
        if (y >= (int)h - 1) return x > 150 ? SAND : GRASS;
        return y >= (int)h - 4 ? DIRT : STONE;
    };
    {
        double ms = 0.0;
        ChunkMeshData a = meshAt(0, 0, 0, hills, smoothT, &ms);
        ChunkMeshData b = meshAt(1, 0, 0, hills, smoothT);
        ChunkMeshData nz = meshAt(0, 0, 1, hills, smoothT);
        double cms = 0.0;
        ChunkMeshData ac = meshAt(0, 0, 0, hills, cubeT, &cms);
        check(!a.smooth.empty(), "a hilly section: " + std::to_string(a.smooth.idx.size() / 3) + " triangles, " + std::to_string(a.smooth.verts.size()) + " vertices, " + f1((float)(a.smooth.verts.size() * sizeof(SmoothVertex) + a.smooth.idx.size() * 4) / 1048576.0f) + " MB (cubes " + f1((float)(ac.vertices.size() * sizeof(ChunkVertex)) / 1048576.0f) + " MB; " + f1((float)ms) + " ms; as cubes " +
              std::to_string(ac.vertices.size() / 3) + " triangles, " + f1((float)cms) + " ms)");
        // the triangles face out: their winding agrees with the normals
        int agree = 0, tris = (int)a.smooth.idx.size() / 3;
        auto V = [&](int t, int k) -> const SmoothVertex& { return a.smooth.verts[a.smooth.idx[(size_t)(3 * t + k)]]; };
        for (int t = 0; t < tris; t++) {
            const glm::vec3 p0 = smooth::position(V(t, 0)), p1 = smooth::position(V(t, 1)), p2 = smooth::position(V(t, 2));
            const glm::vec3 n = glm::vec3(V(t, 0).nx, V(t, 0).ny, V(t, 0).nz) + glm::vec3(V(t, 1).nx, V(t, 1).ny, V(t, 1).nz) + glm::vec3(V(t, 2).nx, V(t, 2).ny, V(t, 2).nz);
            if (glm::dot(glm::cross(p1 - p0, p2 - p0), n) > 0.0f) agree++;
        }
        check(agree >= tris * 99 / 100, "  wound to face out (" + std::to_string(agree) + " of " + std::to_string(tris) + ")");
        // a cube on the seam that both sections use gets the same vertex both sides
        auto byCube = [](const ChunkMeshData& m, glm::vec3 shift) {
            std::map<std::tuple<int, int, int>, glm::vec3> c;
            for (const SmoothVertex& v : m.smooth.verts) {
                const glm::vec3 p = smooth::position(v) + shift;
                c[{ (int)std::floor(p.x - 0.5f), (int)std::floor(p.y - 0.5f), (int)std::floor(p.z - 0.5f) }] = p;
            }
            return c;
        };
        auto seam = [&](const ChunkMeshData& m1, const ChunkMeshData& m2, glm::vec3 shift, const char* what) {
            auto c1 = byCube(m1, glm::vec3(0.0f)), c2 = byCube(m2, shift);
            int both = 0, same = 0;
            for (auto& [k, p] : c1) {
                auto it = c2.find(k);
                if (it == c2.end()) continue;
                both++;
                if (glm::length(it->second - p) < 0.01f) same++;
            }
            check(both > 20 && same == both, std::string("  the seam with the next section ") + what + ": the same vertices both sides (" + std::to_string(same) + " of " + std::to_string(both) + ")");
        };
        seam(a, b, glm::vec3(128.0f, 0.0f, 0.0f), "east");
        seam(a, nz, glm::vec3(0.0f, 0.0f, 128.0f), "north");
        // materials: where grass meets sand, vertices carry some of each (blended)
        int mixed = 0, sandSlot = -1, grassSlot = -1;
        for (int k = 0; k < 8; k++) { if (b.smooth.slotBlock[k] == SAND) sandSlot = k; if (b.smooth.slotBlock[k] == GRASS) grassSlot = k; }
        for (const SmoothVertex& v : b.smooth.verts) if (sandSlot >= 0 && grassSlot >= 0 && v.w[sandSlot] > 20 && v.w[grassSlot] > 20) mixed++;
        check(mixed > 0, "  where grass meets sand, vertices carry some of each (blended): " + std::to_string(mixed));
    }

    std::printf("what stays cubes\n");
    {
        // flat grass with a 1-wide dirt wall and a brick wall on it
        auto f = [&](int x, int y, int z) -> uint16_t {
            if (y < 40) return y < 39 ? DIRT : GRASS;
            if (x == 30 && z >= 20 && z < 40 && y < 46) return DIRT;          // thin: survives as cubes
            if (x >= 60 && x < 63 && z >= 20 && z < 40 && y < 50) return BRICK; // built
            return BLOCK_AIR;
        };
        ChunkMeshData m = meshAt(0, 0, 0, f, smoothT);
        int wallTops = 0, brickTops = 0;
        for (uint32_t i = m.faceStart[0]; i < m.faceStart[1]; i += 6) {
            const ChunkVertex& v = m.vertices[i];
            if (v.y == 46 && v.x >= 30 && v.x <= 31) wallTops++;
            if (v.y == 50 && v.x >= 60 && v.x <= 63) brickTops++;
        }
        check(wallTops > 0, "a 1-wide dirt wall stays cubes (it'd vanish in the skin)");
        check(brickTops > 0, "bricks are cubes");
        float nearBrick = -1e9f;
        for (const SmoothVertex& v : m.smooth.verts) { glm::vec3 p = smooth::position(v); if (p.x > 59.5f && p.x < 63.5f && p.z > 25 && p.z < 35) nearBrick = std::max(nearBrick, p.y); }
        check(nearBrick < 40.5f, "  and the skin doesn't climb over them (highest skin in the wall " + f1(nearBrick) + ")");
    }
    std::printf("edits remesh what they can reach\n");
    {
        auto marks = [](glm::ivec3 lo, glm::ivec3 hi) {
            ChunkManager w(5, 5);
            w.markDirtyBox(2, 2, lo, hi);
            std::string r;
            for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) r += std::to_string(w.meshDirtySections(2 + dx, 2 + dz)) + " ";
            return r;
        };
        const int S = VOXEL_DIM;
        // (sections as bits; columns sw s se, w c e, nw n ne)
        check(marks({ 60, 200, 60 }, { 60, 200, 60 }) == "0 0 0 0 2 0 0 0 0 ", "a block in the middle: its own section only");
        check(marks({ 1, 200, 60 }, { 1, 200, 60 }) == "0 0 0 2 2 0 0 0 0 ", "  near the west side: the column west too");
        check(marks({ S - 2, 200, S - 1 }, { S - 2, 200, S - 1 }) == "0 0 0 0 2 2 0 2 2 ", "  near the north-east corner: the diagonal too (the smooth ground reads it)");
        check(marks({ 60, S + 1, 60 }, { 60, S + 1, 60 }) == "0 0 0 0 3 0 0 0 0 ", "  just over a section's floor: the section under it too");
    }

    std::printf("speed\n");
    {
        // the stages on their own, a hilly section (the mesher runs on worker threads)
        auto ar = std::make_shared<smooth::Around>();
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) for (int dz = -1; dz <= 1; dz++)
            (*ar)[(size_t)((dy + 1) * 9 + (dx + 1) * 3 + dz + 1)] = dy < 0 ? nullptr : section(dx, dy, dz, hills);
        const int P = VOXEL_DIM + 2;
        auto pidx = [P](int x, int y, int z) { return ((y + 1) * P + (x + 1)) * P + (z + 1); };
        std::vector<uint16_t> vol((size_t)P * P * P, 0), fl((size_t)VOXEL_COUNT);
        (*ar)[13]->expand(fl.data());
        for (int y = 0; y < VOXEL_DIM; y++) for (int x = 0; x < VOXEL_DIM; x++) for (int z = 0; z < VOXEL_DIM; z++)
            vol[(size_t)pidx(x, y, z)] = fl[(size_t)Chunk::index(x, y, z)];
        smooth::Mesher M; SmoothMesh out;
        double dms = 1e9, sms = 1e9;
        for (int r = 0; r < 3; r++) {
            auto t0 = std::chrono::steady_clock::now();
            M.density(vol.data(), pidx, *ar, true, smoothT->smoothTables());
            auto t1 = std::chrono::steady_clock::now();
            M.skin(vol.data(), pidx, smoothT->smoothTables(), out);
            auto t2 = std::chrono::steady_clock::now();
            dms = std::min(dms, std::chrono::duration<double, std::milli>(t1 - t0).count());
            sms = std::min(sms, std::chrono::duration<double, std::milli>(t2 - t1).count());
        }
        std::printf("    density %.1f ms, skin %.1f ms, %zu triangles\n", dms, sms, out.idx.size() / 3);
        check(dms + sms < 60.0, "a hilly section's skin in under 60 ms (" + f1((float)(dms + sms)) + ")");
    }
    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
