#pragma once
#include "../game/Respawn.h"
#include "../world/ValleyPlan.h"
#include <cstdio>
#include <functional>
#include <cstdlib>
#include "../chunk/ChunkManager.h"
#include "../entity/Player.h"
#include "../net/Protocol.h"
#include "../net/Transport.h"
#include "../physics/VoxelPhysics.h"
#include "../server/GameSession.h"
#include "../world/StructureManager.h"
#include "../world/WorldEditor.h"
#include "../world/WorldSaveManager.h"
#include "../world/DayClock.h"
#include "../worldgen/WorldType.h"
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// ClientWorld — a player's copy of a server's world
// ══════════════════════════════════════════════════════════
// What a client keeps while it plays on a server (net/Protocol.h):
//
//   the ground    generated from the world's seed with the same
//                 generator (the settings come in Welcome), except
//                 the columns the server lists as MODIFIED: those
//                 arrive whole (ChunkData), then voxel by voxel
//   structures    the server's list, read into a StructureManager
//                 (natural trees come from the seed as usual)
//   bodies        every other player and NPC in view, as a short
//                 history of snapshots: sample() gives where one
//                 was INTERP_TICKS ago, between two snapshots, so
//                 they move smoothly however the packets arrive
//   you           predicted: each tick your intent goes to the
//                 server AND moves you here at once (the same
//                 physics). When a snapshot says where the server
//                 had you after one of your inputs, the difference
//                 from where you'd predicted is added back.
//
// Nothing here draws; the game renders from it (phase 3), and the
// tests drive it headless.
class ClientWorld {
public:
    enum class State { Connecting, Joined, Refused, Closed };
    // the server moved this player into another of its worlds (through a
    // portal): the game joins again (same address, same name), and the
    // server puts it there (server/RealmServer.h)
    bool travel = false;
    // the realm as the server says (gates, instance, clock), new since read
    std::string realmText;
    bool realmChanged = false;
    // an option picked at a gate's menu
    void gate(const std::string& action) {
        if (state == State::Joined) conn->send(proto::text(proto::Msg::Gate, action), net::Channel::Reliable);
    }
    // Dying (game/Respawn.h): where the server says you can come back (Msg::Respawn, when you die), and your pick
    respawn::Remote respawnInfo;
    bool respawnInfoNew = false;
    // Your look changed (the character screen): others on the server see it
    void setLook(const Appearance& look) {
        if (state == State::Joined) conn->send(proto::text(proto::Msg::Look, proto::kvText([&](std::ostream& o) { look.write(o); })), net::Channel::Reliable);
    }
    void respawn(respawn::Where w) {
        if (state == State::Joined) conn->send(proto::text(proto::Msg::Respawn, respawn::key(w)), net::Channel::Reliable);
    }
    static constexpr int INTERP_TICKS = 6;        // 100 ms behind the newest snapshot
    static constexpr float SNAP_ERROR = 0.05f;    // voxels of misprediction worth correcting
    static constexpr float BIG_ERROR  = 6.0f;     // past this a correction is a jump (a teleport), not eased

    struct Remote {
        proto::SpawnMsg info;
        Appearance look;
        std::deque<std::pair<uint32_t, proto::BodyState>> history;   // by server tick
    };

    // On its own (tests, bots) it keeps everything itself. The game
    // gives it its Player and its GameSession: the mirror is built
    // into the session's parts, so the game draws and predicts on it
    // exactly as it does a local world (and the session's info describes it).
    ClientWorld(std::shared_ptr<net::IConnection> c, std::string cacheRoot = "servercache",
                Player* player = nullptr, GameSession* into = nullptr)
        : me(player ? *player : ownMe), info(into ? into->info : ownInfo),
          gen(into ? into->gen : own.gen), world(into ? into->world : own.world),
          physics(into ? into->physics : own.physics), editor(into ? into->editor : own.editor),
          structs(into ? into->structs : own.structs),
          conn(std::move(c)), cache(std::move(cacheRoot)), session(into) {}

    // character: your character's lines (game/Characters.h), "" to be the server's own player of that name
    void join(const std::string& name, const Appearance& look, const std::string& character = "") {
        proto::Hello h;
        h.name = name;
        h.character = character;
        h.look = proto::kvText([&](std::ostream& o) { look.write(o); });
        conn->send(proto::hello(h), net::Channel::Reliable);
    }
    // A watch connection instead (the far side of a portal, from
    // RealmState's links): the world round 'at', its bodies; no body of
    // its own, nothing sent but this. advance() moves its clock on.
    void watch(const std::string& name, const std::string& worldName, glm::vec3 at);
    bool watching = false;
    // Into this server from our own game's gate (docs/engine/characters.md): which worlds it has (Msg::WorldList:
    // a Hello with watch "@worlds"; worldList, then listed), and, on a watch connection, walking through: be a
    // player there now (Msg::Arrive), the body already where the game put it
    void askWorlds(const std::string& name) {
        proto::Hello h; h.name = name; h.watch = "@worlds";
        conn->send(proto::hello(h), net::Channel::Reliable);
    }
    std::string worldList;
    bool listed = false;
    void arrive(const proto::ArriveMsg& a) {
        conn->send(proto::arrive(a), net::Channel::Reliable);
        becomePlayer(0, true);
    }
    // Swap (on the main connection): the body's gone through into the
    // world a watch connection sees; the game swaps the two (becomeWatcher
    // on this one, becomePlayer on that)
    // A chest (Msg::Container): its items as the server has them
    std::string boxText;
    bool boxChanged = false;
    void container(const std::string& text) {
        if (state == State::Joined) conn->send(proto::text(proto::Msg::Container, text), net::Channel::Reliable);
    }
    // The server's plans (Msg::Plans: PlanManager::write), when they change
    std::string plansText;
    bool plansChanged = false;
    // The items lying or hanging near you, the server's (Msg::Drops): the game puts them in its world
    std::vector<GroundItems::Item> dropped;
    bool     dropsChanged = false;
    uint32_t dropsTick = 0;
    // The server's ATVs (Msg::Atvs), the newest list; the game puts them in its world
    std::vector<proto::AtvState> atvs;
    uint32_t atvTick = 0;
    bool atvsChanged = false;
    // Called when reconcile puts your body right (by err, its velocity by verr):
    // riding, the game moves the ATV under you by as much
    std::function<void(glm::vec3 err, glm::vec3 verr)> onCorrection;
    // A dev tool's edit (Msg::DevEdit; DevTools::send): blocks by name. False: too big to send
    bool devEdit(const EditBatch& b) {
        if (state != State::Joined || b.size() > (size_t)proto::DEV_EDIT_MAX) return false;
        std::vector<std::string> names;
        std::unordered_map<uint16_t, uint16_t> pal;
        auto palOf = [&](uint16_t id) -> uint16_t {
            auto it = pal.find(id);
            if (it != pal.end()) return it->second;
            const uint16_t k = (uint16_t)names.size();
            pal[id] = k; names.push_back(gRegistry.get(id).name);
            return k;
        };
        const int only = b.onlyReplace >= 0 ? palOf((uint16_t)b.onlyReplace) : -1;
        wire::Writer v;
        for (const EditBatch::ChunkEdits& ce : b.chunks)
            for (size_t i = 0; i < ce.idx.size(); i++) {
                const uint32_t k = ce.idx[i];
                const int z = (int)(k % VOXEL_DIM), x = (int)((k / VOXEL_DIM) % VOXEL_DIM), y = (int)(k / (VOXEL_DIM * VOXEL_DIM));
                v.u32((uint32_t)(ce.cx * VOXEL_DIM + x)); v.u32((uint32_t)y); v.u32((uint32_t)(ce.cz * VOXEL_DIM + z)); v.u16(palOf(ce.ids[i]));
            }
        wire::Writer w; w.u8((uint8_t)proto::Msg::DevEdit); w.str(b.label); w.u32((uint32_t)only);
        w.var(names.size()); for (const std::string& n : names) w.str(n);
        w.var(b.size());
        w.buf.insert(w.buf.end(), v.buf.begin(), v.buf.end());
        conn->send(w.buf, net::Channel::Reliable);
        return true;
    }
    // A console line for the server (Msg::Command): what it says comes back as notices
    void command(const std::string& line) {
        if (state == State::Joined) conn->send(proto::text(proto::Msg::Command, line), net::Channel::Reliable);
    }
    // Talking to an NPC (Msg::Talk; ServerHost::talk): "open <npc>", "ask <n>", "bye"; its answers in talks
    std::vector<std::string> talks;
    void talk(const std::string& text) {
        if (state == State::Joined) conn->send(proto::text(proto::Msg::Talk, text), net::Channel::Reliable);
    }
    bool swapped = false;
    std::string swapTo;
    glm::mat4 swapThrough{ 1.0f };
    // The game saw you go through a portal into another of the server's worlds before its word came (Msg::Crossed)
    void crossed(const std::string& world) { conn->send(proto::crossed(world, tick), net::Channel::Reliable); }
    void becomeWatcher() { watching = true; myId = 0; placed = false; predicted.clear(); predictedVel.clear(); sentFrames.clear(); }
    // (placed: the game knows where you are already: you went through here)
    void becomePlayer(uint64_t id, bool alreadyPlaced = false) {
        watching = false; myId = id; placed = alreadyPlaced;
        tick += proto::INPUT_JUMP;
        predicted.clear(); predictedVel.clear(); sentFrames.clear();
        loadoutSent.clear();                       // (the server's new side gets the arrangement again)
    }
    void advance(float ticks) { if (state == State::Joined) renderTick += ticks; }
    void leave() { conn->send(std::vector<uint8_t>{ (uint8_t)proto::Msg::Bye }, net::Channel::Reliable); }
    // Keep the connection alive without reading anything (while
    // the generator is being built on another thread)
    void keepAlive() { conn->poll(); }

    State state = State::Connecting;
    std::string refusedWhy;
    std::vector<std::string> notices;
    std::vector<proto::EventMsg> events;      // the game takes these
    std::vector<proto::GroundMsg> grounds;    // the server's ground effects, left and gone off (the game takes these too)
    std::vector<proto::SpellMsg> spells;      // the server's spells and projectiles, and spells' flashes (the game takes these)
    proto::IdMap ids;                         // the server's block / item numbers ↔ ours (from the Welcome)

    // A change to the world, for the server to do (game/WorldActions.h)
    void request(const WorldRequest& q) {
        if (state == State::Joined) conn->send(proto::request(q, &ids), net::Channel::Reliable);
    }

    Player& me;
    uint64_t myId = 0;
    uint32_t tick = 0;                        // this client's tick
    uint32_t serverTick = 0;                  // the newest snapshot's
    float    clockTime = 0.35f;

    WorldSaveManager& info;                   // the server's world settings
    std::unique_ptr<TerrainGenerator>& gen;
    std::unique_ptr<ChunkManager>& world;
    std::unique_ptr<IPhysics>& physics;
    std::unique_ptr<WorldEditor>& editor;     // unused for edits; StructureManager needs one
    std::unique_ptr<StructureManager>& structs;
    std::unordered_map<uint64_t, Remote> bodies;
    const std::string& cacheFolder() const { return folder; }
    float pingMs() const { return conn->pingMs(); }

    // ── Each frame ────────────────────────────────────────
    void receive() {
        net::Packet pk;
        while (conn->receive(pk)) handle(pk);
        if (!conn->connected() && state != State::Refused) state = State::Closed;
    }

    // Has Welcome come, and is the generator still to be built?
    // (Island worlds bake: the game runs it on a worker thread.)
    bool needsGenerator() const { return state == State::Joined && !gen; }
    void buildGenerator();

    // Where a column's voxels come from (worker threads): the seed,
    // unless the server has said it's modified (then null: it
    // arrives as ChunkData)
    std::function<ChunkPtr(int, int)> chunkSource() {
        return [this](int cx, int cz) -> ChunkPtr {
            { std::lock_guard<std::mutex> g(m); if (modified.count({ cx, cz })) return nullptr; }
            return gen->generateChunk(cx, cz);
        };
    }
    bool isModified(int cx, int cz) { std::lock_guard<std::mutex> g(m); return modified.count({ cx, cz }) > 0; }

    // Has the server placed you, and is the ground under you here
    // yet? Until both, no input is
    // sent or predicted (you'd fall through it here while the
    // server has you standing): both sides wait together.
    bool groundReady() const {
        return placed && world && world->isLoaded(ChunkManager::chunkCoord((int)std::floor(me.position.x)),
                                        ChunkManager::chunkCoord((int)std::floor(me.position.z)));
    }

    // One tick of your own: sent, and predicted here
    void step(const HumanIntent& in, glm::vec3 facing, float pitch, float dt) {
        if (state != State::Joined || !physics || !groundReady()) return;
        sendInput(in, facing, pitch);
        glm::vec3 fl(facing.x, 0.0f, facing.z);
        if (glm::length(fl) > 1e-3f) me.facing = glm::normalize(fl);
        HumanIntent pin = in;
        physics->moveHuman(me, pin, dt);
        afterPrediction();
    }
    // The same in two halves, for the game: it sends the tick's
    // input, runs its own simulation for the prediction (attacks,
    // stamina and all), then says so
    void sendInput(const HumanIntent& in, glm::vec3 facing, float pitch) {
        tick++;
        proto::InputFrame f; f.tick = tick; f.intent = in; f.facing = facing; f.pitch = pitch;
        f.viewTick = (uint32_t)std::max(0.0f, renderTick - (float)INTERP_TICKS);    // what it's showing of others
        sentFrames.push_back(f);
        while (sentFrames.size() > (size_t)proto::INPUT_REDUNDANCY) sentFrames.pop_front();
        conn->send(proto::input(std::vector<proto::InputFrame>(sentFrames.begin(), sentFrames.end()), &ids), net::Channel::Unreliable);
        // how the inventory is arranged, when it's changed
        std::string now = loadoutKey();
        if (now != loadoutSent) { conn->send(proto::loadout(me.inventory, me.combatStance, &ids, &me.kit), net::Channel::Reliable); loadoutSent = now; }
    }
    void afterPrediction() {
        predicted[tick] = me.position;
        predictedVel[tick] = me.velocity;
        while (predictedVel.size() > 240) predictedVel.erase(predictedVel.begin());
        while (predicted.size() > 240) predicted.erase(predicted.begin());
        renderTick += 1.0f;
    }

    // Another body, where it was INTERP_TICKS before the newest
    // snapshot (between the two snapshots around that moment)
    bool sample(uint64_t id, proto::BodyState& out) const {
        auto it = bodies.find(id);
        if (it == bodies.end() || it->second.history.empty()) return false;
        const auto& h = it->second.history;
        float t = renderTick - (float)INTERP_TICKS;
        if (t <= (float)h.front().first) { out = h.front().second; return true; }
        for (size_t i = 1; i < h.size(); i++)
            if (t <= (float)h[i].first) {
                const auto& a = h[i - 1]; const auto& b = h[i];
                float k = (t - (float)a.first) / std::max(1.0f, (float)(b.first - a.first));
                out = b.second;
                out.pos = glm::mix(a.second.pos, b.second.pos, k);
                glm::vec3 fa = a.second.facing, fb = b.second.facing;
                glm::vec3 f = fa + (fb - fa) * k;
                out.facing = glm::length(f) > 1e-3f ? glm::normalize(f) : fb;
                return true;
            }
        out = h.back().second;           // ahead of the newest: hold it
        return true;
    }

    size_t chunksReceived() const { return chunksIn; }

private:
    Player ownMe;
    WorldSaveManager ownInfo;
    struct Parts {
        std::unique_ptr<TerrainGenerator> gen;
        std::unique_ptr<ChunkManager> world;
        std::unique_ptr<IPhysics> physics;
        std::unique_ptr<WorldEditor> editor;
        std::unique_ptr<StructureManager> structs;
    } own;
    std::shared_ptr<net::IConnection> conn;
    std::string cache, folder;
    GameSession* session = nullptr;
    std::string loadoutSent;
    std::string loadoutKey() const {
        std::string offs;
        for (const WeaponSet& w : me.kit.sets) offs += std::to_string(w.off) + " ";
        return proto::kvText([&](std::ostream& o) { me.inventory.write(o, "inv"); }) + "stance=" + (me.combatStance ? "1" : "0") +
               "\noffs=" + offs + "\n";
    }
    std::mutex m;
    std::set<std::pair<int, int>> modified;
    std::map<std::pair<int, int>, ChunkPtr> received;     // before the world exists
    std::string pendingStructures;
    std::deque<proto::InputFrame> sentFrames;
    std::map<uint32_t, glm::vec3> predicted;
    std::map<uint32_t, glm::vec3> predictedVel;            // and how fast you were going then
    float renderTick = 0.0f;                               // in server ticks, for sampling bodies
    size_t chunksIn = 0;

    void handle(const net::Packet& pk);
    uint32_t lastSnapshot = 0;

    // The server's word on you: health and the rest as given; where
    // you are corrected by how far the prediction was off
    void reconcile(const proto::Snapshot& s);
public:
    int corrections = 0;                       // how often the prediction was put right (tests, the debug overlay)
    float worstError = 0.0f;                   // the largest misprediction seen (voxels)
    bool  placed = false;                      // the server has said where you are (nothing is predicted before)
private:
    static std::string ServerSafe(const std::string& n) {
        std::string out;
        for (char ch : n) out += (std::isalnum((unsigned char)ch) || ch == '_' || ch == '-') ? ch : '_';
        return out.empty() ? std::string("world") : out;
    }
};
