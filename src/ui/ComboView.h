#pragma once
// ══════════════════════════════════════════════════════════
// ComboView — what the player's combo is doing, so it can be learned
// ══════════════════════════════════════════════════════════
// Left of centre, while attacking and for a moment after:
//   the chain so far    the buttons pressed (a jump too), as the
//                       controller's pictures (or the keys), newest
//                       brightest
//   the move            its name (movesets.toml 'display')
//   what's next         the light and the heavy follow-ups, dim while
//                       they can be pressed, lit once one is queued
//                       (it goes at the swing's combo_from), gone when
//                       there are none
//   hits                "4 hits" from the second, and a call-out
//                       ("Launched!") when one goes up
// Settings › Combo display: Full / Counter only / Off.
#include "UIRenderer.h"
#include "PadGlyphs.h"
#include "../entity/Human.h"
#include "../game/Combat.h"
#include <algorithm>
#include <cctype>
#include <string>

class ComboView {
public:
    enum Mode { Full = 0, Counter = 1, Off = 2 };

    void draw(UIRenderer& ui, const Human& h, int mode) {
        if (mode == Off || !h.moveset) return;
        if (mode == Full && h.runCharge >= 0.0f) { drawRunCharge(ui, h); return; }
        const AttackState& a = h.attack;
        const bool active = a.active() && a.kind != AttackKind::Cast && a.d;
        // fade out after the combo ends
        const float linger = Human::COMBO_DROP + 0.5f;
        if (!active && (h.comboInputs.empty() || h.comboIdle > linger)) { lastHits = 0; return; }
        const float alpha = active ? 1.0f : std::clamp((linger - h.comboIdle) / 0.5f, 0.0f, 1.0f);
        if (alpha <= 0.0f) return;

        // a call-out when the combo first launches
        if (h.comboLaunched && !wasLaunched) callout = 1.2f;
        wasLaunched = h.comboLaunched;
        if (h.comboHits < lastHits) callout = 0.0f;
        lastHits = h.comboHits;

        const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        const float x = std::max(24.0f, sw * 0.06f), y = sh * 0.40f;
        ui.begin();
        float row = y;
        if (mode == Full) {
            // the chain so far
            const float g = 16.0f;
            float gx = x;
            const size_t n = h.comboInputs.size();
            const size_t from = n > 8 ? n - 8 : 0;
            for (size_t i = from; i < n; i++) {
                const bool newest = i + 1 == n;
                float c[4] = { 255, 255, 255, 255 * alpha * (newest ? 1.0f : 0.55f) };
                const char in = h.comboInputs[i];
                gx += padglyph::keyOrPad(ui, -1, in == 'H' ? InputAction::UseRight : in == 'J' ? InputAction::Jump : InputAction::UseLeft,
                                         gx, row, g, c, 1);
                if (i + 1 < n) { float d[4] = { 200, 200, 200, 140 * alpha }; ui.drawText(">", gx + 4.0f, row, d, 1); gx += 16.0f; }
            }
            row += 30.0f;
            // the move
            if (active) {
                float c[4] = { 255, 236, 180, 255 * alpha };
                ui.drawText(nameOf(*a.d), x, row, c, 2);
                row += 28.0f;
                // what's next
                const AttackDef* nl = nextLight(h);
                const AttackDef* nh = a.d->nextHeavy;
                if (a.d->comboFrom >= 0.0f && (nl || nh)) {
                    float on[4] = { 140, 220, 255, 255 * alpha }, dim[4] = { 190, 190, 190, 150 * alpha };
                    float nx = x;
                    if (nl) {
                        float* c2 = a.queuedLight ? on : dim;
                        nx += padglyph::keyOrPad(ui, -1, InputAction::UseLeft, nx, row, 14.0f, c2, 1) + 6.0f;
                        ui.drawText(nameOf(*nl), nx, row, c2, 1);
                        nx += (float)ui.textWidth(nameOf(*nl), 1) + 18.0f;
                    }
                    if (nh) {
                        float* c2 = a.queuedHeavy ? on : dim;
                        nx += padglyph::keyOrPad(ui, -1, InputAction::UseRight, nx, row, 14.0f, c2, 1) + 6.0f;
                        ui.drawText(nameOf(*nh), nx, row, c2, 1);
                    }
                    row += 24.0f;
                }
            }
        }
        // hits, and the call-out
        if (h.comboHits >= 2) {
            float c[4] = { 255, 255, 255, 255 * alpha };
            ui.drawText(std::to_string(h.comboHits) + " hits", x, row, c, mode == Full ? 2 : 3);
            row += mode == Full ? 28.0f : 36.0f;
        }
        if (callout > 0.0f) {
            float c[4] = { 255, 200, 90, 255 * std::min(1.0f, callout / 0.3f) * alpha };
            ui.drawText("Launched!", x, row, c, 2);
        }
        ui.end();
    }
    void tick(float dt) { callout = std::max(0.0f, callout - dt); }

    // a running heavy being held: which it will be if let go now, and
    // how full the charge is (the quick one's part, then the charge)
    void drawRunCharge(UIRenderer& ui, const Human& h) {
        const Moveset& m = *h.moveset;
        const AttackDef* weak = m.runHeavy;
        const AttackDef* full = m.runHeavyCharged;
        const bool past = full && h.runCharge >= combat::RUN_CHARGE_MIN;
        const float most = combat::RUN_CHARGE_MIN + (full ? full->chargeTime : 0.0f);
        const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        const float x = std::max(24.0f, sw * 0.06f), y = sh * 0.40f;
        ui.begin();
        float c[4] = { 255, 236, 180, 255 };
        ui.drawText(nameOf(past ? *full : *weak), x, y, c, 2);
        const float W = 160.0f, H = 8.0f, by = y + 30.0f;
        float back[4] = { 20, 22, 28, 170 }, part[4] = { 150, 160, 175, 230 }, fill[4] = { 255, 190, 80, 255 };
        ui.drawRect(x, by, W, H, back);
        const float f = std::clamp(h.runCharge / std::max(most, 1e-3f), 0.0f, 1.0f);
        const float mark = combat::RUN_CHARGE_MIN / std::max(most, 1e-3f);
        ui.drawRect(x, by, W * f, H, past ? fill : part);
        float tick[4] = { 255, 255, 255, 200 };
        ui.drawRect(x + W * mark - 1.0f, by - 2.0f, 2.0f, H + 4.0f, tick);      // where the charged one starts
        float hint[4] = { 190, 190, 190, 170 };
        padglyph::keyOrPad(ui, -1, InputAction::UseRight, x, by + 16.0f, 14.0f, hint, 1);
        ui.drawText("let go to strike", x + 22.0f, by + 16.0f, hint, 1);
        ui.end();
    }

    // the name shown for an attack: its 'display', else its id tidied
    static std::string nameOf(const AttackDef& d) {
        if (!d.display.empty()) return d.display;
        std::string s = d.id;
        for (char& ch : s) if (ch == '_') ch = ' ';
        if (!s.empty()) s[0] = (char)std::toupper((unsigned char)s[0]);
        return s;
    }
    // where a light press goes from here (as CombatMoves.h advanceAttack
    // decides): next_light, else round the moveset's light chain
    static const AttackDef* nextLight(const Human& h) {
        const AttackState& a = h.attack;
        if (!a.d) return nullptr;
        if (a.d->nextLight) return a.d->nextLight;
        if (a.kind == AttackKind::Light && h.grounded && h.moveset) return h.moveset->get(AttackKind::Light, a.chain + 1);
        if (a.kind == AttackKind::AirLight && !h.grounded && h.hasAirAttack && h.moveset) return h.moveset->get(AttackKind::AirLight, 0);
        return nullptr;
    }

private:
    float callout = 0.0f;
    bool  wasLaunched = false;
    int   lastHits = 0;
};
