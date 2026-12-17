// StarterGenerator.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "StarterGenerator.h"

StarterGenerator::StarterGenerator(uint64_t seed, int sizeChunks, const std::string& layoutPath) : SkyGenerator(seed, sizeChunks, layoutPath) {
        decorSet = decor::current();                  // grass and flowers (the sky world has none)
        sandId = idOf("sand", BLOCK_DIRT); gravelId = idOf("gravel", BLOCK_DIRT);
        brickId = idOf("stone_bricks", BLOCK_STONE); cobbleId = idOf("cobblestone", BLOCK_STONE);
        shore.SetSeed((int)(seed % 1000000) + 31); shore.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); shore.SetFrequency(1.0f);
        loadPlaces(layoutPath);
    }

auto StarterGenerator::kindAt(float wx, float wz, const Span* known) const -> Kind {
        Span s = known ? *known : spanAt(wx, wz);
        if (s.island < 0) return Kind::Void;
        if (!P.ok || skyLayout().islands[(size_t)s.island].role != "start") return s.in < 0.04f ? Kind::Rim : Kind::Grass;
        const glm::vec2 p(wx, wz);
        if (inBox(p, P.dockLo, P.dockHi) && lakeAt(p) < 1.15f) return Kind::Dock;
        const float lk = lakeAt(p);
        if (lk < 1.0f) return Kind::Lake;
        const float st = distTo(p, P.stream);
        if (st < STREAM_W && lk > 0.9f) return Kind::Stream;
        if (s.in < 0.04f) return Kind::Rim;
        const float g = glm::length(p - P.gate);
        if (g < P.riseR) return Kind::Rise;
        if (g < P.riseR + RAMP) return Kind::RiseEdge;
        if (lk < 1.12f) return Kind::Shore;
        if (st < STREAM_W + 1.5f) return Kind::Bank;
        if (glm::length(p - P.bonfire) < 7.0f) return Kind::Bonfire;
        if (inBox(p, P.home - glm::vec2(LOT), P.home + glm::vec2(LOT))) return Kind::Lot;
        if (inBox(p, P.market - glm::vec2(18.0f, 10.0f), P.market + glm::vec2(18.0f, 10.0f))) return Kind::Lot;   // (the fish market's)
        for (const auto& path : P.paths) if (distTo(p, path) < PATH_W) return Kind::Path;
        return Kind::Grass;
    }

auto StarterGenerator::column(int wx, int wz) const -> TerrainColumn {
        const float x = (float)wx + 0.5f, z = (float)wz + 0.5f;
        Span s = spanAt(x, z);
        TerrainColumn c = SkyGenerator::column(wx, wz);
        if (s.island < 0) return c;
        const Kind k = kindAt(x, z, &s);
        if (k == Kind::Void) return c;
        const int L = P.level;
        if (k != Kind::Rim) c.top = BLOCK_GRASS;
        c.eco = (uint8_t)island::Plains;
        const glm::vec2 p(x, z);
        switch (k) {
        case Kind::Lake: {
            // deepest in the middle; the water one below the grass
            const float r = lakeAt(p);
            const int depth = 1 + (int)std::lround((P.lakeDepth - 1.0f) * (1.0f - r * r));
            c.ground = L - 1 - depth; c.waterLevel = L - 1;
            c.top = r > 0.7f ? sandId : gravelId; c.sub = sandId; c.subDepth = 2;
            c.eco = decor::ECO_NONE;
            break;
        }
        case Kind::Dock:
            // planks over the water, level with the grass (deckY: the deck's voxel)
            if (lakeAt(p) < 1.0f) {
                const float r = lakeAt(p);
                const int depth = 1 + (int)std::lround((P.lakeDepth - 1.0f) * (1.0f - r * r));
                c.ground = L - 1 - depth; c.waterLevel = L - 1;
                c.top = sandId; c.sub = sandId;
            } else {
                c.ground = L; c.top = sandId;
            }
            c.deckY = L - 1; c.deck = BLOCK_PLANKS;
            c.eco = decor::ECO_NONE;
            break;
        case Kind::Stream: {
            // down with the ground to the edge, the water one below the banks
            const int g = c.ground;
            c.ground = g - 3; c.waterLevel = g - 1;
            c.top = gravelId; c.sub = sandId;
            c.eco = decor::ECO_NONE;
            break;
        }
        case Kind::Shore: case Kind::Bank:
            c.ground = std::min(c.ground, L); c.top = sandId; c.eco = decor::ECO_NONE; break;
        case Kind::Rise:
            c.ground = L + (int)P.riseH;
            c.top = glm::length(p - P.gate) < P.riseR - 4.0f ? brickId : cobbleId;
            c.sub = cobbleId; c.subDepth = 3; c.eco = decor::ECO_NONE;
            break;
        case Kind::RiseEdge: {
            const float t = (glm::length(p - P.gate) - P.riseR) / RAMP;      // 0 at the top's edge … 1 at the foot
            c.ground = L + (int)std::lround(P.riseH * (1.0f - t));
            c.top = distTo(p, P.paths.empty() ? std::vector<glm::vec2>{} : P.paths[0]) < PATH_W ? gravelId : cobbleId;
            c.eco = decor::ECO_NONE;
            break;
        }
        case Kind::Lot: case Kind::Bonfire:
            c.ground = L; c.eco = decor::ECO_NONE;
            if (k == Kind::Bonfire) c.top = gravelId;
            break;
        case Kind::Path:
            c.top = gravelId; c.eco = decor::ECO_NONE; break;
        default: break;
        }
        return c;
    }

auto StarterGenerator::treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const -> bool {
        const int margin = 5, span = TREE_CELL - margin * 2;
        wx = cellX * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 1) * (float)span);
        wz = cellZ * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 2) * (float)span);
        Span s = spanAt((float)wx + 0.5f, (float)wz + 0.5f);
        if (s.island < 0 || !P.ok || skyLayout().islands[(size_t)s.island].role != "start") return false;
        if (s.in < 0.07f || s.in > 0.55f) return false;                 // a ring in from the edge
        if (kindAt((float)wx + 0.5f, (float)wz + 0.5f, &s) != Kind::Grass) return false;
        const glm::vec2 p((float)wx, (float)wz);
        if (lakeAt(p) < 1.35f || distTo(p, P.stream) < 9.0f) return false;
        for (const auto& path : P.paths) if (distTo(p, path) < 7.0f) return false;
        if (glm::length(p - P.home) < LOT + 12.0f || glm::length(p - P.gate) < P.riseR + RAMP + 8.0f ||
            glm::length(p - P.bonfire) < 16.0f || glm::length(p - P.lookout) < 12.0f) return false;
        if (inBox(p, P.meadowLo - glm::vec2(6.0f), P.meadowHi + glm::vec2(6.0f))) return false;
        if (cellRandom(cellX, cellZ, 3) > 0.75f) return false;
        type = cellRandom(cellX, cellZ, 4) < 0.7f ? TREE_OAK : TREE_PINE;
        return true;
    }

auto StarterGenerator::gateSite(glm::ivec3& at, int& axis) const -> bool {
        if (!P.ok) return false;
        const int x = (int)P.gate.x, z = (int)P.gate.y;
        at = { x, getSurfaceY(x, z), z };            // (the gate's base: the first air, Gate::build)
        axis = 0;
        return true;
    }

auto StarterGenerator::preview(int N, float& boxLo, float& boxSize) const -> std::vector<uint32_t> {
        std::vector<uint32_t> out((size_t)N * N, SKY);
        const Island* is = island("start");
        if (!is) return out;
        boxSize = is->radius * 2.6f; boxLo = 0.0f;
        const float x0 = is->x - boxSize * 0.5f, z0 = is->z - boxSize * 0.5f, cell = boxSize / (float)N;
        boxLo = x0;
        std::vector<float> h((size_t)N * N, 0.0f);
        std::vector<Kind> kinds((size_t)N * N, Kind::Void);
        for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
            const float x = x0 + (i + 0.5f) * cell, z = z0 + (j + 0.5f) * cell;
            Span s = spanAt(x, z);
            kinds[(size_t)j * N + i] = kindAt(x, z, &s);
            h[(size_t)j * N + i] = s.island >= 0 ? (float)column((int)x, (int)z).ground : 0.0f;
        }
        // trees: the cells' trees, a few preview cells round each trunk
        std::vector<uint8_t> tree((size_t)N * N, 0);
        for (int cz = (int)(z0 / TREE_CELL) - 1; cz <= (int)((z0 + boxSize) / TREE_CELL) + 1; cz++)
        for (int cx = (int)(x0 / TREE_CELL) - 1; cx <= (int)((x0 + boxSize) / TREE_CELL) + 1; cx++) {
            int tx, tz, ty;
            if (cx < 0 || cz < 0 || !treeInCell(cx, cz, tx, tz, ty)) continue;
            const int ci = (int)(((float)tx - x0) / cell), cj = (int)(((float)tz - z0) / cell);
            const int r = std::max(1, (int)std::lround(7.0f / cell));
            for (int dj = -r; dj <= r; dj++) for (int di = -r; di <= r; di++)
                if (di * di + dj * dj <= r * r && ci + di >= 0 && cj + dj >= 0 && ci + di < N && cj + dj < N) tree[(size_t)(cj + dj) * N + ci + di] = 1;
        }
        for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
            const size_t q = (size_t)j * N + i;
            Kind k = kinds[q];
            if (k == Kind::Void) { out[q] = SKY; continue; }
            uint32_t c = colourOf(k, i, j);
            if (tree[q] && k == Kind::Grass) c = 0x2c5a34;          // Forest
            // hill shading, lit from the north-west (as MainMenuScreen's)
            auto el = [&](int a, int b) { a = std::clamp(a, 0, N - 1); b = std::clamp(b, 0, N - 1); return h[(size_t)b * N + a]; };
            const float shade = std::clamp(1.0f + (el(i - 1, j - 1) - el(i + 1, j + 1)) * 0.04f, 0.7f, 1.3f);
            auto ch = [&](int sh) { return (uint32_t)std::min(255.0f, (float)((c >> sh) & 255) * shade); };
            out[q] = (ch(16) << 16) | (ch(8) << 8) | ch(0);
        }
        return out;
    }

auto StarterGenerator::distTo(glm::vec2 p, const std::vector<glm::vec2>& line) -> float {
        float best = 1e9f;
        for (size_t i = 1; i < line.size(); i++) {
            glm::vec2 a = line[i - 1], ab = line[i] - a;
            float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-4f), 0.0f, 1.0f);
            best = std::min(best, glm::length(p - (a + ab * t)));
        }
        return best;
    }

auto StarterGenerator::colourOf(Kind k, int i, int j) -> uint32_t {
        switch (k) {
        case Kind::Rim: return 0x6a6156;                            // Sea cliffs
        case Kind::Lake: return 0x3a90b4;                           // Plains lake
        case Kind::Stream: return 0x2f86b8;                         // Lowland river
        case Kind::Shore: case Kind::Bank: return 0xd2c09a;         // Beach
        case Kind::Path: case Kind::Bonfire: return 0xb49670;       // Road
        case Kind::Rise: case Kind::RiseEdge: return 0x6d7c74;      // Plateau
        case Kind::Lot: return 0x9bb85a;
        case Kind::Dock: return 0xefe4cc;                           // Bridge
        default: {
            uint32_t h = (uint32_t)i * 374761393u + (uint32_t)j * 668265263u;
            h = (h ^ (h >> 13)) * 1274126177u;
            return (h >> 16) % 7 == 0 ? 0x6f9444 : 0x9bb85a;        // Grassland / Plains
        }
        }
    }

auto StarterGenerator::loadPlaces(const std::string& path) -> void {
        const Island* is = island("start");
        if (!is) return;
        toml::table t;
        try { t = toml::parse_file(path); } catch (...) { return; }
        auto* st = t["starter"].as_table();
        if (!st) return;
        const glm::vec2 mid(is->x, is->z);
        auto pt = [&](const toml::node* n, glm::vec2 def) {
            if (auto* a = n ? n->as_array() : nullptr; a && a->size() >= 2)
                return mid + glm::vec2((float)a->get(0)->value_or(0.0), (float)a->get(1)->value_or(0.0));
            return mid + def;
        };
        auto line = [&](const toml::node* n) {
            std::vector<glm::vec2> out;
            if (auto* a = n ? n->as_array() : nullptr) for (auto& q : *a) out.push_back(pt(&q, glm::vec2(0.0f)));
            return out;
        };
        P.lake = pt(st->get("lake"), { 38, -4 });
        P.lakeR = (float)(*st)["lake_radius"].value_or(44.0);
        P.lakeDepth = (float)(*st)["lake_depth"].value_or(7.0);
        P.home = pt(st->get("home"), { -44, -18 });
        P.bonfire = pt(st->get("bonfire"), { -50, 18 });
        P.gate = pt(st->get("gate"), { 0, -84 });
        P.riseR = (float)(*st)["rise_radius"].value_or(18.0);
        P.riseH = (float)(*st)["rise_height"].value_or(4.0);
        P.lookout = pt(st->get("lookout"), { -4, 100 });
        P.market = pt(st->get("market"), { -18, 34 });
        std::vector<glm::vec2> dock = line(st->get("dock")), meadow = line(st->get("meadow"));
        if (dock.size() >= 2) { P.dockLo = glm::min(dock[0], dock[1]); P.dockHi = glm::max(dock[0], dock[1]); }
        if (meadow.size() >= 2) { P.meadowLo = glm::min(meadow[0], meadow[1]); P.meadowHi = glm::max(meadow[0], meadow[1]); }
        P.stream = line(st->get("stream"));
        if (auto* a = (*st)["paths"].as_array()) for (auto& q : *a) P.paths.push_back(line(&q));
        P.palette = (*st)["palette"].value_or(std::string("birch_lodge"));
        // the ground the places sit on: the island's flat top
        P.level = (int)std::floor(is->y + is->rise) + 1;
        P.ok = true;
    }
