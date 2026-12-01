// Headless checks for Headwater Valley worlds (worldgen/ValleyChart.h,
// worldgen/ValleyGenerator.h): over several seeds the chart has mountains
// round a lower valley, a lake of about the size asked for, one river
// from the lake to the gate in the south whose level never rises, and
// several biomes; the generator's columns put water in the lake and the
// river, start you dry by the river, grow trees, and build chunks.
// Run from the repo root.
#include "TestWorld.h"
#include "worldgen/WorldType.h"
#include "world/Realm.h"
#include <chrono>
#include <cstdio>
#include <set>

using namespace testworld;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }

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
            if (!nearLake || b.y < G - 6 || C.river.pts.size() < 40) riverBad++;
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
        check(riverBad == 0, "the river runs from the lake to the gate in the south");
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
        check(lk.waterLevel > lk.ground + 2 && lk.waterLevel == ValleyGenerator::yOf(C.lakeLevel), "the lake's middle is water at the lake's level");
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
            ValleyGenerator gen(seed * 7919u, ValleyGenerator::SIZE_CHUNKS);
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
            ValleyGenerator gen(seed * 104729u, ValleyGenerator::SIZE_CHUNKS);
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
          for (const auto& s : g42.sites()) std::printf(" %s%d@%d,%d,%d", s.kind == ValleyGenerator::Site::Bonfire ? "fire" : s.kind == ValleyGenerator::Site::Camp ? "camp" : s.kind == ValleyGenerator::Site::Den ? "den" : "grave", s.tier, s.at.x, s.at.y, s.at.z);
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

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
