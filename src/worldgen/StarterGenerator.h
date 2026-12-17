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

    StarterGenerator(uint64_t seed, int sizeChunks, const std::string& layoutPath = LAYOUT);
    const Places& places() const { return P; }

    // What a spot of the island is (world voxels)
    enum class Kind : uint8_t { Void, Rim, Grass, Lake, Shore, Stream, Bank, Path, Rise, RiseEdge, Lot, Dock, Bonfire };
    Kind kindAt(float wx, float wz, const Span* known = nullptr) const;

    TerrainColumn column(int wx, int wz) const override;

    // Trees round the rim, kept off the places (TREE_CELL squares)
    bool treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const override;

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
    bool gateSite(glm::ivec3& at, int& axis) const override;
    // The home's middle and the bonfire, at their ground (world voxels)
    glm::ivec3 homeAt() const { return { (int)P.home.x, P.level, (int)P.home.y }; }
    glm::ivec3 bonfireAt() const { return { (int)P.bonfire.x, P.level, (int)P.bonfire.y }; }
    glm::vec2 marketSpot() const { return P.market; }

    // The New World screen's preview: N x N colours over the island's
    // box (0xRRGGBB), the IslandChart biome colours, hill-shaded like
    // the island preview; trees drawn in
    std::vector<uint32_t> preview(int N, float& boxLo, float& boxSize) const;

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
    static float distTo(glm::vec2 p, const std::vector<glm::vec2>& line);
    // how far into the lake, by its size: < 1 in it (its shore wanders with the seed)
    float lakeAt(glm::vec2 p) const {
        glm::vec2 d = p - P.lake;
        float a = std::atan2(d.y, d.x);
        float wob = shore.GetNoise(std::cos(a) * 1.3f, std::sin(a) * 1.3f) * 0.12f;
        return glm::length(d) / (P.lakeR * (1.0f + wob));
    }
    static uint32_t colourOf(Kind k, int i, int j);

    void loadPlaces(const std::string& path);
};
