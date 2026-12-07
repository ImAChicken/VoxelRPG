#pragma once
// The trees' far pictures, baked for every kind the generator grows: shared by
// tests/tree_impostors.cpp (the tool) and tests/impostor_test.cpp (its check).
// (Claude, 2026-12-07)
#include "TestWorld.h"
#include "render/ImpostorBake.h"
#include "worldgen/WorldType.h"
#include "../src/vendor/stb_image.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <thread>
#include <atomic>

namespace impostor {

struct Run {
    Grey bark, cards;
    std::unique_ptr<TerrainGenerator> gen;

    // a picture of layers side by side, grey and alpha
    static bool loadGrey(const std::string& path, Grey& g) {
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, 4);
        if (!px || h <= 0 || w % h != 0) { std::printf("can't read %s\n", path.c_str()); if (px) stbi_image_free(px); return false; }
        g.size = h; g.layers = w / h;
        g.grey.resize((size_t)w * h); g.alpha.resize((size_t)w * h);
        for (int L = 0; L < g.layers; L++)
            for (int y = 0; y < h; y++)
                for (int x = 0; x < h; x++) {
                    const unsigned char* p = px + ((size_t)y * w + (size_t)L * h + x) * 4;
                    const size_t i = ((size_t)L * h + y) * h + x;
                    g.grey[i] = p[0]; g.alpha[i] = p[3];
                }
        stbi_image_free(px);
        return true;
    }
    // the pack's own texture, else the shared one
    static std::string texture(const std::string& pack, const std::string& name) {
        if (!pack.empty()) {
            const std::string p = "data/resourcepacks/" + pack + "/textures/" + name;
            if (std::filesystem::exists(p)) return p;
        }
        return "data/textures/" + name;
    }
    bool load(const std::string& pack = "") {
        if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
        if (!loadGrey(texture(pack, "bark.png"), bark) || !loadGrey(texture(pack, "leaf_cards.png"), cards)) return false;
        gen = makeGenerator(WorldType::Flat, 1, worldSizeFor(WorldType::Flat, 0));
        return gen != nullptr;
    }
    Kind kind(int k) const {
        Kind K;
        K.name = gen->treeKindName(k);
        K.skeleton = gen->treeKindSkeleton(k);
        gen->treeKindVoxels(k, K.voxels);
        K.isWood = [](uint16_t id) { return TerrainGenerator::woodBlock(id); };
        K.leafCardOf = [](uint16_t id) { return id < gRegistry.size() ? (int)gRegistry.get(id).leafCard : -1; };
        K.barkOf = [](uint16_t id) { return id < gRegistry.size() ? (int)gRegistry.get(id).bark : 0; };
        return K;
    }
    // every kind (or the one named), baked on all cores
    std::vector<std::pair<std::string, Baked>> bakeAll(const std::string& only = "") const {
        std::vector<int> ks;
        for (int k = 0; k < gen->treeKindCount(); k++) if (only.empty() || gen->treeKindName(k) == only) ks.push_back(k);
        std::vector<std::pair<std::string, Baked>> out(ks.size());
        std::vector<std::thread> pool;
        const unsigned nt = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
        std::atomic<size_t> next{ 0 };
        for (unsigned t = 0; t < nt; t++)
            pool.emplace_back([&]() {
                for (size_t i; (i = next++) < ks.size();) out[i] = { gen->treeKindName(ks[i]), bake(kind(ks[i]), bark, cards) };
            });
        for (auto& th : pool) th.join();
        return out;
    }
    static std::string blockName(uint16_t id) { return id < gRegistry.size() ? gRegistry.get(id).name : std::string("air"); }
    bool write(const std::vector<std::pair<std::string, Baked>>& all, const std::string& dir) const {
        const int LW = VIEWS * LEAF_PX, TW = VIEWS * TRUNK_PX, n = (int)all.size();
        std::vector<uint8_t> L((size_t)LW * LW * n * 4), T((size_t)TW * TW * n * 4);
        std::ofstream toml(dir + "tree_impostors.toml");
        toml << "# The trees' far pictures: written by tests/tree_impostors.cpp (re-run it; don't edit).\n"
             << "# Each kind's views are a square in tree_impostors_{leaves,trunks}.png, the kinds stacked down\n"
             << "# (render/ImpostorBake.h says what the pixels hold).\n"
             << "views = " << VIEWS << "\nleaf_px = " << LEAF_PX << "\ntrunk_px = " << TRUNK_PX << "\n";
        for (int k = 0; k < n; k++) {
            const Baked& b = all[(size_t)k].second;
            std::memcpy(&L[(size_t)k * LW * LW * 4], b.leaves.data(), b.leaves.size());
            std::memcpy(&T[(size_t)k * TW * TW * 4], b.trunk.data(), b.trunk.size());
            toml << "\n[[kind]]\nname = \"" << all[(size_t)k].first << "\"\nlayer = " << k
                 << "\ncenter = [" << b.center.x << ", " << b.center.y << ", " << b.center.z << "]\nradius = " << b.radius << "\nleaves = [";
            for (size_t i = 0; i < b.leafBlocks.size(); i++) toml << (i ? ", " : "") << "\"" << blockName(b.leafBlocks[i]) << "\"";
            toml << "]\n";
        }
        const bool ok = stbi_write_png((dir + "tree_impostors_leaves.png").c_str(), LW, LW * n, 4, L.data(), LW * 4) &&
                        stbi_write_png((dir + "tree_impostors_trunks.png").c_str(), TW, TW * n, 4, T.data(), TW * 4);
        if (!ok) std::printf("can't write the pictures into %s\n", dir.c_str());
        return ok;
    }
};

} // namespace impostor
