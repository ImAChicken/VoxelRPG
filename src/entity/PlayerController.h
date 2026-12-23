#pragma once
#include "Player.h"
#include "../input/InputManager.h"
#include "../game/Hands.h"
#include "../render/Camera.h"
#include "../physics/IPhysics.h"
#include <algorithm>
#include <cmath>
#include <glm/glm.hpp>

// ══════════════════════════════════════════════════════════
// PlayerController — keyboard and mouse → HumanIntent
// ══════════════════════════════════════════════════════════
// The only place that knows about input. It never moves the
// player itself: it fills in 'intent', physics does the rest.
// An AI or a network connection would fill the same struct.
//
// What the buttons MEAN depends on the player's game mode
// and stance (see game/GameMode.h): the same left click
// places a block in Survival and swings a weapon in Combat.
//
// Each frame, in this order:
//   readInput()     once
//   beforeTick() → physics → afterTick()   0 or more times
//   updateCamera()  once

// What the player just asked to do with the combat buttons.
// STUB: combat actions do nothing yet — the HUD shows the
// last one. (World interaction — break / place — is real and
// lives in game/PlayerInteraction.h.)
enum class PlayerAction : uint8_t {
    None,
    // Survival stance — world interactions
    UseItem,        // left click:  use / place
    RemoveBlock,    // right click: remove
    Interact,       // E: use / open / talk
    // Combat stance — combat actions
    Attack,         // left click
    HeavyAttack,    // right click
    Guard,          // Q
};

const char* playerActionName(PlayerAction a);

class PlayerController {
public:
    // Let go of the roll button within this long and it is a
    // tap (roll / backstep). Keep holding and it is a sprint.
    static constexpr float TAP_WINDOW = 0.2f;

    // Third-person camera: how far behind the eyes it sits,
    // how far above them it pivots, and how close it may be
    // pushed by a wall
    static constexpr float THIRD_PERSON_DISTANCE = 28.0f;
    static constexpr float THIRD_PERSON_RAISE    = 6.0f;
    static constexpr float THIRD_PERSON_MIN      = 2.0f;

    HumanIntent intent;
    bool        flyMode = false;   // V toggles

    // The player's own camera choice (F5). Combat overrides
    // it — see usingThirdPerson().
    bool thirdPersonWanted = false;

    // Most recent action button, and how long ago (seconds)
    PlayerAction lastAction    = PlayerAction::None;
    float        lastActionAge = 0.0f;

    // True while the guard button is held in combat
    bool guarding = false;

    // The grapple (game/Grapple.h): pressed (G, the pad's RB out of
    // combat, or its X / Y / B slot): the game aims it and fills the
    // intent's throw, then clears this. Held: intent.grappleHeld
    bool grappleWanted = false;
    bool kitGrappleHeld = false;
    bool seated = false;                 // sat resting by a fire (main.cpp restFrame): no moving, the body faces the fire
    bool rodOut = false;                 // the fishing rod's line is in the water (main.cpp sets it): the rod has its buttons

    // Set by the game while a prompt is using the number
    // keys (the copy tool's "corner 1 or 2?")
    bool slotKeysBlocked = false;
    // Set by the game while the mouse wheel is the build camera's zoom
    bool wheelBlocked = false;

    // Where to draw the body this frame (feet centre),
    // blended between physics ticks. Set by updateCamera.
    glm::vec3 renderPosition = {0, 0, 0};
    // degrees the camera should turn: the player went through a portal
    // (the game applies it and sets it back to 0)
    float portalTurnDeg = 0.0f;
    uint32_t tripsSeen = 0;

    // Is the camera behind the player right now?
    bool usingThirdPerson(const GameModeRules& rules) const {
        return rules.forceThirdPerson || thirdPersonWanted;
    }

    // Is the camera far enough back to see the body?
    bool bodyVisible() const { return showBody || cameraBack > 5.0f; }
    bool showBody = false;               // (the start menu's scene: its own camera looks at them, main.cpp Title)

    // ── Read this frame's input ───────────────────────────
    void readInput(Player& player, const Camera& camera,
                   float frameDt);

    // ── Around each physics tick ──────────────────────────
    void beforeTick(const Player& player) {
        prevPosition = player.position;
        prevEye      = player.eyeHeight;
    }

    void afterTick(Player& player);

    // ── Place the camera at the player's eyes ─────────────
    // alpha = how far we are between the last two physics
    // ticks (0..1). Physics runs at 60 Hz; blending between
    // ticks keeps motion smooth at any frame rate.
    // physics is used to stop the third-person camera going
    // through walls; pass nullptr to skip that.
    void updateCamera(const Player& player, Camera& camera,
                      float alpha, float frameDt,
                      const IPhysics* physics);

    // Forget any in-between state — call after moving the
    // player by hand (mode switch, respawn, new world)
    void snap(const Player& player) {
        prevPosition = player.position;
        prevEye      = player.eyeHeight;
        stepOffset   = 0.0f;
        netOffset    = glm::vec3(0.0f);
    }

    void reset(const Player& player);

private:
    glm::vec3 prevPosition = {0, 0, 0};
    glm::vec3 netOffset    = {0, 0, 0};    // eases a server's correction (Human::renderOffset)
    float     prevEye      = Human::eyeStand;
    float     stepOffset   = 0.0f;
    float     cameraBack   = 0.0f;   // current third-person distance
    float underCam = 0.0f;           // how far the third-person camera has gone under the water with the head (0..1)
    static constexpr float RIDE_BACK = 18.0f;     // further back while riding an ATV
    static constexpr float RIDE_RAISE = 7.0f;     // … and higher

    bool  padCrouch = false, padCrouchWas = false;   // L3 toggles sneaking
    bool  rollArmed = false;   // a press is waiting to become a tap
    float rollHeld  = 0.0f;    // how long the button has been down

    void note(PlayerAction a) {
        lastAction    = a;
        lastActionAge = 0.0f;
    }

    // ── Buttons whose meaning depends on mode and stance ──
    void readModeButtons(Player& player,
                         const GameModeRules& rules,
                         float frameDt);

    // The buttons out of combat, by what's in hand (game/Hands.h)
    void handButtons(Player& player);

    // ── The combat layout (game/CombatKit.h) ──────────────
    // LT (key Q): the special — guard, a heavy, or a cast — from
    // the off-hand item or the weapon. X / Y / B (1 / 2 / 3) use
    // the item up in that slot; the D-pad (4 / 5 / 6) cycles it.
    // Start held (Left Alt): the 8 quick options instead.
    void useKitItem(uint16_t item) {
        if (!item) return;
        const ItemDef& d = gItems.get(item);
        if (d.grappleRange > 0.0f) { grappleWanted = true; return; }   // a grapple in a slot: thrown (aimed by the game)
        if (!d.cast.empty() || !d.spell.empty()) { intent.useItem = item; note(PlayerAction::UseItem); }
    }
    // The quick layer: the slot buttons (D-pad, X / Y / B / A; keys
    // 1..8) use the 8 quick options. In combat or out.
    void quickButtons(Player& player);
    void combatKitButtons(Player& player);

    // One button, three jobs:
    //   in the air, press          → aerial dodge (at once)
    //   on the ground, tap         → roll if moving,
    //                                backstep if standing still
    //   on the ground, hold        → sprint
    // A tap can only be told from a hold when the button
    // comes back up, so rolls fire on release.
    void readRollButton(const Player& player, float frameDt);
};
