#pragma once
// ══════════════════════════════════════════════════════════
// RealmServer — a server running a realm: several worlds at once
// ══════════════════════════════════════════════════════════
// docs/world/dungeons.md step 7 "Servers". The dedicated server's worlds:
// the realm's main world (always open) and every instance its gate has
// opened (world/Realm.h), each a GameSession run by server/Worlds.h,
// each with its own ServerHost (the protocol for the players in it).
//
//   connections   all come in through the main world's host; a player
//                 whose file says it's in an open instance is handed to
//                 that world's host (ServerHost::route)
//   the gate      built by the main world's spawn (PortalDirector::
//                 tickMainGate) and joined to the open instance's
//                 entry gate as a seamless portal (syncGates) once both
//                 are loaded; walking through moves the body to the
//                 other world's simulation (Worlds::transfer) and its
//                 client joins again there (Msg::Travel: for now a short
//                 load on the client, not seamless)
//   the menu      a player at a gate picks from its menu in the game
//                 (Msg::Gate: open a dungeon, close it), checked here
//                 (near a gate of its world); each world's players are
//                 told the realm as they see it (Msg::RealmState: their
//                 gates, the instance, its clock; PortalDirector::
//                 readRemote), which also puts the clock on their HUD
//   instances     opened and closed at the gate or the server's console
//                 (portal open crypt | close); their clocks run here:
//                 warnings go to the players inside, and when one closes
//                 everyone in it is moved out to the main gate
//
//   the corruption the golden pole (world/Corruption.h; docs/world/corruption.md): touched from
//                 the game (Msg::Gate "pole x y z": touchPole), its spread run by the world it's
//                 in (GameSession::tickCorruption), its state sent with the realm's text (the
//                 clients' red, ring and wall: "corrupt" lines); then everyone inside the circle
//                 moved into the pocket where they stand (tickCorruptions; seamless when their
//                 game watches it), back out where they stand when it closes (evacuate), dying
//                 there back outside the circle (respawnOptions), falling off its island death

#include "Worlds.h"
#include "ServerHost.h"
#include "../game/Portals.h"
#include <map>
#include <memory>
#include <random>
#include <sstream>
#include <string>

class RealmServer {
public:
    Worlds worlds;
    PortalDirector portals;
    std::function<void(const std::string&)> log = [](const std::string& s) { std::cout << s << "\n"; };
    // set before start(): every host made gets these
    int maxPlayers = 20;
    std::vector<std::string> starterKit;

    // The main world is open (worlds.open / create, generator built,
    // attached): its realm, its host, taking connections from l
    bool start(GameSession& mainWorld, bool dev, net::IListener& l) {
        listener = &l;
        main = &mainWorld;
        worlds.pin(main);
        worlds.log = log;
        realm::gDungeonKinds.load();
        portals.realm.load(main->name(), dev);
        portals.realm.here.clear(); // the server tracks occupants per session
        portals.beforeRemove = [this](const std::string& worldName) {
            portals.rescueGround(worldName, [this](const std::string& n) { return worlds.get(n); });   // (what lies on its ground goes on)
            if (GameSession* s = worlds.get(worldName)) { evacuate(*s); dropHost(s); worlds.close(s, portals.realm.keptWorld(worldName)); }   // (a kept world is saved)
        };
        worlds.onPlayerMoved = [this](Player& p, GameSession& from, GameSession& to) { moved(p, from, to); };
        hostFor(*main);
        return true;
    }

    GameSession& mainWorld() { return *main; }
    ServerHost& mainHost() { return *hosts.at(main); }
    ServerHost* hostOf(GameSession* s) { auto it = hosts.find(s); return it == hosts.end() ? nullptr : it->second.get(); }
    size_t players() const { size_t n = 0; for (auto& h : hosts) n += h.second->players(); return n; }

    // One server tick (dt = one step)
    void tick(float dt) {
        // who's come and gone, and who belongs elsewhere
        for (auto& h : hosts) h.second->poll();
        for (auto& h : hosts)
            for (auto& ho : h.second->takeHandoffs())
                if (ho.to) ho.to->adopt(std::move(ho.client));
        // respawns in another world, picked while the hosts read their players (moving one then would pull its
        // client out from under the host reading it)
        std::vector<Pending> due;
        due.swap(pendingRespawns);
        for (const Pending& q : due)
            if (Player* p = q.from->sim.findPlayer(q.id); p && p->dead()) respawnAt(*q.from, *p, q.pick, true);
        // the realm: clocks, the gate, the instances' worlds open
        tickRealm(dt);
        // the ground round the spawn and the gates
        worlds.watch(main->name(), glm::vec3(main->gen->spawnPoint(main->world->sizeX(), main->world->sizeZ())));
        // everyone here plays a character: the safe islands stay so (a character's own home, opened to LAN: whatever an old
        // save's setting says, as at home; main.cpp)
        for (GameSession* s : worlds.all()) s->keepPeace(main->name().rfind("home-", 0) == 0);
        // every world steps (each host round its steps), bodies cross
        worlds.tick(dt, 1, dt);
        finishCrossings();
        for (auto& h : hosts) h.second->takeEvents();
    }

    // Save every world; the players' files go with the main world's
    bool save(bool commit) {
        for (GameSession* s : worlds.all()) if (s != main && s->open()) s->save(commit);
        portals.realm.save();
        return main->save(commit, [&](const std::string& stage) { for (auto& h : hosts) h.second->savePlayers(stage); });
    }
    // Players who may use dev tools and the server's commands (ServerHost::command)
    void setAdmins(const std::set<std::string>& a) { adminList = a; for (auto& h : hosts) h.second->admins = a; }
    const std::set<std::string>& admins() const { return adminList; }
    void shutdown(const std::string& why) {
        for (auto& h : hosts) h.second->kickAll(why);
    }
    // Close every world, the hosts first: a host holds its world (ServerHost::session) and
    // touches it as it goes, so closing the worlds under it (worlds.closeAll alone) left each
    // host pointing at a freed world until the RealmServer went, and it crashed then, now and
    // again (net_test, 2026-12-17). Use this, not worlds.closeAll, on a RealmServer
    void closeAll(bool save) {
        while (!hosts.empty()) dropHost(hosts.begin()->first);
        worlds.closeAll(save);
    }

    // The server console's "portal ..." (what it did, for the log)
    std::string portalCommand(const std::vector<std::string>& a) {
        auto& R = portals.realm;
        if (a.empty()) {
            std::string s = "gate " + (R.hasGate ? std::to_string(R.gate.x) + " " + std::to_string(R.gate.y) + " " + std::to_string(R.gate.z) : std::string("not placed"));
            s += portals.seamlessMain ? " (seamless)" : "";
            for (GameSession* w : worlds.all())
                for (const PortalLink& l : w->portals.links) {
                    char b[256];
                    std::snprintf(b, sizeof(b), "; link %s in %s: %.1f %.1f %.1f n %.0f %.0f -> %.1f %.1f %.1f n %.0f %.0f", l.kind.c_str(), w->name().c_str(),
                                  l.a.centre.x, l.a.centre.y, l.a.centre.z, l.a.normal.x, l.a.normal.z, l.b.centre.x, l.b.centre.y, l.b.centre.z, l.b.normal.x, l.b.normal.z);
                    s += b;
                }
            if (R.instances.empty()) s += "; no instances open";
            for (auto& i : R.instances) {
                GameSession* w = worlds.get(R.worldName(i));
                s += "; " + i.id + " " + R.leftText(i) + (i.cleared ? " cleared" : "") + (i.closing ? " closing" : "") +
                     ", " + std::to_string(w ? w->sim.players().size() : 0) + " inside";
            }
            return s;
        }
        if (a[0] == "open") {                               // (onto the main gate)
            portals.options = { { "", "open:" + (a.size() > 1 ? a[1] : std::string("crypt")) } };
            return portals.choose(0, realm::Realm::MAIN);
        }
        if (a[0] == "connect" && a.size() > 2) {            // connect <world> <world>: two gates paired (home: the main world)
            auto key = [](const std::string& w) { return w == "home" ? std::string(realm::Realm::MAIN) : w; };
            return R.connect(key(a[1]), key(a[2])) ? "paired " + a[1] + " and " + a[2] : "can't pair those";
        }
        if (a[0] == "disconnect" && a.size() > 1) { R.disconnect(a[1] == "home" ? std::string(realm::Realm::MAIN) : a[1]); return a[1] + " dark"; }
        if (a[0] == "close") {
            realm::Instance* in = R.gateInstance();
            if (!in) return "nothing open";
            std::string n = portals.nameOf(*in);
            portals.removeInstance(in->id);                 // (everyone in it out first: beforeRemove)
            return "the " + n + " is closed";
        }
        if (a[0] == "reset") {                              // a kept world wiped (its players moved out first: beforeRemove)
            if (a.size() < 2) return "portal reset <id>";
            std::string why;
            const realm::DungeonKind* k = realm::gDungeonKinds.find(a[1]);
            if (!R.reset(a[1], portals.beforeRemove, &why)) return why.empty() ? "couldn't reset " + a[1] : why;
            return "the " + (k ? k->name : a[1]) + " is wiped: the next trip grows it again";
        }
        if (a[0] == "time" && a.size() > 1) {
            realm::Instance* in = R.gateInstance();
            if (!in) return "nothing open";
            in->left = std::max(1.0f, (float)std::atof(a[1].c_str()) * 60.0f);
            in->warned10 = in->left <= 600.0f; in->warned1 = in->left <= 60.0f;
            return in->id + ": " + realm::Realm::clock(in->left) + " left";
        }
        return "portal [open <dungeon>|connect <world> <world>|disconnect <world>|close|reset <kept world>|time <minutes>]";
    }
    // Where a player in world s could come back if they died now (tests; the death menu's: respawnOptions)
    std::vector<respawn::Option> respawnChoices(GameSession& s, Player& p) { return respawnOptions(s, p); }

private:
    net::IListener* listener = nullptr;
    GameSession* main = nullptr;
    std::map<GameSession*, std::unique_ptr<ServerHost>> hosts;
    std::set<std::string> adminList;

    ServerHost& hostFor(GameSession& s) {
        if (ServerHost* h = hostOf(&s)) return *h;
        auto h = std::make_unique<ServerHost>(s, &s == main ? listener : nullptr);
        h->playerFolder = main->folder();
        h->maxPlayers = maxPlayers;
        h->starterKit = starterKit;
        h->log = log;
        h->route = [this](const std::string& name, const std::string& fileWorld) -> ServerHost* {
            for (auto& o : hosts) if (o.second->expecting(name)) return o.second.get();    // through a portal: its body's there
            if (fileWorld.empty()) return hostOf(main);
            GameSession* w = worlds.get(fileWorld);
            return w ? hostOf(w) : hostOf(main);            // (its world gone: the main one, by the gate)
        };
        h->arrivalFromElsewhere = [this]() { return homeArrival(); };
        h->routeWatch = [this](const std::string& world) -> ServerHost* {
            GameSession* w = worlds.get(world);
            if (!w) {
                // a kept world nobody's opened yet, asked for from another game's gate: it opens now
                for (const realm::DungeonKind& k : realm::gDungeonKinds.all())
                    if (k.persistent && k.menu && world == portals.realm.main + "/instances/" + k.id && !portals.realm.find(k.id)) {
                        std::random_device rd;
                        realm::Instance* in = portals.realm.create(k.id, ((uint64_t)rd() << 32) ^ rd());
                        if (!in) break;
                        portals.realm.save();
                        if ((w = worlds.open(portals.realm.worldName(*in), portals.realm.dev))) { worlds.pin(w); log("the " + k.name + " opens for a gate elsewhere"); }
                        break;
                    }
            }
            return w ? &hostFor(*w) : nullptr;
        };
        GameSession* sp = &s;
        h->worldList = [this]() { return worldList(); };
        h->gateAt = [this, sp](glm::vec3& at) {
            const std::vector<Gate> g = gatesIn(*sp);
            if (g.empty()) return false;
            at = g.front().arrival();
            return true;
        };
        h->onGate = [this, sp](Player& p, const std::string& action) { return gateAction(*sp, p, action); };
        h->respawnOptions = [this, sp](Player& p) { return respawn::writeOptions(respawnOptions(*sp, p), p.deadFor); };
        h->onRespawn = [this, sp](Player& p, const std::string& pick) { return respawnAt(*sp, p, pick, false); };
        h->admins = adminList;
        h->onPortalCommand = [this](const std::vector<std::string>& a) { return portalCommand(a); };
        ServerHost* hp = h.get();
        if (Worlds::Entry* e = worlds.entryOf(&s)) {
            e->beforeStep = [hp] { hp->beforeStep(); };
            e->afterStep = [hp] { hp->afterStep(); };
        }
        hosts[&s] = std::move(h);
        return *hp;
    }
    void dropHost(GameSession* s) {
        auto it = hosts.find(s);
        if (it == hosts.end()) return;
        if (Worlds::Entry* e = worlds.entryOf(s)) { e->beforeStep = nullptr; e->afterStep = nullptr; }
        hosts.erase(it);
    }

    // Where someone put out of an instance stands: by the main gate
    glm::vec3 homeArrival() {
        if (portals.realm.hasGate) return portals.mainGate().arrival() + glm::vec3(0.0f, 0.5f, 0.0f);
        return glm::vec3(main->gen->spawnPoint(main->world->sizeX(), main->world->sizeZ())) + glm::vec3(0.0f, 2.0f, 0.0f);
    }

    // A player's body went through a portal (Worlds::transfer): its
    // client follows it to the other world's host
    //   portal  through a portal (or put out by the main gate): where they come out is their portal respawn spot
    void moved(Player& p, GameSession& from, GameSession& to, bool portal = true) {
        if (portal) p.respawnAt.portal = { to.name(), p.position, "", false };
        ServerHost* a = hostOf(&from);
        ServerHost& b = hostFor(to);
        if (!a) return;
        std::string name;
        for (auto& c : a->clients()) if (c->player == &p) name = c->name;
        // seamless: its client watches this world already (the far side of
        // the portal): the two connections swap
        if (!name.empty())
            if (ServerHost::Client* w = b.watcherNamed(name)) {
                glm::mat4 back = glm::inverse(p.lastPortal);
                glm::vec3 at = glm::vec3(back * glm::vec4(p.lastExitCentre, 1.0f));
                if (glm::length(p.lastExitNormal) < 0.5f) at = glm::vec3(back * glm::vec4(p.position, 1.0f));
                a->demote(&p, at, to.name(), p.lastPortal);
                b.promote(*w, p);
                log(name + " went through to " + to.name() + " (seamless)");
                return;
            }
        if (!name.empty()) a->release(&p);
        else name = a->forget(&p);                        // (on its way here still: on to there instead)
        if (name.empty()) return;                         // (not a player of a client: it just lives there now)
        b.expect(name, &p);
        log(name + " went through to " + to.name());
    }
    // Someone's game saw them go through a portal and their body here hasn't, with nothing more to come (ServerHost::
    // dueCrossings): through it, if they're by it
    static constexpr float CROSS_REACH = 24.0f;            // vox
    void finishCrossings() {
        struct Due { GameSession* s; EntityId id; std::string world; };
        std::vector<Due> due;
        for (auto& h : hosts) for (auto& [p, world] : h.second->dueCrossings()) due.push_back({ h.first, p->uuid, world });
        for (const Due& d : due) {
            Player* p = d.s->sim.findPlayer(d.id);
            GameSession* to = worlds.get(d.world);
            if (!p || !to || !to->world || to == d.s) continue;
            const glm::vec3 half(0.0f, p->height * 0.5f, 0.0f);
            PortalLinks::Crossing c;
            glm::vec3 at;
            if (!d.s->portals.into(d.world, p->position + half, CROSS_REACH, c, at)) continue;
            const float off = glm::length(at - half - p->position);
            p->position = at - half;
            Human* h = Worlds::transfer(*d.s, *to, { d.id, c.world, c.through, c.exitCentre, c.exitNormal });
            if (!h) continue;
            char b[96]; std::snprintf(b, sizeof(b), " (its game was through first; here %.2f short)", off);
            log("player " + std::to_string(d.id) + " taken into " + to->name() + b);
            moved(static_cast<Player&>(*h), *d.s, *to);
        }
    }
    // ── Dying and coming back (game/Respawn.h) ────────────
    // Any world of the realm: the main one, or an instance still open (a bonfire in one that closed is no choice)
    bool worldAlive(const std::string& name) {
        if (name == main->name()) return true;
        for (auto& i : portals.realm.instances) if (portals.realm.worldName(i) == name) return true;
        return false;
    }
    std::string worldLabel(const std::string& name) {
        if (name == main->name()) return "home";
        for (auto& i : portals.realm.instances) if (portals.realm.worldName(i) == name) return portals.nameOf(i);
        return "";
    }
    std::vector<respawn::Option> respawnOptions(GameSession& s, Player& p) {
        // no portal spot: this world's spawn (gone: by the main gate)
        respawn::Spot fallback = worldAlive(s.name())
            ? respawn::Spot{ s.name(), glm::vec3(s.gen->spawnPoint(s.world->sizeX(), s.world->sizeZ())), "", true }
            : respawn::Spot{ main->name(), homeArrival(), "gate", false };
        respawn::Points at = p.respawnAt;
        if (respawn::Spot out; pocketWayOut(s, p, out)) {     // a pocket: never its own spawn (it's the fight; main.cpp deathOptions)
            fallback = out;
            if (at.portal.world.empty() || at.portal.world == s.name() || !worldAlive(at.portal.world)) at.portal = out;
            if (at.bonfire.world == s.name()) at.bonfire = respawn::Spot();
            if (at.bed.world == s.name()) at.bed = respawn::Spot();
        }
        return respawn::options(at, s.name(), fallback,
                                [this](const std::string& w) { return worldAlive(w); },
                                [this](const std::string& w) { return worldLabel(w); });
    }
    // A dead player picked where to come back: here, or moved to that world first (its client joins it again).
    //   now  false: picked in the middle of reading the host's messages: another world's waits for tick()
    struct Pending { GameSession* from = nullptr; EntityId id = 0; std::string pick; };
    std::vector<Pending> pendingRespawns;
    std::string respawnAt(GameSession& s, Player& p, const std::string& pick, bool now) {
        const respawn::Option* o = nullptr;
        auto opts = respawnOptions(s, p);
        for (const respawn::Option& x : opts) if (pick == respawn::key(x.where)) o = &x;
        if (!o) return "you can't come back there";
        if (o->spot.world == s.name()) { s.sim.respawn(p, o->spot.pos, o->spot.ground); return ""; }
        if (!now) { pendingRespawns.push_back({ &s, p.uuid, pick }); return ""; }
        GameSession* to = worlds.get(o->spot.world);
        if (!to) to = worlds.open(o->spot.world, portals.realm.dev);         // (an instance asleep: opened again)
        if (!to || !to->world) return "that world isn't there";
        hostFor(*to);
        Simulation::Transfer t;
        t.id = p.uuid; t.world = to->name();
        t.through = glm::translate(glm::mat4(1.0f), o->spot.pos - p.position);
        const respawn::Spot spot = o->spot;
        Human* h = Worlds::transfer(s, *to, t);
        if (!h) return "you can't come back there";
        Player& back = static_cast<Player&>(*h);
        back.lastExitNormal = glm::vec3(0.0f);
        to->sim.respawn(back, spot.pos, spot.ground);
        log(std::string("respawn: to ") + to->name());
        moved(back, s, *to, false);
        return "";
    }

    // Everyone in a world that's closing: out by the main gate (a pocket: back where they stand in the world it
    // came from, the land there itself again)
    void evacuate(GameSession& s) {
        if (&s == main) return;
        GameSession* back = main;
        bool inPlace = false;
        if (s.corruption.pocket)
            if (GameSession* src = worlds.get(s.corruption.world.empty() ? main->name() : s.corruption.world); src && src != &s && src->world) {
                back = src; inPlace = true;
                src->corruption.finish(s.corruption);
                src->pocketSkyEnds();
                src->corruption.save(src->info.getWorldPath());
                if (ServerHost* h = hostOf(src)) h->tell(realm::gDungeonKinds.pocket(s.corruption.kind).sayGone);
            }
        std::vector<EntityId> ids;
        for (auto& p : s.sim.players()) ids.push_back(p->uuid);
        for (EntityId id : ids) {
            Simulation::Transfer t;
            t.id = id; t.world = back->name();
            Player* found = nullptr;
            for (auto& p : s.sim.players()) if (p->uuid == id) found = p.get();
            if (!found) continue;
            glm::vec3 at = inPlace ? found->position : homeArrival();
            bool far_ = false;                               // (out on the pocket's course: nothing under you back there)
            if (inPlace && corruption::strayed(s.corruption, at)) {
                const TerrainGenerator* g = back->gen.get();
                far_ = corruption::wayOut(s.corruption, at, [g](int x, int z, int& y) {
                    const TerrainColumn col = g->column(x, z); y = col.ground; return col.waterLevel <= col.ground; }, at);
            }
            t.through = glm::translate(glm::mat4(1.0f), at - found->position);
            if (Human* h = Worlds::transfer(s, *back, t)) {
                if (!inPlace || far_) h->velocity = glm::vec3(0.0f);
                h->lastPortal = far_ ? t.through : glm::mat4(1.0f); h->lastExitCentre = h->position;   // (seamless: the same spot)
                h->lastExitNormal = glm::vec3(0.0f);
                if (inPlace) crossers[id].cooldown = 3.0f;
                moved(static_cast<Player&>(*h), s, *back, !inPlace);
            }
        }
    }

    // ── The gates as each world's players see them ────────
    std::vector<Gate> gatesIn(GameSession& s) {
        std::vector<Gate> out;
        if (&s == main) { if (portals.realm.hasGate && portals.realm.gateBuilt) out.push_back(portals.mainGate()); return out; }
        if (const dungeon::Run* r = s.dungeon()) {
            if (r->hasEntryGate()) out.push_back(r->entryGate());
            if (r->exitOpen()) out.push_back(r->exitGateRef());
        } else if (Gate g; !s.corruption.pocket && portals.tripGate(s, g)) out.push_back(g);   // (a trip world's gate: its menu too)
        return out;
    }
    // What another game's gate can walk into here (Msg::WorldList; Eddie, 2026-12-20: "a 45 second connection into an
    // option instance or persistent world on another server"): every open instance with a gate, and every kept world
    // (open or not: it opens when a gate asks for it), and its main world when its gate is built, with how many are
    // playing in each
    std::string worldList() {
        auto& R = portals.realm;
        std::string t;
        if (R.hasGate && R.gateBuilt) {                  // its own main world, by the gate at its spawn (Eddie, 2026-12-20)
            ServerHost* h = hostOf(main);
            const std::string label = main->info.getName().empty() ? std::string("Main world") : main->info.getName() + " (main world)";
            t += "world " + main->name() + " " + std::to_string(h ? (int)h->players() : 0) + " 1 1 " + label + "\n";
        }
        for (const realm::Instance& i : R.instances) {
            if (i.left <= 0.0f || i.closing || !R.hasGateway(i.id)) continue;
            GameSession* w = worlds.get(R.worldName(i));
            ServerHost* h = w ? hostOf(w) : nullptr;
            t += "world " + R.worldName(i) + " " + std::to_string(h ? (int)h->players() : 0) + " " + (R.kept(i) ? "1" : "0") + " 1 " + portals.nameOf(i) + "\n";
        }
        for (const realm::DungeonKind& k : realm::gDungeonKinds.all())
            if (k.persistent && k.menu && !R.find(k.id)) t += "world " + R.main + "/instances/" + k.id + " 0 1 0 " + k.name + "\n";
        return t;
    }
    realm::Instance* instanceOf(GameSession& s) {
        for (auto& i : portals.realm.instances) if (portals.realm.worldName(i) == s.name()) return &i;
        return nullptr;
    }
    // a world as the realm names its gate's pairs: Realm::MAIN or its instance id
    std::string keyOf(GameSession& s) {
        if (&s == main) return realm::Realm::MAIN;
        realm::Instance* i = instanceOf(s);
        return i ? i->id : std::string();
    }
    std::string realmTextFor(GameSession& s) {
        std::string t;
        realm::Instance* in = instanceOf(s);
        t += "here " + (in ? in->id : std::string("-")) + "\n";
        t += "world " + s.name() + "\n";                 // (its name here: the links' far worlds are named the same way)
        for (auto& i : portals.realm.instances)
            t += "inst " + i.id + " " + i.kind + " " + std::to_string((int)std::ceil(i.left)) + " " + (i.cleared ? "1" : "0") + " " + (i.closing ? "1" : "0") + "\n";
        if (!portals.realm.mainLink.empty()) t += std::string("pair ") + realm::Realm::MAIN + " " + portals.realm.mainLink + "\n";
        for (auto& i : portals.realm.instances)
            if (!i.link.empty() && i.link != realm::Realm::MAIN) t += "pair " + i.id + " " + i.link + "\n";
        for (const Gate& g : gatesIn(s)) t += PortalDirector::remoteLine(g);
        // the corruption here (the clients' red, ring and wall): corruption.dat's lines, the spread's clock to
        // the half second (so this isn't resent every tick; the game runs it between)
        if (s.corruption.phase != corruption::Phase::None || s.corruption.pocket || s.corruption.glows()) {
            corruption::State c = s.corruption;
            c.t = std::floor(c.t * 2.0f) * 0.5f;
            if (c.glows()) c.glowAge = std::floor(c.glowAge * 2.0f) * 0.5f;
            std::istringstream cl(c.text());
            for (std::string line; std::getline(cl, line);) if (!line.empty() && line[0] != '#') t += "corrupt " + line + "\n";
        }
        // the seamless links out of this world: the client watches each far
        // side (a watch connection: Hello's watch) and draws it through
        for (const PortalLink& l : s.portals.links)
            if (!l.b.world.empty() || l.kind == "course") t += PortalDirector::remoteLink(l);   // (or a pocket's door: both ends here)
        return t;
    }
    // An option a player picked at a gate's menu in world s
    std::string gateAction(GameSession& s, Player& p, const std::string& action) {
        if (action.rfind("pole ", 0) == 0) return touchPole(s, p, action.substr(5));
        bool near = false;
        for (const Gate& g : gatesIn(s)) near = near || g.near(p.position);
        if (!near || p.dead()) return "";                     // (not at a gate: nothing)
        auto& R = portals.realm;
        const std::string from = keyOf(s);
        // open a new world onto this gate, connect it to another, or leave it dark (Eddie, 2026-12-20: "Portals
        // essentially let a player travel to whatever other portal is available")
        if (action.rfind("open:", 0) == 0 || action.rfind("connect:", 0) == 0 || action == "disconnect") {
            if (action.rfind("connect:", 0) == 0 && !R.isWorld(action.substr(8))) return "";
            if (action.rfind("open:", 0) == 0)                // (only what this gate's menu has; the console's `portal open` opens any)
                if (const realm::DungeonKind* k = realm::gDungeonKinds.find(action.substr(5)); !k || !portals.offered(*k)) return "";
            portals.options = { { "", action } };
            std::string said = portals.choose(0, from);
            if (ServerHost* h = hostOf(&s)) h->tell(said);
            log("a gate in " + s.name() + ": " + action);
            return "";
        }
        if (action == "close" || action.rfind("close:", 0) == 0) {
            realm::Instance* in = action == "close" ? (&s == main ? R.gateInstance() : instanceOf(s)) : R.find(action.substr(6));
            // (only the world this gate opens onto, or the one you're in)
            if (in && action != "close" && R.linkOf(from) != in->id && in != instanceOf(s)) return "";
            if (!in || in->closing) return "";
            GameSession* w = worlds.get(R.worldName(*in));
            bool empty = !w || w->sim.players().empty();
            for (const auto& child : R.instances) {
                if (!empty || child.id == in->id || !R.contains(in->id, child.id)) continue;
                if (auto* session = worlds.get(R.worldName(child)); session && !session->sim.players().empty())
                    empty = false;
            }
            std::string n = portals.nameOf(*in);
            if (empty) {
                portals.removeInstance(in->id);
                if (ServerHost* h = hostOf(main)) h->tell("The " + n + " is closed. The gate goes dark.");
                return "";
            }
            R.close(in->id);
            std::string said = "The " + n + " is closing: everyone out in " + realm::Realm::clock(in->left) + ".";
            if (ServerHost* h = w ? hostOf(w) : nullptr) h->tell(said);
            if (&s == main) return said;
            return "";
        }
        return "";
    }

    float realmSaveTimer = 0.0f;
    void tickRealm(float dt) {
        auto& R = portals.realm;
        if (!R.loaded()) return;
        // the clocks: warnings to those inside; a closed one is emptied, then goes
        // (a world's clock waits while anyone's in it)
        const auto busy = [this](const realm::Instance& i) { GameSession* w = worlds.get(portals.realm.worldName(i)); return w && !w->sim.players().empty(); };
        for (const auto& e : R.tick(dt, busy)) {
            realm::Instance* in = R.find(e.id);
            GameSession* w = in ? worlds.get(R.worldName(*in)) : nullptr;
            if (e.kind == realm::Realm::Event::Kind::Warning) {
                if (ServerHost* h = w ? hostOf(w) : nullptr) h->tell(e.text);
                continue;
            }
            if (ServerHost* h = w ? hostOf(w) : nullptr) h->tell(e.text + ". You're pulled back out.");
            portals.removeInstance(e.id);
        }
        // a cleared dungeon: its clock shortens
        for (auto& i : R.instances) {
            GameSession* w = worlds.get(R.worldName(i));
            if (const dungeon::Run* r = w ? w->dungeon() : nullptr; r && r->isCleared() && !i.cleared) {
                R.beaten(i.id);
                if (ServerHost* h = hostOf(w)) h->tell("The way out is open. " + portals.nameOf(i) + " closes in " + realm::Realm::clock(i.left) + ".");
                break;                                       // (beaten() may change the list's clocks: once a tick)
            }
            if (w && w->instanceFinished && !i.cleared) {    // a world's own trigger (GameSession::finishInstance: the pocket's boss)
                R.beaten(i.id);
                if (ServerHost* h = hostOf(w)) h->tell(w->instanceFinishedWhy + portals.nameOf(i) + " closes in " + realm::Realm::clock(i.left) + ".");
                break;
            }
        }
        // the gate by the spawn, and every instance's world open with its host
        portals.tickMainGate(*main, main->info.getSpawnPortal());
        for (auto& i : R.instances) {
            const std::string n = R.worldName(i);
            GameSession* w = worlds.get(n);
            if (!w) {
                w = worlds.open(n, R.dev);
                if (!w) continue;
                worlds.pin(w);
                log("instance " + i.id + " open");
            }
            hostFor(*w);
            // its entry gate's ground kept loaded (the portal joins it to the main gate)
            if (const dungeon::Run* r = w->dungeon(); r && r->hasEntryGate()) worlds.watch(n, r->entryGate().arrival());
            else if (Gate g; !w->dungeon() && !w->corruption.pocket && portals.tripGate(*w, g)) worlds.watch(n, g.arrival());   // (a trip world's too: left out, it never opened through)
        }
        if (R.hasGate) worlds.watch(main->name(), portals.mainGate().arrival());
        portals.syncGates([&](const std::string& n) { return worlds.get(n); });
        tickCorruptions(dt);
        for (auto& h : hosts) h.second->realmText = realmTextFor(h.second->world());
        realmSaveTimer += dt;
        if (realmSaveTimer > 10.0f) { realmSaveTimer = 0.0f; R.save(); }
    }
    // ── The golden pole and its pocket (world/Corruption.h) ──
    static constexpr float CORRUPT_RISE_S = 1.6f;          // the wall rising when the circle is complete (main.cpp's)
    struct Crosser { float cooldown = 0.0f, ready = 0.0f, floor = 0.0f; bool floorSet = false; };
    std::map<EntityId, Crosser> crossers;                  // each player's crossing, by body
    std::map<std::string, float> risen;                    // s since each world's circle was complete

    // "pole x y z" from a player in world s: a golden pole there, in reach
    std::string touchPole(GameSession& s, Player& p, const std::string& where) {
        glm::ivec3 o;
        std::istringstream ws(where);
        if (!(ws >> o.x >> o.y >> o.z) || p.dead() || !s.structs) return "";
        bool pole = false;
        s.structs->forEachInstance([&](const StructureInstance& si) {
            if (const StructureType* t = gStructures.get(si.type); t && t->station == "pole" && si.origin == o) pole = true;
        });
        if (!pole || glm::length(glm::vec3(o) - p.position) > 24.0f) return "";
        bool began = false;
        const std::string said = portals.touchPole(s, o, &began);
        if (began) {
            log("player " + std::to_string(p.uuid) + " touched the golden pole or fountain (" + s.corruption.kind + ") in " + s.name());
            if (ServerHost* h = hostOf(&s)) h->tell(said);      // (everyone here sees the sky turn)
            return "";
        }
        return said;
    }
    // Dying in a pocket: just outside the circle on your side, in the world it came from
    bool pocketWayOut(GameSession& s, Player& p, respawn::Spot& out) {
        const corruption::State& c = s.corruption;
        if (!c.pocket || c.world.empty() || !worldAlive(c.world)) return false;
        GameSession* src = worlds.get(c.world);
        if (!src) src = worlds.open(c.world, portals.realm.dev);
        if (!src || !src->gen) return false;
        const TerrainGenerator* g = src->gen.get();
        glm::vec3 at;
        if (!corruption::wayOut(c, p.position, [g](int x, int z, int& y) {
                const TerrainColumn col = g->column(x, z); y = col.ground; return col.waterLevel <= col.ground; }, at)) return false;
        out = { c.world, at, "", false };
        return true;
    }
    // Each tick: inside a complete circle, across into the pocket where you stand; in a pocket, off its island
    void tickCorruptions(float dt) {
        for (auto& [id, k] : crossers) k.cooldown = std::max(0.0f, k.cooldown - dt);
        for (GameSession* s : worlds.all()) {
            corruption::State& c = s->corruption;
            if (!s->world) continue;
            if (c.pocket) {
                for (const PortalLink& l : s->portals.links)     // (its doors: the far island's ground or the sky rooms' there before you step through)
                    if (l.kind == "course" || l.kind.rfind("arena", 0) == 0 || l.kind.rfind("duel", 0) == 0) { worlds.watch(s->name(), l.a.centre); worlds.watch(s->name(), l.b.centre); }
                if (!s->notices.empty()) {                        // (the sky rooms' waves: GameSession::tickArena)
                    if (ServerHost* h = hostOf(s)) for (const std::string& n : s->notices) h->tell(n);
                    s->notices.clear();
                }
                // off the island's edge: falling past the deepest its underside goes below where you last stood
                for (auto& pp : s->sim.players()) {
                    Player& p = *pp;
                    Crosser& k = crossers[p.uuid];
                    if (p.grounded || p.dead() || !k.floorSet) { k.floor = p.position.y; k.floorSet = true; }
                    else if (p.position.y < corruption::killHeight(c, k.floor)) {
                        p.health = 0.0f;
                        p.deadFor = respawn::REVIVE_WINDOW;
                        k.floor = p.position.y;
                        if (ServerHost* h = hostOf(s)) h->tellPlayer(&p, realm::gDungeonKinds.pocket(c.kind).sayFall);
                    }
                }
                continue;
            }
            if (s->corruptionOpened) {
                s->corruptionOpened = false;
                risen[s->name()] = 0.0f;
                if (ServerHost* h = hostOf(s)) h->tell("The circle is complete. The mist rises.");
            }
            if (c.phase != corruption::Phase::Open) continue;
            if (!portals.realm.find(c.instance)) {           // (closed while nobody was in it: the land is itself again)
                s->pocketSkyEnds();
                c.phase = corruption::Phase::Done;
                c.save(s->info.getWorldPath());
                if (ServerHost* h = hostOf(s)) h->tell(realm::gDungeonKinds.pocket(c.kind).sayGone);
                continue;
            }
            float& up = risen.emplace(s->name(), CORRUPT_RISE_S).first->second;   // (open when the server started: risen)
            up += dt;
            GameSession* P = worlds.get(c.world);            // (open with its host: tickRealm, every instance)
            if (!P || !P->world) continue;
            P->sim.day = s->sim.day;                         // (one time of day on both sides: a pocket can keep the world's sky)
            std::vector<EntityId> going;
            for (auto& pp : s->sim.players()) {
                Player& p = *pp;
                Crosser& k = crossers[p.uuid];
                if (glm::length(glm::vec2(p.position.x - c.centre.x, p.position.z - c.centre.z)) < c.radius + 200.0f)
                    worlds.watch(P->name(), p.position);     // (its ground under you before you cross)
                if (!c.inside(p.position) || p.dead() || k.cooldown > 0.0f || up < CORRUPT_RISE_S ||
                    !P->world->isLoaded((int)std::floor(p.position.x / VOXEL_DIM), (int)std::floor(p.position.z / VOXEL_DIM))) { k.ready = 0.0f; continue; }
                k.ready += dt;
                if (k.ready < 0.75f) continue;               // (its meshes round you a moment to catch up, on the game's side)
                k.ready = 0.0f;
                going.push_back(p.uuid);
            }
            for (EntityId id : going) {
                Simulation::Transfer t;
                t.id = id; t.world = P->name();              // (no turn, no move: the same land, copied)
                Human* h = Worlds::transfer(*s, *P, t);
                if (!h) continue;
                h->lastPortal = glm::mat4(1.0f); h->lastExitCentre = h->position; h->lastExitNormal = glm::vec3(0.0f);
                crossers[id].cooldown = 2.0f;
                crossers[id].floorSet = false;
                log("corruption: player " + std::to_string(id) + " crossed into " + P->name());
                moved(static_cast<Player&>(*h), *s, *P, false);   // (not travel: respawn_portal = false)
            }
        }
    }
};
