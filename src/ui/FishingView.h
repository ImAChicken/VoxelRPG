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
//              bar under it
//   done       the catch card: what, how big, how rare (or "It got
//              away")
#include "UIRenderer.h"
#include "../game/Fishing.h"
#include <cmath>
#include <string>

class FishingView {
public:
    // what the catch card says (main.cpp fills it when something lands)
    std::string cardTitle, cardLine;
    bool cardGood = true;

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
            hint(ui, std::string("waiting for a bite   ") + use + ": reel in", cx, sh);
            break;
        case P::Bite: {
            const float s = 1.0f + 0.15f * std::sin(rod.t * 30.0f);
            ui.drawTextCentered("!", cx - 20.0f, cy - 70.0f * s, 40.0f, 40.0f, ALERT, 4);
            ui.drawTextCentered(std::string(use) + ": hook it", cx - 150.0f, cy - 34.0f, 300.0f, 24.0f, ALERT, 2);
            break;
        }
        case P::Reeling:
            pool(ui, rod.reel, cx, cy, std::min(sw, sh) * 0.22f);
            hint(ui, std::string(pad ? "left stick" : "mouse or WASD") + ": steer   hold " + use + ": reel", cx, sh);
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

    void pool(UIRenderer& ui, const fishing::Reel& r, float cx, float cy, float R) const {
        const float TAU = 6.2831853f;
        band(ui, cx, cy, 0.0f, R, 0.0f, TAU, WATER);                    // the water
        // the lit arc: a wedge, and bright on the rim
        const float h = r.arcHalf();
        const bool on = r.inArc;
        float wedge[4] = { 55, 138, 221, 100 };
        if (on) { wedge[0] = 29; wedge[1] = 158; wedge[2] = 117; wedge[3] = (float)(r.reeling ? 110 : 80); }
        band(ui, cx, cy, 0.0f, R, r.arcA - h, r.arcA + h, wedge);
        band(ui, cx, cy, R - 7.0f, R, r.arcA - h, r.arcA + h, on ? GOOD : WATER_LIT);
        band(ui, cx, cy, R, R + 2.0f, 0.0f, TAU, RIM);                   // the rim
        // the fish: a body and a tail, pointing the way it swims
        glm::vec2 f(cx + r.fish.x * R, cy + r.fish.y * R);
        glm::vec2 d(std::cos(r.dir), std::sin(r.dir)), s(-d.y, d.x);
        const float L = R * 0.10f, W = R * 0.05f;
        ui.drawTriangle(f + d * L, f + s * W, f - d * (L * 0.6f), FISH);
        ui.drawTriangle(f + d * L, f - d * (L * 0.6f), f - s * W, FISH);
        glm::vec2 t0 = f - d * (L * 0.55f);
        ui.drawTriangle(t0, t0 - d * (L * 0.6f) + s * (W * 1.2f), t0 - d * (L * 0.6f) - s * (W * 1.2f), FISH);
        // the catch bar
        const float bw = R * 1.6f, bx = cx - bw * 0.5f, by = cy + R + 18.0f;
        ui.drawRect(bx - 2.0f, by - 2.0f, bw + 4.0f, 14.0f, BACK);
        ui.drawRect(bx, by, bw * r.bar, 10.0f, r.bar > 0.25f ? GOOD : BAD);
        ui.drawTextCentered(r.reeling ? (on ? "reeling" : "off the fish") : "hold to reel", bx, by + 14.0f, bw, 20.0f, on && r.reeling ? TEXT : DIM, 1);
    }

    void card(UIRenderer& ui, float cx, float cy) const {
        const float w = 300.0f, h = 70.0f, x = cx - w * 0.5f, y = cy - 140.0f;
        ui.drawRect(x, y, w, h, BACK);
        ui.drawBorder(x, y, w, h, cardGood ? GOOD : BAD, 2.0f);
        ui.drawTextCentered(cardTitle, x, y + 8.0f, w, 26.0f, TEXT, 2);
        ui.drawTextCentered(cardLine, x, y + 38.0f, w, 22.0f, DIM, 1);
    }
};
