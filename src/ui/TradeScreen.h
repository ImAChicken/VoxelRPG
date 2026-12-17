#pragma once
#include "../game/ShopRequest.h"
#include <functional>
#include "UIScreen.h"
#include "ItemList.h"
#include "../game/Trade.h"
#include <algorithm>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// TradeScreen — buying and selling at a trader (game/Trade.h)
// ══════════════════════════════════════════════════════════
// Opened by a station with station = "trade" (a trade chest): its
// trader (traders.toml). Two tabs, each one scrolling list (ui/ItemList.h:
// icons, hover for an item's card):
//   Buy    the trader's stock, a row each: the price; buy 1 or 5
//          (greyed when the coins don't cover it)
//   Sell   what you carry that it takes (not what's equipped): what it
//          pays each; sell 1 or all; "Sell the catch"
// Your coins at the top right.
class TradeScreen : public UIScreen {
public:
    explicit TradeScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, const trade::Trader* t, const std::string& title) {
        this->inv = inv; trader = t; this->title = title; tab = 0; note.clear(); list.reset();
    }
    void onEnter() override { mouseDown = mousePrev = true; }
    void setTab(int t) { tab = std::clamp(t, 0, 1); list.reset(); }      // (scripts)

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
        auto bw = [&](const std::string& s) { return (float)ui.textWidth(s, 2) + 40.0f; };

        const uint16_t coin = market::coinId();
        const std::vector<uint16_t> selling = inv && trader ? trader->sellable(*inv) : std::vector<uint16_t>{};
        const int count = tab == 0 ? (trader ? (int)trader->stock.size() : 0) : (int)selling.size();

        const float rowH = 60.0f, pw = 860.0f, ph = std::min(sh - 40.0f, 220.0f + 7 * rowH);
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(!title.empty() ? title : trader ? trader->name : std::string("Trader"), px + 20, py + 16, theme.title, 3);
        const int coins = inv ? inv->count(coin) : 0;
        const std::string cs = std::to_string(coins) + " coins";
        ui.drawText(cs, px + pw - 20 - (float)ui.textWidth(cs, 2), py + 24, theme.text, 2);

        float tx = px + 20;
        const float ty = py + 62;
        for (int t = 0; t < 2; t++) {
            const std::string label = t == 0 ? "Buy" : "Sell";
            const float w = bw("[" + label + "]");
            const bool h = hovered(tx, ty, w);
            drawButton(ui, tab == t ? "[" + label + "]" : label, tx, ty, h, 2, w);
            if (click && h && tab != t) { tab = t; note.clear(); list.reset(); }
            tx += w + 10;
        }

        const float listTop = py + 110, listH = ph - 110 - 96;
        list.begin(ui, px + 20, listTop, pw - 50, listH, rowH, count);
        if (count == 0)
            ui.drawText(tab == 0 ? "Nothing for sale." : "Nothing you carry that's wanted here.", px + 20, listTop + 8, theme.textDim, 2);
        for (int k = 0; k < count; k++) {
            float y;
            if (!list.row(k, y)) continue;
            const uint16_t id = tab == 0 ? trader->stock[(size_t)k].item : selling[(size_t)k];
            const ItemDef& d = gItems.get(id);
            const char* one = tab == 0 ? "Buy 1" : "Sell 1";
            const bool stacks = d.maxStack > 1;
            const std::string many = tab == 0 ? (stacks ? "Buy 5" : "") : "Sell all";
            const float w2 = many.empty() ? 0.0f : bw(many), w1 = bw(one);
            const float b2 = list.x + list.w - w2, b1 = many.empty() ? list.x + list.w - w1 : b2 - 10 - w1;
            const float by = y + 6;
            if (tab == 0) {
                const trade::Offer& o = trader->stock[(size_t)k];
                const bool afford = coins >= o.price;
                const int have = inv ? inv->count(id) : 0;
                list.item(ui, id, y, b1, d.displayName,
                          std::to_string(o.price) + (o.price == 1 ? " coin" : " coins") + (have ? "   (you have " + std::to_string(have) + ")" : std::string()),
                          "", !afford, mx, my);
                const bool h1 = hovered(b1, by, w1);
                drawButton(ui, one, b1, by, h1 && afford, 2, w1);
                if (click && h1) { if (send) { send(shopreq::make("trade:" + trader->id, "buy", std::to_string(k), 1)); note = "buying..."; } else trade::buy(*inv, o, 1, &note); }
                if (!many.empty()) {
                    const bool h2 = hovered(b2, by, w2);
                    drawButton(ui, many, b2, by, h2 && coins >= o.price * 5, 2, w2);
                    if (click && h2) { if (send) { send(shopreq::make("trade:" + trader->id, "buy", std::to_string(k), 5)); note = "buying..."; } else trade::buy(*inv, o, 5, &note); }
                }
            } else {
                const int n = inv->countFree(id), pay = trader->payFor(d);
                list.item(ui, id, y, b1, std::to_string(n) + "  " + d.displayName,
                          std::to_string(pay) + (pay == 1 ? " coin each" : " coins each"), "", false, mx, my, n);
                const bool h1 = hovered(b1, by, w1), h2 = hovered(b2, by, w2);
                drawButton(ui, one, b1, by, h1, 2, w1);
                drawButton(ui, many, b2, by, h2, 2, w2);
                if (click && (h1 || h2)) {
                    if (send) { send(shopreq::make("trade:" + trader->id, "sell", id, h1 ? 1 : n)); note = "selling..."; }
                    else trade::sell(*inv, *trader, id, h1 ? 1 : n, &note);
                }
            }
        }
        list.end(ui);

        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        const float bx = px + 20;
        if (tab == 1) {
            bool anyCatch = false;
            for (uint16_t id : selling) anyCatch = anyCatch || market::isCatch(id);
            if (anyCatch) {
                const float wc = bw("Sell the catch");
                const bool h = hovered(bx, by, wc);
                drawButton(ui, "Sell the catch", bx, by, h, 2, wc);
                if (click && h && send) { send(shopreq::make("trade:" + trader->id, "catch")); note = "selling..."; }
                else if (click && h) {
                    int sold = 0, got = 0;
                    for (uint16_t id : selling)
                        if (market::isCatch(id)) { const int s = trade::sell(*inv, *trader, id, inv->countFree(id)); sold += s; got += s * trader->payFor(gItems.get(id)); }
                    note = "sold the catch (" + std::to_string(sold) + ") for " + std::to_string(got) + " coins";
                }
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
    const trade::Trader* trader = nullptr;
    std::string title, note;
    int tab = 0;
    ItemList list;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;
};
