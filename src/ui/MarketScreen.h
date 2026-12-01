#pragma once
#include "UIScreen.h"
#include "../game/Market.h"
#include <algorithm>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// MarketScreen — selling at a fish market (game/Market.h)
// ══════════════════════════════════════════════════════════
// What you carry that's worth something (items.toml value; not coins,
// not what's equipped), a row each: how many, the price each; sell one
// or all of it. "Sell the catch": every fish, junk and roasted fish at
// once. Coins go into your pack. Fixed prices for now.
class MarketScreen : public UIScreen {
public:
    explicit MarketScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, const std::string& title) { this->inv = inv; this->title = title; page = 0; }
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
        const int pages = std::max(1, ((int)all.size() + ROWS - 1) / ROWS);
        page = std::clamp(page, 0, pages - 1);
        const float rowH = 54.0f, pw = 780.0f, ph = 170.0f + ROWS * rowH;
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(title.empty() ? std::string("Market") : title, px + 20, py + 16, theme.title, 3);
        const std::string coins = std::to_string(inv ? inv->count(market::coinId()) : 0) + " coins";
        ui.drawText(coins, px + pw - 20 - (float)ui.textWidth(coins, 2), py + 24, theme.text, 2);
        float y = py + 70;
        if (all.empty()) ui.drawText("Nothing here to sell. Fish and treasure sell here.", px + 20, y + 8, theme.textDim, 2);
        for (int k = page * ROWS; k < std::min((int)all.size(), (page + 1) * ROWS); k++) {
            const uint16_t id = all[(size_t)k];
            const ItemDef& d = gItems.get(id);
            const int n = inv->countFree(id);
            float c[4] = { d.color[0] * 255.0f, d.color[1] * 255.0f, d.color[2] * 255.0f, 255.0f };
            ui.drawRect(px + 20, y + 6, 20, 20, c);
            const float w2 = bw("Sell all"), w1 = bw("Sell 1");
            const float b2 = px + pw - 20 - w2, b1 = b2 - 10 - w1;
            ui.drawText(fit(ui, std::to_string(n) + "  " + d.displayName, b1 - (px + 50) - 12), px + 50, y + 4, theme.text, 2);
            ui.drawText(std::to_string(d.value) + (d.value == 1 ? " coin each" : " coins each"), px + 50, y + 28, theme.textDim, 1);
            const bool h1 = hovered(b1, y, w1), h2 = hovered(b2, y, w2);
            drawButton(ui, "Sell 1", b1, y, h1, 2, w1);
            drawButton(ui, "Sell all", b2, y, h2, 2, w2);
            if (click && h1) market::sell(*inv, id, 1, &note);
            if (click && h2) market::sell(*inv, id, n, &note);
            y += rowH;
        }
        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        float bx = px + 20;
        const float wc = bw("Sell the catch");
        bool anyCatch = false;
        for (uint16_t id : all) anyCatch = anyCatch || market::isCatch(id);
        if (anyCatch) {
            const bool h = hovered(bx, by, wc);
            drawButton(ui, "Sell the catch", bx, by, h, 2, wc);
            if (click && h) {
                int sold = 0, got = 0;
                for (uint16_t id : all) if (market::isCatch(id)) { const int s = market::sell(*inv, id, inv->countFree(id)); sold += s; got += s * gItems.get(id).value; }
                note = "sold the catch (" + std::to_string(sold) + ") for " + std::to_string(got) + " coins";
            }
            bx += wc + 10;
        }
        pager(ui, theme, bx, by, pages, click, hovered, bw);
        const float wcl = bw("Close"), cx = px + pw - wcl - 20;
        const bool hc = hovered(cx, by, wcl);
        drawButton(ui, "Close", cx, by, hc, 2, wcl);
        if (click && hc) result = ScreenResult::CloseMenu;
        ui.end();
        return result;
    }

private:
    // a line cut to fit a width (at text scale 2), ".." at its end if cut
    static std::string fit(UIRenderer& ui, std::string s, float w) {
        if ((float)ui.textWidth(s, 2) <= w) return s;
        while (!s.empty() && (float)ui.textWidth(s + "..", 2) > w) s.pop_back();
        return s + "..";
    }
    static constexpr int ROWS = 7;
    GLFWwindow* window;
    Inventory* inv = nullptr;
    std::string title, note;
    int page = 0;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;

    template <class H, class W>
    void pager(UIRenderer& ui, const UITheme& theme, float x, float y, int pages, bool click, H hovered, W bw) {
        if (pages <= 1) return;
        const float w = bw("<");
        if (hovered(x, y, w) && click) page--;
        drawButton(ui, "<", x, y, hovered(x, y, w), 2, w);
        const std::string at = std::to_string(page + 1) + "/" + std::to_string(pages);
        ui.drawText(at, x + w + 10, y + 10, theme.text, 2);
        const float x2 = x + w + 20 + (float)ui.textWidth(at, 2);
        if (hovered(x2, y, w) && click) page++;
        drawButton(ui, ">", x2, y, hovered(x2, y, w), 2, w);
    }
};
