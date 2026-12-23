#pragma once
// ── Detailed blocks (data/registry/detailed.toml) ──────────────────────────
// (Claude, 2026-12-11.) Materials for the buildings made with the hammer,
// each drawn from a pattern of our own (render/BuildingPatterns.h) with this
// file's colours on it, and depth, instead of an atlas tile. This is the list
// only (the server reads it too, for the items' category);
// render/DetailTextures.h makes the pictures, the mesher (render/Mesher.h) and
// the roofs (render/RoofRenderer.h) draw with them, shaders/chunk.frag and
// roof.frag sample them.
//
// With Settings > Building textures off a block draws with its `like` block's
// atlas tile, as it does in the far view and props.
#include <algorithm>
#include <array>
#include <glm/glm.hpp>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>
#include <toml++/toml.hpp>

struct DetailedBlock {
    std::string block;          // blocks.toml name
    std::string pattern;        // a built-in mask (render/BuildingPatterns.h), these colours put on it:
    std::array<float, 3> color{ -1.0f, 0, 0 }, joint{ -1.0f, 0, 0 }, accent{ -1.0f, 0, 0 };   // (under 0: not given)
    std::string image;          // or a picture, a path from the game's folder
    std::string like;           // the block whose tile stands in without it
    glm::vec2   span{ 12.0f };  // voxels the picture covers (across, up)
    float       depth = 1.0f;   // its grooves' depth (Surface depth), 0..1
    bool        loaded = false; // its picture is on the GPU (DetailTextures::load)
};

struct DetailedBlocks {
    static constexpr int MAX = 64;          // layers (chunk.frag uDetailSpan[64])
    std::vector<DetailedBlock> list;
    std::unordered_map<std::string, int> byName;
    bool read = false;

    // the list, once (items, the mesher, the renderer all ask)
    void ensureLoaded(const char* path = "data/registry/detailed.toml") {
        if (read) return;
        read = true;
        list.clear(); byName.clear();
        try {
            auto t = toml::parse_file(path);
            if (auto* arr = t["detailed"].as_array())
                for (auto& e : *arr) {
                    auto* d = e.as_table();
                    if (!d) continue;
                    DetailedBlock b;
                    b.block = (*d)["block"].value_or(std::string());
                    b.pattern = (*d)["pattern"].value_or(std::string());
                    b.image = (*d)["image"].value_or(std::string());
                    for (auto [key, to] : { std::pair<const char*, std::array<float, 3>*>{ "color", &b.color }, { "joint", &b.joint }, { "accent", &b.accent } })
                        if (auto* c = (*d)[key].as_array(); c && c->size() == 3)
                            for (size_t k = 0; k < 3; k++) (*to)[k] = std::clamp((float)(*c)[k].value_or(0.5), 0.0f, 1.0f);
                    b.like  = (*d)["like"].value_or(std::string());
                    if (auto* sp = (*d)["span"].as_array(); sp && sp->size() == 2)
                        b.span = glm::vec2((float)(*sp)[0].value_or(12.0), (float)(*sp)[1].value_or(12.0));
                    b.depth = (float)(*d)["depth"].value_or(1.0);
                    if (b.block.empty() || (int)list.size() >= MAX) continue;
                    byName[b.block] = (int)list.size();
                    list.push_back(b);
                }
        } catch (const toml::parse_error& err) {
            std::cerr << path << ": " << err.description() << "\n";
        }
    }
    int find(const std::string& block) const {
        auto it = byName.find(block);
        return it == byName.end() ? -1 : it->second;
    }
    // drawn with its picture (listed and loaded)
    int drawn(const std::string& block) const {
        const int k = find(block);
        return k >= 0 && list[(size_t)k].loaded ? k : -1;
    }
};
inline DetailedBlocks gDetailed;

// A detailed picture's code in a vertex's tile (x, y): x past the atlas's 16
// columns says "detailed", layer (y * 240 + x - 16). chunk.frag / roof.frag
inline void detailTile(int layer, uint8_t& tx, uint8_t& ty) {
    tx = (uint8_t)(16 + layer % 240);
    ty = (uint8_t)(layer / 240);
}
