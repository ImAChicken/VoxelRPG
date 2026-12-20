// Portals.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Portals.h"

auto PortalDirector::wanted(GameSession& s, glm::vec3 me) -> std::vector<Wanted> {
        std::vector<Wanted> out;
        if (!realm.loaded() || travel.pending) return out;
        if (!inInstance()) {
            realm::Instance* i = realm.gateInstance();
            if (i && realm.hasGate && glm::length(me - mainGate().centre()) < PRELOAD) out.push_back({ realm.worldName(*i), glm::vec3(0.0f), true });
        } else if (const dungeon::Run* r = s.dungeon()) {
            bool near = (r->hasEntryGate() && glm::length(me - r->entryGate().centre()) < PRELOAD) ||
                        (r->exitOpen() && glm::length(me - r->exitGateRef().centre()) < PRELOAD);
            if (near && realm.hasGate) out.push_back({ realm.main, mainGate().arrival(), false });
        } else if (Gate g; tripGate(s, g) && glm::length(me - g.centre()) < PRELOAD && realm.hasGate) {
            out.push_back({ realm.main, mainGate().arrival(), false });
        }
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
        if (!g.isOpen(*s.world)) {
            EditBatch b; b.source = EditSource::Script; b.label = "portal opens"; b.undoable = false;
            g.setOpen(b, *s.world, true);
            s.editor->submit(std::move(b));
        }
        if (cooldown <= 0.0f && !p.dead() && g.touches(p)) goHome("");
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
        bool open = realm.gateInstance() != nullptr && !seamlessMain;   // (seamless: an open arch, the portal shows the far side)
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
                bool through = (r->hasEntryGate() && r->entryGate().touches(p)) || (r->exitOpen() && r->exitGateRef().touches(p));
                if (through) goHome("");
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
        if (!realm.loaded()) { seamlessMain = seamlessInstance = false; return; }
        GameSession* M = world(realm.main);
        realm::Instance* inst = realm.gateInstance();
        GameSession* I = inst ? world(realm.worldName(*inst)) : nullptr;
        const dungeon::Run* run = I && I->world ? I->dungeon() : nullptr;
        Gate mg = mainGate();
        bool mainUp = M && M->world && realm.hasGate && realm.gateBuilt && mg.loaded(*M->world) && mg.isBuilt(*M->world);
        // the far gate: a dungeon's entry gate, or a trip world's gate home (the River Valley's)
        Gate tg;
        const bool trip = !run && I && I->world && tripGate(*I, tg);
        const Gate* ig = run && run->hasEntryGate() ? &run->entryGate() : trip ? &tg : nullptr;
        if (trip && I->editor && tg.loaded(*I->world) && !tg.isBuilt(*I->world)) {   // (built while it's only watched, so it can open through)
            EditBatch b; b.source = EditSource::Script; b.label = "portal gate home"; b.undoable = false;
            tg.build(b, *I->world, false);
            I->editor->submit(std::move(b));
        }
        bool entryUp = ig && ig->loaded(*I->world) && ig->isBuilt(*I->world);
        bool both = mainUp && entryUp;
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
        seamlessMain = both;
        seamlessInstance = both;
        if (M && M->world) { if (both) { link(*M, "gate", mg, *ig, I->name()); shut(*M, mg); } else M->portals.removeKind("gate"); }
        if (I && I->world) {
            if (both) {
                link(*I, "gate", *ig, mg, M->name()); shut(*I, *ig);
                if (run && run->exitOpen() && run->exitGateRef().loaded(*I->world) && run->exitGateRef().isBuilt(*I->world)) {
                    link(*I, "exit", run->exitGateRef(), mg, M->name()); shut(*I, run->exitGateRef());
                }
            } else { I->portals.removeKind("gate"); I->portals.removeKind("exit"); }
        }
    }

auto PortalDirector::readRemote(const std::string& text) -> void {
        remote = true;
        realm.main = "server"; realm.instances.clear(); realm.here.clear();
        realm.hasGate = realm.gateBuilt = false;
        remoteGates.clear();
        remoteLinks.clear();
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
            } else if (k == "gate") {
                Gate g;
                if (ls >> g.base.x >> g.base.y >> g.base.z >> g.axis >> g.side) remoteGates.push_back(g);
            }
        }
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
        if (!inInstance()) {
            if (realm::Instance* i = realm.gateInstance()) {
                menuLine = "It opens onto the " + nameOf(*i) + " (" + realm::Realm::clock(i->left) + " left" + (i->closing ? ", closing" : "") +
                           "). Walk through to enter.";
                options.push_back({ "Close the " + nameOf(*i), "close" });
            } else {
                menuLine = "The gate is dark. Where will you open it onto?";
                for (const realm::DungeonKind& k : realm::gDungeonKinds.all())
                    if (k.menu) options.push_back({ "Open: " + k.name + "  (" + std::to_string((int)k.minutes) + " min)", "open:" + k.id });
            }
        } else if (realm::Instance* i = realm.current()) {
            menuLine = "The way home. The " + nameOf(*i) + " closes in " + realm::Realm::clock(i->left) + ".";
            if (!i->closing) options.push_back({ "Close it now (everyone out)", "close" });
        }
        options.push_back({ "Leave", "leave" });
    }

auto PortalDirector::choose(int i) -> std::string {
        if (i < 0 || i >= (int)options.size()) return "";
        std::string a = options[(size_t)i].action, out;
        menuOpen = false;
        if (a.rfind("open:", 0) == 0) {
            const auto* target = realm::gDungeonKinds.find(a.substr(5));
            if (target && (!target->menu || target->type == WorldType::Pocket))
                return "That world cannot be opened from a gate.";
            std::random_device rd;
            uint64_t seed = ((uint64_t)rd() << 32) ^ rd();
            std::string why;
            if (realm::Instance* in = realm.create(a.substr(5), seed, &why))
                out = "The gate opens onto the " + nameOf(*in) + ". Walk through. (" + realm::Realm::clock(in->left) + ")";
            else out = "The gate won't open: " + why;
        } else if (a == "close") {
            realm::Instance* in = inInstance() ? realm.current() : realm.gateInstance();
            if (in) {
                if (inInstance()) {
                    realm.close(in->id);
                    out = "The " + nameOf(*in) + " is closing: everyone out in " + realm::Realm::clock(in->left) + ".";
                } else {
                    // nobody's inside (one player): it goes now
                    std::string n = nameOf(*in);
                    removeInstance(in->id);
                    out = "The " + n + " is closed. The gate goes dark.";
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
        const pocket::Course course = k->courseDistance > 0
            ? pocket::Course::choose(*s.gen, centre, k->radius + k->rim, s.world->sizeX() * VOXEL_DIM, k->courseDistance, k->courseRise,
                                     (uint32_t)(origin.x * 31 + origin.z)) : pocket::Course();
        realm::Instance* inst = realm.create(k->id, 0, &why, s.world->sizeX(), instanceOfWorld(s.name()), course.text());   // (it closes with this one)
        if (!inst) return "Nothing happens: " + why;
        corruption::State st;
        st.centre = centre;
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
        p.spent.clear();
        p.pocket = true; p.phase = corruption::Phase::Open;
        p.instance = instanceOfWorld(s.name()); p.world = s.name(); p.boss = k->boss;
        p.save(folder);
        if (!s.beginCorruption(st, folder, course)) { removeInstance(inst->id); return ""; }
        if (began) *began = true;
        return k->sayTouch;
    }
