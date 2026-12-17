#pragma once
#include "UIScreen.h"
#include "../game/Settings.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Settings — sliders for player preferences
// ══════════════════════════════════════════════════════════
// Esc -> Settings. Drag a slider; the change shows at once
// (the toolbar is drawn behind the menu so you can see it)
// and is saved to data/settings.toml when you let go.
//
// Adding a setting: one addSlider() line in the constructor
// (plus the field in game/Settings.h).
class SettingsScreen : public UIScreen {
public:
    explicit SettingsScreen(GLFWwindow* win);

    void onEnter() override {
        dragging = -1;
        mouseDown = mousePrev = true;
    }

    ScreenResult update(UIRenderer& ui, float dt) override;

private:
    struct Slider {
        std::string label;
        float* value;
        float  lo, hi;
        std::function<std::string(float)> format;
        int page = 0;
    };
    // Tabs: rows added after page("Name") go on it
    std::vector<const char*> pages = { "General" };
    float scroll = 0.0f, scrollInput = 0.0f;
public:
    void onScroll(float dy) { scrollInput += dy; }   // (from the GLFW scroll callback: main.cpp)
    void showPage(int pg, float sc = 0.0f) { shown = std::clamp(pg, 0, (int)pages.size() - 1); scroll = sc; }
private:
    int shown = 0;
    void page(const char* name) { pages.push_back(name); }
    std::vector<Slider> sliders;
    struct Choice {
        std::string label;
        int* value;
        std::vector<std::string> names;
        int page = 0;
        bool first = false;                  // drawn before the page's sliders (the rows are sliders, then choices)
    };
    std::vector<Choice> choices;
    void addChoice(const std::string& label, int* v, std::vector<std::string> names) {
        choices.push_back({ label, v, std::move(names), (int)pages.size() - 1 });
    }
    GLFWwindow* window;
    int dragging = -1;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;

    void addSlider(const std::string& label, float* v, float lo, float hi,
                   std::function<std::string(float)> fmt) {
        sliders.push_back({ label, v, lo, hi, std::move(fmt), (int)pages.size() - 1 });
    }
    // The UI font has no % sign, so: "x1.25" and "60 / 100"
    static std::string times(float v) {
        char b[16];
        std::snprintf(b, sizeof(b), "x%.2f", v);
        return b;
    }
    // "6 chunks  256 ft" (a chunk is 128 voxels of 4 inches)
    static std::string chunks(float v, bool all);
    // "5 ft 4 in" (a voxel is 4 inches)
    static std::string feetInches(float v) {
        int in = (int)std::lround(v * 4.0f);
        char b[24];
        std::snprintf(b, sizeof(b), "%d ft %d in", in / 12, in % 12);
        return b;
    }
    static std::string outOf100(float v) {
        char b[16];
        std::snprintf(b, sizeof(b), "%d / 100", (int)(v * 100.0f + 0.5f));
        return b;
    }
    bool clicked() const { return mouseDown && !mousePrev; }
    bool hovered(float x, float y, float w, float h) const {
        gNav.add(x, y, w, h);                    // every rectangle asked about: the controller can reach it
        return mx >= x && mx <= x + w && my >= y && my <= y + h;
    }
};
