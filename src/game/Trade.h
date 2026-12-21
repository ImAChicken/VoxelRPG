#pragma once
#include "Market.h"
#include "ItemRegistry.h"
#include "Inventory.h"
#include "Crops.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Traders: buying and selling for coins (data/registry/traders.toml)
// ══════════════════════════════════════════════════════════
// A trader has a stock it sells (never runs out, for now) and a rule
// for what it buys from you. Prices are fixed: an item's value
// (items.toml) times the trader's markup when you buy, times 'pays'
// when you sell; a stock entry can set its price outright. Coins are
// the coin item (game/Market.h), carried in the pack.
namespace trade {

struct Offer { uint16_t item = 0; int price = 0; };

struct Trader {
    std::string id, name;
    float markup = 1.5f, pays = 1.0f;
    std::vector<std::string> buys{ "catch" };   // what kinds it takes: kindOf's words, or "all"; empty: nothing
    std::vector<Offer> stock;

    // The kinds a trader can buy by (traders.toml buys): each shop takes its own trade's goods
    //   catch       what the fish market takes (nearly anything with a price: the first traders' rule)
    //   fish        fish, roasted fish and junk (market::isCatch)
    //   weapons     anything you fight with (not tools, spellbooks or shields)
    //   gear        worn gear and shields
    //   spellbooks  spellbooks
    //   food        meals and drinks (raw fish is catch)
    //   crops       seeds and what they grow
    //   tools       tools (rods, axes, picks, the grapple, cans)
    //   loot        what enemies drop that's none of these (pelts, bones, charms)
    static bool kindOf(const ItemDef& d, const std::string& k) {
        if (k == "catch") return market::fishMarketBuys(d);
        if (k == "fish") return market::isCatch(d.id);
        if (k == "spellbooks") return d.is(IC_SPELLBOOK);
        if (k == "gear") return d.is(IC_WORN) || d.is(IC_SHIELD);
        if (k == "weapons") return d.canFight() && !d.is(IC_SPELLBOOK) && !d.is(IC_SHIELD) && d.tool == ToolKind::None;
        if (k == "crops") return gCrops.bySeed(d.id) || std::any_of(gCrops.crops.begin(), gCrops.crops.end(), [&](const CropDef& c) { return c.produce == d.id; });
        if (k == "food") return (d.food() || d.drink()) && !market::isCatch(d.id);
        if (k == "tools") return d.is(IC_TOOL) || d.tool != ToolKind::None;
        if (k == "loot") {
            for (const char* o : { "fish", "spellbooks", "gear", "weapons", "crops", "food", "tools" }) if (kindOf(d, o)) return false;
            return !d.is(IC_BLOCK) && !d.is(IC_DECOR);
        }
        return false;
    }
    // Does it take this from you?
    bool takes(const ItemDef& d) const {
        if (!d.id || d.value <= 0 || d.id == market::coinId() || (d.categories & IC_DEV)) return false;
        for (const std::string& k : buys) if (k == "all" || kindOf(d, k)) return true;
        return false;
    }
    // What it pays you for one (at least 1 coin for anything it takes)
    int payFor(const ItemDef& d) const { return takes(d) ? std::max(1, (int)std::floor(d.value * pays)) : 0; }

    // What in an inventory it would take (not what's equipped), in item order
    std::vector<uint16_t> sellable(const Inventory& inv) const {
        std::vector<uint16_t> out;
        for (const ItemDef& d : gItems.all())
            if (takes(d) && inv.countFree(d.id) > 0) out.push_back(d.id);
        return out;
    }
};

// Buy up to n of a stock entry: as many as the coins cover and the pack
// holds. Returns how many; note says what happened
inline int buy(Inventory& inv, const Offer& o, int n, std::string* note = nullptr) {
    const uint16_t coin = market::coinId();
    if (!coin || !o.item || o.price < 0) return 0;
    const ItemDef& d = gItems.get(o.item);
    int done = 0;
    for (; done < n; done++) {
        if (inv.count(coin) < o.price) { if (note) *note = done ? "" : "not enough coins"; break; }
        if (o.price > 0 && !inv.take(coin, o.price)) break;
        if (inv.add(o.item, 1) > 0) {                        // no room: the coins back
            if (o.price > 0) inv.add(coin, o.price);
            if (note) *note = "no room in your pack";
            break;
        }
    }
    if (done > 0 && note) *note = "bought " + std::to_string(done) + " " + d.displayName + " for " + std::to_string(done * o.price) + " coins";
    return done;
}

// Sell up to n to a trader (not what's equipped). Returns how many
inline int sell(Inventory& inv, const Trader& t, uint16_t id, int n, std::string* note = nullptr) {
    const uint16_t coin = market::coinId();
    const ItemDef& d = gItems.get(id);
    const int price = t.payFor(d);
    if (!coin || price <= 0) return 0;
    n = std::min(n, inv.countFree(id));
    int done = 0;
    for (; done < n; done++) {
        if (!inv.take(id, 1)) break;
        const int left = inv.add(coin, price);
        if (left > 0) { inv.take(coin, price - left); inv.add(id, 1); if (note) *note = "no room for the coins"; break; }
    }
    if (done > 0 && note) *note = "sold " + std::to_string(done) + " " + d.displayName + " for " + std::to_string(done * price) + " coins";
    return done;
}

class Traders {
public:
    static constexpr const char* PATH = "data/registry/traders.toml";
    bool load(const char* path = PATH) {
        std::vector<Trader> out;
        try {
            toml::table t = toml::parse_file(path);
            if (auto* arr = t["trader"].as_array())
                for (auto& e : *arr) {
                    auto* tt = e.as_table(); if (!tt) continue;
                    Trader tr;
                    tr.id = (*tt)["id"].value_or(std::string());
                    tr.name = (*tt)["name"].value_or(tr.id);
                    tr.markup = (float)(*tt)["markup"].value_or(1.5);
                    tr.pays = (float)(*tt)["pays"].value_or(1.0);
                    // buys: one word or a list of them ("none" or []: nothing)
                    tr.buys.clear();
                    if (const toml::array* b = (*tt)["buys"].as_array()) { for (const auto& w : *b) if (auto s = w.value<std::string>()) tr.buys.push_back(*s); }
                    else tr.buys.push_back((*tt)["buys"].value_or(std::string("catch")));
                    tr.buys.erase(std::remove(tr.buys.begin(), tr.buys.end(), std::string("none")), tr.buys.end());
                    if (auto* st = (*tt)["stock"].as_array())
                        for (auto& s : *st) {
                            auto* so = s.as_table(); if (!so) continue;
                            const std::string item = (*so)["item"].value_or(std::string());
                            Offer o; o.item = gItems.find(item);
                            if (!o.item) { std::cerr << path << ": trader '" << tr.id << "': no item '" << item << "'\n"; continue; }
                            const ItemDef& d = gItems.get(o.item);
                            o.price = (int)(*so)["price"].value_or((int64_t)std::max(1, (int)std::lround(d.value * tr.markup)));
                            tr.stock.push_back(o);
                        }
                    if (!tr.id.empty()) out.push_back(tr);
                }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        list = out;
        std::cout << "Traders: " << list.size() << " from " << path << "\n";
        return true;
    }
    const Trader* find(const std::string& id) const {
        for (const Trader& t : list) if (t.id == id) return &t;
        return nullptr;
    }
    const std::vector<Trader>& all() const { return list; }
private:
    std::vector<Trader> list;
};
inline Traders gTraders;

} // namespace trade
