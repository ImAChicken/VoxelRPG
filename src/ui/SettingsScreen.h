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
    explicit SettingsScreen(GLFWwindow* win) : window(win) {
        addSlider("Toolbar size",    &gSettings.toolbarScale,     0.5f,  2.0f,
                  [](float v) { return times(v); });
        addSlider("Toolbar opacity", &gSettings.toolbarOpacity,   0.1f,  1.0f,
                  [](float v) { return outOf100(v); });
        addSlider("Mouse sensitivity", &gSettings.mouseSensitivity, 0.02f, 0.4f,
                  [](float v) { return times(v / GameSettings::DEF_SENSITIVITY); });
        addChoice("Auto save", &gSettings.autosave, { "Off", "On" });
        addChoice("Control hints", &gSettings.controlHints, { "Off", "On" });
        addChoice("Controller rumble", &gSettings.rumble, { "Off", "Light", "Full" });
        addChoice("Button pictures", &gSettings.padGlyphs, { "Auto", "Xbox", "PlayStation", "Positions" });
        addChoice("Fishing", &gSettings.fishingRelaxed, { "Normal", "Relaxed" });
        addChoice("Fishing reel", &gSettings.fishingEighths, { "Arc", "Eighths" });
        addSlider("Camera shake", &gSettings.cameraShake, 0.0f, 2.0f, [](float v) { return v < 0.01f ? std::string("off") : times(v); });
        addChoice("Damage numbers", &gSettings.damageNumbers, { "Off", "On" });
        addChoice("Combo display", &gSettings.comboDisplay, { "Full", "Counter only", "Off" });
        addChoice("Chase jump", &gSettings.chaseJump, { "Off", "On" });
        addChoice("Hit physics", &gSettings.hitPhysics, { "Off", "Light", "Full" });
        // ── Graphics ──────────────────────────────────────
        page("Graphics");
        addSlider("Chunk distance", &gSettings.chunkDistance, 2.0f, 16.0f,
                  [](float v) { return chunks(v, false); });
        addSlider("Render distance", &gSettings.renderDistance,
                  GameSettings::RENDER_MIN, GameSettings::RENDER_ALL,
                  [](float v) { return chunks(v, v >= GameSettings::RENDER_ALL - 0.5f); });
        addChoice("Character edges", &gSettings.charEdges, { "Off", "Lines", "Lines + echo" });
        addChoice("Edge line colour", &gSettings.charLineColor, { "Black", "Tinted" });
        addChoice("Hair mesh", &gSettings.charHairMesh, { "Voxels", "Shards", "Soft shards" });
        addChoice("Plants", &gSettings.plantStyle, { "Plain", "Windy" });
        addChoice("Water", &gSettings.waterStyle, { "Plain", "Moving", "Waves" });
        addChoice("Roofs", &gSettings.roofStyle, { "Plain", "Smooth" });
        addChoice("Glass", &gSettings.glassStyle, { "Plain", "Panes" });
        addChoice("Ground", &gSettings.groundStyle, { "Blocky", "Smooth" });
        addChoice("Textures", &gSettings.texFilter, { "Sharp", "Smooth far" });
        addChoice("Ambient occlusion", &gSettings.aoStyle, { "Off", "On" });
        addChoice("Sky", &gSettings.skyStyle, { "Gradient", "Painted" });
        addChoice("Glow", &gSettings.glowStyle, { "Off", "Bloom" });
        addChoice("Leaves", &gSettings.leafStyle, { "Plain", "Soft", "Cards" });
        addChoice("Shadows", &gSettings.shadowStyle, { "Off", "Low", "High" });
        addChoice("Water look", &gSettings.waterLook, { "Plain", "Toon" });
        addChoice("Plants on slopes", &gSettings.plantSlope, { "Upright light", "Slope light" });
        addChoice("Sky far view", &gSettings.skyFarView, { "Off", "Tops only", "Full" });
        addChoice("Sky far shape", &gSettings.skyFarShape, { "Blocky", "Smooth" });
        addChoice("Particles", &gSettings.particles, { "Off", "Fewer", "All" });
        addChoice("Light fade", &gSettings.lightCurve, { "Classic", "Gentle" });
        addChoice("Sun shading", &gSettings.sunShading, { "Plain", "Terrain" });
        addChoice("Terrain shadows", &gSettings.terrainShadows, { "Off", "On" });
        addChoice("Cloud shadows", &gSettings.cloudShadows, { "Off", "On" });
        addChoice("Hidden chunk culling", &gSettings.occlusion, { "Off", "On" });
        addChoice("Render scale", &gSettings.renderScale, { "Full", "Auto", "85%", "70%", "50%" });
        // ── Sound ─────────────────────────────────────────
        page("Sound");
        addSlider("Volume",   &gSettings.masterVolume,   0.0f, 1.0f, [](float v) { return outOf100(v); });
        addSlider("Effects",  &gSettings.effectsVolume,  0.0f, 1.0f, [](float v) { return outOf100(v); });
        addSlider("Voices",   &gSettings.voiceVolume,    0.0f, 1.0f, [](float v) { return outOf100(v); });
        addSlider("Wind",     &gSettings.ambienceVolume, 0.0f, 1.0f, [](float v) { return outOf100(v); });
        addSlider("Music",    &gSettings.musicVolume,    0.0f, 1.0f, [](float v) { return outOf100(v); });
        addChoice("Through walls", &gSettings.soundWalls, { "Plain", "Muffled" });
    }

    void onEnter() override {
        dragging = -1;
        mouseDown = mousePrev = true;
    }

    ScreenResult update(UIRenderer& ui, float dt) override {
        (void)dt;
        const auto& theme = gResourcePacks.getTheme();
        float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);

        ui.begin();
        // Lighter overlay than other menus, so the toolbar
        // behind stays visible while you adjust it
        float dim[4] = {0, 0, 0, 90};
        ui.drawRect(0, 0, sw, sh, dim);
        // the tallest page sets the panel (so it doesn't jump between tabs)
        float tallest = 0.0f;
        for (int pg = 0; pg < (int)pages.size(); pg++) {
            float h = 0.0f;
            for (const Slider& sl : sliders) if (sl.page == pg) h += 58.0f;
            for (const Choice& c : choices) if (c.page == pg) h += 40.0f;
            tallest = std::max(tallest, h);
        }
        float pw = 620.0f, ph = 120.0f + tallest;
        float px = (sw - pw) * 0.5f, py = std::max(10.0f, (sh - ph) * 0.5f - 80.0f);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Settings", px + 16, py + 14, theme.title, 2);
        // the tabs
        {
            float tx = px + 200;
            for (int pg = 0; pg < (int)pages.size(); pg++) {
                float tw = (float)ui.textWidth(pages[pg], 2) + 28.0f;
                bool on = pg == shown, hov = hovered(tx, py + 8, tw, 30);
                ui.drawRect(tx, py + 8, tw, 30, on ? theme.buttonBgHover : (hov ? theme.bgHover : theme.inputBg));
                ui.drawBorder(tx, py + 8, tw, 30, on ? theme.accent : theme.border, on ? 2.0f : 1.0f);
                ui.drawTextCentered(pages[pg], tx, py + 8, tw, 30, on ? theme.textHover : theme.text, 2);
                if (hov && clicked()) { shown = pg; dragging = -1; }
                tx += tw + 8;
            }
        }

        float y = py + 56;
        for (size_t i = 0; i < sliders.size(); i++) {
            Slider& s = sliders[i];
            if (s.page != shown) continue;
            ui.drawText(s.label, px + 20, y, theme.text, 2);
            std::string val = s.format(*s.value);
            ui.drawText(val, px + pw - 20 - ui.textWidth(val, 2), y, theme.accent, 2);

            float tx = px + 20, tw = pw - 40, ty = y + 26, th = 8;
            float t = (*s.value - s.lo) / (s.hi - s.lo);
            ui.drawRect(tx, ty, tw, th, theme.inputBg);
            ui.drawRect(tx, ty, tw * t, th, theme.buttonBgHover);
            ui.drawBorder(tx, ty, tw, th, theme.border, 1.0f);
            float kx = tx + tw * t;
            ui.drawRect(kx - 6, ty - 6, 12, th + 12,
                        dragging == (int)i ? theme.textHover : theme.accent);

            gNav.setKind(tx, ty - 10, tw, th + 20, PadNav::Kind::Slider, t);   // pad: left / right move it
            if (clicked() && mx >= tx - 8 && mx <= tx + tw + 8 &&
                my >= ty - 10 && my <= ty + th + 10)
                dragging = (int)i;
            if (dragging == (int)i) {
                float f = std::clamp((float)(mx - tx) / tw, 0.0f, 1.0f);
                *s.value = s.lo + f * (s.hi - s.lo);
            }
            y += 58;
        }
        // Choice rows: click the value (or the arrows) to cycle
        for (Choice& c : choices) {
            if (c.page != shown) continue;
            ui.drawText(c.label, px + 20, y + 8, theme.text, 2);
            const std::string& val = c.names[*c.value];
            float vw = 230.0f, vx = px + pw - 20 - vw, vh = 32.0f;
            gNav.setKind(vx, y, vw, vh, PadNav::Kind::Choice);                 // pad: left / right step it
            bool hov = hovered(vx, y, vw, vh);
            ui.drawRect(vx, y, vw, vh, hov ? theme.buttonBgHover : theme.inputBg);
            ui.drawBorder(vx, y, vw, vh, hov ? theme.accent : theme.border, 1.0f);
            ui.drawText("<", vx + 8, y + 8, theme.textDim, 2);
            ui.drawText(">", vx + vw - 8 - ui.textWidth(">", 2), y + 8, theme.textDim, 2);
            ui.drawTextCentered(val, vx, y, vw, vh, hov ? theme.textHover : theme.accent, 2);
            if (hov && clicked()) {
                int n = (int)c.names.size();
                *c.value = (mx < vx + vw * 0.3f) ? (*c.value + n - 1) % n : (*c.value + 1) % n;
                gSettings.save();
            }
            y += 40;
        }

        if (!mouseDown && dragging >= 0) {     // let go → save
            dragging = -1;
            gSettings.clamp();
            gSettings.save();
        }

        float bw = (float)theme.buttonW, bh = (float)theme.buttonH;
        float by = py + ph - bh - 14;
        float resetX = px + 16, backX = px + pw - bw - 16;
        bool resetHov = hovered(resetX, by, bw + 110, bh);
        bool backHov  = hovered(backX, by, bw, bh);
        ui.drawRect(resetX, by, bw + 110, bh, resetHov ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(resetX, by, bw + 110, bh, theme.buttonBorder, 1.0f);
        ui.drawTextCentered("Reset to defaults", resetX, by, bw + 110, bh,
                            resetHov ? theme.textHover : theme.text, 2);
        drawButton(ui, "Back", backX, by, backHov);

        ScreenResult result = ScreenResult::Continue;
        if (resetHov && clicked()) {
            gSettings.resetToDefaults();
            gSettings.save();
        }
        if (backHov && clicked()) {
            gSettings.save();
            result = ScreenResult::CloseMenu;
        }
        ui.end();
        return result;
    }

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
    int shown = 0;
    void page(const char* name) { pages.push_back(name); }
    std::vector<Slider> sliders;
    struct Choice {
        std::string label;
        int* value;
        std::vector<std::string> names;
        int page = 0;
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
    static std::string chunks(float v, bool all) {
        if (all) return "whole world";
        int n = (int)std::lround(v);
        char b[40];
        std::snprintf(b, sizeof(b), "%d chunks  %d ft", n, (int)std::lround(n * 128 / 3.0));
        return b;
    }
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
