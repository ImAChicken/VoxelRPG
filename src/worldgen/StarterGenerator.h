#pragma once
#include "SkyGenerator.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// The Starter Island: the first hub (Eddie, 2026-11-29)
// ══════════════════════════════════════════════════════════
// ROADMAP "The main loop: a fishing adventure"; the approved mockup is
// the canvas "Starter Island map". One small floating island over a
// void (the sky world's island shapes: SkyGenerator, layout in
// data/worlds/starter_island.toml) with a hub's places always where
// the layout puts them:
//   lake      its middle and size; sand round it, a dock out into it
//   home      a home built for you (GameSession::tickStarter builds it
//             with homegen once the ground is loaded; no build tool
//             needed), its door to the lake
//   bonfire   the spawn: you arrive and respawn here
//   gate      the portal gate (Portals: TerrainGenerator::gateSite), on
//             a stone rise to the north
//   paths     gravel, from the bonfire to the gate, the home, the
//             lookout and the meadow
//   stream    from the lake off the south-east edge
//   meadow    left open to build on; trees round the rim
// The seed changes the island's outline, the lake's shore and where the
// trees stand. What a spot is comes from one place (kindAt), so the
// terrain and the New World screen's preview (preview()) agree.
class StarterGenerator : public SkyGenerator {
public:
    static constexpr const char* LAYOUT = "data/worlds/starter_island.toml";

    struct Places {
        glm::vec2 lake{0}, home{0}, bonfire{0}, gate{0}, lookout{0}, dockLo{0}, dockHi{0}, meadowLo{0}, meadowHi{0}, market{0};
        float lakeR = 44, lakeDepth = 7, riseR = 18, riseH = 4;
        std::vector<glm::vec2> stream;
        std::vector<std::vector<glm::vec2>> paths;
        std::string palette = "birch_lodge";
        int level = 405;                  // the island's ground (first air), where the places sit
        bool ok = false;
    };

    StarterGenerator(uint64_t seed, int sizeChunks, const std::string& layoutPath = LAYOUT)
        : SkyGenerator(seed, sizeChunks, layoutPath) {
        decorSet = decor::current();                  // grass and flowers (the sky world has none)
        sandId = idOf("sand", BLOCK_DIRT); gravelId = idOf("gravel", BLOCK_DIRT);
        brickId = idOf("stone_bricks", BLOCK_STONE); cobbleId = idOf("cobblestone", BLOCK_STONE);
        shore.SetSeed((int)(seed % 1000000) + 31); shore.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2); shore.SetFrequency(1.0f);
        loadPlaces(layoutPath);
    }
    const Places& places() const { return P; }

    // What a spot of the island is (world voxels)
    enum class Kind : uint8_t { Void, Rim, Grass, Lake, Shore, Stream, Bank, Path, Rise, RiseEdge, Lot, Dock, Bonfire };
    Kind kindAt(float wx, float wz, const Span* known = nullptr) const {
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

    TerrainColumn column(int wx, int wz) const override {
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

    // Trees round the rim, kept off the places (TREE_CELL squares)
    bool treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const override {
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

    // Fishing: the lake is a lake, the stream a river ("" elsewhere)
    std::string waterKindAt(float wx, float wz) const {
        const Kind k = kindAt(wx, wz);
        return k == Kind::Lake || k == Kind::Dock ? "lake" : k == Kind::Stream ? "river" : "";
    }
    // The ground's first air (the reshaped column: the lake, the rise)
    int getSurfaceY(int wx, int wz) const override { return column(wx, wz).ground; }

    // The bonfire's side: you start (and come back) here
    glm::ivec3 spawnPoint(int, int) const override {
        if (!P.ok) return SkyGenerator::spawnPoint(0, 0);
        const int x = (int)P.bonfire.x + 4, z = (int)P.bonfire.y + 1;     // (beside it, on its levelled patch)
        return { x, getSurfaceY(x, z), z };
    }
    // The portal gate on the stone rise, its arch across x (you step
    // out of it to the south, toward the bonfire)
    bool gateSite(glm::ivec3& at, int& axis) const override {
        if (!P.ok) return false;
        const int x = (int)P.gate.x, z = (int)P.gate.y;
        at = { x, getSurfaceY(x, z), z };            // (the gate's base: the first air, Gate::build)
        axis = 0;
        return true;
    }
    // The home's middle and the bonfire, at their ground (world voxels)
    glm::ivec3 homeAt() const { return { (int)P.home.x, P.level, (int)P.home.y }; }
    glm::ivec3 bonfireAt() const { return { (int)P.bonfire.x, P.level, (int)P.bonfire.y }; }
    glm::vec2 marketSpot() const { return P.market; }

    // The New World screen's preview: N x N colours over the island's
    // box (0xRRGGBB), the IslandChart biome colours, hill-shaded like
    // the island preview; trees drawn in
    std::vector<uint32_t> preview(int N, float& boxLo, float& boxSize) const {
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

private:
    Places P;
    FastNoiseLite shore;
    uint16_t sandId = 0, gravelId = 0, brickId = 0, cobbleId = 0;
    static constexpr float STREAM_W = 2.6f, PATH_W = 1.8f, RAMP = 6.0f, LOT = 22.0f;
    static constexpr uint32_t SKY = 0x9cc4e4;

    static uint16_t idOf(const char* name, uint16_t fallback) {
        uint16_t id = gRegistry.getIDByName(name);
        return id ? id : fallback;
    }
    static bool inBox(glm::vec2 p, glm::vec2 lo, glm::vec2 hi) { return p.x >= lo.x && p.y >= lo.y && p.x <= hi.x && p.y <= hi.y; }
    static float distTo(glm::vec2 p, const std::vector<glm::vec2>& line) {
        float best = 1e9f;
        for (size_t i = 1; i < line.size(); i++) {
            glm::vec2 a = line[i - 1], ab = line[i] - a;
            float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-4f), 0.0f, 1.0f);
            best = std::min(best, glm::length(p - (a + ab * t)));
        }
        return best;
    }
    // how far into the lake, by its size: < 1 in it (its shore wanders with the seed)
    float lakeAt(glm::vec2 p) const {
        glm::vec2 d = p - P.lake;
        float a = std::atan2(d.y, d.x);
        float wob = shore.GetNoise(std::cos(a) * 1.3f, std::sin(a) * 1.3f) * 0.12f;
        return glm::length(d) / (P.lakeR * (1.0f + wob));
    }
    static uint32_t colourOf(Kind k, int i, int j) {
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

    void loadPlaces(const std::string& path) {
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
};
