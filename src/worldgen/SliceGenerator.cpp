// SliceGenerator.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "SliceGenerator.h"

SliceGenerator::SliceGenerator(uint64_t seed, int sizeChunks, int version, bool glimmerStart, const slice2::Params* plan) : TerrainGenerator((int)(seed % 1000000)), size(sizeChunks), fine((uint32_t)(seed * 2654435761u + 77u)) {
        if (version == 2) {
            slice2::Params P2 = plan ? *plan : slice2::Params();
            P2.seed = (int)(seed % 1000000007ull);
            if (!P2.seed) P2.seed = (int)slice2::DEFAULT_SEED;
            park = atvpark::load();
            P2.parkW = park.w; P2.parkD = park.d;
            chart = slice2::build(P2);
            glimmer = glimmerStart && chart.glimmer >= 0;
            fields2();
            riversIn();                                  // (before the roads: they're raised over the rivers)
            roadsIn();
            sitesIn();
            landmarkScale = 0.0f;
            return;
        }
        slice::Params P;
        P.seed = (uint32_t)(seed % 1000000007ull);
        if (!P.seed) P.seed = slice::DEFAULT_SEED;
        park = atvpark::load();
        P.parkW = park.w; P.parkD = park.d;
        chart = slice::build(P);
        fields();
        roadsIn();
        sitesIn();
        landmarkScale = 0.0f;                           // (its landmarks are its own)
    }

auto SliceGenerator::waterKindAt(float wx, float wz) const -> std::string {
        if (second()) {
            float y = 0;
            if (at(seaF, (int)wx, (int)wz) > 0.3f || column2((int)wx, (int)wz).eco == island::Ocean) return "sea";
            if (riverAt(wx, wz, y) < RIVER_HALF + 3.0f) return "river";
        }
        return "lake";
    }

auto SliceGenerator::column(int wx, int wz) const -> TerrainColumn {
        if (second()) return column2(wx, wz);
        TerrainColumn c;
        c.subDepth = DIRT_DEPTH;
        c.top = BLOCK_GRASS; c.sub = BLOCK_DIRT; c.deep = BLOCK_STONE;
        const int k = chart.sampleOf(wx, wz);
        // the section's kind (its edge jittered a little, so it doesn't step with the samples)
        const int jx = wx + (int)(fine.n2(wx / 23.0f, wz / 23.0f) * 14.0f), jz = wz + (int)(fine.n2(wx / 23.0f + 7.7f, wz / 23.0f - 3.1f) * 14.0f);
        const int kind = kindAt(chart.sampleOf(jx, jz));
        float ground = landAt(wx, wz);
        const float mount = at(mountF, wx, wz);
        const int L = lakeNear[(size_t)k];
        // the lakes: water where the softened mask is over half (its shore wobbled), the bed
        // deeper towards the middle; dry land near one never lower than its water
        bool wet = false, shore = false;
        if (L >= 0) {
            const float lv = (float)chart.lakes[(size_t)L].level;
            const float wob = 0.08f * fine.n2(wx / 19.0f + 1.3f, wz / 19.0f - 2.2f);
            const float w = at(waterF, wx, wz) + wob;
            if (w > 0.5f) {
                const float deep = std::min(1.0f, at(depthF, wx, wz) / 4.0f);
                ground = std::min(ground, lv - (2.0f + std::min(1.0f, (w - 0.5f) * 3.0f) * deep * 13.0f));
                c.waterLevel = (int)lv; wet = true;
            } else {
                ground = std::max(ground, lv + LIP);
                shore = w > 0.22f;
            }
        }
        // the places' pads and the roads, graded in (dry ground only)
        bool onRoad = false, onPad = false, inKing = false;
        if (!wet) {
            for (const Site& s : siteList) {
                const float d = glm::length(glm::vec2((float)(wx - s.at.x), (float)(wz - s.at.z)));
                if (d > (float)s.r + 24.0f) continue;
                const float allow = std::max(0.0f, d - (float)s.r);
                ground = (float)s.at.y + std::clamp(ground - (float)s.at.y, -allow, allow);
                if (isKing(s)) inKing = inKing || d <= (float)s.r - 3.0f + fine.n2(wx / 8.0f, wz / 8.0f) * 5.0f;   // (a ragged edge into the grass)
                else onPad = onPad || d <= (float)s.r;
            }
            float ry = 0.0f;
            const float rd = roadAt((float)wx + 0.5f, (float)wz + 0.5f, ry);
            if (rd < slice::ROAD_HALF + ROAD_BANK) {
                const float allow = std::max(0.0f, rd - slice::ROAD_HALF) * 1.0f;
                ground = ry + std::clamp(ground - ry, -allow, allow);
                onRoad = rd < slice::ROAD_HALF - 0.5f + fine.n2(wx / 7.0f, wz / 7.0f) * 1.5f;
            }
        }
        // the ATV park: its lot shaped (atvpark::at), graded out round it; its driveway to the road
        int parkMat = -1;
        if (!wet && chart.park.on) {
            const glm::vec2 wp((float)wx + 0.5f, (float)wz + 0.5f);
            const slice::Park& pk = chart.park;
            if (pk.contains(wp, PARK_BANK)) {
                const glm::vec2 lp = pk.toLot(wp);
                if (lp.x >= 0 && lp.y >= 0 && lp.x <= (float)pk.w && lp.y <= (float)pk.d) {
                    const atvpark::Sample S = atvpark::at(park, lp.x, lp.y);
                    ground = (float)parkY + S.h;
                    parkMat = S.mat;
                    onRoad = false;
                } else {
                    const glm::vec2 lo = pk.lo(), hi = pk.hi();
                    const float out = std::max(std::max(lo.x - wp.x, wp.x - hi.x), std::max(lo.y - wp.y, wp.y - hi.y));
                    ground = (float)parkY + std::clamp(ground - (float)parkY, -out, out);
                }
            }
            if (drive) {
                const glm::vec2 ab = driveB - driveA;
                const float L2 = glm::dot(ab, ab), t = L2 > 0 ? std::clamp(glm::dot(wp - driveA, ab) / L2, 0.0f, 1.0f) : 0.0f;
                const float d = glm::length(wp - (driveA + ab * t)), y = driveYa + (driveYb - driveYa) * t;
                if (d < slice::ROAD_HALF + ROAD_BANK && parkMat < 0) {
                    ground = y + std::clamp(ground - y, -std::max(0.0f, d - slice::ROAD_HALF), std::max(0.0f, d - slice::ROAD_HALF));
                    onRoad = onRoad || d < slice::ROAD_HALF - 0.5f + fine.n2(wx / 7.0f, wz / 7.0f) * 1.5f;
                }
            }
        }
        c.ground = (int)std::floor(ground);
        if (wet && c.waterLevel <= c.ground) c.waterLevel = c.ground + 1;
        // what grows: the section's biome
        using namespace island;
        switch (kind) {
        case slice::PLAINS:   c.eco = Plains; break;
        case slice::WOODS:    c.eco = AutumnUplands; break;
        case slice::MAPLE:    c.eco = MapleForest; break;
        case slice::HOLLOW:   c.eco = Hollow; break;
        case slice::LAKE:     c.eco = Plains; break;
        case slice::MOUNTAIN: c.eco = MidMountain; break;
        default: c.eco = Plains; break;
        }
        // top blocks
        const float rn = fine.n2(wx / 6.0f + 3.3f, wz / 6.0f - 1.7f);
        if (mount > 4.0f || kind == slice::MOUNTAIN) {
            const float steep = slopeAt(wx, wz);
            if (mount > 12.0f || steep > 0.9f) { c.top = rn > 0.3f ? rockLichen() : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2; }
            else if (rn > 0.4f) c.top = BLOCK_GRAVEL;
        } else if (kind == slice::HOLLOW) {
            const float d = fine.n2(wx / 9.0f - 4.1f, wz / 9.0f + 2.6f);
            if (d > 0.35f) c.top = BLOCK_DIRT;
            else if (d < -0.55f) c.top = BLOCK_MUD;
        } else if (kind == slice::MAPLE && fine.n2(wx / 11.0f, wz / 11.0f) > 0.55f) {
            c.top = BLOCK_DIRT;
        }
        if (wet) {
            c.eco = PlainsLake;
            c.top = c.waterLevel - c.ground > 3 ? (rn > 0.2f ? BLOCK_GRAVEL : BLOCK_SAND) : BLOCK_SAND;
            c.sub = BLOCK_GRAVEL; c.subDepth = 2;
        } else if (shore && !onRoad && !onPad) {
            c.eco = Riparian;
            c.top = at(waterF, wx, wz) > 0.36f ? BLOCK_SAND : (rn > 0.25f ? BLOCK_GRAVEL : c.top);
        }
        if (!wet && (onRoad || onPad)) {
            // packed dirt (blocks.toml dirt_path: its pebbles and wear are its pattern, Settings > Ground
            // detail; Eddie, 2026-12-07: "create a dirt path block for our roads"). It was gravel and
            // dirt in blotches
            c.top = pathBlock;
            c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
        }
        if (inKing && !onRoad && !wet) {                 // (the Mushroom King's clearing: fungal mat, nothing growing but his)
            c.top = kingMat; c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
        }
        if (parkMat >= 0) {                                 // the lot: packed dirt, mud, a pond's water
            c.top = parkMat == atvpark::MUD ? parkMud : parkGround;
            c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
            if (parkMat == atvpark::WATER) { c.top = BLOCK_MUD; c.waterLevel = std::max(c.ground + 1, parkY); }
        }
        return c;
    }

auto SliceGenerator::gateSite(glm::ivec3& at, int& axis) const -> bool {
        const int k = glimmer ? chart.glimmer : chart.portal;
        if (k < 0) return false;
        const glm::vec2 p = slice::Chart::world(k);
        at = glm::ivec3((int)p.x, glimmer ? glimmerY : portalY, (int)p.y);
        const glm::ivec2 sp = spawnXZ();
        axis = std::fabs((float)sp.x - p.x) > std::fabs((float)sp.y - p.y) ? 1 : 0;
        return true;
    }

auto SliceGenerator::treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const -> bool {
        const int margin = 5, span = TREE_CELL - margin * 2;
        wx = cellX * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 1) * (float)span);
        wz = cellZ * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 2) * (float)span);
        if (!inside(wx, wz, 8)) return false;
        if (keptClear(wx, wz, 16.0f)) return false;   // (a maple's crown reaches out well past its trunk)
        if (second()) return treeInCell2(cellX, cellZ, wx, wz, type);
        const int kind = kindAt(chart.sampleOf(wx, wz));
        const float share = treeShare(kind) * (0.7f + 0.6f * (0.5f + 0.5f * fine.fbm(wx / 160.0f, wz / 160.0f, 2)));
        if (cellRandom(cellX, cellZ, 3) > share) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.top == BLOCK_SAND || c.top == BLOCK_STONE || c.top == BLOCK_GRAVEL || c.eco == island::Riparian) return false;
        if (lakeNear[(size_t)chart.sampleOf(wx, wz)] >= 0 && at(waterF, wx, wz) > 0.1f) return false;
        const float roll = cellRandom(cellX, cellZ, 4);
        type = kind == slice::HOLLOW ? (roll < 0.7f ? TREE_DEAD : TREE_OAK) : (roll < 0.85f ? TREE_OAK : TREE_PINE);
        type = replaceTree(type, cellX, cellZ);
        if (decorSet && !firstTreeOfDef.empty() && c.eco < decor::BIOMES) {   // the biome's own trees (decorations.toml): maples, snags, birches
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

auto SliceGenerator::decorInCell(int cellX, int cellZ, DecorPlace& out) const -> bool {
        if (!decorSet || largeScale <= 0.0f) return false;
        const int margin = 1, span = DECOR_CELL - margin * 2;
        const float roll = cellRandom(cellX, cellZ, 31) / largeScale;
        if (roll > 0.6f) return false;
        const int wx = cellX * DECOR_CELL + margin + (int)(cellRandom(cellX, cellZ, 32) * span);
        const int wz = cellZ * DECOR_CELL + margin + (int)(cellRandom(cellX, cellZ, 33) * span);
        if (!inside(wx, wz, 4) || keptClear(wx, wz, 4.0f)) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.eco >= decor::BIOMES) return false;
        const auto& list = decorSet->list(decor::Layer::Large, c.eco);
        float acc = 0.0f; int pick = -1;
        for (const auto& [di, dens] : list) { acc += dens; if (roll < acc) { pick = di; break; } }
        if (pick < 0) return false;
        const decor::Def& d = decorSet->defs[(size_t)pick];
        if (d.variants.empty() || std::find(d.on.begin(), d.on.end(), c.top) == d.on.end()) return false;
        const int var = (int)(cellRandom(cellX, cellZ, 35) * d.variants.size()) % (int)d.variants.size();
        out.shape = &d.variants[(size_t)var];
        out.wx = wx; out.wz = wz; out.wy = c.ground;
        return out.wy + out.shape->top <= WORLD_HEIGHT;
    }

auto SliceGenerator::landAt(int wx, int wz) const -> float {
        if (second()) {             // (Slice 2: the chart's heights, fine noise on top; more on the mountains)
            const float b = at(mountF, wx, wz);
            return at(heightF, wx, wz) + fine.fbm(wx / 40.0f, wz / 40.0f, 3) * (1.6f + 2.4f * b)
                 + (fine.ridged(wx / 60.0f, wz / 60.0f, 3) - 0.5f) * 10.0f * b;
        }
        const float amp = at(ampF, wx, wz), off = at(offF, wx, wz), mount = at(mountF, wx, wz);
        float y = (float)Y0 + off + amp * at(roughF, wx, wz)
                + fine.fbm(wx / 40.0f, wz / 40.0f, 3) * (1.2f + 0.1f * amp);
        if (mount > 0.0f) y += mount + (fine.ridged(wx / 70.0f, wz / 70.0f, 3) - 0.5f) * std::min(60.0f, mount * 0.5f);
        return y;
    }

auto SliceGenerator::at(const std::vector<float>& f, int wx, int wz) const -> float {
        const float x = (wx + 0.5f) / slice::SAMPLE - 0.5f, z = (wz + 0.5f) / slice::SAMPLE - 0.5f;
        const int x0 = std::clamp((int)std::floor(x), 0, slice::G - 1), z0 = std::clamp((int)std::floor(z), 0, slice::G - 1);
        const int x1 = std::min(x0 + 1, slice::G - 1), z1 = std::min(z0 + 1, slice::G - 1);
        const float tx = std::clamp(x - (float)x0, 0.0f, 1.0f), tz = std::clamp(z - (float)z0, 0.0f, 1.0f);
        auto v = [&](int a, int b) { return f[(size_t)(b * slice::G + a)]; };
        return (v(x0, z0) * (1 - tx) + v(x1, z0) * tx) * (1 - tz) + (v(x0, z1) * (1 - tx) + v(x1, z1) * tx) * tz;
    }

auto SliceGenerator::blur(std::vector<float>& f, int r, int passes) -> void {
        const int G = slice::G;
        std::vector<float> t(f.size());
        for (int p = 0; p < passes; p++) {
            for (int z = 0; z < G; z++) for (int x = 0; x < G; x++) {
                float s = 0; int n = 0;
                for (int d = -r; d <= r; d++) { const int a = std::clamp(x + d, 0, G - 1); s += f[(size_t)(z * G + a)]; n++; }
                t[(size_t)(z * G + x)] = s / (float)n;
            }
            for (int z = 0; z < G; z++) for (int x = 0; x < G; x++) {
                float s = 0; int n = 0;
                for (int d = -r; d <= r; d++) { const int b = std::clamp(z + d, 0, G - 1); s += t[(size_t)(b * G + x)]; n++; }
                f[(size_t)(z * G + x)] = s / (float)n;
            }
        }
    }

auto SliceGenerator::treeShare(int kind) -> float {
        switch (kind) {
        case slice::MAPLE: return 0.72f; case slice::WOODS: return 0.28f; case slice::HOLLOW: return 0.3f;
        case slice::PLAINS: return 0.025f; case slice::LAKE: return 0.02f;
        default: return 0.0f;
        }
    }

auto SliceGenerator::fields() -> void {
        const int G = slice::G, GG = G * G;
        ampF.assign((size_t)GG, 0); offF.assign((size_t)GG, 0); mountF.assign((size_t)GG, 0);
        roughF.assign(chart.rough.begin(), chart.rough.end());
        for (int k = 0; k < GG; k++) {
            switch (kindAt(k)) {
            case slice::PLAINS: case slice::LAKE: ampF[(size_t)k] = 8; break;
            case slice::WOODS: ampF[(size_t)k] = 12; break;
            case slice::HOLLOW: ampF[(size_t)k] = 6; offF[(size_t)k] = -7; break;
            default: ampF[(size_t)k] = 16; break;
            }
        }
        blur(ampF, 3, 2); blur(offF, 3, 2);
        {   // the mountains: samples into their sections, rising steeply to a wall
            std::vector<int> d((size_t)GG, -1), q;
            for (int k = 0; k < GG; k++) if (chart.kindAt(k) != slice::MOUNTAIN) { d[(size_t)k] = 0; q.push_back(k); }
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && d[(size_t)m] < 0) { d[(size_t)m] = d[(size_t)k] + 1; q.push_back(m); }
            }
            for (int k = 0; k < GG; k++) mountF[(size_t)k] = d[(size_t)k] > 0 ? std::min(260.0f, 24.0f + (float)d[(size_t)k] * 22.0f) : 0.0f;
            blur(mountF, 1, 2);
        }
        // the lakes: which water a sample is, or is beside (out to a ring road and a little more)
        waterF.assign((size_t)GG, 0); depthF.assign((size_t)GG, 0); lakeNear.assign((size_t)GG, -1);
        {
            std::vector<int> q, d((size_t)GG, -1);
            for (int k = 0; k < GG; k++) if (chart.water[(size_t)k]) { waterF[(size_t)k] = 1; lakeNear[(size_t)k] = chart.lakeAt(k); d[(size_t)k] = 0; q.push_back(k); }
            const int reach = (int)std::ceil((chart.P.ring + 3 * slice::SAMPLE) / slice::SAMPLE) + 2;
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                if (d[(size_t)k] >= reach) continue;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && d[(size_t)m] < 0) { d[(size_t)m] = d[(size_t)k] + 1; lakeNear[(size_t)m] = lakeNear[(size_t)k]; q.push_back(m); }
            }
            // depth: samples in from the shore
            std::vector<int> e((size_t)GG, -1); q.clear();
            for (int k = 0; k < GG; k++) if (!chart.water[(size_t)k]) { e[(size_t)k] = 0; q.push_back(k); }
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && e[(size_t)m] < 0) { e[(size_t)m] = e[(size_t)k] + 1; q.push_back(m); }
            }
            for (int k = 0; k < GG; k++) depthF[(size_t)k] = (float)std::max(0, e[(size_t)k]);
        }
        blur(waterF, 1, 2);
        // each lake's level: a voxel under the lowest of the land round its water's edge
        for (size_t li = 0; li < chart.lakes.size(); li++) {
            float lo = 1e9f; int n = 0;
            for (int k = G; k < GG - G; k++) {
                if (chart.water[(size_t)k] || lakeNear[(size_t)k] != (int)li) continue;
                if (!(chart.water[(size_t)k - 1] || chart.water[(size_t)k + 1] || chart.water[(size_t)(k - G)] || chart.water[(size_t)(k + G)])) continue;
                const glm::vec2 p = slice::Chart::world(k);
                lo = std::min(lo, landAt((int)p.x, (int)p.y)); n++;
            }
            chart.lakes[li].level = n ? std::floor(lo) - 1.0f : (float)Y0;
        }
    }

auto SliceGenerator::fields2() -> void {
        const int G = slice::G, GG = G * G;
        heightF = chart.height;
        ampF.assign((size_t)GG, 0); offF.assign((size_t)GG, 0); roughF.assign((size_t)GG, 0);
        mountF.assign((size_t)GG, 0);
        for (int k = 0; k < GG; k++) {
            switch (chart.biome[(size_t)chart.cellOf[(size_t)k]]) {
            case island::Foothills: case island::HighlandMoor: mountF[(size_t)k] = 0.35f; break;
            case island::LowMountain: mountF[(size_t)k] = 0.6f; break;
            case island::MidMountain: case island::HighMountain: case island::Peak: mountF[(size_t)k] = 1.0f; break;
            default: break;
            }
        }
        blur(mountF, 2, 2);
        seaF.assign((size_t)GG, 0);
        for (int k = 0; k < GG; k++) seaF[(size_t)k] = chart.sea[(size_t)k] ? 1.0f : 0.0f;
        blur(seaF, 1, 2);
        if (chart.thinBeach) {
            shoreF.assign((size_t)GG, 1e6f);
            std::vector<int> q;
            for (int k = 0; k < GG; k++) if (chart.sea[(size_t)k]) { shoreF[(size_t)k] = 0; q.push_back(k); }
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
                    if (x + a < 0 || z + b < 0 || x + a >= G || z + b >= G) continue;
                    const int m = k + b * G + a; const float d = shoreF[(size_t)k] + (a && b ? 1.414f : 1.0f);
                    if (d < shoreF[(size_t)m] - 0.01f) { shoreF[(size_t)m] = d; q.push_back(m); }
                }
            }
        }
        waterF.assign((size_t)GG, 0); depthF.assign((size_t)GG, 0); lakeNear.assign((size_t)GG, -1);
        auto lakeWater = [&](int k) { return chart.water[(size_t)k] && !chart.sea[(size_t)k]; };
        {
            std::vector<int> q, d((size_t)GG, -1);
            for (int k = 0; k < GG; k++) if (lakeWater(k)) { waterF[(size_t)k] = 1; lakeNear[(size_t)k] = chart.lakeAt(k); d[(size_t)k] = 0; q.push_back(k); }
            const int reach = (int)std::ceil((chart.P.ring + 3 * slice::SAMPLE) / slice::SAMPLE) + 2;
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                if (d[(size_t)k] >= reach) continue;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && d[(size_t)m] < 0 && !chart.sea[(size_t)m]) { d[(size_t)m] = d[(size_t)k] + 1; lakeNear[(size_t)m] = lakeNear[(size_t)k]; q.push_back(m); }
            }
            std::vector<int> e((size_t)GG, -1); q.clear();
            for (int k = 0; k < GG; k++) if (!lakeWater(k)) { e[(size_t)k] = 0; q.push_back(k); }
            for (size_t i = 0; i < q.size(); i++) {
                const int k = q[i], x = k % G, z = k / G;
                const int nb[4] = { x > 0 ? k - 1 : -1, x < G - 1 ? k + 1 : -1, z > 0 ? k - G : -1, z < G - 1 ? k + G : -1 };
                for (int m : nb) if (m >= 0 && e[(size_t)m] < 0) { e[(size_t)m] = e[(size_t)k] + 1; q.push_back(m); }
            }
            for (int k = 0; k < GG; k++) depthF[(size_t)k] = (float)std::max(0, e[(size_t)k]);
        }
        blur(waterF, 1, 2);
        // (each lake's level is the chart's: its place on the climb)
    }

auto SliceGenerator::riversIn() -> void {
        for (const slice::Chart::River& r : chart.rivers) {
            if (r.pts.size() < 2) continue;
            std::vector<glm::vec2> p; std::vector<float> y;
            for (size_t i = 0; i < r.pts.size(); i++) { p.push_back(slice::Chart::world(r.pts[i])); y.push_back(r.lv[i]); }
            // Out of its lake's own water, and into the one it ends in: the chart's ends are the shore's samples, and the
            // drawn shore (waterF, softened and wobbled) can lie a few strides further in, a bank of sand between them
            // (Eddie, 2026-12-23: "Noticed an issue with the river continuity"). On to where it's surely water.
            auto into = [&](int lake, glm::vec2 at) {
                std::vector<glm::vec2> way;
                if (lake < 0 || lake >= (int)chart.lakes.size()) return way;
                // (the shortest way: a thin arm of the lake may not be drawn as water at all, and a stray sample or two of it can
                // lie apart from the rest)
                const int k0 = (int)at.y * slice::G + (int)at.x;
                std::vector<int> q{ k0 }; std::unordered_map<int, int> from{ { k0, -1 } };
                int end = -1;
                for (size_t i = 0; i < q.size() && q.size() < 4000 && end < 0; i++) {
                    const int k = q[i], x = k % slice::G, z = k / slice::G;
                    if (waterF[(size_t)k] >= 0.8f) { end = k; break; }
                    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
                        const int X = x + dx, Z = z + dz; if (X < 0 || Z < 0 || X >= slice::G || Z >= slice::G) continue;
                        const int m = Z * slice::G + X;
                        if (chart.sea[(size_t)m] || lakeNear[(size_t)m] != lake || from.count(m)) continue;
                        from[m] = k; q.push_back(m);
                    }
                }
                if (end < 0) {                                  // (a pond of a lake: the wettest of it)
                    for (int k : q) if (end < 0 || waterF[(size_t)k] > waterF[(size_t)end]) end = k;
                    if (waterF[(size_t)end] < 0.6f) end = -1;
                }
                for (int k = end; k >= 0 && k != k0; k = from[k]) way.insert(way.begin(), slice::Chart::world(k));
                return way;
            };
            const std::vector<glm::vec2> head = into(r.from, r.pts.front()), tail = into(r.to, r.pts.back());
            for (const glm::vec2& q : head) { p.insert(p.begin(), q); y.insert(y.begin(), (float)chart.lakes[(size_t)r.from].level); }
            for (const glm::vec2& q : tail) { p.push_back(q); y.push_back((float)chart.lakes[(size_t)r.to].level); }
            {
                std::vector<glm::vec2> sp{ p.front() }; std::vector<float> sy{ y.front() };
                for (size_t i = 0; i + 1 < p.size(); i++) {
                    sp.push_back(p[i] * 0.75f + p[i + 1] * 0.25f); sy.push_back(y[i] * 0.75f + y[i + 1] * 0.25f);
                    sp.push_back(p[i] * 0.25f + p[i + 1] * 0.75f); sy.push_back(y[i] * 0.25f + y[i + 1] * 0.75f);
                }
                sp.push_back(p.back()); sy.push_back(y.back());
                p.swap(sp); y.swap(sy);
            }
            for (size_t i = 0; i + 1 < p.size(); i++) {
                const int id = (int)rsegs.size();
                rsegs.push_back({ p[i], p[i + 1], y[i], y[i + 1], RIVER_HALF });
                const float reach = RIVER_HALF + RIVER_BANK + 2.0f;
                const int x0 = (int)std::floor((std::min(p[i].x, p[i + 1].x) - reach) / BUCKET), x1 = (int)std::floor((std::max(p[i].x, p[i + 1].x) + reach) / BUCKET);
                const int z0 = (int)std::floor((std::min(p[i].y, p[i + 1].y) - reach) / BUCKET), z1 = (int)std::floor((std::max(p[i].y, p[i + 1].y) + reach) / BUCKET);
                for (int bx = x0; bx <= x1; bx++) for (int bz = z0; bz <= z1; bz++) rbuckets[key(bx, bz)].push_back(id);
            }
        }
    }

auto SliceGenerator::seaNear(int k0) const -> glm::vec2 {
        if (k0 < 0) return glm::vec2(0.0f);
        const int G = slice::G, x0 = k0 % G, y0 = k0 / G;
        int best = -1, bd = 1 << 30;
        for (int b = -40; b <= 40; b++) for (int a = -40; a <= 40; a++) {
            const int X = x0 + a, Y = y0 + b;
            if (X < 0 || Y < 0 || X >= G || Y >= G || !chart.sea[(size_t)(Y * G + X)]) continue;
            if (a * a + b * b < bd) { bd = a * a + b * b; best = Y * G + X; }
        }
        return best >= 0 ? slice::Chart::world(best) : slice::Chart::world(k0) + glm::vec2(0.0f, 1.0f);
    }

auto SliceGenerator::treeShare2(int b) -> float {
        using namespace island;
        switch (b) {
        case MapleForest: return 0.72f; case Forest: return 0.6f; case AutumnUplands: return 0.3f; case Hollow: return 0.3f;
        case Foothills: return 0.16f; case LowMountain: return 0.14f; case MidMountain: return 0.06f; case HighMountain: return 0.015f;
        case Plateau: return 0.05f; case HighlandMoor: return 0.03f; case Grassland: return 0.04f; case Plains: return 0.025f;
        case Glimmer: return 0.0f;
        default: return 0.0f;
        }
    }

auto SliceGenerator::treeInCell2(int cellX, int cellZ, int wx, int wz, int& type) const -> bool {
        const int b = biomeAt(wx, wz);
        const float share = treeShare2(b) * (0.7f + 0.6f * (0.5f + 0.5f * fine.fbm(wx / 160.0f, wz / 160.0f, 2)));
        if (cellRandom(cellX, cellZ, 3) > share) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.top == BLOCK_SAND || c.top == BLOCK_STONE || c.top == BLOCK_GRAVEL || c.top == BLOCK_SNOW || c.eco == island::Riparian) return false;
        if (c.top == rockLichen() || slopeAt(wx, wz) > 1.1f) return false;
        if (lakeNear[(size_t)chart.sampleOf(wx, wz)] >= 0 && at(waterF, wx, wz) > 0.1f) return false;
        const float roll = cellRandom(cellX, cellZ, 4);
        using namespace island;
        const bool high = b == Foothills || b == LowMountain || b == MidMountain || b == HighMountain || b == Plateau || b == HighlandMoor;
        type = b == Hollow ? (roll < 0.7f ? TREE_DEAD : TREE_OAK) : high ? (roll < 0.8f ? TREE_PINE : TREE_OAK) : (roll < 0.85f ? TREE_OAK : TREE_PINE);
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

auto SliceGenerator::column2(int wx, int wz) const -> TerrainColumn {
        TerrainColumn c;
        c.subDepth = DIRT_DEPTH;
        c.top = BLOCK_GRASS; c.sub = BLOCK_DIRT; c.deep = BLOCK_STONE;
        const int k = chart.sampleOf(wx, wz);
        const int b = biomeAt(wx, wz);
        float ground = landAt(wx, wz);
        const float seaW = at(seaF, wx, wz);
        if (seaW < 0.15f) ground = std::max(ground, (float)slice2::SEA + 1.0f);   // (no sea puddles inland on the beach)
        const int L = lakeNear[(size_t)k];
        bool wet = false, shore = false;
        if (L >= 0) {
            const float lv = (float)chart.lakes[(size_t)L].level;
            const float wob = 0.08f * fine.n2(wx / 19.0f + 1.3f, wz / 19.0f - 2.2f);
            const float w = at(waterF, wx, wz) + wob;
            if (w > 0.5f) {
                const float deep = std::min(1.0f, at(depthF, wx, wz) / 4.0f);
                float down = 2.0f + std::min(1.0f, (w - 0.5f) * 3.0f) * deep * 13.0f;
                // past where you can stand it goes on down with the way from the shore, 1 in 3 at first, so a big lake is a deep
                // one; its floor in low swells (Eddie, 2026-12-21: "Maybe we can make the lakes deeper")
                if (chart.lakeDeep > 0.0f) {
                    const float shoreIn = std::clamp((w - 0.5f) * 4.0f, 0.0f, 1.0f);      // (none at the very edge, wherever the wobble puts it: you walk out)
                    const float in = shoreIn * std::max(0.0f, at(depthF, wx, wz) - 1.3f) * (float)slice::SAMPLE * 0.3f;
                    const float far = chart.lakeDeep * (1.0f - std::exp(-in / chart.lakeDeep * 1.6f));
                    down += far + std::min(far * 0.2f, 5.0f) * fine.n2(wx / 74.0f - 5.1f, wz / 74.0f + 8.7f);
                }
                // (the chart's own bed can lie lower right at the edge, a step you couldn't walk up: there, a shelf)
                if (chart.lakeDeep > 0.0f) ground = std::max(ground, lv - down - 40.0f * std::clamp((w - 0.5f) * 3.0f, 0.0f, 1.0f));
                ground = std::min(ground, lv - down);
                c.waterLevel = (int)lv; wet = true;
            } else {
                ground = std::max(ground, lv + LIP);
                shore = w > 0.22f;
            }
        }
        bool onRoad = false, onPad = false, inKing = false;
        float roadD = 1e9f, roadY = 0.0f, roadH = slice::ROAD_HALF;       // (this road's middle, its height, half its width)
        if (!wet) {
            for (const Site& s : siteList) {
                const float d = glm::length(glm::vec2((float)(wx - s.at.x), (float)(wz - s.at.z)));
                if (d > (float)s.r + 24.0f) continue;
                const float allow = std::max(0.0f, d - (float)s.r);
                ground = (float)s.at.y + std::clamp(ground - (float)s.at.y, -allow, allow);
                if (isKing(s)) inKing = inKing || d <= (float)s.r - 3.0f + fine.n2(wx / 8.0f, wz / 8.0f) * 5.0f;   // (a ragged edge into the grass)
                else onPad = onPad || d <= (float)s.r;
            }
            float ry = 0.0f, rh = slice::ROAD_HALF;
            const float rd = roadAt((float)wx + 0.5f, (float)wz + 0.5f, ry, &rh);
            if (rd < rh + ROAD_BANK) {
                const float allow = std::max(0.0f, rd - rh);
                ground = ry + std::clamp(ground - ry, -allow, allow);
                onRoad = rd < rh - 0.5f + fine.n2(wx / 7.0f, wz / 7.0f) * 1.5f;
                roadD = rd; roadY = ry; roadH = rh;
            }
        }
        int parkMat = -1;
        if (!wet && chart.park.on) {
            const glm::vec2 wp((float)wx + 0.5f, (float)wz + 0.5f);
            const slice::Park& pk = chart.park;
            if (pk.contains(wp, PARK_BANK)) {
                const glm::vec2 lp = pk.toLot(wp);
                if (lp.x >= 0 && lp.y >= 0 && lp.x <= (float)pk.w && lp.y <= (float)pk.d) {
                    const atvpark::Sample S = atvpark::at(park, lp.x, lp.y);
                    ground = (float)parkY + S.h; parkMat = S.mat; onRoad = false;
                } else {
                    const glm::vec2 lo = pk.lo(), hi = pk.hi();
                    const float out = std::max(std::max(lo.x - wp.x, wp.x - hi.x), std::max(lo.y - wp.y, wp.y - hi.y));
                    ground = (float)parkY + std::clamp(ground - (float)parkY, -out, out);
                }
            }
            if (drive) {
                const glm::vec2 ab = driveB - driveA;
                const float L2 = glm::dot(ab, ab), t = L2 > 0 ? std::clamp(glm::dot(wp - driveA, ab) / L2, 0.0f, 1.0f) : 0.0f;
                const float d = glm::length(wp - (driveA + ab * t)), y = driveYa + (driveYb - driveYa) * t;
                if (d < slice::ROAD_HALF + ROAD_BANK && parkMat < 0) {
                    ground = y + std::clamp(ground - y, -std::max(0.0f, d - slice::ROAD_HALF), std::max(0.0f, d - slice::ROAD_HALF));
                    onRoad = onRoad || d < slice::ROAD_HALF - 0.5f + fine.n2(wx / 7.0f, wz / 7.0f) * 1.5f;
                }
            }
        }
        // the rivers: cut in, their water's top falling along them; a gorge's walls graded back
        bool river = false, riverBank = false, abutment = false;
        {
            float ry = 0.0f;
            const float d = riverAt((float)wx + 0.5f, (float)wz + 0.5f, ry);
            if (d < RIVER_HALF + RIVER_BANK) {
                const float wall = ry + 1.0f + std::max(0.0f, d - RIVER_HALF) * 1.4f;
                if (ground > wall) ground = wall;
                // a road over it (Eddie: "bridges over the rivers that cut through roads"): its bank stays up to the
                // water's edge, falling away at its sides; over the water, the deck
                if (roadD < roadH + ROAD_BANK) {
                    if (d >= RIVER_HALF + BRIDGE_ABUT) {
                        ground = std::max(ground, roadY - std::max(0.0f, roadD - roadH - BRIDGE_EDGE) * 1.5f);
                        abutment = d < RIVER_HALF + BRIDGE_ABUT + 5.0f && roadD < roadH + BRIDGE_EDGE + 3.0f;
                    } else if (roadD < roadH + BRIDGE_EDGE) {
                        c.deckY = (int)std::floor(roadY) - 1; c.deck = bridgePlank;    // (level with the road: ground is the first air over it)
                    }
                }
                if (d < RIVER_HALF) {
                    const float u = d / RIVER_HALF;
                    ground = std::min(ground, ry - 2.0f - 3.0f * (1.0f - u * u));
                    c.waterLevel = std::max(c.waterLevel, (int)std::floor(ry));
                    river = true; onRoad = false;
                } else {
                    riverBank = d < RIVER_HALF + 8.0f;
                    // where the land beside it lies lower than its water: a low bank, sloping off outwards
                    if (!wet && ry > (float)slice2::SEA + 1.0f && d < RIVER_HALF + 12.0f)
                        ground = std::max(ground, std::ceil(ry) - std::max(0.0f, d - RIVER_HALF - 3.0f) * 0.7f);
                }
            }
        }
        c.ground = (int)std::floor(ground);
        if (c.deckY >= 0 && c.ground > c.deckY) c.deckY = -1;         // (ground there already)
        // the sea
        bool inSea = false;
        if (!wet && c.ground < slice2::SEA && c.waterLevel <= c.ground) { c.waterLevel = slice2::SEA; inSea = true; }
        if (wet && c.waterLevel <= c.ground) c.waterLevel = c.ground + 1;
        // what grows: the section's biome; the top by it and by the slope
        using namespace island;
        c.eco = (uint8_t)b;
        const float rn = fine.n2(wx / 6.0f + 3.3f, wz / 6.0f - 1.7f);
        const bool cliffy = chart.cliff[(size_t)k] != 0;
        const float steep = (onRoad || onPad || parkMat >= 0) ? 0.0f : slopeAt(wx, wz);
        switch (b) {
        case Ocean: case Beach:
            c.top = BLOCK_SAND; c.sub = BLOCK_SAND; c.subDepth = 4; break;
        case Peak:
            c.top = steep > 1.0f ? BLOCK_STONE : BLOCK_SNOW; c.sub = BLOCK_STONE; c.subDepth = 2; break;
        case HighMountain:
            c.top = steep > 0.8f || rn > 0.2f ? (rn > 0.5f ? rockLichen() : BLOCK_STONE) : BLOCK_GRAVEL; c.sub = BLOCK_STONE; c.subDepth = 2; break;
        case MidMountain:
            if (steep > 0.9f) { c.top = rn > 0.3f ? rockLichen() : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2; }
            else if (rn > 0.45f) c.top = BLOCK_GRAVEL;
            break;
        case LowMountain: case Foothills: case Plateau:
            if (steep > 1.0f) { c.top = rn > 0.3f ? rockLichen() : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2; }
            else if (rn > 0.6f) c.top = BLOCK_GRAVEL;
            break;
        case HighlandMoor:
            if (steep > 1.0f) { c.top = BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2; }
            else if (fine.n2(wx / 9.0f, wz / 9.0f) > 0.4f) c.top = BLOCK_DIRT;
            break;
        case Hollow: {
            const float d = fine.n2(wx / 9.0f - 4.1f, wz / 9.0f + 2.6f);
            if (d > 0.35f) c.top = BLOCK_DIRT; else if (d < -0.55f) c.top = BLOCK_MUD;
            break; }
        case MapleForest:
            if (fine.n2(wx / 11.0f, wz / 11.0f) > 0.55f) c.top = BLOCK_DIRT;
            break;
        default: break;
        }
        if (b != Ocean && b != Beach && b != Peak && b != HighMountain && (cliffy || steep > 1.4f)) {   // (sheer ground: bare rock)
            c.top = rn > 0.4f ? rockLichen() : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 2;
        }
        // (Slice 3) a strip of sand where low ground meets the sea; no wider
        if (chart.thinBeach && !wet && !river && !inSea && b != Ocean && b != Beach && seaW > 0.02f && !cliffy && steep < 1.0f &&
            c.ground <= slice2::SEA + 4 + (int)(rn * 2.0f)) {
            c.top = BLOCK_SAND; c.sub = BLOCK_SAND; c.subDepth = 4; c.eco = Beach;
        }
        if (wet) {
            c.eco = PlainsLake;
            c.top = c.waterLevel - c.ground > 3 ? (rn > 0.2f ? BLOCK_GRAVEL : BLOCK_SAND) : BLOCK_SAND;
            c.sub = BLOCK_GRAVEL; c.subDepth = 2;
        } else if (river) {
            c.eco = Riparian;
            c.top = rn > 0.1f ? BLOCK_GRAVEL : BLOCK_SAND; c.sub = BLOCK_GRAVEL; c.subDepth = 2;
        } else if (inSea) {
            c.eco = Ocean;
            c.top = slice2::SEA - c.ground > 8 && rn > 0.3f ? BLOCK_GRAVEL : BLOCK_SAND; c.sub = BLOCK_SAND; c.subDepth = 4;
        } else if ((shore || riverBank) && !onRoad && !onPad && c.top != BLOCK_STONE && c.top != rockLichen()) {
            c.eco = Riparian;
            if (shore) c.top = at(waterF, wx, wz) > 0.36f ? BLOCK_SAND : (rn > 0.25f ? BLOCK_GRAVEL : c.top);
        }
        if (!wet && !river && (onRoad || onPad)) {
            c.top = pathBlock; c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
        }
        if (c.deckY >= 0) c.eco = decor::ECO_NONE;                 // (nothing grows through a bridge)
        if (abutment && !river) { c.sub = bridgeStone; c.subDepth = 48; if (!onRoad) { c.top = bridgeStone; c.eco = decor::ECO_NONE; } }
        if (inKing && !onRoad && !wet && !river) {                 // (the Mushroom King's clearing: fungal mat, nothing growing but his)
            c.top = kingMat; c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
        }
        if (parkMat >= 0) {
            c.top = parkMat == atvpark::MUD ? parkMud : parkGround;
            c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
            c.eco = decor::ECO_NONE;
            if (parkMat == atvpark::WATER) { c.top = BLOCK_MUD; c.waterLevel = std::max(c.ground + 1, parkY); }
        }
        return c;
    }

auto SliceGenerator::roadsIn() -> void {
        for (const slice::Road& r : chart.roads) {
            std::vector<glm::vec2> points;
            for (const auto& q : r.pts) points.push_back(slice::Chart::world(q));
            roads.add(std::move(points),r.trail ? slice2::TRAIL_HALF : slice::ROAD_HALF,
                      [&](float x,float z){return bedAt(x,z);},
                      [&](float x,float z){
                          if (!second()) return -1e9f;
                          float w=0;                       // (over a river: its bridge; by the sea: out of it)
                          return riverAt(x,z,w)<RIVER_HALF+10.0f ? std::floor(w)+BRIDGE_CLEAR : (float)slice2::SEA+2.0f; },0.f,0.f);
        }
        // the bridges: each run of a road's middle over water, once (roads that share a stretch share its bridge)
        if (rsegs.empty()) return;
        for (const slice::Road& r : chart.roads) {
            glm::vec2 from(0.0f), last(0.0f); bool over = false;
            auto end = [&] {
                if (!over) return;
                over = false;
                const glm::vec2 m = (from + last) * 0.5f;
                Bridge b; float y = 0, half = slice::ROAD_HALF;
                roadAt(m.x, m.y, y, &half);
                b.at = glm::vec3(m.x, std::floor(y), m.y); b.half = half;
                if (glm::length(last - from) > 0) b.way = glm::normalize(last - from);
                for (const Bridge& o : bridgeList) if (glm::length(o.at - b.at) < 40.0f) return;
                bridgeList.push_back(b);
            };
            for (size_t i = 0; i + 1 < r.pts.size(); i++) {
                const glm::vec2 a = slice::Chart::world(r.pts[i]), c = slice::Chart::world(r.pts[i + 1]);
                const int n = std::max(1, (int)std::ceil(glm::length(c - a) / 4.0f));
                for (int t = 0; t < n; t++) {
                    const glm::vec2 p = a + (c - a) * ((float)t / (float)n);
                    float w = 0;
                    if (riverAt(p.x, p.y, w) >= RIVER_HALF || chart.water[(size_t)chart.sampleOf((int)p.x, (int)p.y)]) { end(); continue; }
                    if (!over) { over = true; from = p; }
                    last = p;
                    float y = 0; roadAt(p.x, p.y, y);
                    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) {
                        int& top = bridgeTops[key((int)std::floor((p.x + dx * 48.0f) / VOXEL_DIM), (int)std::floor((p.y + dz * 48.0f) / VOXEL_DIM))];
                        top = std::max(top, (int)y + RAIL_H + 12);
                    }
                }
            }
            end();
        }
    }

auto SliceGenerator::roadAt(float wx, float wz, float& y, float* half, GradedRoads::Where* where) const -> float {
        return roads.at(wx,wz,y,half,where);
    }

auto SliceGenerator::riverAt(float wx, float wz, float& y, glm::vec2* dir) const -> float {
        auto it = rbuckets.find(key((int)std::floor(wx / BUCKET), (int)std::floor(wz / BUCKET)));
        if (it == rbuckets.end()) return 1e9f;
        float best = 1e9f;
        const glm::vec2 q(wx, wz);
        for (int id : it->second) {
            const Seg& s = rsegs[(size_t)id];
            const glm::vec2 ab = s.b - s.a;
            const float L2 = glm::dot(ab, ab);
            const float t = L2 > 0 ? std::clamp(glm::dot(q - s.a, ab) / L2, 0.0f, 1.0f) : 0.0f;
            const float d = glm::length(q - (s.a + ab * t));
            if (d < best) { best = d; y = s.ya + (s.yb - s.ya) * t; if (dir) *dir = L2 > 0 ? ab / std::sqrt(L2) : glm::vec2(0.0f); }
        }
        return best;
    }

auto SliceGenerator::kingSpot(glm::vec2 lm) const -> glm::vec2 {
        // dry, clear of the roads, rivers and the park, as level as there is, and near the landmark
        glm::vec2 best = lm; float least = 1e9f;
        for (int ring = 0; ring <= 9; ring++)
            for (int k = 0; k < (ring ? 16 : 1); k++) {
                const float a = 6.2831853f * (float)k / 16.0f, out = (float)ring * 20.0f;
                const glm::vec2 p = lm + glm::vec2(std::cos(a), std::sin(a)) * out;
                float cost = out * 0.25f, y = 0.0f, lo = 1e9f, hi = -1e9f;
                const float need = slice::ROAD_HALF + (float)KING_R + 14.0f;
                cost += std::max(0.0f, need - roadAt(p.x, p.y, y)) * 3.0f;
                if (second()) cost += std::max(0.0f, RIVER_HALF + (float)KING_R + 10.0f - riverAt(p.x, p.y, y)) * 3.0f;
                if (chart.park.on && chart.park.contains(p, (float)KING_R + 20.0f)) cost += 1000.0f;
                for (int i = 0; i < 24; i++) {
                    const float b = 6.2831853f * (float)i / 12.0f, r = i < 12 ? (float)KING_R + 14.0f : (float)KING_R * 0.5f;
                    const glm::vec2 q = p + glm::vec2(std::cos(b), std::sin(b)) * r;
                    if (at(waterF, (int)q.x, (int)q.y) > 0.3f) cost += 120.0f;
                    const float h = bedAt(q.x, q.y);
                    lo = std::min(lo, h); hi = std::max(hi, h);
                }
                cost += std::max(0.0f, hi - lo - 6.0f) * 1.5f;
                for (const Site& s : siteList) cost += std::max(0.0f, (float)(KING_R + s.r) + 40.0f - glm::length(glm::vec2((float)s.at.x, (float)s.at.z) - p)) * 3.0f;
                if (cost < least) { least = cost; best = p; }
            }
        return best;
    }

auto SliceGenerator::kingGate(const Site& s) const -> glm::vec2 {
        glm::vec2 best(0.0f, -1.0f); float near = 1e9f;
        for (int k = 0; k < 32; k++) {
            const float a = 6.2831853f * (float)k / 32.0f; float y;
            const glm::vec2 d(std::cos(a), std::sin(a));
            const float r = roadAt((float)s.at.x + d.x * (float)s.r, (float)s.at.z + d.y * (float)s.r, y);
            if (r < near) { near = r; best = d; }
        }
        return best;
    }

auto SliceGenerator::sitesIn() -> void {
        circles.assign(chart.lakes.size(), glm::vec4(0.0f));
        for (size_t i = 0; i < chart.lakes.size(); i++) {
            const glm::vec2 m = slice::Chart::world(glm::vec2(chart.lakes[i].cx, chart.lakes[i].cy));
            circles[i] = glm::vec4(m.x, m.y, 0.0f, (float)(int)chart.lakes[i].level);
        }
        for (int k = 0; k < slice::G * slice::G; k++) {
            const int L = lakeNear[(size_t)k];
            if (L < 0 || !chart.water[(size_t)k] || chart.lakeAt(k) != L) continue;
            circles[(size_t)L].z = std::max(circles[(size_t)L].z, glm::length(slice::Chart::world(k) - glm::vec2(circles[(size_t)L])) + 48.0f);
        }
        auto padAt = [&](glm::vec2 p, int r) {
            float ry = 0.0f;
            const float rd = roadAt(p.x, p.y, ry);
            return rd < slice::ROAD_HALF + r + 6.0f ? ry : bedAt(p.x, p.y);   // (by a road: level with it)
        };
        auto add = [&](Site::Kind k, int index, glm::vec2 p, int r) {
            Site s; s.kind = k; s.index = index; s.r = r;
            s.at = glm::ivec3((int)p.x, (int)std::floor(padAt(p, r)), (int)p.y);
            siteList.push_back(s);
        };
        // the starter lake's bonfire: a few steps up the shore from the start, away from the water
        if (!chart.fires.empty() && chart.start >= 0) {
            glm::vec2 p = slice::Chart::world(chart.start);
            glm::vec2 away = p - (second() ? seaNear(chart.start) : slice::Chart::world(glm::vec2(chart.lakes[0].cx, chart.lakes[0].cy)));
            away = glm::length(away) > 0 ? glm::normalize(away) : glm::vec2(1, 0);
            add(Site::Bonfire, 0, p + away * 10.0f, 5);
        }
        for (size_t i = 1; i < chart.fires.size(); i++) add(Site::Bonfire, (int)i, slice::Chart::world(chart.fires[i]), 5);
        if (chart.shack >= 0) {
            glm::vec2 p = slice::Chart::world(chart.shack);
            if (second()) {     // (Slice 2: its chart sample is on the sea's edge; the site a way up the beach, the shack walked back down to the water)
                const glm::vec2 away = p - seaNear(chart.shack);
                if (glm::length(away) > 0.0f) p += glm::normalize(away) * 56.0f;
            }
            add(Site::Shack, 0, p, 10);
        }
        for (size_t i = 0; i < chart.landmarks.size(); i++) {
            if (i == 0 && chart.park.on) continue;          // (landmark 1 is the ATV park)
            const bool king = (int)i + 1 == KING_LANDMARK && !chart.landmarks[i].ring;
            const glm::vec2 lm = slice::Chart::world(chart.landmarks[i].k);
            add(Site::Landmark, (int)i + 1, king ? kingSpot(lm) : lm,
                king ? KING_R : (int)i + 1 == FOUNTAIN_LANDMARK && !chart.landmarks[i].ring ? 12 : 4);
            siteList.back().ring = chart.landmarks[i].ring;
        }
        if (second() && chart.rare >= 0)                    // (Slice 2: the rare landmark beside the trail: the second golden pole)
        {
            add(Site::Landmark, (int)chart.landmarks.size() + 1, slice::Chart::world(chart.rare), 4);
            siteList.back().rare = true;
        }
        if (chart.park.on) parkIn();
        if (glimmer) {                                      // (the Glimmer portal's pad: its gate is Portals')
            const glm::vec2 p = slice::Chart::world(chart.glimmer);
            glimmerY = (int)std::floor(padAt(p, 10));
            Site s; s.kind = Site::Landmark; s.index = -1; s.r = 10; s.at = glm::ivec3((int)p.x, glimmerY, (int)p.y);
            siteList.push_back(s);
        }
        if (chart.portal >= 0) {   // (the portal's pad: levelled, nothing placed on it; its gate is Portals')
            const glm::vec2 p = slice::Chart::world(chart.portal);
            portalY = (int)std::floor(padAt(p, 10));
            Site s; s.kind = Site::Landmark; s.index = -1; s.r = 10; s.at = glm::ivec3((int)p.x, portalY, (int)p.y);
            siteList.push_back(s);
        }
        placeable.clear();
        for (const Site& s : siteList) if (s.index >= 0) placeable.push_back(s);
    }

auto SliceGenerator::parkIn() -> void {
        const slice::Park& pk = chart.park;
        float sum = 0; int n = 0;
        for (int z = 16; z < pk.d; z += 32) for (int x = 16; x < pk.w; x += 32) {
            const glm::vec2 p = pk.toWorld(glm::vec2((float)x, (float)z));
            sum += bedAt(p.x, p.y); n++;
        }
        parkY = n ? (int)std::floor(sum / (float)n) : Y0;
        auto id = [](const std::string& name, uint16_t def) { const uint16_t i = gRegistry.getIDByName(name); return i ? i : def; };
        parkGround = id(park.ground, BLOCK_DIRT); parkMud = id(park.mud, BLOCK_MUD);
        const uint16_t post = id(park.post, BLOCK_LOG_Y), rail = id(park.rail, BLOCK_PLANKS), bale = id(park.bale, BLOCK_PLANKS);
        // the driveway: out of the gate until it's on the road
        const glm::vec2 out = pk.out();
        float ry = 0.0f;
        for (int t = 0; t < 8 * slice::SAMPLE; t++) {
            const glm::vec2 p = pk.gate + out * (float)t;
            if (roadAt(p.x, p.y, ry) < slice::ROAD_HALF * 0.5f) {
                drive = true; driveA = pk.gate - out * 8.0f; driveB = p; driveYa = (float)parkY; driveYb = ry;
                break;
            }
        }
        parkProps.clear();
        atvpark::props(park, [&](int x, int z, int up, int what) {
            const glm::vec2 p = pk.toWorld(glm::vec2((float)x + 0.5f, (float)z + 0.5f));
            parkProps.push_back({ (int)std::floor(p.x), (int)std::floor(p.y), up, what == 0 ? post : what == 1 ? rail : bale });
        });
    }

auto SliceGenerator::keptClear(int wx, int wz, float margin) const -> bool {
        if (chart.park.on && chart.park.contains(glm::vec2((float)wx, (float)wz), margin + 4.0f)) return true;
        if (drive) {
            const glm::vec2 p((float)wx, (float)wz), ab = driveB - driveA;
            const float L2 = glm::dot(ab, ab), t = L2 > 0 ? std::clamp(glm::dot(p - driveA, ab) / L2, 0.0f, 1.0f) : 0.0f;
            if (glm::length(p - (driveA + ab * t)) < slice::ROAD_HALF + margin) return true;
        }
        for (const Site& s : siteList)
            if (glm::length(glm::vec2((float)(wx - s.at.x), (float)(wz - s.at.z))) < (float)s.r + margin) return true;
        float y;
        if (second() && riverAt((float)wx + 0.5f, (float)wz + 0.5f, y) < RIVER_HALF + margin) return true;
        return roadAt((float)wx + 0.5f, (float)wz + 0.5f, y) < slice::ROAD_HALF + margin;
    }

auto SliceGenerator::carveSection(uint16_t* vox, int x0, int z0, int y0, const std::vector<TerrainColumn>& cols) const -> void {
        const int D = VOXEL_DIM;
        // the bridges' beams, posts and rails, from each column's deck
        if (bridgeTops.count(key(x0 / D, z0 / D)))
            for (int lx = 0; lx < D; lx++) for (int lz = 0; lz < D; lz++) {
                const TerrainColumn& c = cols[(size_t)lx * D + lz];
                if (c.deckY < 0 || c.deckY + RAIL_H + 1 < y0 || c.ground >= y0 + D) continue;
                float ry = 0, half = slice::ROAD_HALF; GradedRoads::Where w;
                const float d = roadAt((float)(x0 + lx) + 0.5f, (float)(z0 + lz) + 0.5f, ry, &half, &w);
                auto put = [&](int wy, uint16_t b) {
                    const int y = wy - y0; if (y < 0 || y >= D) return;
                    uint16_t& v = vox[((size_t)y * D + lx) * D + lz];
                    if (v == BLOCK_AIR || v == BLOCK_WATER) v = b;
                };
                auto every = [](float v, float step, float wide) { return v - std::floor(v / step) * step < wide; };
                const bool edge = d >= half, lane = edge || (half > 12.0f && every(w.side + 1.0f, 9.0f, 2.0f)), row = every(w.along, 14.0f, 2.0f);
                if (lane) { put(c.deckY - 1, bridgeBeam); put(c.deckY - 2, bridgeBeam); }
                if (lane && row) for (int y = c.deckY - 3; y >= c.ground; y--) put(y, bridgePost);
                if (!edge) continue;
                if (row) for (int k = 1; k <= RAIL_H + 1; k++) put(c.deckY + k, bridgePost);
                else if (d < half + 1.5f) { put(c.deckY + RAIL_H, bridgeBeam); put(c.deckY + RAIL_H - 1, bridgeBeam); put(c.deckY + RAIL_H / 2, bridgeBeam); }
            }
        if (parkProps.empty()) return;
        const glm::vec2 lo = chart.park.lo() - 2.0f, hi = chart.park.hi() + 2.0f;
        if (hi.x < (float)x0 || lo.x >= (float)(x0 + D) || hi.y < (float)z0 || lo.y >= (float)(z0 + D)) return;
        for (const Prop& p : parkProps) {
            const int lx = p.wx - x0, lz = p.wz - z0;
            if (lx < 0 || lz < 0 || lx >= D || lz >= D) continue;
            const int ly = cols[(size_t)lx * D + lz].ground + p.up - y0;
            if (ly < 0 || ly >= D) continue;
            uint16_t& v = vox[((size_t)ly * D + lx) * D + lz];
            if (v == BLOCK_AIR) v = p.id;
        }
    }

auto SliceGenerator::partsTop(int cx, int cz) const -> int {
        const auto bt = bridgeTops.find(key(cx, cz));
        const int bridge = bt != bridgeTops.end() ? bt->second : 0;
        if (parkProps.empty()) return bridge;
        const int D = VOXEL_DIM;
        const glm::vec2 lo = chart.park.lo() - 2.0f, hi = chart.park.hi() + 2.0f;
        if (hi.x < (float)(cx * D) || lo.x >= (float)(cx * D + D) || hi.y < (float)(cz * D) || lo.y >= (float)(cz * D + D)) return bridge;
        float top = 0.0f;
        for (const atvpark::Feature& f : park.features) top = std::max(top, f.h + f.rim);
        return std::max(bridge, parkY + (int)std::ceil(top) + 20);            // (the tallest shape, a fence or a bale stack on it)
    }
