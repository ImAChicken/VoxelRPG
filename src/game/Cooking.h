#pragma once
#include "Inventory.h"
#include "ItemRegistry.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <iostream>
#include <map>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Cooking: recipes made at a station (data/registry/recipes.toml)
// ══════════════════════════════════════════════════════════
// The cooking pot (structures.toml cooking_pot, by a fire; its menu
// ui/CookScreen.h) makes meals from what you carry: broth from any fish,
// vegetable or seaweed, the stews from broth and more. A recipe's input
// is an item, or "any" of some kinds (items.toml cook_as: fish,
// vegetable, seaweed); for "any" the cheapest you carry goes in first, so
// a rare fish isn't stewed while a sardine will do. An item with
// leaves = "…" (a drink) gives that back (its can). No timing, nothing
// burns: like roasting (game/Roasting.h). (Claude, 2026-12-03; Eddie:
// "the most basic thing to create would probably be broth")
namespace cooking {

struct Input {
    uint16_t item = 0;                   // this item, or …
    std::vector<std::string> any;        // … any item whose cook_as is one of these
    int count = 1;
    bool takes(const ItemDef& d) const {
        if (item) return d.id == item;
        for (const std::string& a : any) if (d.hasTag(a)) return true;     // (items.toml tags: "small_fish" …)
        return !d.cookAs.empty() && std::find(any.begin(), any.end(), d.cookAs) != any.end();
    }
    // "2 any fish", "Broth", "any fish, vegetable or seaweed"
    std::string label() const {
        std::string s = count > 1 ? std::to_string(count) + " " : std::string();
        if (item) return s + gItems.get(item).displayName;
        s += "any ";
        for (size_t i = 0; i < any.size(); i++) {
            std::string a = any[i];
            std::replace(a.begin(), a.end(), '_', ' ');                   // ("small_fish": "small fish")
            s += (i ? (i + 1 == any.size() ? " or " : ", ") : "") + a;
        }
        return s;
    }
};

struct Recipe {
    std::string id, station;
    uint16_t makes = 0;
    int count = 1;
    std::vector<Input> takes;
};

struct Recipes {
    std::vector<Recipe> all;
    bool load(const std::string& path = "data/registry/recipes.toml") {
        all.clear();
        try {
            toml::table t = toml::parse_file(path);
            if (auto* arr = t["recipe"].as_array())
                for (auto& e : *arr) {
                    auto* r = e.as_table();
                    if (!r) continue;
                    Recipe rc;
                    rc.id = (*r)["id"].value_or(std::string());
                    rc.station = (*r)["station"].value_or(std::string("pot"));
                    rc.makes = gItems.find((*r)["makes"].value_or(std::string()));
                    rc.count = std::max(1, (int)(*r)["count"].value_or((int64_t)1));
                    if (!rc.makes) { std::cerr << path << ": recipe " << rc.id << " makes no known item\n"; continue; }
                    bool ok = true;
                    if (auto* ta = (*r)["takes"].as_array())
                        for (auto& x : *ta) {
                            auto* it = x.as_table();
                            if (!it) continue;
                            Input in;
                            in.count = std::max(1, (int)(*it)["count"].value_or((int64_t)1));
                            if (auto nm = (*it)["item"].value<std::string>()) {
                                in.item = gItems.find(*nm);
                                if (!in.item) { std::cerr << path << ": recipe " << rc.id << ": no item " << *nm << "\n"; ok = false; }
                            } else if (auto* an = (*it)["any"].as_array()) {
                                for (auto& k : *an) if (auto v = k.value<std::string>()) in.any.push_back(*v);
                            }
                            if (!in.item && in.any.empty()) ok = false;
                            rc.takes.push_back(in);
                        }
                    if (ok && !rc.takes.empty()) all.push_back(rc);
                }
            return true;
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
    }
    const Recipe* find(const std::string& id) const {
        for (const Recipe& r : all) if (r.id == id) return &r;
        return nullptr;
    }
    std::vector<const Recipe*> at(const std::string& station) const {
        std::vector<const Recipe*> out;
        for (const Recipe& r : all) if (r.station == station) out.push_back(&r);
        return out;
    }
};
inline Recipes gRecipes;

// What one go of the recipe would take from the inventory (item, count):
// named items first, then each "any" from the cheapest up, never counting
// one thing twice. False (and what's short in 'missing') if it can't
inline bool plan(const Inventory& inv, const Recipe& r, std::vector<std::pair<uint16_t, int>>& take, std::string* missing = nullptr) {
    take.clear();
    std::map<uint16_t, int> used;
    auto left = [&](uint16_t id) { return inv.countFree(id) - used[id]; };
    bool ok = true;
    std::vector<const Input*> order;
    for (const Input& in : r.takes) if (in.item) order.push_back(&in);
    for (const Input& in : r.takes) if (!in.item) order.push_back(&in);
    for (const Input* in : order) {
        int need = in->count;
        if (in->item) {
            const int n = std::min(need, std::max(0, left(in->item)));
            if (n > 0) { used[in->item] += n; need -= n; }
        } else {
            std::vector<const ItemDef*> cands;
            for (const ItemDef& d : gItems.all()) if (d.id && in->takes(d) && left(d.id) > 0) cands.push_back(&d);
            std::sort(cands.begin(), cands.end(), [](const ItemDef* a, const ItemDef* b) { return a->value != b->value ? a->value < b->value : a->id < b->id; });
            for (const ItemDef* d : cands) {
                if (need <= 0) break;
                const int n = std::min(need, left(d->id));
                used[d->id] += n; need -= n;
            }
        }
        if (need > 0) {
            if (missing && ok) *missing = "needs " + in->label();
            ok = false;
        }
    }
    if (!ok) { take.clear(); return false; }
    for (auto& [id, n] : used) if (n > 0) take.push_back({ id, n });
    return true;
}

// How many times it could be made from what's carried now (up to 'most')
inline int howMany(const Inventory& inv, const Recipe& r, int most = 99) {
    Inventory copy = inv;
    int n = 0;
    std::vector<std::pair<uint16_t, int>> take;
    while (n < most && plan(copy, r, take)) {
        for (auto& [id, c] : take) copy.take(id, c);
        n++;
    }
    return n;
}

// Make it up to n times (fewer if what's carried runs out or the pack
// fills): how many were made. 'note' gets a line to show
inline int cook(Inventory& inv, const Recipe& r, int n, std::string* note = nullptr) {
    int done = 0;
    std::string why;
    std::vector<std::pair<uint16_t, int>> take;
    for (; done < n; done++) {
        if (!plan(inv, r, take, &why)) break;
        for (auto& [id, c] : take) inv.take(id, c);
        if (inv.add(r.makes, r.count) > 0) {                  // no room: put it all back
            inv.take(r.makes, r.count);
            for (auto& [id, c] : take) inv.add(id, c);
            why = "no room in your pack";
            break;
        }
        for (auto& [id, c] : take) {                           // a drink gives back its can
            const ItemDef& d = gItems.get(id);
            if (d.leaves.empty()) continue;
            if (uint16_t l = gItems.find(d.leaves)) inv.add(l, c);
        }
    }
    if (note) *note = done > 0 ? "made " + std::to_string(done * r.count) + " " + gItems.get(r.makes).displayName : why;
    return done;
}

} // namespace cooking
