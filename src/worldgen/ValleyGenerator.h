#pragma once
#include "../chunk/TerrainGenerator.h"
#include "../voxel/VoxelRegistry.h"
#include "BiomeTable.h"
#include "ValleyChart.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// Headwater Valley worlds
// ══════════════════════════════════════════════════════════
// A valley ringed by mountains, one river winding up from the gate in
// the south to a high lake in the north (worldgen/ValleyChart.h plans
// it; Eddie, 2026-11-29). This turns the chart into columns:
//   ground     the chart's height (bilinear between samples, 12 voxels
//              apart in a 24-chunk world) on a world y scale, with fine
//              noise on top: a little on the valley floor, a lot on the
//              mountains
//   the lake   its samples (smoothed) hold water at the lake's level,
//              deeper towards the middle, a sandy shore round it
//   rivers     cut in exactly, per column, from the river's line (not the
//              chart's samples): water within its half width (wider
//              downstream) at its level, the bed deeper in the middle, the
//              banks sloping up to the land; waterfalls where its level
//              steps down. Tributaries the same, narrower
//   biomes     the chart's cells: their top blocks, and the island
//              world's biome for what grows (decorations.toml trees,
//              plants, bushes): pine forest, old wood, birch glades,
//              meadow, scrub, fen, lakeshore, heath, crags, snow peaks
//   spawn      by the river just inside the gate
// The climb (Eddie, 2026-12-01): four tiers by how far up the river a
// place is (Chart::tierAt): 1 Foothills at the gate, 2 Woods, 3
// Highlands, 4 Headwaters (the upper river and the lake). Better fish
// higher up (fish.toml tiers), a bonfire at the start of each tier (rest
// there: it's where you come back), camps and dens by the water, harder
// the higher (sites(); GameSession::tickValley places them).
// Erosion carves the land (ValleyChart erode), and the river runs
// through rocky gorges round its waterfalls and here and there higher
// up; steep ground shows bare rock, mossy in the woods, lichened up high.
// (Claude, 2026-11-29; the climb and erosion 2026-12-01)
class ValleyGenerator : public TerrainGenerator {
public:
    static constexpr int SIZE_CHUNKS = 24;
    static constexpr int Y0 = 100, YS = 520;    // world y = Y0 + chart height * YS
    static constexpr float RIVER_WIDTH = 0.55f;  // the river as cut: this share of the chart's width

    ValleyGenerator(uint64_t seed, int sizeChunks)
        : TerrainGenerator((int)(seed % 1000000)), size(sizeChunks), fine((uint32_t)(seed * 2654435761u + 99u)) {
        valley::Params P;
        P.seed = (uint32_t)(seed % 1000000007ull) + 1u;
        P.tiers = TIERS;
        chart = valley::build(P);
        V = (float)size * VOXEL_DIM / valley::Chart::G;
        lakeF.assign(chart.lake.begin(), chart.lake.end());
        lakeY = yOf(chart.lakeLevel);
        lakeDistance();
        indexWater();
        landmarkScale = 0.0f;                    // (the valley's own landmarks come later)
        hasGate = findGate(gateAt, gateAxis);    // (worked out once: trees keep clear of it)
        findSites();
    }
    static constexpr int TIERS = 4;
    static const char* tierName(int t) {
        static const char* N[] = { "", "the Foothills", "the Woods", "the Highlands", "the Headwaters" };
        return t >= 1 && t <= TIERS ? N[t] : "";
    }
    int climbTier(int wx, int wz) const override { return chart.tierAt(sampleAt(wx, wz)); }
    // What water's here, for fishing: the lake, else the river (and its tributaries)
    std::string waterKindAt(float wx, float wz) const { return chart.at(lakeF, wx / V, wz / V) > 0.35f ? "lake" : "river"; }

    // ── The climb's places ────────────────────────────────
    //   Bonfire  the start of each tier, by the river (rest: come back here)
    //   Camp     a bandit camp on good water (tiers 2..4, harder higher)
    //   Den      slimes by the water (tiers 1..2)
    //   Grave    the restless dead (tiers 3..4)
    struct Site { enum Kind : uint8_t { Bonfire, Camp, Den, Grave } kind; int tier = 1; glm::ivec3 at{ 0 }; };
    const std::vector<Site>& sites() const { return siteList; }

    const valley::Chart& map() const { return chart; }
    static int yOf(float h) { return Y0 + (int)std::lround(h * YS); }
    float voxelsPerSample() const { return V; }

    // ── What's near the water ─────────────────────────────
    struct WaterHit { float d = 1e9f; float level = 0; float w = 0; bool trib = false; glm::vec2 dir{ 0 }; float t = 0;
                      float lip = -1e9f; };   // the highest water level within a few voxels (a bank's lip stands above it)
    WaterHit nearestWater(float wx, float wz) const {
        WaterHit best;
        const int bx = (int)std::floor(wx / BUCKET), bz = (int)std::floor(wz / BUCKET);
        auto it = buckets.find(key(bx, bz));
        if (it == buckets.end()) return best;
        const glm::vec2 p(wx, wz);
        for (int si : it->second) {
            const Seg& s = segs[(size_t)si];
            const glm::vec2 ab = s.b - s.a;
            const float L2 = glm::dot(ab, ab);
            float t = L2 > 0 ? glm::dot(p - s.a, ab) / L2 : 0.0f;
            t = std::clamp(t, 0.0f, 1.0f);
            const float d = glm::length(s.a + ab * t - p);
            const float w = s.wa + (s.wb - s.wa) * t;
            if (d - w < 8.0f) best.lip = std::max(best.lip, s.la + (s.lb - s.la) * t);
            // the nearest by how far outside its own width (a wide river wins over a narrow tributary)
            if (d - w < best.d - best.w) {
                best.d = d; best.w = w; best.level = s.la + (s.lb - s.la) * t; best.trib = s.trib;
                best.dir = L2 > 0 ? ab / std::sqrt(L2) : glm::vec2(0); best.t = s.ta + (s.tb - s.ta) * t;
            }
        }
        return best;
    }

    TerrainColumn column(int wx, int wz) const override {
        TerrainColumn c;
        c.subDepth = DIRT_DEPTH;
        const float cx = (wx + 0.5f) / V, cz = (wz + 0.5f) / V;
        const float h = chart.at(chart.H, cx, cz);
        const int si = std::clamp((int)cz, 0, valley::Chart::G - 1) * valley::Chart::G + std::clamp((int)cx, 0, valley::Chart::G - 1);
        const int biome = chart.biomeAt(si);
        // the land, with fine detail: a little on the floor, a lot on the mountains
        const float mount = valley::smooth(0.35f, 0.75f, h);
        float y = (float)Y0 + h * YS
                + fine.fbm(wx / 48.0f, wz / 48.0f, 3) * (2.0f + 10.0f * mount)
                + (fine.ridged(wx / 90.0f, wz / 90.0f, 3) - 0.5f) * 30.0f * mount;
        // slope (voxels up per voxel across), from the chart
        const float gx = (chart.at(chart.H, cx + 1, cz) - chart.at(chart.H, cx - 1, cz)) * YS / (2 * V);
        const float gz = (chart.at(chart.H, cx, cz + 1) - chart.at(chart.H, cx, cz - 1)) * YS / (2 * V);
        const float slope = std::sqrt(gx * gx + gz * gz);
        float ground = y;
        c.top = BLOCK_GRASS; c.sub = BLOCK_DIRT; c.deep = BLOCK_STONE;
        bool wet = false, shore = false, bank = false;
        float gorge = 0.0f;
        bool gorgeWall = false;
        // the lake
        const float lk = chart.at(lakeF, cx, cz);
        if (lk > 0.5f) {
            ground = std::min(ground, (float)lakeY - (2.0f + (lk - 0.5f) * 2.0f * 14.0f));
            c.waterLevel = lakeY; wet = true;
        } else if (lk > 0.2f) {
            ground = std::min(ground, (float)lakeY + (0.5f - lk) * 40.0f);
            shore = true;
        }
        // round the lake the ground never dips below its water (no wall of water at the shore),
        // and land lower than the lake rises to it gently, over about SHORE_RAMP voxels, instead
        // of standing a one-voxel lip on a cliff (a dike) (2026-11-30, Claude)
        if (lk > 0.02f && lk <= 0.5f) ground = std::max(ground, (float)lakeY + 1.0f);
        else if (lk <= 0.02f) {
            const float dv = std::max(0.0f, chart.at(lakeD, cx, cz) - 0.5f) * V;   // voxels from the shore
            const float lift = (float)lakeY + 1.0f - ground;
            if (dv < SHORE_RAMP && lift > 0) {
                const float g = 1.0f - valley::smooth(0.0f, 1.0f, dv / SHORE_RAMP);   // 1 at the shore .. 0 at the ramp's end
                ground += lift * g;
            }
        }
        // rivers, cut in exactly
        if (lk <= 0.5f) {
            const WaterHit w = nearestWater((float)wx + 0.5f, (float)wz + 0.5f);
            if (w.d < 1e8f) {
                const float L = (float)Y0 + w.level * YS;
                if (w.d < w.w) {
                    const float depth = (w.trib ? 1.0f : 1.5f) + (w.trib ? 1.0f : 3.0f) * (1.0f - w.d / w.w);
                    ground = std::min(ground, L - depth);
                    c.waterLevel = (int)std::floor(L) + 1; wet = true;   // (its top voxel at floor(L))
                } else {
                    const float out = w.d - w.w;
                    // a gorge: the banks stand up as rock where the river cuts down through a step
                    gorge = w.trib ? 0.0f : gorgeAt(w.t, wx, wz);
                    const float bankY = L + 0.5f + out * (0.45f + 2.4f * gorge) + out * out * 0.004f;
                    gorgeWall = gorge > 0.25f && out < 3.0f + 16.0f * gorge && std::min(ground, bankY) - L > 2.0f + out * 1.1f;
                    if (bankY < ground) ground = bankY;
                    // a bank is never below its water (no wall of water); a lip a voxel up
                    if (out < 6.0f && !(lk > 0.02f)) ground = std::max(ground, std::floor((float)Y0 + std::max(w.level, w.lip) * YS) + 2.0f);
                    if (out < 3.0f) bank = true;
                }
            }
        }
        c.ground = (int)std::floor(ground);
        if (wet && c.waterLevel <= c.ground) c.waterLevel = c.ground + 1;
        // top blocks by biome, slope and height
        c.eco = ecoOf(biome);
        switch (biome) {
        case valley::PEAK:  c.top = BLOCK_SNOW; c.sub = BLOCK_STONE; c.subDepth = 2; break;
        case valley::CRAG:  c.top = fine.n2(wx / 9.0f, wz / 9.0f) > 0.2f ? BLOCK_GRAVEL : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 3; break;
        case valley::FEN:   if (fine.n2(wx / 14.0f, wz / 14.0f) > 0.15f) c.top = BLOCK_MUD; break;
        default: break;
        }
        // bare rock where it's steep: grey stone, mossy in the woods' shade, lichen up high
        // (the Northeast's worn granite more than one bare grey)
        const float rn = fine.n2(wx / 6.0f + 3.3f, wz / 6.0f - 1.7f);
        auto rock = [&]() -> uint16_t {
            if (biome == valley::PINE || biome == valley::OLDWOOD || biome == valley::BIRCH) return rn > 0.15f ? rockMoss() : BLOCK_STONE;
            if (biome == valley::HEATH || biome == valley::CRAG) return rn > 0.25f ? rockLichen() : BLOCK_STONE;
            return rn > 0.45f ? rockLichen() : BLOCK_STONE;
        };
        if (slope > 1.4f) { c.top = rock(); c.sub = BLOCK_STONE; c.subDepth = 2; }
        else if (slope > 1.0f && c.top == BLOCK_GRASS) { c.top = fine.n2(wx / 7.0f, wz / 7.0f) > 0.0f ? rock() : BLOCK_GRAVEL; }
        if (c.ground > yOf(0.86f) + (int)(fine.n2(wx / 30.0f, wz / 30.0f) * 20) && slope < 1.3f) c.top = BLOCK_SNOW;
        if (wet) { c.top = c.waterLevel - c.ground > 3 ? BLOCK_GRAVEL : BLOCK_SAND; c.sub = BLOCK_GRAVEL; c.subDepth = 2; }
        else if (shore) { c.top = lk > 0.35f ? BLOCK_SAND : (fine.n2(wx / 6.0f, wz / 6.0f) > 0.3f ? BLOCK_GRAVEL : c.top); }
        else if (bank && c.top == BLOCK_GRASS) { c.top = fine.n2(wx / 5.0f, wz / 5.0f) > 0.25f ? BLOCK_GRAVEL : BLOCK_GRASS; }
        if (!wet && gorgeWall) { c.top = rock(); c.sub = BLOCK_STONE; c.subDepth = 1; }   // a gorge's walls
        return c;
    }
    int getSurfaceY(int wx, int wz) const override { return column(wx, wz).ground; }

    float forestCover(int wx, int wz) const override {
        const int si = sampleAt(wx, wz);
        return treeShare(chart.biomeAt(si));
    }
    glm::vec2 flowAt(int wx, int wz) const override {
        const WaterHit w = nearestWater((float)wx + 0.5f, (float)wz + 0.5f);
        if (w.d >= w.w + 1.0f) return glm::vec2(0.0f);
        return w.dir * (w.trib ? 0.45f : 0.6f);
    }
    // by the river, a little way in from the gate, on its drier bank
    glm::vec3 spawnSpot() const {
        const valley::Line& r = chart.river;
        const float total = r.arc.back();
        size_t k = r.pts.size() - 1;
        while (k > 0 && r.arc[k] > total * 0.93f) k--;
        const glm::vec2 a = r.pts[k > 2 ? k - 2 : 0], b = r.pts[std::min(r.pts.size() - 1, k + 2)];
        glm::vec2 dir = b - a; dir = glm::length(dir) > 0 ? glm::normalize(dir) : glm::vec2(0, 1);
        const glm::vec2 side(-dir.y, dir.x);
        const float off = r.width[k] * RIVER_WIDTH + 1.2f;   // (in samples: just past the water as it's cut)
        glm::vec2 best = r.pts[k] + side * off;
        for (float s : { 1.0f, -1.0f }) {
            const glm::vec2 q = r.pts[k] + side * off * s;
            if (chart.at(chart.H, q.x, q.y) < chart.at(chart.H, best.x, best.y)) best = q;
        }
        return glm::vec3(best.x * V, 0, best.y * V);
    }
    // The portal gate home (a trip from a hub: Portals tripGate): a few
    // steps down the river from the spawn, back from the water, so you
    // step out of it facing up the valley. Its arch across the river's way
    bool gateSite(glm::ivec3& at, int& axis) const override {
        if (!hasGate) return false;
        at = gateAt; axis = gateAxis;
        return true;
    }
private:
    std::vector<Site> siteList;
    // A flat dry spot beside the river at t (0 lake .. 1 gate), `back`
    // voxels or so from the water: the ground under a footprint of
    // radius r as level as can be
    bool riverSpot(float t, float back, int r, glm::ivec3& out) const {
        const valley::Line& rv = chart.river;
        if (rv.pts.size() < 4) return false;
        const float total = rv.arc.back();
        size_t k = 0;
        while (k + 1 < rv.pts.size() && rv.arc[k] < t * total) k++;
        const glm::vec2 a = rv.pts[k > 2 ? k - 2 : 0], b = rv.pts[std::min(rv.pts.size() - 1, k + 2)];
        glm::vec2 down = b - a; down = glm::length(down) > 0 ? glm::normalize(down) : glm::vec2(0, 1);
        const glm::vec2 side(-down.y, down.x);
        const glm::vec2 mid = rv.pts[k] * V;
        const float halfW = rv.width[k] * RIVER_WIDTH * V;
        float best = 1e9f;
        for (float s : { 1.0f, -1.0f })
            for (float along : { 0.0f, 10.0f, -10.0f, 22.0f, -22.0f })
                for (float extra : { 0.0f, 6.0f, 12.0f, 20.0f }) {
                    const glm::vec2 p = mid + down * along + side * s * (halfW + back + extra);
                    if (!inside((int)p.x, (int)p.y, r + 4)) continue;
                    bool wet = false; int lo = 1 << 20, hi = -(1 << 20);
                    for (int dz = -r; dz <= r && !wet; dz += 2)
                        for (int dx = -r; dx <= r && !wet; dx += 2) {
                            const TerrainColumn c = column((int)p.x + dx, (int)p.y + dz);
                            wet = c.waterLevel > c.ground;
                            lo = std::min(lo, c.ground); hi = std::max(hi, c.ground);
                        }
                    if (wet) continue;
                    const float score = (float)(hi - lo) + 0.08f * (std::fabs(along) + extra);
                    if (score < best) { best = score; out = { (int)p.x, hi, (int)p.y }; }
                }
        return best < 1e8f;
    }
    void findSites() {
        siteList.clear();
        auto add = [&](Site::Kind k, float t, float back, int r) {
            Site s; s.kind = k;
            if (!riverSpot(t, back, r, s.at)) return;
            s.tier = climbTier(s.at.x, s.at.z);
            siteList.push_back(s);
        };
        // (t: 1 at the gate .. 0 at the lake; tier k covers t from 1 - (k-1)/4 down to 1 - k/4)
        add(Site::Bonfire, 0.88f, 9.0f, 5);
        add(Site::Bonfire, 0.72f, 9.0f, 5);
        add(Site::Bonfire, 0.47f, 9.0f, 5);
        add(Site::Bonfire, 0.22f, 9.0f, 5);
        add(Site::Den, 0.81f, 6.0f, 4);
        add(Site::Den, 0.57f, 6.0f, 4);
        add(Site::Camp, 0.62f, 10.0f, 5);
        add(Site::Camp, 0.40f, 10.0f, 5);
        add(Site::Camp, 0.30f, 10.0f, 5);
        add(Site::Grave, 0.35f, 24.0f, 3);
        add(Site::Camp, 0.10f, 10.0f, 5);
        add(Site::Grave, 0.15f, 26.0f, 3);
        add(Site::Grave, 0.05f, 30.0f, 3);
    }
    bool hasGate = false;
    glm::ivec3 gateAt{ 0 };
    int gateAxis = 0;
    static constexpr float GATE_CLEAR = 18.0f;  // vox round the gate home no tree stands
    bool findGate(glm::ivec3& at, int& axis) const {
        const valley::Line& r = chart.river;
        if (r.pts.size() < 4) return false;
        const glm::vec3 s = spawnSpot();
        const float total = r.arc.back();
        size_t k = r.pts.size() - 1;
        while (k > 0 && r.arc[k] > total * 0.93f) k--;
        const glm::vec2 a = r.pts[k > 2 ? k - 2 : 0], b = r.pts[std::min(r.pts.size() - 1, k + 2)];
        glm::vec2 down = b - a; down = glm::length(down) > 0 ? glm::normalize(down) : glm::vec2(0, 1);   // (toward the gap)
        glm::vec2 away = glm::vec2(s.x, s.z) / V - r.pts[k];                                             // (from the water)
        away = glm::length(away) > 0 ? glm::normalize(away) : glm::vec2(-down.y, down.x);
        // the flattest dry spot a little way down the river from the
        // spawn, back from the water; the arch on the highest ground under
        // it (the footing fills below it)
        const glm::vec2 from(s.x, s.z);
        float best = 1e9f;
        glm::ivec3 pick(0);
        for (float dn : { 22.0f, 16.0f, 28.0f, 34.0f })
            for (float aw : { 8.0f, 12.0f, 16.0f, 20.0f, 26.0f }) {
                const glm::vec2 p = from + down * dn + away * aw;
                // (turned to face the spawn, as Portals turns it: its arch across the other axis)
                const int ax = std::fabs(from.x - p.x) > std::fabs(from.y - p.y) ? 1 : 0;
                const glm::vec2 across = ax == 0 ? glm::vec2(1, 0) : glm::vec2(0, 1);
                bool wet = false; int lo = 1 << 20, hi = -(1 << 20);
                for (int u = -9; u <= 9 && !wet; u++)
                    for (int d = -3; d <= 3 && !wet; d += 3) {
                        const glm::vec2 q = p + across * (float)u + glm::vec2(across.y, across.x) * (float)d;
                        const TerrainColumn c = column((int)std::floor(q.x), (int)std::floor(q.y));
                        wet = c.waterLevel > c.ground;
                        lo = std::min(lo, c.ground); hi = std::max(hi, c.ground);
                    }
                if (wet) continue;
                const float score = (float)(hi - lo) + 0.15f * (dn + aw);
                if (score < best) { best = score; pick = { (int)std::floor(p.x), hi, (int)std::floor(p.y) }; axis = ax; }
            }
        if (best > 1e8f) {                                      // (all wet: up the bank)
            const glm::vec2 p = from + away * 30.0f;
            pick = { (int)p.x, getSurfaceY((int)p.x, (int)p.y), (int)p.y };
        }
        at = pick;                                              // (ground: the first air)
        return true;
    }
public:
    glm::ivec3 spawnPoint(int worldSizeX, int worldSizeZ) const override {
        (void)worldSizeX; (void)worldSizeZ;
        const glm::vec3 s = spawnSpot();
        const int x = (int)s.x, z = (int)s.z;
        const TerrainColumn c = column(x, z);
        return { x, std::max(c.ground, c.waterLevel), z };
    }

protected:
    // Trees: thick in the forests, scattered in the open, none in water,
    // on the steepest ground or above the tree line. The biome's own
    // trees (decorations.toml) where it has them
    bool treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const override {
        const int margin = 5, span = TREE_CELL - margin * 2;
        wx = cellX * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 1) * (float)span);
        wz = cellZ * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 2) * (float)span);
        if (!inside(wx, wz, 8)) return false;
        if (hasGate && glm::length(glm::vec2((float)(wx - gateAt.x), (float)(wz - gateAt.z))) < GATE_CLEAR) return false;
        const int si = sampleAt(wx, wz);
        const int biome = chart.biomeAt(si);
        const float share = treeShare(biome) * (0.6f + 0.8f * (0.5f + 0.5f * fine.fbm(wx / 160.0f, wz / 160.0f, 2)));
        if (cellRandom(cellX, cellZ, 3) > share) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.top == BLOCK_SAND || c.top == BLOCK_STONE || c.top == BLOCK_SNOW || c.top == BLOCK_GRAVEL) return false;
        const WaterHit w = nearestWater((float)wx, (float)wz);
        if (w.d < w.w + 5.0f) return false;
        // the kind: the biome's own trees, else the usual by biome
        const float roll = cellRandom(cellX, cellZ, 4);
        type = biome == valley::PINE || biome == valley::HEATH ? (roll < 0.85f ? TREE_PINE : TREE_OAK)
             : biome == valley::OLDWOOD ? (roll < 0.6f ? TREE_OAK : roll < 0.9f ? TREE_ANCIENT : TREE_PINE)
             : biome == valley::FEN ? (roll < 0.5f ? TREE_DEAD : TREE_OAK)
             : (roll < 0.8f ? TREE_OAK : TREE_PINE);
        type = replaceTree(type, cellX, cellZ);
        if (decorSet && !firstTreeOfDef.empty() && c.eco < decor::BIOMES) {
            float r2 = cellRandom(cellX, cellZ, 5), acc = 0.0f;
            for (const auto& [di, sh] : decorSet->list(decor::Layer::Tree, c.eco)) {
                acc += sh;
                if (r2 >= acc) continue;
                const int first = firstTreeOfDef[(size_t)di];
                const int nv = (int)decorSet->defs[(size_t)di].variants.size();
                if (first >= 0 && nv > 0) type = first + (int)(cellRandom(cellX, cellZ, 6) * nv) % nv;
                break;
            }
        }
        if (c.ground + trees[(size_t)type].height > WORLD_HEIGHT) type = TREE_DEAD;
        return c.ground + trees[(size_t)type].height <= WORLD_HEIGHT;
    }
    // Bushes, logs and stones: the biome's [[decor]] entries, on dry ground
    bool decorInCell(int cellX, int cellZ, DecorPlace& out) const override {
        if (!decorSet || largeScale <= 0.0f) return false;
        const int margin = 1, span = DECOR_CELL - margin * 2;
        const float roll = cellRandom(cellX, cellZ, 31) / largeScale;
        if (roll > 0.6f) return false;
        const int wx = cellX * DECOR_CELL + margin + (int)(cellRandom(cellX, cellZ, 32) * span);
        const int wz = cellZ * DECOR_CELL + margin + (int)(cellRandom(cellX, cellZ, 33) * span);
        if (!inside(wx, wz, 4)) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.eco >= decor::BIOMES) return false;
        const auto& list = decorSet->list(decor::Layer::Large, c.eco);
        float acc = 0.0f; int pick = -1;
        for (const auto& [di, dens] : list) { acc += dens; if (roll < acc) { pick = di; break; } }
        if (pick < 0) return false;
        const decor::Def& d = decorSet->defs[(size_t)pick];
        if (d.variants.empty() || std::find(d.on.begin(), d.on.end(), c.top) == d.on.end()) return false;
        const WaterHit w = nearestWater((float)wx, (float)wz);
        if (w.d < w.w + 2.0f) return false;
        const int var = (int)(cellRandom(cellX, cellZ, 35) * d.variants.size()) % (int)d.variants.size();
        out.shape = &d.variants[(size_t)var];
        out.wx = wx; out.wz = wz; out.wy = c.ground;
        return out.wy + out.shape->top <= WORLD_HEIGHT;
    }

private:
    // How much of a gorge the river is in at t (0 lake .. 1 gate): round
    // each waterfall, and here and there through the woods and highlands
    float gorgeAt(float t, int wx, int wz) const {
        float g = 0.0f;
        for (const valley::Fall& f : chart.falls) g = std::max(g, 1.0f - valley::smooth(0.015f, 0.05f, std::fabs(t - f.t)));
        const float mid = valley::smooth(0.12f, 0.25f, t) * (1.0f - valley::smooth(0.72f, 0.85f, t));
        g = std::max(g, mid * valley::smooth(0.15f, 0.45f, fine.fbm(t * 9.0f + 2.5f, 0.37f, 2)));
        (void)wx; (void)wz;
        return g;
    }
    static uint16_t rockMoss() { static uint16_t id = 0; if (!id) { id = gRegistry.getIDByName("moss_stone"); if (!id) id = BLOCK_STONE; } return id; }
    static uint16_t rockLichen() { static uint16_t id = 0; if (!id) { id = gRegistry.getIDByName("lichen_stone"); if (!id) id = BLOCK_STONE; } return id; }
    int size;
    valley::Chart chart;
    valley::Noise fine;
    float V = 12.0f;
    std::vector<float> lakeF;
    std::vector<float> lakeD;                  // G * G: samples to the nearest lake sample (chamfer)
    static constexpr float SHORE_RAMP = 70.0f;
    void lakeDistance() {
        const int G = valley::Chart::G;
        lakeD.assign((size_t)G * G, 1e6f);
        for (int i = 0; i < G * G; i++) if (chart.lake[(size_t)i]) lakeD[(size_t)i] = 0;
        const float D1 = 1.0f, D2 = 1.41421f;
        for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) {
            float& d = lakeD[(size_t)(y * G + x)];
            if (x > 0) d = std::min(d, lakeD[(size_t)(y * G + x - 1)] + D1);
            if (y > 0) {
                d = std::min(d, lakeD[(size_t)((y - 1) * G + x)] + D1);
                if (x > 0) d = std::min(d, lakeD[(size_t)((y - 1) * G + x - 1)] + D2);
                if (x < G - 1) d = std::min(d, lakeD[(size_t)((y - 1) * G + x + 1)] + D2);
            }
        }
        for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) {
            float& d = lakeD[(size_t)(y * G + x)];
            if (x < G - 1) d = std::min(d, lakeD[(size_t)(y * G + x + 1)] + D1);
            if (y < G - 1) {
                d = std::min(d, lakeD[(size_t)((y + 1) * G + x)] + D1);
                if (x < G - 1) d = std::min(d, lakeD[(size_t)((y + 1) * G + x + 1)] + D2);
                if (x > 0) d = std::min(d, lakeD[(size_t)((y + 1) * G + x - 1)] + D2);
            }
        }
    }
    int lakeY = 0;

    bool inside(int wx, int wz, int m) const { const int W = size * VOXEL_DIM; return wx >= m && wz >= m && wx < W - m && wz < W - m; }
    int sampleAt(int wx, int wz) const {
        const int G = valley::Chart::G;
        return std::clamp((int)(wz / V), 0, G - 1) * G + std::clamp((int)(wx / V), 0, G - 1);
    }
    // The island world's biome for what grows (decorations.toml)
    static uint8_t ecoOf(int b) {
        using namespace island;
        switch (b) {
        case valley::PEAK:    return decor::ECO_NONE;
        case valley::CRAG:    return MidMountain;
        case valley::HEATH:   return HighlandMoor;
        case valley::PINE:    return DenseForest;
        case valley::OLDWOOD: return Forest;
        case valley::BIRCH:   return Forest;
        case valley::MEADOW:  return Grassland;
        case valley::SCRUB:   return Shrubland;
        case valley::FEN:     return Marsh;
        case valley::SHORE:   return Riparian;
        default:              return Plains;
        }
    }
    static float treeShare(int b) {
        switch (b) {
        case valley::PINE: return 0.75f; case valley::OLDWOOD: return 0.7f; case valley::BIRCH: return 0.45f;
        case valley::FEN: return 0.15f; case valley::SHORE: return 0.1f; case valley::MEADOW: return 0.06f;
        case valley::SCRUB: return 0.08f; case valley::HEATH: return 0.06f; case valley::CRAG: return 0.02f;
        default: return 0.0f;
        }
    }

    // ── The rivers' segments, in world voxels, bucketed ───
    struct Seg { glm::vec2 a, b; float la, lb, wa, wb, ta, tb; bool trib; };
    std::vector<Seg> segs;
    std::unordered_map<int64_t, std::vector<int>> buckets;
    static constexpr float BUCKET = 64.0f, REACH = 110.0f;   // banks are cut this far out
    static int64_t key(int x, int z) { return ((int64_t)x << 32) ^ (uint32_t)z; }
    void indexWater() {
        auto add = [&](const valley::Line& l, bool trib, float widthScale) {
            const float total = l.arc.empty() ? 1.0f : std::max(1.0f, l.arc.back());
            for (size_t k = 0; k + 1 < l.pts.size(); k++) {
                Seg s;
                s.a = l.pts[k] * V; s.b = l.pts[k + 1] * V;
                s.la = l.level[k]; s.lb = l.level[k + 1];
                s.wa = l.width[k] * V * widthScale; s.wb = l.width[k + 1] * V * widthScale;
                s.ta = l.arc[k] / total; s.tb = l.arc[k + 1] / total;
                s.trib = trib;
                const int id = (int)segs.size();
                segs.push_back(s);
                const float r = std::max(s.wa, s.wb) + REACH;
                const int x0 = (int)std::floor((std::min(s.a.x, s.b.x) - r) / BUCKET), x1 = (int)std::floor((std::max(s.a.x, s.b.x) + r) / BUCKET);
                const int z0 = (int)std::floor((std::min(s.a.y, s.b.y) - r) / BUCKET), z1 = (int)std::floor((std::max(s.a.y, s.b.y) + r) / BUCKET);
                for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) buckets[key(x, z)].push_back(id);
            }
        };
        add(chart.river, false, RIVER_WIDTH);   // (a chart sample is 12 voxels: the lab's widths are generous)
        for (const valley::Line& t : chart.tribs) add(t, true, 0.6f);
    }
};
