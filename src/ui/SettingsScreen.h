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
// Settings — player preferences
// ══════════════════════════════════════════════════════════
// Esc -> Settings. Tabs (Game, Display, World, Nature, Light,
// Characters, Sound), each a list of rows under headings, in
// the order they're added. Drag a slider or step a choice;
// the change shows at once and is saved to data/settings.toml.
// The row under the cursor (or the pad's focus) is explained
// on the line above the buttons.
//
// The graphics preset (gSettings.graphics) heads every graphics
// tab: the same setting, so changing a row there by hand turns
// it to Custom wherever it shows.
//
// Adding a setting: one addSlider() / addChoice() line in the
// constructor, under the right heading, with a sentence saying
// what it does (plus the field in game/Settings.h).
class SettingsScreen : public UIScreen {
public:
    explicit SettingsScreen(GLFWwindow* win);

    void onEnter() override {
        dragging = -1;
        mouseDown = mousePrev = true;
    }

    ScreenResult update(UIRenderer& ui, float dt) override;

    void onScroll(float dy) { scrollInput += dy; }   // (from the GLFW scroll callback: main.cpp)
    void showPage(int pg, float sc = 0.0f) { shown = std::clamp(pg, 0, (int)pages.size() - 1); scroll = sc; }

private:
    // One row: a heading, a slider or a choice (stepped with its arrows)
    struct Row {
        enum class Kind { Heading, Slider, Choice } kind;
        std::string label, help;
        int page = 0;
        float* f = nullptr; float lo = 0, hi = 1;
        std::function<std::string(float)> format;
        int* i = nullptr;
        std::vector<std::string> names;
    };
    std::vector<Row> rows;
    std::vector<const char*> pages;
    int shown = 0;
    float scroll = 0.0f, scrollInput = 0.0f;
    static constexpr float HEADING_H = 44.0f, CHOICE_H = 40.0f, SLIDER_H = 58.0f;
    static float heightOf(const Row& r) {
        return r.kind == Row::Kind::Heading ? HEADING_H : r.kind == Row::Kind::Slider ? SLIDER_H : CHOICE_H;
    }

    void page(const char* name) { pages.push_back(name); }
    int  pageNow() const { return std::max(0, (int)pages.size() - 1); }
    void heading(const std::string& label) {
        Row r; r.kind = Row::Kind::Heading; r.label = label; r.page = pageNow(); rows.push_back(std::move(r));
    }
    void addChoice(const std::string& label, int* v, std::vector<std::string> names, const std::string& help) {
        Row r; r.kind = Row::Kind::Choice; r.label = label; r.help = help; r.page = pageNow();
        r.i = v; r.names = std::move(names); rows.push_back(std::move(r));
    }
    void addSlider(const std::string& label, float* v, float lo, float hi,
                   std::function<std::string(float)> fmt, const std::string& help) {
        Row r; r.kind = Row::Kind::Slider; r.label = label; r.help = help; r.page = pageNow();
        r.f = v; r.lo = lo; r.hi = hi; r.format = std::move(fmt); rows.push_back(std::move(r));
    }
    void presetRow();       // the graphics preset, at the top of a graphics tab

    GLFWwindow* window;
    int dragging = -1;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;

    // The UI font has no % sign, so: "x1.25" and "60 / 100"
    static std::string times(float v) {
        char b[16];
        std::snprintf(b, sizeof(b), "x%.2f", v);
        return b;
    }
    // "6 chunks  256 ft" (a chunk is 128 voxels of 4 inches)
    static std::string chunks(float v, bool all);
    static std::string outOf100(float v) {
        char b[16];
        std::snprintf(b, sizeof(b), "%d / 100", (int)(v * 100.0f + 0.5f));
        return b;
    }
    // Words over as many lines of 'width' as they need
    static std::vector<std::string> wrap(UIRenderer& ui, const std::string& text, float width, int scale);
    bool clicked() const { return mouseDown && !mousePrev; }
    bool over(float x, float y, float w, float h) const { return mx >= x && mx <= x + w && my >= y && my <= y + h; }
    bool hovered(float x, float y, float w, float h) const {
        gNav.add(x, y, w, h);                    // every rectangle asked about: the controller can reach it
        return over(x, y, w, h);
    }
};
