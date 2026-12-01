#pragma once
#include "UIScreen.h"
#include "../game/Market.h"
#include <algorithm>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// BankScreen — your bank, at any bank chest (game/Market.h Bank)
// ══════════════════════════════════════════════════════════
// Your pack on the left (what isn't equipped), the bank on the right,
// a row each kind; put in or take out one or all. "Bank the catch":
// every fish, junk and roasted fish. The bank has no limit (Eddie,
// 2026-11-30); it's the same bank at every bank chest. Search, sort and
// category tabs come later (ROADMAP "The bank").
class BankScreen : public UIScreen {
public:
    explicit BankScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, market::Bank* bank) { this->inv = inv; this->bank = bank; pageL = pageR = 0; }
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
        const float rowH = 50.0f, colW = 560.0f, gap = 20.0f, pw = colW * 2 + gap + 40.0f, ph = 190.0f + ROWS * rowH;
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Your Bank", px + 20, py + 16, theme.title, 3);
        auto column = [&](const std::vector<uint16_t>& ids, bool isPack, float x0, int& page) {
            ui.drawText(isPack ? "Your pack" : "In the bank", x0, py + 64, theme.text, 2);
            const int pages = std::max(1, ((int)ids.size() + ROWS - 1) / ROWS);
            page = std::clamp(page, 0, pages - 1);
            float y = py + 96;
            if (ids.empty()) ui.drawText(isPack ? "Nothing to put in." : "Empty.", x0, y + 8, theme.textDim, 2);
            for (int k = page * ROWS; k < std::min((int)ids.size(), (page + 1) * ROWS); k++) {
                const uint16_t id = ids[(size_t)k];
                const ItemDef& d = gItems.get(id);
                const long long n = isPack ? inv->countFree(id) : bank->count(id);
                float c[4] = { d.color[0] * 255.0f, d.color[1] * 255.0f, d.color[2] * 255.0f, 255.0f };
                ui.drawRect(x0, y + 6, 18, 18, c);
                const char* one = isPack ? "In 1" : "Out 1";
                const char* all = isPack ? "In all" : "Out all";
                const float w2 = bw(all), w1 = bw(one), b2 = x0 + colW - w2, b1 = b2 - 8 - w1;
                ui.drawText(fit(ui, std::to_string(n) + "  " + d.displayName, b1 - (x0 + 28) - 10), x0 + 28, y + 6, theme.text, 2);
                const bool h1 = hovered(b1, y, w1), h2 = hovered(b2, y, w2);
                drawButton(ui, one, b1, y, h1, 2, w1);
                drawButton(ui, all, b2, y, h2, 2, w2);
                if (click && (h1 || h2)) {
                    const long long want = h1 ? 1 : n;
                    const long long moved = isPack ? bank->deposit(*inv, id, want) : bank->withdraw(*inv, id, want);
                    note = moved > 0 ? std::string(isPack ? "banked " : "took out ") + std::to_string(moved) + " " + d.displayName
                                     : std::string(isPack ? "" : "no room in your pack");
                }
                y += rowH;
            }
            if (pages > 1) {
                const float yy = py + 96 + ROWS * rowH, w = bw("<");
                if (click && hovered(x0, yy, w)) page--;
                drawButton(ui, "<", x0, yy, hovered(x0, yy, w), 2, w);
                const std::string at = std::to_string(page + 1) + "/" + std::to_string(pages);
                ui.drawText(at, x0 + w + 10, yy + 10, theme.text, 2);
                const float x2 = x0 + w + 20 + (float)ui.textWidth(at, 2);
                if (click && hovered(x2, yy, w)) page++;
                drawButton(ui, ">", x2, yy, hovered(x2, yy, w), 2, w);
            }
        };
        column(pack, true, px + 20, pageL);
        column(held, false, px + 20 + colW + gap, pageR);

        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        float bx = px + 20;
        const float wc = bw("Bank the catch");
        if (hovered(bx, by, wc) && click) {
            long long n = 0;
            for (uint16_t id : pack) if (market::isCatch(id)) n += bank->deposit(*inv, id, inv->countFree(id));
            note = "banked the catch (" + std::to_string(n) + ")";
        }
        drawButton(ui, "Bank the catch", bx, by, hovered(bx, by, wc), 2, wc);
        bx += wc + 10;
        const uint16_t coin = market::coinId();
        const float wk = bw("Bank coins");
        if (coin && hovered(bx, by, wk) && click) {
            const long long n = bank->deposit(*inv, coin, inv->countFree(coin));
            note = "banked " + std::to_string(n) + " coins";
        }
        drawButton(ui, "Bank coins", bx, by, hovered(bx, by, wk), 2, wk);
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
    static constexpr int ROWS = 8;
    GLFWwindow* window;
    Inventory* inv = nullptr;
    market::Bank* bank = nullptr;
    std::string note;
    int pageL = 0, pageR = 0;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;
};
