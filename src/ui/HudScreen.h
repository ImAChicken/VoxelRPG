#pragma once
#include "../game/Hands.h"
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include "UIRenderer.h"
#include "ItemIcon.h"
#include "PadGlyphs.h"
#include "KeyText.h"
#include "../entity/Player.h"
#include "../entity/PlayerController.h"
#include "../game/DevTools.h"
#include "../game/Settings.h"
#include "../game/BuildTool.h"
#include "../game/PlayerInteraction.h"
#include "../render/ResourcePack.h"
#include <algorithm>
#include <cstdio>
#include <string>

// ══════════════════════════════════════════════════════════
// HUD — what is drawn over the world while playing
// ══════════════════════════════════════════════════════════
// Which pieces show comes from the player's rules
// (game/GameMode.h):
//
//   Spectator  mode name
//   Test Play  mode name, crosshair, dev toolbar, dev tool
//              hints, selection / clipboard / brush readout
//   Survival   mode name, health, toolbar + weapon slot,
//              crosshair, dig progress
//   Combat     mode name, health, weapon panel, target ring
//
// Draw it after the world and before any menu.
class Hud {
public:
    const BuildTool* build = nullptr;   // for the hammer readout

    // Enemy health bars, placed over their heads by the game
    // each frame (screen pixels, origin top-left)
    struct EnemyBar { float x, y, fill, alpha; bool hurt; float poise = 1; };
    std::vector<EnemyBar> enemyBars;
    // A boss's health, across the top of the screen while you fight
    // it (npcs.toml boss = true); 'phase' marks where its second
    // phase starts, 'lag' the health it had a moment ago (the bit just
    // lost shows pale)
    struct BossBar { bool on = false; std::string name; float fill = 1, lag = 1, phase = 0, third = 0, poise = 1; };
    BossBar boss;
    // In an instance (game/Portals.h): its name and clock, top right
    std::string instanceClock;
    // A trip through a gate: the screen going dark (0 clear .. 1 black)
    float travelFade = 0.0f;
    // The locked-on target (game/LockOn.h): where to put the marker
    struct LockMarker { bool on = false; float x = 0, y = 0; };
    LockMarker lockMarker;
    // Damage numbers (Settings: Damage numbers), placed by the game
    // each frame where the hits landed (screen pixels)
    struct Popup { float x, y; std::string text; float alpha; int scale; float rgb[3]; };
    std::vector<Popup> popups;

    // The debug overlay (F3): labels placed by the game (screen
    // pixels) and a block of text for the corner
    struct DebugLabel { float x, y; std::string text; glm::vec3 color; };
    std::vector<DebugLabel> debugLabels;
    std::vector<std::string> debugText;
    std::string talkingTo;              // an NPC menu is open
    std::string talkLine;               // … what it just said (game/Dialogue.h)
    bool talkPickOnly = false;          // … a menu you can't leave, E picks (the death menu: game/Respawn.h)
    std::vector<std::string> talkOptions;   // … what you can ask (D-pad / arrow keys)
    int  talkSel = 0;                   // … the one picked (D-pad / arrows)
    bool talkPad = false;               // … the controller was used last (its hints)

    // Encounter bookends (npc/Encounters.h): a banner when a
    // fight starts, a review when it ends. Neither pauses.
    std::string encounterBanner;
    bool        devWorld = false;          // the open world is a dev world (main.cpp sets it)
    // What the grapple would catch, on screen (main.cpp sets it each
    // frame from grapple::aim): framed, so it's plain which it'll take
    bool        grappleMark = false, grappleMarkBody = false;
    float       grappleMarkX = 0.0f, grappleMarkY = 0.0f;   // UI pixels
    std::string grappleLabel;                               // its prompt, drawn under the frame
    float encounterBannerAge = 99.0f;
    std::vector<std::string> review;
    float reviewAge = 99.0f;
    // How long each popup stays (seconds); all fade out over their
    // last FADE. One place, so they can be tuned together.
    static constexpr float NOTICE_TIME = 1.8f, BANNER_TIME = 2.2f, REVIEW_TIME = 5.0f, FADE = 0.4f;
    static float popupAlpha(float age, float life) {
        return std::clamp(std::min(age * 6.0f, (life - age) / FADE), 0.0f, 1.0f);
    }
    float frameDt = 0.0f;               // set by the game each frame (timers above)
    bool  padDebug = false;             // the controller debug overlay (console: debug pad)

    // A trip through a gate: the screen going dark (drawn over everything)
    void drawFade(UIRenderer& ui) const {
        if (travelFade <= 0.0f) return;
        float black[4] = {4, 2, 8, 255 * std::clamp(travelFade, 0.0f, 1.0f)};
        ui.drawRect(0, 0, (float)ui.getWidth(), (float)ui.getHeight(), black);
    }

    void draw(UIRenderer& ui, const Player& player,
              const PlayerController& controller,
              const PlayerInteraction& hands, const DevTools& dev);

private:
    // Colours are red, green, blue, alpha, each 0..255
    const float WHITE[4]      = {255, 255, 255, 220};
    const float SHADOW[4]     = {0, 0, 0, 160};
    const float HEALTH_RED[4] = {200, 50, 50, 255};
    const float COMBAT_RED[4] = {255, 110, 90, 255};

    void drawCrosshair(UIRenderer& ui, float cx, float cy) {
        ui.drawRect(cx - 7.0f, cy - 1.0f, 14.0f, 2.0f, WHITE);
        ui.drawRect(cx - 1.0f, cy - 7.0f, 2.0f, 14.0f, WHITE);
    }

    // The grapple's target: four corners closing in and out, and a
    // dot in the middle (yellow a point, red an enemy)
    void drawGrappleMark(UIRenderer& ui);

    // Four corner brackets — where a locked-on target will
    // be framed once combat exists
    void drawTargetRing(UIRenderer& ui, float cx, float cy);

    void drawHealth(UIRenderer& ui, const Player& player, float x, float y);

    // The meals on (Human::foods): a square each in its colour, the
    // time left as a bar under it (dimming as it fades)
    void drawFoods(UIRenderer& ui, const Player& player, float x, float y);

    void drawStamina(UIRenderer& ui, const Player& player, float x, float y);

    // Mana (Human::mana: spells cost it, it comes back slowly), over the stamina bar
    void drawMana(UIRenderer& ui, const Player& player, float x, float y);

    // Focus (game/Combat.h FOCUS_*): a pip for each of FOCUS_MAX, beside the stamina bar.
    // Full pips gold, the one building filling from the bottom; a heavy spends the full ones
    void drawFocus(UIRenderer& ui, const Player& player, float x, float y);

    // The hotbar: off-hand slots 1 and 2, a gap, main-hand slots
    // 3..0, then the active weapon (Survival only).
    // Size and opacity come from Settings. Returns the top
    // edge so text can sit above it.
    float drawToolbar(UIRenderer& ui, const Inventory& inv,
                      float sw, float sh, bool showWeapon);

    // Copy a colour with its alpha scaled
    static void fade(const float* in, float a, float* out) {
        out[0] = in[0]; out[1] = in[1]; out[2] = in[2]; out[3] = in[3] * a;
    }

    // A small controller, bottom left: each button lit while it
    // (or the key bound to the same action in this layer) is down;
    // the sticks as dots; the layer's name
    void drawPadDebug(UIRenderer& ui, float sw, float sh);

    // ── Out of combat: what the buttons do now ─────────────
    // Bottom right, one line each: the button (its picture with the
    // pad, else the key) and what it does with what's in hand. The
    // held tool changes the list (input/PadLayout.h: the hammer and
    // some dev tools take B, Y and the D-pad). Settings → Control
    // hints turns it off.
    struct Hint { InputAction key; int pad1; int pad2; std::string what; std::string keyText = std::string(); };   // keyText: the keys, said in words
    std::vector<Hint> controlHints(const Player& player) const;
    void drawControlHints(UIRenderer& ui, const Player& player, float sw, float sh);

    // ── Combat: the controller layout (game/CombatKit.h) ─
    // Bottom centre: the weapon set. Bottom right: the face
    // buttons (X / Y / B items; at the bottom the weapon in hand, its
    // button the next weapon set) and the shoulders (LB, LT,
    // RB, RT) with what each does now. Start held: the 8 quick
    // options. Button names follow what was used last: the pad's
    // (A, LB …) or the keys bound to the same actions.
    // (ui/PadGlyphs.h: with the pad, its button's picture, from the
    // layout in use; with the keys, the key's name)
    static int padFor(InputAction a, pad::Layer l = pad::Layer::Combat) { return padglyph::buttonFor(a, l); }
    static constexpr float KIT_CELL = 58.0f;
    // One cell of the button diamond: its item (or a word), and in
    // its corner the button's picture (pad) or the key's name
    void kitCell(UIRenderer& ui, float bx, float by, int padButton, InputAction keyAction, uint16_t item,
                 const std::string& label, bool lit);
    // Start held (Left Alt), in combat or out: the 8 quick options,
    // bottom right — D-pad on the left, face buttons on the right
    // (out of combat it sits higher, clear of the hotbar: 'raised')
    void drawQuickPanel(UIRenderer& ui, const Player& player, float sw, float sh, bool raised = false);

    void drawWeaponPanel(UIRenderer& ui, const Player& player,
                         const PlayerController& controller, float sw, float sh);

    // Live state of the held dev tool
    void drawToolStatus(UIRenderer& ui, DevToolKind tool, const DevTools& dev,
                        float sw, float sh, float y);

    void drawDevReadout(UIRenderer& ui, const DevTools& dev, float sw);
};
