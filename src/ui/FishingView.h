#pragma once
// ══════════════════════════════════════════════════════════
// FishingView — the rod's side of the HUD (game/Fishing.h)
// ══════════════════════════════════════════════════════════
//   winding    a small bar under the crosshair: how far it'll go
//   waiting    a quiet line at the bottom: what reels in
//   bite       "!" over the crosshair and "Hook it" (the window)
//   reeling    the reel window, in the middle of the screen: a round
//              pool, the fish swimming in it, the lit arc on the rim
//              (green while it's on the fish and you reel), the catch
//              bar under it. Under the water, the bottom: sand, gravel,
//              rocks, weed and deep patches from noise seeded by where
//              the bobber is (the same spot looks the same; it's only
//              the look: what bites is fish.toml's), its colours by the
//              water (sea, river, swamp …). A chest lies on it; the fish
//              throw shadows on it
//   done       the catch card: what, how big, how rare (or "It got
//              away")
#include "UIRenderer.h"
#include "../game/Fishing.h"
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>

class FishingView {
public:
    // what the catch card says (main.cpp fills it when something lands)
    std::string cardTitle, cardLine;
    bool cardGood = true;
    std::string lureLine;               // "Can Lure: 17 bites left" (main.cpp; "" no lure), on the waiting line

    void draw(UIRenderer& ui, const fishing::Rod& rod, bool pad) {
        using P = fishing::Rod::Phase;
        if (!rod.active()) return;
        const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        const float cx = sw * 0.5f, cy = sh * 0.5f;
        const char* use = pad ? "RT" : "right click";
        ui.begin();
        switch (rod.phase) {
        case P::Winding: {
            const float w = 120.0f, h = 8.0f, x = cx - w * 0.5f, y = cy + 26.0f;
            ui.drawRect(x, y, w, h, BACK);
            ui.drawRect(x, y, w * rod.wind, h, rod.wind >= 1.0f ? GOOD : WATER_LIT);
            hint(ui, std::string("let go of ") + use + " to cast", cx, sh);
            break;
        }
        case P::Flying:
            break;
        case P::Waiting:
            hint(ui, std::string("waiting for a bite   ") + use + ": reel in" + (lureLine.empty() ? std::string() : "   " + lureLine), cx, sh);
            break;
        case P::Bite: {
            const float s = 1.0f + 0.15f * std::sin(rod.t * 30.0f);
            ui.drawTextCentered("!", cx - 20.0f, cy - 70.0f * s, 40.0f, 40.0f, ALERT, 4);
            ui.drawTextCentered(std::string(use) + ": hook it", cx - 150.0f, cy - 34.0f, 300.0f, 24.0f, ALERT, 2);
            break;
        }
        case P::Reeling:
            bottomFor(rod);
            pool(ui, rod.reel, cx, cy, std::min(sw, sh) * 0.22f, rod.t);
            hint(ui, std::string(pad ? "left stick" : "mouse or WASD") + ": steer   hold " + use + (rod.reel.chest ? ": pull it in" : ": reel"), cx, sh);
            break;
        case P::Done:
            if (!cardTitle.empty()) card(ui, cx, cy);
            break;
        default: break;
        }
        ui.end();
    }

private:
    static constexpr float BACK[4]      = { 10, 14, 22, 170 };
    static constexpr float WATER[4]     = { 24, 95, 165, 150 };
    static constexpr float WATER_LIT[4] = { 55, 138, 221, 255 };
    static constexpr float RIM[4]       = { 230, 236, 242, 220 };
    static constexpr float GOOD[4]      = { 29, 158, 117, 255 };
    static constexpr float BAD[4]       = { 226, 75, 74, 255 };
    static constexpr float FISH[4]      = { 216, 90, 48, 255 };
    static constexpr float ALERT[4]     = { 255, 214, 90, 255 };
    static constexpr float TEXT[4]      = { 241, 239, 232, 255 };
    static constexpr float DIM[4]       = { 180, 178, 169, 255 };

    static void hint(UIRenderer& ui, const std::string& s, float cx, float sh) {
        float w = (float)ui.textWidth(s, 2) + 24.0f;
        ui.drawRect(cx - w * 0.5f, sh - 150.0f, w, 28.0f, BACK);
        ui.drawTextCentered(s, cx - w * 0.5f, sh - 150.0f, w, 28.0f, TEXT, 2);
    }

    // a filled ring segment from a0 to a1 between radii r0 and r1
    static void band(UIRenderer& ui, float cx, float cy, float r0, float r1, float a0, float a1, const float* col) {
        const int n = std::max(3, (int)(std::fabs(a1 - a0) / 0.08f));
        for (int i = 0; i < n; i++) {
            float u = a0 + (a1 - a0) * i / n, v = a0 + (a1 - a0) * (i + 1) / n;
            glm::vec2 p0(cx + std::cos(u) * r0, cy + std::sin(u) * r0), p1(cx + std::cos(u) * r1, cy + std::sin(u) * r1);
            glm::vec2 q0(cx + std::cos(v) * r0, cy + std::sin(v) * r0), q1(cx + std::cos(v) * r1, cy + std::sin(v) * r1);
            ui.drawTriangle(p0, p1, q1, col);
            ui.drawTriangle(p0, q1, q0, col);
        }
    }

    // ── The bottom (only the look) ───────────────────────────
    static constexpr int BED = 30;                 // cells across the pool
    std::vector<uint32_t> bed;                     // 0xAARRGGBB, BED x BED (0: outside the pool)
    long long bedKey = 0x7fffffffffffffffLL;
    std::string bedWater;

    static float hash2(int x, int y, uint32_t s) {
        uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return (float)((h ^ (h >> 16)) & 0xffffff) / (float)0xffffff;
    }
    // smooth value noise, 0..1
    static float noise(float x, float y, uint32_t s) {
        int xi = (int)std::floor(x), yi = (int)std::floor(y);
        float fx = x - xi, fy = y - yi;
        fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
        float a = hash2(xi, yi, s), b = hash2(xi + 1, yi, s), c = hash2(xi, yi + 1, s), d = hash2(xi + 1, yi + 1, s);
        return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
    }
    // The bottom under the bobber: made once a spot (seeded by its
    // voxel x, z; coloured by its water)
    void bottomFor(const fishing::Rod& rod) {
        const int bx = (int)std::floor(rod.bobber.x), bz = (int)std::floor(rod.bobber.z);
        const long long key = ((long long)bx << 32) ^ (long long)(uint32_t)bz;
        if (key == bedKey && rod.kind == bedWater && !bed.empty()) return;
        bedKey = key; bedWater = rod.kind;
        const uint32_t seed = (uint32_t)bx * 73856093u ^ (uint32_t)bz * 19349663u;
        // the water's palette: floor, its second ground, rock, weed, deep
        uint32_t floorC = 0xb8a477, second = 0x8f8573, rock = 0x5d5a55, weed = 0x3f7a3a, deep = 0x1f3f55;
        if (rod.kind == "sea") { floorC = 0xd6c48f; second = 0xc2b07c; weed = 0x3f8a5c; deep = 0x163a5c; }
        else if (rod.kind == "river") { floorC = 0x9a9488; second = 0x7d776c; rock = 0x56534e; weed = 0x4d7a3c; }
        else if (rod.kind == "swamp") { floorC = 0x5e5236; second = 0x4a4230; rock = 0x3d3a30; weed = 0x4f6a2a; deep = 0x1d2a22; }
        else if (rod.kind == "pool") { floorC = 0x6b7a66; second = 0x55645a; weed = 0x4aa07a; deep = 0x1a3a4a; }
        bed.assign((size_t)BED * BED, 0u);
        for (int j = 0; j < BED; j++)
        for (int i = 0; i < BED; i++) {
            const float u = (i + 0.5f) / BED * 2.0f - 1.0f, v = (j + 0.5f) / BED * 2.0f - 1.0f;
            if (u * u + v * v > 1.0f) continue;
            const float x = (float)i, y = (float)j;
            const float ground = noise(x * 0.18f, y * 0.18f, seed) * 0.7f + noise(x * 0.5f, y * 0.5f, seed + 7) * 0.3f;
            const float depth = noise(x * 0.09f, y * 0.09f, seed + 13);
            const float rocks = noise(x * 0.35f, y * 0.35f, seed + 29);
            const float weeds = noise(x * 0.22f, y * 0.22f, seed + 41);
            uint32_t c = ground > 0.55f ? second : floorC;
            if (weeds > 0.68f) c = weed;
            if (rocks > 0.78f) c = rock;
            if (depth < 0.28f) c = deep;
            // a little grain, and darker toward the deep
            const float shade = 0.9f + 0.2f * hash2(i, j, seed + 3) - 0.25f * std::clamp(0.45f - depth, 0.0f, 0.45f);
            auto ch = [&](int sh) { return (uint32_t)std::clamp((float)((c >> sh) & 255) * shade, 0.0f, 255.0f); };
            bed[(size_t)j * BED + i] = 0xff000000u | (ch(16) << 16) | (ch(8) << 8) | ch(0);
        }
    }

    void pool(UIRenderer& ui, const fishing::Reel& r, float cx, float cy, float R, float t) const {
        const float TAU = 6.2831853f;
        // the bottom, then the water over it, a slow shimmer on top
        if (!bed.empty()) {
            const float cell = 2.0f * R / BED;
            for (int j = 0; j < BED; j++)
            for (int i = 0; i < BED; i++) {
                const uint32_t c = bed[(size_t)j * BED + i];
                if (!c) continue;
                float col[4] = { (float)((c >> 16) & 255), (float)((c >> 8) & 255), (float)(c & 255), 255.0f };
                const float x0 = std::floor(cx - R + i * cell), y0 = std::floor(cy - R + j * cell);
                ui.drawRect(x0, y0, std::floor(cx - R + (i + 1) * cell) - x0, std::floor(cy - R + (j + 1) * cell) - y0, col);
            }
            float tint[4] = { 24, 95, 165, 85 };
            band(ui, cx, cy, 0.0f, R, 0.0f, TAU, tint);
            for (int k = 0; k < 3; k++) {                                  // light moving across the surface
                const float a = t * (0.25f + 0.1f * k) + k * 2.1f;
                float glint[4] = { 200, 230, 255, 26 };
                band(ui, cx, cy, R * (0.25f + 0.22f * k), R * (0.29f + 0.22f * k), a, a + 1.1f, glint);
            }
        } else band(ui, cx, cy, 0.0f, R, 0.0f, TAU, WATER);              // the water
        // the lit arc: a wedge, and bright on the rim
        const float h = r.arcHalf();
        const bool on = r.inArc;
        float wedge[4] = { 55, 138, 221, 100 };
        if (on) { wedge[0] = 29; wedge[1] = 158; wedge[2] = 117; wedge[3] = (float)(r.reeling ? 110 : 80); }
        band(ui, cx, cy, 0.0f, R, r.arcA - h, r.arcA + h, wedge);
        band(ui, cx, cy, R - 7.0f, R, r.arcA - h, r.arcA + h, on ? GOOD : WATER_LIT);
        band(ui, cx, cy, R, R + 2.0f, 0.0f, TAU, RIM);                   // the rim
        glm::vec2 f(cx + r.fish.x * R, cy + r.fish.y * R);
        if (r.chest) {
            // the chest on the bottom: a box with a band and a lock, and
            // the furrow it leaves as it's dragged in
            const glm::vec2 from(cx + r.chestFrom.x * R, cy + r.chestFrom.y * R);
            if (glm::length(from - f) > 2.0f) {
                glm::vec2 d = glm::normalize(f - from), n(-d.y, d.x);
                float furrow[4] = { 30, 40, 50, 90 };
                const float w = R * 0.05f;
                ui.drawTriangle(from + n * w, from - n * w, f - n * w, furrow);
                ui.drawTriangle(from + n * w, f - n * w, f + n * w, furrow);
            }
            const float B = R * 0.13f, H = R * 0.09f;
            float shadow[4] = { 0, 0, 0, 90 }, wood[4] = { 120, 78, 40, 255 }, lid[4] = { 150, 100, 52, 255 }, gold[4] = { 222, 182, 80, 255 };
            ui.drawRect(f.x - B + 3.0f, f.y - H + 4.0f, B * 2.0f, H * 2.0f, shadow);
            ui.drawRect(f.x - B, f.y - H, B * 2.0f, H * 2.0f, wood);
            ui.drawRect(f.x - B, f.y - H, B * 2.0f, H * 0.8f, lid);
            ui.drawRect(f.x - B, f.y - H * 0.25f, B * 2.0f, H * 0.22f, gold);
            ui.drawRect(f.x - B * 0.15f, f.y - H * 0.35f, B * 0.3f, H * 0.45f, gold);
        } else {
            // the fish: a body and a tail, pointing the way it swims, its
            // shadow on the bottom under it
            glm::vec2 d(std::cos(r.dir), std::sin(r.dir)), s(-d.y, d.x);
            const float L = R * 0.10f, W = R * 0.05f;
            auto fishAt = [&](glm::vec2 p, const float* col) {
                ui.drawTriangle(p + d * L, p + s * W, p - d * (L * 0.6f), col);
                ui.drawTriangle(p + d * L, p - d * (L * 0.6f), p - s * W, col);
                glm::vec2 t0 = p - d * (L * 0.55f);
                ui.drawTriangle(t0, t0 - d * (L * 0.6f) + s * (W * 1.2f), t0 - d * (L * 0.6f) - s * (W * 1.2f), col);
            };
            float shade[4] = { 0, 10, 20, 80 };
            fishAt(f + glm::vec2(R * 0.035f, R * 0.06f), shade);
            fishAt(f, FISH);
        }
        // the catch bar
        const float bw = R * 1.6f, bx = cx - bw * 0.5f, by = cy + R + 18.0f;
        ui.drawRect(bx - 2.0f, by - 2.0f, bw + 4.0f, 14.0f, BACK);
        ui.drawRect(bx, by, bw * r.bar, 10.0f, r.bar > 0.25f ? GOOD : BAD);
        const char* say = r.chest ? (r.reeling ? (on ? "pulling it in" : "off the chest") : "hold to pull it in")
                                  : (r.reeling ? (on ? "reeling" : "off the fish") : "hold to reel");
        ui.drawTextCentered(say, bx, by + 14.0f, bw, 20.0f, on && r.reeling ? TEXT : DIM, 1);
    }

    void card(UIRenderer& ui, float cx, float cy) const {
        const float w = std::max({ 300.0f, (float)ui.textWidth(cardTitle, 2) + 40.0f, (float)ui.textWidth(cardLine, 1) + 40.0f });
        const float h = 70.0f, x = cx - w * 0.5f, y = cy - 140.0f;
        ui.drawRect(x, y, w, h, BACK);
        ui.drawBorder(x, y, w, h, cardGood ? GOOD : BAD, 2.0f);
        ui.drawTextCentered(cardTitle, x, y + 8.0f, w, 26.0f, TEXT, 2);
        ui.drawTextCentered(cardLine, x, y + 38.0f, w, 22.0f, DIM, 1);
    }
};
