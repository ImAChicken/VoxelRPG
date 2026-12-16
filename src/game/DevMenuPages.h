#pragma once
// The dev menu's item pages (ui/DevMenuScreen.h draws them): a title and which items it shows. Every item is on at
// least one: "Other" has whatever no other page shows, so a new kind of item can't go missing from the menu
// (tests/dev_menu_test.cpp checks it). No GL here, so the test can use it.
#include "ItemRegistry.h"
#include "Fishing.h"
#include <functional>
#include <string>
#include <vector>

namespace devmenu {

struct ItemPage { std::string title; std::function<bool(const ItemDef&)> pick; };

inline const std::vector<ItemPage>& itemPages() {
    static const std::vector<ItemPage> P = [] {
        auto cat = [](uint32_t c, uint32_t except = 0) {
            return [c, except](const ItemDef& d) { return d.is(c) && !(except && d.is(except)); };
        };
        std::vector<ItemPage> v = {
            { "Blocks",           cat(IC_BLOCK, IC_DETAILED) },
            { "Detailed Blocks",  cat(IC_DETAILED) },        // (game/DetailedBlocks.h: hi-res pictures with depth; Eddie, 2026-12-11)
            { "Player Tools",     cat(IC_TOOL) },
            { "Weapons",          cat(IC_WEAPON) },
            { "Gear",             cat(IC_WORN) },
            { "Dev Tools",        cat(IC_DEV) },
            { "Decorations",      cat(IC_DECOR) },
            { "Spellbooks",       cat(IC_SPELLBOOK) },
            { "Shields & Charms", cat(IC_SHIELD | IC_CHARM) },
            { "Food & Drink",     [](const ItemDef& d) { return d.food() || d.drink(); } },
            { "Fishing",          [](const ItemDef& d) {     // what the water gives (fish.toml), bait and lures
                  if (d.isBait || d.lure() || d.cookAs == "fish") return true;
                  for (const fishing::Catch& c : fishing::gFish.all) if (c.item == d.name) return true;
                  return false; } },
        };
        auto others = v;   // (a copy: "Other" is what none of these takes)
        v.push_back({ "Other", [others](const ItemDef& d) {   // seeds, crops, materials, coins …
            for (const ItemPage& p : others) if (p.pick(d)) return false;
            return true; } });
        return v;
    }();
    return P;
}

// a page's items, in id order
inline std::vector<uint16_t> itemsOn(const ItemPage& p) {
    std::vector<uint16_t> ids;
    for (const ItemDef& d : gItems.all()) if (d.valid() && p.pick(d)) ids.push_back(d.id);
    return ids;
}

} // namespace devmenu
