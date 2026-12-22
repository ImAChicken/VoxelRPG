#pragma once
#include "../physics/VoxelBall.h"
#include "../entity/Player.h"
#include "../game/ItemRegistry.h"
#include "../game/DropKinds.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// GroundItems — every item lying in a world, waiting to be picked up
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-20. Eddie: "We need a way to drop items. Make sure a
// registry keeps track of items on the ground.")
//
// One per world (GameSession::ground; the Simulation steps it). Anything
// that leaves an item lying about drops it here: chopped wood (Woodcutting),
// a broken chest's contents, a boss's prize, a thrown can, the console's
// `drop`, and a player dropping from their pack (WorldRequest Op::Drop).
//
// Each item on the ground is one record (Item): what it is, how many, its
// kind (data/registry/drops.toml: falls and lies there, or hangs glowing),
// where it is and how it moves, how long it's lain there, and who dropped
// it. How it behaves comes from its kind; the record holds only where that
// has got it. Ground ones fall, bounce and settle (a ball through the
// voxels: physics/VoxelBall.h), slide toward you when you're near and go
// after their kind's life; hanging ones sink to their height over the
// ground and wait.
//
// Picking up: the nearest player with a body inside its kind's reach takes
// it (what fits in their pack). Whoever dropped it can't take it back until
// they've stepped out of its reach once, so it doesn't jump straight back
// into the pack.
//
// Saved with the world (drops.dat, one line an item). On a server the
// records are the server's (Msg::Drops); a client's copy is `mirrored` and
// only follows them. Headless: the world is reached through the solid test.
class GroundItems {
public:
    static constexpr float RADIUS  = 0.6f;
    static constexpr float GRAVITY = 80.0f;
    using SolidFn = std::function<bool(int, int, int)>;

    struct Item {
        glm::vec3 pos{0}, vel{0};
        uint16_t  item = 0;
        int       count = 0;
        float     age = 0.0f;           // s it's lain about
        bool      resting = false;
        uint8_t   kind = 0;             // game/DropKinds.h (0: ground)
        uint32_t  id = 0;
        uint64_t  by = 0;               // the player who dropped it (0: the world); can't take it back yet
        float     probe = 0.0f;         // (one that hangs: s until it looks for the ground again)
        glm::vec3 target{0};            // (mirrored: where the server has it)
    };

    // Something dropped. kind: how it behaves (drops.toml); "": the item's own
    // (items.toml drop_as), else on the ground. away: thrown that way.
    // by: a player dropping it (they don't pick it straight back up).
    void drop(uint16_t item, int count, glm::vec3 at, glm::vec3 away, const std::string& kind = "", uint64_t by = 0);

    // One moved here from another world (a closing pocket or dungeon's: PortalDirector::rescueGround), as it
    // was (its kind, its count), at 'at', thrown along 'away'
    void put(const Item& it, glm::vec3 at, glm::vec3 away);

    // Is the ground under column (x, z) here yet (GameSession sets it: the world's loaded chunks)? An item over
    // ground not loaded waits where it is, or it would fall through the world. Unset: everywhere is
    std::function<bool(int, int)> loaded;
    // Water (GameSession sets it): what hangs, hangs OVER_WATER voxels over its top, not over its bottom, coming up from
    // the deep if that's where it was left (the sea serpent's, killed out in its lake). Unset: none
    std::function<bool(int, int, int)> water;
    static constexpr float OVER_WATER = 2.0f;

    // One tick: move them, and let the players near take them
    //   solid    what they rest on (the world's voxels and the logs)
    //   pickers  the players who may pick up
    void tick(float dt, const SolidFn& solid, const std::vector<Player*>& pickers);
    void tick(float dt, const SolidFn& solid, Player* player) {
        std::vector<Player*> p; if (player) p.push_back(player);
        tick(dt, solid, p);
    }

    // Who picked up what since last asked (Simulation turns these into events)
    struct Pickup { uint64_t player; uint16_t item; int count; };
    std::vector<Pickup> takePickups() { std::vector<Pickup> p; p.swap(pickups); return p; }
    std::string lastPickup;            // "+3 Log"
    float       lastPickupAge = 99.0f;

    // A client's copy of a server's world: the items are the server's, only shown here
    bool mirrored = false;
    void mirror(const std::vector<Item>& now);

    const std::vector<Item>& all() const { return items; }
    size_t size() const { return items.size(); }
    void clear() { items.clear(); pickups.clear(); }

    // drops.dat in the world's folder
    bool save(const std::string& folder) const;
    void load(const std::string& folder);

private:
    std::vector<Item> items;
    std::vector<Pickup> pickups;
    uint32_t nextId = 1;
    uint32_t seed = 977u;

    uint32_t rng() { seed = seed * 1664525u + 1013904223u; return seed >> 8; }
    float frand(float a, float b) { return a + (b - a) * (float)(rng() & 0xFFFF) / 65535.0f; }

    void hang(Item& d, const ::drops::Kind& k, float dt, const SolidFn& solid);
};
