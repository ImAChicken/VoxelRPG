#pragma once
#include "LightPools.h"
#include "Particles.h"

namespace fx {
struct Element {
    glm::vec3 color{};
    float radius = 24, duration = 0.5f, glow = 0.5f;
    std::string burst, debris;
};

class ElementEffects {
    struct Flash {
        glm::vec3 at, color;
        float radius, life, age;
    };
    std::vector<Flash> active;
    std::unordered_map<std::string, Element> profiles;
public:
    const Element* find(const std::string& key) const {
        auto it = profiles.find(key);
        return it == profiles.end() ? nullptr : &it->second;
    }
    const Element* byEmitter(const std::string& emitter) const {
        for (const auto& pair : profiles) if (pair.second.burst == emitter) return &pair.second;
        return nullptr;
    }
    bool load(const Particles& ps, const std::string& path = "data/registry/elements.toml") {
        decltype(profiles) next;
        try {
            auto root = toml::parse_file(path);
            for (auto&& [key, node] : root) {
                auto* t = node.as_table();
                if (!t) return false;
                Element e;
                auto* c = (*t)["color"].as_array();
                if (!c || c->size() != 3) return false;
                for (int i=0; i<3; ++i) e.color[i] = float((*c)[i].value_or(0.0));
                e.radius = std::clamp(float((*t)["radius"].value_or(24.0)), 1.f, 64.f);
                e.duration = std::clamp(float((*t)["duration"].value_or(0.5)), 0.05f, 5.f);
                e.glow = std::clamp(float((*t)["glow"].value_or(0.5)), 0.f, 2.f);
                e.burst = (*t)["burst"].value_or(std::string());
                e.debris = (*t)["debris"].value_or(std::string());
                if (!ps.emitter(e.burst) || !ps.emitter(e.debris)) {
                    std::cerr << path << ": missing particle for " << key.str() << '\n';
                    return false;
                }
                next.emplace(std::string(key.str()), e);
            }
        } catch (const toml::parse_error& err) {
            std::cerr << path << ": " << err.description() << '\n';
            return false;
        }
        profiles.swap(next);
        return true;
    }
    void clear() { active.clear(); }
    void advance(float dt) {
        for (auto& f : active) f.age += dt;
        active.erase(std::remove_if(active.begin(), active.end(), [](const Flash& f) {
            return f.age >= f.life;
        }), active.end());
    }
    // Spell and ground hits already emit their main burst in the event loop.
    void impact(const Element& e, glm::vec3 at, glm::vec3 dir, Particles& ps, bool melee) {
        if (melee) ps.burst(e.burst, at, dir);
        ps.burst(e.debris, at, {0,1,0}, 1.f, 1.f);
        if (active.size() == 32) active.erase(active.begin());
        active.push_back({at, e.color, e.radius, e.duration, 0});
    }
    void collect(LightPools& lights, glm::vec3 eye) const {
        for (const auto& f : active) {
            float k = 1.f - f.age / f.life;
            lights.add(eye, f.at, f.radius, f.color * (1.45f * k * k));
        }
    }
};
}
