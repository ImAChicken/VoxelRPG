// Portals.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Portals.h"
#include "ServerWorlds.h"

auto PortalDirector::wanted(GameSession& s, glm::vec3 me) -> std::vector<Wanted> {
        std::vector<Wanted> out;
        if (!realm.loaded() || travel.pending) return out;
        const std::string to = realm.linkOf(realm::Realm::keyOf(realm.here));
        if (to.empty()) return out;
        bool near = false;
        if (!inInstance()) near = realm.hasGate && glm::length(me - mainGate().centre()) < PRELOAD;
        else if (const dungeon::Run* r = s.dungeon())
            near = (r->hasEntryGate() && glm::length(me - r->entryGate().centre()) < PRELOAD) ||
                   (r->exitOpen() && glm::length(me - r->exitGateRef().centre()) < PRELOAD);
        else if (Gate g; tripGate(s, g)) near = glm::length(me - g.centre()) < PRELOAD;
        if (!near) return out;
        if (to == realm::Realm::MAIN) { if (realm.hasGate) out.push_back({ realm.main, mainGate().arrival(), false }); }
        else if (const realm::Instance* i = realm.find(to)) out.push_back({ realm.worldName(*i), glm::vec3(0.0f), true });
        return out;
    }

auto PortalDirector::tripGate(const GameSession& s, Gate& g) const -> bool {
        if (!s.gen || !s.world || s.dungeon()) return false;
        glm::ivec3 site; int axis = 0;
        if (!s.gen->gateSite(site, axis)) return false;
        const glm::ivec3 sp = s.gen->spawnPoint(s.world->sizeX(), s.world->sizeZ());
        const glm::vec2 to((float)(sp.x - site.x), (float)(sp.z - site.z));
        g.base = site;
        g.axis = std::fabs(to.x) > std::fabs(to.y) ? 1 : 0;
        g.side = (g.axis == 0 ? to.y : to.x) >= 0.0f ? 1 : -1;
        return true;
    }

auto PortalDirector::tickTripGate(GameSession& s, Player& p) -> void {
        Gate g;
        if (!tripGate(s, g) || !g.loaded(*s.world)) return;
        if (!g.isBuilt(*s.world)) {
            EditBatch b; b.source = EditSource::Script; b.label = "portal gate home"; b.undoable = false;
            g.build(b, *s.world, true);
            s.editor->submit(std::move(b));
            return;
        }
        if (seamlessInstance) return;                               // (through it as a portal: syncGates)
        const std::string to = realm.linkOf(realm::Realm::keyOf(realm.here));
        const std::string srv = realm.serverOf(realm::Realm::keyOf(realm.here));   // (or onto another game's server)
        const bool open = !to.empty() || !srv.empty();
        if (g.isOpen(*s.world) != open) {                           // (its veil while it's paired; dark when not)
            EditBatch b; b.source = EditSource::Script; b.label = open ? "portal opens" : "portal shuts"; b.undoable = false;
            g.setOpen(b, *s.world, open);
            s.editor->submit(std::move(b));
        }
        if (cooldown <= 0.0f && !p.dead() && !to.empty() && g.touches(p)) travelTo(to);
        else if (!srv.empty() && !g.touches(p)) serverArmed = true;
        else if (cooldown <= 0.0f && serverArmed && !p.dead() && !srv.empty() && g.touches(p)) { serverTrip = srv; cooldown = 3.0f; serverArmed = false; }
    }

auto PortalDirector::tickMainGate(GameSession& s, bool wanted) -> void {
        if (!wanted || !s.world || !s.gen || !s.editor) return;
        glm::ivec3 site; int siteAxis = 0;
        if (!realm.hasGate && s.gen->gateSite(site, siteAxis)) {        // the world type's own place for it
            realm.gate = site; realm.gateAxis = siteAxis; realm.hasGate = true; realm.gateBuilt = false;
            realm.save();
        }
        if (!realm.hasGate) {
            glm::ivec3 sp = s.gen->spawnPoint(s.world->sizeX(), s.world->sizeZ());
            int sea = s.gen->seaLevel();
            int best = -1; float bestScore = 1e9f; glm::ivec3 bestAt(0); int bestAxis = 0;
            // (on the -x / -z side, so the side you come out on, +normal,
            // faces the spawn)
            const glm::ivec2 offs[] = { { 0, -26 }, { -26, 0 }, { -18, -18 }, { 18, -18 }, { 0, -38 }, { -38, 0 } };
            for (int i = 0; i < 6; i++) {
                int x = sp.x + offs[i].x, z = sp.z + offs[i].y;
                if (!s.world->isColumnLoaded(x, z)) return;      // wait for the ground
                int axis = std::abs(offs[i].x) > std::abs(offs[i].y) ? 1 : 0;
                int lo = 1 << 20, hi = -(1 << 20);
                for (int u = -8; u <= 8; u += 4) for (int d = -4; d <= 4; d += 4) {
                    int wx = axis == 0 ? x + u : x + d, wz = axis == 0 ? z + d : z + u;
                    int y = s.gen->getSurfaceY(wx, wz);
                    lo = std::min(lo, y); hi = std::max(hi, y);
                }
                if (sea >= 0 && lo < sea) continue;              // in the water
                float score = (float)(hi - lo) + 0.1f * i;
                if (score < bestScore) { bestScore = score; best = i; bestAt = glm::ivec3(x, hi + 1, z); bestAxis = axis; }
            }
            if (best < 0) { bestAt = sp + glm::ivec3(0, 0, -26); bestAxis = 0; }
            realm.gate = bestAt; realm.gateAxis = bestAxis; realm.hasGate = true; realm.gateBuilt = false;
            realm.save();
        }
        Gate g = mainGate();
        if (!g.loaded(*s.world)) return;
        bool open = (realm.gateInstance() != nullptr || !realm.serverOf(realm::Realm::MAIN).empty()) && !seamlessMain;   // (seamless: an open arch, the portal shows the far side)
        if (!realm.gateBuilt || !g.isBuilt(*s.world)) {
            EditBatch b; b.source = EditSource::Script; b.label = "portal gate"; b.undoable = false;
            g.build(b, *s.world, open);
            s.editor->submit(std::move(b));
            realm.gateBuilt = true;
            realm.save();
            return;
        }
        if (g.isOpen(*s.world) != open) {
            EditBatch b; b.source = EditSource::Script; b.label = open ? "portal opens" : "portal shuts"; b.undoable = false;
            g.setOpen(b, *s.world, open);
            s.editor->submit(std::move(b));
        }
    }

auto PortalDirector::rescueGround(const std::string& worldName, const std::function<GameSession*(const std::string&)>& worldOf) -> int {
        GameSession* from = worldOf ? worldOf(worldName) : nullptr;
        if (!from || !from->ground || from->ground->mirrored || from->ground->size() == 0) return 0;
        GameSession* to = nullptr;
        glm::vec3 at(0.0f), away(0.0f);
        const corruption::State& c = from->corruption;
        const bool pocket = c.pocket && !c.world.empty();
        if (pocket) to = worldOf(c.world);
        else {
            const realm::Instance* in = nullptr;
            for (const realm::Instance& i : realm.instances) if (realm.worldName(i) == worldName) in = &i;
            const realm::Instance* parent = in && !in->parent.empty() ? realm.find(in->parent) : nullptr;
            if (GameSession* p = parent ? worldOf(realm.worldName(*parent)) : nullptr) {
                Gate g;
                bool found = false;
                if (const dungeon::Run* r = p->dungeon(); r && r->hasEntryGate()) { g = r->entryGate(); found = true; }
                else found = tripGate(*p, g);
                if (found) { to = p; at = g.arrival(3.0f) + glm::vec3(0.0f, 6.0f, 0.0f); away = g.normal(); }
            }
            if (!to && realm.hasGate)
                if (GameSession* m = worldOf(realm.main)) {
                    const Gate g = mainGate();
                    to = m; at = g.arrival(3.0f) + glm::vec3(0.0f, 6.0f, 0.0f); away = g.normal();
                }
        }
        if (!to || to == from || !to->ground) return 0;
        int n = 0;
        for (const GroundItems::Item& it : from->ground->all()) {
            glm::vec3 p = at;
            if (pocket) p = c.inside(it.pos) ? it.pos + glm::vec3(0.0f, 1.0f, 0.0f) : c.centre + glm::vec3(0.0f, 6.0f, 0.0f);
            to->ground->put(it, p, pocket ? glm::vec3(0.0f) : away);
            n++;
        }
        from->ground->clear();
        return n;
    }

auto PortalDirector::tick(float dt, GameSession& s, Player& p, bool portalsOn, const std::function<void(const std::string&)>& say) -> void {
        cooldown = std::max(0.0f, cooldown - dt);
        if (!realm.loaded() || travel.pending) return;
        // the clocks
        for (const auto& e : realm.tick(dt)) {
            if (e.kind == realm::Realm::Event::Kind::Warning) { if (e.id == realm.here || !inInstance()) say(e.text); continue; }
            // A simultaneous expiry belongs to its highest closing ancestor,
            // even if the pocket comes first in the save.
            const auto* closing = realm.find(e.id);
            if (closing && !closing->parent.empty()) {
                const auto* parent = realm.find(closing->parent);
                if (parent && parent->left <= 0) continue;
            }
            if (!realm.find(e.id)) continue; // already removed with its parent
            if (realm.contains(e.id, realm.here)) {
                // Delay deletion of the entire branch until arrival home.
                // A pocket expiring alone can still return to its live source.
                if (e.id == realm.here && !e.withParent && closeHere && closeHere(e.id)) { say(e.text + "."); return; }   // (its parent gone: home, the main world)
                say(e.text + ". You're pulled back out."); goHome(e.id); return;
            }
            removeInstance(e.id);
            say(e.text);
        }
        if (!inInstance()) {
            tickMainGate(s, portalsOn);
            if (realm.hasGate && realm.gateBuilt && cooldown <= 0.0f && !p.dead() && !seamlessMain) {
                Gate g = mainGate();
                if (realm::Instance* i = realm.gateInstance(); i && g.touches(p)) goInto(*i);
                else if (const std::string srv = realm.serverOf(realm::Realm::MAIN); !srv.empty() && !g.touches(p)) serverArmed = true;
                else if (!srv.empty() && serverArmed) { serverTrip = srv; cooldown = 3.0f; serverArmed = false; }
            }
            return;
        }
        // in an instance: its boss beaten → the clock shortens
        realm::Instance* in = realm.current();
        if (!in) { goHome(""); return; }
        // a world's own trigger (GameSession::finishInstance: a boss, the golden pole ...): the same as a boss
        if (s.instanceFinished && !in->cleared) {
            realm.beaten(in->id);
            say(s.instanceFinishedWhy + nameOf(*in) + " closes in " + realm::Realm::clock(in->left) + ".");
        }
        if (const dungeon::Run* r = s.dungeon()) {
            if (r->isCleared() && !in->cleared) {
                realm.beaten(in->id);
                say("The way out is open. " + nameOf(*in) + " closes in " + realm::Realm::clock(in->left) + ".");
            }
            if (cooldown <= 0.0f && !p.dead() && !seamlessInstance) {
                const std::string to = realm.linkOf(in->id);
                if (r->hasEntryGate() && r->entryGate().touches(p) && !to.empty()) travelTo(to);
                else if (const std::string srv = realm.serverOf(in->id); r->hasEntryGate() && !srv.empty()) {
                    if (!r->entryGate().touches(p)) serverArmed = true;
                    else if (serverArmed) { serverTrip = srv; cooldown = 3.0f; serverArmed = false; }
                }
                else if (r->exitOpen() && r->exitGateRef().touches(p)) travelTo(to.empty() ? std::string(realm::Realm::MAIN) : to);
            }
        } else tickTripGate(s, p);
    }

auto PortalDirector::goInto(const realm::Instance& i) -> void {
        travel = Travel();
        travel.pending = true;
        travel.world = realm.worldName(i);
        travel.here = i.id;
        travel.toEntry = true;
    }

auto PortalDirector::resume(const realm::Instance& i, glm::vec3 pos, glm::vec3 facing) -> void {
        goInto(i);
        travel.toEntry = false;
        travel.toSaved = true;
        travel.savedPos = pos;
        travel.savedFacing = facing;
    }

auto PortalDirector::goHome(const std::string& thenRemove) -> void {
        travel = Travel();
        travel.pending = true;
        travel.world = realm.main;
        travel.here = "";
        travel.toEntry = false;
        travel.thenRemove = thenRemove;
    }

auto PortalDirector::arrival(GameSession& s, glm::vec3& facing) -> glm::vec3 {
        cooldown = 1.5f;
        realm.here = travel.here;
        realm.save();
        if (travel.toSaved) { facing = travel.savedFacing; return travel.savedPos; }
        if (travel.toEntry) {
            if (const dungeon::Run* r = s.dungeon(); r && r->hasEntryGate()) {
                facing = r->entryGate().arrivalFacing();
                return r->entryGate().arrival();
            }
            if (Gate g; tripGate(s, g)) { facing = g.arrivalFacing(); return g.arrival(); }
            facing = glm::vec3(0, 0, 1);
            return glm::vec3(s.gen->spawnPoint(s.world->sizeX(), s.world->sizeZ()));
        }
        if (realm.hasGate) { Gate g = mainGate(); facing = g.arrivalFacing(); return g.arrival(); }
        facing = glm::vec3(0, 0, 1);
        return glm::vec3(s.gen->spawnPoint(s.world->sizeX(), s.world->sizeZ()));
    }

auto PortalDirector::syncGates(const std::function<GameSession*(const std::string&)>& world) -> void {
        seamless.clear();
        if (!realm.loaded()) { seamlessMain = seamlessInstance = false; return; }
        // A world's gate, up and standing (the main world's by its spawn; an instance's portal room or its trip gate,
        // built here while it's only watched, so it can open through). exit: a dungeon's exit gate, once open
        struct Side { GameSession* s = nullptr; Gate gate; bool up = false; const Gate* exit = nullptr; };
        auto sideOf = [&](const std::string& key) {
            Side d;
            if (key == realm::Realm::MAIN) {
                d.s = world(realm.main);
                d.gate = mainGate();
                d.up = d.s && d.s->world && realm.hasGate && realm.gateBuilt && d.gate.loaded(*d.s->world) && d.gate.isBuilt(*d.s->world);
                return d;
            }
            const realm::Instance* i = realm.find(key);
            d.s = i ? world(realm.worldName(*i)) : nullptr;
            if (!d.s || !d.s->world) return d;
            if (const dungeon::Run* run = d.s->dungeon()) {
                if (!run->hasEntryGate()) return d;
                d.gate = run->entryGate();
                if (run->exitOpen() && run->exitGateRef().loaded(*d.s->world) && run->exitGateRef().isBuilt(*d.s->world)) d.exit = &run->exitGateRef();
            } else if (!tripGate(*d.s, d.gate)) return d;
            else if (d.s->editor && d.gate.loaded(*d.s->world) && !d.gate.isBuilt(*d.s->world)) {
                EditBatch b; b.source = EditSource::Script; b.label = "portal gate home"; b.undoable = false;
                d.gate.build(b, *d.s->world, false);
                d.s->editor->submit(std::move(b));
            }
            d.up = d.gate.loaded(*d.s->world) && d.gate.isBuilt(*d.s->world);
            return d;
        };
        auto link = [&](GameSession& s, const std::string& kind, const Gate& near, const Gate& far, const std::string& farWorld) {
            PortalEnd a = near.end(), b = far.end();
            b.world = farWorld;
            a.back = PortalEnd::Back::Turn;                        // (either side of the arch leads in: out of the far gate's front)
            PortalLink* l = s.portals.findKind(kind);
            if (l && l->a.centre == a.centre && l->b.centre == b.centre && l->b.world == farWorld) return;
            s.portals.removeKind(kind);
            s.portals.add(a, b, false, kind);
        };
        auto shut = [&](GameSession& s, const Gate& g) {          // the veil away: an open arch
            if (!g.isOpen(*s.world)) return;
            EditBatch b; b.source = EditSource::Script; b.label = "gate opens through"; b.undoable = false;
            g.setOpen(b, *s.world, false);
            s.editor->submit(std::move(b));
        };
        // every pair whose two gates stand in open worlds: a portal both ways (Eddie, 2026-12-20: "Portals essentially
        // let a player travel to whatever other portal is available")
        std::vector<std::string> keys{ realm::Realm::MAIN };
        for (const realm::Instance& i : realm.instances) keys.push_back(i.id);
        std::set<GameSession*> linked;
        for (const std::string& a : keys) {
            const std::string b = realm.linkOf(a);
            if (b.empty()) continue;
            Side A = sideOf(a), B = sideOf(b);
            if (!A.up || !B.up) continue;
            link(*A.s, "gate", A.gate, B.gate, B.s->name()); shut(*A.s, A.gate);
            if (A.exit) { link(*A.s, "exit", *A.exit, B.gate, B.s->name()); shut(*A.s, *A.exit); }
            linked.insert(A.s);
            seamless.insert(a);
        }
        // the exit of a dungeon whose gate isn't paired: home, as it always was
        for (const realm::Instance& i : realm.instances) {
            if (!realm.linkOf(i.id).empty()) continue;
            Side A = sideOf(i.id), M = sideOf(realm::Realm::MAIN);
            if (A.exit && M.up) { link(*A.s, "exit", *A.exit, M.gate, M.s->name()); shut(*A.s, *A.exit); linked.insert(A.s); }
        }
        for (const std::string& k : keys) {
            const realm::Instance* i = k == realm::Realm::MAIN ? nullptr : realm.find(k);
            GameSession* s = k == realm::Realm::MAIN ? world(realm.main) : i ? world(realm.worldName(*i)) : nullptr;
            if (!s || !s->world) continue;
            if (!seamless.count(k)) s->portals.removeKind("gate");
            if (!linked.count(s)) s->portals.removeKind("exit");
        }
        seamlessMain = seamless.count(realm::Realm::MAIN) > 0;
        seamlessInstance = seamless.count(realm::Realm::keyOf(realm.here)) > 0 && inInstance();
    }

auto PortalDirector::readRemote(const std::string& text) -> void {
        remote = true;
        realm.main = "server"; realm.instances.clear(); realm.here.clear();
        realm.hasGate = realm.gateBuilt = false;
        remoteGates.clear();
        remoteLinks.clear();
        std::vector<std::pair<std::string, std::string>> pairs;
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);) {
            std::istringstream ls(line);
            std::string k; ls >> k;
            if (k == "here") { std::string h; ls >> h; realm.here = h == "-" ? std::string() : h; }
            else if (k == "world") { ls >> remoteWorld; }
            else if (k == "inst") {
                realm::Instance i; int c = 0, cl = 0;
                if (ls >> i.id >> i.kind >> i.left >> c >> cl) { i.cleared = c; i.closing = cl; i.warned10 = i.warned1 = true; realm.instances.push_back(i); }
            } else if (k == "link") {
                PortalLink l; int ba = 0, bb = 0;
                auto end = [&](PortalEnd& e, int& back) {
                    return (bool)(ls >> e.centre.x >> e.centre.y >> e.centre.z >> e.normal.x >> e.normal.y >> e.normal.z >> e.half.x >> e.half.y >> back);
                };
                if (ls >> l.kind >> l.b.world && end(l.a, ba) && end(l.b, bb)) {
                    if (l.b.world == "-") l.b.world.clear();      // (both ends in this world: a pocket's door)
                    l.a.back = (PortalEnd::Back)std::clamp(ba, 0, 2); l.b.back = (PortalEnd::Back)std::clamp(bb, 0, 2);
                    remoteLinks.push_back(l);
                }
            } else if (k == "pair") {
                std::string a, b;
                if (ls >> a >> b) pairs.push_back({ a, b });
            } else if (k == "gate") {
                Gate g;
                if (ls >> g.base.x >> g.base.y >> g.base.z >> g.axis >> g.side) remoteGates.push_back(g);
            }
        }
        for (const auto& [a, b] : pairs) realm.pairAsTold(a, b);    // (what the server says: never saved here)
    }

auto PortalDirector::remoteLink(const PortalLink& l) -> std::string {
        std::ostringstream o;
        auto end = [&](const PortalEnd& e) {
            o << " " << e.centre.x << " " << e.centre.y << " " << e.centre.z << " " << e.normal.x << " " << e.normal.y << " " << e.normal.z
              << " " << e.half.x << " " << e.half.y << " " << (int)e.back;
        };
        o << "link " << l.kind << " " << (l.b.world.empty() ? std::string("-") : l.b.world);
        end(l.a); end(l.b);
        o << "\n";
        return o.str();
    }

auto PortalDirector::gateInReach(GameSession& s, const Player& p, glm::vec3 look) const -> bool {
        if (!realm.loaded() || travel.pending) return false;
        if (remote) {
            for (const Gate& g : remoteGates) if (g.near(p.position, look)) return true;
            return false;
        }
        if (!inInstance()) return realm.hasGate && realm.gateBuilt && mainGate().near(p.position, look);
        if (const dungeon::Run* r = s.dungeon())
            return (r->hasEntryGate() && r->entryGate().near(p.position, look)) || (r->exitOpen() && r->exitGateRef().near(p.position, look));
        if (Gate g; tripGate(s, g)) return g.near(p.position, look);
        return false;
    }

auto PortalDirector::openMenu() -> void {
        menuOpen = true; sel = 0; options.clear();
        menuTitle = "Portal";
        const std::string me = realm::Realm::keyOf(realm.here);
        const std::string to = realm.linkOf(me);
        auto nameOfKey = [&](const std::string& k) {
            if (k == realm::Realm::MAIN) return std::string("home");
            const realm::Instance* i = realm.find(k);
            return i ? "the " + nameOf(*i) : k;
        };
        // where it leads now, and the clock of the world you're in when it's counting
        const std::string srv = realm.serverOf(me);
        if (!srv.empty()) menuLine = "It opens onto the server at " + srv + ". Walk through to join it as yourself.";
        else if (to.empty()) menuLine = "The gate is dark. Where will you open it onto?";
        else if (to == realm::Realm::MAIN) menuLine = "It opens onto home. Walk through to go.";
        else if (const realm::Instance* i = realm.find(to))
            menuLine = "It opens onto the " + nameOf(*i) + (realm.kept(*i) && !i->closing ? std::string(", kept as you left it")
                       : " (" + realm::Realm::clock(i->left) + " left" + (i->closing ? ", closing" : "") + ")") + ". Walk through to go.";
        if (const realm::Instance* here = realm.current(); here && (here->cleared || here->closing))
            menuLine += " The " + nameOf(*here) + " closes in " + realm::Realm::clock(here->left) + ".";
        if (!to.empty()) options.push_back({ "Disconnect from " + nameOfKey(to), "disconnect" });
        if (!srv.empty()) options.push_back({ "Disconnect from the server", "disconnect" });
        // every other world with a gate: connect to it (an instance's clock waits while a gate is paired with it)
        if (me != realm::Realm::MAIN && to != realm::Realm::MAIN) options.push_back({ "Connect: home", std::string("connect:") + realm::Realm::MAIN });
        std::set<std::string> openKinds;
        for (const realm::Instance& i : realm.instances) {
            if (realm.kept(i)) openKinds.insert(i.kind);
            if (i.id == me || i.id == to || !realm.hasGateway(i.id) || i.left <= 0.0f || i.closing) continue;
            options.push_back({ "Connect: " + nameOf(i) + "  (" + realm.leftText(i) + ")", "connect:" + i.id });
        }
        // a new world (a kept one only while it isn't open: then it's in the list above)
        for (const bool keptFirst : { true, false }) for (const realm::DungeonKind& k : realm::gDungeonKinds.all())
            if (k.persistent == keptFirst && offered(k) && !openKinds.count(k.id) && !(realm.find(me) && realm.find(me)->kind == k.id && k.persistent))
                options.push_back({ "Open: " + k.name + "  (" + (k.persistent ? std::string("kept") : std::to_string((int)k.minutes) + " min") + ")", "open:" + k.id });
        // another game's server, by its address (main.cpp asks for it)
        if (serversAllowed) {
            for (const std::string& addr : serverworlds::known()) options.push_back({ "Connect: " + addr + " (been there)", "serverat:" + addr });   // (saves/servers.txt)
            options.push_back({ "Connect: a server (type its address)", "server" });
        }
        // closing early, as before: the world it opens onto, or the one you're in
        if (const realm::Instance* i = realm.linkedInstance(me); i && !i->closing)
            options.push_back({ realm.kept(*i) ? "Close the " + nameOf(*i) + " (everyone out; it's kept)" : "Close the " + nameOf(*i) + " (everyone out)", "close:" + i->id });
        if (const realm::Instance* here = realm.current(); here && !here->closing && here->id != to)
            options.push_back({ "Close the " + nameOf(*here) + " (everyone out)", "close:" + here->id });
        options.push_back({ "Leave", "leave" });
    }

auto PortalDirector::choose(int i) -> std::string { return choose(i, realm::Realm::keyOf(realm.here)); }

auto PortalDirector::choose(int i, const std::string& from) -> std::string {
        if (i < 0 || i >= (int)options.size()) return "";
        std::string a = options[(size_t)i].action, out;
        menuOpen = false;
        auto nameOfKey = [&](const std::string& k) {
            if (k == realm::Realm::MAIN) return std::string("home");
            const realm::Instance* in = realm.find(k);
            return in ? "the " + nameOf(*in) : k;
        };
        if (a.rfind("open:", 0) == 0) {
            const auto* target = realm::gDungeonKinds.find(a.substr(5));
            if (target && (!target->menu || target->type == WorldType::Pocket))
                return "That world cannot be opened from a gate.";
            std::random_device rd;
            uint64_t seed = ((uint64_t)rd() << 32) ^ rd();
            std::string why;
            if (realm::Instance* in = realm.create(a.substr(5), seed, &why)) {
                const std::string id = in->id;
                if (!realm.connect(from, id)) return "The gate won't open onto it.";
                in = realm.find(id);
                out = "The gate opens onto the " + nameOf(*in) + ". Walk through. (" + realm.leftText(*in) + ")";
            } else out = "The gate won't open: " + why;
        } else if (a.rfind("connect:", 0) == 0) {
            const std::string to = a.substr(8);
            out = realm.connect(from, to) ? "The gate opens onto " + nameOfKey(to) + ". Walk through." : "The gate won't open onto that.";
        } else if (a == "server") {
            askServer = true;                                 // (main.cpp: the address typed, then serverChosen)
        } else if (a.rfind("serverat:", 0) == 0) {
            askServerAt = a.substr(9);                        // (main.cpp: its worlds asked for, the menu lists them)
        } else if (a == "disconnect") {
            const std::string was = realm.linkOf(from);
            const std::string srv = realm.serverOf(from);
            if (!srv.empty()) { realm.disconnect(from); return "The gate goes dark (it opened onto the server at " + srv + ")."; }
            realm.disconnect(from);
            out = was.empty() ? "" : "The gate goes dark. " + (was == realm::Realm::MAIN ? std::string("Home") : nameOfKey(was)) + " is still there to come back to.";
            if (const realm::Instance* in = was == realm::Realm::MAIN ? nullptr : realm.find(was); in && !realm.kept(*in))
                out += " Its clock runs while nobody's in it and no gate opens onto it (" + realm::Realm::clock(in->left) + ").";
        } else if (a.rfind("close:", 0) == 0 || a == "close") {
            realm::Instance* in = a == "close" ? realm.linkedInstance(from) : realm.find(a.substr(6));
            if (!in && a == "close") in = realm.current();
            if (in) {
                if (realm.contains(in->id, realm.here)) {
                    realm.close(in->id);
                    out = "The " + nameOf(*in) + " is closing: everyone out in " + realm::Realm::clock(in->left) + ".";
                } else {
                    // nobody's inside (one player): it goes now
                    std::string n = nameOf(*in);
                    removeInstance(in->id);
                    out = "The " + n + " is closed.";
                }
            }
        }
        return out;
    }

auto PortalDirector::touchPole(GameSession& s, glm::ivec3 origin, bool* began) -> std::string {
        corruption::State& c = s.corruption;
        if (c.pocket) {                                        // (a pocket with no boss: its fountain takes you home)
            if (c.boss.empty() && c.phase == corruption::Phase::Open) s.finishInstance(realm::gDungeonKinds.pocket(c.kind).sayEnd);
            return "";
        }
        if (!s.world || !s.gen) return "";
        const glm::vec3 centre = glm::vec3(origin) + glm::vec3(0.5f, 0.0f, 0.5f);
        // which pocket world it opens: the pole's own (structures.toml `pocket`)
        std::string pocket = "corrupted_pocket";
        if (s.structs) s.structs->forEachInstance([&](const StructureInstance& si) {
            if (const StructureType* t = gStructures.get(si.type); t && t->station == "pole" && si.origin == origin && !t->pocket.empty()) pocket = t->pocket;
        });
        const realm::DungeonKind* k = realm::gDungeonKinds.find(pocket);
        if (k && c.isSpent(centre)) return k->sayCold;
        if (k && c.active())                                   // (one at a time in a world: another waits its turn)
            return glm::length(c.centre - centre) < 2.0f ? k->sayBusy : "It stirs, but something else holds this land.";
        if (!k || !realm.loaded()) return "Nothing happens (no " + pocket + " in portals.toml).";
        std::string why;
        pocket::Course course = k->courseDistance > 0
            ? pocket::Course::choose(*s.gen, centre, k->radius + k->rim, s.world->sizeX() * VOXEL_DIM, k->courseDistance, k->courseRise,
                                     (uint32_t)(origin.x * 31 + origin.z)) : pocket::Course();
        if (course.on && k->arenaDistance > 0)                 // the second door, another way out (PocketArena.h)
            course.arena = pocket::Arena::choose(*s.gen, centre, k->radius + k->rim, s.world->sizeX() * VOXEL_DIM, k->arenaDistance,
                                                 (int)k->arena.size(), (uint32_t)(origin.x * 17 + origin.z * 5), course.dir);
        if (course.on && k->duelDistance > 0)                  // the third door, the duel, a way out of its own again
            course.duel = pocket::Arena::choose(*s.gen, centre, k->radius + k->rim, s.world->sizeX() * VOXEL_DIM, k->duelDistance,
                                                (int)k->duel.size(), (uint32_t)(origin.x * 7 + origin.z * 13), course.dir,
                                                course.arena.on ? course.arena.dir : glm::ivec2(0), 'D');
        realm::Instance* inst = realm.create(k->id, 0, &why, s.world->sizeX(), instanceOfWorld(s.name()), course.text());   // (it closes with this one)
        if (!inst) return "Nothing happens: " + why;
        corruption::State st;
        st.centre = centre;
        st.lake = k->lake;                                     // (what its boss falling turns to light)
        st.glowLake = c.glowLake; st.glowKind = c.glowKind; st.glowFrom = c.glowFrom; st.glowAge = c.glowAge;
        st.spent = c.spent;                                    // (the poles beaten here before)
        if (c.phase == corruption::Phase::Done && !c.again) st.spent.push_back(c.centre);
        st.radius = k->radius; st.rim = k->rim; st.underside = k->underside; st.spreadSeconds = k->spreadSeconds;
        {   // the ground round the circle (its ring of mist stands on it): the average of 32 points on it
            float sum = 0.0f;
            for (int i = 0; i < 32; i++) {
                const float a = 6.2831853f * (float)i / 32.0f;
                sum += (float)s.gen->getSurfaceY((int)std::floor(st.centre.x + std::cos(a) * st.radius), (int)std::floor(st.centre.z + std::sin(a) * st.radius));
            }
            st.ringY = sum / 32.0f + 1.0f;
        }
        st.kind = k->id; st.instance = inst->id; st.world = realm.worldName(*inst);
        const std::string folder = std::string(WorldSaveManager::rootFor(realm.dev)) + "/" + st.world;
        // the pocket's own: where it came from, its boss (opened once the copying's done)
        corruption::State p = st;
        p.spent.clear(); p.glowLake.clear(); p.glowAge = -1.0f;
        p.pocket = true; p.phase = corruption::Phase::Open;
        p.instance = instanceOfWorld(s.name()); p.world = s.name(); p.boss = k->boss;
        p.save(folder);
        if (!s.beginCorruption(st, folder, course)) { removeInstance(inst->id); return ""; }
        if (began) *began = true;
        return k->sayTouch;
    }
