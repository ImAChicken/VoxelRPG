#pragma once
#include "UIScreen.h"
#include "ItemList.h"
#include "../game/Cooking.h"
#include "../game/CraftRequest.h"
#include <functional>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// CookScreen — the cooking pot's menu (game/Cooking.h), and field crafting at a fire (station "field", "Make")
// ══════════════════════════════════════════════════════════
// Every recipe of the station (recipes.toml), a row each (ui/ItemList.h:
// the meal's icon, what it takes, what it gives; hover for its card), and
// how many you could make from what you carry; cook one or all. A recipe
// you can't make yet shows what it's short of. Like the roasting menu
// (ui/RoastScreen.h): no timing, nothing burns. (Claude, 2026-12-03)
class CookScreen : public UIScreen {
public:
    explicit CookScreen(GLFWwindow* win) : window(win) {}

    // verb: the buttons' word ("Cook": the pot; "Make": field crafting at a fire, recipes.toml station "field")
    void open(Inventory* inv, const std::string& title, const std::string& station = "pot", const std::string& verb = "Cook") {
        this->inv = inv; this->title = title; this->station = station; this->verb = verb; list.reset();
    }
    void onEnter() override { mouseDown = mousePrev = true; note.clear(); }

    // A meal's numbers in a line: "+24 health  +16 stamina  1.5/s  13 min"
    static std::string mealLine(const ItemDef& d) {
        if (!d.meal()) return std::string();
        char b[96];
        std::snprintf(b, sizeof(b), "+%d health  +%d stamina  %d min  %.1f HP/s x 15s", (int)std::lround(d.foodHealth),
                      (int)std::lround(d.foodStamina), (int)std::lround(d.foodDuration / 60.0f), d.foodRegen);
        std::string s = b;
        if (d.foodStaminaRegen > 0.0f) { std::snprintf(b, sizeof(b), "  %.1f ST/s", d.foodStaminaRegen); s += b; }
        return s;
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

        const std::vector<const cooking::Recipe*> recipes = cooking::gRecipes.at(station);
        const float rowH = 70.0f, pw = 900.0f;
        const std::string one = verb + " 1", all = verb + " all";
        const float wOne = (float)ui.textWidth(one, 2) + 40.0f, wAll = (float)ui.textWidth(all, 2) + 40.0f;
        const float ph = std::min(sh - 40.0f, 166.0f + std::clamp((int)recipes.size(), 1, 7) * rowH);
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(title.empty() ? std::string("Cooking Pot") : title, px + 20, py + 16, theme.title, 3);
        auto hovered = [&](float x, float yy, float w) { return mx >= x && mx <= x + w && my >= yy && my <= yy + theme.buttonH; };
        const float listTop = py + 64, listH = ph - 64 - 96;
        list.begin(ui, px + 20, listTop, pw - 50, listH, rowH, (int)recipes.size());
        if (recipes.empty()) ui.drawText("Nothing to make here yet (recipes.toml).", px + 20, listTop + 8, theme.textDim, 2);
        for (int k = 0; k < (int)recipes.size(); k++) {
            float y;
            if (!list.row(k, y)) continue;
            const cooking::Recipe* r = recipes[(size_t)k];
            const ItemDef& made = gItems.get(r->makes);
            const int can = inv ? cooking::howMany(*inv, *r) : 0;
            std::string takes = "takes ";
            for (size_t i = 0; i < r->takes.size(); i++) takes += (i ? " + " : "") + r->takes[i].label();
            const float b2 = list.x + list.w - wAll, b1 = b2 - 10 - wOne;
            const int have = inv ? inv->count(r->makes) : 0;             // (said on the right: a meal's line fills the row)
            const std::string own = have > 0 ? "you have " + std::to_string(have) : std::string();
            list.item(ui, r->makes, y, b1, made.displayName + (r->count > 1 ? " x" + std::to_string(r->count) : std::string()), takes, mealLine(made), can <= 0, mx, my);
            if (can > 0) {
                const bool h1 = hovered(b1, y + 4, wOne), h2 = hovered(b2, y + 4, wAll);
                drawButton(ui, one, b1, y + 4, h1, 2, wOne);
                drawButton(ui, all, b2, y + 4, h2, 2, wAll);
                ui.drawText("can make " + std::to_string(can) + (own.empty() ? own : "    " + own), b1, y + 8 + theme.buttonH, theme.textDim, 1);
                if (click && h1) cook(*r, 1);
                if (click && h2) cook(*r, can);
            } else if (inv) {
                std::vector<std::pair<uint16_t, int>> take;
                std::string why;
                cooking::plan(*inv, *r, take, &why);
                ui.drawText(ItemList::fit(ui, why, list.x + list.w - b1, 1), b1, y + 14, theme.textDim, 1);
                if (!own.empty()) ui.drawText(own, b1, y + 30, theme.textDim, 1);
            }
        }
        list.end(ui);
        const float by = py + ph - 56;
        if (!note.empty()) ui.drawText(note, px + 20, by - 30, theme.textDim, 2);
        const float bw = (float)ui.textWidth("Close", 2) + 60.0f, bx = px + pw - bw - 20;
        const bool hc = hovered(bx, by, bw);
        drawButton(ui, "Close", bx, by, hc, 2, bw);
        if (click && hc) result = ScreenResult::CloseMenu;
        list.card(ui, mx, my);
        ui.end();
        return result;
    }

    // On a server the server makes it (game/CraftRequest.h): set by main.cpp while you play on one
    std::function<void(const WorldRequest&)> send;
    int cook(const cooking::Recipe& r, int n) {
        if (send) { send(craftreq::make(station, r.id, 0, n)); note = verb == "Make" ? "making..." : "cooking..."; return 0; }
        return inv ? cooking::cook(*inv, r, n, &note) : 0;
    }
    void setNote(const std::string& n) { note = n; }   // (the server's answer)

private:
    GLFWwindow* window;
    Inventory* inv = nullptr;
    std::string title, station, verb = "Cook", note;
    ItemList list;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;
};
