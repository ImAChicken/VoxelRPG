// Headless checks for the smooth ground (render/SmoothMesher.h): the
// skin sits where the cube tops were on the flat, neighbouring sections'
// skins meet without a crack, its triangles face out, thin ground and
// built blocks stay cubes, and with the setting off nothing changes.
// Run from the repo root.
#include "TestWorld.h"
#include "render/Mesher.h"
#include "game/Settings.h"
#include "chunk/ChunkManager.h"
#include "world/GroundCache.h"
#include "world/LightBake.h"
#include "render/SkyState.h"
#include "render/GrassField.h"
#include "worldgen/WorldType.h"
#include <cstring>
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
        int aoLo = 255;
        for (const SmoothVertex& v : m.smooth.verts) aoLo = std::min(aoLo, (int)v.ao);
        check(aoLo >= 250, "  open flat ground: no occlusion (" + std::to_string(aoLo) + " of 255)");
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
        float wallSkin = -1e9f;
        for (const SmoothVertex& v : m.smooth.verts) { glm::vec3 p = smooth::position(v); if (p.x > 29.0f && p.x < 32.0f && p.z > 22 && p.z < 38) wallSkin = std::max(wallSkin, p.y); }
        check(wallTops == 0 && wallSkin > 45.0f, "a 1-wide dirt wall is in the skin, to its top (" + f1(wallSkin) + " of 46), no cubes poking out");
        check(brickTops > 0, "bricks are cubes");
        // the ground at the foot of the brick wall is darker than open ground
        int foot = 255, open = 0;
        for (const SmoothVertex& v : m.smooth.verts) {
            const glm::vec3 p = smooth::position(v);
            if (p.z > 24 && p.z < 36 && p.x > 57.5f && p.x < 59.5f && p.y < 41.5f) foot = std::min(foot, (int)v.ao);
            if (p.z > 24 && p.z < 36 && p.x > 80 && p.x < 90) open = std::max(open, (int)v.ao);
        }
        check(foot < open - 40, "  ambient occlusion: the ground at the wall's foot is darker than open ground (" + std::to_string(foot) + " / " + std::to_string(open) + ")");
        float nearBrick = -1e9f;
        for (const SmoothVertex& v : m.smooth.verts) { glm::vec3 p = smooth::position(v); if (p.x > 59.5f && p.x < 63.5f && p.z > 25 && p.z < 35) nearBrick = std::max(nearBrick, p.y); }
        check(nearBrick < 43.0f, "  and the skin doesn't climb over them, only skirts their foot, inside them (highest skin in the wall " + f1(nearBrick) + ")");
        // no slit at the wall's foot: the skin reaches the wall's face
        float reach = -1e9f;
        for (const SmoothVertex& v : m.smooth.verts) { glm::vec3 p = smooth::position(v); if (p.z > 25 && p.z < 35 && p.x < 61.5f && p.y < 44.0f) reach = std::max(reach, p.x); }
        check(reach >= 59.5f, "  the ground runs up against the wall's face, no slit to see through (reaches x " + f1(reach) + ", face at 60)");
    }
    std::printf("nothing pokes out (Eddie: \"single block towers poke out\", \"certain angled slopes\")\n");
    {
        // a one-block tower 3 high on flat grass; a staircase running diagonally (x + z)
        auto f = [&](int x, int y, int z) -> uint16_t {
            if (x == 20 && z == 20 && y >= 40 && y < 43) return DIRT;
            const int h = x > 50 ? 40 + (x + z - 50) / 2 : 40;
            return y < std::min(h, 100) ? (y == std::min(h, 100) - 1 ? GRASS : DIRT) : BLOCK_AIR;
        };
        ChunkMeshData m = meshAt(0, 0, 0, f, smoothT);
        int cubes = 0;
        for (uint32_t i = 0; i < m.opaqueCount; i++) cubes++;
        float top = -1e9f;
        for (const SmoothVertex& v : m.smooth.verts) { glm::vec3 p = smooth::position(v); if (p.x > 19.0f && p.x < 22.0f && p.z > 19.0f && p.z < 22.0f) top = std::max(top, p.y); }
        check(cubes == 0, "ground is never drawn as cubes: a one-block tower and a diagonal staircase (cube vertices: " + std::to_string(cubes) + ")");
        check(top > 42.0f && top < 43.2f, "  the tower is a lump in the skin, about as high as it is (" + f1(top) + " of 43)");
        // every ground voxel's middle is inside the skin: above it, the skin, not open air
        auto solid = [&](int x, int y, int z) { return f(x, y, z) != BLOCK_AIR; };
        auto smoothAt = [&](int x, int y, int z) { return gRegistry.get(f(x, y, z)).smooth; };
        int out = 0, tried = 0;
        for (int x = 52; x < 120; x += 3) for (int z = 4; z < 120; z += 5) {
            int y = 99; while (y > 0 && !solid(x, y, z)) y--;
            float h = 0.0f;
            if (!smooth::groundHeight(solid, smoothAt, x + 0.5f, (float)y + 1.0f, z + 0.5f, h)) continue;
            tried++;
            if (h < (float)y + 0.5f) out++;
        }
        check(tried > 100 && out == 0, "  on the diagonal slope, every top voxel's middle is under the skin (" + std::to_string(out) + " of " + std::to_string(tried) + " outside)");
    }

    std::printf("no gaps under trees (Eddie: \"gaps between terrain and some trees\")\n");
    {
        // a 2 x 2 trunk standing on the step of a slope
        const uint16_t LOG = gRegistry.getIDByName("log_y");
        auto f = [&](int x, int y, int z) -> uint16_t {
            const int h = 40 + x / 3;
            if (y < h) return y == h - 1 ? GRASS : DIRT;
            if (x >= 30 && x < 32 && z >= 30 && z < 32 && y < 60 && y >= 40 + 30 / 3) return LOG;
            return BLOCK_AIR;
        };
        ChunkMeshData m = meshAt(0, 0, 0, f, smoothT);
        int bottoms = 0;
        for (uint32_t i = m.faceStart[FACE_BOTTOM]; i < m.faceStart[FACE_BOTTOM + 1]; i += 6)
            if (m.vertices[i].x >= 30 && m.vertices[i].x <= 32 && m.vertices[i].z >= 30 && m.vertices[i].z <= 32) bottoms++;
        ChunkMeshData c = meshAt(0, 0, 0, f, cubeT);
        int cubeBottoms = 0;
        for (uint32_t i = c.faceStart[FACE_BOTTOM]; i < c.faceStart[FACE_BOTTOM + 1]; i += 6)
            if (c.vertices[i].x >= 30 && c.vertices[i].x <= 32 && c.vertices[i].z >= 30 && c.vertices[i].z <= 32) cubeBottoms++;
        check(bottoms > 0 && cubeBottoms == 0, "a trunk on a slope shows its base where the skin can dip under it (Blocky: hidden, as before)");
    }

    std::printf("the baked light on the skin (Eddie: \"banding at elevation changes\")\n");
    {
        // an open slope in the second section (y 128 ..): one step every 3 voxels,
        // nothing over it, so the sky should read the same all the way up it
        auto f = [&](int x, int y, int z) -> uint16_t {
            (void)z;
            const int h = 150 + x / 3;
            return y < h ? (y == h - 1 ? GRASS : DIRT) : BLOCK_AIR;
        };
        ChunkMeshData m = meshAt(0, 1, 0, f, smoothT);
        light::Snap col;
        col[0] = section(0, 0, 0, f);
        col[1] = section(0, 1, 0, f);
        for (int k = 2; k < SECTIONS; k++) col[(size_t)k] = RleData::allAir();
        light::Snap9 nine{};
        nine[1][1] = &col;
        auto lt = light::LightTable::build(gRegistry);
        light::ColumnLight out;
        light::Baker::bake(nine, *lt, 0, 0, out);
        const light::SectionLight& sl = out.sections[1];
        auto cell = [&](int x, int y, int z) -> glm::vec4 {        // texel → (r, g, b, sky) 0..1, as the GPU reads it
            x = std::clamp(x, 0, light::TEX - 1); y = std::clamp(y, 0, light::TEX - 1); z = std::clamp(z, 0, light::TEX - 1);
            const uint16_t v = sl.cells.empty() ? sl.value : sl.cells[light::SectionLight::at(x, y, z)];
            return glm::vec4(light::rOf(v), light::gOf(v), light::bOf(v), light::skyOf(v)) / 15.0f;
        };
        // the two ways of reading it at a point (section voxels): blended from the 8
        // cells round it evenly (as before), or from the open ones only (shaders/smooth.frag lightAt)
        auto read = [&](glm::vec3 p, bool openOnly) {
            const glm::vec3 fc = p * 0.5f + 1.0f - 0.5f;
            const glm::ivec3 i0 = glm::ivec3(glm::floor(fc));
            const glm::vec3 t = fc - glm::vec3(i0);
            glm::vec4 sum(0.0f); float ws = 0.0f;
            for (int k = 0; k < 8; k++) {
                const glm::ivec3 o(k & 1, (k >> 1) & 1, (k >> 2) & 1);
                const float w = (o.x ? t.x : 1 - t.x) * (o.y ? t.y : 1 - t.y) * (o.z ? t.z : 1 - t.z);
                const glm::vec4 L = cell(i0.x + o.x, i0.y + o.y, i0.z + o.z);
                const float open = openOnly ? ((L.x + L.y + L.z + L.w) > 0.001f ? 1.0f : 0.0f) : 1.0f;
                sum += w * open * L; ws += w * open;
            }
            return ws > 1e-4f ? sum / ws : glm::vec4(0.0f);
        };
        float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
        int n = 0;
        for (const SmoothVertex& v : m.smooth.verts) {
            const glm::vec3 p = smooth::position(v);
            if (p.x < 12 || p.x > 116 || p.z < 12 || p.z > 116 || v.ny < 90) continue;     // the open slope, facing up
            const glm::vec3 nn = glm::normalize(glm::vec3(v.nx, v.ny, v.nz));
            for (int k = 0; k < 2; k++) {
                const float sky = read(p + nn * 0.75f, k == 1).w;
                lo[k] = std::min(lo[k], sky * sky); hi[k] = std::max(hi[k], sky * sky);
            }
            n++;
        }
        std::printf("    sky on an open slope (%d points): evenly %.2f to %.2f, open cells only %.2f to %.2f\n", n, lo[0], hi[0], lo[1], hi[1]);
        check(n > 1000 && hi[1] - lo[1] < 0.05f, "read from the open cells only, an open slope's sky is even (no bands)");
    }

    std::printf("plants on the skin\n");
    {
        // a slope of 1-voxel steps every 3 voxels, a grass tuft on every step
        const uint16_t TUFT = gRegistry.getIDByName("daisy_flower");
        auto f = [&](int x, int y, int z) -> uint16_t {
            const int h = 40 + x / 3;
            if (y < h) return y == h - 1 ? GRASS : DIRT;
            if (y == h && z > 20 && z < 100 && x > 10 && x < 110) return TUFT;
            return BLOCK_AIR;
        };
        ChunkMeshData m = meshAt(0, 0, 0, f, smoothT);
        // each tuft's lift against the skin straight under its middle
        int lifted = 0, n = 0, normals = 0; float worst = 0.0f, worstAngle = 0.0f;
        for (uint32_t i = m.opaqueCount; i < (uint32_t)m.vertices.size() - m.paneCount; i++) {
            const ChunkVertex& v = m.vertices[i];
            if ((v.face & 15) < 6 || (v.face & 15) > 7 || (v.pad1 & 2)) continue;      // sprite bottoms
            n++;
            const int code = v.face >> 4;
            if (code) lifted++;
            const float base = (float)v.y + (code ? (code - 8) / 8.0f : 0.0f);
            // the skin there: the triangle over the plant's middle
            // (a corner of the crossed pictures: the plant's middle is half a voxel in)
            const bool cu = v.pad1 & 1;
            const float in = 0.5f + (float)((v.pad0 >> 2) & 3);          // (half its footprint: a 3-wide picture's corners are 1.5 out)
            const float cx = (v.x - 8) + (cu ? -in : in);
            const float cz = (v.face & 15) == 6 ? (v.z - 8) + (cu ? -in : in) : (v.z - 8) + (cu ? in : -in);
            float skinY = -1e9f;
            glm::vec3 skinN(0.0f, 1.0f, 0.0f);
            for (size_t t = 0; t + 2 < m.smooth.idx.size() && skinY < -1e8f; t += 3) {
                const glm::vec3 a = smooth::position(m.smooth.verts[m.smooth.idx[t]]), b = smooth::position(m.smooth.verts[m.smooth.idx[t + 1]]),
                                c = smooth::position(m.smooth.verts[m.smooth.idx[t + 2]]);
                if (glm::cross(b - a, c - a).y < 0.05f * glm::length(glm::cross(b - a, c - a))) continue;   // (facing up only)
                const float den = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
                if (std::fabs(den) < 1e-6f) continue;
                const float l1 = ((b.z - c.z) * (cx - c.x) + (c.x - b.x) * (cz - c.z)) / den;
                const float l2 = ((c.z - a.z) * (cx - c.x) + (a.x - c.x) * (cz - c.z)) / den;
                const float l3 = 1.0f - l1 - l2;
                if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f) continue;
                skinY = l1 * a.y + l2 * b.y + l3 * c.y;
                skinN = glm::normalize(glm::cross(b - a, c - a));
                if (skinN.y < 0.0f) skinN = -skinN;
            }
            if (skinY < -1e8f) continue;
            if (code && !cu) {                               // the first corner: the skin's normal (smooth::groundCode)
                const int g = (v.pad0 >> 4) | ((v.pad1 >> 7) << 4);
                const float ang = glm::degrees(std::acos(std::clamp(glm::dot(smooth::groundDir(g), skinN), -1.0f, 1.0f)));
                worstAngle = std::max(worstAngle, ang);
                normals++;
            }
            if (std::fabs(base - skinY) > worst) { worst = std::fabs(base - skinY); }
        }
        check(n > 0 && lifted == n, "every flower on a slope is moved onto the skin (" + std::to_string(lifted) + " of " + std::to_string(n) + " corners)");
        check(worst < 0.2f, "  sitting on it (worst "  + f1(worst) + ")");
        // (the skin there is a quad, the test's triangle half of it: within ~25 degrees, the steps' slope is ~18)
        check(normals > 0 && worstAngle < 25.0f, "  each lit by the skin's slope under it (worst " + f1(worstAngle) + " degrees, " + std::to_string(normals) + " plants)");
        {
            int tilted = 0;
            for (uint32_t i = m.opaqueCount; i + 2 < (uint32_t)m.vertices.size() - m.paneCount; i += 3) {
                const ChunkVertex& last = m.vertices[i + 2];
                if ((last.face & 15) < 6 || (last.face & 15) > 7) continue;
                if ((last.pad1 & 3) != 0) { tilted = -1000000; break; }       // (every triangle ends on the first corner)
                if ((last.pad0 >> 4) | (last.pad1 >> 7)) tilted++;
            }
            check(tilted > 0, "  every plant's triangles end on its first corner (GL's flat values), slopes on them");
        }
        {
            float worstRound = 0.0f;
            for (int c = 0; c < 32; c++) worstRound = std::max(worstRound, (float)std::abs(smooth::groundCode(smooth::groundDir(c)) - c));
            check(worstRound == 0.0f, "  the 32 ground directions come back as themselves");
        }
        ChunkMeshData c = meshAt(0, 0, 0, f, cubeT);
        int any = 0;
        for (const ChunkVertex& v : c.vertices) if ((v.face & 15) >= 6 && (v.face & 15) <= 7 && (v.face >> 4)) any++;
        check(any == 0, "  Blocky: plants where they always were");
    }

    std::printf("asking where the drawn ground is\n");
    {
        // smooth::groundHeight against the hilly section's real triangles
        ChunkMeshData m = meshAt(0, 0, 0, hills, smoothT);
        auto solid = [&](int x, int y, int z) { const uint16_t id = hills(x, y, z); return id != BLOCK_AIR && gRegistry.get(id).opacity == VoxelOpacity::Full; };
        auto smoothAt = [&](int x, int y, int z) { return gRegistry.get(hills(x, y, z)).smooth; };
        auto meshY = [&](float x, float z) {
            float best = -1e9f;
            for (size_t t = 0; t + 2 < m.smooth.idx.size(); t += 3) {
                const glm::vec3 a = smooth::position(m.smooth.verts[m.smooth.idx[t]]), b = smooth::position(m.smooth.verts[m.smooth.idx[t + 1]]),
                                c = smooth::position(m.smooth.verts[m.smooth.idx[t + 2]]);
                if (glm::cross(b - a, c - a).y <= 0.0f) continue;
                const float den = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
                if (std::fabs(den) < 1e-6f) continue;
                const float l1 = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / den;
                const float l2 = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / den;
                const float l3 = 1.0f - l1 - l2;
                if (l1 < -1e-4f || l2 < -1e-4f || l3 < -1e-4f) continue;
                best = std::max(best, l1 * a.y + l2 * b.y + l3 * c.y);
            }
            return best;
        };
        uint32_t r = 12345;
        auto rnd = [&]() { r = r * 1664525u + 1013904223u; return (float)(r >> 8) / 16777216.0f; };
        float worst = 0.0f, sum = 0.0f; int n = 0, misses = 0;
        for (int i = 0; i < 300; i++) {
            const float x = 4.0f + rnd() * 120.0f, z = 4.0f + rnd() * 120.0f;
            const float want = meshY(x, z);
            if (want < -1e8f) continue;
            float h = 0.0f;
            if (!smooth::groundHeight(solid, smoothAt, x, want + 1.0f, z, h)) { misses++; continue; }
            worst = std::max(worst, std::fabs(h - want)); sum += std::fabs(h - want); n++;
        }
        check(n > 250 && misses == 0, "the ground's height asked for anywhere on the hills (" + std::to_string(n) + " points, " + std::to_string(misses) + " not found)");
        // (steep spots: the skin there can be a sideways quad, which the query doesn't use; under an inch)
        check(worst < 0.25f, "  is the drawn skin's (off by " + f1(sum / std::max(1, n)) + " on average, " + f1(worst) + " at most)");
        // a brick block standing on it: no answer there (its top is a cube's)
        auto f2 = [&](int x, int y, int z) -> uint16_t { if (y < 40) return GRASS; if (x >= 20 && x < 24 && z >= 20 && z < 24 && y < 44) return BRICK; return BLOCK_AIR; };
        auto solid2 = [&](int x, int y, int z) { return f2(x, y, z) != BLOCK_AIR; };
        auto smooth2 = [&](int x, int y, int z) { return gRegistry.get(f2(x, y, z)).smooth; };
        float h2 = 0.0f;
        check(!smooth::groundHeight(solid2, smooth2, 22.5f, 44.5f, 22.5f, h2) && smooth::groundHeight(solid2, smooth2, 10.5f, 40.5f, 10.5f, h2) && std::fabs(h2 - 40.0f) < 0.01f,
              "  on a brick block: no answer (its cube top is the ground); on the grass beside it: 40");

        // world/GroundCache.h: the same answers, kept, and thrown out when the voxels change
        ChunkManager w(2, 2);
        for (int cx = 0; cx < 2; cx++) for (int cz = 0; cz < 2; cz++) {
            ChunkPtr c = makeChunk();
            for (int x = 0; x < VOXEL_DIM; x++) for (int z = 0; z < VOXEL_DIM; z++) for (int y = 0; y < 90; y++) {
                const uint16_t id = hills(cx * VOXEL_DIM + x, y, cz * VOXEL_DIM + z);
                if (id != BLOCK_AIR) c->setBlock(x, y, z, id);
            }
            w.setChunk(cx, cz, std::move(c));
        }
        auto solidW = [&](int x, int y, int z) { const uint16_t id = w.typeAtVoxel(x, y, z); return id != BLOCK_AIR && gRegistry.get(id).opacity == VoxelOpacity::Full; };
        auto smoothW = [&](int x, int y, int z) { return gRegistry.get(w.typeAtVoxel(x, y, z)).smooth; };
        auto solidId = [](uint16_t id) { return id != BLOCK_AIR && gRegistry.get(id).opacity == VoxelOpacity::Full; };
        auto smoothId = [](uint16_t id) { return gRegistry.get(id).smooth; };
        auto waterId = [](uint16_t) { return false; };
        GroundCache gc;
        int same = 0, asked = 0;
        std::vector<glm::vec3> pts;
        for (int i = 0; i < 400; i++) {
            const float x = 4.0f + rnd() * 240.0f, z = 4.0f + rnd() * 240.0f;
            float top = -1.0f;
            for (int y = 89; y >= 0; y--) if (solidW((int)std::floor(x), y, (int)std::floor(z))) { top = (float)y + 1.0f; break; }
            if (top < 0.0f) continue;
            pts.push_back({x, top + 0.3f, z});
        }
        double passMs[3] = {0, 0, 0}, plainMs = 0;
        for (int pass = 0; pass < 3; pass++)        // (asked again: the kept answers)
            for (const glm::vec3& q : pts) {
                float h1 = 0.0f, h2 = 0.0f; glm::vec3 n1(0.0f), n2(0.0f);
                auto t0 = std::chrono::steady_clock::now();
                const bool a1 = smooth::groundHeight(solidW, smoothW, q.x, q.y, q.z, h1, &n1);
                auto t1 = std::chrono::steady_clock::now();
                const bool a2 = gc.height(w, solidId, smoothId, waterId, q.x, q.y, q.z, h2, &n2);
                auto t2 = std::chrono::steady_clock::now();
                plainMs += std::chrono::duration<double, std::milli>(t1 - t0).count();
                passMs[pass] += std::chrono::duration<double, std::milli>(t2 - t1).count();
                asked++;
                if (a1 == a2 && (!a1 || (h1 == h2 && n1 == n2))) same++;
            }
        check(asked > 900 && same == asked, "  kept (world/GroundCache.h): the same answers, bit for bit (" + std::to_string(same) + " of " + std::to_string(asked) + ")");
        check(gc.misses <= (int)pts.size() && gc.hits >= 2 * (int)pts.size(), "  asked again: all kept, worked out only the first time (" + std::to_string(gc.hits) + " kept, " + std::to_string(gc.misses) + " worked out; per ask " +
              std::to_string((int)(plainMs * 1000.0 / asked)) + " us without, " + std::to_string((int)(passMs[0] * 1000.0 / pts.size())) + " us the first time, " + std::to_string((int)((passMs[1] + passMs[2]) * 1000.0 / (2 * pts.size()))) + " us kept)");
        // dig a hole under a point: the kept answer goes, the new one is the new ground's
        const glm::vec3 q = pts[0];
        const int qx = (int)std::floor(q.x), qz = (int)std::floor(q.z), qy = (int)std::floor(q.y);
        float before = 0.0f; gc.height(w, solidId, smoothId, waterId, q.x, q.y, q.z, before, nullptr);
        const int cx = qx / VOXEL_DIM, cz = qz / VOXEL_DIM;
        for (int dx = -2; dx <= 2; dx++) for (int dz = -2; dz <= 2; dz++) for (int y = qy - 3; y <= qy; y++)
            if (Chunk* c = w.getChunk((qx + dx) / VOXEL_DIM, (qz + dz) / VOXEL_DIM)) c->setBlock((qx + dx) % VOXEL_DIM, y, (qz + dz) % VOXEL_DIM, BLOCK_AIR);
        w.markDirtyBox(cx, cz, glm::ivec3(qx % VOXEL_DIM - 2, qy - 3, qz % VOXEL_DIM - 2), glm::ivec3(qx % VOXEL_DIM + 2, qy, qz % VOXEL_DIM + 2));
        float after = 0.0f, want2 = 0.0f;
        gc.height(w, solidId, smoothId, waterId, q.x, q.y, q.z, after, nullptr);
        smooth::groundHeight(solidW, smoothW, q.x, q.y, q.z, want2);
        check(after == want2 && after < before - 1.0f, "  dug out under it: the kept answer is thrown out, the new ground's given (" + f1(before) + " -> " + f1(after) + ")");
    }

    std::printf("the water's top, for waves (Settings > Water: Waves)\n");
    {
        // a pond: x 20..100 (crossing into the next section at 128? no: 100..140), depth 6, in flat grass
        auto f = [&](int x, int y, int z) -> uint16_t {
            const bool pond = x >= 100 && x < 160 && z >= 30 && z < 90;
            if (pond && y >= 34 && y < 40) return BLOCK_WATER;
            return y < 40 ? GRASS : BLOCK_AIR;
        };
        auto waveT = std::make_shared<BlockRenderTable>(*smoothT); waveT->waterWaves = true;
        ChunkMeshData a = meshAt(0, 0, 0, f, waveT), b = meshAt(1, 0, 0, f, waveT), off = meshAt(0, 0, 0, f, smoothT);
        auto corners = [](const ChunkMeshData& m, int shift) {
            std::map<std::pair<int, int>, int> c;                  // (x, z) -> pad0
            const uint32_t w0 = (uint32_t)m.vertices.size() - m.waterCount;
            for (uint32_t i = w0; i < m.vertices.size(); i++) c[{ m.vertices[i].x + shift, m.vertices[i].z }] = m.vertices[i].pad0;
            return c;
        };
        auto ca = corners(a, 0), cb = corners(b, 128);
        int open = 0, shore = 0, deep = 0;
        for (auto& [k, p0] : ca) { if (((p0 >> 4) & 3) == 0) open++; else shore++; if (((p0 >> 2) & 3) == 2) deep++; }
        check(a.waterCount > 0 && open > 100 && shore > 10, "the pond's top is a grid: open water and shore corners (" + std::to_string(open) + " open, " + std::to_string(shore) + " shore)");
        check(deep > 100, "  6 deep: the depth class says so (" + std::to_string(deep) + ")");
        int same = 0, both = 0;
        for (auto& [k, p0] : ca) { auto it = cb.find(k); if (it == cb.end()) continue; both++; if (it->second == p0) same++; }
        check(both > 20 && same == both, "  the corners on the seam with the next section agree (" + std::to_string(same) + " of " + std::to_string(both) + ")");
        check(off.waterCount == 0, "  Water: Moving or Plain: no grid, the water's top as before");
        {   // how far each corner is from the land (Settings > Water look: Toon: the shore by its distance; Mesher shoreDistances)
            auto distAt = [](const ChunkMeshData& m, int x, int z) -> int {
                const uint32_t w0 = (uint32_t)m.vertices.size() - m.waterCount;
                for (uint32_t i = w0; i < m.vertices.size(); i++) {
                    const ChunkVertex& v = m.vertices[i];
                    if (v.x == x && v.z == z && (v.pad0 & 2)) return ((v.pad0 >> 6) & 1) | (((v.pad1 >> 6) & 3) << 1);
                }
                return -1;
            };
            const int atEdge = distAt(a, 100, 60), two = distAt(a, 102, 60), far = distAt(a, 120, 60);
            const int seamA = distAt(a, 128, 31) , seamB = distAt(b, 0, 31);
            std::printf("    half voxels from the land: at the edge %d, 2 in %d, 20 in %d; on the seam %d / %d\n", atEdge, two, far, seamA, seamB);
            check(atEdge == 0 && two == 4 && far == 7, "  each corner knows how far the land is (0 at the edge, 2 voxels in: 4 half voxels, far: 7)");
            check(seamA >= 0 && seamA == seamB && seamA == 2, "  the same on both sides of a seam (read into the next section)");
        }
        // the shore's overlap: a ring of cells on the grass round the pond, their outer corners marked over land
        int overLand = 0, ring = 0, wrong = 0;
        const uint32_t w0 = (uint32_t)a.vertices.size() - a.waterCount;
        for (uint32_t i = w0; i < a.vertices.size(); i++) {
            const ChunkVertex& v = a.vertices[i];
            if (v.pad1 & 1) overLand++;
            const int x = v.x, z = v.z;
            if ((v.pad1 & 1) && x >= 101 && x <= 159 && z >= 31 && z <= 89) wrong++;      // (inside the pond: never)
            if (x == 99 || z == 29 || z == 91) ring++;
        }
        check(overLand > 50 && ring > 50 && wrong == 0, "  the top reaches a voxel onto the shore, faded at its outer edge (" + std::to_string(overLand) + " corners over land)");
        // the ground on the water's edge isn't held in: the skin slopes under the water there (a curved shoreline)
        {
            auto solidF = [&](int x, int y, int z) { return f(x, y, z) == GRASS; };
            auto smoothF = [&](int x, int y, int z) { return f(x, y, z) == GRASS; };
            auto waterF = [&](int x, int y, int z) { return f(x, y, z) == BLOCK_WATER; };
            float edge = 0, inland = 0, edgeNoWater = 0;
            const bool a1 = smooth::groundHeight(solidF, smoothF, 99.5f, 40.5f, 60.5f, edge, nullptr, 3, waterF);
            const bool a2 = smooth::groundHeight(solidF, smoothF, 95.5f, 40.5f, 60.5f, inland, nullptr, 3, waterF);
            smooth::groundHeight(solidF, smoothF, 99.5f, 40.5f, 60.5f, edgeNoWater);
            std::printf("    the shore's column: %.2f (held in, as before: %.2f); four voxels in: %.2f\n", edge, edgeNoWater, inland);
            check(a1 && a2 && edge < 40.0f - 0.12f && inland > 39.9f, "  the skin on the water's edge dips under the water's top, inland it stays at the grass's top");
            // and the mesh says the same: some skin vertex in the edge column under the water's rest
            int under = 0;
            for (const SmoothVertex& v : a.smooth.verts) {
                const glm::vec3 p = smooth::position(v);
                if (p.x > 99.0f && p.x < 100.0f && p.z > 35 && p.z < 85 && p.y < 39.88f && p.y > 38.0f) under++;
            }
            check(under > 10, "  the mesh too (" + std::to_string(under) + " vertices in the edge column under the water's rest)");
        }
    }

    std::printf("a river stepping down a level (Settings > Water: Waves)\n");
    {
        // an upper pool (top 40) beside a lower one (top 39), meeting at x = 60
        auto f = [&](int x, int y, int z) -> uint16_t {
            const bool across = z >= 30 && z < 90;
            if (across && x >= 20 && x < 60 && y >= 34 && y < 40) return BLOCK_WATER;
            if (across && x >= 60 && x < 100 && y >= 34 && y < 39) return BLOCK_WATER;
            if (across && x >= 60 && x < 100 && y == 39) return BLOCK_AIR;
            return y < 40 ? GRASS : BLOCK_AIR;
        };
        auto waveT = std::make_shared<BlockRenderTable>(*smoothT); waveT->waterWaves = true;
        ChunkMeshData m = meshAt(0, 0, 0, f, waveT);
        std::map<std::pair<int, int>, std::vector<float>> h;          // (x, z) -> the heights the corners there are drawn at
        const uint32_t w0 = (uint32_t)m.vertices.size() - m.waterCount;
        for (uint32_t i = w0; i < m.vertices.size(); i++) {
            const ChunkVertex& v = m.vertices[i];
            if (v.pad1 & 1) continue;                                   // (the shore's overlap)
            h[{ v.x, v.z }].push_back((float)v.y + (float)(((v.pad1 >> 1) & 31) - 12) / 12.0f);
        }
        int seam = 0, agree = 0; float lo = 99, hi = -99;
        for (auto& [k, hs] : h) {
            if (k.first != 60 || k.second <= 30 || k.second >= 90) continue;
            seam++;
            bool same = true;
            for (float y : hs) { same = same && std::fabs(y - hs[0]) < 1e-4f; lo = std::min(lo, y); hi = std::max(hi, y); }
            if (same && hs.size() >= 2) agree++;
        }
        check(seam > 20 && agree == seam && lo > 39.4f && hi < 39.6f, "the two tops meet halfway along the step, the same height from both (" + std::to_string(agree) + " of " + std::to_string(seam) + ", " + f1(lo) + " to " + f1(hi) + ")");
        int sides = 0;
        for (uint32_t i = 0; i < w0; i++) {
            const ChunkVertex& v = m.vertices[i];
            if (((v.face & 15) == FACE_EAST || (v.face & 15) == FACE_WEST) && v.x == 60 && v.y >= 39 && v.z > 30 && v.z < 90) sides++;
        }
        check(sides == 0, "  no wall of water at the step: the slope covers it (" + std::to_string(sides) + " side corners)");
    }

    std::printf("a waterfall: water over a 6-voxel drop (Settings > Waterfalls: its spray)\n");
    {
        // a pool with its top at 46 (x 20..60) over a lower one with its top at 40 (x 60..100)
        auto f = [&](int x, int y, int z) -> uint16_t {
            const bool across = z >= 30 && z < 50;
            if (across && x >= 20 && x < 60 && y >= 40 && y < 46) return BLOCK_WATER;
            if (across && x >= 20 && x < 60 && y < 46) return GRASS;
            if (across && x >= 60 && x < 100 && y >= 34 && y < 40) return BLOCK_WATER;
            if (x < 60 && y < 46) return GRASS;
            return y < 40 ? GRASS : BLOCK_AIR;
        };
        auto waveT = std::make_shared<BlockRenderTable>(*smoothT); waveT->waterWaves = true;
        ChunkMeshData m = meshAt(0, 0, 0, f, waveT);
        int right = 0, wrong = 0;
        for (const glm::vec4& p : m.falls) {
            if (p.x > 60.0f && p.x < 61.0f && p.z > 30.0f && p.z < 50.0f && p.y == 40.0f && p.w == 6.0f) right++; else wrong++;
        }
        check(right == 10 && wrong == 0, "the fall's foot found every other voxel along its lip, where it lands, 6 down (" + std::to_string(right) + " right, " + std::to_string(wrong) + " not)");
        // a step of one level: no fall (the slope covers it)
        auto g = [&](int x, int y, int z) -> uint16_t {
            const bool across = z >= 30 && z < 90;
            if (across && x >= 20 && x < 60 && y >= 34 && y < 40) return BLOCK_WATER;
            if (across && x >= 60 && x < 100 && y >= 34 && y < 39) return BLOCK_WATER;
            if (across && x >= 60 && x < 100 && y == 39) return BLOCK_AIR;
            return y < 40 ? GRASS : BLOCK_AIR;
        };
        check(meshAt(0, 0, 0, g, waveT).falls.empty(), "  a river stepping down one level: no fall");
    }

    std::printf("water beside a shore a level lower (Settings > Water: Waves)\n");
    {
        // a pool with its top at 40 (x 20..60) beside grass whose top is 39 (x >= 60): no wall of water, a slope down
        auto f = [&](int x, int y, int z) -> uint16_t {
            const bool across = z >= 30 && z < 90;
            if (across && x >= 20 && x < 60 && y >= 34 && y < 40) return BLOCK_WATER;
            if (x >= 60) return y < 39 ? GRASS : BLOCK_AIR;
            return y < 40 ? GRASS : BLOCK_AIR;
        };
        auto waveT = std::make_shared<BlockRenderTable>(*smoothT); waveT->waterWaves = true;
        ChunkMeshData m = meshAt(0, 0, 0, f, waveT);
        const uint32_t w0 = (uint32_t)m.vertices.size() - m.waterCount;
        int sides = 0, lowered = 0, edge = 0;
        for (uint32_t i = 0; i < w0; i++) {
            const ChunkVertex& v = m.vertices[i];
            if (((v.face & 15) == FACE_EAST) && v.x == 60 && v.y >= 39 && v.z > 30 && v.z < 90) sides++;
        }
        for (uint32_t i = w0; i < m.vertices.size(); i++) {
            const ChunkVertex& v = m.vertices[i];
            if (v.x != 60 || v.z <= 30 || v.z >= 90 || v.y != 40) continue;
            edge++;
            if (((v.pad1 >> 1) & 31) < 12) lowered++;
        }
        check(sides == 0, "the water's edge stands as no wall over the lower shore (" + std::to_string(sides) + " side corners)");
        check(edge > 20 && lowered == edge, "  its corners there come down toward the shore (" + std::to_string(lowered) + " of " + std::to_string(edge) + ")");
    }

    std::printf("painted skies through the day (render/SkyBox.h)\n");
    {
        auto at = [](float t) { return skybox::weights(SkyState::at(t).sunDir); };
        const glm::vec3 noon = at(0.5f), dawn = at(0.27f), midnight = at(0.0f), dusk = at(0.74f);
        auto sum1 = [](glm::vec3 w) { return std::fabs(w.x + w.y + w.z - 1.0f) < 1e-4f; };
        std::printf("    night / morning / day: noon %.2f %.2f %.2f, dawn %.2f %.2f %.2f, dusk %.2f %.2f %.2f, midnight %.2f %.2f %.2f\n",
                    noon.x, noon.y, noon.z, dawn.x, dawn.y, dawn.z, dusk.x, dusk.y, dusk.z, midnight.x, midnight.y, midnight.z);
        check(noon.z > 0.95f && midnight.x > 0.95f && dawn.y > 0.5f && dusk.y > 0.5f, "noon the day sky, midnight the night one, dawn and dusk the morning one");
        bool smoothDay = true, all1 = true; glm::vec3 last = at(0.0f);
        for (int i = 1; i <= 480; i++) {
            const glm::vec3 w = at(i / 480.0f);
            all1 = all1 && sum1(w);
            smoothDay = smoothDay && glm::length(w - last) < 0.15f;        // (a step: 2.5 s of a 20-minute day; dawn fades over ~40 s)
            last = w;
        }
        check(all1 && smoothDay, "  they always add up to the whole sky, and change gently (no jumps over a day)");
    }

    std::printf("leaf cards (Settings > Leaves: Cards; render/LeafCards.h)\n");
    {
        // a ball of leaves on a trunk, radius 7, centre (60, 60, 60)
        const uint16_t LEAF = gRegistry.getIDByName("leaves"), LOG = gRegistry.getIDByName("log_y");
        check(gRegistry.get(LEAF).leafCard == 0, "leaves have a card (blocks.toml leaf_card = \"broad\")");
        auto f = [&](int x, int y, int z) -> uint16_t {
            const glm::vec3 d = glm::vec3((float)x, (float)y, (float)z) + 0.5f - glm::vec3(60.0f);
            if (glm::length(d) < 7.0f) return LEAF;
            if (x == 60 && z == 60 && y < 60 && y >= 40) return LOG;
            return y < 40 ? GRASS : BLOCK_AIR;
        };
        auto cardsT = std::make_shared<BlockRenderTable>(*BlockRenderTable::build(gRegistry, packs, true, true, false, true));
        ChunkMeshData m = meshAt(0, 0, 0, f, cardsT), again = meshAt(0, 0, 0, f, cardsT), off = meshAt(0, 0, 0, f, smoothT);
        int surface = 0;
        for (int x = 50; x < 70; x++) for (int y = 50; y < 70; y++) for (int z = 50; z < 70; z++)
            if (f(x, y, z) == LEAF && (f(x + 1, y, z) == BLOCK_AIR || f(x - 1, y, z) == BLOCK_AIR || f(x, y + 1, z) == BLOCK_AIR ||
                                      f(x, y - 1, z) == BLOCK_AIR || f(x, y, z + 1) == BLOCK_AIR || f(x, y, z - 1) == BLOCK_AIR)) surface++;
        const int cards = (int)m.cards.size() / 6;
        check(cards > surface / 5 && cards < surface / 2, "a crown gets cards over its outside (" + std::to_string(cards) + " for " + std::to_string(surface) + " outside voxels)");
        int out = 0;
        for (size_t i = 0; i < m.cards.size(); i += 6) {
            glm::vec3 c(0.0f);
            for (int k = 0; k < 6; k++) c += leafcards::position(m.cards[i + k]);
            c /= 6.0f;
            const glm::vec3 n(m.cards[i].nx, m.cards[i].ny, m.cards[i].nz);
            if (glm::dot(n, c - glm::vec3(60.0f)) > 0.0f) out++;
        }
        check(out >= cards * 95 / 100, "  their light points out of the crown, a ball (" + std::to_string(out) + " of " + std::to_string(cards) + ")");
        check(m.cards.size() == again.cards.size() && std::memcmp(m.cards.data(), again.cards.data(), m.cards.size() * sizeof(leafcards::Vertex)) == 0,
              "  the same cards every time (placed by a hash of the voxel)");
        int core = 0;
        for (uint32_t i = m.opaqueCount; i < (uint32_t)m.vertices.size() - m.paneCount - m.waterCount; i++) if (m.vertices[i].pad0 & 64) core++;
        check(core > 0, "  the leaf cubes under them are marked as the crown's core");
        {   // the cut-out range in three: other leaves, plants, then the leaf cubes under cards (skipped near; ChunkMesh::drawCutout)
            const uint32_t cutEnd = (uint32_t)m.vertices.size() - m.paneCount - m.waterCount, carded0 = cutEnd - m.cardLeafCount;
            bool ok = m.cardLeafCount > 0;
            for (uint32_t i = m.opaqueCount; i < cutEnd; i++) if (((m.vertices[i].pad0 & 64) != 0) != (i >= carded0)) ok = false;
            check(ok && (int)m.cardLeafCount == core, "  the leaf cubes under cards are the cut-outs' last range, all of them (" + std::to_string(m.cardLeafCount / 6) + " quads)");
        }
        {   // the cards in a shuffled order in each group: half of a group is spread over the whole crown (Settings > Card density)
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (int g = 0; g < 6; g++) {
                const uint32_t n = (m.cardStart[g + 1] - m.cardStart[g]) / 6;
                for (uint32_t i = 0; i < n / 2; i++) { const glm::vec3 p = leafcards::position(m.cards[m.cardStart[g] + i * 6]); lo = glm::min(lo, p); hi = glm::max(hi, p); }
            }
            check(hi.y - lo.y > 9.0f && hi.x - lo.x > 9.0f, "  half the cards still reach round the whole crown (a thinning, not a cut)");
        }
        check(off.cards.empty(), "  Leaves: Plain or Soft: no cards");

        // the crown's soft middle (render/CrownMesher.h)
        const crown::Mesh& k = m.crown;
        int inside = 0, outN = 0, outW = 0;
        float far = 0.0f;
        for (const crown::Vertex& v : k.verts) {
            const glm::vec3 p = crown::position(v), d = p - glm::vec3(60.0f);
            far = std::max(far, glm::length(d));
            if (glm::length(d) < 6.6f) inside++;
            if (glm::dot(glm::vec3(v.nx, v.ny, v.nz), d) > 0.0f) outN++;
        }
        const int tris = (int)k.idx.size() / 3;
        for (size_t i = 0; i + 2 < k.idx.size(); i += 3) {
            const glm::vec3 a = crown::position(k.verts[k.idx[i]]), b = crown::position(k.verts[k.idx[i + 1]]), c = crown::position(k.verts[k.idx[i + 2]]);
            if (glm::dot(glm::cross(b - a, c - a), (a + b + c) / 3.0f - glm::vec3(60.0f)) > 0.0f) outW++;
        }
        std::printf("    the crown's blob: %d vertices, %d triangles, out to %.2f of the leaves' 7\n", (int)k.verts.size(), tris, far);
        check(tris > 100 && inside == (int)k.verts.size(), "  a blob inside it, pulled in from the leaves' edge (all within 6.6 of the middle)");
        check(outN >= (int)k.verts.size() * 98 / 100 && outW >= tris * 98 / 100, "  facing out: its normals and its triangles' winding (" + std::to_string(outW) + " of " + std::to_string(tris) + ")");
        {   // Settings > Crown blobs: Coarse: the skin on every other voxel: a quarter or so of the triangles, the same ball
            auto coarseT = std::make_shared<BlockRenderTable>(*BlockRenderTable::build(gRegistry, packs, true, true, false, true, 2));
            ChunkMeshData c = meshAt(0, 0, 0, f, coarseT);
            float cf = 0.0f, cn = 1e9f;
            for (const crown::Vertex& v : c.crown.verts) { const float r = glm::length(crown::position(v) - glm::vec3(60.0f)); cf = std::max(cf, r); cn = std::min(cn, r); }
            std::printf("    coarse: %d triangles (fine %d), from %.2f to %.2f out\n", (int)c.crown.idx.size() / 3, (int)k.idx.size() / 3, cn, cf);
            check(!c.crown.idx.empty() && c.crown.idx.size() * 5 < k.idx.size() * 2 && cf < 7.0f && cn > 3.0f,
                  "  a coarse blob: under half the triangles, still a ball inside the leaves");
            std::map<std::array<int, 6>, int> ce;
            for (size_t i = 0; i + 2 < c.crown.idx.size(); i += 3) for (int e = 0; e < 3; e++) {
                glm::ivec3 p = glm::ivec3(glm::round(crown::position(c.crown.verts[c.crown.idx[i + e]]) * 128.0f));
                glm::ivec3 q = glm::ivec3(glm::round(crown::position(c.crown.verts[c.crown.idx[i + (e + 1) % 3]]) * 128.0f));
                if (q.x < p.x || (q.x == p.x && (q.y < p.y || (q.y == p.y && q.z < p.z)))) std::swap(p, q);
                ce[{ p.x, p.y, p.z, q.x, q.y, q.z }]++;
            }
            int open = 0; for (const auto& kv : ce) if (kv.second != 2) open++;
            check(open == 0, "  closed (every edge in two triangles)");
        }
        // a crown two voxels thin: cards only, no blob
        auto thin = [&](int x, int y, int z) -> uint16_t {
            if (y >= 60 && y < 62 && x >= 40 && x < 80 && z >= 40 && z < 80) return LEAF;
            return y < 40 ? GRASS : BLOCK_AIR;
        };
        ChunkMeshData t = meshAt(0, 0, 0, thin, cardsT);
        check(!t.cards.empty() && t.crown.idx.empty(), "  a crown two voxels thin: cards, no blob");
        // the cards in groups by their way out; a camera east of the section skips the west-facing ones
        int grouped = 0;
        for (int g = 0; g < leafcards::GROUPS; g++) {
            for (uint32_t i = m.cardStart[g]; i < m.cardStart[g + 1]; i += 6)
                if (leafcards::groupOf(glm::normalize(glm::vec3(m.cards[i].nx, m.cards[i].ny, m.cards[i].nz))) == g) grouped++;
        }
        check(m.cardStart[leafcards::GROUPS] == m.cards.size() && grouped == (int)m.cards.size() / 6,
              "  the cards come in groups by which way they face (" + std::to_string(m.cardStart[6] / 6) + " of " + std::to_string(m.cards.size() / 6) + " in the six ways)");
        // a crown across a section's edge: the two sections' blobs meet (every edge of the pair's triangles used twice)
        auto seam = [&](int x, int y, int z) -> uint16_t {
            const glm::vec3 d = glm::vec3((float)x, (float)y, (float)z) + 0.5f - glm::vec3(128.0f, 60.0f, 60.0f);
            if (glm::length(d) < 7.0f) return LEAF;
            return y < 40 ? GRASS : BLOCK_AIR;
        };
        ChunkMeshData sa = meshAt(0, 0, 0, seam, cardsT), sb = meshAt(1, 0, 0, seam, cardsT);
        std::map<std::array<int, 6>, int> edges;
        auto key = [](glm::vec3 p) { return glm::ivec3(glm::round(p * 128.0f)); };
        auto addEdges = [&](const crown::Mesh& mm, float shift) {
            for (size_t i = 0; i + 2 < mm.idx.size(); i += 3)
                for (int e = 0; e < 3; e++) {
                    glm::ivec3 p = key(crown::position(mm.verts[mm.idx[i + e]]) + glm::vec3(shift, 0, 0));
                    glm::ivec3 q = key(crown::position(mm.verts[mm.idx[i + (e + 1) % 3]]) + glm::vec3(shift, 0, 0));
                    if (std::tie(p.x, p.y, p.z) > std::tie(q.x, q.y, q.z)) std::swap(p, q);
                    edges[{ p.x, p.y, p.z, q.x, q.y, q.z }]++;
                }
        };
        addEdges(sa.crown, 0.0f); addEdges(sb.crown, 128.0f);
        int open = 0;
        for (auto& [e, c] : edges) if (c != 2) open++;
        check(!sa.crown.idx.empty() && !sb.crown.idx.empty() && open == 0, "  a crown across a section's edge: one closed blob from the two (" + std::to_string(open) + " open edges)");
        {   // and coarse
            auto coarseT = std::make_shared<BlockRenderTable>(*BlockRenderTable::build(gRegistry, packs, true, true, false, true, 2));
            ChunkMeshData ca = meshAt(0, 0, 0, seam, coarseT), cb = meshAt(1, 0, 0, seam, coarseT);
            edges.clear();
            addEdges(ca.crown, 0.0f); addEdges(cb.crown, 128.0f);
            int co = 0;
            for (auto& [e, c] : edges) if (c != 2) co++;
            check(!ca.crown.idx.empty() && !cb.crown.idx.empty() && co == 0, "  coarse, across a section's edge: closed too (" + std::to_string(co) + " open edges)");
        }
    }

    std::printf("graphics presets (Settings > Graphics)\n");
    {
        GameSettings g;
        check(g.graphics == 1 && g.matchesGraphics(1) && g.shadowStyle == 0, "the default is Recommended: the baked light, no real-time shadows");
        g.applyGraphics(2);
        check(g.graphics == 2 && g.matchesGraphics(2) && g.shadowStyle == 2 && !g.matchesGraphics(1), "Real-time light: the sun's shadow maps on");
        g.applyGraphics(0);
        check(g.shadowStyle == 0 && g.leafStyle != 2 && g.glowStyle == 0 && g.farTrees == 1, "CPU (low): no shadows, no leaf cards, no glow, the far trees' blobs");
        g.applyGraphics(1);
        g.cardReach = 1;
        check(!g.matchesGraphics(1), "a row changed by hand no longer matches the preset (the screen calls it Custom)");
        GameSettings r; r.applyGraphics(2); r.resetToDefaults();
        check(r.graphics == 1 && r.matchesGraphics(1), "reset to defaults: Recommended again");
    }

    std::printf("grass blades (Settings > Grass; render/GrassField.h)\n");
    {
        GameSettings g;
        g.applyGraphics(0); const int cpu = g.grassStyle;
        g.applyGraphics(1); const int rec = g.grassStyle;
        g.applyGraphics(2); const int rt = g.grassStyle;
        check(cpu == 0 && rec == 1 && rt == 1, "presets: CPU (low) none, Recommended and Real-time light short");
        // a field over grass at y 40 (top 41), with short grass at x 2, a flower (colour 1) at x 3, tall grass at x 4,
        // leaves over x 5, water at x 7, a path at x 9
        auto kind = [](int x, int y, int z) -> int {
            (void)z;
            if (x == 5 && y >= 50 && y < 54) return 5;
            if (x == 7 && y <= 40) return y == 40 ? 3 : 2;
            if (y < 40) return 2;
            if (y == 40) return x == 9 ? 2 : 1;
            if (x == 2 && y == 41) return 4;
            if (x == 3 && y == 41) return 8 + 1;
            if (x == 4 && y == 41) return 6;
            return 0;
        };
        auto field = std::make_unique<GrassField>();
        field->update(glm::vec3(0.5f, 44.0f, 0.5f), kind);
        auto col = [&](int x) { return field->at(x, 0); };
        check(col(0).top == 41.0f && col(0).flags == 1.0f, "grass with air over it: blades, rooted on the block's top");
        check(col(2).flags == 1.0f + 4.0f * 1.0f + 256.0f, "  under short grass: blades, and the plant kind (drawn by the blades near)");
        check(col(4).flags == 1.0f + 4.0f * 2.0f + 256.0f, "  under tall grass: its own kind");
        check(col(3).flags == 1.0f + 4.0f * (3.0f + 1.0f) + 256.0f && col(3).top == 41.0f, "  under a flower: its colour in the kind");
        check(col(5).flags == 3.0f && col(5).top == 41.0f, "  shaded under leaves");
        check(col(7).flags == 0.0f, "  none under water");
        check(col(9).flags == 0.0f && col(9).top == 41.0f, "  none on a path (its height kept, for the blades beside it)");
        // the cards' coarser map: a cell every 3 voxels, the column in its middle read
        {
            GrassField far(2, 176);
            far.update(glm::vec3(0.5f, 44.0f, 0.5f), kind);
            check(far.centre == glm::ivec2(0, 0) && far.at(0, 0).flags == 1.0f && far.at(1, 0).top == 41.0f
                  && far.at(1, 0).wx == 1.0f && far.at(1, 0).flags == 1.0f + 4.0f * (3.0f + 1.0f) + 256.0f && far.at(2, 0).top == 41.0f,
                  "  the coarser maps: a cell every 2 voxels, its middle column read (cell 1: x 3, the flower; cell 2: x 5, leaves)");
            int readCells = 0;
            for (const auto& cc : far.cols) readCells += cc.wx != 1e9f;
            check(readCells <= far.budget + far.size * far.refreshRows && readCells > 0,
                  "  a big map reads a budget of cells a frame, the rows nearest first (" + std::to_string(readCells) + ")");
            check(far.at(0, 0).wx == 0.0f && far.at(0, 80).wx != 0.0f, "  (the camera's row read, a far one not yet)");
            // cell 1 (x 2-3): its middle column (x 3) the flower; the short grass at x 2 is in the same cell.
            // Cell 2 (x 4-5): its middle column x 5 under leaves, the tall grass at x 4 found beside it
            check(far.at(2, 0).flags == 3.0f + 4.0f * 2.0f + 256.0f, "  a coarse cell keeps a plant on any of its columns (x 4's tall grass in cell 2)");
        }
        {
            auto tall3 = [&](int x, int y, int z) -> int { if (x == 4 && y >= 41 && y <= 43) return 6; return kind(x, y, z); };
            GrassField f3;
            f3.update(glm::vec3(0.5f, 44.0f, 0.5f), tall3);
            check(f3.at(4, 0).flags == 1.0f + 4.0f * 2.0f + 256.0f * 3.0f, "  a placed plant's height: its stack (3 voxels of tall grass)");
        }
        // moving a voxel east reads only the new column's row of the square (plus the rows refreshed each frame)
        int reads = 0;
        auto counting = [&](int x, int y, int z) { reads++; return kind(x, y, z); };
        field->update(glm::vec3(1.5f, 44.0f, 0.5f), counting);
        const int perColumn = GrassField::SCAN_UP + 1;          // (scanned down from SCAN_UP above to the grass)
        check(reads <= (GrassField::N + GrassField::REFRESH_ROWS * GrassField::N) * (perColumn + 4) && reads > 0,
              "  stepping a voxel reads only the columns coming in, and a few rows (" + std::to_string(reads) + " voxels)");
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
        // (a guard against big slowdowns, not a budget: it varies with the machine and its load)
        check(dms + sms < 100.0, "a hilly section's skin in under 100 ms (" + f1((float)(dms + sms)) + ")");
    }
    // ── The quicker mesher builds the very same meshes (2026-12-04) ──
    // Running sums for the smooth ground and skipping buried sections: every
    // section of real columns (the valley, the slice), meshed both ways, the
    // same bytes; and how much quicker
    {
        auto same = [](const auto& a, const auto& b) {
            return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(a[0])) == 0);
        };
        auto table = std::shared_ptr<const BlockRenderTable>(BlockRenderTable::build(gRegistry, packs, true, true, false, true));
        int sections = 0, differ = 0, buried = 0, columns = 0, lightDiffer = 0;
        double quick = 0, plain = 0, lightQuick = 0, lightPlain = 0;
        // (and with round trunks: the real trees' tubes, none twisted)
        auto roundTable = BlockRenderTable::build(gRegistry, packs, true, true, false, true, 1, true);
        int barkTris = 0, twistedTris = 0; double roundMs = 0;
        auto lights = light::LightTable::build(gRegistry);
        struct Where { WorldType t; glm::ivec2 c; };
        for (const Where& w : { Where{ WorldType::Valley, { 40, 60 } }, Where{ WorldType::Valley, { 50, 50 } }, Where{ WorldType::Slice, { 22, 105 } },
                                Where{ WorldType::Slice, { 60, 90 } } }) {
            auto gen = makeGenerator(w.t, 7, worldSizeFor(w.t, 0));
            std::array<std::array<std::array<std::shared_ptr<const RleData>, SECTIONS>, 3>, 3> snap;
            for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
                ChunkPtr ch = gen->generateChunk(w.c.x + dx, w.c.y + dz);
                for (int sy = 0; sy < SECTIONS; sy++) snap[(size_t)(dz + 1)][(size_t)(dx + 1)][(size_t)sy] = ch->snapshot(sy);
            }
            {   // the light: baked only as high as anything is built, the same as every layer
                light::Snap9 nine{};
                for (int dz = 0; dz < 3; dz++) for (int dx = 0; dx < 3; dx++) nine[(size_t)dz][(size_t)dx] = &snap[(size_t)dz][(size_t)dx];
                light::ColumnLight la, lb;
                auto t0 = std::chrono::steady_clock::now();
                light::Baker::bake(nine, *lights, w.c.x, w.c.y, la);
                lightQuick += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                light::Baker::fullHeight = true;
                t0 = std::chrono::steady_clock::now();
                light::Baker::bake(nine, *lights, w.c.x, w.c.y, lb);
                lightPlain += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                light::Baker::fullHeight = false;
                bool same1 = la.topY == lb.topY && la.topId == lb.topId && same(la.canopy, lb.canopy) && la.emitters.size() == lb.emitters.size();
                for (int sy = 0; sy < SECTIONS; sy++) {
                    const auto &A = la.sections[(size_t)sy], &B = lb.sections[(size_t)sy];
                    same1 = same1 && A.uniform == B.uniform && A.value == B.value && same(A.cells, B.cells) && same(A.tint, B.tint);
                }
                lightDiffer += !same1;
                columns++;
            }
            for (int sy = 0; sy < SECTIONS; sy++) {
                MeshInput in;
                in.center = snap[1][1][(size_t)sy]; in.west = snap[1][0][(size_t)sy]; in.east = snap[1][2][(size_t)sy];
                in.south = snap[0][1][(size_t)sy]; in.north = snap[2][1][(size_t)sy];
                in.above = sy + 1 < SECTIONS ? snap[1][1][(size_t)sy + 1] : nullptr; in.below = sy > 0 ? snap[1][1][(size_t)sy - 1] : nullptr;
                in.bottomOfWorld = sy == 0; in.table = table; in.origin = glm::ivec3(w.c.x * VOXEL_DIM, sy * VOXEL_DIM, w.c.y * VOXEL_DIM);
                auto around = std::make_shared<smooth::Around>();
                for (int dy = -1; dy <= 1; dy++) {
                    const int y = sy + dy;
                    if (y < 0 || y >= SECTIONS) continue;
                    for (int dx = 0; dx < 3; dx++) for (int dz = 0; dz < 3; dz++) (*around)[(size_t)((dy + 1) * 9 + dx * 3 + dz)] = snap[(size_t)dz][(size_t)dx][(size_t)y];
                }
                in.around = around;
                ChunkMeshData a, b;
                auto t0 = std::chrono::steady_clock::now();
                ChunkMesher::build(in, a);
                quick += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                ChunkMesher::skipBuried = false; ChunkMesher::plainSweep = true; smooth::Mesher::plainSums = true;
                t0 = std::chrono::steady_clock::now();
                ChunkMesher::build(in, b);
                plain += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                ChunkMesher::skipBuried = true; ChunkMesher::plainSweep = false; smooth::Mesher::plainSums = false;
                if (in.center && ChunkMesher::buried(in)) buried++;
                sections++;
                {
                    MeshInput rin = in; rin.table = roundTable;
                    ChunkMeshData c;
                    t0 = std::chrono::steady_clock::now();
                    ChunkMesher::build(rin, c);
                    roundMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                    for (size_t i = 0; i + 2 < c.smooth.idx.size(); i += 3) {
                        const SmoothVertex* v[3] = { &c.smooth.verts[c.smooth.idx[i]], &c.smooth.verts[c.smooth.idx[i + 1]], &c.smooth.verts[c.smooth.idx[i + 2]] };
                        bool bark = false;
                        for (int k = 0; k < 8; k++) bark = bark || (v[0]->w[k] == 255 && c.smooth.slotBlock[k] && roundTable->get(c.smooth.slotBlock[k]).tube);
                        if (!bark) continue;
                        barkTris++;
                        auto nrm = [](const SmoothVertex* q) { return glm::normalize(glm::vec3(q->nx, q->ny, q->nz)); };
                        for (int e = 0; e < 3; e++) if (glm::dot(nrm(v[e]), nrm(v[(e + 1) % 3])) < -0.1f) { twistedTris++; break; }
                    }
                }
                if (!(same(a.vertices, b.vertices) && same(a.smooth.verts, b.smooth.verts) && same(a.smooth.idx, b.smooth.idx) &&
                      same(a.cards, b.cards) && same(a.crown.verts, b.crown.verts) && same(a.crown.idx, b.crown.idx) && a.opaqueCount == b.opaqueCount &&
                      a.waterCount == b.waterCount && a.plantCount == b.plantCount)) differ++;
            }
        }
        check(differ == 0, "the quicker mesher makes the same meshes, byte for byte (" + std::to_string(sections) + " sections, " +
              std::to_string(buried) + " of them buried, " + std::to_string(differ) + " differ)");
        check(buried > 0 && quick < plain, "  and quicker: " + f1((float)quick) + " ms against " + f1((float)plain) + " ms");
        check(lightDiffer == 0, "the light baked only as high as anything is built is the same (" + std::to_string(columns) + " columns, " +
              std::to_string(lightDiffer) + " differ)");
        check(lightQuick < lightPlain, "  and quicker: " + f1((float)lightQuick) + " ms against " + f1((float)lightPlain) + " ms");
        check(barkTris > 1000 && twistedTris == 0, "the real trees' round trunks: " + std::to_string(barkTris) + " bark triangles, " +
              std::to_string(twistedTris) + " in a twisted piece (" + f1((float)(roundMs / sections)) + " ms a section with them, " +
              f1((float)(quick / sections)) + " without)");
    }

    // Round trunks (Settings > Trunks: Round, render/TubeMesher.h): a tree's
    // logs drawn as tubes in the smooth mesh, no cube faces; a tree across a
    // section border drawn once; nothing far from a log; off, the old cubes
    std::printf("round trunks\n");
    {
        const uint16_t LOG = gRegistry.getIDByName("log_y"), LOGX = gRegistry.getIDByName("log_x"), LEAF = gRegistry.getIDByName("maple_leaves");
        auto roundT = BlockRenderTable::build(gRegistry, packs, true, true, false, false, 1, true);
        auto cubesT = BlockRenderTable::build(gRegistry, packs, true, true);
        check(roundT->anyTube && roundT->get(LOG).tube && !roundT->get(LOG).opaque && !cubesT->anyTube && cubesT->get(LOG).opaque,
              "logs are tubes with the setting, cubes without");
        // a tree at (tx, tz): a 2 x 2 trunk 40..55 stepping one over at 48, a branch out along x at 51,
        // leaves on top; and a log wall with no leaves (something built) at x 20..30, z 20
        auto tree = [&](int tx, int tz) {
            return [=](int x, int y, int z) -> uint16_t {
                if (y < 40) return y < 37 ? STONE : y < 39 ? DIRT : GRASS;
                if (y <= 45 && z == 20 && x >= 20 && x <= 30) return LOG;
                if (y >= 56 && y <= 58 && std::abs(x - tx - 2) <= 2 && std::abs(z - tz) <= 2) return LEAF;
                const int ox = y >= 48 ? 1 : 0;
                if (y <= 55 && x >= tx + ox && x <= tx + ox + 1 && z >= tz && z <= tz + 1) return LOG;
                if (y == 51 && z == tz && x >= tx + ox + 2 && x <= tx + ox + 7) return LOGX;
                if (y == 52 && z == tz && x == tx + ox + 8) return LOGX;
                return BLOCK_AIR;
            };
        };
        auto logFaces = [&](const ChunkMeshData& m, const BlockRenderTable&) {
            // (cube vertices up among the logs, over the ground; the tiles are all alike here)
            int n = 0;
            for (const ChunkVertex& v : m.vertices) n += (v.y > 40 && v.y < 56 && v.x >= 60 && v.x <= 70 && v.z >= 60 && v.z <= 62) ? 1 : 0;
            return n;
        };
        auto barkTris = [&](const ChunkMeshData& m) {
            int n = 0;
            for (size_t i = 0; i + 2 < m.smooth.idx.size(); i += 3) {
                const SmoothVertex& v = m.smooth.verts[m.smooth.idx[i]];
                for (int k = 0; k < 8; k++) if (v.w[k] == 255 && (m.smooth.slotBlock[k] == LOG || m.smooth.slotBlock[k] == LOGX)) { n++; break; }
            }
            return n;
        };
        auto mid = tree(60, 60);
        ChunkMeshData r = meshAt(0, 0, 0, mid, roundT), c = meshAt(0, 0, 0, mid, cubesT);
        const int tris = barkTris(r);
        check(tris > 100 && barkTris(c) == 0, "the tree's bark is in the smooth mesh (" + std::to_string(tris) + " triangles), none with cubes");
        check(logFaces(r, *roundT) == 0 && logFaces(c, *cubesT) > 0, "  and no log cube faces drawn (" + std::to_string(logFaces(c, *cubesT) / 6) + " with cubes)");
        int wall = 0;
        for (const ChunkVertex& v : r.vertices) wall += (v.y > 40 && v.y <= 46 && v.x >= 20 && v.x <= 31 && v.z >= 20 && v.z <= 21) ? 1 : 0;
        check(wall > 0, "  a log wall with no leaves (something built) stays cubes");
        // every bark vertex near a log voxel
        float worst = 0.0f;
        for (size_t i = 0; i < r.smooth.idx.size(); i++) {
            const SmoothVertex& v = r.smooth.verts[r.smooth.idx[i]];
            bool bark = false;
            for (int k = 0; k < 8; k++) bark = bark || (v.w[k] == 255 && (r.smooth.slotBlock[k] == LOG || r.smooth.slotBlock[k] == LOGX));
            if (!bark) continue;
            const glm::vec3 p = smooth::position(v);
            float best = 1e9f;
            for (int y = 38; y <= 57; y++) for (int x = 15; x <= 75; x++) for (int z = 15; z <= 65; z++) {
                const uint16_t id = mid(x, y, z);
                if (id == LOG || id == LOGX) best = std::min(best, glm::length(p - (glm::vec3(x, y, z) + 0.5f)));
            }
            worst = std::max(worst, best);
        }
        check(worst < 1.9f, "  every bark vertex near a log (furthest " + f1(worst) + " voxels from one)");
        // no piece twisted: a triangle's corners face round about the same way
        // (a twisted piece joins one side of a trunk to the other: crossed shading)
        auto twisted = [&](const ChunkMeshData& m) {
            int bad = 0;
            for (size_t i = 0; i + 2 < m.smooth.idx.size(); i += 3) {
                const SmoothVertex* v[3] = { &m.smooth.verts[m.smooth.idx[i]], &m.smooth.verts[m.smooth.idx[i + 1]], &m.smooth.verts[m.smooth.idx[i + 2]] };
                bool bark = false;
                for (int k = 0; k < 8; k++) bark = bark || (v[0]->w[k] == 255 && (m.smooth.slotBlock[k] == LOG || m.smooth.slotBlock[k] == LOGX));
                if (!bark) continue;
                auto nrm = [](const SmoothVertex* q) { return glm::normalize(glm::vec3(q->nx, q->ny, q->nz)); };
                for (int a = 0; a < 3; a++) if (glm::dot(nrm(v[a]), nrm(v[(a + 1) % 3])) < -0.1f) { bad++; break; }   // (facing apart: a tip's cone meets its ring at right angles)
            }
            return bad;
        };
        // a leaning trunk too: one over every three voxels up, both ways (its lean
        // crosses where a ring's start was picked differently before)
        auto lean = [&](int x, int y, int z) -> uint16_t {
            if (y < 40) return y < 37 ? STONE : y < 39 ? DIRT : GRASS;
            const int o = (y - 40) / 3;
            if (y <= 70 && x >= 60 + o && x <= 61 + o && z >= 60 + o / 2 && z <= 61 + o / 2) return LOG;
            if (y >= 71 && y <= 73 && std::abs(x - 70) <= 3 && std::abs(z - 65) <= 3) return LEAF;
            return BLOCK_AIR;
        };
        const ChunkMeshData leanM = meshAt(0, 0, 0, lean, roundT);
        check(twisted(r) == 0 && twisted(leanM) == 0 && barkTris(leanM) > 100,
              "  no piece twisted (" + std::to_string(twisted(r)) + " and " + std::to_string(twisted(leanM)) + " crossed triangles; a leaning trunk too)");
        // the same tree over the border between two sections: drawn once
        auto border = tree(VOXEL_DIM - 2, 60);    // (the trunk's lower half in section 0, its upper half and the branch in section 1)
        const int a0 = barkTris(meshAt(0, 0, 0, border, roundT)), a1 = barkTris(meshAt(1, 0, 0, border, roundT));
        check(a0 > 0 && a1 > 0 && a0 + a1 == tris, "a tree across a section border is drawn once, in two halves (" +
              std::to_string(a0) + " + " + std::to_string(a1) + " triangles, " + std::to_string(tris) + " whole)");
        // the ground runs on under the trunk (the skin isn't stopped by it)
        int under = 0;
        for (const SmoothVertex& v : r.smooth.verts) {
            const glm::vec3 p = smooth::position(v);
            if (v.ny > 100 && p.x > 60.0f && p.x < 62.0f && p.z > 60.0f && p.z < 62.0f && p.y > 38.5f && p.y < 41.0f) under++;
        }
        check(under > 0, "  the smooth ground runs on under the trunk");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
