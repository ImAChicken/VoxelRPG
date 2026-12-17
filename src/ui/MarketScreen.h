#pragma once
#include "../game/ShopRequest.h"
#include <functional>
#include "UIScreen.h"
#include "ItemList.h"
#include "../game/Market.h"
#include <algorithm>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// MarketScreen — selling at a fish market (game/Market.h)
// ══════════════════════════════════════════════════════════
// What you carry that's worth something (items.toml value; not coins,
// not what's equipped), a row each (ui/ItemList.h: its icon, how many,
// the price each; hover for its card); sell one or all of it. "Sell the
// catch": every fish, junk and roasted fish at once. Coins go into your
// pack. Fixed prices for now.
class MarketScreen : public UIScreen {
public:
    explicit MarketScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, const std::string& title) { this->inv = inv; this->title = title; list.reset(); }
    void onEnter() override { mouseDown = mousePrev = true; note.clear(); }

    ScreenResult update(UIRenderer& ui, float dt) override {
        (void)dt;
        const auto& theme = gResourcePacks.getTheme();
        const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        const bool click = mouseDown && !mousePrev;
        ScreenResult result = ScreenResult::Continue;
        auto hovered = [&](float x, float y, float w) { return mx >= x && mx <= x + w && my >= y && my <= y + theme.buttonH; };
        auto bw = [&](const char* s) { return (float)ui.textWidth(s, 2) + 40.0f; };

        const std::vector<uint16_t> all = inv ? market::sellable(*inv) : std::vector<uint16_t>{};
        const float rowH = 58.0f, pw = 820.0f, ph = std::min(sh - 40.0f, 170.0f + 7 * rowH);
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(title.empty() ? std::string("Market") : title, px + 20, py + 16, theme.title, 3);
        const std::string coins = std::to_string(inv ? inv->count(market::coinId()) : 0) + " coins";
        ui.drawText(coins, px + pw - 20 - (float)ui.textWidth(coins, 2), py + 24, theme.text, 2);
        const float listTop = py + 70, listH = ph - 70 - 96;
        list.begin(ui, px + 20, listTop, pw - 50, listH, rowH, (int)all.size());
        if (all.empty()) ui.drawText("Nothing here to sell. Fish and treasure sell here.", px + 20, listTop + 8, theme.textDim, 2);
        for (int k = 0; k < (int)all.size(); k++) {
            float y;
            if (!list.row(k, y)) continue;
            const uint16_t id = all[(size_t)k];
            const ItemDef& d = gItems.get(id);
            const int n = inv->countFree(id);
            const float w2 = bw("Sell all"), w1 = bw("Sell 1");
            const float b2 = list.x + list.w - w2, b1 = b2 - 10 - w1;
            list.item(ui, id, y, b1, std::to_string(n) + "  " + d.displayName,
                      std::to_string(d.value) + (d.value == 1 ? " coin each" : " coins each"), "", false, mx, my, n);
            const bool h1 = hovered(b1, y + 4, w1), h2 = hovered(b2, y + 4, w2);
            drawButton(ui, "Sell 1", b1, y + 4, h1, 2, w1);
            drawButton(ui, "Sell all", b2, y + 4, h2, 2, w2);
            if (click && (h1 || h2)) {
                if (send) { send(shopreq::make("market", "sell", id, h1 ? 1 : n)); note = "selling..."; }
                else market::sell(*inv, id, h1 ? 1 : n, &note);
            }
        }
        list.end(ui);
        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        const float bx = px + 20;
        const float wc = bw("Sell the catch");
        bool anyCatch = false;
        for (uint16_t id : all) anyCatch = anyCatch || market::isCatch(id);
        if (anyCatch) {
            const bool h = hovered(bx, by, wc);
            drawButton(ui, "Sell the catch", bx, by, h, 2, wc);
            if (click && h && send) { send(shopreq::make("market", "catch")); note = "selling..."; }
            else if (click && h) {
                int sold = 0, got = 0;
                for (uint16_t id : all) if (market::isCatch(id)) { const int s = market::sell(*inv, id, inv->countFree(id)); sold += s; got += s * gItems.get(id).value; }
                note = "sold the catch (" + std::to_string(sold) + ") for " + std::to_string(got) + " coins";
            }
        }
        const float wcl = bw("Close"), cx = px + pw - wcl - 20;
        const bool hc = hovered(cx, by, wcl);
        drawButton(ui, "Close", cx, by, hc, 2, wcl);
        if (click && hc) result = ScreenResult::CloseMenu;
        list.card(ui, mx, my);
        ui.end();
        return result;
    }

    // On a server the server does it (game/ShopRequest.h): set by main.cpp while you play on one
    std::function<void(const WorldRequest&)> send;
    void setNote(const std::string& n) { note = n; }   // (the server's answer)

private:
    GLFWwindow* window;
    Inventory* inv = nullptr;
    std::string title, note;
    ItemList list;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;
};
