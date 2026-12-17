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
// BankScreen — your bank, at any bank chest (game/Market.h Bank)
// ══════════════════════════════════════════════════════════
// Your pack on the left (what isn't equipped), the bank on the right,
// each a scrolling list (ui/ItemList.h: a row each kind, its icon; hover
// for its card); put in or take out one or all. "Bank the catch": every
// fish, junk and roasted fish. The bank has no limit (Eddie, 2026-11-30);
// it's the same bank at every bank chest. Search, sort and category tabs
// come later (ROADMAP "The bank").
class BankScreen : public UIScreen {
public:
    explicit BankScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, market::Bank* bank) { this->inv = inv; this->bank = bank; listL.reset(); listR.reset(); }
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
        auto bw = [&](const char* s) { return (float)ui.textWidth(s, 2) + 30.0f; };
        if (!inv || !bank) return ScreenResult::CloseMenu;

        // the two lists
        std::vector<uint16_t> pack, held;
        for (const ItemDef& d : gItems.all()) {
            if (d.id && inv->countFree(d.id) > 0) pack.push_back(d.id);
            if (d.id && bank->count(d.id) > 0) held.push_back(d.id);
        }
        const float rowH = 54.0f, colW = 580.0f, gap = 30.0f, pw = colW * 2 + gap + 50.0f;
        const float ph = std::min(sh - 40.0f, 190.0f + 8 * rowH);
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Your Bank", px + 20, py + 16, theme.title, 3);
        const float listTop = py + 96, listH = ph - 96 - 96;
        auto column = [&](const std::vector<uint16_t>& ids, bool isPack, float x0, ItemList& list) {
            ui.drawText(isPack ? "Your pack" : "In the bank", x0, py + 64, theme.text, 2);
            list.begin(ui, x0, listTop, colW, listH, rowH, (int)ids.size(), isPack ? mx < x0 + colW + gap * 0.5f : mx >= x0 - gap * 0.5f);
            if (ids.empty()) ui.drawText(isPack ? "Nothing to put in." : "Empty.", x0, listTop + 8, theme.textDim, 2);
            for (int k = 0; k < (int)ids.size(); k++) {
                float y;
                if (!list.row(k, y)) continue;
                const uint16_t id = ids[(size_t)k];
                const ItemDef& d = gItems.get(id);
                const long long n = isPack ? inv->countFree(id) : bank->count(id);
                const char* one = isPack ? "In 1" : "Out 1";
                const char* all = isPack ? "In all" : "Out all";
                const float w2 = bw(all), w1 = bw(one), b2 = x0 + colW - w2, b1 = b2 - 8 - w1;
                list.item(ui, id, y, b1, std::to_string(n) + "  " + d.displayName, "", "", false, mx, my, (int)std::min<long long>(n, 1 << 30));
                const bool h1 = hovered(b1, y + 4, w1), h2 = hovered(b2, y + 4, w2);
                drawButton(ui, one, b1, y + 4, h1, 2, w1);
                drawButton(ui, all, b2, y + 4, h2, 2, w2);
                if (click && (h1 || h2) && send) { send(shopreq::make("bank", isPack ? "in" : "out", id, h1 ? 1 : n)); note = "..."; }
                else if (click && (h1 || h2)) {
                    const long long want = h1 ? 1 : n;
                    const long long moved = isPack ? bank->deposit(*inv, id, want) : bank->withdraw(*inv, id, want);
                    note = moved > 0 ? std::string(isPack ? "banked " : "took out ") + std::to_string(moved) + " " + d.displayName
                                     : std::string(isPack ? "" : "no room in your pack");
                }
            }
            list.end(ui);
        };
        column(pack, true, px + 20, listL);
        column(held, false, px + 20 + colW + gap, listR);

        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        float bx = px + 20;
        const float wc = bw("Bank the catch");
        if (hovered(bx, by, wc) && click && send) { send(shopreq::make("bank", "catch")); note = "..."; }
        else if (hovered(bx, by, wc) && click) {
            long long n = 0;
            for (uint16_t id : pack) if (market::isCatch(id)) n += bank->deposit(*inv, id, inv->countFree(id));
            note = "banked the catch (" + std::to_string(n) + ")";
        }
        drawButton(ui, "Bank the catch", bx, by, hovered(bx, by, wc), 2, wc);
        bx += wc + 10;
        const uint16_t coin = market::coinId();
        const float wk = bw("Bank coins");
        if (coin && hovered(bx, by, wk) && click && send) { send(shopreq::make("bank", "coins")); note = "..."; }
        else if (coin && hovered(bx, by, wk) && click) {
            const long long n = bank->deposit(*inv, coin, inv->countFree(coin));
            note = "banked " + std::to_string(n) + " coins";
        }
        drawButton(ui, "Bank coins", bx, by, hovered(bx, by, wk), 2, wk);
        const float wcl = bw("Close"), cx = px + pw - wcl - 20;
        const bool hc = hovered(cx, by, wcl);
        drawButton(ui, "Close", cx, by, hc, 2, wcl);
        if (click && hc) result = ScreenResult::CloseMenu;
        listL.card(ui, mx, my);
        listR.card(ui, mx, my);
        ui.end();
        return result;
    }

    // On a server the server does it (game/ShopRequest.h): set by main.cpp while you play on one
    std::function<void(const WorldRequest&)> send;
    void setNote(const std::string& n) { note = n; }   // (the server's answer)

private:
    GLFWwindow* window;
    Inventory* inv = nullptr;
    market::Bank* bank = nullptr;
    std::string note;
    ItemList listL, listR;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;
};
