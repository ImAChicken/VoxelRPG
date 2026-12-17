// Player.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Player.h"

auto Player::rules() const -> GameModeRules {
        GameModeRules r = rulesFor(mode, combatStance);
        if (r.hasBody && !combatStance && holdingAxe()) r.forceThirdPerson = true;
        if (r.hasBody && !combatStance && holdingWeapon()) {
            r.forceThirdPerson = true;
            r.combatActions    = true;
            r.worldInteraction = false;
        }
        return r;
    }

auto Player::wielded() const -> const ItemDef* {
        const Inventory& inv = activeInventory();
        if (combatStance) return inv.weapon().empty() ? nullptr : &gItems.get(inv.weapon().itemID);
        const ItemDef& d = inv.heldDef();
        // out of combat: a weapon in hand, or the fishing rod (its light swings on RB:
        // game/Hands.h; movesets.toml "rod")
        return d.is(IC_WEAPON) || (d.tool == ToolKind::FishingRod && !d.moveset.empty()) ? &d : nullptr;
    }

auto Player::refreshGrapple() -> void {
        grappleReach = grappleSpeed = 0.0f;
        for (int i = 0; i < Inventory::SLOTS; i++) {
            const ItemStack& s = inventory.slots[i];
            if (s.empty()) continue;
            const ItemDef& d = gItems.get(s.itemID);
            if (d.grappleRange > grappleReach) { grappleReach = d.grappleRange; grappleSpeed = d.grappleSpeed; }
        }
    }

auto Player::refreshWeapon() -> void {
        const ItemDef* w = wielded();
        weaponDamage = w ? w->damage : 0.0f;
        moveset = w ? gMovesets.find(w->moveset) : nullptr;
        weaponWeight = w ? w->weight : 0.0f;
        weaponBurn = w ? w->burnDps : 0.0f;
        weaponBurnTime = w ? w->burnTime : 0.0f;
        infiniteStamina = (mode == GameMode::Dev);
        // a shield in this loadout's off hand (combat stance): the
        // guard is the shield's
        const ItemDef* sh = shieldUp();
        if (sh) setGuard(1.0f - sh->shieldBlock, sh->shieldCost, sh->shieldArc, sh->shieldParry, true);
        else weaponGuard();
        if (!w) {                       // nothing to swing: no swing (a spell's cast needs no weapon)
            if (attack.kind != AttackKind::Cast) attack = AttackState();
            if (!sh) guarding = false;
        }
    }

auto Player::shieldUp() const -> const ItemDef* {
        if (mode != GameMode::Survival) return nullptr;
        if (!combatStance) {                       // out of combat: a shield in the left hand (game/Hands.h)
            const ItemDef& d = gItems.get(inventory.offhandItem().itemID);
            return d.shield ? &d : nullptr;
        }
        int set = std::clamp(inventory.activeWeapon, 0, CombatKit::SETS - 1);
        uint16_t off = kit.sets[(size_t)set].off;
        if (!off || inventory.find(off) < 0) return nullptr;
        const ItemDef& d = gItems.get(off);
        return d.shield ? &d : nullptr;
    }

auto Player::refreshMass() -> void {
        const Appearance& a = appearance;
        body.setBody(BodyMass::bodyKgFor(a.build, a.heightVoxels, a.shoulders, a.chest, a.hips, a.limbs));
        body.clearGear();
        const Inventory& inv = activeInventory();
        for (int s = 0; s < WORN_SLOTS; s++)
            if (!inv.worn((WornSlot)s).empty())
                body.addWorn((WornSlot)s, gItems.get(inv.worn((WornSlot)s).itemID).weight);
        // the equipped weapons: the drawn one in the hand, the
        // rest on the back (an equipped weapon that is also the
        // held hotbar item counts once, in the hand)
        int heldSlot = combatStance ? -1 : inv.selected;
        for (int w = 0; w < 2; w++) {
            EquipSlot e = (EquipSlot)((int)EquipSlot::Weapon1 + w);
            int s = inv.equip[(int)e];
            if (s < 0 || s == heldSlot || (w == 1 && s == inv.equip[0])) continue;
            float kg = gItems.get(inv.slots[s].itemID).weight;
            if (combatStance && e == inv.weaponSlot()) body.addGear(SEG_HAND_R, kg);
            else                                       body.addWorn(WornSlot::Back, kg);
        }
        if (!combatStance && !inv.held().empty())
            body.addGear(SEG_HAND_R, gItems.get(inv.held().itemID).weight);
        if (!inv.offhandItem().empty())
            body.addGear(SEG_HAND_L, gItems.get(inv.offhandItem().itemID).weight);
        mass = body.total();
        // poise: the base plus what is worn
        float wornKg = 0.0f;
        for (int s = 0; s < WORN_SLOTS; s++)
            if (!inv.worn((WornSlot)s).empty()) wornKg += gItems.get(inv.worn((WornSlot)s).itemID).weight;
        float mp = combat::POISE_BASE + combat::POISE_PER_KG * wornKg;
        if (std::fabs(mp - maxPoise) > 1e-3f) { poise = std::min(poise, mp) + std::max(0.0f, mp - maxPoise); maxPoise = mp; }
    }

auto Player::fitLure(uint16_t id) -> std::string {
        const ItemDef& d = gItems.get(id);
        if (!d.lure() || activeInventory().count(id) < 1) return std::string();
        if (lure == id && lureBites >= d.lureBites) return "a fresh " + d.displayName + " is already on your rod";
        const bool had = lure != 0 && lureBites > 0;
        activeInventory().take(id, 1);
        lure = id;
        lureBites = d.lureBites;
        return "fitted a " + d.displayName + " to your rod (" + std::to_string(lureBites) + " bites)" + (had ? ", the old one tossed" : "");
    }

auto Player::baitHook(uint16_t id) -> std::string {
        const ItemDef& d = gItems.get(id);
        if (!d.isBait || activeInventory().count(id) < 1) return std::string();
        if (bait == id) return "your hook is already baited with " + d.displayName;
        bait = id;
        return "baited your hook with " + d.displayName + ": rarer fish bite more (one used a bite)";
    }

auto Player::baitBite() -> std::string {
        if (!bait) return std::string();
        const ItemDef& d = gItems.get(bait);
        if (activeInventory().count(bait) < 1) { bait = 0; return "out of " + d.displayName; }
        activeInventory().take(bait, 1);
        if (activeInventory().count(bait) > 0) return std::string();
        bait = 0;
        return "that was your last " + d.displayName;
    }

auto Player::lureBite() -> std::string {
        if (!lure) return std::string();
        if (--lureBites > 0) return std::string();
        const std::string name = gItems.get(lure).displayName;
        lure = 0; lureBites = 0;
        return "your " + name + " is worn out";
    }

auto Player::write(std::ostream& out) const -> void {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "pos=%.3f %.3f %.3f\n",
                      position.x, position.y, position.z);
        out << buf;
        std::snprintf(buf, sizeof(buf), "facing=%.4f %.4f %.4f\n",
                      facing.x, facing.y, facing.z);
        out << buf;
        out << "mode="   << gameModeKey(mode) << "\n";
        out << "health=" << health << "\n";
        out << "mana=" << mana << "\n";
        bank.write(out);
        journal.write(out);
        for (const FoodOn& f : foods)                         // meals still on: what, and how long left
            if (f.item) out << "food=" << gItems.get(f.item).name << " " << f.left << "\n";
        if (spawnChosen) {
            std::snprintf(buf, sizeof(buf), "spawn=%.2f %.2f %.2f\n", spawnPoint.x, spawnPoint.y, spawnPoint.z);
            out << buf;
        }
        respawnAt.write(out);
        inventory.write(out, "inv");
        devInventory.write(out, "dev");
        appearance.write(out);
        kit.write(out);
        for (const auto& [f, v] : reputation) out << "rep." << f << "=" << v << "\n";
        if (canWater) out << "can_water=" << canWater << "\n";
        if (lure && lureBites > 0) out << "lure=" << gItems.get(lure).name << " " << lureBites << "\n";
        if (bait) out << "bait=" << gItems.get(bait).name << "\n";
    }

auto Player::read(const std::string& key, const std::string& value) -> bool {
        if (key == "pos") {
            std::sscanf(value.c_str(), "%f %f %f",
                        &position.x, &position.y, &position.z);
        } else if (key == "facing") {
            std::sscanf(value.c_str(), "%f %f %f",
                        &facing.x, &facing.y, &facing.z);
        } else if (key == "mode") {
            setMode(gameModeFromKey(value, mode));
        } else if (key == "spawn") {
            if (std::sscanf(value.c_str(), "%f %f %f", &spawnPoint.x, &spawnPoint.y, &spawnPoint.z) == 3) spawnChosen = true;
        } else if (key == "health") {
            health = (float)std::atof(value.c_str());
            deadFor = health <= 0.0f ? respawn::REVIVE_WINDOW : 0.0f;   // (saved dead: past reviving, the death menu up)
        } else if (respawnAt.read(key, value)) {
        } else if (key == "mana") {
            mana = std::clamp((float)std::atof(value.c_str()), 0.0f, maxMana);
        } else if (key == "bank") {
            bank.read(key, value);
        } else if (key == "journal") {
            journal.read(key, value);
        } else if (key == "bait") {
            const uint16_t id = gItems.find(value);
            if (id && gItems.get(id).isBait) bait = id;
        } else if (key == "lure") {
            char nm[64] = {}; int left = 0;
            if (std::sscanf(value.c_str(), "%63s %d", nm, &left) == 2) {
                const uint16_t id = gItems.find(nm);
                if (id && gItems.get(id).lure() && left > 0) { lure = id; lureBites = std::min(left, gItems.get(id).lureBites); }
            }
        } else if (key == "food") {
            // a meal still on: eaten again, with the time it had left
            char nm[64] = {}; float left = 0.0f;
            if (std::sscanf(value.c_str(), "%63s %f", nm, &left) == 2) {
                const uint16_t id = gItems.find(nm);
                const ItemDef& d = gItems.get(id);
                const float keep = health;
                if (id && d.meal() && eatFood(id, d.foodHealth, d.foodStamina, d.foodRegen, d.foodDuration).empty()) {
                    foods.back().left = std::clamp(left, 0.0f, d.foodDuration);
                    applyFood();
                    health = std::min(keep, maxHealth);
                }
            }
        } else if (key == "can_water") {
            canWater = std::max(0, std::atoi(value.c_str()));
        } else if (key.rfind("rep.", 0) == 0) {
            reputation[key.substr(4)] = (float)std::atof(value.c_str());
        } else {
            return appearance.read(key, value) || kit.read(key, value) ||
                   inventory.read(key, value, "inv") ||
                   devInventory.read(key, value, "dev");
        }
        return true;
    }
