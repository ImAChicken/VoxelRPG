#pragma once
#include "CombatKit.h"
#include "Inventory.h"
#include "Market.h"
#include <cstdlib>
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
//
// Where each goes (Claude, 2026-12-21; Eddie: "Mp3 should be in item slot 1. Fishing rod in 3, the rest in the
// inventory not hotbar", the ATV spell "bound to dpad down in the quick slot"): an entry's `slot` is a hotbar key
// (1-10, as the hotbar numbers them), `pack = true` keeps it out of the hotbar, `quick` binds it to a quick option
// (dpad_left, dpad_up, dpad_right, dpad_down, x, y, b, a, or 1-8); a kit's `rest = "pack"` sends every entry
// without a slot to the pack. The `kit give` command hands one out, optionally over what's equipped, or after
// banking everything carried (game/Commands.cpp).
struct KitEntry {
    std::string item;
    int count = 1;
    int slot = -1;              // the inventory slot (hotbar key - 1); -1 the first free
    bool pack = false;          // into the pack, past the hotbar
    int quick = -1;             // CombatKit::quick index; -1 none
};

class Kits {
public:
    std::vector<KitEntry> player, dev;
    // a Starter Island world's (worldgen/StarterGenerator.h): the player's
    // own kit there, in place of 'player' (empty: 'player')
    std::vector<KitEntry> starter;
    std::map<std::string, std::vector<KitEntry>> named;   // every kit by name (starter, player, dev among them)
    std::map<std::string, std::string> byWorld;           // [world]: world type key -> kit name
    std::map<std::string, bool> restInPack;               // a kit's `rest = "pack"`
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
        player.clear(); dev.clear(); starter.clear(); named.clear(); byWorld.clear(); restInPack.clear(); fallback = "starter";
        try {
            auto t = toml::parse_file(path);
            for (auto& [k, v] : t) {
                const toml::table* kt = v.as_table();
                if (!kt || std::string(k.str()) == "world") continue;
                std::vector<KitEntry>& out = named[std::string(k.str())];
                read((*kt)["items"].as_array(), out);
                if ((*kt)["rest"].value_or(std::string()) == "pack") {
                    restInPack[std::string(k.str())] = true;
                    for (KitEntry& e : out) if (e.slot < 0) e.pack = true;
                }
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

    // Into an inventory: each to its slot, the pack, or the first free (the hotbar, then the pack).
    // equip: weapons into the first free weapon slot, armour worn. combat: the quick options the
    // kit binds. over: the kit's weapons and armour in place of what's equipped, its quick options
    // over what's bound there (else only empty ones are filled)
    static void give(Inventory& inv, const std::vector<KitEntry>& kit, bool equip, CombatKit* combat = nullptr, bool over = false) {
        if (equip && over) {
            inv.unequip(EquipSlot::Weapon1); inv.unequip(EquipSlot::Weapon2);
            for (int w = 0; w < WORN_SLOTS; w++) {
                bool kitWears = false;
                for (const KitEntry& e : kit) if (const uint16_t id = gItems.find(e.item)) kitWears = kitWears || gItems.get(id).worn == w;
                if (kitWears) inv.unequip(equipForWorn((WornSlot)w));
            }
        }
        for (const KitEntry& e : kit) {
            uint16_t id = gItems.find(e.item);
            if (!id) { std::cerr << "kits.toml: no item " << e.item << "\n"; continue; }
            int slot = place(inv, id, e, over);
            if (combat && e.quick >= 0 && e.quick < CombatKit::QUICK && (over || !combat->quick[(size_t)e.quick]))
                combat->quick[(size_t)e.quick] = id;
            if (!equip) continue;
            const ItemDef& d = gItems.get(id);
            if (slot < 0) slot = inv.find(id);
            if (slot < 0) continue;
            // the first weapon is loadout 1's primary, the second loadout 2's
            if (d.canFight() && d.tool == ToolKind::None && inv.equip[(int)EquipSlot::Weapon1] < 0)
                inv.equipFrom(slot, EquipSlot::Weapon1);
            else if (d.canFight() && d.tool == ToolKind::None && inv.equip[(int)EquipSlot::Weapon2] < 0)
                inv.equipFrom(slot, EquipSlot::Weapon2);
            else if (d.worn >= 0) inv.equipFrom(slot, equipForWorn((WornSlot)d.worn));
        }
    }

    // Everything carried into the bank, equipped or not (`kit give ... bank`): what was carried, as "3 Beer, ..."
    static std::string bankAll(Inventory& inv, market::Bank& bank, CombatKit* combat = nullptr) {
        for (int e = 0; e < EQUIP_SLOTS; e++) inv.unequip((EquipSlot)e);
        std::string moved;
        for (ItemStack& s : inv.slots) {
            if (s.empty()) continue;
            moved += (moved.empty() ? "" : ", ") + std::to_string(s.count) + " " + gItems.get(s.itemID).displayName;
            bank.items[s.itemID] += s.count;
            s = ItemStack();
        }
        if (combat) *combat = CombatKit();
        return moved;
    }

    // A quick option by name (kits.toml `quick`): its index, -1 none
    static int quickOf(const std::string& q) {
        static const char* NAMES[CombatKit::QUICK] = { "dpad_left", "dpad_up", "dpad_right", "dpad_down", "x", "y", "b", "a" };
        for (int i = 0; i < CombatKit::QUICK; i++) if (q == NAMES[i]) return i;
        const int n = std::atoi(q.c_str());
        return n >= 1 && n <= CombatKit::QUICK ? n - 1 : -1;
    }

private:
    // A free pack slot (past the hotbar), else any free one: -1 none
    static int freePackSlot(const Inventory& inv) {
        for (int i = Inventory::HOTBAR; i < inv.capacity; i++) if (inv.slots[i].empty()) return i;
        for (int i = Inventory::FIRST_MAIN; i < Inventory::HOTBAR; i++) if (inv.slots[i].empty()) return i;
        return -1;
    }

    // One entry into the inventory: its slot, else the pack (pack), else the first free. Its slot, or -1.
    // Its slot taken (Eddie, 2026-12-21): over (`kit give ... equip`) moves what's there to the pack, so the
    // kit's item gets it; otherwise what's there stays and the kit's goes in the pack
    static int place(Inventory& inv, uint16_t id, const KitEntry& e, bool over = false) {
        const int cap = std::max<int>(1, gItems.get(id).maxStack);
        if (e.slot >= 0 && e.slot < Inventory::SLOTS && !inv.slots[e.slot].empty() && over) {
            const int to = freePackSlot(inv);
            if (to >= 0) {
                inv.slots[to] = inv.slots[e.slot];
                inv.slots[e.slot] = ItemStack();
                for (int& q : inv.equip) if (q == e.slot) q = to;     // (an equipped item keeps its link)
            }
        }
        if (e.slot >= 0 && e.slot < Inventory::SLOTS && inv.slots[e.slot].empty()) {
            const int n = std::min(cap, e.count);
            inv.slots[e.slot] = { id, (uint16_t)n };
            if (e.count > n) inv.add(id, e.count - n);
            return e.slot;
        }
        if (e.pack || e.slot >= 0) {
            int left = e.count, first = -1;
            for (int i = Inventory::HOTBAR; i < inv.capacity && left > 0; i++)
                if (inv.slots[i].empty()) {
                    const int n = std::min(cap, left);
                    inv.slots[i] = { id, (uint16_t)n };
                    left -= n;
                    if (first < 0) first = i;
                }
            if (left > 0) inv.add(id, left);
            return first;
        }
        inv.add(id, e.count);
        return -1;
    }

    static void read(const toml::array* a, std::vector<KitEntry>& out) {
        if (!a) return;
        for (auto& n : *a) {
            if (auto s = n.value<std::string>()) out.push_back({ *s, 1 });
            else if (auto* t = n.as_table()) {
                KitEntry e;
                e.item = (*t)["item"].value_or(std::string());
                e.count = (int)(*t)["count"].value_or((int64_t)1);
                const int key = (int)(*t)["slot"].value_or((int64_t)0);
                if (key >= 1 && key <= Inventory::HOTBAR) e.slot = key - 1;
                else if (key) std::cerr << "kits.toml: " << e.item << ": slot is a hotbar key, 1-" << Inventory::HOTBAR << "\n";
                e.pack = (*t)["pack"].value_or(false);
                if (auto q = (*t)["quick"].value<std::string>()) e.quick = quickOf(*q);
                else if (auto qi = (*t)["quick"].value<int64_t>()) e.quick = quickOf(std::to_string(*qi));
                if ((*t)["quick"] && e.quick < 0) std::cerr << "kits.toml: " << e.item << ": no quick option by that name\n";
                out.push_back(e);
            }
        }
    }
};

inline Kits gKits;
