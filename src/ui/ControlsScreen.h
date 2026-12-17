#pragma once
#include "UIScreen.h"
#include "../input/InputManager.h"
#include "PadGlyphs.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>
#include <string>

// ══════════════════════════════════════════════════════════
// Controls — see and change every key binding
// ══════════════════════════════════════════════════════════
// Esc -> Controls. One row per action (from the input
// manager's action table). Click a binding, then press the
// new key, mouse button or turn the wheel. Esc cancels a
// rebind. Bindings shared by two actions are shown in red
// (except pairs meant to share, like sprint / roll).
//
// Every change is written straight to keyboard.toml.
// "Reset to defaults" puts every binding back.
//
// The Controller tab is the same for the pad (input/PadLayout.h):
// one row per button job, in its layer (always, combat, the quick
// layer, out of combat), shown as the button's picture. Click one,
// then press the button on the controller. Written to pad.toml.
class ControlsScreen : public UIScreen {
public:
    explicit ControlsScreen(GLFWwindow* win) : window(win) {}

    void onEnter() override {
        capturing = -1;
        padCapturing = -1;
        scroll = 0.0f;
        mouseDown = mousePrev = true;     // ignore the opening click
    }

    // From the GLFW key callback (presses only)
    void onKey(int key);

    // From the GLFW scroll callback
    void onScroll(float dy);

    bool isCapturing() const { return capturing >= 0 || padCapturing >= 0; }

    ScreenResult update(UIRenderer& ui, float dt) override;

private:
    GLFWwindow* window;
    bool  padTab = false;        // the Controller tab
    int   padCapturing = -1;
    bool  padBWas = false;     // pad layout entry waiting for a button
    std::array<bool, pad::COUNT> padWas{};   // the buttons down last frame (a press is new)
    int   capturing    = -1;     // row waiting for a new key
    bool  captureArmed = false;  // mouse released since the wait began
    bool  wantBack     = false;
    float scroll = 0.0f, scrollInput = 0.0f;

    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;

    const float RED[4] = {255, 110, 90, 255};

    void assign(const InputBinding& b) {
        const ActionInfo& info = InputManager::actionTable()[capturing];
        gInput.rebind(info.action, b);
        gInput.saveKeyboard();
        capturing = -1;
    }

    void pollMouse() {
        mousePrev = mouseDown;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
    }
    bool clicked() const { return mouseDown && !mousePrev; }
    bool hovered(float x, float y, float w, float h) const {
        gNav.add(x, y, w, h);                    // every rectangle asked about: the controller can reach it
        return mx >= x && mx <= x + w && my >= y && my <= y + h;
    }
    bool anyButtonDown() const {
        for (int b = 0; b < 5; b++)
            if (glfwGetMouseButton(window, b) == GLFW_PRESS) return true;
        return false;
    }
    static bool visible(float y, float h, float top, float height) {
        return y >= top - 1 && y + h <= top + height + 1;
    }

    static std::string sectionTitle(const std::string& s);

    // ── The Controller tab ────────────────────────────────
    static std::string padLabel(const pad::Map& m);
    static const char* layerTitle(pad::Layer l);
    // Another job on the same button where both can be live at once
    std::string padClash(size_t i) const;

    ScreenResult padRows(UIRenderer& ui, float px, float py, float pw, float ph);

    // Label of another action using the same input, if any
    std::string conflictWith(size_t i) const;
};
