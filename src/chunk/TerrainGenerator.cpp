// TerrainGenerator.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "TerrainGenerator.h"

auto strataBlock(int y, int kind) -> uint16_t {
    static uint16_t ids[6] = { 0, 0, 0, 0, 0, 0 };
    if (!ids[0]) {
        const char* n[6] = { "sandstone_red", "sandstone_orange", "sandstone_cream", "sandstone_dark", "limestone", "limestone_dark" };
        for (int k = 0; k < 6; k++) { ids[k] = gRegistry.getIDByName(n[k]); if (!ids[k]) ids[k] = BLOCK_STONE; }
    }
    if (kind == 2) {
        static const uint8_t lime[] = { 4,4,4,4,4,4,4,5,5,4,4,4,4,4,5,4,4,4,4,4,4,4,4,5,5,5,4,4,4 };
        int k = ((y % 29) + 29) % 29;
        return ids[lime[k]];
    }
    static const uint8_t beds[] = { 0,0,0,0,0,0,1,1,1,1,0,0,0,2,2,2,2,2,1,1,1,1,1,1,3,0,0,0,0,2,2,2,1,1,0,0,3 };
    int k = ((y % 37) + 37) % 37;
    return ids[beds[k]];
}

TerrainGenerator::TerrainGenerator(int seed) : seed(seed) {
        // Broad rolling hills
        heightNoise.SetSeed(seed);
        heightNoise.SetNoiseType(
            FastNoiseLite::NoiseType_Perlin);
        heightNoise.SetFrequency(0.003f);
        heightNoise.SetFractalType(
            FastNoiseLite::FractalType_FBm);
        heightNoise.SetFractalOctaves(5);
        heightNoise.SetFractalLacunarity(2.0f);
        heightNoise.SetFractalGain(0.5f);

        // Small bumps on top of the hills
        detailNoise.SetSeed(seed + 1);
        detailNoise.SetNoiseType(
            FastNoiseLite::NoiseType_Perlin);
        detailNoise.SetFrequency(0.02f);

        // Where forests grow — large patches
        treeNoise.SetSeed(seed + 2);
        treeNoise.SetNoiseType(
            FastNoiseLite::NoiseType_Perlin);
        treeNoise.SetFrequency(0.004f);

        // Which kind of tree grows where
        typeNoise.SetSeed(seed + 3);
        typeNoise.SetNoiseType(
            FastNoiseLite::NoiseType_Perlin);
        typeNoise.SetFrequency(0.006f);

        // Build each tree once, keep only its solid voxels
        trees.resize(TREE_COUNT);
        trees[TREE_OAK]     = makeTreeShape(*generateOakTree());
        trees[TREE_PINE]    = makeTreeShape(*generatePineTree());
        trees[TREE_DEAD]    = makeTreeShape(*generateDeadTree());
        trees[TREE_ANCIENT] = makeTreeShape(*generateAncientOak());
        treeNames = { "oak_tree", "pine_tree", "dead_tree", "ancient_oak" };
        // ... then the trees from decorations.toml ([[tree]]): each
        // variant of each is a kind of its own, named <name>_<variant>
        // (the structure registry makes a matching type for felling)
        if (decorSet) {
            firstTreeOfDef.assign(decorSet->defs.size(), -1);
            for (size_t i = 0; i < decorSet->defs.size(); i++) {
                const decor::Def& d = decorSet->defs[i];
                if (d.layer != decor::Layer::Tree || d.variants.empty()) continue;
                firstTreeOfDef[i] = (int)trees.size();
                for (size_t v = 0; v < d.variants.size(); v++) {
                    TreeShape t;
                    for (const decor::Vox& q : d.variants[v].v) {
                        t.voxels.push_back({ q.dx, q.dz, q.dy, q.id, (uint8_t)(isWood(q.id)) });
                        t.height = std::max(t.height, q.dy + 1);
                        t.radius = std::max({ t.radius, std::abs((int)q.dx), std::abs((int)q.dz) });
                    }
                    t.skeleton = ::trees::build(d.variants[v], barkOf(d, d.variants[v]));
                    trees.push_back(std::move(t));
                    treeNames.push_back(d.name + "_" + std::to_string(v));
                }
            }
            // trees that take over from a built-in one (replaces = "oak_tree")
            replacedBy.assign(TREE_COUNT, -1);
            for (size_t i = 0; i < decorSet->defs.size(); i++) {
                const decor::Def& d = decorSet->defs[i];
                if (d.layer != decor::Layer::Tree || d.replaces.empty() || firstTreeOfDef[i] < 0) continue;
                for (int k = 0; k < TREE_COUNT; k++) if (treeNames[(size_t)k] == d.replaces) replacedBy[(size_t)k] = (int)i;
            }
        }

        // the rods of the other decorations made of wood (fallen logs, a lone
        // willow): round trunks for those too (treesNear)
        if (decorSet)
            for (const decor::Def& d : decorSet->defs) {
                if (d.layer == decor::Layer::Tree) continue;
                for (const decor::Shape& sh : d.variants)
                    if (!sh.limbs.empty()) decorSkeletons[&sh] = ::trees::build(sh, barkOf(d, sh));
            }
        maxTreeRadius = 0;
        for (const TreeShape& t : trees)
            maxTreeRadius = std::max(maxTreeRadius, t.radius);

        // For naturalTreeAt(): which offsets from the trunk
        // base are wood, per tree kind
        woodAt.resize(trees.size());
        for (size_t k = 0; k < trees.size(); k++)
            for (const TreeVoxel& v : trees[k].voxels)
                if (isWood(v.id))
                    woodAt[k].insert(packOffset(v.dx, v.dy, v.dz));
    }

auto TerrainGenerator::naturalTreeInCell(int cellX, int cellZ, NaturalTree& out) const -> bool {
        int wx, wz, type;
        if (!treeInCell(cellX, cellZ, wx, wz, type)) return false;
        out.cellX = cellX; out.cellZ = cellZ;
        out.base = { wx, getSurfaceY(wx, wz), wz };
        out.typeName = treeNames[(size_t)type].c_str();
        return true;
    }

auto TerrainGenerator::clearTrees(Chunk& chunk, int cx, int cz, const std::function<bool(int, int)>& gone) const -> void {
        const int D = VOXEL_DIM, x0 = cx * D, z0 = cz * D;
        struct Voxel { int at; uint16_t id; };                       // at: (y * D + x) * D + z, from the world's floor
        std::vector<Voxel> out;                                      // what goes
        std::unordered_set<int> stays;                               // what a tree that stays has there
        auto put = [&](int x, int y, int z, uint16_t id, bool goes) {
            x -= x0; z -= z0;
            if (x < 0 || x >= D || z < 0 || z >= D || y < 0 || y >= WORLD_HEIGHT) return;
            const int at = (y * D + x) * D + z;
            if (goes) out.push_back({ at, id }); else stays.insert(at);
        };
        const int R = maxTreeRadius;
        for (int cellX = floorDiv(x0 - R, TREE_CELL); cellX <= floorDiv(x0 + D - 1 + R, TREE_CELL); cellX++)
        for (int cellZ = floorDiv(z0 - R, TREE_CELL); cellZ <= floorDiv(z0 + D - 1 + R, TREE_CELL); cellZ++) {
            int wx, wz, type;
            if (!treeInCell(cellX, cellZ, wx, wz, type)) continue;
            const TreeShape& t = trees[(size_t)type];
            if (wx + t.radius < x0 || wx - t.radius >= x0 + D || wz + t.radius < z0 || wz - t.radius >= z0 + D) continue;
            const int gy = getSurfaceY(wx, wz);
            const bool goes = gone(wx, wz);
            for (const TreeVoxel& v : t.voxels) put(wx + v.dx, gy + v.dy, wz + v.dz, v.id, goes);
        }
        if (decorSet) {
            const int RR = decorSet->maxLargeRadius;
            for (int cellX = floorDiv(x0 - RR, DECOR_CELL); cellX <= floorDiv(x0 + D - 1 + RR, DECOR_CELL); cellX++)
            for (int cellZ = floorDiv(z0 - RR, DECOR_CELL); cellZ <= floorDiv(z0 + D - 1 + RR, DECOR_CELL); cellZ++) {
                DecorPlace dp;
                if (!decorAt(cellX, cellZ, dp) || !dp.shape) continue;
                const bool goes = gone(dp.wx, dp.wz);
                for (const decor::Vox& v : dp.shape->v) if (!v.replace) put(dp.wx + v.dx, dp.wy + v.dy, dp.wz + v.dz, v.id, goes);
            }
        }
        if (out.empty()) return;
        // section by section; the ground itself (and what's under it) stays, and water a trunk stood in comes back
        std::unordered_map<int, TerrainColumn> cols;
        std::vector<std::vector<Voxel>> in((size_t)SECTIONS);
        for (const Voxel& v : out) if (!stays.count(v.at)) in[(size_t)(v.at / VOXEL_COUNT)].push_back({ v.at % VOXEL_COUNT, v.id });
        std::vector<uint16_t> vox;
        for (int si = 0; si < SECTIONS; si++) {
            ChunkSection& sec = chunk.section(si);
            if (in[(size_t)si].empty() || sec.isAir()) continue;
            vox.resize((size_t)VOXEL_COUNT);
            sec.snapshot()->expand(vox.data());
            bool changed = false;
            for (const Voxel& v : in[(size_t)si]) {
                if (vox[(size_t)v.at] != v.id) continue;
                const int key = v.at % (D * D), y = si * D + v.at / (D * D);
                auto it = cols.find(key);
                if (it == cols.end()) it = cols.emplace(key, column(x0 + key / D, z0 + key % D)).first;
                if (y < it->second.ground) continue;
                vox[(size_t)v.at] = y < it->second.waterLevel ? it->second.fluid : (uint16_t)BLOCK_AIR;
                changed = true;
            }
            if (changed) sec.setRle(RleData::build(vox.data()));
        }
    }

auto TerrainGenerator::getSurfaceY(int wx, int wz) const -> int {
        float h = heightNoise.GetNoise((float)wx, (float)wz);
        float d = detailNoise.GetNoise((float)wx, (float)wz)
                  * 0.08f;
        int surfaceY = BASE_HEIGHT +
                       (int)std::floor((h + d) * HILL_HEIGHT);
        return std::max(MIN_SURFACE,
                        std::min(surfaceY, MAX_SURFACE));
    }

auto TerrainGenerator::farTree(int cellX, int cellZ, FarTree& t) const -> bool {
        int wx = 0, wz = 0, type = 0;
        if (!treeInCell(cellX, cellZ, wx, wz, type) || type < 0 || type >= (int)trees.size()) return false;
        const TreeShape& s = trees[(size_t)type];
        t.at = glm::ivec3(wx, getSurfaceY(wx, wz), wz);
        t.height = s.height; t.radius = s.radius; t.kind = type;
        uint16_t ids[8] = {}; int counts[8] = {}; int kinds = 0;
        for (const TreeVoxel& v : s.voxels) {
            if (v.wood || isWood(v.id)) continue;
            int k = 0;
            while (k < kinds && ids[k] != v.id) k++;
            if (k == kinds) { if (kinds == 8) continue; ids[kinds++] = v.id; }
            counts[k]++;
        }
        int best = -1;
        for (int k = 0; k < kinds; k++) if (best < 0 || counts[k] > counts[best]) best = k;
        t.leaf = best >= 0 && counts[best] * 4 >= (int)s.voxels.size() ? ids[best] : (uint16_t)0;   // (mostly wood: a snag)
        return true;
    }

auto TerrainGenerator::landmarkInCell(int cellX, int cellZ, LandmarkPlace& out) const -> bool {
        int64_t key = ((int64_t)cellX << 32) ^ (uint32_t)cellZ;
        {
            std::lock_guard<std::mutex> lock(lmMutex);
            auto it = lmCache.find(key);
            if (it != lmCache.end()) { out = it->second; return out.shape != nullptr; }
        }
        LandmarkPlace lp = findLandmark(cellX, cellZ);
        std::lock_guard<std::mutex> lock(lmMutex);
        lmCache[key] = lp;
        out = lp;
        return lp.shape != nullptr;
    }

auto TerrainGenerator::landmarksNear(int xa, int za, int xb, int zb, std::vector<LandmarkPlace>& out) const -> void {
        if (!decorSet) return;
        const int LC = decor::LANDMARK_CELL;
        for (int cx = floorDiv(xa, LC) - 1; cx <= floorDiv(xb, LC) + 1; cx++)
        for (int cz = floorDiv(za, LC) - 1; cz <= floorDiv(zb, LC) + 1; cz++) {
            LandmarkPlace lp;
            if (!landmarkInCell(cx, cz, lp)) continue;
            int reach = std::max(lp.shape->radius, (int)lp.meadow);
            if (lp.wx + reach < xa || lp.wx - reach > xb || lp.wz + reach < za || lp.wz - reach > zb) continue;
            out.push_back(lp);
        }
        LandmarkPlace sp = spawnLandmark();
        if (sp.shape) {
            int reach = std::max(sp.shape->radius, (int)sp.meadow);
            if (!(sp.wx + reach < xa || sp.wx - reach > xb || sp.wz + reach < za || sp.wz - reach > zb)) out.push_back(sp);
        }
    }

auto TerrainGenerator::nearLandmark(int wx, int wz, int pad) const -> bool {
        std::vector<LandmarkPlace> v;
        int R = (decorSet ? decorSet->maxLandmarkRadius : 0) + 40;
        landmarksNear(wx - R, wz - R, wx + R, wz + R, v);
        for (const LandmarkPlace& lm : v) {
            float r = std::max((float)lm.shape->radius + pad, lm.meadow);
            float dx = (float)(wx - lm.wx), dz = (float)(wz - lm.wz);
            if (dx * dx + dz * dz < r * r) return true;
        }
        return false;
    }

auto TerrainGenerator::spawnLandmark() const -> LandmarkPlace {
        std::call_once(spawnOnce, [this] {
            if (!decorSet || decorSet->spawnLandmark < 0) return;
            int wx, wz;
            if (!spawnLandmarkSpot(wx, wz)) return;
            const decor::Def& d = decorSet->defs[(size_t)decorSet->spawnLandmark];
            if (d.variants.empty()) return;
            spawnLm.def = decorSet->spawnLandmark;
            spawnLm.shape = &d.variants[0];
            spawnLm.wx = wx; spawnLm.wz = wz;
            spawnLm.wy = column(wx, wz).ground;
            spawnLm.meadow = d.meadow;
        });
        return spawnLm;
    }

auto TerrainGenerator::groundPatches(std::vector<TerrainColumn>& cols, int x0, int z0) const -> void {
        const int D = VOXEL_DIM;
        for (int x = 0; x < D; x++)
        for (int z = 0; z < D; z++) {
            TerrainColumn& c = cols[(size_t)x * D + z];
            if (c.eco >= decor::BIOMES || c.waterLevel > c.ground) continue;
            for (const auto& [di, dens] : decorSet->list(decor::Layer::Ground, c.eco)) {
                const decor::Def& d = decorSet->defs[(size_t)di];
                if (d.blocks.empty() || std::find(d.on.begin(), d.on.end(), c.top) == d.on.end()) continue;
                float n = decor::valueNoise(seed, (float)(x0 + x), (float)(z0 + z), d.patchSize, (uint32_t)di * 31u + 5u);
                float n2 = decor::valueNoise(seed, (float)(x0 + x), (float)(z0 + z), d.patchSize * 0.35f, (uint32_t)di * 31u + 6u);
                if (n * 0.75f + n2 * 0.25f > 1.0f - dens * 0.6f) { c.top = d.blocks[0]; break; }
            }
        }
    }

auto TerrainGenerator::placePlants(const std::vector<TerrainColumn>& cols, int x0, int z0,
                     const std::vector<LandmarkPlace>& landmarks,
                     std::vector<PlantPlace>& out, int& top) const -> void {
        if (plantScale <= 0.0f) return;
        const int D = VOXEL_DIM, PC = decor::PLANT_CELL, N = D / PC;
        auto colAt = [&](int x, int z) -> const TerrainColumn& {
            return cols[(size_t)std::clamp(x, 0, D - 1) * D + std::clamp(z, 0, D - 1)];
        };
        for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            int gx = floorDiv(x0, PC) + i, gz = floorDiv(z0, PC) + j;
            int lx = i * PC + 1 + (cellRandom(gx, gz, 102) < 0.5f ? 0 : 1);
            int lz = j * PC + 1 + (cellRandom(gx, gz, 103) < 0.5f ? 0 : 1);
            const TerrainColumn& c = colAt(lx, lz);
            if (c.eco >= decor::BIOMES) continue;
            int wx = x0 + lx, wz = z0 + lz;
            float roll = cellRandom(gx, gz, 101);
            int pick = -1;
            // inside a landmark's meadow: flowers, thinning toward its edge
            for (const LandmarkPlace& lm : landmarks) {
                if (lm.meadow <= 0.0f) continue;
                const decor::Def& ld = decorSet->defs[(size_t)lm.def];
                if (ld.meadowPlants.empty()) continue;
                float dx = (float)(wx - lm.wx), dz = (float)(wz - lm.wz);
                float t = std::sqrt(dx * dx + dz * dz) / lm.meadow;
                if (t >= 1.0f) continue;
                float dens = 0.55f * (1.0f - t * t);
                if (roll < dens) {
                    float n = decor::valueNoise(seed, (float)wx, (float)wz, 6.0f, 900u + (uint32_t)lm.def);
                    pick = ld.meadowPlants[(size_t)((int)(n * 997.0f) % (int)ld.meadowPlants.size())];
                } else roll = (roll - dens) / (1.0f - dens);
                break;
            }
            if (pick < 0) {
                float acc = 0.0f;
                for (const auto& [di, dens] : decorSet->list(decor::Layer::Plant, c.eco)) {
                    const decor::Def& d = decorSet->defs[(size_t)di];
                    float p = dens * plantScale;
                    if (d.patch > 0.0f) {
                        float n = decor::valueNoise(seed, (float)wx, (float)wz, d.patchSize, (uint32_t)di * 7919u + 13u);
                        p *= std::max(0.0f, 1.0f - d.patch + d.patch * (n - 0.3f) * 3.0f);
                    }
                    acc += p;
                    if (roll < acc) { pick = di; break; }
                }
            }
            if (pick < 0) continue;
            const decor::Def& d = decorSet->defs[(size_t)pick];
            if (d.variants.empty()) continue;
            if (!landPlants && (d.water == decor::Water::Dry || d.water == decor::Water::Shore)) continue;
            int depth = c.waterLevel - c.ground, base = c.ground;
            switch (d.water) {
            case decor::Water::Dry:
            case decor::Water::Shore:
                if (depth > 0 || c.deckY >= 0) continue;
                if (d.water == decor::Water::Shore) {
                    bool wet = false;
                    for (int q = -4; q <= 4 && !wet; q += 2)
                        for (int r = -4; r <= 4 && !wet; r += 2) {
                            const TerrainColumn& o = colAt(lx + q, lz + r);
                            wet = o.waterLevel > o.ground;
                        }
                    if (!wet) continue;
                }
                break;
            case decor::Water::Shallow:
                if (depth < 1 || depth > 3 || c.fluid != BLOCK_WATER) continue;
                break;
            case decor::Water::Surface:
                if (depth < 2 || c.fluid != BLOCK_WATER) continue;
                base = c.waterLevel;
                break;
            }
            if (d.water != decor::Water::Surface &&
                std::find(d.on.begin(), d.on.end(), c.top) == d.on.end()) continue;
            if (d.water == decor::Water::Dry || d.water == decor::Water::Shore) {
                int g = c.ground, rise = 0;
                rise = std::max({ std::abs(colAt(lx + 1, lz).ground - g), std::abs(colAt(lx - 1, lz).ground - g),
                                  std::abs(colAt(lx, lz + 1).ground - g), std::abs(colAt(lx, lz - 1).ground - g) });
                if ((float)rise > d.maxSlope + 0.01f) continue;
            }
            int var = (int)(cellRandom(gx, gz, 104) * (float)d.variants.size()) % (int)d.variants.size();
            const decor::Shape& sh = d.variants[(size_t)var];
            out.push_back({ &sh, lx, base, lz, d.water, -1 });
            top = std::max(top, base + sh.top);
        }
    }

auto TerrainGenerator::stampPlants(uint16_t* vox, std::vector<PlantPlace>& plants, int y0) -> void {
        const int D = VOXEL_DIM;
        for (PlantPlace& p : plants) {
            int ly = p.ly - y0;
            if (ly + p.shape->top <= 0 || ly + p.shape->bottom >= D) continue;
            if (p.ok < 0) {
                if (ly < 0 || ly >= D) continue;          // base below this section: decided there
                uint16_t at = vox[Chunk::index(p.lx, ly, p.lz)];
                uint16_t below = ly > 0 ? vox[Chunk::index(p.lx, ly - 1, p.lz)] : (uint16_t)BLOCK_STONE;
                bool room;
                switch (p.water) {
                case decor::Water::Shallow: room = at == BLOCK_WATER; break;
                case decor::Water::Surface: room = at == BLOCK_AIR && below == BLOCK_WATER; break;
                default: room = at == BLOCK_AIR && below != BLOCK_AIR && below != BLOCK_WATER && below != BLOCK_LAVA; break;
                }
                p.ok = room ? 1 : 0;
            }
            if (p.ok == 1) decor::stamp(vox, *p.shape, p.lx, ly, p.lz, p.water == decor::Water::Shallow);
        }
    }

auto TerrainGenerator::findLandmark(int cellX, int cellZ) const -> LandmarkPlace {
        LandmarkPlace none;
        if (!decorSet || landmarkScale <= 0.0f) return none;
        const int LC = decor::LANDMARK_CELL;
        int wx = cellX * LC + LC / 4 + (int)(cellRandom(cellX, cellZ, 71) * (LC / 2));
        int wz = cellZ * LC + LC / 4 + (int)(cellRandom(cellX, cellZ, 72) * (LC / 2));
        TerrainColumn c = column(wx, wz);
        if (c.eco >= decor::BIOMES) return none;
        float roll = cellRandom(cellX, cellZ, 73) / landmarkScale, acc = 0.0f;
        int pick = -1;
        for (const auto& [di, dens] : decorSet->list(decor::Layer::Landmark, c.eco)) {
            acc += dens;
            if (roll < acc) { pick = di; break; }
        }
        if (pick < 0) return none;
        const decor::Def& d = decorSet->defs[(size_t)pick];
        if (d.variants.empty()) return none;
        if (c.waterLevel > c.ground || c.deckY >= 0) return none;
        if (std::find(d.on.begin(), d.on.end(), c.top) == d.on.end()) return none;
        // level enough across its footprint
        int r = std::max(4, d.variants[0].radius / 2);
        int hi = c.ground, lo = c.ground;
        for (int k = 0; k < 4; k++) {
            TerrainColumn o = column(wx + (k == 0 ? r : k == 1 ? -r : 0), wz + (k == 2 ? r : k == 3 ? -r : 0));
            if (o.waterLevel > o.ground) return none;
            hi = std::max(hi, o.ground); lo = std::min(lo, o.ground);
        }
        if ((float)(hi - lo) > d.maxSlope * 2.0f * r) return none;
        if (!landmarkSpotOk(wx, wz)) return none;
        LandmarkPlace lp;
        lp.def = pick;
        lp.shape = &d.variants[(size_t)((int)(cellRandom(cellX, cellZ, 74) * d.variants.size()) % (int)d.variants.size())];
        lp.wx = wx; lp.wz = wz; lp.wy = lo;
        lp.meadow = d.meadow;
        return lp;
    }

auto TerrainGenerator::barkOf(const decor::Def& d, const decor::Shape& sh) -> ::trees::Bark {
        ::trees::Bark b;
        const uint16_t wood = sh.limbs.empty() ? (uint16_t)BLOCK_LOG_Y : sh.limbs[0].id;
        const VoxelTypeDef& w = gRegistry.get(wood);
        b.style = ::trees::barkStyleOf(d.bark);
        if (b.style < 0) b.style = w.bark >= 0 ? w.bark : 0;
        b.color = d.barkColor[0] >= 0.0f ? glm::vec3(d.barkColor[0], d.barkColor[1], d.barkColor[2]) : glm::vec3(w.color[0], w.color[1], w.color[2]);
        b.tones = d.barkTones == 2 || d.barkTones == 4 ? d.barkTones : (b.style == 1 ? 2 : 4);
        return b;
    }

auto TerrainGenerator::cellRandom(int cellX, int cellZ, uint32_t salt) const -> float {
        uint32_t h = (uint32_t)seed * 0x9E3779B1u;
        h ^= (uint32_t)cellX * 0x85EBCA77u;
        h  = (h << 13) | (h >> 19);
        h ^= (uint32_t)cellZ * 0xC2B2AE3Du;
        h  = (h << 15) | (h >> 17);
        h ^= salt * 0x27D4EB2Fu;
        h ^= h >> 15;  h *= 0x2C1B3C6Du;
        h ^= h >> 12;  h *= 0x297A2D39u;
        h ^= h >> 15;
        return (float)(h & 0xFFFFFF) / (float)0x1000000;
    }

auto TerrainGenerator::treeInCell(int cellX, int cellZ,
                            int& wx, int& wz, int& type) const -> bool {
        // Jittered position inside the cell, kept away from
        // the cell edges so trunks never touch
        int margin = 5;
        int span   = TREE_CELL - margin * 2;
        wx = cellX * TREE_CELL + margin +
             (int)(cellRandom(cellX, cellZ, 1) * (float)span);
        wz = cellZ * TREE_CELL + margin +
             (int)(cellRandom(cellX, cellZ, 2) * (float)span);

        // Forest patches: the noise decides how likely a cell
        // is to be filled, from dense woods to open clearings
        float forest = treeNoise.GetNoise((float)wx, (float)wz);
        float chance = (forest - TREE_DENSITY) * 2.5f + 0.35f;
        if (cellRandom(cellX, cellZ, 3) > chance) return false;

        // Tree kind follows a second noise field so the same
        // kinds grow together in groves
        float t    = typeNoise.GetNoise((float)wx, (float)wz);
        float roll = cellRandom(cellX, cellZ, 4);
        if      (t < -0.25f) type = (roll < 0.80f) ? TREE_PINE : TREE_DEAD;
        else if (t <  0.25f) type = (roll < 0.70f) ? TREE_OAK
                                  : (roll < 0.90f) ? TREE_PINE : TREE_ANCIENT;
        else                 type = (roll < 0.60f) ? TREE_OAK
                                  : (roll < 0.90f) ? TREE_ANCIENT : TREE_DEAD;

        type = replaceTree(type, cellX, cellZ);
        // A tree must fit under the top of the world — on high
        // ground fall back to a shorter kind
        int ground = getSurfaceY(wx, wz);
        if (ground + trees[type].height > WORLD_HEIGHT)
            type = TREE_OAK;
        if (ground + trees[type].height > WORLD_HEIGHT)
            type = TREE_DEAD;
        return ground + trees[type].height <= WORLD_HEIGHT;
    }

auto TerrainGenerator::makeTreeShape(const Chunk& src) -> TreeShape {
        TreeShape shape;
        for (int y = 0; y < VOXEL_DIM; y++)
        for (int x = 0; x < VOXEL_DIM; x++)
        for (int z = 0; z < VOXEL_DIM; z++) {
            uint16_t id = src.typeAt(x, y, z);
            if (id == BLOCK_AIR) continue;
            int dx = x - STRUCTURE_ORIGIN_X;
            int dz = z - STRUCTURE_ORIGIN_Z;
            shape.voxels.push_back(
                { (int8_t)dx, (int8_t)dz, (uint8_t)y, id });
            shape.height = std::max(shape.height, y + 1);
            shape.radius = std::max(shape.radius,
                std::max(std::abs(dx), std::abs(dz)));
        }
        return shape;
    }

auto TerrainGenerator::stampTree(uint16_t* vox, const TreeShape& tree,
                          int lx, int ly, int lz) -> void {
        const int D = VOXEL_DIM;
        for (const TreeVoxel& v : tree.voxels) {
            int x = lx + v.dx;
            int y = ly + v.dy;
            int z = lz + v.dz;
            if (x < 0 || x >= D || z < 0 || z >= D ||
                y < 0 || y >= D) continue;

            uint16_t& dst = vox[Chunk::index(x, y, z)];
            // Leaves only grow into open air; wood replaces
            // leaves so trunks stay whole where crowns overlap
            if (dst == BLOCK_AIR ||
                (dst == BLOCK_LEAVES && v.id != BLOCK_LEAVES) ||
                (v.wood && dst == BLOCK_WATER))
                dst = v.id;
        }
    }
