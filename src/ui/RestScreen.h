#pragma once
#include "UIScreen.h"
#include "RoastScreen.h"
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// RestScreen — sitting by a bonfire
// ══════════════════════════════════════════════════════════
// (Eddie, 2026-12-12: "players hold interact to rest at a bonfire. While
// sitting, this is where they get the option to roast fish. Maybe in the
// future we may also add a menu to memorize spells or something.")
// A small panel to the right, so the player sat by the fire stays in
// view: what can be done while resting, one button each, and Get up.
// main.cpp sits the player down (GroundSit_Enter), opens this once
// they're sat, and stands them up (GroundSit_Exit) when it's left.
//
// More things to do at a fire later (memorising spells …): a Choice and a
// row in rows().
class RestScreen : public UIScreen {
public:
    enum class Choice { None, Roast, Craft, GetUp };

    explicit RestScreen(GLFWwindow* win) : window(win) {}

    void open(Inventory* inv, const std::string& where, bool fire) { this->inv = inv; this->where = where; this->fire = fire; choice = Choice::None; }
    void onEnter() override { mouseDown = mousePrev = true; choice = Choice::None; }
    Choice taken() { Choice c = choice; choice = Choice::None; return c; }
    void choose(Choice c) { choice = c; }                   // (a test script: restpick)

    ScreenResult update(UIRenderer& ui, float dt) override {
        (void)dt;
        const auto& theme = gResourcePacks.getTheme();
        const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        const bool click = mouseDown && !mousePrev;

        const std::vector<Row> rs = rows();
        float bw = 0.0f;
        for (const Row& r : rs) bw = std::max(bw, (float)ui.textWidth(r.label, 2) + 48.0f);
        const float gap = 12.0f, pad = 20.0f;
        const float pw = std::max(420.0f, rs.size() * (bw + gap) - gap + pad * 2), ph = 64.0f + theme.buttonH + pad;
        const float px = std::min(sw - pw - 30.0f, sw * 0.62f), py = sh * 0.5f - ph * 0.5f;   // (to the right: the player sits in the middle)
        ui.begin();
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Resting by the " + (where.empty() ? std::string("fire") : where), px + pad, py + 14, theme.title, 2);
        float x = px + (pw - (rs.size() * (bw + gap) - gap)) * 0.5f;
        const float y = py + 50.0f;
        for (const Row& r : rs) {
            const bool hv = r.enabled && mx >= x && mx <= x + bw && my >= y && my <= y + theme.buttonH;
            drawButton(ui, r.label, x, y, hv, 2, bw);
            if (!r.enabled) {
                float dim[4] = { 0, 0, 0, 120 };
                ui.drawRect(x, y, bw, (float)theme.buttonH, dim);
            }
            if (hv && click) choice = r.choice;
            x += bw + gap;
        }
        if (!rs.empty() && !rs[0].enabled && fire)
            ui.drawText("Nothing to roast (raw fish roasts here)", px + pad, py + ph + 6, theme.textDim, 1);
        ui.end();
        return ScreenResult::Continue;
    }

private:
    struct Row { std::string label; Choice choice; bool enabled; };
    std::vector<Row> rows() const {
        std::vector<Row> r;
        if (fire) r.push_back({ "Roast fish", Choice::Roast, inv && RoastScreen::anything(*inv) });
        if (fire) r.push_back({ "Field crafting", Choice::Craft, true });   // (recipes.toml station "field": the cook screen)
        r.push_back({ "Get up", Choice::GetUp, true });
        return r;
    }
    GLFWwindow* window;
    Inventory* inv = nullptr;
    std::string where;
    bool fire = true;
    Choice choice = Choice::None;
    bool mouseDown = false, mousePrev = false;
    double mx = 0, my = 0;
};
