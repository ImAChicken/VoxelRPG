#pragma once
#include "Inventory.h"
#include "ItemRegistry.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ostream>
#include <sstream>
#include <string>

// ══════════════════════════════════════════════════════════
// CombatKit — what the combat buttons hold (Eddie's layout)
// ══════════════════════════════════════════════════════════
// Two LOADOUTS, set up on the right of the inventory screen:
//   primary     the weapon (the inventory's Weapon 1 / Weapon 2
//               equipment slot: loadout 1 / 2)
//   off hand    a shield, a second sword, a spell, a grapple, or nothing
//               (nothing: LT is the primary's block / parry)
//   X, Y, B     3 items each; the D-pad steps through the ones set
//               (keys 4 / 5 / 6), X / Y / B use the one up (1 / 2 / 3)
//   charms      2 (worn while the loadout is in hand)
// and, for both, the 8 QUICK options picked with Start held
// (keys: hold Left Alt, 1 to 8). D-pad down (key X) switches
// loadout.
//
// Items are never moved: the kit only names them (by item id),
// so one item can be in several places, and anything that
// leaves the inventory just drops out (tidy).
//
// Saved in player.dat ("kit.*").
struct WeaponSet {
    uint16_t off = 0;
    std::array<std::array<uint16_t, 3>, 3> slots{};   // [X / Y / B][0..2]
    std::array<int, 3> at{ 0, 0, 0 };                 // which of each is up
    std::array<uint16_t, 2> charms{};
};

struct CombatKit {
    static constexpr int SETS = 2, PER_SLOT = 3, CHARMS = 2, QUICK = 8;
    std::array<WeaponSet, SETS> sets;
    int setAt = 0;                                    // follows the inventory's drawn weapon
    std::array<uint16_t, QUICK> quick{};              // D-pad left/up/right/down, X/Y/B/A
    bool made = false;                                // the defaults were filled in once
    bool hooked = false;                              // a grapple carried was put in a slot once (B)

    const WeaponSet& current() const { return sets[(size_t)std::clamp(setAt, 0, SETS - 1)]; }
    WeaponSet& current() { return sets[(size_t)std::clamp(setAt, 0, SETS - 1)]; }

    // Which of button i's three is up: the one chosen, or (if that
    // was cleared) the first set; -1 if none
    int upIndex(int i) const;
    // The item up in button i (0 X, 1 Y, 2 B), or 0
    uint16_t slotItem(int i) const {
        int u = upIndex(i);
        return u < 0 ? 0 : current().slots[i][u];
    }
    // Step to the next item set in button i
    void cycleSlot(int i);
    int count(int i) const {
        int n = 0;
        for (uint16_t x : current().slots[i]) n += x != 0;
        return n;
    }

    // Loadout 1 / 2 is the inventory's Weapon 1 / 2
    void follow(const Inventory& inv) { setAt = std::clamp(inv.activeWeapon, 0, SETS - 1); }
    uint16_t primary(const Inventory& inv, int set) const {
        return inv.equipped(set == 0 ? EquipSlot::Weapon1 : EquipSlot::Weapon2).itemID;
    }

    // Drop what's no longer carried; the first time, fill in the
    // spells carried
    void tidy(const Inventory& inv);
    void makeDefaults(const Inventory& inv);

    // The first grapple carried, put in B (both loadouts) if B's
    // free, once — it isn't on a key of its own (an older save
    // gets it too). Taken out, it stays out.
    void placeGrapple(const Inventory& inv);
    // Is it anywhere in the kit?
    bool has(uint16_t id) const;
    // The grapple a button would throw now: in combat, one up in X /
    // Y / B or in the off hand; in combat or out, a quick option.
    // (Out of combat it's also thrown held from the hotbar: main.cpp)
    // button: 0..2 X / Y / B, 3 the off hand (LT), 4 + i quick i; -1
    uint16_t grappleReady(bool combat, int* button = nullptr) const;

    // ── What goes where ───────────────────────────────────
    // The slots by name (shown in game, ItemKind below):
    //   Weapon slot     a loadout's primary (the Weapon 1 / 2
    //                   equipment slots): weapons, and tools that
    //                   fight (the axe: Inventory::fits, canFight)
    //   Off hand        shields, weapons, spellbooks
    //   Ability slots   X / Y / B and the 8 quick options: things
    //                   that DO something when used — spellbooks,
    //                   grapples, and anything with a cast. Not other
    //                   tools (one day an enchanted tool may get a
    //                   cast, and then fit)
    //   Charm slots     charms
    static bool fitsOff(uint16_t id)   { const ItemDef& d = gItems.get(id); return d.valid() && (d.shield || d.is(IC_WEAPON) || d.is(IC_SPELL) || d.grappleRange > 0.0f); }
    static bool fitsCharm(uint16_t id) { return gItems.get(id).is(IC_CHARM); }
    static bool fitsAbility(uint16_t id) {
        const ItemDef& d = gItems.get(id);
        return d.valid() && !d.is(IC_DEV) && (d.is(IC_SPELLBOOK) || d.grappleRange > 0.0f || !d.cast.empty() || !d.spell.empty());
    }
    static bool fitsButton(uint16_t id) { return fitsAbility(id); }   // (the old name)

    // What kind of item it is, and where it goes, in a few words
    // (the inventory shows it under the item's name)
    static std::string itemKind(uint16_t id);
    // Why it won't go in a slot (said when a drop is refused)
    static std::string whyNot(uint16_t id, const char* slotName);

    // ── What LT does ──────────────────────────────────────
    enum class Special { None, Guard, Heavy, Cast };
    Special special(uint16_t mainWeapon, uint16_t* castItem) const;

    // ── Save / load ───────────────────────────────────────
    //   kit.set0.off=wooden_shield
    //   kit.set0.x=windburst,-,-     kit.set0.at=0 0 0
    //   kit.set0.charms=-,-          kit.quick=torch,-,-,-,-,-,-,-
    void write(std::ostream& out) const;
    bool read(const std::string& key, const std::string& value);
};
