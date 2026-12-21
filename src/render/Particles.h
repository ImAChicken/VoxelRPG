#pragma once
// ══════════════════════════════════════════════════════════
// Particles — sparks, puffs, dust and splats
// ══════════════════════════════════════════════════════════
// Small, short-lived, purely for show: nothing in the game reads
// them back, and every machine makes its own (they're not sent over
// the network: each client spawns them from the same events).
//
// What they look like comes from data/registry/particles.toml: each
// [[emitter]] is one burst (how many, how fast, which way, colours,
// sizes, how long they live). The game fires them by id:
//   - on a hit (SimEvent::Hit, at the blade's contact): onEvent()
//   - from watching bodies move (a lunge's step, a dodge, a landing):
//     watch()
//   - by hand: burst(id, at, dir), the console's "particle <id>"
//
// This file is only the simulation (no GL, so tests can use it);
// render/ParticleRenderer.h draws them, all in two batched draws.
// Settings > Graphics > Particles: off, fewer (half), all.

#include "game/Settings.h"
#include "sim/Simulation.h"
#include <toml++/toml.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <iostream>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

namespace fx {

enum class Shape : uint8_t {
    Puff,     // a square facing the camera (smoke, dust, splat drops)
    Spark,    // a streak along its velocity (sparks, flecks)
};

struct Emitter {
    std::string id;
    int   countMin = 6, countMax = 10;
    float speedMin = 8.0f, speedMax = 20.0f;   // vox/s
    float spread   = 60.0f;                    // degrees around the direction (180: all ways)
    float up       = 0.0f;                     // added upward speed (vox/s)
    float gravity  = 30.0f;                    // vox/s² down (negative floats up)
    float drag     = 2.0f;                     // 1/s
    float lifeMin  = 0.25f, lifeMax = 0.5f;    // s
    float sizeStart = 0.6f, sizeEnd = 0.1f;    // vox
    float stretch  = 0.04f;                    // a spark's length: s of its velocity
    float jitter   = 0.3f;                     // vox: spawn spread around the point
    glm::vec4 colorStart{1.0f}, colorEnd{1.0f, 1.0f, 1.0f, 0.0f};
    glm::vec3 colorVary{0.0f};                 // ± per particle (rgb)
    bool  additive = false;                    // glows (sparks): added, not laid over
    bool  bounce   = false;                    // stops on the ground instead of falling through
    Shape shape    = Shape::Puff;
};

struct Particle {
    glm::vec3 p{0.0f}, v{0.0f};
    glm::vec4 c0{1.0f}, c1{1.0f};
    float life = 0.0f, maxLife = 1.0f;
    float s0 = 0.5f, s1 = 0.1f, stretch = 0.0f;
    float gravity = 0.0f, drag = 0.0f;
    float light = 1.0f;                        // the light where it began (dark in caves)
    bool  additive = false, bounce = false;
    Shape shape = Shape::Puff;

    float age01() const { return 1.0f - std::clamp(life / std::max(maxLife, 1e-3f), 0.0f, 1.0f); }
    glm::vec4 color() const { return glm::mix(c0, c1, age01()); }
    float size() const { return glm::mix(s0, s1, age01()); }
};

class Particles {
public:
    static constexpr size_t MAX = 4000;        // past this, new bursts are trimmed

    // ── Data ─────────────────────────────────────────────
    bool load(const std::string& path);
    const Emitter* emitter(const std::string& id) const { auto it = emitters.find(id); return it == emitters.end() ? nullptr : &it->second; }
    size_t emitterCount() const { return emitters.size(); }
    std::vector<std::string> emitterIds() const { std::vector<std::string> v; for (auto& [k, e] : emitters) v.push_back(k); return v; }   // (console Tab)

    // ── Spawning ─────────────────────────────────────────
    // A burst of emitter 'id' at 'at', thrown along 'dir' (any length;
    // zero: every way). 'light' 0..1 dims it (a cave); 'scale' its count.
    // Returns how many began.
    int burst(const std::string& id, glm::vec3 at, glm::vec3 dir = glm::vec3(0.0f), float light = 1.0f, float scale = 1.0f, float sizeScale = 1.0f);

    // ── Combat ───────────────────────────────────────────
    // A hit (or block, parry …) sprays at the blade's contact, away
    // from the attacker
    void onEvent(const SimEvent& ev, Simulation& sim);

    // ── Bodies moving ────────────────────────────────────
    // Once a tick (or frame): dust where a body lands hard, rolls,
    // or an attack's step kicks off
    // Into the water from a fall: a splash (the foam where bodies meet the water is the water's own: render/WaterMask.h)
    void watch(const std::vector<Human*>& bodies, float dt = 1.0f / 60.0f);

    // ── Moving them ──────────────────────────────────────
    // 'solid': is this point inside the ground (for those that bounce);
    // may be empty
    void update(float dt, const std::function<bool(glm::vec3)>& solid = {});

    void clear() { list.clear(); seen.clear(); }
    const std::vector<Particle>& all() const { return list; }
    size_t count() const { return list.size(); }

    // the light at a point 0..1 (set by the game: the baked light, so
    // a puff in a cave isn't bright); unset, everything is lit
    std::function<float(glm::vec3)> lightAt = [](glm::vec3) { return 1.0f; };

private:
    struct Seen {
        bool grounded = true; float fallSpeed = 0.0f; uint8_t move = 0;
        bool wet = false;
        float attackT = -1.0f; const AttackDef* attackDef = nullptr;
    };
    std::unordered_map<std::string, Emitter> emitters;
    std::vector<Particle> list;
    std::unordered_map<EntityId, Seen> seen;
    std::mt19937 rng{ 1234567u };

    float randf(float a, float b) { return a + (b - a) * std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
    // a unit vector within 'spreadDeg' of d (d zero: any way)
    glm::vec3 direction(glm::vec3 d, float spreadDeg);
    static void range(const toml::table& t, const char* k, int& a, int& b) {
        if (auto* arr = t[k].as_array(); arr && arr->size() >= 2) { a = (int)(*arr)[0].value_or((int64_t)a); b = (int)(*arr)[1].value_or((int64_t)b); }
        else if (auto v = t[k].value<int64_t>()) a = b = (int)*v;
    }
    static void rangef(const toml::table& t, const char* k, float& a, float& b) {
        if (auto* arr = t[k].as_array(); arr && arr->size() >= 2) { a = (float)(*arr)[0].value_or((double)a); b = (float)(*arr)[1].value_or((double)b); }
        else if (auto v = t[k].value<double>()) a = b = (float)*v;
    }
    static void color(const toml::table& t, const char* k, glm::vec4& c) {
        if (auto* arr = t[k].as_array(); arr && arr->size() >= 3)
            c = glm::vec4((float)(*arr)[0].value_or(1.0), (float)(*arr)[1].value_or(1.0), (float)(*arr)[2].value_or(1.0),
                          arr->size() >= 4 ? (float)(*arr)[3].value_or(1.0) : 1.0f);
    }
};

} // namespace fx

inline fx::Particles gParticles;
