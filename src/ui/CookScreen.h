#pragma once
#include "UIScreen.h"
#include "../game/Cooking.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// CookScreen — the cooking pot's menu (game/Cooking.h)
// ══════════════════════════════════════════════════════════
// Every recipe of the station (recipes.toml), each with what it gives
// (a meal's health, stamina, regen and how long it lasts), what it takes,
// and how many you could make from what you carry; cook one or all. A
// recipe you can't make yet shows what it's short of. Like the roasting
// menu (ui/RoastScreen.h): no timing, nothing burns. (Claude, 2026-12-03)
class CookScreen : public UIScreen {
public:
    explicit CookScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, const std::string& title, const std::string& station = "pot") {
        this->inv = inv; this->title = title; this->station = station;
    }
    void onEnter() override { mouseDown = mousePrev = true; note.clear(); }

    // A meal's numbers in a line: "+24 health  +16 stamina  1.5/s  13 min"
    static std::string mealLine(const ItemDef& d) {
        if (!d.meal()) return std::string();
        char b[96];
        std::snprintf(b, sizeof(b), "+%d health  +%d stamina  %.1f/s regen  %d min", (int)std::lround(d.foodHealth),
                      (int)std::lround(d.foodStamina), d.foodRegen, (int)std::lround(d.foodDuration / 60.0f));
        return b;
    }

    ScreenResult update(UIRenderer& ui, float dt) override {
        (void)dt;
        const auto& theme = gResourcePacks.getTheme();
        const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        const bool click = mouseDown && !mousePrev;
        ScreenResult result = ScreenResult::Continue;

        const std::vector<const cooking::Recipe*> list = cooking::gRecipes.at(station);
        const float rowH = 76.0f, pw = 860.0f;
        const float wOne = (float)ui.textWidth("Cook 1", 2) + 40.0f, wAll = (float)ui.textWidth("Cook all", 2) + 40.0f;
        const float ph = 150.0f + std::max(1, (int)list.size()) * rowH;
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(title.empty() ? std::string("Cooking Pot") : title, px + 20, py + 16, theme.title, 3);
        float y = py + 64;
        if (list.empty()) ui.drawText("Nothing cooks here yet (recipes.toml).", px + 20, y + 8, theme.textDim, 2);
        auto hovered = [&](float x, float yy, float w) { return mx >= x && mx <= x + w && my >= yy && my <= yy + theme.buttonH; };
        for (const cooking::Recipe* r : list) {
            const ItemDef& made = gItems.get(r->makes);
            const int can = inv ? cooking::howMany(*inv, *r) : 0;
            float sw4[4] = { made.color[0] * 255.0f, made.color[1] * 255.0f, made.color[2] * 255.0f, 255.0f };
            ui.drawRect(px + 20, y + 6, 20, 20, sw4);
            ui.drawText(made.displayName, px + 50, y + 4, theme.text, 2);
            std::string takes = "takes ";
            for (size_t i = 0; i < r->takes.size(); i++) takes += (i ? " + " : "") + r->takes[i].label();
            ui.drawText(takes, px + 50, y + 28, theme.textDim, 1);
            ui.drawText(mealLine(made) + (inv ? "    you have " + std::to_string(inv->count(r->makes)) : std::string()), px + 50, y + 46, theme.textDim, 1);
            const float b2 = px + pw - 20 - wAll, b1 = b2 - 10 - wOne;
            if (can > 0) {
                const bool h1 = hovered(b1, y, wOne), h2 = hovered(b2, y, wAll);
                drawButton(ui, "Cook 1", b1, y, h1, 2, wOne);
                drawButton(ui, "Cook all", b2, y, h2, 2, wAll);
                ui.drawText("can make " + std::to_string(can), b1, y + theme.buttonH + 6, theme.textDim, 1);
                if (click && h1) cook(*r, 1);
                if (click && h2) cook(*r, can);
            } else if (inv) {
                std::vector<std::pair<uint16_t, int>> take;
                std::string why;
                cooking::plan(*inv, *r, take, &why);
                ui.drawText(why, b1, y + 10, theme.textDim, 1);
            }
            y += rowH;
        }
        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        const float bw = (float)ui.textWidth("Close", 2) + 60.0f, bx = px + pw - bw - 20;
        const bool hc = hovered(bx, by, bw);
        drawButton(ui, "Close", bx, by, hc, 2, bw);
        if (click && hc) result = ScreenResult::CloseMenu;
        ui.end();
        return result;
    }

    int cook(const cooking::Recipe& r, int n) { return inv ? cooking::cook(*inv, r, n, &note) : 0; }

private:
    GLFWwindow* window;
    Inventory* inv = nullptr;
    std::string title, station, note;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;
};
