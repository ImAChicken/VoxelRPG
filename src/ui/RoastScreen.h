#pragma once
#include "UIScreen.h"
#include "ItemList.h"
#include "../game/Roasting.h"
#include "../game/CraftRequest.h"
#include <functional>
#include <algorithm>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// RoastScreen — roasting at a bonfire or campfire
// ══════════════════════════════════════════════════════════
// The simplest food there is (Eddie, 2026-11-30: "an easy way to get
// food from a menu at a bonfire"; 2026-12-04: "the cheap easy way to
// access basic food on the go", dungeons included: it stays its own
// menu, apart from the cooking pot's): every item you carry that roasts
// (items.toml roasts_to: the raw fish) is a row (ui/ItemList.h: its icon,
// how many, what it roasts into; hover for its card); roast one, roast
// all of it, or everything at once. No timing, nothing burns.
class RoastScreen : public UIScreen {
public:
    explicit RoastScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, const std::string& title) { this->inv = inv; this->title = title; list.reset(); }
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

        const std::vector<uint16_t> items = inv ? roasting::roastable(*inv) : std::vector<uint16_t>{};
        const float rowH = 58.0f, pw = 800.0f;
        const float wOne = (float)ui.textWidth("Roast 1", 2) + 40.0f, wAll = (float)ui.textWidth("Roast all", 2) + 40.0f;
        const float ph = std::min(sh - 40.0f, 166.0f + std::clamp((int)items.size(), 1, 7) * rowH);
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(title.empty() ? std::string("Roast") : title, px + 20, py + 16, theme.title, 3);
        auto hovered = [&](float x, float yy, float w) { return mx >= x && mx <= x + w && my >= yy && my <= yy + theme.buttonH; };
        const float listTop = py + 64, listH = ph - 64 - 96;
        list.begin(ui, px + 20, listTop, pw - 50, listH, rowH, (int)items.size());
        if (items.empty()) ui.drawText("Nothing to roast. Raw fish roasts here.", px + 20, listTop + 8, theme.textDim, 2);
        for (int k = 0; k < (int)items.size(); k++) {
            float y;
            if (!list.row(k, y)) continue;
            const uint16_t id = items[(size_t)k];
            const ItemDef& raw = gItems.get(id);
            const ItemDef& done = gItems.get(gItems.find(raw.roastsTo));
            const int n = inv->count(id);
            const float b2 = list.x + list.w - wAll, b1 = b2 - 10 - wOne;
            list.item(ui, id, y, b1, std::to_string(n) + "  " + raw.displayName, "roasts into " + done.displayName, "", false, mx, my, n);
            const bool h1 = hovered(b1, y + 4, wOne), h2 = hovered(b2, y + 4, wAll);
            drawButton(ui, "Roast 1", b1, y + 4, h1, 2, wOne);
            drawButton(ui, "Roast all", b2, y + 4, h2, 2, wAll);
            if (click && h1) roast(id, 1);
            if (click && h2) roast(id, n);
        }
        list.end(ui);
        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        if (items.size() > 1) {
            const float wEvery = (float)ui.textWidth("Roast everything", 2) + 40.0f;
            const bool h = hovered(px + 20, by, wEvery);
            drawButton(ui, "Roast everything", px + 20, by, h, 2, wEvery);
            if (click && h) for (uint16_t id : items) roast(id, inv->count(id));
        }
        const float bw = (float)ui.textWidth("Close", 2) + 60.0f, bx = px + pw - bw - 20;
        const bool hc = hovered(bx, by, bw);
        drawButton(ui, "Close", bx, by, hc, 2, bw);
        if (click && hc) result = ScreenResult::CloseMenu;
        list.card(ui, mx, my);
        ui.end();
        return result;
    }

    // On a server the server roasts it (game/CraftRequest.h): set by main.cpp while you play on one
    std::function<void(const WorldRequest&)> send;
    int roast(uint16_t id, int n) {
        if (send) { send(craftreq::make("roast", "", id, n)); note = "roasting..."; return 0; }
        return inv ? roasting::roast(*inv, id, n, &note) : 0;
    }
    void setNote(const std::string& n) { note = n; }   // (the server's answer)

private:
    GLFWwindow* window;
    Inventory* inv = nullptr;
    std::string title, note;
    ItemList list;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;
};
