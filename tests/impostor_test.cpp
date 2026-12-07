// Headless checks for the far trees' pictures (render/ImpostorBake.h, baked by
// tests/tree_impostors.cpp, drawn by render/TreeImpostors.h): the dome of views
// maps both ways, every kind is seen from every view, the leaves cover the
// trunk from above, a snag has no leaves, and the pictures in data/textures
// are the trees as they are now (if not: run tree_impostors). Run from the
// repo root. (Claude, 2026-12-07)
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../src/vendor/stb_image_write.h"
#include "ImpostorBakeRun.h"
#include <toml++/toml.hpp>
#include <random>
#include <set>

using namespace testworld;

// shaders/impostor.frag's normalDecode
static glm::vec3 normalDecode(uint8_t b, uint8_t a) {
    glm::vec2 p = glm::vec2(b, a) / 255.0f * 2.0f - 1.0f;
    glm::vec3 n(p.x, 1.0f - std::fabs(p.x) - std::fabs(p.y), p.y);
    if (n.y < 0.0f) { const glm::vec2 q((1.0f - std::fabs(n.z)) * (n.x >= 0.0f ? 1.0f : -1.0f), (1.0f - std::fabs(n.x)) * (n.z >= 0.0f ? 1.0f : -1.0f)); n.x = q.x; n.z = q.y; }
    return glm::normalize(n);
}

// pixels drawn in one view's picture
static int drawnIn(const std::vector<uint8_t>& img, int px, int i, int j) {
    const int W = impostor::VIEWS * px;
    int n = 0;
    for (int y = 0; y < px; y++)
        for (int x = 0; x < px; x++)
            if (img[((size_t)(j * px + y) * W + (i * px + x)) * 4] & 128) n++;
    return n;
}

int main() {
    using namespace impostor;
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }

    std::printf("the dome of views\n");
    {
        float worst = 0.0f;
        for (int i = 0; i < VIEWS; i++)
            for (int j = 0; j < VIEWS; j++) {
                const glm::vec2 g = domeEncode(viewDir(i, j)) * (float)(VIEWS - 1);
                worst = std::max(worst, glm::length(g - glm::vec2((float)i, (float)j)));
            }
        check(worst < 1e-3f, "every view's direction maps back to its grid point");
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> u(-1.0f, 1.0f);
        float worstD = 0.0f, worstN = 0.0f;
        for (int k = 0; k < 2000; k++) {
            glm::vec3 d(u(rng), std::fabs(u(rng)), u(rng));
            if (glm::length(d) < 0.1f) continue;
            d = glm::normalize(d);
            worstD = std::max(worstD, glm::length(domeDecode(domeEncode(d)) - d));
            glm::vec3 n = glm::normalize(glm::vec3(u(rng), u(rng), u(rng)));
            uint8_t b, a;
            normalEncode(n, b, a);
            worstN = std::max(worstN, glm::length(normalDecode(b, a) - n));
        }
        check(worstD < 1e-4f, "any way over the dome maps there and back");
        check(worstN < 0.03f, "normals come back from their two bytes as the shader reads them (worst " + std::to_string(worstN) + ")");
    }

    Run run;
    if (!run.load()) { check(false, "bark.png and leaf_cards.png load"); return 1; }
    const auto all = run.bakeAll();
    check(all.size() == (size_t)run.gen->treeKindCount() && all.size() >= 8, "every tree kind bakes (" + std::to_string(all.size()) + ")");

    std::printf("every kind from every view\n");
    {
        int blind = 0, bare = 0, coveredTop = 0, leafy = 0;
        std::string blindName;
        for (const auto& [name, b] : all) {
            for (int i = 0; i < VIEWS; i++)
                for (int j = 0; j < VIEWS; j++) {
                    if (drawnIn(b.trunk, TRUNK_PX, i, j) == 0) { blind++; blindName = name; }
                    if (b.hasLeaves && drawnIn(b.leaves, LEAF_PX, i, j) == 0) { bare++; blindName = name; }
                }
            if (!b.hasLeaves) continue;
            leafy++;
            // from the views nearest straight down, the leaves cover more of the picture than the trunk
            float leafPart = 0.0f, trunkPart = 0.0f;
            for (int i = VIEWS / 2 - 1; i <= VIEWS / 2; i++)
                for (int j = VIEWS / 2 - 1; j <= VIEWS / 2; j++) {
                    leafPart += (float)drawnIn(b.leaves, LEAF_PX, i, j) / (float)(LEAF_PX * LEAF_PX);
                    trunkPart += (float)drawnIn(b.trunk, TRUNK_PX, i, j) / (float)(TRUNK_PX * TRUNK_PX);
                }
            if (leafPart > trunkPart) coveredTop++;
        }
        check(blind == 0, "every kind's trunk shows in every view" + (blind ? " (" + blindName + ")" : std::string()));
        check(bare == 0, "every leafy kind's leaves show in every view" + (bare ? " (" + blindName + ")" : std::string()));
        check(leafy > 0 && coveredTop * 10 >= leafy * 9, "from above, the leaves cover more than the trunk (" + std::to_string(coveredTop) + " of " + std::to_string(leafy) + " kinds)");
        bool snag = false, snagBare = true;
        for (const auto& [name, b] : all)
            if (name.find("snag") != std::string::npos) { snag = true; snagBare = snagBare && !b.hasLeaves; }
        check(snag && snagBare, "a dead snag has no leaves in its pictures");
    }

    std::printf("the pictures in data/textures are up to date\n");
    {
        toml::table t;
        bool parsed = true;
        try { t = toml::parse_file("data/textures/tree_impostors.toml"); }
        catch (const toml::parse_error&) { parsed = false; }
        check(parsed, "data/textures/tree_impostors.toml reads (else: run tree_impostors)");
        int w = 0, h = 0, n = 0, tw = 0, th = 0;
        unsigned char* L = stbi_load("data/textures/tree_impostors_leaves.png", &w, &h, &n, 4);
        unsigned char* T = stbi_load("data/textures/tree_impostors_trunks.png", &tw, &th, &n, 4);
        const int LW = VIEWS * LEAF_PX, TW = VIEWS * TRUNK_PX;
        check(L && T && w == LW && tw == TW && h / LW == th / TW, "the two atlases load, with a layer each a kind");
        check((int)t["views"].value_or(0) == VIEWS && (int)t["leaf_px"].value_or(0) == LEAF_PX && (int)t["trunk_px"].value_or(0) == TRUNK_PX,
              "the index's views and sizes are the baker's");
        std::map<std::string, const toml::table*> byName;
        if (auto* arr = t["kind"].as_array()) for (auto& e : *arr) if (auto* k = e.as_table()) byName[(*k)["name"].value_or(std::string())] = k;
        int missing = 0, stale = 0;
        std::string first;
        for (const auto& [name, b] : all) {
            auto it = byName.find(name);
            if (it == byName.end() || !L || !T) { missing++; if (first.empty()) first = name; continue; }
            const toml::table& k = *it->second;
            const int layer = (int)k["layer"].value_or((int64_t)-1);
            if (layer < 0 || layer >= h / LW) { missing++; continue; }
            float c[3] = { 0, 0, 0 };
            if (auto* ca = k["center"].as_array()) for (int i = 0; i < 3 && i < (int)ca->size(); i++) c[i] = (float)(*ca)[(size_t)i].value_or(0.0);
            bool same = std::fabs((float)k["radius"].value_or(0.0) - b.radius) < 0.01f &&
                        glm::length(glm::vec3(c[0], c[1], c[2]) - b.center) < 0.01f;
            size_t diff = 0;
            for (size_t i = 0; i < b.leaves.size(); i += 4) diff += ((L[(size_t)layer * LW * LW * 4 + i] ^ b.leaves[i]) & 128) != 0;
            for (size_t i = 0; i < b.trunk.size(); i += 4) diff += ((T[(size_t)layer * TW * TW * 4 + i] ^ b.trunk[i]) & 128) != 0;
            same = same && diff * 200 < (b.leaves.size() + b.trunk.size()) / 4;     // (under half a percent of the pixels)
            if (!same) { stale++; if (first.empty()) first = name; }
        }
        check(missing == 0, "every kind the trees grow has pictures" + (missing ? " (" + first + " hasn't: run tree_impostors)" : std::string()));
        check(stale == 0, "every kind's pictures are the tree as it is now" + (stale ? " (" + first + " changed: run tree_impostors)" : std::string()));
        // the other worlds grow the same kinds (the island, the vertical slice)
        for (WorldType wt : { WorldType::Island, WorldType::Slice }) {
            auto g = makeGenerator(wt, 1, worldSizeFor(wt, 0));
            int none = 0;
            for (int k = 0; g && k < g->treeKindCount(); k++) none += byName.count(g->treeKindName(k)) == 0;
            check(g && none == 0, std::string("every kind the ") + worldTypeName(wt) + " grows has pictures");
        }
        if (L) stbi_image_free(L);
        if (T) stbi_image_free(T);
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
