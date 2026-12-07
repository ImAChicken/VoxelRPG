#pragma once
#include <glm/glm.hpp>
#include <toml++/toml.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>
#include "../world/Decorations.h"

// ══════════════════════════════════════════════════════════
// Biomes' grass colours (data/registry/biomes.toml)
// ══════════════════════════════════════════════════════════
// Each biome two pairs, A and B, of a base (the painted ground, the blades'
// roots) and a tip (the blades' tips). A palette a biome (TerrainColumn eco,
// island::Biome), the [default] for the rest. terrainlight::Map colours its
// world's map from it (a cell a biome, softened across the borders) for
// shaders/paint.glsl (Settings > Grass colours). (Claude, 2026-12-07; Eddie:
// "give biomes 2 sets of 2 colors for the grass. The base color and the tip
// color that the grass extends to")
namespace biomecolors {

struct Palette {
    glm::vec3 baseA{ 0.369f, 0.604f, 0.204f }, tipA{ 0.784f, 0.847f, 0.416f };   // #5E9A34, #C8D86A
    glm::vec3 baseB{ 0.306f, 0.549f, 0.290f }, tipB{ 0.612f, 0.761f, 0.478f };   // #4E8C4A, #9CC27A
    glm::vec3 at(int k) const { return k == 0 ? baseA : k == 1 ? tipA : k == 2 ? baseB : tipB; }
};

// "#RRGGBB" to 0..1 (false: not a colour)
inline bool parseHex(const std::string& s, glm::vec3& out) {
    if (s.size() != 7 || s[0] != '#') return false;
    unsigned v = 0;
    for (size_t i = 1; i < 7; i++) {
        const char c = s[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else return false;
    }
    out = glm::vec3((float)((v >> 16) & 255), (float)((v >> 8) & 255), (float)(v & 255)) / 255.0f;
    return true;
}

class Table {
public:
    // a palette for every eco byte (255: none, the default's)
    const Palette& of(int eco) const { return eco >= 0 && eco < 256 ? rows[(size_t)eco] : def; }
    const Palette& defaults() const { return def; }
    bool loaded() const { return ok; }
    int version() const { return ver.load(); }
    std::vector<std::string> unknown;      // biome names the file gives that no biome has
    std::vector<std::string> problems;     // anything else wrong in it

    bool load(const std::string& path) {
        unknown.clear(); problems.clear();
        toml::table t;
        try { t = toml::parse_file(path); }
        catch (const toml::parse_error& e) { std::cerr << "biomes.toml: " << e << "\n"; ok = false; return false; }
        Palette d;
        if (auto* dt = t["default"].as_table()) readPairs(*dt, d, "default");
        def = d;
        rows.fill(def);
        if (auto* arr = t["biome"].as_array())
            for (auto& e : *arr) {
                auto* b = e.as_table();
                if (!b) continue;
                const std::string name = (*b)["name"].value_or(std::string());
                int id = -1;
                for (int k = 0; k < decor::BIOMES && k < 255; k++) if (decor::biomeKey(k) == name) { id = k; break; }
                if (id < 0) { unknown.push_back(name); continue; }
                Palette p = def;
                readPairs(*b, p, name);
                rows[(size_t)id] = p;
            }
        ok = true;
        ver++;
        return true;
    }

private:
    Palette def;
    std::array<Palette, 256> rows{};
    bool ok = false;
    std::atomic<int> ver{ 0 };

    void readPairs(const toml::table& b, Palette& p, const std::string& who) {
        auto pair = [&](const char* key, glm::vec3& base, glm::vec3& tip) {
            auto* a = b[key].as_array();
            if (!a) return;
            if (a->size() != 2) { problems.push_back(who + "." + key + ": wants [base, tip]"); return; }
            glm::vec3 c0, c1;
            if (!parseHex((*a)[0].value_or(std::string()), c0) || !parseHex((*a)[1].value_or(std::string()), c1)) {
                problems.push_back(who + "." + key + ": colours are \"#RRGGBB\""); return;
            }
            base = c0; tip = c1;
        };
        pair("grass_a", p.baseA, p.tipA);
        pair("grass_b", p.baseB, p.tipB);
    }
};

// the game's table (loaded once at start: main.cpp; tests load their own)
inline Table& table() { static Table t; return t; }

// A world's colour layers from its biome grid (nx x nz eco bytes): 4 layers
// (base A, tip A, base B, tip B) of RGBA8, each cell its biome's colour
// averaged over a few cells round it, so a border fades over ~SOFT cells
constexpr int SOFT = 2;
inline std::vector<uint8_t> layers(const Table& tb, const std::vector<uint8_t>& eco, int nx, int nz, bool perBiome) {
    std::vector<uint8_t> out((size_t)4 * nx * nz * 4, 255);
    std::vector<glm::vec3> raw((size_t)nx * nz), tmp((size_t)nx * nz);
    for (int k = 0; k < 4; k++) {
        for (size_t i = 0; i < raw.size(); i++) raw[i] = (perBiome ? tb.of(eco[i]) : tb.defaults()).at(k);
        // a box blur, across then down (clamped at the edges)
        for (int pass = 0; pass < 2; pass++) {
            const std::vector<glm::vec3>& src = pass == 0 ? raw : tmp;
            std::vector<glm::vec3>& dst = pass == 0 ? tmp : raw;
            for (int j = 0; j < nz; j++)
                for (int i = 0; i < nx; i++) {
                    glm::vec3 s(0.0f);
                    for (int d = -SOFT; d <= SOFT; d++) {
                        const int x = pass == 0 ? std::clamp(i + d, 0, nx - 1) : i, z = pass == 0 ? j : std::clamp(j + d, 0, nz - 1);
                        s += src[(size_t)z * nx + x];
                    }
                    dst[(size_t)j * nx + i] = s / (float)(2 * SOFT + 1);
                }
        }
        uint8_t* o = &out[(size_t)k * nx * nz * 4];
        for (size_t i = 0; i < raw.size(); i++)
            for (int c = 0; c < 3; c++) o[i * 4 + c] = (uint8_t)std::lround(std::clamp(raw[i][c], 0.0f, 1.0f) * 255.0f);
    }
    return out;
}


// A column's top is grass, for the distant grass cards (render/TerrainLight.h's grass
// channel, shaders/grassfar.vert): a block named grass, meadow or lawn (not a path or a
// tall plant), with no water over it. Roads, sand, rock, snow, water: no
inline bool grassyTop(uint16_t top, int ground, int waterLevel) {
    if (waterLevel > ground) return false;
    static std::vector<int8_t> known(65536, -1);           // per block id: -1 not looked at yet
    int8_t& k = known[top];
    if (k < 0) {
        const std::string& n = gRegistry.get(top).name;
        k = (n.find("grass") != std::string::npos || n.find("meadow") != std::string::npos || n.find("lawn") != std::string::npos) &&
            n.find("path") == std::string::npos && n.find("tall") == std::string::npos ? 1 : 0;
    }
    return k == 1;
}

} // namespace biomecolors
