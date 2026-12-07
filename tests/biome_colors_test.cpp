// Headless checks for the biomes' grass colours (data/registry/biomes.toml,
// render/BiomeColors.h, shaders/paint.glsl): the file reads, every biome it
// names is a real one, the wet biomes' B pair is the blue-green, the worlds'
// biomes come out with their own colours, and a border fades instead of
// cutting. Run from the repo root. (Claude, 2026-12-07)
#include "TestWorld.h"
#include "../src/render/BiomeColors.h"
#include "../src/worldgen/WorldType.h"
#include <set>

using namespace testworld;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    biomecolors::Table tb;

    std::printf("biomes.toml\n");
    check(tb.load("data/registry/biomes.toml"), "data/registry/biomes.toml reads");
    std::string bad;
    for (const auto& n : tb.unknown) bad += " " + n;
    check(tb.unknown.empty(), "every biome it names is one the worlds have" + (bad.empty() ? std::string() : " (not:" + bad + ")"));
    bad.clear();
    for (const auto& p : tb.problems) bad += " " + p;
    check(tb.problems.empty(), "every pair is [\"#base\", \"#tip\"]" + (bad.empty() ? std::string() : " (" + bad + ")"));
    {
        // the default: today's palette (the warm and the cool drift), the tips lighter than their bases
        const biomecolors::Palette& d = tb.defaults();
        check(glm::length(d.baseA - glm::vec3(0x5E, 0x9A, 0x34) / 255.0f) < 0.01f, "the default's A base is the warm green #5E9A34");
        bool lighter = true;
        for (int b = 0; b < 255; b++) {
            const biomecolors::Palette& p = tb.of(b);
            auto lum = [](glm::vec3 c) { return c.r * 0.3f + c.g * 0.59f + c.b * 0.11f; };
            lighter = lighter && lum(p.tipA) > lum(p.baseA) && lum(p.tipB) > lum(p.baseB);
        }
        check(lighter, "every biome's tips are lighter than its bases (blades lighten toward their tips)");
        auto key = [](const char* n) { for (int k = 0; k < decor::BIOMES; k++) if (decor::biomeKey(k) == n) return k; return -1; };
        const glm::vec3 blueBase = glm::vec3(0x4F, 0x8F, 0x86) / 255.0f;
        bool wet = true;
        for (const char* n : { "swamp", "marsh", "riparian" }) wet = wet && key(n) >= 0 && glm::length(tb.of(key(n)).baseB - blueBase) < 0.01f;
        // the plains drift to a softer sage: bluer than their A, not the wet land's teal
        const int pl = key("plains");
        const glm::vec3 pa = pl >= 0 ? tb.of(pl).baseA : glm::vec3(0.0f), pb = pl >= 0 ? tb.of(pl).baseB : glm::vec3(0.0f);
        const bool sage = pl >= 0 && pb.b - pb.g > pa.b - pa.g && pb.b < pb.g && glm::length(pb - blueBase) > 0.04f;
        check(wet && sage, "the blue-green drifts are a biome's B pair now (swamp, marsh, riparian; the plains a softer sage)");
        check(key("maple_forest") >= 0 && glm::length(tb.of(key("maple_forest")).baseA - d.baseA) > 0.05f, "a listed biome has its own colours (the maple forest)");
        check(glm::length(tb.of(decor::ECO_NONE).baseA - d.baseA) < 1e-5f, "no biome (a world without them): the default's");
    }

    std::printf("the worlds' biomes\n");
    for (WorldType wt : { WorldType::Slice, WorldType::Island, WorldType::Valley }) {
        auto g = makeGenerator(wt, 1, worldSizeFor(wt, 0));
        if (!g) { check(false, std::string("makes a ") + worldTypeName(wt)); continue; }
        // the biomes on a coarse grid over the world, as terrainlight::Map reads them
        const int n = 96, W = worldSizeFor(wt, 0) * VOXEL_DIM, cell = std::max(1, W / n);
        std::vector<uint8_t> eco((size_t)n * n);
        std::set<int> seen;
        int coloured = 0, land = 0;
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) {
                const TerrainColumn c = g->column(i * cell + cell / 2, j * cell + cell / 2);
                eco[(size_t)j * n + i] = c.eco;
                seen.insert(c.eco);
                if (c.eco != decor::ECO_NONE && c.waterLevel <= c.ground) {
                    land++;
                    coloured += glm::length(tb.of(c.eco).baseA - tb.defaults().baseA) > 1e-4f || glm::length(tb.of(c.eco).baseB - tb.defaults().baseB) > 1e-4f;
                }
            }
        std::string names;
        int listed = 0;
        for (int b : seen) if (b != decor::ECO_NONE) { names += " " + decor::biomeKey(b); }
        for (int b : seen) listed += b != decor::ECO_NONE && (glm::length(tb.of(b).baseA - tb.defaults().baseA) > 1e-4f || glm::length(tb.of(b).baseB - tb.defaults().baseB) > 1e-4f);
        std::printf("    %s:%s\n", worldTypeName(wt), names.c_str());
        check(seen.size() >= 3 && listed >= 2, std::string("the ") + worldTypeName(wt) + " has biomes with colours of their own (" + std::to_string(listed) + ")");
        check(land > 0 && coloured * 2 >= land, std::string("most of the ") + worldTypeName(wt) + "'s land takes its biome's colours (" +
              std::to_string(coloured) + " of " + std::to_string(land) + " samples)");
        // the colour layers: 4 of them; a cell's own colour where its neighbours share its biome
        const std::vector<uint8_t> L = biomecolors::layers(tb, eco, n, n, true);
        check(L.size() == (size_t)4 * n * n * 4, std::string("the ") + worldTypeName(wt) + "'s map has 4 colour layers a cell");
        const std::vector<uint8_t> one = biomecolors::layers(tb, eco, n, n, false);
        bool flat = true;
        for (size_t i = 0; i < (size_t)n * n; i++) flat = flat && std::abs((int)one[i * 4 + 1] - (int)std::lround(tb.defaults().baseA.g * 255.0f)) <= 1;
        check(flat, "Grass colours: One palette is the default's everywhere");
    }

    std::printf("a border fades\n");
    {
        // two biomes side by side: the colour steps across a few cells, not one
        auto key = [](const char* n) { for (int k = 0; k < decor::BIOMES; k++) if (decor::biomeKey(k) == n) return k; return 0; };
        const int n = 16;
        std::vector<uint8_t> eco((size_t)n * n);
        for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) eco[(size_t)j * n + i] = (uint8_t)(i < n / 2 ? key("plains") : key("autumn_uplands"));
        const std::vector<uint8_t> L = biomecolors::layers(tb, eco, n, n, true);
        std::vector<int> r;
        for (int i = 0; i < n; i++) r.push_back(L[((size_t)(n / 2) * n + i) * 4]);
        int steps = 0;
        for (int i = 1; i < n; i++) steps += r[(size_t)i] != r[(size_t)i - 1];
        check(r.front() != r.back() && steps >= 3, "across a border the colour changes over " + std::to_string(steps) + " cells");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
