#pragma once
#include <unordered_map>
#include "Human.h"
#include "../game/GameMode.h"
#include "../game/Inventory.h"
#include "../game/Market.h"
#include "../game/Journal.h"
#include "../game/CombatKit.h"
#include "../character/Appearance.h"
#include "../game/AxeSwing.h"
#include "../game/Respawn.h"
#include <cstdio>
#include <cstdlib>
#include <ostream>
#include <string>

// ── Player ────────────────────────────────────────────────
// The human the person at the keyboard controls. Everything
// about how the body moves lives in Human; this adds only
// what is specific to a player.
class Player : public Human {
public:
    // Where the player comes back to after falling out of
    // the world
    glm::vec3 spawnPoint = {0, 0, 0};
    // Set by resting at a bonfire or a bed, or using a portal
    // (game/PlayerInteraction.h): saved, so you come back there
    // after dying. Off: the world's own spawn
    bool      spawnChosen = false;
    uint32_t  riding = 0;                      // the ATV it's on (sim/Atv.h; 0: on foot). Not saved
    int       rideSide = 0;                    // a swing from the saddle: to the left (-1), right (1), ahead (0)
    void chooseSpawn(glm::vec3 at) { spawnPoint = at; spawnChosen = true; }
    // the player's bank (game/Market.h): no limit, kept in the player
    // file, opened at any bank chest
    market::Bank bank;
    // the fish journal (game/Journal.h): every kind landed, kept here
    journal::Journal journal;
    // Dying (game/Respawn.h): nothing is lost; a heal brings the body back up
    // for respawn::REVIVE_WINDOW s, and after that it lies there till the
    // player picks where to come back (the last bonfire or the last portal)
    float     deadFor = 0.0f;          // s since dying (the Simulation counts; a respawn or a revive ends it)
    respawn::Points respawnAt;         // the last bonfire rested at and the last portal come through: saved
    bool canRevive() const override { return dead() && deadFor < respawn::REVIVE_WINDOW; }
    bool isPlayer() const override { return true; }

    // Reputation with each faction (npc/Factions.h), by faction
    // id; a faction not listed is at its player_standing
    std::unordered_map<std::string, float> reputation;

    // ── Game mode ─────────────────────────────────────────
    // Per player, never global — see game/GameMode.h
    GameMode mode = GameMode::Survival;

    // Weapon drawn. Only means anything in Survival, where
    // it switches the controls, HUD and camera to combat.
    bool combatStance = false;
    // What the combat buttons hold: weapon sets, X / Y / B lists,
    // the 8 quick options (game/CombatKit.h)
    CombatKit kit;

    // ── Two inventories ───────────────────────────────────
    // The player inventory is the real one: used in Survival
    // and never touched by switching modes, so testing in
    // dev mode cannot wipe it.
    // The dev inventory is a separate scratch toolbar for
    // Test Play: infinite blocks, dev tools. It is saved too,
    // but Survival cannot reach it.
    Inventory inventory;
    Inventory devInventory = makeDevInventory();

    // How the body looks (the collision body is the same
    // for everyone — see Human.h)
    Appearance appearance;

    // What this player may do right now. Holding an axe forces
    // the third-person camera (its swing is meant to be seen).
    // A weapon held in the toolbar fights the same as a drawn
    // one: third person, and the mouse attacks instead of building.
    GameModeRules rules() const;
    bool holdingWeapon() const {
        return activeInventory().heldDef().is(IC_WEAPON);
    }
    // The weapon in the right hand, or nullptr: the drawn weapon
    // slot in the combat stance, else a weapon in the toolbar
    const ItemDef* wielded() const;
    // Keep Human's combat numbers in step with the hand
    // (called every frame, like refreshMass)
    // The grapple it carries, if any (game/Grapple.h): the best one
    // anywhere in its inventory
    void refreshGrapple();
    void refreshWeapon();
    // The shield up in the off hand, if any: the drawn loadout's off
    // hand (game/CombatKit.h), while it's still carried
    const ItemDef* shieldUp() const;
    // What's in the left hand in combat: the loadout's off hand
    // (a shield, a second weapon, a spellbook), if carried; none with a
    // two-handed weapon drawn (both hands are on it)
    uint16_t offhandInCombat() const {
        if (!combatStance) return 0;
        if (gItems.get(inventory.weapon().itemID).twoHanded) return 0;
        int set = std::clamp(inventory.activeWeapon, 0, CombatKit::SETS - 1);
        uint16_t off = kit.sets[(size_t)set].off;
        return off && inventory.find(off) >= 0 ? off : 0;
    }
    bool holdingAxe() const {
        const ItemDef& d = activeInventory().heldDef();
        return d.is(IC_TOOL) && d.tool == ToolKind::Axe;
    }

    // The axe swing in progress (game/AxeSwing.h)
    AxeSwing swing;

    // The toolbar this mode uses
    Inventory& activeInventory() {
        return mode == GameMode::Survival ? inventory : devInventory;
    }
    const Inventory& activeInventory() const {
        return mode == GameMode::Survival ? inventory : devInventory;
    }

    // ── Weight ────────────────────────────────────────────
    // The body's mass from its look, plus everything on it:
    //   worn gear     on the parts it covers
    //   weapon slot   in the right hand when drawn (combat
    //                 stance), on the back when sheathed
    //   held item     the toolbar item, in the right hand
    //                 (not while a weapon is drawn)
    // Cheap; called every frame so changes show at once.
    void refreshMass();

    // Change mode. The combat stance never carries over;
    // inventories are left exactly as they are.
    void setMode(GameMode newMode) {
        mode         = newMode;
        combatStance = false;
    }

    // Water in the watering can (plots it can still water: world/Farms.h)
    int canWater = 0;

    // The lure on the fishing rod (items.toml lure; 0 none) and the bites it has left. Fitted by right clicking one
    // in hand (fitLure); every bite wears it (main.cpp fishingFrame: lureBite), gone at 0. On a server the server's (game/FishRequest.h).
    // Eddie, 2026-12-12: "I want to be able to make a basic lure from an empty can. This should be equipable on a
    // fishing pole. Maybe double the bite chance. They should expire and be destroyed pretty quickly. Maybe after
    // 20 bites"
    uint16_t lure = 0;
    int lureBites = 0;
    // the wait for a bite x this (1: no lure)
    float lureWait() const { return lure ? gItems.get(lure).lureWait : 1.0f; }
    // fit one of 'id' from the pack to the rod: what to say ("" nothing fitted)
    std::string fitLure(uint16_t id);
    // The bait on the hook (items.toml bait; 0 none): one from the pack goes each bite (baitBite) while you have any.
    // Eddie, 2026-12-12: "Bait from fish scraps is a good idea" / "I think bait should favor rare fish. I think a
    // system for fish specific bait may be wanted later"
    uint16_t bait = 0;
    // x each rarity's chance (1s: no bait, or none left in the pack)
    void baitScale(float out[4]) const {
        for (int i = 0; i < 4; i++) out[i] = 1.0f;
        if (!bait || activeInventory().count(bait) < 1) return;
        for (int i = 0; i < 4; i++) out[i] = gItems.get(bait).baitScale[i];
    }
    std::string baitHook(uint16_t id);
    // a fish bit: one bait used; what to say when that was the last ("" otherwise)
    std::string baitBite();
    // a fish bit: the lure wears; what to say when it's done for ("" not yet, or none on)
    std::string lureBite();

    // ── Save / load ───────────────────────────────────────
    // Plain "key=value" lines, written to saves/<world>/
    // player.dat by WorldSaveManager. Unknown keys are
    // ignored, so older and newer saves still load.
    void write(std::ostream& out) const;

    bool read(const std::string& key, const std::string& value);

    // Before a world is opened: a fresh player
    void resetForNewWorld() {
        Player fresh;
        *this = fresh;
    }

private:
    static Inventory makeDevInventory() {
        Inventory inv;
        inv.infinite = true;
        return inv;
    }
};
