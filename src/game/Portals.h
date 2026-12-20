#pragma once
// ══════════════════════════════════════════════════════════
// Portals in play: the gates, their menu, instances, travel
// ══════════════════════════════════════════════════════════
// docs/world/dungeons.md step 6, first version: one world loaded at a time,
// travel is a fade (main.cpp does the fade and reopens the world when
// 'travel' is pending). Single player only for now: a client of a
// server has no portals (the server would have to run more than one
// world: step 7).
//
//   the main world   a gate near the spawn (world.vxrp portal=on),
//                    built once its ground is loaded. Interact: the
//                    menu (open a dungeon / close it). Open while the
//                    realm has an instance; walk in: into its portal
//                    room
//   an instance      the portal room's gate, always open: walk in to
//                    go home (to the front of the main world's gate);
//                    the exit gate once the boss falls does the same.
//                    Interact: close it early
// Every instance counts down (world/Realm.h); the game shows the
// clock while you're in one, warns at 10 and 1 minutes, and moves you
// out when it closes.

#include "Gate.h"
#include "../server/GameSession.h"
#include "../world/Realm.h"
#include "../entity/Player.h"
#include <functional>
#include <random>
#include <string>
#include <vector>

class PortalDirector {
public:
    realm::Realm realm;

    // A trip asked for: main.cpp fades out, reopens 'world', puts the
    // player at the far gate, fades in; then 'thenRemove' (an instance
    // that closed) is deleted
    struct Travel {
        bool        pending = false;
        std::string world;          // the world's name ("<main>/instances/<id>" or "<main>")
        std::string here;           // realm.here once there
        bool        toEntry = false;// into an instance's portal room (else: the main world's gate)
        bool        toSaved = false;// back where the player was when they saved (a game loaded mid-run)
        glm::vec3   savedPos{ 0.0f }, savedFacing{ 0.0f, 0.0f, 1.0f };
        std::string thenRemove;
    } travel;

    // The menu at a gate (the talk box: Hud::talkingTo / talkOptions)
    struct Option { std::string label, action; };
    bool menuOpen = false;
    std::string menuTitle, menuLine;
    std::vector<Option> options;
    int sel = 0;

    float cooldown = 0.0f;           // s before a gate can take you again (just arrived)
    // an instance's world is about to be deleted: close it if it's open
    // (server/Worlds.h)
    std::function<void(const std::string& worldName)> beforeRemove;
    // the instance you're in has closed: true if the game takes you out
    // itself (a corrupted pocket: back where you stand, world/Corruption.h;
    // it removes the instance then), else you're faded out to the main world
    std::function<bool(const std::string& id)> closeHere;
    static constexpr float PRELOAD = 90.0f;   // vox from a gate: its far side opens and loads

    // The far sides worth having open now: the world past a gate you're
    // near (entry: an instance's portal room, its point found once open)
    struct Wanted { std::string world; glm::vec3 point{ 0.0f }; bool entry = false; };
    std::vector<Wanted> wanted(GameSession& s, glm::vec3 me);

    bool inInstance() const { return !realm.here.empty(); }

    // ── A trip's gate home (an instance that isn't a dungeon) ─
    // A destination world (the river valley …) has no portal room: its
    // way home is a gate where its world type puts it (gateSite), turned
    // to face its spawn, its veil always open. Built once its ground is
    // loaded (nothing saved: the site comes from the seed)
    bool tripGate(const GameSession& s, Gate& g) const;
    void tickTripGate(GameSession& s, Player& p);

    // ── The main world's gate ─────────────────────────────
    Gate mainGate() const { Gate g; g.base = realm.gate; g.axis = realm.gateAxis; return g; }
    // Pick its place once (a few steps from the spawn, on dry ground
    // that's fairly level), build it once its ground is loaded, and keep
    // its veil open while there's an instance to go to
    void tickMainGate(GameSession& s, bool wanted);

    // ── Every frame (single player) ───────────────────────
    //   say   a line for the player
    void tick(float dt, GameSession& s, Player& p, bool portalsOn, const std::function<void(const std::string&)>& say);

    // The trip into an instance / back home
    void goInto(const realm::Instance& i);
    // A game saved inside an instance, opened again from the menu (Eddie, 2026-12-09: "Saving mid run should
    // be added next. The instance should only be destroyed if the timer runs out or if the player closes it, or
    // by some kind of boss or world trigger"): main.cpp opens the main world (the realm's root), then straight
    // back in, where they stood. The instance itself was never touched: its clock only runs while the game does.
    void resume(const realm::Instance& i, glm::vec3 pos, glm::vec3 facing);
    void goHome(const std::string& thenRemove);
    // After main.cpp has opened the far world: where to stand
    glm::vec3 arrival(GameSession& s, glm::vec3& facing);
    // Once there: anything left to do (an instance that closed is deleted)
    void arrived() {
        if (!travel.thenRemove.empty()) removeInstance(travel.thenRemove);
        travel = Travel();
    }

    // ── Seamless gates (world/PortalLinks.h) ──────────────
    // While both worlds are open (server/Worlds.h) and both gates stand,
    // a gate is a portal: its opening shows the room in front of the far
    // gate and walking in takes you there, no fade (the veil goes). Until
    // then (the far world still opening) the old way: the veil and a
    // fade (tick, travel). Either side of a gate's arch leads out of
    // the far gate's front (PortalEnd::Back::Turn). Kept up every frame for both worlds, so NPCs
    // in the one you're not in can follow you through too.
    //   world   a world open by name (nullptr if it isn't)
    bool seamlessMain = false, seamlessInstance = false;
    void syncGates(const std::function<GameSession*(const std::string&)>& world);
    // Through a gate without a fade: now in 'world' (its name)
    void arrivedSeamless(const std::string& worldName) {
        cooldown = 1.0f;
        realm.here.clear();
        for (const realm::Instance& i : realm.instances) if (realm.worldName(i) == worldName) realm.here = i.id;
        realm.save();
    }

    // ── On a server's client (server/RealmServer.h) ──────
    // The realm as the server tells it (Msg::RealmState): the gates in
    // the world you're in, the open instance, its clock, whether you're
    // in it. The menu opens from it the same way; what's picked goes to
    // the server (ClientWorld::gate), not choose()
    //   here <instance id | ->
    //   inst <id> <kind> <seconds left> <cleared> <closing>
    //   gate <x> <y> <z> <axis> <side>
    bool remote = false;
    std::vector<Gate> remoteGates;
    void readRemote(const std::string& text);
    static std::string remoteLine(const Gate& g) {
        return "gate " + std::to_string(g.base.x) + " " + std::to_string(g.base.y) + " " + std::to_string(g.base.z) + " " +
               std::to_string(g.axis) + " " + std::to_string(g.side) + "\n";
    }
    //   link <kind> <far world> <a: centre normal half back> <b: the same>
    static std::string remoteLink(const PortalLink& l);
    // the links read (b.world: the server's name for the far world)
    std::vector<PortalLink> remoteLinks;
    std::string remoteWorld;                    // the server's name for the world you're in
    void leaveRemote() { remoteLinks.clear(); remote = false; remoteGates.clear(); realm = realm::Realm(); menuOpen = false; }

    // ── The menu ──────────────────────────────────────────
    // Interact pressed: true if a gate is close enough (the menu opens)
    //   look  where the camera looks (a gate further off counts when you look at it)
    bool interact(GameSession& s, const Player& p, glm::vec3 look = glm::vec3(0.0f)) {
        if (!gateInReach(s, p, look)) return false;
        openMenu();
        return true;
    }
    bool gateInReach(GameSession& s, const Player& p, glm::vec3 look = glm::vec3(0.0f)) const;
    void openMenu();
    // An option picked: what happened, for the player
    std::string choose(int i);

    // The instance a world is ("" the main one)
    std::string instanceOfWorld(const std::string& name) const {
        for (const realm::Instance& i : realm.instances) if (realm.worldName(i) == name) return i.id;
        return "";
    }
    // ── The golden pole (world/Corruption.h) ──────────────
    // Touched in world s (single player's main.cpp and RealmServer alike): a pocket instance made, the
    // spread begun in s. What to tell the player
    // (a fountain the same, and inside its pocket: out of it). began: set when it started one
    std::string touchPole(GameSession& s, glm::ivec3 origin, bool* began = nullptr);

    // An instance goes: its world closed (if open), its folder deleted
    void removeInstance(const std::string& id) {
        realm.remove(id, beforeRemove);
    }

    // ── For the HUD ───────────────────────────────────────
    // "Undead Crypt  54:07" while in an instance ("" otherwise)
    std::string timerText() {
        realm::Instance* i = realm.current();
        if (!i) return "";
        return nameOf(*i) + "   " + realm::Realm::clock(i->left) + (i->closing ? "   closing" : i->cleared ? "   cleared" : "");
    }
    std::string nameOf(const realm::Instance& i) const {
        const realm::DungeonKind* k = realm.kindOf(i);
        return k ? k->name : i.kind;
    }
};
