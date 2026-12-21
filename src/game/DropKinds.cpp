// DropKinds.h's function bodies: data/registry/drops.toml
#include "DropKinds.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <iostream>

namespace drops {

bool Kinds::load(const char* path) {
    std::vector<Kind> out(1);
    std::vector<Rarity> rs;
    try {
        toml::table t = toml::parse_file(path);
        if (const toml::array* a = t["rarity"].as_array())
            for (const auto& n : *a) {
                const toml::table* d = n.as_table();
                if (!d) continue;
                Rarity r;
                r.id = (*d)["id"].value_or(std::string());
                if (r.id.empty()) continue;
                r.name = (*d)["name"].value_or(r.id);
                r.glow = std::clamp((float)(*d)["glow"].value_or(0.0), 0.0f, 4.0f);
                r.light = std::clamp((float)(*d)["light"].value_or(0.0), 0.0f, 120.0f);
                if (const toml::array* c = (*d)["color"].as_array(); c && c->size() >= 3)
                    r.color = glm::vec3((float)(*c)[0].value_or(1.0), (float)(*c)[1].value_or(1.0), (float)(*c)[2].value_or(1.0));
                rs.push_back(r);
            }
        if (const toml::array* a = t["drop"].as_array())
            for (const auto& n : *a) {
                const toml::table* d = n.as_table();
                if (!d) continue;
                const std::string id = (*d)["id"].value_or(std::string());
                if (id.empty()) { std::cerr << path << ": a [[drop]] without an id\n"; continue; }
                Kind k;
                k.id = id;
                auto f = [&](const char* key, float& v, float lo, float hi) { v = std::clamp((float)(*d)[key].value_or((double)v), lo, hi); };
                k.falls = (*d)["falls"].value_or(k.falls);
                f("hover", k.hover, 0.5f, 40.0f);  f("bob", k.bob, 0.0f, 8.0f);        f("spin", k.spin, -720.0f, 720.0f);
                f("size", k.size, 0.1f, 8.0f);     f("life", k.life, 0.0f, 1e6f);      f("reach", k.reach, 0.5f, 24.0f);
                f("magnet", k.magnet, 0.0f, 64.0f); f("glow", k.glow, 0.0f, 4.0f);     f("light", k.light, 0.0f, 120.0f);
                f("rate", k.rate, 0.0f, 60.0f);
                k.particles = (*d)["particles"].value_or(std::string());
                if (const toml::array* c = (*d)["color"].as_array(); c && c->size() >= 3)
                    k.color = glm::vec3((float)(*c)[0].value_or(1.0), (float)(*c)[1].value_or(1.0), (float)(*c)[2].value_or(1.0));
                if (id == "ground") out[0] = k; else out.push_back(k);
            }
    } catch (const toml::parse_error& e) {
        std::cerr << path << ": " << e.description() << "\n";
        return false;
    }
    list = std::move(out);
    if (rs.empty()) rs.resize(1);
    rarities = std::move(rs);
    std::cout << "Drop kinds: " << list.size() << " from " << path << "\n";
    return true;
}

int Kinds::rarityIndex(const std::string& id) const {
    for (size_t i = 0; i < rarities.size(); i++) if (rarities[i].id == id) return (int)i;
    return 0;
}

uint8_t Kinds::find(const std::string& id) const {
    for (size_t i = 0; i < list.size() && i < 255; i++) if (list[i].id == id) return (uint8_t)i;
    return 0;
}

} // namespace drops
