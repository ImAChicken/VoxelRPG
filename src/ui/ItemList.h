#pragma once
#include "UIRenderer.h"
#include "ItemIcon.h"
#include "ItemCard.h"
#include "PadNav.h"
#include "../render/ResourcePack.h"
#include <algorithm>
#include <string>

// ══════════════════════════════════════════════════════════
// One list of item rows, the same in every menu
// ══════════════════════════════════════════════════════════
// The Roast, Cook, Market, Trade and Bank menus: a row an item, its icon
// (ui/ItemIcon.h), its name and a line or two under it, its buttons on
// the right; the list scrolls (the wheel; the pad off its ends, PadNav
// scrollArea) with a bar down its side when there's more; hovering a
// row's name shows its item card (ui/ItemCard.h). (Claude, 2026-12-04)
inline float gListWheel = 0.0f;          // wheel notches not yet used (main.cpp's scroll callback)

struct ItemList {
    float x = 0, y = 0, w = 0, h = 0, rowH = 60.0f;
    float scroll = 0.0f;
    int count = 0;
    uint16_t hoverItem = 0;              // the item whose card to show (0: none)
    int hoverCount = 0;

    void reset() { scroll = 0.0f; gListWheel = 0.0f; }

    // The list's place, its rows' height and how many; scrolls it
    // (active false: leave the wheel to another list on screen, the one the pointer is over)
    void begin(UIRenderer& ui, float x0, float y0, float w0, float h0, float rowHeight, int rows, bool active = true) {
        (void)ui;
        x = x0; y = y0; w = w0; h = h0; rowH = rowHeight; count = rows;
        hoverItem = 0; hoverCount = 0;
        if (active) {
            scroll -= (gListWheel + gNav.scroll()) * rowH * 0.75f;
            gListWheel = 0.0f;
        }
        scroll = std::clamp(scroll, 0.0f, std::max(0.0f, total() - h));
        gNav.scrollArea(x, y, w, h);
    }
    float total() const { return count * rowH; }
    // Where row k is drawn; false if it isn't (wholly) in view
    bool row(int k, float& ry) const {
        ry = y + k * rowH - scroll;
        return ry >= y - 1.0f && ry + rowH <= y + h + 1.0f;
    }
    // The bar down the side, when there's more than shows
    void end(UIRenderer& ui) const {
        if (total() <= h) return;
        const auto& theme = gResourcePacks.getTheme();
        const float bx = x + w + 6.0f, th = std::max(30.0f, h * h / total());
        const float ty = y + (h - th) * (scroll / std::max(1.0f, total() - h));
        ui.drawRect(bx, y, 4.0f, h, theme.inputBg);
        ui.drawRect(bx, ty, 4.0f, th, theme.accent);
    }

    // A row's item: its icon, its name (dim if it can't be had) and up to two
    // lines under it, cut to fit before 'right' (where its buttons start).
    // Hovering the name part shows its card (drawn by card())
    void item(UIRenderer& ui, uint16_t id, float ry, float right, const std::string& title,
              const std::string& line1, const std::string& line2, bool dim, double mx, double my, int count = 0) {
        const auto& theme = gResourcePacks.getTheme();
        const ItemDef& d = gItems.get(id);
        const float icon = std::min(40.0f, rowH - 12.0f);
        drawItemIcon(ui, d, x, ry + 4.0f, icon);
        const float tx = x + icon + 12.0f, room = right - tx - 10.0f;
        ui.drawText(fit(ui, title, room, 2), tx, ry + 4.0f, dim ? theme.textDim : theme.text, 2);
        if (!line1.empty()) ui.drawText(fit(ui, line1, room, 1), tx, ry + 28.0f, theme.textDim, 1);
        if (!line2.empty()) ui.drawText(fit(ui, line2, room, 1), tx, ry + 44.0f, theme.textDim, 1);
        if (mx >= x && mx < right && my >= ry && my < ry + rowH - 4.0f) { hoverItem = id; hoverCount = count; }
    }
    // The hovered row's card, beside the pointer (call last, over everything)
    void card(UIRenderer& ui, double mx, double my) const {
        if (hoverItem) itemcard::draw(ui, hoverItem, (float)mx, (float)my, hoverCount);
    }

    static std::string fit(UIRenderer& ui, std::string s, float w, int scale) {
        if (w <= 0.0f) return std::string();
        if ((float)ui.textWidth(s, scale) <= w) return s;
        while (!s.empty() && (float)ui.textWidth(s + "..", scale) > w) s.pop_back();
        return s + "..";
    }
};
