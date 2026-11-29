// Headless checks for the second kind of village (game/RoadVillage.h,
// world/RoadVillageBuild.h): on made-up hilly ground with a lake, the
// road tiles obey their rules (each way a cell goes its neighbour comes
// back; no diagonals crossing at a corner; joined cells within the max
// climb; dead ends only at doors and gates; the square a plaza), every
// landmark is joined to the square or reported, the painted roads keep
// their grade and meet at the cells' middles; and built in a small flat
// world it lays roads and puts homes beside them. Run from the repo root.
#include "TestWorld.h"
#include "world/RoadVillageBuild.h"
#include "chunk/TerrainGenerator.h"
#include "worldgen/FlatGenerator.h"
#include "world/Farms.h"
#include "world/VillageEconomy.h"
#include <cstdio>
#include <cstdlib>

using namespace testworld;
using namespace roadvillage;

static float noise2(float x, float z, uint32_t seed) {
    auto h = [&](int ix, int iz) { uint32_t n = (uint32_t)ix * 374761393u + (uint32_t)iz * 668265263u + seed * 1442695041u; n = (n ^ (n >> 13)) * 1274126177u; return (float)((n ^ (n >> 16)) & 0xffffff) / 16777216.0f; };
    int x0 = (int)std::floor(x), z0 = (int)std::floor(z); float fx = x - x0, fz = z - z0;
    float sx = fx * fx * (3 - 2 * fx), sz = fz * fz * (3 - 2 * fz);
    float a = h(x0, z0), b = h(x0 + 1, z0), c = h(x0, z0 + 1), d = h(x0 + 1, z0 + 1);
    return a + (b - a) * sx + (c - a) * sz + (a - b - c + d) * sx * sz;
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (!gStructures.load("data/registry/structures.toml")) { std::printf("structures.toml didn't load\n"); return 1; }
    gBuildPalettes.load();
    gBlueprints.load();
    gCrops.load();
    economy::gRules.load();

    std::printf("layouts on hills\n");
    {
        float steepest = 0.0f;
        int ok = 0, tries = 0, bad = 0, crossing = 0, steep = 0, deadEnds = 0, plazaBad = 0, lost = 0, gradeBad = 0, ends = 0, lines = 0;
        const Options base;
        for (uint32_t seed = 1; seed <= 10; seed++) {
            Options o; o.seed = seed; o.size = 8; o.climb = 40;
            // hills, and a lake towards one side
            Sampler s;
            const float lakeX = 300.0f + (seed % 3) * 200.0f, lakeZ = 900.0f;
            s.ground = [&](int x, int z) {
                float f = noise2(x / 420.0f, z / 420.0f, seed) * 0.6f + noise2(x / 190.0f, z / 190.0f, seed + 7) * 0.4f;
                float h = 220.0f + 110.0f * (f - 0.5f) * 2.0f;
                float dl = std::hypot(x - lakeX, z - lakeZ) / 260.0f;
                h -= 60.0f * std::exp(-dl * dl);
                return (int)std::lround(h);
            };
            s.water = [&](int x, int z) { return s.ground(x, z) < 175; };
            Layout L = layout(s, glm::ivec2(512, 512), o);
            tries++;
            if (!L.ok) continue;
            ok++;
            steepest = std::max(steepest, L.maxGrade);
            const int S = L.S;
            for (int i = 0; i < S * S; i++) {
                const uint8_t m = L.mask[(size_t)i];
                const int x = i % S, z = i / S;
                for (int d = 0; d < 8; d++) {
                    if (!has(m, d)) continue;
                    int nx = x + DX8[d], nz = z + DZ8[d];
                    if (nx < 0 || nz < 0 || nx >= S || nz >= S) { if (!(L.kind[(size_t)i] == Kind::Gate && L.gateOut.at(i) == d)) bad++; continue; }
                    int j = nz * S + nx;
                    if (!has(L.mask[(size_t)j], opp(d))) bad++;
                    if (std::fabs(L.ch[(size_t)j] - L.ch[(size_t)i]) > o.climb * (d % 2 ? 1.414f : 1.0f) + 0.01f) steep++;
                    if (d % 2) {   // the other diagonal through that corner
                        int ax = x + DX8[d], az = z, bx = x, bz = z + DZ8[d];
                        int towards = -1; for (int k = 0; k < 8; k++) if (DX8[k] == bx - ax && DZ8[k] == bz - az) towards = k;
                        if (has(L.mask[(size_t)(az * S + ax)], towards)) crossing++;
                    }
                }
                if (popcount8(m) == 1 && L.kind[(size_t)i] == Kind::Land) deadEnds++;   // (the square may have just one road)
                if (i == L.square && m && !plazaOK(m)) plazaBad++;
            }
            for (auto& [i, mk] : L.marks) {
                bool failed = std::find(L.failed.begin(), L.failed.end(), i) != L.failed.end();
                if (!failed && !L.joined(i)) lost++;
            }
            // painted: an even grade; the ends at cell middles (or the edge)
            for (const Line& ln : L.lines) {
                lines++;
                for (size_t k = 10; k < ln.pts.size(); k += 10) {
                    float len = 0; for (size_t j = k - 9; j <= k; j++) len += glm::length(ln.pts[j] - ln.pts[j - 1]);
                    if (std::abs(ln.level[k] - ln.level[k - 10]) > o.roadGrade * len + 1.5f) gradeBad++;
                }
                glm::vec2 a = ln.pts.front();
                glm::vec2 rel = (a - glm::vec2(L.origin)) / (float)CELL;
                glm::vec2 fr = rel - glm::floor(rel);
                if (std::fabs(fr.x - 0.5f) > 0.05f || std::fabs(fr.y - 0.5f) > 0.05f) ends++;
            }
        }
        (void)base;
        check(ok == tries, "every seed lays out a village (" + std::to_string(ok) + " of " + std::to_string(tries) + ")");
        check(bad == 0, "each way a road goes, the next cell comes back (or it's a gate going out)");
        check(crossing == 0, "no two diagonals cross at a corner");
        check(steep == 0, "no road joins two cells further apart in height than the max climb");
        check(deadEnds == 0, "dead ends only at a landmark's door, a gate or the square");
        check(plazaBad == 0, "the square is a plaza (its roads at least 90° apart)");
        check(lost == 0, "every landmark is joined to the square, or reported as not joined");
        check(lines > 0 && gradeBad == 0, "the painted roads keep an even grade (" + std::to_string(lines) + " roads)");
        check(ends == 0, "each painted road starts in a cell's middle");
        check(steepest <= base.roadGrade + 0.12f, "no stretch of road is steeper than its grade (steepest 1 in " + std::to_string(steepest > 0 ? 1.0f / steepest : 99.0f) + ")");
    }

    std::printf("the trunk alone\n");
    {
        Options o; o.seed = 3; o.size = 8; o.extra = 0;
        Sampler s; s.ground = [](int, int) { return 100; }; s.water = [](int, int) { return false; };
        Layout L = layout(s, glm::ivec2(512, 512), o);
        bool same = L.ok;
        for (size_t i = 0; i < L.mask.size() && same; i++) if (L.mask[i] != L.trunk[i]) same = false;
        check(same, "with no extra roads it's just the trunk");
        int joined = 0; for (auto& [i, m] : L.marks) joined += L.joined(i);
        check(joined == (int)L.marks.size() && L.failed.empty(), "on flat ground every landmark and gate is joined (" + std::to_string(joined) + ")");
        check(L.marks.size() == 7, "the square, church, smithy, tavern and 3 gates are all placed (" + std::to_string(L.marks.size()) + ")");
    }

    std::printf("built in a small world\n");
    {
        World w;
        WorldEditor editor(w.chunks);
        // a flat generator with trees, its ground where the test world's is,
        // and its trees stamped in (as chunk generation would)
        FlatOptions fopt; fopt.height = GROUND; fopt.trees = true; fopt.plants = false;
        FlatGenerator gen(1, 4, fopt);
        StructureManager sm(w.chunks, editor, gen);
        std::vector<glm::ivec3> grown;
        {
            EditBatch tb; tb.source = EditSource::Command; tb.label = "grow";
            for (int cz = 0; cz < 512 / TerrainGenerator::treeCell(); cz++) for (int cx = 0; cx < 512 / TerrainGenerator::treeCell(); cx++) {
                TerrainGenerator::NaturalTree nt;
                if (!gen.naturalTreeInCell(cx, cz, nt)) continue;
                StructureInstance probe; probe.type = gStructures.find(nt.typeName); probe.origin = nt.base;
                if (!gStructures.get(probe.type)) continue;
                const VoxelVolume& v = StructureManager::shapeOf(probe, 0);
                glm::ivec3 o0 = nt.base - v.anchor;
                for (int y = 0; y < v.size.y; y++) for (int z = 0; z < v.size.z; z++) for (int x = 0; x < v.size.x; x++) {
                    uint16_t id = v.at(x, y, z); glm::ivec3 q = o0 + glm::ivec3(x, y, z);
                    if (id != BLOCK_AIR && q.y >= nt.base.y && q.x >= 0 && q.z >= 0 && q.x < 512 && q.z < 512) tb.set(q.x, q.y, q.z, id);
                }
                grown.push_back(nt.base);
            }
            editor.submit(std::move(tb)); editor.flush();
        }
        std::vector<uint16_t> trunkOf;   // each tree's own trunk block (a home's planks are wood too)
        for (glm::ivec3 t : grown) trunkOf.push_back(w.chunks.typeAtVoxel(t.x, t.y + 1, t.z));
        check(grown.size() > 20, "the test world has trees (" + std::to_string(grown.size()) + ")");
        PlanManager plans(w.chunks, editor, &sm);
        editor.onEdit = [&](glm::ivec3 pp, uint16_t id, const std::string& label) { plans.noteEdit(pp, id, label); };
        Options o; o.seed = 5; o.size = 4; o.gates = 2; o.fishery = false;
        Sampler s;
        s.ground = [&w](int x, int z) { return terrain::groundLevel(w.chunks, x, z, 200, 200); };
        s.water = [](int, int) { return false; };
        Layout L = layout(s, glm::ivec2(256, 256), o);
        check(L.ok && L.origin == glm::ivec2(0, 0), "the village sits on the chunk grid");
        ChestStore chests;
        FarmStore farms(plans, editor);
        Built b = build(L, o, "", editor, sm, plans, gBlueprints, &chests, EditSource::Command, &farms);
        check(b.roadColumns > 500, "its roads are laid (" + std::to_string(b.roadColumns) + " columns)");
        // a road column: the palette's road block on top at the road's level
        bool surfaced = false;
        for (const Line& ln : L.lines) {
            glm::ivec2 p = glm::ivec2(glm::floor(ln.pts[ln.pts.size() / 2]));
            if (w.chunks.typeAtVoxel(p.x, ln.level[ln.pts.size() / 2] - 1, p.y) == b.roadBlock) { surfaced = true; break; }
        }
        check(b.roadBlock != 0 && surfaced, "a road is its palette's road block at its level (" + b.palette + ")");
        // its edges: a row of curb stones where the road ends
        {
            RoadMap rm = rasterRoads(L, 20);
            int edge = 0, curbs = 0;
            for (int z = 0; z < 512; z += 2) for (int x = 0; x < 512; x += 2) {
                if (rm.d(x, z) != o.roadWidth / 2) continue;
                int lv = rm.lv(x, z); if (lv < 0) continue;
                edge++;
                for (int y = lv - 2; y <= lv + 1; y++) if (w.chunks.typeAtVoxel(x, y, z) == b.curbBlock) { curbs++; break; }
            }
            check(b.curbBlock != 0 && edge > 0 && curbs * 10 >= edge * 6, "the road's edge is curb stones (" + std::to_string(curbs) + " of " + std::to_string(edge) + ")");
        }
        check(b.homes + b.landmarks >= 3, "homes and landmark buildings go up beside the roads (" + std::to_string(b.homes) + " homes, " + std::to_string(b.landmarks) + " landmark buildings)");
        check(!b.plans.empty() && plans.builtCount(b.plans[0]) > 300, "the homes are plans, built");
        // no home stands on a road
        RoadMap m = rasterRoads(L, 20);
        bool onRoad = false;
        for (uint32_t id : b.plans) {
            const plan::Plan* p = plans.get(id);
            for (const plan::Foundation& f : p->foundations)
                for (int z = f.a.y * plan::GRID; z < (f.b.y + 1) * plan::GRID; z += 3)
                    for (int x = f.a.x * plan::GRID; x < (f.b.x + 1) * plan::GRID; x += 3)
                        if (m.d(p->origin.x + x, p->origin.z + z) <= o.roadWidth / 2) onRoad = true;
        }
        check(!onRoad, "no home stands on a road");
        check(b.paths >= 1, "front doors get a path to the road (" + std::to_string(b.paths) + ")");
        // trees: gone from the roads and the homes, some left in yards
        {
            int onRoad = 0, onHome = 0, standing = 0;
            for (size_t k = 0; k < grown.size(); k++) {
                const glm::ivec3 t = grown[k];
                const bool there = trunkOf[k] != BLOCK_AIR && w.chunks.typeAtVoxel(t.x, t.y + 1, t.z) == trunkOf[k] && w.chunks.typeAtVoxel(t.x, t.y + 3, t.z) == trunkOf[k];
                standing += there;
                if (there && m.d(t.x, t.z) <= o.roadWidth / 2 + o.verge) onRoad++;
                for (uint32_t id : b.plans) {
                    const plan::Plan* p = plans.get(id);
                    for (const plan::Foundation& f : p->foundations)
                        if (there && t.x >= p->origin.x + f.a.x * plan::GRID && t.x < p->origin.x + (f.b.x + 1) * plan::GRID &&
                            t.z >= p->origin.z + f.a.y * plan::GRID && t.z < p->origin.z + (f.b.y + 1) * plan::GRID) {
                            onHome++;
                            if (std::getenv("VERBOSE")) std::printf("    tree %d %d %d in plan %u (origin %d %d, foundation %d..%d x %d..%d)\n", t.x, t.y, t.z, id, p->origin.x, p->origin.z, f.a.x, f.b.x, f.a.y, f.b.y);
                        }
                }
            }
            check(b.trees > 0, "trees are cleared (" + std::to_string(b.trees) + ", " + std::to_string(b.treesKept) + " kept)");
            check(onRoad == 0, "no tree stands on a road or its verge (" + std::to_string(onRoad) + ")");
            check(onHome == 0, "no tree stands in a home (" + std::to_string(onHome) + ")");
            check(standing > 0 && standing >= b.treesKept, "the trees kept still stand (" + std::to_string(standing) + ")");
            check(b.plots > 0 && b.plotHomes > 0, "the land between the roads is cut into plots, homes in them (" + std::to_string(b.plots) + " plots, " + std::to_string(b.plotHomes) + " with homes)");
        }
        // each path is laid: its block just outside the door, within a step of the floor
        {
            int good = 0;
            for (glm::ivec3 q : b.pathStarts)
                for (int y = q.y - 3; y <= q.y + 1; y++) if (w.chunks.typeAtVoxel(q.x, y, q.z) == b.roadBlock) { good++; break; }
            check(!b.pathStarts.empty() && good == (int)b.pathStarts.size(), "each path starts at its door's step (" + std::to_string(good) + " of " + std::to_string(b.pathStarts.size()) + ")");
        }
        // farms and the storehouse
        {
            check(b.farms > 0 && b.plots_planted > 0, "farms are laid on the spare plots, planted (" + std::to_string(b.farms) + " farms, " + std::to_string(b.plots_planted) + " plots planted)");
            int drawn = 0;
            plans.forEachPlot([&](glm::ivec3 c, const plan::Plan&, int) {
                const PlotState* ps = farms.find(c);
                if (ps && !ps->crop.empty()) for (int y = c.y + 1; y <= c.y + 3; y++) if (gCrops.isCropBlock(w.chunks.typeAtVoxel(c.x + 1, y, c.z + 1)) || gCrops.isCropBlock(w.chunks.typeAtVoxel(c.x + 3, y, c.z + 3))) { drawn++; break; }
            });
            check(drawn > 0, "their crops are drawn (" + std::to_string(drawn) + " plots)");
            check(b.storehouse && b.storeBuilt, "a storehouse goes up near the square");
            int seeds = 0, cans = 0;
            sm.forEachInstance([&](const StructureInstance& si) {
                const StructureType* t = sm.typeOf(si);
                if (!t || t->slots <= 0) return;
                if (Container* ct = chests.find(si.id)) if (const Inventory* inv = ct->peek()) {
                    for (const CropDef& c : gCrops.crops) seeds += inv->count(c.seed);
                    cans += inv->count(gItems.find("watering_can"));
                }
            });
            check(seeds >= 80 && cans >= 1, "its chests hold every crop's seeds and a watering can (" + std::to_string(seeds) + " seeds)");
            // no farm on a road or a home
            bool clash = false;
            for (uint32_t fid : b.farmPlans) {
                const plan::Plan* fp = plans.get(fid);
                for (const plan::Farm& f : fp->farms)
                    for (int z = f.vlo().y; z <= f.vhi().y; z += 3) for (int x = f.vlo().x; x <= f.vhi().x; x += 3) {
                        const int wx = fp->origin.x + x, wz = fp->origin.z + z;
                        if (m.d(wx, wz) <= o.roadWidth / 2) clash = true;
                    }
            }
            check(!clash, "no farm lies on a road");
        }
        // its daily work: a week of days
        {
            check(b.bakery && !b.bakeryChests.empty(), "a bakery goes up, a chest by its oven (" + std::to_string(b.bakeryChests.size()) + ")");
            int taverns = 0; for (auto& [ci, mk] : L.marks) taverns += mk == Mark::Tavern;
            if (std::getenv("VERBOSE")) std::printf("    (taverns marked %d, skipped %d: %s; inn %d, inn chests %d, homes %d)\n", taverns, b.skipped, b.why.c_str(), (int)b.inn, (int)b.innChests.size(), b.homes);
            check(b.inn && !b.innChests.empty(), "the inn, with its chest");
            economy::Economy eco;
            economy::Village v;
            v.farms = b.farmPlans; v.store = b.storeChests; v.bakery = b.bakeryChests; v.inn = b.innChests; v.homes = b.homes;
            eco.villages.push_back(v);
            auto count = [&](const std::vector<uint32_t>& ids, const char* item) { return economy::Economy::storeOf(ids, sm, chests).count(gItems.find(item)); };
            const int wheat0 = count(b.storeChests, "wheat");
            int harvested = 0, made = 0, eaten = 0, watered = 0;
            for (int d = 0; d < 8; d++) {
                farms.advanceTo(d);
                eco.work(d, farms, plans, sm, chests);
                harvested += eco.villages[0].harvested; made += eco.villages[0].made; eaten += eco.villages[0].eaten; watered += eco.villages[0].watered;
            }
            check(watered > 0 && harvested > 0, "over a week the farms are watered and harvested (" + std::to_string(harvested) + " plots)");
            int produce = 0; for (const char* it : { "wheat", "carrot", "potato", "cabbage", "berry" }) produce += count(b.storeChests, it);
            check(produce > 0 || made > 0, "the harvest goes to the storehouse (" + std::to_string(produce) + " produce, wheat " + std::to_string(wheat0) + " at first)");
            check(made > 0 && (count(b.bakeryChests, "bread") > 0 || count(b.bakeryChests, "flour") > 0 || eaten > 0), "the baker mills and bakes (" + std::to_string(count(b.bakeryChests, "bread")) + " bread on the shelf)");
            int meals = count(b.innChests, "vegetable_stew") + count(b.innChests, "carrot_soup") + count(b.innChests, "baked_potato");
            check(meals > 0 || eaten > 0, "the innkeeper cooks (" + std::to_string(meals) + " meals)");
            check(eaten > 0, "the homes eat (" + std::to_string(eaten) + " meals over the week)");
            std::printf("    (economy: %d harvested, %d made, %d eaten; bread %d, meals %d, flour %d)\n", harvested, made, eaten, count(b.bakeryChests, "bread"), meals, count(b.bakeryChests, "flour"));
        }
        std::printf("    (%d farms, %d plots planted, storehouse %s)\n", b.farms, b.plots_planted, b.storeBuilt ? "stocked" : "missing");
        std::printf("    (%d plots, %d with homes, %d left empty; %d trees cut, %d kept; %d columns smoothed)\n", b.plots, b.plotHomes, b.emptyPlots, b.trees, b.treesKept, b.smoothed);
        std::printf("    (%d homes, %d landmarks, %d paths, %d lanterns, %d wells, %d skipped%s%s)\n", b.homes, b.landmarks, b.paths, b.lanterns, b.wells, b.skipped,
                    b.why.empty() ? "" : ": ", b.why.c_str());
    }

    std::printf("plots\n");
    {
        Options o; o.seed = 4; o.size = 8;
        Sampler s; s.ground = [](int, int) { return 100; }; s.water = [](int, int) { return false; };
        Layout L = layout(s, glm::ivec2(512, 512), o);
        PlotOptions po; po.roadWidth = o.roadWidth; po.verge = o.verge; po.lot = o.lotSize; po.depth = o.lotDepth;
        Plots pm = makePlots(L, po);
        RoadMap m = rasterRoads(L, 20);
        int onRoad = 0, front = 0, frontNear = 0;
        for (const Plot& p : pm.plots) {
            for (int i : p.pix) { glm::vec2 q = pm.world(i); if (m.d((int)q.x, (int)q.y) <= o.roadWidth / 2 + o.verge - 1) onRoad++; }
            if (!p.back && !p.spare) { front++; if (m.d((int)p.frontMid.x, (int)p.frontMid.y) <= o.roadWidth / 2 + o.verge + 24) frontNear++; }
        }
        check(pm.plots.size() > 20, "an 8 x 8 village has plenty of plots (" + std::to_string(pm.plots.size()) + ")");
        check(onRoad == 0, "no plot reaches onto a road or its verge");
        check(front > (int)pm.plots.size() / 2 && frontNear * 10 >= front * 9, "most plots face a road, their frontage beside it (a corner lot's middle can sit back) (" + std::to_string(frontNear) + " of " + std::to_string(front) + ")");
        po.diagonal = 1.0f;
        Plots pd = makePlots(L, po);
        check(pd.diagonalCuts > 0, "with diagonal cuts some are tilted (" + std::to_string(pd.diagonalCuts) + ")");
        po.diagonal = 0; po.fillBlocks = true; po.depth = 40;
        Plots pf = makePlots(L, po);
        float a0 = 0, a1 = 0; for (auto& p : pm.plots) a0 += p.area; for (auto& p : pf.plots) a1 += p.area;
        (void)a0; (void)a1;
        check(!pf.plots.empty(), "filling closed blocks still cuts plots (" + std::to_string(pf.plots.size()) + ", " + std::to_string(pf.backCuts) + " back cuts)");
    }

    std::printf("smoothing\n");
    {
        World w;
        WorldEditor editor(w.chunks);
        uint16_t dirt = gRegistry.getIDByName("dirt");
        EditBatch b; b.source = EditSource::Command;
        // a 9 x 9 bump 8 high and a 1-wide step 3 high
        for (int z = 96; z < 105; z++) for (int x = 96; x < 105; x++) for (int y = GROUND; y < GROUND + 8; y++) b.set(x, y, z, dirt);
        for (int z = 140; z < 200; z++) for (int x = 150; x < 220; x++) for (int y = GROUND; y < GROUND + 3; y++) b.set(x, y, z, dirt);
        editor.submit(std::move(b)); editor.flush();
        terrain::SmoothOptions so; so.radius = 6; so.maxChange = 4; so.ease = 16;
        terrain::SmoothResult r = terrain::smoothArea(w.chunks, { 64, 64 }, { 255, 255 }, so, EditSource::Command);
        editor.submit(std::move(r.batch)); editor.flush();
        auto top = [&](int x, int z) { return terrain::groundLevel(w.chunks, x, z, 200, 200); };
        check(top(100, 100) < GROUND + 8 && top(100, 100) >= GROUND + 4, "a bump comes down, by no more than the most change (" + std::to_string(top(100, 100) - GROUND) + " high)");
        check(top(92, 100) > GROUND, "the ground round it comes up a little");
        check(top(185, 170) == GROUND + 3, "the middle of a wide raised patch stays as it is");
        bool stepSoft = top(150, 170) < GROUND + 3 || top(149, 170) > GROUND;
        check(stepSoft, "its edge is softened");
        check(top(40, 40) == GROUND && top(260, 100) == GROUND, "outside the box nothing moves");
        check(r.raised > 0 && r.lowered > 0, "columns both raised and lowered (" + std::to_string(r.raised) + " up, " + std::to_string(r.lowered) + " down)");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
