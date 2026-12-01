#pragma once
#include "Inventory.h"
#include "ItemRegistry.h"
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Roasting at a bonfire or campfire (ui/RoastScreen.h)
// ══════════════════════════════════════════════════════════
// An item with roasts_to (items.toml: the raw fish) becomes that item.
// The simplest food crafting there is: no timing, nothing burns.
namespace roasting {

// What an inventory holds that roasts (once each, in item order)
inline std::vector<uint16_t> roastable(const Inventory& inv) {
    std::vector<uint16_t> out;
    for (const ItemDef& d : gItems.all()) {
        if (!d.id || d.roastsTo.empty() || !gItems.find(d.roastsTo) || inv.count(d.id) <= 0) continue;
        out.push_back(d.id);
    }
    return out;
}

// Roast up to n of one item (fewer if the pack fills): how many were.
// 'note' gets a line to show
inline int roast(Inventory& inv, uint16_t id, int n, std::string* note = nullptr) {
    const uint16_t to = gItems.find(gItems.get(id).roastsTo);
    if (!to) return 0;
    int done = 0;
    for (; done < n && inv.count(id) > 0; done++) {
        if (!inv.take(id, 1)) break;
        if (inv.add(to, 1) > 0) { inv.add(id, 1); if (note) *note = "no room in your pack"; break; }
    }
    if (done > 0 && note) *note = "roasted " + std::to_string(done) + " " + gItems.get(to).displayName;
    return done;
}

} // namespace roasting
