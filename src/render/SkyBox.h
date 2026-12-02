#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "../vendor/stb_image.h"
#include "SkyState.h"

// ══════════════════════════════════════════════════════════
// Painted skies (Settings > Sky: Painted)
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-02; ROADMAP "Rendering: the look" step 7.) Kenney's
// Skyboxes (CC0, art/skyboxes: Eddie brought them in) are panoramas, 2:1,
// straight up at the top edge. Night, morning and day are cross-faded by
// the clock (morning at dawn and dusk); the sky renderer (render/Sky.h)
// draws them, and its own sun and moon on top.
//
// They have a sun or moon painted in, which would make two with ours. On
// loading, each one's painted disc is found (the brightest patch) and
// painted out from the sky round it; the panorama is then turned each frame
// so where its sun was is where ours is (its light and clouds lean the
// right way), the night one by the moon.
//
// Each sky's horizon and overhead colours are kept too: the haze over the
// land is made from them, so distant hills fade into the painted sky, not
// into a different blue.

namespace skybox {

struct Pano {
    GLuint tex = 0;
    int w = 0, h = 0;
    float yaw = 0.0f;              // where its sun (or moon) was: radians round from +X (atan2(z, x))
    glm::vec3 horizon{ 0.5f }, zenith{ 0.5f }, below{ 0.4f };   // average colours: at the horizon, overhead, under it
    bool ok() const { return tex != 0; }
};

// A direction from a panorama pixel (u 0..1 across, v 0..1 down), and back
inline glm::vec3 dirOf(float u, float v) {
    const float az = (u - 0.5f) * 6.2831853f, el = (0.5f - v) * 3.14159265f;
    return glm::vec3(std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az));
}

// Load one, at most maxW wide (a box filter down), paint its sun out
inline Pano load(const std::string& path, int maxW = 2048) {
    Pano p;
    int w = 0, h = 0, n = 0;
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 3);
    if (!data) { std::fprintf(stderr, "Sky: can't load %s\n", path.c_str()); return p; }
    int f = 1;
    while (w / f > maxW) f *= 2;
    const int W = w / f, H = h / f;
    std::vector<glm::vec3> img((size_t)W * H);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        glm::vec3 s(0.0f);
        for (int dy = 0; dy < f; dy++) for (int dx = 0; dx < f; dx++) {
            const unsigned char* q = data + ((size_t)(y * f + dy) * w + (x * f + dx)) * 3;
            s += glm::vec3(q[0], q[1], q[2]);
        }
        img[(size_t)y * W + x] = s / (255.0f * f * f);
    }
    stbi_image_free(data);
    auto at = [&](int x, int y) -> glm::vec3& { x = ((x % W) + W) % W; y = std::clamp(y, 0, H - 1); return img[(size_t)y * W + x]; };
    auto lum = [](glm::vec3 c) { return 0.299f * c.r + 0.587f * c.g + 0.114f * c.b; };

    // its sun (or moon): the brightest patch above the horizon, blurred a little first
    int bx = 0, by = 0; float best = -1.0f;
    for (int y = 2; y < H / 2; y += 2) for (int x = 0; x < W; x += 2) {
        float s = 0.0f;
        for (int dy = -2; dy <= 2; dy += 2) for (int dx = -2; dx <= 2; dx += 2) s += lum(at(x + dx, y + dy));
        if (s > best) { best = s; bx = x; by = y; }
    }
    const float peak = lum(at(bx, by));
    // how far it reaches: out from the middle until it's no brighter than the sky round it
    float sky = 0.0f; int ns = 0;
    for (int a = 0; a < 32; a++) {
        const float ang = a / 32.0f * 6.2831853f;
        sky += lum(at(bx + (int)(std::cos(ang) * W * 0.06f), by + (int)(std::sin(ang) * W * 0.06f))); ns++;
    }
    sky /= (float)ns;
    const float cut = sky + (peak - sky) * 0.25f;
    int r = 2;
    while (r < W / 12) {
        float m = 0.0f;
        for (int a = 0; a < 16; a++) { const float ang = a / 16.0f * 6.2831853f; m = std::max(m, lum(at(bx + (int)(std::cos(ang) * r), by + (int)(std::sin(ang) * r)))); }
        if (m < cut) break;
        r++;
    }
    // painted out: inside 1.8 r, each pixel takes the colour out at 1.8 r the same way,
    // fading back in toward the edge (a disc of sky where the sun was)
    if (peak > sky + 0.08f) {
        const float R = r * 1.8f;
        const std::vector<glm::vec3> src = img;
        auto srcAt = [&](int x, int y) { x = ((x % W) + W) % W; y = std::clamp(y, 0, H - 1); return src[(size_t)y * W + x]; };
        for (int y = by - (int)R - 1; y <= by + (int)R + 1; y++)
            for (int x = bx - (int)R - 1; x <= bx + (int)R + 1; x++) {
                const float dx = (float)(x - bx), dy = (float)(y - by), d = std::sqrt(dx * dx + dy * dy);
                if (d >= R) continue;
                const float ux = d > 1e-3f ? dx / d : 1.0f, uy = d > 1e-3f ? dy / d : 0.0f;
                const glm::vec3 ring = (srcAt(bx + (int)std::lround(ux * R), by + (int)std::lround(uy * R)) +
                                        srcAt(bx + (int)std::lround(ux * R * 1.15f), by + (int)std::lround(uy * R * 1.15f))) * 0.5f;
                const float t = std::clamp((d / R - 0.75f) / 0.25f, 0.0f, 1.0f);       // the outer quarter fades back to the painting
                at(x, y) = ring * (1.0f - t) + srcAt(x, y) * t;
            }
        const glm::vec3 d = dirOf((bx + 0.5f) / W, (by + 0.5f) / H);
        p.yaw = std::atan2(d.z, d.x);
    }
    // its colours: a band at the horizon, the top, the bottom
    auto band = [&](float v0, float v1) {
        glm::vec3 s(0.0f); int c = 0;
        for (int y = (int)(v0 * H); y < (int)(v1 * H); y++) for (int x = 0; x < W; x += 8) { s += at(x, y); c++; }
        return c ? s / (float)c : glm::vec3(0.5f);
    };
    p.horizon = band(0.46f, 0.50f);
    p.zenith = band(0.02f, 0.10f);
    p.below = band(0.55f, 0.65f);

    std::vector<unsigned char> out((size_t)W * H * 3);
    for (size_t i = 0; i < img.size(); i++)
        for (int k = 0; k < 3; k++) out[i * 3 + k] = (unsigned char)std::lround(std::clamp(img[i][k], 0.0f, 1.0f) * 255.0f);
    glGenTextures(1, &p.tex);
    glBindTexture(GL_TEXTURE_2D, p.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, W, H, 0, GL_RGB, GL_UNSIGNED_BYTE, out.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    p.w = W; p.h = H;
    std::printf("Sky: %s (%dx%d; its sun painted out, radius %d px)\n", path.c_str(), W, H, r);
    return p;
}

// The three for the day, loaded the first time they're wanted
struct Set {
    Pano night, morning, day;
    bool tried = false;
    bool ready() const { return night.ok() && morning.ok() && day.ok(); }
    void ensure() {
        if (tried) return;
        tried = true;
        night = load("art/skyboxes/skybox-night.png");
        morning = load("art/skyboxes/skybox-morning.png");
        day = load("art/skyboxes/skybox-day.png");
    }
    void cleanup() {
        for (Pano* p : { &night, &morning, &day }) if (p->tex) { glDeleteTextures(1, &p->tex); p->tex = 0; }
        tried = false;
    }
};

} // namespace skybox
