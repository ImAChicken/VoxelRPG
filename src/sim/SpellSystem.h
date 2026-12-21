#pragma once
// ══════════════════════════════════════════════════════════
// SpellSystem — spells happening (game/Spells.h has what they are)
// ══════════════════════════════════════════════════════════
// The C++ side of spells.toml, written once: every spell is these
// parts put together.
//   Deliveries (where it goes, at the cast's moment)
//     self        on the caster
//     touch       the nearest enemy in front, within range and arc
//     cone        everyone in front within range and arc (falloff)
//     projectile  bolts: count of them fanned by spread; speed,
//                 gravity, homing, bounces off walls, pierce bodies
//     beam        instant, straight along the aim to range: the first
//                 body (pierce: more); a channel repeats it
//     area        a circle out where you aim (or round you: at = "self")
//                 that goes off every 'every' s for 'duration' (0: once)
//     wall        across the way, range out: a structure (place, the
//                 world sets it down and takes it away), and/or a strip
//                 that does its effects to whoever is in it
//     rune        laid on the ground; armed after a moment, the first
//                 enemy over it sets it off (its on_hit spell, or its
//                 effects round it)
//     (an area, a wall's strip and a rune are ground effects, game/
//     GroundEffects.h `spell:<id>`, run by Simulation::runGroundEffects,
//     which calls back here for what they do: zoneAct, zoneEnd)
//     summon      npcs.toml types that fight for the caster a while
//   Effects (to each body it reaches; power: a charge's strength;
//   falloff toward a cone's / area's edge)
//     damage (a type, less what the body resists), push / pull,
//     poise, status, heal, ward, place, blink, light
//   Uses: a charge's power comes with the cast; a channel repeats the
//   delivery every 'every' s while held, draining stamina; a toggle
//   turns an aura on (its effects round the caster every 'every' s,
//   draining stamina) or off. Cooldowns start at the cast.
//   Triggers: on_hit / on_expire cast another spell from where it
//   happened (castAt; at most a few deep).
// The simulation is the world it works in (SpellWorld): who's who,
// hits, lines of sight, structures set down, summons, events.
// Deterministic, so a server runs it like everything else.
// (Claude, 2026-11-25, ROADMAP "Then: spell groundwork")
#include "../game/Spells.h"
#include "../entity/Human.h"
#include "../game/CombatHits.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

// What a spell asks of the world it's in (the Simulation)
struct SpellWorld {
    virtual ~SpellWorld() = default;
    virtual Human* spellBody(uint64_t id) = 0;
    virtual const std::vector<Human*>& spellBodies() = 0;        // every body this tick
    virtual bool spellEnemy(const Human& caster, const Human& b) = 0;
    virtual bool spellAlly(const Human& caster, const Human& b) = 0;
    // a hit by a spell (damage, poise): its events, aggro, kills
    virtual void spellHit(uint64_t from, Human& b, float damage, float poise, bool knockdown, glm::vec3 at, glm::vec3 dir, float knock, float lift) = 0;
    virtual bool spellClear(glm::vec3 a, glm::vec3 b) = 0;       // no solid voxel between
    virtual bool spellSolid(int x, int y, int z) = 0;
    virtual bool spellRoom(glm::vec3 feet, float radius, float height) = 0;   // a body fits there
    virtual void spellPlace(uint64_t owner, const std::string& structure, glm::vec3 at, glm::ivec3 voxel, int rot) = 0;
    virtual void spellSummon(const std::string& type, glm::vec3 at, glm::vec3 facing, uint64_t summoner, float life) = 0;
    // leave a ground effect (ground_effects.toml) on the ground at 'at'; depth: a spell's zone's trigger depth
    virtual void spellGround(const std::string& id, uint64_t owner, glm::vec3 at, glm::vec3 facing, float power, int depth = 0) = 0;
    // stage: SpellSystem::Stage; for the look (particles, sounds)
    virtual void spellFx(const spell::Def& d, uint8_t stage, glm::vec3 at, glm::vec3 dir, uint64_t a, uint64_t b) = 0;
    // For a server's clients (SpellSystem::show): a delivery made (from, its aim, where it went: a beam's
    // end, an area's / rune's / wall's spot; child: a trigger's; first: its first bolt's id),
    // and a bolt gone (hit, ran out). (Zones reach clients as ground effects: Msg::Ground)
    virtual void spellCast(const spell::Def&, uint64_t /*owner*/, glm::vec3 /*from*/, glm::vec3 /*dir*/, glm::vec3 /*at*/,
                           float /*power*/, bool /*child*/, uint32_t /*first*/) {}
    virtual void spellGone(const spell::Def&, uint64_t /*owner*/, uint32_t /*id*/, glm::vec3 /*at*/) {}
};

class SpellSystem {
public:
    // a status from outside a spell (a burning weapon's hit: sim/Simulation.h)
    static void giveStatus(Human& t, spell::Status s, float time, float amount, uint64_t from) { addStatus(t, s, time, amount, from); }
    enum Stage : uint8_t { Cast, Hit, Tick, Expire, AuraOn, AuraOff, Light };
    static constexpr int MAX_DEPTH = 4;            // triggers starting triggers, at most
    static constexpr float TOUCH_REACH = 9.0f;     // vox: a touch's reach when its range is longer
    static constexpr float DOT_EVERY = 1.0f;       // s between a burn's / poison's hurts
    static constexpr float STEP = 0.5f;            // vox: how finely paths are checked

    struct Bolt {
        uint32_t id = 0;
        const spell::Def* d = nullptr;
        uint64_t owner = 0;
        glm::vec3 pos{ 0.0f }, vel{ 0.0f };
        float travelled = 0.0f, power = 1.0f;
        int bounces = 0, pierce = 0, depth = 0;
        std::vector<uint64_t> passed;
        bool ghost = false;             // a server's, copied in (show): flies and is drawn, reaches nothing
        uint32_t server = 0;            // … its id there (gone() takes it away)
    };
    struct Beam {
        const spell::Def* d = nullptr;
        glm::vec3 a{ 0.0f }, b{ 0.0f };
        float age = 0.0f;
    };
    static constexpr float BEAM_SHOW = 0.18f;      // s a beam stays drawn

    explicit SpellSystem(SpellWorld& w) : world(w) {}

    const std::vector<Bolt>& bolts() const { return boltList; }
    const std::vector<Beam>& beams() const { return beamList; }
    size_t boltHits = 0;                            // (tests)
    void clear() { boltList.clear(); beamList.clear(); }

    // ── The cast's moment: from a body ────────────────────
    void castFrom(Human& c, const spell::Def& d, float power, int depth = 0);
    // ── A trigger: the spell from a point (no caster's pose) ──
    void castAt(const spell::Def& d, uint64_t owner, glm::vec3 at, glm::vec3 dir, float power, int depth) {
        if (depth > MAX_DEPTH) return;
        world.spellFx(d, Cast, at, dir, owner, 0);
        deliver(d, owner, nullptr, at, dir, power, depth, true);
    }

    // ── A server's copy (the game on a server: Simulation::mirror) ──
    // The server's spells are copied in to be drawn (show: its bolts fly, its beams stand; its areas, walls
    // and runes come as ground effects), reaching nobody, and taken away when the server says (gone). This world's own casts
    // (yours, predicted) still fly but set off no triggers: the server's come in
    bool mirror = false;
    void show(const spell::Def& d, uint64_t owner, glm::vec3 from, glm::vec3 dir, glm::vec3 at, float power, uint32_t first);
    // a bolt gone on the server: the copy with its id, else (yours, predicted) the nearest of that
    // spell and caster
    void gone(const spell::Def& d, uint64_t owner, uint32_t id, glm::vec3 at);
    void castChild(const std::string& id, uint64_t owner, glm::vec3 at, glm::vec3 dir, float power, int depth) {
        if (id.empty() || mirror) return;           // (a server's copy: its triggers come from the server)
        if (const spell::Def* c = gSpells.find(id)) castAt(*c, owner, at, dir, power, depth + 1);
    }

    // ── One tick ──────────────────────────────────────────
    void tick(float dt);

    // ── Effects on one body ───────────────────────────────
    //   k: 1 at the middle of a cone / area, 0 at its edge
    void apply(const spell::Def& d, uint64_t owner, Human& t, glm::vec3 at, glm::vec3 dir, float power, float k = 1.0f);

    // who an NPC caster is after (the Simulation sets it: Npc::target)
    std::function<uint64_t(const Human&)> npcTarget;

    // ── A spell's zone (a ground effect `spell:<id>`), as the Simulation runs it ──
    // Who it reaches (its targets: enemies, allies …)
    bool reaches(const spell::Def& d, uint64_t owner, const Human& b);
    // it goes off on the bodies in it (k: 1 at its middle, 0 at its edge each), or a rune is set off by one
    void zoneTick(const spell::Def& d, uint64_t owner, glm::vec3 at) { world.spellFx(d, Tick, at, glm::vec3(0, 1, 0), owner, 0); }
    void runeOff(const spell::Def& d, uint64_t owner, uint64_t by, glm::vec3 at, float radius, float power, int depth) {
        world.spellFx(d, Hit, at, glm::vec3(0, 1, 0), owner, by);
        if (!d.onHit.empty()) castChild(d.onHit, owner, at, glm::vec3(0, 1, 0), power, depth);
        else burst(d, owner, at, glm::vec3(0, 1, 0), radius, power);
    }
    // it ends: ran its time (its on_expire), or a rune left untouched
    void zoneEnd(const spell::Def& d, uint64_t owner, glm::vec3 at, float power, int depth, bool rune) {
        world.spellFx(d, Expire, at, glm::vec3(0, 1, 0), owner, 0);
        if (!rune) castChild(d.onExpire, owner, at, glm::vec3(0, 1, 0), power, depth);
    }

private:
    SpellWorld& world;
    float aimDist = 0.0f;          // how far the last aim reached (its target, or the range)
    std::vector<Bolt> boltList;
    std::vector<Beam> beamList;
    uint32_t nextId = 0;

    // Where a caster aims: a player along its facing and aim pitch, an
    // NPC at its target; turned toward an enemy close to that line
    glm::vec3 aimOf(Human& c, const spell::Def& d);

    // ── Deliveries ────────────────────────────────────────
    void deliver(const spell::Def& d, uint64_t owner, Human* c, glm::vec3 from, glm::vec3 dir, float power, int depth, bool child = false);

    // Effects in a circle, at once (a self spell from a point)
    void burst(const spell::Def& d, uint64_t owner, glm::vec3 at, glm::vec3 dir, float radius, float power);

    // place effects: the structure set down where it lands
    void placeEffects(const spell::Def& d, uint64_t owner, glm::vec3 at, glm::vec3 dir);

    // The ground under a point (the first open voxel over solid; down
    // up to 30, else the point)
    glm::vec3 ground(glm::vec3 p) {
        int x = (int)std::floor(p.x), z = (int)std::floor(p.z), y = (int)std::floor(p.y);
        if (world.spellSolid(x, y, z)) { for (int i = 0; i < 8 && world.spellSolid(x, y, z); i++) y++; return glm::vec3(p.x, (float)y, p.z); }
        for (int i = 0; i < 30; i++, y--) if (world.spellSolid(x, y - 1, z)) return glm::vec3(p.x, (float)y, p.z);
        return p;
    }
    // Along the aim to the first solid voxel (or range), then down to the ground
    glm::vec3 groundAlong(glm::vec3 from, glm::vec3 dir, float range);
    static bool inBody(const Human& b, glm::vec3 q, float pad) {
        glm::vec2 off(q.x - b.position.x, q.z - b.position.z);
        float hh = b.hitHeight > 0.0f ? std::max(b.height, b.hitHeight) : b.height;
        return glm::length(off) <= b.hitRadius + pad && q.y >= b.position.y - 0.3f && q.y <= b.position.y + hh + 0.3f;
    }

    // ── Bolts ─────────────────────────────────────────────
    void flyBolts(float dt);

    // ── Uses that go on: channels and auras ───────────────
    void channelTick(Human& h, float dt);
    void toggleAura(Human& c, const spell::Def& d) {
        if (c.aura == &d) { c.aura = nullptr; world.spellFx(d, AuraOff, c.position, glm::vec3(0, 1, 0), c.uuid, 0); return; }
        c.aura = &d;
        c.auraTick = 0.0f;
        world.spellFx(d, AuraOn, c.position, glm::vec3(0, 1, 0), c.uuid, 0);
    }
    void auraTick(Human& h, float dt);

    // ── Statuses ──────────────────────────────────────────
    static void addStatus(Human& t, spell::Status s, float time, float amount, uint64_t from);
    void statusTick(Human& h, float dt);

    void setCooldown(Human& c, const spell::Def& d) {
        for (auto& x : c.cooldowns) if (x.first == &d) { x.second = d.cooldown; return; }
        c.cooldowns.push_back({ &d, d.cooldown });
    }

    // Moved along its facing up to 'dist', to the furthest spot it fits
    void blink(Human& h, float dist);
};
