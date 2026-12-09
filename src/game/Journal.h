#pragma once
#include "Fishing.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <ostream>
#include <sstream>
#include <set>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// The fish journal: every kind you've landed, kept with the player
// ══════════════════════════════════════════════════════════
// One entry per entry of the fish table (fish.toml: fish, junk,
// chests), keyed by its item name (a chest by "chest_" + its name):
// how many, the biggest (inches) and the waters it came out of. The
// journal screen (ui/JournalScreen.h) lists the whole table: what
// you've caught in full, the rest as "???" with where it bites as a
// hint. Saved in the player file as
//   journal=<key> <count> <biggest> <water,water,...>
// Not cleared on death; never in a world (trip worlds get deleted).
namespace journal {

// The key a table entry is logged under
inline std::string keyOf(const fishing::Catch& c) {
    if (c.chest) return "chest_" + fishing::biomeKey(c.name.empty() ? std::string("chest") : c.name);
    if (c.monster()) return "monster_" + c.npc;
    return c.item;
}

struct Entry {
    int64_t count = 0;
    float biggest = 0.0f;               // inches (0: no size, junk and chests)
    std::vector<std::string> waters;    // the kinds of water it came out of
};

struct Journal {
    std::map<std::string, Entry> caught;

    struct Logged { bool first = false, record = false; };

    const Entry* find(const std::string& key) const { auto it = caught.find(key); return it == caught.end() ? nullptr : &it->second; }
    bool has(const fishing::Catch& c) const { return find(keyOf(c)) != nullptr; }

    // A catch landed: size in inches (0 for no size), the water's kind.
    // first: never caught before; record: bigger than the last biggest
    Logged log(const fishing::Catch& c, float size, const std::string& water) {
        Logged r;
        Entry& e = caught[keyOf(c)];
        r.first = e.count == 0;
        r.record = !r.first && size > e.biggest + 0.01f;
        e.count++;
        e.biggest = std::max(e.biggest, size);
        if (!water.empty() && std::find(e.waters.begin(), e.waters.end(), water) == e.waters.end()) e.waters.push_back(water);
        return r;
    }

    // How many of the table's entries are found, of how many (fish only,
    // or everything)
    std::pair<int, int> progress(const fishing::Table& t, bool fishOnly) const {
        int got = 0, all = 0;
        std::set<std::string> seen;            // (a fish can be on the table more than once: a Vertical Slice lake's own entry)
        for (const fishing::Catch& c : t.all) {
            if (fishOnly && (c.junk || c.chest || c.monster())) continue;
            if (!seen.insert(keyOf(c)).second) continue;
            all++;
            if (has(c)) got++;
        }
        return { got, all };
    }

    void write(std::ostream& out) const {
        for (const auto& [key, e] : caught) {
            if (e.count <= 0) continue;
            std::string w;
            for (const std::string& s : e.waters) w += (w.empty() ? "" : ",") + s;
            char buf[64];
            std::snprintf(buf, sizeof(buf), " %lld %.1f ", (long long)e.count, e.biggest);
            out << "journal=" << key << buf << (w.empty() ? "-" : w) << "\n";
        }
    }
    bool read(const std::string& key, const std::string& value) {
        if (key != "journal") return false;
        std::istringstream ls(value);
        std::string k, w; long long n = 0; float big = 0.0f;
        if (!(ls >> k >> n >> big) || n <= 0) return true;
        Entry& e = caught[k];
        e.count += n;
        e.biggest = std::max(e.biggest, big);
        if (ls >> w && w != "-") {
            std::stringstream ws(w);
            std::string one;
            while (std::getline(ws, one, ','))
                if (!one.empty() && std::find(e.waters.begin(), e.waters.end(), one) == e.waters.end()) e.waters.push_back(one);
        }
        return true;
    }
};

} // namespace journal
