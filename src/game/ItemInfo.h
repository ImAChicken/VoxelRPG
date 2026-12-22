#pragma once
#include "ItemRegistry.h"
#include "../entity/BodyMass.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// What to say about an item (the hover card: ui/ItemCard.h)
// ══════════════════════════════════════════════════════════
// The numbers that matter for its kind, a short line each: a meal's
// health, stamina, regen and how long it lasts; a drink's restore; a
// weapon's damage and weight; armour's slot; a shield's guard; and for
// anything that sells, its price. GL-free (tests read it). (Claude,
// 2026-12-04; Eddie: "flesh out our items a bit")
namespace iteminfo {

inline std::string num(float v) {
    char b[32];
    if (std::fabs(v - std::round(v)) < 0.05f) std::snprintf(b, sizeof(b), "%d", (int)std::lround(v));
    else std::snprintf(b, sizeof(b), "%.1f", v);
    return b;
}
inline std::string share(float f) {
    if (f >= 0.99f) return "all";
    if (std::fabs(f - 0.5f) < 0.01f) return "half";
    return num(f * 100.0f) + "% of";
}
inline std::string minutes(float s) {
    if (s >= 90.0f) return num(std::round(s / 60.0f)) + " min";
    return num(s) + " s";
}

// The lines for one item (in order: what it does, then the price)
inline std::vector<std::string> facts(const ItemDef& d) {
    std::vector<std::string> out;
    if (!d.valid()) return out;
    if (d.meal())
        out.push_back("Meal (a food slot): +" + num(d.foodHealth) + " health, +" + num(d.foodStamina) + " stamina for " +
                      minutes(d.foodDuration) + ", " + num(d.foodRegen) + "/s regen for 15s" +
                      (d.foodStaminaRegen > 0.0f ? ", " + num(d.foodStaminaRegen) + "/s stamina all the while" : std::string()));
    else if (d.food()) {
        std::string s = "Snack:";
        if (d.foodHeal > 0.0f) s += " +" + num(d.foodHeal) + " health over " + num(d.foodTime) + " s";
        if (!d.foodBuff.empty()) s += (d.foodHeal > 0.0f ? ", " : " ") + d.foodBuff + " for " + minutes(d.foodBuffTime);
        out.push_back(s);
    }
    if (d.drink()) {
        std::string s = "Drink: ";
        std::vector<std::string> parts;
        if (d.drinkHealth > 0.0f) parts.push_back(share(d.drinkHealth) + " your health");
        if (d.drinkStamina > 0.0f) parts.push_back(share(d.drinkStamina) + " your stamina");
        if (d.drinkMana > 0.0f) parts.push_back(share(d.drinkMana) + " your mana");
        for (size_t i = 0; i < parts.size(); i++) s += (i == 0 ? "" : i + 1 == parts.size() ? " and " : ", ") + parts[i];
        out.push_back(s + " back, at once");
    }
    if (!d.cookAs.empty()) out.push_back("Cooks as " + d.cookAs + (d.roastsTo.empty() ? std::string() : "; roasts at a fire"));
    if (d.is(IC_WEAPON) || (!d.moveset.empty() && d.damage > 0.0f))
        out.push_back("Damage " + num(d.damage) + (d.weight > 0.0f ? "   Weight " + num(d.weight) + " kg" : std::string()));
    if (d.shield)
        out.push_back("Guard: stops " + num(d.shieldBlock * 100.0f) + "% of a hit from the front; parry " + num(d.shieldParry) + " s");
    if (d.worn >= 0)
        out.push_back(std::string("Worn: ") + wornSlotKey((WornSlot)d.worn) + (d.weight > 0.0f ? "   Weight " + num(d.weight) + " kg" : std::string()));
    if (d.grappleRange > 0.0f) out.push_back("Reach " + num(d.grappleRange) + " voxels");
    if (d.waterCan > 0) out.push_back("Waters " + std::to_string(d.waterCan) + " plots a fill");
    if (d.maxStack > 1 && !d.is(IC_BLOCK)) out.push_back("Stacks to " + std::to_string(d.maxStack));
    if (d.value > 0 && !d.is(IC_DEV) && d.name != "coin")
        out.push_back("Sells for " + std::to_string(d.value) + (d.value == 1 ? " coin" : " coins"));
    return out;
}

} // namespace iteminfo
