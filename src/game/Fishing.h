#pragma once
// ══════════════════════════════════════════════════════════
// Fishing — the rod, the bobber, the bite and the reel window
// ══════════════════════════════════════════════════════════
// Eddie, 2026-11-28: something Stardew-like without copying it,
// playable with little focus. With a fishing rod in hand:
//
//   cast      hold use to wind up (the further the harder), let go:
//             the bobber flies on an arc. It lands in water and
//             floats there (bobbing, drifting a little); on ground
//             it's reeled back.
//   wait      little nibbles (twitches, a soft plop) mean nothing;
//             a bite is a hard dip with a splash, a rumble and a
//             ring of ripples. Use within the window hooks it (with
//             "Relaxed fishing" it hooks itself). Use while nothing
//             bites reels in.
//   reel      a fish opens the reel window: a round pool with the
//             fish swimming about in it. The stick (or mouse, or
//             WASD) steers a lit arc round the rim, which follows
//             with some weight (Reel::INERTIA); holding use while the
//             fish is inside the arc fills the catch bar, holding it
//             off the fish drains it, letting go drains it slowly.
//             Full: caught. Empty: it got away. Fish tire as the
//             bar fills (slower, fewer darts).
//   junk      (a boot, driftwood) comes straight up, no window.
//
// Which fish: data/registry/fish.toml by the water (sea, lake, river,
// swamp, spring, the sky world's pools: waterKind) and the time of
// day. Pure logic, no drawing: main.cpp draws the bobber and line,
// ui/FishingView.h the window; tests/fishing_test.cpp drives it.
// On a server the rod still runs here; what it lands goes to the server (game/FishRequest.h).
#include <toml++/toml.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <random>
#include <cctype>
#include <string>
#include <vector>

namespace fishing {

// ── fish.toml ─────────────────────────────────────────────
struct Fight {
    float speed = 0.54f, dart = 0.25f, pause = 0.15f, arc = 60.0f, fill = 0.22f, drain = 0.18f, pull = 0.0f;
};
// Where the bobber landed, read once (main.cpp fishSpot): the water
// kind, the biome under it (its name and group as keys: "forest_lake",
// "water"), the fishing tags of blocks round it (blocks.toml fish_tag),
// and the time
struct Spot {
    std::string water = "lake", biome, group;
    std::vector<std::string> tags;
    bool night = false;
    int tier = 0;                     // how far up a climb (the River Valley: 1..4; 0 elsewhere)
    std::vector<std::string> out;     // the kinds of NPC up and about here (a [[monster]] marked `one` doesn't bite while it's one)
    std::string lake;                 // which lake (the Vertical Slice: starter, big, mystery, lake1..3; "" elsewhere)
    bool tagged(const std::string& t) const { for (const std::string& x : tags) if (x == t) return true; return false; }
};
// A biome's name as a key: "Forest lake" -> "forest_lake"
inline std::string biomeKey(const std::string& name) {
    std::string k;
    for (char c : name) k += c == ' ' ? '_' : (char)std::tolower((unsigned char)c);
    return k;
}

struct Catch {
    std::string item;                 // items.toml name (a chest: what the card calls it)
    std::string name;                 // shown (empty: the item's display name)
    std::string family;               // trout, carp … (bait and the journal, later)
    std::vector<std::string> water;   // "any" matches everything
    std::vector<std::string> biomes;  // empty: any; else a biome's key or group (fishing::biomeKey)
    std::vector<std::string> tags;    // a tagged spot's (blocks.toml fish_tag): only there, and there it takes over
    std::vector<int> tiers;           // empty: anywhere; else only this high up a climb (Spot::tier)
    std::vector<std::string> lakes;   // empty: anywhere; else only in these lakes (Spot::lake). In a lake that has
                                      // its own table, only fish listing it bite there (junk and chests still can)
    std::string time = "any";         // day, night, any
    float weight = 1.0f;
    std::string rarity = "common";
    float sizeLo = 0.0f, sizeHi = 0.0f;
    bool junk = false;
    bool chest = false;               // [[chest]]: on the bottom, pulled in; rolls 'loot'
    std::string loot;                 // a chest's loot table (loot.toml)
    std::string npc;                  // [[monster]]: reeled in like a fish, it comes out of the water as this NPC (npcs.toml)
    bool monster() const { return !npc.empty(); }
    bool straight = false;            // reel = false: up it comes as it's hooked, no reel window
    bool one = false;                 // one = true: only one of it at a time
    Fight fight;
    bool fits(const Spot& s) const;
    bool fits(const std::string& kind, bool night) const { Spot s; s.water = kind; s.night = night; return fits(s); }
};

class Table {
public:
    static constexpr const char* PATH = "data/registry/fish.toml";
    std::vector<Catch> all;
    Fight defaults;
    float waitLo = 4.0f, waitHi = 14.0f, window = 1.0f;
    int nibbles = 3;

    bool load(const char* path = PATH);
    // What bites at this spot (null: nothing lives there). A tagged
    // spot's own entries take over when it has any; else the biome's
    // and the water's
    // which rarity (0 common, 1 uncommon, 2 rare, 3 legendary; junk and the rest 0)
    static int rarityIndex(const Catch& c) {
        if (c.junk || c.chest || c.monster()) return 0;
        return c.rarity == "uncommon" ? 1 : c.rarity == "rare" ? 2 : c.rarity == "legendary" ? 3 : 0;
    }
    // scale: x each rarity's weight (bait on the hook: ItemDef::baitScale; null none)
    const Catch* pick(const Spot& s, std::mt19937& rng, const float* scale = nullptr) const;
    const Catch* pick(const std::string& kind, bool night, std::mt19937& rng) const { Spot s; s.water = kind; s.night = night; return pick(s, rng); }
    std::vector<const Catch*> fitting(const Spot& s) const;

private:
    static Fight fightFrom(const toml::table& t, Fight f);
};
inline Table gFish;

// ── The reel window ───────────────────────────────────────
// A pool of radius 1, angles screen-wise (0 = right, + = down). The
// prototype's rules (ROADMAP "Fishing mini-game")
struct Reel {
    static constexpr float INERTIA = 0.70f;      // how heavily the arc follows the stick (0 snaps)
    static constexpr float START   = 0.30f;      // the catch bar at the start
    static constexpr float IDLE_DRAIN = 0.02f;   // per s, not reeling
    static constexpr float EDGE = 0.86f;         // how far out the fish swims (of the radius)

    Fight f;
    float sizeSlow = 1.0f;          // a big one of its kind fills slower (× fill)
    bool relaxed = false;           // Settings: wider arc, faster fill, no idle drain, the arc leans toward the fish
    bool eighths = false;           // Settings: the arc snaps to eighths instead of following
    // state
    float arcA = -1.5708f, arcV = 0.0f, target = -1.5708f;
    glm::vec2 fish{ 0.3f, 0.0f };
    float dir = 0.0f, turn = 0.0f, dartLeft = 0.0f, pauseLeft = 0.0f, next = 0.0f;
    float pullDir = 0.0f, pullNext = 0.0f;
    float bar = START;
    bool  inArc = false, reeling = false;
    int   result = 0;               // 0 going, 1 caught, -1 got away
    // a chest: it lies on the bottom; reeling with the arc on it drags
    // it in toward the middle as the bar fills; off the arc it doesn't
    // move, let go and it settles back. 'fish' is where it lies
    bool  chest = false;
    glm::vec2 chestFrom{ 0.7f, 0.0f };
    static constexpr float CHEST_START = 0.12f, CHEST_SETTLE = 0.05f;

    static float wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
    float arcHalf() const {
        if (eighths) return 3.14159265f / 8.0f;
        return glm::radians(f.arc * (relaxed ? 1.35f : 1.0f)) * 0.5f;
    }
    float fishAngle() const { return std::atan2(fish.y, fish.x); }

    // stick: the direction steered (length 0: none). hold: reel held
    void update(float dt, glm::vec2 stick, bool hold, std::mt19937& rng);
    void updateChest(float dt, glm::vec2 stick, bool hold);
};

// ── The rod: a cast from wind-up to catch ─────────────────
// What the rod needs from the world
struct World {
    std::function<bool(glm::ivec3)> solid;       // can the bobber hit it
    std::function<bool(glm::ivec3)> water;       // is it water
    std::function<std::string(glm::vec3)> kind;  // sea, lake, river … where it landed
    std::function<Spot(glm::vec3)> spot;         // the whole spot (else kind): the biome, tags
    bool night = false;
};

// Things that happened this update (sounds, rumble, words)
enum class Event : uint8_t { None, Cast, Land, Clunk, Nibble, Bite, Missed, Hooked, Caught, Escaped, Junk, ReeledIn, NothingHere };

struct Rod {
    enum class Phase : uint8_t { Idle, Winding, Flying, Waiting, Bite, Reeling, Done };
    static constexpr float GRAVITY  = 60.0f;     // vox/s² on the bobber
    static constexpr float SPEED_LO = 24.0f, SPEED_HI = 70.0f;   // its throw speed, wound up not at all .. fully
    static constexpr float WIND_TIME = 1.0f;     // s to wind up fully
    static constexpr float MAX_LINE = 140.0f;    // voxels: further and the line comes in
    static constexpr float DONE_TIME = 1.6f;     // s the end (caught / got away) shows

    Phase phase = Phase::Idle;
    float wind = 0.0f;                  // 0..1 wound up
    glm::vec3 bobber{ 0.0f }, vel{ 0.0f };
    float surface = 0.0f;               // the water's top under the bobber
    float t = 0.0f;                     // s in this phase
    float biteAt = 0.0f, nibbleAt = 0.0f;
    int   nibblesLeft = 0;
    float dip = 0.0f;                   // how far the bobber is pulled under (drawing)
    std::string kind;                   // the water it's in
    Spot spot;                          // where it landed (what bites: Table::pick)
    const Catch* hooked = nullptr;
    float size = 0.0f;                  // inches, the hooked one's
    Reel reel;
    bool  caught = false;               // how it ended (Done)
    float waitScale = 1.0f;             // the wait for a bite x this (a lure: Player::lureWait; main.cpp sets it)
    float rareScale[4] = { 1.0f, 1.0f, 1.0f, 1.0f };   // x each rarity's chance (bait: Player::baitScale; main.cpp sets it)
    std::mt19937 rng{ 12345 };

    bool active() const { return phase != Phase::Idle; }
    bool reeling() const { return phase == Phase::Reeling; }

    // press: use pressed this frame; hold: held. from / dir: the rod's
    // tip and where the body looks. relaxed / eighths: the settings
    Event update(float dt, bool press, bool hold, glm::vec3 from, glm::vec3 look, glm::vec2 stick,
                 const World& w, bool relaxed, bool eighths);
    void cancel() { phase = Phase::Idle; hooked = nullptr; dip = 0.0f; }

private:
    void startWaiting(const World& w);
    bool anythingHere(const World& w) const {
        Spot s = spot; s.night = w.night;
        return !gFish.fitting(s).empty();
    }
    Event hook(bool relaxed, bool eighths);
};

// Which water this is, from the island's biome and the shape of the
// water round it. The biome names a sea, lake, river or swamp; open
// ground cut by water (a river through plains) is told by how much
// of the surface round the bobber is water: a lot, a lake; a strip, a
// river. sea: at sea level
inline std::string waterKindFor(const std::string& biomeKind, int surfaceY, int seaLevel, float waterShare) {
    if (!biomeKind.empty()) return biomeKind;
    if (seaLevel > 0 && std::abs(surfaceY - seaLevel) <= 1) return "sea";
    return waterShare < 0.45f ? "river" : "lake";
}

} // namespace fishing
