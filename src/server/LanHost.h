#pragma once
#include "../app/ChildProcess.h"
#include <chrono>
#include <string>

// ══════════════════════════════════════════════════════════
// LanHost — a single player world opened to LAN
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-23: "do we have a way to turn an active single player session into a lan multiplayer world?" ... "Yes
// let's do open to LAN." The pause menu's Open to LAN: the world is saved and closed here, VoxelRPG-Server is started on it
// in the background, and the game joins it as anyone would, over 127.0.0.1. So a LAN world is a server's world in every way
// (docs/engine/multiplayer.md), and there's nothing that works at home and not there but what's listed there.
//
//   begin    the host's place goes to the server the way it keeps every player's: players/<name>.dat, with the world of
//            the realm it's in (realm_world). The server starts them there, not at the spawn
//   ready    the server says it's up by writing its port to a file (READY): it takes the next free one from 27015
//   left     what the host has as it leaves (as the server had it)
//   end      the server told to stop: it puts everyone out, saves and goes. Then the host's place is turned back into what
//            single player reads: a character's place file, or the world's own player.dat; and which world of the realm
//            it was in (Realm::here)
//
// The server runs with --lan: no server.toml, the host an admin, every checkpoint committed (it's the host's own world,
// saved as single player saves it), and it stops with a save when its input closes, so a game that crashes or is shut
// leaves the world saved and nothing running. GL-free. Test: lan_test. docs/engine/multiplayer.md "Open to LAN"
// (Claude, 2026-12-23)
class LanHost {
public:
    static constexpr int PORT = 27015;
    static constexpr const char* READY = "saves/lan_ready.txt";

    static constexpr const char* MARK = "lan.txt";      // in the world's folder while it's open: whose, and as whom

    enum class State { Starting, Ready, Failed };

    // The world must be saved and closed. character: whose it is ("" the world's own player); player: Player::write's lines;
    // inWorld: the world of the realm they're in. "" or what went wrong
    std::string begin(const std::string& world, bool dev, const std::string& character, const std::string& name,
                      const std::string& player, const std::string& inWorld, const std::string& serverExe);
    State poll();                                  // (each frame till it's Ready or Failed)
    void left(const std::string& lines) { leaving = lines; }
    void askStop();                                // told to stop; then wait for gone()
    bool gone();                                   // (saved but still there after EXIT_WAIT: ended)
    static constexpr float EXIT_WAIT = 3.0f;
    void finish();                                 // it's gone: the host's place back as single player has it
    void giveUp();                                 // it never came up, or the host couldn't join: stopped, everything as it was

    // A world whose game crashed while it was open to LAN (MARK in its folder says so): the server saved it and stopped by
    // itself; the host's things, as it last had them, back into their own files. True: there was something to put back.
    // Before the world's opened
    static bool recover(const std::string& world, bool dev);

    bool on() const { return active; }
    const std::string& world() const { return main; }
    bool isDev() const { return devWorld; }
    const std::string& hostName() const { return host; }
    int port() const { return portAt; }
    std::string joinAddress() const { return "127.0.0.1:" + std::to_string(portAt); }
    std::string shareAddress() const;              // what friends type (the port only when it isn't the usual one)
    ChildProcess& process() { return proc; }

    // A name a server takes: letters, digits, - and _ (spaces become _); "" can't
    static std::string serverName(const std::string& n);

private:
    ChildProcess proc;
    std::string main, character, host, leaving, before, startedIn;
    bool devWorld = false, active = false, hadFile = false, wasUp = false;
    std::chrono::steady_clock::time_point savedAt{};
    int portAt = PORT;
    std::string folder() const;
    bool goInto(const std::string& inWorld);       // Realm::here: that world of the realm. True: not the main one
    std::string hostFile() const { return folder() + "/players/" + host + ".dat"; }
};
