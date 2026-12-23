// A single player world opened to LAN (server/LanHost.h; Eddie, 2026-12-23: "Yes let's do open to LAN"). It runs the real
// VoxelRPG-Server from beside this test and joins it over the network, as the game does.
//   the host is put where they stood, with their own character, an admin; a friend joins beside them
//   closed, everything's back as single player keeps it: the place, the world of the realm they were in, their dev things
//   the game gone without a word: the server saves and stops by itself. A port taken: the next one
// Run from the repo root. (Claude, 2026-12-23)
#include "TestWorld.h"
#include "client/ClientWorld.h"
#include "game/Characters.h"
#include "net/EnetTransport.h"
#include "net/LanAddress.h"
#include "server/ChunkKeeper.h"
#include "server/GameSession.h"
#include "server/LanHost.h"
#include "server/RealmServer.h"
#include "world/Realm.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
using namespace testworld;
namespace fs = std::filesystem;

namespace {
const std::string W = "_lan test";                    // (a space in it: it goes on a command line)
struct Guest {
    std::unique_ptr<ClientWorld> w; std::unique_ptr<ChunkKeeper> keeper; std::string why;
    bool join(const std::string& address, const std::string& name, const std::string& character = "") {
        std::string h; int port; net::splitAddress(address, h, port);
        auto conn = net::enetConnect(h, port);
        if (!conn) return false;
        w = std::make_unique<ClientWorld>(conn, "servercache/_lan_" + name);
        w->join(name, Appearance(), character);
        for (int i = 0; i < 6000 && !w->needsGenerator(); i++) {
            w->receive();
            if (w->state == ClientWorld::State::Refused || w->state == ClientWorld::State::Closed) { why = w->refusedWhy; return false; }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (!w->needsGenerator()) return false;
        w->buildGenerator();
        keeper = std::make_unique<ChunkKeeper>(*w->world, w->chunkSource(), 1);
        return true;
    }
    void run(float secs, glm::vec2 move = glm::vec2(0.0f)) {
        auto next = std::chrono::steady_clock::now();
        for (int i = 0; i < (int)(secs * 60.0f); i++) {
            w->receive(); keeper->update({ w->me.position });
            HumanIntent in; in.move = move;
            w->step(in, glm::vec3(1, 0, 0), 0.0f, DT);
            next += std::chrono::microseconds(16667); std::this_thread::sleep_until(next);
        }
    }
    bool told(const std::string& what) { for (const std::string& n : w->notices) if (n.find(what) != std::string::npos) return true; return false; }
    void go() { w->leave(); w->receive(); if (keeper) keeper->stop(); std::this_thread::sleep_for(std::chrono::milliseconds(100)); w->receive(); w.reset(); }
};
bool up(LanHost& h) {
    for (int i = 0; i < 1200; i++) { const LanHost::State s = h.poll(); if (s == LanHost::State::Ready) return true; if (s == LanHost::State::Failed) return false; std::this_thread::sleep_for(std::chrono::milliseconds(50)); }
    return false;
}
std::string value(const std::string& text, const std::string& key) { std::string o; characters::readLines(text, [&](const std::string& k, const std::string& v) { if (k == key) o = v; }); return o; }
glm::vec3 posOf(const std::string& text) { glm::vec3 p(0.0f); std::istringstream(value(text, "pos")) >> p.x >> p.y >> p.z; return p; }
}

// This program again, as a server that saves and then never goes (Linux, 2026-12-23: the game waited two minutes for it)
int stuckServer(const char* ready) {
    { std::ofstream f(ready); f << LanHost::PORT << "\n"; }
    std::string l; while (std::getline(std::cin, l) && l != "stop") {}
    std::error_code ec; fs::remove(ready, ec);
    std::this_thread::sleep_for(std::chrono::seconds(60));
    return 0;
}

int main(int argc, char** argv) {
    for (int i = 1; i + 1 < argc; i++) if (std::string(argv[i]) == "--lan") return stuckServer(argv[i + 1]);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    realm::gDungeonKinds.load();
    std::error_code ec;
    const std::string folder = "saves/" + W, exe = ChildProcess::beside("VoxelRPG-Server");
    fs::remove_all(folder, ec);
    check(!exe.empty(), "the server's beside this program");
    const std::string lan = net::lanAddress();
    std::printf("    this machine on its network: %s\n", lan.empty() ? "(none)" : "found");
    check(LanHost::serverName("Briar Fen") == "Briar_Fen" && LanHost::serverName("!?") == "", "a name as a server takes it");

    // the world, and one more behind its gate
    std::string inside, insideId; glm::vec3 there(0.0f);
    {
        GameSession g;
        check(g.beginNew(W, 7, GameMode::Survival, WorldType::Flat, 32, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false), "a world");
        g.info.setRoamingSpawns(false);
        g.buildGenerator(); g.attach();
        const glm::ivec3 s = g.gen->spawnPoint(g.world->sizeX(), g.world->sizeZ());
        there = glm::vec3((float)s.x + 60.5f, (float)g.gen->getSurfaceY(s.x + 60, s.z + 40) + 1.0f, (float)s.z + 40.5f);
        g.save(true, [](const std::string&) {});
        g.close();
        realm::Realm r; r.load(W, false);
        if (realm::Instance* i = r.create("crypt", 5)) { insideId = i->id; inside = r.worldName(*i); }
        r.save();
        check(!inside.empty(), "  with a crypt open behind its gate");
    }
    Player me;
    me.setMode(GameMode::Survival);
    me.position = there; me.inventory.add(gItems.find("iron_axe"), 1); me.health = 77.0f;
    auto lines = [](const Player& p) { std::ostringstream o; p.write(o); return o.str(); };
    std::string mine, place; characters::split(lines(me), mine, place);
    const std::string placeFile = characters::placeFile(folder, "Ann Lee");
    characters::writeFile(placeFile, place + "look=30 -5\n");

    std::printf("opened, playing as a character\n");
    {
        LanHost h;
        const std::string why = h.begin(W, false, "Ann Lee", "Ann Lee", lines(me), W, exe);
        check(why.empty() && up(h), "the server's up " + why);
        Guest host, friendly;
        check(host.join(h.joinAddress(), h.hostName(), mine), "  the host joins it " + host.why);
        if (!host.w) return 1;
        host.run(0.6f);
        check(glm::length(glm::vec2(host.w->me.position.x - there.x, host.w->me.position.z - there.z)) < 3.0f, "  where they stood, not at the spawn");
        check(host.w->me.inventory.count(gItems.find("iron_axe")) == 1 && host.w->me.health > 70.0f && host.w->me.health < 90.0f, "  with what they carry, as they were");
        check(friendly.join("127.0.0.1:" + std::to_string(h.port()), "Bo"), "  a friend joins " + friendly.why);
        for (int k = 0; k < 6; k++) { host.run(0.2f); friendly.run(0.2f); }
        int seen = 0; for (auto& [id, b] : host.w->bodies) seen += b.info.kind == 0 && b.info.name == "Bo";
        check(seen == 1, "    the host sees them");
        host.w->command("roaming on"); friendly.w->command("roaming on"); host.run(0.4f); friendly.run(0.3f);
        check(host.told("roaming spawns on") && !friendly.told("roaming spawns on"), "  the host's an admin, the friend isn't");
        host.run(1.5f, glm::vec2(1, 0));
        Player last; last.setMode(GameMode::Survival); last.position = host.w->me.position;
        check(host.w->me.position.x > there.x + 20.0f, "  they walk about");
        const float x = host.w->me.position.x;
        h.left(lines(last) + "look=90 -12\n");
        host.go();
        const auto t0 = std::chrono::steady_clock::now();
        h.askStop();
        bool out = false; for (int i = 0; i < 3000 && !h.gone(); i++) { friendly.w->receive(); out = out || friendly.w->state != ClientWorld::State::Joined; std::this_thread::sleep_for(std::chrono::milliseconds(20)); }
        check(h.gone(), "closed: the server saves and goes (" + std::to_string((int)std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count()) + " s)");
        check(out && friendly.told("stopping"), "  the friend's put out, and told why"); friendly.go();
        h.finish();
        const std::string now = characters::readFile(placeFile);
        check(std::fabs(posOf(now).x - x) < 4.0f && value(now, "look") == "90 -12" && value(now, "away").empty(), "  the host's place is kept: where they were at the end");
        check(now.find("inv.") == std::string::npos && now.find("realm_world") == std::string::npos, "    only their place: what they carry is the character's own file's");
        check(!fs::exists(folder + "/players/Ann_Lee.dat") && fs::exists(folder + "/players/Bo.dat") && !fs::exists(LanHost::READY) && !fs::exists(folder + "/.staging"), "    nothing of the server's left behind, but the friend's place for next time");
    }
    std::printf("a server that saved and won't go\n");
    {
        LanHost h;
        const std::string why = h.begin(W, false, "Ann Lee", "Ann Lee", lines(me), W, ChildProcess::beside("lan_test"));
        check(why.empty() && up(h), "it's up " + why);
        const auto t0 = std::chrono::steady_clock::now();
        h.askStop();
        bool gone = false;
        while (!(gone = h.gone()) && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(20)) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const float s = std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count();
        check(gone && s < 8.0f, "  the game doesn't wait for it: " + std::to_string(s).substr(0, 3) + " s");
        h.finish();
        characters::writeFile(placeFile, place + "look=30 -5\n");
    }
    std::printf("opened inside another world of the realm\n");
    {
        { realm::Realm r; r.load(W, false); r.here = insideId; r.save(); }
        Player in; in.setMode(GameMode::Survival); 
        { GameSession g; g.begin(inside, false); g.buildGenerator(); in.position = glm::vec3(g.gen->spawnPoint(g.info.getWorldSize(), g.info.getWorldSize())) + glm::vec3(0, 1, 0); }
        LanHost h;
        const std::string why = h.begin(W, false, "Ann Lee", "Ann Lee", lines(in), inside, exe);
        check(why.empty() && up(h), "the server's up " + why);
        Guest host, back;
        check(host.join(h.joinAddress(), h.hostName(), mine), "  the host joins " + host.why);
        if (host.w && host.keeper) {
            host.run(0.5f);
            check(host.w->info.getWorldType() == WorldType::Dungeon && host.w->me.inventory.count(gItems.find("iron_axe")) == 1, "  straight into the crypt, with their own character");
            h.left(lines(in) + "look=1 2\n"); host.go();
        }
        h.askStop(); h.process().wait(60.0f); h.finish();
        realm::Realm r; r.load(W, false);
        check(r.here == insideId && value(characters::readFile(placeFile), "away") == "1", "  closed: single player goes back into it");
    }
    std::printf("the world's own player\n");
    {
        characters::writeFile(folder + "/player.dat", lines(me) + "dev.i0=stone 5\nlook=1 1\n");
        LanHost h;
        check(h.begin(W, false, "", "Host", lines(me), W, exe).empty() && up(h), "the server's up");
        Guest host; check(host.join(h.joinAddress(), h.hostName()), "  the host joins as them " + host.why);
        if (host.w && host.keeper) {
            host.run(0.4f);
            check(host.w->me.inventory.count(gItems.find("iron_axe")) == 1 && std::fabs(host.w->me.position.x - there.x) < 3.0f, "  what they carry, where they stood");
            Player last; last.setMode(GameMode::Survival); last.inventory.add(gItems.find("bread"), 2);
            h.left(lines(last) + "look=7 8\n"); host.go();
        }
        h.askStop(); h.process().wait(60.0f); h.finish();
        const std::string now = characters::readFile(folder + "/player.dat");
        check(now.find("bread") != std::string::npos && now.find("iron_axe") == std::string::npos && value(now, "dev.i0") == "stone 5" && value(now, "look") == "7 8" && std::fabs(posOf(now).x - there.x) < 3.0f,
              "  closed: as they were at the end, their dev things kept");
    }
    std::printf("when it goes wrong\n");
    {
        const char* root = characters::ROOT; characters::ROOT = "saves/_lan_test_chars";
        fs::remove_all(characters::ROOT, ec);
        characters::create("Ann Lee", "inv.i0=stone 1\ndev.i3=stone 9\n", "starter");
        {
            LanHost h;
            check(h.begin(W, false, "Ann Lee", "Ann Lee", lines(me), W, exe).empty() && up(h), "the server's up");
            Guest host; host.join(h.joinAddress(), h.hostName(), mine);
            if (host.keeper) { host.run(1.0f, glm::vec2(1, 0)); host.go(); }
            h.process().closeInput();
        }                                              // (the game's gone: nobody put anything back)
        check(fs::exists(folder + "/" + LanHost::MARK), "a crash while hosting leaves its mark");
        check(LanHost::recover(W, false) && !fs::exists(folder + "/" + LanHost::MARK) && !fs::exists(LanHost::READY), "  seen the next time that world's opened, once the server's done saving");
        const std::string now = characters::load("Ann Lee"), at = characters::readFile(placeFile);
        check(now.find("iron_axe") != std::string::npos && value(now, "dev.i3") == "stone 9" && value(now, "pos").empty(), "  their character as the server had them, its dev things kept");
        check(posOf(at).x > there.x + 10.0f && at.find("inv.") == std::string::npos, "  and where they'd got to");
        check(!LanHost::recover(W, false), "  once");
        fs::remove_all(characters::ROOT, ec); characters::ROOT = root;
    }
    {
        auto taken = net::enetListen(LanHost::PORT, 2);
        LanHost h;
        check(h.begin(W, false, "", "Host", lines(me), W, exe).empty() && up(h) && h.port() != LanHost::PORT, "the usual port taken: the next one (" + std::to_string(h.port()) + ")");
        check(h.shareAddress().find(std::to_string(h.port())) != std::string::npos, "  and it's in the address to share");
        h.process().closeInput();                      // (what the server sees when the game crashes)
        check(h.process().wait(30.0f), "the game gone without a word: the server saves and stops by itself");
        h.finish();
        check(characters::readFile(folder + "/player.dat").find("iron_axe") != std::string::npos, "  the host as the server last had them");
    }
    {
        characters::writeFile(placeFile, "pos=1 2 3\n");
        LanHost h;
        check(!h.begin(W, false, "Ann Lee", "Ann Lee", lines(me), W, "").empty() && !h.on() && characters::readFile(placeFile) == "pos=1 2 3\n", "no server to run: it says so, and nothing's changed");
        LanHost g;
        check(g.begin("_no_such_world", false, "", "Host", lines(me), "_no_such_world", exe).empty() && !up(g), "a world that won't open: seen at once"); g.giveUp();
        check(!g.on() && !fs::exists("saves/_no_such_world/players/Host.dat"), "  and put back"); fs::remove_all("saves/_no_such_world", ec);
    }
    std::printf("a trip world's gate on a server (friends walk through it to the host)\n");
    {
        const std::string N = "home-_lan_gate"; fs::remove_all("saves/" + N, ec);
        std::string trip;
        {
            GameSession g; g.beginNew(N, 7, GameMode::Survival, WorldType::Starter, worldSizeFor(WorldType::Starter, 0), -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false);
            g.info.setSpawnPortal(true); g.info.setRoamingSpawns(true); g.buildGenerator(); g.attach(); g.save(true, [](const std::string&) {}); g.close();
            realm::Realm r; r.load(N, false); if (realm::Instance* i = r.create("vertical_slice_3", 5)) { trip = i->id; r.connect(realm::Realm::MAIN, trip); } r.save();
        }
        RealmServer server; server.log = [](const std::string&) {};
        GameSession* m = server.worlds.begin(N, false);
        auto l = net::enetListen(27988, 4);
        check(m && l && !trip.empty(), "an island with Slice 3 behind its gate");
        if (m && l) {
            m->buildGenerator(); m->attach(); server.start(*m, false, *l);
            bool open = false;
            for (int i = 0; i < 60 * 60 && !open; i++) { server.tick(DT); open = server.portals.seamlessMain; std::this_thread::sleep_for(std::chrono::milliseconds(3)); }
            check(open, "  the gate opens through, both ends loaded");
            check(!m->sim.roaming.enabled, "  a character's home, hosted: no enemies on it, whatever its old save says");
            server.closeAll(false);
        }
        fs::remove_all("saves/" + N, ec);
    }
    fs::remove_all(folder, ec);
    for (const char* n : { "Ann_Lee", "Bo", "Host" }) fs::remove_all(std::string("servercache/_lan_") + n, ec);
    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
