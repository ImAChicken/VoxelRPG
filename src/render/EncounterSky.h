#pragma once
#include "SkyState.h"
#include <toml++/toml.hpp>
#include <iostream>
#include <string>
#include <unordered_map>

namespace encounterSky {
enum class Look { World, Day, Night, RedMoon };
using Rules = std::unordered_map<std::string, Look>;
struct Registry {
    Rules triggers, npcs, instances;

    static Look lookup(const Rules& rules, const std::string& key) {
        auto it = rules.find(key);
        return it == rules.end() ? Look::World : it->second;
    }

    void load(const char* path = "data/registry/encounter_skies.toml") {
        try {
            auto doc = toml::parse_file(path);
            Registry next;
            auto read = [&](const char* section, Rules& rules) {
                if (auto* entries = doc[section].as_table()) {
                    for (const auto& [key, node] : *entries) {
                        const auto value = node.value_or(std::string());
                        Look look = Look::World;
                        if (value == "red_moon") look = Look::RedMoon;
                        else if (value == "night") look = Look::Night;
                        else if (value == "day") look = Look::Day;
                        else if (value != "world") {
                            std::cerr << path << ": unknown sky for " << key.str() << "\n";
                            return false;
                        }
                        rules.emplace(std::string(key.str()), look);
                    }
                }
                return true;
            };
            if (read("triggers", next.triggers) && read("npcs", next.npcs) &&
                read("instances", next.instances)) *this = std::move(next);
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
        }
    }
};
inline Registry rules;

// Render-only override. No writes to the world's simulation clock.
inline void redMoon(SkyState& sky) {
    sky.moonDir = glm::normalize(glm::vec3(-0.46f, 0.42f, 0.89f));
    sky.sunDir = -sky.moonDir;
    sky.night = 1.0f;
    sky.sunUp = 0.0f;
    sky.zenith = glm::vec3(0.055f, 0.032f, 0.115f);
    sky.horizon = glm::vec3(0.53f, 0.095f, 0.115f);
    sky.sunGlow = glm::vec3(0.0f);
    sky.skyLight = glm::vec3(0.86f, 0.49f, 0.51f);
    sky.ambient = glm::vec3(0.070f, 0.055f, 0.115f);
}
} // namespace encounterSky
