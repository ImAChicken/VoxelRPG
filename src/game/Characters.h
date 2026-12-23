#pragma once
// ══════════════════════════════════════════════════════════
// Characters: a player kept apart from any world
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-20: "I want this to be a bit like terraria. Where the
// character is saved independent of world." A character is a folder:
//
//   saves/characters/<name>/character.dat   the player as Player::write writes it, less where it
//                                           stands (look, pack, worn gear, loadouts, bank, journal,
//                                           meals, the dev inventory, the hammer's settings)
//
// and each world keeps only where a character is in it, in the realm's folder:
//
//   saves/<world>/players/<name>.dat        pos, facing, mode, spawn, respawn_*, look, away
//
// so any character can go into any world with everything it carries. A new
// character's kit is given once, when it's made (kits.toml: its first world's
// type). Its home is its own Starter fish island (homeWorld), where Select
// Character always takes it (Eddie: "The selected character should always load
// into it's starter Island world"). A world made in World Generator keeps its own
// player in its player.dat, as before ("The other worlds should use the world
// specific character unless we use a dev tool to select a different character":
// the console's `character`).
//
// No OpenGL here: the server and the tests use it.

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace characters {

inline const char* ROOT = "saves/characters";
inline const char* WORLDS = "saves/";                 // (the tests point these at folders of their own)

// A name that can be a folder: letters, digits, spaces, '-' and '_' (1 to 24 of them, trimmed)
inline std::string clean(std::string n) {
    std::string out;
    for (char c : n) if (std::isalnum((unsigned char)c) || c == ' ' || c == '-' || c == '_') out += c;
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    if (out.size() > 24) out.resize(24);
    return out;
}
inline std::string folder(const std::string& name) { return std::string(ROOT) + "/" + name; }
inline std::string file(const std::string& name) { return folder(name) + "/character.dat"; }
inline bool exists(const std::string& name) { return !name.empty() && std::filesystem::exists(file(name)); }

// Its home: its own Starter fish island, a world like any other (saves/<homeWorld>)
// home.txt in its folder says which, when it isn't named for it: the island behind the very first start menu was made
// before anyone had a name (freshHome). last.txt: the world it was last in ("<world>", "dev <world>")
inline std::string firstLine(const std::string& path) {
    std::ifstream f(path); std::string l; std::getline(f, l);
    while (!l.empty() && l.back() == '\r') l.pop_back();
    return l;
}
inline std::string homeWorld(const std::string& name) {
    if (const std::string own = name.empty() ? std::string() : firstLine(folder(name) + "/home.txt"); !own.empty()) return own;
    std::string w = "home-";
    for (char c : name) w += c == ' ' ? '_' : c;
    return w;
}
// Every character, by name
inline std::vector<std::string> list() {
    std::vector<std::string> out;
    std::error_code ec;
    if (!std::filesystem::exists(ROOT, ec)) return out;
    for (const auto& e : std::filesystem::directory_iterator(ROOT, ec)) {
        if (!e.is_directory()) continue;
        const std::string n = e.path().filename().string();
        if (!exists(n)) continue;
        out.push_back(n);
    }
    std::sort(out.begin(), out.end());
    return out;
}

// Every character, the one last played first (saves/last_character.txt; else the file saved last), then by when each was saved
inline const char* LAST = "saves/last_character.txt";
inline void remember(const std::string& name) {
    std::error_code ec; std::filesystem::create_directories("saves", ec);
    std::ofstream f(LAST); f << name << "\n";
}
inline std::vector<std::string> byRecent() {
    std::vector<std::string> out = list();
    auto when = [](const std::string& n) { std::error_code ec; const auto t = std::filesystem::last_write_time(file(n), ec); return ec ? std::filesystem::file_time_type::min() : t; };
    std::stable_sort(out.begin(), out.end(), [&](const std::string& a, const std::string& b) { return when(a) > when(b); });
    std::string last; { std::ifstream f(LAST); std::getline(f, last); }
    while (!last.empty() && last.back() == '\r') last.pop_back();
    auto it = std::find(out.begin(), out.end(), last);
    if (it != out.end()) std::rotate(out.begin(), it, it + 1);
    return out;
}
// Days since it was last saved (-1: no telling)
inline int daysAgo(const std::string& name) {
    std::error_code ec; const auto t = std::filesystem::last_write_time(file(name), ec);
    if (ec) return -1;
    return std::max(0, (int)(std::chrono::duration_cast<std::chrono::hours>(std::filesystem::file_time_type::clock::now() - t).count() / 24));
}
// What's wrong with a new character's name ("": nothing). Two names may not share a home island ("A b", "A_b")
inline std::string nameTrouble(const std::string& typed) {
    const std::string n = clean(typed);
    if (n.empty()) return "give them a name first";
    for (const std::string& c : list()) {
        std::string a = homeWorld(c), b = homeWorld(n);
        for (std::string* w : { &a, &b }) for (char& ch : *w) ch = (char)std::tolower((unsigned char)ch);
        std::string ln = c, nn = n;
        for (std::string* w : { &ln, &nn }) for (char& ch : *w) ch = ch == ' ' ? '_' : (char)std::tolower((unsigned char)ch);
        if (a == b || ln == nn) return c + " already exists: pick another name";
    }
    return "";
}

// A name nobody has yet
inline std::string suggestName(uint32_t seed) {
    static const char* N[] = { "Alder", "Ash", "Aster", "Birch", "Bramble", "Briar", "Brook", "Cedar", "Clover", "Coral", "Dale", "Ember", "Fern", "Finch", "Flint", "Hazel",
                               "Heath", "Heron", "Ivy", "Jasper", "Juniper", "Lark", "Laurel", "Linden", "Maple", "Marlin", "Moss", "Pike", "Reed", "Robin", "Rook", "Rowan",
                               "Rush", "Sage", "Sorrel", "Sparrow", "Tarn", "Thistle", "Willow", "Wren" };
    const uint32_t n = (uint32_t)(sizeof(N) / sizeof(N[0])), at = (seed * 2654435761u) >> 8;
    for (uint32_t i = 0; i < n; i++) if (const std::string s = N[(at + i) % n]; nameTrouble(s).empty()) return s;
    for (int k = 2;; k++) if (const std::string s = std::string(N[at % n]) + " " + std::to_string(k); nameTrouble(s).empty()) return s;
}

inline void setHome(const std::string& name, const std::string& world) {
    std::ofstream(folder(name) + "/home.txt") << world << "\n";
    std::error_code ec;                                    // (somebody's: never given to anybody else, them deleted or not)
    if (std::filesystem::exists(std::string(WORLDS) + world, ec)) std::ofstream(std::string(WORLDS) + world + "/owner.txt") << name << "\n";
}
struct LastWorld { std::string world; bool dev = false; };
inline LastWorld lastWorld(const std::string& name) {
    LastWorld w; w.world = firstLine(folder(name) + "/last.txt");
    if (w.world.rfind("dev ", 0) == 0) { w.dev = true; w.world = w.world.substr(4); }
    if (w.world.empty()) w.world = homeWorld(name);
    return w;
}
inline void setLastWorld(const std::string& name, const std::string& world, bool dev) {
    if (exists(name)) std::ofstream(folder(name) + "/last.txt") << (dev ? "dev " : "") << world << "\n";
}
// An island nobody owns yet: one left from a start menu nobody made a character at, else a new name
inline std::string freshHome() {
    const std::vector<std::string> all = list();
    for (int k = 1;; k++) {
        const std::string w = "home-fresh-" + std::to_string(k);
        bool taken = !firstLine(std::string(WORLDS) + w + "/owner.txt").empty();
        for (const std::string& c : all) taken = taken || homeWorld(c) == w;
        if (!taken) return w;
    }
}

// ── Splitting a player's lines ────────────────────────────
// Where it stands goes with the world; the rest is the character's
inline bool placeKey(const std::string& key) {
    return key == "pos" || key == "facing" || key == "mode" || key == "spawn" || key == "look" || key == "away" ||
           key.rfind("respawn_", 0) == 0;
}
// Lines "key=value": split into the character's and the world's
inline void split(const std::string& text, std::string& character, std::string& place) {
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        (placeKey(line.substr(0, eq)) ? place : character) += line + "\n";
    }
}
// Written whole or not at all (a new file, then moved over the old)
inline bool writeFile(const std::string& path, const std::string& text) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::string tmp = path + ".new";
    { std::ofstream f(tmp, std::ios::binary); if (!f) return false; f << text; if (!f) return false; }
    std::filesystem::rename(tmp, path, ec);
    if (ec) { std::filesystem::remove(path, ec); ec.clear(); std::filesystem::rename(tmp, path, ec); }
    return !ec;
}
inline std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream s; s << f.rdbuf();
    return s.str();
}
// Each "key=value" line of a text to a reader
template <class F> void readLines(const std::string& text, F read) {
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const size_t eq = line.find('=');
        if (eq != std::string::npos) read(line.substr(0, eq), line.substr(eq + 1));
    }
}

// ── The files ─────────────────────────────────────────────
// A new character: its look (Appearance::write lines) and the kit it's still to be given
// (kit_pending: given on its first arrival anywhere, then gone)
inline bool create(const std::string& name, const std::string& lookLines, const std::string& kit) {
    if (name.empty() || exists(name)) return false;
    return writeFile(file(name), lookLines + "kit_pending=" + kit + "\n");
}
inline std::string load(const std::string& name) { return readFile(file(name)); }
inline bool save(const std::string& name, const std::string& characterLines) { return !name.empty() && writeFile(file(name), characterLines); }
inline bool remove(const std::string& name) {
    if (!exists(name)) return false;
    std::error_code ec;
    std::filesystem::remove_all(folder(name), ec);
    return !ec;
}
// Where a character is in a world (its realm's folder): its lines, "" never been there
inline std::string placeFile(const std::string& realmFolder, const std::string& name) { return realmFolder + "/players/" + name + ".dat"; }
inline std::string loadPlace(const std::string& realmFolder, const std::string& name) { return readFile(placeFile(realmFolder, name)); }

} // namespace characters
