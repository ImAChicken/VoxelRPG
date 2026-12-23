// GameSession.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include <thread>
#include "GameSession.h"
#include "../game/StationLife.h"
#include "../world/Realm.h"

auto GameSession::begin(const std::string& name, bool dev) -> bool {
        close();
        if (!info.loadWorld(name, dev)) return false;
        path = info.getWorldPath();
        worldName = name;
        recovered = savestage::recover(path);
        if (!recovered.empty()) std::cout << name << ": " << recovered << "\n";
        return true;
    }

auto GameSession::beginNew(const std::string& name, uint64_t seed, GameMode mode, WorldType type, int size, int biome,
                  TerrainStyle terrain, const WorldGenParams& params, const FlatOptions& flat, bool dev) -> bool {
        close();
        if (type == WorldType::Slice2Glimmer) {          // (the Glimmer portal start: the first seed up with a Glimmer meadow, saved as the world's)
            const uint64_t s2 = slice2GlimmerSeed(seed);
            if (s2 != seed) std::cout << "Vertical Slice 2: seed " << seed << " has no Glimmer meadow; seed " << s2 << " does\n";
            seed = s2;
        }
        if (!info.createWorld(name, seed, mode, type, size, biome, terrain, params, flat, dev)) return false;
        path = info.getWorldPath();
        worldName = name;
        return true;
    }

auto GameSession::attach() -> void {
        world = std::make_unique<ChunkManager>(info.getWorldSize(), info.getWorldSize());
        sim.sizeXChunks = world->sizeX(); sim.sizeZChunks = world->sizeZ();
        physics = std::make_unique<VoxelPhysics>();
        physics->init(*world);
        editor = std::make_unique<WorldEditor>(*world);
        structs = std::make_unique<StructureManager>(*world, *editor, *gen);
        structs->log = log;
        structs->load(path);
        corruption.load(path);                         // (world/Corruption.h: none, or one begun here; a pocket's own)
        plans = std::make_unique<PlanManager>(*world, *editor, structs.get());
        plans->load(path + "/plans.dat");
        farms = std::make_unique<FarmStore>(*plans, *editor);
        farms->load(path + "/farms.dat");
        economy.load(path + "/economy.dat");
        editor->onEdit = [this](glm::ivec3 p, uint16_t id, const std::string& label) { if (plans) plans->noteEdit(p, id, label); };
        chests.worldSeed = (uint32_t)info.getSeed();
        chests.load(path);
        wood = std::make_unique<Woodcutting>();
        wood->load(path);
        ground = std::make_unique<GroundItems>();
        ground->load(path);
        ground->water = [this](int x, int y, int z) { return world && world->typeAtVoxel(x, y, z) == BLOCK_WATER; };
        ground->loaded = [this](int x, int z) { return world && world->isColumnLoaded(x, z); };
        wood->ground = ground.get();
        // a chest (anything with storage) that goes (broken,
        // removed, collapsed) spills what it held as pickups —
        // its loot rolled now if it was never opened
        structs->onRemoved = [this](const StructureInstance& si) {
            const StructureType* t = gStructures.get(si.type);
            glm::vec3 at = glm::vec3(si.origin) + glm::vec3(0.5f, 2.0f, 0.5f);
            for (auto& [item, n] : chests.take(si.id, t)) ground->drop(item, n, at, glm::vec3(0.0f));
        };
        // one a player builds starts empty (no loot from building
        // chests); a command or the world rolls its loot table
        structs->onPlaced = [this](const StructureInstance& si, EditSource src) {
            const StructureType* t = gStructures.get(si.type);
            if (ChestStore::holds(t) && (src == EditSource::Player || src == EditSource::Dev)) chests.makeEmpty(si.id, *t);
        };
        // bodies collide with fallen logs; raycasts hit them
        physics->setLooseSolids([this](int x, int y, int z) { return wood && wood->solidAt(x, y, z); });
        sim.attachWorld(physics.get(), wood.get(), ground.get());
        // the sky world: below its void you die (worldgen/SkyGenerator.h)
        if (auto* sky = dynamic_cast<const SkyGenerator*>(gen.get())) {
            if (auto* vp = dynamic_cast<VoxelPhysics*>(physics.get())) vp->setKillY(sky->voidY());
            sim.setVoidKills(true);
        }
        // portals: bodies cross them, and walk into the wall behind one
        sim.portals = &portals;
        if (auto* vp = dynamic_cast<VoxelPhysics*>(physics.get())) vp->setPassable([this](int x, int y, int z) { return portals.passable(x, y, z); });
        // NPCs open and shut doors (villagers going home)
        sim.doorHook = [this](uint32_t id, bool open, const std::function<bool(glm::ivec3)>& bodyBlocks) {
            StructureInstance* d = structs ? structs->get(id) : nullptr;
            if (!d) return false;
            if ((d->state != 0) == open) return true;
            return structs->toggleDoor(*d, EditSource::Script, bodyBlocks).empty();
        };
        // roaming spawns (sim/Roaming.h): on or off is the world's
        // setting; the world says what biome a spot is and whether
        // it's no place for one (water, near anything built, a villager)
        sim.roaming.enabled = info.getRoamingSpawns();
        peaceDue = true;                        // (keepPeace: the safe islands)
        sim.roaming.resetTimers();
        sim.roaming.worldSpawn = glm::vec3(gen->spawnPoint(world->sizeX(), world->sizeZ()));
        sim.roaming.hasWorldSpawn = true;
        sim.roaming.worldKey = worldTypeKey(info.getWorldType());
        sim.roaming.biomeAt = [this](int x, int z) {
            int e = gen ? (int)gen->column(x, z).eco : -1;
            return e == 255 ? -1 : e;
        };
        sim.roaming.spotBlocked = [this](glm::vec3 p) -> std::string {
            int x = (int)std::floor(p.x), y = (int)std::floor(p.y), z = (int)std::floor(p.z);
            for (int dy : { 0, -1, 1 }) {
                uint16_t id = world ? world->typeAtVoxel(x, y + dy, z) : 0;
                if (id == BLOCK_WATER || id == BLOCK_LAVA) return "in water";
            }
            float r = gRoaming.settings.safeRadius, r2 = r * r;
            for (const glm::vec3& b : built) {
                float dx = b.x - p.x, dz = b.z - p.z;
                if (dx * dx + dz * dz < r2) return "near something built";
            }
            for (auto& n : sim.npcs().all()) {
                if (n->dead() || !(n->life.on || n->typeId == "guard")) continue;
                float dx = n->position.x - p.x, dz = n->position.z - p.z;
                if (dx * dx + dz * dz < r2) return "near a villager";
            }
            return "";
        };
        if (int n = sim.npcs().load(path + "/npcs.dat")) std::cout << n << " NPCs loaded\n";
        // the world's village sites, and the ones already built
        sites = gen->villageSites();
        sitesBuilt.assign(sites.size(), false);
        {
            std::ifstream vf(path + "/villages.dat");
            int x, z;
            while (vf >> x >> z)
                for (size_t i = 0; i < sites.size(); i++)
                    if (sites[i].at == glm::ivec2(x, z)) sitesBuilt[i] = true;
        }
        // Revisit existing generated shops once after load, including pre-staff saves.
        pendingShops.clear();
        if(dynamic_cast<const CaribbeanGenerator*>(gen.get())) {
            structs->forEachInstance([&](const StructureInstance& si) {
                const auto* shell=structs->get(si.support);
                const auto* st=shell?structs->typeOf(*shell):nullptr;
                if(!st || st->fittings.empty()) return;
                for(size_t i=0;i<sites.size();++i) {
                    if(!sitesBuilt[i] || sites[i].name!=st->name ||
                       sites[i].at!=glm::ivec2(shell->origin.x,shell->origin.z)) continue;
                    for(const auto& fit:st->fittings)
                        if(si.type==gStructures.find(fit.piece)) pendingShops.push_back(si.id);
                    break;
                }
            });
        }
        // the sky world's bowl: what's been done there (sky.dat)
        sky = SkyState();
        trailRevision = -1; trailAt = -1.0f; trailPlaces.clear();
        {
            std::ifstream sf(path + "/sky.dat");
            std::string k;
            while (sf >> k) {
                if (k == "bonfire") sky.bonfire = true;
                else if (k == "king") { sf >> sky.kingId; sky.kingSpawned = true; }
                else if (k == "king_down") sky.kingDown = true;
                else if (k == "moon") { sf >> sky.moonId; sky.moonSpawned = true; }
                else if (k == "moon_down") sky.moonDown = true;
                else if (k == "home") sky.home = true;
                else if (k == "starter_bonfire") sky.starterBonfire = true;
                else if (k == "market") sky.market = true;
                else if (k == "bank_chest") sky.bankChest = true;
                else if (k == "trade_chest") sky.tradeChest = true;
                else if (k == "radio") sky.radio = true;
                else if (k == "cooking_pot") sky.cookingPot = true;
                else if (k == "valley") sf >> sky.valleyPlaced;
                else if (k == "slice") sf >> sky.slicePlaced;
                else if (k == "trail") {
                    trails::Live l; size_t n = 0;
                    sf >> l.key >> l.made >> l.down >> l.wait >> n;
                    for (size_t i = 0; i < n && i < 256; i++) { uint64_t id = 0; sf >> id; l.ids.push_back(id); }
                    if (sf) sky.trails.push_back(std::move(l));
                }
            }
        }
        // a Dungeon world: its markers come alive as players get to them
        dungeonRun.reset();
        if (auto* dg = dynamic_cast<const DungeonGenerator*>(gen.get()); dg && dg->generated()) {
            dungeonRun = std::make_unique<dungeon::Run>(*dg);
            dungeonRun->load(path);
        }
        std::ifstream tf(path + "/time.txt");
        float t; sim.day.time = (tf >> t) ? std::fmod(std::fabs(t), 1.0f) : 0.35f;
        int d; sim.day.day = (tf >> d) ? std::max(0, d) : 0;
    }

auto GameSession::burstChest(uint32_t id) -> bool {
        if (!structs || !ground || ground->mirrored) return false;
        const StructureInstance* si = nullptr;
        structs->forEachInstance([&](const StructureInstance& s) { if (s.id == id) si = &s; });
        const StructureType* t = si ? gStructures.get(si->type) : nullptr;
        if (!t || !ChestStore::holds(t) || t->loot.empty()) return false;
        Container& c = chests.get(id, *t);
        if (c.opened() || c.loot.empty() || c.showcase) return false;   // (read before, built empty, or a shelf)
        Inventory& inv = c.read();                                       // its loot rolled now
        std::vector<std::pair<uint16_t, int>> finds;
        for (ItemStack& s : inv.slots) if (!s.empty()) { finds.push_back({ s.itemID, s.count }); s.clear(); }
        if (finds.empty()) return false;                                // (it rolled nothing: open it, empty)
        glm::vec3 lo(si->origin), hi(si->origin);
        { glm::ivec3 a, b; structs->bounds(*si, a, b); lo = glm::vec3(a); hi = glm::vec3(b) + 1.0f; }
        const glm::vec3 mid((lo.x + hi.x) * 0.5f, hi.y + 2.0f, (lo.z + hi.z) * 0.5f);
        const float r = 3.0f + 0.25f * (float)finds.size();
        for (size_t i = 0; i < finds.size(); i++) {                     // a ring round it, over the chest's top
            const float a = 6.2831853f * (float)i / (float)finds.size() + 0.4f;
            const glm::vec3 at = finds.size() == 1 ? mid : mid + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
            ground->drop(finds[i].first, finds[i].second, at, glm::vec3(0.0f), "treasure");
        }
        return true;
    }

auto GameSession::attachRemote(const std::string& cacheFolder) -> void {
        path = cacheFolder;
        chests.clear();
        plans = std::make_unique<PlanManager>(*world, *editor, structs.get());   // (its buildings' plans, read from Msg::Plans, never built from: without
                                                                                 //  this copy their roofs weren't drawn and the Build tab saw none of them)
        wood = std::make_unique<Woodcutting>();
        ground = std::make_unique<GroundItems>();
        ground->mirrored = true;                         // (the server's: Msg::Drops)
        wood->ground = ground.get();
        physics->setLooseSolids([this](int x, int y, int z) { return wood && wood->solidAt(x, y, z); });
        sim.attachWorld(physics.get(), wood.get(), ground.get());
        // a server's portals (its RealmState links): you cross here as you
        // do there, the same moment (main.cpp's remoteTick)
        sim.portals = &portals;
        if (auto* vp = dynamic_cast<VoxelPhysics*>(physics.get())) vp->setPassable([this](int x, int y, int z) { return portals.passable(x, y, z); });
        sim.roaming.enabled = false;            // the server spawns them
        sim.roaming.biomeAt = nullptr;
        sim.roaming.spotBlocked = nullptr;
    }

auto GameSession::tickFarms(float dt) -> void {
        if (!farms) return;
        farms->advanceTo(sim.day.day);
        if (structs) economy.work(sim.day.day, *farms, *plans, *structs, chests);   // each village's day: farms, baker, innkeeper
        if ((farmSync -= dt) > 0.0f) return;
        farmSync = 0.25f;
        farms->sync();
    }

auto GameSession::tickVillages(const std::vector<glm::vec3>& players, const std::function<void(const std::string&)>& say) -> void {
        if (!world || !structs || !editor || !gen) return;
        for (size_t i = 0; i < sites.size(); i++) {
            if (sitesBuilt[i]) continue;
            const glm::ivec2 at = sites[i].at;
            // Each coastal lot has its own persisted completion marker.
            if (auto* coast = dynamic_cast<const CaribbeanGenerator*>(gen.get())) {
                const uint16_t id = gStructures.find(sites[i].name);
                if (!id) continue;
                const auto& shape = gStructures.get(id)->shape(0,0);
                const glm::ivec2 lo = at - glm::ivec2(shape.anchor.x,shape.anchor.z);
                auto loaded = [&](int x,int z){ return world->isColumnLoaded(lo.x+x, lo.y+z); };
                if (!loaded(0,0) || !loaded(shape.size.x-1,0) || !loaded(0,shape.size.z-1) ||
                    !loaded(shape.size.x-1,shape.size.z-1)) continue;
                const glm::ivec3 pos(at.x, coast->baseY(at), at.y);
                if (!structs->checkPlace(id, pos, 0, false).empty()) continue;
                const bool lodging = CaribbeanGenerator::lodging(sites[i].name);
                const auto bed = gStructures.find(sites[i].name=="coast_hotel" ? "blue_bed" : "green_bed");
                const auto frame = gStructures.find("white_plaster_doorway_4");
                const auto door = gStructures.find("dark_ledged_door");
                const auto frameAt=[&](int room) {
                    return pos+CaribbeanGenerator::bedOffset(room)+glm::ivec3(8,0,25);
                };
                if (lodging) {
                    if (!bed || !frame || !door) continue;
                    bool clear = true;
                    for (int room=0; room<10; ++room)
                        if (!structs->checkPlace(bed,pos+CaribbeanGenerator::bedOffset(room),0,false).empty() ||
                            !structs->checkPlace(frame,frameAt(room),0,false,nullptr,"h=27").empty() ||
                            !structs->checkPlace(door,frameAt(room)+glm::ivec3(1,0,0),0,false).empty()) clear=false;
                    if (!clear) continue;
                }
                auto* shell = structs->place(id, pos, 0, EditSource::Script, 0);
                if (!shell) continue;
                const uint32_t support = shell->id;
                if (lodging) for (int room=0; room<10; ++room) {
                    structs->place(bed,pos+CaribbeanGenerator::bedOffset(room),0,EditSource::Script,support);
                    auto* jamb = structs->place(frame,frameAt(room),0,EditSource::Script,support,"h=27");
                    if (jamb) structs->place(door,frameAt(room)+glm::ivec3(1,0,0),0,EditSource::Script,jamb->id);
                }
                else if (sites[i].name=="coast_ice" || sites[i].name=="coast_store" ||
                         sites[i].name=="coast_inn" || sites[i].name=="coast_repairs") {
                    const glm::ivec3 entrance=pos+glm::ivec3(shape.size.x/2-5,1,shape.size.z-9);
                    if (structs->checkPlace(door,entrance,0,false,nullptr,"h=21").empty())
                        structs->place(door,entrance,0,EditSource::Script,support,"h=21");
                }
                // what goes inside it (structures.toml fittings: the shops' counters)
                for (const StructureType::Fitting& f : gStructures.get(id)->fittings) {
                    const uint16_t fid = gStructures.find(f.piece);
                    const glm::ivec3 o = fid ? pos + f.at + gStructures.shape(fid, "", 0, f.rot).anchor : pos;   // (at: its low corner)
                    const std::string why = fid ? structs->checkPlace(fid, o, f.rot, false) : "no piece " + f.piece;
                    if (why.empty()) {
                        if(auto* station=structs->place(fid, o, f.rot, EditSource::Script, support))
                            pendingShops.push_back(station->id);
                    }
                    else std::cerr << sites[i].name << ": its " << f.piece << " didn't fit (" << why << ")\n";
                }
                sitesBuilt[i] = true;
                continue;
            }
            float nearest = 1e9f;
            glm::vec3 who(0.0f);
            for (const glm::vec3& p : players) {
                float d = glm::length(glm::vec2(p.x - at.x, p.z - at.y));
                if (d < nearest) { nearest = d; who = p; }
            }
            if (nearest > SITE_NEAR) continue;
            auto loaded = [&](int dx, int dz) { return world->isColumnLoaded(at.x + dx, at.y + dz); };
            const int R = SITE_REACH;
            if (!(loaded(0, 0) && loaded(R, 0) && loaded(-R, 0) && loaded(0, R) && loaded(0, -R) &&
                  loaded(R, R) && loaded(-R, -R) && loaded(R, -R) && loaded(-R, R))) continue;
            int y = terrain::groundLevel(*world, at.x, at.y, 400, 400);
            if (y < 0) continue;
            sitesBuilt[i] = true;
            // a few layouts (seeds, road lengths: hilly ground takes
            // shorter roads); the one with the most buildings is built
            village::Options vo;
            village::Plan vp;
            for (int attempt = 0; attempt < 6; attempt++) {
                village::Options o;
                o.seed = (uint32_t)info.getSeed() * 2654435761u + 977u * (uint32_t)(i + 1) + 7919u * (uint32_t)attempt;
                if (sites[i].small) { o.roads = 2 + attempt % 2; o.roadLen = 110 - 10 * (attempt / 2); o.lanes = 2; }
                else { o.roads = 3 + (int)(o.seed % 2); o.roadLen = 100 - 10 * (attempt / 2); }
                if (nearest < 160.0f) { o.keepClear = { (int)who.x, (int)who.z }; o.clearRadius = 15; }   // not on top of anyone
                village::pickPalette(o);
                village::Plan p = village::plan(*world, gBlueprints, glm::ivec3(at.x, y, at.y), o);
                if (attempt == 0 || p.lots.size() > vp.lots.size()) { vp = p; vo = o; }
                if (vp.lots.size() >= (sites[i].small ? 6u : 10u)) break;
            }
            village::Built vb = village::build(vp, *structs, *editor, &chests, vo, EditSource::Script);
            villagers::Populated pop = villagers::populate(vp, vb, *structs, *world, sim.npcs(), vo.seed);
            std::string line = sites[i].name + ": " + std::to_string(vb.buildings) + " buildings, " + std::to_string(pop.villagers) +
                               " villagers" + (pop.guards ? ", " + std::to_string(pop.guards) + " guards" : std::string());
            std::cout << "village built at " << at.x << " " << y << " " << at.y << ": " << line << " (" << vp.lots.size() << " lots, " << vp.roads.size()
                      << " roads" << (vb.failed ? ", " + std::to_string(vb.failed) + " didn't fit: " + vb.why : std::string()) << ")\n";
            if (say) say(line);
        }
        // Staffing is independent of station interaction. Only generated fittings
        // enter this queue. Never run the bed-based village population pass here.
        // (Once a second, not every frame: a shop whose worker has no room yet scans every structure. Claude)
        if (!pendingShops.empty() && ++shopCheck % 60 != 1) return;
        pendingShops.erase(std::remove_if(pendingShops.begin(),pendingShops.end(),[&](uint32_t id) {
            const auto* si=structs->get(id);
            const auto* t=si?structs->typeOf(*si):nullptr;
            if(!t || (t->station!="trade" && t->station!="bank")) return true;
            glm::ivec3 lo,hi;
            structs->bounds(*si,lo,hi);
            for(int x:{lo.x-7,hi.x+7}) for(int z:{lo.z-7,hi.z+7})
                if(!world->isColumnLoaded(x,z)) return false;
            const std::string role="vendor_"+(t->station=="bank"?std::string("bank"):t->trader);
            if(!gNpcTypes.find(role)) return true;
            auto assign=[&](Npc& n){
                glm::ivec3 gate{};
                int axis=0;
                if(!gen->gateSite(gate,axis)) return true;
                // The low bank chest invites a jump onto its lid. Staff it from
                // the aisle instead, including attendants from standing-only saves.
                if(t->station=="bank" && !n.life.on && villagers::standable(*world,hi.x+4,lo.y,(lo.z+hi.z)/2)) {
                    auto old=n.home;
                    n.home={hi.x+4.5f,float(lo.y),(lo.z+hi.z)/2+.5f};
                    n.homeFacing={-1,0,0};
                    if(n.position==old) n.position=n.prevPosition=n.home;
                }
                return villagers::assignShift(n,*si,sim.npcs(),*structs,*world,"coast_apartment",
                    [&](VillageLife& life){villagers::resortRoads(life,gate.x-CaribbeanGenerator::GATE_X);});
            };
            // Match home rather than current position so a fleeing worker keeps the post.
            for(const auto& n:sim.npcs().all()) if(n->typeId==role &&
                n->home.x>=lo.x-6 && n->home.x<=hi.x+6 && n->home.z>=lo.z-6 &&
                n->home.z<=hi.z+6 && std::abs(n->home.y-lo.y)<2.f)
                return assign(*n);
            int x=(lo.x+hi.x)/2,z=(lo.z+hi.z)/2;
            // Older shops have a very narrow gap behind the counter.
            for(glm::ivec2 spot:{glm::ivec2(x,lo.z-4),glm::ivec2(hi.x+4,z),glm::ivec2(lo.x-4,z)}) {
                if(!villagers::standable(*world,spot.x,lo.y,spot.y)) continue;
                glm::vec3 at(spot.x+.5f,float(lo.y),spot.y+.5f);
                if(auto* n=sim.npcs().spawn(role,at,{0,0,1},id))
                    return assign(*n);
                break;
            }
            return true;
        }),pendingShops.end());
    }

auto GameSession::tickSky(const std::vector<glm::vec3>& players, const std::function<void(const std::string&)>& say) -> void {
        const auto* sg = dynamic_cast<const SkyGenerator*>(gen.get());
        if (!sg || !world || !structs || !editor) return;
        const SkyGenerator::Sites& S = sg->bowlSites();
        if (!S.ok) return;
        auto nearAny = [&](glm::vec3 p, float r) {
            for (const glm::vec3& q : players) if (glm::length(glm::vec2(q.x - p.x, q.z - p.z)) < r) return true;
            return false;
        };
        auto loadedRound = [&](glm::vec3 p, int r) {
            return world->isColumnLoaded((int)p.x, (int)p.z) && world->isColumnLoaded((int)p.x + r, (int)p.z) &&
                   world->isColumnLoaded((int)p.x - r, (int)p.z) && world->isColumnLoaded((int)p.x, (int)p.z + r) &&
                   world->isColumnLoaded((int)p.x, (int)p.z - r);
        };
        // the bonfire
        if (!sky.bonfire && nearAny(S.bonfire, 400.0f) && loadedRound(S.bonfire, 16)) {
            uint16_t type = gStructures.find("bonfire");
            if (type) {
                int y = terrain::groundLevel(*world, (int)S.bonfire.x, (int)S.bonfire.z, 1000, 1000);
                if (y > 0) structs->place(type, glm::ivec3((int)S.bonfire.x, y, (int)S.bonfire.z), 0, EditSource::Script, 0);
            }
            sky.bonfire = true;
        }
        // the Mushroom King at the mine
        if (!sky.kingSpawned && nearAny(S.king, 360.0f) && loadedRound(S.king, 24)) {
            glm::vec3 face = glm::normalize(glm::vec3(-std::cos(S.mineAngle), 0.0f, -std::sin(S.mineAngle)));   // toward the bowl
            int y = terrain::groundLevel(*world, (int)S.king.x, (int)S.king.z, 1000, 1000);
            if (Npc* k = sim.npcs().spawn("mushroom_king", glm::vec3(S.king.x, (float)std::max(y, 1), S.king.z), face)) {
                sky.kingId = k->uuid;
                sky.kingSpawned = true;
            }
        }
        // he's fallen: the boards come down
        if (sky.kingSpawned && !sky.kingDown) {
            Npc* k = sim.npcs().find(sky.kingId);
            if (!k || k->dead()) {
                sky.kingDown = true;
                EditBatch b; b.source = EditSource::Script; b.label = "the mine opens"; b.undoable = false;
                for (int x = S.sealLo.x; x <= S.sealHi.x; x++)
                for (int y = S.sealLo.y; y <= S.sealHi.y; y++)
                for (int z = S.sealLo.z; z <= S.sealHi.z; z++)
                    if (world->typeAtVoxel(x, y, z) == BLOCK_PLANKS && y > S.sealLo.y) b.set(x, y, z, BLOCK_AIR);
                editor->submit(std::move(b));
                if (say) say("The Mushroom King falls. The boards across the mine come down.");
            }
        }
    }

auto GameSession::tickCoast() -> void {
        const auto* c = dynamic_cast<const CaribbeanGenerator*>(gen.get());
        glm::ivec3 at;
        if (coastFire || !c || !world || !structs || !c->bonfireAt(at)) return;
        for (int dz : { -10, 0, 10 }) for (int dx : { -10, 0, 10 }) if (!world->isColumnLoaded(at.x + dx, at.z + dz)) return;
        coastFire = true;                                     // (looked at once each time it's opened)
        const uint16_t type = gStructures.find("bonfire");
        bool there = false;
        structs->forEachInstance([&](const StructureInstance& si) { there = there || (si.type == type && glm::length(glm::vec3(si.origin - at)) < 24.0f); });
        if (type && !there && !structs->place(type, at, 0, EditSource::Script, 0)) std::cerr << "Caribbean island: the bonfire didn't fit\n";
    }

auto GameSession::tickStarter() -> void {
        tickCoast();                                          // (the other safe island, on the same calls)
        const auto* sg = dynamic_cast<const StarterGenerator*>(gen.get());
        if (!sg || !world || !structs || !editor || !plans || !sg->places().ok) return;
        if (sky.home && sky.starterBonfire && sky.market && sky.bankChest && sky.tradeChest && sky.radio && sky.cookingPot) return;
        auto loadedRound = [&](glm::ivec3 p, int r) {
            return world->isColumnLoaded(p.x, p.z) && world->isColumnLoaded(p.x + r, p.z) && world->isColumnLoaded(p.x - r, p.z) &&
                   world->isColumnLoaded(p.x, p.z + r) && world->isColumnLoaded(p.x, p.z - r);
        };
        const glm::ivec3 b = sg->bonfireAt(), h = sg->homeAt();
        if (!sky.starterBonfire && loadedRound(b, 8)) {
            if (uint16_t type = gStructures.find("bonfire"))
                structs->place(type, glm::ivec3(b.x, b.y, b.z), 0, EditSource::Script, 0);
            sky.starterBonfire = true;
        }
        if (!sky.home && loadedRound(h, 40)) {
            homegen::Options ho;
            ho.kind = homegen::Kind::Single; ho.lot = 0; ho.tries = 30;
            ho.seed = (uint32_t)(info.getSeed() * 2654435761u) ^ 0x5EEDu;
            homegen::Result res = homegen::generate(ho);
            if (!res.homes.empty()) {
                const homegen::Home home = homegen::turned(res.homes[0], 3);         // its front to the east: the lake
                const int G = plan::GRID;
                const glm::ivec3 origin(h.x - home.W * G / 2, h.y, h.z - home.H * G / 2);
                int furniture = 0;
                uint32_t id = homegen::build(home, origin, sg->places().palette, *plans, structs.get(), &furniture);
                std::cout << "Starter island: the home " << (id ? "built" : "failed") << " (" << furniture << " furnishings)\n";
                // the bank chest: the first free spot on its ground floor
                if (const plan::Plan* p = id ? plans->get(id) : nullptr)
                    if (uint16_t chestT = gStructures.find("bank_chest")) {
                        const int fy = p->levelY(0);
                        const int w = home.W * G, d = home.H * G;
                        for (int z = origin.z + 5; z <= origin.z + d - 14 && !sky.bankChest; z += 3)
                            for (int x = origin.x + w - 18; x >= origin.x + 5 && !sky.bankChest; x -= 3)
                                for (int rot = 0; rot < 4 && !sky.bankChest; rot++)
                                    if (structs->checkPlace(chestT, { x, fy, z }, rot, false).empty() &&
                                        structs->place(chestT, { x, fy, z }, rot, EditSource::Script, 0))
                                        sky.bankChest = true;
                        if (!sky.bankChest) std::cout << "Starter island: no room for the bank chest in the home\n";
                    }
            }
            sky.home = true;
            sky.bankChest = true;                                   // (tried once)
        }
        // the fish market, on the grass by the lake south of the dock
        if (!sky.market) {
            const glm::vec2 m = sg->marketSpot();
            const glm::ivec3 at((int)m.x, 0, (int)m.y);
            if (loadedRound(at, 24)) {
                if (uint16_t t = gStructures.find("fish_market")) {
                    const int y = sg->getSurfaceY(at.x, at.z);
                    if (!structs->place(t, glm::ivec3(at.x, y, at.z), 0, EditSource::Script, 0))
                        std::cout << "Starter island: the fish market didn't fit\n";
                }
                sky.market = true;
            }
        }
        // a trade chest beside the fish market (on the dry side: the first spot it fits)
        if (!sky.tradeChest && sky.market) {
            const glm::vec2 m = sg->marketSpot();
            const glm::ivec3 at((int)m.x, 0, (int)m.y);
            if (loadedRound(at, 40)) {
                if (uint16_t t = gStructures.find("trade_chest")) {
                    bool done = false;
                    for (glm::ivec2 o : { glm::ivec2(33, 4), glm::ivec2(-14, 4), glm::ivec2(10, 22), glm::ivec2(33, 14), glm::ivec2(-14, 14) }) {
                        const glm::ivec3 p(at.x + o.x, 0, at.z + o.y);
                        const int y = sg->getSurfaceY(p.x, p.z);
                        if (structs->place(t, glm::ivec3(p.x, y, p.z), 0, EditSource::Script, 0)) { done = true; break; }
                    }
                    if (!done) std::cout << "Starter island: the trade chest didn't fit\n";
                }
                sky.tradeChest = true;
            }
        }
        // a radio by the bonfire (pair the MP3 player with it: game/MusicPlayer.h)
        if (!sky.radio && sky.starterBonfire) {
            const glm::ivec3 b = sg->bonfireAt();
            if (loadedRound(b, 24)) {
                if (uint16_t t = gStructures.find("radio")) {
                    bool done = false;
                    for (glm::ivec2 o : { glm::ivec2(-12, -4), glm::ivec2(12, -4), glm::ivec2(-12, 6), glm::ivec2(12, 6), glm::ivec2(0, -14) }) {
                        const glm::ivec3 p(b.x + o.x, 0, b.z + o.y);
                        if (structs->place(t, glm::ivec3(p.x, sg->getSurfaceY(p.x, p.z), p.z), 0, EditSource::Script, 0)) { done = true; break; }
                    }
                    if (!done) std::cout << "Starter island: the radio didn't fit\n";
                }
                sky.radio = true;
            }
        }
        // a cooking pot by the bonfire (game/Cooking.h: broth and stews from the catch;
        // Eddie, 2026-12-03: "make sure one spawns on the main island"). An island made
        // before it gets one too, the first time it's loaded since
        if (!sky.cookingPot && sky.starterBonfire) {
            const glm::ivec3 b = sg->bonfireAt();
            if (loadedRound(b, 24)) {
                if (uint16_t t = gStructures.find("cooking_pot")) {
                    bool done = false;
                    for (glm::ivec2 o : { glm::ivec2(-4, 10), glm::ivec2(6, 10), glm::ivec2(-14, 0), glm::ivec2(4, -14), glm::ivec2(14, -10), glm::ivec2(-14, 12) }) {
                        const glm::ivec3 p(b.x + o.x, 0, b.z + o.y);
                        if (structs->place(t, glm::ivec3(p.x, sg->getSurfaceY(p.x, p.z), p.z), 0, EditSource::Script, 0)) {
                            std::cout << "Starter island: the cooking pot at " << p.x << " " << p.z << "\n";
                            done = true; break;
                        }
                    }
                    if (!done) std::cout << "Starter island: the cooking pot didn't fit\n";
                }
                sky.cookingPot = true;
            }
        }
    }

auto GameSession::tickValley(const std::vector<glm::vec3>& players) -> void {
        tickSlice(players);                                  // (the Vertical Slice's places, on the same calls)
        const auto* vg = dynamic_cast<const ValleyGenerator*>(gen.get());
        if (!vg || !world || !structs) return;
        const auto& list = vg->sites();
        for (size_t i = 0; i < list.size() && i < 32; i++) {
            if (sky.valleyPlaced & (1u << i)) continue;
            const ValleyGenerator::Site& st = list[i];
            bool near = false;
            for (const glm::vec3& q : players) near = near || glm::length(glm::vec2(q.x - st.at.x, q.z - st.at.z)) < 260.0f;
            if (!near) continue;
            const int r = 16;
            if (!(world->isColumnLoaded(st.at.x, st.at.z) && world->isColumnLoaded(st.at.x + r, st.at.z) && world->isColumnLoaded(st.at.x - r, st.at.z) &&
                  world->isColumnLoaded(st.at.x, st.at.z + r) && world->isColumnLoaded(st.at.x, st.at.z - r))) continue;
            const char* what = ValleyGenerator::siteStructure(st);
            if (vg->isPlanned() && i < vg->plannedSites().size()) {
                // planned: its voxels came with its chunks; make its record (what lives
                // there: its spawner) if it still stands. Broken up before you got here:
                // left as it is, never put back (destroyed stays destroyed)
                const ValleyGenerator::Planned& p = vg->plannedSites()[i];
                const bool stands = p.type && structs->adopt(p.type, p.origin, 0);
                std::cout << "River Valley: the " << what << " (" << ValleyGenerator::tierName(st.tier) << ") "
                          << (stands ? "stands at " : "is gone from ") << p.origin.x << " " << p.origin.y << " " << p.origin.z << "\n";
                sky.valleyPlaced |= 1u << i;
                continue;
            }
            if (uint16_t t = gStructures.find(what)) {
                bool done = false;
                for (glm::ivec2 o : { glm::ivec2(0, 0), glm::ivec2(4, 0), glm::ivec2(-4, 0), glm::ivec2(0, 4), glm::ivec2(0, -4), glm::ivec2(6, 6), glm::ivec2(-6, -6) }) {
                    const glm::ivec3 p(st.at.x + o.x, 0, st.at.z + o.y);
                    if (structs->place(t, glm::ivec3(p.x, gen->getSurfaceY(p.x, p.z), p.z), 0, EditSource::Script, 0)) { done = true; break; }
                }
                std::cout << "River Valley: the " << what << " (" << ValleyGenerator::tierName(st.tier) << ") " << (done ? "at " : "didn't fit at ")
                          << st.at.x << " " << st.at.y << " " << st.at.z << "\n";
            }
            sky.valleyPlaced |= 1u << i;
        }
    }

auto GameSession::tickSlice(const std::vector<glm::vec3>& players) -> void {
        const auto* sg = dynamic_cast<const SliceGenerator*>(gen.get());
        if (!sg || !world || !structs) return;
        tickKing(*sg, players);
        tickMoon(*sg, players);
        tickTrails(*sg, players);
        const auto& list = sg->placeSites();
        for (size_t i = 0; i < list.size() && i < 32; i++) {
            if (sky.slicePlaced & (1u << i)) continue;
            const SliceGenerator::Site& st = list[i];
            bool close = false;
            for (const glm::vec3& q : players) close = close || glm::length(glm::vec2(q.x - st.at.x, q.z - st.at.z)) < 260.0f;
            if (!close) continue;
            const int r = 16;
            if (!(world->isColumnLoaded(st.at.x, st.at.z) && world->isColumnLoaded(st.at.x + r, st.at.z) && world->isColumnLoaded(st.at.x - r, st.at.z) &&
                  world->isColumnLoaded(st.at.x, st.at.z + r) && world->isColumnLoaded(st.at.x, st.at.z - r))) continue;
            if (SliceGenerator::isKing(st)) {                // (a wide one: all of it loaded, corners too)
                bool all = editor != nullptr;
                for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) all = all && world->isColumnLoaded(st.at.x + dx * (st.r + 30), st.at.z + dz * (st.r + 30));
                if (!all) continue;
            }
            const char* what = SliceGenerator::siteStructure(st);
            bool done = false;
            if (st.kind == SliceGenerator::Site::Shack && gBlueprints.find("fishing_shack")) {
                what = "fishing_shack";
                done = placeShack(*sg, st);
            } else if (std::string(what) == "bandit_tower") {
                done = placeTower(*sg, st);
            } else if (SliceGenerator::isKing(st)) {
                placeClearing(*sg, st);
                done = true;
            } else if (uint16_t t = gStructures.find(what))
                for (glm::ivec2 o : { glm::ivec2(0, 0), glm::ivec2(3, 0), glm::ivec2(-3, 0), glm::ivec2(0, 3), glm::ivec2(0, -3) }) {
                    const glm::ivec3 p(st.at.x + o.x, 0, st.at.z + o.y);
                    if (structs->place(t, glm::ivec3(p.x, gen->getSurfaceY(p.x, p.z), p.z), 0, EditSource::Script, 0)) { done = true; break; }
                }
            std::cout << "Vertical Slice: the " << what << " " << st.index << (done ? " at " : " didn't fit at ")
                      << st.at.x << " " << st.at.y << " " << st.at.z << "\n";
            sky.slicePlaced |= 1u << i;
        }
    }

auto GameSession::tickKing(const SliceGenerator& sg, const std::vector<glm::vec3>& players) -> void {
        if (sky.kingDown) return;
        if (sky.kingSpawned) {                               // beaten: never again here
            const Npc* k = sim.npcs().find(sky.kingId);
            if (!k || k->dead()) sky.kingDown = true;
            return;
        }
        for (const SliceGenerator::Site& st : sg.placeSites()) {
            if (!SliceGenerator::isKing(st)) continue;
            bool close = false;
            for (const glm::vec3& q : players) close = close || glm::length(glm::vec2(q.x - st.at.x, q.z - st.at.z)) < 260.0f;
            if (!close || !world->isColumnLoaded(st.at.x, st.at.z)) continue;
            const glm::vec2 g = sg.kingGate(st);
            if (Npc* k = sim.npcs().spawn("mushroom_king", glm::vec3(st.at.x + 0.5f, (float)gen->getSurfaceY(st.at.x, st.at.z), st.at.z + 0.5f), glm::vec3(g.x, 0.0f, g.y))) {
                sky.kingId = k->uuid;
                sky.kingSpawned = true;
            }
        }
    }

auto GameSession::tickMoon(const SliceGenerator& sg, const std::vector<glm::vec3>& players) -> void {
        if (sky.moonDown) return;
        if (sky.moonSpawned) {
            const Npc* m = sim.npcs().find(sky.moonId);
            if (!m || m->dead()) sky.moonDown = true;
            return;
        }
        glm::vec4 c;
        if (!sg.lakeCircle("mystery", c)) return;
        float near = 1e9f, wide = 0.0f;
        for (const glm::vec3& q : players) near = std::min(near, glm::length(glm::vec2(q.x - c.x, q.z - c.y)));
        if (near > 450.0f) return;
        // (its water round the middle all there, or it'd take the loaded half of it for the whole)
        for (int a = 0; a < 16; a++) {
            const float t = 6.2831853f * (float)a / 16.0f; float r = 0.0f;
            while (r < 256.0f && sg.lakeWaterAt("mystery", c.x + std::cos(t) * (r + 8.0f), c.y + std::sin(t) * (r + 8.0f))) r += 8.0f;
            if (!world->isColumnLoaded((int)(c.x + std::cos(t) * r), (int)(c.y + std::sin(t) * r))) return;
            wide = std::max(wide, r);
        }
        if (near > wide + 150.0f) return;
        // its middle's deepest water near enough
        glm::ivec2 at((int)c.x, (int)c.y); bool wet = false;
        for (int r = 0; r < (int)c.z && !wet; r += 8) for (int a = 0; a < 12 && !wet; a++) {
            const glm::ivec2 p((int)(c.x + std::cos(a * 0.5236f) * r), (int)(c.y + std::sin(a * 0.5236f) * r));
            if (sg.lakeWaterAt("mystery", (float)p.x, (float)p.y)) { at = p; wet = true; }
        }
        if (!wet) return;
        int y = gen->getSurfaceY(at.x, at.y);
        for (int k = 0; k < 90 && world->typeAtVoxel(at.x, y + 1, at.y) == BLOCK_WATER; k++) y++;
        if (Npc* m = sim.npcs().spawn("moon_serpent", glm::vec3(at.x + 0.5f, (float)y - 4.0f, at.y + 0.5f), glm::vec3(0, 0, 1))) {
            sky.moonId = m->uuid; sky.moonSpawned = true;
            std::cout << "The moon serpent: in the mystery lake at " << at.x << " " << y << " " << at.y << "\n";
        }
    }

auto GameSession::tickTrails(const SliceGenerator& sg, const std::vector<glm::vec3>& players) -> void {
        if (!trails::gTable.loaded) { trails::gTable.load(); trails::gTable.loaded = true; }   // (tried: no file, no groups)
        const float now = sim.now(), dt = trailAt < 0.0f ? 0.0f : now - trailAt;
        if (trailAt >= 0.0f && dt >= 0.0f && dt < 0.5f && trailRevision == trails::gTable.revision && trailResets == trails::gTable.resets) return;
        trailAt = now;
        if (trailRevision < 0) {
            trailList = trails::of(sg.map()); trailResets = trails::gTable.resets;
            sim.trailNear = [this](glm::vec3 p) { float best = 1e9f, a, b; for (const trails::Trail& t : trailList) best = std::min(best, t.nearest({ p.x, p.z }, a, b)); return best; };
        }
        if (trailRevision != trails::gTable.revision) {
            trailPlaces = trails::resolve(trails::gTable, trailList, worldTypeKey(info.getWorldType()));
            trailRevision = trails::gTable.revision;
        }
        // gone from the table, or changed in it (or all of them asked back): theirs go
        auto dismiss = [&](const trails::Live& l) {
            sim.npcs().removeIf([&](const Npc& n) { return !n.dead() && std::find(l.ids.begin(), l.ids.end(), n.uuid) != l.ids.end(); });
        };
        const bool reset = trailResets != trails::gTable.resets;
        trailResets = trails::gTable.resets;
        for (size_t i = 0; i < sky.trails.size();) {
            const trails::Live& l = sky.trails[i];
            bool same = !reset;
            if (same) { same = false; for (const trails::Placed& p : trailPlaces) same = same || (p.key == l.key && p.made == l.made); }
            if (same) { i++; continue; }
            dismiss(l);
            sky.trails.erase(sky.trails.begin() + (std::ptrdiff_t)i);
        }
        const float S = 24.0f;
        const bool night = sim.roaming.isNight(sim.day.time * 24.0f);
        for (const trails::Placed& p : trailPlaces) {
            if (p.spawn->night && !night) {                      // gone with the dawn (beaten ones wait out their time as ever)
                for (size_t i = 0; i < sky.trails.size(); i++)
                    if (sky.trails[i].key == p.key && !sky.trails[i].down) { dismiss(sky.trails[i]); sky.trails.erase(sky.trails.begin() + (std::ptrdiff_t)i); break; }
                if (std::none_of(sky.trails.begin(), sky.trails.end(), [&](const trails::Live& l) { return l.key == p.key; })) continue;
            }
            float near = 1e9f;
            for (const glm::vec3& q : players) near = std::min(near, glm::length(glm::vec2(q.x, q.z) - p.pos));
            auto it = std::find_if(sky.trails.begin(), sky.trails.end(), [&](const trails::Live& l) { return l.key == p.key; });
            if (it != sky.trails.end()) {
                if (!it->down) {
                    bool up = false;
                    for (uint64_t id : it->ids) if (const Npc* n = sim.npcs().find(id)) up = up || !n->dead();
                    if (!up) { it->down = true; it->wait = p.spawn->respawn; }
                } else if (p.spawn->respawn > 0.0f) {
                    it->wait = std::max(0.0f, it->wait - std::max(dt, 0.0f));
                    if (it->wait <= 0.0f && near > TRAIL_UNSEEN) sky.trails.erase(it);
                }
                continue;
            }
            if (near > TRAIL_WAKE) continue;
            bool loaded = true;
            for (float dz : { -S, S }) for (float dx : { -S, S }) loaded = loaded && world->isColumnLoaded((int)(p.pos.x + dx), (int)(p.pos.y + dz));
            if (!loaded) continue;
            trails::Live l; l.key = p.key; l.made = p.made;
            uint32_t rng = p.made ^ (uint32_t)info.getSeed() * 2654435761u;
            auto roll = [&] { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 16777216.0f; };
            // a spot each: dry, about level with the group's, clear to stand in
            const int cy = sg.getSurfaceY((int)p.pos.x, (int)p.pos.y);
            const glm::vec3 home(p.pos.x, (float)cy, p.pos.y);
            int count = 0, i = 0;
            for (auto& [id, n] : p.spawn->npcs) count += n;
            for (auto& [id, n] : p.spawn->npcs)
                for (int k = 0; k < n; k++, i++) {
                    glm::vec3 at = home;
                    for (int tries = 0; tries < 16; tries++) {
                        const float a = 6.2831853f * ((float)i / (float)count + roll() * 0.12f + (float)tries * 0.37f);
                        const float r = count == 1 && tries == 0 ? 0.0f : p.spawn->spread * (0.6f + 0.7f * roll()) * (1.0f + (float)tries * 0.1f);
                        const int x = (int)std::floor(p.pos.x + std::cos(a) * r), z = (int)std::floor(p.pos.y + std::sin(a) * r);
                        const TerrainColumn c = sg.column(x, z);
                        if (c.waterLevel > c.ground || std::abs(c.ground - cy) > 5) continue;
                        const int y = sg.getSurfaceY(x, z);
                        bool clear = true;
                        for (int yy = y + 1; yy < y + 12 && clear; yy += 2) for (int dz = -3; dz <= 3 && clear; dz += 3) for (int dx = -3; dx <= 3 && clear; dx += 3)
                            clear = !gRegistry.get(world->typeAtVoxel(x + dx, yy, z + dz)).isSolid();
                        if (!clear) continue;
                        at = glm::vec3((float)x + 0.5f, (float)y, (float)z + 0.5f);
                        break;
                    }
                    const float f = roll() * 6.2831853f;
                    const NpcType* ty = gNpcTypes.find(id);
                    glm::vec3 to(std::cos(f), 0.0f, std::sin(f));
                    if (ty && ty->wisp.on) { const float s = p.spawn->side < 0.0f ? -1.0f : 1.0f; to = glm::vec3(-p.way.y * s, 0.0f, p.way.x * s); at.y += ty->hover; }   // (a wisp leads away from the trail)
                    if (Npc* m = sim.npcs().spawn(id, at, to, rng)) { m->home = home; l.ids.push_back(m->uuid); }
                    else std::cerr << "trail_spawns.toml: no such npc \"" << id << "\" (" << p.key << ")\n";
                }
            sky.trails.push_back(std::move(l));
        }
    }

auto GameSession::placeClearing(const SliceGenerator& sg, const SliceGenerator::Site& st) -> void {
        auto id = [](const char* n) { const int b = gRegistry.getIDByName(n); return (uint16_t)std::max(0, (int)b); };
        const uint16_t CAP[3] = { id("glowcap_blue"), id("glowcap_blue"), id("glowcap_green") }, STEM = id("shroom_stem"),
                       STONE = id("moss_stone"), SMALL[2] = { id("glow_mushroom"), id("mushroom_brown") };
        uint32_t rng = (uint32_t)info.getSeed() * 2654435761u + 40503u;
        auto next = [&] { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 16777216.0f; };
        const glm::vec2 c((float)st.at.x, (float)st.at.z), gate = sg.kingGate(st);
        const float way = std::atan2(gate.y, gate.x);
        EditBatch b; b.source = EditSource::Script; b.label = "the king's clearing"; b.undoable = false;
        auto put = [&](int x, int y, int z, uint16_t v) { if (v && world->typeAtVoxel(x, y, z) == BLOCK_AIR) b.set(x, y, z, v); };
        auto foot = [&](glm::vec2 p) { return glm::ivec3((int)std::floor(p.x), gen->getSurfaceY((int)std::floor(p.x), (int)std::floor(p.y)), (int)std::floor(p.y)); };
        // the giant mushrooms: big and small turn about, none across the way in
        const int N = 20;
        for (int i = 0; i < N; i++) {
            const float a = way + 0.42f + (6.2831853f - 0.84f) * ((float)i + 0.5f + (next() - 0.5f) * 0.5f) / (float)N;
            const bool big = (i & 1) == 0;
            const glm::ivec3 f = foot(c + glm::vec2(std::cos(a), std::sin(a)) * ((float)st.r + (big ? 10.0f : 3.0f) + next() * 5.0f));
            const int H = big ? 24 + (int)(next() * 16.0f) : 9 + (int)(next() * 8.0f), sr = big ? 2 : 1;
            const float R = big ? 10.0f + next() * 4.0f : 5.0f + next() * 2.0f, D = R * 0.62f;
            const uint16_t cap = CAP[(int)(next() * 2.999f)];
            const glm::vec2 bend((next() - 0.5f) * 0.16f, (next() - 0.5f) * 0.16f);      // (each leans its own way)
            auto mid = [&](int y) { return glm::ivec2(f.x + (int)std::lround(bend.x * (float)y), f.z + (int)std::lround(bend.y * (float)y)); };
            for (int y = -3; y < H; y++)
                for (int dz = -sr; dz <= sr; dz++) for (int dx = -sr; dx <= sr; dx++)
                    if (dx * dx + dz * dz <= sr * sr + 1) put(mid(y).x + dx, f.y + y, mid(y).y + dz, STEM);
            const glm::ivec2 top = mid(H);
            for (int y = 0; y <= (int)D; y++) {              // the cap: a dome 2 thick, its rim turned down
                const float r = R * std::sqrt(std::max(0.0f, 1.0f - (float)(y * y) / (D * D))), in = y == 0 ? 0.0f : R * std::sqrt(std::max(0.0f, 1.0f - (float)((y + 2) * (y + 2)) / (D * D))) - 1.0f;
                const int q = (int)std::ceil(r);
                for (int dz = -q; dz <= q; dz++) for (int dx = -q; dx <= q; dx++) {
                    const float l = std::sqrt((float)(dx * dx + dz * dz));
                    if (l > r) continue;
                    if (y == 0 && l > R - 2.0f) put(top.x + dx, f.y + H - 1, top.y + dz, cap);
                    if (l >= in) put(top.x + dx, f.y + H + y, top.y + dz, y == 0 && l < R - 2.0f ? STEM : cap);
                }
            }
        }
        // two standing stones at the way in
        for (float side : { -1.0f, 1.0f }) {
            const float a = way + side * 0.33f;
            const glm::ivec3 f = foot(c + glm::vec2(std::cos(a), std::sin(a)) * ((float)st.r + 4.0f));
            const int H = 22 + (int)(next() * 6.0f);
            for (int y = -3; y < H; y++) {
                const int w = y > H - 4 ? 1 : 2;
                for (int dz = -w; dz <= w; dz++) for (int dx = -w; dx <= w; dx++)
                    if (std::abs(dx) + std::abs(dz) < w * 2 || y < 2) put(f.x + dx, f.y + y, f.z + dz, STONE);
            }
        }
        // a fairy ring of little ones inside, and some strewn about
        for (int i = 0; i < 70; i++) {
            const bool ring = i < 44;
            const float a = ring ? 6.2831853f * (float)i / 44.0f : next() * 6.2831853f;
            const float r = ring ? (float)st.r - 8.0f + next() * 3.0f : (float)st.r * (0.35f + 0.55f * next());
            const glm::ivec3 f = foot(c + glm::vec2(std::cos(a), std::sin(a)) * r);
            put(f.x, f.y, f.z, SMALL[ring ? (i & 1) : 1]);
        }
        editor->submit(std::move(b));
        editor->flush();
    }

auto GameSession::planShack(const SliceGenerator& sg, const SliceGenerator::Site& st, const Blueprint& bp) const -> ShackPlan {
        ShackPlan P;
        const glm::vec2 toLake = sg.starterLakeMiddle() - glm::vec2((float)st.at.x, (float)st.at.z);
        P.out = std::fabs(toLake.x) > std::fabs(toLake.y) ? glm::ivec2(toLake.x > 0 ? 1 : -1, 0) : glm::ivec2(0, toLake.y > 0 ? 1 : -1);
        P.q = (dirIndex(P.out) - bp.front) & 3;            // (the front turned to face the lake)
        const glm::ivec3 sz = bp.sizeTurned(P.q);
        constexpr int SINK = 9;                            // (its foundation 1 ft out of the ground, as a village's)
        // down the shore from its site (by the ring road) to 8 voxels short of the water
        const int deep = P.out.x != 0 ? sz.x : sz.z;      // (the shack's depth along the way out)
        glm::ivec2 c(st.at.x, st.at.z);
        for (int d = 0; d <= 320; d += 2) {
            const glm::ivec2 q = glm::ivec2(st.at.x, st.at.z) + P.out * d;
            const TerrainColumn col = sg.column(q.x, q.y);
            if (col.waterLevel > col.ground) { c = glm::ivec2(st.at.x, st.at.z) + P.out * std::max(0, d - 8 - deep / 2); break; }
        }
        // its level: the ground's highest under it (cut down to it, never stood on stilts)
        int level = -1;
        for (int dz = -sz.z / 2; dz <= sz.z / 2; dz += 4) for (int dx = -sz.x / 2; dx <= sz.x / 2; dx += 4)
            level = std::max(level, sg.column(c.x + dx, c.y + dz).ground + 1);
        P.lo = glm::ivec3(c.x - sz.x / 2, level - SINK, c.y - sz.z / 2);
        P.floorY = P.lo.y + 12;                            // (the foundation's top: the floor you walk in on)
        // the door's side, its middle: where the pier starts
        const glm::ivec2 mid(P.lo.x + sz.x / 2, P.lo.z + sz.z / 2);
        P.door = mid;                                      // (then just outside the box, on the door's side)
        if (P.out.x > 0) P.door.x = P.lo.x + sz.x; else if (P.out.x < 0) P.door.x = P.lo.x - 1;
        if (P.out.y > 0) P.door.y = P.lo.z + sz.z; else if (P.out.y < 0) P.door.y = P.lo.z - 1;
        // out from the door to the water, and 12 ft past its edge (at most 120 voxels)
        for (int d = 0; d <= 120; d += 3) {
            const glm::ivec2 c = P.door + P.out * d;
            const TerrainColumn col = sg.column(c.x, c.y);
            if (col.waterLevel > col.ground + 1) { P.shore = d; break; }
        }
        P.pierLen = P.shore < 0 ? 0 : std::min(120, (P.shore + 36 + 2) / 3 * 3);
        return P;
    }

auto GameSession::placeShack(const SliceGenerator& sg, const SliceGenerator::Site& st) -> bool {
        const Blueprint* bp = gBlueprints.find("fishing_shack");
        if (!bp || !editor) return false;
        ShackPlan P = planShack(sg, st, *bp);
        BlueprintStyle style; style.sitePrep = true; style.sink = 0;
        auto placements = bp->plan(P.lo, P.q, &style);
        if (!Blueprint::check(*structs, placements, true).empty()) return false;
        std::string why;
        if (bp->paste(*structs, *editor, &chests, placements, EditSource::Script, &style, &why).empty()) return false;
        if (!why.empty()) std::cout << "Vertical Slice: the fishing shack: " << why << "\n";
        if (P.pierLen > 0) placePier(sg, P);
        // the fisherman, out on the pier a little way from the door (or at the door, no pier), facing the shack
        const glm::ivec2 at = P.door + P.out * (P.pierLen > 15 ? 15 : P.pierLen > 0 ? P.pierLen / 2 : 3);   // (clear of the door)
        sim.npcs().spawn("fisherman", glm::vec3((float)at.x + 0.5f, (float)P.floorY, (float)at.y + 0.5f),
                         glm::vec3((float)-P.out.x, 0.0f, (float)-P.out.y));
        return true;
    }

auto GameSession::placePier(const SliceGenerator& sg, const ShackPlan& P) -> void {
        const int W = 12, L = P.pierLen, top = P.floorY;              // (its top: the shack's floor)
        const glm::ivec2 side(-P.out.y, P.out.x);                     // (across the pier)
        auto world2 = [&](int across, int along) { return P.door + side * across + P.out * along; };
        // its box in the world, x and z
        glm::ivec2 a = world2(-W / 2, 0), b = world2(W / 2 - 1, L - 1);
        const glm::ivec2 lo2 = glm::min(a, b), hi2 = glm::max(a, b);
        // the ground cut down under it (never filled: the lake stays)
        terrain::FlattenOptions o;
        o.clearAbove = 24; o.maxFill = 0; o.feather = 0;
        o.keep = [this](glm::ivec3 p) { const StructureInstance* s = structs->instanceAt(p); return s && !s->natural; };
        editor->submit(terrain::flatten(*world, lo2, hi2, top - 3, o, EditSource::Script, "under the pier"));
        editor->flush();
        // the pieces, in the world's own frame (a blueprint unturned at the box's corner)
        Blueprint pier;
        pier.name = "pier"; pier.front = 2;
        pier.size = glm::ivec3(hi2.x - lo2.x + 1, 120, hi2.y - lo2.y + 1);
        const bool alongX = P.out.x != 0;
        const int floorLen = L, floorW = W;
        {   BlueprintPart f;
            f.type = "weathered_boards_floor_8";   // (the detailed boards, as the shack)
            PieceSpec ps; ps.w = alongX ? floorLen : floorW; ps.d = alongX ? floorW : floorLen;
            f.spec = ps.text();
            f.at = glm::ivec3(0, top - 2, 0); f.rot = 0;
            pier.parts.push_back(f); }
        for (int along = 3; along < L; along += 12)
            for (int across : { -W / 2, W / 2 - 3 }) {
                const glm::ivec2 c = world2(across, along);
                const TerrainColumn col = sg.column(c.x + 1, c.y + 1);
                const int base = std::min(col.ground + 1, top - 3) ;
                const int h = (top - 2) - base;
                if (h < 3) continue;
                BlueprintPart p;
                p.type = "wood_post";
                PieceSpec ps; ps.w = 3; ps.h = std::min(h, 90);
                p.spec = ps.text();
                const glm::ivec2 pl = glm::min(c, c + side * 2 + P.out * 2);
                p.at = glm::ivec3(pl.x - lo2.x, top - 2 - ps.h, pl.y - lo2.y); p.rot = 0;
                pier.parts.push_back(p);
            }
        BlueprintStyle style; style.sitePrep = false;
        auto placements = pier.plan(glm::ivec3(lo2.x, 0, lo2.y), 0, &style);
        {   // the lake's water out of the posts' way (a piece can't go where water is)
            EditBatch b; b.source = EditSource::Script; b.label = "the pier's posts"; b.undoable = false;
            b.onlyReplace = BLOCK_WATER;
            for (const BlueprintPlacement& pl : placements)
                if (pier.parts[pl.part].type == "wood_post")
                    for (int y = pl.lo.y; y <= pl.hi.y; y++) for (int z = pl.lo.z; z <= pl.hi.z; z++) for (int x = pl.lo.x; x <= pl.hi.x; x++)
                        b.set(x, y, z, BLOCK_AIR);
            editor->submit(std::move(b));
            editor->flush();
        }
        std::string why;
        auto made = pier.paste(*structs, *editor, nullptr, placements, EditSource::Script, &style, &why);
        std::cout << "Vertical Slice: the pier, " << L << " long, " << made.size() << " of " << placements.size() << " pieces"
                  << (why.empty() ? std::string() : " (" + why + ")") << "\n";
    }

auto GameSession::towerPlan() -> TowerPlan {
        TowerPlan T;
        using P = TowerPlan;
        Blueprint& b = T.bp;
        // (2026-12-12: the detailed materials: grey ashlar walls, paver floors, weathered board treads,
        // a river stone foundation; Eddie: "switch the structures to new materials")
        b.name = "bandit_tower"; b.display = "Bandit Tower"; b.front = 2;
        b.size = glm::ivec3(P::S, P::FOUND + P::STORIES * P::STORY + 2 + P::PARAPET, P::S);
        auto part = [&](const std::string& type, glm::ivec3 at, int rot, PieceSpec ps = PieceSpec()) {
            BlueprintPart p; p.type = type; p.at = at; p.rot = rot; p.spec = ps.text(); b.parts.push_back(p);
        };
        auto spec = [](int w, int h, int d = 0) { PieceSpec ps; ps.w = w; ps.h = h; ps.d = d; return ps; };
        // the foundation: its top the ground floor
        const int half = P::S / 2;                              // (36: two wall pieces a side)
        for (int k = 0; k < 4; k++)                             // (a foundation is at most 60 a side: four)
            part("river_stone_foundation", { (k & 1) * half, 0, (k >> 1) * half }, 0, spec(half, P::FOUND, half));
        for (int s = 0; s < P::STORIES; s++) {
            const int F = P::FOUND + s * P::STORY;              // this room's floor top
            for (int k = 0; k < 2; k++) {
                const int a = k * half;
                // the front (south): the ground floor's doorway, windows above
                const bool door = s == 0 && k == 1;        // (east of the stair's foot)
                // a wide doorway; tall slit windows (archers shoot out of them), sills at 6 ft
                auto win = [&]() { PieceSpec ps = spec(half, P::WALL); ps.openW = 12; ps.openH = 30; ps.sill = 15; return ps; };
                auto doorway = [&]() { PieceSpec ps = spec(half, P::WALL); ps.openW = 18; ps.openH = 33; return ps; };
                part(door ? "grey_ashlar_doorway_8" : s > 0 ? "grey_ashlar_window_8" : "grey_ashlar_wall_8", { a, F, P::S - 2 }, 0,
                     door ? doorway() : s > 0 ? win() : spec(half, P::WALL));
                part(s > 0 && k == 1 ? "grey_ashlar_window_8" : "grey_ashlar_wall_8", { a, F, 0 }, 0, s > 0 && k == 1 ? win() : spec(half, P::WALL));       // north
                part(s > 0 && k == 0 ? "grey_ashlar_window_8" : "grey_ashlar_wall_8", { 0, F, a }, 1, s > 0 && k == 0 ? win() : spec(half, P::WALL));       // west
                part(s > 0 && k == 1 ? "grey_ashlar_window_8" : "grey_ashlar_wall_8", { P::S - 2, F, a }, 1, s > 0 && k == 1 ? win() : spec(half, P::WALL)); // east
            }
            // lit: eight lantern posts in a ring, the middle left open to fight in (a light reaches 30 voxels,
            // LightBake.h: one on the ceiling would leave the floor dark)
            for (glm::ivec2 c : { glm::ivec2(22, 14), glm::ivec2(36, 14), glm::ivec2(50, 14), glm::ivec2(22, 36),
                                  glm::ivec2(50, 36), glm::ivec2(22, 58), glm::ivec2(36, 58), glm::ivec2(50, 58) }) {
                BlueprintPart l; l.type = "lantern_post"; l.at = { c.x, F, c.y }; l.rot = c.y < 36 ? 2 : 0; b.parts.push_back(l);
            }
            // the floor above (the last: the roof), with the stair's gap on this room's side
            const int top = F + P::WALL, sx = TowerPlan::stripX(s);
            const int r0 = P::STRIP_LO, r1 = P::STRIP_LO + P::STRIP_LEN;     // (the gap along z)
            if (sx == P::STRIP_LO) {          // west: the wall's top, the gap, the rest
                part("grey_pavers_floor_8", { 0, top, r0 }, 0, spec(3, 0, P::STRIP_LEN));
                part("grey_pavers_floor_8", { sx + P::STRIP_W, top, 0 }, 0, spec(P::S - sx - P::STRIP_W, 0, P::S));
                part("grey_pavers_floor_8", { 0, top, 0 }, 0, spec(sx + P::STRIP_W, 0, r0));
                part("grey_pavers_floor_8", { 0, top, r1 }, 0, spec(sx + P::STRIP_W, 0, P::S - r1));
            } else {                           // east, mirrored
                part("grey_pavers_floor_8", { P::S - 3, top, r0 }, 0, spec(3, 0, P::STRIP_LEN));
                part("grey_pavers_floor_8", { 0, top, 0 }, 0, spec(sx, 0, P::S));
                part("grey_pavers_floor_8", { sx, top, 0 }, 0, spec(P::S - sx, 0, r0));
                part("grey_pavers_floor_8", { sx, top, r1 }, 0, spec(P::S - sx, 0, P::S - r1));
            }
            // the stair: plank treads from the floor's far end up to the gap's near end
            for (int t = 1; t <= P::TREADS; t++)
                part("weathered_boards_floor_8", { sx, F + 3 * t - 2, r1 - 3 * t }, 0, spec(P::STRIP_W, 0, 3));
        }
        // the roof's parapet: a low wall round its edge
        const int R = P::FOUND + P::STORIES * P::STORY;          // the roof's top
        for (int k = 0; k < 2; k++) {
            const int a = k * half;
            part("grey_ashlar_wall_8", { a, R, 0 }, 0, spec(half, P::PARAPET));
            part("grey_ashlar_wall_8", { a, R, P::S - 2 }, 0, spec(half, P::PARAPET));
            part("grey_ashlar_wall_8", { 0, R, a }, 1, spec(half, P::PARAPET));
            part("grey_ashlar_wall_8", { P::S - 2, R, a }, 1, spec(half, P::PARAPET));
        }
        T.stash = glm::ivec3(P::S / 2 + 8, R, 8);
        // the crew: away from the stairs and the posts, facing the way in
        const int G = P::FOUND, F2 = G + P::STORY, F3 = G + 2 * P::STORY;
        T.crew = {
            { "bandit", { 30, G, 30 } }, { "bandit", { 50, G, 20 } }, { "bandit_shield", { 46, G, 50 } },          // the way in: swords behind a shield
            { "bandit_staff", { 34, F2, 20 } }, { "bandit_fist", { 30, F2, 48 } }, { "bandit_archer", { 20, F2, 10 } },   // quick ones, close in
            { "bandit_brute", { 36, F3, 36 } }, { "bandit_shield", { 26, F3, 20 } }, { "bandit_frost", { 46, F3, 60 } },   // the hammer, the ice behind it
            { "bandit_captain", { 36, R, 40 } }, { "bandit_archer", { 60, R, 60 } },
        };
        return T;
    }

auto GameSession::planTower(const SliceGenerator& sg, const SliceGenerator::Site& st, const Blueprint& bp) -> TowerSite {
        using P = TowerPlan;
        TowerSite W;
        float best = 1e30f;
        for (glm::ivec2 d : { glm::ivec2(0, -1), glm::ivec2(1, 0), glm::ivec2(0, 1), glm::ivec2(-1, 0) }) {
            float ry = 0.0f;
            const float r = sg.roadAt((float)(st.at.x + d.x * 80), (float)(st.at.z + d.y * 80), ry);
            if (r < best) { best = r; W.out = d; }
        }
        W.q = (dirIndex(W.out) - bp.front) & 3;
        int level = -1;
        for (int dz = -P::S / 2; dz <= P::S / 2; dz += 6) for (int dx = -P::S / 2; dx <= P::S / 2; dx += 6)
            level = std::max(level, sg.column(st.at.x + dx, st.at.z + dz).ground + 1);
        W.lo = glm::ivec3(st.at.x - P::S / 2, level - 9, st.at.z - P::S / 2);     // (its foundation 1 ft out of the ground)
        return W;
    }

auto GameSession::towerToWorld(const TowerSite& W, glm::ivec3 l) -> glm::ivec3 {
        const int S = TowerPlan::S;
        glm::ivec2 t;
        switch (W.q & 3) {
        case 1:  t = { S - 1 - l.z, l.x }; break;
        case 2:  t = { S - 1 - l.x, S - 1 - l.z }; break;
        case 3:  t = { l.z, S - 1 - l.x }; break;
        default: t = { l.x, l.z }; break;
        }
        return glm::ivec3(W.lo.x + t.x, W.lo.y + l.y, W.lo.z + t.y);
    }

auto GameSession::placeTower(const SliceGenerator& sg, const SliceGenerator::Site& st) -> bool {
        if (!editor || !structs) return false;
        TowerPlan T = towerPlan();
        using P = TowerPlan;
        const TowerSite W = planTower(sg, st, T.bp);
        const glm::ivec3 lo = W.lo; const int q = W.q; const glm::ivec2 out = W.out;
        const int level = lo.y + 9;
        BlueprintStyle style; style.sitePrep = true;
        auto placements = T.bp.plan(lo, q, &style);
        {   // trees and plants out of its way (anything not ground inside its box, and a little round it)
            glm::ivec3 a, b;
            Blueprint::extent(placements, a, b);
            EditBatch e; e.source = EditSource::Script; e.label = "clear for the tower"; e.undoable = false;
            for (int y = lo.y; y <= b.y + 24; y++)
                for (int z = a.z - 4; z <= b.z + 4; z++) for (int x = a.x - 4; x <= b.x + 4; x++) {
                    const bool inside = x >= a.x && x <= b.x && z >= a.z && z <= b.z;
                    if (!inside && y < lo.y + P::FOUND) continue;
                    const uint16_t id = world->typeAtVoxel(x, y, z);
                    if (id == BLOCK_AIR) continue;
                    if (!inside && terrain::isGround(id) && y < level + 2) continue;   // (the ground round it stays; under it the foundation goes in)
                    e.set(x, y, z, BLOCK_AIR);
                }
            editor->submit(std::move(e));
            editor->flush();
        }
        std::string why;
        const auto made = T.bp.paste(*structs, *editor, &chests, placements, EditSource::Script, &style, &why);
        std::cout << "Vertical Slice: the bandit tower, " << made.size() << " of " << placements.size() << " pieces"
                  << (why.empty() ? std::string() : " (" + why + ")") << "\n";
        if (made.size() < placements.size() * 9 / 10) return true;    // (cleared already: not again every tick)
        auto toWorld = [&](glm::ivec3 l) { return towerToWorld(W, l); };
        // the captain's stash on the roof (bandit_stash: its loot rolls when it's first opened)
        if (uint16_t t = gStructures.find("bandit_stash")) {
            const glm::ivec3 w = toWorld(T.stash);
            structs->place(t, w, q, EditSource::Script, 0);
        }
        const glm::vec3 face((float)out.x, 0.0f, (float)out.y);
        for (const auto& [type, l] : T.crew) {
            const glm::ivec3 w = toWorld(l);
            sim.npcs().spawn(type, glm::vec3((float)w.x + 0.5f, (float)w.y, (float)w.z + 0.5f), face);
        }
        return true;
    }

auto GameSession::save(bool commit, const std::function<void(const std::string& stageFolder)>& extra) -> bool {
        if (!world) return false;
        if (editor) editor->flush();
        std::string stage = savestage::stageDir(path).string();
        std::filesystem::create_directories(stage);
        int chunks = 0;
        for (int cx = 0; cx < world->sizeX(); cx++)
            for (int cz = 0; cz < world->sizeZ(); cz++) {
                if (!world->isDirty(cx, cz)) continue;
                Chunk* c = world->getChunk(cx, cz);
                if (!c) continue;
                std::filesystem::path rel = WorldSaveManager::chunkPath("", cx, cz).relative_path();
                ChunkLoader::save(*c, savestage::writePath(path, rel), cx, 0, cz);
                world->clearDirty(cx, cz);
                chunks++;
            }
        bool ok = true;
        if (structs) ok = structs->save(stage) && ok;
        ok = chests.save(stage) && ok;
        if (wood) ok = wood->save(stage) && ok;
        if (ground) ok = ground->save(stage) && ok;
        sim.npcs().save(stage + "/npcs.dat");
        { std::ofstream tf(stage + "/time.txt"); tf << sim.day.time << " " << sim.day.day << "\n"; }
        if (plans) plans->save(stage + "/plans.dat");          // buildings kept as plans
        if (farms) farms->save(stage + "/farms.dat");          // what grows in their farms
        economy.save(stage + "/economy.dat");                   // road villages' daily work
        if (dynamic_cast<const SkyGenerator*>(gen.get()) || dynamic_cast<const ValleyGenerator*>(gen.get()) ||
            dynamic_cast<const SliceGenerator*>(gen.get())) {   // the sky world's bowl; the valley's climb; the slice's places
            std::ofstream sf(stage + "/sky.dat");
            if (sky.bonfire) sf << "bonfire\n";
            if (sky.kingSpawned) sf << "king " << sky.kingId << "\n";
            if (sky.kingDown) sf << "king_down\n";
            if (sky.moonSpawned) sf << "moon " << sky.moonId << "\n";
            if (sky.moonDown) sf << "moon_down\n";
            if (sky.home) sf << "home\n";
            if (sky.starterBonfire) sf << "starter_bonfire\n";
            if (sky.market) sf << "market\n";
            if (sky.bankChest) sf << "bank_chest\n";
            if (sky.tradeChest) sf << "trade_chest\n";
            if (sky.radio) sf << "radio\n";
            if (sky.cookingPot) sf << "cooking_pot\n";
            if (sky.valleyPlaced) sf << "valley " << sky.valleyPlaced << "\n";
            if (sky.slicePlaced) sf << "slice " << sky.slicePlaced << "\n";
            for (const trails::Live& l : sky.trails) {
                sf << "trail " << l.key << " " << l.made << " " << l.down << " " << l.wait << " " << l.ids.size();
                for (uint64_t id : l.ids) sf << " " << id;
                sf << "\n";
            }
        }
        {   // the village sites built so far
            std::ofstream vf(stage + "/villages.dat");
            for (size_t i = 0; i < sites.size(); i++) if (sitesBuilt[i]) vf << sites[i].at.x << " " << sites[i].at.y << "\n";
        }
        if (dungeonRun) ok = dungeonRun->save(stage) && ok;
        if (extra) extra(stage);
        if (chunks) std::cout << "Saved " << chunks << " chunks" << (commit ? "" : " (checkpoint)") << "\n";
        if (commit) ok = savestage::commit(path) && ok;
        return ok;
    }

auto GameSession::close() -> void {
        if (world || physics) sim.detachWorld();
        wood.reset();
        ground.reset();
        dungeonRun.reset();
        structs.reset();
        plans.reset();
        chests.clear();
        if (editor) editor->onEdit = nullptr;
        editor.reset();
        physics.reset();
        world.reset();
        gen.reset();
        path.clear();
        worldName.clear();
        portals.clear();
        sim.portals = nullptr;
    }

// ── The corruption (world/Corruption.h) ───────────────────
auto GameSession::pocketSkyEnds() -> void {
        const float at = realm::gDungeonKinds.pocket(corruption.kind).endsAt;
        if (at >= 0.0f) sim.day.set(at / 24.0f);               // (past midnight is the next day: crops count it)
    }

auto GameSession::beginCorruption(const corruption::State& s, const std::string& pocketFolder, const pocket::Course& course) -> bool {
        if (corruption.active() || corruption.pocket || !world) return false;
        corruption = s;
        corruption.pocket = false;
        corruption.phase = corruption::Phase::Spreading;
        corruption.t = 0.0f;
        corruptFolder = pocketFolder;
        corruptCourse = course;
        corruptOrder = corruption::spiral(s.centre, s.radius + s.rim + 16.0f);
        corruptNext = 0;
        corruptSpread = std::make_unique<corruption::Spread>();
        corruption.save(path);
        std::cout << "The corruption begins at " << (int)s.centre.x << " " << (int)s.centre.y << " " << (int)s.centre.z
                  << ": " << corruptOrder.size() << " chunks into " << pocketFolder << "\n";
        return true;
    }

// ── A pocket's far island (worldgen/PocketCourse.h) ───────
auto GameSession::tickCourse(float dt) -> void {
        using pocket::Course;
        const Course* k = course();
        if (!k || !structs || !world) return;
        // falling from the stones: back to the last place to rest
        for (auto& pp : sim.players()) {
            Player& p = *pp;
            if (p.dead() || !p.rules().hasBody) { courseStood.erase(p.uuid); continue; }
            auto it = courseStood.find(p.uuid);
            if (p.grounded) {
                const int s = k->stoneNear(p.position);
                if (s >= 0) courseStood[p.uuid] = { s, p.position.y };
                else if (it != courseStood.end()) courseStood.erase(it);
            } else if (it != courseStood.end() && !p.flying && p.position.y < it->second.second - Course::FALL &&
                       !(it->second.first + 1 == (int)k->list.size() && !corruption::strayed(corruption, p.position))) {   // (off the end, over the island: you drop down to it)
                p.position = k->restFor(it->second.first) + glm::vec3(0.0f, 0.5f, 0.0f);
                p.resetMotion();
                p.facing = glm::vec3((float)k->dir.x, 0.0f, (float)k->dir.y);
                it->second.second = p.position.y;
            }
        }
        courseCheck -= dt;
        if (courseCheck > 0.0f) return;
        courseCheck = 0.1f;
        auto loaded = [&](glm::ivec3 at) {
            for (glm::ivec2 d : { glm::ivec2(0, 0), glm::ivec2(16, 0), glm::ivec2(-16, 0), glm::ivec2(0, 16), glm::ivec2(0, -16) })
                if (!world->isColumnLoaded(at.x + d.x, at.z + d.y)) return false;
            return true;
        };
        // the prize, waiting over the end's plinth (once: corruption.dat)
        const auto& prizes = realm::gDungeonKinds.pocket(corruption.kind).coursePrizes;
        if (!corruption.prize && ground && !ground->mirrored && !prizes.empty() && loaded(glm::ivec3(k->prize))) {
            const std::string& name = prizes[k->seed % prizes.size()];
            if (const uint16_t item = gItems.find(name)) { ground->drop(item, 1, k->prize, glm::vec3(0.0f), "treasure"); giftId[1] = ground->all().back().id; }
            else std::cerr << "portals.toml course_prizes: no item '" << name << "'\n";
            corruption.prize = true;
            corruption.save(info.getWorldPath());
        }
        if (corruption.prize) giftTaken(1, k->prize);
        // the door, in the arch's opening on the fountain's side, swinging away from you
        const StructureInstance* d = archDoor(k->door, k->dir);
        const bool chosenOpen = doorChoice(1, d, k->door, realm::gDungeonKinds.pocket(corruption.kind).coursePrizes, k->seed);
        const glm::ivec3 f(k->dir.x, 0, k->dir.y), r(-k->dir.y, 0, k->dir.x);
        // through it to the far island, while it stands open
        const bool isOpen = chosenOpen, linked = portals.findKind("course") != nullptr;
        if (isOpen && !linked) {
            // the middle of the opening (an even number of voxels across), on a face of the arch's middle layer
            auto face = [&](glm::ivec3 at, float out) {
                return glm::vec3(at) + glm::vec3(0.5f, (float)Course::OPEN_H * 0.5f, 0.5f) - glm::vec3(r) * 0.5f + glm::vec3(f) * out;
            };
            PortalEnd A, B;
            A.centre = face(k->door, -0.5f);    A.normal = -glm::vec3(f);
            B.centre = face(k->arrive, 0.5f);   B.normal = glm::vec3(f);
            A.half = B.half = glm::vec2((float)Course::OPEN_W, (float)Course::OPEN_H) * 0.5f;
            portals.add(A, B, true, "course");
        } else if (!isOpen && linked) portals.removeKind("course");
    }

auto GameSession::archDoor(glm::ivec3 door, glm::ivec2 dir) -> const StructureInstance* {
        using pocket::Course;
        const uint16_t type = gStructures.find("dark_framed_door");
        if (!type || !structs || !world) return nullptr;
        for (glm::ivec2 d : { glm::ivec2(0, 0), glm::ivec2(16, 0), glm::ivec2(-16, 0), glm::ivec2(0, 16), glm::ivec2(0, -16) })
            if (!world->isColumnLoaded(door.x + d.x, door.z + d.y)) return nullptr;
        const glm::ivec3 f(dir.x, 0, dir.y), r(-dir.y, 0, dir.x);
        const glm::ivec3 a = door - f - r * (Course::OPEN_W / 2), b = door - f + r * (Course::OPEN_W / 2 - 1);
        const glm::ivec3 lo = glm::min(a, b), size = glm::abs(a - b) + glm::ivec3(1, Course::OPEN_H, 1);
        int rot = -1;
        glm::ivec3 origin(0);
        for (int q = 0; q < 4 && rot < 0; q++) {
            const VoxelVolume& shut = gStructures.shape(type, "", 0, q);
            const VoxelVolume& open = gStructures.shape(type, "", 1, q);
            if (shut.size != size) continue;
            const glm::ivec3 o = lo + shut.anchor, mid2 = (o - open.anchor) * 2 + open.size - door * 2;
            if (mid2.x * f.x + mid2.z * f.z > 0) { rot = q; origin = o; }
        }
        if (rot < 0) return nullptr;
        const StructureInstance* found = nullptr;
        structs->forEachInstance([&](const StructureInstance& si) { if (si.type == type && si.origin == origin) found = &si; });
        return found ? found : structs->place(type, origin, rot, EditSource::Script, 0);
    }

// ── The fountain's doors: offered, chosen, won ────────────
auto GameSession::doorChoice(int which, const StructureInstance* d, glm::ivec3 at, const std::vector<std::string>& prizes, uint32_t seed) -> bool {
        if (!d) return false;
        corruption::State& c = corruption;
        const realm::DungeonKind& kind = realm::gDungeonKinds.pocket(c.kind);
        // its offering, said once as someone comes near it (the door is the choice: Eddie, 2026-12-20)
        if (!prizes.empty() && std::find(offered.begin(), offered.end(), which) == offered.end())
            for (auto& pp : sim.players())
                if (!pp->dead() && glm::length(pp->position - glm::vec3(at)) < 24.0f) {
                    offered.push_back(which);
                    const uint16_t item = gItems.find(prizes[seed % prizes.size()]);
                    if (item) notices.push_back(kind.sayOffer + gItems.get(item).displayName + ".");
                    break;
                }
        if (d->state != 1) return false;
        if (c.chosen == 0) {                                          // the first opened: chosen
            c.chosen = which;
            c.save(info.getWorldPath());
            notices.push_back(kind.sayChosen);
            return true;
        }
        if (c.chosen == which) return true;
        if (StructureInstance* m = structs->get(d->id)) structs->toggleDoor(*m, EditSource::Script, nullptr);   // (another: shut again)
        notices.push_back(kind.saySealed);
        return false;
    }

auto GameSession::giftTaken(int which, glm::vec3 at) -> void {
        corruption::State& c = corruption;
        if (std::find(gifted.begin(), gifted.end(), which) != gifted.end()) return;
        if (c.phase != corruption::Phase::Open || !ground || ground->mirrored || !world || !world->isColumnLoaded((int)std::floor(at.x), (int)std::floor(at.z))) return;
        // still waiting? Known by its record (a treasure hovers well over where it was put); loaded from the save, the
        // treasure over that spot is taken to be it
        uint32_t& mine = giftId[which];
        for (const GroundItems::Item& it : ground->all()) {
            if (mine && it.id == mine) return;
            const glm::vec3 off = it.pos - at;
            if (!mine && it.item != gItems.find("coin") && drops::gDropKinds.at(it.kind).id == "treasure" && glm::length(glm::vec2(off.x, off.z)) < 6.0f && off.y > -4.0f && off.y < 16.0f) {
                mine = it.id;
                return;
            }
        }
        gifted.push_back(which);
        c.phase = corruption::Phase::Done;                            // won: what began it is spent (State::finish)
        c.save(info.getWorldPath());
        notices.push_back(realm::gDungeonKinds.pocket(c.kind).sayWon);
        pocketWin = 3.0f;
    }

// ── A pocket's sky rooms and its duel (worldgen/PocketArena.h) ─
auto GameSession::tickArena(float dt) -> void {
        const pocket::Course* k = course();
        if (!k || !structs || !world || (ground && ground->mirrored)) return;
        for (ArenaRun& run : arenaRuns) run.wait = std::max(0.0f, run.wait - dt);
        for (ArenaRun& run : duelRuns) run.wait = std::max(0.0f, run.wait - dt);
        arenaCheck -= dt;
        if (arenaCheck > 0.0f) return;
        const float step = 0.1f - arenaCheck;
        arenaCheck = 0.1f;
        if (k->arena.on) tickRooms(k->arena, false, step);
        if (k->duel.on) tickRooms(k->duel, true, step);
    }

auto GameSession::tickRooms(const pocket::Arena& a, bool isDuel, float step) -> void {
        using pocket::Course;
        corruption::State& c = corruption;
        const realm::DungeonKind& kind = realm::gDungeonKinds.pocket(c.kind);
        // the set's own: its fights and prizes (portals.toml arena / duel), what's won, its runs, its portals' names
        const std::vector<realm::DungeonKind::ArenaRoom>& sets = isDuel ? kind.duel : kind.arena;
        const std::vector<std::string>& prizes = isDuel ? kind.duelPrizes : kind.arenaPrizes;
        int& won = isDuel ? c.duel : c.arena;
        bool& prized = isDuel ? c.duelPrize : c.arenaPrize;
        std::vector<ArenaRun>& runs = isDuel ? duelRuns : arenaRuns;
        const std::string name = isDuel ? "duel" : "arena";
        runs.resize((size_t)a.rooms);
        const glm::ivec3 f(a.dir.x, 0, a.dir.y), r(-a.dir.y, 0, a.dir.x);
        // a face of an arch's opening, as the far island's door (every portal here keeps your heading: along f)
        auto face = [&](glm::ivec3 at, float out) {
            return glm::vec3(at) + glm::vec3(0.5f, (float)Course::OPEN_H * 0.5f, 0.5f) - glm::vec3(r) * 0.5f + glm::vec3(f) * out;
        };
        auto link = [&](const std::string& kindName, bool want, glm::ivec3 from, glm::ivec3 to, bool toBack) {
            const bool there = portals.findKind(kindName) != nullptr;
            if (want && !there) {
                PortalEnd A, B;
                A.centre = face(from, -0.5f); A.normal = -glm::vec3(f);
                B.centre = face(to, toBack ? 1.5f : 0.5f); B.normal = glm::vec3(f);
                A.half = B.half = glm::vec2((float)Course::OPEN_W, (float)Course::OPEN_H) * 0.5f;
                portals.add(A, B, true, kindName);
            } else if (!want && there) portals.removeKind(kindName);
        };
        // the door on the island: open, it's a way into the first room
        const StructureInstance* d = archDoor(a.door, a.dir);
        link(name + "_in", doorChoice(isDuel ? 3 : 2, d, a.door, prizes, a.seed), a.door, a.entry(0), false);
        // each room won: its far arch to the next, the last's home to the door's arch (its outer face)
        auto fightsOf = [&](int i) -> const realm::DungeonKind::ArenaRoom* { return i < (int)sets.size() ? &sets[(size_t)i] : nullptr; };
        while (won < a.rooms && !fightsOf(won)) won++;                    // (portals.toml has fewer rooms than were made: the rest are open)
        for (int i = 0; i < a.rooms; i++)
            link(name + std::to_string(i), i < won, a.exit(i), i + 1 < a.rooms ? a.entry(i + 1) : a.door, i + 1 >= a.rooms);
        // the prize, once the last is won
        if (won >= a.rooms && !prized && ground && world->isColumnLoaded((int)a.prize().x, (int)a.prize().z)) {
            if (!prizes.empty()) {
                const std::string& item = prizes[a.seed % prizes.size()];
                if (const uint16_t id = gItems.find(item)) { ground->drop(id, 1, a.prize(), glm::vec3(0.0f), "treasure"); giftId[isDuel ? 3 : 2] = ground->all().back().id; }
                else std::cerr << "portals.toml " << name << "_prizes: no item '" << item << "'\n";
            }
            prized = true;
            c.save(info.getWorldPath());
        }
        if (prized) giftTaken(isDuel ? 3 : 2, a.prize());
        if (won >= a.rooms) return;
        // the room being fought for
        const int at = won;
        const realm::DungeonKind::ArenaRoom& fights = *fightsOf(at);
        ArenaRun& run = runs[(size_t)at];
        bool someone = false;
        for (auto& pp : sim.players()) someone = someone || (!pp->dead() && pp->rules().hasBody && a.roomAt(pp->position) == at);
        auto living = [&](EntityId id) {
            for (auto& n : sim.npcs().all()) if (n->uuid == id) return !n->dead();
            return false;
        };
        run.alive.erase(std::remove_if(run.alive.begin(), run.alive.end(), [&](EntityId id) { return !living(id); }), run.alive.end());
        auto spawnWave = [&](int w) {
            const auto& wave = fights.waves[(size_t)w];
            for (size_t i = 0; i < wave.size(); i++)
                if (Npc* n = sim.npcs().spawn(wave[i], a.spawnAt(at, (int)i, (int)wave.size()), -glm::vec3(f), a.seed + (uint32_t)(at * 100 + w * 10 + (int)i)))
                    run.alive.push_back(n->uuid);
                else std::cerr << "portals.toml " << name << ": no npc '" << wave[i] << "'\n";
            if (fights.waves.size() > 1) notices.push_back("Wave " + std::to_string(w + 1) + " of " + std::to_string(fights.waves.size()) + ".");
        };
        if (run.wave < 0) {                                          // (waiting for someone to come in)
            if (someone) {
                run.wave = 0; run.empty = 0.0f;
                notices.push_back(isDuel ? std::string("A champion steps forward. Beat it to win.")
                                         : "Room " + std::to_string(at + 1) + " of " + std::to_string(a.rooms) + ". Win it to go on.");
                spawnWave(0);
            }
            return;
        }
        if (!someone) {                                              // everyone gone (left, fallen): it starts again next time
            run.empty += step;
            if (run.empty > 6.0f) {
                const std::vector<EntityId> gone = run.alive;
                sim.npcs().removeIf([&](const Npc& n) { return std::find(gone.begin(), gone.end(), n.uuid) != gone.end(); });
                run = ArenaRun();
            }
            return;
        }
        run.empty = 0.0f;
        if (!run.alive.empty()) return;
        if (run.wave + 1 < (int)fights.waves.size()) {               // the next wave, a breath after
            if (!run.resting) { run.resting = true; run.wait = 2.5f; return; }
            if (run.wait > 0.0f) return;
            run.resting = false;
            spawnWave(++run.wave);
            return;
        }
        won = at + 1;
        c.save(info.getWorldPath());
        run = ArenaRun();
        notices.push_back(isDuel ? "The champion falls. Its prize waits, and the arch leads home."
                        : won >= a.rooms ? "The last room is won. Its prize waits, and the arch leads home."
                                         : "The room is won. The far arch opens.");
    }

auto GameSession::tickCorruption(float dt) -> void {
        corruption::State& c = corruption;
        if (c.glows() && c.glowAge < corruption::State::GLOW_FULL) { c.glowTick(dt); if (c.glowAge >= corruption::State::GLOW_FULL) c.save(path); }
        if (c.pocket) {
            if (pocketWin > 0.0f && (pocketWin -= dt) <= 0.0f)        // (a door's gift taken: closing, a moment after)
                finishInstance(realm::gDungeonKinds.pocket(c.kind).sayEnd);
            // the boss, once its ground is here (portals.toml boss)
            if (c.phase != corruption::Phase::Open || !world || !physics) return;
            tickCourse(dt);
            tickArena(dt);
            if (!c.bossSpawned && !c.boss.empty()) {
                const glm::vec3 at = c.centre + glm::vec3(0.0f, 0.0f, 40.0f);
                if (!world->isLoaded((int)std::floor(at.x / VOXEL_DIM), (int)std::floor(at.z / VOXEL_DIM))) return;
                int y = WORLD_HEIGHT - 2;
                while (y > 1 && !physics->solidAt((int)std::floor(at.x), y - 1, (int)std::floor(at.z))) y--;
                if (y <= 1) y = (int)c.centre.y;
                if (sim.npcs().spawn(c.boss, glm::vec3(at.x, (float)y + 0.5f, at.z), glm::vec3(0.0f, 0.0f, -1.0f))) {
                    c.bossSpawned = true;
                    c.save(path);
                    std::cout << "The pocket's " << c.boss << " rises at " << (int)at.x << " " << y << " " << (int)at.z << "\n";
                }
                return;
            }
            // no boss: the fountain it was opened at, copied here as plain blocks, made one you can touch again
            if (c.boss.empty() && !pocketFixture && structs) {
                const glm::ivec3 at(glm::floor(c.centre));
                for (glm::ivec2 d : { glm::ivec2(0, 0), glm::ivec2(16, 0), glm::ivec2(-16, 0), glm::ivec2(0, 16), glm::ivec2(0, -16) })
                    if (!world->isColumnLoaded(at.x + d.x, at.z + d.y)) return;
                pocketFixture = true;
                bool there = false;
                structs->forEachInstance([&](const StructureInstance& si) { there = there || si.origin == at; });   // (saved with the pocket)
                for (uint16_t t : gStructures.all())
                    if (const StructureType* st = gStructures.get(t); st && st->station == "pole" && st->pocket == c.kind)
                        for (int rot = 0; rot < 4 && !there; rot++) there = structs->adopt(t, at, rot) != nullptr;
                if (!there) std::cerr << "The pocket has no " << c.kind << " fixture at its middle\n";
            }
            if (c.bossSpawned) {
                bool alive = false;
                for (auto& n : sim.npcs().all()) if (n->typeId == c.boss && !n->dead()) {
                    alive=true;
                    n->arenaCentre=c.centre;
                    n->arenaRadius=c.radius;
                }
                if (!alive) {
                    finishInstance(realm::gDungeonKinds.pocket(c.kind).sayEnd);
                    c.phase = corruption::Phase::Done;
                    c.save(path);
                }
            }
            return;
        }
        if (c.phase != corruption::Phase::Spreading || !corruptSpread || !world) return;
        c.t += dt;
        // start the chunks the spiral has reached (no more than a few at once)
        const size_t due = std::min(corruptOrder.size(), (size_t)std::ceil(c.progress() * (float)corruptOrder.size()));
        const TerrainGenerator* g = gen.get();
        auto ground = [g](int x, int z) { return g->getSurfaceY(x, z); };
        std::function<void(Chunk&, int, int)> clear;                 // (the pocket's clearing: portals.toml clearing; its lane and door: PocketCourse)
        if (const float reach = realm::gDungeonKinds.pocket(c.kind).clearing; reach > 0.0f)
            clear = [g, s = c, reach, k = corruptCourse](Chunk& ch, int cx, int cz) {
                g->clearTrees(ch, cx, cz, [&](int x, int z) { return corruption::inClearing(s, reach, x, z) || k.inLane(s.centre, x, z); });
                k.stampDoor(ch, cx, cz, *g);
            };
        std::function<void(Chunk&, int, int)> over;
        if (corruptCourse.on) over = [k = corruptCourse](Chunk& ch, int cx, int cz) { k.stampStones(ch, cx, cz); };
        const size_t most = std::max<size_t>(2, std::thread::hardware_concurrency() / 2);
        while (corruptNext < due && corruptSpread->running() < most) {
            const glm::ivec2 k = corruptOrder[corruptNext++];
            corruption::Spread::Job job;
            job.cx = k.x; job.cz = k.y;
            if (Chunk* ch = world->getChunk(k.x, k.y))               // (loaded: as it is now, edits and all)
                for (int si = 0; si < SECTIONS; si++) job.sections.push_back(ch->snapshot(si));
            corruptSpread->start(std::move(job), c, corruptFolder, chunkSource(), ground, clear, over);
        }
        corruptSpread->poll();
        if (c.t >= c.spreadSeconds && corruptNext >= corruptOrder.size() && corruptSpread->running() == 0) {
            c.phase = corruption::Phase::Open;
            corruptionOpened = true;
            c.save(path);
            std::cout << "The corruption is complete: " << corruptSpread->done << " chunks copied"
                      << (corruptSpread->failed ? ", " + std::to_string(corruptSpread->failed) + " failed" : std::string()) << "\n";
        }
    }
