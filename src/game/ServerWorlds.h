// ServerWorlds.h: what another game's server has to walk into, and the servers you've been to.
//
// A server answers a Hello with watch "@worlds" with Msg::WorldList (RealmServer::worldList): one line a
// world, "world <its name> <players> <kept 0|1> <open 0|1> <label>". parse() reads it into rows, the busiest
// first (Eddie, 2026-12-20: "worlds should be sorted by player count"). The gate's menu and the main menu's
// character Join page both list them.
//
// Known servers: saves/servers.txt, one address a line, the last one used first (remember() on every
// join and every walk in). The gates' menus and the Join page offer them. docs/engine/characters.md.
#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace serverworlds {

struct Row {
    std::string world, label;   // the server's name for it; what it's called
    int  players = 0;
    bool kept = false, open = false;
};

inline std::vector<Row> parse(const std::string& text) {
    std::vector<Row> rows;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::istringstream ls(line);
        std::string k; Row r; int kept = 0, open = 0;
        if (!(ls >> k >> r.world >> r.players >> kept >> open) || k != "world") continue;
        std::getline(ls >> std::ws, r.label);
        if (r.label.empty()) r.label = r.world;
        r.kept = kept != 0; r.open = open != 0;
        rows.push_back(r);
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.players > b.players; });
    return rows;
}

// "Caribbean Island (2 playing)", ", not open yet" when it isn't
inline std::string rowText(const Row& r) {
    return r.label + " (" + std::to_string(r.players) + " playing)" + (r.open ? "" : ", not open yet");
}

constexpr const char* KNOWN_FILE = "saves/servers.txt";
constexpr size_t KNOWN_MAX = 8;

inline std::vector<std::string> known() {
    std::vector<std::string> out;
    std::ifstream f(KNOWN_FILE);
    for (std::string l; std::getline(f, l) && out.size() < KNOWN_MAX;) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (!l.empty() && std::find(out.begin(), out.end(), l) == out.end()) out.push_back(l);
    }
    return out;
}
inline void remember(const std::string& address) {
    if (address.empty()) return;
    std::vector<std::string> list = known();
    list.erase(std::remove(list.begin(), list.end(), address), list.end());
    list.insert(list.begin(), address);
    if (list.size() > KNOWN_MAX) list.resize(KNOWN_MAX);
    std::error_code ec;
    std::filesystem::create_directories("saves", ec);
    std::ofstream f(KNOWN_FILE);
    for (const std::string& a : list) f << a << "\n";
}

} // namespace serverworlds
