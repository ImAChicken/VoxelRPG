#pragma once
#include "Fishing.h"
#include "Inventory.h"
#include "ItemRegistry.h"
#include <cstdint>
#include <map>
#include <sstream>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Coins, selling and the bank (ROADMAP "The main loop")
// ══════════════════════════════════════════════════════════
// Prices are items.toml's 'value' (a fixed price for now; dynamic
// prices later). Coins are an item ("coin"). Sold at a fish market
// (ui/MarketScreen.h); kept in a bank (Bank: one per player, kept with
// the player, opened at any bank chest: ui/BankScreen.h).
namespace market {

inline uint16_t coinId() { return gItems.find("coin"); }

// Is this part of a catch (fish, junk from the line, roasted fish):
// what "sell / bank all of the catch" means
inline bool isCatch(uint16_t id) {
    const ItemDef& d = gItems.get(id);
    if (!d.roastsTo.empty() && d.cookAs == "fish") return true;      // (a raw fish; not wolf meat)
    for (const fishing::Catch& c : fishing::gFish.all)
        if (!c.chest && (c.item == d.name || "roasted_" + c.item == d.name)) return true;
    return false;
}

// What a fish market buys: the catch and treasure, not your tools,
// spellbooks or dev items (so a starting spellbook can't be sold off by
// mistake; a general trader can take those later)
inline bool fishMarketBuys(const ItemDef& d) {
    return d.id && d.value > 0 && d.id != coinId() && !(d.categories & (IC_TOOL | IC_SPELLBOOK | IC_DEV));
}
// What in an inventory can be sold here (worth something, bought here,
// not equipped), in item order
inline std::vector<uint16_t> sellable(const Inventory& inv) {
    std::vector<uint16_t> out;
    for (const ItemDef& d : gItems.all())
        if (fishMarketBuys(d) && inv.countFree(d.id) > 0) out.push_back(d.id);
    return out;
}

// Sell up to n of one item: coins into the inventory. How many were sold
// (fewer if the coins don't fit). 'note' gets a line to show
inline int sell(Inventory& inv, uint16_t id, int n, std::string* note = nullptr) {
    const uint16_t coin = coinId();
    const int price = gItems.get(id).value;
    if (!coin || !fishMarketBuys(gItems.get(id))) return 0;
    n = std::min(n, inv.countFree(id));
    int done = 0;
    for (; done < n; done++) {
        if (!inv.take(id, 1)) break;
        const int left = inv.add(coin, price);
        if (left > 0) { inv.take(coin, price - left); inv.add(id, 1); if (note) *note = "no room for the coins"; break; }
    }
    if (done > 0 && note) *note = "sold " + std::to_string(done) + " " + gItems.get(id).displayName + " for " + std::to_string(done * price) + " coins";
    return done;
}

// ── The bank ──────────────────────────────────────────────
// No limit (Eddie, 2026-11-30): each kind of item is one entry with a
// count (64-bit). Coins are banked like anything else
struct Bank {
    std::map<uint16_t, int64_t> items;

    int64_t count(uint16_t id) const { auto it = items.find(id); return it == items.end() ? 0 : it->second; }
    // From the inventory into the bank: up to n (not what's equipped)
    int64_t deposit(Inventory& inv, uint16_t id, int64_t n) {
        n = std::min<int64_t>(n, inv.countFree(id));
        if (n <= 0 || !inv.take(id, (int)n)) return 0;
        items[id] += n;
        return n;
    }
    // From the bank into the inventory: up to n, as much as fits
    int64_t withdraw(Inventory& inv, uint16_t id, int64_t n) {
        n = std::min<int64_t>(n, count(id));
        if (n <= 0) return 0;
        const int want = (int)std::min<int64_t>(n, 1 << 20);
        const int left = inv.add(id, want);
        const int64_t got = want - left;
        if (got <= 0) return 0;
        if ((items[id] -= got) <= 0) items.erase(id);
        return got;
    }
    // The player file: "bank=<item> <count>" a line
    void write(std::ostream& out) const {
        for (const auto& [id, n] : items) if (n > 0 && id) out << "bank=" << gItems.get(id).name << " " << n << "\n";
    }
    bool read(const std::string& key, const std::string& value) {
        if (key != "bank") return false;
        std::istringstream ls(value);
        std::string name; long long n = 0;
        if (ls >> name >> n && n > 0) if (const uint16_t id = gItems.find(name)) items[id] += n;
        return true;
    }
};

} // namespace market
