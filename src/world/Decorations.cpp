// Decorations.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Decorations.h"

auto decor::valueNoise(int seed, float x, float z, float scale, uint32_t salt) -> float {
    float fx = x / scale, fz = z / scale;
    int ix = (int)std::floor(fx), iz = (int)std::floor(fz);
    float tx = fx - ix, tz = fz - iz;
    tx = tx * tx * (3 - 2 * tx); tz = tz * tz * (3 - 2 * tz);
    auto h = [&](int a, int b) { return hash01((uint32_t)a ^ ((uint32_t)seed * 7919u), (uint32_t)b, salt); };
    float a = h(ix, iz), b = h(ix + 1, iz), c = h(ix, iz + 1), d = h(ix + 1, iz + 1);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
}

auto decor::ShapeBuilder::add(int x, int y, int z, uint16_t id, bool replace) -> void {
        if (!id) return;
        if (open) s.limbs.back().vox.push_back({ (int8_t)x, (int8_t)z, (int16_t)y, 0, 0 });
        uint64_t k = ((uint64_t)(uint16_t)(int16_t)x << 32) | ((uint64_t)(uint16_t)(int16_t)z << 16) | (uint16_t)(int16_t)y;
        auto it = at.find(k);
        if (it != at.end()) { s.v[it->second].id = id; s.v[it->second].replace = replace; return; }
        at[k] = s.v.size();
        s.v.push_back({ (int8_t)x, (int8_t)z, (int16_t)y, id, (uint8_t)replace });
    }

auto decor::ShapeBuilder::finish() -> Shape {
        s.top = 0; s.bottom = 0; s.radius = 0;
        for (auto& v : s.v) {
            s.top = std::max(s.top, v.dy + 1);
            s.bottom = std::min(s.bottom, (int)v.dy);
            s.radius = std::max({ s.radius, std::abs((int)v.dx), std::abs((int)v.dz) });
        }
        return std::move(s);
    }

auto decor::Recipes::build(const Def& d, int var) -> Shape {
        uint32_t h = hash3((uint32_t)std::hash<std::string>{}(d.name), (uint32_t)var, 77);
        auto rnd = [&]() { h = h * 1664525u + 1013904223u; return (h >> 8) / 16777216.0f; };
        auto rint = [&](int lo, int hi) { return lo + (int)(rnd() * (hi - lo + 1)) % std::max(1, hi - lo + 1); };
        auto B = [&](size_t i) -> uint16_t { return i < d.blocks.size() ? d.blocks[i] : 0; };
        ShapeBuilder sb;
        // the 3 × 3 around the base, centre first
        static const int RING[9][2] = { {0,0},{1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1} };
        auto pickRing = [&](int n) {
            std::vector<int> idx = { 0 };
            std::vector<int> rest = { 1,2,3,4,5,6,7,8 };
            while ((int)idx.size() < n && !rest.empty()) {
                int k = (int)(rnd() * rest.size()) % (int)rest.size();
                idx.push_back(rest[(size_t)k]); rest.erase(rest.begin() + k);
            }
            return idx;
        };
        const std::string& r = d.recipe;

        if (r == "sprite") {
            // a stack of one sprite block: drawn as one flat picture as
            // tall as the stack (see VoxelRegistry 'render = "sprite"')
            int hh = rint(d.hMin, d.hMax);
            for (int y = 0; y < hh; y++) sb.add(0, y, 0, B(0));
        }
        else if (r == "tuft" || r == "tall_grass") {
            bool tall = r == "tall_grass";
            int n = tall ? rint(3, 6) : rint(2, 4);
            auto cols = pickRing(n);
            for (size_t k = 0; k < cols.size(); k++) {
                int x = RING[cols[k]][0], z = RING[cols[k]][1];
                int hh = k == 0 ? d.hMax : rint(d.hMin, std::max(d.hMin, d.hMax - 1));
                for (int y = 0; y < hh; y++) sb.add(x, y, z, (y == hh - 1 && B(1)) ? B(1) : B(0));
                // tall grass leans: the tip steps over one
                if (tall && hh >= 3 && rnd() < 0.4f) {
                    int lx = std::clamp(x + (rnd() < 0.5f ? 1 : -1), -1, 1);
                    sb.add(lx, hh, z, B(1) ? B(1) : B(0));
                }
            }
        }
        else if (r == "flower") {
            int hh = rint(d.hMin, d.hMax);
            for (int y = 0; y < hh; y++) sb.add(0, y, 0, B(0));
            if (hh >= 2 && rnd() < 0.6f) {              // a leaf
                int k = rint(1, 4);
                sb.add(RING[k][0], rint(0, hh / 2), RING[k][1], B(2) ? B(2) : B(0));
            }
            sb.add(0, hh, 0, B(1));
            if (d.size >= 2)
                for (int k = 1; k <= 4; k++) sb.add(RING[k][0], hh, RING[k][1], B(1));
            if (d.size >= 3) sb.add(0, hh + 1, 0, B(1));
        }
        else if (r == "fern") {
            int hh = rint(d.hMin, d.hMax);
            for (int y = 0; y < hh; y++) sb.add(0, y, 0, B(0));
            auto fr = pickRing(rint(5, 9));
            for (size_t k = 1; k < fr.size(); k++) {
                int x = RING[fr[k]][0], z = RING[fr[k]][1];
                int y = std::max(0, hh - 1 - rint(0, 1));
                sb.add(x, y, z, B(0));
                if (rnd() < 0.5f && y > 0) sb.add(x, y - 1, z, B(0));   // frond tips droop
            }
        }
        else if (r == "reed") {
            int n = rint(1, 3);
            auto cols = pickRing(n);
            int tallest = 0;
            for (size_t k = 0; k < cols.size(); k++) {
                int x = RING[cols[k]][0], z = RING[cols[k]][1];
                int hh = k == 0 ? d.hMax : rint(d.hMin, d.hMax);
                tallest = std::max(tallest, hh);
                for (int y = 0; y < hh; y++) sb.add(x, y, z, B(0));
                if (B(1) && hh >= 4 && (k == 0 || rnd() < 0.4f)) {      // cattail head below the tip
                    sb.add(x, hh - 3, z, B(1)); sb.add(x, hh - 2, z, B(1));
                }
            }
        }
        else if (r == "lily") {
            for (int k = 0; k < 9; k++) {
                if (k >= 5 && rnd() < 0.5f) continue;        // ragged corners
                sb.add(RING[k][0], 0, RING[k][1], B(0));
            }
            if (B(1) && rnd() < 0.35f) sb.add(0, 1, 0, B(1));
        }
        else if (r == "mushroom") {
            int count = d.size >= 2 ? 1 : rint(1, 3);
            auto at = pickRing(count);
            for (size_t k = 0; k < at.size(); k++) {
                int x = RING[at[k]][0], z = RING[at[k]][1];
                int hh = k == 0 ? rint(d.hMin, d.hMax) : d.hMin;
                for (int y = 0; y < hh; y++) sb.add(x, y, z, B(1));
                sb.add(x, hh, z, B(0));
                if (d.size >= 2 && k == 0)
                    for (int q = 1; q <= 4; q++) sb.add(RING[q][0], hh, RING[q][1], B(0));
            }
        }
        else if (r == "cushion") {
            for (int k = 0; k < 9; k++) {
                if (k >= 5 && rnd() < 0.4f) continue;
                int x = RING[k][0], z = RING[k][1];
                sb.add(x, 0, z, (B(1) && rnd() < 0.3f) ? B(1) : B(0));
                if (d.hMax >= 2 && (k == 0 || (k <= 4 && rnd() < 0.5f)))
                    sb.add(x, 1, z, (B(1) && rnd() < 0.45f) ? B(1) : B(0));
            }
        }
        else if (r == "pebble") {
            int n = rint(1, 2);
            auto at = pickRing(n);
            for (int k : at) sb.add(RING[k][0], 0, RING[k][1], B(0));
        }
        // ── Larger decorations ────────────────────────────
        else if (r == "bush") {
            float rad = d.size >= 2 ? 2.8f + rnd() * 1.2f : 1.6f + rnd() * 1.0f;
            float hgt = d.size >= 2 ? 3.0f + rnd() * 1.5f : 1.8f + rnd() * 1.0f;
            int R = (int)std::ceil(rad) + 1;
            float ox = rnd() * 100.0f;
            for (int y = 0; y <= (int)hgt + 1; y++)
            for (int z = -R; z <= R; z++)
            for (int x = -R; x <= R; x++) {
                float dy = (y - hgt * 0.45f) / (hgt * 0.6f);
                float dd = std::sqrt((x * x + z * z) / (rad * rad) + dy * dy) +
                           (valueNoise(var, x + ox, z + y * 3.0f, 1.3f, 5) - 0.5f) * 0.5f;
                if (dd < 1.0f) sb.add(x, y, z, (B(1) && dd > 0.7f && rnd() < 0.18f) ? B(1) : B(0));
            }
            if (d.size >= 2) sb.add(0, 0, 0, BLOCK_LOG_Y);
        }
        else if (r == "log") {
            bool alongX = (var & 1) == 0;
            int len = rint(6, 13);
            uint16_t id = alongX ? B(0) : (B(1) ? B(1) : B(0));
            bool thick = rnd() < 0.5f;
            {   // (as a rod too, for round trunks: along its middle)
                const float c = thick ? 0.5f : 0.0f, r = thick ? 1.05f : 0.6f;
                if (alongX) sb.beginLimb((float)(-len / 2) - 0.4f, c, c, (float)(len / 2) + 0.4f, c, c, r, r, id);
                else        sb.beginLimb(c, c, (float)(-len / 2) - 0.4f, c, c, (float)(len / 2) + 0.4f, r, r, id);
            }
            for (int i = -len / 2; i <= len / 2; i++)
                for (int a = 0; a <= (thick ? 1 : 0); a++)
                    for (int y = 0; y <= (thick ? 1 : 0); y++)
                        sb.add(alongX ? i : a, y, alongX ? a : i, id);
            sb.endLimb();
            if (B(2) && rnd() < 0.5f)
                for (int k = 0; k < 4; k++) {
                    int i = len / 2 - rint(0, 2), a = rint(-1, 1);
                    sb.add(alongX ? i : a, thick ? 2 : 1, alongX ? a : i, B(2));
                }
        }
        else if (r == "stones") {
            int count = rint(3, 6);
            for (int k = 0; k < count; k++) {
                int x = rint(-2, 2), z = rint(-2, 2);
                sb.add(x, -1, z, B(0));
                sb.add(x, 0, z, B(0));
                if (rnd() < 0.35f) sb.add(x, 1, z, B(1) ? B(1) : B(0));
            }
        }
        else if (r == "thorn") {
            int branches = rint(3, 5);
            for (int b = 0; b < branches; b++) {
                float a = rnd() * 6.283f, x = 0, z = 0, y = 0;
                int len = rint(3, 6);
                for (int k = 0; k < len; k++) {
                    x += std::cos(a) * 0.7f; z += std::sin(a) * 0.7f; y += 0.6f + rnd() * 0.3f;
                    a += (rnd() - 0.5f) * 0.9f;
                    sb.add((int)std::round(x), (int)y, (int)std::round(z), B(0));
                    if (B(1) && rnd() < 0.15f) sb.add((int)std::round(x), (int)y + 1, (int)std::round(z), B(1));
                }
            }
            sb.add(0, 0, 0, B(0));
        }
        else if (r == "shard") {
            int n = rint(1, 3);
            for (int k = 0; k < n; k++) {
                int x = k == 0 ? 0 : rint(-2, 2), z = k == 0 ? 0 : rint(-2, 2);
                int hh = k == 0 ? rint(d.hMin, d.hMax) : rint(2, std::max(2, d.hMin));
                int lean = rnd() < 0.5f ? 1 : -1;
                bool alongX = rnd() < 0.5f;
                for (int y = -1; y < hh; y++) {
                    int off = (y > hh / 2) ? lean : 0;
                    sb.add(x + (alongX ? off : 0), y, z + (alongX ? 0 : off), B(0));
                    if (y < hh / 2) sb.add(x + (alongX ? 0 : 1), y, z + (alongX ? 1 : 0), B(0));
                }
            }
        }
        else if (r == "vent") {
            // a glowing crack in the ground, crusted at the edges
            float a = rnd() * 3.1416f;
            int len = rint(4, 8);
            for (int i = -len / 2; i <= len / 2; i++) {
                int x = (int)std::round(std::cos(a) * i), z = (int)std::round(std::sin(a) * i + std::sin(i * 1.3f) * 0.6f);
                sb.add(x, -1, z, B(1), true);
                sb.add(x, -2, z, B(1), true);
                for (int q = 1; q <= 4; q++) {
                    int ex = x + RING[q][0], ez = z + RING[q][1];
                    if (sb.has(ex, -1, ez)) continue;
                    if (B(2) && rnd() < 0.4f) sb.add(ex, -1, ez, B(2), true);
                    else if (rnd() < 0.3f) sb.add(ex, 0, ez, B(0));
                }
            }
        }
        // ── Landmarks ─────────────────────────────────────
        else if (r == "willow")          willow(sb, d, rnd);
        else if (r == "twisted_oak" || r == "snag") twistedOak(sb, d, rnd);
        else if (r == "birch")           birch(sb, d, rnd);
        else if (r == "pillar")          pillar(sb, d, rnd);
        else if (r == "hoodoo")          hoodoo(sb, d, rnd);
        else if (r == "fumarole")        fumarole(sb, d, rnd);
        else if (r == "maple")           maple(sb, d, rnd);
        else if (r == "cypress")         cypress(sb, d, rnd);
        else if (r == "mangrove")        mangrove(sb, d, rnd);
        else if (r == "standing_stones") standingStones(sb, d, rnd, rint);
        else if (r == "stone_circle")    stoneCircle(sb, d, rnd, rint);
        else if (r == "cairn")           cairn(sb, d, rnd);
        else {
            std::cerr << "decorations.toml: " << d.name << ": unknown recipe '" << r << "'\n";
            sb.add(0, 0, 0, B(0) ? B(0) : BLOCK_STONE);
        }
        return sb.finish();
    }

auto decor::Set::plantFromBlocks(const std::vector<uint16_t>& ids) const -> int {
        int best = -1; float bestScore = -1;
        for (size_t i = 0; i < defs.size(); i++) {
            const Def& d = defs[i];
            if (d.layer != Layer::Plant) continue;
            bool all = true; int hit = 0;
            for (uint16_t id : ids) {
                if (std::find(d.blocks.begin(), d.blocks.end(), id) == d.blocks.end()) { all = false; break; }
            }
            if (!all) continue;
            for (uint16_t b : d.blocks) if (std::find(ids.begin(), ids.end(), b) != ids.end()) hit++;
            float score = d.blocks.empty() ? 0 : (float)hit / (float)d.blocks.size();
            if (score > bestScore) { bestScore = score; best = (int)i; }
        }
        return best;
    }

auto decor::Loader::load(const VoxelRegistry& reg, const char* path) -> std::shared_ptr<const Set> {
        auto set = std::make_shared<Set>();
        try {
            auto tbl = toml::parse_file(path);
            read(*set, reg, tbl, "plant",    Layer::Plant);
            read(*set, reg, tbl, "decor",    Layer::Large);
            read(*set, reg, tbl, "ground",   Layer::Ground);
            read(*set, reg, tbl, "landmark", Layer::Landmark);
            read(*set, reg, tbl, "tree",     Layer::Tree);
        } catch (const toml::parse_error& e) {
            std::cerr << "decorations.toml parse error: " << e << "\n";
        }
        // meadow plants by name, now every plant is known
        for (auto& d : set->defs)
            for (const std::string& n : pendingMeadow()[d.name]) {
                int i = set->find(n);
                if (i >= 0) d.meadowPlants.push_back(i);
                else std::cerr << "decorations.toml: " << d.name << ": meadow plant '" << n << "' not found\n";
            }
        pendingMeadow().clear();
        for (size_t i = 0; i < set->defs.size(); i++) {
            Def& d = set->defs[i];
            int nVar = (d.layer == Layer::Landmark || d.layer == Layer::Tree) ? 3 : d.layer == Layer::Ground ? 0 : 8;
            for (int v = 0; v < nVar; v++) {
                Shape s = Recipes::build(d, v);
                if (d.layer == Layer::Plant) {
                    // a plant must stay inside its 3 × 3 so it fits its square
                    s.v.erase(std::remove_if(s.v.begin(), s.v.end(),
                              [](const Vox& q) { return std::abs(q.dx) > 1 || std::abs(q.dz) > 1; }), s.v.end());
                    s.radius = std::min(s.radius, 1);
                }
                if (d.layer == Layer::Large) set->maxLargeRadius = std::max(set->maxLargeRadius, s.radius);
                if (d.layer == Layer::Landmark) set->maxLandmarkRadius = std::max(set->maxLandmarkRadius, s.radius);
                d.variants.push_back(std::move(s));
            }
            if (d.layer == Layer::Landmark && d.spawn) set->spawnLandmark = (int)i;
            for (int b = 0; b < BIOMES; b++)
                if (d.density[(size_t)b] > 0) set->byBiome[(int)d.layer][(size_t)b].push_back({ (int)i, d.density[(size_t)b] });
        }
        size_t n[5] = {};
        for (auto& d : set->defs) n[(int)d.layer]++;
        std::cout << "Decorations: " << n[0] << " plants, " << n[1] << " decor, " << n[2] << " ground patches, "
                  << n[3] << " landmarks, " << n[4] << " trees from " << path << "\n";
        return set;
    }

auto decor::Loader::prettify(const std::string& s) -> std::string {
        std::string out; bool up = true;
        for (char c : s) {
            if (c == '_') { out += ' '; up = true; continue; }
            out += up ? (char)std::toupper((unsigned char)c) : c;
            up = false;
        }
        return out;
    }

auto decor::Loader::read(Set& set, const VoxelRegistry& reg, toml::table& tbl, const char* key, Layer layer) -> void {
        auto* arr = tbl[key].as_array();
        if (!arr) return;
        for (auto& e : *arr) {
            auto* t = e.as_table();
            if (!t) continue;
            Def d;
            d.layer  = layer;
            d.name   = (*t)["name"].value_or(std::string("decoration"));
            d.display = (*t)["display"].value_or(prettify(d.name));
            d.recipe = (*t)["recipe"].value_or(std::string(layer == Layer::Ground ? "patch" : "tuft"));
            auto blockId = [&](const std::string& n) -> uint16_t {
                int id = reg.getIDByName(n);
                if (id <= 0) { std::cerr << "decorations.toml: " << d.name << ": unknown block '" << n << "'\n"; return 0; }
                return (uint16_t)id;
            };
            if (auto* b = (*t)["blocks"].as_array())
                for (auto& x : *b) d.blocks.push_back(blockId(x.value_or(std::string())));
            if (auto* h = (*t)["height"].as_array(); h && h->size() >= 2) {
                d.hMin = (int)(*h)[0].value_or((int64_t)1);
                d.hMax = std::max(d.hMin, (int)(*h)[1].value_or((int64_t)1));
            }
            d.size      = (int)(*t)["size"].value_or((int64_t)1);
            d.patch     = (float)(*t)["patch"].value_or(0.0);
            d.patchSize = (float)(*t)["patch_size"].value_or(24.0);
            d.maxSlope  = (float)(*t)["slope"].value_or(1.0);
            d.spawn     = (*t)["spawn"].value_or(false);
            d.scale     = (float)(*t)["scale"].value_or(1.0);
            d.twist     = (float)(*t)["twist"].value_or(1.0);
            d.replaces  = (*t)["replaces"].value_or(std::string());
            d.bark      = (*t)["bark"].value_or(std::string());
            d.barkTones = (int)(*t)["bark_tones"].value_or((int64_t)0);
            if (auto* bc = (*t)["bark_color"].as_array())
                for (int k = 0; k < 3 && k < (int)bc->size(); k++) d.barkColor[k] = (float)(*bc)[k].value_or(0.5);
            d.meadow    = (float)(*t)["meadow"].value_or(0.0);
            std::string w = (*t)["water"].value_or(std::string("dry"));
            d.water = w == "shore" ? Water::Shore : w == "shallow" ? Water::Shallow : w == "surface" ? Water::Surface : Water::Dry;
            if (auto* o = (*t)["on"].as_array())
                for (auto& x : *o) if (uint16_t id = blockId(x.value_or(std::string()))) d.on.push_back(id);
            if (d.on.empty() && d.water != Water::Surface) d.on = { BLOCK_GRASS };
            if (auto* m = (*t)["meadow_plants"].as_array())
                for (auto& x : *m) pendingMeadow()[d.name].push_back(x.value_or(std::string()));
            if (auto* bt = (*t)["biomes"].as_table())
                for (auto& [k, v] : *bt) {
                    std::string bk(k.str());
                    float dens = (float)v.value_or(0.0);
                    bool found = false;
                    for (int b = 0; b < island::BIOME_COUNT; b++)
                        if (bk == "all" || biomeKey(b) == bk) { d.density[(size_t)b] = dens; found = true; }
                    if (!found) std::cerr << "decorations.toml: " << d.name << ": unknown biome '" << bk << "'\n";
                }
            // swatch: the most telling block (a flower's head, a mushroom's cap)
            bool second = d.recipe == "flower" || d.recipe == "willow";
            uint16_t sw = d.blocks.empty() ? 0 : d.blocks[second && d.blocks.size() > 1 ? 1 : 0];
            if (d.recipe == "tuft" || d.recipe == "reed") sw = d.blocks.size() > 1 && d.recipe == "reed" ? d.blocks[1] : sw;
            if (sw) for (int k = 0; k < 3; k++) d.color[k] = reg.get(sw).color[k];
            set.defs.push_back(std::move(d));
        }
    }

auto decor::stamp(uint16_t* vox, const Shape& s, int lx, int ly, int lz, bool fillWater) -> void {
    const int D = VOXEL_DIM;
    for (const Vox& v : s.v) {
        int x = lx + v.dx, y = ly + v.dy, z = lz + v.dz;
        if (x < 0 || x >= D || z < 0 || z >= D || y < 0 || y >= D) continue;
        uint16_t& dst = vox[(size_t)(y * D + x) * D + z];
        if (v.replace) { if (dst != BLOCK_AIR && dst != BLOCK_WATER && dst != BLOCK_LAVA) dst = v.id; }
        else if (dst == BLOCK_AIR || (fillWater && dst == BLOCK_WATER) ||
                 (dst == BLOCK_LEAVES && v.id != BLOCK_LEAVES && s.top > 12)) dst = v.id;
    }
}
