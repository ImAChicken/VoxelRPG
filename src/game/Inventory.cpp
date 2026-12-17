// Inventory.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Inventory.h"

auto Inventory::fits(uint16_t itemID, EquipSlot e) -> bool {
        const ItemDef& d = gItems.get(itemID);
        if (!d.valid()) return false;
        int i = (int)e;
        if (e == EquipSlot::Weapon1 || e == EquipSlot::Weapon2) return d.canFight();
        if (i >= EQUIP_WORN_FIRST && i < EQUIP_WORN_FIRST + WORN_SLOTS) return d.worn == i - EQUIP_WORN_FIRST;
        if (e == EquipSlot::Ring1 || e == EquipSlot::Ring2) return d.accessory == "ring";
        if (e == EquipSlot::Amulet) return d.accessory == "amulet";
        return false;
    }

auto Inventory::slotFor(uint16_t itemID) const -> int {
        const ItemDef& d = gItems.get(itemID);
        if (!d.valid()) return -1;
        if (d.canFight()) {
            if (equip[(int)EquipSlot::Weapon1] < 0) return (int)EquipSlot::Weapon1;
            if (equip[(int)EquipSlot::Weapon2] < 0) return (int)EquipSlot::Weapon2;
            return (int)weaponSlot();
        }
        if (d.worn >= 0 && d.worn < WORN_SLOTS) return EQUIP_WORN_FIRST + d.worn;
        if (d.accessory == "ring") return equip[(int)EquipSlot::Ring1] < 0 || equip[(int)EquipSlot::Ring2] >= 0
                                          ? (int)EquipSlot::Ring1 : (int)EquipSlot::Ring2;
        if (d.accessory == "amulet") return (int)EquipSlot::Amulet;
        return -1;
    }

auto Inventory::equipFrom(int s, EquipSlot e) -> bool {
        if (!valid(s) || slots[s].empty() || !fits(slots[s].itemID, e)) return false;
        int was = equippedAs(s);
        if (was >= 0) equip[was] = -1;
        equip[(int)e] = s;
        return true;
    }

auto Inventory::toggleEquip(int s) -> bool {
        if (!valid(s) || slots[s].empty()) return false;
        int was = equippedAs(s);
        if (was >= 0) { equip[was] = -1; return true; }
        int e = slotFor(slots[s].itemID);
        return e >= 0 && equipFrom(s, (EquipSlot)e);
    }

auto Inventory::equipItem(uint16_t itemID, int e) -> bool {
        if (e < 0) e = slotFor(itemID);
        if (e < 0 || !fits(itemID, (EquipSlot)e)) return false;
        int s = find(itemID, true);
        if (s < 0) s = find(itemID, false);
        if (s < 0) { s = freeSlot(); if (s < 0) return false; slots[s] = { itemID, 1 }; }
        return equipFrom(s, (EquipSlot)e);
    }

auto Inventory::tidy() -> void {
        for (int e = 0; e < EQUIP_SLOTS; e++) {
            int s = equip[e];
            if (s >= 0 && (!valid(s) || slots[s].empty() || !fits(slots[s].itemID, (EquipSlot)e))) equip[e] = -1;
        }
        if (offhand >= 0 && slots[offhand].empty()) offhand = -1;
    }

auto Inventory::move(int a, int b, bool half) -> void {
        if (!valid(a) || !valid(b) || a == b || slots[a].empty()) return;
        ItemStack& A = slots[a];
        ItemStack& B = slots[b];
        int cap = std::max<int>(1, gItems.get(A.itemID).maxStack);
        int want = half ? std::max(1, A.count / 2) : A.count;
        if (B.itemID == A.itemID && cap > 1) {
            int n = std::min(want, cap - (int)B.count);
            B.count += (uint16_t)n; A.count -= (uint16_t)n;
            if (A.count == 0) A.clear();
        } else if (half && B.empty() && want < A.count) {
            B = { A.itemID, (uint16_t)want };
            A.count -= (uint16_t)want;
        } else {
            std::swap(A, B);
            for (int& s : equip) { if (s == a) s = b; else if (s == b) s = a; }
            if (offhand == a) offhand = b; else if (offhand == b) offhand = a;
        }
        tidy();
    }

auto Inventory::moveAcross(Inventory& A, int a, Inventory& B, int b, bool half) -> void {
        if (&A == &B) { A.move(a, b, half); return; }
        if (!valid(a) || !valid(b) || a >= A.capacity || b >= B.capacity || A.slots[a].empty()) return;
        ItemStack& X = A.slots[a];
        ItemStack& Y = B.slots[b];
        int cap = std::max<int>(1, gItems.get(X.itemID).maxStack);
        int want = half ? std::max(1, X.count / 2) : X.count;
        if (A.showcase) {                     // a copy comes out; the showcase keeps its own
            if (Y.empty()) Y = { X.itemID, (uint16_t)want };
            else if (Y.itemID == X.itemID) Y.count = (uint16_t)std::min(cap, (int)Y.count + want);
            else B.add(X.itemID, want);       // that slot's taken: wherever it fits
            B.tidy();
            return;
        }
        if (Y.itemID == X.itemID && cap > 1) {
            int n = std::min(want, cap - (int)Y.count);
            Y.count += (uint16_t)n; X.count -= (uint16_t)n;
            if (X.count == 0) X.clear();
        } else if (half && Y.empty() && want < X.count) {
            Y = { X.itemID, (uint16_t)want };
            X.count -= (uint16_t)want;
        } else {
            std::swap(X, Y);
            A.unlinkSlot(a);
            B.unlinkSlot(b);
        }
        A.tidy(); B.tidy();
    }

auto Inventory::sendAcross(Inventory& A, int a, Inventory& B) -> int {
        if (!valid(a) || A.slots[a].empty()) return 0;
        ItemStack& X = A.slots[a];
        int left = B.add(X.itemID, X.count);
        int moved = X.count - left;
        if (A.showcase) { B.tidy(); return moved; }     // a copy: the showcase keeps its own
        X.count = (uint16_t)left;
        if (X.count == 0) { X.clear(); A.unlinkSlot(a); }
        A.tidy();
        return moved;
    }

auto Inventory::add(uint16_t itemID, int count) -> int {
        const ItemDef& d = gItems.get(itemID);
        if (!d.valid() || count <= 0) return count;
        int cap = std::max<int>(1, d.maxStack);
        for (auto& s : slots)
            if (s.itemID == itemID && s.count > 0 && s.count < cap) {
                int n = std::min(cap - (int)s.count, count);
                s.count += (uint16_t)n;
                count   -= n;
                if (!count) return 0;
            }
        for (int i = storage ? 0 : FIRST_MAIN; i < capacity && count > 0; i++)
            if (slots[i].empty()) {
                int n = std::min(cap, count);
                slots[i] = { itemID, (uint16_t)n };
                count -= n;
            }
        return count;
    }

auto Inventory::take(uint16_t itemID, int n) -> bool {
        if (infinite) return true;
        if (count(itemID) < n) return false;
        for (int pass = 0; pass < 2 && n > 0; pass++)
            for (int i = SLOTS - 1; i >= 0 && n > 0; i--) {
                ItemStack& s = slots[i];
                if (s.itemID != itemID || isEquipped(i) != (pass == 1)) continue;
                int k = std::min<int>(s.count, n);
                s.count -= (uint16_t)k;
                n -= k;
                if (s.count == 0) s.clear();
            }
        tidy();
        return true;
    }

auto Inventory::setSlot(int slot, uint16_t itemID, int count) -> void {
        if (!valid(slot)) return;
        ItemStack& s = slots[slot];
        s.itemID = itemID;
        s.count  = (uint16_t)std::max(0, count);
        if (s.count == 0) s.clear();
        tidy();
    }

auto Inventory::write(std::ostream& out, const std::string& prefix) const -> void {
        out << prefix << ".sel=" << selected << "\n";
        out << prefix << ".off=" << offhand << "\n";
        out << prefix << ".wset=" << activeWeapon << "\n";
        for (int i = 0; i < SLOTS; i++)
            if (!slots[i].empty())
                out << prefix << ".i" << i << "=" << gItems.get(slots[i].itemID).name << " " << slots[i].count << "\n";
        for (int e = 0; e < EQUIP_SLOTS; e++)
            if (equip[e] >= 0)
                out << prefix << ".eq." << equipSlotKey((EquipSlot)e) << "=" << equip[e] << "\n";
    }

auto Inventory::read(const std::string& key, const std::string& value,
              const std::string& prefix) -> bool {
        if (key.compare(0, prefix.size() + 1, prefix + ".") != 0)
            return false;
        std::string field = key.substr(prefix.size() + 1);
        int num = std::atoi(value.c_str());
        if (field == "sel")  { select(num); return true; }
        if (field == "off")  { offhand = (num >= 0 && num < OFFHAND) ? num : -1; return true; }
        if (field == "wset") { activeWeapon = num == 1 ? 1 : 0; return true; }
        if (field.compare(0, 3, "eq.") == 0) {
            int e = equipSlotFromKey(field.substr(3));
            if (e >= 0 && valid(num)) equip[e] = num;
            return true;
        }
        if (field == "selected") { select(num + FIRST_MAIN); return true; }   // old saves
        std::istringstream in(value);
        std::string name;
        int count = 1;
        in >> name >> count;
        uint16_t id = gItems.find(name);   // unknown names: dropped
        if (field.size() > 1 && field[0] == 'i' && std::isdigit((unsigned char)field[1])) {
            int s = std::atoi(field.c_str() + 1);
            if (id && valid(s)) slots[s] = { id, (uint16_t)std::max(1, count) };
            return true;
        }
        // old saves
        if (field.compare(0, 4, "slot") == 0) {
            int s = std::atoi(field.c_str() + 4);
            if (id && s >= 0 && s < HOTBAR - FIRST_MAIN) slots[s + FIRST_MAIN] = { id, (uint16_t)std::max(1, count) };
            return true;
        }
        if (field == "weapon") { if (id) pending.push_back({ id, (int)EquipSlot::Weapon1 }); return true; }
        if (field.compare(0, 5, "worn.") == 0) {
            int w = wornSlotFromKey(field.c_str() + 5);
            if (id && w >= 0) pending.push_back({ id, EQUIP_WORN_FIRST + w });
            return true;
        }
        return false;
    }

auto Inventory::finishLoad() -> void {
        for (auto& p : pending) {
            int s = freeSlot();
            if (s < 0) break;
            slots[s] = { p.first, 1 };
            equipFrom(s, (EquipSlot)p.second);
        }
        pending.clear();
        tidy();
    }

auto gearLooksOf(const Inventory& inv) -> std::vector<GearLook> {
    std::vector<GearLook> out;
    for (int w = 0; w < WORN_SLOTS; w++) {
        const ItemStack& st = inv.worn((WornSlot)w);
        if (st.empty()) continue;
        const ItemDef& d = gItems.get(st.itemID);
        if (!d.gear.shape.empty()) out.push_back(d.gear);
    }
    return out;
}
