#pragma once
#include "Fishing.h"
#include "Journal.h"
#include "LootTables.h"
#include "WorldActions.h"
#include "../entity/Player.h"
#include <string>

// ══════════════════════════════════════════════════════════
// Fishing on a server (WorldRequest::Op::Fish)
// ══════════════════════════════════════════════════════════
// The rod is the client's: the cast, the bobber, the bite's timing and the
// reel window all run where the player is (game/Fishing.h, main.cpp
// fishingFrame), as in single player. What it changes is the server's: the
// fish in the pack, a chest's loot, a monster out of the water, the
// journal, the bait a bite uses, the lure it wears. So those go to the
// server as this request (Claude, 2026-12-17):
//
//   mode 0  landed: name the catch (catchKey), point the bobber, speed the
//           size, spec the water kind. The server checks the rod is
//           carried, the bobber is in reach and on water, and the catch can
//           live in that water, then gives it (a chest's loot is rolled
//           there, a monster is spawned there) and logs it in the journal.
//   mode 1  a bite: the bait goes, the lure wears.
//   mode 2  fit the lure 'item' to the rod;  mode 3  bait the hook with 'item'.
//
// The client is trusted with which fish bit (it rolled it from the same
// fish.toml); the server only refuses what can't be. Enough for friends
// playing together; a stricter server would roll the catch itself.
namespace fishreq {

inline constexpr float CATCH_EVERY = 1.5f;      // s between catches at the least (a cast, a bite, a reel)

// A catch's name both sides agree on: its item and shown name (fish.toml)
inline std::string catchKey(const fishing::Catch& c) { return c.item + "|" + c.name; }
inline const fishing::Catch* findCatch(const std::string& key) {
    for (const fishing::Catch& c : fishing::gFish.all) if (catchKey(c) == key) return &c;
    return nullptr;
}

inline WorldRequest landed(const fishing::Catch& c, glm::vec3 bobber, float size, const std::string& water) {
    WorldRequest q;
    q.op = WorldRequest::Op::Fish; q.mode = 0;
    q.name = catchKey(c); q.point = bobber; q.speed = size; q.spec = water;
    return q;
}
inline WorldRequest bite() { WorldRequest q; q.op = WorldRequest::Op::Fish; q.mode = 1; return q; }
inline WorldRequest fitLure(uint16_t item) { WorldRequest q; q.op = WorldRequest::Op::Fish; q.mode = 2; q.item = item; return q; }
inline WorldRequest baitHook(uint16_t item) { WorldRequest q; q.op = WorldRequest::Op::Fish; q.mode = 3; q.item = item; return q; }

inline bool carriesRod(const Player& p) {
    for (const ItemStack& s : p.activeInventory().slots)
        if (!s.empty() && gItems.get(s.itemID).tool == ToolKind::FishingRod) return true;
    return p.activeInventory().infinite;
}

// Can this catch live in this water? (fish.toml water: "any" or the kind)
inline bool livesIn(const fishing::Catch& c, const std::string& water) {
    if (c.water.empty()) return true;
    for (const std::string& w : c.water) if (w == "any" || w == water) return true;
    return false;
}

// What landing it does to the player (the monster is the caller's: it
// needs the world). Returns the line to tell them, "" for an ordinary fish
inline std::string give(Player& p, const fishing::Catch& c, float size, const std::string& water, uint32_t seed) {
    std::string said;
    if (c.chest) {
        std::string got;
        for (const auto& [item, count] : gLoot.roll(c.loot, seed)) {
            const ItemDef& d = gItems.get(item);
            if (const int left = p.activeInventory().add(item, count); left > 0)
                said += "no room for " + std::to_string(left) + " " + d.displayName + ": it sank again. ";
            got += (got.empty() ? "" : ", ") + (count > 1 ? std::to_string(count) + " " : std::string()) + d.displayName;
        }
        said = "in the " + (c.name.empty() ? std::string("chest") : c.name) + ": " + (got.empty() ? std::string("nothing") : got) + (said.empty() ? "" : ". " + said);
    } else if (!c.monster()) {
        const uint16_t id = gItems.find(c.item);
        const std::string name = !c.name.empty() ? c.name : id ? gItems.get(id).displayName : std::string("something");
        if (id && p.activeInventory().add(id, 1) > 0) said = "no room for the " + name + ": it slipped back in";
    }
    const float sz = c.sizeHi > 0.0f ? std::clamp(size, c.sizeLo, c.sizeHi) : 0.0f;
    p.journal.log(c, (c.chest || c.monster() || c.junk) ? 0.0f : sz, water);
    return said;
}

} // namespace fishreq
