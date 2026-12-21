#pragma once
// ══════════════════════════════════════════════════════════
// How rare an item is (Claude, 2026-12-20; Eddie: "a glow colour by how rare an item is")
// ══════════════════════════════════════════════════════════
// The tiers and their colours are drops.toml [[rarity]] (game/DropKinds.h: common,
// uncommon, rare, epic, legendary). An item's own is items.toml `rarity`; a fish
// without one takes its fish.toml rarity; anything else is common. Used by the
// dropped items' glow (main.cpp) and the item card (ui/ItemCard.h). No GL.
#include "DropKinds.h"
#include "Fishing.h"
#include "ItemRegistry.h"

namespace drops {

// Its tier, an index into gDropKinds.rarity()
inline int rarityOf(uint16_t item) {
    const ItemDef& d = gItems.get(item);
    if (!d.valid()) return 0;
    if (!d.rarity.empty()) return gDropKinds.rarityIndex(d.rarity);
    for (const fishing::Catch& c : fishing::gFish.all)
        if (c.item == d.name && !c.junk && !c.chest) return gDropKinds.rarityIndex(c.rarity);
    return 0;
}

} // namespace drops
