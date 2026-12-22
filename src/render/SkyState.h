#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

// The time of day's light and colours (no GL here: the server and tests
// use it). render/Sky.h draws the sky from it. time: 0 midnight ·
// 0.25 sunrise · 0.5 noon · 0.75 sunset

struct SkyState {
    glm::vec3 sunDir{0, 1, 0};        // toward the sun
    glm::vec3 moonDir{0, -1, 0};
    glm::vec3 skyLight{1};            // what full sky light looks like now (sun or moon)
    glm::vec3 ambient{0.02f};         // the floor in enclosed places
    glm::vec3 zenith{0.3f, 0.5f, 0.9f}, horizon{0.6f, 0.75f, 0.95f};
    glm::vec3 sunGlow{1.0f, 0.8f, 0.6f};
    float     night = 0.0f;           // 0 day … 1 full night
    float     sunUp = 1.0f;           // 0..1 how far the sun is above the horizon

    // The light coming down from the sky (the side the light layer
    // calls 'sky') is from the sun by day, the moon by night
    glm::vec3 lightDir() const { return night > 0.5f ? moonDir : sunDir; }

    static glm::vec3 mix3(glm::vec3 a, glm::vec3 b, float t) { return a + (b - a) * std::clamp(t, 0.0f, 1.0f); }
    static float smooth(float a, float b, float x) {
        float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3 - 2 * t);
    }

    // Between two skies (their light, colours and directions): 0 a, 1 b
    static SkyState mix(const SkyState& a, const SkyState& b, float k) {
        k = std::clamp(k, 0.0f, 1.0f);
        SkyState s = a;
        auto way = [&](glm::vec3 p, glm::vec3 q) { const glm::vec3 d = p + (q - p) * k; return glm::length(d) > 1e-3f ? glm::normalize(d) : q; };
        s.sunDir = way(a.sunDir, b.sunDir); s.moonDir = way(a.moonDir, b.moonDir);
        s.skyLight = mix3(a.skyLight, b.skyLight, k); s.ambient = mix3(a.ambient, b.ambient, k);
        s.zenith = mix3(a.zenith, b.zenith, k); s.horizon = mix3(a.horizon, b.horizon, k); s.sunGlow = mix3(a.sunGlow, b.sunGlow, k);
        s.night = a.night + (b.night - a.night) * k; s.sunUp = a.sunUp + (b.sunUp - a.sunUp) * k;
        return s;
    }

    static SkyState at(float time) {
        SkyState s;
        const float TAU = 6.2831853f;
        float a = (time - 0.25f) * TAU;               // 0 at sunrise
        // the sun crosses the sky from east (+X) to west, tilted a little to the south
        s.sunDir  = glm::normalize(glm::vec3(std::cos(a), std::sin(a), -0.35f));
        s.moonDir = -s.sunDir;
        float h = s.sunDir.y;                          // sun height, -1..1
        s.sunUp = smooth(-0.05f, 0.25f, h);
        float dusk = smooth(-0.15f, 0.0f, h) * (1.0f - smooth(0.0f, 0.3f, h));   // low sun
        s.night = 1.0f - smooth(-0.18f, 0.02f, h);

        const glm::vec3 dayZenith(0.28f, 0.50f, 0.90f), dayHorizon(0.62f, 0.76f, 0.95f);
        const glm::vec3 duskZenith(0.24f, 0.28f, 0.52f), duskHorizon(0.98f, 0.58f, 0.34f);
        const glm::vec3 nightZenith(0.012f, 0.02f, 0.055f), nightHorizon(0.04f, 0.06f, 0.13f);
        glm::vec3 z = mix3(nightZenith, dayZenith, 1.0f - s.night);
        glm::vec3 hz = mix3(nightHorizon, dayHorizon, 1.0f - s.night);
        s.zenith  = mix3(z, duskZenith, dusk * 0.6f);
        s.horizon = mix3(hz, duskHorizon, dusk);
        s.sunGlow = mix3(glm::vec3(1.0f, 0.92f, 0.8f), glm::vec3(1.0f, 0.5f, 0.22f), dusk);

        // light from the sky: white-warm noon, orange dusk, blue moon
        glm::vec3 noon(1.0f, 0.97f, 0.9f), duskLight(1.0f, 0.62f, 0.38f), moon(0.20f, 0.27f, 0.50f);
        glm::vec3 sunLight = mix3(noon, duskLight, dusk) * (0.35f + 0.65f * s.sunUp);
        s.skyLight = mix3(sunLight, moon, s.night);
        s.ambient  = mix3(glm::vec3(0.035f, 0.035f, 0.04f), glm::vec3(0.012f, 0.014f, 0.025f), s.night);
        return s;
    }
};

// An encounter's moon and the sky round it (render/EncounterSky.h picks one, render/Sky.h paints it)
struct MoonPaint {
    glm::vec3 cloud{ 0.46f, 0.21f, 0.31f };       // the painted sky's clouds
    glm::vec3 glow{ 0.62f, 0.043f, 0.018f };      // round the moon
    glm::vec3 light{ 1.15f, 0.125f, 0.055f }, dark{ 0.68f, 0.033f, 0.066f };   // the disc, its mottling
    glm::vec3 rim{ 0.55f, 0.32f, 0.14f };
};

namespace skybox {
// Painted skies (render/SkyBox.h): how much of each now (night, morning for
// dawn and dusk, day), from the sun's height. They add up to 1
inline glm::vec3 weights(const glm::vec3& sunDir) {
    auto smooth = [](float a, float b, float x) { float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); };
    const float h = sunDir.y;
    const float night = 1.0f - smooth(-0.18f, 0.02f, h);
    const float morning = (1.0f - night) * (1.0f - smooth(0.08f, 0.35f, h));
    return glm::vec3(night, morning, std::max(0.0f, 1.0f - night - morning));
}
} // namespace skybox
