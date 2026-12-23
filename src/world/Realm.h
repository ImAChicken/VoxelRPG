#pragma once
// ══════════════════════════════════════════════════════════
// A realm: a main world and the instance dungeons opened from it
// ══════════════════════════════════════════════════════════
// docs/world/dungeons.md "Worlds, dimensions and saves" and "Instance
// dungeons", first version (one world loaded at a time; travel is a
// short fade). The main world's folder is the realm:
//
//   saves/<world>/              the main world, as always
//     realm.dat                 its instances, where the player is, its gate
//     instances/<id>/           an open instance: a world save of its own
//
// so an old save is already a realm with one world, and an instance is
// opened like any world (by the name "<world>/instances/<id>"). The
// player belongs to the realm: their file stays in the main world's
// folder wherever they are.
//
// Gates connect (Eddie, 2026-12-20: "Portals essentially let a player travel to
// whatever other portal is available"). Every world has one gate: the main
// world's by its spawn, an instance's in its portal room or where its world type
// puts it. A gate is paired with at most one other world's gate (links), both
// ways: connecting a gate to a world breaks whatever either was paired with;
// disconnecting leaves it dark. Several instances can be open at once.
//
// An instance's clock runs only while nobody is in it and no gate is paired with
// it ('minutes' from portals.toml); once its boss falls ('after_boss') or
// someone closes it at a gate ('close_warn' s) it counts down whatever. At zero
// whoever's inside is moved out and it's deleted (tick() says when; the game
// does the moving and calls remove()).
//
// A kept world (portals.toml persistent = true: the Caribbean island, Eddie
// 2026-12-20) has no clock and one folder, instances/<id>/, that outlives the
// gate: closing the gate only puts it away, and opening it again goes back to
// the same island. Only "portal reset <id>" deletes it (to see a changed
// generator: what's been saved keeps the land it was made with).

#include "WorldSaveManager.h"
#include "../worldgen/WorldType.h"
#include <toml++/toml.hpp>
#include <glm/glm.hpp>
#include <algorithm>
#include <functional>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace realm {

// ── The dungeons a gate can open (data/registry/portals.toml) ─
struct DungeonKind {
    std::string id, name, theme = "crypt";
    WorldType   type = WorldType::Dungeon;
    float minutes = 60.0f, afterBoss = 5.0f, closeWarn = 30.0f;
    bool plan = true;     // a trip world: its sites and trails planned in the land (ValleyGenerator::plan); false: placed at runtime
    bool landPlants = true;   // false: no plants, bushes, logs or stones on its dry land (WorldSaveManager getLandPlants)
    int sliceSize = 1, sliceTrails = 2;   // (type slice3) its size and its trails: map_size, trails (worldgen/SliceChart2.h)
    uint64_t seed = 0;    // a fixed seed (the Vertical Slice: the same map every time); 0: a new one each time
    // a corrupted pocket world (type = "pocket": world/Corruption.h), all in voxels / seconds
    float radius = 320.0f;        // the corrupted circle round the pole (hidden by the veil in the world it came from)
    float rim = 96.0f;            // the floating rim past it (copied land, its underside cut away)
    float spreadSeconds = 8.0f;   // from touching the pole to the switch (Eddie: 5-10 s, tuned by feel)
    float underside = 150.0f;     // how deep the floating disc is under its middle (thinning to its edge)
    std::string boss;             // the NPC fought there (npcs.toml id); "": none, touching its fountain again leaves
    float clearing = 0.0f;        // trees, bushes and stones cleared this far round its middle (the rest of the island keeps them)
    // a far island and a course of stones climbing from it (worldgen/PocketCourse.h), through a door: distance 0, none
    int       courseDistance = 0, courseRise = 320;
    std::vector<std::string> coursePrizes;   // (items.toml) one of these waits at its end
    // a second door to sky rooms of fights (worldgen/PocketArena.h; GameSession::tickArena): how far out the first
    // is (0: none), and each room's sky (encounter_skies.toml values) and waves, a wave a list of npcs.toml ids
    struct ArenaRoom { std::string sky; std::vector<std::vector<std::string>> waves; };
    int       arenaDistance = 0;
    std::vector<ArenaRoom> arena;
    std::vector<std::string> arenaPrizes;    // one of these waits in the last
    // a third door to a duel: one such room, its champion (as the arena's; docs/world/corruption.md "The duel")
    int       duelDistance = 0;
    std::vector<ArenaRoom> duel;
    std::vector<std::string> duelPrizes;
    // how it looks and what's said (the fountain's is green and white: Eddie, 2026-12-20); the defaults are the golden pole's
    float     blood = 1.0f;                                        // how red all its ground turns (0: not at all)
    float endsAt = -1.0f;                                          // the hour it is, back in the world it came from, once it has closed (0..24; under 0: as it was)
    std::string lake;                                              // a slice's lake its boss falling turns to light (SliceGenerator lakes: "big")
    glm::vec3 lakeDeep{ 0.01f, 0.22f, 0.85f }, lakeBright{ 0.25f, 0.95f, 1.0f };   // … its colours
    bool      lawn = false;                                        // its grass turned these colours instead: the base, the tip
    glm::vec3 lawnBase{ 0.0f }, lawnTip{ 0.0f };
    glm::vec3 ring{ 1.0f, 0.10f, 0.06f };                          // the glowing ring
    glm::vec3 mist{ 0.50f, 0.15f, 0.14f }, mistNight{ 0.15f, 0.035f, 0.045f };   // the wall of mist by day, by night
    std::string sayTouch = "The pole burns your hand. The ground round it bleeds red...";
    std::string sayBusy  = "The corruption is already spreading.";
    std::string sayCold  = "The pole is cold. Its power is spent.";
    std::string sayEnd   = "The corruption breaks. ";
    std::string sayGone  = "The red has gone from the ground.";
    std::string sayFall  = "You fell from the island into the red.";
    // a pocket with doors (the fountain's): what a door offers, choosing one, the others sealed, its gift taken
    std::string sayOffer = "Beyond this door: ";
    std::string sayChosen = "You chose this door. The others are sealed.";
    std::string saySealed = "This door is sealed. You chose another.";
    std::string sayWon = "The gift is yours.";
    bool menu = true;             // offered on a gate's menu (false: opened some other way, the pocket by its pole)
    bool character = false;       // offered at a character's own gates too (their home and what's opened from it); false: only in
                                  // a World Generator world (Eddie, 2026-12-23: "Let's refine the portal registry a bit")
    bool persistent = false;      // a kept world: no clock, never deleted when its gate closes (portal reset deletes it)
    bool respawnPortal = true;    // going in or out sets your portal respawn (false: the pocket; dying in it brings you
                                  // back at the portal you really travelled through, while its world is open)
};

class DungeonKinds {
public:
    bool load(const char* path = "data/registry/portals.toml") {
        std::vector<DungeonKind> out;
        try {
            toml::table t = toml::parse_file(path);
            if (auto* arr = t["dungeon"].as_array())
                for (auto& e : *arr) {
                    auto* d = e.as_table(); if (!d) continue;
                    DungeonKind k;
                    k.id = (*d)["id"].value_or(std::string());
                    k.name = (*d)["name"].value_or(k.id);
                    k.theme = (*d)["theme"].value_or(std::string("crypt"));
                    k.type = worldTypeFromKey((*d)["type"].value_or(std::string("dungeon")));
                    k.minutes = (float)(*d)["minutes"].value_or(60.0);
                    k.afterBoss = (float)(*d)["after_boss"].value_or(5.0);
                    k.closeWarn = (float)(*d)["close_warn"].value_or(30.0);
                    k.plan = (*d)["plan"].value_or(true);
                    k.landPlants = (*d)["land_plants"].value_or(true);
                    k.sliceSize = slice2::sizeFromKey3((*d)["map_size"].value_or(std::string("medium")));
                    k.sliceTrails = slice2::windFromKey3((*d)["trails"].value_or(std::string("winding")));
                    k.seed = (uint64_t)(*d)["seed"].value_or((int64_t)0);
                    k.radius = (float)(*d)["radius"].value_or((double)k.radius);
                    k.rim = (float)(*d)["rim"].value_or((double)k.rim);
                    k.spreadSeconds = (float)(*d)["spread_seconds"].value_or((double)k.spreadSeconds);
                    k.underside = (float)(*d)["underside"].value_or((double)k.underside);
                    k.clearing = (float)(*d)["clearing"].value_or((double)k.clearing);
                    k.courseDistance = std::clamp((*d)["course_distance"].value_or(k.courseDistance), 0, 4000);
                    if (k.courseDistance) k.courseDistance = std::max(k.courseDistance, 700);
                    if (const toml::array* a = (*d)["course_prizes"].as_array())
                        for (const auto& n : *a) if (auto s = n.value<std::string>()) k.coursePrizes.push_back(*s);
                    k.courseRise = std::clamp((*d)["course_rise"].value_or(k.courseRise), 0, 800);
                    // the sky rooms and the duel: how far, the rooms (each a sky and waves), the prizes
                    auto rooms = [&](const char* key, int& distance, std::vector<DungeonKind::ArenaRoom>& list, std::vector<std::string>& prizes) {
                        const std::string K(key);
                        distance = std::clamp((*d)[K + "_distance"].value_or(distance), 0, 4000);
                        if (distance) distance = std::max(distance, 400);
                        if (const toml::array* a = (*d)[K].as_array())
                            for (const auto& n : *a) if (const toml::table* rt = n.as_table()) {
                                DungeonKind::ArenaRoom room;
                                room.sky = (*rt)["sky"].value_or(std::string("world"));
                                if (const toml::array* w = (*rt)["waves"].as_array())
                                    for (const auto& wv : *w) if (auto line = wv.value<std::string>()) {    // "slime slime mushnub"
                                        std::istringstream ws(*line);
                                        std::vector<std::string> wave;
                                        for (std::string id; ws >> id;) wave.push_back(id);
                                        if (!wave.empty()) room.waves.push_back(wave);
                                    }
                                if (!room.waves.empty() && list.size() < 6) list.push_back(room);
                            }
                        if (const toml::array* a = (*d)[K + "_prizes"].as_array())
                            for (const auto& n : *a) if (auto s = n.value<std::string>()) prizes.push_back(*s);
                        if (list.empty()) distance = 0;
                    };
                    rooms("arena", k.arenaDistance, k.arena, k.arenaPrizes);
                    rooms("duel", k.duelDistance, k.duel, k.duelPrizes);
                    k.boss = (*d)["boss"].value_or(std::string());
                    auto color = [](toml::node_view<toml::node> n, glm::vec3& out) {      // "#rrggbb"
                        const std::string h = n.value_or(std::string());
                        if (h.size() != 7 || h[0] != '#' || h.find_first_not_of("0123456789abcdefABCDEF", 1) != std::string::npos) return false;
                        const unsigned long v = std::stoul(h.substr(1), nullptr, 16);
                        out = glm::vec3((float)(v >> 16 & 255), (float)(v >> 8 & 255), (float)(v & 255)) / 255.0f;
                        return true;
                    };
                    k.blood = (float)(*d)["blood"].value_or((double)k.blood);
                    k.lawn = color((*d)["lawn"][0], k.lawnBase) && color((*d)["lawn"][1], k.lawnTip);
                    k.endsAt = (float)(*d)["ends_at"].value_or(-1.0);
                    k.lake = (*d)["lake"].value_or(std::string());
                    color((*d)["lake_colors"][0], k.lakeDeep); color((*d)["lake_colors"][1], k.lakeBright);
                    color((*d)["ring"], k.ring); color((*d)["mist"], k.mist); color((*d)["mist_night"], k.mistNight);
                    for (auto& [key, words] : { std::pair<const char*, std::string*>{ "say_touch", &k.sayTouch }, { "say_busy", &k.sayBusy },
                                                { "say_cold", &k.sayCold }, { "say_end", &k.sayEnd }, { "say_gone", &k.sayGone }, { "say_fall", &k.sayFall },
                                                { "say_offer", &k.sayOffer }, { "say_chosen", &k.sayChosen }, { "say_sealed", &k.saySealed }, { "say_won", &k.sayWon } })
                        *words = (*d)[key].value_or(*words);
                    k.menu = (*d)["menu"].value_or(true);
                    k.character = (*d)["character"].value_or(false);
                    k.respawnPortal = (*d)["respawn_portal"].value_or(true);
                    k.persistent = (*d)["persistent"].value_or(false);
                    if (!k.id.empty()) out.push_back(k);
                }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        list = out;
        std::cout << "Dungeons: " << list.size() << " from " << path << "\n";
        return true;
    }
    const DungeonKind* find(const std::string& id) const {
        for (const DungeonKind& k : list) if (k.id == id) return &k;
        return nullptr;
    }
    // a corrupted pocket's kind (world/Corruption.h State::kind), or the golden pole's when there's none by that name
    const DungeonKind& pocket(const std::string& id) const {
        static const DungeonKind plain;
        const DungeonKind* k = find(id);
        return k ? *k : plain;
    }
    const std::vector<DungeonKind>& all() const { return list; }
private:
    std::vector<DungeonKind> list;
};
inline DungeonKinds gDungeonKinds;

// ── One open instance ─────────────────────────────────────
struct Instance {
    std::string id;              // its folder under instances/ ("crypt-1a2b3c")
    std::string kind;            // portals.toml id
    uint64_t    seed = 0;
    float       left = 3600.0f;  // s until it closes
    bool        cleared = false; // its boss is beaten
    bool        closing = false; // closed at a gate: 'left' is the warning
    bool        warned10 = false, warned1 = false;
    std::string parent;          // the instance it was opened from ("": the main world): it closes with it
                                 // (Eddie, 2026-12-17: the slice closed and left him trapped in its pocket)
    std::string link;            // the world its gate is paired with: Realm::MAIN, another instance's id, "" none
};

// ── The realm ─────────────────────────────────────────────
class Realm {
public:
    static constexpr const char* MAIN = "@main";   // the main world, as a gate's partner ('@' is never in an instance id)
    std::string main;            // the main world's name (its folder)
    bool        dev = false;     // in devworlds/
    std::vector<Instance> instances;
    std::string here;            // the world the player is in: "" the main one, else an instance id
    // the gate by the main world's spawn (game/Gate.h): where, which
    // way it faces, built yet
    bool        hasGate = false, gateBuilt = false;
    glm::ivec3  gate{ 0 };
    int         gateAxis = 0;
    std::string mainLink;        // what the main gate is paired with: an instance id, "" none

    // ── The gates' pairs ──────────────────────────────────
    // A world by key: MAIN or an instance id. What its gate is paired with ("" none)
    std::string linkOf(const std::string& w) const {
        if (w == MAIN || w.empty()) return mainLink;
        for (const Instance& i : instances) if (i.id == w) return i.link;
        return "";
    }
    bool isWorld(const std::string& w) const {
        if (w == MAIN) return true;
        for (const Instance& i : instances) if (i.id == w) return true;
        return false;
    }
    // a world's key as the game names it: "" (the main world) is MAIN
    static std::string keyOf(const std::string& here) { return here.empty() ? std::string(MAIN) : here; }
    // Pair a's gate with b's (each one's old partner left dark)
    bool connect(const std::string& a, const std::string& b) {
        if (a == b || !isWorld(a) || !isWorld(b) || !hasGateway(a) || !hasGateway(b)) return false;
        disconnect(a); disconnect(b);
        setLink(a, b); setLink(b, a);
        save();
        return true;
    }
    // A pair as a server tells its client (Msg::RealmState): no checks, nothing saved
    void pairAsTold(const std::string& a, const std::string& b) { if (isWorld(a) && isWorld(b) && a != b) { setLink(a, b); setLink(b, a); } }
    // Its gate dark (and its partner's)
    void disconnect(const std::string& a) {
        const std::string b = linkOf(a);
        servers.erase(a == "" ? std::string(MAIN) : a);
        setLink(a, "");
        if (!b.empty() && linkOf(b) == a) setLink(b, "");
        save();
    }
    // ── A gate onto another game's server (Eddie, 2026-12-20: "move server joining into the portals.
    // Put in the ip at the portal") ──
    // A world's gate paired with a server's address instead of a world here: walking through joins it
    // with your character (game/Characters.h). Saved as "server <world> <address>"
    std::map<std::string, std::string> servers;
    std::string serverOf(const std::string& w) const {
        auto it = servers.find(w.empty() ? std::string(MAIN) : w);
        return it != servers.end() ? it->second : std::string();
    }
    static bool validAddress(const std::string& address) {
        if (address.empty() || address.size() > 64) return false;
        for (char c : address) if (!(std::isalnum((unsigned char)c) || c == '.' || c == ':' || c == '-')) return false;
        return true;
    }
    bool connectServer(const std::string& w, const std::string& address) {
        if (!isWorld(w) || !hasGateway(w) || !validAddress(address)) return false;
        disconnect(w);
        servers[w] = address;
        save();
        return true;
    }
    // Has a gate to pair: the main world, any instance but a pocket world (opened by its pole, no gate)
    bool hasGateway(const std::string& w) const {
        if (w == MAIN) return true;
        for (const Instance& i : instances)
            if (i.id == w) { const DungeonKind* k = kindOf(i); return k && k->type != WorldType::Pocket; }
        return false;
    }

    bool loaded() const { return !main.empty(); }
    std::string folder() const { return std::string(WorldSaveManager::rootFor(dev)) + "/" + main; }
    std::string worldName(const Instance& i) const { return main + "/instances/" + i.id; }
    std::string instanceFolder(const Instance& i) const { return folder() + "/instances/" + i.id; }
    Instance* find(const std::string& id) {
        for (Instance& i : instances) if (i.id == id) return &i;
        return nullptr;
    }
    Instance* current() { return here.empty() ? nullptr : find(here); }
    // The instance the main world's gate is paired with (nullptr: none, or it's closed)
    Instance* gateInstance() {
        Instance* i = mainLink.empty() ? nullptr : find(mainLink);
        return i && i->left > 0 ? i : nullptr;
    }
    // The instance a world's gate is paired with (nullptr: none, or the main world)
    Instance* linkedInstance(const std::string& w) {
        const std::string l = linkOf(w);
        Instance* i = l.empty() || l == MAIN ? nullptr : find(l);
        return i && i->left > 0 ? i : nullptr;
    }
    // Resolve membership without relying on save order. Bound the walk
    // so corrupt parent cycles cannot hang load or travel.
    bool contains(const std::string& root, std::string id) {
        for (size_t n = 0; n < instances.size() && !id.empty(); ++n) {
            const Instance* i = find(id);
            if (!i) return false;
            if (id == root) return true;
            id = i->parent;
        }
        return false;
    }
    const DungeonKind* kindOf(const Instance& i) const { return gDungeonKinds.find(i.kind); }
    bool kept(const Instance& i) const { const DungeonKind* k = kindOf(i); return k && k->persistent; }
    // a world by its name ("<main>/instances/<id>") is a kept one: closing it saves it
    bool keptWorld(const std::string& worldName_) const {
        for (const Instance& i : instances) if (worldName(i) == worldName_) return kept(i);
        return false;
    }
    // the time left for people: "54:07", or "kept" for a world with no clock
    std::string leftText(const Instance& i) const { return kept(i) && !i.closing ? std::string("kept") : clock(i.left); }
    // a kept world's folder (whether its gate is open or not)
    std::string keptFolder(const std::string& kind) const { return folder() + "/instances/" + kind; }

    // ── Saving (realm.dat) ────────────────────────────────
    // Lines "key value…"; anything unknown is skipped
    bool load(const std::string& mainName, bool devWorld) {
        main = mainName; dev = devWorld;
        instances.clear(); here.clear();
        hasGate = gateBuilt = false; gate = glm::ivec3(0); gateAxis = 0; mainLink.clear(); servers.clear();
        bool links = false;
        std::ifstream f(folder() + "/realm.dat");
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ls(line);
            std::string k; ls >> k;
            if (k == "instance") {
                Instance i; int c = 0, cl = 0, w10 = 0, w1 = 0;
                if (ls >> i.id >> i.kind >> i.seed >> i.left >> c >> cl >> w10 >> w1) {
                    i.cleared = c; i.closing = cl; i.warned10 = w10; i.warned1 = w1;
                    if (std::string pa; ls >> pa && pa != "-") i.parent = pa;     // (since 2026-12-17)
                    if (validId(i.id) && std::filesystem::exists(instanceFolder(i) + "/world.vxrp")) instances.push_back(i);
                }
            } else if (k == "links") { links = true; }            // (since 2026-12-20: the gates' pairs follow)
            else if (k == "link") { std::string a, b; if (ls >> a >> b) pairs.push_back({ a, b }); }
            else if (k == "server") { std::string a, b; if (ls >> a >> b) servers[a] = b; }
            else if (k == "here") { ls >> here; }
            else if (k == "gate") { int b = 0; if (ls >> gate.x >> gate.y >> gate.z >> gateAxis >> b) { hasGate = true; gateBuilt = b; } }
        }
        // Older manual closes could leave descendants in realm.dat.
        // Quarantine broken chains without deleting any files during load.
        std::vector<Instance> live;
        for (const auto& candidate : instances) {
            const Instance* i = &candidate;
            for (size_t n = 0; i && n < instances.size(); ++n) {
                if (i->parent.empty()) { live.push_back(candidate); break; }
                i = find(i->parent);
            }
        }
        instances.swap(live);
        if (!here.empty() && !find(here)) here.clear();
        // the pairs, both ways; an older save: the main gate onto the one instance it opened onto (the first
        // open root on the gate's menu, as it was)
        if (links) {
            for (const auto& [a, b] : pairs) if (isWorld(a) && isWorld(b) && a != b) { setLink(a, b); setLink(b, a); }
        } else
            for (Instance& i : instances) {
                const DungeonKind* k = kindOf(i);
                if (i.parent.empty() && i.left > 0 && k && k->menu && k->type != WorldType::Pocket) { setLink(MAIN, i.id); setLink(i.id, MAIN); break; }
            }
        pairs.clear();
        return true;
    }
    bool save() const {
        if (!loaded()) return false;
        std::ofstream f(folder() + "/realm.dat");
        f << "# the realm (world/Realm.h): open instances (id kind seed seconds-left cleared closing warned10 warned1 parent),\n"
             "# where the player is, the spawn gate (x y z axis built)\n";
        for (const Instance& i : instances)
            f << "instance " << i.id << " " << i.kind << " " << i.seed << " " << i.left << " " << (int)i.cleared << " "
              << (int)i.closing << " " << (int)i.warned10 << " " << (int)i.warned1 << " " << (i.parent.empty() ? "-" : i.parent) << "\n";
        f << "links\n";
        if (!mainLink.empty()) f << "link " << MAIN << " " << mainLink << "\n";
        for (const Instance& i : instances) if (!i.link.empty()) f << "link " << i.id << " " << i.link << "\n";
        for (const auto& [w, a] : servers) if (isWorld(w)) f << "server " << w << " " << a << "\n";
        if (!here.empty()) f << "here " << here << "\n";
        if (hasGate) f << "gate " << gate.x << " " << gate.y << " " << gate.z << " " << gateAxis << " " << (int)gateBuilt << "\n";
        return (bool)f;
    }

    // ── Opening and closing instances ─────────────────────
    // A new instance of a dungeon: its world made on disk (opened
    // later, when someone goes through). nullptr if it can't be
    //   size   its size in chunks (0: its type's own; a pocket world: the world it came from)
    //   parent the instance it's opened from ("": the main world): when that closes, so does this
    Instance* create(const std::string& kind, uint64_t seed, std::string* why = nullptr, int size = 0, const std::string& parent = "", const std::string& course = "") {
        const DungeonKind* k = gDungeonKinds.find(kind);
        if (!k) { if (why) *why = "no dungeon '" + kind + "'"; return nullptr; }
        if (k->seed) seed = k->seed;    // (a fixed map: portals.toml seed)
        Instance i;
        if (k->persistent) {            // a kept world: one folder, named for its kind, made once
            if (Instance* open = find(kind)) return open;
            i.id = kind; i.kind = kind; i.seed = seed; i.left = k->minutes * 60.0f; i.parent = parent;
            if (validId(i.id) && std::filesystem::exists(instanceFolder(i) + "/world.vxrp")) {
                instances.push_back(i);
                save();
                return &instances.back();
            }
            if (!validId(i.id)) { if (why) *why = "its id can't be a folder"; return nullptr; }
        } else {
        char hex[16]; std::snprintf(hex, sizeof(hex), "%06llx", (unsigned long long)(seed & 0xffffff));
        i.id = kind + "-" + hex;
        for (int n = 2; find(i.id) || std::filesystem::exists(instanceFolder(i)); n++) i.id = kind + "-" + hex + "-" + std::to_string(n);
        }
        i.kind = kind; i.seed = seed; i.left = k->minutes * 60.0f; i.parent = parent;
        WorldSaveManager w;             // its own (every open world has its own)
        WorldGenParams gp;
        gp.sliceSize = k->sliceSize; gp.sliceTrails = k->sliceTrails;
        if (!w.createWorld(worldName(i), seed, GameMode::Survival, k->type, size, -1, TerrainStyle::NoErosion,
                           gp, FlatOptions(), dev)) {
            if (why) *why = "couldn't make its folder";
            return nullptr;
        }
        if (k->type == WorldType::Valley && !k->plan) w.setPlannedSites(false);
        if (!k->landPlants) w.setLandPlants(false);
        if (!course.empty()) w.setCourse(course);       // (a pocket's far island)
        instances.push_back(i);
        save();
        return &instances.back();
    }
    // Delete it (its folder and all): only when nobody is in it. A kept world's record goes but its
    // folder stays (wipe: that too, portal reset); what was opened from it is deleted as always
    bool remove(std::string id, const std::function<void(const std::string&)>& before = {}, bool wipe = false) {
        if (!find(id) || contains(id, here)) return false;
        // Close parents first so server evacuation never targets another
        // departing world. Copy IDs before any callback or vector erase.
        std::vector<std::string> branch{id};
        for (size_t n = 0; n < branch.size(); ++n)
            for (const auto& child : instances)
                if (child.parent == branch[n] && std::find(branch.begin(), branch.end(), child.id) == branch.end())
                    branch.push_back(child.id);
        for (const auto& key : branch) {
            if (before) before(worldName(*find(key)));
            setLink(key, "");                                   // (its partner's gate goes dark)
            if (mainLink == key) mainLink.clear();
            for (Instance& o : instances) if (o.link == key) o.link.clear();
            auto* i = find(key);
            std::error_code ec;
            if (validId(key) && (wipe || !kept(*i))) std::filesystem::remove_all(instanceFolder(*i), ec);
            instances.erase(instances.begin() + (i - instances.data()));
        }
        save();
        return true;
    }
    // A kept world made again from nothing (portal reset): its record and folder deleted, so the next
    // trip through its gate grows it from the generator as it is now. Not while anyone's in it
    bool reset(const std::string& kind, const std::function<void(const std::string&)>& before = {}, std::string* why = nullptr) {
        const DungeonKind* k = gDungeonKinds.find(kind);
        if (!k || !k->persistent) { if (why) *why = "'" + kind + "' isn't a kept world (portals.toml persistent = true)"; return false; }
        if (find(kind)) {
            if (contains(kind, here)) { if (why) *why = "you're in it: go home first"; return false; }
            return remove(kind, before, true);
        }
        if (!validId(kind)) return false;
        std::error_code ec;
        const bool had = std::filesystem::exists(keptFolder(kind));
        std::filesystem::remove_all(keptFolder(kind), ec);
        if (!had && why) *why = "nothing saved yet";
        return had;
    }
    // Its boss is beaten: what's left is at most 'after_boss'
    void beaten(const std::string& id) {
        Instance* i = find(id);
        if (!i || i->cleared || kept(*i)) return;      // (a kept world has no clock to shorten)
        i->cleared = true;
        const DungeonKind* k = kindOf(*i);
        i->left = std::min(i->left, (k ? k->afterBoss : 5.0f) * 60.0f);
        i->warned10 = true;
        if (i->left <= 60.0f) i->warned1 = true;    // (its new clock was just said: no "1 minute" after "0:15")
        save();
    }
    // Closed at a gate: everyone out after 'close_warn' s
    void close(const std::string& id) {
        Instance* i = find(id);
        if (!i || i->closing) return;
        const DungeonKind* k = kindOf(*i);
        i->closing = true;
        i->left = std::min(i->left, k ? k->closeWarn : 30.0f);
        i->warned10 = i->warned1 = true;
        save();
    }

    // ── Every frame the game runs ─────────────────────────
    struct Event {
        enum class Kind { Warning, Closed } kind = Kind::Warning;
        std::string id, text;
        bool withParent = false;     // closed because the instance it was opened from did (no way back to it)
    };
    //   busy  someone is in this instance (its own clock waits; the realm can't tell by itself on a server)
    std::vector<Event> tick(float dt, const std::function<bool(const Instance&)>& busy = {}) {
        std::vector<Event> out;
        for (Instance& i : instances) {
            if (kept(i) && !i.closing) continue;          // (no clock: only closing it at a gate counts down)
            // the clock waits while anyone's inside or a gate is paired with it (a beaten boss or a close counts down anyway)
            if (!i.cleared && !i.closing && (!i.link.empty() || (busy ? busy(i) : contains(i.id, here)))) continue;
            i.left = std::max(0.0f, i.left - dt);
            const DungeonKind* k = kindOf(i);
            std::string name = k ? k->name : i.kind;
            if (!i.warned10 && i.left <= 600.0f) { i.warned10 = true; out.push_back({ Event::Kind::Warning, i.id, name + " closes in 10 minutes" }); }
            if (!i.warned1 && i.left <= 60.0f) { i.warned1 = true; out.push_back({ Event::Kind::Warning, i.id, name + " closes in 1 minute" }); }
            if (i.left <= 0.0f) out.push_back({ Event::Kind::Closed, i.id, name + " has closed" });
        }
        // what was opened from a closed one closes with it (and what was opened from that ...)
        for (size_t n = 0; n < out.size(); n++) {
            if (out[n].kind != Event::Kind::Closed) continue;
            for (Instance& c : instances)
                if (c.parent == out[n].id && c.left > 0.0f) {
                    c.left = 0.0f;
                    const DungeonKind* k = kindOf(c);
                    out.push_back({ Event::Kind::Closed, c.id, (k ? k->name : c.kind) + " has closed with it", true });
                }
        }
        return out;
    }

    // "54:07"
    static std::string clock(float s) {
        int t = (int)std::ceil(std::max(0.0f, s));
        char b[16]; std::snprintf(b, sizeof(b), "%d:%02d", t / 60, t % 60);
        return b;
    }
    // ids are made here: letters, digits, '-' and '_' only (never a path). ('_' since 2026-12-09: the ids are
    // "<portals.toml id>-<seed>", and "vertical_slice" / "river_valley" were refused, so a game saved inside
    // one lost the instance when it was opened again)
private:
    std::vector<std::pair<std::string, std::string>> pairs;     // (load: read before the instances are checked)
    void setLink(const std::string& w, const std::string& to) {
        if (w == MAIN) { mainLink = to == MAIN ? std::string() : to; return; }
        if (Instance* i = find(w)) i->link = to;
    }
public:
    static bool validId(const std::string& id) {
        if (id.empty() || id.size() > 64 || id == "." || id == "..") return false;
        for (char c : id) if (!(std::isalnum((unsigned char)c) || c == '-' || c == '_')) return false;
        return true;
    }
};

} // namespace realm
