// Headless checks for playing over a connection (net/, server/
// ServerHost.h, client/ClientWorld.h): a server and two clients
// in one process over the loopback transport, with lag and packet
// loss on a simulated clock. Joining, the ground (generated from
// the seed, modified columns sent), your own movement predicted
// and kept in step with the server, other players seen smoothly,
// edits and NPCs arriving, being refused, leaving and coming back.
// Makes a flat world in saves/_net_test and deletes it. Run from
// the repo root.
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "server/ServerHost.h"
#include "server/RealmServer.h"
#include "client/ClientWorld.h"
#include "net/EnetTransport.h"
#include <thread>
#include <cstdio>
#include <filesystem>

using namespace testworld;
namespace fs = std::filesystem;

static double gNow = 0.0;

struct TestClient {
    std::unique_ptr<ClientWorld> w;
    std::unique_ptr<ChunkKeeper> keeper;
    HumanIntent intent;
    glm::vec3 facing{0, 0, -1};
    void frame() {
        w->receive();
        if (w->needsGenerator()) { w->buildGenerator(); keeper = std::make_unique<ChunkKeeper>(*w->world, w->chunkSource(), 1); }
        if (keeper) { keeper->update({ w->me.position }); }
        if (keeper) w->step(intent, facing, 0.0f, DT);
        intent.clearOneShots();
    }
    void stop() { if (keeper) keeper->stop(); }
};

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);           // (unbuffered: a crash still shows how far it got)
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gStructures.load("data/registry/structures.toml");
    const char* NAME = "_net_test";
    const std::string W = std::string("saves/") + NAME;
    std::error_code ec;
    fs::remove_all(W, ec);
    fs::remove_all("/tmp/vrpg_cache", ec);
    const uint16_t STONE = gRegistry.getIDByName("stone"), PLANKS = gRegistry.getIDByName("planks");

    Simulation sim;
    GameSession session(sim);
    FlatOptions flat; flat.plants = false;
    session.beginNew(NAME, 3, GameMode::Survival, WorldType::Flat, 32, -1, TerrainStyle::NoErosion, WorldGenParams(), flat, false);
    session.buildGenerator();
    session.attach();
    ChunkKeeper keeper(*session.world, session.chunkSource());
    glm::vec3 spawn = glm::vec3(session.gen->spawnPoint(session.world->sizeX(), session.world->sizeZ()));
    keeper.loadNow({ spawn });
    // a column changed before anyone joins: clients must get it whole
    glm::ivec3 pillar((int)spawn.x + 12, (int)spawn.y + 4, (int)spawn.z + 12);
    { EditBatch b; b.source = EditSource::Command; b.set(pillar.x, pillar.y, pillar.z, STONE); session.editor->submit(std::move(b)); session.editor->flush(); }
    session.save(true);

    net::LoopbackListener listener([] { return gNow; });
    ServerHost host(session, listener);
    host.log = [](const std::string&) {};
    host.starterKit = { "iron_sword", "planks" };

    std::vector<TestClient*> clients;
    auto tickAll = [&](int n) {
        for (int i = 0; i < n; i++) {
            gNow += DT;
            host.poll();
            host.beforeStep();
            std::vector<glm::vec3> pts{ spawn };
            for (auto& p : sim.players()) pts.push_back(p->position);
            keeper.update(pts);
            session.syncSpawners();
            session.updateEdits();
            sim.step(DT);
            host.afterStep();
            for (TestClient* c : clients) c->frame();
        }
    };
    net::LagSettings lag; lag.latencyMs = 50.0f; lag.jitterMs = 10.0f;
    TestClient A, B;
    A.w = std::make_unique<ClientWorld>(listener.connect(lag), "/tmp/vrpg_cache");
    net::LagSettings lossy = lag; lossy.lossPct = 25.0f;
    B.w = std::make_unique<ClientWorld>(listener.connect(lossy), "/tmp/vrpg_cache");
    clients = { &A, &B };
    Appearance look; look.hairStyle = 3;
    A.w->join("alice", look);
    B.w->join("bob", Appearance());
    tickAll(90);

    std::printf("joining\n");
    check(A.w->state == ClientWorld::State::Joined && B.w->state == ClientWorld::State::Joined, "both join (50 ms lag; bob loses 25% of unreliable packets)");
    check(host.players() == 2 && A.w->myId && A.w->myId != B.w->myId, "two players on the server, each with its own id");
    check(A.w->gen && A.w->info.getWorldType() == WorldType::Flat && A.w->info.getSeed() == 3, "the client builds the same world from the settings it was sent");
    check(glm::length(A.w->me.position - spawn) < 6.0f, "a new player starts at the spawn");

    std::printf("the ground\n");
    int pcx = ChunkManager::chunkCoord(pillar.x), pcz = ChunkManager::chunkCoord(pillar.z);
    check(A.w->isModified(pcx, pcz) && A.w->chunksReceived() >= 1, "the column changed before joining is listed as modified, and sent whole");
    check(A.w->world->typeAtVoxel(pillar.x, pillar.y, pillar.z) == STONE, "with its change in it");
    int ocx = ChunkManager::chunkCoord((int)spawn.x) + 1, ocz = ChunkManager::chunkCoord((int)spawn.z);
    A.keeper->loadNow({ A.w->me.position });     // the ground around her, made on the client's own worker
    check(!A.w->isModified(ocx, ocz) && A.w->world->isLoaded(ocx, ocz) &&
          A.w->world->typeAtVoxel((int)spawn.x + VOXEL_DIM, (int)spawn.y - 1, (int)spawn.z) == session.world->typeAtVoxel((int)spawn.x + VOXEL_DIM, (int)spawn.y - 1, (int)spawn.z),
          "an untouched column is generated by the client, the same as the server's");

    std::printf("chests (Msg::Container)\n");
    {
        Player* sa0 = sim.findPlayer(A.w->myId);
        const StructureType* ct = nullptr;
        uint16_t chestType = 0;
        for (uint16_t i = 0; i < 2000 && !ct; i++) if (const StructureType* t = gStructures.get(i); t && t->name == "wooden_chest") { ct = t; chestType = i; }
        glm::ivec3 at = glm::ivec3(sa0 ? sa0->position : spawn) + glm::ivec3(10, 0, 0);
        StructureInstance* chest = ct ? session.structs->place(chestType, at, 0, EditSource::Player, 0) : nullptr;
        check(chest != nullptr, "a chest by her on the server");
        const uint16_t PL = gItems.find("planks");
        uint32_t cid = chest ? chest->id : 0;
        if (chest) { Container& cc = session.chests.get(cid, *ct); cc.makeEmpty(); cc.read().add(PL, 7); }
        A.w->container("open " + std::to_string(cid));
        tickAll(30);
        check(A.w->boxChanged && A.w->boxText.find("planks") != std::string::npos, "opened: its items come");
        A.w->boxChanged = false;
        // she takes them: the chest empty, the planks in her inventory
        auto sendSet = [&](const Inventory& box, const Inventory& mine) {
            std::ostringstream o;
            box.write(o, "c"); o << "--\n"; mine.write(o, "inv");
            A.w->container("set " + std::to_string(cid) + "\n" + o.str());
        };
        Inventory box; box.storage = true; box.capacity = 50;
        Inventory mine = sa0 ? sa0->inventory : Inventory();
        mine.add(PL, 7);
        sendSet(box, mine);
        tickAll(30);
        Container& sc = session.chests.get(cid, *ct);
        int inBox = 0; for (auto& st : sc.read().slots) if (st.itemID == PL) inBox += st.count;
        check(sa0 && sa0->inventory.count(PL) >= 7 && inBox == 0, "taking them: the server moves them (chest empty, 7 planks on her)");
        // and now 20 out of nothing: refused, the truth sent back
        const int had = sa0 ? sa0->inventory.count(PL) : 0;
        Inventory more = sa0 ? sa0->inventory : Inventory();
        more.add(PL, 20);
        sendSet(box, more);
        tickAll(30);
        check(sa0 && sa0->inventory.count(PL) == had && A.w->boxChanged, "  making items out of nothing: refused (the chest as it is sent back)");
        // back in the chest (she's as she was for what follows)
        Inventory back = sa0 ? sa0->inventory : Inventory();
        { int left = 7; for (ItemStack& st : back.slots) if (left > 0 && st.itemID == PL) { int k = std::min((int)st.count, left); st.count -= k; left -= k; if (!st.count) st.clear(); } }
        Inventory full; full.storage = true; full.capacity = 50; full.add(PL, 7);
        sendSet(full, back);
        tickAll(30);
        check(sa0 && sa0->inventory.count(PL) == had - 7, "  and putting them back");
        A.w->container("close");
        tickAll(10);
    }

    std::printf("moving\n");
    Player* sa = sim.findPlayer(A.w->myId);
    glm::vec3 start = sa->position;
    const int joinCorrections = A.w->corrections;     // settling in at the spawn
    A.intent.move = glm::vec2(0.0f, -1.0f);
    tickAll(120);
    A.intent.move = glm::vec2(0.0f);
    tickAll(30);
    float moved = glm::length(sa->position - start);
    check(moved > 30.0f, "alice walks on the server (" + std::to_string((int)moved) + " voxels)");
    float off = glm::length(A.w->me.position - sa->position);
    check(off < 0.5f, "her predicted position matches the server's (" + std::to_string(off) + " voxels off)");
    check(A.w->corrections - joinCorrections < 4, "with few corrections while walking (" + std::to_string(A.w->corrections - joinCorrections) +
          "; " + std::to_string(joinCorrections) + " settling in at the spawn)");
    proto::BodyState seen;
    check(B.w->sample(A.w->myId, seen) && glm::length(seen.pos - sa->position) < 3.0f, "bob sees her where she is, despite the loss");
    check(B.w->bodies.count(A.w->myId) && B.w->bodies[A.w->myId].look.hairStyle == 3 && B.w->bodies[A.w->myId].info.name == "alice",
          "with her name and her look");

    std::printf("while she walks, bob sees her move smoothly\n");
    A.intent.move = glm::vec2(1.0f, 0.0f);
    float lastX = -1e9f, worstJump = 0.0f; int samples = 0;
    for (int i = 0; i < 60; i++) {
        tickAll(1);
        if (B.w->sample(A.w->myId, seen)) {
            if (lastX > -1e8f) worstJump = std::max(worstJump, std::fabs(seen.pos.x - lastX));
            lastX = seen.pos.x; samples++;
        }
    }
    A.intent.move = glm::vec2(0.0f);
    tickAll(20);
    check(samples == 60 && worstJump < 2.0f, "no jumps between frames (largest step " + std::to_string(worstJump) + " voxels; walking is 0.5 a tick)");

    std::printf("sprint jumping\n");
    {
        int c0 = A.w->corrections;
        A.w->worstError = 0.0f;
        A.intent.move = glm::vec2(0.0f, 1.0f);
        A.intent.sprint = true;
        for (int i = 0; i < 300; i++) {
            if (i % 35 == 0) A.intent.jump = true;
            tickAll(1);
        }
        A.intent = HumanIntent();
        tickAll(30);
        float off = glm::length(A.w->me.position - sa->position);
        std::printf("    corrections %d, worst error %.2f voxels, off at the end %.2f\n", A.w->corrections - c0, A.w->worstError, off);
        check(A.w->corrections - c0 < 6, "sprint jumping with 50 ms lag: few corrections (" + std::to_string(A.w->corrections - c0) + ")");
        check(off < 0.5f, "and she ends where the server has her");

        // the same with her frames hitching: some ticks she sends
        // nothing, then several at once (chunk loading, a slow frame)
        c0 = A.w->corrections;
        A.w->worstError = 0.0f;
        A.intent.move = glm::vec2(0.0f, -1.0f);
        A.intent.sprint = true;
        int owed = 0;
        for (int i = 0; i < 300; i++) {
            if (i % 35 == 0) A.intent.jump = true;
            bool hitch = (i % 23) == 5 || (i % 23) == 6;
            gNow += DT;
            host.poll();
            host.beforeStep();
            std::vector<glm::vec3> pts{ spawn };
            for (auto& p : sim.players()) pts.push_back(p->position);
            keeper.update(pts);
            session.updateEdits();
            sim.step(DT);
            host.afterStep();
            B.frame();
            if (hitch) { owed++; continue; }
            for (int k = 0; k <= owed; k++) A.frame();
            owed = 0;
        }
        A.intent = HumanIntent();
        tickAll(40);
        off = glm::length(A.w->me.position - sa->position);
        std::printf("    hitching: corrections %d, worst error %.2f voxels, off at the end %.2f\n", A.w->corrections - c0, A.w->worstError, off);
        check(A.w->corrections - c0 < 6, "with her frames hitching: still few corrections (" + std::to_string(A.w->corrections - c0) + ")");
        check(off < 0.5f, "  and she ends where the server has her");
    }

    std::printf("edits\n");
    glm::ivec3 near((int)sa->position.x + 3, (int)spawn.y + 2, (int)sa->position.z);
    { EditBatch b; b.source = EditSource::Player; b.set(near.x, near.y, near.z, PLANKS); session.editor->submit(std::move(b)); }
    tickAll(20);
    check(A.w->world->typeAtVoxel(near.x, near.y, near.z) == PLANKS && B.w->world->typeAtVoxel(near.x, near.y, near.z) == PLANKS,
          "a block placed on the server shows up for both");

    std::printf("NPCs\n");
    Npc* bandit = sim.npcs().spawn("bandit", sa->position + glm::vec3(30, 0, 30), glm::vec3(0, 0, 1));
    tickAll(20);
    check(A.w->bodies.count(bandit->uuid) && A.w->bodies[bandit->uuid].info.type == "bandit", "an NPC nearby is sent to the clients");
    sim.npcs().all().erase(std::remove_if(sim.npcs().all().begin(), sim.npcs().all().end(),
                                          [&](auto& n) { return n->uuid == bandit->uuid; }), sim.npcs().all().end());
    tickAll(10);
    check(!A.w->bodies.count(bandit->uuid), "and taken away when it's gone");

    std::printf("inventory\n");
    {
        const uint16_t SWORD = gItems.find("iron_sword"), PL = gItems.find("planks");
        Inventory& mine = A.w->me.inventory;
        check(mine.count(SWORD) == 1 && mine.weapon().itemID == SWORD && sa->inventory.count(PL) == 1,
              "a new player gets the server's starter kit, the weapon equipped");
        int from = mine.find(PL);
        mine.move(from, 30);
        A.w->me.combatStance = true;
        tickAll(20);
        check(sa->inventory.slots[30].itemID == PL && sa->combatStance && sa->weaponDamage > 0.0f,
              "rearranging and drawing the weapon reach the server (it can fight)");
        mine.setSlot(40, SWORD, 1);                      // made from nothing
        tickAll(20);
        check(sa->inventory.count(SWORD) == 1 && mine.count(SWORD) == 1, "an arrangement with an item the server never gave is refused and put right");
        sa->inventory.add(PL, 5);                        // a pickup on the server
        tickAll(20);
        check(mine.count(PL) == 6, "what the server adds shows up in the client's inventory");
        // a shield in her loadout's off hand: the server is told, and bob sees it
        const uint16_t SHIELD = gItems.find("wooden_shield");
        sa->inventory.add(SHIELD, 1);
        tickAll(20);
        A.w->me.kit.sets[0].off = SHIELD;
        A.w->me.kit.sets[1].off = SHIELD;
        tickAll(20);
        proto::BodyState seen;
        bool sees = B.w->sample(A.w->myId, seen);
        check(sa->kit.sets[0].off == SHIELD && sa->guardStyle.shield, "her loadout's off hand reaches the server: she guards with the shield");
        check(sees && seen.off == "wooden_shield", "  and bob sees it in her left hand");
        check(B.w->bodies[A.w->myId].info.gear.empty(), "bob is told what alice wears (nothing yet)");
    }

    std::printf("changing the world by request\n");
    {
        // alice's tools, given on the server (it owns her inventory)
        const uint16_t PL = gItems.find("planks"), STONE_IT = gItems.find("stone"), HAMMER = gItems.find("builders_hammer"),
                       HOE = gItems.find("hoe"), BLAST = gItems.find("blast_wand");
        sa->inventory.add(HAMMER, 1); sa->inventory.add(HOE, 1); sa->inventory.add(BLAST, 1); sa->inventory.add(STONE_IT, 99);
        tickAll(20);
        const int ground = (int)std::floor(sa->position.y) - 1;          // the top voxel of the flat ground
        const glm::ivec3 me((int)std::floor(sa->position.x), ground, (int)std::floor(sa->position.z));
        auto ask = [&](WorldRequest::Op op, uint16_t item, glm::ivec3 pos, glm::ivec3 normal = glm::ivec3(0, 1, 0)) {
            WorldRequest q; q.op = op; q.item = item; q.pos = pos; q.normal = normal;
            return q;
        };
        auto both = [&](glm::ivec3 p) { return std::make_pair(session.world->typeAtVoxel(p.x, p.y, p.z), A.w->world->typeAtVoxel(p.x, p.y, p.z)); };
        size_t done0 = host.requestsDone, refused0 = host.requestsRefused;

        // place a plank on the ground beside her, then break it
        glm::ivec3 at = me + glm::ivec3(6, 0, 0);
        int planks = sa->inventory.count(PL);
        A.w->request(ask(WorldRequest::Op::Place, PL, at));
        tickAll(20);
        check(both(at + glm::ivec3(0, 1, 0)) == std::make_pair(PLANKS, PLANKS) && sa->inventory.count(PL) == planks - 1 &&
              A.w->me.inventory.count(PL) == planks - 1, "a plank placed: on the server, on her screen, one fewer in her pack");
        A.w->request(ask(WorldRequest::Op::Break, PL, at + glm::ivec3(0, 1, 0)));
        tickAll(20);
        check(both(at + glm::ivec3(0, 1, 0)).first == BLOCK_AIR && A.w->me.inventory.count(PL) == planks,
              "  broken again: gone, and back in her pack");

        // the server says no
        A.w->notices.clear();
        A.w->request(ask(WorldRequest::Op::Place, PL, me + glm::ivec3(200, 0, 0)));
        A.w->request(ask(WorldRequest::Op::Place, gItems.find("glass"), at));
        A.w->request(ask(WorldRequest::Op::Hoe, PL, at));
        tickAll(20);
        check(host.requestsRefused - refused0 == 3 && both(at + glm::ivec3(0, 1, 0)).first == BLOCK_AIR,
              "too far, an item she doesn't carry, the wrong tool: refused");
        check(A.w->notices.size() >= 3 && A.w->notices[0] == "too far away", "  and she's told why (\"" + (A.w->notices.empty() ? std::string() : A.w->notices[0]) + "\")");

        // the hammer: a foundation sized 2 x 2 ft (its spec goes with the
        // request), paid for from her pack by its size
        uint16_t F = gStructures.find("stone_foundation");
        const std::string small = gStructures.normalize(*gStructures.get(F), PieceSpec::parse("w=6;d=6"));
        glm::ivec3 spot = me + glm::ivec3(-14, 0, 6);
        bool found = false;
        for (int dy = -4; dy <= 4 && !found; dy++)
            if (session.structs->checkPlace(F, spot + glm::ivec3(0, dy, 0), 0, true, nullptr, small).empty()) { spot.y += dy; found = true; }
        size_t n0 = session.structs->count();
        const bool costsWere = gStructures.costsEnabled;
        gStructures.costsEnabled = true;                                     // (data/registry has building free)
        int stone = sa->inventory.count(STONE_IT);
        WorldRequest piece = ask(WorldRequest::Op::Piece, HAMMER, spot);
        piece.name = "stone_foundation"; piece.lo = spot; piece.spec = small;
        A.w->request(piece);
        A.w->notices.clear();
        tickAll(30);
        const int price = gStructures.charges(*gStructures.get(F)) ? 6 : 0;        // (structures.toml: costs = false makes building free)
        check(found && session.structs->count() == n0 + 1 && sa->inventory.count(STONE_IT) == stone - price,
              "a foundation built with the hammer, " + std::to_string(price) + " stone paid");
        gStructures.costsEnabled = costsWere;
        A.w->request(piece);
        tickAll(20);
        check(session.structs->count() == n0 + 1, "  the same again, on top of it: refused by the same check as single player");

        // a blueprint, sent as its text
        Blueprint bp; std::string why;
        check(bp.load("data/blueprints/hut_workshop.toml", why), "a blueprint loads (hut_workshop)");
        for (auto& [item, n] : bp.cost(nullptr)) sa->inventory.add(item, n);
        tickAll(20);
        WorldRequest paste = ask(WorldRequest::Op::Blueprint, HAMMER, me + glm::ivec3(10, 0, -20));
        paste.name = bp.text(); paste.lo = me + glm::ivec3(10, 1, -40); paste.style.sitePrep = true;
        size_t n1 = session.structs->count();
        A.w->request(paste);
        tickAll(40);
        check(session.structs->count() >= n1 + bp.parts.size(), "  pasted on the server: " + std::to_string(session.structs->count() - n1) + " pieces");
        glm::ivec3 blo, bhi;
        bool onClient = false;
        if (const StructureInstance* f = session.structs->instanceAt(paste.lo + glm::ivec3(2, 0, 2))) {
            session.structs->bounds(*f, blo, bhi);
            onClient = A.w->world->typeAtVoxel(blo.x + 1, bhi.y, blo.z + 1) == session.world->typeAtVoxel(blo.x + 1, bhi.y, blo.z + 1);
        }
        check(onClient, "  and its voxels reach her");

        // the hoe raises the ground; the blast wand digs a crater
        glm::ivec3 h = me + glm::ivec3(0, 0, 14);
        WorldRequest hoe = ask(WorldRequest::Op::Hoe, HOE, h);
        hoe.mode = (int)WorldActions::HoeMode::Raise;
        A.w->request(hoe);
        tickAll(30);
        check(both(h + glm::ivec3(0, 1, 0)).first != BLOCK_AIR && both(h + glm::ivec3(0, 1, 0)).second == both(h + glm::ivec3(0, 1, 0)).first,
              "the hoe raises the ground, for both");
        glm::ivec3 crater = me + glm::ivec3(-8, 0, -10);
        WorldRequest boom = ask(WorldRequest::Op::Blast, BLAST, crater);
        A.w->request(boom);
        tickAll(30);
        check(both(crater).first == BLOCK_AIR && both(crater).second == BLOCK_AIR, "the blast wand leaves a crater, for both");

        // dropping from the pack (Op::Drop): the server's GroundItems has it, her game's shown it
        const uint16_t PLANK = gItems.find("planks");
        sa->inventory.add(PLANK, 6);
        tickAll(20);
        const int plankHad = sa->inventory.count(PLANK);
        WorldRequest dropq; dropq.op = WorldRequest::Op::Drop; dropq.item = PLANK;
        dropq.pos = glm::ivec3(3, -1, 0); dropq.dir = glm::vec3(0.0f, 0.0f, 1.0f);
        A.w->request(dropq);
        tickAll(40);
        int lying = 0, shown = 0;
        for (const auto& d : session.ground->all()) if (d.item == PLANK) lying += d.count;
        for (const auto& d : A.w->dropped) if (d.item == PLANK) shown += d.count;
        check(sa->inventory.count(PLANK) == plankHad - 3 && lying == 3 && shown == 3,
              "three planks dropped: out of her pack, on the server's ground, and shown in her game (" + std::to_string(lying) + ", " + std::to_string(shown) + ")");
        WorldRequest toomany = dropq; toomany.pos.x = 100000;
        A.w->request(toomany);
        tickAll(20);
        lying = 0; for (const auto& d : session.ground->all()) if (d.item == PLANK) lying += d.count;
        check(sa->inventory.count(PLANK) == 0 && lying == plankHad, "asking for more than she has drops only what she has (" +
              std::to_string(sa->inventory.count(PLANK)) + " left, " + std::to_string(lying) + " of " + std::to_string(plankHad) + " lying)");
        check(host.requestsDone - done0 >= 7, "requests done: " + std::to_string(host.requestsDone - done0));
    }

    std::printf("the server's numbers for blocks and items\n");
    {
        // a server whose numbering differs: two items swapped, a block
        // and an item this game has never heard of
        proto::Names theirs = proto::localNames();
        const uint16_t SWORD = gItems.find("iron_sword"), PL = gItems.find("planks");
        for (auto& it : theirs.items) {
            if (it.id == SWORD) it.id = PL; else if (it.id == PL) it.id = SWORD;
        }
        theirs.items.push_back({ 3999, "moon_staff" });
        theirs.blocks.push_back({ 999, "moon_rock", true });
        theirs.blocks.push_back({ 998, "moon_mist", false });
        for (auto& b : theirs.blocks) if (b.name == "planks") b.id = 997;
        proto::IdMap m;
        m.build(theirs);
        check(m.item(PL) == SWORD && m.item(SWORD) == PL && m.itemToServer(SWORD) == PL, "items: the same name, whatever the number");
        check(m.block(997) == PLANKS && m.block(999) == STONE && m.block(998) == BLOCK_AIR, "blocks: renumbered found; unknown solid â†’ stone, other â†’ air");
        check(m.missingItems.size() == 1 && m.missingItems[0] == "moon_staff" && m.missingBlocks.size() == 2, "  and what's missing is listed");
        // through the wire
        std::vector<proto::VoxelEdit> e{ { glm::ivec3(1, 2, 3), 997 }, { glm::ivec3(4, 5, 6), 999 } };
        auto bytes = proto::edits(e);
        wire::Reader rd(bytes); rd.u8();
        auto back = proto::readEdits(rd, &m);
        check(back.size() == 2 && back[0].block == PLANKS && back[1].block == STONE, "an Edits message read with the map");
        Inventory inv; inv.add(SWORD, 1);
        auto lb = proto::loadout(inv, false, &m);
        wire::Reader lr(lb); lr.u8();
        proto::LoadoutMsg lm = proto::readLoadout(lr);
        check(lm.slots[inv.find(SWORD)].itemID == PL, "a Loadout sent in the server's numbers");
        HumanIntent in; in.useItem = SWORD;
        wire::Writer iw; proto::putIntent(iw, in, &m);
        wire::Reader ir(iw.buf);
        check(proto::getIntent(ir).useItem == PL, "  and the item used");
    }

    std::printf("fighting\n");
    {
        // bob stands in front of alice; she swings
        Player* sb = sim.findPlayer(B.w->myId);
        sb->position = sa->position + glm::vec3(0, 0, -6);
        sb->velocity = glm::vec3(0);
        A.facing = glm::vec3(0, 0, -1);
        tickAll(30);
        A.w->events.clear(); B.w->events.clear();
        float before = sb->health;
        A.intent.attackLight = true;
        tickAll(60);
        check(sb->health < before, "alice's swing hits bob on the server (" + std::to_string((int)(before - sb->health)) + " damage)");
        check(std::fabs(B.w->me.health - sb->health) < 0.01f, "bob's client knows his health");
        bool ha = false, hb = false;
        for (auto& e : A.w->events) ha = ha || (e.kind == (uint8_t)SimEvent::Kind::Hit && e.a == A.w->myId && e.b == B.w->myId);
        for (auto& e : B.w->events) hb = hb || (e.kind == (uint8_t)SimEvent::Kind::Hit && e.b == B.w->myId);
        check(ha && hb, "and both are told about the hit");
        proto::BodyState st;
        check(B.w->sample(A.w->myId, st) && st.held == "sword" && (st.flags & proto::BodyState::F_COMBAT), "bob sees her with the sword drawn");
        A.w->me.combatStance = false;
        tickAll(10);
        sa = sim.findPlayer(A.w->myId);
    }

    std::printf("ground effects (Msg::Ground)\n");
    {
        // the server leaves a lightning strike by bob; both clients are told, by name, then told when it falls
        Player* sb = sim.findPlayer(B.w->myId);
        A.w->grounds.clear(); B.w->grounds.clear();
        const float beforeB = sb->health;
        check(sim.leaveGround("lightning_strike", sa->uuid, sb->position, glm::vec3(0, 0, 1), 1.0f, 0.25f, 2), "the server leaves a lightning strike by bob");
        tickAll(15);
        auto has = [](const std::vector<proto::GroundMsg>& v, int what, const char* id) -> const proto::GroundMsg* {
            for (const auto& g : v) if (g.what == what && g.id == id) return &g;
            return nullptr;
        };
        const proto::GroundMsg* la = has(A.w->grounds, 0, "lightning_strike");
        const proto::GroundMsg* lb = has(B.w->grounds, 0, "lightning_strike");
        check(la && lb && la->owner == A.w->myId && glm::length(la->at - sb->position) < 2.0f && std::fabs(la->delay - 0.25f) < 0.01f && la->pips == 2,
              "both clients are told it was left: by name, whose, where, its delay and pips");
        const proto::GroundMsg left = la ? *la : proto::GroundMsg();
        tickAll(240);
        const proto::GroundMsg* fa = has(A.w->grounds, 1, "lightning_strike");
        const proto::GroundMsg* fb = has(B.w->grounds, 1, "lightning_strike");
        check(fa && fb && fb->count >= 1 && sb->health < beforeB, "and when it falls (it hit bob on the server: " + std::to_string((int)(beforeB - sb->health)) + ")");

        // the client's world is a mirror: it draws the server's copy and makes, hits and summons nothing itself
        testworld::World cw;
        cw.sim.mirror = true;
        const glm::vec3 C(256.0f, (float)GROUND, 256.0f);
        Npc* dummy = cw.sim.npcs().spawn("dummy", C + glm::vec3(3, 0, 0), glm::vec3(0, 0, -1));
        const float dh = dummy ? dummy->health : 0.0f;
        check(!cw.sim.leaveGround("lightning_strike", 0, C, glm::vec3(0, 0, 1)), "a mirror leaves no ground effects of its own");
        check(cw.sim.mirrorGround(left.id, left.owner, C, left.dir, left.power, left.delay, left.pips) && cw.sim.groundEffects().size() == 1,
              "it copies the server's in");
        const size_t npcs = cw.sim.npcs().all().size();
        cw.sim.spellSummon("wolf_rune_storm", C, glm::vec3(0, 0, 1), 0, 10.0f);
        check(cw.sim.npcs().all().size() == npcs, "and calls up no summons (the server's come as its NPCs)");
        for (int i = 0; i < 240; i++) cw.sim.step(DT);
        check(dummy && dummy->health == dh && cw.sim.groundEffects().empty(), "the copy runs out without hitting anything, and is gone");
        A.w->grounds.clear(); B.w->grounds.clear();
        sb->health = sb->maxHealth;

        // a summons on the server: clients are told whose it is (its side: her wolf, not a wild one)
        sim.spellSummon("wolf_rune_storm", sa->position + glm::vec3(6, 0, 0), glm::vec3(0, 0, 1), sa->uuid, 30.0f);
        tickAll(30);
        bool told = false;
        for (auto& [id, body] : B.w->bodies) told = told || (body.info.type == "wolf_rune_storm" && body.info.summoner == A.w->myId);
        check(told, "a summons comes with whose it is (bob sees alice's wolf as hers)");
        for (auto& np : sim.npcs().all()) if (np->summoner == sa->uuid) np->health = 0.0f;
    }

    std::printf("spells and projectiles (Msg::Spell)\n");
    {
        // alice casts a firebolt on the server: both clients are told, by name, and told when it's gone
        Player* sb = sim.findPlayer(B.w->myId);
        A.w->spells.clear(); B.w->spells.clear();
        sa->facing = glm::vec3(0, 0, 1);
        check(sim.castNow(*sa, "firebolt"), "the server casts alice's firebolt");
        tickAll(15);
        auto find = [](const std::vector<proto::SpellMsg>& v, uint8_t what, const std::string& id) -> const proto::SpellMsg* {
            for (const auto& m : v) if (m.what == what && m.id == id) return &m;
            return nullptr;
        };
        using M = proto::SpellMsg;
        const M* cast = find(B.w->spells, M::Cast, "firebolt");
        check(cast && cast->owner == A.w->myId && cast->num > 0 && glm::length(cast->from - sa->position) < 20.0f && !cast->child,
              "bob is told it was cast: by name, whose, from where, its bolt's id");
        check(find(B.w->spells, M::Fx, "firebolt") && find(A.w->spells, M::Cast, "firebolt"), "  with its flash; alice is told too");
        const uint32_t boltId = cast ? cast->num : 0;
        tickAll(180);
        const M* gone = find(B.w->spells, M::Gone, "firebolt");
        check(gone && gone->num == boltId, "  and when its bolt is gone (hit, or out of range)");
        // a trap and its trigger: the rune, then the burst it sets off (a trigger's: shown to its caster too)
        B.w->spells.clear(); B.w->grounds.clear();
        check(sim.castNow(*sa, "frost_rune"), "alice lays a frost rune");
        tickAll(60);
        const M* rune = find(B.w->spells, M::Cast, "frost_rune");
        auto groundMsg = [&](uint8_t what) -> const proto::GroundMsg* {
            for (const auto& g : B.w->grounds) if (g.what == what && g.id == ground::Registry::spellId("frost_rune")) return &g;
            return nullptr;
        };
        check(rune && glm::length(glm::vec2(rune->at.x - sa->position.x, rune->at.z - sa->position.z)) > 1.0f && groundMsg(0),
              "  bob is told where it lies (the cast, and the rune itself as a ground effect: Msg::Ground)");
        Npc* walker = rune ? sim.npcs().spawn("dummy", rune->at + glm::vec3(0, 0.5f, 0), glm::vec3(0, 0, -1)) : nullptr;
        tickAll(60);
        const M* burst = find(B.w->spells, M::Cast, "frost_burst");
        check(groundMsg(1) && burst && burst->child, "  a dummy on it sets it off: bob's told it went off (so his copy goes), and its burst comes as a trigger's");
        if (walker) walker->health = 0.0f;
        if (sb) { sb->health = sb->maxHealth; sb->statuses.clear(); }
        // an arrow loosed: told by its kind, then gone
        B.w->spells.clear();
        if (const AttackDef* bow = gMovesets.attack("bow_quick")) { sa->attack = AttackState(); sa->attack.dir = glm::vec3(1, 0, 0); sim.shoot(*sa, *bow, sim.bodies()); }
        tickAll(15);
        const M* shot = find(B.w->spells, M::Shot, "arrow");
        check(shot && shot->owner == A.w->myId && glm::length(shot->dir) > 50.0f, "alice looses an arrow: bob is told (its kind, where, its speed)");
        tickAll(180);
        check(shot && [&] { for (const auto& m : B.w->spells) if (m.what == M::ShotGone && m.num == shot->num) return true; return false; }(), "  and when it's gone");

        // the client's world draws copies: they fly and stand, reach nobody, and go when the server says
        testworld::World cw;
        cw.sim.mirror = true;
        const glm::vec3 C(256.0f, (float)GROUND, 256.0f);
        Npc* dummy = cw.sim.npcs().spawn("dummy", C + glm::vec3(0, 0, 8), glm::vec3(0, 0, -1));
        const float dh = dummy ? dummy->health : 0.0f;
        SpellSystem& ss = cw.sim.spells();
        const spell::Def* fb = gSpells.find("firebolt");
        if (fb) ss.show(*fb, 999, C + glm::vec3(0, 10, 0), glm::vec3(0, 0, 1), C, 1.0f, 77);
        check(ss.bolts().size() == 1 && ss.bolts()[0].ghost, "a copy of the server's bolt flies here");
        for (int i = 0; i < 20; i++) cw.sim.step(DT);
        check(dummy && dummy->health == dh, "  through the dummy in its way, hurting nothing");
        if (fb) ss.gone(*fb, 999, 77, C);
        check(ss.bolts().empty(), "  gone when the server says");
        // a rune is a ground effect (spell:frost_rune): its copy comes as Msg::Ground, and goes when the server's acts
        const int fr = gGroundEffects.indexOf(ground::Registry::spellId("frost_rune"));
        if (dummy) cw.sim.mirrorGround(ground::Registry::spellId("frost_rune"), 999, dummy->position, glm::vec3(0, 0, 1), 1.0f, 0.0f, 0);
        for (int i = 0; i < 60; i++) cw.sim.step(DT);
        check(fr >= 0 && cw.sim.groundEffects().size() == 1 && dummy && dummy->statuses.empty(), "a copy of a rune lies under the dummy, and doesn't go off");
        if (dummy) cw.sim.groundActedThere(fr, dummy->position);
        check(cw.sim.groundEffects().empty(), "  until the server says it went off");
        cw.sim.mirrorShot(5, 999, "arrow", 0, C + glm::vec3(0, 8, -10), glm::vec3(0, 0, 150), 40.0f, 140.0f);
        for (int i = 0; i < 6; i++) cw.sim.step(DT);
        check(cw.sim.projectiles().size() == 1 && dummy && dummy->health == dh, "a copy of an arrow flies through the dummy");
        cw.sim.shotGone(5, 999, C);
        check(cw.sim.projectiles().empty(), "  gone when the server says");
        A.w->spells.clear(); B.w->spells.clear();
    }

    std::printf("a monster's swing (BodyState)\n");
    {
        Npc* wolf = sim.npcs().spawn("wolf", sa->position + glm::vec3(30, 0, 0), glm::vec3(-1, 0, 0));
        tickAll(10);
        if (wolf) { wolf->swing = 0; wolf->swingT = 0.0f; wolf->swingDone = true; }
        tickAll(14);                             // (others are shown a few ticks behind: the snapshots' delay)
        proto::BodyState st;
        const bool seen = wolf && B.w->sample(wolf->uuid, st);
        check(seen && (st.flags & proto::BodyState::F_MON_SWING) && st.monSwing == 0 && st.monSwingT > 0.0f,
              "bob's game is told the wolf is in its first swing, and how far in" +
              std::string(seen ? " (flags " + std::to_string(st.flags) + ", swing " + std::to_string((int)st.monSwing) + " at " + std::to_string(st.monSwingT) +
                          "; on the server " + std::to_string(wolf->swing) + ")" : " (not seen)"));
        if (wolf) wolf->health = 0.0f;
        tickAll(10);
    }

    std::printf("dying (game/Respawn.h)\n");
    {
        Player* sb = sim.findPlayer(B.w->myId);
        B.w->respawnInfoNew = false;
        sb->health = 0.0f;
        tickAll(60);
        check(B.w->respawnInfoNew && B.w->respawnInfo.options.size() == 1 && B.w->respawnInfo.options[0].first == respawn::Where::Portal,
              "bob dies: he's told he can come back at the world's spawn (\"" + (B.w->respawnInfo.options.empty() ? std::string() : B.w->respawnInfo.options[0].second) + "\")");
        tickAll(60 * 5);
        check(sb->dead(), "  5 s on: still down (nothing forces a respawn)");
        B.w->respawn(respawn::Where::Portal);
        tickAll(30);
        check(!sb->dead() && sb->health == sb->maxHealth && B.w->me.health == sb->maxHealth, "  he picks it: back, whole, and his client knows");
        check(glm::length(glm::vec2(sb->position.x - spawn.x, sb->position.z - spawn.z)) < 3.0f, "  at the spawn");
        B.w->respawn(respawn::Where::Portal);
        tickAll(30);
        check(!sb->dead(), "  (a pick when alive: nothing)");
    }

    std::printf("talking, searching, meals and the ATV on a server\n");
    {
        Player* sa1 = sim.findPlayer(A.w->myId);
        const glm::vec3 me = sa1 ? sa1->position : spawn;
        // a guard to talk to (game/Dialogue.h): the server says its lines
        Npc* guard = sim.npcs().spawn("guard", me + glm::vec3(6, 0, 0), glm::vec3(-1, 0, 0));
        tickAll(20);
        auto talkFrom = [&](TestClient& C, const std::string& op) {
            for (const std::string& m : C.w->talks) if (m.rfind(op + " ", 0) == 0) return m;
            return std::string();
        };
        A.w->talks.clear();
        A.w->talk("open " + std::to_string(guard->uuid));
        tickAll(20);
        const std::string hello = talkFrom(A, "line");
        check(!hello.empty() && hello.find(std::to_string(guard->uuid)) != std::string::npos && guard->menuWith == A.w->myId,
              "alice talks to a guard: the server holds it for her and says its greeting (\"" + hello + "\")");
        A.w->talks.clear();
        A.w->talk("ask 1");
        tickAll(20);
        check(!talkFrom(A, "line").empty(), "  she asks for news: another line");
        B.w->talks.clear();
        Player* sbT = sim.findPlayer(B.w->myId);
        const glm::vec3 bobWas = sbT ? sbT->position : spawn;
        if (sbT) { sbT->position = me + glm::vec3(4, 0, 6); sbT->velocity = glm::vec3(0); }
        tickAll(10);
        B.w->talk("open " + std::to_string(guard->uuid));
        tickAll(20);
        check(talkFrom(B, "busy").find("won't talk") != std::string::npos, "  bob can't talk to him meanwhile (\"" + talkFrom(B, "busy") + "\")");
        if (sbT) { sbT->position = bobWas; sbT->velocity = glm::vec3(0); }
        A.w->talk("bye");
        tickAll(30);
        check(guard->menuWith == 0, "  goodbye: he's free");
        B.w->talks.clear();
        B.w->talk("open " + std::to_string(guard->uuid));
        tickAll(20);
        check(B.w->talks.empty(), "  someone too far away gets nothing");
        // the fisherman trades (npcs.toml trader): "trade", and his stall is where he stands
        if (trade::gTraders.all().empty()) trade::gTraders.load();
        Npc* fisher = sim.npcs().spawn("fisherman", me + glm::vec3(-6, 0, 0), glm::vec3(1, 0, 0));
        tickAll(20);
        A.w->talks.clear();
        A.w->talk("open " + std::to_string(fisher->uuid));
        tickAll(20);
        check(talkFrom(A, "trade").find("fishing") != std::string::npos, "the fisherman: his trade menu (\"" + talkFrom(A, "trade") + "\")");
        if (sa1) {
            const uint16_t raw = gItems.find("sardine");
            const int coins = sa1->activeInventory().count(market::coinId());
            if (raw) sa1->activeInventory().add(raw, 1);
            tickAll(10);
            A.w->notices.clear();
            if (raw) A.w->request(shopreq::make("trade:fishing", "sell", raw, 1));
            tickAll(20);
            check(!raw || (sa1->activeInventory().count(raw) == 0 && sa1->activeInventory().count(market::coinId()) > coins), "  selling him a sardine works by him, with no stall (" +
                  (A.w->notices.empty() ? std::string() : A.w->notices.back()) + ")");
        }
        A.w->talk("bye");
        tickAll(20);
        // a dead bandit's pack (Msg::Container "b<id>")
        Npc* dead = sim.npcs().spawn("bandit", me + glm::vec3(0, 0, 8), glm::vec3(0, 0, -1));
        const uint16_t PL = gItems.find("planks");
        dead->pack.makeEmpty(); dead->pack.read().add(PL, 3);
        dead->health = 0.0f;
        tickAll(30);
        const std::string key = "b" + std::to_string(dead->uuid);
        A.w->boxChanged = false;
        A.w->container("open " + key);
        tickAll(20);
        check(A.w->boxChanged && A.w->boxText.rfind(key, 0) == 0 && A.w->boxText.find("planks") != std::string::npos, "searching a body: its pack comes");
        if (sa1) {
            const int had = sa1->inventory.count(PL);
            std::ostringstream o;
            Inventory box; box.storage = true; box.capacity = dead->pack.read().capacity;
            Inventory mine = sa1->inventory; mine.add(PL, 3);
            box.write(o, "c"); o << "--\n"; mine.write(o, "inv");
            A.w->container("set " + key + "\n" + o.str());
            tickAll(20);
            check(sa1->inventory.count(PL) == had + 3 && dead->pack.read().count(PL) == 0, "  she takes the planks off him");
            A.w->container("close");
            sa1->inventory.take(PL, 3);
        }
        B.w->boxChanged = false;
        B.w->container("open " + key);
        tickAll(20);
        check(!B.w->boxChanged, "  bob, far off, can't");
        // a meal on: the HUD's list (PlayerState food=)
        uint16_t meal = 0;
        for (uint16_t i = 1; i < 4000 && !meal; i++) if (gItems.get(i).meal()) meal = i;
        if (sa1 && meal) {
            const ItemDef& d = gItems.get(meal);
            sa1->eatFood(meal, d.foodHealth, d.foodStamina, d.foodRegen, d.foodDuration);
            tickAll(20);
            check(A.w->me.foods.size() == 1 && A.w->me.foods[0].item == meal, "a meal on: her client has it for the HUD (" + d.name + ")");
            sa1->foods.clear(); sa1->applyFood();
            tickAll(20);
            check(A.w->me.foods.empty(), "  and when it's gone");
        }
        // the ATV (sim/Atv.h): the server's, on and off by request, ridden by her inputs
        Atv* atv = sa1 ? sim.summonAtv(sa1->uuid, sa1->position, glm::vec3(1, 0, 0)) : nullptr;
        tickAll(30);
        bool sees = false;
        for (const proto::AtvState& st : B.w->atvs) sees = sees || (atv && st.id == atv->id && st.owner == A.w->myId);
        check(atv && sees, "her ATV: bob's client has it (Msg::Atvs)");
        if (atv) { sa1->position = atv->pos + atv->right() * -(Atv::WIDTH * 0.5f + 2.0f) - glm::vec3(0, 3, 0); sa1->velocity = glm::vec3(0); }
        tickAll(20);
        WorldRequest on; on.op = WorldRequest::Op::Ride; on.mode = 1; on.name = atv ? std::to_string(atv->id) : "0";
        A.w->request(on);
        tickAll(20);
        bool riderSent = false;
        for (const proto::AtvState& st : A.w->atvs) riderSent = riderSent || (st.rider == A.w->myId);
        check(atv && sa1->riding == atv->id && atv->rider == sa1->uuid && riderSent, "  she gets on: the server seats her, and says so");
        const glm::vec3 from = atv ? atv->pos : glm::vec3(0);
        A.intent.rideGas = true;
        for (int i = 0; i < 90; i++) { A.intent.rideGas = true; tickAll(1); }
        A.intent.rideGas = false;
        tickAll(5);
        const float went = atv ? glm::length(glm::vec2(atv->pos.x - from.x, atv->pos.z - from.z)) : 0.0f;
        check(went > 20.0f && glm::length(sa1->position - atv->seat()) < 12.0f, "  the gas, from her client: it drives off on the server, her on it (" + std::to_string((int)went) + " voxels)");
        WorldRequest off; off.op = WorldRequest::Op::Ride; off.mode = 0;
        A.w->request(off);
        tickAll(20);
        check(sa1->riding == 0 && atv->rider == 0, "  and off");
        WorldRequest steal = on;
        B.w->request(steal);
        tickAll(20);
        Player* sbR = sim.findPlayer(B.w->myId);
        check(sbR && sbR->riding == 0, "  bob, far from it, can't get on");
        sim.removeAtv(atv->id, false);
        tickAll(40);
        check(A.w->atvs.empty(), "  gone from the server: gone from the list");
        // the hammer's Build tab: a foundation as a request (game/PlanRequest.h), the plans back to everyone (Msg::Plans)
        if (sa1 && session.plans) {
            const uint16_t HAMMER = [] { for (uint16_t i = 1; i < 4000; i++) if (gItems.get(i).tool == ToolKind::Hammer) return i; return (uint16_t)0; }();
            const glm::ivec2 c0 = PlanManager::cell(sa1->position + glm::vec3(30, 0, 30));
            WorldRequest pq; pq.op = WorldRequest::Op::Plan;
            pq.name = planreq::line("found", c0.x, c0.y, c0.x + 2, c0.y + 2, (int)sa1->position.y, 3, "-");
            int hammers = 0;                               // (none on her for the first try: put back after)
            for (ItemStack& st : sa1->activeInventory().slots)
                if (!st.empty() && gItems.get(st.itemID).tool == ToolKind::Hammer) { hammers += st.count; st.clear(); }
            tickAll(120);                                  // (the request budget: ServerHost::allowed)
            A.w->notices.clear();
            A.w->request(pq);
            tickAll(30);
            check(session.plans->all().empty() && !A.w->notices.empty() && A.w->notices.back() == "that needs the hammer",
                  "a plan without a hammer: refused (" + std::to_string(session.plans->all().size()) + " plans, \"" + (A.w->notices.empty() ? std::string() : A.w->notices.back()) + "\")");
            if (HAMMER) sa1->activeInventory().add(HAMMER, 1);
            tickAll(10);
            A.w->notices.clear();
            A.w->request(pq);
            tickAll(40);
            check(session.plans->all().size() == 1 && !A.w->notices.empty() && A.w->notices.back().rfind("foundation 9 x 9 ft", 0) == 0,
                  "  with one: the server lays the foundation (\"" + (A.w->notices.empty() ? std::string() : A.w->notices.back()) + "\")");
            check(A.w->plansText.find("plan ") != std::string::npos && B.w->plansText == A.w->plansText, "  and both clients get the plans");
            WorldRequest farq = pq;
            farq.name = planreq::line("found", c0.x + 200, c0.y, c0.x + 202, c0.y + 2, (int)sa1->position.y, 3, "-");
            A.w->request(farq);
            tickAll(30);
            check(session.plans->all().size() == 1 && A.w->notices.back() == "too far away to build there", "  one far off: refused");
            pq.name = "undo";
            tickAll(120);
            A.w->request(pq);
            tickAll(40);
            check(session.plans->all().empty(), "  undo, on the server (" + std::to_string(session.plans->all().size()) + " left, \"" + (A.w->notices.empty() ? std::string() : A.w->notices.back()) + "\")");
            if (HAMMER) { sa1->activeInventory().take(HAMMER, 1); if (hammers) sa1->activeInventory().add(HAMMER, hammers); }
        }
        // dev tools and commands: an admin's only (ServerHost::admins)
        if (sa1) {
            const glm::ivec3 at = glm::ivec3(glm::floor(sa1->position)) + glm::ivec3(-20, 6, -20);
            EditBatch eb; eb.label = "fill";
            for (int i = 0; i < 4; i++) eb.set(at.x + i, at.y, at.z, STONE);
            A.w->notices.clear();
            A.w->devEdit(eb);
            A.w->command("give planks 5");
            tickAll(30);
            std::string seen; for (const std::string& n : A.w->notices) seen += " | " + n;
            check(session.world->typeAtVoxel(at.x, at.y, at.z) != STONE &&
                  A.w->notices.size() >= 2 && A.w->notices[0].find("admins") != std::string::npos && A.w->notices[1].find("admins") != std::string::npos,
                  "dev tools and commands: refused to someone who isn't an admin" + seen);
            host.admins.insert("alice");
            A.w->notices.clear();
            A.w->command("mode test");
            tickAll(30);
            check(sa1->mode == GameMode::Dev && A.w->me.mode == GameMode::Dev, "  an admin: \"mode test\" (her client hears)");
            A.w->devEdit(eb);
            tickAll(30);
            check(session.world->typeAtVoxel(at.x, at.y, at.z) == STONE && session.world->typeAtVoxel(at.x + 3, at.y, at.z) == STONE &&
                  A.w->world->typeAtVoxel(at.x + 3, at.y, at.z) == STONE, "  her dev fill: made by the server, and sent back");
            const int pl = sa1->activeInventory().count(gItems.find("planks"));
            A.w->command("give planks 5");
            tickAll(20);
            check(sa1->activeInventory().count(gItems.find("planks")) == pl + 5, "  give planks 5 (" + std::to_string(pl) + " -> " +
                  std::to_string(sa1->activeInventory().count(gItems.find("planks"))) + ", " + (A.w->notices.empty() ? std::string() : A.w->notices.back()) + ")");
            // the game's own console commands (game/Commands.cpp) run on the server too: a fill bob's game sees
            const glm::ivec3 f0 = at + glm::ivec3(0, 3, 0);
            A.w->command("fill " + std::to_string(f0.x) + " " + std::to_string(f0.y) + " " + std::to_string(f0.z) + " " +
                         std::to_string(f0.x + 2) + " " + std::to_string(f0.y) + " " + std::to_string(f0.z + 2) + " planks");
            for (int i = 0; i < 6; i++) { session.editor->flush(); tickAll(10); }
            check(session.world->typeAtVoxel(f0.x + 2, f0.y, f0.z + 2) == PLANKS && B.w->world->typeAtVoxel(f0.x + 1, f0.y, f0.z + 1) == PLANKS,
                  "  the game's console commands run on the server: her fill, seen by bob (" + (A.w->notices.empty() ? std::string() : A.w->notices.back()) + ")");
            { EditBatch un; un.label = "clear"; for (int x = 0; x < 3; x++) for (int z = 0; z < 3; z++) un.set(f0.x + x, f0.y, f0.z + z, BLOCK_AIR);
              session.editor->submit(std::move(un)); session.editor->flush(); }
            A.w->command("mode survival");
            tickAll(20);
            host.admins.clear();
            EditBatch back; back.label = "clear";
            for (int i = 0; i < 4; i++) back.set(at.x + i, at.y, at.z, BLOCK_AIR);
            session.editor->submit(std::move(back)); session.editor->flush();
            sa1->inventory.take(gItems.find("planks"), 5);
            tickAll(20);
        }
        // put the world back for what follows
        sim.npcs().all().erase(std::remove_if(sim.npcs().all().begin(), sim.npcs().all().end(),
                                              [&](auto& n) { return n->uuid == guard->uuid || n->uuid == fisher->uuid || n->uuid == dead->uuid; }), sim.npcs().all().end());
        if (sa1) { sa1->position = me; sa1->velocity = glm::vec3(0); }
        tickAll(20);
    }

    std::printf("a character of its own (Hello's character, game/Characters.h)\n");
    {
        // the server takes it as it comes (Eddie's choice), keeping only where it is in its world
        TestClient C;
        C.w = std::make_unique<ClientWorld>(listener.connect(lag), "/tmp/vrpg_cache");
        clients.push_back(&C);
        C.w->join("carl", Appearance(), "inv.i0=fishing_rod 1\ninv.i1=bread 4\npos=1 900 1\nlook_hair=5 1\n");
        tickAll(90);
        Player* cp = C.w->myId ? sim.findPlayer(C.w->myId) : nullptr;
        const uint16_t rod = gItems.find("fishing_rod"), bread = gItems.find("bread"), sword = gItems.find("iron_sword");
        check(C.w->state == ClientWorld::State::Joined && cp, "  joins with its character");
        check(cp && cp->inventory.count(rod) == 1 && cp->inventory.count(bread) == 4 && cp->inventory.count(sword) == 0,
              "  the server has what it carries (not the server's starter kit)");
        check(cp && cp->appearance.hairStyle == 5 && glm::length(cp->position - spawn) < 6.0f, "  its look too; where it stands is the server's (the spawn, not pos=)");
        check(C.w->me.inventory.count(bread) == 4, "  and tells the client so (it saves that into the character file)");
        clients.pop_back();
        C.w->leave();
        tickAll(10);
        C.stop();
    }

    std::printf("refused\n");
    {
        TestClient C;
        C.w = std::make_unique<ClientWorld>(listener.connect(), "/tmp/vrpg_cache");
        clients.push_back(&C);
        C.w->join("alice", Appearance());
        tickAll(5);
        check(C.w->state == ClientWorld::State::Refused && C.w->refusedWhy.find("already playing") != std::string::npos, "a name already playing is refused");
        clients.pop_back();
        auto raw = listener.connect();
        proto::Hello h; h.version = 99; h.name = "old";
        raw->send(proto::hello(h), net::Channel::Reliable);
        tickAll(2);
        net::Packet pk; bool refusedOld = false;
        while (raw->receive(pk)) { wire::Reader r(pk.data); refusedOld = refusedOld || (proto::Msg)r.u8() == proto::Msg::Refused; }
        check(refusedOld, "and so is a client of another version");
        auto junk = listener.connect();
        junk->send({ 1, 2, 3 }, net::Channel::Reliable);
        junk->send({ 2, 0xff, 0xff, 0xff }, net::Channel::Unreliable);
        tickAll(2);
        check(host.players() == 2, "garbled packets change nothing");
    }

    std::printf("leaving and coming back\n");
    glm::vec3 where = sa->position;
    A.w->leave();
    tickAll(10);
    check(host.players() == 1 && !B.w->bodies.count(A.w->myId), "alice leaves: bob stops seeing her");
    session.save(true, [&](const std::string& st) { host.savePlayers(st); });
    check(fs::exists(fs::path(W) / "players" / "alice.dat"), "her player file is saved by name");
    A.stop();
    A.w = std::make_unique<ClientWorld>(listener.connect(lag), "/tmp/vrpg_cache");
    A.keeper.reset();
    A.w->join("alice", Appearance());
    tickAll(40);
    Player* sa2 = sim.findPlayer(A.w->myId);
    check(sa2 && glm::length(sa2->position - where) < 1.0f && glm::length(A.w->me.position - where) < 1.0f, "she comes back where she left");

    std::printf("over the network (ENet, this machine)\n");
    {
        auto lst = net::enetListen(27993, 4);
        check((bool)lst, "a listener opens on a UDP port");
        auto cl = net::enetConnect("127.0.0.1", 27993);
        check((bool)cl, "a client starts connecting");
        if (lst && cl) {
            cl->send({ 7, 8, 9 }, net::Channel::Reliable);          // before the connection is up: waits
            std::shared_ptr<net::IConnection> sv;
            net::Packet pk; bool got = false, back = false;
            for (int i = 0; i < 300 && !back; i++) {
                lst->poll();
                if (!sv) sv = lst->accept();
                if (sv && !got && sv->receive(pk)) {
                    got = pk.data == std::vector<uint8_t>{ 7, 8, 9 } && pk.channel == net::Channel::Reliable;
                    sv->send({ 1 }, net::Channel::Unreliable);
                }
                if (cl->receive(pk)) back = pk.data == std::vector<uint8_t>{ 1 } && pk.channel == net::Channel::Unreliable;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            check(got, "what the client sent while connecting arrives, reliable");
            check(back, "and the server's reply comes back, unreliable");
            cl->close();
            for (int i = 0; i < 100 && sv && sv->connected(); i++) { lst->poll(); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
            check(sv && !sv->connected(), "closing is seen at the other end");
        }
        auto none = net::enetConnect("127.0.0.1", 27994);          // nobody there
        bool refusedFast = false;
        net::Packet pk;
        for (int i = 0; i < 2400 && none && none->connected(); i++) { none->receive(pk); std::this_thread::sleep_for(std::chrono::milliseconds(5)); }
        refusedFast = none && !none->connected();
        check(refusedFast, "connecting where no server listens gives up");
    }

    A.stop(); B.stop(); keeper.stop();
    host.kickAll("server stopping");
    session.close();
    fs::remove_all(W, ec);
    fs::remove_all("/tmp/vrpg_cache", ec);

    // â”€â”€ A realm on a server (server/RealmServer.h): the main world and
    //    a crypt instance, a player through the gate and back â”€
    std::printf("a realm server\n");
    {
        const char* RN = "_net_realm";
        fs::remove_all(std::string("saves/") + RN, ec);
        RealmServer server;
        server.log = [](const std::string&) {};
        GameSession* m = server.worlds.create(RN, 7, GameMode::Survival, WorldType::Flat, 32, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false);
        m->info.setRoamingSpawns(false);
        m->buildGenerator(); m->attach();
        m->sim.roaming.enabled = false;
        net::LoopbackListener rl([] { return gNow; });
        server.start(*m, false, rl);
        auto serve = [&](int ticks, const std::function<bool()>& until, std::vector<TestClient*> cs = {}) {
            for (int i = 0; i < ticks; i++) {
                gNow += DT;
                server.tick(DT);
                for (TestClient* c : cs) c->frame();
                if (i % 20 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(2));
                if (until && until()) return true;
            }
            return false;
        };
        check(server.portalCommand({ "open", "crypt" }).find("opens") != std::string::npos, "the console opens a crypt at the gate");
        bool seamless = serve(6000, [&] { return server.portals.seamlessMain; });
        check(seamless, "its world opens on the server with its own host, and the gate goes seamless");

        TestClient C;
        C.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        C.w->join("cara", Appearance());
        serve(600, [&] { return C.keeper && C.w->state == ClientWorld::State::Joined; }, { &C });
        check(C.w->state == ClientWorld::State::Joined && m->sim.players().size() == 1, "a player joins the main world");
        Player* sp = m->sim.players().empty() ? nullptr : m->sim.players()[0].get();
        // the realm as it sees it, and the gate's menu from the game
        serve(30, [&] { return C.w->realmChanged; }, { &C });
        PortalDirector seen;
        seen.readRemote(C.w->realmText);
        check(seen.remoteGates.size() == 1 && seen.realm.gateInstance() && !seen.inInstance() && seen.timerText().empty(),
              "it's told the realm: the main gate, the crypt open (no clock: it's not inside)");
        C.w->gate("close");
        serve(30, nullptr, { &C });
        check(server.portals.realm.gateInstance() != nullptr, "  closing it from afar: nothing");
        if (sp) { sp->position = server.portals.mainGate().arrival() + glm::vec3(0, 0.5f, 0); sp->velocity = glm::vec3(0.0f); }
        serve(30, nullptr, { &C });
        check(sp && seen.remoteGates[0].near(sp->position), "  (at the gate)");
        C.w->gate("close");
        serve(30, nullptr, { &C });
        check(server.portals.realm.gateInstance() == nullptr, "  at the gate: closed (nobody inside)");
        C.w->gate("open:crypt");
        serve(60, nullptr, { &C });
        check(server.portals.realm.gateInstance() != nullptr, "  and opened again from its menu");
        seamless = serve(6000, [&] { return server.portals.seamlessMain; }, { &C });
        check(seamless, "  (seamless again)");
        realm::Instance* inst = server.portals.realm.gateInstance();
        GameSession* I = inst ? server.worlds.get(server.portals.realm.worldName(*inst)) : nullptr;
        check(I && server.hostOf(I), "  (the crypt has a host)");
        // at the gate, walking in
        Gate g = server.portals.mainGate();
        PortalEnd ge = g.end();
        if (sp) { sp->position = ge.centre - ge.up * ge.half.y + ge.normal * 6.0f + glm::vec3(0, 0.5f, 0); sp->velocity = glm::vec3(0.0f); }
        C.intent.move = glm::vec2(-ge.normal.x, -ge.normal.z);
        C.facing = -ge.normal;
        bool told = serve(600, [&] { return C.w->travel; }, { &C });
        check(told, "walking into the gate: the client is told to join again");
        check(m->sim.players().empty() && I && I->sim.players().size() == 1, "  its body is in the crypt's simulation already");
        C.stop();
        C = TestClient();
        C.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        C.w->join("cara", Appearance());
        serve(600, [&] { return C.keeper && C.w->state == ClientWorld::State::Joined; }, { &C });
        check(C.w->state == ClientWorld::State::Joined && C.w->info.getWorldType() == WorldType::Dungeon, "joining again: in the crypt (a Dungeon world)");
        ServerHost* ih = I ? server.hostOf(I) : nullptr;
        check(ih && ih->players() == 1 && server.mainHost().players() == 0, "  the crypt's host has the player");
        serve(30, [&] { return C.w->realmChanged; }, { &C });
        seen.readRemote(C.w->realmText);
        check(seen.inInstance() && seen.remoteGates.size() >= 1 && seen.timerText().empty(), "  told it's inside: its gate; no clock for the HUD (it waits while you're in it)");
        // leaving inside, coming back: the file says where
        C.w->leave();
        serve(60, nullptr, { &C });
        C.stop();
        check(ih && ih->players() == 0 && I->sim.players().empty(), "leaving in the crypt: gone from it");
        C = TestClient();
        C.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        C.w->join("cara", Appearance());
        serve(600, [&] { return C.keeper && C.w->state == ClientWorld::State::Joined; }, { &C });
        check(I && I->sim.players().size() == 1, "  back again: in the crypt still (its file said so)");
        // the crypt closes: everyone out by the main gate
        C.intent = HumanIntent();
        server.portalCommand({ "close" });
        bool out = serve(120, [&] { return C.w->travel; }, { &C });
        check(out && m->sim.players().size() == 1, "the crypt closed: moved out to the main world, told to join again");
        if (!m->sim.players().empty())
            check(glm::length(m->sim.players()[0]->position - server.portals.mainGate().arrival()) < 4.0f, "  by the main gate");
        C.stop();
        // seamless: a client that watches the crypt already (a watch
        // connection: Hello's watch) walks through, and the two swap
        std::printf("  seamless\n");
        check(server.portalCommand({ "open", "crypt" }).find("opens") != std::string::npos, "  the crypt opened again");
        bool sm = serve(6000, [&] { return server.portals.seamlessMain; });
        realm::Instance* in2 = server.portals.realm.gateInstance();
        GameSession* I2 = in2 ? server.worlds.get(server.portals.realm.worldName(*in2)) : nullptr;
        check(sm && I2, "  seamless again");
        TestClient D;
        D.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        D.w->join("dee", Appearance());
        serve(600, [&] { return D.keeper && D.w->state == ClientWorld::State::Joined; }, { &D });
        PortalLink gl;
        for (const PortalLink& l : m->portals.links) if (l.kind == "gate") gl = l;
        ClientWorld watch(rl.connect(), "/tmp/vrpg_cache");
        watch.watch("dee", I2 ? I2->name() : std::string("?"), gl.b.centre);
        TestClient* dp = &D;
        auto pump = [&](int n, const std::function<bool()>& until) {
            return serve(n, [&] { watch.receive(); return until && until(); }, { dp });
        };
        pump(120, [&] { return watch.state == ClientWorld::State::Joined; });
        ServerHost* h2 = I2 ? server.hostOf(I2) : nullptr;
        check(watch.state == ClientWorld::State::Joined && h2 && h2->players() == 0 && h2->watcherNamed("dee"), "  a watch connection on the crypt: no body, counted as no player");
        Player* dpl = nullptr;
        for (auto& pl : m->sim.players()) dpl = pl.get();
        if (dpl) { PortalEnd ge2 = gl.a; dpl->position = ge2.centre - ge2.up * ge2.half.y + ge2.normal * 6.0f + glm::vec3(0, 0.5f, 0); dpl->velocity = glm::vec3(0.0f);
                   D.intent.move = glm::vec2(-ge2.normal.x, -ge2.normal.z); D.facing = -ge2.normal; }
        bool swapped = pump(600, [&] { return D.w->swapped; });
        check(swapped && !D.w->travel, "  walking in: told to swap, not to join again");
        check(D.w->swapTo == (I2 ? I2->name() : std::string()), "  (into the crypt)");
        check(h2 && h2->players() == 1 && !h2->watcherNamed("dee") && server.mainHost().watcherNamed("dee"),
              "  the crypt's watch connection is its player connection now; the main one watches");
        // the way back, her game seeing it first (Msg::Crossed) while her body on the server stands a hair short of the
        // gate, nothing more coming to move it (Eddie's laptops, 2026-12-23: thrown back where you'd started)
        if (I2 && dpl) {
            // what was still on its way when she left the main world isn't kept for when she's back
            HumanIntent late; late.move = glm::vec2(1, 0);
            for (int k = 0; k < 3; k++) D.w->sendInput(late, glm::vec3(1, 0, 0), 0.0f);
            D.w->crossed(I2->name());                            // (and her own word for the crossing the server's already made)
            pump(20, nullptr);
            ServerHost::Client* wc = server.mainHost().watcherNamed("dee");
            check(wc && wc->inputs.empty() && wc->crossTo.empty(), "  her last steps in the main world, late, aren't kept for her next visit");
            const PortalLink* back = nullptr;
            for (const PortalLink& l : I2->portals.links) if (l.a.world == m->name() || l.b.world == m->name()) back = &l;
            check(back != nullptr, "  the gate back");
            Player* in = I2->sim.players().empty() ? nullptr : I2->sim.players()[0].get();
            const uint64_t id = in ? in->uuid : 0;
            if (back && in) {
                const PortalEnd e = back->a.world.empty() ? back->a : back->b;
                in->position = e.centre - e.up * e.half.y + e.normal * 0.6f; in->velocity = glm::vec3(0.0f);
                watch.crossed(m->name());
                D.w->swapped = false;
                const bool went = pump(60, [&] { return m->sim.findPlayer(id) != nullptr; });
                check(went && I2->sim.players().empty(), "  her body, 0.6 short of it, is taken through in a moment");
                ServerHost::Client* back2 = nullptr;
                for (auto& c : server.mainHost().clients()) if (c->player && c->name == "dee") back2 = c.get();
                check(back2 && !back2->watching && h2->watcherNamed("dee"), "  and the two connections swap, as ever");
                const Player* out = m->sim.findPlayer(id);
                check(out && glm::length(out->position - (gl.a.centre - gl.a.up * gl.a.half.y)) < 3.0f, "  out of the main gate");
                // from across the world it's only a claim
                if (Player* pm = m->sim.findPlayer(id)) pm->position += glm::vec3(200.0f, 0.0f, 0.0f);
                D.w->becomePlayer(id, true);
                D.w->crossed(I2->name());
                pump(60, nullptr);
                check(m->sim.findPlayer(id) != nullptr, "  saying so from nowhere near a gate does nothing");
                // and in again, the last steps up to it lost on the way
                watch.becomeWatcher();
                if (Player* pm = m->sim.findPlayer(id)) { pm->position = gl.a.centre - gl.a.up * gl.a.half.y + gl.a.normal * 3.0f; pm->velocity = glm::vec3(0.0f); }
                D.w->crossed(I2->name());
                const bool in2 = pump(90, [&] { return I2->sim.findPlayer(id) != nullptr; });
                check(in2 && h2->players() == 1, "  in again, her last steps lost on the way: taken through all the same");
            }
        }
        D.stop();

        // from another game's gate (docs/engine/characters.md): its worlds listed, one watched round its gate, walked into
        // with a character of its own (Msg::WorldList, Msg::Arrive)
        std::printf("  walking in from another game's gate\n");
        {
            ClientWorld L(rl.connect(), "/tmp/vrpg_cache");
            L.askWorlds("fay");
            serve(120, [&] { L.receive(); return L.listed; });
            const std::string crypt = I2 ? I2->name() : std::string("?");
            const size_t at = L.worldList.find("world " + crypt + " 1 0 1 ");
            check(L.listed && at != std::string::npos, "  the list has the crypt, open, with dee in it (\"" + L.worldList.substr(0, 80) + "\")");
            bool keptListed = false;
            for (const realm::DungeonKind& k : realm::gDungeonKinds.all())
                if (k.persistent && k.menu) keptListed = keptListed || L.worldList.find("/instances/" + k.id + " 0 1 0 " + k.name) != std::string::npos;
            check(keptListed, "  and the kept worlds, not open yet");
            const bool mainGate = server.portals.realm.hasGate && server.portals.realm.gateBuilt;
            check(mainGate && L.worldList.find("world " + m->name() + " ") != std::string::npos && L.worldList.find("(main world)") != std::string::npos,
                  "  and the server's main world, by its gate");
            serve(10, [&] { L.receive(); return false; });
            check(L.state == ClientWorld::State::Refused || L.state == ClientWorld::State::Closed, "  (asking for the list isn't joining)");

            ClientWorld F(rl.connect(), "/tmp/vrpg_cache");
            F.watch("fay", crypt, glm::vec3(0.0f));          // (no point: round its gate)
            serve(600, [&] {
                F.receive();
                if (F.needsGenerator()) F.buildGenerator();
                return F.state == ClientWorld::State::Joined && F.realmChanged && F.realmText.find("\ngate ") != std::string::npos;
            });
            check(F.watching && F.state == ClientWorld::State::Joined && h2 && h2->watcherNamed("fay"), "  a watch on the crypt, from nowhere on this server");
            check(F.realmText.find("\ngate ") != std::string::npos, "  told where the crypt's gate is (to draw it through ours)");
            const dungeon::Run* run = I2 ? I2->dungeon() : nullptr;
            const glm::vec3 out = run && run->hasEntryGate() ? run->entryGate().arrival() + glm::vec3(0.0f, 0.5f, 0.0f) : glm::vec3(0.0f);
            proto::ArriveMsg a;
            a.character = "inv.i0=bread 3\nlook_hair=4 1\n";
            a.at = out; a.facing = glm::vec3(1, 0, 0);
            F.arrive(a);
            serve(120, [&] { F.receive(); return F.myId != 0; });
            Player* fp = F.myId && I2 ? I2->sim.findPlayer(F.myId) : nullptr;
            check(fp && h2->players() == 2 && !h2->watcherNamed("fay"), "  walked through: a player in the crypt now, on the same connection");
            check(fp && fp->inventory.count(gItems.find("bread")) == 3 && fp->appearance.hairStyle == 4, "  with the character it brought");
            check(fp && glm::length(fp->position - out) < 3.0f, "  where it came out (by the crypt's gate)");
            F.leave();
            serve(20, [&] { F.receive(); return false; });

            // its main world, the same way: out of the gate by its spawn
            ClientWorld G(rl.connect(), "/tmp/vrpg_cache");
            G.watch("gus", m->name(), glm::vec3(0.0f));
            serve(600, [&] {
                G.receive();
                if (G.needsGenerator()) G.buildGenerator();
                return G.state == ClientWorld::State::Joined && G.realmChanged && G.realmText.find("\ngate ") != std::string::npos;
            });
            check(G.watching && G.state == ClientWorld::State::Joined && server.mainHost().watcherNamed("gus"), "  a watch on the main world, round its gate");
            const glm::vec3 mout = server.portals.mainGate().arrival() + glm::vec3(0.0f, 0.5f, 0.0f);
            proto::ArriveMsg ga; ga.character = "inv.i0=bread 2\n"; ga.at = mout; ga.facing = glm::vec3(0, 0, 1);
            G.arrive(ga);
            serve(120, [&] { G.receive(); return G.myId != 0; });
            Player* gp = G.myId ? m->sim.findPlayer(G.myId) : nullptr;
            check(gp && glm::length(gp->position - mout) < 3.0f && gp->inventory.count(gItems.find("bread")) == 2,
                  "  walked through: in the main world, by its gate, with what it brought");
            G.leave();
            serve(20, [&] { G.receive(); return false; });
        }

        // dying on a realm server (game/Respawn.h): a bonfire at home, the crypt's portal, and back home from there
        std::printf("  dying\n");
        TestClient E;
        E.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        E.w->join("eve", Appearance());
        serve(600, [&] { return E.keeper && E.w->state == ClientWorld::State::Joined; }, { &E });
        Player* ep = nullptr;
        for (auto& pl : m->sim.players()) if (pl->uuid == E.w->myId) ep = pl.get();
        check(ep != nullptr, "  eve joins the main world");
        const glm::vec3 home = glm::vec3(m->gen->spawnPoint(m->world->sizeX(), m->world->sizeZ()));
        const glm::ivec3 fireAt((int)home.x + 6, (int)home.y, (int)home.z + 6);
        StructureInstance* fire = m->structs->place(gStructures.find("bonfire"), fireAt, 0, EditSource::Player, 0);
        if (ep) { ep->position = glm::vec3(fireAt) + glm::vec3(2.5f, 0.5f, 0.5f); ep->velocity = glm::vec3(0.0f); }
        serve(30, nullptr, { &E });
        WorldRequest rest; rest.op = WorldRequest::Op::Rest; rest.name = fire ? std::to_string(fire->id) : "0";
        E.w->request(rest);
        serve(30, nullptr, { &E });
        check(ep && ep->respawnAt.bonfire.world == m->name() && ep->respawnAt.bonfire.what == "Bonfire", "  she rests at a bonfire: the server keeps it as her respawn spot");
        // roasting by the fire is the server's (game/CraftRequest.h): her pack there changes, and comes back to her
        {
            const uint16_t raw = gItems.find("sardine"), done = gItems.find("roasted_sardine");
            if (ep) { ep->activeInventory().add(raw, 3); }
            serve(30, nullptr, { &E });
            const int had = E.w->me.inventory.count(raw);
            E.w->notices.clear();
            E.w->request(craftreq::make("roast", "", raw, 2));
            serve(30, nullptr, { &E });
            check(raw && done && ep && ep->activeInventory().count(raw) == 1 && ep->activeInventory().count(done) == 2,
                  "  she roasts 2 of her 3 sardines at the fire: the server's pack has them roasted");
            check(had == 3 && E.w->me.inventory.count(done) == 2 && !E.w->notices.empty() && E.w->notices.back().rfind("roasted 2", 0) == 0,
                  "  and her own pack and the notice say so (\"" + (E.w->notices.empty() ? std::string() : E.w->notices.back()) + "\")");
            // away from any fire: refused, nothing changes
            const glm::vec3 by = ep ? ep->position : glm::vec3(0.0f);
            if (ep) { ep->position = by + glm::vec3(0.0f, 0.0f, -20.0f); ep->velocity = glm::vec3(0.0f); }
            serve(30, nullptr, { &E });
            E.w->notices.clear();
            E.w->request(craftreq::make("roast", "", raw, 1));
            serve(30, nullptr, { &E });
            check(ep && ep->activeInventory().count(raw) == 1 && !E.w->notices.empty() && E.w->notices.back() == "you need to be by a fire",
                  "  away from the fire the server won't roast it (\"" + (E.w->notices.empty() ? std::string() : E.w->notices.back()) + "\")");
            if (ep) { ep->position = by; ep->velocity = glm::vec3(0.0f); }
        }
        // selling and the bank are the server's too (game/ShopRequest.h): at a market and a bank chest that are there
        {
            const uint16_t raw = gItems.find("sardine"), coin = market::coinId();
            const glm::ivec3 stallAt = fireAt + glm::ivec3(30, 0, -10);   // (well away from the bed below)
            m->structs->place(gStructures.find("fish_market"), stallAt, 0, EditSource::Player, 0);
            m->structs->place(gStructures.find("bank_chest"), stallAt + glm::ivec3(6, 0, 0), 0, EditSource::Player, 0);
            if (ep) { ep->position = glm::vec3(stallAt) + glm::vec3(3.0f, 0.5f, -2.0f); ep->velocity = glm::vec3(0.0f); }
            serve(30, nullptr, { &E });
            const int coins0 = ep ? ep->activeInventory().count(coin) : 0;
            E.w->notices.clear();
            E.w->request(shopreq::make("market", "sell", raw, 1));
            serve(30, nullptr, { &E });
            const int price = gItems.get(raw).value;
            check(coin && ep && ep->activeInventory().count(raw) == 0 && ep->activeInventory().count(coin) == coins0 + price,
                  "  she sells her last sardine at the fish market: the server pays her " + std::to_string(price) + " coins");
            E.w->request(shopreq::make("bank", "coins"));
            serve(30, nullptr, { &E });
            check(ep && ep->bank.count(coin) == coins0 + price && ep->activeInventory().count(coin) == 0 &&
                  E.w->me.bank.count(coin) == coins0 + price && E.w->me.inventory.count(coin) == 0,
                  "  and banks the coins: the server's bank has them, and so does the bank her client shows");
            if (ep) { ep->position += glm::vec3(0.0f, 0.0f, -24.0f); ep->velocity = glm::vec3(0.0f); }
            serve(30, nullptr, { &E });
            E.w->notices.clear();
            E.w->request(shopreq::make("bank", "out", coin, 1));
            serve(30, nullptr, { &E });
            check(ep && ep->bank.count(coin) == coins0 + price && !E.w->notices.empty() && E.w->notices.back() == "you need to be at a bank chest",
                  "  away from the bank chest the server keeps her coins in it (\"" + (E.w->notices.empty() ? std::string() : E.w->notices.back()) + "\")");
            if (ep) { ep->position = glm::vec3(fireAt) + glm::vec3(2.5f, 0.5f, 0.5f); ep->velocity = glm::vec3(0.0f); ep->health = ep->maxHealth; }
            check(ep && !ep->dead(), "  (and she's fine after all that walking about)");
        }
        // fishing (game/FishRequest.h): her client plays the rod, the server gives what it lands
        {
            if (fishing::gFish.all.empty()) fishing::gFish.load();
            const fishing::Catch* sard = nullptr;
            for (const fishing::Catch& k : fishing::gFish.all) if (k.item == "sardine") sard = &k;
            const uint16_t raw = gItems.find("sardine"), rodItem = gItems.find("fishing_rod");
            const glm::ivec3 pool = fireAt + glm::ivec3(-6, 0, -6);
            EditBatch b; b.set(pool.x, pool.y, pool.z, BLOCK_WATER); m->editor->apply(std::move(b));
            if (ep) ep->activeInventory().add(rodItem, 1);
            serve(30, nullptr, { &E });
            const int had = ep ? ep->activeInventory().count(raw) : 0;
            E.w->notices.clear();
            if (sard) E.w->request(fishreq::landed(*sard, glm::vec3(pool) + 0.5f, 7.0f, "sea"));
            serve(30, nullptr, { &E });
            check(sard && ep && ep->activeInventory().count(raw) == had + 1 && ep->journal.has(*sard) && E.w->me.journal.has(*sard),
                  "  she lands a sardine on a server: it's in the server's pack, and in her journal on both sides");
            serve(100, nullptr, { &E });
            E.w->notices.clear();
            if (sard) E.w->request(fishreq::landed(*sard, glm::vec3(pool + glm::ivec3(0, 0, 12)) + 0.5f, 7.0f, "sea"));
            serve(30, nullptr, { &E });
            check(ep && ep->activeInventory().count(raw) == had + 1 && !E.w->notices.empty() && E.w->notices.back() == "the bobber isn't in water",
                  "  a catch on dry ground is refused (\"" + (E.w->notices.empty() ? std::string() : E.w->notices.back()) + "\")");
            serve(100, nullptr, { &E });
            E.w->notices.clear();
            if (sard) E.w->request(fishreq::landed(*sard, glm::vec3(pool) + 0.5f, 7.0f, "swamp"));
            serve(30, nullptr, { &E });
            check(ep && ep->activeInventory().count(raw) == had + 1 && !E.w->notices.empty() && E.w->notices.back() == "that doesn't live in this water",
                  "  and a sea fish from a swamp (\"" + (E.w->notices.empty() ? std::string() : E.w->notices.back()) + "\")");
            if (ep) ep->activeInventory().take(raw, ep->activeInventory().count(raw));
        }
        // and sleeps in a bed: a spot of its own (the bonfire stays)
        const glm::ivec3 bedAt((int)home.x - 8, (int)home.y, (int)home.z + 6);
        StructureInstance* bedS = m->structs->place(gStructures.find("bed"), bedAt, 0, EditSource::Player, 0);
        if (ep) { ep->position = glm::vec3(bedAt) + glm::vec3(0.5f, 0.5f, 3.5f); ep->velocity = glm::vec3(0.0f); }
        serve(30, nullptr, { &E });
        rest.name = bedS ? std::to_string(bedS->id) : "0";
        E.w->request(rest);
        serve(30, nullptr, { &E });
        check(bedS && ep && ep->respawnAt.bed.world == m->name() && ep->respawnAt.bonfire.what == "Bonfire",
              "  then sleeps in a bed: that's her bed spot, the bonfire still hers" +
              std::string(bedS && ep && ep->respawnAt.bed.world == m->name() && ep->respawnAt.bonfire.what == "Bonfire" ? "" :
                  std::string(" (bed ") + (bedS ? "placed" : "not placed") + ", bed spot '" + (ep ? ep->respawnAt.bed.world : std::string("?")) +
                  "', bonfire '" + (ep ? ep->respawnAt.bonfire.what : std::string("?")) + "', " + (ep && ep->dead() ? "dead" : "alive") +
                  ", " + std::to_string(bedS && ep ? glm::length(glm::vec3(bedS->origin) - ep->position) : -1.0f) + " from it" +
                  ", notices: " + (E.w->notices.empty() ? std::string("none") : E.w->notices.back()) + ")"));
        // through the gate into the crypt, and down in there
        if (ep) { PortalEnd ge3 = gl.a; ep->position = ge3.centre - ge3.up * ge3.half.y + ge3.normal * 6.0f + glm::vec3(0, 0.5f, 0); ep->velocity = glm::vec3(0.0f);
                  E.intent.move = glm::vec2(-ge3.normal.x, -ge3.normal.z); E.facing = -ge3.normal; }
        bool through = serve(600, [&] { return E.w->travel; }, { &E });
        E.stop();
        E = TestClient();
        E.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        E.w->join("eve", Appearance());
        serve(600, [&] { return E.keeper && E.w->state == ClientWorld::State::Joined; }, { &E });
        ep = nullptr;
        if (I2) for (auto& pl : I2->sim.players()) if (pl->uuid == E.w->myId) ep = pl.get();
        check(through && ep && ep->respawnAt.portal.world == I2->name(), "  through the gate into the crypt: its portal is her portal spot");
        if (ep) { E.intent = HumanIntent(); ep->health = 0.0f; }
        E.w->respawnInfoNew = false;
        serve(60, [&] { return E.w->respawnInfoNew; }, { &E });
        const auto& ro = E.w->respawnInfo.options;
        check(ro.size() == 3 && ro[0].first == respawn::Where::Portal && ro[1].first == respawn::Where::Bonfire && ro[2].first == respawn::Where::Bed,
              "  down in the crypt: told the portal, the bonfire and the bed");
        check(ro.size() == 3 && ro[1].second == "Respawn at the bonfire (home)" && ro[2].second.rfind("Respawn at the ", 0) == 0 && ro[2].second.find("(home)") != std::string::npos,
              "  \"" + (ro.size() == 3 ? ro[1].second + "\", \"" + ro[2].second : std::string()) + "\"");
        E.w->respawn(respawn::Where::Bonfire);
        bool told2 = serve(120, [&] { return E.w->travel; }, { &E });
        Player* back = nullptr;
        for (auto& pl : m->sim.players()) if (pl->uuid == E.w->myId) back = pl.get();
        check(told2 && back && !back->dead(), "  she picks the bonfire: moved home, alive, her client told to join again");
        check(back && glm::length(back->position - (glm::vec3(fireAt) + glm::vec3(2.5f, 0.5f, 0.5f))) < 2.0f, "  by the bonfire");
        bool inCrypt = false;
        if (I2) for (auto& pl : I2->sim.players()) inCrypt = inCrypt || pl->uuid == E.w->myId;
        check(I2 && !inCrypt, "  (gone from the crypt)");
        E.stop();
        server.shutdown("done");
        server.closeAll(false);
        fs::remove_all(std::string("saves/") + RN, ec);
        fs::remove_all("/tmp/vrpg_cache", ec);
    }

    // ── The golden pole on a server (world/Corruption.h; RealmServer tickCorruptions) ──
    std::printf("the golden pole on a server\n");
    {
        const char* RN = "_net_pole";
        fs::remove_all(std::string("saves/") + RN, ec);
        RealmServer server;
        server.log = [](const std::string&) {};
        GameSession* m = server.worlds.create(RN, 9, GameMode::Survival, WorldType::Flat, 32, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false);
        m->info.setRoamingSpawns(false);
        m->buildGenerator(); m->attach();
        m->sim.roaming.enabled = false;
        net::LoopbackListener rl([] { return gNow; });
        server.start(*m, false, rl);
        auto serve = [&](int ticks, const std::function<bool()>& until, std::vector<TestClient*> cs = {}) {
            for (int i = 0; i < ticks; i++) {
                gNow += DT;
                server.tick(DT);
                for (TestClient* c : cs) c->frame();
                if (i % 20 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(2));
                if (until && until()) return true;
            }
            return false;
        };
        TestClient C;
        C.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        C.w->join("pia", Appearance());
        serve(600, [&] { return C.keeper && C.w->state == ClientWorld::State::Joined; }, { &C });
        Player* sp = m->sim.players().empty() ? nullptr : m->sim.players()[0].get();
        check(sp != nullptr, "a player joins");
        // a pole by her
        uint16_t poleType = 0;
        for (uint16_t i = 0; i < 4000 && !poleType; i++) if (const StructureType* t = gStructures.get(i); t && t->station == "pole") poleType = i;
        const glm::ivec3 pole = glm::ivec3(sp ? sp->position : glm::vec3(0)) + glm::ivec3(6, 0, 0);
        StructureInstance* pi = poleType ? m->structs->place(poleType, pole, 0, EditSource::Command, 0) : nullptr;
        check(pi != nullptr, "a golden pole beside her");
        const glm::ivec3 po = pi ? pi->origin : pole;
        C.w->gate("pole 0 0 0");
        serve(30, nullptr, { &C });
        check(m->corruption.phase == corruption::Phase::None, "  touching a pole that isn't there: nothing");
        C.w->gate("pole " + std::to_string(po.x) + " " + std::to_string(po.y) + " " + std::to_string(po.z));
        serve(30, nullptr, { &C });
        check(m->corruption.phase == corruption::Phase::Spreading && server.portals.realm.instances.size() == 1, "she touches it: the spread begins, a pocket instance made");
        bool told = false;
        for (const std::string& n : C.w->notices) told = told || n.rfind("The pole burns", 0) == 0;
        check(told, "  she's told (everyone in the world is)");
        serve(30, [&] { return C.w->realmChanged; }, { &C });
        auto remoteState = [&](const std::string& text) {
            std::string lines;
            std::istringstream in(text);
            for (std::string l; std::getline(in, l);) if (l.rfind("corrupt ", 0) == 0) lines += l.substr(8) + "\n";
            corruption::State s; s.read(lines);
            return s;
        };
        corruption::State seen = remoteState(C.w->realmText);
        check(seen.phase == corruption::Phase::Spreading && glm::length(seen.centre - m->corruption.centre) < 0.01f && seen.radius == m->corruption.radius,
              "  her game is told the corruption with the realm (for the red, the ring, the wall)");
        bool open = false;                       // (the copying is on worker threads: real time, not ticks)
        for (int k = 0; k < 1500 && !open; k++) {
            open = serve(6, [&] { return m->corruption.phase == corruption::Phase::Open; }, { &C });
            if (!open) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        check(open, "the spread finishes on the server (" + std::to_string((int)m->corruption.t) + " s)");
        GameSession* P = server.worlds.get(m->corruption.world);
        bool crossed = serve(60 * 20, [&] { P = server.worlds.get(m->corruption.world); return P && !P->sim.players().empty(); }, { &C });
        check(crossed && m->sim.players().empty() && C.w->travel, "inside the circle: moved into the pocket where she stands, her game told to join it");
        Player* pp = P && !P->sim.players().empty() ? P->sim.players()[0].get() : nullptr;
        check(pp && sp && glm::length(glm::vec2(pp->position.x - po.x, pp->position.z - po.z)) < 12.0f, "  (by the pole still)");
        C.stop();
        C = TestClient();
        C.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        C.w->join("pia", Appearance());
        serve(600, [&] { return C.keeper && C.w->state == ClientWorld::State::Joined && C.w->realmChanged; }, { &C });
        check(C.w->state == ClientWorld::State::Joined && remoteState(C.w->realmText).pocket, "joining again: in the pocket, told so");
        if (pp && P) {
            auto opts = server.respawnChoices(*P, *pp);
            const bool outside = !opts.empty() && opts[0].spot.world == m->name() &&
                glm::length(glm::vec2(opts[0].spot.pos.x - m->corruption.centre.x, opts[0].spot.pos.z - m->corruption.centre.z)) > m->corruption.radius;
            check(outside, "  dying in there would bring her back just outside the circle, at home");
        }
        // the boss rises; it falls; the pocket closes and she's put back where she stands
        bool boss = serve(60 * 10, [&] { return P && P->corruption.bossSpawned; }, { &C });
        check(boss, "the pocket's boss rises");
        for (auto& n : P->sim.npcs().all()) if (n->typeId == P->corruption.boss) n->health = 0.0f;
        const glm::vec3 stood = pp ? pp->position : glm::vec3(0);
        // something left lying in the pocket: when it closes, it's at the same place at home (Eddie)
        const NpcType* bossType = gNpcTypes.find(P->corruption.boss);
        const uint16_t LOST = gItems.find("planks"), PRIZE = bossType && !bossType->prize.empty() ? gItems.find(bossType->prize[0].item) : (uint16_t)0;
        const glm::vec3 lostAt = stood + glm::vec3(30.0f, 2.0f, 0.0f);
        if (P->ground) P->ground->drop(LOST, 4, lostAt, glm::vec3(0.0f));
        bool home = serve(60 * 40, [&] { return !m->sim.players().empty(); }, { &C });
        check(home && m->corruption.phase == corruption::Phase::Done, "it falls: the pocket closes, she's back home, the pole spent");
        check(m->sim.day.time < 0.02f, "  midnight as the red sky ends (" + std::to_string(m->sim.day.time * 24.0f) + " h)");
        {
            serve(60 * 9, [&] { return m->corruption.glowRing() > 60.0f; }, { &C });
            corruption::State g; g.read(m->corruption.text());                   // (the lines that world's players are sent)
            check(m->corruption.glows() && m->corruption.glowRing() > 60.0f && g.glows() && g.glowLake == "big", "  and the big lake turning to light, and her game told (" + std::to_string((int)m->corruption.glowRing()) + " out; hers " + std::to_string(g.glowAge) + " s, " + g.glowLake + ")");
        }
        {
            int lost = 0, prizes = 0;
            for (const auto& d : m->ground->all()) {
                if (d.item == LOST && glm::length(glm::vec2(d.pos.x - lostAt.x, d.pos.z - lostAt.z)) < 16.0f) lost += d.count;   // (a world drop scatters a little)
                if (PRIZE && d.item == PRIZE) prizes++;
            }
            if (home && PRIZE) prizes += m->sim.players()[0]->activeInventory().count(PRIZE);
            check(lost == 4, "  what was left on the pocket's ground lies in the same place at home (" + std::to_string(lost) + ")");
            check(!PRIZE || prizes == 1, "  and the boss's prize (" + (PRIZE ? gItems.get(PRIZE).name : std::string("none")) + ") came out with her");
        }
        if (home) check(glm::length(glm::vec2(m->sim.players()[0]->position.x - stood.x, m->sim.players()[0]->position.z - stood.z)) < 8.0f,
                        "  where she stood");
        C.stop();
        // ── a second pole in the same world: its own pocket and boss, the first one staying cold ──
        C = TestClient();
        C.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        C.w->join("pia", Appearance());
        serve(600, [&] { return C.keeper && C.w->state == ClientWorld::State::Joined && !m->sim.players().empty(); }, { &C });
        if (!m->sim.players().empty()) {
            auto touch = [&](glm::ivec3 o) { C.w->gate("pole " + std::to_string(o.x) + " " + std::to_string(o.y) + " " + std::to_string(o.z)); serve(30, nullptr, { &C }); };
            touch(po);
            check(m->corruption.phase == corruption::Phase::Done, "the first pole again: cold");
            const uint16_t ember = gStructures.find("golden_pole_ember");
            StructureInstance* e = ember ? m->structs->place(ember, glm::ivec3(m->sim.players()[0]->position) + glm::ivec3(-8, 0, -12), 0, EditSource::Command, 0) : nullptr;
            check(e != nullptr, "a second golden pole beside her");
            const glm::ivec3 eo = e ? e->origin : glm::ivec3(0);
            touch(eo);
            check(m->corruption.phase == corruption::Phase::Spreading && m->corruption.kind == "ember_pocket" && m->corruption.spent.size() == 1 &&
                  m->corruption.isSpent(glm::vec3(po) + glm::vec3(0.5f, 0.0f, 0.5f)), "  she touches it: its own pocket (" + m->corruption.kind + "), the first one still spent");
            check(remoteState(C.w->realmText).kind == "ember_pocket", "  her game knows which (for the purple sky)");
            bool open2 = false;
            for (int k = 0; k < 1500 && !open2; k++) {
                open2 = serve(6, [&] { return m->corruption.phase == corruption::Phase::Open; }, { &C });
                if (!open2) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            GameSession* Q = nullptr;
            const bool in = serve(60 * 20, [&] { Q = server.worlds.get(m->corruption.world); return Q && !Q->sim.players().empty(); }, { &C });
            check(open2 && in && Q->corruption.boss == "flame_tyrant" && Q->corruption.kind == "ember_pocket", "  it opens, she's moved in, its boss the Flame Tyrant");
        } else check(false, "back in her world for the second pole");
        C.stop();
        // ── the fountain: a pocket with no boss and her own sky; touching it in there brings her home, unspent ──
        if (GameSession* Q = server.worlds.get(m->corruption.world); Q && Q != m) server.portals.removeInstance(m->corruption.instance);
        serve(30, nullptr, {});
        C = TestClient();
        C.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
        C.w->join("pia", Appearance());
        serve(600, [&] { return C.keeper && C.w->state == ClientWorld::State::Joined && !m->sim.players().empty(); }, { &C });
        if (!m->sim.players().empty()) {
            auto touch = [&](glm::ivec3 o) { C.w->gate("pole " + std::to_string(o.x) + " " + std::to_string(o.y) + " " + std::to_string(o.z)); serve(30, nullptr, { &C }); };
            const uint16_t ft = gStructures.find("shrine_fountain");
            StructureInstance* f = nullptr;
            for (glm::ivec3 d : { glm::ivec3(16, 0, 0), glm::ivec3(-16, 0, 0), glm::ivec3(0, 0, 16), glm::ivec3(0, 0, -16) })
                if (!f && ft) f = m->structs->place(ft, glm::ivec3(m->sim.players()[0]->position) + d, 0, EditSource::Command, 0);
            check(f != nullptr, "a fountain beside her");
            const glm::ivec3 fo = f ? f->origin : glm::ivec3(0);
            m->sim.day.time = 0.62f;
            if (auto* fk = const_cast<realm::DungeonKind*>(realm::gDungeonKinds.find("fountain_pocket"))) {   // (this world's small; two quick rooms)
                fk->courseDistance = 700; fk->courseRise = 200;
                fk->arenaDistance = 400;
                fk->arena = { { "night", { { "slime" }, { "slime", "slime" } } }, { "red_moon", { { "slime" } } } };
                fk->arenaPrizes = { "ice_staff" };
                fk->duelDistance = 400;
                fk->duel = { { "purple_moon", { { "fountain_champion" } } } };
                fk->duelPrizes = { "book_blink" };
            }
            touch(fo);
            check(m->corruption.phase == corruption::Phase::Spreading && m->corruption.kind == "fountain_pocket", "  she touches it: the fountain's pocket (" + m->corruption.kind + ")");
            bool openF = false;
            for (int k = 0; k < 1500 && !openF; k++) {
                openF = serve(6, [&] { return m->corruption.phase == corruption::Phase::Open; }, { &C });
                if (!openF) std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            GameSession* Q = nullptr;
            const bool in = serve(60 * 20, [&] { Q = server.worlds.get(m->corruption.world); return Q && !Q->sim.players().empty(); }, { &C });
            check(openF && in && Q->corruption.boss.empty(), "  it opens, she's moved in, no boss");
            if (in) {
                check(std::fabs(Q->sim.day.time - m->sim.day.time) < 0.02f, "  the same time of day in there");
                bool there = false;
                for (int k = 0; k < 500 && !there; k++) {     // (its ground loads on worker threads: in real time)
                    serve(6, [&] { Q->structs->forEachInstance([&](const StructureInstance& si) { there = there || (si.type == ft && si.origin == fo); }); return there; }, { &C });
                    if (!there) std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }
                check(there, "  the fountain's in there, one you can touch");
                C.stop();                                     // (moved across: her game joins that world, as it does)
                C = TestClient();
                C.w = std::make_unique<ClientWorld>(rl.connect(), "/tmp/vrpg_cache");
                C.w->join("pia", Appearance());
                serve(600, [&] { return C.keeper && C.w->state == ClientWorld::State::Joined && C.w->realmChanged && !Q->sim.players().empty(); }, { &C });
                check(remoteState(C.w->realmText).pocket && remoteState(C.w->realmText).kind == "fountain_pocket", "  her game knows it's the fountain's (for the green)");
                // its door: shut, no way through; opened, a portal to the far island, and her game knows
                const pocket::Course* k = Q->course();
                check(k != nullptr && C.w->gen && dynamic_cast<PocketGenerator*>(C.w->gen.get()) && dynamic_cast<PocketGenerator*>(C.w->gen.get())->course.arrive == (k ? k->arrive : glm::ivec3(0)),
                      "  a far island, the same one in her game");
                if (k) {
                    const uint16_t dtype = gStructures.find("dark_framed_door");
                    Player& her = *Q->sim.players()[0];
                    const glm::vec3 f((float)k->dir.x, 0.0f, (float)k->dir.y);
                    her.position = glm::vec3(k->door) - f * 12.0f + glm::vec3(0.0f, 1.0f, 0.0f);
                    uint32_t door = 0;
                    for (int n = 0; n < 500 && !door; n++) {
                        serve(6, nullptr, { &C });
                        Q->structs->forEachInstance([&](const StructureInstance& si) { if (si.type == dtype) door = si.id; });
                        if (!door) std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    }
                    check(door != 0 && Q->portals.findKind("course") == nullptr, "  a door stands at the edge, shut");
                    std::string why = "no door";
                    Q->structs->forEachInstance([&](const StructureInstance& si) { if (si.id == door) why = ""; });
                    if (why.empty()) if (StructureInstance* d = Q->structs->get(door)) why = Q->structs->toggleDoor(*d, EditSource::Script, nullptr);
                    serve(60, nullptr, { &C });
                    check(why.empty() && Q->portals.findKind("course") != nullptr && Q->corruption.chosen == 1, "  opened: a portal, the door chosen (" + why + ")");
                    check(C.w->realmText.find("link course -") != std::string::npos, "  her game's told of it");
                    const glm::vec3 mid = glm::vec3(k->door) + glm::vec3(0.0f, 8.0f, 0.0f);
                    const PortalLinks::Crossing x = Q->portals.crossed(mid - f * 2.0f, mid + f * 1.0f);
                    const glm::vec3 out = x.link ? glm::vec3(x.through * glm::vec4(mid + f * 1.0f, 1.0f)) : glm::vec3(0.0f);
                    check(x.link && glm::length(out - glm::vec3(k->arrive) - glm::vec3(0.0f, 8.0f, 0.0f)) < 6.0f &&
                          glm::dot(glm::mat3(x.through) * f, f) > 0.99f, "  through it: out of the far arch, still heading the same way");
                    // a fall from the stones: back to a place to rest, alive
                    her.position = k->list[9].at + glm::vec3(0.0f, 0.5f, 0.0f);
                    for (int n = 0; n < 300 && !Q->world->isColumnLoaded((int)her.position.x, (int)her.position.z); n++) {
                        her.position = k->list[9].at + glm::vec3(0.0f, 0.5f, 0.0f); her.velocity = glm::vec3(0.0f);
                        serve(6, nullptr, { &C }); std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    }
                    her.position = k->list[9].at + glm::vec3(0.0f, 0.5f, 0.0f); her.resetMotion();
                    serve(60, nullptr, { &C });
                    her.position += glm::vec3(-(float)k->dir.y, 0.0f, (float)k->dir.x) * 40.0f;
                    const bool caught = serve(60 * 10, [&] { return !Q->sim.players().empty() && glm::length(Q->sim.players()[0]->position - k->list[7].at) < 6.0f; }, { &C });
                    check(caught && !Q->sim.players()[0]->dead(), "  falling from a stone: back at the last place to rest");
                    // the end: straight over the fountain, the prize waiting there; hers by walking into it
                    const glm::vec3 top = k->list.back().at + glm::vec3(0.0f, 0.5f, 0.0f);
                    auto treasure = [&](const std::vector<GroundItems::Item>& v) { for (const auto& d : v) if (drops::gDropKinds.at(d.kind).id == "treasure") return d.item; return (uint16_t)0; };
                    for (int n = 0; n < 500 && !(Q->corruption.prize && Q->world->isColumnLoaded((int)top.x, (int)top.z)); n++) {
                        her.position = top - f * 14.0f; her.velocity = glm::vec3(0.0f);
                        serve(6, nullptr, { &C }); std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    }
                    her.position = top - f * 14.0f; her.resetMotion();
                    serve(120, nullptr, { &C });
                    const uint16_t prize = treasure(Q->ground->all());
                    check(prize != 0 && treasure(C.w->dropped) != 0, "  at the end, something waiting to be picked up; her game's told of it (" + (prize ? gItems.get(prize).name : std::string("nothing")) + ")");
                    const int had = her.activeInventory().count(prize);
                    her.position = top - f * 2.6f; her.resetMotion();
                    serve(60, nullptr, { &C });
                    check(prize != 0 && her.activeInventory().count(prize) == had + 1 && treasure(Q->ground->all()) == 0, "  walked into, it's hers");
                    check(Q->corruption.phase == corruption::Phase::Done && Q->pocketWin > 0.0f, "  and the pocket's won: closing in a moment");
                    Q->corruption.phase = corruption::Phase::Open; Q->pocketWin = -1.0f;   // (kept open for the other doors' checks)
                    // then off its edge: down onto the island they left, unhurt
                    her.position = top + glm::vec3(-(float)k->dir.y, 0.0f, (float)k->dir.x) * 60.0f;
                    const bool down = serve(60 * 15, [&] { return !Q->sim.players().empty() && Q->sim.players()[0]->grounded && Q->sim.players()[0]->position.y < (float)k->door.y + 80.0f; }, { &C });
                    if (!down) std::printf("    (at %.0f %.0f %.0f, the end %.0f %.0f %.0f, the door's ground %d, grounded %d, dead %d)\n", her.position.x, her.position.y, her.position.z, top.x, top.y, top.z, k->door.y, (int)her.grounded, (int)her.dead());
                    check(down && !her.dead() && !corruption::strayed(Q->corruption, her.position), "  dropping off it: down on the island, alive");
                    // the second door: the sky rooms (worldgen/PocketArena.h), won one wave at a time
                    const pocket::Arena& ar = k->arena;
                    const auto* cg = dynamic_cast<PocketGenerator*>(C.w->gen.get());
                    check(ar.on && ar.rooms == 2 && ar.dir != k->dir && cg && cg->course.arena.door == ar.door, "  a second door, another way out, the same in her game");
                    if (ar.on && ar.rooms == 2) {
                        const glm::vec3 g((float)ar.dir.x, 0.0f, (float)ar.dir.y);
                        auto stand = [&](glm::vec3 p) {               // (there, once its ground has loaded)
                            for (int n = 0; n < 400 && !Q->world->isColumnLoaded((int)p.x, (int)p.z); n++) {
                                her.position = p; her.velocity = glm::vec3(0.0f);
                                serve(6, nullptr, { &C }); std::this_thread::sleep_for(std::chrono::milliseconds(20));
                            }
                            her.position = p; her.resetMotion();
                            serve(30, nullptr, { &C });
                        };
                        stand(glm::vec3(ar.door) - g * 12.0f + glm::vec3(0.5f, 1.0f, 0.5f));
                        uint32_t door2 = 0;
                        for (int n = 0; n < 500 && !door2; n++) {     // (put there once the ground round it has loaded)
                            Q->structs->forEachInstance([&](const StructureInstance& si) {
                                if (si.type == dtype && glm::length(glm::vec3(si.origin - ar.door)) < 12.0f) door2 = si.id; });
                            if (!door2) { serve(6, nullptr, { &C }); std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
                        }
                        std::string why2 = "no door";
                        if (StructureInstance* d = Q->structs->get(door2)) Q->structs->toggleDoor(*d, EditSource::Script, nullptr);
                        serve(30, nullptr, { &C });
                        const StructureInstance* d2 = Q->structs->get(door2);
                        check(d2 && d2->state == 0 && Q->portals.findKind("arena_in") == nullptr, "  the far island's door chosen: this one won't stay open");
                        Q->corruption.chosen = 2;                    // (as if it were the one chosen)
                        if (StructureInstance* d = Q->structs->get(door2)) why2 = Q->structs->toggleDoor(*d, EditSource::Script, nullptr);
                        serve(30, nullptr, { &C });
                        const glm::vec3 m2 = glm::vec3(ar.door) + glm::vec3(0.0f, 8.0f, 0.0f);
                        const PortalLinks::Crossing x2 = Q->portals.crossed(m2 - g * 2.0f, m2 + g * 1.0f);
                        const glm::vec3 o2 = x2.link ? glm::vec3(x2.through * glm::vec4(m2 + g * 1.0f, 1.0f)) : glm::vec3(0.0f);
                        check(why2.empty() && x2.link && ar.roomAt(o2 + g * 3.0f - glm::vec3(0.0f, 7.0f, 0.0f)) == 0, "  opened: through it into the first room (" + why2 + ")");
                        auto slimes = [&](int room) { int n = 0; for (auto& s : Q->sim.npcs().all()) n += !s->dead() && s->typeId == "slime" && ar.roomAt(s->position) == room; return n; };
                        auto killAll = [&](int room) { for (auto& s : Q->sim.npcs().all()) if (ar.roomAt(s->position) == room) s->health = 0.0f; };
                        stand(glm::vec3(ar.entry(0)) + g * 4.0f + glm::vec3(0.5f, 1.0f, 0.5f));
                        const bool w1 = serve(60 * 3, [&] { return slimes(0) == 1; }, { &C });
                        check(w1 && Q->portals.findKind("arena0") == nullptr, "  in the first room: its first wave (one slime), the far arch shut");
                        killAll(0);
                        const bool w2 = serve(60 * 6, [&] { return slimes(0) == 2; }, { &C });
                        check(w2 && Q->corruption.arena == 0, "  beaten: a breath, then the second (two)");
                        killAll(0);
                        const bool won1 = serve(60 * 3, [&] { return Q->corruption.arena == 1 && Q->portals.findKind("arena0") != nullptr; }, { &C });
                        const glm::vec3 m3 = glm::vec3(ar.exit(0)) + glm::vec3(0.0f, 8.0f, 0.0f);
                        const PortalLinks::Crossing x3 = Q->portals.crossed(m3 - g * 2.0f, m3 + g * 1.0f);
                        const glm::vec3 o3 = x3.link ? glm::vec3(x3.through * glm::vec4(m3 + g * 1.0f, 1.0f)) : glm::vec3(0.0f);
                        check(won1 && x3.link && ar.roomAt(o3 + g * 3.0f - glm::vec3(0.0f, 7.0f, 0.0f)) == 1, "  won: the far arch leads on to the next room");
                        // leaving a room half fought puts it back as it was
                        stand(glm::vec3(ar.entry(1)) + g * 4.0f + glm::vec3(0.5f, 1.0f, 0.5f));
                        const bool w3 = serve(60 * 3, [&] { return slimes(1) == 1; }, { &C });
                        stand(glm::vec3(ar.door) - g * 12.0f + glm::vec3(0.5f, 1.0f, 0.5f));
                        serve(60 * 8, nullptr, { &C });
                        check(w3 && Q->arenaRuns[1].wave < 0 && Q->corruption.arena == 1, "  leaving the next half fought: it starts again next time");
                        stand(glm::vec3(ar.entry(1)) + g * 4.0f + glm::vec3(0.5f, 1.0f, 0.5f));
                        const bool w4 = serve(60 * 3, [&] { return slimes(1) == 1; }, { &C });
                        killAll(1);
                        auto treasure2 = [&]() { for (const auto& d : Q->ground->all()) if (drops::gDropKinds.at(d.kind).id == "treasure" && glm::length(d.pos - ar.prize()) < 4.0f) return d.item; return (uint16_t)0; };
                        const bool won2 = serve(60 * 4, [&] { return Q->corruption.arena == 2 && treasure2() != 0; }, { &C });
                        check(w4 && won2 && gItems.get(treasure2()).name == "ice_staff", "  the last won: its prize on the plinth");
                        const glm::vec3 m4 = glm::vec3(ar.exit(1)) + glm::vec3(0.0f, 8.0f, 0.0f);
                        const PortalLinks::Crossing x4 = Q->portals.crossed(m4 - g * 2.0f, m4 + g * 1.0f);
                        const glm::vec3 o4 = x4.link ? glm::vec3(x4.through * glm::vec4(m4 + g * 1.0f, 1.0f)) : glm::vec3(0.0f);
                        check(x4.link && glm::length(glm::vec2(o4.x - (float)ar.door.x, o4.z - (float)ar.door.z)) < 5.0f && glm::dot(o4 - glm::vec3(ar.door), g) > 0.0f,
                              "  and its arch leads home, out of the door's arch on the island");
                        Q->corruption.load(Q->info.getWorldPath());
                        check(Q->corruption.arena == 2 && Q->corruption.arenaPrize, "  kept in the pocket's file");
                    }
                    // the third door: the duel, one room, one champion
                    const pocket::Arena& du = k->duel;
                    check(du.on && du.rooms == 1 && du.dir != k->dir && du.dir != ar.dir && cg && cg->course.duel.door == du.door,
                          "  a third door, the duel's, a way of its own, the same in her game");
                    if (du.on) {
                        const glm::vec3 g((float)du.dir.x, 0.0f, (float)du.dir.y);
                        auto stand = [&](glm::vec3 p) {
                            for (int n = 0; n < 400 && !Q->world->isColumnLoaded((int)p.x, (int)p.z); n++) {
                                her.position = p; her.velocity = glm::vec3(0.0f);
                                serve(6, nullptr, { &C }); std::this_thread::sleep_for(std::chrono::milliseconds(20));
                            }
                            her.position = p; her.resetMotion();
                            serve(30, nullptr, { &C });
                        };
                        stand(glm::vec3(du.door) - g * 12.0f + glm::vec3(0.5f, 1.0f, 0.5f));
                        uint32_t door3 = 0;
                        for (int n = 0; n < 500 && !door3; n++) {
                            Q->structs->forEachInstance([&](const StructureInstance& si) {
                                if (si.type == dtype && glm::length(glm::vec3(si.origin - du.door)) < 12.0f) door3 = si.id; });
                            if (!door3) { serve(6, nullptr, { &C }); std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
                        }
                        Q->corruption.chosen = 3;
                        std::string why3 = "no door";
                        if (StructureInstance* d = Q->structs->get(door3)) why3 = Q->structs->toggleDoor(*d, EditSource::Script, nullptr);
                        serve(30, nullptr, { &C });
                        check(why3.empty() && Q->portals.findKind("duel_in") != nullptr, "  opened: a way into the duel's room (" + why3 + ")");
                        auto champions = [&]() { int n = 0; for (auto& s : Q->sim.npcs().all()) n += !s->dead() && s->typeId == "fountain_champion" && du.roomAt(s->position) == 0; return n; };
                        stand(glm::vec3(du.entry(0)) + g * 4.0f + glm::vec3(0.5f, 1.0f, 0.5f));
                        const bool met = serve(60 * 3, [&] { return champions() == 1; }, { &C });
                        check(met && Q->portals.findKind("duel0") == nullptr, "  in: the champion steps forward, the way home shut");
                        for (auto& s : Q->sim.npcs().all()) if (s->typeId == "fountain_champion") s->health = 0.0f;
                        auto prize3 = [&]() { for (const auto& d : Q->ground->all()) if (drops::gDropKinds.at(d.kind).id == "treasure" && glm::length(d.pos - du.prize()) < 4.0f) return d.item; return (uint16_t)0; };
                        const bool beat = serve(60 * 4, [&] { return Q->corruption.duel == 1 && prize3() != 0 && Q->portals.findKind("duel0") != nullptr; }, { &C });
                        check(beat && gItems.get(prize3()).name == "book_blink", "  beaten: its prize on the plinth, and the arch leads home");
                        check(Q->corruption.arena == 2, "  the sky rooms still won");
                        her.position = du.prize() - g * 2.6f; her.resetMotion();
                        serve(60, nullptr, { &C });
                        check(prize3() == 0 && Q->corruption.phase == corruption::Phase::Done, "  its prize taken: the pocket's won");
                        Q->corruption.phase = corruption::Phase::Open; Q->pocketWin = -1.0f;
                    }
                    her.position = glm::vec3(fo) + glm::vec3(0.5f, 1.0f, 0.5f) - f * 14.0f; her.resetMotion();
                    serve(6, nullptr, { &C });
                }
                touch(fo);
                const bool homeF = serve(60 * 30, [&] { return !m->sim.players().empty(); }, { &C });
                check(homeF && m->corruption.phase == corruption::Phase::Done, "  she touches the fountain: home again");
                check(!m->corruption.isSpent(glm::vec3(fo) + glm::vec3(0.5f, 0.0f, 0.5f)), "  and it can be used again");
            }
        } else check(false, "back in her world for the fountain");
        C.stop();
        server.shutdown("done");
        server.closeAll(false);
        fs::remove_all(std::string("saves/") + RN, ec);
        fs::remove_all("/tmp/vrpg_cache", ec);
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
