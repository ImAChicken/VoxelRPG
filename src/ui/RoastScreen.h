#pragma once
#include "UIScreen.h"
#include "../game/Roasting.h"
#include <algorithm>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// RoastScreen — roasting at a bonfire or campfire
// ══════════════════════════════════════════════════════════
// The simplest food there is (Eddie, 2026-11-30: "an easy way to get
// food from a menu at a bonfire"): every item you carry that roasts
// (items.toml roasts_to: the raw fish) is listed with how many; roast
// one, roast all of it, or everything at once. No timing, nothing
// burns. Real recipes come later at the hearth and oven.
class RoastScreen : public UIScreen {
public:
    explicit RoastScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, const std::string& title) { this->inv = inv; this->title = title; }
    void onEnter() override { mouseDown = mousePrev = true; note.clear(); }

    // Is there anything here to roast?
    static bool anything(const Inventory& inv) { return !roasting::roastable(inv).empty(); }

    ScreenResult update(UIRenderer& ui, float dt) override {
        (void)dt;
        const auto& theme = gResourcePacks.getTheme();
        const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        const bool click = mouseDown && !mousePrev;
        ScreenResult result = ScreenResult::Continue;

        const std::vector<uint16_t> list = inv ? roasting::roastable(*inv) : std::vector<uint16_t>{};
        const float rowH = 54.0f, pw = 760.0f;
        const float wOne = (float)ui.textWidth("Roast 1", 2) + 40.0f, wAll = (float)ui.textWidth("Roast all", 2) + 40.0f;
        const float ph = 150.0f + std::max(1, (int)list.size()) * rowH;
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(title.empty() ? std::string("Roast") : title, px + 20, py + 16, theme.title, 3);
        float y = py + 64;
        if (list.empty()) {
            ui.drawText("Nothing to roast. Raw fish roasts here.", px + 20, y + 8, theme.textDim, 2);
        }
        auto hovered = [&](float x, float yy, float w) { return mx >= x && mx <= x + w && my >= yy && my <= yy + theme.buttonH; };
        for (uint16_t id : list) {
            const ItemDef& raw = gItems.get(id);
            const uint16_t to = gItems.find(raw.roastsTo);
            const ItemDef& done = gItems.get(to);
            const int n = inv->count(id);
            float sw4[4] = { raw.color[0] * 255.0f, raw.color[1] * 255.0f, raw.color[2] * 255.0f, 255.0f };
            ui.drawRect(px + 20, y + 6, 20, 20, sw4);
            ui.drawText(std::to_string(n) + "  " + raw.displayName, px + 50, y + 4, theme.text, 2);
            ui.drawText("roasts into " + done.displayName, px + 50, y + 28, theme.textDim, 1);
            const float b2 = px + pw - 20 - wAll, b1 = b2 - 10 - wOne;
            const bool h1 = hovered(b1, y, wOne), h2 = hovered(b2, y, wAll);
            drawButton(ui, "Roast 1", b1, y, h1, 2, wOne);
            drawButton(ui, "Roast all", b2, y, h2, 2, wAll);
            if (click && h1) roast(id, 1);
            if (click && h2) roast(id, n);
            y += rowH;
        }
        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        if (list.size() > 1) {
            const float wEvery = (float)ui.textWidth("Roast everything", 2) + 40.0f;
            const bool h = hovered(px + 20, by, wEvery);
            drawButton(ui, "Roast everything", px + 20, by, h, 2, wEvery);
            if (click && h) for (uint16_t id : list) roast(id, inv->count(id));
        }
        const float bw = (float)ui.textWidth("Close", 2) + 60.0f, bx = px + pw - bw - 20;
        const bool hc = hovered(bx, by, bw);
        drawButton(ui, "Close", bx, by, hc, 2, bw);
        if (click && hc) result = ScreenResult::CloseMenu;
        ui.end();
        return result;
    }

    int roast(uint16_t id, int n) { return inv ? roasting::roast(*inv, id, n, &note) : 0; }

private:
    GLFWwindow* window;
    Inventory* inv = nullptr;
    std::string title, note;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;

};
