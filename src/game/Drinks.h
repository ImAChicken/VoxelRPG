#pragma once
#include "Inventory.h"
#include "ItemRegistry.h"
#include "../entity/Human.h"
#include <algorithm>

// ══════════════════════════════════════════════════════════
// Drinks: recovering mid-fight (Eddie, 2026-12-03)
// ══════════════════════════════════════════════════════════
// "Like Elden Ring, we should be able to drink one in combat to
// recover": Beer gives back all your stamina, Soda half your health,
// an Energy Drink half of each (items.toml drink = { health, stamina },
// shares of the max). A drink is used with its cast (movesets.toml
// "drink"): from a combat X / Y / B slot, a quick option, or the hotbar
// (right click). It takes effect at the gulp, as the attack's active
// window opens (Simulation::castEffects); a hit before then ends the
// drink and it's kept. Six to a slot (max_stack 6, a six-pack); each one
// leaves an Empty Can (leaves = "empty_can"), which sells back and can be
// thrown (cast "throw_can": Simulation, a projectile that lands as a
// pickup). A drink isn't a meal: no food slot, nothing over time.
namespace drinks {

// The gulp: give back its shares of max health and stamina, use one, and
// put what it leaves in the pack. 'spilled' gets the item that didn't fit
// (the caller drops it on the ground). False if it isn't a drink or none
// is carried
inline bool gulp(Human& h, Inventory& inv, uint16_t item, uint16_t* spilled = nullptr) {
    const ItemDef& d = gItems.get(item);
    if (spilled) *spilled = 0;
    if (!d.drink() || h.dead() || inv.count(item) < 1) return false;
    if (!inv.take(item, 1)) return false;
    h.health = std::min(h.maxHealth, h.health + d.drinkHealth * h.maxHealth);
    h.stamina = std::min(h.maxStamina, std::max(h.stamina, 0.0f) + d.drinkStamina * h.maxStamina);
    h.mana = std::min(h.maxMana, std::max(h.mana, 0.0f) + d.drinkMana * h.maxMana);
    if (!d.leaves.empty())
        if (uint16_t l = gItems.find(d.leaves))
            if (inv.add(l, 1) > 0 && spilled) *spilled = l;
    return true;
}

} // namespace drinks
