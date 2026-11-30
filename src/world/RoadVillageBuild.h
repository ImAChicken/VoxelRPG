#pragma once
// ══════════════════════════════════════════════════════════
// RoadVillageBuild — a road village (game/RoadVillage.h) put in a world
// ══════════════════════════════════════════════════════════
// Planned first (nothing in the world changes until it's worked out):
//   plots      the land between the roads cut into lots (game/RoadPlots.h,
//              recursive splitting); a generated home in each lot on a
//              road (game/HomeGen.h: a family's, a single villager's, a
//              townhouse), the biggest that fits, its front to the road,
//              as near the road as it fits
//   landmarks  each landmark's own building on its cell, facing the
//              nearest road: the church, the tavern hall and the fishery
//              store from the blueprints; the smithy a smith's home
// Then, in order:
//   trees      the generated trees (StructureManager::clearTrees) gone
//              from the roads, their verges, the square and every
//              building with a ring round it; in yards and spare ground
//              only some stay (yardTrees); the wood beyond is left
//   smoothing  the village's ground softened (terrain::smoothArea), not
//              round the trees that stay
//   roads      the painted lines laid: every column within half the
//              road's width of a line goes to that line's level (the
//              nearest line where they meet), topped with the palette's
//              road block, curb stones along each edge; a verge beyond
//              slopes back to the ground
//   buildings  each on the ground levelled under it, its edges sloped
//              back to the ground round it
//   the square the plaza blueprint on the square's cell, a well by it
//   paths      from each home's front door straight out to the road
//   lanterns   along the roads, on the verge
// (Claude, 2026-11-27; plots, trees and smoothing 2026-11-28)
#include "../game/RoadVillage.h"
#include "../game/RoadPlots.h"
#include "Farms.h"
#include "../game/Village.h"
#include "HomeBuild.h"
#include "TerrainOps.h"
#include <unordered_map>

namespace roadvillage {

struct Built {
    int homes = 0, landmarks = 0, roadColumns = 0, paths = 0, lanterns = 0, wells = 0, skipped = 0, trees = 0;
    std::vector<uint32_t> plans;         // the homes' plan ids
    std::string why;
    std::string palette;
    uint16_t roadBlock = 0, curbBlock = 0;
    int plots = 0, plotHomes = 0, emptyPlots = 0, treesKept = 0, smoothed = 0;
    int decorCleared = 0;                       // bushes, fallen logs and stones taken out with the trees
    int farms = 0, plots_planted = 0;           // farms laid (world/Farms.h), their plots planted
    std::vector<uint32_t> farmPlans;            // their plan ids
    bool storehouse = false, storeBuilt = false; // a storehouse planned, built (its chests stocked)
    bool bakery = false, inn = false;           // the baker's home (an oven), the inn (the tavern hall)
    std::vector<uint32_t> storeChests, bakeryChests, innChests;   // for the village's daily work (world/VillageEconomy.h)
    glm::ivec3 center{ 0 };                     // the square
    std::vector<glm::ivec3> pathStarts;     // just outside each front door, at its floor
};

// The roads as a raster: per column near a road, how far to the nearest
// line and that line's level there
struct RoadMap {
    glm::ivec2 lo{ 0 }; int W = 0, H = 0;
    std::vector<uint8_t> dist;           // 255: far
    std::vector<int16_t> level;
    bool in(int x, int z) const { return x >= lo.x && z >= lo.y && x < lo.x + W && z < lo.y + H; }
    int d(int x, int z) const { return in(x, z) ? dist[(size_t)((z - lo.y) * W + x - lo.x)] : 255; }
    int lv(int x, int z) const { return in(x, z) ? level[(size_t)((z - lo.y) * W + x - lo.x)] : -1; }
};
inline RoadMap rasterRoads(const Layout& L, int reach) {
    RoadMap m;
    m.lo = L.origin - glm::ivec2(reach + 2);
    m.W = L.S * CELL + 2 * (reach + 2); m.H = m.W;
    m.dist.assign((size_t)(m.W * m.H), 255);
    m.level.assign((size_t)(m.W * m.H), -1);
    for (const Line& ln : L.lines)
        for (size_t k = 0; k < ln.pts.size(); k++) {
            const glm::vec2 p = ln.pts[k];
            for (int z = (int)std::floor(p.y) - reach; z <= (int)std::floor(p.y) + reach; z++)
                for (int x = (int)std::floor(p.x) - reach; x <= (int)std::floor(p.x) + reach; x++) {
                    if (!m.in(x, z)) continue;
                    float dd = glm::length(glm::vec2((float)x + 0.5f, (float)z + 0.5f) - p);
                    if (dd > (float)reach) continue;
                    size_t i = (size_t)((z - m.lo.y) * m.W + x - m.lo.x);
                    uint8_t di = (uint8_t)std::min(254.0f, std::floor(dd));
                    if (di < m.dist[i]) { m.dist[i] = di; m.level[i] = (int16_t)ln.level[k]; }
                }
        }
    return m;
}

// Lay the roads from the raster, a cell at a time
inline int layRoads(const Layout& L, const RoadMap& m, const Options& o, uint16_t roadId, uint16_t curbId,
                    WorldEditor& editor, const StructureManager& sm, EditSource src) {
    const ChunkManager& w = editor.worldRef();
    terrain::FlattenOptions road;
    road.surface = roadId; road.clearAbove = 16; road.maxFill = 12;
    terrain::FlattenOptions edge = road; edge.surface = curbId;
    road.keep = [&sm](glm::ivec3 p) { const StructureInstance* s = sm.instanceAt(p); return s && !s->natural; };
    terrain::FlattenOptions verge = road; verge.surface = 0;
    const int half = o.roadWidth / 2;
    int columns = 0;
    for (int cz = -1; cz <= L.S; cz++) for (int cx = -1; cx <= L.S; cx++) {
        EditBatch b; b.source = src; b.label = "road"; b.undoable = src == EditSource::Dev || src == EditSource::Command;
        for (int z = L.origin.y + cz * CELL; z < L.origin.y + (cz + 1) * CELL; z++)
            for (int x = L.origin.x + cx * CELL; x < L.origin.x + (cx + 1) * CELL; x++) {
                int d = m.d(x, z);
                if (d > half + o.verge) continue;
                int lv = m.lv(x, z);
                if (lv < 0) continue;
                if (d <= half) {
                    // the outermost voxel each side: the edge stones
                    terrain::levelColumn(w, b, x, z, lv, (o.curb && curbId && d == half) ? edge : road);
                    columns++; continue;
                }
                int old = terrain::groundLevel(w, x, z, lv + road.clearAbove, road.clearAbove + road.maxFill + 1);
                if (old < 0) continue;
                int target = (int)std::lround(lv + (old - lv) * ((float)(d - half) / (float)(o.verge + 1)));
                if (target != old) terrain::levelColumn(w, b, x, z, target, verge);
            }
        if (!b.empty()) { editor.submit(std::move(b)); editor.flush(); }
    }
    return columns;
}

// The storehouse's chests (a blueprint tagged "storage"): the village's
// seeds, a watering can or two, a start of produce. Seeds come only from
// villages for now (Eddie, 2026-11-28); villagers will draw on and fill
// this (the supply chain: farmers, the baker, the innkeeper)
inline int stockStore(const std::vector<uint32_t>& made, StructureManager& sm, ChestStore* chests, uint32_t seed) {
    if (!chests) return 0;
    std::vector<Inventory*> boxes;
    for (uint32_t id : made) {
        const StructureInstance* s = sm.get(id);
        const StructureType* t = s ? sm.typeOf(*s) : nullptr;
        if (!t || t->slots <= 0) continue;
        Container& c = chests->get(id, *t);
        c.makeEmpty();
        boxes.push_back(&c.read());
    }
    if (boxes.empty()) return 0;
    Rng R(seed * 31u + 7u);
    size_t k = 0;
    auto put = [&](const char* item, int n) { uint16_t id = gItems.find(item); if (id && n > 0) { boxes[k % boxes.size()]->add(id, n); k++; } };
    for (const CropDef& c : gCrops.crops) put(gItems.get(c.seed).name.c_str(), 16 + (int)(R() * 16.0f));
    put("watering_can", 2);
    put("fishing_rod", 1);
    put("wheat", 8 + (int)(R() * 12.0f));
    put("potato", (int)(R() * 10.0f));
    put("carrot", (int)(R() * 10.0f));
    return (int)boxes.size();
}

inline Built build(const Layout& L, const Options& o, const std::string& paletteWanted, WorldEditor& editor, StructureManager& sm,
                   PlanManager& plans, const BlueprintLibrary& lib, ChestStore* chests, EditSource src, FarmStore* farms = nullptr) {
    Built out;
    if (!L.ok) { out.why = L.why.empty() ? "no layout" : L.why; return out; }
    const ChunkManager& w = editor.worldRef();
    const int half = o.roadWidth / 2, clearOf = half + o.verge + 3, S0 = L.S;
    RoadMap m = rasterRoads(L, clearOf + 40);
    // ── the palette (one for the whole village, as the old kind)
    village::Options vo; vo.seed = o.seed;
    village::pickPalette(vo, paletteWanted);
    out.palette = vo.style.paletteName;
    // the road's blocks: the palette's road / curb roles, else the options'
    uint16_t roadId = 0, curbId = 0;
    if (const BuildPalette* pal = gBuildPalettes.find(out.palette)) {
        std::string r = pal->spec.block("road"), c = pal->spec.block("curb");
        if (!r.empty()) roadId = gRegistry.getIDByName(r);
        if (!c.empty()) curbId = gRegistry.getIDByName(c);
    }
    if (!roadId) roadId = gRegistry.getIDByName(o.roadBlock);
    if (!roadId) roadId = BLOCK_GRAVEL;
    if (!curbId) curbId = gRegistry.getIDByName(o.curbBlock);
    out.roadBlock = roadId; out.curbBlock = curbId;
    Rng R(o.seed * 7u + 3u);
    auto groundAt = [&](int x, int z) { return terrain::groundLevel(w, x, z, 400, 400); };
    const int S = L.S;
    // ══ the plan first: plots, the buildings in them and the landmarks'
    //    (nothing in the world changes until it's all worked out)
    PlotOptions po;
    po.roadWidth = o.roadWidth; po.verge = o.verge; po.lot = o.lotSize; po.depth = o.lotDepth;
    po.diagonal = o.diagonal; po.fillBlocks = o.fillBlocks; po.seed = o.seed;
    const Plots plotMap = makePlots(L, po);
    out.plots = (int)plotMap.plots.size();
    // the nearest painted road point to a spot
    auto nearestRoad = [&](glm::vec2 c, glm::vec2& at) {
        float best = 1e30f;
        for (const Line& ln : L.lines) for (const glm::vec2& p : ln.pts) { float d = glm::length(p - c); if (d < best) { best = d; at = p; } }
        return best;
    };
    static const int FX[4] = { 0, 1, 0, -1 }, FZ[4] = { -1, 0, 1, 0 };   // N E S W
    auto frontTowards = [](glm::vec2 dv) { return std::fabs(dv.x) > std::fabs(dv.y) ? (dv.x > 0 ? 1 : 3) : (dv.y > 0 ? 2 : 0); };
    struct Pending { int cell = -1, plot = -1; glm::ivec2 lo{ 0 }, size{ 0 }; int front = 0; bool home = false, store = false, bakery = false, inn = false; homegen::Home h; const Blueprint* bp = nullptr; int rot = 0; };
    std::vector<Pending> lots;
    std::vector<std::pair<glm::ivec2, glm::ivec2>> taken;   // lot boxes (lo, hi)
    auto clearOfRoad = [&](glm::ivec2 lo, glm::ivec2 hi) {
        for (int z = lo.y - 2; z <= hi.y + 2; z += 2) for (int x = lo.x - 2; x <= hi.x + 2; x += 2) if (m.d(x, z) <= clearOf) return false;
        for (auto& [a, b] : taken) if (lo.x <= b.x + 6 && a.x <= hi.x + 6 && lo.y <= b.y + 6 && a.y <= hi.y + 6) return false;
        return true;
    };
    auto homeKind = [&](float r) { return r < 0.5f ? homegen::Kind::Family : r < 0.8f ? homegen::Kind::Single : homegen::Kind::Town; };
    // ── each landmark's own building, on its cell, facing the nearest road
    for (int i = 0; i < S * S; i++) {
        if (L.kind[(size_t)i] != Kind::Landmark || L.mask[(size_t)i] == 0) continue;   // not joined: left empty
        const glm::vec2 c = L.cellMid(i);
        glm::vec2 rp;
        if (nearestRoad(c, rp) > CELL * 1.2f) continue;
        const int front = frontTowards(rp - c);
        Pending lot; lot.cell = i; lot.front = front;
        const Mark mk = L.marks.at(i);
        std::string tag = mk == Mark::Church ? "church" : mk == Mark::Tavern ? "hall" : mk == Mark::Fishery ? "storage" : "";
        std::vector<const Blueprint*> bps = tag.empty() ? std::vector<const Blueprint*>{} : lib.withTag(tag);
        if (!bps.empty()) {
            lot.home = false; lot.bp = bps[(size_t)(R() * (float)bps.size()) % bps.size()];
            lot.rot = (front - lot.bp->front + 4) & 3;
            glm::ivec3 sz = lot.bp->sizeTurned(lot.rot);
            lot.size = { sz.x, sz.z };
        } else {
            homegen::Options ho;
            ho.seed = o.seed * 1009u + (uint32_t)i * 31u;
            ho.tries = 30;
            ho.kind = mk == Mark::Smithy ? homegen::Kind::Smith : homegen::Kind::Family;
            ho.lot = (int)(R() * 3.0f) % 3;
            homegen::Result res = homegen::generate(ho);
            if (res.homes.empty()) { out.skipped++; continue; }
            lot.home = true;
            lot.h = homegen::turned(res.homes[0], (front - 2 + 4) & 3);
            lot.size = { lot.h.W * plan::GRID, lot.h.H * plan::GRID };
        }
        // as near the road as it can, clear of it (and its verge), inside the cell
        const glm::ivec2 cellLo(L.origin.x + (i % S) * CELL + 2, L.origin.y + (i / S) * CELL + 2), cellHi = cellLo + glm::ivec2(CELL - 5);
        const glm::ivec2 F(FX[front], FZ[front]);
        bool placed = false;
        for (int t = CELL; t >= -CELL && !placed; t -= 3) {
            glm::vec2 mid = c + glm::vec2(F) * (float)t;
            if (F.x == 0) mid.x = std::clamp(rp.x, (float)cellLo.x + lot.size.x * 0.5f, (float)cellHi.x - lot.size.x * 0.5f);
            else mid.y = std::clamp(rp.y, (float)cellLo.y + lot.size.y * 0.5f, (float)cellHi.y - lot.size.y * 0.5f);
            glm::ivec2 lo = glm::ivec2(glm::floor(mid - glm::vec2(lot.size) * 0.5f));
            if (lot.home) { lo.x = (int)std::floor((float)lo.x / plan::GRID) * plan::GRID; lo.y = (int)std::floor((float)lo.y / plan::GRID) * plan::GRID; }
            glm::ivec2 hi = lo + lot.size - 1;
            if (lo.x < cellLo.x || lo.y < cellLo.y || hi.x > cellHi.x || hi.y > cellHi.y) continue;
            if (!clearOfRoad(lo, hi)) continue;
            lot.lo = lo; placed = true;
        }
        if (!placed) { out.skipped++; continue; }
        taken.push_back({ lot.lo, lot.lo + lot.size - 1 });
        lots.push_back(std::move(lot));
    }
    // ── fitting a building into a plot: its front to the road, as near the
    //    road as it fits, slid along it; snapped to the grid (a home's plan)
    auto fitInPlot = [&](int pid, glm::ivec2 size, int front, bool snap, glm::ivec2& at) {
        const Plot& pl = plotMap.plots[(size_t)pid];
        const glm::ivec2 F(FX[front], FZ[front]), side(-F.y, F.x);
        auto inPlot = [&](glm::ivec2 lo, glm::ivec2 hi) {
            for (int z = lo.y; z <= hi.y + 3; z += 4) for (int x = lo.x; x <= hi.x + 3; x += 4)
                if (plotMap.plotAt(std::min(x, hi.x), std::min(z, hi.y)) != pid) return false;
            return true;
        };
        const float deep = F.x != 0 ? (float)size.x : (float)size.y;
        for (int back = 0; back <= 36; back += 3)
            for (int slide : { 0, -4, 4, -8, 8, -12, 12, -16, 16, -20, 20, -24, 24 }) {
                glm::vec2 mid = pl.frontMid - glm::vec2(F) * (deep * 0.5f + 4.0f + (float)back) + glm::vec2(side) * (float)slide;
                glm::ivec2 lo = glm::ivec2(glm::floor(mid - glm::vec2(size) * 0.5f));
                if (snap) { lo.x = (int)std::floor((float)lo.x / plan::GRID) * plan::GRID; lo.y = (int)std::floor((float)lo.y / plan::GRID) * plan::GRID; }
                const glm::ivec2 hi = lo + size - 1;
                if (!inPlot(lo, hi) || !clearOfRoad(lo, hi)) continue;
                at = lo;
                return true;
            }
        return false;
    };
    std::vector<uint8_t> plotUsed(plotMap.plots.size(), 0);
    // ── the storehouse (the village's seeds and produce, game/Farms.h): in
    //    the road plot nearest the square that it fits
    {
        std::vector<const Blueprint*> stores = lib.withTag("storage");
        const glm::vec2 sq = L.cellMid(L.square);
        std::vector<int> order;
        for (int pid = 0; pid < (int)plotMap.plots.size(); pid++) if (!plotMap.plots[(size_t)pid].back && !plotMap.plots[(size_t)pid].spare) order.push_back(pid);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return glm::length(plotMap.plots[(size_t)a].frontMid - sq) < glm::length(plotMap.plots[(size_t)b].frontMid - sq); });
        for (int pid : order) {
            if (stores.empty()) break;
            const Plot& pl = plotMap.plots[(size_t)pid];
            Pending lot; lot.plot = pid; lot.front = frontTowards(-pl.in); lot.home = false; lot.store = true;
            lot.bp = stores[0];
            lot.rot = (lot.front - lot.bp->front + 4) & 3;
            const glm::ivec3 sz = lot.bp->sizeTurned(lot.rot);
            lot.size = { sz.x, sz.z };
            glm::ivec2 at;
            if (!fitInPlot(pid, lot.size, lot.front, false, at)) continue;
            lot.lo = at;
            taken.push_back({ at, at + lot.size - 1 });
            lots.push_back(std::move(lot));
            plotUsed[(size_t)pid] = 1;
            out.storehouse = true;
            break;
        }
    }
    // ── the bakery (a home with an oven: the baker's) and, when the village
    //    has no tavern, the inn (a townhouse: the innkeeper's), in the road
    //    plots nearest the square that they fit
    bool tavern = false;
    for (const Pending& lp : lots) if (lp.cell >= 0 && L.marks.count(lp.cell) && L.marks.at(lp.cell) == Mark::Tavern) tavern = true;
    for (int which = 0; which < (tavern ? 1 : 2); which++) {
        const glm::vec2 sq = L.cellMid(L.square);
        std::vector<int> order;
        for (int pid = 0; pid < (int)plotMap.plots.size(); pid++)
            if (!plotMap.plots[(size_t)pid].back && !plotMap.plots[(size_t)pid].spare && !plotUsed[(size_t)pid]) order.push_back(pid);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return glm::length(plotMap.plots[(size_t)a].frontMid - sq) < glm::length(plotMap.plots[(size_t)b].frontMid - sq); });
        bool done = false;
        for (int pid : order) {
            if (done) break;
            const int front = frontTowards(-plotMap.plots[(size_t)pid].in);
            for (int size = which ? 2 : 1; size >= 0 && !done; size--) {
                homegen::Options ho;
                ho.seed = o.seed * 1019u + (uint32_t)pid * 41u + (uint32_t)which; ho.tries = 30;
                ho.kind = which ? homegen::Kind::Town : homegen::Kind::Bakery; ho.lot = size;
                homegen::Result res = homegen::generate(ho);
                if (res.homes.empty()) continue;
                Pending lot; lot.plot = pid; lot.front = front; lot.home = true; lot.bakery = which == 0; lot.inn = which == 1;
                lot.h = homegen::turned(res.homes[0], (front - 2 + 4) & 3);
                lot.size = { lot.h.W * plan::GRID, lot.h.H * plan::GRID };
                glm::ivec2 at;
                if (!fitInPlot(pid, lot.size, front, true, at)) continue;
                lot.lo = at;
                taken.push_back({ at, at + lot.size - 1 });
                lots.push_back(std::move(lot));
                plotUsed[(size_t)pid] = 1;
                done = true;
            }
        }
    }
    // ── a home in each other plot on a road: the biggest of its kind that
    //    fits, its front to the road, as near the road as it fits
    for (int pid = 0; pid < (int)plotMap.plots.size(); pid++) {
        const Plot& pl = plotMap.plots[(size_t)pid];
        if (pl.back || pl.spare || plotUsed[(size_t)pid]) continue;
        const int front = frontTowards(-pl.in);
        homegen::Options ho;
        ho.seed = o.seed * 1013u + (uint32_t)pid * 37u;
        ho.tries = 30;
        const homegen::Kind wanted = homeKind(R());
        bool placed = false;
        // the kind it drew, biggest first; then a single villager's, smallest last
        std::vector<std::pair<homegen::Kind, int>> tries = { { wanted, 2 }, { wanted, 1 }, { wanted, 0 } };
        if (wanted != homegen::Kind::Single) for (int sz = 1; sz >= 0; sz--) tries.push_back({ homegen::Kind::Single, sz });
        for (auto [kind, size] : tries) {
            ho.kind = kind; ho.lot = size;
            homegen::Result res = homegen::generate(ho);
            if (res.homes.empty()) continue;
            Pending lot; lot.plot = pid; lot.front = front; lot.home = true;
            lot.h = homegen::turned(res.homes[0], (front - 2 + 4) & 3);
            lot.size = { lot.h.W * plan::GRID, lot.h.H * plan::GRID };
            glm::ivec2 at;
            if (!fitInPlot(pid, lot.size, front, true, at)) continue;
            lot.lo = at;
            taken.push_back({ at, at + lot.size - 1 });
            lots.push_back(std::move(lot));
            placed = true;
            break;
        }
        if (placed) { out.plotHomes++; plotUsed[(size_t)pid] = 1; } else out.emptyPlots++;
    }
    // ── farms: on the spare ground and the road plots left without a
    //    home, the biggest rectangle of whole grid cells that fits in the
    //    plot (2 x 2 to farmMax cells), its gate towards the nearest road
    struct FarmPlan { glm::ivec2 lo, hi; int gate; std::string crop; };
    std::vector<FarmPlan> farmPlans;
    if (o.farms) {
        const int G = plan::GRID;
        int homesPlanned = 0;
        for (const Pending& lp : lots) if (lp.home && lp.cell < 0) homesPlanned++;
        int budget = homesPlanned * o.farmPlotsPerHome + o.farmSpare;
        // the plots nearest the square first
        const glm::vec2 sq = L.cellMid(L.square);
        std::vector<int> order;
        for (int pid = 0; pid < (int)plotMap.plots.size(); pid++) order.push_back(pid);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return glm::length(plotMap.plots[(size_t)a].mid - sq) < glm::length(plotMap.plots[(size_t)b].mid - sq); });
        for (int pid : order) {
            if (budget < 4) break;
            const Plot& pl = plotMap.plots[(size_t)pid];
            if (plotUsed[(size_t)pid] || pl.back) continue;
            // the plot's cells: wholly in it, clear of the road and taken lots
            glm::ivec2 a(1 << 30), b(-(1 << 30));
            for (int i : pl.pix) { glm::vec2 q = plotMap.world(i); a = glm::min(a, glm::ivec2(q)); b = glm::max(b, glm::ivec2(q)); }
            const glm::ivec2 c0((int)std::floor(a.x / (float)G), (int)std::floor(a.y / (float)G)), c1((int)std::floor(b.x / (float)G), (int)std::floor(b.y / (float)G));
            const int W = c1.x - c0.x + 1, D = c1.y - c0.y + 1;
            if (W < 2 || D < 2) continue;
            std::vector<uint8_t> ok((size_t)(W * D), 0);
            for (int cz = 0; cz < D; cz++) for (int cx = 0; cx < W; cx++) {
                const glm::ivec2 lo((c0.x + cx) * G, (c0.y + cz) * G), hi = lo + glm::ivec2(G - 1);
                bool in = true;
                for (int z = lo.y; z <= hi.y + 3 && in; z += 4) for (int x = lo.x; x <= hi.x + 3 && in; x += 4)
                    if (plotMap.plotAt(std::min(x, hi.x), std::min(z, hi.y)) != pid) in = false;
                if (in && !clearOfRoad(lo, hi)) in = false;
                ok[(size_t)(cz * W + cx)] = in;
            }
            // the biggest rectangle of ok cells (small grids: tried every way)
            int best = 0; glm::ivec2 blo(0), bhi(-1);
            for (int z0 = 0; z0 < D; z0++) for (int x0 = 0; x0 < W; x0++) {
                if (!ok[(size_t)(z0 * W + x0)]) continue;
                int maxX = std::min(W, x0 + o.farmMax);
                for (int z1 = z0; z1 < std::min(D, z0 + o.farmMax); z1++) {
                    int x1 = x0;
                    while (x1 < maxX && ok[(size_t)(z1 * W + x1)]) x1++;
                    maxX = std::min(maxX, x1);
                    if (maxX <= x0) break;
                    const int area = (maxX - x0) * (z1 - z0 + 1);
                    if (area > best && area <= budget && maxX - x0 >= 2 && z1 - z0 + 1 >= 2) { best = area; blo = { x0, z0 }; bhi = { maxX - 1, z1 }; }
                }
            }
            if (best < 4) continue;
            FarmPlan fp;
            fp.lo = c0 + blo; fp.hi = c0 + bhi;
            const glm::vec2 mid = (glm::vec2(fp.lo) + glm::vec2(fp.hi + glm::ivec2(1))) * 0.5f * (float)G;
            glm::vec2 rp; nearestRoad(mid, rp);
            const glm::vec2 to = rp - mid;
            const glm::ivec2 n = fp.hi - fp.lo + glm::ivec2(1);
            fp.gate = std::fabs(to.x) * n.y > std::fabs(to.y) * n.x ? (to.x > 0 ? 1 : 3) : (to.y > 0 ? 2 : 0);
            // what it grows: wheat most, the rest for the inn and bakery
            const float r = R();
            fp.crop = r < 0.4f ? "wheat" : r < 0.55f ? "carrot" : r < 0.7f ? "potato" : r < 0.85f ? "cabbage" : "berries";
            taken.push_back({ fp.lo * G, (fp.hi + glm::ivec2(1)) * G - glm::ivec2(1) });
            farmPlans.push_back(fp);
            budget -= best;
            plotUsed[(size_t)pid] = 2;
        }
    }
    // ══ now the world. Trees first: gone from the roads, their verges, the
    //    square, every building and a ring round it; in the plots' yards and
    //    spare ground only some stay (yardTrees); the rest of the wood is left
    const glm::ivec2 vlo = L.origin, vhi = L.origin + glm::ivec2(S * CELL - 1);
    std::vector<glm::ivec3> keptTrees;
    {
        auto onLot = [&](glm::ivec3 b) {
            for (const Pending& lot : lots)
                if (b.x >= lot.lo.x - 8 && b.z >= lot.lo.y - 8 && b.x <= lot.lo.x + lot.size.x + 7 && b.z <= lot.lo.y + lot.size.y + 7) return true;
            for (const auto& fp : farmPlans)
                if (b.x >= fp.lo.x * plan::GRID - 6 && b.z >= fp.lo.y * plan::GRID - 6 && b.x <= (fp.hi.x + 1) * plan::GRID + 5 && b.z <= (fp.hi.y + 1) * plan::GRID + 5) return true;
            return false;
        };
        auto want = [&](glm::ivec3 b) {
            if (m.d(b.x, b.z) <= half + o.verge + 6) return true;
            const int cx = (b.x - L.origin.x) / CELL, cz = (b.z - L.origin.y) / CELL;
            if (b.x >= L.origin.x && b.z >= L.origin.y && cx < S && cz < S && cz * S + cx == L.square) return true;
            if (onLot(b)) return true;
            if (plotMap.plotAt(b.x, b.z) >= 0) {
                uint32_t hsh = (uint32_t)b.x * 73856093u ^ (uint32_t)b.z * 19349663u ^ o.seed * 83492791u;
                hsh = (hsh ^ (hsh >> 13)) * 1274126177u;
                return (float)((hsh ^ (hsh >> 16)) & 0xffff) / 65536.0f >= o.yardTrees;
            }
            return false;
        };
        out.trees = sm.clearTrees(vlo - glm::ivec2(8), vhi + glm::ivec2(8), want, src, "village trees", &keptTrees);
        out.decorCleared = sm.lastDecorCleared;
        editor.flush();
        out.treesKept = (int)keptTrees.size();
    }
    // ── the ground softened (before the roads and lots, so they cut and fill less)
    if (o.smooth) {
        std::unordered_map<int64_t, std::vector<glm::ivec2>> nearTree;   // 32 voxel buckets
        auto bk = [](int x, int z) { return ((int64_t)(x >> 5) << 32) ^ (int64_t)(uint32_t)(z >> 5); };
        for (const glm::ivec3& t : keptTrees) nearTree[bk(t.x, t.z)].push_back({ t.x, t.z });
        terrain::SmoothOptions so;
        so.radius = o.smoothRadius; so.maxChange = o.smoothMax; so.ease = 32;
        so.probe = (int)L.ch[(size_t)L.square] + 60;
        if (uint16_t litter = gRegistry.getIDByName("leaf_litter"), grass = gRegistry.getIDByName("grass"); litter && grass) so.retop.push_back({ litter, grass });
        so.keep = [&sm](glm::ivec3 q) { const StructureInstance* s = sm.instanceAt(q); return s && !s->natural; };
        so.weight = [&](int x, int z) {
            // the ground round a tree that stays isn't moved (its trunk would float or sink)
            float k = 1.0f;
            for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
                auto it = nearTree.find(bk(x + dx * 32, z + dz * 32));
                if (it == nearTree.end()) continue;
                for (const glm::ivec2& t : it->second) {
                    const float d = glm::length(glm::vec2((float)(x - t.x), (float)(z - t.y)));
                    k = std::min(k, std::clamp((d - 6.0f) / 6.0f, 0.0f, 1.0f));
                }
            }
            return k;
        };
        terrain::SmoothResult sr = terrain::smoothArea(w, vlo, vhi, so, src, "village ground");
        out.smoothed = sr.columns;
        if (!sr.batch.empty()) { editor.submit(std::move(sr.batch)); editor.flush(); }
    }
    // ── roads
    out.roadColumns = layRoads(L, m, o, roadId, curbId, editor, sm, src);
    // ── lots
    terrain::FlattenOptions flat;
    flat.feather = 8; flat.clearAbove = 60; flat.maxFill = 30;
    flat.keep = [&](glm::ivec3 p) {
        if (m.d(p.x, p.z) <= half + o.verge) return true;   // the road and its verge stay
        const StructureInstance* s = sm.instanceAt(p); return s && !s->natural;
    };
    for (Pending& lot : lots) {
        const glm::ivec2 lo = lot.lo, hi = lot.lo + lot.size - 1;
        // the level: the middle height of the ground under it
        std::vector<int> g;
        for (int z = lo.y; z <= hi.y; z += 4) for (int x = lo.x; x <= hi.x; x += 4) { int h = groundAt(x, z); if (h >= 0) g.push_back(h); }
        if (g.empty()) { out.skipped++; continue; }
        std::sort(g.begin(), g.end());
        const int level = g[g.size() / 2];
        // trees and rocks on it go first
        std::vector<uint32_t> clearIds;
        sm.forEachInstance([&](const StructureInstance& s) {
            if (s.natural && s.origin.x >= lo.x - 4 && s.origin.x <= hi.x + 4 && s.origin.z >= lo.y - 4 && s.origin.z <= hi.y + 4) clearIds.push_back(s.id);
        });
        for (uint32_t id : clearIds) sm.remove(id, src);
        editor.submit(terrain::flatten(w, lo, hi, level, flat, src, "lot"));
        editor.flush();
        if (lot.home) {
            int furn = 0;
            uint32_t id = homegen::build(lot.h, glm::ivec3(lo.x, level, lo.y), out.palette, plans, &sm, &furn);
            if (!id) { out.skipped++; continue; }
            out.plans.push_back(id);
            if (lot.cell >= 0) out.landmarks++; else out.homes++;
            if (lot.bakery || lot.inn) {
                // a chest for what it makes (bread and pies; the inn's meals), beside its oven or hearth
                const uint16_t station = gStructures.find(lot.bakery ? "oven" : "hearth"), chestT = gStructures.find("wooden_chest");
                std::vector<uint32_t>& to = lot.bakery ? out.bakeryChests : out.innChests;
                const StructureInstance* ov = nullptr;
                sm.forEachInstance([&](const StructureInstance& si) {
                    if (si.type == station && si.origin.x >= lo.x && si.origin.x <= hi.x && si.origin.z >= lo.y && si.origin.z <= hi.y) ov = &si;
                });
                if (ov && chestT) {
                    glm::ivec3 olo, ohi; sm.bounds(*ov, olo, ohi);
                    const glm::ivec3 tries[] = { { ohi.x + 2, olo.y, olo.z }, { olo.x - 8, olo.y, olo.z }, { olo.x, olo.y, ohi.z + 2 }, { olo.x, olo.y, olo.z - 7 },
                                                 { ohi.x + 2, olo.y, ohi.z - 4 }, { olo.x - 8, olo.y, ohi.z - 4 } };
                    for (glm::ivec3 at : tries) {
                        for (int rot = 0; rot < 4 && to.empty(); rot++) {
                            if (!sm.checkPlace(chestT, at, rot, false).empty()) continue;
                            if (StructureInstance* ci = sm.place(chestT, at, rot, src, 0)) {
                                if (chests) chests->makeEmpty(ci->id, *gStructures.get(chestT));
                                to.push_back(ci->id);
                            }
                        }
                        if (!to.empty()) break;
                    }
                }
                if (to.empty() && chestT) {
                    // else the first free spot on its ground floor, inside
                    const int fy = plans.get(id) ? plans.get(id)->levelY(0) : level;
                    for (int z = lo.y + 4; z <= hi.y - 6 && to.empty(); z += 3)
                        for (int x = lo.x + 4; x <= hi.x - 6 && to.empty(); x += 3) {
                            if (!sm.checkPlace(chestT, { x, fy, z }, 0, false).empty()) continue;
                            if (StructureInstance* ci = sm.place(chestT, { x, fy, z }, 0, src, 0)) {
                                if (chests) chests->makeEmpty(ci->id, *gStructures.get(chestT));
                                to.push_back(ci->id);
                            }
                        }
                }
                if (lot.bakery) out.bakery = true; else out.inn = true;
            }
            // a path from the front door straight out to the road
            const plan::Plan* p = plans.get(id);
            for (const homegen::Door& d : lot.h.floors[0].doors) {
                if (!d.front || d.wide) continue;
                const int G = plan::GRID;
                float ax = 0, az = 0;
                for (const homegen::Edge& e : d.run) { ax += (float)e.x + 0.5f + homegen::DX[e.d] * 0.5f; az += (float)e.y + 0.5f + homegen::DY[e.d] * 0.5f; }
                ax /= (float)d.run.size(); az /= (float)d.run.size();
                const int dir = d.run[0].d;
                glm::ivec2 a((int)std::floor(p->origin.x + ax * G), (int)std::floor(p->origin.z + az * G));
                a += glm::ivec2(homegen::DX[dir], homegen::DY[dir]) * 2;
                glm::ivec2 b = a;
                for (int s2 = 0; s2 < 80 && m.d(b.x, b.y) > half; s2++) b += glm::ivec2(homegen::DX[dir], homegen::DY[dir]);
                if (m.d(b.x, b.y) > half || b == a) break;
                terrain::FlattenOptions fo; fo.surface = roadId; fo.clearAbove = 16; fo.maxFill = 12;
                fo.keep = [&sm](glm::ivec3 q) { const StructureInstance* s = sm.instanceAt(q); return s && !s->natural; };
                // its ground looked for from just over the door and the road (from y 400 it never reached it)
                const int probe = std::max(p->levelY(0), m.lv(b.x, b.y)) + 40;
                std::vector<int> lv = terrain::stripProfile(w, a, b, o.pathWidth, probe, 1, 1.0f, p->levelY(0), m.lv(b.x, b.y));
                editor.submit(terrain::layStrip(w, a, b, o.pathWidth, lv, 1, fo, src, "path"));
                editor.flush();
                out.paths++;
                out.pathStarts.push_back(glm::ivec3(a.x, p->levelY(0), a.y));
                break;
            }
        } else {
            BlueprintStyle style = vo.style;
            std::string own = village::paletteFor(*lot.bp);
            if (const BuildPalette* pal = own.empty() ? nullptr : gBuildPalettes.find(own)) { style.palette = pal->spec; style.paletteName = pal->name; }
            glm::ivec3 at(lo.x, level - style.sink, lo.y);
            auto placements = lot.bp->plan(at, lot.rot, &style);
            std::string bad = Blueprint::check(sm, placements, true);
            if (!bad.empty()) { out.skipped++; if (out.why.empty()) out.why = lot.bp->name + ": " + bad; continue; }
            std::string why;
            auto made = lot.bp->paste(sm, editor, chests, placements, src, &style, &why);
            if (made.empty()) { out.skipped++; continue; }
            auto chestsIn = [&](std::vector<uint32_t>& to) {
                for (uint32_t mid : made) { const StructureInstance* si = sm.get(mid); const StructureType* t = si ? sm.typeOf(*si) : nullptr; if (t && t->slots > 0) to.push_back(mid); }
            };
            if (lot.store) { stockStore(made, sm, chests, o.seed); out.storeBuilt = true; chestsIn(out.storeChests); }
            else {
                out.landmarks++;
                if (lot.cell >= 0 && L.marks.count(lot.cell) && L.marks.at(lot.cell) == Mark::Tavern) {   // the inn
                    chestsIn(out.innChests);
                    if (chests) for (uint32_t cid : out.innChests) if (const StructureInstance* si = sm.get(cid)) chests->makeEmpty(cid, *sm.typeOf(*si));
                    out.inn = true;
                }
            }
        }
    }
    // ── the farms, planted (each a crop; some way grown, watered today)
    for (const auto& fp : farmPlans) {
        std::vector<int> g;
        for (int z = fp.lo.y * plan::GRID; z < (fp.hi.y + 1) * plan::GRID; z += 4)
            for (int x = fp.lo.x * plan::GRID; x < (fp.hi.x + 1) * plan::GRID; x += 4) { int h = groundAt(x, z); if (h >= 0) g.push_back(h); }
        if (g.empty()) continue;
        std::sort(g.begin(), g.end());
        const uint32_t id = plans.addFarm(fp.lo, fp.hi, g[g.size() / 2], fp.gate, out.palette);
        editor.flush();
        if (!id) continue;
        out.farms++;
        out.farmPlans.push_back(id);
        if (!farms) continue;
        const CropDef* c = gCrops.find(fp.crop);
        plans.forEachPlot([&](glm::ivec3 corner, const plan::Plan& p, int) {
            if (p.id != id || !c) return;
            if (R() < 0.12f) return;                                   // (a few left empty)
            farms->plant(corner, c->id);
            farms->state(corner).grown = (int)(R() * (float)(c->days + 1));
            if (R() < 0.6f) farms->water(corner);
            out.plots_planted++;
        });
    }
    if (farms) { farms->sync(); editor.flush(); }
    // ── the square: the plaza on its cell, a well beside it
    {
        const glm::vec2 c = L.cellMid(L.square);
        std::vector<const Blueprint*> plazas = lib.withTag("plaza");
        int level = m.lv((int)c.x, (int)c.y);
        if (level < 0) level = groundAt((int)c.x, (int)c.y);
        out.center = glm::ivec3((int)c.x, level, (int)c.y);
        if (!plazas.empty() && level >= 0) {
            const Blueprint* sq = plazas[(size_t)(R() * (float)plazas.size()) % plazas.size()];
            glm::ivec3 sz = sq->sizeTurned(0);
            BlueprintStyle style = vo.style;
            glm::ivec3 at((int)c.x - sz.x / 2, level - style.sink, (int)c.y - sz.z / 2);
            auto placements = sq->plan(at, 0, &style);
            if (Blueprint::check(sm, placements, true).empty()) {
                std::string why;
                if (!sq->paste(sm, editor, chests, placements, src, &style, &why).empty()) out.landmarks++;
            }
        }
        uint16_t well = gStructures.find("well");
        if (well && level >= 0) {
            StructureInstance probe; probe.type = well; probe.rot = 0;
            const VoxelVolume& v = StructureManager::shapeOf(probe, 0);
            for (int tries = 0; tries < 8; tries++) {
                float a = (float)tries * 0.785f + 0.4f;
                glm::ivec2 lo((int)(c.x + std::cos(a) * 26.0f), (int)(c.y + std::sin(a) * 26.0f));
                int top = -1;
                for (int z = 0; z < v.size.z; z++) for (int x = 0; x < v.size.x; x++) top = std::max(top, groundAt(lo.x + x, lo.y + z));
                if (top < 0) continue;
                glm::ivec3 origin = glm::ivec3(lo.x, top, lo.y) + v.anchor;
                if (!sm.checkPlace(well, origin, 0, false).empty()) continue;
                if (sm.place(well, origin, 0, src, 0)) { out.wells++; break; }
            }
        }
    }
    // ── lanterns along the roads, on the verge
    if (uint16_t post = gStructures.find("lantern_post")) {
        StructureInstance probe; probe.type = post; probe.rot = 0;
        const VoxelVolume& v = StructureManager::shapeOf(probe, 0);
        for (const Line& ln : L.lines) {
            float run = 20.0f;
            for (size_t k = 1; k < ln.pts.size(); k++) {
                run += glm::length(ln.pts[k] - ln.pts[k - 1]);
                if (run < 44.0f) continue;
                glm::vec2 t = glm::normalize(ln.pts[k] - ln.pts[k - 1] + glm::vec2(1e-4f));
                glm::vec2 side(-t.y, t.x);
                glm::vec2 at = ln.pts[k] + side * (float)(half + 2) * ((ln.pts.size() + k) % 2 ? 1.0f : -1.0f);
                glm::ivec2 lo = glm::ivec2(glm::floor(at)) - glm::ivec2(v.size.x / 2, v.size.z / 2);
                if (m.d(lo.x, lo.y) <= half) continue;
                int top = groundAt(lo.x, lo.y);
                if (top < 0) continue;
                glm::ivec3 origin = glm::ivec3(lo.x, top, lo.y) + v.anchor;
                if (!sm.checkPlace(post, origin, 0, false).empty()) continue;
                if (sm.place(post, origin, 0, src, 0)) { out.lanterns++; run = 0.0f; }
            }
        }
    }
    editor.flush();
    return out;
}

} // namespace roadvillage
