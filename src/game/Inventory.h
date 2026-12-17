#pragma once
#include "ItemRegistry.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Inventory
// ══════════════════════════════════════════════════════════
// 50 slots. The first 10 are the hotbar:
//   slots 0, 1   off-hand (keys 1, 2): pressing the key puts
//                that item in the left hand, pressing again
//                takes it out; one at a time
//   slots 2..9   main hand (keys 3..0, or the scroll wheel)
//   slots 10..49 the pack
//
// Equipment (the right side of the inventory screen) does NOT
// hold items of its own: each equipment slot points at the
// inventory slot of the item that is equipped. An equipped
// item still takes its inventory slot and is only marked as
// equipped. So an axe can be Weapon 1 and sit in the hotbar
// at the same time.
//
// Weapons 1 and 2: the drawn weapon (R) is the active one of
// the two; the swap key switches between them.
//
// A player has TWO of these (see entity/Player.h): the player
// inventory, used in Survival and kept when switching modes,
// and the dev inventory, used in Test Play.
struct ItemStack {
    uint16_t itemID = 0;    // 0 = empty slot
    uint16_t count  = 0;

    bool empty() const { return itemID == 0 || count == 0; }
    void clear()       { itemID = 0; count = 0; }
};

enum class EquipSlot : int {
    Weapon1, Weapon2,
    Head, Torso, Hands, Legs, Feet, Back,     // in WornSlot order
    Ring1, Ring2, Amulet,
    COUNT
};
constexpr int EQUIP_SLOTS = (int)EquipSlot::COUNT;
constexpr int EQUIP_WORN_FIRST = (int)EquipSlot::Head;

inline const char* equipSlotKey(EquipSlot s) {
    static const char* K[] = { "weapon1", "weapon2", "head", "torso", "hands", "legs",
                               "feet", "back", "ring1", "ring2", "amulet" };
    return (int)s >= 0 && (int)s < EQUIP_SLOTS ? K[(int)s] : "?";
}
inline const char* equipSlotName(EquipSlot s) {
    static const char* N[] = { "Weapon 1", "Weapon 2", "Head", "Torso", "Hands", "Legs",
                               "Feet", "Back", "Ring", "Ring", "Amulet" };
    return (int)s >= 0 && (int)s < EQUIP_SLOTS ? N[(int)s] : "?";
}
inline int equipSlotFromKey(const std::string& k) {
    for (int i = 0; i < EQUIP_SLOTS; i++) if (k == equipSlotKey((EquipSlot)i)) return i;
    return -1;
}
inline EquipSlot equipForWorn(WornSlot w) { return (EquipSlot)(EQUIP_WORN_FIRST + (int)w); }

struct Inventory {
    static constexpr int SLOTS      = 50;
    static constexpr int HOTBAR     = 10;
    static constexpr int OFFHAND    = 2;    // hotbar slots 0 and 1
    static constexpr int FIRST_MAIN = 2;    // first main-hand hotbar slot

    ItemStack slots[SLOTS];
    int       selected = FIRST_MAIN;   // main hand: FIRST_MAIN .. HOTBAR-1
    int       offhand  = -1;           // 0 or 1 while an off-hand slot is in use
    int       equip[EQUIP_SLOTS];      // inventory slot of each equipped item, -1 = none
    int       activeWeapon = 0;        // 0 = Weapon 1, 1 = Weapon 2

    // In the dev inventory, items never run out: placing a
    // block does not use it up
    bool infinite = false;

    // A store (a chest: world/Chests.h): every slot is just a
    // slot — no hotbar or off-hand to keep free
    bool storage = false;
    // How many slots it uses (a store can be smaller than 50:
    // an NPC's pack, a crate). Slots past it stay empty.
    int  capacity = SLOTS;
    // A showcase store (a dev world chest): what's taken out of
    // it is a copy, so it never runs out. Putting things in, and
    // moving them about inside it, work as usual.
    bool showcase = false;

    Inventory() { std::fill(std::begin(equip), std::end(equip), -1); }

    static const ItemStack& none() { static const ItemStack e; return e; }
    static bool valid(int slot) { return slot >= 0 && slot < SLOTS; }

    // ── Hotbar ────────────────────────────────────────────
    // key = 0..9 for keys 1..0
    void pressHotbarKey(int key) {
        if (key < 0 || key >= HOTBAR) return;
        if (key < OFFHAND) toggleOffhand(key);
        else selected = key;
    }
    void select(int slot) { if (slot >= FIRST_MAIN && slot < HOTBAR) selected = slot; }
    void selectNext() { selected = FIRST_MAIN + (selected - FIRST_MAIN + 1) % (HOTBAR - FIRST_MAIN); }
    void selectPrev() { selected = FIRST_MAIN + (selected - FIRST_MAIN + HOTBAR - FIRST_MAIN - 1) % (HOTBAR - FIRST_MAIN); }
    // Off-hand slot k on (the other goes off), or off again;
    // an empty slot can't be taken in hand
    // The left hand: off-hand 1, then 2, then nothing (empty slots skipped)
    void cycleOffhand() {
        for (int k = offhand + 1; k < OFFHAND; k++)
            if (!slots[k].empty()) { offhand = k; return; }
        offhand = -1;
    }
    void toggleOffhand(int k) {
        if (k < 0 || k >= OFFHAND) return;
        if (offhand == k) offhand = -1;
        else if (!slots[k].empty()) offhand = k;
    }

    // In the right hand (the selected hotbar slot)
    const ItemStack& held() const { return slots[selected]; }
    const ItemDef&   heldDef() const { return gItems.get(held().itemID); }
    // In the left hand, or empty
    const ItemStack& offhandItem() const { return offhand >= 0 ? slots[offhand] : none(); }

    // ── Equipment ─────────────────────────────────────────
    const ItemStack& equipped(EquipSlot e) const {
        int s = equip[(int)e];
        return valid(s) ? slots[s] : none();
    }
    // The drawn weapon: the active one of Weapon 1 / 2
    const ItemStack& weapon() const { return equipped((EquipSlot)((int)EquipSlot::Weapon1 + activeWeapon)); }
    EquipSlot weaponSlot() const { return (EquipSlot)((int)EquipSlot::Weapon1 + activeWeapon); }
    void swapWeapons() { activeWeapon = 1 - activeWeapon; }
    const ItemStack& worn(WornSlot w) const { return equipped(equipForWorn(w)); }

    // What equipment slot inventory slot s is in, or -1
    int equippedAs(int s) const {
        for (int e = 0; e < EQUIP_SLOTS; e++) if (equip[e] == s) return e;
        return -1;
    }
    bool isEquipped(int s) const { return equippedAs(s) >= 0; }

    // Can this item go in that equipment slot
    static bool fits(uint16_t itemID, EquipSlot e);
    // The equipment slot an item would go to with a shift-click
    // (weapons: an empty weapon slot first, else the active one)
    int slotFor(uint16_t itemID) const;
    // Equip the item in inventory slot s; whatever was there
    // comes off (stays in its own slot). One item fills one
    // equipment slot. False if it doesn't fit.
    bool equipFrom(int s, EquipSlot e);
    void unequip(EquipSlot e) { equip[(int)e] = -1; }
    // Shift-click: equip it, or take it off if it already is
    bool toggleEquip(int s);
    // Equip an item by id: the one already carried, else into a
    // free slot first (dev menu, commands). False if it doesn't fit.
    bool equipItem(uint16_t itemID, int e = -1);
    // Drop links to slots that emptied or no longer fit
    void tidy();

    // ── Moving items (the inventory screen) ───────────────
    // Drag from a to b: stack onto the same item, else swap.
    // Equipment follows its item. half = move half the stack
    // (into an empty slot or onto the same item).
    void move(int a, int b, bool half = false);

    // ── Between two inventories (a chest and a player) ────
    // Drag slot a of A onto slot b of B: stack onto the same
    // item, else swap. half = half the stack. Whatever leaves
    // an inventory leaves its equipment and hands too.
    static void moveAcross(Inventory& A, int a, Inventory& B, int b, bool half = false);
    // Shift-click: as much of slot a as fits, into B (stacks
    // first, then free slots). Returns how many moved.
    static int sendAcross(Inventory& A, int a, Inventory& B);
    // Slot s holds something else now: it's no longer equipped
    // or in the left hand
    void unlinkSlot(int s) {
        for (int& e : equip) if (e == s) e = -1;
        if (offhand == s) offhand = -1;
    }

    // ── Adding and taking ─────────────────────────────────
    // A free slot: the main hotbar first, then the pack (never
    // the off-hand slots: those are filled by hand)
    int freeSlot() const {
        for (int i = storage ? 0 : FIRST_MAIN; i < capacity; i++) if (slots[i].empty()) return i;
        return -1;
    }
    // A slot holding the item (preferring an unequipped one), or -1
    int find(uint16_t itemID, bool unequippedOnly = false) const {
        for (int i = 0; i < SLOTS; i++)
            if (slots[i].itemID == itemID && !slots[i].empty() && (!unequippedOnly || !isEquipped(i))) return i;
        return -1;
    }

    // Put items in: tops up matching stacks first, then empty
    // slots. Returns how many did NOT fit.
    int add(uint16_t itemID, int count);

    bool isEmpty() const { for (auto& s : slots) if (!s.empty()) return false; return true; }

    // How many of an item there are
    // How many aren't equipped (what can be sold or banked)
    int countFree(uint16_t itemID) const {
        int n = 0;
        for (int i = 0; i < SLOTS; i++) if (slots[i].itemID == itemID && !isEquipped(i)) n += slots[i].count;
        return n;
    }
    int count(uint16_t itemID) const {
        int n = 0;
        for (auto& s : slots) if (s.itemID == itemID) n += s.count;
        return n;
    }

    // Take items out (unequipped slots first). False, and
    // nothing taken, if there are not enough.
    bool take(uint16_t itemID, int n);

    // Use up one of the held item (placing a block).
    // Infinite inventories never run out.
    void consumeHeld() {
        if (infinite) return;
        ItemStack& s = slots[selected];
        if (s.count > 0 && --s.count == 0) s.clear();
        tidy();
    }

    // Put exactly this in a slot (dev menu, starting kit)
    void setSlot(int slot, uint16_t itemID, int count);
    void clearAll() {
        for (auto& s : slots) s.clear();
        tidy();
    }

    // Put on a worn item (items.toml: worn = "<slot>"), taking it
    // from the inventory or adding one; whatever was in that slot
    // comes off. False if the item is not worn gear (or no room).
    bool wear(uint16_t itemID) {
        const ItemDef& d = gItems.get(itemID);
        if (!d.valid() || d.worn < 0 || d.worn >= WORN_SLOTS) return false;
        return equipItem(itemID, EQUIP_WORN_FIRST + d.worn);
    }
    void takeOff(WornSlot slot) { unequip(equipForWorn(slot)); }

    // ── Save / load as text ───────────────────────────────
    // Items are stored by NAME so a save survives item IDs
    // being renumbered:
    //   <prefix>.i12=stone 64           slot 12
    //   <prefix>.eq.weapon1=4           Weapon 1 is slot 4
    //   <prefix>.sel=3   <prefix>.off=0   <prefix>.wset=1
    // Old saves (8 toolbar slots + weapon + worn) still load:
    // the toolbar moves to slots 2..9 and the weapon and worn
    // gear go into the pack, equipped.
    void write(std::ostream& out, const std::string& prefix) const;

    // Feed one "key=value" line; returns true if it was ours.
    // Call finishLoad() after the last line.
    bool read(const std::string& key, const std::string& value,
              const std::string& prefix);
    void finishLoad();

private:
    std::vector<std::pair<uint16_t, int>> pending;   // old-save weapon / worn gear
};

// How the gear it has on shows on a body (head to back)
std::vector<GearLook> gearLooksOf(const Inventory& inv);
