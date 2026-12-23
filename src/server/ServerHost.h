#pragma once
#include "../game/Respawn.h"
#include "GameSession.h"
#include "SaveStaging.h"
#include "../game/Kits.h"
#include "../game/Characters.h"
#include "../game/CraftRequest.h"
#include "../game/ShopRequest.h"
#include "../game/FishRequest.h"
#include "../game/Dialogue.h"
#include "../game/PlanRequest.h"
#include "../game/Commands.h"
#include "../net/Protocol.h"
#include "../net/Transport.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// ══════════════════════════════════════════════════════════
// ServerHost — the server's side of the protocol
// ══════════════════════════════════════════════════════════
// Serves one GameSession to the clients that connect through a
// listener (loopback or network: net/Transport.h). Each tick:
//
//   poll()        new connections, and what clients sent: Hello
//                 (a player joins), Input (queued by the client's
//                 tick), Request (a change to the world: checked,
//                 then done with game/WorldActions.h, the same code
//                 single player runs), Loadout, Bye
//   beforeStep()  each player's next input becomes its intent
//   (the host steps the simulation)
//   afterStep()   events out; voxel edits out; every
//                 SNAPSHOT_EVERY ticks a snapshot to each client of
//                 the bodies near it; chunks that differ from the
//                 seed sent as clients come near them; structures
//                 resent when they change
//
// Players are saved per name: <world>/players/<name>.dat, through
// the session's staging (GameSession::save's extra), and when they
// leave. A new name starts at the spawn in the world's default mode.
//
// Several worlds (server/RealmServer.h): one host per world. Only the
// main world's host takes new connections (listener); a player whose
// file says it's in another world (realm_world=) is handed to that
// world's host (route, then takeHandoffs). A player that goes through
// a portal into another world is moved there by the router (release
// here, expect there) and its client told to join again (Msg::Travel).
// Player files are kept in one folder for every world (playerFolder:
// the main world's).
//
// What a client generates itself: every chunk the seed makes. What
// it's sent: the chunks that differ (MODIFIED: saved in the world,
// or edited since), as whole columns once, then voxel by voxel.
class ServerHost {
public:
    static constexpr float DROPS_NEAR = 320.0f;        // dropped items sent to a client this near (voxels)
    struct Client {
        std::shared_ptr<net::IConnection> conn;
        std::string name;
        Player*     player = nullptr;
        bool        joined = false;
        std::map<uint32_t, proto::InputFrame> inputs;   // waiting, by client tick
        uint32_t    lastUsed = 0;                       // the last input tick applied
        HumanIntent held;                               // last intent (repeated when an input is late)
        std::unordered_map<uint64_t, std::string> known;   // bodies it's been sent a Spawn for, and the gear it showed
        std::set<std::pair<int, int>> chunks;           // modified columns it's been sent
        std::vector<uint8_t> dropsSent;                 // the dropped items last sent (Msg::Drops), and how many times still to send them
        int dropsAgain = 0;
        std::string structuresSent;                     // the text last sent
        std::string invSent;                            // its inventory as it last knew it
        WorldActions hands;                             // does its requests (what it says goes back as Notice)
        float       requestBudget = REQUEST_BURST;      // requests it may still make now
        uint32_t    lastRequestTick = 0;
        uint32_t    lastHoe = 0, lastBlast = 0;         // ticks (their cooldowns)
        std::string look, character;                    // (from its Hello: kept for a hand-over)
        ServerHost* handTo = nullptr;                   // belongs in that world: handed over after this poll
        std::string realmSent;                          // the realm state it last had
        std::string openBox;                            // the chest it has open (Msg::Container): its id, or "b<id>" a body's pack
        bool        watching = false;                   // a watch connection: no body, sees round watchAt (Hello's watch)
        glm::vec3   watchAt{ 0.0f };
        uint32_t    lastGateTick = 0;
        std::string crossTo;                            // its game saw it go through a portal into this world (Msg::Crossed)
        uint32_t    crossTick = 0, crossSince = 0;      // ... with this input; when it said so
        uint32_t    demotedTick = 0;                    // the last input used before it became a watch connection (0: never a player's)
        bool        deathSent = false;                  // told where it can respawn (Msg::Respawn) since it died
        uint32_t    lastRespawnTick = 0;
        uint32_t    lastCatch = 0;           // (fishing: game/FishRequest.h)
        uint32_t    lastLookTick = 0, lookRev = 0;   // (Msg::Look: a new look, and how many so far)
        EntityId    talking = 0;                     // the NPC it's talking to (Msg::Talk), 0 none
        std::string plansSent;                       // the plans as it last had them (Msg::Plans)
        uint32_t    lastCommandTick = 0, lastDevEditTick = 0;
        std::unique_ptr<DevTools> dev;               // an admin's dev tools for the game's console commands (its selection, clipboard)
        uint32_t    lastTalkTick = 0, talkRng = 0x9e3779b9u;
    };

    // Requests: at most REQUESTS_PER_SECOND, in bursts of
    // REQUEST_BURST; aimed no further than the hands reach (plus
    // REACH_SLACK: the third-person camera, and the body having
    // moved since the client aimed)
    static constexpr float REQUESTS_PER_SECOND = 20.0f, REQUEST_BURST = 30.0f;
    static constexpr float REACH_SLACK = 20.0f;
    static constexpr float BUILD_SLACK = 64.0f;          // a hammer's locked, nudged spot
    size_t requestsDone = 0, requestsRefused = 0;       // (tests read these)

    int chunkRadius = 8;           // columns around a player it may need (its view)
    int chunksPerTick = 2;         // whole columns sent to one client a tick, at most
    int maxPlayers = 20;
    std::vector<std::string> starterKit;   // items a new player starts with (server.toml; empty: kits.toml)
    std::string hostName = "host";         // a player not from a connection (the game hosting)
    std::function<void(const std::string&)> log = [](const std::string& s) { std::cout << s << "\n"; };

    // Several worlds (RealmServer): where a joining player belongs
    // (nullptr: here). fileWorld is its file's realm_world ("" none)
    std::function<ServerHost*(const std::string& name, const std::string& fileWorld)> route;
    std::function<ServerHost*(const std::string& world)> routeWatch;   // a watch connection's world's host
    // Into this server from another game's gate (docs/engine/characters.md): the worlds it has to walk into
    // (Msg::WorldList, for a Hello with watch "@worlds"), and this world's gate, where a watch with no
    // point (0 0 0) looks (RealmServer sets both)
    std::function<std::string()> worldList;
    std::function<bool(glm::vec3&)> gateAt;
    std::string playerFolder;              // players/<name>.dat under here (default: this world's folder)
    // Where a player whose file is from another world (gone: an instance
    // that closed) stands here (RealmServer: by the main gate)
    std::function<glm::vec3()> arrivalFromElsewhere;
    // The realm (RealmServer): what this world's players are told of it
    // (sent when it changes), and an option one picked at a gate (what
    // happened, said back to them)
    std::string realmText;
    std::function<std::string(Player&, const std::string& action)> onGate;
    // Dying (game/Respawn.h): where a dead player of this world can come back (the menu's text for them: Msg::Respawn),
    // and their pick (what's said back: "" when it went). RealmServer sets both (any of its worlds); without them,
    // this world only: its portal spot or its spawn, and its bonfire
    std::function<std::string(Player&)> respawnOptions;
    std::function<std::string(Player&, const std::string& pick)> onRespawn;
    std::string worldName() const { return session.name(); }
    GameSession& world() { return session; }

    ServerHost(GameSession& s, net::IListener& l) : ServerHost(s, &l) {}
    ServerHost(GameSession& s, net::IListener* l) : session(s), listener(l) {
        playerFolder = s.folder();
        session.sim.showFeed = true;                // spells and projectiles, for the clients to draw (Msg::Spell)
        // every changed voxel: remembered, and sent on
        session.editor->onVoxel = [this](glm::ivec3 p, uint16_t id) {
            int cx = ChunkManager::chunkCoord(p.x), cz = ChunkManager::chunkCoord(p.z);
            modified.insert({ cx, cz });
            pendingEdits.push_back({ p, id });
        };
        // columns saved in the world (or staged) differ from the seed
        for (const std::string& dir : { session.folder() + "/chunks", savestage::stageDir(session.folder()).string() + "/chunks" }) {
            std::error_code ec;
            if (!std::filesystem::exists(dir, ec)) continue;
            for (auto& e : std::filesystem::directory_iterator(dir, ec)) {
                int cx, cz;
                if (std::sscanf(e.path().filename().string().c_str(), "c_%d_0_%d.vxrp", &cx, &cz) == 2) modified.insert({ cx, cz });
            }
        }
    }
    ~ServerHost() { if (session.editor) session.editor->onVoxel = nullptr; }

    const std::vector<std::unique_ptr<Client>>& clients() const { return list; }
    uint32_t tick() const { return serverTick; }
    size_t players() const { size_t n = 0; for (auto& c : list) n += c->joined && !c->watching; return n; }

    // ── Incoming ──────────────────────────────────────────
    void poll() {
        if (listener) {
            listener->poll();
            while (auto c = listener->accept()) {
                auto cl = std::make_unique<Client>();
                cl->conn = c;
                list.push_back(std::move(cl));
            }
        }
        for (size_t i = 0; i < list.size();) {
            Client& c = *list[i];
            net::Packet pk;
            while (c.conn->connected() && !c.handTo && c.conn->receive(pk)) handle(c, pk);
            if (c.handTo) { handoffs.push_back({ std::move(list[i]), c.handTo }); list.erase(list.begin() + i); continue; }
            if (!c.conn->connected()) { leave(c); list.erase(list.begin() + i); continue; }
            i++;
        }
        // players expected from another world that never came back
        for (auto it = expected.begin(); it != expected.end();) {
            if (serverTick > it->second.until) {
                Client ghost; ghost.name = it->first; ghost.player = it->second.player; ghost.joined = true;
                log(it->first + " didn't come through: saved");
                leave(ghost);
                it = expected.erase(it);
            } else ++it;
        }
    }

    // ── Hand-overs between worlds (RealmServer) ───────────
    struct Handoff { std::unique_ptr<Client> client; ServerHost* to = nullptr; };
    std::vector<Handoff> takeHandoffs() { std::vector<Handoff> h; h.swap(handoffs); return h; }
    // A connection that said Hello here but belongs in this world: it joins
    void adopt(std::unique_ptr<Client> c) {
        c->handTo = nullptr;
        Client& cl = *c;
        list.push_back(std::move(c));
        join(cl, cl.name, cl.look, cl.character);     // (the character it brought too: it used to be this server's old copy of it)
    }
    // This player went through a portal out of this world (its body is
    // already in the other world's simulation): the client is told to
    // join again, and dropped here without a leave (no despawn of the
    // body, no save: it lives on over there)
    bool release(const Player* p) {
        for (size_t i = 0; i < list.size(); i++) {
            Client& c = *list[i];
            if (c.player != p) continue;
            c.conn->send(proto::text(proto::Msg::Travel, ""), net::Channel::Reliable);
            auto gone = proto::despawn(p->uuid);
            for (auto& o : list) if (o.get() != &c && o->joined && o->known.erase(p->uuid)) o->conn->send(gone, net::Channel::Reliable);
            list.erase(list.begin() + (long)i);
            return true;
        }
        return false;
    }
    // Seamless (the client watches the far side already): this player's
    // connection stays, watching this world round 'at' (the portal it went
    // through), told so (Msg::Swap: the world it's in now, the way through)
    bool demote(const Player* p, glm::vec3 at, const std::string& nowIn, const glm::mat4& through) {
        for (auto& cp : list) {
            Client& c = *cp;
            if (c.player != p) continue;
            c.conn->send(proto::swapMsg(nowIn, through), net::Channel::Reliable);
            auto gone = proto::despawn(p->uuid);
            for (auto& o : list) if (o.get() != &c && o->joined && o->known.erase(p->uuid)) o->conn->send(gone, net::Channel::Reliable);
            c.player = nullptr;
            c.watching = true; c.watchAt = at;
            c.demotedTick = std::max(1u, c.lastUsed); c.crossTo.clear();
            c.inputs.clear(); c.held = HumanIntent(); c.lastUsed = 0;
            return true;
        }
        return false;
    }
    // ... and its watch connection here becomes its player connection
    Client* watcherNamed(const std::string& name) {
        for (auto& c : list) if (c->watching && c->joined && c->name == name) return c.get();
        return nullptr;
    }
    void promote(Client& c, Player& p) {
        c.watching = false;
        c.player = &p;
        c.held = HumanIntent(); c.lastUsed = 0;          // (its inputs sent while it watched: used now)
        c.invSent.clear();                          // (its inventory goes with the next snapshot)
        c.hands.chests = &session.chests;
        c.hands.farms = session.farms.get();
        c.hands.ground = session.ground.get();  c.hands.wood = nullptr;
        auto conn = c.conn;
        c.hands.onSay = [conn](const std::string& s) { conn->send(proto::text(proto::Msg::Notice, s), net::Channel::Reliable); };
        c.known.erase(p.uuid);
        log(c.name + " came through to " + session.name() + " (seamless)");
    }
    // Players whose game saw them go through a portal (Msg::Crossed), with every input up to that one used, and whose
    // body here still hasn't: a hair short of it, and nothing more will come to move it. (RealmServer takes them through;
    // before 2026-12-23 the game waited 3 s and joined again, back where it started)
    static constexpr uint32_t CROSS_WAIT = 20;   // ticks for an input that's lost
    std::vector<std::pair<Player*, std::string>> dueCrossings() {
        std::vector<std::pair<Player*, std::string>> out;
        for (auto& cp : list) {
            Client& c = *cp;
            if (!c.player || c.crossTo.empty()) continue;
            if (c.lastUsed < c.crossTick && serverTick - c.crossSince < CROSS_WAIT) continue;
            if (!c.player->dead()) out.push_back({ c.player, c.crossTo });
            c.crossTo.clear();
        }
        return out;
    }
    // ... and here's where it went: its body (already in this world's
    // simulation) waits for its client to join again (a few seconds)
    static constexpr uint32_t EXPECT_TICKS = 60 * 30;
    void expect(const std::string& name, Player* p) { expected[name] = { p, serverTick + EXPECT_TICKS }; }
    bool expecting(const std::string& name) const { return expected.count(name) > 0; }
    // A body expected here that's going on somewhere else: its name ("" none)
    std::string forget(const Player* p) {
        for (auto it = expected.begin(); it != expected.end(); ++it)
            if (it->second.player == p) { std::string n = it->first; expected.erase(it); return n; }
        return "";
    }
    // A line for everyone playing in this world
    void tell(const std::string& s) {
        for (auto& c : list) if (c->joined) c->conn->send(proto::text(proto::Msg::Notice, s), net::Channel::Reliable);
    }
    // … for one of them
    void tellPlayer(const Player* p, const std::string& s) {
        for (auto& c : list) if (c->joined && c->player == p && !s.empty()) c->conn->send(proto::text(proto::Msg::Notice, s), net::Channel::Reliable);
    }
    // Is this body one of this host's players (joined or on its way)?
    bool hasPlayer(const Player* p) const {
        for (auto& c : list) if (c->player == p) return true;
        for (auto& e : expected) if (e.second.player == p) return true;
        return false;
    }

    // Each joined player's inputs for this tick. One body step per
    // input the client sent, never one it didn't (Simulation::
    // setInputs): a client whose frames are late waits a tick
    // where it is; one that's behind (a hitch, then a burst) gets
    // two steps a tick until it's caught up. Its prediction made
    // exactly those steps, so hitches no longer pull it back.
    // Only a long stall (over a second queued) drops inputs.
    static constexpr size_t INPUT_SLACK = 3;     // queued beyond this: catch up, two a tick
    static constexpr size_t INPUT_STALL = 60;    // queued beyond this: skip to the newest

    void beforeStep() {
        for (auto& cp : list) {
            Client& c = *cp;
            if (!c.joined || !c.player) continue;
            while (c.inputs.size() > INPUT_STALL) { c.lastUsed = c.inputs.begin()->first; c.inputs.erase(c.inputs.begin()); }
            size_t take = c.inputs.empty() ? 0 : c.inputs.size() > INPUT_SLACK ? 2 : 1;
            // the next one missing: wait for it, unless enough came after
            // it that it's surely lost
            if (take && c.lastUsed != 0 && c.inputs.begin()->first > c.lastUsed + 1 && c.inputs.size() <= INPUT_SLACK)
                take = 0;
            std::vector<HumanIntent> steps;
            for (size_t k = 0; k < take; k++) {
                auto it = c.inputs.begin();
                // a gap in the ticks (a lost packet the redundancy
                // didn't cover): the held intent stands in for it
                if (it->first > c.lastUsed + 1 && c.lastUsed != 0) {
                    HumanIntent in = c.held;
                    in.clearOneShots();
                    steps.push_back(in);
                    c.lastUsed++;
                    continue;
                }
                HumanIntent in = it->second.intent;
                glm::vec3 f = it->second.facing;
                f.y = 0.0f;
                if (glm::length(f) > 1e-3f) c.player->facing = glm::normalize(f);
                c.player->aimPitch = std::clamp(it->second.pitch, -89.0f, 89.0f);   // where a bow aims
                c.lastUsed = it->first;
                // lag compensation: its swings meet bodies where it saw them
                if (it->second.viewTick)
                    session.sim.setViewDelay(c.player->uuid, (int)serverTick - (int)it->second.viewTick);
                c.inputs.erase(it);
                c.held = in;
                steps.push_back(in);
            }
            if (!steps.empty()) session.sim.setIntent(c.player->uuid, steps.back());
            session.sim.setInputs(c.player->uuid, std::move(steps));
        }
    }

    // ── Outgoing ──────────────────────────────────────────
    // to the joined whose view is near a spot (as far as ground is sent)
    void sendNear(const std::vector<uint8_t>& bytes, glm::vec3 at, net::Channel ch = net::Channel::Reliable) {
        const float reach = (float)(chunkRadius + 1) * (float)VOXEL_DIM;
        for (auto& c : list) {
            if (!c->joined) continue;
            const glm::vec3 v = viewOf(*c);
            if (std::max(std::fabs(v.x - at.x), std::fabs(v.z - at.z)) <= reach) c->conn->send(bytes, ch);
        }
    }

    void afterStep() {
        serverTick++;
        // spells delivered and gone, projectiles loosed and gone: by name, for the clients' copies
        for (const Simulation::Shown& s : session.sim.takeShown()) {
            proto::SpellMsg m;
            m.owner = s.owner; m.num = s.id; m.from = s.from; m.dir = s.dir; m.at = s.at; m.power = s.power; m.child = s.child;
            if (s.what == Simulation::Shown::Cast || s.what == Simulation::Shown::Gone) {
                const spell::Def* d = gSpells.at(s.spell);
                if (!d) continue;
                m.what = s.what == Simulation::Shown::Cast ? proto::SpellMsg::Cast : proto::SpellMsg::Gone;
                m.id = d->id;
            } else {
                m.what = s.what == Simulation::Shown::Shot ? proto::SpellMsg::Shot : proto::SpellMsg::ShotGone;
                m.id = s.kind; m.gravity = s.gravity; m.range = s.range;
                if (s.drop) m.drop = gItems.get(s.drop).name;
            }
            sendNear(proto::spell(m), s.what == Simulation::Shown::Shot ? s.from : s.what == Simulation::Shown::Cast ? s.from : s.at);
        }
        // events, to everyone joined
        for (const SimEvent& e : session.sim.takeEvents()) {
            proto::EventMsg m;
            m.kind = (uint8_t)e.kind; m.a = e.a; m.b = e.b; m.attack = (uint8_t)e.attack; m.amount = e.amount;
            m.flags = (e.blocked ? 1 : 0) | (e.guardBroken ? 2 : 0) | (e.poiseBroken ? 4 : 0) | (e.knockedDown ? 8 : 0) |
                      (e.parried ? 16 : 0) | (e.riposte ? 32 : 0);
            m.at = e.at;
            events.push_back(e);
            auto bytes = proto::event(m);
            for (auto& c : list) if (c->joined) c->conn->send(bytes, net::Channel::Reliable);
            // a ground effect left or gone off: to those who have its ground, by name (clients draw them)
            if ((e.kind == SimEvent::Kind::Quake || e.kind == SimEvent::Kind::GroundActed) && e.ground >= 0)
                if (const ground::Def* gd = gGroundEffects.at(e.ground)) {
                    proto::GroundMsg g;
                    g.what = e.kind == SimEvent::Kind::Quake ? 0 : 1;
                    g.id = gd->id; g.owner = e.a; g.at = e.at; g.dir = e.dir;
                    g.delay = e.delay; g.power = e.kind == SimEvent::Kind::Quake ? e.charge : 1.0f;
                    g.amount = e.amount; g.pips = (uint8_t)std::clamp(e.count, 0, 255);
                    g.count = (uint16_t)std::clamp(e.count, 0, 65535);
                    sendNear(proto::ground(g), e.at);
                }
            // a spell's flash (its cast, a hit, a tick, an aura on or off): by name, to those near
            if (e.kind == SimEvent::Kind::Spell)
                if (const spell::Def* d = gSpells.at(e.spell)) {
                    proto::SpellMsg m;
                    m.what = proto::SpellMsg::Fx; m.id = d->id; m.stage = e.stage; m.at = e.at; m.dir = e.dir; m.owner = e.a; m.b = e.b;
                    sendNear(proto::spell(m), e.at);
                }
        }
        // voxel edits, to those who have the column (others get it whole when near)
        if (!pendingEdits.empty()) {
            for (auto& cp : list) {
                Client& c = *cp;
                if (!c.joined) continue;
                std::vector<proto::VoxelEdit> mine;
                for (const auto& e : pendingEdits)
                    if (c.chunks.count({ ChunkManager::chunkCoord(e.p.x), ChunkManager::chunkCoord(e.p.z) })) mine.push_back(e);
                if (!mine.empty()) c.conn->send(proto::edits(mine), net::Channel::Reliable);
            }
            pendingEdits.clear();
        }
        // whole columns that differ from the seed, nearest first
        for (auto& cp : list) if (cp->joined) sendChunks(*cp);
        // plans, when they've changed (the Build tab: Msg::Plans)
        if (serverTick % 15 == 7 && session.plans) {
            if (session.plans->revision() != plansRev || plansText.empty()) {
                plansRev = session.plans->revision();
                std::ostringstream os; session.plans->write(os); plansText = os.str();
            }
            for (auto& c : list)
                if (c->joined && c->plansSent != plansText) { c->conn->send(proto::text(proto::Msg::Plans, plansText), net::Channel::Reliable); c->plansSent = plansText; }
        }
        // structures, when they've changed (4 times a second at most)
        if (serverTick % 15 == 0) {
            std::ostringstream os;
            session.structs->write(os, false);
            std::string now = os.str();
            for (auto& c : list)
                if (c->joined && c->structuresSent != now) { c->conn->send(proto::text(proto::Msg::Structures, now), net::Channel::Reliable); c->structuresSent = now; }
        }
        if (serverTick % proto::SNAPSHOT_EVERY == 0) {
            for (auto& c : list) if (c->joined) sendSnapshot(*c);
            if (!session.sim.atvs().empty()) atvsEmptyLeft = 10;
            if (!session.sim.atvs().empty() || (atvsEmptyLeft > 0 && atvsEmptyLeft--)) {   // the ATVs (Msg::Atvs; none now: a few times more, so they go)
                auto bytes = proto::atvsMsg(serverTick, atvStates());
                for (auto& c : list) if (c->joined) c->conn->send(bytes, net::Channel::Unreliable);
            }
        }
        if (serverTick % 6 == 0 && session.ground)                        // dropped items (Msg::Drops)
            for (auto& c : list) {
                if (!c->joined || !c->player) continue;
                std::vector<std::pair<float, proto::DropState>> near_;
                for (const auto& d : session.ground->all()) {
                    const float l = glm::length(d.pos - c->player->position);
                    if (l < DROPS_NEAR) near_.push_back({ l, { d.id, d.item, (uint16_t)std::min(d.count, 65535), drops::gDropKinds.at(d.kind).id, d.pos } });
                }
                std::sort(near_.begin(), near_.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
                if (near_.size() > 64) near_.resize(64);
                std::sort(near_.begin(), near_.end(), [](const auto& a, const auto& b) { return a.second.id < b.second.id; });
                std::vector<proto::DropState> out;
                for (auto& n : near_) out.push_back(n.second);
                wire::Writer body; proto::putDrops(body, out);
                const bool same = body.buf == c->dropsSent;
                if (!same) c->dropsAgain = 3;                             // (unreliable: a change is sent a few times over)
                if (same && c->dropsAgain <= 0 && (out.empty() || serverTick % 60 != 0)) continue;
                c->dropsAgain--;
                c->dropsSent = body.buf;
                wire::Writer w; w.u8((uint8_t)proto::Msg::Drops); w.u32(serverTick);
                w.buf.insert(w.buf.end(), body.buf.begin(), body.buf.end());
                c->conn->send(w.buf, net::Channel::Unreliable);
            }
        // the realm, when it's changed (its clock: once a second)
        for (auto& c : list)
            if (c->joined && c->realmSent != realmText) { c->conn->send(proto::text(proto::Msg::RealmState, realmText), net::Channel::Reliable); c->realmSent = realmText; }
    }

    // What happened this tick (after afterStep), for a host that
    // also plays (the game's own player)
    std::vector<SimEvent> takeEvents() { std::vector<SimEvent> e; e.swap(events); return e; }

    // Every joined player's file, into a save's staging folder
    void savePlayers(const std::string& stage) {
        for (auto& c : list) if (c->joined && c->player) writePlayer(stage, *c);
    }
    // Disconnect everyone (shutdown)
    void kickAll(const std::string& why) {
        for (auto& c : list) { c->conn->send(proto::text(proto::Msg::Notice, why), net::Channel::Reliable); }
        for (auto& c : list) { leave(*c); c->conn->close(); }
        list.clear();
    }

    static std::string safeName(const std::string& n) {
        std::string out;
        for (char ch : n) if (std::isalnum((unsigned char)ch) || ch == '_' || ch == '-') out += ch;
        return out.substr(0, 24);
    }

private:
    GameSession& session;
    net::IListener* listener = nullptr;
    std::vector<std::unique_ptr<Client>> list;
    std::vector<Handoff> handoffs;
    struct Expected { Player* player = nullptr; uint32_t until = 0; };
    std::map<std::string, Expected> expected;
    std::set<std::pair<int, int>> modified;
    std::vector<proto::VoxelEdit> pendingEdits;
    std::vector<SimEvent> events;
    uint32_t serverTick = 0;

    // Sent before this connection became a watch one, and late (proto::INPUT_JUMP)
    static bool stale(const Client& c, uint32_t t) { return c.watching && c.demotedTick && t <= c.demotedTick + proto::INPUT_STALE; }

    void refuse(Client& c, const std::string& why) {
        c.conn->send(proto::text(proto::Msg::Refused, why), net::Channel::Reliable);
        log("refused " + (c.name.empty() ? std::string("a client") : c.name) + ": " + why);
        c.conn->close();
    }

    void handle(Client& c, const net::Packet& pk) {
        wire::Reader r(pk.data);
        auto kind = (proto::Msg)r.u8();
        // (a watcher only listens; its inputs are kept: a client that saw itself
        // go through a portal sends them here before this becomes its player
        // connection, and they're used from then on: promote)
        if (c.watching && kind != proto::Msg::Bye && kind != proto::Msg::Input && kind != proto::Msg::Arrive && kind != proto::Msg::Crossed) return;
        switch (kind) {
        case proto::Msg::Hello: {
            if (c.joined) return;
            proto::Hello h = proto::readHello(r);
            if (!r.ok()) return refuse(c, "garbled hello");
            if (h.version != proto::VERSION)
                return refuse(c, "version mismatch (server " + std::to_string(proto::VERSION) + ", you " + std::to_string(h.version) + ")");
            std::string name = safeName(h.name);
            if (name.empty()) return refuse(c, "a name is needed (letters, digits, - and _)");
            if (h.watch == "@worlds") {                  // another game's gate asks what there is to walk into
                c.conn->send(proto::text(proto::Msg::WorldList, worldList ? worldList() : std::string()), net::Channel::Reliable);
                return refuse(c, "listed");
            }
            if (!h.watch.empty()) {                      // a watch connection (the far side of a portal)
                std::istringstream ws(h.watch);
                std::string world; glm::vec3 at;
                if (!(ws >> world >> at.x >> at.y >> at.z)) return refuse(c, "garbled watch");
                ServerHost* to = routeWatch ? routeWatch(world) : (world == session.name() ? this : nullptr);
                if (!to) return refuse(c, "no world " + world + " here");
                if (glm::length(at) < 0.01f && to->gateAt) to->gateAt(at);     // (no point given: round its gate)
                c.name = name; c.watching = true; c.watchAt = at;
                if (to != this) { c.handTo = to; return; }
                join(c, name, "");
                return;
            }
            for (auto& o : list) if (o.get() != &c && o->joined && o->name == name) return refuse(c, name + " is already playing");
            if ((int)players() >= maxPlayers) return refuse(c, "the server is full");
            c.name = name; c.look = h.look; c.character = h.character;
            if (route) {
                if (ServerHost* to = route(name, fileWorld(name)); to && to != this) { c.handTo = to; return; }
            }
            join(c, name, h.look, h.character);
            break;
        }
        case proto::Msg::Arrive: {
            // a watch connection from another game's gate: its player walked through into this world
            // (seamless, docs/engine/characters.md): a player here now, with the character it brought (taken
            // as it comes), where it came out
            if (!c.watching || !c.joined) return;
            proto::ArriveMsg a = proto::readArrive(r);
            if (!r.ok()) return;
            for (auto& o : list) if (o.get() != &c && o->joined && !o->watching && o->name == c.name) return refuse(c, c.name + " is already playing");
            if ((int)players() >= maxPlayers) return refuse(c, "the server is full");
            c.watching = false; c.joined = false; c.look = a.look;
            c.realmSent.clear();                         // (the realm again, as a player's)
            join(c, c.name, a.look, a.character, &a.at, &a.facing);
            log(c.name + " walked in from another game's gate");
            break;
        }
        case proto::Msg::Input: {
            if (!c.joined) return;
            for (const proto::InputFrame& f : proto::readInput(r))
                if (!stale(c, f.tick) && f.tick > c.lastUsed && !c.inputs.count(f.tick) && c.inputs.size() < 120) c.inputs[f.tick] = f;
            break;
        }
        case proto::Msg::Crossed: {
            const std::string to = r.str(512);
            const uint32_t at = r.u32();
            if (!r.ok() || !c.joined || stale(c, at)) return;         // (gone through already: its word and ours crossed on the way)
            c.crossTo = to; c.crossTick = at; c.crossSince = serverTick;
            break;
        }
        case proto::Msg::Loadout: {
            if (!c.joined || !c.player) return;
            proto::LoadoutMsg m = proto::readLoadout(r);
            if (!r.ok()) return;
            if (proto::applyLoadout(c.player->inventory, m)) {
                c.player->combatStance = m.combatStance;
                // each loadout's off hand: only something carried that fits there
                for (int i = 0; i < CombatKit::SETS; i++) {
                    uint16_t off = m.kitOff[i];
                    c.player->kit.sets[(size_t)i].off =
                        off && c.player->inventory.find(off) >= 0 && CombatKit::fitsOff(off) ? off : 0;
                }
                c.invSent = invText(*c.player);
            } else {
                c.invSent.clear();               // refused: it's sent what the server has
            }
            break;
        }
        case proto::Msg::Request: {
            if (!c.joined || !c.player) return;
            WorldRequest q;
            if (!proto::readRequest(r, q)) return;
            std::string why = allowed(c, q);
            if (!why.empty()) {
                requestsRefused++;
                c.conn->send(proto::text(proto::Msg::Notice, why), net::Channel::Reliable);
                return;
            }
            requestsDone++;
            if (q.op == WorldRequest::Op::Rest) { rest(*c.player, q.name); break; }
            if (q.op == WorldRequest::Op::Craft) { craft(c, q); break; }
            if (q.op == WorldRequest::Op::Shop) { shop(c, q); break; }
            if (q.op == WorldRequest::Op::Fish) { fish(c, q); break; }
            if (q.op == WorldRequest::Op::Ride) { ride(c, q); break; }
            if (q.op == WorldRequest::Op::Plan) { plan(c, q); break; }
            c.hands.act(q, *c.player, *session.editor, *session.structs);
            break;
        }
        case proto::Msg::Respawn: {
            if (!c.joined || !c.player) return;
            std::string pick = r.str(32);
            if (!r.ok() || !c.player->dead() || (c.lastRespawnTick && serverTick - c.lastRespawnTick < 20)) return;
            c.lastRespawnTick = serverTick;
            std::string said = onRespawn ? onRespawn(*c.player, pick) : respawnHere(*c.player, pick);
            if (!said.empty()) c.conn->send(proto::text(proto::Msg::Notice, said), net::Channel::Reliable);
            break;
        }
        case proto::Msg::Gate: {
            if (!c.joined || !c.player || !onGate) return;
            std::string action = r.str(128);
            if (!r.ok() || (c.lastGateTick && serverTick - c.lastGateTick < 20)) return;     // (twice in a third of a second: dropped)
            c.lastGateTick = serverTick;
            std::string said = onGate(*c.player, action);
            if (!said.empty()) c.conn->send(proto::text(proto::Msg::Notice, said), net::Channel::Reliable);
            break;
        }
        case proto::Msg::Container: {
            if (!c.joined || !c.player) return;
            container(c, r.str(1 << 16));
            break;
        }
        case proto::Msg::Talk: {
            if (!c.joined || !c.player) return;
            std::string text = r.str(256);
            if (!r.ok() || (c.lastTalkTick && serverTick - c.lastTalkTick < 6)) return;    // (ten a second at most)
            c.lastTalkTick = serverTick;
            talk(c, text);
            break;
        }
        case proto::Msg::DevEdit: {
            if (!c.joined || !c.player) return;
            devEdit(c, r);
            break;
        }
        case proto::Msg::Command: {
            if (!c.joined || !c.player) return;
            std::string line = r.str(1024);
            if (!r.ok() || (c.lastCommandTick && serverTick - c.lastCommandTick < 6)) return;   // (ten a second at most)
            c.lastCommandTick = serverTick;
            command(c, line);
            break;
        }
        case proto::Msg::Look: {            // a new look (the character screen): shown to everyone from the next snapshot
            if (!c.joined || !c.player) return;
            std::string text = r.str(1 << 16);
            if (!r.ok() || (c.lastLookTick && serverTick - c.lastLookTick < proto::TICK_HZ)) return;   // (once a second at most)
            c.lastLookTick = serverTick;
            Appearance a;
            proto::kvRead(text, [&](const std::string& k, const std::string& v) { a.read(k, v); });
            c.player->appearance = a;
            c.look = text;
            c.lookRev++;
            break;
        }
        case proto::Msg::Bye: c.conn->close(); break;
        default: break;          // unknown: ignored
        }
    }

    // May this player do this? "" if so, else why not (sent back)
    std::string allowed(Client& c, const WorldRequest& q) {
        Player& p = *c.player;
        // the budget fills with time
        float since = (float)(serverTick - c.lastRequestTick) / (float)proto::TICK_HZ;
        c.lastRequestTick = serverTick;
        c.requestBudget = std::min(REQUEST_BURST, c.requestBudget + since * REQUESTS_PER_SECOND);
        if (c.requestBudget < 1.0f) return "";                          // too fast: dropped quietly
        c.requestBudget -= 1.0f;
        if (!p.rules().hasBody || p.dead()) return "you can't do that now";
        using Op = WorldRequest::Op;
        // the item used: carried (the server's inventory), and the
        // right kind for what's asked
        const Inventory& inv = p.activeInventory();
        const ItemDef& d = gItems.get(q.item);
        if (q.item && !inv.infinite && inv.count(q.item) <= 0) return "you don't have that";
        if (q.item && !d.valid()) return "unknown item";
        bool hammer = d.is(IC_TOOL) && d.tool == ToolKind::Hammer;
        switch (q.op) {
        case Op::Place:     if (!d.is(IC_BLOCK) && !d.is(IC_DECOR)) return "nothing to place"; break;
        case Op::Piece:
        case Op::Blueprint: if (!hammer) return "that needs the hammer"; break;
        case Op::Hoe:       if (d.tool != ToolKind::Hoe) return "that needs the hoe"; break;
        case Op::Blast:     if (d.tool != ToolKind::Blast) return "that needs the blast wand"; break;
        case Op::AxeHit:    if (d.tool != ToolKind::Axe) return "that needs an axe"; break;
        case Op::BreakCube: if (d.tool != ToolKind::Pickaxe || d.cubeSize <= 0) return "that needs a pickaxe"; break;
        case Op::Eat:       if (!d.food()) return "that isn't food"; break;
        case Op::Drop:      if (!q.item || q.pos.x <= 0) return "nothing to drop"; return "";   // (dropItem takes only what's carried)
        case Op::Farm:      break;   // (what it does depends on the plot and the item: world/Farms.h)
        case Op::Plan: {             // the Build tab: a hammer carried (plan() checks the reach)
            bool has = inv.infinite;
            for (const ItemStack& st : inv.slots) has = has || (!st.empty() && gItems.get(st.itemID).tool == ToolKind::Hammer);
            if (!has) return "that needs the hammer";
            return "";
        }
        default: break;
        }
        // cooldowns the client keeps too
        auto cool = [&](uint32_t& last, float s) {
            if (last && serverTick - last < (uint32_t)(s * proto::TICK_HZ) - 2) return false;
            last = serverTick;
            return true;
        };
        if (q.op == Op::Hoe && !cool(c.lastHoe, WorldActions::HOE_EVERY)) return "";
        if (q.op == Op::Blast && !cool(c.lastBlast, WorldActions::BLAST_COOLDOWN)) return "";
        if (q.op == Op::Eat) return "";                                // (eating reaches nothing)
        if (q.op == Op::Rest) return "";                               // (rest() checks it's by the fire)
        if (q.op == Op::Craft) return "";                              // (craft() checks the pot or fire is there)
        if (q.op == Op::Shop) return "";                               // (shop() checks the station is there)
        if (q.op == Op::Ride) return "";                               // (ride() checks the reach, as Simulation::mountAtv)
        if (q.op == Op::Fish) return "";                               // (fish() checks the rod, the water, the reach)
        // in reach of the eyes
        bool survival = p.mode == GameMode::Survival;
        float reach = (survival ? WorldActions::SURVIVAL_REACH : WorldActions::DEV_REACH) + REACH_SLACK;
        glm::vec3 eye = p.position + glm::vec3(0.0f, p.height * 0.9f, 0.0f);
        auto far = [&](glm::vec3 at, float limit) { return glm::length(at - eye) > limit; };
        if (q.op == Op::AxeHit ? far(q.point, reach) : far(glm::vec3(q.pos) + 0.5f, reach)) return "too far away";
        if ((q.op == Op::Piece || q.op == Op::Blueprint) && far(glm::vec3(q.lo), reach + BUILD_SLACK)) return "too far away";
        if (q.op == Op::BreakCube && (far(glm::vec3(q.lo), reach + d.cubeSize) || far(glm::vec3(q.hi), reach + 2.0f * d.cubeSize)))
            return "too far away";
        return "";
    }

    std::string playerPath(const Client& c, bool forWrite, const std::string& stage = "") const {
        std::filesystem::path rel = std::filesystem::path("players") / (c.name + ".dat");
        if (forWrite) return (std::filesystem::path(stage) / rel).string();
        return savestage::readPath(playerFolder, rel).string();
    }
    void writePlayer(const std::string& stage, const Client& c) {
        std::filesystem::create_directories(std::filesystem::path(stage) / "players");
        std::ofstream f(playerPath(c, true, stage));
        c.player->write(f);
        f << "realm_world=" << session.name() << "\n";       // (which world its position is in: RealmServer)
    }
    // the world a player's file says it's in ("" none)
    std::string fileWorld(const std::string& name) const {
        std::ifstream f(savestage::readPath(playerFolder, std::filesystem::path("players") / (name + ".dat")));
        std::string l, w;
        while (std::getline(f, l)) if (l.rfind("realm_world=", 0) == 0) w = l.substr(12);
        return w;
    }

    // character: the client's own (game/Characters.h), taken as it comes; "" this server's player of that name
    // at / facing: where it comes out (walked in from another game's gate: Msg::Arrive), else the spawn or its file's
    void join(Client& c, const std::string& name, const std::string& look, const std::string& character = "",
              const glm::vec3* at = nullptr, const glm::vec3* facing = nullptr) {
        c.name = name;
        if (c.watching) { welcomeWatcher(c); return; }
        // back from a portal: its body is here already
        if (auto ex = expected.find(name); ex != expected.end()) {
            c.player = ex->second.player;
            expected.erase(ex);
            welcome(c, *c.player);
            log(name + " came through to " + session.name());
            return;
        }
        Player& p = session.sim.addPlayer();
        c.player = &p;
        glm::vec3 spawn = glm::vec3(session.gen->spawnPoint(session.world->sizeX(), session.world->sizeZ()));
        p.spawnPoint = spawn;
        p.setMode(session.info.getDefaultMode());
        p.position = spawn + glm::vec3(0.0f, 2.0f, 0.0f);
        std::ifstream f(playerPath(c, false));
        bool returning = (bool)f;
        const std::string was = returning ? fileWorld(name) : std::string();
        const bool carried = !character.empty();
        if (carried) {
            // a character from elsewhere: everything it carries is its own; this server keeps only
            // where it is (its file's pos, facing, mode, spawn, respawns)
            proto::kvRead(character, [&](const std::string& k, const std::string& v) { if (!characters::placeKey(k)) p.read(k, v); });
            p.inventory.finishLoad();
            p.devInventory.finishLoad();
        }
        if (returning) {
            std::stringstream ss; ss << f.rdbuf();
            proto::kvRead(ss.str(), [&](const std::string& k, const std::string& v) { if (!carried || characters::placeKey(k)) p.read(k, v); });
            p.inventory.finishLoad();
            p.devInventory.finishLoad();
            if (!was.empty() && was != session.name()) {     // its position was in a world that's gone
                p.position = arrivalFromElsewhere ? arrivalFromElsewhere() : spawn + glm::vec3(0.0f, 2.0f, 0.0f);
                p.velocity = glm::vec3(0.0f);
            }
        } else if (!carried) {
            proto::kvRead(look, [&](const std::string& k, const std::string& v) { p.appearance.read(k, v); });
            // server.toml's starter_kit, or the game's kit (kits.toml)
            std::vector<KitEntry> kit;
            for (const std::string& item : starterKit) { KitEntry e; e.item = item; kit.push_back(e); }
            Kits::give(p.inventory, kit.empty() ? gKits.forWorld(worldTypeKey(session.info.getWorldType())) : kit, true, &p.kit);   // (kits.toml [world])
        }
        if (at) {
            p.position = *at; p.velocity = glm::vec3(0.0f);
            if (facing && glm::length(*facing) > 0.1f) p.facing = glm::normalize(*facing);
        }
        welcome(c, p);
        log(name + (returning ? " joined (welcome back)" : " joined (new)") + (carried ? " with their own character" : "") + ", " + std::to_string(players()) + " playing");
    }
    // A watch connection: the world (no body of its own), what's modified
    void welcomeWatcher(Client& c) {
        c.joined = true;
        proto::Welcome w;
        w.you = 0;
        w.worldName = session.info.getName();
        { std::ifstream wf(session.folder() + "/world.vxrp"); std::stringstream ss; ss << wf.rdbuf(); w.worldInfo = ss.str(); }
        w.serverTick = serverTick;
        w.names = proto::localNames();
        c.conn->send(proto::welcome(w), net::Channel::Reliable);
        c.conn->send(proto::modified(std::vector<std::pair<int, int>>(modified.begin(), modified.end())), net::Channel::Reliable);
        log(c.name + " watching " + session.name());
    }
    void welcome(Client& c, Player& p) {
        c.invSent = invText(p);
        c.joined = true;
        // its requests: done for it, what's said sent back
        c.hands.chests = &session.chests;
        c.hands.farms = session.farms.get();
        c.hands.ground = session.ground.get();  c.hands.wood = nullptr;                    // (clients don't see falling logs yet: the wood goes to the player)
        auto conn = c.conn;
        c.hands.onSay = [conn](const std::string& s) { conn->send(proto::text(proto::Msg::Notice, s), net::Channel::Reliable); };
        proto::Welcome w;
        w.you = p.uuid;
        w.worldName = session.info.getName();
        { std::ifstream wf(session.folder() + "/world.vxrp"); std::stringstream ss; ss << wf.rdbuf(); w.worldInfo = ss.str(); }
        w.player = proto::kvText([&](std::ostream& o) { p.write(o); });
        w.serverTick = serverTick;
        w.names = proto::localNames();
        c.conn->send(proto::welcome(w), net::Channel::Reliable);
        // the columns that differ from the seed: the client waits for these
        c.conn->send(proto::modified(std::vector<std::pair<int, int>>(modified.begin(), modified.end())), net::Channel::Reliable);
    }

    void leave(Client& c) {
        if (!c.joined || !c.player) return;
        std::string stage = savestage::stageDir(playerFolder).string();
        writePlayer(stage, c);                       // staged, committed with the world's next commit
        auto gone = proto::despawn(c.player->uuid);
        for (auto& o : list) if (o.get() != &c && o->joined && o->known.erase(c.player->uuid)) o->conn->send(gone, net::Channel::Reliable);
        session.sim.removePlayer(c.player->uuid);
        log(c.name + " left");
        c.player = nullptr;
        c.joined = false;
    }

    // ── Chests (Msg::Container) ───────────────────────────
    // open: in reach, it's sent (ContainerState); set: the chest's and the
    // player's items as the client arranged them, taken if nothing was
    // made or lost (the same items between the two) and it isn't a
    // showcase, else the truth is sent back; close
    static constexpr float BOX_REACH = 48.0f;          // vox from the chest
    const StructureInstance* boxAt(uint32_t id, const StructureType** type) {
        const StructureInstance* found = nullptr;
        session.structs->forEachInstance([&](const StructureInstance& si) { if (si.id == id) found = &si; });
        if (!found) return nullptr;
        const StructureType* t = gStructures.get(found->type);
        if (!t || t->slots <= 0) return nullptr;
        if (type) *type = t;
        return found;
    }
    // What a key names: a chest ("12") or a dead body's pack ("b<entity id>"), in reach (else null)
    static constexpr float BODY_REACH = 24.0f;         // vox from the body (as the game's bodyInView)
    Container* boxFor(const std::string& key, glm::vec3 at) {
        if (key.size() > 1 && key[0] == 'b') {
            Npc* n = session.sim.npcs().find((EntityId)std::strtoull(key.c_str() + 1, nullptr, 10));
            if (!n || !n->dead() || glm::length(n->position - at) > BODY_REACH) return nullptr;
            return &n->pack;
        }
        const StructureType* t = nullptr;
        const uint32_t id = (uint32_t)std::strtoul(key.c_str(), nullptr, 10);
        const StructureInstance* si = id ? boxAt(id, &t) : nullptr;
        if (!si || glm::length(glm::vec3(si->origin) - at) > BOX_REACH) return nullptr;
        return &session.chests.get(id, *t);
    }
    void sendBox(Client& c, const std::string& id, Container& cc) {
        std::ostringstream o;
        o << id << "\n";
        cc.write(o, "c");
        c.conn->send(proto::text(proto::Msg::ContainerState, o.str()), net::Channel::Reliable);
    }
    static void countInto(const Inventory& inv, std::map<uint16_t, long>& n, int sign) {
        for (const ItemStack& s : inv.slots) if (!s.empty()) n[s.itemID] += sign * (long)s.count;
    }
    void container(Client& c, const std::string& text) {
        std::istringstream in(text);
        std::string op, id;
        in >> op >> id;
        if (op == "close") { c.openBox.clear(); return; }
        Container* found = boxFor(id, c.player->position);
        if (!found || c.player->dead()) { c.openBox.clear(); return; }
        Container& cc = *found;
        if (op == "open" && id[0] != 'b' && session.burstChest((uint32_t)std::strtoul(id.c_str(), nullptr, 10))) {   // first opened: its finds float out
            c.openBox.clear();
            c.conn->send(proto::text(proto::Msg::Notice, "its finds float out"), net::Channel::Reliable);
            return;
        }
        if (op == "open") { cc.read(); c.openBox = id; sendBox(c, id, cc); return; }
        if (op != "set" || id != c.openBox) return;
        // the two as the client has them
        Inventory box; box.storage = true; box.capacity = cc.read().capacity;
        Inventory mine;
        std::string line;
        std::getline(in, line);
        bool second = false;
        while (std::getline(in, line)) {
            if (line == "--") { second = true; continue; }
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            if (second) mine.read(line.substr(0, eq), line.substr(eq + 1), "inv");
            else box.read(line.substr(0, eq), line.substr(eq + 1), "c");
        }
        box.finishLoad(); mine.finishLoad();
        std::map<uint16_t, long> n;
        countInto(cc.read(), n, 1); countInto(c.player->inventory, n, 1);
        countInto(box, n, -1); countInto(mine, n, -1);
        bool same = !cc.showcase;
        for (auto& [item, k] : n) same = same && k == 0;
        for (int i = box.capacity; i < Inventory::SLOTS && same; i++) same = box.slots[i].empty();
        if (!same) { sendBox(c, id, cc); c.invSent.clear(); return; }      // (the truth back: its next snapshot has the inventory)
        for (int i = 0; i < Inventory::SLOTS; i++) cc.read().slots[i] = box.slots[i];
        // the items where the client put them; what's worn and held stays,
        // where its slot still has the same item (its Loadout follows)
        Inventory& pi = c.player->inventory;
        Inventory was = pi;
        for (int i = 0; i < Inventory::SLOTS; i++) pi.slots[i] = mine.slots[i];
        for (int e = 0; e < EQUIP_SLOTS; e++) {
            int s = pi.equip[e];
            if (s >= 0 && (s >= Inventory::SLOTS || pi.slots[s].itemID != was.slots[s].itemID)) pi.equip[e] = -1;
        }
        c.invSent.clear();                                       // (the inventory as taken goes back with its next snapshot)
        for (auto& o : list)                                     // others with it open: what's in it now
            if (o.get() != &c && o->joined && o->openBox == id) sendBox(*o, id, cc);
    }

    // where a client sees from: its body, or a watcher's point
    static glm::vec3 viewOf(const Client& c) { return c.player ? c.player->position : c.watchAt; }
    void sendChunks(Client& c) {
        if (!c.player && !c.watching) return;
        const glm::vec3 at = viewOf(c);
        int pcx = ChunkManager::chunkCoord((int)std::floor(at.x));
        int pcz = ChunkManager::chunkCoord((int)std::floor(at.z));
        std::vector<std::pair<int, std::pair<int, int>>> want;
        for (auto& col : modified) {
            int d = std::max(std::abs(col.first - pcx), std::abs(col.second - pcz));
            if (d <= chunkRadius && !c.chunks.count(col)) want.push_back({ d, col });
        }
        std::sort(want.begin(), want.end());
        int sent = 0;
        for (auto& [d, col] : want) {
            if (sent >= chunksPerTick) break;
            ChunkPtr owned;
            Chunk* ch = session.world->getChunk(col.first, col.second);
            if (!ch) { owned = session.chunkSource()(col.first, col.second); ch = owned.get(); }
            if (!ch) continue;
            c.conn->send(proto::chunkData(col.first, col.second, *ch), net::Channel::Reliable);
            c.chunks.insert(col);
            sent++;
        }
    }

    static proto::BodyState stateOf(const Human& h) {
        proto::BodyState b;
        b.id = h.uuid; b.pos = h.position; b.vel = h.velocity; b.facing = h.facing;
        b.health = h.health; b.maxHealth = h.maxHealth; b.stamina = h.stamina;
        std::string held; bool combat = false;
        Simulation::handsOf(h, held, combat);
        b.held = held;
        b.off = Simulation::offHandOf(h);
        b.flags = (h.grounded ? proto::BodyState::F_GROUNDED : 0) | (h.crouching ? proto::BodyState::F_CROUCH : 0) |
                  (h.sprinting ? proto::BodyState::F_SPRINT : 0) | (h.flying ? proto::BodyState::F_FLY : 0) |
                  (h.guarding ? proto::BodyState::F_GUARD : 0) | (h.dead() ? proto::BodyState::F_DEAD : 0) |
                  (combat ? proto::BodyState::F_COMBAT : 0) | (h.ragdoll.controlsLocked() ? proto::BodyState::F_LIMP : 0);
        b.move = (uint8_t)h.move; b.moveTimer = h.moveTimer;
        if (h.attack.active()) { b.attack = h.attack.def().id; b.attackT = h.attack.t; b.attackDir = h.attack.dir; b.attackFocus = (uint8_t)h.attack.focus; }
        b.focus = h.focus; b.mana = h.mana;
        if (h.isPlayer())                           // the axe swing, for others to see
            if (const Player& p = static_cast<const Player&>(h); p.swing.active()) { b.flags |= proto::BodyState::F_SWING; b.swingT = p.swing.t; }
        if (h.attack.active() && h.attack.kind == AttackKind::Cast) b.flags |= proto::BodyState::F_CAST;   // (its cast clip)
        if (!h.isPlayer()) {                        // a monster's swing (its clip) and a hopper's lunge
            const Npc& n = static_cast<const Npc&>(h);
            if (n.swing >= 0 && n.swing < 256) { b.flags |= proto::BodyState::F_MON_SWING; b.monSwing = (uint8_t)n.swing; b.monSwingT = n.swingT; }
            if (n.stateName == "combat" && !n.type->person()) b.flags |= proto::BodyState::F_COMBAT;   // (a monster stands wary)
            if (n.hop.lunging) b.flags |= proto::BodyState::F_LUNGE;
        }
        return b;
    }

    static std::string invText(const Player& p) {
        return proto::kvText([&](std::ostream& o) {
            p.inventory.write(o, "inv"); p.bank.write(o); p.journal.write(o);
            if (p.lure && p.lureBites > 0) o << "lure=" << gItems.get(p.lure).name << " " << p.lureBites << "\n";
            if (p.bait) o << "bait=" << gItems.get(p.bait).name << "\n";
            for (const Human::FoodOn& f : p.foods)               // meals on, for the HUD: to 5 s (so this isn't resent every tick)
                if (f.item) o << "food=" << gItems.get(f.item).name << " " << std::ceil(f.left / 5.0f) * 5.0f << "\n";
        }) + "stance=" + (p.combatStance ? "1" : "0") + "\nmode=" + gameModeKey(p.mode) + "\n";
    }

    // Cooking, field crafting, roasting (game/CraftRequest.h): made from the server's
    // copy of the inventory, at a pot or fire that's really there; the new inventory
    // goes back with the next snapshot (invText), what was made as a notice
    void craft(Client& c, const WorldRequest& q) {
        Player& p = *c.player;
        const std::string st = craftreq::stationOf(q);
        std::string said;
        if (st != "pot" && st != "field" && st != "roast") said = "you can't make that";
        else if (!craftreq::nearStation(*session.structs, st, p.position)) said = st == "pot" ? "you need to be at a cooking pot" : "you need to be by a fire";
        else said = craftreq::run(p.activeInventory(), q);
        if (!said.empty()) c.conn->send(proto::text(proto::Msg::Notice, said), net::Channel::Reliable);
    }

    // ── Admins: dev tools and the console on a server ─────
    // The server's console gives them (op <name>; server.toml admins);
    // an admin in Test Play may use the dev tools (Msg::DevEdit: the
    // edits made here, undoable from the server's console) and the
    // commands below from the game's console (Msg::Command)
public:
    std::set<std::string> admins;
    std::function<std::string(const std::vector<std::string>&)> onPortalCommand;   // (RealmServer::portalCommand)
private:
    bool isAdmin(const Client& c) const { return admins.count(c.name) > 0; }
    void tell(Client& c, const std::string& s) { if (!s.empty()) c.conn->send(proto::text(proto::Msg::Notice, s), net::Channel::Reliable); }
    void devEdit(Client& c, wire::Reader& r) {
        if (!isAdmin(c)) return tell(c, "only the server's admins can use dev tools here (op <name> in its console)");
        if (c.player->mode == GameMode::Survival) return tell(c, "dev tools work in Test Play");
        if (c.lastDevEditTick && serverTick - c.lastDevEditTick < 6) return tell(c, "too fast: one edit at a time");
        c.lastDevEditTick = serverTick;
        EditBatch b;
        b.source = EditSource::Dev;
        b.label = r.str(64);
        const int only = (int)r.u32();
        const uint64_t nNames = r.var();
        if (!r.ok() || nNames > 4096) return;
        std::vector<uint16_t> ids;
        for (uint64_t i = 0; i < nNames && r.ok(); i++) {
            const std::string n = r.str(128);
            const uint16_t id = n == "air" ? (uint16_t)BLOCK_AIR : gRegistry.getIDByName(n);
            if (n != "air" && !id) return tell(c, "the server has no block '" + n + "'");
            ids.push_back(id);
        }
        const uint64_t n = r.var();
        if (!r.ok() || n > (uint64_t)proto::DEV_EDIT_MAX) return tell(c, "too big for one edit on a server");
        for (uint64_t i = 0; i < n && r.ok(); i++) {
            const int x = (int)r.u32(), y = (int)r.u32(), z = (int)r.u32();
            const uint16_t k = r.u16();
            if (k < ids.size()) b.set(x, y, z, ids[k]);
        }
        if (!r.ok()) return;
        if (only >= 0) b.onlyReplace = only < (int)ids.size() ? ids[(size_t)only] : -2;
        if (log) log(c.name + ": dev " + b.label + " (" + std::to_string(b.size()) + " voxels)");
        session.editor->submit(std::move(b));
    }
    void command(Client& c, const std::string& line) {
        std::istringstream in(line);
        std::vector<std::string> a;
        for (std::string w; in >> w;) a.push_back(w);
        if (a.empty()) return;
        if (!isAdmin(c)) return tell(c, "only the server's admins can run '" + a[0] + "' here (op <name> in its console)");
        Player& p = *c.player;
        auto num = [&](size_t i, float d) { return i < a.size() ? (float)std::atof(a[i].c_str()) : d; };
        const std::string& w = a[0];
        if (log) log(c.name + ": " + line);
        if (w == "help" && a.size() == 1) return tell(c, "on this server: give <item> [n], tp <x y z>, heal, mode <survival|test>, time <hour>, spawn <npc> [n], ground <effect> [distance] [pips], killall [radius], roaming [on|off], portal ..., players; and the game's console commands (fill, village, blueprint, flatten ...: help <command>)");
        if (w == "give") {
            const uint16_t id = a.size() > 1 ? gItems.find(a[1]) : 0;
            if (!id) return tell(c, "give <item> [n]: no item '" + (a.size() > 1 ? a[1] : std::string()) + "'");
            const int k = std::clamp((int)num(2, 1.0f), 1, 9999);
            const int left = p.activeInventory().add(id, k);
            c.invSent.clear();
            return tell(c, "+" + std::to_string(k - left) + " " + gItems.get(id).displayName);
        }
        if (w == "tp") {
            if (a.size() < 4) return tell(c, "tp <x y z>");
            p.position = glm::vec3(num(1, 0), num(2, 0), num(3, 0)); p.velocity = glm::vec3(0.0f); p.resetMotion();
            return tell(c, "moved");
        }
        if (w == "heal") { p.health = p.maxHealth; p.stamina = p.maxStamina; return tell(c, "healed"); }
        if (w == "mode") {                  // (Test Play is "dev" in saves; the client hears with its pack: invText mode=)
            const GameMode m = a.size() > 1 ? gameModeFromKey(a[1] == "test" ? std::string("dev") : a[1], p.mode) : p.mode;
            if (a.size() < 2 || m == p.mode) return tell(c, std::string("mode ") + gameModeKey(p.mode) + "   (mode survival | test | spectator)");
            p.setMode(m);
            return tell(c, std::string("mode ") + (m == GameMode::Dev ? "Test Play" : gameModeKey(m)));
        }
        if (w == "time") {
            if (a.size() < 2) return tell(c, "time <hour 0-24>");
            session.sim.day.time = std::fmod(std::max(0.0f, num(1, 12.0f)), 24.0f) / 24.0f;
            return tell(c, "the time is " + a[1] + ":00");
        }
        if (w == "spawn") {
            if (a.size() < 2 || !gNpcTypes.find(a[1])) return tell(c, "spawn <npc type> [n]");
            const int k = std::clamp((int)num(2, 1.0f), 1, 20);
            const glm::vec3 f = glm::length(glm::vec2(p.facing.x, p.facing.z)) > 0.01f ? glm::normalize(glm::vec3(p.facing.x, 0, p.facing.z)) : glm::vec3(0, 0, -1);
            for (int i = 0; i < k; i++) session.sim.npcs().spawn(a[1], p.position + f * (12.0f + 4.0f * i), -f);
            return tell(c, "spawned " + std::to_string(k) + " " + a[1]);
        }
        if (w == "ground") {                // the same as the game's console command (game/Commands.cpp)
            if (a.size() < 2) return tell(c, "ground <effect> [distance] [pips]");
            glm::vec3 f(p.facing.x, 0.0f, p.facing.z);
            f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, -1);
            const glm::vec3 at = session.sim.groundUnder(p.position + f * num(2, 12.0f) + glm::vec3(0, 2, 0));
            return tell(c, session.sim.leaveGround(a[1], p.uuid, at, f, 1.0f, 0.0f, (int)num(3, 0.0f)) ? "left " + a[1] : "no ground effect '" + a[1] + "'");
        }
        if (w == "killall") {
            const float rad = num(1, 64.0f);
            int k = 0;
            for (auto& n : session.sim.npcs().all())
                if (!n->dead() && glm::length(n->position - p.position) <= rad) { n->health = 0.0f; k++; }
            return tell(c, "killed " + std::to_string(k));
        }
        if (w == "roaming") {
            if (a.size() > 1) session.sim.roaming.enabled = a[1] == "on";
            return tell(c, std::string("roaming spawns ") + (session.sim.roaming.enabled ? "on" : "off"));
        }
        if (w == "portal") {
            if (!onPortalCommand) return tell(c, "no portals on this server");
            return tell(c, onPortalCommand(std::vector<std::string>(a.begin() + 1, a.end())));
        }
        if (w == "players") {
            std::string s;
            for (auto& o : list) if (o->joined) s += (s.empty() ? "" : ", ") + o->name + (isAdmin(*o) ? " (admin)" : "");
            return tell(c, s.empty() ? "nobody" : s);
        }
        if (gameCommands().all().count(w) || w == "help") return gameCommand(c, line);
        tell(c, "the server doesn't know '" + w + "' (help)");
    }
    // The game's console commands (game/Commands.cpp), run here on the server's world for an admin: the
    // same registry as single player's, with the admin's own dev tools; world edits reach everyone as
    // edits do (onVoxel), the rest as the server's state does
    static CommandRegistry& gameCommands() {
        static CommandRegistry r;
        static const bool made = (registerDefaultCommands(r), true);
        (void)made;
        return r;
    }
    void gameCommand(Client& c, const std::string& line) {
        Player& p = *c.player;
        if (!c.dev) c.dev = std::make_unique<DevTools>();
        c.dev->attach(session.editor.get());
        static const RaycastResult nothing;               // (no crosshair here: a command takes coordinates)
        CommandContext ctx{ p, *c.dev, nothing, session.structs.get(),
            [&](GameMode m) { p.setMode(m); },
            [&]() { tell(c, "the server saves on its own (its console: save)"); },
            [&](const std::string& s) { tell(c, s); },
            &session.sim.npcs(), &session.sim, &session.chests };
        ctx.gen = session.gen.get();
        ctx.info = &session.info;
        ctx.plans = session.plans.get();
        ctx.farms = session.farms.get();
        ctx.economy = &session.economy;
        ctx.portal = [&](const std::vector<std::string>& a) { tell(c, onPortalCommand ? onPortalCommand(a) : std::string("no portals on this server")); };
        ctx.portalGun = [&](const std::vector<std::string>&) { tell(c, "the portal gun is single player's"); };
        if (!gameCommands().run(line, ctx)) tell(c, "the server doesn't know '" + line + "' (help)");
        c.invSent.clear();                                // (a kit, a give: its pack goes again)
    }

    // ── Plans (the hammer's Build tab: game/PlanRequest.h) ─
    // An edit runs on the server's plans, near the body; every client gets
    // the plans when they change (Msg::Plans, PlanManager::write)
    void plan(Client& c, const WorldRequest& q) {
        if (!session.plans) return;
        const std::string said = planreq::run(*session.plans, q.name, &c.player->position);
        if (!said.empty()) c.conn->send(proto::text(proto::Msg::Notice, said), net::Channel::Reliable);
    }
    uint64_t plansRev = 0;
    std::string plansText;

    // ── ATVs (sim/Atv.h) ──────────────────────────────────
    // On and off as requests; every ATV goes to every client with the
    // snapshots (Msg::Atvs), the rider's own predicted from its inputs
    void ride(Client& c, const WorldRequest& q) {
        Player& p = *c.player;
        if (q.mode == 0) { if (p.riding) session.sim.dismountAtv(p); return; }
        const uint32_t id = (uint32_t)std::strtoul(q.name.c_str(), nullptr, 10);
        if (!p.rules().hasBody || !session.sim.mountAtv(p, id))
            c.conn->send(proto::text(proto::Msg::Notice, std::string("you can't get on that")), net::Channel::Reliable);
    }
    std::vector<proto::AtvState> atvStates() {
        std::vector<proto::AtvState> out;
        for (const auto& a : session.sim.atvs()) {
            proto::AtvState s;
            s.id = a->id; s.owner = a->owner; s.rider = a->rider; s.pos = a->pos; s.vel = a->vel;
            s.heading = a->heading; s.pitch = a->pitch; s.roll = a->roll; s.yawRate = a->yawRate; s.pitchVel = a->pitchVel; s.rollVel = a->rollVel;
            s.health = a->health; s.steerAngle = a->steerAngle; s.trickT = a->trickT; s.emoteT = a->emoteT;
            for (int i = 0; i < 4; i++) s.wheelExt[i] = a->wheelExt[i];
            s.trick = (int8_t)std::clamp(a->trick, -1, 127); s.grounded = a->grounded;
            out.push_back(s);
        }
        return out;
    }
    int atvsEmptyLeft = 0;                  // empty lists still to send (unreliable: one might be lost)

    // ── Talking (Msg::Talk) ───────────────────────────────
    // "open <npc>": in reach and free, it's ours (the NPC's menu lock, as
    // in single player); back "line <npc> <what it says>" (game/Dialogue.h),
    // "trade <npc> <trader id>" for a shopkeeper, "busy <npc> <why>".
    // "ask <n>": dialogue::questions()[n]. "bye": free again. It closing
    // on its own (a fight, walking off) is the MenuClosed event, as offline
    static constexpr float TALK_REACH = 16.0f;         // vox, flat (the game picks within 10)
    void talk(Client& c, const std::string& text) {
        std::istringstream in(text);
        std::string op; in >> op;
        Player& p = *c.player;
        auto send = [&](const std::string& s) { c.conn->send(proto::text(proto::Msg::Talk, s), net::Channel::Reliable); };
        auto flat = [&](const Npc& n) { return glm::length(glm::vec2(n.position.x - p.position.x, n.position.z - p.position.z)); };
        auto lineOf = [&](Npc& n, dialogue::Topic t) {
            return n.life.on || n.typeId == "guard" ? dialogue::say(n, t, session.sim.day.time * 24.0f, session.sim.npcs(), c.talkRng) : std::string();
        };
        if (op == "bye") {
            if (Npc* n = c.talking ? session.sim.npcs().find(c.talking) : nullptr; n && n->menuWith == p.uuid) session.sim.closeMenu(n->uuid);
            c.talking = 0;
            return;
        }
        if (op == "open") {
            EntityId id = 0; in >> id;
            Npc* n = session.sim.npcs().find(id);
            if (!n || n->dead() || p.dead() || flat(*n) > TALK_REACH) return;
            const std::string who = std::to_string(n->uuid) + " ";
            if (c.talking && c.talking != id) { if (Npc* o = session.sim.npcs().find(c.talking)) session.sim.closeMenu(o->uuid); c.talking = 0; }
            const NpcType* t = gNpcTypes.find(n->typeId);
            const bool trader = t && !t->trader.empty();
            if (trader && !trade::gTraders.find(t->trader)) return send("busy " + who + "(no trader '" + t->trader + "' on the server)");
            if ((n->menuWith && n->menuWith != p.uuid) || !session.sim.openMenu(n->uuid, p.uuid))
                return send("busy " + who + n->name + (trader ? " won't trade now" : " won't talk now"));
            c.talking = n->uuid;
            if (trader) return send("trade " + who + t->trader);
            return send("line " + who + lineOf(*n, dialogue::Topic::Greet));
        }
        if (op == "ask") {
            size_t k = 99; in >> k;
            const auto& qs = dialogue::questions();
            Npc* n = c.talking ? session.sim.npcs().find(c.talking) : nullptr;
            if (!n || k >= qs.size()) return;
            send("line " + std::to_string(n->uuid) + " " + lineOf(*n, qs[k].first));
        }
    }
    // A shopkeeper (npcs.toml `trader`) the player is trading with stands in for a stall
    bool nearTrader(const Player& p, const std::string& where) {
        if (where.rfind("trade:", 0) != 0) return false;
        for (auto& n : session.sim.npcs().all()) {
            const NpcType* t = n->dead() ? nullptr : gNpcTypes.find(n->typeId);
            if (t && "trade:" + t->trader == where && glm::length(n->position - p.position) <= shopreq::STATION_REACH + 4.0f) return true;
        }
        return false;
    }

    // Selling, the bank, traders (game/ShopRequest.h): the server's pack and bank, at a
    // station that's really there; both go back with the next snapshot (invText)
    void shop(Client& c, const WorldRequest& q) {
        Player& p = *c.player;
        const std::string where = shopreq::whereOf(q);
        std::string said = shopreq::nearStation(*session.structs, where, p.position) || nearTrader(p, where) ? shopreq::run(p, q)
                         : where == "bank" ? "you need to be at a bank chest" : where == "market" ? "you need to be at the fish market" : "you need to be at their stall";
        if (!said.empty()) c.conn->send(proto::text(proto::Msg::Notice, said), net::Channel::Reliable);
    }

    // Fishing (game/FishRequest.h): the rod is the client's, what it lands is the server's
    void fish(Client& c, const WorldRequest& q) {
        Player& p = *c.player;
        auto tell = [&](const std::string& s) { if (!s.empty()) c.conn->send(proto::text(proto::Msg::Notice, s), net::Channel::Reliable); };
        if (q.mode == 2) { tell(p.fitLure(q.item)); return; }
        if (q.mode == 3) { tell(p.baitHook(q.item)); return; }
        if (!fishreq::carriesRod(p)) return tell("you need a fishing rod");
        if (q.mode == 1) { tell(p.lureBite()); tell(p.baitBite()); return; }
        if (q.mode != 0) return;
        const fishing::Catch* k = fishreq::findCatch(q.name);
        if (!k) return tell("the server doesn't know that catch");
        if (c.lastCatch && serverTick - c.lastCatch < (uint32_t)(fishreq::CATCH_EVERY * proto::TICK_HZ)) return;   // (too quick: dropped)
        if (glm::length(q.point - p.position) > fishing::Rod::MAX_LINE + REACH_SLACK) return tell("the line can't reach that far");
        const glm::ivec3 at = glm::ivec3(glm::floor(q.point));
        bool wet = false;
        for (int dy = -2; dy <= 1 && !wet; dy++) wet = session.editor->typeAt(at + glm::ivec3(0, dy, 0)) == BLOCK_WATER;
        if (!wet) return tell("the bobber isn't in water");
        if (!fishreq::livesIn(*k, q.spec)) return tell("that doesn't live in this water");
        c.lastCatch = serverTick;
        if (k->monster()) {                       // out of the water at them (main.cpp does the same in single player)
            if (k->one) for (const auto& n : session.sim.npcs().all()) if (n->typeId == k->npc && !n->dead()) return tell("it's already up");
            session.sim.landMonster(k->npc, q.point, p);
        }
        tell(fishreq::give(p, *k, q.speed, q.spec, serverTick * 2654435761u ^ (uint32_t)p.uuid));
    }

    // ── Dying and coming back (game/Respawn.h) ────────────
    // A bonfire or bed rested at (WorldRequest::Op::Rest): healed, and the player's respawn spot (any world's)
    void rest(Player& p, const std::string& idText) {
        const uint32_t id = (uint32_t)std::strtoul(idText.c_str(), nullptr, 10);
        const StructureInstance* rs = nullptr;
        session.structs->forEachInstance([&](const StructureInstance& si) { if (si.id == id) rs = &si; });
        const StructureType* t = rs ? gStructures.get(rs->type) : nullptr;
        if (!t || !(t->hasTag("rest") || t->hasTag("bed"))) return;
        if (glm::length(glm::vec3(rs->origin) - p.position) > 14.0f) return;    // (it has to be there)
        p.health = p.maxHealth;
        p.stamina = p.maxStamina;
        p.chooseSpawn(p.position);
        const respawn::Spot spot{ session.name(), p.position, t->displayName, false };
        if (t->hasTag("bed")) p.respawnAt.bed = spot; else p.respawnAt.restedAt(spot);
    }
    // This world only (no RealmServer): the portal spot if it's here, else the world's spawn; the bonfire if it's here
    std::vector<respawn::Option> optionsHere(Player& p) {
        respawn::Spot fallback{ session.name(), glm::vec3(session.gen->spawnPoint(session.world->sizeX(), session.world->sizeZ())), "", true };
        const std::string me = session.name();
        return respawn::options(p.respawnAt, me, fallback, [&](const std::string& w) { return w == me; }, [](const std::string&) { return std::string(); });
    }
    std::string respawnHere(Player& p, const std::string& pick) {
        for (const respawn::Option& o : optionsHere(p))
            if (pick == respawn::key(o.where)) { session.sim.respawn(p, o.spot.pos, o.spot.ground); return ""; }
        return "you can't come back there";
    }

    void sendSnapshot(Client& c) {
        if (!c.player && !c.watching) return;
        const glm::vec3 at = viewOf(c);
        // dead: where it can come back (once a death; a revive or a respawn clears it)
        if (c.player) {
            if (!c.player->dead()) c.deathSent = false;
            else if (!c.deathSent) {
                c.deathSent = true;
                std::string t = respawnOptions ? respawnOptions(*c.player) : respawn::writeOptions(optionsHere(*c.player), c.player->deadFor);
                c.conn->send(proto::text(proto::Msg::Respawn, t), net::Channel::Reliable);
            }
        }
        // its inventory, when it's not what the client has (a pickup, a refused arrangement)
        if (c.player) if (std::string now = invText(*c.player); now != c.invSent) {
            c.conn->send(proto::text(proto::Msg::PlayerState, now), net::Channel::Reliable);
            c.invSent = now;
        }
        proto::Snapshot s;
        s.serverTick = serverTick;
        s.ackTick = c.lastUsed;
        s.clock = session.sim.day.time;
        if (c.player) s.you = stateOf(*c.player);
        std::unordered_set<uint64_t> seen;
        auto consider = [&](const Human& h, uint8_t kind, const std::string& name, const std::string& type, const Appearance& look,
                            const std::string& gear) {
            if (c.player && h.uuid == c.player->uuid) return;
            if (glm::length(h.position - at) > proto::VIEW_RANGE) return;
            seen.insert(h.uuid);
            auto kn = c.known.find(h.uuid);
            if (kn == c.known.end() || kn->second != gear) {       // new in view, or dressed differently
                proto::SpawnMsg sp;
                sp.id = h.uuid; sp.kind = kind; sp.name = name; sp.type = type; sp.gear = gear;
                if (kind == 1) sp.summoner = static_cast<const Npc&>(h).summoner;      // (whose side it's on)
                sp.look = proto::kvText([&](std::ostream& o) { look.write(o); });
                c.conn->send(proto::spawn(sp), net::Channel::Reliable);
                c.known[h.uuid] = gear;
            }
            s.bodies.push_back(stateOf(h));
        };
        for (auto& pl : session.sim.players()) {
            if (!pl->rules().hasBody) continue;                     // a spectator
            std::string name = hostName;
            uint32_t rev = 0;
            for (auto& oc : list) if (oc->player == pl.get()) { name = oc->name; rev = oc->lookRev; }
            std::string gear = rev ? "#" + std::to_string(rev) + " " : std::string();   // (a new look: spawned again, like new clothes)
            for (int ws = 0; ws < WORN_SLOTS; ws++)
                if (const ItemStack& st = pl->activeInventory().worn((WornSlot)ws); !st.empty()) gear += gItems.get(st.itemID).name + " ";
            consider(*pl, 0, name, "player", pl->appearance, gear);
        }
        for (auto& np : session.sim.npcs().all()) consider(*np, 1, np->name, np->typeId, np->appearance, "");
        for (auto it = c.known.begin(); it != c.known.end();)
            if (!seen.count(it->first)) { c.conn->send(proto::despawn(it->first), net::Channel::Reliable); it = c.known.erase(it); }
            else ++it;
        c.conn->send(proto::snapshot(s), net::Channel::Unreliable);
    }
};
