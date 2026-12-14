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
// Single player for now (on a server the catch would need the server).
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
    Fight fight;
    bool fits(const Spot& s) const {
        if (time == "day" && s.night) return false;
        if (time == "night" && !s.night) return false;
        if (!tags.empty()) {                                        // only at a spot with its tag
            bool any = false;
            for (const std::string& t : tags) any = any || s.tagged(t);
            if (!any) return false;
        }
        if (!tiers.empty() && std::find(tiers.begin(), tiers.end(), s.tier) == tiers.end()) return false;
        if (!lakes.empty() && std::find(lakes.begin(), lakes.end(), s.lake) == lakes.end()) return false;
        if (lakes.empty() && !s.lake.empty() && !junk && !chest && npc.empty()) return false;   // (a lake with its own fish: only those)
        if (!biomes.empty()) {
            bool any = false;
            for (const std::string& b : biomes) any = any || b == s.biome || b == s.group;
            if (!any) return false;
        }
        for (const std::string& w : water) if (w == "any" || w == s.water) return true;
        return false;
    }
    bool fits(const std::string& kind, bool night) const { Spot s; s.water = kind; s.night = night; return fits(s); }
};

class Table {
public:
    static constexpr const char* PATH = "data/registry/fish.toml";
    std::vector<Catch> all;
    Fight defaults;
    float waitLo = 4.0f, waitHi = 14.0f, window = 1.0f;
    int nibbles = 3;

    bool load(const char* path = PATH) {
        try {
            auto tbl = toml::parse_file(path);
            Fight d;
            if (auto* r = tbl["reel"].as_table()) d = fightFrom(*r, d);
            if (auto* b = tbl["bite"].as_table()) {
                if (auto* w = (*b)["wait"].as_array(); w && w->size() == 2) {
                    waitLo = (float)(*w)[0].value_or(4.0); waitHi = (float)(*w)[1].value_or(14.0);
                }
                window = (float)(*b)["window"].value_or((double)window);
                nibbles = (int)(*b)["nibbles"].value_or((int64_t)nibbles);
            }
            std::vector<Catch> out;
            for (const char* key : { "fish", "junk", "chest", "monster" }) {
                auto* arr = tbl[key].as_array();
                if (!arr) continue;
                for (auto& node : *arr) {
                    auto* t = node.as_table();
                    if (!t) continue;
                    Catch c;
                    c.junk = std::string(key) == "junk";
                    c.chest = std::string(key) == "chest";
                    c.item = (*t)["item"].value_or(std::string(c.chest ? "chest" : ""));
                    if (std::string(key) == "monster") c.npc = (*t)["npc"].value_or(std::string());
                    if (c.item.empty() && c.npc.empty()) continue;
                    c.name = (*t)["name"].value_or(std::string());
                    c.family = (*t)["family"].value_or(std::string());
                    c.loot = (*t)["loot"].value_or(std::string());
                    if (auto* b = (*t)["biomes"].as_array()) for (auto& x : *b) c.biomes.push_back(x.value_or(std::string()));
                    if (auto* g = (*t)["tags"].as_array()) for (auto& x : *g) c.tags.push_back(x.value_or(std::string()));
                    if (auto* g = (*t)["tiers"].as_array()) for (auto& x : *g) c.tiers.push_back((int)x.value_or(0));
                    if (auto* g = (*t)["lakes"].as_array()) for (auto& x : *g) c.lakes.push_back(x.value_or(std::string()));
                    if (auto* w = (*t)["water"].as_array())
                        for (auto& x : *w) c.water.push_back(x.value_or(std::string()));
                    if (c.water.empty()) c.water.push_back("any");
                    c.time = (*t)["time"].value_or(std::string("any"));
                    c.weight = std::max(0.0f, (float)(*t)["weight"].value_or(1.0));
                    c.rarity = (*t)["rarity"].value_or(std::string("common"));
                    if (auto* s = (*t)["size"].as_array(); s && s->size() == 2) {
                        c.sizeLo = (float)(*s)[0].value_or(0.0); c.sizeHi = (float)(*s)[1].value_or(0.0);
                    }
                    c.fight = fightFrom(*t, d);
                    out.push_back(std::move(c));
                }
            }
            defaults = d;
            all = std::move(out);
            return true;
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
    }
    // What bites at this spot (null: nothing lives there). A tagged
    // spot's own entries take over when it has any; else the biome's
    // and the water's
    // which rarity (0 common, 1 uncommon, 2 rare, 3 legendary; junk and the rest 0)
    static int rarityIndex(const Catch& c) {
        if (c.junk || c.chest || c.monster()) return 0;
        return c.rarity == "uncommon" ? 1 : c.rarity == "rare" ? 2 : c.rarity == "legendary" ? 3 : 0;
    }
    // scale: x each rarity's weight (bait on the hook: ItemDef::baitScale; null none)
    const Catch* pick(const Spot& s, std::mt19937& rng, const float* scale = nullptr) const {
        std::vector<const Catch*> fit = fitting(s);
        auto w = [&](const Catch* c) { return c->weight * (scale ? scale[rarityIndex(*c)] : 1.0f); };
        float total = 0.0f;
        for (const Catch* c : fit) total += w(c);
        if (total <= 0.0f) return nullptr;
        float r = std::uniform_real_distribution<float>(0.0f, total)(rng);
        for (const Catch* c : fit) if ((r -= w(c)) <= 0.0f) return c;
        return fit.back();
    }
    const Catch* pick(const std::string& kind, bool night, std::mt19937& rng) const { Spot s; s.water = kind; s.night = night; return pick(s, rng); }
    std::vector<const Catch*> fitting(const Spot& s) const {
        std::vector<const Catch*> out, tagged;
        for (const Catch& c : all) {
            if (!c.fits(s)) continue;
            out.push_back(&c);
            if (!c.tags.empty()) tagged.push_back(&c);
        }
        return tagged.empty() ? out : tagged;
    }

private:
    static Fight fightFrom(const toml::table& t, Fight f) {
        f.speed = (float)t["speed"].value_or((double)f.speed);
        f.dart  = std::clamp((float)t["dart"].value_or((double)f.dart), 0.0f, 1.0f);
        f.pause = std::clamp((float)t["pause"].value_or((double)f.pause), 0.0f, 1.0f);
        f.arc   = std::clamp((float)t["arc"].value_or((double)f.arc), 15.0f, 180.0f);
        f.fill  = std::max(0.01f, (float)t["fill"].value_or((double)f.fill));
        f.drain = std::max(0.0f, (float)t["drain"].value_or((double)f.drain));
        f.pull  = std::clamp((float)t["pull"].value_or((double)f.pull), 0.0f, 1.0f);
        return f;
    }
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
    void update(float dt, glm::vec2 stick, bool hold, std::mt19937& rng) {
        if (result != 0) return;
        dt = std::clamp(dt, 0.0f, 0.05f);
        if (chest) { updateChest(dt, stick, hold); return; }
        auto uni = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        reeling = hold;
        if (glm::length(stick) > 0.35f) target = std::atan2(stick.y, stick.x);
        // the relaxed setting leans the arc toward the fish
        if (relaxed) target += wrap(fishAngle() - target) * std::min(1.0f, dt * 1.2f);
        // the fish drags the arc about (pull)
        pullNext -= dt;
        if (pullNext <= 0.0f) { pullNext = uni(1.2f, 2.8f); pullDir = uni(-1.0f, 1.0f); }
        if (eighths) {
            arcA = std::round(target / (3.14159265f / 4.0f)) * (3.14159265f / 4.0f);
            arcV = 0.0f;
        } else {
            const float k = 1.0f - INERTIA;
            const float stiff = 8.0f + k * 60.0f, damp = 2.0f * std::sqrt(stiff) * 0.9f;
            float d = wrap(target - arcA);
            arcV += (d * stiff - arcV * damp + pullDir * f.pull * 6.0f) * dt;
            arcA = wrap(arcA + arcV * dt);
        }
        // the fish: swims, turns, darts, pauses; tires as the bar fills
        const float tired = 1.0f - 0.35f * bar;
        if (pauseLeft > 0.0f) pauseLeft -= dt;
        else {
            next -= dt;
            if (next <= 0.0f) {
                next = uni(0.4f, 1.3f);
                turn = uni(-1.5f, 1.5f);
                if (uni(0.0f, 1.0f) < f.dart * (1.0f - 0.5f * bar)) {
                    dartLeft = 0.35f;
                    dir += (uni(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f) * uni(1.2f, 2.7f);
                } else if (uni(0.0f, 1.0f) < f.pause) pauseLeft = uni(0.4f, 1.0f);
            }
            const float sp = f.speed * tired * (dartLeft > 0.0f ? 2.6f : 1.0f);
            dartLeft = std::max(0.0f, dartLeft - dt);
            dir += turn * dt;
            fish += glm::vec2(std::cos(dir), std::sin(dir)) * sp * dt;
            float r = glm::length(fish);
            if (r > EDGE) {
                fish *= EDGE / r;
                dir = std::atan2(-fish.y, -fish.x) + uni(-0.5f, 0.5f);
            }
        }
        // the catch bar
        inArc = std::fabs(wrap(fishAngle() - arcA)) <= arcHalf() || glm::length(fish) < 0.1f;
        const float fill = f.fill * sizeSlow * (relaxed ? 1.4f : 1.0f);
        if (hold) bar += (inArc ? fill : -f.drain) * dt;
        else if (!relaxed) bar -= IDLE_DRAIN * dt;
        bar = std::clamp(bar, 0.0f, 1.0f);
        if (bar >= 1.0f) result = 1;
        else if (bar <= 0.0f) result = -1;
    }
    void updateChest(float dt, glm::vec2 stick, bool hold) {
        reeling = hold;
        if (glm::length(stick) > 0.35f) target = std::atan2(stick.y, stick.x);
        if (relaxed) target += wrap(fishAngle() - target) * std::min(1.0f, dt * 1.2f);
        if (eighths) { arcA = std::round(target / (3.14159265f / 4.0f)) * (3.14159265f / 4.0f); arcV = 0.0f; }
        else {
            const float k = 1.0f - INERTIA;
            const float stiff = 8.0f + k * 60.0f, damp = 2.0f * std::sqrt(stiff) * 0.9f;
            arcV += (wrap(target - arcA) * stiff - arcV * damp) * dt;
            arcA = wrap(arcA + arcV * dt);
        }
        inArc = std::fabs(wrap(fishAngle() - arcA)) <= arcHalf() || glm::length(fish) < 0.1f;
        const float fill = f.fill * (relaxed ? 1.4f : 1.0f);
        if (hold && inArc) bar += fill * dt;
        else if (!hold && !relaxed) bar -= CHEST_SETTLE * dt;      // it settles back
        bar = std::clamp(bar, 0.0f, 1.0f);
        const float pulled = std::max(0.0f, (bar - CHEST_START) / (1.0f - CHEST_START));
        fish = chestFrom * (1.0f - 0.92f * pulled);                 // dragged in toward the middle (where it lay: at the start)
        if (bar >= 1.0f) result = 1;
        else if (bar <= 0.0f) result = -1;
    }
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
                 const World& w, bool relaxed, bool eighths) {
        t += dt;
        auto uni = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        switch (phase) {
        case Phase::Idle:
            if (press) { phase = Phase::Winding; wind = 0.0f; t = 0.0f; }
            return Event::None;
        case Phase::Winding:
            wind = std::min(1.0f, wind + dt / WIND_TIME);
            if (!hold) {
                glm::vec3 d = glm::normalize(glm::vec3(look.x, std::max(look.y, -0.2f) + 0.55f, look.z));
                bobber = from;
                vel = d * glm::mix(SPEED_LO, SPEED_HI, wind);
                phase = Phase::Flying; t = 0.0f;
                return Event::Cast;
            }
            return Event::None;
        case Phase::Flying: {
            // small steps, so it can't pass through a block
            const int steps = std::max(1, (int)std::ceil(glm::length(vel) * dt / 0.5f));
            const float h = dt / (float)steps;
            for (int i = 0; i < steps; i++) {
                vel.y -= GRAVITY * h;
                glm::vec3 nxt = bobber + vel * h;
                glm::ivec3 c = glm::ivec3(glm::floor(nxt));
                if (w.water && w.water(c)) {
                    // float on top of the water there
                    glm::ivec3 top = c;
                    for (int k = 0; k < 64 && w.water(top + glm::ivec3(0, 1, 0)); k++) top.y++;
                    surface = (float)top.y + 1.0f;
                    bobber = glm::vec3(nxt.x, surface, nxt.z);
                    vel = glm::vec3(0.0f);
                    if (w.spot) spot = w.spot(bobber);
                    else { spot = Spot(); spot.water = w.kind ? w.kind(bobber) : std::string("lake"); }
                    spot.night = w.night;
                    kind = spot.water;
                    startWaiting(w);
                    return hooked == nullptr && !anythingHere(w) ? Event::NothingHere : Event::Land;
                }
                if (w.solid && w.solid(c)) { phase = Phase::Done; caught = false; hooked = nullptr; t = DONE_TIME - 0.5f; return Event::Clunk; }
                bobber = nxt;
            }
            if (t > 3.0f) { phase = Phase::Done; caught = false; hooked = nullptr; t = DONE_TIME - 0.5f; return Event::Clunk; }
            return Event::None;
        }
        case Phase::Waiting: {
            bobber.y = surface + 0.1f + 0.12f * std::sin(t * 2.4f);
            dip = std::max(0.0f, dip - dt * 3.0f);
            if (glm::length(bobber - from) > MAX_LINE) { phase = Phase::Idle; return Event::ReeledIn; }
            if (press) { phase = Phase::Idle; return Event::ReeledIn; }
            if (nibblesLeft > 0 && t >= nibbleAt) {
                nibblesLeft--;
                nibbleAt = t + uni(0.8f, 2.5f);
                dip = 0.35f;
                return Event::Nibble;
            }
            if (t >= biteAt) {
                spot.night = w.night;
                const Catch* c = gFish.pick(spot, rng, rareScale);
                if (!c) { biteAt = t + 1e9f; return Event::None; }      // (nothing lives here)
                hooked = c;
                phase = Phase::Bite; t = 0.0f; dip = 1.0f;
                return Event::Bite;
            }
            return Event::None;
        }
        case Phase::Bite:
            bobber.y = surface - 0.5f;
            if (press || (relaxed && t > 0.35f)) return hook(relaxed, eighths);   // (relaxed: it hooks itself, a beat after the dip)
            if (t > gFish.window) {
                // it got off: wait for another
                hooked = nullptr;
                startWaiting(w);
                return Event::Missed;
            }
            return Event::None;
        case Phase::Reeling:
            reel.update(dt, stick, hold, rng);
            bobber.y = surface - 0.3f + 0.2f * std::sin(t * 9.0f);
            if (reel.result != 0) {
                caught = reel.result > 0;
                phase = Phase::Done; t = 0.0f;
                return caught ? Event::Caught : Event::Escaped;
            }
            return Event::None;
        case Phase::Done:
            if (t > DONE_TIME) { phase = Phase::Idle; hooked = nullptr; }
            return Event::None;
        }
        return Event::None;
    }
    void cancel() { phase = Phase::Idle; hooked = nullptr; dip = 0.0f; }

private:
    void startWaiting(const World& w) {
        (void)w;
        auto uni = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        phase = Phase::Waiting; t = 0.0f; dip = 0.0f;
        biteAt = uni(gFish.waitLo, std::max(gFish.waitLo, gFish.waitHi)) * std::clamp(waitScale, 0.05f, 1.0f);
        nibblesLeft = std::uniform_int_distribution<int>(0, std::max(0, gFish.nibbles))(rng);
        nibbleAt = uni(1.0f, std::max(1.5f, biteAt - 0.8f));
    }
    bool anythingHere(const World& w) const {
        Spot s = spot; s.night = w.night;
        return !gFish.fitting(s).empty();
    }
    Event hook(bool relaxed, bool eighths) {
        if (!hooked) { phase = Phase::Idle; return Event::None; }
        size = std::uniform_real_distribution<float>(hooked->sizeLo, std::max(hooked->sizeLo, hooked->sizeHi))(rng);
        if (hooked->junk) { phase = Phase::Done; caught = true; t = 0.0f; return Event::Junk; }
        reel = Reel();
        reel.f = hooked->fight;
        reel.relaxed = relaxed;
        reel.eighths = eighths;
        // the bigger of its kind, the slower the bar fills (down to ×0.7)
        float span = hooked->sizeHi - hooked->sizeLo;
        reel.sizeSlow = span > 0.0f ? 1.0f - 0.3f * (size - hooked->sizeLo) / span : 1.0f;
        reel.dir = std::uniform_real_distribution<float>(-3.14159f, 3.14159f)(rng);
        if (hooked->chest) {
            // it lies out on the bottom somewhere; it starts nearly let go
            reel.chest = true;
            const float a = reel.dir, r = std::uniform_real_distribution<float>(0.55f, 0.78f)(rng);
            reel.chestFrom = glm::vec2(std::cos(a), std::sin(a)) * r;
            reel.fish = reel.chestFrom;
            reel.bar = Reel::CHEST_START;
            reel.arcA = reel.target = a + 3.14159f;                 // (the arc starts across from it)
        }
        phase = Phase::Reeling; t = 0.0f;
        return Event::Hooked;
    }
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
