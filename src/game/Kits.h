#pragma once
#include "Inventory.h"
#include "ItemRegistry.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <iostream>
#include <map>
#include <string>
#include <utility>
#include <vector>

// ══════════════════════════════════════════════════════════
// Kits — what a new player starts with (data/registry/kits.toml)
// ══════════════════════════════════════════════════════════
// One list for the player's own inventory and one for the Test
// Play dev inventory. The game, the server (unless its
// server.toml lists its own) and tests all hand out the same
// kit, so changing what players spawn with is one file.
//
// Named kits (2026-12-20, Eddie: "We need a starter kit. All world types should
// use a starter kit from now on, but we should be able to change kit by world
// type"): every table in kits.toml with `items` (and/or `include`) is a kit;
// [world] names the kit of each world type (its key: worldTypeKey), `default`
// the rest. A kit's `include` takes the `kit` command's lists (packOf: food,
// drinks, potions, combat, weapons). A character is given its kit once, when
// it's made (game/Characters.h).
struct KitEntry {
    std::string item;
    int count = 1;
};

class Kits {
public:
    std::vector<KitEntry> player, dev;
    // a Starter Island world's (worldgen/StarterGenerator.h): the player's
    // own kit there, in place of 'player' (empty: 'player')
    std::vector<KitEntry> starter;
    std::map<std::string, std::vector<KitEntry>> named;   // every kit by name (starter, player, dev among them)
    std::map<std::string, std::string> byWorld;           // [world]: world type key -> kit name
    std::string fallback = "starter";                     // [world] default
    const std::vector<KitEntry>& playerFor(bool starterWorld) const { return starterWorld && !starter.empty() ? starter : player; }

    // The kit a world type gives a new character (its key: worldTypeKey): [world]'s, else its default
    std::string nameFor(const std::string& typeKey) const {
        auto it = byWorld.find(typeKey);
        return it != byWorld.end() ? it->second : fallback;
    }
    const std::vector<KitEntry>& kit(const std::string& name) const {
        static const std::vector<KitEntry> none;
        auto it = named.find(name);
        return it != named.end() ? it->second : (name == "player" ? player : none);
    }
    const std::vector<KitEntry>& forWorld(const std::string& typeKey) const {
        const auto& k = kit(nameFor(typeKey));
        return k.empty() ? starter : k;
    }

    bool load(const char* path) {
        player.clear(); dev.clear(); starter.clear(); named.clear(); byWorld.clear(); fallback = "starter";
        try {
            auto t = toml::parse_file(path);
            for (auto& [k, v] : t) {
                const toml::table* kt = v.as_table();
                if (!kt || std::string(k.str()) == "world") continue;
                std::vector<KitEntry>& out = named[std::string(k.str())];
                read((*kt)["items"].as_array(), out);
                if (const toml::array* inc = (*kt)["include"].as_array())
                    for (auto& n : *inc) if (auto s = n.value<std::string>()) {
                        const int count = (int)(*kt)["include_count"].value_or((int64_t)0);
                        for (const ItemDef* d : packOf(*s))
                            out.push_back({ d->name, count > 0 ? count : (*s == "weapons" ? 1 : 6) });
                    }
            }
            player = named["player"]; dev = named["dev"]; starter = named["starter"];
            if (const toml::table* w = t["world"].as_table())
                for (auto& [k, v] : *w) if (auto s = v.value<std::string>()) {
                    if (std::string(k.str()) == "default") fallback = *s;
                    else byWorld[std::string(k.str())] = *s;
                }
            for (const auto& [w, n] : byWorld)
                if (!named.count(n)) std::cerr << path << ": [world] " << w << " names no kit " << n << "\n";
            return true;
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
    }

    // The `kit` command's lists (game/Commands.cpp), by word: "weapons" (one of everything that
    // fights, axes and such included), "food" (the best meals, as many as the food slots), "drinks",
    // "potions" (= drinks), "combat" (food and drinks). Empty for any other word
    static std::vector<const ItemDef*> packOf(const std::string& word, int foodSlots = 4) {
        std::vector<const ItemDef*> pack;
        if (word == "weapons") {
            for (const auto& d : gItems.all())
                if (d.valid() && d.canFight() && (d.is(IC_WEAPON) || d.is(IC_TOOL))) pack.push_back(&d);
            return pack;
        }
        if (word == "food" || word == "combat") {
            for (const auto& d : gItems.all())
                if (d.valid() && d.meal()) pack.push_back(&d);
            std::sort(pack.begin(), pack.end(), [](const ItemDef* x, const ItemDef* y) {
                float aStat = x->foodHealth + x->foodStamina, bStat = y->foodHealth + y->foodStamina;
                if (aStat != bStat) return aStat > bStat;
                if (x->foodRegen != y->foodRegen) return x->foodRegen > y->foodRegen;
                if (x->foodDuration != y->foodDuration) return x->foodDuration > y->foodDuration;
                return x->id < y->id;
            });
            if ((int)pack.size() > foodSlots) pack.resize((size_t)foodSlots);
        }
        if (word == "drinks" || word == "potions" || word == "combat")
            for (const auto& d : gItems.all())
                if (d.valid() && d.drink()) pack.push_back(&d);
        return pack;
    }

    // Names only (server.toml's starter_kit is a list of names)
    std::vector<std::string> playerNames() const {
        std::vector<std::string> out;
        for (const KitEntry& e : player) out.push_back(e.item);
        return out;
    }

    // Into an inventory: the hotbar in order, then the pack.
    // equip: weapons into the first weapon slot, armour worn.
    static void give(Inventory& inv, const std::vector<KitEntry>& kit, bool equip) {
        for (const KitEntry& e : kit) {
            uint16_t id = gItems.find(e.item);
            if (!id) { std::cerr << "kits.toml: no item " << e.item << "\n"; continue; }
            inv.add(id, e.count);
            if (!equip) continue;
            const ItemDef& d = gItems.get(id);
            int slot = inv.find(id);
            if (slot < 0) continue;
            // the first weapon is loadout 1's primary, the second loadout 2's
            if (d.canFight() && d.tool == ToolKind::None && inv.equip[(int)EquipSlot::Weapon1] < 0)
                inv.equipFrom(slot, EquipSlot::Weapon1);
            else if (d.canFight() && d.tool == ToolKind::None && inv.equip[(int)EquipSlot::Weapon2] < 0)
                inv.equipFrom(slot, EquipSlot::Weapon2);
            else if (d.worn >= 0) inv.equipFrom(slot, equipForWorn((WornSlot)d.worn));
        }
    }

private:
    static void read(const toml::array* a, std::vector<KitEntry>& out) {
        if (!a) return;
        for (auto& n : *a) {
            if (auto s = n.value<std::string>()) out.push_back({ *s, 1 });
            else if (auto* t = n.as_table())
                out.push_back({ (*t)["item"].value_or(std::string()), (int)(*t)["count"].value_or((int64_t)1) });
        }
    }
};

inline Kits gKits;
