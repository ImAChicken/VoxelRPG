#pragma once
#include "UIRenderer.h"
#include "ItemIcon.h"
#include "../game/CombatKit.h"
#include "../game/ItemInfo.h"
#include "../game/Rarity.h"
#include "../render/ResourcePack.h"
#include <algorithm>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// The item card: what an item is, shown on hover in every menu
// ══════════════════════════════════════════════════════════
// Its icon and name, what kind of thing it is and where it goes
// (CombatKit::itemKind), its description (items.toml), and the numbers
// that matter for its kind (game/ItemInfo.h: a meal's stats, a drink's
// restore, a weapon's damage, the price …). Drawn last, beside the
// pointer, kept on screen. (Claude, 2026-12-04)
namespace itemcard {

// Words to lines no wider than w (scale s)
inline std::vector<std::string> wrap(UIRenderer& ui, const std::string& text, float w, int s) {
    std::vector<std::string> out;
    std::string line, word;
    auto flush = [&]() {
        if (word.empty()) return;
        const std::string tryLine = line.empty() ? word : line + " " + word;
        if (!line.empty() && (float)ui.textWidth(tryLine, s) > w) { out.push_back(line); line = word; }
        else line = tryLine;
        word.clear();
    };
    for (char c : text) { if (c == ' ') flush(); else word += c; }
    flush();
    if (!line.empty()) out.push_back(line);
    return out;
}

struct Box { float x = 0, y = 0, w = 0, h = 0; };

// The card for item 'id' beside the point (px, py); count > 1 shows "x n".
// extra: room left at its foot (for buttons). Returns where it was drawn.
inline Box draw(UIRenderer& ui, uint16_t id, float px, float py, int count = 0, float extra = 0.0f) {
    const ItemDef& d = gItems.get(id);
    if (!d.valid()) return {};
    const auto& theme = gResourcePacks.getTheme();
    const float W = 420.0f, pad = 12.0f, icon = 48.0f;
    const float textW = W - pad * 2 - 28.0f;           // (some slack: the small font runs a little wide)
    std::string name = d.displayName + (count > 1 ? "  x" + std::to_string(count) : std::string());
    const std::string kind = CombatKit::itemKind(id);
    std::vector<std::string> desc = d.description.empty() ? std::vector<std::string>{} : wrap(ui, d.description, textW, 1);
    std::vector<std::string> facts;
    for (const std::string& f : iteminfo::facts(d)) for (const std::string& l : wrap(ui, f, textW, 1)) facts.push_back(l);
    const float lh = (float)ui.textHeight(1) + 5.0f;
    float H = pad + icon + 6.0f + desc.size() * lh + (desc.empty() ? 0.0f : 8.0f) + facts.size() * lh + pad + extra;
    const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
    float x = px + 20.0f, y = py + 20.0f;
    if (x + W > sw - 8.0f) x = px - W - 20.0f;          // (on the left of the pointer near the right edge)
    if (y + H > sh - 8.0f) y = sh - 8.0f - H;
    x = std::max(8.0f, x); y = std::max(8.0f, y);
    static const float BG[4] = { 14, 14, 20, 245 };
    ui.drawRect(x, y, W, H, BG);
    ui.drawBorder(x, y, W, H, theme.accent, 1.0f);
    drawItemIcon(ui, d, x + pad, y + pad, icon);
    ui.drawText(name, x + pad + icon + 10.0f, y + pad + 2.0f, theme.textHover, 2);
    if (const int rk = drops::rarityOf(id); rk > 0) {                 // how rare, in its colour (drops.toml [[rarity]])
        const drops::Rarity& R = drops::gDropKinds.rarity(rk);
        const float col[4] = { R.color.x * 255.0f, R.color.y * 255.0f, R.color.z * 255.0f, 255.0f };
        const float rx = x + pad + icon + 10.0f + (float)ui.textWidth(name, 2) + 12.0f;
        if (rx + (float)ui.textWidth(R.name, 1) < x + W - pad) ui.drawText(R.name, rx, y + pad + 8.0f, col, 1);
    }
    if (!kind.empty()) {
        std::vector<std::string> k = wrap(ui, kind, W - pad * 2 - icon - 10.0f, 1);
        for (size_t i = 0; i < k.size() && i < 2; i++) ui.drawText(k[i], x + pad + icon + 10.0f, y + pad + 26.0f + i * lh, theme.accent, 1);
    }
    float ty = y + pad + icon + 6.0f;
    for (const std::string& l : desc) { ui.drawText(l, x + pad, ty, theme.text, 1); ty += lh; }
    if (!desc.empty()) ty += 8.0f;
    for (const std::string& l : facts) { ui.drawText(l, x + pad, ty, theme.textDim, 1); ty += lh; }
    return { x, y, W, H };
}

} // namespace itemcard
