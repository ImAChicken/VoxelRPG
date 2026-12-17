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

    void draw(UIRenderer& ui, const fishing::Rod& rod, bool pad);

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
    static void band(UIRenderer& ui, float cx, float cy, float r0, float r1, float a0, float a1, const float* col);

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
    static float noise(float x, float y, uint32_t s);
    // The bottom under the bobber: made once a spot (seeded by its
    // voxel x, z; coloured by its water)
    void bottomFor(const fishing::Rod& rod);

    void pool(UIRenderer& ui, const fishing::Reel& r, float cx, float cy, float R, float t) const;

    void card(UIRenderer& ui, float cx, float cy) const;
};
