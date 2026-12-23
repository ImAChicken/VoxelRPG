// ClientWorld.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "ClientWorld.h"

auto ClientWorld::watch(const std::string& name, const std::string& worldName, glm::vec3 at) -> void {
        proto::Hello h;
        h.name = name;
        std::ostringstream w; w << worldName << " " << at.x << " " << at.y << " " << at.z;
        h.watch = w.str();
        watching = true;
        conn->send(proto::hello(h), net::Channel::Reliable);
    }

auto ClientWorld::buildGenerator() -> void {
        gen = makeGenerator(info.getWorldType(), info.getSeed(), info.getWorldSize(), info.getWorldBiome(),
                            info.getTerrainStyle(), folder + "/terrain.bake", info.getGenParams(), info.getFlatOptions(), info.getValleyStyle(), info.getFlushBanks());
        gen->setLandPlants(info.getLandPlants());        // (as the server's: the same plants)
        if (auto* pg = dynamic_cast<PocketGenerator*>(gen.get())) pg->setCourse(info.getCourse());   // (the far island: as the server's)
        planValley(gen.get(), info.getPlannedSites());   // (as the server's: the same land)
        world = std::make_unique<ChunkManager>(info.getWorldSize(), info.getWorldSize());
        physics = std::make_unique<VoxelPhysics>();
        physics->init(*world);
        editor = std::make_unique<WorldEditor>(*world);
        structs = std::make_unique<StructureManager>(*world, *editor, *gen);
        if (!pendingStructures.empty()) { std::istringstream in(pendingStructures); structs->read(in); }
        for (auto& [col, ch] : received) world->setChunk(col.first, col.second, std::move(ch));
        received.clear();
        if (session) session->attachRemote(folder);
    }

auto ClientWorld::handle(const net::Packet& pk) -> void {
        wire::Reader r(pk.data);
        auto kind = (proto::Msg)r.u8();
        switch (kind) {
        case proto::Msg::Welcome: {
            proto::Welcome w = proto::readWelcome(r);
            if (!r.ok()) return;
            if (watching) {                       // (a watch connection: the world only, you're the main connection's)
                ids.build(w.names);
                folder = cache + "/" + ServerSafe(w.worldName);
                std::filesystem::create_directories(folder);
                { std::ofstream f(folder + "/world.vxrp"); f << w.worldInfo; }
                info.loadFolder(folder);
                serverTick = w.serverTick;
                renderTick = (float)serverTick;
                state = State::Joined;
                break;
            }
            myId = w.you;
            me.uuid = w.you;
            // its numbers for blocks and items → ours; what we lack, said once
            ids.build(w.names);
            auto listOf = [](const std::vector<std::string>& v) {
                std::string out;
                for (size_t i = 0; i < v.size() && i < 6; i++) out += (i ? ", " : "") + v[i];
                if (v.size() > 6) out += " and " + std::to_string(v.size() - 6) + " more";
                return out;
            };
            if (!ids.missingBlocks.empty())
                notices.push_back("this server has blocks your game doesn't: " + listOf(ids.missingBlocks) + " (shown as stone or air)");
            if (!ids.missingItems.empty())
                notices.push_back("this server has items your game doesn't: " + listOf(ids.missingItems) + " - update to use them");
            proto::kvRead(w.player, [&](const std::string& k, const std::string& v) { me.read(k, v); });
            me.inventory.finishLoad();
            me.devInventory.finishLoad();
            loadoutSent = loadoutKey();
            folder = cache + "/" + ServerSafe(w.worldName);
            std::filesystem::create_directories(folder);
            { std::ofstream f(folder + "/world.vxrp"); f << w.worldInfo; }
            info.loadFolder(folder);
            serverTick = w.serverTick;
            renderTick = (float)serverTick;
            state = State::Joined;
            break;
        }
        case proto::Msg::Refused:
            refusedWhy = r.str(1024);
            state = State::Refused;
            conn->close();
            break;
        case proto::Msg::Notice: notices.push_back(r.str(4096)); break;
        case proto::Msg::WorldList: worldList = r.str(1 << 16); listed = r.ok(); break;
        case proto::Msg::Travel: travel = true; break;
        case proto::Msg::RealmState: realmText = r.str(4096); realmChanged = true; break;
        case proto::Msg::Respawn: respawnInfo = respawn::readOptions(r.str(4096)); respawnInfoNew = true; break;
        case proto::Msg::ContainerState: boxText = r.str(1 << 16); boxChanged = true; break;
        case proto::Msg::Talk: talks.push_back(r.str(4096)); break;
        case proto::Msg::Plans: plansText = r.str(1 << 22); plansChanged = r.ok(); break;
        case proto::Msg::Atvs: {
            uint32_t tick = 0;
            auto list = proto::readAtvs(r, tick);
            if (!r.ok() || (atvTick && tick <= atvTick)) break;      // (unreliable: an older one late is dropped)
            atvTick = tick; atvs = std::move(list); atvsChanged = true;
            break;
        }
        case proto::Msg::Drops: {
            uint32_t tick = 0;
            auto now = proto::readDrops(r, tick);
            if (!r.ok() || (dropsTick && tick <= dropsTick)) break;
            dropsTick = tick; dropped.clear();
            for (const proto::DropState& d : now) {
                GroundItems::Item i;
                i.id = d.id; i.item = ids.item(d.item); i.count = d.count; i.pos = d.pos; i.kind = drops::gDropKinds.find(d.kind);
                if (i.item) dropped.push_back(i);
            }
            dropsChanged = true;
            break;
        }
        case proto::Msg::Swap: {
            swapTo = r.str(512);
            for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) swapThrough[c][k] = r.f32();
            if (r.ok()) swapped = true;
            break;
        }
        case proto::Msg::PlayerState: {
            if (watching) break;
            // the inventory as the server has it
            std::string text = r.str(1 << 16);
            if (!r.ok()) return;
            me.inventory = Inventory();
            me.bank = market::Bank();                     // (the bank comes with it: game/ShopRequest.h)
            me.journal = journal::Journal();              // (and the fishing: game/FishRequest.h)
            me.lure = 0; me.lureBites = 0; me.bait = 0;
            me.foods.clear();                             // (meals: the server's, for the HUD; what they give is the server's too)
            proto::kvRead(text, [&](const std::string& k, const std::string& v) {
                if (k == "stance") me.combatStance = v == "1";
                else if (k == "bank" || k == "journal" || k == "lure" || k == "bait" || k == "food") me.read(k, v);
                else if (k == "mode") { if (gameModeFromKey(v, me.mode) != me.mode) me.setMode(gameModeFromKey(v, me.mode)); }   // (an admin's mode command)
                else me.inventory.read(k, v, "inv");
            });
            me.inventory.finishLoad();
            loadoutSent = loadoutKey();
            break;
        }
        case proto::Msg::Modified: {
            auto cols = proto::readModified(r);
            std::lock_guard<std::mutex> g(m);
            for (auto& c : cols) modified.insert(c);
            break;
        }
        case proto::Msg::ChunkData: {
            int cx, cz;
            ChunkPtr ch = makeChunk();
            if (!proto::readChunkData(r, cx, cz, *ch, &ids) || (world && !world->inWorld(cx, cz)) || cx < 0 || cz < 0) return;
            { std::lock_guard<std::mutex> g(m); modified.insert({ cx, cz }); }
            chunksIn++;
            if (world) { world->setChunk(cx, cz, std::move(ch)); world->markDirty(cx, cz); world->clearDirty(cx, cz); }
            else received[{ cx, cz }] = std::move(ch);
            break;
        }
        case proto::Msg::Edits: {
            for (const proto::VoxelEdit& e : proto::readEdits(r, &ids)) {
                if (!world) continue;
                int cx = ChunkManager::chunkCoord(e.p.x), cz = ChunkManager::chunkCoord(e.p.z);
                Chunk* c = world->getChunk(cx, cz);
                if (!c || e.p.y < 0 || e.p.y >= WORLD_HEIGHT) continue;
                c->setBlock(e.p.x - cx * VOXEL_DIM, e.p.y, e.p.z - cz * VOXEL_DIM, e.block);
                { const glm::ivec3 lp(e.p.x - cx * VOXEL_DIM, e.p.y, e.p.z - cz * VOXEL_DIM); world->markDirtyBox(cx, cz, lp, lp); }
                world->clearDirty(cx, cz);           // remeshed, not saved: the server keeps the world
            }
            break;
        }
        case proto::Msg::Structures: {
            std::string text = r.str(64 << 20);
            if (structs) { std::istringstream in(text); structs->read(in); }
            else pendingStructures = text;
            break;
        }
        case proto::Msg::Spawn: {
            proto::SpawnMsg s = proto::readSpawn(r);
            if (!r.ok()) return;
            Remote& b = bodies[s.id];           // (sent again when its gear changes: the history stays)
            b.info = s;
            b.look = Appearance();
            proto::kvRead(s.look, [&](const std::string& k, const std::string& v) { b.look.read(k, v); });
            break;
        }
        case proto::Msg::Despawn: bodies.erase(r.u64()); break;
        case proto::Msg::Snapshot: {
            proto::Snapshot s = proto::readSnapshot(r);
            if (!r.ok() || s.serverTick <= lastSnapshot) return;          // late or repeated: older news
            lastSnapshot = s.serverTick;
            serverTick = s.serverTick;
            if (renderTick < (float)serverTick - 30.0f || renderTick > (float)serverTick + 30.0f) renderTick = (float)serverTick;
            clockTime = s.clock;
            for (const proto::BodyState& b : s.bodies) {
                auto it = bodies.find(b.id);
                if (it == bodies.end()) continue;                       // its Spawn first
                it->second.history.push_back({ s.serverTick, b });
                while (it->second.history.size() > 20) it->second.history.pop_front();
            }
            reconcile(s);
            break;
        }
        case proto::Msg::Event: events.push_back(proto::readEvent(r)); break;
        case proto::Msg::Ground: grounds.push_back(proto::readGround(r)); break;
        case proto::Msg::Spell: spells.push_back(proto::readSpell(r)); break;
        default: break;
        }
    }

auto ClientWorld::reconcile(const proto::Snapshot& s) -> void {
        if (watching || s.you.id == 0) return;        // (a watch connection's snapshot, or one sent as this one became one)
        me.health = s.you.health;
        me.maxHealth = s.you.maxHealth;
        me.stamina = s.you.stamina;
        me.focus = s.you.focus;
        me.mana = s.you.mana;                       // (built on the server, where hits are judged)
        auto it = predicted.find(s.ackTick);
        if (it == predicted.end()) {
            // (none of your inputs used yet, and you're placed: you've gone on since, unless it's put you elsewhere)
            if (s.ackTick == 0 && placed && glm::length(s.you.pos - me.position) < BIG_ERROR) return;
            if (s.ackTick == 0 || predicted.empty()) { me.position = s.you.pos; me.velocity = s.you.vel; placed = true; }
            return;
        }
        glm::vec3 err = s.you.pos - it->second;
        worstError = std::max(worstError, glm::length(err));
        if (glm::length(err) > SNAP_ERROR) {
            // where you are, and how fast you're going: put right by
            // the same difference (a fall or a jump otherwise keeps
            // drifting). The game eases the camera over the jump
            // (renderOffset), so a small correction isn't seen as one.
            me.position += err;
            auto v = predictedVel.find(s.ackTick);
            glm::vec3 verr(0.0f);
            if (v != predictedVel.end()) {
                verr = s.you.vel - v->second;
                me.velocity += verr;
                for (auto jt = v; jt != predictedVel.end(); ++jt) jt->second += verr;
            }
            for (auto jt = it; jt != predicted.end(); ++jt) jt->second += err;
            if (glm::length(err) < BIG_ERROR) me.renderOffset -= err;
            if (onCorrection) onCorrection(err, verr);
            corrections++;
            if (std::getenv("VRPG_NETDEBUG")) std::fprintf(stderr, "correction tick %u err %.3f (%.2f %.2f %.2f) server pos %.2f %.2f %.2f vel %.2f %.2f %.2f\n", s.ackTick, glm::length(err), err.x, err.y, err.z, s.you.pos.x, s.you.pos.y, s.you.pos.z, s.you.vel.x, s.you.vel.y, s.you.vel.z);
        }
        predictedVel.erase(predictedVel.begin(), predictedVel.lower_bound(s.ackTick));
        predicted.erase(predicted.begin(), it);
    }
