#pragma once
#include "Particles.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_map>

namespace fx {
// All anchors are in the same inch coordinates as a held model's named points.
// A profile belongs to the drawn model. It never changes the weapon's damage.
struct WeaponLook {
    glm::vec3 start{}, end{}, tint{};
    std::string mote, accent, element;
    int samples = 1;
    float arc = 0; // maximum deflection of an optional electrical bridge
};

class WeaponEffects {
    std::unordered_map<std::string, WeaponLook> looks;
    std::mt19937 rng{97u};
    double clock = 0;
    bool emit = false;
public:
    const WeaponLook* find(const std::string& model) const {
        auto it = looks.find(model);
        return it == looks.end() ? nullptr : &it->second;
    }

    bool load(const Particles& particles, const std::string& path = "data/registry/weapon_fx.toml") {
        decltype(looks) next;
        try {
            auto table = toml::parse_file(path);
            for (auto&& [key, node] : table) {
                auto* t = node.as_table();
                if (!t) return false;
                WeaponLook f;
                auto vec = [&](const char* name, glm::vec3& v) {
                    auto* a = (*t)[name].as_array();
                    if (!a || a->size() != 3) return false;
                    for (int i = 0; i < 3; ++i) {
                        auto n = (*a)[i].value<double>();
                        if (!n || !std::isfinite(*n)) return false;
                        v[i] = float(*n);
                    }
                    return true;
                };
                f.element = (*t)["element"].value_or(std::string());
                f.mote = (*t)["mote"].value_or(std::string());
                f.accent = (*t)["accent"].value_or(std::string());
                f.samples = std::clamp((*t)["samples"].value_or(1), 1, 6);
                f.arc = std::clamp(float((*t)["arc"].value_or(0.0)), 0.f, 12.f);
                if (!vec("start", f.start) || !vec("end", f.end) || !vec("tint", f.tint) ||
                    !particles.emitter(f.mote) || (!f.accent.empty() && !particles.emitter(f.accent))) {
                    std::cerr << path << ": invalid weapon effect for " << key.str() << '\n';
                    return false;
                }
                next.emplace(std::string(key.str()), f);
            }
        } catch (const toml::parse_error& err) {
            std::cerr << path << ": " << err.description() << '\n';
            return false;
        }
        looks.swap(next);
        return true;
    }

    void advance(float dt) {
        const auto before = int64_t(clock * 30);
        clock += dt;
        emit = emit || int64_t(clock * 30) != before;
    }
    void finishFrame() { emit = false; }

    // Use the rendered wrist including thrust, focus stretch and NPC scale.
    template<class Point, class Beam>
    void draw(const WeaponLook& f, uint64_t id, float power, bool swinging,
              Particles& ps, Point point, Beam beam) {
        const float gain = 1.f + 0.45f * std::clamp(power, 0.f, 1.f) + (swinging ? 0.35f : 0.f);
        const glm::vec3 a = point(f.start), b = point(f.end);
        const auto tick = uint64_t(clock * 30) + id % 97;
        if (emit) {
            std::uniform_real_distribution<float> fraction(0.f, 1.f);
            for (int i = 0; i < f.samples; ++i) {
                float t = (i + fraction(rng)) / f.samples;
                ps.burst(f.mote, glm::mix(a, b, t), {0,1,0}, 1.f, 1.f, gain);
            }
            if (!f.accent.empty() && (swinging || tick % 3 == 0))
                ps.burst(f.accent, glm::mix(a, b, fraction(rng)), {0,1,0}, 1.f, 1.f, gain);
        }
        if (f.arc <= 0.f || (!swinging && tick % 19 >= 7)) return;
        // Bias outward along the haft to clear the crown. Hold the same
        // bends for two ticks so the arc follows the head at high FPS.
        glm::vec3 prev = a;
        float phase = float((tick / 2) % 127);
        for (int i = 1; i <= 6; ++i) {
            float u = i / 6.f;
            glm::vec3 p = glm::mix(f.start, f.end, u);
            if (i < 6) {
                float r = f.arc * gain * std::sin(3.141593f * u);
                p.x += r * (0.85f + 0.42f * std::sin(phase * 7.f + i * 9.f));
                p.z += r * 0.6f * std::sin(phase * 5.f + i * 4.f);
            }
            glm::vec3 next = point(p);
            beam(prev, next, 0.34f * gain, f.tint * 1.45f);
            beam(prev, next, 0.16f * gain, glm::vec3(1.7f, 2.f, 2.3f));
            prev = next;
        }
    }
};
} // namespace fx
