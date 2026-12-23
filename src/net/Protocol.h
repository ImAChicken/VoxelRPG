#pragma once
#include "Wire.h"
#include "../entity/Human.h"
#include "../chunk/Chunk.h"
#include "../game/Inventory.h"
#include "../game/CombatKit.h"
#include "../game/WorldActions.h"
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// ══════════════════════════════════════════════════════════
// Protocol — what server and client say to each other
// ══════════════════════════════════════════════════════════
// Every message is one packet: a Msg byte, then its fields
// (net/Wire.h). The server is the authority; a client sends only
// what its player wants (Input) and asks for changes to the
// world (Request). VERSION goes up whenever a message changes
// shape: a client with another version is refused at Hello.
//
// Blocks and items travel as numbers, but two builds can number
// them differently (a block added to blocks.toml, an item moved
// in items.toml). So the Welcome carries the server's names for
// its numbers, and the client turns every number it's sent, and
// every one it sends, into the other side's (IdMap). Only a
// block or item one side has never heard of is lost: a block
// becomes stone if it was solid, else air, and the client is
// told which names it's missing.
//
//   client → server
//     Hello       version, name, look            (reliable, once)
//     Input       the last few ticks' intents     (unreliable, every tick)
//     Bye                                        (reliable)
//     Request     a change to the world: break, place, build,
//                 hoe, blast, door … (game/WorldActions.h). The
//                 server checks it and does it        (reliable)
//     Loadout     how you've arranged your inventory: every slot,
//                 what's equipped, the selected slots, weapon drawn.
//                 The server accepts it only if it holds exactly
//                 the items the server has for you (moved, not made).
//                 Also each loadout's off hand (a shield guards)
//   server → client
//     Welcome     your id, the world's settings (world.vxrp), the
//                 server's tick, where you are, its names for
//                 block and item numbers           (reliable, once)
//     Refused     why                             (reliable, then closed)
//     ChunkData   a column that differs from what the seed makes
//     Edits       voxels changed (x, y, z, block)
//     Structures  every structure instance (structures.dat text)
//     Spawn       a body comes into view: id, kind, name, type, look
//     Despawn     it's gone (out of range, removed, left)
//     Snapshot    the server's tick, your last input it used, the
//                 time of day, and every body in view    (unreliable, 20 Hz)
//     Event       something happened (a hit, a death …)
//     Notice      a line of text for the player
//     PlayerState your inventory as the server has it (after a
//                 pickup, or a Loadout it refused)
//     Modified    the columns that differ from the seed: the client
//                 waits for their ChunkData instead of generating them
namespace proto {

constexpr uint32_t VERSION = 28;       // 28: the slices' rivers join their lakes (each side makes the land itself: worldgen/SliceGenerator.h riversIn); 27: Msg::Crossed (through a gate, as the game saw it), a connection's input ticks jump as it changes hands (INPUT_JUMP); 26: Input's jump held (swimming: VoxelPhysics::swimTick); 25: WorldRequest Op::Drop (from the pack onto the ground); 24: Msg::WorldList, Msg::Arrive (into another game's server, seamless); 23: Hello's character (game/Characters.h: what it carries, taken as it comes); 22: gates pair with any world (the realm text's pair lines, gate actions connect: / disconnect / close:); 21: the Mushroom King's clearing in the slices' land (worldgen/SliceGenerator.h kingSpot); 20: course in world.vxrp (a pocket's far island), a world's own portals in the realm's text; 19: landplants in world.vxrp (an older client would grow plants the server's world hasn't); 18: Msg::Spell (spells, projectiles and their flashes, by name), a monster's swing, lunge and cast in BodyState; 17: Msg::Ground (ground effects left and gone off, by name), a summons' summoner in Spawn; 15: the Craft and Shop requests (game/CraftRequest.h, ShopRequest.h, FishRequest.h), the bank, journal, lure and bait in PlayerState, Msg::Look; then 16: Msg::Talk, Msg::Atvs, the ATV's controls in Input, WorldRequest Op::Ride and Op::Plan, Msg::Plans, Msg::DevEdit, Msg::Command; 14: Msg::Respawn and the Rest request (game/Respawn.h); 13: focus and mana in BodyState; 2: Request, the names in Welcome; 3: off hands (Loadout, BodyState); 4: a piece's spec in Request; 12: farm and eat requests;
                                      // 5: a hit's point in Event, a held heavy in Input; 6: Travel (several worlds); 7: Gate, RealmState; 8: Hello's watch; 9: Swap; 10: the axe swing in BodyState; 11: Container, ContainerState
constexpr int TICK_HZ = 60;            // the simulation
constexpr int DEV_EDIT_MAX = 262144;  // voxels in one Msg::DevEdit (64 x 64 x 64)
constexpr int SNAPSHOT_EVERY = 3;      // ticks between snapshots (20 Hz)
constexpr int INPUT_REDUNDANCY = 4;    // inputs repeated in each Input packet (loss)
// A connection that becomes your player connection (through a portal: Swap) goes on from this many ticks later, so the
// server can tell what's sent on it now from what was still on its way when you last left it (INPUT_STALE)
constexpr uint32_t INPUT_JUMP = 256, INPUT_STALE = 128;
constexpr float VIEW_RANGE = 220.0f;   // voxels: bodies further away aren't sent

enum class Msg : uint8_t {
    Hello = 1, Input = 2, Bye = 3, Loadout = 4, Request = 5,
    Gate = 6,
    Container = 7,        // text: a chest ("open <id>", "set <id>" then its items, "--", your inventory; "close")             // text: an option picked at a gate's menu ("open:<dungeon>", "close") (server/RealmServer.h)
    Welcome = 20, Refused = 21, ChunkData = 22, Edits = 23, Structures = 24,
    Spawn = 25, Despawn = 26, Snapshot = 27, Event = 28, Notice = 29, Modified = 30, PlayerState = 31,
    Travel = 32,
    RealmState = 33,
    ContainerState = 35,  // text: the chest you have open as the server has it ("<id>" then Container::write "c" lines)
    Respawn = 36,         // text, both ways (game/Respawn.h): to a player who died, where they can come back ("option
                          // <portal|bonfire|bed> <label>" lines, "dead <s>"); from them, the one picked ("portal" / "bonfire" / "bed")
    Look = 37,            // text, client to server: your new look (Appearance::write), after the character screen
    Atvs = 39,            // server to client, with each snapshot while there are any: every ATV (AtvState), "tick" first
    Plans = 40,           // text, server to client: the world's plans (PlanManager::write) when they change
    DevEdit = 41,         // client to server: a dev tool's edit (DevTools::send): label, onlyReplace, block names, voxels
                          // (an admin's, in Test Play: ServerHost::devEdit; DEV_EDIT_MAX voxels at most)
    Command = 42,         // text, client to server: a console line for the server (an admin's: ServerHost::command)
    Ground = 43,          // server to client: a ground effect left or gone off (GroundMsg: by its ground_effects.toml id)
    Spell = 44,           // server to client: a spell delivered, a bolt or rune gone, a projectile loosed or gone, a spell's
                          // flash (SpellMsg: by spells.toml id; the client draws copies, Simulation::mirror)
    Drops = 45,           // server to client: the dropped items near you (DropState), "tick" first (docs/engine/dropped-items.md)
    WorldList = 46,       // text, server to client: a Hello with watch "@worlds" asked which worlds it has to walk into from
                          // another game's gate ("world <name> <players> <kept 0|1> <open 0|1> <label>" lines; RealmServer::worldList)
    Arrive = 47,          // client to server, on a watch connection: you walked through your own game's gate into the world it
                          // watches: be a player here (str character, str look, vec3 where, vec3 facing; ServerHost "Arrive")
    Crossed = 48,         // client to server: the game saw you go through a portal into the world another of your connections
                          // watches (str world, u32 the last input tick sent here). The server's own step does it as a rule;
                          // when its body stopped a hair short, this is what takes it through (RealmServer::finishCrossings)
    Talk = 38,            // text, both ways: talking to an NPC (ServerHost::talk): "open <npc>", "ask <n>", "bye" up;
                          // "line <npc> <text>", "trade <npc> <trader>", "busy <npc> <why>" down
    Swap = 34,            // you went through a portal into the world your watch connection sees: that one's yours now, this
                          // one watches (str: the world you're in now, 16 floats: the way through; server/RealmServer.h)      // text: the realm as this player sees it (its gates, the open instance, its clock): PortalDirector::readRemote          // you went through a portal into another of this server's worlds: join again (same address, same name)
};

// key=value text (player files, looks) ↔ a string
inline std::string kvText(const std::function<void(std::ostream&)>& write) {
    std::ostringstream s; write(s); return s.str();
}
void kvRead(const std::string& text, const std::function<void(const std::string&, const std::string&)>& read);

// ── Names for numbers ─────────────────────────────────────
struct Names {
    struct Block { uint16_t id; std::string name; bool solid; };
    struct Item  { uint16_t id; std::string name; };
    std::vector<Block> blocks;
    std::vector<Item>  items;
};
// This build's (the server sends its own)
Names localNames();
inline void putNames(wire::Writer& w, const Names& n) {
    w.var(n.blocks.size());
    for (const auto& b : n.blocks) { w.u16(b.id); w.str(b.name); w.boolean(b.solid); }
    w.var(n.items.size());
    for (const auto& it : n.items) { w.u16(it.id); w.str(it.name); }
}
Names getNames(wire::Reader& r);

// The client's: server numbers ↔ its own. Empty (before the
// Welcome, or the server's own side): numbers pass unchanged.
struct IdMap {
    std::vector<uint16_t> blockIn, itemIn;                // server id → ours (0: none)
    std::unordered_map<uint16_t, uint16_t> itemOut;       // ours → the server's
    std::vector<std::string> missingBlocks, missingItems; // names the server has and we don't
    std::vector<std::string> extraItems;                  // ours the server doesn't have
    bool active = false;
    int  renumbered = 0;                                  // known to both, under another number

    void build(const Names& server);
    uint16_t block(uint16_t s) const {
        if (!active) return s < gRegistry.size() ? s : (uint16_t)BLOCK_AIR;
        return s < blockIn.size() ? blockIn[s] : (uint16_t)BLOCK_AIR;
    }
    uint16_t item(uint16_t s) const {
        if (!active) return s;
        return s < itemIn.size() ? itemIn[s] : 0;
    }
    uint16_t itemToServer(uint16_t ours) const {
        if (!active || !ours) return ours;
        auto it = itemOut.find(ours);
        return it == itemOut.end() ? 0 : it->second;
    }
};

// ── Intents ───────────────────────────────────────────────
//   ids   the client's IdMap: the item used, as the server numbers it
void putIntent(wire::Writer& w, const HumanIntent& in, const IdMap* ids = nullptr);
HumanIntent getIntent(wire::Reader& r);

struct InputFrame {
    uint32_t    tick = 0;           // the client's tick it was made on
    HumanIntent intent;
    glm::vec3   facing{0, 0, -1};
    float       pitch = 0.0f;       // degrees (aim)
    uint32_t    viewTick = 0;       // the server tick the client was showing others at (lag compensation)
};
inline std::vector<uint8_t> input(const std::vector<InputFrame>& frames, const IdMap* ids = nullptr) {
    wire::Writer w; w.u8((uint8_t)Msg::Input);
    w.u8((uint8_t)frames.size());
    for (const InputFrame& f : frames) { w.u32(f.tick); putIntent(w, f.intent, ids); w.vec3(f.facing); w.f32(f.pitch); w.u32(f.viewTick); }
    return w.buf;
}
std::vector<InputFrame> readInput(wire::Reader& r);

// ── ATVs (sim/Atv.h) ──────────────────────────────────────
// What a client needs to draw one and to ride it: the server steps them all
struct AtvState {
    uint32_t  id = 0;
    uint64_t  owner = 0, rider = 0;
    glm::vec3 pos{ 0.0f }, vel{ 0.0f };
    float     heading = 0, pitch = 0, roll = 0, yawRate = 0, pitchVel = 0, rollVel = 0;
    float     health = 0, steerAngle = 0, trickT = 0, emoteT = 0;
    float     wheelExt[4] = { 0, 0, 0, 0 };
    int8_t    trick = -1;
    bool      grounded = false;
};
inline std::vector<uint8_t> atvsMsg(uint32_t tick, const std::vector<AtvState>& list) {
    wire::Writer w; w.u8((uint8_t)Msg::Atvs); w.u32(tick); w.u8((uint8_t)std::min<size_t>(list.size(), 255));
    for (size_t i = 0; i < list.size() && i < 255; i++) {
        const AtvState& a = list[i];
        w.u32(a.id); w.u64(a.owner); w.u64(a.rider); w.vec3(a.pos); w.vec3(a.vel);
        for (float f : { a.heading, a.pitch, a.roll, a.yawRate, a.pitchVel, a.rollVel, a.health, a.steerAngle, a.trickT, a.emoteT,
                         a.wheelExt[0], a.wheelExt[1], a.wheelExt[2], a.wheelExt[3] }) w.f32(f);
        w.u8((uint8_t)a.trick); w.boolean(a.grounded);
    }
    return w.buf;
}
inline std::vector<AtvState> readAtvs(wire::Reader& r, uint32_t& tick) {
    std::vector<AtvState> out;
    tick = r.u32();
    const int n = r.u8();
    for (int i = 0; i < n && r.ok(); i++) {
        AtvState a;
        a.id = r.u32(); a.owner = r.u64(); a.rider = r.u64(); a.pos = r.vec3(); a.vel = r.vec3();
        float* f[] = { &a.heading, &a.pitch, &a.roll, &a.yawRate, &a.pitchVel, &a.rollVel, &a.health, &a.steerAngle, &a.trickT, &a.emoteT,
                       &a.wheelExt[0], &a.wheelExt[1], &a.wheelExt[2], &a.wheelExt[3] };
        for (float* x : f) *x = r.f32();
        a.trick = (int8_t)r.u8(); a.grounded = r.boolean();
        if (r.ok()) out.push_back(a);
    }
    return out;
}

// ── Hello / Welcome ───────────────────────────────────────
// watch: "" to play; "<world> <x> <y> <z>" for a second connection that
// only watches another of the server's worlds round that point (the far
// side of a portal: no body, nothing it sends is acted on)
// character: the client's character (game/Characters.h: its file's lines, less where it stands), ""
// none; the server takes it as it comes (Eddie, 2026-12-20: "The new server should receive our newly
// created character data"), keeping only where the player is in its world from its own file
struct Hello { uint32_t version = VERSION; std::string name, look, watch, character; };
inline std::vector<uint8_t> hello(const Hello& h) {
    wire::Writer w; w.u8((uint8_t)Msg::Hello); w.u32(h.version); w.str(h.name); w.str(h.look); w.str(h.watch); w.str(h.character); return w.buf;
}
inline std::vector<uint8_t> swapMsg(const std::string& world, const glm::mat4& through) {
    wire::Writer w; w.u8((uint8_t)Msg::Swap); w.str(world);
    for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) w.f32(through[c][r]);
    return w.buf;
}
// Arrive (see Msg::Arrive): the character as Hello's, where you came out
struct ArriveMsg { std::string character, look; glm::vec3 at{ 0.0f }, facing{ 0.0f, 0.0f, 1.0f }; };
inline std::vector<uint8_t> arrive(const ArriveMsg& a) {
    wire::Writer w; w.u8((uint8_t)Msg::Arrive); w.str(a.character); w.str(a.look);
    w.f32(a.at.x); w.f32(a.at.y); w.f32(a.at.z); w.f32(a.facing.x); w.f32(a.facing.y); w.f32(a.facing.z);
    return w.buf;
}
inline ArriveMsg readArrive(wire::Reader& r) {
    ArriveMsg a; a.character = r.str(1 << 20); a.look = r.str(4096);
    a.at.x = r.f32(); a.at.y = r.f32(); a.at.z = r.f32(); a.facing.x = r.f32(); a.facing.y = r.f32(); a.facing.z = r.f32();
    return a;
}
inline std::vector<uint8_t> crossed(const std::string& world, uint32_t tick) {
    wire::Writer w; w.u8((uint8_t)Msg::Crossed); w.str(world); w.u32(tick); return w.buf;
}
inline Hello readHello(wire::Reader& r) {
    Hello h; h.version = r.u32(); h.name = r.str(64); h.look = r.str(4096);
    if (h.version == VERSION) { h.watch = r.str(512); h.character = r.str(1 << 20); }
    return h;
}

struct Welcome {
    uint64_t    you = 0;
    std::string worldName, worldInfo;   // world.vxrp text: the client builds the same generator
    std::string player;                  // your player file (key=value): position, inventory, mode …
    uint32_t    serverTick = 0;
    Names       names;                   // the server's block and item numbers
};
inline std::vector<uint8_t> welcome(const Welcome& m) {
    wire::Writer w; w.u8((uint8_t)Msg::Welcome); w.u64(m.you); w.str(m.worldName); w.str(m.worldInfo); w.str(m.player); w.u32(m.serverTick);
    putNames(w, m.names);
    return w.buf;
}
inline Welcome readWelcome(wire::Reader& r) {
    Welcome m; m.you = r.u64(); m.worldName = r.str(256); m.worldInfo = r.str(1 << 16); m.player = r.str(1 << 16); m.serverTick = r.u32();
    m.names = getNames(r);
    return m;
}

// ── Requests (game/WorldActions.h) ────────────────────────
// Items as the server numbers them; a piece by its name; a
// blueprint as its text (a player's copies are only on their
// computer)
std::vector<uint8_t> request(const WorldRequest& q, const IdMap* ids = nullptr);
bool readRequest(wire::Reader& r, WorldRequest& q);

inline std::vector<uint8_t> text(Msg kind, const std::string& s) {
    wire::Writer w; w.u8((uint8_t)kind); w.str(s); return w.buf;
}

// ── Voxels ────────────────────────────────────────────────
// A whole column: each section's runs (chunk/Chunk.h)
std::vector<uint8_t> chunkData(int cx, int cz, Chunk& ch);
bool readChunkData(wire::Reader& r, int& cx, int& cz, Chunk& out, const IdMap* ids = nullptr);

struct VoxelEdit { glm::ivec3 p; uint16_t block; };
inline std::vector<uint8_t> edits(const std::vector<VoxelEdit>& e) {
    wire::Writer w; w.u8((uint8_t)Msg::Edits); w.var(e.size());
    for (const VoxelEdit& v : e) { w.ivec3(v.p); w.u16(v.block); }
    return w.buf;
}
std::vector<VoxelEdit> readEdits(wire::Reader& r, const IdMap* ids = nullptr);

inline std::vector<uint8_t> modified(const std::vector<std::pair<int, int>>& cols) {
    wire::Writer w; w.u8((uint8_t)Msg::Modified); w.var(cols.size());
    for (auto& [cx, cz] : cols) { w.u32((uint32_t)cx); w.u32((uint32_t)cz); }
    return w.buf;
}
inline std::vector<std::pair<int, int>> readModified(wire::Reader& r) {
    std::vector<std::pair<int, int>> out;
    uint64_t n = r.var();
    for (uint64_t i = 0; i < n && i < (1u << 20) && r.ok(); i++) { int cx = (int)r.u32(); out.push_back({ cx, (int)r.u32() }); }
    return out;
}

// ── Bodies ────────────────────────────────────────────────
struct SpawnMsg {
    uint64_t    id = 0;
    uint8_t     kind = 0;            // 0 player, 1 NPC
    std::string name, type, look;    // look: Appearance as key=value text
    std::string gear;                // players: the worn items' names, space separated (sent again when it changes)
    uint64_t    summoner = 0;        // NPCs: who called it up (its side: a player's wolves are theirs)
};
inline std::vector<uint8_t> spawn(const SpawnMsg& s) {
    wire::Writer w; w.u8((uint8_t)Msg::Spawn); w.u64(s.id); w.u8(s.kind); w.str(s.name); w.str(s.type); w.str(s.look); w.str(s.gear); w.u64(s.summoner); return w.buf;
}
inline SpawnMsg readSpawn(wire::Reader& r) {
    SpawnMsg s; s.id = r.u64(); s.kind = r.u8(); s.name = r.str(128); s.type = r.str(128); s.look = r.str(4096); s.gear = r.str(1024); s.summoner = r.u64(); return s;
}
inline std::vector<uint8_t> despawn(uint64_t id) { wire::Writer w; w.u8((uint8_t)Msg::Despawn); w.u64(id); return w.buf; }

// Everything a body's animation needs (character/HumanAnim.h),
// and its health
struct BodyState {
    uint64_t    id = 0;
    glm::vec3   pos{0}, vel{0}, facing{0, 0, -1};
    float       health = 100, maxHealth = 100, stamina = 100;
    uint16_t    flags = 0;           // see F_*
    uint8_t     move = 0;            // Human::Move
    float       moveTimer = 0;
    std::string attack, held;        // attack id ("" = none), held model id
    std::string off;                 // the left hand's model id (a shield …)
    float       attackT = 0;
    glm::vec3   attackDir{0, 0, -1};
    float       swingT = -1;          // the axe swing (game/AxeSwing.h): seconds in, < 0 none (sent with F_SWING)
    float       focus = 0;            // focus pips (game/Combat.h FOCUS_*): yours, for your HUD
    float       mana = 0;             // your mana (Human::mana), for your HUD
    uint8_t     attackFocus = 0;      // pips the attack spent (its weapon grows)
    uint8_t     monSwing = 0;         // a monster's swing (npcs.toml swings: Npc::swing), sent with F_MON_SWING
    float       monSwingT = 0;        // … s into it
    enum : uint16_t { F_GROUNDED = 1, F_CROUCH = 2, F_SPRINT = 4, F_FLY = 8, F_GUARD = 16, F_DEAD = 32, F_COMBAT = 64, F_LIMP = 128,
                      F_SWING = 256, F_MON_SWING = 512, F_LUNGE = 1024 /* a hopper's lunge */, F_CAST = 2048 /* its attack is a cast */ };
};
void putBody(wire::Writer& w, const BodyState& b);
BodyState getBody(wire::Reader& r);

struct Snapshot {
    uint32_t serverTick = 0;
    uint32_t ackTick = 0;            // the last of your inputs the server used
    float    clock = 0;              // time of day
    BodyState you;
    std::vector<BodyState> bodies;   // everyone else in view
};
std::vector<uint8_t> snapshot(const Snapshot& s);
inline Snapshot readSnapshot(wire::Reader& r) {
    Snapshot s; s.serverTick = r.u32(); s.ackTick = r.u32(); s.clock = r.f32(); s.you = getBody(r);
    uint64_t n = r.var();
    for (uint64_t i = 0; i < n && i < 4096 && r.ok(); i++) s.bodies.push_back(getBody(r));
    return s;
}

// ── Inventory ─────────────────────────────────────────────
struct LoadoutMsg {
    ItemStack slots[Inventory::SLOTS];
    int  equip[EQUIP_SLOTS];
    int  selected = Inventory::FIRST_MAIN, offhand = -1, activeWeapon = 0;
    bool combatStance = false;
    uint16_t kitOff[CombatKit::SETS] = {};   // each loadout's off hand (item ids)
};
std::vector<uint8_t> loadout(const Inventory& inv, bool combatStance, const IdMap* ids = nullptr,
                                    const CombatKit* kit = nullptr);
LoadoutMsg readLoadout(wire::Reader& r);
// Does the arrangement hold exactly the items 'have' does, in
// legal stacks? Then take it (the server's check on a Loadout).
bool applyLoadout(Inventory& have, const LoadoutMsg& m);

// ── Events ────────────────────────────────────────────────
struct EventMsg {
    uint8_t  kind = 0;               // SimEvent::Kind
    uint64_t a = 0, b = 0;
    uint8_t  attack = 0;
    float    amount = 0;
    uint16_t flags = 0;              // 1 blocked, 2 guardBroken, 4 poiseBroken, 8 knockedDown, 16 parried, 32 riposte
    glm::vec3 at{0.0f};              // a hit: where it landed
};
inline std::vector<uint8_t> event(const EventMsg& e) {
    wire::Writer w; w.u8((uint8_t)Msg::Event); w.u8(e.kind); w.u64(e.a); w.u64(e.b); w.u8(e.attack); w.f32(e.amount); w.u16(e.flags); w.vec3(e.at);
    return w.buf;
}
inline EventMsg readEvent(wire::Reader& r) {
    EventMsg e; e.kind = r.u8(); e.a = r.u64(); e.b = r.u64(); e.attack = r.u8(); e.amount = r.f32(); e.flags = r.u16(); e.at = r.vec3(); return e;
}

// ── Ground effects ────────────────────────────────────────
// The server's ground effects, for its clients to draw (Simulation::mirror): one when it's left
// (the client copies it in: its mark, its ring), one when it goes off (the bolt, the shake, the
// sound). By id, never by number: each side numbers ground_effects.toml for itself.
struct GroundMsg {
    uint8_t   what = 0;              // 0 left, 1 gone off
    std::string id;
    uint64_t  owner = 0;
    glm::vec3 at{0.0f}, dir{0.0f, 0.0f, 1.0f};
    float     delay = 0.0f, power = 1.0f;    // left: s before it starts, × damage
    float     amount = 0.0f;                 // gone off: its radius
    uint8_t   pips = 0;                      // left: its attack's focus pips
    uint16_t  count = 0;                     // gone off: bodies it hit
};
inline std::vector<uint8_t> ground(const GroundMsg& g) {
    wire::Writer w; w.u8((uint8_t)Msg::Ground); w.u8(g.what); w.str(g.id); w.u64(g.owner); w.vec3(g.at); w.vec3(g.dir);
    w.f32(g.delay); w.f32(g.power); w.f32(g.amount); w.u8(g.pips); w.u16(g.count);
    return w.buf;
}
inline GroundMsg readGround(wire::Reader& r) {
    GroundMsg g; g.what = r.u8(); g.id = r.str(256); g.owner = r.u64(); g.at = r.vec3(); g.dir = r.vec3();
    g.delay = r.f32(); g.power = r.f32(); g.amount = r.f32(); g.pips = r.u8(); g.count = r.u16();
    return g;
}

// ── Dropped items ─────────────────────────────────────────
// Those near a client (ServerHost: DROPS_NEAR), as they are now; only sent when something about them changed, and
// once a second. The client draws them (Woodcutting::mirrorDrops); who takes one is the server's to say.
struct DropState { uint32_t id = 0; uint16_t item = 0, count = 0; std::string kind; glm::vec3 pos{0.0f}; };
inline void putDrops(wire::Writer& w, const std::vector<DropState>& list) {
    w.u16((uint16_t)list.size());
    for (const DropState& d : list) { w.u32(d.id); w.u16(d.item); w.u16(d.count); w.str(d.kind); w.vec3(d.pos); }
}
inline std::vector<DropState> readDrops(wire::Reader& r, uint32_t& tick) {
    tick = r.u32();
    std::vector<DropState> out;
    const int n = r.u16();
    for (int i = 0; i < n && r.ok(); i++) { DropState d; d.id = r.u32(); d.item = r.u16(); d.count = r.u16(); d.kind = r.str(64); d.pos = r.vec3(); out.push_back(d); }
    return out;
}

// ── Spells and projectiles ────────────────────────────────
// What the server's spells and projectiles do, for its clients to draw (Simulation::Shown, SimEvent Spell):
// copies that fly and stand but reach nobody (SpellSystem::show, Simulation::mirrorShot), taken away when
// the server says, and each spell's flashes (its cast, hits, ticks: particles and sounds). By name: each side
// numbers spells.toml and items.toml for itself
struct SpellMsg {
    enum What : uint8_t { Cast, Gone, Shot, ShotGone, Fx };
    uint8_t   what = Cast;
    std::string id;                  // the spell (Cast, Gone, Fx) or the projectile's kind (Shot: "arrow", "ice_spike", "can")
    std::string drop;                // Shot: the item it is (a thrown can), by name
    uint64_t  owner = 0, b = 0;      // whose; Fx: the body it reached (0: none)
    uint32_t  num = 0;               // Cast: its first bolt's / zone's id; Gone, Shot, ShotGone: the one's id
    glm::vec3 from{0.0f}, dir{0.0f, 0.0f, 1.0f}, at{0.0f};   // Shot: from = where, dir = its velocity; Fx: at, dir
    float     power = 1.0f, gravity = 0.0f, range = 0.0f;
    uint8_t   stage = 0;             // Fx: SpellSystem::Stage
    bool      child = false;         // Cast: a trigger's (on_hit, on_expire): shown to its caster too
};
inline std::vector<uint8_t> spell(const SpellMsg& m) {
    wire::Writer w; w.u8((uint8_t)Msg::Spell); w.u8(m.what); w.str(m.id); w.str(m.drop); w.u64(m.owner); w.u64(m.b); w.u32(m.num);
    w.vec3(m.from); w.vec3(m.dir); w.vec3(m.at); w.f32(m.power); w.f32(m.gravity); w.f32(m.range); w.u8(m.stage); w.u8(m.child ? 1 : 0);
    return w.buf;
}
inline SpellMsg readSpell(wire::Reader& r) {
    SpellMsg m; m.what = r.u8(); m.id = r.str(256); m.drop = r.str(256); m.owner = r.u64(); m.b = r.u64(); m.num = r.u32();
    m.from = r.vec3(); m.dir = r.vec3(); m.at = r.vec3(); m.power = r.f32(); m.gravity = r.f32(); m.range = r.f32();
    m.stage = r.u8(); m.child = r.u8() != 0;
    return m;
}

} // namespace proto
