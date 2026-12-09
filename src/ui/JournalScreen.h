#pragma once
#include "UIScreen.h"
#include "../game/Journal.h"
#include "../game/ItemRegistry.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// JournalScreen — the fish journal (game/Journal.h)
// ══════════════════════════════════════════════════════════
// The whole fish table, a row each, in the table's order: what you've
// caught shows its name, rarity, how many, the biggest and the waters
// it came from; what you haven't is "???" with where and when it bites
// as the hint. Two tabs: Fish, and Other (junk and chests). Opened from
// the pause menu ("Fish Journal").
class JournalScreen : public UIScreen {
public:
    explicit JournalScreen(GLFWwindow* win) : window(win) {}

    void open(const journal::Journal* j) { this->j = j; page = 0; }
    void onEnter() override { mouseDown = mousePrev = true; }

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

        std::vector<const fishing::Catch*> rows;
        std::set<std::string> listed;          // (each catch once: a Vertical Slice lake lists some fish again)
        for (const fishing::Catch& c : fishing::gFish.all)
            if ((c.junk || c.chest) == (tab == 1) && listed.insert(journal::keyOf(c)).second) rows.push_back(&c);
        const int pages = std::max(1, ((int)rows.size() + ROWS - 1) / ROWS);
        page = std::clamp(page, 0, pages - 1);

        const float rowH = 64.0f, pw = 900.0f, ph = 196.0f + ROWS * rowH;
        const float px = (sw - pw) * 0.5f, py = std::max(20.0f, (sh - ph) * 0.5f);
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Fish Journal", px + 20, py + 16, theme.title, 3);
        if (j) {
            const auto [got, all] = j->progress(fishing::gFish, true);
            const std::string p = std::to_string(got) + " of " + std::to_string(all) + " fish found";
            ui.drawText(p, px + pw - 20 - (float)ui.textWidth(p, 2), py + 24, theme.text, 2);
        }
        // the tabs
        float tx = px + 20;
        const float ty = py + 62;
        for (int t = 0; t < 2; t++) {
            const std::string label = t == 0 ? "Fish" : "Other";
            const float w = bw(label);
            const bool h = hovered(tx, ty, w);
            drawButton(ui, tab == t ? "[" + label + "]" : label, tx, ty, h, 2, w);
            if (click && h && tab != t) { tab = t; page = 0; }
            tx += w + 10;
        }

        float y = py + 118;
        for (int k = page * ROWS; k < std::min((int)rows.size(), (page + 1) * ROWS); k++) {
            const fishing::Catch& c = *rows[(size_t)k];
            const journal::Entry* e = j ? j->find(journal::keyOf(c)) : nullptr;
            const uint16_t id = c.chest ? 0 : gItems.find(c.item);
            const ItemDef& d = gItems.get(id);
            const std::string name = !c.name.empty() ? c.name : id ? d.displayName : c.item;
            float sq[4] = { 60, 60, 66, 255 };
            if (e) {
                if (id) { sq[0] = d.color[0] * 255.0f; sq[1] = d.color[1] * 255.0f; sq[2] = d.color[2] * 255.0f; }
                else { sq[0] = 140; sq[1] = 100; sq[2] = 50; }
            }
            ui.drawRect(px + 20, y + 8, 22, 22, sq);
            ui.drawText(e ? name : std::string("???"), px + 56, y + 4, e ? theme.text : theme.textDim, 2);
            if (!c.junk) {
                const float* rc = rarityColor(c.rarity);
                ui.drawText(c.rarity, px + pw - 20 - (float)ui.textWidth(c.rarity, 2), y + 4, rc, 2);
            }
            ui.drawText(e ? caughtLine(c, *e) : hintLine(c), px + 56, y + 30, theme.textDim, 2);
            ui.drawRect(px + 20, y + rowH - 6, pw - 40, 1, theme.overlay);
            y += rowH;
        }

        const float by = py + ph - 56;
        if (pages > 1) {
            const float w = bw("<");
            const bool h1 = hovered(px + 20, by, w);
            drawButton(ui, "<", px + 20, by, h1, 2, w);
            if (click && h1) page--;
            const std::string at = std::to_string(page + 1) + "/" + std::to_string(pages);
            ui.drawText(at, px + 30 + w, by + 10, theme.text, 2);
            const float x2 = px + 40 + w + (float)ui.textWidth(at, 2);
            const bool h2 = hovered(x2, by, w);
            drawButton(ui, ">", x2, by, h2, 2, w);
            if (click && h2) page++;
        }
        const float wcl = bw("Close"), cx = px + pw - wcl - 20;
        const bool hc = hovered(cx, by, wcl);
        drawButton(ui, "Close", cx, by, hc, 2, wcl);
        if (click && hc) result = ScreenResult::CloseMenu;
        ui.end();
        return result;
    }

    // (tests and scripts)
    void setTab(int t) { tab = std::clamp(t, 0, 1); page = 0; }

private:
    static constexpr int ROWS = 7;
    GLFWwindow* window;
    const journal::Journal* j = nullptr;
    int tab = 0, page = 0;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false;

public:   // (the map's Fish tab says it the same way: ui/MapScreen.h)
    static std::string list(const std::vector<std::string>& v) {
        std::string s;
        for (size_t i = 0; i < v.size(); i++) s += (i ? (i + 1 == v.size() ? " or " : ", ") : "") + v[i];
        return s;
    }
    static std::string hintLine(const fishing::Catch& c) {
        std::vector<std::string> w;
        for (const std::string& s : c.water) w.push_back(s == "any" ? "any water" : s);
        std::string line = std::string(c.chest ? "lies in " : "bites in ") + list(w);
        if (c.time == "night") line += ", at night";
        else if (c.time == "day") line += ", by day";
        if (!c.tags.empty()) line += ", somewhere special";
        if (!c.tiers.empty()) {                                     // the River Valley's climb
            const int lo = *std::min_element(c.tiers.begin(), c.tiers.end());
            line += lo >= 4 ? ", at the River Valley's headwaters" : lo >= 3 ? ", high up the River Valley" : ", up the River Valley";
        }
        return line;
    }
    static std::string caughtLine(const fishing::Catch& c, const journal::Entry& e) {
        std::string line = "caught " + std::to_string((long long)e.count);
        if (!c.junk && !c.chest && e.biggest > 0.0f) {
            char buf[96];
            std::snprintf(buf, sizeof(buf), "  -  best %d in (of %d-%d)", (int)std::round(e.biggest),
                          (int)std::round(c.sizeLo), (int)std::round(c.sizeHi));
            line += buf;
        }
        if (!e.waters.empty()) line += "  -  " + list(e.waters);
        if (c.time == "night") line += ", at night";
        return line;
    }
    static const float* rarityColor(const std::string& r) {
        static const float COMMON[4] = { 200, 200, 200, 255 }, UNCOMMON[4] = { 110, 210, 110, 255 },
                           RARE[4] = { 110, 160, 255, 255 }, LEGEND[4] = { 255, 190, 70, 255 };
        if (r == "uncommon") return UNCOMMON;
        if (r == "rare") return RARE;
        if (r == "legendary") return LEGEND;
        return COMMON;
    }
};
