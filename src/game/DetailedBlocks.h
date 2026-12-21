#pragma once
// ── Detailed blocks (data/registry/detailed.toml) ──────────────────────────
// (Claude, 2026-12-11; Eddie: the Sunichawa hand-painted textures "for the
// buildings made with the hammer", in "a separate category in the dev
// menu".) Blocks drawn with a hi-res picture of their own and its depth,
// instead of an atlas tile. This is the list only (the server reads it too,
// for the items' category); render/DetailTextures.h loads the pictures, the
// mesher (render/Mesher.h) and the roofs (render/RoofRenderer.h) draw with
// them, shaders/chunk.frag and roof.frag sample them.
//
// A block's picture can be missing (the pack isn't in git: BUILDING.txt):
// then it draws with its `like` block's atlas tile, as it does in icons,
// the far view and props.
#include <filesystem>
#include <glm/glm.hpp>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>
#include <toml++/toml.hpp>

struct DetailedBlock {
    std::string block;          // blocks.toml name
    std::string pattern;        // built-in grayscale pattern, tinted from blocks.toml
    std::string image;          // in data/textures/sunichawa/SeamlessPack1/
    std::string like;           // the block whose tile stands in without the picture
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

// Where the Sunichawa pack really is under 'root' (data/textures/sunichawa): the folder holding the first listed
// picture's path (e.g. Brick_Pavement/Brick_1_5.png), up to 3 folders down. Unzipping varies: Windows' "Extract All"
// adds a folder named after the zip (sunichawa/SeamlessPack1/SeamlessPack1/...), some tools drop the top folder
// (sunichawa/Brick_Pavement/...). "" when it isn't there (render/DetailTextures.h loads from it)
inline std::string detailPackDir(const std::string& root) {
    namespace fs = std::filesystem;
    gDetailed.ensureLoaded();
    if (gDetailed.list.empty()) return "";
    const std::string probe = gDetailed.list.front().image;
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return "";
    if (fs::exists(fs::path(root) / probe, ec)) return root;
    std::string best;
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        if (it.depth() >= 3) { it.disable_recursion_pending(); continue; }
        if (it->is_directory(ec) && fs::exists(it->path() / probe, ec)) {
            const std::string d = it->path().generic_string();
            if (best.empty() || d.size() < best.size()) best = d;   // (the shallowest, if it's there twice)
        }
    }
    return best;
}

// A detailed picture's code in a vertex's tile (x, y): x past the atlas's 16
// columns says "detailed", layer (y * 240 + x - 16). chunk.frag / roof.frag
inline void detailTile(int layer, uint8_t& tx, uint8_t& ty) {
    tx = (uint8_t)(16 + layer % 240);
    ty = (uint8_t)(layer / 240);
}
