#pragma once
// ══════════════════════════════════════════════════════════
// Respawn — dying, being revived, and where you come back
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-16: "we don't want to drop items yet. Players should
// have a 30 second countdown and have an option to respawn now. This
// gives an opportunity for another player or effect to heal. If a player
// came through a portal and has not interacted with a bonfire, the player
// should respawn at the portal. Otherwise, they should have an option to
// choose the last bonfire or the last portal. The last bonfire can be a
// bonfire in any world unless the world was an instance that has been
// destroyed and just revert to spawning at the portal." And: once the 30 s
// are up the body can't be revived, but nothing forces a respawn.
//
//   dying       nothing is lost. For REVIVE_WINDOW s a heal brings the body
//               back up where it lies (a heal spell from anyone: SpellSystem
//               ::apply; Human::canRevive). After that only a respawn
//   respawning  only when the player picks a spot (the death menu: main.cpp
//               in single player, Msg::Respawn on a server). The spots:
//                 the last portal  where you last came out of a portal (or
//                                  used one) — the world's own spawn when
//                                  you haven't (a world you started in)
//                 the last bonfire where you last rested at a bonfire, in any
//                                  world — unless that world was an
//                                  instance and it's gone (world/Realm.h)
//                 the last bed     the same, for the last bed slept in (Eddie,
//                                  2026-12-16: "Beds should be a third option")
//   saved       with the player (Player::write: respawn_bonfire,
//               respawn_bed, respawn_portal), so they hold across worlds and sessions
//
// No OpenGL here: the server and the tests use it (respawn_test).

#include <glm/glm.hpp>
#include <functional>
#include <iosfwd>
#include <string>
#include <vector>

namespace respawn {

constexpr float REVIVE_WINDOW = 30.0f;   // s a dead body can be healed back up

// A place to come back to: a world (its name: "<main>" or "<main>/instances/<id>") and where in it
struct Spot {
    std::string world;
    glm::vec3   pos{ 0.0f };
    std::string what;               // what it is, for the menu ("Bonfire", "Double Bed"; "" for a portal)
    bool        ground = false;     // pos is only x, z (a world's own spawn): stand on the ground there
    bool set() const { return !world.empty(); }
};

// The player's three (Player::respawnAt)
struct Points {
    Spot bonfire;                   // the last bonfire rested at
    Spot bed;                       // the last bed slept in
    Spot portal;                    // the last portal come out of or used
    // The last bonfire rested at in each world (the start menu sits you there: game/Wake.h), the latest last. At most FIRES
    static constexpr size_t FIRES = 24;
    std::vector<Spot> fires;
    void restedAt(const Spot& fire);                               // a bonfire: the last one, and that world's
    const Spot* fireIn(const std::string& world) const { for (const Spot& f : fires) if (f.world == world) return &f; return bonfire.world == world && bonfire.set() ? &bonfire : nullptr; }
    void write(std::ostream& out) const;
    bool read(const std::string& key, const std::string& value);   // true: one of these keys
};

enum class Where : uint8_t { Bonfire, Portal, Bed };
inline const char* key(Where w) { return w == Where::Bonfire ? "bonfire" : w == Where::Bed ? "bed" : "portal"; }

// A choice on the death menu
struct Option {
    Where       where = Where::Portal;
    Spot        spot;
    std::string label;              // "Respawn at the bonfire (Undead Crypt)"
};

// What the player can pick: the portal, then the bonfire, then the bed (each when it's there):
//   here       the world the player is in
//   fallback   where "the portal" is when there's no portal spot (or its world is gone): the world's own spawn
//              (or the main world's gate, when 'here' is going)
//   alive      is that world still there (an instance can be gone)
//   label      a world's name for people ("Undead Crypt"); "" for the world you're in
std::vector<Option> options(const Points& p, const std::string& here, const Spot& fallback,
                            const std::function<bool(const std::string&)>& alive,
                            const std::function<std::string(const std::string&)>& label);

// The menu's line under "YOU DIED": how long the body can still be revived, or that it can't
std::string reviveLine(float deadFor);

// ── On the wire (Msg::Respawn) ────────────────────────────
// Server → client, when the player dies (and when the choices change):
//   option <portal|bonfire|bed> <label>     (one line each)
//   dead <s since dying>
// Client → server: "portal", "bonfire" or "bed"
std::string writeOptions(const std::vector<Option>& o, float deadFor);
struct Remote { std::vector<std::pair<Where, std::string>> options; float deadFor = 0.0f; };
Remote readOptions(const std::string& text);

} // namespace respawn
