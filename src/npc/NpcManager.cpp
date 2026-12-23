// NpcManager.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Wisp.h"
#include "NpcManager.h"
#include "Serpent.h"
#include "Viper.h"

auto NpcManager::spawnPack(const std::string& typeId, glm::vec3 at, glm::vec3 facing, uint32_t seed) -> std::vector<Npc*> {
        std::vector<Npc*> made;
        const NpcType* t = gNpcTypes.find(typeId);
        if (!t) return made;
        uint32_t h = seed * 0x9E3779B9u + 0x7F4A7C15u;
        auto next01 = [&] { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return (h & 0xFFFFFF) / float(0x1000000); };
        std::vector<std::string> ids;
        for (auto& [id, n] : t->packWith) if (gNpcTypes.find(id)) for (int i = 0; i < n; i++) ids.push_back(id);
        if (ids.empty()) ids.push_back(typeId);
        int size = t->packMax > 0 ? t->packMin + (int)(next01() * (t->packMax - t->packMin + 1)) : 1;
        size = std::clamp(std::max(size, (int)ids.size()), 1, 12);
        float total = 0.0f;
        for (auto& [id, w] : t->packNpcs) if (gNpcTypes.find(id)) total += w;
        while ((int)ids.size() < size && total > 0.0f) {
            float r = next01() * total;
            std::string pick;
            for (auto& [id, w] : t->packNpcs) {
                if (!gNpcTypes.find(id)) continue;
                pick = id;
                if (r < w) break;
                r -= w;
            }
            ids.push_back(pick);
        }
        // the middle one, its leader: the one 'with' has fewest of (the Bladefang, not a wolf)
        if (!t->packWith.empty()) {
            std::string lead; int fewest = 1 << 20;
            for (auto& [id, n] : t->packWith) if (n > 0 && n < fewest && gNpcTypes.find(id)) { fewest = n; lead = id; }
            for (size_t i = 0; i < ids.size(); i++) if (ids[i] == lead) { std::swap(ids[0], ids[i]); break; }
        }
        for (size_t i = 0; i < ids.size(); i++) {
            glm::vec3 p = at;
            if (i > 0) {
                float ang = 6.2831853f * (i / (float)ids.size()) + next01() * 0.8f;
                float rad = PACK_SPREAD * (0.7f + 0.6f * next01());
                p += glm::vec3(std::cos(ang) * rad, 0.0f, std::sin(ang) * rad);
            }
            if (Npc* m = spawn(ids[i], p, facing, seed + 101u * (uint32_t)i)) { m->home = at; made.push_back(m); }
        }
        return made;
    }

auto NpcManager::spawn(const std::string& typeId, glm::vec3 at, glm::vec3 facing, uint32_t seed) -> Npc* {
        registerBuiltinStates();
        if (!npcStates().has("routine")) npcStates().add("routine", [] { return std::make_unique<npcstates::Routine>(); });
        const NpcType* t = gNpcTypes.find(typeId);
        if (!t) return nullptr;
        auto n = std::make_unique<Npc>();
        n->type = t;
        n->typeId = typeId;
        n->animSet = gAnimSets.find(t->animSet);
        n->position = n->prevPosition = n->home = at;
        glm::vec2 f(facing.x, facing.z);
        f = glm::length(f) > 1e-4f ? glm::normalize(f) : glm::vec2(0, 1);
        n->facing = n->homeFacing = glm::vec3(f.x, 0, f.y);
        n->lookSeed = seed ? seed : 0x9e3779b9u ^ (uint32_t)(n->uuid * 2654435761u);   // the seed keeps its look across saves
        n->rng = n->lookSeed ^ 0x5bd1e995u;
        n->pack = Container(t->pack, t->loot, n->lookSeed ^ 0x27d4eb2fu);   // unread until searched
        if (const LookPreset* p = gNpcTypes.look(t->look)) { n->appearance = p->make(n->lookSeed); n->textureSet = p->textureSet; }
        else n->appearance = Appearance::random(n->lookSeed);
        n->name = t->name;
        n->faction = gFactions.find(t->faction);
        // a giant (look_scale): bigger every way, and heavier by the cube
        const float sc = n->appearance.scale;
        n->setBodyMass(BodyMass::bodyKgFor(n->appearance.build, n->appearance.heightVoxels, n->appearance.shoulders,
                                           n->appearance.chest, n->appearance.hips, n->appearance.limbs) * sc * sc * sc);
        if (sc != 1.0f) n->setScale(sc);
        n->mainWeapon = t->weapon;
        if (wield(*n, t->weapon)) {
            n->body.addGear(SEG_HAND_R, n->weaponWeight);
            n->mass = n->body.total();
        }
        n->maxHealth = n->health = t->health;
        n->maxStamina=n->stamina=t->stamina;
        n->openingHeavy=t->openingHeavy;
        n->offhandItem = t->offhand;
        if (uint16_t sid = t->offhand.empty() ? 0 : gItems.find(t->offhand)) {
            const ItemDef& s = gItems.get(sid);
            if (s.shield) n->setGuard(1.0f - s.shieldBlock, s.shieldCost, s.shieldArc, s.shieldParry, true);
            n->body.addGear(SEG_HAND_L, s.weight);
            n->mass = n->body.total();
        }
        applyBody(*n, *t);
        n->climb = t->climb;
        n->maxPoise = n->poise = t->poise * combat::POISE_SCALE;     // (npcs.toml values are before the scale)
        n->armor = t->armor;
        n->healthSeen = n->health;
        n->senseTimer = (float)(list.size() % 8) / (8.0f * brain::SENSE_HZ);   // staggered
        // patrol waypoints around home
        if (t->patrolPoints > 0) {
            float r = t->territoryRadius > 0.0f ? t->territoryRadius * 0.6f : 30.0f;
            float a0 = n->randRange(0.0f, 6.2832f);
            for (int i = 0; i < t->patrolPoints; i++) {
                float a = a0 + 6.2832f * i / t->patrolPoints;
                float rr = r * n->randRange(0.6f, 1.0f);
                n->patrol.push_back(at + glm::vec3(std::cos(a) * rr, 0, std::sin(a) * rr));
            }
        }
        list.push_back(std::move(n));
        return list.back().get();
    }

auto NpcManager::applyBody(Npc& n, const NpcType& t) -> void {
        if (t.bodyHeight > 0.0f) n.standHeight = n.height = t.bodyHeight;
        if (t.bodyWidth > 0.0f) n.hitRadius = t.bodyWidth * 0.5f;
        n.hitHeight = t.hitHeight;
        n.noRagdoll = !t.person();
        if (t.bodyKg > 0.0f) n.setBodyMass(t.bodyKg);
        n.groundAccel = t.accel > 0.0f ? t.accel : Human::GROUND_ACCEL;
        n.hop.on = t.hops;
        n.hop.every = t.hopEvery; n.hop.speed = t.hopSpeed; n.hop.height = t.hopHeight; n.hop.climb = t.hopClimb;
        n.hop.lungeSpeed = t.lungeSpeed; n.hop.lungeHeight = t.lungeHeight;
        if (t.chain.on() && !n.chain) {                      // a line of bones (entity/ChainBody.h), laid out behind it
            n.chain = std::make_shared<ChainBody>();
            n.chain->def = t.chain;
            n.chain->lay(n.position, glm::length(n.facing) > 1e-3f ? n.facing : glm::vec3(0, 0, 1));
            if (t.chain.land) n.viper = std::make_shared<Viper>(); else n.serpent = std::make_shared<Serpent>();
        }
        if (t.wisp.on && !n.wisp) n.wisp = std::make_shared<Wisp>();
        n.flier = t.flies; n.flySpeed = t.flySpeed; n.flyFast = t.flyFast;
        for (int i = 0; i < (int)spell::Element::COUNT; i++) n.resist[i] = t.resist[i];
        if (!t.person()) n.eyeHeight = std::max(1.0f, n.height - 1.0f);
    }

auto NpcManager::tick(float dt, IPhysics& physics, NpcWorld& world, const std::vector<Noise>& noises,
              const std::vector<glm::vec3>& players) -> void {
        for (auto& np : list) {
            Npc& n = *np;
            if (n.stormAge>=0 && !n.dead()) {
                n.prevPosition=n.position;
                n.velocity=glm::vec3(0);
                continue;
            }
            if (n.puppet) continue;                // driven from outside (a client's copy of a server's body)
            float near = 1e9f;
            for (const glm::vec3& p : players) near = std::min(near, glm::length(glm::vec2(p.x - n.position.x, p.z - n.position.z)));
            bool loaded = physics.columnLoaded((int)std::floor(n.position.x), (int)std::floor(n.position.z));
            Tier tier = (!loaded || near > LITE_RANGE) ? Tier::Frozen : near > FULL_RANGE ? Tier::Lite : Tier::Full;
            n.tier = (uint8_t)tier;
            if (tier == Tier::Frozen) { n.prevPosition = n.position; continue; }
            n.prevPosition = n.position;
            n.sinceHurt += dt;
            if (n.dead()) { n.deadFor += dt; }
            // damage since last tick
            if (n.healthSeen >= 0.0f && n.health < n.healthSeen) {
                NpcEvent e; e.kind = NpcEvent::Kind::Damaged; e.who = n.lastHitBy;
                if (Human* h = world.find(n.lastHitBy)) e.at = h->position;
                n.post(e);
                if (n.life.on) callForHelp(n, world);       // a villager: the guards come
                if (n.dead()) died(n, world);
            }
            n.healthSeen = n.health;
            if (n.type && n.type->healsAfter > 0.0f && !n.dead() && n.sinceHurt > n.type->healsAfter)
                n.health = n.healthSeen = n.maxHealth;
            if (n.ball && n.ball != n.uuid && !n.dead()) {         // (knotted in a ball of snakes, or on its way back to it: Simulation::ballTick)
                if (n.looseFor >= 0.0f) physics.moveHuman(n, n.intent, dt);
                n.intent.clearOneShots();
                continue;
            }
            if (n.swarm && !n.dead() && (n.swarm != n.uuid || n.swarmFight)) {     // (in a swarm of snakes: Simulation::swarmTick says where to)
                n.inbox.clear();
                if (!restingStill(n) || ((++n.restTicks + (uint32_t)n.uuid) % 30u) == 0u) physics.moveHuman(n, n.intent, dt);
                physics.stepRagdoll(n, dt);
                n.intent.clearOneShots();
                continue;
            }
            if (n.wisp && !n.dead()) {                             // (a will-o'-wisp: Simulation::wispTick says where to)
                n.inbox.clear();
                physics.moveHuman(n, n.intent, dt);
                n.intent.clearOneShots();
                continue;
            }
            if (n.serpent) { n.intent.clearOneShots(); continue; }     // (Simulation::serpentTick moves it)
            // senses
            n.senseTimer -= dt;
            if (n.senseTimer <= 0.0f && !n.dead()) {
                n.senseTimer += 1.0f / (tier == Tier::Full ? brain::SENSE_HZ : LITE_SENSE_HZ);
                brain::look(n, world);
            }
            if (!n.dead()) brain::hear(n, noises);
            // think, then move like any body
            std::string before = n.stateName;
            if (n.flier) n.intent.flyMove = glm::vec3(0.0f);
            n.roarLeft=std::max(0.f,n.roarLeft-dt);
            brain::think(n, world, dt);
            if (n.stormAge>=0 && !n.dead()) continue;
            if (n.flier && !n.dead()) flySteer(n, physics, world.now());
            if (before == "unavailable" && n.stateName != "unavailable") closedMenus.push_back(n.uuid);
            if (n.lying) { n.velocity = glm::vec3(0.0f); n.grounded = true; }   // in bed: held where it lies
            else if (restingStill(n) && ((++n.restTicks + (uint32_t)n.uuid) % 30u) != 0u) {
                // standing still on firm ground with nothing to do: the
                // body's physics is left out (it's the most of an idle
                // NPC's cost), but for a look every half second
            }
            else { n.restTicks = 0; physics.moveHuman(n, n.intent, dt); }
            physics.stepRagdoll(n, dt);
            n.intent.clearOneShots();
        }
        for (size_t i = 0; i < list.size();)
            if (list[i]->deadFor > (list[i]->pack.mayHoldItems() ? KEEP_LOOT_BODY : REMOVE_DEAD_AFTER) ||
                list[i]->fellOutOfWorld) list.erase(list.begin() + i);   // what it held (if unsearched: never rolled) goes with it
            else i++;
    }

auto NpcManager::flySteer(Npc& n, IPhysics& physics, float now) -> void {
        if (glm::dot(n.intent.flyMove, n.intent.flyMove) > 1e-6f) return;      // its fight steers it itself
        glm::vec3 m(n.intent.move.x, 0.0f, n.intent.move.y);
        float hover = n.type ? n.type->hover : 18.0f;
        int x = (int)std::floor(n.position.x), z = (int)std::floor(n.position.z), y0 = (int)std::floor(n.position.y);
        float wantY = n.position.y;
        for (int y = y0; y > y0 - 80; y--)
            if (physics.worldSolidAt(x, y, z)) { wantY = (float)(y + 1) + hover; break; }
        wantY += std::sin(now * 1.7f + (float)(n.uuid % 97)) * 1.5f;
        m.y = std::clamp((wantY - n.position.y) / 10.0f, -0.6f, 0.6f);
        // something solid ahead: up over it
        if (glm::length(glm::vec2(m.x, m.z)) > 0.1f) {
            glm::vec3 ahead = n.position + glm::normalize(glm::vec3(m.x, 0.0f, m.z)) * 8.0f;
            for (float h = 0.0f; h < n.height; h += 3.0f)
                if (physics.worldSolidAt((int)std::floor(ahead.x), (int)std::floor(ahead.y + h), (int)std::floor(ahead.z))) { m.y = 1.0f; break; }
        }
        n.intent.flyMove = m;
    }

auto NpcManager::restingStill(const Npc& n) -> bool {
        // (an attack asked for from a standstill must reach physics: the
        // archer's draw, a boss's swing, anything that attacks standing)
        return n.grounded && !n.dead() && n.intent.move == glm::vec2(0.0f) && !n.intent.jump && !n.intent.dodge &&
               !n.intent.attackLight && !n.intent.attackHeavy && !n.intent.special && !n.intent.useItem && !n.intent.guard &&
               glm::dot(n.velocity, n.velocity) < 1e-4f && n.hits.empty() && !n.attack.active() && !n.ragdoll.simulating() &&
               !n.flying && n.freeze == Human::Freeze::None;
    }

auto NpcManager::openMenu(Npc& n, EntityId player) -> bool {
        if (n.dead() || !n.hasState("unavailable")) return false;
        if (n.stateName == "combat" || n.stateName == "alert" || n.stateName == "flee") return false;
        NpcEvent e; e.kind = NpcEvent::Kind::MenuOpened; e.who = player;
        n.post(e);
        return true;
    }

auto NpcManager::save(const std::string& path) const -> void {
        std::ofstream f(path);
        f << "npcs 1\n";
        for (const auto& n : list) {
            if (n->dead() || (n->wisp && !n->wisp->led())) continue;      // (a wisp's echoes light up anew)
            f << n->typeId << " " << n->position.x << " " << n->position.y << " " << n->position.z << " "
              << n->home.x << " " << n->home.y << " " << n->home.z << " " << n->homeFacing.x << " " << n->homeFacing.z << " "
              << n->health << " " << n->lookSeed << " " << n->patrol.size();
            for (const auto& p : n->patrol) f << " " << p.x << " " << p.y << " " << p.z;
            if (n->spawner) f << " sp " << n->spawner;     // which spawner it belongs to
            if (n->roamGroup) f << " roam " << n->roamGroup;   // a roaming spawn (sim/Roaming.h)
            f << " id " << n->uuid;                        // its id, the same after a reload
            if (!n->name.empty() && n->type && n->name != n->type->name) {
                std::string nm = n->name;
                for (char& c : nm) if (c == ' ') c = '_';
                f << " name " << nm;
            }
            n->life.write(f);                              // a villager's places (" life …", last on the line)
            f << "\n";
            if (n->pack.opened() || n->pack.loot != (n->type ? n->type->loot : "")) n->pack.write(f, "p");   // its pack, once read
        }
    }

auto NpcManager::load(const std::string& path) -> int {
        std::ifstream f(path);
        std::string line;
        if (!std::getline(f, line) || line.rfind("npcs 1", 0) != 0) return 0;
        {   // saved ids first, so no NPC made while loading takes one
            std::ifstream scan(path);
            std::string l, w;
            while (std::getline(scan, l)) {
                std::istringstream ls(l);
                while (ls >> w) if (w == "id") { uint64_t id = 0; if (ls >> id) Entity::reserveId(id); }
            }
        }
        int count = 0;
        Npc* last = nullptr;
        while (std::getline(f, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.rfind("p.", 0) == 0) {                 // the pack of the NPC above
                size_t eq = line.find('=');
                if (last && eq != std::string::npos) last->pack.readLine(line.substr(0, eq), line.substr(eq + 1), "p");
                continue;
            }
            last = nullptr;
            std::istringstream s(line);
            std::string type; glm::vec3 pos, home; glm::vec2 face; float health; uint32_t rng; size_t np;
            if (!(s >> type >> pos.x >> pos.y >> pos.z >> home.x >> home.y >> home.z >> face.x >> face.y >> health >> rng >> np)) continue;
            Npc* n = spawn(type, home, glm::vec3(face.x, 0, face.y), rng);
            if (!n) continue;
            n->position = n->prevPosition = pos;
            n->health = n->healthSeen = std::min(health, n->maxHealth);
            n->patrol.clear();
            for (size_t i = 0; i < np; i++) { glm::vec3 p; if (s >> p.x >> p.y >> p.z) n->patrol.push_back(p); }
            std::string tag;
            while (s >> tag) {
                if (tag == "sp") s >> n->spawner;
                else if (tag == "roam") s >> n->roamGroup;
                else if (tag == "id") {
                    uint64_t id = 0;
                    if (s >> id && id && !find(id)) { n->uuid = id; Entity::reserveId(id); }
                }
                else if (tag == "name") { s >> n->name; for (char& c : n->name) if (c == '_') c = ' '; }
                else if (tag == "life") n->life.read(s);
            }
            last = n;
            count++;
        }
        for (auto& n : list) n->pack.finishLoad();
        return count;
    }

auto NpcManager::callForHelp(Npc& hurt, NpcWorld& world) -> void {
        Human* attacker = world.find(hurt.lastHitBy);
        if (!attacker || attacker == &hurt) return;
        for (auto& o : list) {
            if (o.get() == &hurt || o->dead() || !o->hasState("combat") || o->uuid == attacker->uuid) continue;
            if (glm::length(o->position - hurt.position) > HELP_RANGE) continue;
            if (!world.friendly(*o, hurt)) continue;
            if (!world.hostile(*o, *attacker) &&
                std::find(o->grudges.begin(), o->grudges.end(), attacker->uuid) == o->grudges.end())
                o->grudges.push_back(attacker->uuid);
            NpcEvent e; e.kind = NpcEvent::Kind::SawEnemy; e.who = attacker->uuid; e.at = attacker->position;
            o->post(e);
        }
    }

auto NpcManager::died(Npc& dead, NpcWorld& world) -> void {
        for (auto& o : list) {
            if (o.get() == &dead || o->dead()) continue;
            if (glm::length(o->position - dead.position) > ALLY_DEATH_RANGE) continue;
            if (o->faction != dead.faction && !gFactions.friendly(gFactions.standing(o->faction, dead.faction))) continue;    // (not world.friendly: that's of the living)
            NpcEvent e; e.kind = NpcEvent::Kind::AllyDied; e.who = dead.uuid; e.at = dead.position;
            o->post(e);
        }
    }
