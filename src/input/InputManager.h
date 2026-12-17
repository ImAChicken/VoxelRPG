#pragma once
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>
#include <toml++/toml.hpp>
#include "InputAction.h"
#include "PadLayout.h"

// A single bindable input source
struct InputBinding {
    enum class Type : uint8_t {
        Key,
        MouseButton,
        MouseScrollUp,
        MouseScrollDown,
        GamepadButton,
        GamepadAxis,
        None,
    };

    Type  type    = Type::None;
    int   code    = 0;
    float axisDir = 1.0f;

    // Same physical input? (key/button code only matters
    // for keys and mouse buttons)
    bool sameAs(const InputBinding& o) const {
        if (type != o.type || type == Type::None) return false;
        if (type == Type::Key || type == Type::MouseButton) return code == o.code;
        return true;
    }
};

// One row of the action table: where the action lives in
// keyboard.toml, what the Controls screen calls it, and its
// default binding.
struct ActionInfo {
    InputAction action;
    const char* section;     // [movement], [actions] …
    const char* key;         // move_forward …
    const char* label;       // "Move forward"
    const char* defaultBind; // "W", "MOUSE_LEFT", "MOUSE_SCROLL_UP"
};

// ══════════════════════════════════════════════════════════
// InputManager — every key and button, by action
// ══════════════════════════════════════════════════════════
// Gameplay code calls isHeld / isPressed / isReleased with an
// action and never sees GLFW key codes. Bindings come from
// data/controls/keyboard.toml and can be changed in game
// (Esc → Controls), which writes the file back.
//
// actionTable() below is the single list of actions: it is
// used to load and save the file, to fill the Controls
// screen, and as the defaults for "Reset to defaults".
class InputManager {
public:
    static const std::vector<ActionInfo>& actionTable();

    // Actions that are MEANT to share a key (one button,
    // two jobs) — the Controls screen does not flag them
    static bool allowedToShare(InputAction a, InputAction b);

    bool loadKeyboard(const std::filesystem::path& path);

    // ── The controller's layout (data/controls/pad.toml) ──
    // One section per layer (both, combat, quick, explore), each
    // action's key (as in keyboard.toml) = its button:
    //   [combat]
    //   use_left = "RB"
    // Anything left out keeps its default (input/PadLayout.h).
    bool loadPad(const std::filesystem::path& path);
    bool savePad() const;
    static const ActionInfo* infoFor(InputAction a) {
        for (const ActionInfo& i : actionTable()) if (i.action == a) return &i;
        return nullptr;
    }

    // Write every binding back to keyboard.toml
    bool saveKeyboard() const;

    void resetToDefaults();

    InputBinding getBinding(InputAction action) const {
        auto it = bindings.find(action);
        return it != bindings.end() ? it->second : InputBinding();
    }

    void rebind(InputAction action, InputBinding binding) {
        bindings[action] = binding;
    }

    // ── Per frame ─────────────────────────────────────────
    // Call once per frame, after glfwPollEvents()
    void poll(GLFWwindow* window);

    // The first connected gamepad (GLFW's mapping database)
    static pad::State readPad();


    // ── Controller ────────────────────────────────────────
    // Set each frame by the game: is the player in combat mode
    // (the pad's buttons mean other things there)
    void setCombatLayer(bool on) { combatLayer = on; }
    // Set each frame by the game: a menu is up, so the pad's buttons
    // don't play (only Select + Start, which closes the inventory)
    void setMenuMode(bool on) { menuMode = on; }
    bool inMenu() const { return menuMode; }
    // Set each frame by the game: the tool in hand takes more of the
    // pad (the hammer, dev tools: PlayerInteraction::takesPad)
    void setToolLayer(bool on) { toolLayer = on; }
    // Set each frame by the game: the D-pad works something on screen
    // (the MP3 player, ui/Mp3PlayerView.h), so it does nothing else
    void setDpadTaken(bool on) { dpadTaken = on; }
    const pad::State& padNow() const { return padState; }
    pad::Layer layerNow() const { return padLayer; }
    bool padConnected() const { return padState.connected; }
    // the HUD shows pad buttons. VOXELRPG_SHOW_PAD=1: always (to look
    // at the button pictures with no controller: screenshots, Xvfb)
    // The first controller's name (for its button pictures), or null
    const char* padName() const {
        for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_LAST; j++)
            if (glfwJoystickIsGamepad(j)) return glfwGetGamepadName(j);
        return nullptr;
    }
    bool padLastUsed() const {
        static const bool forced = std::getenv("VOXELRPG_SHOW_PAD") != nullptr;
        return forced || (padLast && padState.connected);
    }
    // Left stick: x right, y forward (0 when none)
    glm::vec2 padMove() const { return { padState.left.x, -padState.left.y }; }
    // Right stick: how far to turn the camera this frame, degrees
    glm::vec2 padLook(float dt) const { return padState.right * PAD_LOOK_SPEED * dt; }
    static constexpr float PAD_LOOK_SPEED = 200.0f;     // degrees a second at full tilt
    const std::array<bool, (int)InputAction::COUNT>& heldStates() const { return currState; }

    bool isHeld(InputAction action) const {
        int idx = (int)action;
        if (idx < 0 || idx >= (int)InputAction::COUNT) return false;
        return currState[idx];
    }
    bool isPressed(InputAction action) const {
        int idx = (int)action;
        if (idx < 0 || idx >= (int)InputAction::COUNT) return false;
        return currState[idx] && !prevState[idx];
    }
    bool isReleased(InputAction action) const {
        int idx = (int)action;
        if (idx < 0 || idx >= (int)InputAction::COUNT) return false;
        return !currState[idx] && prevState[idx];
    }

    glm::vec2 getMouseDelta()  const { return mouseDelta; }
    float     getScrollDelta() const { return frameScroll; }

    // GLFW scroll callback
    void onScroll(float yOffset) { scrollAccum += yOffset; }
    // The left button as interact, set each frame by the game from what's in
    // hand (game/Hands.h): 0 no, 1 left click and LT, 2 LT only
    int leftInteract = 0;

    // GLFW char callback (text input)
    void onChar(unsigned int codepoint) { lastChar = codepoint; hasChar = true; }
    bool consumeChar(unsigned int& out) {
        if (!hasChar) return false;
        out = lastChar;
        hasChar = false;
        return true;
    }

    void resetMouseDelta(GLFWwindow* window);

    // ── Names ─────────────────────────────────────────────
    // Binding → the text used in keyboard.toml ("LEFT_SHIFT")
    static std::string bindingName(const InputBinding& b);

    // Shorter form for the Controls screen
    static std::string bindingLabel(const InputBinding& b);

    // Text from keyboard.toml → binding. False if unknown.
    static bool parseBinding(const std::string& s, InputBinding& out);

    static int keyCode(const std::string& name);

private:
    std::unordered_map<InputAction, InputBinding> bindings;
    std::filesystem::path keyboardPath, padPath;

    std::array<bool, (int)InputAction::COUNT> currState{};
    std::array<bool, (int)InputAction::COUNT> prevState{};

    glm::vec2 mouseDelta  = {0, 0};
    float     scrollAccum = 0.0f;   // collected by the callback
    float     frameScroll = 0.0f;   // this frame's total
    double    lastMouseX  = 0;
    double    lastMouseY  = 0;

    unsigned int lastChar = 0;
    bool         hasChar  = false;

    pad::State padState;
    pad::Layer padLayer = pad::Layer::Explore;
    pad::ChordState selectChorded;
    bool menuMode = false, wasMenu = false, toolLayer = false, dpadTaken = false;
    std::array<bool, pad::COUNT> swallow{};
    bool   combatLayer = false, padLast = false;

    static const std::vector<std::pair<std::string, int>>& namedKeys();
};

extern InputManager gInput;
