#pragma once
#include "../entity/Player.h"
#include "../npc/NpcManager.h"
#include "../npc/Pathfinder.h"
#include "../world/DayClock.h"
#include <functional>
#include "../npc/Encounters.h"
#include "../npc/ViperBall.h"
#include "../npc/ViperSwarm.h"
#include "../game/CombatHits.h"
#include "BodyPoses.h"
#include "Spawners.h"
#include "Roaming.h"
#include "../physics/IPhysics.h"
#include "../game/Grapple.h"
#include "SpellSystem.h"
#include "Atv.h"
#include "../game/CombatMoves.h"
#include "../game/GroundEffects.h"
#include "../world/Woodcutting.h"
#include "../game/Drinks.h"
#include "../world/PortalLinks.h"
#include "../chunk/ChunkManager.h"
#include "../voxel/Voxel.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// Simulation — the game itself, without a screen
// ══════════════════════════════════════════════════════════
// Owns every body in the world (players and NPCs) and runs one
// fixed physics tick at a time: movement, ragdolls, the enemy
// brains, combat, falling logs, death and respawn. It knows
// nothing about windows, cameras, input devices or drawing.
//
// That split is what multiplayer needs:
//   server  runs a Simulation; each connected player sends
//           their HumanIntent every tick (setIntent)
//   client  runs the same code to predict its own player, and
//           draws what the Simulation holds
//   tests   drive it headless (tests/sim_test.cpp)
//
// Entities are referred to by id (EntityId = Entity::uuid),
// never by pointer, in anything that outlives a tick (events,
// the encounter registry, saves, network messages): bodies come
// and go. find() turns an id back into a body.
//
// What happens is reported as events (takeEvents); the client
// turns the ones about its own player into messages and sounds.
using EntityId = uint64_t;

struct SimEvent {
    enum class Kind : uint8_t {
        Hit,        // a: attacker, b: target, attack, amount (damage), blocked, guardBroken
        Killed,     // a: attacker, b: the one who died
        Respawned,  // b: the player (at: where)
        Pickup,     // b: the player, item, count
        MenuClosed, // a: the NPC, b: the player it was talking to
        EncounterStarted,   // encounter: its id
        EncounterMerged,    // encounter: the one kept, a: the one merged into it
        EncounterEnded,     // encounter: its id (Simulation::encounters() has the review)
        WallHit,            // b: knocked into a wall (or driven into the ground) and pinned; at
        PerfectDodge,       // a: the attacker (now slowed), b: who dodged at the last moment
        Shot,               // a: who loosed an arrow; at (where from), dir (its way), charge (the draw)
        Quake,              // a ground effect was left: a: whose; at (where), dir (its facing), amount (its full size), ground (which),
                            //   delay (s before it starts), count (the pips its attack spent), charge (its power)
        PortalCrossed,      // b: who went through a portal; at (where they came out)
        Spell,              // spell: its index (gSpells.at), stage (SpellSystem::Stage); at, dir; a: its caster, b: a body it reached
        AtvSummoned,        // a: whose, count: its id; at (where it appeared)
        AtvWrecked,         // a: whose, count: its id; at, dir (its way)
        AtvThrown,          // b: the rider thrown off; at
        AtvTrick,           // b: the rider, count: the trick begun (atvTricks)
        AtvLanded,          // b: the rider; amount: the jump's trick score, count: how many tricks (-1: bailed mid-trick)
        Revived,            // b: a dead player healed back up where they lay (game/Respawn.h); a: who healed (0: unknown)
        GroundActed,        // a ground effect went off (a lightning strike's bolt): a: whose; at (where), amount (its radius), ground (which), count (bodies it hit)
    };
    uint32_t   encounter = 0;
    Kind       kind = Kind::Hit;
    EntityId   a = 0, b = 0;
    AttackKind attack = AttackKind::None;
    float      amount = 0.0f;
    bool       blocked = false, guardBroken = false, poiseBroken = false, knockedDown = false;
    bool       parried = false, riposte = false;   // Hit: b parried a (a is exposed) / a hit an exposed b
    uint16_t   item = 0;
    int        count = 0;
    glm::vec3  at{0.0f};    // Hit: where it landed (the blade's contact)
    // Hit, in full, for anything that wants it (damage numbers, the
    // camera, the debug view): what it did to the body and how
    React      react = React::None;   // the reaction (None: shrugged off, or blocked)
    float      hitstun = 0.0f;        // s the target is stuck in it
    glm::vec3  dir{0.0f};             // the way it pushed
    int        bone = -1;             // the limb the blade met (-1: not known; under -1 a chain body's joint: ChainBody::jointOf)
    bool       crit = false;          // … and it was the head of one: its critical spot
    int        combo = 0;             // the attacker's hits in a row
    float      charge = 0.0f;         // 0..1
    int        window = 0;            // which hit of a multi-hit swing
    int        spell = -1;            // Spell: gSpells index
    int        ground = -1;           // Quake, GroundActed: gGroundEffects index (the ground effect)
    float      delay = 0.0f;          // Quake: s before it starts (one of a staggered set)
    uint8_t    stage = 0;
};

class Simulation : public NpcWorld, public SpellWorld {
public:
    // (a dead player lies there till they pick a respawn, or a heal brings them back: game/Respawn.h)

    // ── The world it runs in ──────────────────────────────
    // Set when a world opens, cleared when it closes. Without
    // physics the simulation does nothing.
    // The world's portals (world/PortalLinks.h; GameSession's): a body
    // whose middle went into an opening this tick comes out of the
    // other end, moving and facing the way it was, turned to match
    PortalLinks* portals = nullptr;
    // Bodies that went through a portal into another world this tick
    // (server/Worlds.h moves them there)
    struct Transfer { EntityId id = 0; std::string world; glm::mat4 through{ 1.0f }; glm::vec3 exitCentre{ 0.0f }, exitNormal{ 0.0f }; };
    std::vector<Transfer> transfers;
    std::vector<Transfer> takeTransfers() { std::vector<Transfer> t; t.swap(transfers); return t; }
    void crossPortals();
    // the world's size in chunks (its ChunkManager's; GameSession sets it)
    int sizeXChunks = DEFAULT_WORLD_SIZE, sizeZChunks = DEFAULT_WORLD_SIZE;
    // the world's time of day (its own: each world has one); the game
    // or the server moves it on (advanceDay), saved in time.txt
    DayClock day;
    void attachWorld(IPhysics* p, Woodcutting* w, GroundItems* g = nullptr);
    Woodcutting* logs() { return wood; }            // felled logs (nullptr outside a world)
    GroundItems* dropped() { return ground; }       // the items lying about (world/GroundItems.h; nullptr outside a world)
    void detachWorld();
    bool hasWorld() const { return physics != nullptr; }
    const IPhysics& physicsRef() const { return *physics; }

    // ── Bodies ────────────────────────────────────────────
    Player& addPlayer() {
        playerList.push_back(std::make_unique<Player>());
        return *playerList.back();
    }
    void removePlayer(EntityId id) {
        playerList.erase(std::remove_if(playerList.begin(), playerList.end(),
                         [&](const auto& p) { return p->uuid == id; }), playerList.end());
        intents.erase(id);
        viewDelay.erase(id);
    }
    // A player leaving for another world (server/Worlds.h): out of this
    // simulation, still alive (nullptr if not here); and arriving
    std::unique_ptr<Player> takePlayer(EntityId id);
    Player& adoptPlayer(std::unique_ptr<Player> p) {
        playerList.push_back(std::move(p));
        return *playerList.back();
    }
    const std::vector<std::unique_ptr<Player>>& players() const { return playerList; }
    NpcManager& npcs() { return npcList; }

    // ── Spells (game/Spells.h, sim/SpellSystem.h) ─────────
    SpellSystem& spells() { return spellSys; }
    // Where a posed body's fists are (a little past each wrist, along the forearm), for the Flaming Fist's
    // flames (main.cpp). false: not posed this tick (too far, or no skeleton)
    bool fists(EntityId id, glm::vec3& left, glm::vec3& right);
    const SpellSystem& spells() const { return spellSys; }
    // A spell cast from a body now, by id (the console's 'cast'; tests)
    bool castNow(Human& c, const std::string& id, float power = 1.0f);
    // what spells ask of the world (SpellWorld)
    Human* spellBody(uint64_t id) override { return find(id); }
    const std::vector<Human*>& spellBodies() override { return spellAll; }
    bool spellEnemy(const Human& c, const Human& b) override;
    bool spellAlly(const Human& c, const Human& b) override;
    void spellHit(uint64_t from, Human& b, float damage, float poise, bool knockdown, glm::vec3 at, glm::vec3 dir, float knock, float lift) override;
    bool spellClear(glm::vec3 a, glm::vec3 b) override { return clearLine(a, b); }
    bool spellSolid(int x, int y, int z) override { return physics && physics->solidAt(x, y, z); }
    bool spellRoom(glm::vec3 feet, float radius, float height) override { return physics && physics->capsuleIsClear(feet, radius, height); }
    void spellPlace(uint64_t owner, const std::string& structure, glm::vec3 at, glm::ivec3 voxel, int rot) override {
        if (mirror) return;                 // (a server's copy: the server sets it down)
        Landing l; l.owner = owner; l.place = structure; l.at = at; l.voxel = voxel; l.rot = rot;
        landings.push_back(l);
    }
    void spellSummon(const std::string& type, glm::vec3 at, glm::vec3 facing, uint64_t summoner, float life) override;
    void spellGround(const std::string& id, uint64_t owner, glm::vec3 at, glm::vec3 facing, float power, int depth = 0) override {
        if (leaveGround(id, owner, at, facing, power)) grounds.back().depth = depth;
    }
    void spellFx(const spell::Def& d, uint8_t stage, glm::vec3 at, glm::vec3 dir, uint64_t a, uint64_t b) override {
        SimEvent e; e.kind = SimEvent::Kind::Spell; e.spell = d.index; e.stage = stage; e.at = at; e.dir = dir; e.a = a; e.b = b;
        events.push_back(e);
    }
    void spellCast(const spell::Def& d, uint64_t owner, glm::vec3 from, glm::vec3 dir, glm::vec3 at, float power, bool child, uint32_t first) override {
        if (!showFeed) return;
        Shown s; s.what = Shown::Cast; s.spell = d.index; s.owner = owner; s.from = from; s.dir = dir; s.at = at;
        s.power = power; s.child = child; s.id = first;
        shown.push_back(s);
    }
    void spellGone(const spell::Def& d, uint64_t owner, uint32_t id, glm::vec3 at) override {
        if (!showFeed) return;
        Shown s; s.what = Shown::Gone; s.spell = d.index; s.owner = owner; s.id = id; s.at = at;
        shown.push_back(s);
    }

    // ── What a server's clients are shown of spells and projectiles ──
    // (ServerHost: Msg::Spell). A spell's delivery and its bolts' and runes' ends, projectiles loosed and
    // gone; only kept with showFeed on (a server). The clients copy them in (SpellSystem::show,
    // mirrorShot) to draw: docs/engine/multiplayer.md "Spells and projectiles"
    struct Shown {
        enum What : uint8_t { Cast, Gone, Shot, ShotGone } what = Cast;
        int spell = -1;                     // gSpells index (Cast, Gone)
        EntityId owner = 0;
        uint32_t id = 0;                    // Cast: its first bolt's / zone's id; Gone: the one gone; Shot, ShotGone: the projectile's
        glm::vec3 from{ 0.0f }, dir{ 0.0f }, at{ 0.0f };   // Shot: from = where, dir = its velocity
        float power = 1.0f;
        bool child = false;                 // Cast: a trigger's (on_hit, on_expire)
        float gravity = 0.0f, range = 0.0f; // Shot
        std::string kind;                   // Shot: Projectile::kind ("arrow", "ice_spike", "can")
        uint16_t drop = 0;                  // Shot: the item it is (a thrown can)
    };
    bool showFeed = false;
    std::vector<Shown> takeShown() { std::vector<Shown> s; s.swap(shown); return s; }
    // a server's projectile, copied in (Simulation::mirror): it flies and is drawn, hits nothing; kind as
    // Projectile::kind, drop the can it is
    void mirrorShot(uint32_t server, EntityId owner, const std::string& kind, uint16_t drop, glm::vec3 pos, glm::vec3 vel, float gravity, float range);
    // … gone on the server: the copy, else (yours, predicted) the nearest of that owner's
    void shotGone(uint32_t server, EntityId owner, glm::vec3 at);
    // Summons: they stay near their summoner, and go when their time's up
    // (or it's gone)
    void tickSummons(float dt);

    // ── The grapple (game/Grapple.h) ──────────────────────
    // Where a grapple holds on a body
    static glm::vec3 grapplePointOf(const Human& b) {
        return b.isPlayer() ? b.bodyPoint(0.5f) : grappleAnchor(static_cast<const Npc&>(b));
    }
    // A throw the player asks for: does it carry one, is the target in
    // reach, a real grapple point or a body it may catch (not one on
    // its side, nor a player)? Puts the anchor where it really is.
    bool grappleOk(const Player& p, HumanIntent& in);
    // A rope on a body follows it; on a block that's gone, it drops
    void followGrapple(Human& h);

    Human* find(EntityId id) override {
        for (auto& p : playerList) if (p->uuid == id) return p.get();
        for (auto& n : npcList.all()) if (n->uuid == id) return n.get();
        return nullptr;
    }
    Player* findPlayer(EntityId id) {
        for (auto& p : playerList) if (p->uuid == id) return p.get();
        return nullptr;
    }
    // Every body that is in the world right now (players without
    // a body — spectators — are not)
    std::vector<Human*> bodies() override {
        std::vector<Human*> out;
        for (auto& p : playerList) if (p->rules().hasBody) out.push_back(p.get());
        for (auto& n : npcList.all()) out.push_back(n.get());
        return out;
    }

    // ── Input ─────────────────────────────────────────────
    // What a player wants this tick. One-shots (jump, dodge,
    // attacks) are used by the next step and then cleared.
    // Lag compensation: how many ticks behind the server this
    // player sees the world (its lag + its interpolation delay).
    // Its weapon hits bodies where they were that long ago, up to
    // BodyPoses::HISTORY. 0: as they are now (the host's own player).
    bool pendingHitsEmpty() const { return pendingHits.empty(); }
    void setViewDelay(EntityId player, int ticks) {
        if (ticks <= 0) viewDelay.erase(player);
        else viewDelay[player] = std::min(ticks, BodyPoses::HISTORY - 1);
    }

    void setIntent(EntityId player, const HumanIntent& in) {
        HumanIntent& mine = intents[player];
        bool j = mine.jump, d = mine.dodge, l = mine.attackLight, h = mine.attackHeavy;
        mine = in;
        mine.jump |= j; mine.dodge |= d; mine.attackLight |= l; mine.attackHeavy |= h;
    }

    // A server player's inputs for this tick, exactly as many as
    // arrived: none (its frames are late: it waits where it is),
    // one, or several (catching up after a stall). One body step
    // per input, the same as the client predicted, so a hitch on
    // either side doesn't put the two out of step. Players not
    // given a list this tick step once with setIntent's intent.
    void setInputs(EntityId player, std::vector<HumanIntent> list) { queued[player] = std::move(list); }

    // ── ATVs (sim/Atv.h) ──────────────────────────────────
    // One per player: the Spectral ATV spell calls yours (summon = "atv"
    // in spells.toml): a new one at full health beside you, and the old
    // one (wherever it was) gone. E (Interact) by one gets on or off.
    // Not saved: call it again in a new world.
    const std::vector<std::unique_ptr<Atv>>& atvs() const { return atvList; }
    Atv* atvById(uint32_t id) { for (auto& a : atvList) if (a->id == id) return a.get(); return nullptr; }
    Atv* atvOf(uint64_t owner) { for (auto& a : atvList) if (a->owner == owner) return a.get(); return nullptr; }
    Atv* summonAtv(uint64_t owner, glm::vec3 at, glm::vec3 facing);
    // On (within reach of its seat, nobody on it) / off (beside it)
    bool mountAtv(Player& p, uint32_t id);
    void dismountAtv(Player& p, glm::vec3 fling = glm::vec3(0.0f));
    static constexpr float MOUNT_REACH = 16.0f;
    // A client's copy of a server's world: the ATVs are the server's (Msg::Atvs).
    // Nothing is summoned or wrecked here and nobody's ATV rolls on its own; the
    // one you ride is still stepped by rideTick, as a prediction (ClientWorld)
    bool atvMirror = false;
    // a server's copy (the game connected to a server): ground effects and summons are the server's
    // word. Nothing here leaves one or calls one up; the server's are copied in (mirrorGround, from
    // Msg::Ground) and drawn, and never hit (docs/engine/multiplayer.md "Ground effects")
    bool mirror = false;
    Atv& mirrorAtv(uint32_t id) {
        if (Atv* a = atvById(id)) return *a;
        atvList.push_back(std::make_unique<Atv>());
        atvList.back()->id = id;
        return *atvList.back();
    }

    // ── One fixed tick ────────────────────────────────────
    void step(float dt);

    // Spawner structures (sim/Spawners.h): main hands over the
    // placed ones; the overlay and console read their state
    void syncSpawners(const std::vector<Spawners::Placed>& placed) { spawnerList.sync(placed, npcList); }
    const Spawners& spawners() const { return spawnerList; }
    // Roaming spawns (sim/Roaming.h): on or off is a world setting
    // (GameSession sets it from world.vxrp; console `roaming`)
    Roaming roaming;
    // the players it spawns for (with a body), each with where it's heading
    std::vector<Roaming::Who> roamers() const;

    // The skeletons the hits use (debug overlay, tests)
    const BodyPoses& bodyPoses() const { return poses; }
    std::unordered_map<EntityId, int> viewDelay;   // lag compensation (setViewDelay)

    // Hits waiting on a defender's guard (resolveHits' defer): landed
    // when its time's up, or at once if the guard goes up (a parry)
    static constexpr float PARRY_GRACE_MAX = 0.15f;   // s, at most
    struct PendingHit {
        EntityId attacker = 0, target = 0;
        AttackState attack;                         // the swing as it was then
        bool hasContact = false;
        combat::Contact contact;
        float left = 0.0f;
    };
    std::vector<PendingHit> pendingHits;
    void landPending(float dt, const std::vector<Human*>& all, std::vector<combat::HitEvent>& out);

    // What a body holds in its right hand (held model id) and
    // whether it stands ready to fight, for its pose
    // forHits: for the hits' poses (BodyPoses): a model only drawn (items.toml hits = "reach") isn't a blade
    static void handsOf(const Human& h, std::string& held, bool& combat, bool forHits = false);

    // What its left hand holds (a held model id): in combat the
    // loadout's off hand (a shield …), else the off-hand slot (a
    // torch); an NPC's type's offhand. "" for nothing
    static std::string offHandOf(const Human& h);

    // A living body (other than 'except') with a limb (or, with
    // no pose, its capsule) at p
    EntityId bodyAt(glm::vec3 p, EntityId except);
    // A hit from something other than a moveset attack — a tool
    // swung by hand (the axe). Same damage, poise and knock rules
    // as weapons (combat::poiseHit), reported as a Hit event.
    // (Moves into the simulation's own weapon traces once swings
    // are sampled from animation clips.)
    void toolHit(EntityId attacker, EntityId target, float damage, float poiseDmg,
                 glm::vec3 point, glm::vec3 dir, bool knockdown = false, AttackKind kind = AttackKind::None);

    // ── Contact damage (npcs.toml contact: a slime) ───────
    // A body that hurts by touching: anything it touches that
    // isn't on its side (hostile or neutral to it) takes the hit,
    // at most once every 'every' s from the same toucher. It's a
    // hit like any other (events, reputation, the fight), knocked
    // back from the toucher, which bounces off. A guard held
    // facing it blocks: no damage, a little stamina.
    static constexpr float CONTACT_REACH = 0.8f;      // vox past touching that still counts (separate() keeps them apart)
    static constexpr float CONTACT_BLOCK_STAMINA = 12.0f;
    static constexpr float CONTACT_BOUNCE = 14.0f;    // vox/s the toucher springs back
    size_t contactHits = 0;                           // (tests)
    void contactDamage(const std::vector<Human*>& all);
    // A monster off the line (fish.toml [[monster]]): out of the water at whoever hooked it. A chain body rises from under
    // the bobber (npc/Serpent.h emerge); the rest leap
    Npc* landMonster(const std::string& npc, glm::vec3 bobber, Human& by);
    // Chain bodies (npc/Serpent.h): whom each is after, its next tick, and what its mouth and body touch
    void serpentTick(const std::vector<Human*>& all, float dt);
    void viperTick(float dt);
    // a land snake's line laid after its body, this tick (npc/Viper.h; the game calls it for a server's copies)
    void layViper(Npc& n, float dt);
    // Will-o'-wisps (npc/Wisp.h; sim/SimulationWisp.cpp)
    void wispTick(const std::vector<Human*>& all, float dt);
    std::function<float(glm::vec3)> trailNear;                // how far the nearest trail is (GameSession, in a slice): a wisp leads away from them all
    bool wispGround(glm::vec3 p, float up, float down, float& y) const;
    void wispFly(Npc& n, glm::vec3 goal, float speed, float ease);
    // Swarms of snakes (npc/ViperSwarm.h; sim/SimulationSwarm.cpp)
    void swarmTick(const std::vector<Human*>& all, float dt);
    std::vector<ViperSwarm> swarmList;
    const ViperSwarm* swarmOf(EntityId head) const { for (const auto& s : swarmList) if (s.head == head) return &s; return nullptr; }
    // Balls of snakes (npc/ViperBall.h): who's knotted with whom, the ones knocked loose, and how they all lie
    void ballTick(const std::vector<Human*>& all, float dt);
    void cutsOnly(const std::vector<Human*>& all, const std::vector<Npc*>& in, int light, int heavy);
    void ballFling(Npc& n, glm::vec3 vel);                  // out of its ball
    void ballPose(ViperBall& s, std::vector<Npc*>& in, float dt);
    std::vector<ViperBall> ballList;
    struct BallCut { float t = 0.0f; int killed = 0; };
    std::unordered_map<EntityId, BallCut> ballCuts;        // each body swinging at one: how far into it, how many it's cut
    const ViperBall* ballOf(EntityId heart) const { for (const auto& s : ballList) if (s.heart == heart) return &s; return nullptr; }

    // ── Swings (NpcType::swings: a monster model's own attacks) ─
    // The brain starts one (npc/States.h); here its clip time runs on
    // and, at the swing's hit_at, everything in front of the body within
    // its reach and arc is hit once. A guard raised toward it takes the
    // hit for stamina (a guard with no stamina left breaks: the hit goes
    // through); a roll's dodge window lets it pass (untouchable).
    // (Claude, 2026-11-22: the Mushroom King)
    static constexpr float SWING_BLOCK_STAMINA = 0.5f;   // × the swing's poise damage, off a guard that takes it
    void swingTick(const std::vector<Human*>& all, float dt);

    // ── Spells (an attack with an 'effect', movesets.toml) ─
    // When a cast's active window opens, its effect happens once.
    //   windburst  a cone of wind from the caster: everyone in it
    //              (that the caster may hit) is thrown back, harder
    //              the closer; poise damage the same way, so a body
    //              with little poise left is knocked down (ragdoll)
    static constexpr float WINDBURST_POISE = 40.0f;    // at point blank; falls to a quarter at the edge
    static constexpr float WINDBURST_KNOCK = 46.0f;    // vox/s at point blank
    void castEffects(const std::vector<Human*>& all);

    // ── Drinks and cans (game/Drinks.h) ───────────────────
    // The pack a player's drink or can comes from: the one that has it
    // (Survival's own; Test Play's dev inventory from its hotbar)
    static Inventory* packWith(Human& c, uint16_t item);
    // The gulp: the drink takes effect, one is used, its can goes in the
    // pack (or on the ground at the feet, if there's no room)
    void drinkUp(Human& c);
    int drinksDrunk = 0;                // (since made: tests)
    // An Empty Can thrown: one leaves the pack and flies as a projectile
    // (launch: along the facing, or at an enemy close to it); it knocks a
    // little what it meets and lands as a pickup (Projectile::drop)
    void throwCan(Human& c, const AttackDef& d, const std::vector<Human*>& all);

    // ── Projectiles (ice_spike) ───────────────────────────
    // A spell that flies: it leaves the caster's chest along its
    // facing (or at the nearest enemy within a few degrees of it:
    // there's no aiming up or down), falls a little as it goes,
    // and stops at the first body or solid voxel in its way.
    //   a body   it takes effect_damage, effect_poise and a knock
    //            (one the caster may hit: players anyone, NPCs
    //            their enemies)
    //   the ground or a wall   a Landing: where it hit and what
    //            it leaves there (effect_place, a structure: the
    //            world places it, GameSession::tickWorld)
    // effect_range: it's gone after flying this far.
    struct Projectile {
        uint32_t    id = 0;
        EntityId    owner = 0;
        glm::vec3   pos{ 0.0f }, vel{ 0.0f };
        float       travelled = 0.0f, range = 60.0f, gravity = 20.0f;
        float       damage = 0.0f, poise = 0.0f, knock = 0.0f;
        std::string place;              // structure left where it lands
        std::string kind;               // the effect ("ice_spike"), for drawing
        uint16_t    drop = 0;           // an item it is (a thrown can): a pickup where it stops
        // an arrow: what it does to a body (combat::shotHit) and how
        // drawn the bow was; the bodies it passed through (rolling)
        bool        arrow = false;
        React       react = React::Flinch;
        float       charge = 0.0f;
        std::vector<EntityId> passed;
        bool        ghost = false;      // a server's, copied in (mirrorShot): drawn, hits nothing
        uint32_t    server = 0;         // … its id there
    };
    // An arrow that hit the world: it stays stuck there a while (drawn)
    struct StuckArrow {
        glm::vec3 pos{ 0.0f }, dir{ 0.0f, 0.0f, 1.0f };
        float     age = 0.0f;
    };
    static constexpr float STUCK_LIFE = 30.0f;          // s an arrow stays in a wall
    static constexpr size_t STUCK_MAX = 96;
    const std::vector<StuckArrow>& stuckArrows() const { return stuck; }
    struct Landing {
        EntityId    owner = 0;
        std::string place;              // structure type
        glm::vec3   at{ 0.0f };         // the last open point before the solid voxel
        glm::ivec3  voxel{ 0 };         // the solid voxel it hit
        int         rot = 0;            // quarter turns (a spell's wall: across the way)
    };
    static constexpr float AIM_ASSIST_DEG = 12.0f;     // turns toward an enemy this close to its line
    static constexpr float PROJECTILE_STEP = 0.5f;     // vox: how finely its path is checked
    const std::vector<Projectile>& projectiles() const { return shots; }
    std::vector<Landing> takeLandings() { std::vector<Landing> l; l.swap(landings); return l; }
    size_t projectileHits = 0;                         // (tests)

    void launch(Human& c, const AttackDef& d, const std::vector<Human*>& all);
    // ── Arrows (effect = "arrow": a bow's shots) ──────────
    // An arrow leaves the archer's chest along where it aims: a
    // player along its facing and its aim pitch (the camera's), with
    // a little help toward an enemy close to that line; an NPC at its
    // target, leading it (where it will be when the arrow gets
    // there) and lifted for the drop. How far the bow was drawn
    // (the heavy's charge) gives it speed, damage and poise; a full
    // draw makes a flinch a stumble. A rolling body it passes
    // through; a guard facing it stops it.
    static constexpr float ARROW_ASSIST_DEG = 6.0f;
    static constexpr float ARROW_MIN_SPEED = 0.55f;    // × effect_speed at no draw at all
    void shoot(Human& c, const AttackDef& d, const std::vector<Human*>& all);
    // ── Ground effects (game/GroundEffects.h, docs/engine/ground-effects.md) ──
    // Anything left on the ground that does something and has a
    // condition for being destroyed. Attacks leave them (movesets.toml
    // `ground_effects`): the warhammer's and the greatsword's slams
    // leave a shockwave, a ring that runs out along the ground; anyone
    // standing near its height as its front passes is hit
    // (combat::shotHit, so a guard facing it takes it and a roll lets
    // it pass). Jump it: a body in the air isn't touched.
    // A placed one is stateless: its definition, where, its facing,
    // its owner, when, how strong. Its size comes from its age
    // (`radius` is only that, kept for drawing). `hit` is what it has
    // already done (each body once), not its own state. A short-lived
    // one whose ground unloads is gone.
    struct GroundEffect {
        uint32_t  id = 0;
        int       def = -1;                // gGroundEffects index
        EntityId  owner = 0;
        glm::vec3 origin{ 0.0f }, dir{ 0.0f, 0.0f, 1.0f };
        float     placedAt = 0.0f;         // the clock at the start of the tick it was left in (+ its delay: before that it waits, unseen)
        float     power = 1.0f;            // × its damage and poise
        int       pips = 0;                // focus pips the attack that left it spent (its emit's per_pip)
        int       depth = 0;               // a spell's zone: how deep in triggers it was cast (SpellSystem::MAX_DEPTH)
        bool      ran = false;             // run once already (its first go is on its first run, however late in a tick it was left)
        float     radius = 0.0f;           // (from its age: for drawing)
        std::vector<EntityId> hit;
    };
    const std::vector<GroundEffect>& groundEffects() const { return grounds; }
    // seconds since it was left (its telegraph, its ring's size, its mark all go by this)
    float groundAge(const GroundEffect& g) const { return clock - g.placedAt; }
    // leave one (from an attack, a spell, a command or a test); false if the id is unknown or not built yet
    // delay: s before it starts (one of a staggered set)
    bool leaveGround(const std::string& id, EntityId owner, glm::vec3 origin, glm::vec3 dir, float power = 1.0f, float delay = 0.0f, int pips = 0);
    // a server's ground effect, copied into its client's world (Simulation::mirror): drawn, never hitting
    bool mirrorGround(const std::string& id, EntityId owner, glm::vec3 origin, glm::vec3 dir, float power, float delay, int pips) {
        return placeGround(id, owner, origin, dir, power, delay, pips);
    }
    // the ground under a point: the first open voxel over solid (down up to 30, up out of solid up to 8)
    void prizes();                     // what the fallen leave floating where they fell (NpcType::prize)
    glm::vec3 groundUnder(glm::vec3 p) const;
    void leaveAttackGrounds(Human& c, const AttackDef& d);
    bool placeGround(const std::string& id, EntityId owner, glm::vec3 origin, glm::vec3 dir, float power, float delay, int pips);
    void stormTransition(Npc& n,float dt);
    void runGroundEffects(float dt, const std::vector<Human*>& all, std::vector<combat::HitEvent>& hits);
    // one that acts every so often or on the first to enter, a circle or a strip (a spell's zone among them):
    // true when it's done
    bool runZoneGround(GroundEffect& w, const ground::Def& d, float age, float dt, const std::vector<Human*>& all, std::vector<combat::HitEvent>& hits);
    // a server's ground effect that ended when it acted (a rune set off: Msg::Ground's "acted"): its copy here goes
    void groundActedThere(int def, glm::vec3 at);
    static constexpr float LEAD = 1.0f;                // share of the target's movement led (1: all)
    // Where an arrow hits the world: stuck there a while
    void stickArrow(glm::vec3 at, glm::vec3 vel) {
        if (stuck.size() >= STUCK_MAX) stuck.erase(stuck.begin());
        StuckArrow a; a.pos = at; a.dir = glm::length(vel) > 1e-3f ? glm::normalize(vel) : glm::vec3(0, 0, 1);
        stuck.push_back(a);
    }
    bool mayHit(const Human& a, const Human& b) const {
        return a.isPlayer() || hostile(static_cast<const Npc&>(a), b);
    }
    void flyProjectiles(float dt, const std::vector<Human*>& all, std::vector<combat::HitEvent>& hits);
    void windburst(Human& c, const AttackDef& d, const std::vector<Human*>& all);

    // The last line-of-sight checks of attacks (debug overlay)
    struct SightRay { glm::vec3 a, b; bool clear; float age; };
    const std::vector<SightRay>& sightLog() const { return sight; }

    std::vector<SimEvent> takeEvents() { std::vector<SimEvent> e; e.swap(events); return e; }

    // Nothing solid between two points (sight, swings)
    bool clearLine(glm::vec3 a, glm::vec3 b) const override;

    // ── NpcWorld (npc/Npc.h): what brains may ask ─────────
    // a summoned body (sim/SpellSystem.h) takes its summoner's side
    const Human* findConst(EntityId id) const {
        for (auto& p : playerList) if (p->uuid == id) return p.get();
        for (auto& n : const_cast<NpcManager&>(npcList).all()) if (n->uuid == id) return n.get();
        return nullptr;
    }
    const Human* summonerOf(const Human& h) const {
        if (h.isPlayer()) return nullptr;
        const Npc& n = static_cast<const Npc&>(h);
        return n.summoner ? findConst(n.summoner) : nullptr;
    }
    bool hostile(const Npc& n, const Human& o) const override;
    bool friendly(const Npc& n, const Human& o) const override;
    void makeNoise(const Noise& z) override { noises.push_back(z); }
    void joinFight(Npc& n, EntityId target) override {
        Human* t = find(target);
        if (!t || !t->isPlayer()) return;               // encounters are around players (for now)
        fights.join(n.uuid, n.name, n.type, target);
    }
    void leaveFight(Npc& n, const std::string& reason) override { fights.leave(n.uuid, reason); }
    void sawTarget(Npc& n, EntityId target) override { fights.seen(n.uuid, target); }
    bool slotSpot(Npc& n, const Human& t, glm::vec3& out, bool& engage, float dt) override;
    bool requestAttack(Npc& n) override {
        if (n.type) return fights.requestAttack(n.uuid, n.type->attackers, n.type->gapMax > 0.0f);
        return fights.requestAttack(n.uuid);
    }

    // Context steering (npc/ContextSteering.h): worked out every
    // STEER_EVERY ticks per NPC (staggered by id); between, the
    // last answer stands. The others to avoid are the NPCs in the
    // same fight; walls and drops are one voxel probe each way.
    glm::vec2 contextSteer(Npc& n, glm::vec3 goal, const Human& t, bool engage, float strike, float strafe) override;
    void releaseAttack(Npc& n) override {
        float gap = n.type ? n.randRange(n.type->gapMin, n.type->gapMax) : 0.0f;
        fights.releaseAttack(n.uuid, gap);
    }
    bool latestCrumb(EntityId p, glm::vec3& at) override {
        const encounter::Crumb* c = fights.latestCrumb(p);
        if (c) at = c->at;
        return c != nullptr;
    }
    bool crumbAfter(EntityId p, float time, glm::vec3& at, float& when) override {
        const encounter::Crumb* c = fights.crumbAfter(p, time);
        if (c) { at = c->at; when = c->time; }
        return c != nullptr;
    }
    encounter::Registry& encounters() { return fights; }
    float xpFor(EntityId id) {
        Npc* n = npcList.find(id);
        if (!n || !n->type) return 0.0f;
        return n->type->xp >= 0.0f ? n->type->xp : n->type->health / 4.0f;
    }
    float now() const override { return clock; }
    float hourOfDay() const override { return day.time * 24.0f; }
    // Doors for NPCs: the game that owns the structures sets this
    // (server/GameSession.h): open or shut a door by its id
    // (bodyBlocks: is a body in this voxel — a door doesn't swing
    // through anyone, player or NPC)
    std::function<bool(uint32_t door, bool open, const std::function<bool(glm::ivec3)>& bodyBlocks)> doorHook;
    bool setDoor(uint32_t door, bool open) override;
    // Pathfinding (npc/Pathfinder.h). A straight walk when the way
    // is open and flat; otherwise a planned path, replanned when
    // the goal moves, the plan is old, or the NPC is stuck. Plans
    // are rationed per tick (REPLANS_PER_TICK) so a crowd doesn't
    // stall a frame; one that waits keeps its old plan.
    glm::vec3 steerToward(Npc& n, glm::vec3 goal) override;
    // ── Aim: each attack's target, while it winds up ──────
    // (game/Combat.h root motion and rotation window). An NPC aims at
    // its target; a player at the hostile body nearest the middle of
    // a cone in front (combat::AIM_CONE) within reach of its step. The
    // step stretches or shortens to stop just inside the attack's
    // reach of it, fixed once the step starts
    void aimAttacks(float tickDt);

    int pathsPlanned = 0;                 // for the debug overlay
    long pathNodes = 0;                   // … spots looked at by every search (profiling)
    int pathsFailed = 0;
    std::function<void(const Npc&, const nav::Result&, bool stuck)> pathLog;   // (profiling)
    static constexpr float FAILED_PATH_WAIT = 3.0f;   // s before trying again for a goal no path reached

    // A player's standing with a faction (their reputation, or
    // the faction's starting standing)
    static float standing(const Player& p, int faction) {
        const FactionRegistry::Faction* f = gFactions.get(faction);
        if (!f) return 0.0f;
        auto it = p.reputation.find(f->id);
        return it == p.reputation.end() ? f->playerStanding : it->second;
    }

    // A player starts / stops talking to an NPC
    bool openMenu(EntityId npc, EntityId player) {
        Npc* n = npcList.find(npc);
        return n && npcList.openMenu(*n, player);
    }
    void closeMenu(EntityId npc) { if (Npc* n = npcList.find(npc)) npcList.closeMenu(*n); }

    static constexpr float PHYS_DT         = 1.0f / 60.0f;
    static constexpr int   REPLANS_PER_TICK = 1;
    static constexpr float REP_HIT_NEUTRAL = 15.0f;   // reputation lost hitting someone not hostile to you
    static constexpr float FIGHT_NOISE     = 45.0f;   // how far the sound of a hit carries
    static constexpr float STEP_EVERY      = 0.5f;    // s between footstep noises
    static constexpr float STEP_WALK       = 14.0f;   // how far walking is heard
    static constexpr float STEP_RUN        = 32.0f;   // … and sprinting

private:
    BodyPoses poses;
    Spawners  spawnerList;

    // Pose players with a body and Full-tier NPCs; the rest are
    // too far for their limbs to matter (they keep the capsule)
    void poseBodies(float dt);
    int replansLeft = REPLANS_PER_TICK;
    // Can a body walk straight from a to b? (level ground, nothing
    // in the way at the knees or the chest, no holes)
    bool walkable(glm::vec3 a, glm::vec3 b) const;
    bool untouchable(const Human& h) const {
        return !h.isPlayer() && static_cast<const Npc&>(h).untouchable;
    }
    // What a hit means beyond damage: it's heard, and hitting
    // someone who wasn't hostile costs reputation and makes them
    // (and their friends, by the noise) want you
    void hitConsequences(EntityId attacker, EntityId target, glm::vec3 at);

    // Fell off the edge of the world → the nearest ground inside
    // it, or the spawn point
    void rescue(Player& p);

public:
    // A dead player comes back at 'at' (a spot in this world: game/Respawn.h; the death menu picks it), whole:
    // health, stamina, standing. Moving them to another world first is the game's or the server's
    //   ground  'at' is only x, z (a world's spawn): stand on the top of the ground there
    void respawn(Player& p, glm::vec3 at, bool ground = false);

    // One tick of a player riding: their stick drives it, they sit on it
    void rideTick(Player& p, float dt);
    static constexpr float SEAT_SINK = 7.0f;   // the rider's feet below the seat (sitting)
    // Running into someone: at speed it hits them (harder the faster),
    // knocks them flying, and shakes the ATV a little. Once a second each
    static constexpr float RAM_SPEED = 30.0f;  // vox/s: slower is a nudge
    void ram(Atv& a, Player& rider, float dt);
    // The ground under an ATV and a little ahead of it has loaded (unloaded
    // reads as air: it would drop through the world). The streamer keeps the
    // voxel data well ahead of a rider (world/StreamOrder.h), so this should
    // only ever hold one on a slow machine (2026-12-04)
    bool atvGroundLoaded(const Atv& a) const;
    Atv::World atvWorld() {
        Atv::World w;
        w.solid = [this](int x, int y, int z) { return physics && physics->solidAt(x, y, z); };
        w.water = [this](int x, int y, int z) { return physics && physics->blockAt(x, y, z) == BLOCK_WATER; };
        return w;
    }
    void removeAtv(uint32_t id, bool wreck);
private:
    std::vector<std::unique_ptr<Atv>> atvList;
    uint32_t nextAtv = 1;

    // Falling out of this world kills instead of being set back on
    // the ground (the sky world; GameSession sets it from the generator)
    bool         voidKills = false;
public:
    void setVoidKills(bool on) { voidKills = on; }
private:
    IPhysics*    physics = nullptr;
    Woodcutting* wood = nullptr;
    GroundItems* ground = nullptr;
    std::vector<std::unique_ptr<Player>> playerList;
    NpcManager   npcList;
    std::unordered_map<EntityId, HumanIntent> intents;
    std::unordered_map<EntityId, std::vector<HumanIntent>> queued;   // setInputs
    std::vector<SimEvent> events;
    std::vector<Projectile> shots;      // spells and arrows in flight
    std::vector<StuckArrow> stuck;      // arrows in walls
    std::vector<GroundEffect> grounds;  // ground effects left (shockwaves...)
    std::vector<Landing> landings;      // where they hit the world, for GameSession::tickWorld
    uint32_t nextShot = 0;
    uint32_t shownShot = 0;             // the last projectile put in shown (showFeed)
    std::vector<Shown> shown;
    SpellSystem spellSys{ *this };       // spells happening (sim/SpellSystem.h)
    std::vector<Human*> spellAll;       // the bodies this tick, for them
    std::vector<SightRay> sight;
    std::vector<Noise> noises;        // made this tick, heard next tick
    encounter::Registry fights;       // encounters, slots, tokens, breadcrumbs
    float clock = 0.0f;
    float lastStep = 0.0f;              // the tick being stepped (ground effects left in it date from its start)
    float stepClock = 0.0f;
};
