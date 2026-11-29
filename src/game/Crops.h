#pragma once
// Crops (data/registry/crops.toml): what grows in farm plots, how many
// watered days it takes, what it gives, and the blocks it shows as it
// grows. The farms themselves: world/Farms.h. (2026-11-28, Claude)
#include "ItemRegistry.h"
#include "../voxel/VoxelRegistry.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

struct CropDef {
    std::string id, name;
    int days = 4;
    uint16_t seed = 0, produce = 0;
    int yield = 1, seedsBack = 0, spacing = 2;
    std::vector<uint16_t> stages;     // blocks, sprout to ripe
    std::vector<int> heights;         // voxels tall, each stage
    // the stage shown after `grown` watered days (the last: ripe)
    int stageAt(int grown) const {
        const int n = (int)stages.size();
        if (n == 0) return 0;
        if (grown >= days) return n - 1;
        return std::min(n - 2, grown * (n - 1) / std::max(1, days));
    }
    bool ripe(int grown) const { return grown >= days; }
};

class CropRegistry {
public:
    std::vector<CropDef> crops;
    bool load(const std::string& path = "data/registry/crops.toml") {
        crops.clear();
        toml::table t;
        try { t = toml::parse_file(path); }
        catch (const toml::parse_error& e) { std::printf("crops.toml: %s\n", e.what()); return false; }
        if (auto* arr = t["crop"].as_array())
            for (auto& n : *arr) {
                auto* c = n.as_table();
                if (!c) continue;
                CropDef d;
                d.id = (*c)["id"].value_or(std::string());
                d.name = (*c)["name"].value_or(d.id);
                d.days = std::max(1, (int)(*c)["days"].value_or((int64_t)4));
                d.seed = gItems.find((*c)["seed"].value_or(std::string()));
                d.produce = gItems.find((*c)["produce"].value_or(std::string()));
                d.yield = (int)(*c)["yield"].value_or((int64_t)1);
                d.seedsBack = (int)(*c)["seeds_back"].value_or((int64_t)0);
                d.spacing = std::clamp((int)(*c)["spacing"].value_or((int64_t)2), 1, 6);
                if (auto* s = (*c)["stages"].as_array()) for (auto& b : *s) d.stages.push_back(gRegistry.getIDByName(b.value_or(std::string())));
                if (auto* h = (*c)["heights"].as_array()) for (auto& b : *h) d.heights.push_back(std::max(1, (int)b.value_or((int64_t)1)));
                d.heights.resize(d.stages.size(), 1);
                if (d.id.empty() || !d.seed || d.stages.empty()) { std::printf("crops.toml: crop '%s' is missing its seed or stages\n", d.id.c_str()); continue; }
                crops.push_back(std::move(d));
            }
        return !crops.empty();
    }
    const CropDef* find(const std::string& id) const { for (const CropDef& c : crops) if (c.id == id) return &c; return nullptr; }
    const CropDef* bySeed(uint16_t item) const { for (const CropDef& c : crops) if (c.seed && c.seed == item) return &c; return nullptr; }
    bool isCropBlock(uint16_t id) const { for (const CropDef& c : crops) for (uint16_t b : c.stages) if (b == id) return true; return false; }
};

inline CropRegistry gCrops;
