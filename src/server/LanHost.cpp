// server/LanHost.h: a world handed to the server and back. (Claude, 2026-12-23)
#include "LanHost.h"
#include "../game/Characters.h"
#include "../net/LanAddress.h"
#include "../net/Transport.h"
#include "../world/Realm.h"
#include "../world/WorldSaveManager.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

std::string LanHost::serverName(const std::string& n) {
    std::string o;
    for (char c : n) if (c == ' ') o += '_'; else if (std::isalnum((unsigned char)c) || c == '-' || c == '_') o += c;
    return o.substr(0, 24);
}
std::string LanHost::folder() const { return std::string(WorldSaveManager::rootFor(devWorld)) + "/" + main; }
std::string LanHost::shareAddress() const {
    const std::string a = net::lanAddress();
    return (a.empty() ? std::string("this machine's address") : a) + (portAt == PORT ? std::string() : ":" + std::to_string(portAt));
}

std::string LanHost::begin(const std::string& world, bool dev, const std::string& who, const std::string& name,
                           const std::string& player, const std::string& inWorld, const std::string& serverExe) {
    main = world; devWorld = dev; character = who; host = serverName(name); leaving.clear(); startedIn = inWorld; wasUp = false; savedAt = {};
    if (host.empty()) return "no name to play under";
    if (serverExe.empty()) return "VoxelRPG-Server isn't beside the game";
    std::error_code ec;
    hadFile = fs::exists(hostFile(), ec);
    before = hadFile ? characters::readFile(hostFile()) : std::string();
    if (!characters::writeFile(hostFile(), player + "realm_world=" + inWorld + "\n")) return "couldn't write " + hostFile();
    fs::remove(READY, ec);
    std::vector<std::string> args{ main, "--lan", READY, "--port", std::to_string(PORT), "--admin", host };
    if (dev) args.push_back("--dev");
    characters::writeFile(folder() + "/" + MARK, "character=" + character + "\nhost=" + host + "\n");
    active = true;
    if (!proc.start(serverExe, args)) { giveUp(); return "couldn't start " + serverExe; }
    return "";
}
LanHost::State LanHost::poll() {
    std::ifstream f(READY);
    int p = 0;
    if (f >> p && p > 0) { portAt = p; wasUp = true; return State::Ready; }
    return proc.running() ? State::Starting : State::Failed;
}
void LanHost::askStop() {
    // (its input closed as well: a server waiting for one more line couldn't leave, on Linux, and the game waited for it:
    // Eddie, 2026-12-23: "closing the lan seemed to lock up the game")
    proc.send("stop");
    proc.closeInput();
}
bool LanHost::gone() {
    if (!proc.running()) return true;
    // it takes back its word that it's up when everything's saved: nothing left to wait for but the program itself
    std::error_code ec;
    if (!wasUp || fs::exists(READY, ec)) return false;
    const auto now = std::chrono::steady_clock::now();
    if (savedAt == std::chrono::steady_clock::time_point{}) savedAt = now;
    if (std::chrono::duration<float>(now - savedAt).count() > EXIT_WAIT) { proc.kill(); return proc.wait(2.0f); }
    return false;
}
bool LanHost::goInto(const std::string& inWorld) {
    realm::Realm r;
    if (!r.load(main, devWorld)) return false;
    r.here.clear();
    for (const realm::Instance& i : r.instances) if (r.worldName(i) == inWorld) r.here = i.id;
    r.save();
    return !r.here.empty();
}
void LanHost::giveUp() {
    if (!active) return;
    askStop();
    if (!proc.wait(60.0f)) { proc.kill(); proc.wait(5.0f); }
    std::error_code ec;
    if (hadFile) characters::writeFile(hostFile(), before); else fs::remove(hostFile(), ec);
    goInto(startedIn);                                             // (a server clears it as it starts)
    fs::remove(READY, ec);
    fs::remove(folder() + "/" + MARK, ec);
    active = false;
}
void LanHost::finish() {
    if (!active) return;
    active = false;
    std::error_code ec;
    fs::remove(READY, ec);
    fs::remove(folder() + "/" + MARK, ec);
    // where the server left them, and how they were looking (only the game knows that)
    std::string place, in, mine, own;
    characters::readLines(characters::readFile(hostFile()), [&](const std::string& k, const std::string& v) {
        if (k == "realm_world") in = v;
        else if (characters::placeKey(k) && k != "look" && k != "away") place += k + "=" + v + "\n";
    });
    characters::readLines(leaving, [&](const std::string& k, const std::string& v) {
        if (k == "look") place += "look=" + v + "\n";
        else if (!characters::placeKey(k) && k.rfind("dev.", 0) != 0) mine += k + "=" + v + "\n";
    });
    // which world of the realm: single player opens the main one and goes on into it (Realm::here, away=1)
    if (goInto(in)) place += "away=1\n";
    if (!character.empty()) {
        // (its pack and all are in its own file: main.cpp saveCharacter)
        fs::remove(hostFile(), ec);
        characters::writeFile(characters::placeFile(folder(), character), place);
        return;
    }
    // the world's own player: as the server had them, their dev inventory as it was (a server has none)
    characters::readLines(characters::readFile(folder() + "/player.dat"), [&](const std::string& k, const std::string& v) { if (k.rfind("dev.", 0) == 0) own += k + "=" + v + "\n"; });
    if (mine.empty())                                              // (never got to say goodbye: the server's own file of them)
        characters::readLines(characters::readFile(hostFile()), [&](const std::string& k, const std::string& v) { if (k != "realm_world" && !characters::placeKey(k) && k.rfind("dev.", 0) != 0) mine += k + "=" + v + "\n"; });
    if (!mine.empty()) characters::writeFile(folder() + "/player.dat", mine + own + place);
    fs::remove(hostFile(), ec);
}

bool LanHost::recover(const std::string& world, bool dev) {
    LanHost h;
    h.main = world; h.devWorld = dev;
    std::error_code ec;
    const std::string mark = h.folder() + "/" + MARK;
    if (!fs::exists(mark, ec)) return false;
    characters::readLines(characters::readFile(mark), [&](const std::string& k, const std::string& v) { if (k == "character") h.character = v; else if (k == "host") h.host = v; });
    // (it may still be saving: it takes its word that it's up back as it goes)
    for (int i = 0; i < 300 && fs::exists(READY, ec); i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (!h.host.empty() && !h.character.empty()) {
        std::string mine, kept;
        characters::readLines(characters::readFile(h.hostFile()), [&](const std::string& k, const std::string& v) { if (k != "realm_world" && !characters::placeKey(k) && k.rfind("dev.", 0) != 0) mine += k + "=" + v + "\n"; });
        characters::readLines(characters::load(h.character), [&](const std::string& k, const std::string& v) { if (k.rfind("dev.", 0) == 0) kept += k + "=" + v + "\n"; });
        if (!mine.empty()) characters::save(h.character, mine + kept);
    }
    h.active = !h.host.empty();
    h.finish();
    fs::remove(mark, ec);
    return true;
}
