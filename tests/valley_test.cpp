// Headless checks for Headwater Valley worlds (worldgen/ValleyChart.h,
// worldgen/ValleyGenerator.h): over several seeds the chart has mountains
// round a lower valley, a lake of about the size asked for, one river
// from the lake to the gate in the south whose level never rises, and
// several biomes; the generator's columns put water in the lake and the
// river, start you dry by the river, grow trees, and build chunks.
// Run from the repo root.
#include "TestWorld.h"
#include <fstream>
#include "worldgen/WorldType.h"
#include "world/Realm.h"
#include "world/ValleyPlan.h"
#include "world/StructureManager.h"
#include "render/BiomeColors.h"
#include "world/WorldSaveManager.h"
#include <filesystem>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <map>
#include <fstream>

using namespace testworld;

// The sites' shapes as the game hands them to ValleyGenerator::plan (GameSession)
static ValleyGenerator::ShapeOf siteShapes() {
    return [](const ValleyGenerator::Site& st) -> std::pair<uint16_t, const VoxelVolume*> {
        const uint16_t t = gStructures.find(ValleyGenerator::siteStructure(st));
        return { t, t ? &gStructures.shape(t, "", 0, 0) : nullptr };
    };
}

// a valley whose trees a test can ask about
struct TreeProbe : ValleyGenerator {
    using ValleyGenerator::ValleyGenerator;
    using ValleyGenerator::treeInCell;
    static constexpr int PINE = TREE_PINE;
};
// a seed's style, as a new world gets it (VALLEY_STYLE=northeast|canyon: that one instead)
static int styleOf(uint64_t seed) {
    if (const char* st = std::getenv("VALLEY_STYLE")) return valley::styleFromName(st);
    return valley::styleForSeed(seed);
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    // SLICE_MAP="seed file.ppm [step]": the Vertical Slice from above (every step-th column,
    // 16 by default): shaded relief, water blue, roads tan (for looking at the land)
    if (const char* mp = std::getenv("SLICE_MAP")) {
        unsigned seed = 0, step = 16; char path[512] = { 0 };
        std::sscanf(mp, "%u %511s %u", &seed, path, &step);
        SliceGenerator gen(seed ? seed : slice::DEFAULT_SEED);
        const int N = slice::WORLD / (int)step;
        std::vector<int> h((size_t)N * N); std::vector<TerrainColumn> cs((size_t)N * N);
        for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) { cs[(size_t)(z * N + x)] = gen.column(x * (int)step, z * (int)step); h[(size_t)(z * N + x)] = cs[(size_t)(z * N + x)].ground; }
        FILE* f = std::fopen(path, "wb");
        std::fprintf(f, "P6 %d %d 255\n", N, N);
        for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {
            const TerrainColumn& c = cs[(size_t)(z * N + x)];
            const float sh = std::clamp(1.0f + (h[(size_t)(std::max(0, z - 1) * N + std::max(0, x - 1))] - h[(size_t)(z * N + x)]) * 0.05f, 0.5f, 1.4f);
            float r = 120, gg = 160, b = 80;
            if (c.waterLevel > c.ground) { r = 50; gg = 110; b = 190; }
            else if (c.top == BLOCK_GRAVEL || c.top == BLOCK_DIRT) { r = 200; gg = 180; b = 140; }
            else if (c.top == BLOCK_SAND) { r = 214; gg = 196; b = 140; }
            else if (c.eco == island::MapleForest) { r = 176; gg = 80; b = 50; }
            else if (c.eco == island::Hollow) { r = 140; gg = 110; b = 180; }
            else if (c.top == BLOCK_STONE || c.eco == island::MidMountain) { r = 140; gg = 136; b = 130; }
            const unsigned char px[3] = { (unsigned char)std::min(255.0f, r * sh), (unsigned char)std::min(255.0f, gg * sh), (unsigned char)std::min(255.0f, b * sh) };
            std::fwrite(px, 1, 3, f);
        }
        std::fclose(f);
        std::printf("wrote %s\n", path);
        return 0;
    }
    // VALLEY_MAP="seed file.ppm": the whole valley from above, every other column:
    // shaded relief (light from the north-west), water blue, for looking at the land
    if (const char* mp = std::getenv("VALLEY_MAP")) {
        unsigned seed = 0; char path[512] = { 0 };
        std::sscanf(mp, "%u %511s", &seed, path);
        ValleyGenerator gen(seed, ValleyGenerator::SIZE_CHUNKS, styleOf(seed));
        if (std::getenv("VALLEY_PLAN")) { gStructures.load("data/registry/structures.toml"); gen.plan(siteShapes()); }
        const int W = ValleyGenerator::SIZE_CHUNKS * 128, S = 2, N = W / S;
        std::vector<int> g((size_t)N * N), wt((size_t)N * N);
        for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {
            const TerrainColumn c = gen.column(x * S, z * S);
            g[(size_t)z * N + x] = c.ground; wt[(size_t)z * N + x] = c.waterLevel > c.ground ? c.waterLevel : 0;
        }
        FILE* f = std::fopen(path, "wb");
        std::fprintf(f, "P6 %d %d 255\n", N, N);
        std::vector<uint8_t> trail((size_t)N * N, 0);
        if (gen.isPlanned()) for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) { float ty; trail[(size_t)z * N + x] = gen.trailAt(x * S + 0.5f, z * S + 0.5f, ty) < ValleyGenerator::TRAIL_HALF + 1.0f; }
        for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {
            const int i = z * N + x;
            const float dx = (float)(g[(size_t)(z * N + std::min(N - 1, x + 1))] - g[(size_t)(z * N + std::max(0, x - 1))]) / (2.0f * S);
            const float dz = (float)(g[(size_t)(std::min(N - 1, z + 1) * N + x)] - g[(size_t)(std::max(0, z - 1) * N + x)]) / (2.0f * S);
            const glm::vec3 nrm = glm::normalize(glm::vec3(-dx, 1.0f, -dz));
            const float light = std::clamp(glm::dot(nrm, glm::normalize(glm::vec3(-1, 1.4f, -1))), 0.0f, 1.0f);
            const float alt = std::clamp((g[(size_t)i] - 100) / 600.0f, 0.0f, 1.0f);
            float r = 90 + 120 * alt, gg = 120 + 90 * alt, b = 70 + 130 * alt;
            if (wt[(size_t)i]) { r = 40; gg = 90; b = 200; }
            else if (trail[(size_t)i]) { r = 235; gg = 190; b = 120; }
            const float k = wt[(size_t)i] ? 1.0f : 0.25f + 0.95f * light;
            const unsigned char px[3] = { (unsigned char)std::min(255.0f, r * k), (unsigned char)std::min(255.0f, gg * k), (unsigned char)std::min(255.0f, b * k) };
            std::fwrite(px, 1, 3, f);
        }
        std::fclose(f);
        std::printf("wrote %s (%d x %d)\n", path, N, N);
        return 0;
    }
    // VALLEY_PROBE="seed x z": the water near a column (for chasing a failure)
    if (const char* bs = std::getenv("VALLEY_BENCH")) {   // VALLEY_BENCH=seed: ms to work out one chunk's columns (the generator's share of loading)
        const uint64_t seed = std::strtoull(bs, nullptr, 10);
        TreeProbe g(seed, ValleyGenerator::SIZE_CHUNKS, styleOf(seed));
        for (int pass = 0; pass < 2; pass++) {
            g.erosionOn = pass == 0;
            const auto t0 = std::chrono::steady_clock::now();
            long sum = 0;
            for (int c = 0; c < 4; c++) for (int z = 0; z < 128; z++) for (int x = 0; x < 128; x++) sum += g.column(1024 + c * 128 + x, 1500 + z).ground;
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 4.0;
            std::printf("columns of a chunk: %.1f ms (erosion %s) [%ld]\n", ms, pass == 0 ? "on" : "off", sum % 7);
        }
        g.erosionOn = true;
        const auto t1 = std::chrono::steady_clock::now();
        for (int c = 0; c < 4; c++) { auto ch = g.generateChunk(7 + c, 13); (void)ch; }
        std::printf("a whole chunk (columns, trees, decor, packed): %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count() / 4.0);
        return 0;
    }
    if (const char* ft = std::getenv("VALLEY_FOREST")) {   // VALLEY_FOREST=seed: the densest chunks for trees (for speed checks in game)
        const uint64_t seed = std::strtoull(ft, nullptr, 10);
        TreeProbe g(seed, ValleyGenerator::SIZE_CHUNKS, styleOf(seed));
        const int W = ValleyGenerator::SIZE_CHUNKS * 128, C = W / TerrainGenerator::TREE_CELL, per = 128 / TerrainGenerator::TREE_CELL;
        std::vector<std::pair<int, int>> best;
        for (int cz = 0; cz < W / 128; cz++) for (int cx = 0; cx < W / 128; cx++) {
            int n = 0;
            for (int z = 0; z < per; z++) for (int x = 0; x < per; x++) { int wx, wz, t; if (g.treeInCell(cx * per + x, cz * per + z, wx, wz, t)) n++; }
            best.push_back({ n, cz * 100 + cx });
        }
        (void)C;
        std::sort(best.rbegin(), best.rend());
        for (int i = 0; i < 5; i++) { const int cx = best[i].second % 100, cz = best[i].second / 100;
            std::printf("chunk %d %d: %d trees, middle %d %d ground %d\n", cx, cz, best[i].first, cx * 128 + 64, cz * 128 + 64, g.column(cx * 128 + 64, cz * 128 + 64).ground); }
        return 0;
    }
    if (const char* pr = std::getenv("VALLEY_PROBE")) {
        unsigned seed = 0; int px = 0, pz = 0;
        std::sscanf(pr, "%u %d %d", &seed, &px, &pz);
        ValleyGenerator gen(seed, ValleyGenerator::SIZE_CHUNKS, styleOf(seed));
        const valley::Chart& C = gen.map();
        const float V = gen.voxelsPerSample();
        std::printf("lake level %.2f (top %d)\n", 100 + C.lakeLevel * 520, ValleyGenerator::waterTop(C.lakeLevel));
        if (px == 0 && pz == 0) {   // ("seed 0 0": where the streams join, and the biggest steps)
            for (size_t i = 0; i < C.tribs.size(); i++) { const glm::vec2 e = C.tribs[i].pts.back() * V; std::printf("stream %zu joins at %d %d (level %d)\n", i, (int)e.x, (int)e.y, ValleyGenerator::waterTop(C.tribs[i].level.back())); }
            auto big = [&](const valley::Line& l, const char* name) {
                for (size_t k = 0; k + 1 < l.pts.size(); k++) if (l.step[k] && (l.level[k] - l.level[k + 1]) * 520 >= 4)
                    std::printf("%s step at %d %d: %.0f voxels\n", name, (int)(l.pts[k].x * V), (int)(l.pts[k].y * V), (l.level[k] - l.level[k + 1]) * 520);
            };
            for (size_t i = 0; i < C.ponds.size(); i++) std::printf("pond %zu at %d %d (water top %d)%s\n", i, (int)(C.ponds[i].mid.x * V), (int)(C.ponds[i].mid.y * V), ValleyGenerator::waterTop(C.ponds[i].level), i == 0 ? " (the basin)" : "");
            for (size_t i = 0; i < gen.plungePools(); i++) { const glm::vec3 q = gen.plungePool(i); std::printf("plunge pool at %d %d (water top %d)\n", (int)q.x, (int)q.z, (int)q.y); }
            if (std::getenv("VALLEY_PLAN")) {
                gStructures.load("data/registry/structures.toml"); planValley(&gen, true);
                for (const auto& br : gen.bridges()) std::printf("bridge from %d %d to %d %d, deck at %d\n", (int)br.a.x, (int)br.a.y, (int)br.b.x, (int)br.b.y, br.y - 1);
            }
            big(C.river, "river");
            for (const auto& t : C.tribs) big(t, "stream");
            return 0;
        }
        const glm::vec2 q(px / V, pz / V);
        auto lines = [&](const valley::Line& l, const char* name, size_t id) {
            for (size_t k = 0; k < l.pts.size(); k++) if (glm::length(l.pts[k] - q) < 4) {
                int lakeNear = 0;
                for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) { const int x = (int)l.pts[k].x + dx, y = (int)l.pts[k].y + dy; if (x >= 0 && y >= 0 && x < 256 && y < 256 && C.lake[(size_t)(y * 256 + x)]) lakeNear++; }
                std::printf("%s %zu pt %zu/%zu at %.2f %.2f level %.2f step %d lakeNear %d\n", name, id, k, l.pts.size(), l.pts[k].x, l.pts[k].y, 100 + l.level[k] * 520, k < l.step.size() ? (int)l.step[k] : -1, lakeNear);
            }
        };
        lines(C.river, "river", 0);
        for (size_t i = 0; i < C.tribs.size(); i++) lines(C.tribs[i], "stream", i);
        for (int y = (int)q.y - 3; y <= (int)q.y + 3; y++) { std::printf("  "); for (int x = (int)q.x - 3; x <= (int)q.x + 3; x++) std::printf("%d", (int)C.lake[(size_t)(y * 256 + x)]); std::printf("\n"); }
        for (int dz = -2; dz <= 2; dz++) { for (int dx = -2; dx <= 2; dx++) { const TerrainColumn c = gen.column(px + dx, pz + dz); std::printf(" %3d/%3d", c.ground, c.waterLevel > c.ground ? c.waterLevel : 0); } std::printf("\n"); }
        return 0;
    }

    std::printf("the erosion filter (worldgen/ErosionFilter.h)\n");
    {   // the port against the original's own checks: the noise's slope is its height's
        // slope, the filter stays finite, its reach is the octaves' strengths summed
        bool slopeOk = true, finite = true;
        for (const glm::vec2 p : { glm::vec2(0.13f, 0.27f), glm::vec2(1.7f, -3.2f), glm::vec2(50.5f, 77.25f) }) {
            const float h = 1e-3f;
            const glm::vec3 n = erosion::noised(p);
            const float dx = (erosion::noised(p + glm::vec2(h, 0)).x - n.x) / h, dy = (erosion::noised(p + glm::vec2(0, h)).x - n.x) / h;
            slopeOk = slopeOk && std::fabs(n.y - dx) < 2e-2f && std::fabs(n.z - dy) < 2e-2f;
            const erosion::Result r = erosion::filter(p, glm::vec3(0.5f, 0.1f, -0.2f), 0.0f);
            finite = finite && std::isfinite(r.delta.x) && std::isfinite(r.delta.y) && std::isfinite(r.ridgeMap);
            const erosion::Result f0 = erosion::filter(p, glm::vec3(0.0f), 0.0f);
            finite = finite && std::isfinite(f0.delta.x);
        }
        erosion::Params P; float sum = 0, st = P.strength * P.scale;
        for (int o = 0; o < P.octaves; o++) { sum += st; st *= P.gain; }
        check(slopeOk, "the gradient noise's slope matches its height's");
        check(finite && std::fabs(erosion::filter(glm::vec2(0.42f, 0.31f), glm::vec3(0.5f, 0.1f, -0.2f), 0.0f).magnitude - sum) < 1e-6f, "the filter is finite everywhere, its reach the octaves' strengths summed");
    }

    std::printf("charts\n");
    {
        int ok = 0, seeds = 0, rimLow = 0, lakeOff = 0, riverBad = 0, rises = 0, withFalls = 0, fewBiomes = 0;
        for (uint32_t seed = 1; seed <= 8; seed++) {
            seeds++;
            valley::Params P; P.seed = seed * 7919u;
            const auto t0 = std::chrono::steady_clock::now();
            valley::Chart C = valley::build(P);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const int G = valley::Chart::G;
            // the rim stands above the valley's middle
            double edge = 0, mid = 0; int ne = 0, nm = 0;
            for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) {
                const float h = C.H[(size_t)(y * G + x)];
                const bool border = x < 8 || y < 8 || x >= G - 8 || (y >= G - 8 && std::fabs(x / (float)G - C.exitX) > 0.15f);
                if (border) { edge += h; ne++; }
                else if (std::abs(x - G / 2) < G / 6 && std::abs(y - G / 2) < G / 6) { mid += h; nm++; }
            }
            if (edge / ne < mid / nm + 0.25) rimLow++;
            int lakeN = 0; for (uint8_t l : C.lake) lakeN += l;
            if (std::fabs(lakeN / (float)(G * G) - P.lake) > P.lake * 0.15f) lakeOff++;
            // the river: from the lake's edge to the bottom of the map
            const glm::vec2 a = C.river.pts.front(), b = C.river.pts.back();
            bool nearLake = false;
            for (int dy = -4; dy <= 4; dy++) for (int dx = -4; dx <= 4; dx++) {
                const int x = (int)a.x + dx, y = (int)a.y + dy;
                if (x >= 0 && y >= 0 && x < G && y < G && C.lake[(size_t)(y * G + x)]) nearLake = true;
            }
            // (it ends in the basin lake, south of the high lake: the valley's closed, no gap)
            bool inBasin = false;
            for (int dy = -3; dy <= 3; dy++) for (int dx = -3; dx <= 3; dx++) {
                const int x = (int)b.x + dx, y = (int)b.y + dy;
                if (x >= 0 && y >= 0 && x < G && y < G && C.pond[(size_t)(y * G + x)] == 0) inBasin = true;
            }
            if (!nearLake || !inBasin || C.ponds.empty() || C.ponds[0].mid.y < C.lakeMid.y + G * 0.2f || C.river.pts.size() < 40) {
                riverBad++;
                std::printf("    (seed %u: river from the lake %d, into the basin %d, basin at %.0f %.0f (%d samples), lake at %.0f %.0f, %zu points)\n", P.seed, (int)nearLake, (int)inBasin,
                            C.ponds.empty() ? -1.0f : C.ponds[0].mid.x, C.ponds.empty() ? -1.0f : C.ponds[0].mid.y, C.ponds.empty() ? 0 : C.ponds[0].area, C.lakeMid.x, C.lakeMid.y, C.river.pts.size());
            }
            for (size_t k = 1; k < C.river.level.size(); k++) if (C.river.level[k] > C.river.level[k - 1] + 1e-6f) { rises++; break; }
            if (!C.falls.empty()) withFalls++;
            std::set<int> biomes(C.cellBiome.begin(), C.cellBiome.end());
            if (biomes.size() < 6) fewBiomes++;
            ok++;
            if (seed == 1) std::printf("    (seed %u: %.0f ms, river %zu points, %zu falls, %zu tributaries, %zu biomes)\n", seed, ms, C.river.pts.size(), C.falls.size(), C.tribs.size(), biomes.size());
        }
        check(ok == seeds, "every seed makes a chart");
        check(rimLow == 0, "mountains stand round the valley (" + std::to_string(rimLow) + " seeds low)");
        check(lakeOff == 0, "the lake is about the size asked for");
        check(riverBad == 0, "the river runs from the lake down into the basin lake in the south");
        check(rises == 0, "the river's level never rises going down");
        check(withFalls >= seeds / 2, "most valleys have waterfalls (" + std::to_string(withFalls) + " of " + std::to_string(seeds) + ")");
        check(fewBiomes == 0, "each valley has at least six biomes");
    }

    std::printf("the generator\n");
    {
        ValleyGenerator gen(42, ValleyGenerator::SIZE_CHUNKS);
        const valley::Chart& C = gen.map();
        const float V = gen.voxelsPerSample();
        // the lake's middle holds water at the lake's level
        const TerrainColumn lk = gen.column((int)(C.lakeMid.x * V), (int)(C.lakeMid.y * V));
        check(lk.waterLevel > lk.ground + 2 && lk.waterLevel == ValleyGenerator::waterTop(C.lakeLevel), "the lake's middle is water at the lake's level");
        // the river holds water along its length
        int wet = 0, n = 0;
        for (size_t k = 5; k + 5 < C.river.pts.size(); k += 7) {
            const glm::vec2 q = C.river.pts[k] * V;
            const TerrainColumn c = gen.column((int)q.x, (int)q.y);
            n++; if (c.waterLevel > c.ground) wet++;
        }
        check(wet * 10 >= n * 9, "the river is water along its course (" + std::to_string(wet) + " of " + std::to_string(n) + ")");
        // levels: the gate lower than the lake
        const glm::vec2 g = C.river.pts.back() * V;
        const TerrainColumn gc = gen.column((int)g.x, std::min((int)g.y, ValleyGenerator::SIZE_CHUNKS * 128 - 20));
        check(gc.waterLevel > 0 && gc.waterLevel < lk.waterLevel - 40, "the river climbs from the gate to the lake (y " + std::to_string(gc.waterLevel) + " to " + std::to_string(lk.waterLevel) + ")");
        // no walls of water: a dry column beside water stands at least as high as the water
        {
            int walls = 0, edges = 0;
            auto look = [&](int x0, int z0, int r) {
                for (int z = z0 - r; z <= z0 + r; z += 1) for (int x = x0 - r; x <= x0 + r; x += 1) {
                    const TerrainColumn c = gen.column(x, z);
                    if (c.waterLevel <= c.ground) continue;
                    const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                    for (auto& o : nb) {
                        const TerrainColumn d = gen.column(x + o[0], z + o[1]);
                        if (d.waterLevel > d.ground) continue;
                        edges++;
                        if (d.ground < c.waterLevel) { walls++; const auto w1 = gen.nearestWater((float)x + 0.5f, (float)z + 0.5f), w2 = gen.nearestWater((float)(x + o[0]) + 0.5f, (float)(z + o[1]) + 0.5f); std::printf("    wall at %d %d: water %d..%d, beside ground %d (water t %.2f lvl %.1f; dry t %.2f lvl %.1f d-w %.1f trib %d/%d)\n", x, z, c.ground, c.waterLevel, d.ground, w1.t, 100 + w1.level * 520, w2.t, 100 + w2.level * 520, w2.d - w2.w, (int)w1.trib, (int)w2.trib); }
                    }
                }
            };
            look((int)(C.lakeMid.x * V), (int)(C.lakeMid.y * V), 180);
            for (size_t k = 10; k < C.river.pts.size(); k += 40) look((int)(C.river.pts[k].x * V), (int)(C.river.pts[k].y * V), 40);
            check(edges > 100 && walls == 0, "no water stands above the dry ground beside it (" + std::to_string(walls) + " of " + std::to_string(edges) + " shore edges)");
        }
        // the lake's shore: dry land beside it climbs to it gently, no cliff under a lip (a dike)
        {
            int cliffs = 0, n = 0;
            const int x0 = (int)(C.lakeMid.x * V), z0 = (int)(C.lakeMid.y * V);
            for (int z = z0 - 260; z <= z0 + 260; z += 2) for (int x = x0 - 260; x <= x0 + 260; x += 2) {
                const TerrainColumn a = gen.column(x, z);
                if (a.waterLevel > a.ground || std::abs(a.ground - lk.waterLevel) > 6) continue;   // dry, at the water's height
                bool byLake = false;
                for (int d = 2; d <= 6 && !byLake; d += 2) for (const auto& o : { glm::ivec2(d, 0), glm::ivec2(-d, 0), glm::ivec2(0, d), glm::ivec2(0, -d) }) {
                    const TerrainColumn b = gen.column(x + o.x, z + o.y);
                    if (b.waterLevel == lk.waterLevel && b.waterLevel > b.ground) byLake = true;
                }
                if (!byLake) continue;
                n++;
                for (const auto& o : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                    const TerrainColumn b = gen.column(x + o.x, z + o.y);
                    if (b.waterLevel <= b.ground && a.ground - b.ground > 3) { cliffs++; break; }
                }
            }
            check(n > 50 && cliffs * 20 <= n, "the lake's shore slopes down from the water, not a dike (" + std::to_string(cliffs) + " drops of 4+ of " + std::to_string(n) + " shore columns)");
        }
        // the rim: high ground at the map's edge
        const TerrainColumn rim = gen.column(40, 1500);
        check(rim.ground > lk.waterLevel + 120, "the mountains at the edge stand well above the lake (y " + std::to_string(rim.ground) + ")");
        // spawn: dry ground by the river
        const glm::ivec3 sp = gen.spawnPoint(ValleyGenerator::SIZE_CHUNKS, ValleyGenerator::SIZE_CHUNKS);
        const TerrainColumn sc = gen.column(sp.x, sp.z);
        const auto w = gen.nearestWater((float)sp.x, (float)sp.z);
        for (const valley::Fall& f : C.falls) std::printf("    (seed 42: a waterfall at %d %d, %.0f voxels)\n", (int)(f.at.x * V), (int)(f.at.y * V), f.drop * 520);
        std::printf("    (seed 42: spawn %d %d %d, lake middle %d %d at y %d, gate %d %d)\n", sp.x, sp.y, sp.z, (int)(C.lakeMid.x * V), (int)(C.lakeMid.y * V), lk.waterLevel, (int)g.x, (int)g.y);
        check(sc.waterLevel <= sc.ground && w.d < w.w + 40.0f, "you start on dry ground beside the river (" + std::to_string((int)(w.d - w.w)) + " voxels from it)");
        // chunks: the spawn's chunk builds, with trees somewhere in the valley
        const auto t0 = std::chrono::steady_clock::now();
        auto ch = gen.generateChunk(sp.x / 128, sp.z / 128);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        check(ch != nullptr, "the spawn's chunk builds (" + std::to_string((int)ms) + " ms)");
        int water = 0;
        for (int z = 0; z < 128; z += 2) for (int x = 0; x < 128; x += 2)
            for (int y = sc.ground - 30; y < sc.ground + 10; y++) if (ch->typeAt(x, y, z) == BLOCK_WATER) { water++; break; }
        check(water > 0, "and the river runs through it (" + std::to_string(water) + " columns)");
        int logs = 0;
        for (int cz = 8; cz < 16 && !logs; cz++) for (int cx = 8; cx < 16 && !logs; cx++) {
            auto c2 = gen.generateChunk(cx, cz);
            for (int y = 100; y < 600 && !logs; y += 2) for (int z = 0; z < 128; z += 4) for (int x = 0; x < 128; x += 4) {
                const uint16_t id = c2->typeAt(x, y, z);
                if (gRegistry.get(id).material == "wood") { logs++; break; }
            }
        }
        check(logs > 0, "trees grow in the valley");
    }

    std::printf("the gate home (a trip from a hub: game/Portals.h tripGate)\n");
    {
        int ok = 0, dry = 0, near = 0, level = 0;
        const int seeds = 6;
        for (uint32_t seed = 1; seed <= (uint32_t)seeds; seed++) {
            ValleyGenerator gen(seed * 7919u, ValleyGenerator::SIZE_CHUNKS, styleOf(seed * 7919u));
            glm::ivec3 at; int axis = 0;
            if (!gen.gateSite(at, axis)) continue;
            ok++;
            const glm::ivec3 sp = gen.spawnPoint(ValleyGenerator::SIZE_CHUNKS, ValleyGenerator::SIZE_CHUNKS);
            const float d = glm::length(glm::vec2(sp.x - at.x, sp.z - at.z));
            if (d > 12.0f && d < 60.0f) near++;
            // its arch, turned to face the spawn the way Portals turns it: dry and fairly level under it
            const glm::vec2 to((float)(sp.x - at.x), (float)(sp.z - at.z));
            const int ax = std::fabs(to.x) > std::fabs(to.y) ? 1 : 0;
            bool wet = false; int lo = 1 << 20, hi = -(1 << 20);
            for (int u = -7; u <= 7; u++) {
                const int x = ax == 0 ? at.x + u : at.x, z = ax == 0 ? at.z : at.z + u;
                const TerrainColumn c = gen.column(x, z);
                wet = wet || c.waterLevel > c.ground;
                lo = std::min(lo, c.ground); hi = std::max(hi, c.ground);
            }
            if (!wet) dry++;
            if (hi - lo <= 8) level++;
            if (seed == 1) std::printf("    (seed %u: gate %d %d %d, spawn %d %d %d, %.0f apart, ground under it %d..%d)\n", seed * 7919u, at.x, at.y, at.z, sp.x, sp.y, sp.z, d, lo, hi);
        }
        check(ok == seeds, "every valley has a place for the gate");
        check(near == seeds, "the gate stands a few steps from the spawn (" + std::to_string(near) + " of " + std::to_string(seeds) + ")");
        check(dry == seeds, "out of the water (" + std::to_string(dry) + " of " + std::to_string(seeds) + ")");
        check(level == seeds, "on fairly level ground (" + std::to_string(level) + " of " + std::to_string(seeds) + ")");
        check(realm::gDungeonKinds.load() && realm::gDungeonKinds.find("river_valley") && realm::gDungeonKinds.find("river_valley")->type == WorldType::Valley,
              "portals.toml: the River Valley is a destination of type valley");
    }

    std::printf("the climb: tiers, bonfires, camps (Eddie, 2026-12-01)\n");
    {
        int tiersOk = 0, fires = 0, firesDry = 0, firesByWater = 0, camps = 0, campsByWater = 0;
        const int seeds = 4;
        for (uint32_t seed = 1; seed <= (uint32_t)seeds; seed++) {
            ValleyGenerator gen(seed * 104729u, ValleyGenerator::SIZE_CHUNKS, styleOf(seed * 104729u));
            const valley::Chart& C = gen.map();
            const float V = gen.voxelsPerSample();
            // up the river from the gate, the tiers rise 1 .. 4 and never fall back
            int last = 0; bool rising = true; bool seen[5] = { false, false, false, false, false };
            for (size_t k = C.river.pts.size(); k-- > 0;) {
                const int t = gen.climbTier((int)(C.river.pts[k].x * V), (int)(C.river.pts[k].y * V));
                if (t < last) rising = false;
                last = std::max(last, t);
                if (t >= 1 && t <= 4) seen[t] = true;
            }
            if (rising && seen[1] && seen[2] && seen[3] && seen[4]) tiersOk++;
            int fireTier = 0;
            for (const auto& s : gen.sites()) {
                const TerrainColumn c = gen.column(s.at.x, s.at.z);
                const auto w = gen.nearestWater((float)s.at.x, (float)s.at.z);
                const bool byWater = w.d - w.w < 45.0f;
                if (s.kind == ValleyGenerator::Site::Bonfire) {
                    fires++;
                    if (c.waterLevel <= c.ground) firesDry++;
                    if (byWater) firesByWater++;
                    if (s.tier == fireTier + 1) fireTier = s.tier;
                }
                if (s.kind == ValleyGenerator::Site::Camp) { camps++; if (byWater && c.waterLevel <= c.ground) campsByWater++; }
            }
            if (seed == 1) std::printf("    (seed %u: %zu sites, bonfires to tier %d)\n", seed * 104729u, gen.sites().size(), fireTier);
            check(fireTier == 4, "  seed " + std::to_string(seed * 104729u) + ": a bonfire at the start of each tier, 1 to 4, in order");
        }
        check(tiersOk == seeds, "up the river the tiers rise 1 to 4 (" + std::to_string(tiersOk) + " of " + std::to_string(seeds) + ")");
        check(fires == seeds * 4 && firesDry == fires && firesByWater == fires, "the bonfires: dry, by the river (" + std::to_string(firesDry) + "/" + std::to_string(fires) + ")");
        check(camps >= seeds * 3 && campsByWater == camps, "the camps: on the water (" + std::to_string(campsByWater) + "/" + std::to_string(camps) + ")");
        { ValleyGenerator g42(42, ValleyGenerator::SIZE_CHUNKS);                     // (where to look, for "newvalley x 42")
          std::printf("    (seed 42's sites:");
          for (const auto& s : g42.sites()) std::printf(" %s%d@%d,%d,%d", s.kind == ValleyGenerator::Site::Bonfire ? "fire" : s.kind == ValleyGenerator::Site::Camp ? "camp" : s.kind == ValleyGenerator::Site::Den ? "den" : s.kind == ValleyGenerator::Site::Lookout ? "lookout" : "grave", s.tier, s.at.x, s.at.y, s.at.z);
          std::printf(")\n"); }
        check(realm::gDungeonKinds.load() && realm::gDungeonKinds.find("river_valley")->minutes == 120.0f, "the River Valley stays open two hours");
        // erosion carves detail into the land, not away its shape: the lake and river are still there
        valley::Params P; P.seed = 77;
        valley::Params P0 = P; P0.erosion = 0.0f;
        const valley::Chart A = valley::build(P0), B = valley::build(P);
        double rough0 = 0, rough1 = 0, moved = 0;
        const int G = valley::Chart::G;
        for (int y = 1; y < G - 1; y++) for (int x = 1; x < G - 1; x++) {
            const size_t i = (size_t)(y * G + x);
            auto lap = [&](const std::vector<float>& H) { return std::fabs(4 * H[i] - H[i - 1] - H[i + 1] - H[i - G] - H[i + G]); };
            rough0 += lap(A.H); rough1 += lap(B.H); moved += std::fabs(B.H[i] - A.H[i]);
        }
        moved /= (double)(G * G);
        check(rough1 > rough0 * 1.1 && moved < 0.03, "erosion: gullies and ridges (detail up " + std::to_string((int)(100 * (rough1 / rough0 - 1))) + "%), the valley's shape kept (moved " + std::to_string(moved) + ")");
        size_t la = 0, lb = 0; for (int i = 0; i < G * G; i++) { la += A.lake[(size_t)i]; lb += B.lake[(size_t)i]; }
        check(la == lb && B.river.pts.size() > 20, "  the lake's the same, and the river still runs to it");
    }

    // Planned sites and trails (Eddie, 2026-12-01: "a planning layer for sites ...
    // a toggle; destroyed stays destroyed; never half a site")
    std::printf("planned sites and trails\n");
    {
        gStructures.load("data/registry/structures.toml");
        ValleyGenerator off(42, ValleyGenerator::SIZE_CHUNKS), on(42, ValleyGenerator::SIZE_CHUNKS);
        planValley(&on, true);
        check(!off.isPlanned() && on.isPlanned() && on.plannedSites().size() == on.sites().size(), "a planned valley plans every site; an unplanned one none");
        // off: the land as before (away from sites and trails nothing differs either way)
        int same = 0, far = 0;
        for (int z = 40; z < 3072 - 40; z += 97) for (int x = 40; x < 3072 - 40; x += 89) {
            float ty; bool nearPlan = on.trailAt(x + 0.5f, z + 0.5f, ty) < 40.0f;
            for (const auto& p : on.plannedSites()) nearPlan = nearPlan || glm::length(glm::vec2((float)(x - p.origin.x), (float)(z - p.origin.z))) < p.r + 40.0f;
            if (nearPlan) continue;
            far++;
            const TerrainColumn a = off.column(x, z), b = on.column(x, z);
            if (a.ground == b.ground && a.waterLevel == b.waterLevel && a.top == b.top) same++;
        }
        check(far > 500 && same == far, "away from the sites and trails a planned valley's land is the same (" + std::to_string(same) + " of " + std::to_string(far) + ")");
        // on: each site's voxels come with its chunk; off: none
        int stamped = 0, offStamped = 0, sites = 0;
        for (const auto& p : on.plannedSites()) {
            if (!p.shape) continue;
            sites++;
            auto count = [&](const ValleyGenerator& g) {
                std::map<std::pair<int, int>, ChunkPtr> made;
                const glm::ivec3 o = p.origin - p.shape->anchor;
                int all = 0, there = 0;
                for (int y = 0; y < p.shape->size.y; y++) for (int z = 0; z < p.shape->size.z; z++) for (int x = 0; x < p.shape->size.x; x++) {
                    const uint16_t bl = p.shape->at(x, y, z);
                    if (bl == BLOCK_AIR) continue;
                    const int wx = o.x + x, wy = o.y + y, wz = o.z + z;
                    auto& ch = made[{ wx >> 7, wz >> 7 }];
                    if (!ch) ch = g.generateChunk(wx >> 7, wz >> 7);
                    all++; if (ch->typeAt(wx & 127, wy, wz & 127) == bl) there++;
                }
                return all > 0 && there * 10 >= all * 9;
            };
            stamped += count(on); offStamped += count(off);
        }
        check(sites >= 10 && stamped == sites, "planned: every site's voxels are in its chunks as they're made (" + std::to_string(stamped) + " of " + std::to_string(sites) + ")");
        check(offStamped == 0, "unplanned (an old save): none are (they're placed whole at runtime, never half)");
        // trails: from where you arrive past every bonfire to the lake, walkable, of packed dirt
        const auto& T = on.trails();
        bool startOk = false, endOk = false; int fires = 0, steep = 0, pts = 0, dirt = 0, dry = 0;
        if (!T.empty()) {
            const glm::vec3 sp = on.spawnSpot();
            startOk = glm::length(glm::vec2(T[0].front().x - sp.x, T[0].front().z - sp.z)) < 30.0f;
            const glm::vec2 e(T[0].back().x / on.voxelsPerSample(), T[0].back().z / on.voxelsPerSample());
            for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) { const int x = (int)e.x + dx, y = (int)e.y + dy; if (x >= 0 && y >= 0 && x < 256 && y < 256 && on.map().lake[(size_t)(y * 256 + x)]) endOk = true; }
            for (const auto& st : on.sites()) {
                if (st.kind != ValleyGenerator::Site::Bonfire) continue;
                float best = 1e9f; for (const glm::vec3& q : T[0]) best = std::min(best, glm::length(glm::vec2(q.x - st.at.x, q.z - st.at.z)));
                if (best < 12.0f) fires++;
            }
            for (const auto& t : T) for (size_t k = 1; k < t.size(); k++) {
                pts++;
                const float run = glm::length(glm::vec2(t[k].x - t[k - 1].x, t[k].z - t[k - 1].z));
                if (run > 0 && std::fabs(t[k].y - t[k - 1].y) / run > 0.75f) steep++;
                const TerrainColumn c = on.column((int)t[k].x, (int)t[k].z);
                if (c.waterLevel > c.ground) continue;
                dry++; if (c.top == BLOCK_DIRT || c.top == BLOCK_GRAVEL) dirt++;
            }
        }
        check(T.size() >= 2 && startOk && endOk, "a trail from where you arrive to the lake's shore, and spurs (" + std::to_string(T.size()) + " trails)");
        check(fires == 4, "the trail passes every bonfire (" + std::to_string(fires) + " of 4)");
        {   // the lookout: at the top, where the main trail ends, by the lake
            const ValleyGenerator::Site* lo = nullptr;
            for (const auto& st : on.sites()) if (st.kind == ValleyGenerator::Site::Lookout) lo = &st;
            bool byLake = false;
            if (lo) for (int dy = -3; dy <= 3; dy++) for (int dx = -3; dx <= 3; dx++) {
                const int x = (int)(lo->at.x / on.voxelsPerSample()) + dx, y = (int)(lo->at.z / on.voxelsPerSample()) + dy;
                if (x >= 0 && y >= 0 && x < 256 && y < 256 && on.map().lake[(size_t)(y * 256 + x)]) byLake = true;
            }
            const bool trailEnds = lo && !T.empty() && glm::length(glm::vec2(T[0].back().x - lo->at.x, T[0].back().z - lo->at.z)) < 6.0f;
            check(lo && lo->tier == ValleyGenerator::TIERS && byLake && trailEnds && on.sites().back().kind == ValleyGenerator::Site::Lookout,
                  "a lookout stands by the high lake where the main trail ends (the last site: older saves keep their numbers)");
        }
        check(pts > 300 && steep * 50 <= pts, "it's walkable: hardly anywhere steeper than 3 in 4 (" + std::to_string(steep) + " of " + std::to_string(pts) + " steps)");
        check(dry > 300 && dirt * 10 >= dry * 9, "packed dirt and gravel underfoot (" + std::to_string(dirt) + " of " + std::to_string(dry) + ")");
        // bridges where the trails cross the river: a plank deck over the water, in the chunk
        {
            int decks = 0, wades = 0;
            for (const auto& br : on.bridges()) {
                const glm::vec2 m = (br.a + br.b) * 0.5f;
                auto ch = on.generateChunk((int)m.x >> 7, (int)m.y >> 7);
                const int lx = (int)m.x & 127, lz = (int)m.y & 127;
                bool waterBelow = false;
                for (int y = br.y - 2; y > br.y - 30; y--) if (ch->typeAt(lx, y, lz) == BLOCK_WATER) { waterBelow = true; break; }
                if (ch->typeAt(lx, br.y - 1, lz) == BLOCK_PLANKS && waterBelow) decks++;
            }
            // (no trail wades the river but where a bridge spans it, or it's too wide to span)
            for (const auto& t : on.trails()) for (const glm::vec3& q : t) {
                const TerrainColumn c = on.column((int)q.x, (int)q.z);
                if (c.waterLevel <= c.ground) continue;
                const auto wh = on.nearestWater(q.x, q.z);
                if (wh.trib || wh.d >= wh.w) continue;
                bool spanned = false;
                for (const auto& br : on.bridges()) {
                    const glm::vec2 ab = br.b - br.a; const float L2 = glm::dot(ab, ab);
                    const float u = L2 > 0 ? std::clamp(glm::dot(glm::vec2(q.x, q.z) - br.a, ab) / L2, 0.0f, 1.0f) : 0.0f;
                    if (glm::length(br.a + ab * u - glm::vec2(q.x, q.z)) < 4.0f) spanned = true;
                }
                if (!spanned) { wades++; if (std::getenv("VALLEY_DEBUG")) std::printf("    wades at %.0f %.0f\n", q.x, q.z); }
            }
            std::printf("    (seed 42: %zu bridges, %d trail points wading the river)\n", on.bridges().size(), wades);
            check(decks == (int)on.bridges().size(), "each bridge's deck is in its chunk, over the water (" + std::to_string(decks) + " of " + std::to_string(on.bridges().size()) + ")");
            check(wades <= 8, "the trails cross the river by bridges, not wading it (" + std::to_string(wades) + " points in the river)");
        }
        // no tree on a pad
        int padTrees = 0;
        for (const auto& p : on.plannedSites()) {
            auto ch = on.generateChunk(p.origin.x >> 7, p.origin.z >> 7);
            for (int dz = -p.r + 1; dz < p.r; dz++) for (int dx = -p.r + 1; dx < p.r; dx++) {
                const int wx = p.origin.x + dx, wz = p.origin.z + dz;
                if ((wx >> 7) != (p.origin.x >> 7) || (wz >> 7) != (p.origin.z >> 7)) continue;
                for (int y = p.origin.y + (p.shape ? p.shape->size.y : 0) + 4; y < p.origin.y + 40; y++)   // (above the site's own posts)
                    if (gRegistry.get(ch->typeAt(wx & 127, y, wz & 127)).material == "wood") { padTrees++; break; }
            }
        }
        check(padTrees == 0, "no tree stands on a site's pad (" + std::to_string(padTrees) + " columns)");
        // destroyed stays destroyed: a site that stands is adopted; one broken up isn't, and nothing is put back
        {
            ChunkManager cm(ValleyGenerator::SIZE_CHUNKS, ValleyGenerator::SIZE_CHUNKS);
            WorldEditor ed(cm);
            StructureManager sm(cm, ed, on);
            const auto& P = on.plannedSites();
            auto load = [&](const ValleyGenerator::Planned& p) {
                for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
                    const int cx = (p.origin.x >> 7) + dx, cz = (p.origin.z >> 7) + dz;
                    if (cx >= 0 && cz >= 0 && cx < ValleyGenerator::SIZE_CHUNKS && cz < ValleyGenerator::SIZE_CHUNKS && !cm.isLoaded(cx, cz)) cm.setChunk(cx, cz, on.generateChunk(cx, cz));
                }
            };
            load(P[0]); load(P[1]);
            const bool first = sm.adopt(P[0].type, P[0].origin, 0) != nullptr;
            // break the second up: take out its voxels
            EditBatch b; b.source = EditSource::Player;
            const glm::ivec3 o = P[1].origin - P[1].shape->anchor;
            int before = 0;
            for (int y = 0; y < P[1].shape->size.y; y++) for (int z = 0; z < P[1].shape->size.z; z++) for (int x = 0; x < P[1].shape->size.x; x++)
                if (P[1].shape->at(x, y, z) != BLOCK_AIR) { b.set(o.x + x, o.y + y, o.z + z, BLOCK_AIR); before++; }
            ed.apply(std::move(b)); ed.flush();
            const bool second = sm.adopt(P[1].type, P[1].origin, 0) != nullptr;
            int after = 0;
            for (int y = 0; y < P[1].shape->size.y; y++) for (int z = 0; z < P[1].shape->size.z; z++) for (int x = 0; x < P[1].shape->size.x; x++)
                if (P[1].shape->at(x, y, z) != BLOCK_AIR && cm.typeAtVoxel(o.x + x, o.y + y, o.z + z) != BLOCK_AIR) after++;
            check(first, "a planned site that stands is adopted (its record: what lives there)");
            check(!second && after == 0 && before > 0, "one broken up isn't, and nothing of it is put back");
        }
        // the setting: a new valley is planned; an old save (no plan= line) isn't, even read by a
        // manager that just made a planned one
        {
            WorldSaveManager w;
            const bool made = w.createWorld("_valley_plan_test", 42, GameMode::Survival, WorldType::Valley, 0, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), true);
            const bool newOn = made && w.getPlannedSites();
            const std::string old = "devworlds/_valley_plan_old";
            std::filesystem::create_directories(old);
            { std::ofstream f(old + "/world.vxrp"); f << "name=_valley_plan_old\nseed=42\nmode=survival\ntype=valley\nsize=24\nversion=2\n"; }
            w.loadFolder(old);
            const bool oldOff = !w.getPlannedSites();
            std::filesystem::remove_all("devworlds/_valley_plan_test"); std::filesystem::remove_all(old);
            check(newOn && oldOff, "a new valley is planned; an old save stays as it was (its sites placed at runtime)");
            realm::gDungeonKinds.load();
            check(realm::gDungeonKinds.find("river_valley") && realm::gDungeonKinds.find("river_valley")->plan, "the River Valley trip is planned (portals.toml plan)");
        }
        // the water still holds with the plan in the land
        {
            const int W = ValleyGenerator::SIZE_CHUNKS * 128;
            int walls = 0, cols = 0;
            for (const auto& t : on.trails()) for (size_t k = 0; k < t.size(); k += 2)
                for (int dz = -6; dz <= 6; dz++) for (int dx = -6; dx <= 6; dx++) {
                    const int x = (int)t[k].x + dx, z = (int)t[k].z + dz;
                    if (x < 1 || z < 1 || x >= W - 1 || z >= W - 1) continue;
                    const TerrainColumn c = on.column(x, z);
                    if (c.waterLevel <= c.ground) continue;
                    cols++;
                    for (const auto& o : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                        const TerrainColumn d = on.column(x + o.x, z + o.y);
                        if (d.waterLevel <= d.ground && d.ground < c.waterLevel) { walls++; break; }
                    }
                }
            check(walls == 0, "where trails ford the water, no water stands beside lower ground (" + std::to_string(walls) + " of " + std::to_string(cols) + " water columns by trails)");
        }
    }

    // Every water column on the map (Eddie, 2026-12-01: "one owner for
    // water"): no water beside lower open air. A dry neighbour must stand
    // at least as high as the water's top; a wet neighbour's water may be
    // at most a voxel lower (a ripple), except at a waterfall the chart
    // made on purpose. Also: the river leaves the lake at the lake's level,
    // and each stream meets the water it runs into at that water's level.
    std::printf("a style per valley: the Northeast, or canyon country (Eddie, 2026-12-02)\n");
    {
        int canyons = 0;
        for (uint32_t k = 1; k <= 200; k++) canyons += valley::styleForSeed(k * 104729u + 11u) == valley::STYLE_CANYON;
        check(canyons > 60 && canyons < 140, "about half the seeds are canyon country");
        check(valley::styleFromName(valley::styleName(valley::STYLE_CANYON)) == valley::STYLE_CANYON
              && valley::styleFromName("") == valley::STYLE_NORTHEAST, "a style keeps its name (a world from before styles: the Northeast)");
        TreeProbe ne(7919u, ValleyGenerator::SIZE_CHUNKS, valley::STYLE_NORTHEAST), cy(7919u, ValleyGenerator::SIZE_CHUNKS, valley::STYLE_CANYON);
        check(!ne.canyon && cy.canyon && cy.map().P.benches > ne.map().P.benches, "canyon country has more benches");
        const int W = ValleyGenerator::SIZE_CHUNKS * 128;
        int bedsCy = 0, bedsNe = 0, cols = 0, wallsCy = 0;
        for (int z = 8; z < W; z += 16) for (int x = 8; x < W; x += 16) {
            const TerrainColumn a = ne.column(x, z), b = cy.column(x, z);
            cols++;
            bedsNe += a.strata != 0;
            bedsCy += b.strata != 0;
            const uint16_t lime = gRegistry.getIDByName("limestone"), red = gRegistry.getIDByName("sandstone_red");
            wallsCy += b.top == lime || b.top == red || b.top == gRegistry.getIDByName("limestone_dark") || b.top == gRegistry.getIDByName("sandstone_orange");
        }
        std::printf("  beds under %d of %d columns, bare bedrock on top of %d\n", bedsCy, cols, wallsCy);
        check(bedsNe == 0, "the Northeast has no beds");
        check(bedsCy > cols / 10, "canyon country is bedded rock");
        check(wallsCy > cols / 100, "its walls show the beds");
        // stepped: on the mountains, more of the ground on flat benches than the Northeast's
        // (a column whose neighbours 4 voxels off are within a voxel of it)
        int flatNe = 0, flatCy = 0, mtn = 0;
        for (int z = 8; z < W - 8; z += 12) for (int x = 8; x < W - 8; x += 12) {
            const float h = cy.map().at(cy.map().H, (x + 0.5f) / cy.voxelsPerSample(), (z + 0.5f) / cy.voxelsPerSample());
            if (h < 0.45f) continue;
            mtn++;
            auto flat = [&](const ValleyGenerator& g) {
                const int c = g.column(x, z).ground;
                return std::abs(g.column(x + 4, z).ground - c) <= 1 && std::abs(g.column(x, z + 4).ground - c) <= 1;
            };
            flatNe += flat(ne); flatCy += flat(cy);
        }
        std::printf("  flat on the mountains: %d (Northeast %d) of %d\n", flatCy, flatNe, mtn);
        check(flatCy > flatNe, "canyon country's mountains are stepped into benches");
        {   // its gorges: some of the river's length, none by the lake or the basin
            int in = 0;
            for (int k = 0; k <= 100; k++) { in += cy.canyonGorge(k / 100.0f) > 0.5f; if (std::getenv("VALLEY_DEBUG")) std::printf("%.2f ", cy.canyonGorge(k / 100.0f)); }
            std::printf("  the river in a gorge for %d%% of its length\n", in);
            check(in > 5 && cy.canyonGorge(0.02f) == 0.0f && cy.canyonGorge(0.98f) == 0.0f && ne.canyonGorge(0.5f) == 0.0f,
                  "canyon country's river runs in gorges here and there (not by the lake or the basin)");
        }
        int treesNe = 0, treesCy = 0, pines = 0;
        for (int cz = 0; cz < W / TerrainGenerator::TREE_CELL; cz++) for (int cx = 0; cx < W / TerrainGenerator::TREE_CELL; cx++) {
            int wx, wz, t;
            if (ne.treeInCell(cx, cz, wx, wz, t)) treesNe++;
            if (cy.treeInCell(cx, cz, wx, wz, t)) { treesCy++; pines += t == TreeProbe::PINE; }
        }
        std::printf("  trees: %d (Northeast %d), %d pines\n", treesCy, treesNe, pines);
        check(treesCy < treesNe && treesCy > 0, "canyon country is more open");
    }

    std::printf("the banks: flush with the water (a new world), a voxel over it (an older one)\n");
    {
        // the dry columns beside water, across the valley (every 8th column): how far over the water's top
        auto lips = [&](bool flush, int& at, int& over) {
            ValleyGenerator gen(42u, ValleyGenerator::SIZE_CHUNKS, styleOf(42u), flush);
            at = over = 0;
            const int W = ValleyGenerator::SIZE_CHUNKS * VOXEL_DIM;
            for (int z = 8; z < W - 8; z += 8) for (int x = 8; x < W - 8; x += 8) {
                const TerrainColumn c = gen.column(x, z);
                if (c.waterLevel > c.ground) continue;
                const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (auto& o : nb) {
                    const TerrainColumn n = gen.column(x + o[0], z + o[1]);
                    if (n.waterLevel <= n.ground) continue;
                    if (c.ground == n.waterLevel) at++; else if (c.ground == n.waterLevel + 1) over++;
                    break;
                }
            }
        };
        int fa, fo, ra, ro;
        lips(true, fa, fo); lips(false, ra, ro);
        std::printf("    beside water: flush %d at its top, %d a voxel over; raised %d at its top, %d a voxel over\n", fa, fo, ra, ro);
        check(fa > ro / 2 && fa > fo * 2, "  a new valley's banks mostly meet the water's top (no brown strip)");
        check(ro > ra * 2, "  an older one's stand a voxel over, as they were made (world.vxrp without banks=flush)");
    }

    std::printf("every water column\n");
    // (VALLEY_SWEEP=n checks n more seeds)
    std::vector<uint32_t> waterSeeds = { 42u, 7919u, 31337u };
    if (const char* sw = std::getenv("VALLEY_SWEEP")) for (int k = 1; k <= std::atoi(sw); k++) waterSeeds.push_back((uint32_t)k * 104729u + 11u);
    if (const char* only = std::getenv("VALLEY_WATER_SEEDS")) {     // (just these: "3351339 42")
        waterSeeds.clear();
        for (const char* p = only; *p;) { char* e; const unsigned long v = std::strtoul(p, &e, 10); if (e == p) break; waterSeeds.push_back((uint32_t)v); p = e; }
    }
    for (uint32_t seed : waterSeeds) {
        ValleyGenerator gen(seed, ValleyGenerator::SIZE_CHUNKS, styleOf(seed));
        planValley(&gen, true);   // (as a new valley is made: its sites and trails in the land)
        const valley::Chart& C = gen.map();
        const float V = gen.voxelsPerSample();
        const int W = ValleyGenerator::SIZE_CHUNKS * 128;
        const auto t0 = std::chrono::steady_clock::now();
        // the columns, once (ground and water top per column): only where water may be (in
        // or by the lake, within a few voxels of a river or stream) and their neighbours;
        // the rest can't be wet (ground -1e6: never asked)
        std::vector<int> ground((size_t)W * W, -1000000), top((size_t)W * W, -1);
        std::vector<uint8_t> near((size_t)W * W, 0);
        for (int z = 0; z < W; z++) for (int x = 0; x < W; x++) {
            const int sx = std::min(255, (int)(x / V)), sz = std::min(255, (int)(z / V));
            bool may = false;
            for (int dy = -1; dy <= 1 && !may; dy++) for (int dx = -1; dx <= 1 && !may; dx++) {
                const int ax = std::clamp(sx + dx, 0, 255), az = std::clamp(sz + dy, 0, 255);
                may = C.lake[(size_t)(az * 256 + ax)] != 0 || C.pond[(size_t)(az * 256 + ax)] >= 0;
            }
            if (!may) { const auto wh = gen.nearestWater(x + 0.5f, z + 0.5f); may = wh.d < wh.w + 3.0f; }
            if (!may) continue;
            for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
                const int X = x + dx, Z = z + dz;
                if (X >= 0 && Z >= 0 && X < W && Z < W) near[(size_t)Z * W + X] = 1;
            }
        }
        for (int z = 0; z < W; z++) for (int x = 0; x < W; x++) {
            if (!near[(size_t)z * W + x]) continue;
            const TerrainColumn c = gen.column(x, z);
            ground[(size_t)z * W + x] = c.ground;
            top[(size_t)z * W + x] = c.waterLevel > c.ground ? c.waterLevel : -1;
        }
        int cols = 0, walls = 0, steps = 0, shown = 0;
        for (int z = 1; z < W - 1; z++) for (int x = 1; x < W - 1; x++) {
            const int t = top[(size_t)z * W + x];
            if (t < 0) continue;
            cols++;
            const int nb[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (auto& o : nb) {
                const size_t j = (size_t)(z + o[1]) * W + (x + o[0]);
                // (a step the chart made: either side near it)
                const bool wall = top[j] < 0 ? ground[j] < t : top[j] < t - 1 && !gen.nearStep(x + 0.5f, z + 0.5f) && !gen.nearStep(x + o[0] + 0.5f, z + o[1] + 0.5f);
                if (!wall) continue;
                (top[j] < 0 ? walls : steps)++;
                if (shown++ < 6) {
                    std::printf("    seed %u: water at %d %d (top %d) beside %s %d\n", seed, x, z, t, top[j] < 0 ? "dry ground" : "water at", top[j] < 0 ? ground[j] : top[j]);
                    if (std::getenv("VALLEY_DEBUG")) {
                        const auto a = gen.nearestWater(x + 0.5f, z + 0.5f), b = gen.nearestWater(x + o[0] + 0.5f, z + o[1] + 0.5f);
                        std::printf("      here: %s t %.4f level %.2f d %.1f w %.1f step %d | there: %s t %.4f level %.2f d %.1f w %.1f step %d\n",
                                    a.trib ? "stream" : "river", a.t, 100 + a.level * 520, a.d, a.w, (int)a.atStep, b.trib ? "stream" : "river", b.t, 100 + b.level * 520, b.d, b.w, (int)b.atStep);
                    }
                }
                break;
            }
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("    (seed %u: %d water columns, %zu steps, %zu big falls, %zu streams, %zu ponds, %zu plunge pools, %.1f s)\n", seed, cols, C.steps.size(), C.falls.size(), C.tribs.size(), C.ponds.size(), gen.plungePools(), ms / 1000.0);
        check(cols > 20000 && walls == 0, "  seed " + std::to_string(seed) + ": no water beside lower dry ground (" + std::to_string(walls) + ")");
        check(steps == 0, "  seed " + std::to_string(seed) + ": no steps in the water but at its waterfalls (" + std::to_string(steps) + ")");
        // where the river leaves the lake, and where each stream joins
        int lakeTop = -1;   // (a column well inside the lake: its middle may be dry land when it's a crescent)
        for (int i = 0; i < 256 * 256 && lakeTop < 0; i++) {
            const int x = i % 256, y = i / 256;
            if (x < 2 || y < 2 || x > 253 || y > 253) continue;
            bool deep = true;
            for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) deep = deep && C.lake[(size_t)((y + dy) * 256 + x + dx)];
            if (deep) lakeTop = top[(size_t)(int)((y + 0.5f) * V) * W + (int)((x + 0.5f) * V)];
        }
        const int outTop = ValleyGenerator::waterTop(C.river.level.front());
        check(outTop == lakeTop, "  seed " + std::to_string(seed) + ": the river leaves the lake at its level (" + std::to_string(outTop) + " vs " + std::to_string(lakeTop) + ")");
        int badJoin = 0;
        for (const valley::Line& s : C.tribs) {
            const glm::vec2 e = s.pts.back();
            // the level of the water it runs into: the river's nearest point, or the lake
            float into = C.lakeLevel, best = 1e9f;
            for (size_t k = 0; k < C.river.pts.size(); k++) { const float d = glm::length(C.river.pts[k] - e); if (d < best) { best = d; into = C.river.level[k]; } }
            if (C.lake[(size_t)(std::min(255, (int)e.y) * 256 + std::min(255, (int)e.x))]) into = C.lakeLevel;
            if (!C.ponds.empty() && C.pond[(size_t)(std::min(255, (int)e.y) * 256 + std::min(255, (int)e.x))] == 0) into = C.ponds[0].level;   // (or the basin)
            const int a = ValleyGenerator::waterTop(s.level.back()), b = ValleyGenerator::waterTop(into);
            if (a != b) { badJoin++; std::printf("    seed %u: a stream ends at %d into water at %d\n", seed, a, b); }
        }
        check(badJoin == 0, "  seed " + std::to_string(seed) + ": every stream meets its water at that water's level (" + std::to_string(badJoin) + " of " + std::to_string(C.tribs.size()) + " off)");
    }

    // ── The Vertical Slice (worldgen/SliceChart.h, SliceGenerator.h; 2026-12-04) ──
    // Its rules on several seeds; then on its fixed seed, the land: the roads
    // drivable and level across, the lakes holding their water, the start dry,
    // the portal's pad level, and the trip there from portals.toml
    std::printf("the vertical slice\n");
    for (uint32_t seed : { 1u, 2u, 3u, 4u, 5u, 7u, 11u, 23u }) {
        slice::Params P; P.seed = seed;
        const auto t0 = std::chrono::steady_clock::now();
        const slice::Chart C = slice::build(P);
        const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const std::string sd = "  seed " + std::to_string(seed) + ": ";
        check(C.lakes.size() == 6, sd + "six lakes (" + std::to_string(C.lakes.size()) + ")");
        bool off = true;
        for (const slice::Lake& L : C.lakes)
            for (int c : L.cells) {
                off = off && !C.fixed[(size_t)c];
                for (int o : C.nb[(size_t)c]) off = off && !C.fixed[(size_t)o];
            }
        check(off, sd + "no lake in or touching the mountains or the maple ring");
        int mystRoads = 0, broken = 0;
        for (const slice::Road& r : C.roads) {
            if (!r.ring && !r.spur && (r.a == slice::Chart::MYST || r.b == slice::Chart::MYST)) mystRoads++;
            if (!r.ring && r.pts.empty()) broken++;
        }
        check(mystRoads == 1 && broken == 0, sd + "every road found its way; one road to the mystery lake (" + std::to_string(mystRoads) + ")");
        int roadOnRock = 0;
        for (int k = 0; k < slice::G * slice::G; k++) if (C.road[(size_t)k] && C.kindAt(k) == slice::MOUNTAIN) roadOnRock++;
        check(roadOnRock == 0, sd + "no road on the mountains");
        check(C.landmarks.size() == 5 && C.fires.size() == C.lakes.size() && C.portal >= 0 && C.shack >= 0 && C.start >= 0,
              sd + "five landmarks, a bonfire a lake, the portal, the shack and the start (" + std::to_string(C.landmarks.size()) + ", " + std::to_string(C.fires.size()) + ")");
        check(C.shack < 0 || C.portal < 0 || C.cellOf[(size_t)C.shack] != C.cellOf[(size_t)C.portal], sd + "the shack isn't in the portal's section");
        bool inOrder = true;
        for (int i = 1; i <= 3; i++)
            for (const slice::Lake& a : C.lakes) for (const slice::Lake& b : C.lakes)
                if (a.key == "lake" + std::to_string(i) && b.key == "lake" + std::to_string(i + 1)) inOrder = inOrder && a.roadDist <= b.roadDist;
        check(inOrder, sd + "lakes 1-3 numbered by road from the starter lake");
        check(ms < 1500.0f, sd + "planned in " + std::to_string((int)ms) + " ms");
        // the ATV park by landmark 1 (SliceChart park): placed, clear, its gate facing a road
        {
            const slice::Park& pk = C.park;
            bool clear = pk.on;
            int roadIn = 0, wetIn = 0, firesIn = 0;
            for (int k = 0; k < slice::G * slice::G && pk.on; k++) {
                if (!pk.contains(slice::Chart::world(k))) continue;
                roadIn += C.road[(size_t)k]; wetIn += C.water[(size_t)k] || C.shore[(size_t)k];
                clear = clear && C.kindAt(k) != slice::MOUNTAIN && C.kindAt(k) != slice::HOLLOW;
            }
            for (int f : C.fires) firesIn += pk.on && pk.contains(slice::Chart::world(f), 32.0f);
            if (C.shack >= 0) firesIn += pk.on && pk.contains(slice::Chart::world(C.shack), 32.0f);
            const float toRoad = glm::length(pk.road - pk.gate);
            check(clear && roadIn == 0 && wetIn == 0 && firesIn == 0 && toRoad < 9.0f * slice::SAMPLE,
                  sd + "the ATV park beside landmark 1: clear of roads, water, mountains and the Hollow, its gate " +
                  std::to_string((int)toRoad) + " voxels from the road (" + std::to_string(roadIn) + " road, " + std::to_string(wetIn) + " wet, " +
                  std::to_string(firesIn) + " places in it)");
        }
    }
    {
        decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");   // (its maples, snags and birches)
        const auto t0 = std::chrono::steady_clock::now();
        SliceGenerator g(slice::DEFAULT_SEED);
        const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("  the generator made in %.0f ms\n", ms);
        const slice::Chart& C = g.map();
        // the roads: along each, no step a car would notice; across, level
        int steep = 0, tilt = 0, samples = 0;
        for (const slice::Road& r : C.roads) {
            for (size_t q = 1; q + 1 < r.pts.size(); q++) {
                const glm::vec2 a = slice::Chart::world(r.pts[q]), b = slice::Chart::world(r.pts[q + 1]);
                glm::vec2 d = b - a; if (glm::length(d) < 1) continue; d = glm::normalize(d);
                const glm::vec2 side(-d.y, d.x);
                float y0 = 0; const float rd = g.roadAt(a.x, a.y, y0);
                if (rd > 6.0f) continue;                       // (the smoothed road runs a little off the chart's points)
                const int h0 = g.getSurfaceY((int)a.x, (int)a.y), h1 = g.getSurfaceY((int)(a.x + d.x * 4), (int)(a.y + d.y * 4));
                if (std::abs(h1 - h0) > 2) steep++;
                const int l = g.getSurfaceY((int)(a.x + side.x * 10), (int)(a.y + side.y * 10)), rr = g.getSurfaceY((int)(a.x - side.x * 10), (int)(a.y - side.y * 10));
                if (std::abs(l - rr) > 2) tilt++;
                samples++;
            }
        }
        check(samples > 500 && steep * 100 <= samples && tilt * 50 <= samples, "  the roads: drivable along (" + std::to_string(steep) + " steep of " + std::to_string(samples) +
              ") and level across (" + std::to_string(tilt) + " tilted)");
        // the starter lake: water where it should be, never beside lower dry ground
        const slice::Lake& L = C.lakes[0];
        const int cx = (int)((L.cx + 0.5f) * slice::SAMPLE), cz = (int)((L.cy + 0.5f) * slice::SAMPLE);
        int wet = 0, walls = 0;
        for (int z = cz - 400; z <= cz + 400; z += 2)
            for (int x = cx - 400; x <= cx + 400; x += 2) {
                const TerrainColumn c = g.column(x, z);
                if (c.waterLevel <= c.ground) continue;
                wet++;
                for (glm::ivec2 o : { glm::ivec2(2, 0), glm::ivec2(-2, 0), glm::ivec2(0, 2), glm::ivec2(0, -2) }) {
                    const TerrainColumn n = g.column(x + o.x, z + o.y);
                    if (n.waterLevel <= n.ground && n.ground < c.waterLevel) { walls++; break; }
                }
            }
        check(wet > 2000 && walls == 0, "  the starter lake holds its water (" + std::to_string(wet) + " wet, " + std::to_string(walls) + " beside lower dry ground)");
        check(g.lakeKeyAt((float)cx, (float)cz) == "starter", "  fishing knows the starter lake (" + g.lakeKeyAt((float)cx, (float)cz) + ")");
        const glm::ivec3 sp = g.spawnPoint(SliceGenerator::SIZE_CHUNKS, SliceGenerator::SIZE_CHUNKS);
        const TerrainColumn sc = g.column(sp.x, sp.z);
        check(sc.waterLevel <= sc.ground, "  you start on dry ground by the starter lake");
        glm::ivec3 gate; int axis = 0;
        bool level = g.gateSite(gate, axis);
        int lo = 1 << 20, hi = -(1 << 20);
        for (int dz = -7; dz <= 7; dz++) for (int dx = -7; dx <= 7; dx++) {
            const TerrainColumn c = g.column(gate.x + dx, gate.z + dz);
            level = level && c.waterLevel <= c.ground;
            lo = std::min(lo, c.ground); hi = std::max(hi, c.ground);
        }
        check(level && hi - lo <= 1 && gate.y == hi, "  the portal stands on a level, dry pad (" + std::to_string(hi - lo) + " voxels from low to high)");
        check(g.placeSites().size() == C.fires.size() + 1 + C.landmarks.size() - (C.park.on ? 1 : 0),
              "  a place for every bonfire, the shack and each landmark (landmark 1 is the ATV park: no post)");
        {   // the ATV park built (worldgen/AtvPark.h, data/registry/atv_park.toml)
            const slice::Park& pk = C.park;
            const atvpark::Layout& L = g.parkLayout();
            check(L.features.size() == 15 && L.w == 640 && L.d == 448, "  atv_park.toml: the planner's sample layout (" + std::to_string(L.features.size()) + " pieces)");
            // the lot level where nothing stands (a corner inside the fence), each piece's shape in the ground
            int flatBad = 0, n = 0;
            for (int z = 4; z < 24; z += 4) for (int x = 300; x < 340; x += 4) {
                const glm::vec2 w = pk.toWorld(glm::vec2((float)x, (float)z + 0.0f));
                if (atvpark::at(L, (float)x, (float)z).h != 0.0f) continue;
                n++; flatBad += g.column((int)w.x, (int)w.y).ground != g.parkLevel();
            }
            int shapeBad = 0, shapes = 0;
            for (const atvpark::Feature& f : L.features) {
                if (f.kind == "bales" || f.kind == "pond") continue;
                const float probe = f.kind == "kicker" || f.kind == "tabletop" || f.kind == "gap" ? atvpark::kickLen(f) - 1.0f : f.kind == "hill" ? f.len + 4.0f : f.kind == "whoops" ? f.period / 2.0f : 0.0f;
                glm::vec2 l(f.x + std::cos(atvpark::radians(f.rot)) * probe, f.z + std::sin(atvpark::radians(f.rot)) * probe);
                if (f.kind == "berm") l = glm::vec2(f.x, f.z) + glm::vec2(std::cos(atvpark::radians(f.rot + f.sweep / 2)), std::sin(atvpark::radians(f.rot + f.sweep / 2))) * (f.r + f.wid - 1.0f);
                const float want = atvpark::at(L, l.x + 0.5f, l.y + 0.5f).h;
                const glm::vec2 w = pk.toWorld(l + 0.5f);
                const int got = g.column((int)std::floor(w.x), (int)std::floor(w.y)).ground - g.parkLevel();
                shapes++; shapeBad += std::abs((float)got - want) > 1.5f;
            }
            const atvpark::Feature* pond = nullptr;
            for (const atvpark::Feature& f : L.features) if (f.kind == "pond") pond = &f;
            const glm::vec2 pw = pond ? pk.toWorld(glm::vec2(pond->x, pond->z)) : glm::vec2(0.0f);
            const TerrainColumn pc = g.column((int)pw.x, (int)pw.y);
            float ry = 0.0f;
            const glm::vec2 out = pk.gate + pk.out() * 20.0f;
            const TerrainColumn gc = g.column((int)out.x, (int)out.y);
            check(pk.on && n > 10 && flatBad == 0 && shapeBad == 0 && pond && pc.waterLevel > pc.ground,
                  "  the ATV park's lot level (" + std::to_string(n - flatBad) + "/" + std::to_string(n) + "), its pieces shaped in (" +
                  std::to_string(shapes - shapeBad) + "/" + std::to_string(shapes) + "), its pond holding water");
            // out of the gate: dry, no step over a voxel, until it's on the road
            bool reached = false, dry = gc.waterLevel <= gc.ground; int steep = 0, prev = g.column((int)pk.gate.x, (int)pk.gate.y).ground, t = 1;
            for (; t < 8 * slice::SAMPLE && !reached; t++) {
                const glm::vec2 p = pk.gate + pk.out() * (float)t;
                const TerrainColumn c = g.column((int)std::floor(p.x), (int)std::floor(p.y));
                dry = dry && c.waterLevel <= c.ground; steep += std::abs(c.ground - prev) > 1; prev = c.ground;
                reached = g.roadAt(p.x, p.y, ry) < slice::ROAD_HALF * 0.5f;
            }
            check(reached && dry && steep == 0, "  a dry driveway out of its gate onto the road (" + std::to_string(t) + " voxels, " + std::to_string(steep) + " steps)");
            int inTrees = 0;
            for (int cz = 0; cz < slice::WORLD / TerrainGenerator::TREE_CELL; cz++)
                for (int cx = 0; cx < slice::WORLD / TerrainGenerator::TREE_CELL; cx++) {
                    const glm::vec2 c((cx + 0.5f) * TerrainGenerator::TREE_CELL, (cz + 0.5f) * TerrainGenerator::TREE_CELL);
                    if (!pk.contains(c, -8.0f)) continue;
                    int wx, wz, type; inTrees += g.treeInCell(cx, cz, wx, wz, type);
                }
            check(inTrees == 0, "  no trees in the park (" + std::to_string(inTrees) + ")");
            // the distant grass stands where the land's top is grass (render/TerrainLight.h's grass channel)
            int roadGrass = 0, wetGrass = 0, dryGrass = 0, plainCells = 0, mapleGrass = 0, mapleCells = 0;
            for (int k = 0; k < slice::G * slice::G; k += 7) {
                const glm::vec2 w = slice::Chart::world(k) + 16.0f;
                const TerrainColumn c = g.column((int)w.x, (int)w.y);
                const bool gr = biomecolors::grassyTop(c.top, c.ground, c.waterLevel);
                float ry = 0.0f;
                if (g.roadAt(w.x, w.y, ry) < slice::ROAD_HALF - 2.0f) roadGrass += gr ? 1 : 0;
                else if (c.waterLevel > c.ground) wetGrass += gr ? 1 : 0;
                else if (C.kindAt(k) == slice::PLAINS) { plainCells++; dryGrass += gr ? 1 : 0; }
                else if (C.kindAt(k) == slice::MAPLE) { mapleCells++; mapleGrass += gr ? 1 : 0; }
            }
            check(mapleGrass * 10 > mapleCells * 7, "  and in the maple forest (" + std::to_string(mapleGrass) + "/" + std::to_string(mapleCells) + ")");
            check(roadGrass == 0 && wetGrass == 0 && dryGrass * 10 > plainCells * 7,
                  "  the distant grass's map: grass on the plains (" + std::to_string(dryGrass) + "/" + std::to_string(plainCells) +
                  "), none on roads or water (" + std::to_string(roadGrass) + ", " + std::to_string(wetGrass) + ")");
        }
        {   // the far view's trees (TerrainGenerator::farTree; render/FarTerrain.h): the maple forest's, with maple leaves
            int trees = 0, leafy = 0, maple = 0; double hs = 0, rs = 0;
            auto isMaple = [](uint16_t id) { return id && gRegistry.get(id).name.find("maple") != std::string::npos; };
            for (int cz = 0; cz < slice::WORLD / TerrainGenerator::TREE_CELL; cz += 3)
                for (int cx = 0; cx < slice::WORLD / TerrainGenerator::TREE_CELL; cx += 3) {
                    TerrainGenerator::FarTree t;
                    if (!g.farTree(cx, cz, t)) continue;
                    trees++; leafy += t.leaf != 0; hs += t.height; rs += t.radius;
                    maple += isMaple(t.leaf);
                }
            check(trees > 1000 && leafy * 10 > trees * 8 && maple * 2 > trees, "  far trees: " + std::to_string(trees) + " sampled, " +
                  std::to_string(leafy) + " with leaves, " + std::to_string(maple) + " of them maples; on average " +
                  std::to_string((int)(hs / std::max(1, trees))) + " tall, reaching " + std::to_string((int)(rs / std::max(1, trees))));
        }
        {   // the roads: packed dirt path (blocks.toml dirt_path, its pattern in data/textures/ground.png)
            const uint16_t path = gRegistry.getIDByName("dirt_path");
            check(path && gRegistry.get(path).ground == 0 && gRegistry.get(path).smooth, "  dirt_path: a smooth block with the path pattern");
            // (its size from the PNG's header: width and height, big-endian, at bytes 16 and 20)
            unsigned char hdr[24] = {};
            std::ifstream png("data/textures/ground.png", std::ios::binary);
            png.read((char*)hdr, 24);
            auto be = [&](int o) { return (int)hdr[o] << 24 | (int)hdr[o + 1] << 16 | (int)hdr[o + 2] << 8 | (int)hdr[o + 3]; };
            const int w = be(16), h = be(20);
            check(png && h > 0 && w == h * GROUND_STYLE_COUNT, "  data/textures/ground.png: a square pattern each (tools/gen_ground_textures.py)");
            int on = 0, dry = 0;
            for (const slice::Road& r : g.map().roads)
                for (size_t i = 0; i < r.pts.size(); i += 3) {
                    const glm::vec2 p = slice::Chart::world(r.pts[i]);
                    const TerrainColumn c = g.column((int)p.x, (int)p.y);
                    if (c.waterLevel > c.ground) continue;
                    dry++; on += c.top == path;
                }
            check(dry > 50 && on * 10 >= dry * 9, "  the roads are dirt path (" + std::to_string(on) + " of " + std::to_string(dry) + " points along them)");
        }
        realm::DungeonKinds kinds;
        kinds.load();
        const realm::DungeonKind* k = kinds.find("vertical_slice");
        check(k && k->type == WorldType::Slice && k->seed == slice::DEFAULT_SEED, "  portals.toml: the Vertical Slice, a trip on its fixed seed");
        check(worldSizeFor(WorldType::Slice, 0) == 128 && worldTypeFromKey("slice") == WorldType::Slice, "  the large island's size, saved as 'slice'");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
