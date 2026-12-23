// Simulation.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Simulation.h"
#include "../npc/Serpent.h"
#include "../npc/Viper.h"
#include "../physics/VoxelPhysics.h"
#include "../game/GroundEffects.h"

auto Simulation::crossPortals() -> void {
        // clear of the face it last came out of (or that portal gone): done with it
        auto clearOfExit = [&](Human& h) {
            if (glm::length(h.lastExitNormal) < 0.5f) return;
            glm::vec3 mid = h.position + glm::vec3(0.0f, h.height * 0.5f, 0.0f);
            if (!portals || portals->empty() || std::fabs(glm::dot(mid - h.lastExitCentre, h.lastExitNormal)) > PortalLinks::BODY_BAND + 0.5f)
                h.lastExitNormal = glm::vec3(0.0f);
        };
        for (auto& p : playerList) clearOfExit(*p);
        for (auto& n : npcList.all()) clearOfExit(*n);
        if (!portals || portals->empty()) return;
        auto cross = [&](Human& h) {
            if (!h.portalPrevSet || h.dead()) return;
            glm::vec3 mid = h.position + glm::vec3(0.0f, h.height * 0.5f, 0.0f);
            PortalLinks::Crossing c = portals->crossed(h.portalPrev, mid);
            if (!c.link) return;
            if (!c.world.empty()) {
                // into another world: whoever holds the worlds moves it
                // (server/Worlds.h transfer), turned on the way
                transfers.push_back({ h.uuid, c.world, c.through, c.exitCentre, c.exitNormal });
                h.portalPrevSet = false;
                return;
            }
            glm::mat3 R(c.through);
            h.position = glm::vec3(c.through * glm::vec4(h.position, 1.0f));
            h.velocity = R * h.velocity;
            glm::vec3 f = R * h.facing; f.y = 0.0f;
            if (glm::length(f) > 1e-3f) h.facing = glm::normalize(f);
            if (h.attack.active()) { glm::vec3 d = R * h.attack.dir; d.y = 0.0f; if (glm::length(d) > 1e-3f) h.attack.dir = glm::normalize(d); }
            h.lastPortal = c.through;
            h.lastExitCentre = c.exitCentre; h.lastExitNormal = c.exitNormal; h.lastPortalFrom.clear();
            h.portalTrips++;
            h.portalPrevSet = false;
            if (!h.isPlayer()) static_cast<Npc&>(h).prevPosition = h.position;
            SimEvent e; e.kind = SimEvent::Kind::PortalCrossed; e.b = h.uuid; e.at = h.position; events.push_back(e);
        };
        for (auto& p : playerList) cross(*p);
        for (auto& n : npcList.all()) cross(*n);
    }

auto Simulation::attachWorld(IPhysics* p, Woodcutting* w, GroundItems* g) -> void {
        physics = p; wood = w; ground = g;
        spellSys.npcTarget = [](const Human& h) -> uint64_t { return h.isPlayer() ? 0 : static_cast<const Npc&>(h).target; };
        fights.hooks.now = [this] { return clock; };
        fights.hooks.standNear = [this](glm::vec3 want, glm::vec3& out) {
            if (!physics) return false;
            nav::Pathfinder pf(*physics);
            static const int R[9][2] = { {0,0}, {3,0}, {-3,0}, {0,3}, {0,-3}, {3,3}, {-3,3}, {3,-3}, {-3,-3} };
            for (auto& o : R) {
                int x = (int)std::floor(want.x) + o[0], z = (int)std::floor(want.z) + o[1], y;
                if (pf.standAt(x, z, (int)std::floor(want.y + 0.01f), y)) { out = glm::vec3(x + 0.5f, (float)y, z + 0.5f); return true; }
            }
            return false;
        };
    }

auto Simulation::detachWorld() -> void {
        physics = nullptr;
        wood = nullptr; ground = nullptr;
        npcList.clear();
        spawnerList.clear();
        intents.clear();
        noises.clear();
        fights.clear();
        shots.clear();
        spellSys.clear(); spellAll.clear();
        landings.clear();
    }

auto Simulation::takePlayer(EntityId id) -> std::unique_ptr<Player> {
        for (auto it = playerList.begin(); it != playerList.end(); ++it)
            if ((*it)->uuid == id) {
                std::unique_ptr<Player> p = std::move(*it);
                playerList.erase(it);
                intents.erase(id);
                viewDelay.erase(id);
                for (auto& n : npcList.all()) if (n->target == id) n->target = 0;   // gone from here: nobody's after them
                return p;
            }
        return nullptr;
    }

auto Simulation::fists(EntityId id, glm::vec3& left, glm::vec3& right) -> bool {
        hitshape::Posed p;
        if (!poses.posed(id, p) || !p.now) return false;
        auto at = [&](int wrist, int elbow) {
            const glm::vec3 w((*p.now)[wrist][3]), e((*p.now)[elbow][3]);
            return w + (w - e) * 0.3f;
        };
        left = at(B_WRIST_L, B_ELBOW_L);
        right = at(B_WRIST_R, B_ELBOW_R);
        return true;
    }

auto Simulation::castNow(Human& c, const std::string& id, float power) -> bool {
        const spell::Def* d = gSpells.find(id);
        if (!d) return false;
        spellAll = bodies();
        spellSys.castFrom(c, *d, power);
        return true;
    }

auto Simulation::spellEnemy(const Human& c, const Human& b) -> bool {
        if (b.dead() || &b == &c) return false;
        if (c.isPlayer()) {
            if (b.isPlayer()) return false;                      // (no harm to other players)
            const Npc& n = static_cast<const Npc&>(b);
            if (const Human* s = summonerOf(n); s && (s == &c || s->isPlayer())) return false;   // your summons
            return !friendly(n, c);
        }
        return hostile(static_cast<const Npc&>(c), b);
    }

auto Simulation::spellAlly(const Human& c, const Human& b) -> bool {
        if (b.dead()) return false;
        if (&b == &c) return true;
        if (c.isPlayer()) {
            if (b.isPlayer()) return true;
            const Npc& n = static_cast<const Npc&>(b);
            if (const Human* s = summonerOf(n); s && s->isPlayer()) return true;
            return friendly(n, c);
        }
        const Npc& n = static_cast<const Npc&>(c);
        if (!b.isPlayer() && static_cast<const Npc&>(b).faction == n.faction) return true;
        return friendly(n, b);
    }

auto Simulation::spellHit(uint64_t from, Human& b, float damage, float poise, bool knockdown, glm::vec3 at, glm::vec3 dir, float knock, float lift) -> void {
        if (b.dead() || untouchable(b)) return;
        hitConsequences(from, b.uuid, at);
        if (damage > 0.0f) fights.hit(from, b.uuid, damage);
        combat::HitEvent ev;
        ev.attacker = from; ev.target = b.uuid; ev.point = at;
        { const float share = combat::chainShare(b, at, ev); damage *= share; poise *= share; }     // (a chain body: by where)
        float got = damage > 0.0f ? b.takeDamage(damage) : 0.0f;
        b.sinceHurt = 0.0f;
        b.lastHitBy = from;
        float k = knock;
        if (poise > 0.0f) k = std::max(k * (0.6f), combat::poiseHit(b, poise, knock, knockdown, ev));
        if (b.dead()) { ev.killed = true; b.attack = AttackState(); b.ragdoll.stayDown = true; fights.killed(from, b.uuid, xpFor(b.uuid)); }
        if (k > 0.0f && glm::length(dir) > 1e-3f) combat::knockBody(b, at, dir, lift, k);
        SimEvent e;
        e.kind = SimEvent::Kind::Hit; e.a = from; e.b = b.uuid; e.amount = got; e.attack = AttackKind::Cast; e.at = at; e.bone = ev.bone; e.crit = ev.crit;
        e.poiseBroken = ev.poiseBroken; e.knockedDown = ev.knockedDown;
        events.push_back(e);
        if (ev.killed) { SimEvent kk; kk.kind = SimEvent::Kind::Killed; kk.a = from; kk.b = b.uuid; events.push_back(kk); }
    }

auto Simulation::spellSummon(const std::string& type, glm::vec3 at, glm::vec3 facing, uint64_t summoner, float life) -> void {
        if (mirror) return;                    // (a server's copy: the server's summons come as its NPCs)
        if (type == "atv") { summonAtv(summoner, at, facing); return; }   // the Spectral ATV (sim/Atv.h)
        Npc* n = npcList.spawn(type, at, facing);
        if (!n) return;
        n->summoner = summoner;
        n->summonLeft = life;
        n->pack = Container();               // a summons carries nothing (no free loot off a called wolf)
        n->home = at;
    }

auto Simulation::tickSummons(float dt) -> void {
        for (auto& np : npcList.all()) {
            Npc& n = *np;
            if (!n.summoner || n.dead() || n.puppet) continue;      // (a server's, copied here: the server's clock)
            Human* s = find(n.summoner);
            n.summonLeft -= dt;
            if (!s || s->dead() || n.summonLeft <= 0.0f) { n.health = 0.0f; continue; }
            n.home = s->position;
        }
    }

auto Simulation::grappleOk(const Player& p, HumanIntent& in) -> bool {
        if (p.grappleReach <= 0.0f || !physics) return false;
        glm::vec3 from = grapple::hand(p);
        if (in.grappleOn) {
            Human* b = find(in.grappleOn);
            if (!b || b->dead() || b == &p || b->isPlayer()) return false;
            const Npc& n = static_cast<const Npc&>(*b);
            if (!hostile(n, p) || n.untouchable) return false;
            in.grappleAt = grappleAnchor(n);
            in.grappleSwing = n.type && n.type->grapplePoint;
            return glm::length(in.grappleAt - from) <= p.grappleReach * 1.15f + 6.0f;
        }
        glm::ivec3 v((int)std::floor(in.grappleAt.x), (int)std::floor(in.grappleAt.y), (int)std::floor(in.grappleAt.z));
        if (!grapple::isPoint(physics->blockAt(v.x, v.y, v.z))) return false;
        in.grappleAt = glm::vec3(v) + glm::vec3(0.5f);
        in.grappleSwing = true;
        return glm::length(in.grappleAt - from) <= p.grappleReach * 1.1f + 4.0f;
    }

auto Simulation::followGrapple(Human& h) -> void {
        GrappleState& g = h.grapple;
        if (!g.active()) return;
        if (!g.on) {
            if (physics && !grapple::isPoint(physics->blockAt((int)std::floor(g.anchor.x), (int)std::floor(g.anchor.y), (int)std::floor(g.anchor.z))))
                g = GrappleState();
            return;
        }
        grapple::follow(h, [&](uint64_t id, glm::vec3& at) {
            Human* b = find(id);
            if (!b || b->dead()) return false;
            at = grapplePointOf(*b);
            return true;
        });
    }

auto Simulation::summonAtv(uint64_t owner, glm::vec3 at, glm::vec3 facing) -> Atv* {
        if (atvMirror) return nullptr;                  // (on a server: the server's, Msg::Atvs)
        if (Atv* old = atvOf(owner)) removeAtv(old->id, false);
        auto a = std::make_unique<Atv>();
        a->id = nextAtv++;
        a->owner = owner;
        const float hd = glm::length(glm::vec2(facing.x, facing.z)) > 0.01f ? std::atan2(facing.z, facing.x) : 0.0f;
        glm::vec3 feet = at + glm::vec3(facing.x, 0.0f, facing.z) * 6.0f;     // (clear of the caster: it's 18 long)
        if (physics) { glm::vec3 spot; if (physics->findStandingSpot(feet.x, feet.z, 6.0f, Atv::HEIGHT, spot)) feet = spot; }
        a->place(feet, hd);
        SimEvent e; e.kind = SimEvent::Kind::AtvSummoned; e.a = owner; e.count = (int)a->id; e.at = a->pos; events.push_back(e);
        atvList.push_back(std::move(a));
        return atvList.back().get();
    }

auto Simulation::mountAtv(Player& p, uint32_t id) -> bool {
        Atv* a = atvById(id);
        if (!a || a->rider || p.riding || p.dead()) return false;
        if (glm::length(a->seat() - p.position) > MOUNT_REACH) return false;
        a->rider = p.uuid; p.riding = a->id;
        p.velocity = glm::vec3(0.0f);
        return true;
    }

auto Simulation::dismountAtv(Player& p, glm::vec3 fling) -> void {
        Atv* a = atvById(p.riding);
        p.riding = 0; p.rideSpeed = 0.0f; p.rideSide = 0;
        if (!a) return;
        a->rider = 0;
        glm::vec3 side = a->pos + a->right() * -(Atv::WIDTH * 0.5f + 3.0f), spot;
        if (physics && glm::length(fling) < 1.0f && physics->findStandingSpot(side.x, side.z, Human::RADIUS, Human::STAND_HEIGHT, spot)) p.position = spot;
        else p.position = a->seat() + glm::vec3(0.0f, 2.0f, 0.0f);
        p.velocity = fling;
        p.resetMotion();
        if (glm::length(fling) > 1.0f) p.velocity = fling;
    }

auto Simulation::step(float dt) -> void {
        if (!physics) return;
        aimAttacks(dt);
        // where every body's middle is before it moves (portals)
        if (portals && !portals->empty()) {
            for (auto& p : playerList) { p->portalPrev = p->position + glm::vec3(0.0f, p->height * 0.5f, 0.0f); p->portalPrevSet = true; }
            for (auto& n : npcList.all()) { n->portalPrev = n->position + glm::vec3(0.0f, n->height * 0.5f, 0.0f); n->portalPrevSet = true; }
        }

        // players
        for (auto& pp : playerList) {
            Player& p = *pp;
            if (!p.rules().hasBody) continue;
            p.refreshMass();
            p.refreshWeapon();
            p.refreshGrapple();
            followGrapple(p);
            if (p.riding) { rideTick(p, dt); continue; }
            auto q = queued.find(p.uuid);
            // an item used must be one it carries; a grapple thrown must be
            // one it carries, at something it may catch on
            auto carried = [&](HumanIntent& in) {
                if (in.useItem && p.inventory.find(in.useItem) < 0) in.useItem = 0;
                if (in.grapple && !grappleOk(p, in)) in.grapple = false;
            };
            if (q != queued.end()) {
                for (HumanIntent& in : q->second) { carried(in); physics->moveHuman(p, in, dt); }
                queued.erase(q);
                intents[p.uuid].clearOneShots();
                physics->stepRagdoll(p, dt);
                continue;
            }
            HumanIntent& in = intents[p.uuid];
            carried(in);
            physics->moveHuman(p, in, dt);
            physics->stepRagdoll(p, dt);
            in.clearOneShots();
        }

        // ATVs nobody's on roll on by themselves; wrecks go
        for (auto& a : atvList) if (!a->rider && !atvMirror && atvGroundLoaded(*a)) a->step(AtvInput(), dt, atvWorld());
        if (atvMirror)                                  // a server's, between its words: on as they were going (drawn smooth)
            for (auto& a : atvList) {
                if (a->rider && findPlayer(a->rider)) continue;      // (yours: rideTick)
                a->prevPos = a->pos; a->prevHeading = a->heading; a->prevPitch = a->pitch; a->prevRoll = a->roll;
                a->pos += a->vel * dt; a->heading += a->yawRate * dt; a->pitch += a->pitchVel * dt; a->roll += a->rollVel * dt;
            }
        for (size_t i = 0; i < atvList.size() && !atvMirror;) {
            Atv& a = *atvList[i];
            if (a.wrecked()) removeAtv(a.id, true);
            else i++;
        }

        // NPCs: they hear the noises made last tick
        clock += dt;
        lastStep = dt;
        replansLeft = REPLANS_PER_TICK;
        std::vector<Noise> heard;
        heard.swap(noises);
        std::vector<glm::vec3> where;
        for (auto& p : playerList) if (p->rules().hasBody) where.push_back(p->position);
        npcList.tick(dt, *physics, *this, heard, where);
        spawnerList.tick(dt, *physics, npcList, where);       // spawner structures keep NPCs coming
        roaming.tick(dt, *physics, npcList, roamers(), day.time * 24.0f);   // roaming spawns (when the world has them on)
        crossPortals();
        for (EntityId id : npcList.takeClosedMenus()) {
            SimEvent e; e.kind = SimEvent::Kind::MenuClosed; e.a = id;
            events.push_back(e);
        }

        // every nearby body posed for this tick (where blades and
        // limbs are), then every attack against every body; then
        // bodies apart
        poseBodies(dt);
        std::vector<Human*> all;
        for (Human* h : bodies()) if (!untouchable(*h)) all.push_back(h);
        std::vector<combat::HitEvent> hits;
        for (auto& r : sight) r.age += dt;
        sight.erase(std::remove_if(sight.begin(), sight.end(), [](const SightRay& r) { return r.age > 2.0f; }), sight.end());
        spellAll = all;
        spellSys.mirror = mirror;
        castEffects(all);
        spellSys.tick(dt);
        tickSummons(dt);
        if (showFeed)                                        // projectiles loosed this tick, for a server's clients
            for (const Projectile& p : shots)
                if (!p.ghost && p.id > shownShot) {
                    shownShot = p.id;
                    Shown s; s.what = Shown::Shot; s.id = p.id; s.owner = p.owner; s.from = p.pos; s.dir = p.vel;
                    s.gravity = p.gravity; s.range = p.range; s.kind = p.kind; s.drop = p.drop;
                    shown.push_back(s);
                }
        flyProjectiles(dt, all, hits);
        if (!mirror) for (auto& np:npcList.all())
            if (np->stormAge>=0 && !np->dead()) stormTransition(*np,dt);
        runGroundEffects(dt, all, hits);
        // A one-shot marker is consumed on its impact tick. Release even if
        // a chunk unload or a missing effect removed it, never leave a shield stuck.
        if (!mirror) for (auto& np:npcList.all()) {
            Npc& n=*np;
            if (n.stormAge<0 || !n.type) continue;
            if (!n.dead() && n.stormAge<n.type->stormWindup) continue;
            if (!n.dead() && n.stormMarker && std::any_of(grounds.begin(),grounds.end(),
                    [&](const GroundEffect& g){return g.id==n.stormMarker;})) continue;
            n.stormAge=-1;
            n.stormMarker=0;
            n.untouchable=false;
            if (!n.dead()) n.roarLeft=n.type->openingRoar;
        }
        combat::resolveHits(all, [&](glm::vec3 a, glm::vec3 b) {
            bool c = clearLine(a, b);
            if (sight.size() < 64) sight.push_back({ a, b, c, 0.0f });   // for the debug overlay
            return c;
        }, hits, [this](const Human& a, const Human& b) {
            // NPCs only hit what they're hostile to, and not one lying
            // down; players hit anyone
            if (!a.isPlayer() && b.ragdoll.controlsLocked()) return false;
            return a.isPlayer() || hostile(static_cast<const Npc&>(a), b);
        }, [this](const Human& h, hitshape::Posed& out) { return poses.posed(h.uuid, out); },
        [this](const Human& a, const Human& b, hitshape::Posed& out) {
            // a remote player's swing meets bodies where they were on
            // its screen (its view delay: set by the server host)
            auto it = viewDelay.find(a.uuid);
            return it != viewDelay.end() && it->second > 0 && poses.posedAgo(b.uuid, it->second, out);
        }, [this, dt](Human& a, Human& b, const combat::Contact* c) {
            // parries judged at the defender's time: a hit on a player on a
            // server (its view delay set) whose guard isn't up waits as long
            // as that player is behind, in case it was raised in time on
            // their screen (the guard's input is on its way)
            auto it = viewDelay.find(b.uuid);
            if (it == viewDelay.end() || it->second <= 0 || b.guarding || a.attack.kind == AttackKind::AirHeavy) return false;
            PendingHit p;
            p.attacker = a.uuid; p.target = b.uuid; p.attack = a.attack;
            p.hasContact = c != nullptr; if (c) p.contact = *c;
            p.left = std::min((float)it->second * dt, PARRY_GRACE_MAX);
            pendingHits.push_back(p);
            return true;
        });
        landPending(dt, all, hits);
        contactDamage(all);
        serpentTick(all, dt);
        wispTick(all, dt);
        swingTick(all, dt);
        ballTick(all, dt);
        swarmTick(all, dt);
        viperTick(dt);
        prizes();
        // knocked into walls (physics marks them)
        for (Human* h : all)
            if (h->wallHit) {
                h->wallHit = false;
                SimEvent e; e.kind = SimEvent::Kind::WallHit; e.b = h->uuid; e.at = h->bodyPoint(0.5f);
                events.push_back(e);
            }
        combat::separate(all, [&](glm::vec3 pos) {
            return physics->capsuleIsClear(pos, Human::RADIUS, Human::STAND_HEIGHT);
        });
        for (const auto& h : hits) {
            if (h.perfectDodge) {
                // dodged at the last moment: the attacker and its friends
                // close by slow down (the dodger's moment to strike)
                Human* att = find(h.attacker);
                if (att) {
                    for (Human* o : all)
                        if (o == att || (!o->isPlayer() && o->uuid != h.target &&
                            glm::length(o->position - att->position) < combat::PERFECT_RADIUS && static_cast<Npc*>(o)->target == h.target))
                            o->slowed = combat::PERFECT_SLOW;
                }
                SimEvent e; e.kind = SimEvent::Kind::PerfectDodge; e.a = h.attacker; e.b = h.target; e.at = h.point;
                events.push_back(e);
                if (Human* d = find(h.target); d && d->isPlayer()) d->gainFocus(combat::FOCUS_PERFECT);   // (focus: game/Combat.h)
                continue;
            }
            // focus: a player's hits that land build it (a light most; a heavy that spent none a little)
            if (!h.blocked && !h.parried && h.damage > 0.0f)
                if (Human* att = find(h.attacker); att && att->isPlayer()) {
                    if (h.kind == AttackKind::Light || h.kind == AttackKind::AirLight) att->gainFocus(combat::FOCUS_PER_LIGHT);
                    else if ((h.kind == AttackKind::Heavy || h.kind == AttackKind::AirHeavy) && h.focus == 0) att->gainFocus(combat::FOCUS_PER_HEAVY);
                }
            hitConsequences(h.attacker, h.target, h.point);
            // a burning weapon (items.toml burn: the Flaming Fist) sets what it hits alight
            if (h.damage > 0.0f && !h.blocked && !h.parried && !h.killed)
                if (Human* att = find(h.attacker); att && att->weaponBurn > 0.0f)
                    if (Human* tgt = find(h.target)) SpellSystem::giveStatus(*tgt, spell::Status::Burn, att->weaponBurnTime, att->weaponBurn, h.attacker);
            fights.hit(h.attacker, h.target, h.damage);
            if (h.killed) fights.killed(h.attacker, h.target, xpFor(h.target));
            SimEvent e;
            e.kind = SimEvent::Kind::Hit;
            e.a = h.attacker; e.b = h.target;
            e.attack = h.kind; e.amount = h.damage;
            e.blocked = h.blocked; e.guardBroken = h.guardBroken;
            e.parried = h.parried; e.riposte = h.riposte;
            e.poiseBroken = h.poiseBroken; e.knockedDown = h.knockedDown;
            e.at = h.point;
            e.react = h.react; e.hitstun = h.hitstun; e.dir = h.dir; e.bone = h.bone; e.crit = h.crit;
            e.combo = h.combo; e.charge = h.charge; e.window = h.window;
            events.push_back(e);
            if (h.killed) {
                SimEvent k; k.kind = SimEvent::Kind::Killed; k.a = h.attacker; k.b = h.target;
                events.push_back(k);
            }
        }

        // falling logs hit bodies; dropped wood is picked up
        if (wood) wood->tick(dt, [&](int x, int y, int z) { return physics->worldSolidAt(x, y, z); }, all);
        if (ground) {
            std::vector<Player*> pickers;
            for (auto& p : playerList) if (p->rules().hasBody) pickers.push_back(p.get());
            ground->tick(dt, [&](int x, int y, int z) { return physics->worldSolidAt(x, y, z) || (wood && wood->solidAt(x, y, z)); }, pickers);
            for (const auto& pk : ground->takePickups()) {
                SimEvent e; e.kind = SimEvent::Kind::Pickup; e.b = pk.player; e.item = pk.item; e.count = pk.count;
                events.push_back(e);
            }
        }

        // footsteps: walking is heard close by, sprinting farther,
        // sneaking (crouched) not at all
        stepClock += dt;
        if (stepClock >= STEP_EVERY) {
            stepClock = 0.0f;
            for (auto& p : playerList) {
                if (!p->rules().hasBody || p->dead() || !p->grounded || p->crouching) continue;
                float speed = glm::length(glm::vec2(p->velocity.x, p->velocity.z));
                if (speed < 3.0f) continue;
                Noise z; z.kind = Noise::Kind::Step; z.at = p->position; z.source = p->uuid;
                z.range = p->sprinting ? STEP_RUN : STEP_WALK;
                noises.push_back(z);
            }
        }

        // breadcrumbs, and fights that opened, merged or ended
        for (auto& p : playerList) if (p->rules().hasBody && !p->dead()) fights.dropCrumbs(p->uuid, p->position, clock);
        for (uint32_t id : fights.takeOpened()) { SimEvent e; e.kind = SimEvent::Kind::EncounterStarted; e.encounter = id; events.push_back(e); }
        for (auto& [into, from] : fights.takeMerged()) {
            SimEvent e; e.kind = SimEvent::Kind::EncounterMerged; e.encounter = into; e.a = from; events.push_back(e);
        }
        for (uint32_t id : fights.update([this](EntityId p) { Player* pl = findPlayer(p); return !pl || pl->dead(); })) {
            SimEvent e; e.kind = SimEvent::Kind::EncounterEnded; e.encounter = id; events.push_back(e);
        }

        // after the tick: Test Play can't be hurt, falling out of
        // the world, death and respawn
        for (auto& pp : playerList) {
            Player& p = *pp;
            if (!p.rules().hasBody) continue;
            p.sinceHurt += dt;
            if (!p.rules().tracksHealth) p.health = p.maxHealth;
            if (p.fellOutOfWorld) {
                // the sky world's void kills (you come back at your spawn
                // point with what you had); anywhere else you're set
                // back on the ground
                if (voidKills) {
                    if (!p.dead()) p.health = 0.0f;
                    p.deadFor = respawn::REVIVE_WINDOW;   // (no body to heal down there: straight to the menu)
                    p.fellOutOfWorld = false;
                } else rescue(p);
            }
            // dead: nothing's lost; a heal can bring them back for a while,
            // then they lie there till they pick a respawn (game/Respawn.h)
            if (p.dead()) p.deadFor += dt;
            else if (p.deadFor > 0.0f) {          // healed while down: back up where they lay
                p.deadFor = 0.0f;
                p.ragdoll.stayDown = false;       // (the ragdoll gets up as from a knockdown)
                p.sinceHurt = 0.0f;
                SimEvent e; e.kind = SimEvent::Kind::Revived; e.b = p.uuid; e.at = p.position;
                events.push_back(e);
            }
        }
    }

auto Simulation::roamers() const -> std::vector<Roaming::Who> {
        std::vector<Roaming::Who> out;
        for (auto& p : playerList) {
            if (!p->rules().hasBody) continue;
            glm::vec3 h(p->velocity.x, 0.0f, p->velocity.z);
            if (glm::length(h) < 0.5f) h = p->facing;
            out.push_back({ p->uuid, p->position, h });
        }
        return out;
    }

auto Simulation::landPending(float dt, const std::vector<Human*>& all, std::vector<combat::HitEvent>& out) -> void {
        if (pendingHits.empty()) return;
        auto find = [&](EntityId id) -> Human* { for (Human* h : all) if (h && h->uuid == id) return h; return nullptr; };
        for (size_t i = 0; i < pendingHits.size();) {
            PendingHit& p = pendingHits[i];
            p.left -= dt;
            Human* a = find(p.attacker);
            Human* b = find(p.target);
            if (!a || !b || b->dead()) { pendingHits.erase(pendingHits.begin() + (long)i); continue; }
            if (!b->guarding && p.left > 0.0f) { i++; continue; }
            // the swing as it was when it met them; a parry ends the one it's in now
            AttackState now = a->attack;
            a->attack = p.attack;
            out.push_back(combat::land(*a, *b, p.hasContact ? &p.contact : nullptr));
            if (!out.back().parried) a->attack = now;
            pendingHits.erase(pendingHits.begin() + (long)i);
        }
    }

auto Simulation::handsOf(const Human& h, std::string& held, bool& combat, bool forHits) -> void {
        held.clear();
        if (h.isPlayer()) {
            const Player& p = static_cast<const Player&>(h);
            const ItemDef* w = p.wielded();
            combat = p.combatStance || w;
            held = p.combatStance ? (w ? w->heldModel : std::string()) : p.activeInventory().heldDef().heldModel;
            // casting: the spellbook it comes from is in hand
            if (h.attack.active() && h.attack.kind == AttackKind::Cast && h.attack.item)
                if (const ItemDef& b = gItems.get(h.attack.item); !b.heldModel.empty()) held = b.heldModel;
        } else {
            const Npc& n = static_cast<const Npc&>(h);
            uint16_t id = gItems.find(n.weaponItem);
            held = id ? gItems.get(id).heldModel : std::string();
            combat = true;
        }
        // a model that's only drawn (items.toml hits = "reach"): no blade for the hits
        if (!forHits) return;
        const ItemDef* w = nullptr;
        if (h.isPlayer()) w = static_cast<const Player&>(h).wielded();
        else if (uint16_t id = gItems.find(static_cast<const Npc&>(h).weaponItem)) w = &gItems.get(id);
        if (w && w->reachHits && w->heldModel == held) held.clear();
    }

auto Simulation::offHandOf(const Human& h) -> std::string {
        uint16_t id = 0;
        if (h.isPlayer()) {
            const Player& p = static_cast<const Player&>(h);
            if (p.combatStance) id = p.offhandInCombat();
            else {
                const ItemStack& s = p.activeInventory().offhandItem();
                if (!s.empty()) id = s.itemID;
            }
        } else {
            const Npc& n = static_cast<const Npc&>(h);
            if (n.puppet) return n.offModel;
            id = gItems.find(n.offhandItem);
        }
        return id ? gItems.get(id).heldModel : std::string();
    }

auto Simulation::bodyAt(glm::vec3 p, EntityId except) -> EntityId {
        for (Human* h : bodies()) {
            if (h->uuid == except || h->dead() || untouchable(*h)) continue;
            hitshape::Posed ph;
            if (poses.posed(h->uuid, ph)) {
                for (int i = 0; i < BONE_COUNT; i++)
                    if (ph.body->has[i] && hitshape::contains(ph.body->world(i, *ph.now), p, 0.15f)) return h->uuid;
                continue;
            }
            if (p.y < h->position.y || p.y > h->position.y + h->height) continue;
            glm::vec2 d(p.x - h->position.x, p.z - h->position.z);
            if (glm::length(d) <= Human::RADIUS + 0.4f) return h->uuid;
        }
        return 0;
    }

auto Simulation::toolHit(EntityId attacker, EntityId target, float damage, float poiseDmg,
                 glm::vec3 point, glm::vec3 dir, bool knockdown, AttackKind kind) -> void {
        Human* b = find(target);
        if (!b || b->dead() || untouchable(*b)) return;
        hitConsequences(attacker, target, point);
        fights.hit(attacker, target, damage);
        combat::HitEvent ev;
        ev.attacker = attacker; ev.target = target; ev.point = point;
        { const float share = combat::chainShare(*b, point, ev); damage *= share; poiseDmg *= share; }
        damage = b->takeDamage(damage);
        b->sinceHurt = 0.0f;
        b->lastHitBy = attacker;
        float knock = combat::poiseHit(*b, poiseDmg, 18.0f, knockdown, ev);
        if (b->dead()) { ev.killed = true; b->attack = AttackState(); b->ragdoll.stayDown = true; fights.killed(attacker, target, xpFor(target)); }
        glm::vec3 flat(dir.x, 0.0f, dir.z);
        combat::knockBody(*b, point, glm::length(flat) > 1e-3f ? glm::normalize(flat) : glm::vec3(0, 0, 1), 0.15f, knock);
        ev.damage = damage;
        SimEvent e;
        e.kind = SimEvent::Kind::Hit; e.a = attacker; e.b = target; e.amount = damage; e.attack = kind; e.bone = ev.bone; e.crit = ev.crit; e.at = ev.crit ? point : glm::vec3(0.0f);
        e.poiseBroken = ev.poiseBroken; e.knockedDown = ev.knockedDown;
        events.push_back(e);
        if (ev.killed) { SimEvent k; k.kind = SimEvent::Kind::Killed; k.a = attacker; k.b = target; events.push_back(k); }
    }

auto Simulation::landMonster(const std::string& npc, glm::vec3 bobber, Human& by) -> Npc* {
        const glm::vec3 from = bobber + glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 to = by.position - from; to.y = 0.0f;
        const glm::vec3 dir = glm::length(to) > 1e-3f ? glm::normalize(to) : glm::vec3(0, 0, 1);
        Npc* m = npcList.spawn(npc, from, dir);
        if (!m) return nullptr;
        if (m->serpent) {
            m->position = m->prevPosition = bobber;                  // (just there: not set down on the ground)
            m->serpent->hooked = true;
            m->target = by.uuid;
        } else m->velocity = dir * std::min(40.0f, glm::length(to) * 1.1f) + glm::vec3(0.0f, 45.0f, 0.0f);   // (a leap out at you)
        return m;
    }

auto Simulation::serpentTick(const std::vector<Human*>& all, float dt) -> void {
        auto groundOf = [this] { return [this](glm::vec3 p) {
                // the top of what's solid under a point, or that it's in up to 24 over it (a wall, a trunk: that high)
                const int x = (int)std::floor(p.x), z = (int)std::floor(p.z); int y = (int)std::floor(p.y) + 12;
                if (!physics->columnLoaded(x, z)) return p.y - 12.0f;          // (not here to say)
                if (physics->worldSolidAt(x, y, z)) { for (int k = 1; k <= 24; k++) if (!physics->worldSolidAt(x, y + k, z)) return (float)(y + k); return (float)(y + 25); }
                for (int k = 1; k < 100; k++) if (physics->worldSolidAt(x, y - k, z)) return (float)(y - k + 1);
                return p.y - 90.0f;
        }; };
        for (auto& np : npcList.all()) {
            Npc& n = *np;
            if (!n.chain || !n.serpent || n.puppet) continue;
            ChainBody& c = *n.chain; Serpent& s = *n.serpent;
            if (n.tier == (uint8_t)NpcManager::Tier::Frozen) {               // (everyone's far off: it's lost them, and it's home when they're back)
                if (s.hunting) { s.hunting = s.sees = false; n.target = 0; leaveFight(n, "lost"); }
                if (s.found && s.ashore && !n.dead()) { s.goHome(c); n.position = n.prevPosition = c.at[0] - glm::vec3(0, 6, 0); }
                continue;
            }
            if (!s.found) {
                if (!s.findWater(*physics, n.position)) continue;            // (no water, or not here yet: it waits)
                n.home = s.middle; s.roams = c.def.calm;
                if (s.roams) std::cout << n.name << ": its water's " << (int)s.reach << " across at the least, " << (int)s.broad << " or so, from " << (int)s.middle.x << " " << (int)s.middle.z << "\n";
                glm::vec3 in = s.inWater(glm::vec3(n.position.x, s.middle.y - 8.0f, n.position.z), 12.0f);
                glm::vec3 out = s.middle - in; out.y = 0.0f;                 // (its body the way the water goes on, not up the shore)
                c.lay(in, glm::length(out) > 40.0f ? -glm::normalize(out) : n.facing);
            }
            if (s.hooked) {                                                  // (off a line: up from under the bobber, at whoever's holding it)
                s.hooked = false;
                if (const Human* by = find(n.target)) { s.ground = groundOf(); s.emerge(c, n.position, by->position); joinFight(n, by->uuid); }
            }
            // whom it's after. Anyone it can see near its head (whoever hurt it, further off); and then the same one wherever
            // they go, its lake however far behind, as long as it can see them (Eddie, 2026-12-21: "endless from its
            // spawnpoint, but you can lead it away and get out of range of aggro and hide")
            const float up = std::max(c.at[0].y + 10.0f, s.ashore ? c.at[0].y + 22.0f : s.middle.y + 24.0f);      // (it can rear up to look)
            auto sees = [&](const Human& b, float range) {
                return glm::length(b.position - c.at[0]) < range && clearLine(glm::vec3(c.at[0].x, up, c.at[0].z), b.bodyPoint(0.8f));
            };
            auto fair = [&](const Human* b) {
                return b && b != &n && !b->dead() && !b->chain && !friendly(n, *b) && !(b->isPlayer() && !static_cast<const Player*>(b)->rules().hasBody);
            };
            Human* prey = n.target ? find(n.target) : nullptr;
            if (!fair(prey)) prey = nullptr;
            if (clock >= n.serpentLook || !prey) {
                n.serpentLook = clock + 0.2f;
                s.sees = prey && sees(*prey, c.def.keep);
                if (!s.sees) {                                               // (someone else, or its first)
                    Human* other = nullptr; float best = 1e9f;
                    for (Human* b : all) {
                        if (!fair(b)) continue;
                        const bool hurtIt = b->uuid == n.lastHitBy && n.sinceHurt < 3.0f;
                        if (c.def.calm && !hurtIt) continue;             // (it means nobody harm: only whoever hurts it)
                        const float d = glm::length(b->position - c.at[0]) * (hurtIt ? 0.4f : 1.0f);
                        if (d < best && sees(*b, hurtIt ? c.def.keep : c.def.sight)) { best = d; other = b; }
                    }
                    if (other) { prey = other; s.sees = true; }
                }
            }
            if (prey && s.sees) {
                if (!s.hunting || n.target != prey->uuid) joinFight(n, prey->uuid);
                n.target = prey->uuid; s.hunting = true; s.unseen = 0.0f; s.prey = prey->position;
                sawTarget(n, prey->uuid);
            } else if (s.hunting && ((s.unseen += dt) > c.def.forget || !prey || n.dead())) {
                s.hunting = s.sees = false; s.unseen = 0.0f; n.target = 0;   // it's lost them: the fight's over, and home
                leaveFight(n, "lost");
            }
            // home the short way, if there's no one to see it go (or it can't find the way)
            if (!s.hunting && s.homeward && s.homeFor() > 45.0f) {
                bool seen = false;
                for (const auto& p : playerList) seen = seen || glm::length(p->position - c.at[0]) < 200.0f;
                if (!seen || s.homeFor() > 120.0f) s.goHome(c);
            }
            // a calm one, at peace: whoever's nearest its water is worth a look, and what they did to it heals
            if (c.def.calm && !n.dead()) {
                if (clock >= n.companyLook) {
                    n.companyLook = clock + 0.3f; s.company = false; float best = c.def.sight;
                    if (!s.hunting) for (const auto& p : playerList) if (fair(p.get())) {
                        const float d = glm::length(p->position - c.at[0]);
                        if (d < best && glm::length(glm::vec2(p->position.x - s.middle.x, p->position.z - s.middle.z)) < s.edge(glm::vec2(p->position.x - s.middle.x, p->position.z - s.middle.z)) + 60.0f && sees(*p, best)) { best = d; s.company = true; s.companyId = p->uuid; }
                    }
                }
                if (const Human* f = s.company ? find(s.companyId) : nullptr) s.friendAt = f->position; else s.company = false;
                if (!s.hunting && n.sinceHurt > 6.0f) n.health = std::min(n.maxHealth, n.health + n.maxHealth * dt / 45.0f);
            }
            s.angry = n.health < n.maxHealth * 0.5f;
            if (n.dead()) { if (s.move != Serpent::Move::Dead) s.go(Serpent::Move::Dead); }
            else if (n.hitstun > 0.0f && s.move != Serpent::Move::Reel && s.move != Serpent::Move::Breach && s.move != Serpent::Move::Launch) s.go(Serpent::Move::Reel);
            n.hitstun = 0.0f; n.pendingShove = glm::vec3(0.0f); n.pendingLift = 0.0f; n.hitStop = 0.0f;
            s.ground = groundOf();
            s.tick(c, dt, [&] { return n.randRange(0.0f, 1.0f); });
            for (const Serpent::Cast& w : s.casts) {                         // what it does with the water
                if (n.dead()) break;
                if (w.what == Serpent::Cast::Jet) { if (const spell::Def* d = gSpells.find(c.def.jet)) spells().castAt(*d, n.uuid, w.at, w.dir, 1.0f, 0); }
                else if (const std::string& g = w.what == Serpent::Cast::Wave ? c.def.wave : c.def.whirl; !g.empty()) leaveGround(g, n.uuid, w.at, w.dir, 1.0f, w.delay);
            }
            s.casts.clear();
            combat::regainPoise(n, dt);
            n.stateName = n.dead() ? "dead" : !s.hunting ? "idle" : s.sees ? "combat" : "search";
            const glm::vec3 was = n.position;
            n.position = c.at[0] - glm::vec3(0, 6, 0);
            n.velocity = (n.position - was) / std::max(dt, 1e-4f);
            if (glm::length(glm::vec2(c.look.x, c.look.z)) > 0.2f) n.facing = glm::normalize(glm::vec3(c.look.x, 0, c.look.z));
            n.grounded = false;
            // what it touches: its mouth in a strike, its moving body as it swims at you or comes down on you
            if (n.dead() || (!s.biting && !s.slamming)) continue;
            if (s.blow != n.serpentBlow) { n.serpentBlow = s.blow; n.serpentHit.clear(); }
            for (Human* b : all) {
                if (b == &n || b->dead() || b->chain || friendly(n, *b) || b->flying) continue;
                if (b->isPlayer() && !static_cast<Player*>(b)->rules().hasBody) continue;
                if (std::find(n.serpentHit.begin(), n.serpentHit.end(), b->uuid) != n.serpentHit.end()) continue;
                const hitshape::OBB body = combat::standingBox(*b);
                int with = -1;
                if (s.biting) { hitshape::OBB m = c.box(0); m.h += glm::vec3(2.0f); if (hitshape::overlap(m, body)) with = 0; }
                if (with < 0 && s.slamming && clock >= n.contactReadyAt)
                    for (int i = 1; i < (s.move == Serpent::Move::Sweep ? (int)c.at.size() : (int)c.at.size() * 4 / 5) && with < 0; i++)
                        if (glm::length(c.at[(size_t)i] - c.was[(size_t)i]) > 14.0f * dt && hitshape::overlap(c.box(i), body)) with = i;
                if (with < 0 || combat::invulnerable(*b)) continue;
                if (with == 0) n.serpentHit.push_back(b->uuid); else n.contactReadyAt = clock + 1.4f;
                glm::vec3 dir = b->position - c.at[(size_t)with]; dir.y = 0;
                dir = with == 0 ? glm::normalize(glm::vec3(c.look.x, 0, c.look.z) + glm::vec3(1e-4f)) : glm::length(dir) > 1e-3f ? glm::normalize(dir) : n.facing;
                const glm::vec3 point = hitshape::closest(c.box(with), b->bodyPoint(0.6f));
                const glm::vec2 face(b->facing.x, b->facing.z);
                if (b->guarding && glm::length(face) > 1e-3f && glm::dot(glm::normalize(face), -glm::vec2(dir.x, dir.z)) > 0.3f) {
                    b->stamina = std::max(0.0f, b->stamina - 35.0f);
                    SimEvent e; e.kind = SimEvent::Kind::Hit; e.a = n.uuid; e.b = b->uuid; e.blocked = true; e.at = point;
                    events.push_back(e);
                    continue;
                }
                toolHit(n.uuid, b->uuid, with == 0 ? c.def.bite : c.def.slam, with == 0 ? 60.0f : 35.0f, point, dir, with == 0);
                if (!b->dead()) b->hit(point, (dir + glm::vec3(0, 0.4f, 0)) * (with == 0 ? 26.0f : 18.0f) * b->mass);
            }
        }
    }

// The land snakes: their lines laid after their bodies (npc/Viper.h). Nothing here decides anything
auto Simulation::viperTick(float dt) -> void {
        for (auto& np : npcList.all()) {
            Npc& n = *np;
            if (n.viper && n.chain && !n.chain->clump && !n.puppet && n.tier != (uint8_t)NpcManager::Tier::Frozen) layViper(n, dt);
        }
    }

// A swing of a blade gets through only so many of a crowd of snakes: the nearest to it are the ones it can meet (ChainBody::shut)
auto Simulation::cutsOnly(const std::vector<Human*>& all, const std::vector<Npc*>& in, int light, int heavy) -> void {
        for (Npc* n : in) n->chain->shut = false;
        bool cut = false;
        for (Human* b : all) {
            if (b->dead() || (b->chain && b->chain->def.land)) continue;
            using K = AttackKind;
            const bool melee = b->attack.active() && (b->attack.kind == K::Light || b->attack.kind == K::Heavy || b->attack.kind == K::AirLight || b->attack.kind == K::AirHeavy);
            if (!melee) { ballCuts.erase(b->uuid); continue; }
            const glm::vec3 hand = b->bodyPoint(0.6f) + b->facing * 5.0f;
            std::vector<std::pair<float, Npc*>> by;
            for (Npc* n : in) { float d = 1e9f; for (int j = 0; j < (int)n->chain->at.size(); j += 2) d = std::min(d, glm::length(n->chain->at[(size_t)j] - hand)); if (d < 40.0f) by.push_back({ d, n }); }
            if (by.empty()) continue;
            BallCut& c = ballCuts[b->uuid];
            if (b->attack.t < c.t) c.killed = 0;                    // (the next of its combo)
            c.t = b->attack.t;
            if (!cut) { cut = true; for (Npc* n : in) n->chain->shut = true; }
            const int left = (b->attack.kind == K::Light || b->attack.kind == K::AirLight ? light : heavy) - c.killed;
            std::sort(by.begin(), by.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
            for (int k = 0; k < left && k < (int)by.size(); k++) by[(size_t)k].second->chain->shut = false;
        }
    }

auto Simulation::ballFling(Npc& n, glm::vec3 vel) -> void {
        n.chain->clump = n.chain->solid = false; n.looseFor = 0.0f; n.grip = 0.0f; n.chain->shut = true;
        n.position = n.prevPosition = n.chain->at[2] - glm::vec3(0.0f, 1.0f, 0.0f);
        n.velocity = vel; n.grounded = false; n.pendingShove = glm::vec3(0.0f); n.pendingLift = 0.0f; n.hitstun = 0.0f; n.hits.clear();
        n.intent = HumanIntent();
        n.viper->adopt();
    }

auto Simulation::ballPose(ViperBall& s, std::vector<Npc*>& in, float dt) -> void {
        // the ground under it: how high, and how it leans
        auto at = [&](float x, float z) {
            const int X = (int)std::floor(x), Z = (int)std::floor(z), y = (int)std::floor(s.foot.y) + 6;
            for (int k = 0; physics && k < 20; k++) if (physics->worldSolidAt(X, y - k, Z)) return (float)(y - k + 1);
            return s.foot.y;
        };
        const float d = s.radius * 0.7f;
        const float h[4] = { at(s.foot.x + d, s.foot.z), at(s.foot.x - d, s.foot.z), at(s.foot.x, s.foot.z + d), at(s.foot.x, s.foot.z - d) };
        const glm::vec3 lean = glm::normalize(glm::vec3((h[1] - h[0]) / (2 * d), 1.0f, (h[3] - h[2]) / (2 * d)));
        const float k = std::min(1.0f, dt * 8.0f), f = std::max(at(s.foot.x, s.foot.z), 0.25f * (h[0] + h[1] + h[2] + h[3]));
        s.slope = glm::normalize(glm::mix(s.slope, lean, k)); s.floor = s.time <= 0.0f ? f : s.floor + (f - s.floor) * k;
        s.count = (int)in.size(); s.peak = std::max(s.peak, s.count);
        s.tick(dt);
        for (Npc* n : in) { n->grip = std::min(1.0f, n->grip + dt / 0.9f); s.lay(*n->chain, n->uuid, n->grip, dt); }
    }

auto Simulation::ballTick(const std::vector<Human*>& all, float dt) -> void {
        std::vector<Npc*> kin;
        for (auto& np : npcList.all()) if (np->viper && np->chain && np->chain->def.ball > 0) kin.push_back(np.get());
        if (kin.empty()) { ballList.clear(); return; }
        auto flatTo = [](glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); };
        auto seen = [](const Npc& n) { return n.stateName == "combat" || n.stateName == "alert" || (n.puppet && n.shownFight); };

        // ── A server's copies: knotted the same, by where they are ──
        if (std::any_of(kin.begin(), kin.end(), [](Npc* n) { return n->puppet; })) {
            std::vector<ViperBall> was; was.swap(ballList);
            std::vector<Npc*> left;
            for (Npc* n : kin) { n->chain->clump = false; if (!n->dead()) left.push_back(n); }
            while (left.size() >= (size_t)ViperBall::KNOT) {
                Npc* first = left.front(); glm::vec3 mid(0.0f); std::vector<Npc*> in;
                for (Npc* n : left) if (glm::length(n->position - first->position) < 20.0f) { in.push_back(n); mid += n->position; }
                if (in.size() < (size_t)ViperBall::KNOT) { left.erase(left.begin()); continue; }
                mid /= (float)in.size();
                const float R = ViperBall::sizeOf((int)in.size()) + 5.0f;
                in.erase(std::remove_if(in.begin(), in.end(), [&](Npc* n) { return glm::length(n->position - mid) > R; }), in.end());
                left.erase(std::remove_if(left.begin(), left.end(), [&](Npc* n) { return n == first || std::find(in.begin(), in.end(), n) != in.end(); }), left.end());
                if (in.size() < (size_t)ViperBall::KNOT) continue;
                ViperBall s; for (const ViperBall& o : was) if (flatTo(o.foot, mid) < 25.0f) s = o;
                const float speed = 1.0f / std::max(dt, 1e-4f); const glm::vec3 foot(mid.x, mid.y - ViperBall::sizeOf((int)in.size()) * 0.8f, mid.z);
                s.vel = s.time > 0.0f ? glm::mix(s.vel, (foot - s.foot) * speed, std::min(1.0f, dt * 5.0f)) : glm::vec3(0.0f); s.foot = foot; s.heart = in.front()->uuid;
                s.fighting = false; for (Npc* n : in) { s.fighting = s.fighting || seen(*n); n->chain->clump = true; }
                float best = 1e9f; s.prey = foot + in.front()->facing * 20.0f;
                for (const auto& p : playerList) if (const float d = flatTo(p->position, foot); d < best) { best = d; s.prey = p->position; }
                s.lash = -1.0f; for (Npc* n : in) if (n->swing >= 0 && n->type && n->swing < (int)n->type->swings.size()) { const auto& w = n->type->swings[(size_t)n->swing]; s.lash = n->swingT; s.hitAt = w.hitAt; s.length = w.length; s.rolling = w.leapAt >= 0.0f; }
                ballPose(s, in, dt); ballList.push_back(s);
            }
            for (Npc* n : kin) if (!n->chain->clump) layViper(*n, dt);
            return;
        }

        auto ballBy = [&](EntityId id) -> ViperBall* { for (ViperBall& s : ballList) if (s.heart == id) return &s; return nullptr; };
        // ── The dead: they fall out of it, and what killed them knocks others loose ──
        struct Blow { EntityId ball; glm::vec3 at, away; int loose; };
        std::vector<Blow> blows;
        for (Npc* n : kin) {
            if (!n->dead() || !n->ball) continue;
            ViperBall* s = ballBy(n->ball);
            const bool in = n->looseFor < 0.0f; const Human* by = find(n->lastHitBy);
            if (in && by) if (auto it = ballCuts.find(by->uuid); it != ballCuts.end()) it->second.killed++;
            if (s) {
                if (Npc* h = npcList.find(s->heart); h && h != n && !h->dead()) { NpcEvent e; e.kind = NpcEvent::Kind::Damaged; e.who = n->lastHitBy; if (by) e.at = by->position; h->post(e); }
                if (in) {
                    const glm::vec3 p = n->chain->at[2]; glm::vec3 away = by ? s->centre - by->position : p - s->centre; away.y = 0; away = glm::length(away) > 1e-3f ? glm::normalize(away) : glm::vec3(0, 0, 1);
                    const bool hard = by && by->attack.active() && by->attack.kind != AttackKind::Light && by->attack.kind != AttackKind::AirLight;
                    blows.push_back({ s->heart, p, away, hard ? 3 : 1 });
                    ballFling(*n, glm::normalize(p - s->centre) * 16.0f + away * 10.0f + glm::vec3(0, 8, 0));
                }
            }
            n->chain->clump = n->chain->solid = false; n->looseFor = -1.0f;
            if (n->uuid != n->ball) { n->ball = 0; }
        }
        // ── Each ball: its heart (another takes over from one that's dead), who's in it, who's on the way back ──
        for (size_t i = 0; i < ballList.size();) {
            ViperBall& s = ballList[i];
            Npc* h = npcList.find(s.heart);
            std::vector<Npc*> mine;
            for (Npc* n : kin) if (!n->dead() && n->ball == s.heart) mine.push_back(n);
            if ((int)mine.size() < ViperBall::KNOT) {              // too few to hold: each its own again
                for (Npc* n : mine) {
                    if (n->looseFor < 0.0f && n->chain->clump) ballFling(*n, (n->chain->at[2] - s.centre) * 1.5f + glm::vec3(0, 6, 0));
                    n->ball = 0; n->ballSize = 0; n->looseFor = -1.0f; n->swing = -1; n->chain->shut = false;
                    if (const Human* t = h ? find(h->target) : nullptr; t && n != h) { NpcEvent e; e.kind = NpcEvent::Kind::SawEnemy; e.who = t->uuid; e.at = t->position; n->post(e); }
                }
                if (h) { h->ball = 0; h->ballSize = 0; }
                ballList.erase(ballList.begin() + i);
                continue;
            }
            if (!h || h->dead()) {
                Npc* next = nullptr; float best = 1e9f;
                for (Npc* n : mine) if (const float d = glm::length(n->position - s.centre) + (n->looseFor >= 0.0f ? 1000.0f : 0.0f); d < best) { best = d; next = n; }
                const EntityId old = s.heart, prey = h ? h->target : 0; const glm::vec3 face = h ? h->facing : next->facing;
                for (Npc* n : mine) n->ball = next->uuid;
                if (h) { h->ball = 0; h->ballSize = 0; }
                for (Blow& b : blows) if (b.ball == old) b.ball = next->uuid;
                s.heart = next->uuid; next->looseFor = -1.0f; next->chain->clump = true;
                next->position = next->prevPosition = s.foot; next->velocity = s.vel; next->facing = face; next->grounded = true; next->home = h ? h->home : s.foot;
                next->intent = HumanIntent(); next->openedCombat = true;
                if (Human* t = find(prey)) { NpcEvent e; e.kind = NpcEvent::Kind::SawEnemy; e.who = prey; e.at = t->position; next->post(e); }
                h = next;
            }
            if (h->tier == (uint8_t)NpcManager::Tier::Frozen) { i++; continue; }
            // knocked loose: the nearest to where it was struck (never so many that nothing's left of it)
            for (const Blow& b : blows) if (b.ball == s.heart)
                for (int k = 0; k < b.loose; k++) {
                    Npc* off = nullptr; float best = 9.0f; int in = 0;
                    for (Npc* n : mine) if (n->looseFor < 0.0f) { in++; if (n != h) if (const float d = glm::length(n->chain->at[3] - b.at); d < best) { best = d; off = n; } }
                    if (!off || in <= (int)mine.size() / 2) break;
                    glm::vec3 out = glm::normalize(off->chain->at[3] - s.centre + glm::vec3(0, 0.1f, 0));
                    out -= b.away * std::min(0.0f, glm::dot(out, b.away)) * 1.2f;       // (to the sides and off behind, not back at who struck it)
                    ballFling(*off, out * h->randRange(14.0f, 24.0f) + b.away * h->randRange(6.0f, 18.0f) + glm::vec3(0, h->randRange(8.0f, 16.0f), 0));
                }
            std::vector<Npc*> in;
            for (Npc* n : mine) {
                if (n->looseFor >= 0.0f) {                          // on its way back
                    n->looseFor += dt; n->ballSize = 0; n->chain->shut = n->looseFor < 0.35f;      // (the swing that knocked it out doesn't have it too)
                    const float d = flatTo(n->position, h->position);
                    if (n->looseFor > 0.7f && n->grounded && d < s.radius + 3.5f) { n->looseFor = -1.0f; n->grip = 0.0f; }
                    else if (n->looseFor > 0.6f && (n->grounded || n->swimming)) n->walkTo(*this, h->position, 1.0f, true, 1.0f);
                    else n->intent.move = glm::vec2(0.0f);
                }
                if (n->looseFor >= 0.0f) continue;
                // pushed, not killed (a gust): out it goes, that way
                if (n != h) {
                    glm::vec3 push = n->pendingShove + glm::vec3(0, n->pendingLift, 0);
                    for (const Human::Hit& k : n->hits) push += k.impulse / std::max(n->mass, 1.0f);
                    n->hits.clear();
                    if (glm::length(glm::vec2(push.x, push.z)) > 9.0f) { const float l = glm::length(push); ballFling(*n, push * (std::min(l, 45.0f) / l) + glm::vec3(0, 10, 0)); continue; }
                }
                in.push_back(n); n->chain->clump = true; n->chain->solid = n == h;
            }
            s.foot = h->position; s.vel = h->velocity; s.fighting = seen(*h) || h->stateName == "search";
            const Human* t = h->target ? find(h->target) : nullptr;
            s.prey = t ? t->position : h->position + h->facing * 25.0f;
            s.lash = -1.0f; s.rolling = false;
            if (h->swing >= 0 && h->swing < (int)h->type->swings.size()) { const auto& w = h->type->swings[(size_t)h->swing]; if (w.hits) { s.lash = h->swingT; s.hitAt = w.hitAt; s.length = w.length; s.reach = w.reach; s.rolling = w.leapAt >= 0.0f; } }
            ballPose(s, in, dt);
            h->ballSize = (int)in.size();
            for (Npc* n : in) if (n != h) {                         // (where each is: by its neck)
                n->prevPosition = n->position; n->position = n->chain->at[4] - glm::vec3(0, 2, 0); n->velocity = s.vel; n->grounded = false; n->facing = glm::normalize(glm::vec3(n->chain->look.x, 0, n->chain->look.z) + glm::vec3(1e-4f, 0, 0));
                n->hitstun = 0.0f; n->pendingShove = glm::vec3(0.0f); n->pendingLift = 0.0f; n->hitStop = 0.0f; n->ballSize = 0; n->stateName = h->stateName;
            }
            cutsOnly(all, in, ViperBall::LIGHT_CUTS, ViperBall::HEAVY_CUTS);
            // whoever's up against it is bitten
            if (s.fighting && clock >= h->contactReadyAt)
                for (Human* b : all) {
                    if (b->dead() || b->flying || (b->chain && b->chain->def.ball) || !mayHit(*h, *b) || combat::invulnerable(*b)) continue;
                    if (b->isPlayer() && !static_cast<Player*>(b)->rules().hasBody) continue;
                    if (flatTo(b->position, s.foot) > s.radius + 1.0f || b->position.y > s.centre.y + s.radius || b->position.y + b->height < s.floor) continue;
                    h->contactReadyAt = clock + 0.9f;
                    glm::vec3 dir = b->position - s.centre; dir.y = 0; dir = glm::length(dir) > 1e-3f ? glm::normalize(dir) : h->facing;
                    toolHit(h->uuid, b->uuid, 5.0f, 8.0f, b->bodyPoint(0.4f), dir);
                    if (!b->dead()) { SpellSystem::giveStatus(*b, spell::Status::Poison, 4.0f, 1.5f, h->uuid); b->hit(b->bodyPoint(0.4f), (dir + glm::vec3(0, 0.2f, 0)) * 12.0f * b->mass); }
                    break;
                }
            i++;
        }
        // ── Two of them near each other are one ──
        for (size_t i = 0; i < ballList.size(); i++) for (size_t j = i + 1; j < ballList.size();) {
            ViperBall &a = ballList[i], &b = ballList[j];
            if (flatTo(a.foot, b.foot) > 45.0f || a.count + b.count > ViperBall::MOST) { j++; continue; }
            if (a.count < b.count) std::swap(a, b);
            for (Npc* n : kin) if (!n->dead() && n->ball == b.heart) { if (n->looseFor < 0.0f && n->chain->clump) ballFling(*n, glm::vec3(0, 6, 0)); n->ball = a.heart; n->ballSize = 0; n->swing = -1; n->looseFor = std::max(n->looseFor, 0.0f); leaveFight(*n, "joined"); }
            ballList.erase(ballList.begin() + j);
        }
        // ── On their own: to the nearest ball, or if enough of them are near each other, a new one ──
        std::vector<Npc*> alone;
        for (Npc* n : kin) if (!n->dead() && !n->ball && n->tier != (uint8_t)NpcManager::Tier::Frozen) {
            ViperBall* to = nullptr; float best = ViperBall::GATHER;
            for (ViperBall& s : ballList) if (const float d = flatTo(n->position, s.foot); d < best && s.count < ViperBall::MOST) { best = d; to = &s; }
            if (!to) { alone.push_back(n); continue; }
            n->ball = to->heart; n->looseFor = 0.0f; n->swing = -1; leaveFight(*n, "joined");
        }
        if (alone.size() >= (size_t)ViperBall::KNOT) {
            // round the one with the most of them near it
            Npc* mid = nullptr; size_t most = 0; float close = 1e9f;
            for (Npc* n : alone) { size_t k = 0; float sum = 0; for (Npc* o : alone) if (const float d = flatTo(n->position, o->position); d < ViperBall::GATHER * 0.6f) { k++; sum += d; } if (k > most || (k == most && sum < close)) { most = k; close = sum; mid = n; } }
            if (most >= (size_t)ViperBall::KNOT) {
                ViperBall s; s.heart = mid->uuid; s.foot = mid->position; s.floor = mid->position.y; s.centre = mid->position + glm::vec3(0, 4, 0); s.radius = ViperBall::sizeOf(1);
                mid->ball = mid->uuid; mid->looseFor = -1.0f; mid->grip = 0.3f;
                for (Npc* n : alone) if (n != mid && flatTo(n->position, mid->position) < ViperBall::GATHER) { n->ball = mid->uuid; n->looseFor = 0.0f; n->swing = -1; leaveFight(*n, "joined"); }
                ballList.push_back(s);
            }
        }
    }

auto Simulation::layViper(Npc& n, float dt) -> void {
        if (n.chain->clump) return;                                  // (knotted: ballPose)
        Viper::In in;
        in.pos = n.position; in.facing = n.facing; in.vel = n.velocity; in.dead = n.dead(); in.air = n.ball && n.looseFor >= 0.0f && !n.grounded && n.looseFor < 3.0f;
        in.fighting = n.stateName == "combat" || n.stateName == "alert" || (n.puppet && n.shownFight);
        const Human* t = n.target ? find(n.target) : nullptr;
        if (n.puppet && in.fighting)                                 // (a server's: whoever's nearest in front of it will do)
            for (const auto& p : playerList) if (!t || glm::length(p->position - n.position) < glm::length(t->position - n.position)) t = p.get();
        in.at = t ? t->bodyPoint(0.35f) : n.position + n.facing * 12.0f + glm::vec3(0, 4, 0);
        if (n.type && n.swing >= 0 && n.swing < (int)n.type->swings.size()) {
            const NpcType::Swing& s = n.type->swings[(size_t)n.swing];
            if (s.hits) { in.strike = n.swingT; in.hitAt = s.hitAt; in.length = s.length; in.reach = s.reach; in.springs = s.leapAt >= 0.0f; }
        }
        auto* vp = dynamic_cast<VoxelPhysics*>(physics);
        in.ground = [this, vp](glm::vec3 p) {
            // (the ground as it's drawn, where there's a game to draw it; else the voxels')
            float h = 0.0f; glm::vec3 up;
            if (vp && vp->drawnGround && vp->drawnGround(p.x, p.y - 1.0f, p.z, h, up) && std::fabs(h - p.y) < 8.0f) return h;
            const int x = (int)std::floor(p.x), z = (int)std::floor(p.z); const int y = (int)std::floor(p.y) + 2;
            if (physics) for (int k = 0; k < 14; k++) if (physics->worldSolidAt(x, y - k, z)) return (float)(y - k + 1);
            return p.y - 6.0f;
        };
        n.viper->tick(*n.chain, in, dt);
    }

auto Simulation::contactDamage(const std::vector<Human*>& all) -> void {
        for (auto& np : npcList.all()) {
            Npc& n = *np;
            if (!n.type || n.type->contactDamage <= 0.0f || n.dead() || n.puppet) continue;
            if (n.tier != (uint8_t)NpcManager::Tier::Full) continue;
            if (clock < n.contactReadyAt) continue;
            for (Human* b : all) {
                if (b == &n || b->dead() || friendly(n, *b) || b->flying) continue;
                if (b->isPlayer() && !static_cast<Player*>(b)->rules().hasBody) continue;
                if (!b->isPlayer() && static_cast<Npc*>(b)->type == n.type) continue;   // its own kind
                glm::vec2 off(b->position.x - n.position.x, b->position.z - n.position.z);
                float d = glm::length(off);
                if (d > n.hitRadius + Human::RADIUS + CONTACT_REACH) continue;
                if (b->position.y > n.position.y + n.height + 0.5f || b->position.y + b->height < n.position.y - 0.5f) continue;
                glm::vec3 dir = d > 1e-3f ? glm::vec3(off.x / d, 0.0f, off.y / d) : n.facing;
                glm::vec3 point = n.position + glm::vec3(0.0f, n.height * 0.5f, 0.0f) + dir * n.hitRadius;
                n.contactReadyAt = clock + n.type->contactEvery;
                n.velocity = glm::vec3(-dir.x * CONTACT_BOUNCE, CONTACT_BOUNCE * 0.6f, -dir.z * CONTACT_BOUNCE);
                n.grounded = false;
                n.hop.lunging = false;
                // a guard raised toward it
                glm::vec2 face(b->facing.x, b->facing.z);
                if (b->guarding && glm::length(face) > 1e-3f && glm::dot(glm::normalize(face), -off / std::max(d, 1e-3f)) > 0.3f) {
                    b->stamina = std::max(0.0f, b->stamina - CONTACT_BLOCK_STAMINA);
                    SimEvent e; e.kind = SimEvent::Kind::Hit; e.a = n.uuid; e.b = b->uuid; e.blocked = true;
                    events.push_back(e);
                    break;
                }
                contactHits++;
                toolHit(n.uuid, b->uuid, n.type->contactDamage, n.type->contactPoise, point, dir);
                if (n.type->contactKnock > 0.0f && !b->dead())
                    b->hit(point, (dir + glm::vec3(0.0f, 0.35f, 0.0f)) * n.type->contactKnock * b->mass);
                break;                                   // one at a time
            }
        }
    }

auto Simulation::swingTick(const std::vector<Human*>& all, float dt) -> void {
        for (auto& np : npcList.all()) {
            Npc& n = *np;
            if (n.swing < 0) continue;
            if (n.puppet) continue;                                   // (a server's: its swing is as the server says)
            if (!n.type || n.swing >= (int)n.type->swings.size() || n.dead()) { n.swing = -1; continue; }
            const NpcType::Swing& sw = n.type->swings[n.swing];
            n.swingT += dt * sw.speed;
            if (!n.swingLeapt && sw.leapAt >= 0.0f && n.swingT >= sw.leapAt) {
                // the leap (a pounce, a dash, a hop back): along the way it faces
                n.swingLeapt = true;
                glm::vec2 face(n.facing.x, n.facing.z);
                const Human* tgt = nullptr;
                for (Human* b : all) if (b->uuid == n.target && !b->dead()) { tgt = b; break; }
                if (tgt) {
                    glm::vec2 off(tgt->position.x - n.position.x, tgt->position.z - n.position.z);
                    if (glm::length(off) > 1e-3f) face = off;     // (turned to it as it springs)
                }
                face = glm::length(face) > 1e-3f ? glm::normalize(face) : glm::vec2(1, 0);
                n.facing = glm::vec3(face.x, 0.0f, face.y);
                float speed = sw.leapSpeed;
                if (sw.leapAim && tgt && speed > 0.0f) {
                    // no further than lands it a bite short of the target
                    float dist = glm::length(glm::vec2(tgt->position.x - n.position.x, tgt->position.z - n.position.z));
                    float flight = sw.leapLift > 0.0f ? 2.0f * sw.leapLift / Human::GRAVITY : 0.35f;
                    if (sw.leapSlam > 0.0f)            // (up as any leap, down at once)
                        flight = sw.leapLift / Human::GRAVITY + sw.leapLift * sw.leapLift / (2.0f * Human::GRAVITY * sw.leapSlam);
                    speed = std::clamp((dist - sw.reach * 0.5f) / std::max(flight, 0.1f), 0.0f, speed);
                }
                n.pendingShove = glm::vec3(face.x, 0.0f, face.y) * speed;
                n.pendingLift = sw.leapLift;
                n.pendingSlide = 0.3f;
                if (n.pendingLift > 0.0f) n.grounded = false;
            }
            // in the air: driven down from the top of it; a blow as it lands waits for the ground
            else if (n.swingLeapt && sw.leapLift > 0.0f && !n.swingLanded && n.pendingLift == 0.0f) {
                if (sw.leapSlam > 0.0f && !n.swingSlammed && !n.grounded && n.velocity.y <= 0.0f) { n.velocity.y = -sw.leapSlam; n.swingSlammed = true; }
                if (n.grounded) { n.swingLanded = true; if (sw.land) n.swingT = std::max(n.swingT, sw.hitAt); }
                n.swingAir += dt;
            }
            if (sw.land && sw.leapAt >= 0.0f && !n.swingLanded && n.swingAir < 4.0f) n.swingT = std::min(n.swingT, sw.hitAt - 1e-3f);   // (never for good)
            if (!sw.hits) n.swingDone = true;                         // (a move with no blow: a hop back)
            if (!n.swingDone && n.swingT >= sw.hitAt && !sw.spell.empty()) {
                n.swingDone = true;                                   // a spell instead of a blow
                if (const spell::Def* sd = gSpells.find(sw.spell)) spellSys.castFrom(n, *sd, 1.0f);
            }
            if (!n.swingDone && n.swingT >= sw.hitAt) {
                n.swingDone = true;
                glm::vec2 face(n.facing.x, n.facing.z);
                face = glm::length(face) > 1e-3f ? glm::normalize(face) : glm::vec2(1, 0);
                if (!sw.ground.empty())                                  // what it leaves on the ground (a shockwave)
                    leaveGround(sw.ground, n.uuid, groundUnder(n.position + glm::vec3(face.x, 0.0f, face.y) * sw.groundAt + glm::vec3(0, 2, 0)),
                                glm::vec3(face.x, 0.0f, face.y));
                const float cosArc = std::cos(glm::radians(std::clamp(sw.arc, 0.0f, 180.0f)));
                if (sw.damage > 0.0f) for (Human* b : all) {
                    if (b == &n || b->dead() || friendly(n, *b) || b->flying) continue;
                    if (b->isPlayer() && !static_cast<Player*>(b)->rules().hasBody) continue;
                    if (!b->isPlayer() && static_cast<Npc*>(b)->type == n.type) continue;   // its own kind
                    glm::vec2 off(b->position.x - n.position.x, b->position.z - n.position.z);
                    float d = glm::length(off);
                    if (d > sw.reach + Human::RADIUS) continue;
                    if (b->position.y > n.position.y + n.height + 0.5f || b->position.y + b->height < n.position.y - 0.5f) continue;
                    glm::vec2 to = d > 1e-3f ? off / d : face;
                    if (d > n.hitRadius && glm::dot(to, face) < cosArc) continue;   // (right against it: hit whatever the angle)
                    glm::vec3 dir(to.x, 0.0f, to.y);
                    glm::vec3 point = b->bodyPoint(0.6f) - dir * Human::RADIUS;
                    glm::vec2 bf(b->facing.x, b->facing.z);
                    if (b->guarding && glm::length(bf) > 1e-3f && glm::dot(glm::normalize(bf), -to) > 0.3f &&
                        b->stamina > sw.poise * SWING_BLOCK_STAMINA) {
                        b->stamina -= sw.poise * SWING_BLOCK_STAMINA;
                        SimEvent e; e.kind = SimEvent::Kind::Hit; e.a = n.uuid; e.b = b->uuid; e.blocked = true; e.at = point;
                        events.push_back(e);
                        b->hit(point, (dir + glm::vec3(0.0f, 0.1f, 0.0f)) * sw.knock * 0.3f * b->mass);
                        continue;
                    }
                    if (b->guarding) b->stamina = 0.0f;                  // the guard broke
                    const float whole = n.ballSize ? 0.4f + 0.6f * std::min(1.0f, (float)n.ballSize / (float)std::max(1, n.type->chain.ball)) : 1.0f;     // (a ball of snakes: by how many are left in it)
                    toolHit(n.uuid, b->uuid, sw.damage * whole, sw.poise * whole, point, dir, sw.knockdown && whole > 0.6f, AttackKind::Heavy);
                    if (sw.status != spell::Status::None && !b->dead()) SpellSystem::giveStatus(*b, sw.status, sw.statusTime, sw.statusAmount, n.uuid);
                    if (sw.knock > 0.0f && !b->dead())
                        b->hit(point, (dir + glm::vec3(0.0f, 0.3f, 0.0f)) * sw.knock * b->mass);
                }
            }
            // on into the next, if it has one and somebody's still there for it (rolled once)
            if (!sw.next.empty() && !n.swingTriedNext && n.swingT >= sw.nextAt) {
                n.swingTriedNext = true;
                int k = -1;
                for (int i = 0; i < (int)n.type->swings.size(); i++) if (n.type->swings[i].id == sw.next) k = i;
                const Human* tgt = find(n.target);
                const float far = tgt ? glm::length(glm::vec2(tgt->position.x - n.position.x, tgt->position.z - n.position.z)) : 1e9f;
                if (k >= 0 && tgt && !tgt->dead() && !tgt->ragdoll.controlsLocked() && n.swingMay(k, clock) &&
                    far <= n.type->swings[k].maxRange() + 8.0f && n.rand01() < sw.nextChance) { n.startSwing(k, clock); continue; }
            }
            if (n.swingT >= sw.length) n.swing = -1;
        }
    }

auto Simulation::castEffects(const std::vector<Human*>& all) -> void {
        for (Human* c : all) {
            if (!c->attack.active() || c->dead()) continue;
            const AttackDef& d = c->attack.def();
            if (!d.grounds.empty()) leaveAttackGrounds(*c, d);
            // a swing that also casts (cast_spell: the Storm Warhammer's Thunder Swing throws lightning)
            if (!d.castSpell.empty() && c->attack.prevT < d.activeStart && c->attack.t >= d.activeStart)
                if (const spell::Def* sd = gSpells.find(d.castSpell)) spellSys.castFrom(*c, *sd, 1.0f);
            if (d.effect.empty() || !(c->attack.prevT < d.activeStart && c->attack.t >= d.activeStart)) continue;
            if (!d.spell.empty()) {
                // a spell (spells.toml): a charge's power comes with it
                if (const spell::Def* sd = gSpells.find(d.spell)) {
                    c->attack.power = d.chargeAt >= 0.0f ? 1.0f + (sd->chargePower - 1.0f) * c->attack.charge() : 1.0f;
                    spellSys.castFrom(*c, *sd, c->attack.power);
                }
                continue;
            }
            if (d.effect == "windburst") windburst(*c, d, all);
            else if (d.effect == "ice_spike") launch(*c, d, all);
            else if (d.effect == "arrow") shoot(*c, d, all);
            else if (d.effect == "drink") drinkUp(*c);
            else if (d.effect == "can") throwCan(*c, d, all);
        }
    }

auto Simulation::packWith(Human& c, uint16_t item) -> Inventory* {
        if (!c.isPlayer() || !item) return nullptr;
        Player& p = static_cast<Player&>(c);
        if (p.inventory.count(item) > 0) return &p.inventory;
        if (p.activeInventory().count(item) > 0) return &p.activeInventory();
        return nullptr;
    }

auto Simulation::drinkUp(Human& c) -> void {
        const uint16_t item = c.attack.item;
        Inventory* inv = packWith(c, item);
        if (!inv) return;
        uint16_t spilled = 0;
        if (drinks::gulp(c, *inv, item, &spilled) && spilled && ground)
            ground->drop(spilled, 1, c.position + glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0.0f));
        drinksDrunk++;
    }

auto Simulation::throwCan(Human& c, const AttackDef& d, const std::vector<Human*>& all) -> void {
        const uint16_t item = c.attack.item;
        Inventory* inv = packWith(c, item);
        if (!inv || !inv->take(item, 1)) return;
        launch(c, d, all);
        shots.back().drop = item;
    }

auto Simulation::launch(Human& c, const AttackDef& d, const std::vector<Human*>& all) -> void {
        glm::vec3 f = c.attack.dir;
        f.y = 0.0f;
        f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, 1);
        Projectile p;
        p.id = ++nextShot;
        p.owner = c.uuid;
        p.pos = c.position + glm::vec3(0.0f, c.height * 0.7f, 0.0f) + f * (Human::RADIUS + 1.0f);
        glm::vec3 aim = f;
        float best = std::cos(glm::radians(AIM_ASSIST_DEG));
        for (Human* b : all) {
            if (b == &c || b->dead() || !mayHit(c, *b)) continue;
            glm::vec3 to = b->position + glm::vec3(0.0f, b->height * 0.5f, 0.0f) - p.pos;
            float dist = glm::length(to);
            if (dist < 1e-3f || dist > d.effectRange) continue;
            glm::vec3 flat = glm::normalize(glm::vec3(to.x, 0.0f, to.z) + glm::vec3(1e-6f));
            float c2 = glm::dot(flat, f);
            if (c2 < best || !clearLine(p.pos, p.pos + to)) continue;
            best = c2;
            // aim at its middle, lifted for the drop on the way
            float t = dist / std::max(d.effectSpeed, 1.0f);
            aim = glm::normalize(to + glm::vec3(0.0f, 0.5f * d.effectGravity * t * t, 0.0f));
        }
        p.vel = aim * d.effectSpeed;
        p.range = d.effectRange;
        p.gravity = d.effectGravity;
        p.damage = d.effectDamage; p.poise = d.effectPoise; p.knock = d.effectKnock;
        p.place = d.effectPlace;
        p.kind = d.effect;
        shots.push_back(p);
    }

auto Simulation::shoot(Human& c, const AttackDef& d, const std::vector<Human*>& all) -> void {
        const float charge = c.attack.charge();
        glm::vec3 f = c.attack.dir; f.y = 0.0f;
        f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, 1);
        Projectile p;
        p.id = ++nextShot;
        p.owner = c.uuid;
        p.arrow = true;
        p.kind = "arrow";
        p.charge = charge;
        p.pos = c.position + glm::vec3(0.0f, c.height * 0.78f, 0.0f) + f * (Human::RADIUS + 0.8f);
        const float speed = d.effectSpeed * (ARROW_MIN_SPEED + (1.0f - ARROW_MIN_SPEED) * charge);
        const float g = d.effectGravity;
        auto lifted = [&](glm::vec3 to) {
            float t = glm::length(to) / std::max(speed, 1.0f);
            return glm::normalize(to + glm::vec3(0.0f, 0.5f * g * t * t, 0.0f));
        };
        glm::vec3 aim;
        Human* tgt = nullptr;
        if (!c.isPlayer()) {
            const Npc& n = static_cast<const Npc&>(c);
            tgt = find(n.target);
            if (tgt && tgt->dead()) tgt = nullptr;
        }
        if (tgt) {
            // lead: where it'll be when the arrow gets there (twice
            // over, the second with the better flight time)
            glm::vec3 mid = tgt->position + glm::vec3(0.0f, tgt->height * 0.55f, 0.0f);
            glm::vec3 v(tgt->velocity.x, 0.0f, tgt->velocity.z);
            glm::vec3 at = mid;
            for (int k = 0; k < 2; k++) at = mid + v * (glm::length(at - p.pos) / std::max(speed, 1.0f)) * LEAD;
            aim = lifted(at - p.pos);
            // it can't turn behind itself
            glm::vec3 fl(aim.x, 0.0f, aim.z);
            if (glm::length(fl) < 1e-3f || glm::dot(glm::normalize(fl), f) < 0.5f) aim = f;
        } else {
            float pr = glm::radians(std::clamp(c.aimPitch, -80.0f, 80.0f));
            aim = glm::normalize(f * std::cos(pr) + glm::vec3(0.0f, std::sin(pr), 0.0f));
            // a little help: toward an enemy close to that line
            float best = std::cos(glm::radians(ARROW_ASSIST_DEG));
            for (Human* b : all) {
                if (b == &c || b->dead() || !mayHit(c, *b)) continue;
                glm::vec3 to = b->position + glm::vec3(0.0f, b->height * 0.55f, 0.0f) - p.pos;
                float dist = glm::length(to);
                if (dist < 1e-3f || dist > d.effectRange) continue;
                glm::vec3 cand = lifted(to);
                float c2 = glm::dot(cand, aim);
                if (c2 < best || !clearLine(p.pos, p.pos + to)) continue;
                best = c2;
                aim = cand;
            }
        }
        p.vel = aim * speed;
        p.range = d.effectRange * (0.6f + 0.4f * charge);
        p.gravity = g;
        p.damage = std::max(c.weaponDamage, 1.0f) * d.damage * (1.0f + (d.chargeDamage - 1.0f) * charge);
        p.poise = d.poise * (1.0f + (d.chargePoise - 1.0f) * charge);
        p.knock = d.knock;
        React r = d.react != React::None ? d.react : React::Flinch;
        if (charge >= 0.99f && (r == React::Flinch || r == React::Stumble)) r = (React)((int)r + 1);
        p.react = r;
        shots.push_back(p);
        SimEvent e; e.kind = SimEvent::Kind::Shot; e.a = c.uuid; e.at = p.pos; e.dir = aim; e.charge = charge;
        events.push_back(e);
    }

auto Simulation::prizes() -> void {
        if (mirror || !ground) return;         // (a server's copy: the server leaves it)
        for (auto& np : npcList.all()) {
            Npc& n = *np;
            if (n.prizeLeft || !n.dead() || !n.type || (n.type->prize.empty() && n.type->coinsMost <= 0) || n.summoner || n.puppet) continue;
            n.prizeLeft = true;
            if (n.wisp && !n.wisp->led()) continue;                // (a wisp's echo: only the one that led you has any)
            if (n.type->coinsMost > 0) {
                const int c = std::min(n.type->coinsMost, n.type->coinsLeast + (int)(n.rand01() * (float)(n.type->coinsMost - n.type->coinsLeast + 1)));
                const uint16_t coin = gItems.find("coin");
                // (a boss's float beside its prize: a serpent's would sink)
                if (coin && c > 0) ground->drop(coin, c, groundUnder(n.position + glm::vec3(n.type->boss && !n.type->prize.empty() ? 7.0f : 0.0f, 3.0f, 0.0f)), glm::vec3(0.0f), n.type->boss ? "treasure" : "coins");
            }
            const int m = (int)n.type->prize.size();
            for (int i = 0; i < m; i++) {
                const uint16_t item = gItems.find(n.type->prize[i].item);
                if (!item) { std::cerr << "npcs.toml " << n.typeId << ": no item '" << n.type->prize[i].item << "' for its prize\n"; continue; }
                // the one where it fell; more round it
                const float a = 6.2831853f * (float)i / (float)m, r = m > 1 ? 6.0f : 0.0f;
                ground->drop(item, n.type->prize[i].count, groundUnder(n.position + glm::vec3(std::cos(a) * r, 3.0f, std::sin(a) * r)), glm::vec3(0.0f), "treasure");
            }
        }
    }

auto Simulation::groundUnder(glm::vec3 p) const -> glm::vec3 {
        if (!physics) return p;
        int x = (int)std::floor(p.x), z = (int)std::floor(p.z), y = (int)std::floor(p.y);
        if (physics->solidAt(x, y, z)) { for (int i = 0; i < 8 && physics->solidAt(x, y, z); i++) y++; return glm::vec3(p.x, (float)y, p.z); }
        for (int i = 0; i < 30; i++, y--) if (physics->solidAt(x, y - 1, z)) return glm::vec3(p.x, (float)y, p.z);
        return p;
    }

auto Simulation::leaveGround(const std::string& id, EntityId owner, glm::vec3 origin, glm::vec3 dir, float power, float delay, int pips) -> bool {
        if (mirror) return false;              // (a server's copy: its ground effects come from the server, Msg::Ground)
        return placeGround(id, owner, origin, dir, power, delay, pips);
    }

auto Simulation::placeGround(const std::string& id, EntityId owner, glm::vec3 origin, glm::vec3 dir, float power, float delay, int pips) -> bool {
        const int di = gGroundEffects.indexOf(id);
        const ground::Def* d = gGroundEffects.at(di);
        if (!d) { std::cerr << "ground effect: no '" << id << "' in ground_effects.toml\n"; return false; }
        if (!d->built) return false;
        dir.y = 0.0f;
        dir = glm::length(dir) > 1e-3f ? glm::normalize(dir) : glm::vec3(0, 0, 1);
        GroundEffect g;
        g.id = ++nextShot;
        g.def = di;
        g.owner = owner;
        g.origin = origin;
        g.dir = dir;
        g.placedAt = clock - lastStep + std::max(delay, 0.0f);   // as if left at the start of this tick: it grows this tick too
        g.power = power;
        g.pips = std::max(pips, 0);
        g.radius = d->growFrom;
        grounds.push_back(g);
        SimEvent e; e.kind = SimEvent::Kind::Quake; e.a = owner; e.at = origin; e.dir = dir; e.amount = d->growTo;
        e.ground = di; e.delay = std::max(delay, 0.0f); e.count = g.pips; e.charge = power;
        events.push_back(e);
        return true;
    }

auto Simulation::leaveAttackGrounds(Human& c, const AttackDef& d) -> void {
        for (const AttackDef::GroundLeave& g : d.grounds) {
            float at = d.groundAt(g);
            // a plunge: its clock waits in the air and jumps to SLAM_AT as it lands (prevT with it): its ground
            // effects go down then, the tick after landing at the earliest
            if (c.attack.kind == AttackKind::AirHeavy) {
                if (!c.attack.landed) continue;
                at = std::max(at, combat::SLAM_AT);
                if (!(c.attack.prevT <= at && c.attack.t > at) && !(c.attack.prevT < at && c.attack.t >= at)) continue;
            } else if (!(c.attack.prevT < at && c.attack.t >= at)) continue;
            glm::vec3 f = c.attack.dir; f.y = 0.0f;
            f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, 1);
            const float out = (g.round ? 0.0f : c.radius()) + g.offset * c.scale;
            const glm::vec3 base = c.position + f * out;
            // how many: its count, and more for each focus pip the swing spent
            const int n = g.count + g.perPip * std::max(c.attack.focus, 0);
            const float face = std::atan2(f.z, f.x), sc = c.scale;
            using P = AttackDef::GroundLeave::Pattern;
            auto put = [&](float a, float r, float delay) {       // r vox out from the spot at angle a
                glm::vec3 at = base;
                if (r > 0.0f) at = groundUnder(base + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * (r * sc) + glm::vec3(0, 2, 0));
                leaveGround(g.id, c.uuid, at, f, 1.0f, delay, c.attack.focus);
            };
            for (int k = 0; k < n; k++)
                switch (g.pattern) {
                case P::Ring:   put(face + 6.2831853f * (float)k / (float)n, g.spread, g.stagger * (float)k); break;
                case P::Line:   put(face, g.spread + g.spacing * (float)k, g.stagger * (float)k); break;
                case P::Spokes:                                    // each spoke walks out at once
                    for (int s = 0; s < g.steps; s++) put(face + 6.2831853f * (float)k / (float)n, g.spread + g.spacing * (float)s, g.stagger * (float)s);
                    break;
                case P::Spiral: {
                    const float u = n > 1 ? (float)k / (float)(n - 1) : 0.0f;
                    put(face + 9.424778f * u, std::max(g.spread * u, 0.0f), g.stagger * (float)k);
                    break;
                }
                }
        }
    }

auto Simulation::stormTransition(Npc& n,float dt) -> void {
    const auto& ty=*n.type;
    n.stormAge+=dt;
    if (n.stormAge<ty.stormWindup) return;
    const auto* eye=gGroundEffects.at(gGroundEffects.indexOf(ty.stormStrike));
    if (!eye) return;
    if (!n.stormMarker) {
        if (!leaveGround(ty.stormStrike,n.uuid,n.position,n.facing)) return;
        n.stormMarker=grounds.back().id;
    }
    float elapsed=n.stormAge-ty.stormWindup;
    if (elapsed<n.nextRain) return;
    const auto* bolt=gGroundEffects.at(gGroundEffects.indexOf(ty.stormRain));
    if (!bolt || elapsed+bolt->telegraph+dt>=eye->telegraph) return;
    n.nextRain+=ty.stormInterval;
    // Area-uniform sampling covers the whole pocket. One closer roll
    // per wave keeps the fight relevant even in a very large arena.
    glm::vec3 centre=n.arenaRadius>0?n.arenaCentre:n.home;
    float radius=n.arenaRadius>0?n.arenaRadius:120.f;
    for (int i=0;i<ty.stormCount;i++) {
        for (int attempt=0;attempt<6;attempt++) {
            float phi=n.rand01()*6.2831853f;
            glm::vec3 base=centre;
            float range=std::max(0.f,radius-bolt->radius);
            if (i==0 && attempt==0) {
                if (auto* target=find(n.target)) { base=target->position; range=36.f; }
            }
            glm::vec3 p=base+range*std::sqrt(n.rand01())*glm::vec3(std::cos(phi),0,std::sin(phi));
            if (glm::length(glm::vec2(p.x-centre.x,p.z-centre.z))+bolt->radius>radius) continue;
            if (glm::length(glm::vec2(p.x-n.position.x,p.z-n.position.z))<eye->radius+bolt->radius) continue;
            int x=int(std::floor(p.x)),z=int(std::floor(p.z));
            if (!physics || !physics->columnLoaded(x,z)) continue;
            int y=std::min(WORLD_HEIGHT-1,int(centre.y)+64);
            while (y>1 && !physics->solidAt(x,y-1,z)) --y;
            if (y<=1 || physics->solidAt(x,y,z)) continue;
            p.y=float(y);
            leaveGround(ty.stormRain,n.uuid,p,n.facing);
            break;
        }
    }
}

auto Simulation::runGroundEffects(float dt, const std::vector<Human*>& all, std::vector<combat::HitEvent>& hits) -> void {
        for (size_t i = 0; i < grounds.size();) {
            GroundEffect& w = grounds[i];
            const ground::Def* d = gGroundEffects.at(w.def);
            // short-lived: gone with its ground (and with its definition, after a reload that dropped it)
            if (!d || (physics && !physics->columnLoaded((int)std::floor(w.origin.x), (int)std::floor(w.origin.z)))) {
                grounds.erase(grounds.begin() + i);
                continue;
            }
            const float age = clock - w.placedAt;
            if (age < 0.0f) { i++; continue; }    // (a staggered one, not started yet)
            if (!d->spell.empty() || d->shape == ground::Shape::Strip || d->trigger == ground::Trigger::Every || d->trigger == ground::Trigger::Enter) {
                if (runZoneGround(w, *d, age, dt, all, hits)) grounds.erase(grounds.begin() + i);
                else i++;
                continue;
            }
            Human* owner = find(w.owner);
            // who it may touch: not its owner, not the dead, the owner's side decides (no owner: players)
            auto touchable = [&](const Human& b) {
                if (mirror) return false;          // (a server's copy: the server's hits)
                if (d->touches == ground::Touches::None) return false;   // (a look: a roar's dust)
                if (b.uuid == w.owner || b.dead()) return false;
                if (d->water && b.swimming) {      // (a wave: whoever's at the top; dived under, it goes over them)
                    if (b.position.y + b.height < w.origin.y - 1.5f) return false;
                } else if (d->groundOnly && !b.grounded) return false;
                if (owner && !mayHit(*owner, b)) return false;
                if (!owner && !b.isPlayer()) return false;
                if (std::find(w.hit.begin(), w.hit.end(), b.uuid) != w.hit.end()) return false;
                return (d->water && b.swimming) || std::fabs(b.position.y - w.origin.y) <= d->reachHeight;
            };
            auto strike = [&](Human& b, glm::vec3 out) {
                combat::HitEvent ev;
                w.hit.push_back(b.uuid);
                if (!combat::shotHit(b, w.owner, d->damage * w.power, d->poise * w.power, d->knock, d->react, 0.0f, b.bodyPoint(0.15f), out, ev, d->unavoidable))
                    return false;
                ev.kind = AttackKind::Heavy;
                hits.push_back(ev);
                return true;
            };
            int acted = 0;                       // times it has acted (a once: 1 after its telegraph)
            if (d->shape == ground::Shape::Circle) {
                // a circle that acts once, when its telegraph runs out: everyone in it then
                w.radius = d->radius;
                acted = age >= d->telegraph ? 1 : 0;
                const float prev = age - dt;                 // (no telegraph: it acts on its first tick)
                if (age >= d->telegraph && (prev < d->telegraph || prev <= 0.0f)) {
                    int n = 0;
                    for (Human* b : all) {
                        if (!touchable(*b)) continue;
                        glm::vec2 off(b->position.x - w.origin.x, b->position.z - w.origin.z);
                        float dist = glm::length(off);
                        if (dist - b->radius() > d->radius) continue;
                        glm::vec3 out = dist > 1e-3f ? glm::vec3(off.x / dist, 0.0f, off.y / dist) : w.dir;
                        if (strike(*b, out)) n++;
                    }
                    // what it brings with it: summons on its owner's side (more for each pip spent)
                    if (!d->emitSummon.empty() && owner && !owner->dead() && !mirror) {
                        const int m = d->emitCount + d->emitPerPip * w.pips;
                        const float face = std::atan2(w.dir.z, w.dir.x);
                        for (int k = 0; k < m; k++) {
                            float a = face + 6.2831853f * ((float)k + 0.5f) / (float)m;
                            glm::vec3 at = groundUnder(w.origin + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * d->emitSpread + glm::vec3(0, 3, 0));
                            spellSummon(d->emitSummon, at, w.dir, w.owner, d->emitLife);
                        }
                    }
                    SimEvent e; e.kind = SimEvent::Kind::GroundActed; e.a = w.owner; e.at = w.origin; e.amount = d->radius;
                    e.ground = w.def; e.count = n;
                    events.push_back(e);
                }
            } else {
                // a ring running out: each body once, as its front passes
                const float speed = std::max(d->growSpeed, 1.0f);
                const float r0 = d->growFrom + speed * std::max(age - dt, 0.0f);
                w.radius = d->growFrom + speed * age;
                const float cosArc = std::cos(glm::radians(std::clamp(d->arc, 0.0f, 180.0f)));
                for (Human* b : all) {
                    if (!touchable(*b)) continue;
                    glm::vec2 off(b->position.x - w.origin.x, b->position.z - w.origin.z);
                    float dist = glm::length(off);
                    float reach = b->radius();
                    if (dist + reach < r0 - d->frontWidth || dist - reach > w.radius) continue;
                    if (dist > 1e-3f && glm::dot(off / dist, glm::vec2(w.dir.x, w.dir.z)) < cosArc && dist > reach + 1.0f) continue;
                    if (!clearLine(w.origin + glm::vec3(0, 1.5f, 0), b->position + glm::vec3(0, 1.5f, 0))) continue;
                    strike(*b, dist > 1e-3f ? glm::vec3(off.x / dist, 0.0f, off.y / dist) : w.dir);
                }
            }
            const bool done = (d->endsGrown && w.radius > d->growTo) || (d->endsSeconds > 0.0f && age >= d->endsSeconds) ||
                              (d->endsTriggers > 0 && acted >= d->endsTriggers);
            if (done) grounds.erase(grounds.begin() + i);
            else i++;
        }
    }

auto Simulation::runZoneGround(GroundEffect& w, const ground::Def& d, float age, float dt, const std::vector<Human*>& all,
                               std::vector<combat::HitEvent>& hits) -> bool {
        const spell::Def* sd = d.spell.empty() ? nullptr : gSpells.find(d.spell);
        if (!d.spell.empty() && !sd) return true;              // (its spell gone in a reload)
        Human* owner = find(w.owner);
        w.radius = d.radius;
        const glm::vec3 side(-w.dir.z, 0.0f, w.dir.x);
        const glm::vec3 a = w.origin - side * (d.width * 0.5f), b = w.origin + side * (d.width * 0.5f);
        // how far a body is from its middle (a circle) or its line (a strip); < 0: not in it
        auto inside = [&](const Human& h, glm::vec3& p, glm::vec3& out) -> float {
            p = h.bodyPoint(0.3f);
            glm::vec3 c = w.origin;
            if (d.shape == ground::Shape::Strip) {
                const glm::vec2 ab(b.x - a.x, b.z - a.z), ap(p.x - a.x, p.z - a.z);
                const float u = std::clamp(glm::dot(ap, ab) / std::max(glm::dot(ab, ab), 1e-3f), 0.0f, 1.0f);
                c = a + (b - a) * u;
            }
            const glm::vec2 off(p.x - c.x, p.z - c.z);
            const float dist = glm::length(off);
            // (by its feet: 4 below to reach_height above where it lies)
            if (d.water ? h.position.y + h.height < w.origin.y - d.reachHeight || h.position.y > w.origin.y + 2.0f       // (in the water, by its top)
                        : h.position.y < w.origin.y - 4.0f || h.position.y > w.origin.y + d.reachHeight) return -1.0f;
            if (dist > d.radius + h.hitRadius) return -1.0f;
            out = dist > 1e-3f ? glm::vec3(off.x / dist, 0.0f, off.y / dist) : w.dir;
            return dist;
        };
        // who it may touch: a spell's targets; else as the other ground effects (not its owner, its owner's side)
        auto touchable = [&](Human& h) {
            if (mirror) return false;                          // (a server's copy: the server's)
            if (sd) return spells().reaches(*sd, w.owner, h);
            if (d.touches == ground::Touches::None || h.uuid == w.owner || h.dead()) return false;
            if (d.groundOnly && !h.grounded) return false;
            if (owner && !mayHit(*owner, h)) return false;
            return owner || h.isPlayer();
        };
        // what it does to one body
        auto act = [&](Human& h, glm::vec3 p, glm::vec3 out, float dist) {
            if (sd) { spells().apply(*sd, w.owner, h, p, out, w.power, 1.0f - dist / std::max(d.radius, 1e-3f)); return; }
            if (d.core > 0.0f && dist > d.core) return;
            combat::HitEvent ev;
            if (!combat::shotHit(h, w.owner, d.damage * w.power, d.poise * w.power, d.knock, d.react, 0.0f, h.bodyPoint(0.15f), out, ev, d.unavoidable)) return;
            ev.kind = AttackKind::Heavy;
            hits.push_back(ev);
        };
        auto acted = [&](int n) {                              // (the clients: its flash; one that ends on it goes there)
            SimEvent e; e.kind = SimEvent::Kind::GroundActed; e.a = w.owner; e.at = w.origin; e.amount = d.radius;
            e.ground = w.def; e.count = n;
            events.push_back(e);
        };
        // drawn in toward its middle, and round (a whirlpool; the stronger the nearer). A server's copy too: it's how you move
        if (d.pull > 0.0f && age >= d.telegraph)
            for (Human* h : all) {
                if (h->uuid == w.owner || h->dead() || h->chain || h->flying || (mirror ? !h->isPlayer() : !touchable(*h))) continue;
                glm::vec3 p, out; const float dist = inside(*h, p, out);
                if (dist < 0.0f || !h->swimming) continue;
                const float k = 1.0f - 0.5f * dist / std::max(d.radius, 1.0f), in = std::min(1.0f, dist / 4.0f);
                h->velocity += (-out * in + glm::vec3(-out.z, 0, out.x) * 0.8f) * (d.pull * 3.5f * k * dt);      // (3.5: how the water drags, swimTick)
            }
        const float prev = age - dt;
        int times = 0;                                         // how many times it has acted (ends' triggers)
        if (age >= d.telegraph) {
            if (d.trigger == ground::Trigger::Enter) {
                for (Human* h : all) {                         // the first in it sets it off
                    glm::vec3 p, out;
                    if (!touchable(*h)) continue;
                    const float dist = inside(*h, p, out);
                    if (dist < 0.0f) continue;
                    if (sd) spells().runeOff(*sd, w.owner, h->uuid, w.origin, d.radius, w.power, w.depth);
                    else for (Human* o : all) { glm::vec3 q, oo; const float k = touchable(*o) ? inside(*o, q, oo) : -1.0f; if (k >= 0.0f) act(*o, q, oo, k); }
                    times = 1;
                    acted(1);
                    break;
                }
            } else {
                const float e = std::max(d.every, 0.05f), t = age - d.telegraph, tp = prev - d.telegraph;
                const bool first = !w.ran || tp < 0.0f;    // (its first go: the first run past its telegraph)
                const bool now = d.trigger == ground::Trigger::Once ? first : first || std::floor(t / e) != std::floor(tp / e);
                if (d.trigger == ground::Trigger::Once) times = 1;
                if (now) {
                    int n = 0;
                    for (Human* h : all) {
                        glm::vec3 p, out;
                        if (!touchable(*h)) continue;
                        const float dist = inside(*h, p, out);
                        if (dist < 0.0f) continue;
                        act(*h, p, out, dist);
                        n++;
                    }
                    if (sd && !mirror) spells().zoneTick(*sd, w.owner, w.origin);   // (a copy's flash is the server's: Msg::Spell)
                    if (d.trigger == ground::Trigger::Once && !mirror) acted(n);
                }
            }
        }
        w.ran = w.ran || age >= d.telegraph;
        const bool done = (d.endsSeconds > 0.0f && age >= d.endsSeconds) || (d.endsTriggers > 0 && times >= d.endsTriggers);
        if (done && sd && !mirror && !(d.trigger == ground::Trigger::Enter && times > 0))
            spells().zoneEnd(*sd, w.owner, w.origin, w.power, w.depth, d.trigger == ground::Trigger::Enter);
        return done;
    }

auto Simulation::groundActedThere(int def, glm::vec3 at) -> void {
        const ground::Def* d = gGroundEffects.at(def);
        if (!d || d->endsTriggers <= 0) return;
        long best = -1; float bestD = 6.0f;
        for (size_t i = 0; i < grounds.size(); i++) {
            if (grounds[i].def != def) continue;
            const float dd = glm::length(grounds[i].origin - at);
            if (dd < bestD) { bestD = dd; best = (long)i; }
        }
        if (best >= 0) grounds.erase(grounds.begin() + best);
    }

auto Simulation::flyProjectiles(float dt, const std::vector<Human*>& all, std::vector<combat::HitEvent>& hits) -> void {
        for (StuckArrow& a : stuck) a.age += dt;
        stuck.erase(std::remove_if(stuck.begin(), stuck.end(), [](const StuckArrow& a) { return a.age > STUCK_LIFE; }), stuck.end());
        for (size_t i = 0; i < shots.size();) {
            Projectile& p = shots[i];
            glm::vec3 from = p.pos;
            p.vel.y -= p.gravity * dt;
            glm::vec3 to = p.pos + p.vel * dt;
            float len = glm::length(to - from);
            int steps = std::max(1, (int)std::ceil(len / PROJECTILE_STEP));
            bool done = false;
            Human* owner = find(p.owner);
            for (int s = 1; s <= steps && !done; s++) {
                glm::vec3 q = from + (to - from) * ((float)s / steps);
                // a body
                for (Human* b : all) {
                    if (p.ghost) break;                                  // (a server's: it says when it hits)
                    if (b->uuid == p.owner || b->dead()) continue;
                    if (owner && !mayHit(*owner, *b)) continue;
                    if (p.arrow && std::find(p.passed.begin(), p.passed.end(), b->uuid) != p.passed.end()) continue;
                    if (!owner && !b->isPlayer()) continue;     // its caster is gone: players only
                    glm::vec2 off(q.x - b->position.x, q.z - b->position.z);
                    float hh = b->hitHeight > 0.0f ? std::max(b->height, b->hitHeight) : b->height;
                    if (b->chain) { float o = 1e9f; b->chain->nearest(q, &o); if (o > 0.6f) continue; }       // (each bone's own box)
                    else if (glm::length(off) > b->hitRadius + 0.6f || q.y < b->position.y - 0.3f || q.y > b->position.y + hh + 0.3f) continue;
                    glm::vec3 dir = glm::length(p.vel) > 1e-3f ? glm::normalize(p.vel) : glm::vec3(0, 0, 1);
                    if (p.arrow) {
                        combat::HitEvent ev;
                        if (!combat::shotHit(*b, p.owner, p.damage, p.poise, p.knock, p.react, p.charge, q, dir, ev)) {
                            p.passed.push_back(b->uuid);           // rolled under it: flies on
                            if (combat::perfectDodge(*b)) {
                                combat::HitEvent pd; pd.attacker = p.owner; pd.target = b->uuid; pd.kind = AttackKind::Shot;
                                pd.perfectDodge = true; pd.point = q;
                                hits.push_back(pd);
                            }
                            continue;
                        }
                        projectileHits++;
                        ev.point = q;
                        hits.push_back(ev);
                        done = true;
                        break;
                    }
                    projectileHits++;
                    toolHit(p.owner, b->uuid, p.damage, p.poise, q, dir, false, AttackKind::Cast);
                    if (p.knock > 0.0f && !b->dead()) b->hit(q, glm::normalize(glm::vec3(dir.x, 0.25f, dir.z)) * p.knock * b->mass);
                    if (p.drop && ground) ground->drop(p.drop, 1, q, -dir * 0.3f);       // (it bounces off)
                    p.drop = 0;
                    done = true;
                    break;
                }
                if (done) break;
                // the world
                glm::ivec3 v((int)std::floor(q.x), (int)std::floor(q.y), (int)std::floor(q.z));
                if (physics->solidAt(v.x, v.y, v.z) || q.y < 0.0f) {
                    if (p.arrow) stickArrow(from + (to - from) * ((float)(s - 1) / steps), p.vel);
                    if (p.ghost || mirror) { done = true; break; }      // (a copy: the can and the ice are the server's)
                    if (p.drop && ground) {
                        const glm::vec3 back = from + (to - from) * ((float)(s - 1) / steps);
                        ground->drop(p.drop, 1, back, glm::vec3(0.0f));
                        p.drop = 0;
                    }
                    if (!p.place.empty()) {
                        Landing l;
                        l.owner = p.owner; l.place = p.place; l.voxel = v;
                        l.at = from + (to - from) * ((float)(s - 1) / steps);
                        landings.push_back(l);
                    }
                    done = true;
                }
            }
            p.travelled += len;
            p.pos = to;
            if (!done && p.travelled > p.range && p.drop && ground && !p.ghost && !mirror) ground->drop(p.drop, 1, p.pos, glm::vec3(0.0f));
            if (done || p.travelled > p.range) {
                if (showFeed && !p.ghost) {
                    Shown g; g.what = Shown::ShotGone; g.id = p.id; g.owner = p.owner; g.at = p.pos;
                    shown.push_back(g);
                }
                shots.erase(shots.begin() + i);
            }
            else i++;
        }
    }

auto Simulation::mirrorShot(uint32_t server, EntityId owner, const std::string& kind, uint16_t drop, glm::vec3 pos, glm::vec3 vel, float gravity, float range) -> void {
        Projectile p;
        p.id = ++nextShot; p.server = server; p.ghost = true;
        p.owner = owner; p.kind = kind; p.arrow = kind == "arrow"; p.drop = drop;
        p.pos = pos; p.vel = vel; p.gravity = gravity; p.range = range;
        shots.push_back(p);
    }

auto Simulation::shotGone(uint32_t server, EntityId owner, glm::vec3 at) -> void {
        for (size_t i = 0; i < shots.size(); i++)
            if (shots[i].ghost && shots[i].server == server) { shots.erase(shots.begin() + (long)i); return; }
        long best = -1; float bestD = 40.0f;                 // yours, flown here ahead of the server's
        for (size_t i = 0; i < shots.size(); i++) {
            if (shots[i].ghost || shots[i].owner != owner) continue;
            float d = glm::length(shots[i].pos - at);
            if (d < bestD) { bestD = d; best = (long)i; }
        }
        if (best >= 0) shots.erase(shots.begin() + best);
    }

auto Simulation::windburst(Human& c, const AttackDef& d, const std::vector<Human*>& all) -> void {
        glm::vec3 f = c.attack.dir;
        f.y = 0.0f;
        f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, 1);
        float cosArc = std::cos(glm::radians(d.effectArc));
        glm::vec3 from = c.position + glm::vec3(0, c.height * 0.6f, 0);
        for (Human* b : all) {
            if (b == &c || b->dead()) continue;
            if (!c.isPlayer() && !hostile(static_cast<const Npc&>(c), *b)) continue;
            glm::vec3 to = b->position - c.position;
            to.y = 0.0f;
            float dist = glm::length(to);
            if (dist > d.effectRange || dist < 1e-3f) continue;
            glm::vec3 dir = to / dist;
            if (glm::dot(dir, f) < cosArc) continue;
            if (!clearLine(from, b->position + glm::vec3(0, b->height * 0.6f, 0))) continue;
            float k = 1.0f - dist / d.effectRange;                  // 1 at the caster, 0 at the edge
            combat::HitEvent ev;
            ev.attacker = c.uuid; ev.target = b->uuid; ev.point = b->bodyPoint(0.6f);
            b->sinceHurt = 0.0f;
            b->lastHitBy = c.uuid;
            hitConsequences(c.uuid, b->uuid, ev.point);
            float knock = combat::poiseHit(*b, WINDBURST_POISE * (0.25f + 0.75f * k), WINDBURST_KNOCK * (0.4f + 0.6f * k), true, ev);
            knock = std::max(knock, WINDBURST_KNOCK * (0.4f + 0.6f * k) * (ev.poiseBroken ? 1.0f : 0.6f));   // the wind moves everyone
            combat::knockBody(*b, ev.point, dir, 0.25f, knock);
            SimEvent e;
            e.kind = SimEvent::Kind::Hit; e.a = c.uuid; e.b = b->uuid; e.attack = AttackKind::Cast; e.amount = 0.0f;
            e.poiseBroken = ev.poiseBroken; e.knockedDown = ev.knockedDown;
            events.push_back(e);
        }
    }

auto Simulation::clearLine(glm::vec3 a, glm::vec3 b) const -> bool {
        if (!physics) return true;
        glm::vec3 d = b - a;
        int steps = (int)(glm::length(d) / 0.5f);
        for (int i = 1; i < steps; i++) {
            glm::vec3 p = a + d * ((float)i / steps);
            if (physics->worldSolidAt((int)std::floor(p.x), (int)std::floor(p.y), (int)std::floor(p.z)))
                return false;
        }
        return true;
    }

auto Simulation::hostile(const Npc& n, const Human& o) const -> bool {
        if (o.dead() || &o == &n) return false;
        if (const Human* s = summonerOf(n)) {
            if (&o == s || summonerOf(o) == s) return false;          // its summoner and its fellows
            if (s->isPlayer()) {
                if (o.isPlayer()) return false;
                const Npc& m = static_cast<const Npc&>(o);
                if (const Human* ms = summonerOf(m); ms && ms->isPlayer()) return false;
                return hostile(m, *s);                                 // whatever is after its summoner
            }
            return hostile(static_cast<const Npc&>(*s), o);
        }
        if (const Human* s = summonerOf(o)) return s != &n && hostile(n, *s);
        if (std::find(n.grudges.begin(), n.grudges.end(), o.uuid) != n.grudges.end()) return true;
        if (o.isPlayer()) {
            const Player& p = static_cast<const Player&>(o);
            return p.rules().hasBody && gFactions.hostile(standing(p, n.faction));
        }
        const Npc& m = static_cast<const Npc&>(o);
        if (std::find(m.grudges.begin(), m.grudges.end(), n.uuid) != m.grudges.end()) return true;
        return gFactions.hostile(gFactions.standing(n.faction, m.faction));
    }

auto Simulation::friendly(const Npc& n, const Human& o) const -> bool {
        if (o.dead() || &o == &n) return false;
        if (const Human* s = summonerOf(n)) {
            if (&o == s || summonerOf(o) == s) return true;
            if (s->isPlayer()) return o.isPlayer();
            return friendly(static_cast<const Npc&>(*s), o);
        }
        if (const Human* s = summonerOf(o)) return s == &n || (s->isPlayer() ? gFactions.friendly(standing(static_cast<const Player&>(*s), n.faction)) : friendly(n, *s));
        if (std::find(n.grudges.begin(), n.grudges.end(), o.uuid) != n.grudges.end()) return false;
        if (o.isPlayer()) return gFactions.friendly(standing(static_cast<const Player&>(o), n.faction));
        return gFactions.friendly(gFactions.standing(n.faction, static_cast<const Npc&>(o).faction));
    }

auto Simulation::slotSpot(Npc& n, const Human& t, glm::vec3& out, bool& engage, float dt) -> bool {
        Slot s;
        if (n.type && n.type->hunt)
            return fights.huntSpot(n.uuid, t.position, n.position, out, engage, dt, n.type->engageDist, n.type->holdDist, n.type->huntOrbit);
        return n.type ? fights.slotSpot(n.uuid, t.position, t.facing, n.position, out, engage, s, dt, n.type->engageDist, n.type->holdDist)
                      : fights.slotSpot(n.uuid, t.position, t.facing, n.position, out, engage, s, dt);
    }

auto Simulation::contextSteer(Npc& n, glm::vec3 goal, const Human& t, bool engage, float strike, float strafe) -> glm::vec2 {
        if (!physics) return glm::vec2(0.0f);
        bool due = (n.steerTick++ + (int)(n.uuid % steer::STEER_EVERY)) % steer::STEER_EVERY == 0;
        if (!due && clock - n.steerAt < 0.2f && glm::length(goal - n.steerGoal) < 2.0f) return n.steerMap.move;
        steer::Inputs in;
        in.self = glm::vec2(n.position.x, n.position.z);
        in.goal = glm::vec2(goal.x, goal.z);
        in.target = glm::vec2(t.position.x, t.position.z);
        in.strike = strike;
        in.engage = engage;
        in.targetSwinging = t.attack.active();
        in.strafe = strafe;
        if (const encounter::Encounter* e = fights.of(n.uuid))
            for (EntityId id : e->npcs)
                if (id != n.uuid)
                    if (Human* o = find(id); o && !o->dead())
                        in.others.push_back(glm::vec2(o->position.x, o->position.z));
        nav::Pathfinder pf(*physics);
        const int feet = (int)std::floor(n.position.y + 0.01f);
        auto blocked = [&](glm::vec2 d) -> float {
            glm::vec2 p = in.self + d * steer::LOOK_AHEAD;
            int y = 0;
            if (!pf.standAt((int)std::floor(p.x), (int)std::floor(p.y), feet, y)) return 1.0f;   // a wall, or a long drop
            int dy = y - feet;
            if (dy > (int)nav::STEP_UP) return 1.0f;              // too high to walk up
            if (dy < -6) return 0.8f;                             // a drop
            return 0.0f;
        };
        n.steerMap = steer::compute(in, blocked);
        n.steerGoal = goal;
        n.steerAt = clock;
        return n.steerMap.move;
    }

auto Simulation::setDoor(uint32_t door, bool open) -> bool {
        if (!doorHook) return false;
        std::vector<Human*> all = bodies();
        return doorHook(door, open, [&all](glm::ivec3 p) {
            for (const Human* h : all) {
                float bottom = h->position.y, top = h->position.y + h->height;
                if (p.y + 1.0f <= bottom || p.y >= top) continue;
                float cx = std::fmax((float)p.x, std::fmin(h->position.x, p.x + 1.0f));
                float cz = std::fmax((float)p.z, std::fmin(h->position.z, p.z + 1.0f));
                float dx = cx - h->position.x, dz = cz - h->position.z;
                if (dx * dx + dz * dz < Human::RADIUS * Human::RADIUS) return true;
            }
            return false;
        });
    }

auto Simulation::steerToward(Npc& n, glm::vec3 goal) -> glm::vec3 {
        if (!physics) return goal;
        glm::vec3 d = goal - n.position;
        float flatDist = glm::length(glm::vec2(d.x, d.z));
        if (flatDist > nav::MAX_RANGE) return goal;
        // stuck: hardly moving while trying to walk
        if (glm::length(n.position - n.stuckFrom) > 1.0f) { n.stuckFrom = n.position; n.stuckFor = 0.0f; }
        else n.stuckFor += PHYS_DT;
        bool stuck = n.stuckFor > 1.0f / std::max(0.25f, n.intent.speedScale);   // (a stroll isn't stuck)
        // open and flat: straight there
        if (!stuck && flatDist < 24.0f && std::fabs(d.y) < nav::STEP_UP && walkable(n.position, goal)) {
            n.path.clear();
            return goal;
        }
        n.pathAge += PHYS_DT;
        // a plan that gets there is kept a while longer than one that
        // doesn't (each search costs: a village of walkers adds up)
        bool replan = n.path.empty() || n.pathAt >= n.path.size() || glm::length(goal - n.pathGoal) > 4.0f ||
                      n.pathAge > (n.pathReached ? 8.0f : 2.0f) || stuck;
        // a goal it couldn't find a way to: not again for a while (a
        // failed search looks at every spot it can: costly), unless
        // the goal moves
        // (an empty result too: it then walks straight at the goal)
        if (!n.pathReached && n.pathTried && n.pathAge < FAILED_PATH_WAIT && glm::length(goal - n.pathGoal) <= 4.0f) replan = false;
        if (replan && replansLeft > 0) {
            replansLeft--;
            nav::Pathfinder pf(*physics);
            pf.climbCost = n.climb * Human::CLIMB_COST;
            if (n.pathBudget > 0) pf.maxNodes = n.pathBudget;
            nav::Result r = pf.find(n.position, goal);
            n.path = std::move(r.points);
            n.pathAt = 0;
            n.pathGoal = goal;
            n.pathAge = 0.0f;
            n.pathReached = r.reached;
            n.pathTried = true;
            if (stuck) { n.stuckFor = 0.0f; if (n.grounded) n.intent.jump = true; }
            pathsPlanned++;
            pathNodes += r.expanded;
            if (!r.reached) pathsFailed++;
            if (pathLog) pathLog(n, r, stuck);
        }
        if (n.path.empty()) return goal;
        // skip points already reached, and ones it can see past
        while (n.pathAt < n.path.size() &&
               glm::length(glm::vec2(n.path[n.pathAt].x - n.position.x, n.path[n.pathAt].z - n.position.z)) < 1.6f)
            n.pathAt++;
        while (n.pathAt + 1 < n.path.size() && std::fabs(n.path[n.pathAt + 1].y - n.position.y) < 1.0f &&
               walkable(n.position, n.path[n.pathAt + 1]))
            n.pathAt++;
        if (n.pathAt >= n.path.size()) return goal;
        glm::vec3 next = n.path[n.pathAt];
        if (next.y - n.position.y > nav::STEP_UP - 0.5f && n.grounded &&
            glm::length(glm::vec2(next.x - n.position.x, next.z - n.position.z)) < 4.0f)
            n.intent.jump = true;                       // too high to walk up
        return next;
    }

auto Simulation::aimAttacks(float tickDt) -> void {
        std::vector<Human*> all = bodies();
        // where o stood as h saw it: a remote player's view runs behind
        // (lag compensation, setViewDelay), so its step stops where the
        // target was on its screen, the same place its swing is judged
        auto seen = [&](const Human& h, const Human& o) {
            auto it = viewDelay.find(h.uuid);
            hitshape::Posed past;
            if (it != viewDelay.end() && it->second > 0 && poses.posedAgo(o.uuid, it->second, past) && past.now) {
                glm::vec3 hip((*past.now)[B_ROOT][3]);
                return glm::vec3(hip.x, o.position.y, hip.z);
            }
            return o.position;
        };
        // a launch's chase: where the launched body is now (a jump leaps
        // after it: VoxelPhysics), for a moment
        for (Human* h : all) {
            if (h->chaseTime <= 0.0f) continue;
            h->chaseTime -= tickDt;
            Human* o = find(h->chaseId);
            if (!o || o->dead() || o->grounded) { h->chaseTime = 0.0f; continue; }
            h->chaseAt = o->position;
        }
        for (Human* h : all) {
            AttackState& a = h->attack;
            if (!a.active() || h->dead()) continue;
            const AttackDef& d = a.def();
            // a player's air swing finds a body in a wide cone, high or
            // low (a foe, or anyone up in the air: a juggle), and keeps
            // homing in on it through its hit window (VoxelPhysics: the
            // lurch). An NPC's lurches straight (it would chase a flying
            // player round the sky, and never give up and go)
            if (a.kind == AttackKind::AirLight && !h->isPlayer()) continue;
            if (a.kind == AttackKind::AirLight) {
                if (a.t >= d.activeEnd) continue;
                Human* best = nullptr; float bestScore = 1e9f;
                if (a.hasAim) {                                   // keep the one it has
                    Human* o = find(a.aimId);
                    if (o && !o->dead() && !untouchable(*o)) best = o;
                }
                glm::vec2 f(h->facing.x, h->facing.z);
                if (!best && glm::length(f) > 1e-3f) {
                    f = glm::normalize(f);
                    const float range = d.reach * h->scale + combat::AIR_AIM_RANGE;
                    for (Human* o : all) {
                        if (o == h || o->dead() || untouchable(*o)) continue;
                        if (o->isPlayer()) continue;
                        bool foe = !o->grounded;
                        if (!foe) { const Npc& n = *static_cast<const Npc*>(o); foe = hostile(n, *h) || n.target == h->uuid; }
                        if (!foe) continue;
                        glm::vec2 to(o->position.x - h->position.x, o->position.z - h->position.z);
                        const float dist = glm::length(to), dy = std::fabs(o->position.y - h->position.y);
                        if (dist > range || dy > combat::AIR_AIM_RISE) continue;
                        const float c = dist > 2.0f ? glm::dot(to / dist, f) : 1.0f;     // (right above or below: fine)
                        if (c < combat::AIR_AIM_CONE) continue;
                        const float score = (dist + dy) * (2.0f - c);
                        if (score < bestScore) { bestScore = score; best = o; }
                    }
                }
                a.hasAim = best != nullptr;
                a.aimId = best ? best->uuid : 0;
                if (best) a.aim = seen(*h, *best);
                continue;
            }
            if (a.t >= d.activeStart) continue;               // locked
            if (a.kind != AttackKind::Light && a.kind != AttackKind::Heavy) continue;
            const float own = d.stepDistance() * h->scale;
            Human* target = nullptr, *stopBy = nullptr;
            if (!h->isPlayer()) {
                const Npc& n = *static_cast<const Npc*>(h);
                Human* t = find(n.target);
                if (t && !t->dead() && hostile(n, *t)) target = t;
            } else {
                glm::vec2 f(h->facing.x, h->facing.z);
                if (glm::length(f) < 1e-3f) continue;
                f = glm::normalize(f);
                float range = d.reach + own * combat::STEP_STRETCH + 4.0f, best = 1e9f, bestNear = 1e9f;
                for (Human* o : all) {
                    if (o == h || o->dead() || o->isPlayer() || untouchable(*o)) continue;
                    const Npc& n = *static_cast<const Npc*>(o);
                    glm::vec3 op = seen(*h, *o);
                    glm::vec2 to(op.x - h->position.x, op.z - h->position.z);
                    float dist = glm::length(to);
                    if (dist > range || dist < 1e-3f || std::fabs(op.y - h->position.y) > 12.0f) continue;
                    float c = glm::dot(to / dist, f);
                    if (c < combat::AIM_CONE) continue;
                    // anyone straight ahead stops the step short (a swing
                    // at a dummy or a villager doesn't run into it) …
                    if (c > 0.85f && dist < bestNear) { bestNear = dist; stopBy = o; }
                    // … but only a foe turns the swing toward it
                    if (!hostile(n, *h) && n.target != h->uuid) continue;
                    float score = dist * (2.0f - c);
                    if (score < best) { best = score; target = o; }
                }
            }
            a.hasAim = target != nullptr;
            a.aimId = target ? target->uuid : 0;
            if (target) a.aim = seen(*h, *target);
            bool foe = target != nullptr;
            if (!target) target = stopBy;
            if (a.t < d.lungeFrom) {
                if (!target) a.stepLen = -1.0f;
                else {
                    // a foe draws the step out (up to STEP_STRETCH); anyone
                    // else only cuts it short
                    glm::vec3 tp = seen(*h, *target);
                    float dist = glm::length(glm::vec2(tp.x - h->position.x, tp.z - h->position.z));
                    // (an NPC stops at the edge of its reach and never
                    // stretches: in a crowd round you, they'd all pile in)
                    const bool npc = !h->isPlayer();
                    float stopAt = std::max(h->radius() + target->radius() + 1.0f, d.reach * h->scale * (npc ? combat::NPC_STOP : 0.55f));   // inside its reach
                    a.stepLen = std::clamp(dist - stopAt, 0.0f, own * (foe && !npc ? combat::STEP_STRETCH : 1.0f));
                }
                // nor does it step into anyone else on the way (a friend
                // beside it in the crowd round a target): it stops short
                glm::vec2 way(a.dir.x, a.dir.z);
                if (glm::length(way) > 1e-3f) {
                    way = glm::normalize(way);
                    float S = a.stepLen >= 0.0f ? a.stepLen : own;
                    const float CLEAR = Human::RADIUS * 2.0f + 0.5f;
                    for (Human* o : all) {
                        if (o == h || o == target || o->dead() || untouchable(*o)) continue;
                        glm::vec2 to(o->position.x - h->position.x, o->position.z - h->position.z);
                        float along = glm::dot(to, way), across = std::fabs(to.x * way.y - to.y * way.x);
                        if (along <= 0.0f || along > S + CLEAR || across > CLEAR || std::fabs(o->position.y - h->position.y) > 12.0f) continue;
                        float room = std::sqrt(std::max(0.0f, CLEAR * CLEAR - across * across));    // where the two would touch
                        S = std::min(S, std::max(0.0f, along - room));
                    }
                    if (a.stepLen >= 0.0f || S < own) a.stepLen = S;
                }
            }
        }
    }

auto Simulation::poseBodies(float dt) -> void {
        std::string held;
        bool combat = false;
        for (auto& p : playerList) {
            if (!p->rules().hasBody) continue;
            handsOf(*p, held, combat, true);
            poses.update(*p, p->appearance, held, combat, dt);
        }
        for (auto& n : npcList.all()) {
            if (n->tier != (uint8_t)NpcManager::Tier::Full) continue;
            if (n->type && !n->type->person()) continue;          // no skeleton: its hit box is its body (a slime)
            handsOf(*n, held, combat, true);
            poses.update(*n, n->appearance, held, combat, dt);
        }
        poses.endTick();
    }

auto Simulation::walkable(glm::vec3 a, glm::vec3 b) const -> bool {
        // the body's width: both sides of it, at the knees and the chest
        glm::vec3 d = b - a;
        glm::vec2 f(d.x, d.z);
        if (glm::length(f) < 1e-3f) return true;
        f = glm::normalize(f);
        glm::vec3 side(-f.y * (Human::RADIUS + 0.3f), 0.0f, f.x * (Human::RADIUS + 0.3f));
        for (float h : { 3.0f, 12.0f })
            for (float k : { -1.0f, 0.0f, 1.0f })
                if (!clearLine(a + side * k + glm::vec3(0, h, 0), b + side * k + glm::vec3(0, h, 0))) return false;
        int steps = (int)(glm::length(glm::vec2(d.x, d.z)) / 2.0f);
        for (int i = 1; i <= steps; i++) {
            glm::vec3 p = a + d * ((float)i / (steps + 1));
            int x = (int)std::floor(p.x), z = (int)std::floor(p.z), y = (int)std::floor(p.y + 0.01f);
            if (!physics->solidAt(x, y - 1, z) && !physics->solidAt(x, y - 2, z) && !physics->solidAt(x, y - 3, z)) return false;
        }
        return true;
    }

auto Simulation::hitConsequences(EntityId attacker, EntityId target, glm::vec3 at) -> void {
        Noise z; z.kind = Noise::Kind::Fight; z.at = at; z.range = FIGHT_NOISE; z.source = attacker;
        noises.push_back(z);
        Human* a = find(attacker);
        Human* b = find(target);
        if (!a || !b || !a->isPlayer() || b->isPlayer()) return;
        Player& p = static_cast<Player&>(*a);
        Npc& n = static_cast<Npc&>(*b);
        if (hostile(n, p)) return;
        if (const FactionRegistry::Faction* f = gFactions.get(n.faction)) {
            float s = standing(p, n.faction);
            p.reputation[f->id] = std::max(-100.0f, s - REP_HIT_NEUTRAL);
        }
    }

auto Simulation::rescue(Player& p) -> void {
        float maxX = (float)(sizeXChunks * VOXEL_DIM) - 8.0f;
        float maxZ = (float)(sizeZChunks * VOXEL_DIM) - 8.0f;
        float x = std::clamp(p.position.x, 8.0f, maxX);
        float z = std::clamp(p.position.z, 8.0f, maxZ);
        glm::vec3 spot;
        if (physics->findStandingSpot(x, z, Human::RADIUS, Human::STAND_HEIGHT, spot) ||
            physics->findStandingSpot(p.spawnPoint.x, p.spawnPoint.z, Human::RADIUS, Human::STAND_HEIGHT, spot)) {
            p.position = spot;
            p.resetMotion();
        }
    }

auto Simulation::respawn(Player& p, glm::vec3 at, bool ground) -> void {
        // where they stood when they rested or came through (a cave's bonfire too: not the top of its column);
        // a world's own spawn: the top of the ground there
        glm::vec3 spot;
        p.position = at + glm::vec3(0.0f, 0.5f, 0.0f);
        if (ground && physics->findStandingSpot(at.x, at.z, Human::RADIUS, Human::STAND_HEIGHT, spot)) p.position = spot;
        p.resetMotion();
        p.health = p.maxHealth;
        p.stamina = p.maxStamina;
        p.deadFor = 0.0f;
        p.sinceHurt = 0.0f;
        SimEvent e; e.kind = SimEvent::Kind::Respawned; e.b = p.uuid; e.at = p.position;
        events.push_back(e);
    }

auto Simulation::rideTick(Player& p, float dt) -> void {
        Atv* a = atvById(p.riding);
        if (!a || p.dead()) { dismountAtv(p); return; }
        HumanIntent& in = intents[p.uuid];
        queued.erase(p.uuid);
        AtvInput ai;
        ai.steer = in.rideSteer; ai.lean = in.rideLean; ai.gas = in.rideGas; ai.hop = in.rideHop; ai.trick = in.rideTrick;
        if (atvGroundLoaded(*a)) a->step(ai, dt, atvWorld());
        else a->vel = glm::vec3(0.0f);              // (held where it is till the ground ahead arrives, as a person waits)
        // the rider: on the seat (up off it in a trick), going its way
        p.position = a->seat() - glm::vec3(0.0f, SEAT_SINK - a->trickLift(), 0.0f);
        if (a->trickStarted >= 0) { SimEvent e; e.kind = SimEvent::Kind::AtvTrick; e.b = p.uuid; e.count = a->trickStarted; e.at = a->pos; events.push_back(e); a->trickStarted = -1; }
        if (a->landedScore > 0) {
            SimEvent e; e.kind = SimEvent::Kind::AtvLanded; e.b = p.uuid; e.amount = (float)a->landedScore; e.count = a->landedTricks; e.at = a->pos; events.push_back(e);
            a->landedScore = 0; a->landedTricks = 0;
        }
        if (a->bailed) { SimEvent e; e.kind = SimEvent::Kind::AtvLanded; e.b = p.uuid; e.amount = 0.0f; e.count = -1; e.at = a->pos; events.push_back(e); a->bailed = false; }
        p.velocity = a->vel;
        p.rideSpeed = std::fabs(a->speed());
        // fighting from the saddle (Eddie: "weapons usable like in elden ring on a horse"):
        // a swing goes to the side you're steering toward (ahead when straight), and
        // speed adds to it (CombatHits RIDE_BONUS); spells and items cast as on foot
        if (!p.attack.active() && (in.attackLight || in.attackHeavy)) p.rideSide = in.rideSteer > 0.25f ? 1 : in.rideSteer < -0.25f ? -1 : 0;
        p.facing = p.attack.active() || in.attackLight || in.attackHeavy || in.useItem
                 ? (p.rideSide > 0 ? a->right() : p.rideSide < 0 ? -a->right() : a->forward()) : a->forward();
        p.grounded = true;
        p.sprinting = false;
        if (p.hitStop > 0.0f) p.hitStop = std::max(0.0f, p.hitStop - dt);
        else {
            if (!combat::runCharge(p, in, dt)) combat::startAttack(p, in);
            if (p.attack.active()) p.attack.held = p.attack.kind == AttackKind::Cast ? (in.castHeld || in.heavyHeld) : in.heavyHeld;
            combat::advanceAttack(p, dt);
        }
        combat::regainStamina(p, dt);
        combat::regainPoise(p, dt);
        in.clearOneShots();
        if (!atvMirror) ram(*a, p, dt);                 // (on a server's copy: the server's hits)
        if (atvMirror) a->throwRider = false;           // (and it says when you're thrown)
        if (a->throwRider || (a->wrecked() && !atvMirror)) {
            a->throwRider = false;
            const glm::vec3 fling = a->vel * 0.7f + glm::vec3(0.0f, 22.0f, 0.0f);
            dismountAtv(p, fling);
            p.hit(p.bodyPoint(0.6f), fling * p.mass * 0.6f);       // thrown: limp for a moment
            SimEvent e; e.kind = SimEvent::Kind::AtvThrown; e.b = p.uuid; e.at = p.position; events.push_back(e);
        }
    }

auto Simulation::ram(Atv& a, Player& rider, float dt) -> void {
        for (auto it = a.rammed.begin(); it != a.rammed.end();) { it->second -= dt; if (it->second <= 0.0f) it = a.rammed.erase(it); else ++it; }
        const float sp = glm::length(glm::vec2(a.vel.x, a.vel.z));
        if (sp < RAM_SPEED) return;
        const glm::vec3 f = a.forward(), r = a.right();
        for (auto& n : npcList.all()) {
            if (n->dead() || a.rammed.count(n->uuid)) continue;
            const glm::vec3 d = n->position - a.pos;
            if (d.y < -6.0f || d.y > 8.0f) continue;
            const float u = glm::dot(d, f), v = glm::dot(d, r);
            if (std::fabs(u) > Atv::LENGTH * 0.5f + Human::RADIUS + 1.0f || std::fabs(v) > Atv::WIDTH * 0.5f + Human::RADIUS) continue;
            if (u < 0.0f && glm::dot(a.vel, f) > 0.0f) continue;          // (behind it as it goes forward: it was passed)
            a.rammed[n->uuid] = 1.0f;
            const float damage = (sp - RAM_SPEED) * 0.35f + 6.0f;
            glm::vec3 dir = glm::normalize(glm::vec3(a.vel.x, 0.0f, a.vel.z) + r * (v >= 0.0f ? 0.4f : -0.4f) * sp);
            toolHit(rider.uuid, n->uuid, damage, damage * 2.0f, n->bodyPoint(0.5f), dir, sp > 80.0f, AttackKind::None);
            n->hit(n->bodyPoint(0.5f), (dir * sp * 0.5f + glm::vec3(0.0f, 12.0f, 0.0f)) * n->mass * 0.5f);
            a.health = std::max(1.0f, a.health - 2.0f);
            a.vel *= 0.85f;
        }
    }

auto Simulation::atvGroundLoaded(const Atv& a) const -> bool {
        if (!physics) return true;
        const glm::vec3 p = a.pos + a.vel * 0.15f;
        const float m = Atv::LENGTH * 0.5f + 4.0f;
        for (float dx : { -m, m }) for (float dz : { -m, m })
            if (!physics->columnLoaded((int)std::floor(p.x + dx), (int)std::floor(p.z + dz))) return false;
        return physics->columnLoaded((int)std::floor(a.pos.x), (int)std::floor(a.pos.z));
    }

auto Simulation::removeAtv(uint32_t id, bool wreck) -> void {
        for (size_t i = 0; i < atvList.size(); i++) {
            if (atvList[i]->id != id) continue;
            Atv& a = *atvList[i];
            if (a.rider) if (Player* r = findPlayer(a.rider)) {
                const glm::vec3 fling = wreck ? a.vel * 0.6f + glm::vec3(0.0f, 18.0f, 0.0f) : glm::vec3(0.0f);
                dismountAtv(*r, fling);
            }
            if (wreck) { SimEvent e; e.kind = SimEvent::Kind::AtvWrecked; e.a = a.owner; e.count = (int)a.id; e.at = a.pos; e.dir = a.vel; events.push_back(e); }
            atvList.erase(atvList.begin() + (long)i);
            return;
        }
    }
