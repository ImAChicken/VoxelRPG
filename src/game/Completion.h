#pragma once
// Tab completion for the console (ui/ConsoleScreen.h). What a command takes is read from its usage line
// (game/Commands.h), so a new command completes with no extra work:
//   give <item> [count] [player|dev]      <item>: any item name; then a count; then "player" or "dev"
//   blueprint [list | place <name> …]     the words a choice starts with ("list", "place") are offered
//   fill <x y z> <x y z> <block>          x, y and z are one word each
//   time [day|noon|0-24|length <min>]     a range (0-24) is a number to type, not a word to offer
// A <name> gets the names of whatever has a list of that name (CommandRegistry::argList: item, block, spell, type,
// table …); <1|2>, <x|z>, <spectator|dev|survival>: the words are offered, except a list's name (<table|none>) and
// the few that stand for a value (<slot|all>: "slot"; detail::valueWord). No GL, no game: tests/completion_test.cpp checks it.
#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace completion {

using List  = std::function<std::vector<std::string>()>;
using Lists = std::map<std::string, List>;   // "item" -> every item's name

// What Tab can put in the word being typed
struct Result {
    size_t                   start = 0;     // where the word being typed begins in the line
    std::string              word;          // what's typed of it so far
    std::vector<std::string> options;       // what it can be (sorted, no repeats), matching 'word'
    std::string              usage;         // the command's usage line ("" while typing the command)
};

inline std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
inline bool startsWith(const std::string& s, const std::string& pre) {
    return s.size() >= pre.size() && lower(s.substr(0, pre.size())) == lower(pre);
}
// Words the options all start with (the part Tab can fill in at once)
inline std::string commonPrefix(const std::vector<std::string>& v) {
    if (v.empty()) return "";
    std::string p = v[0];
    for (const std::string& s : v) {
        size_t i = 0;
        while (i < p.size() && i < s.size() && std::tolower((unsigned char)p[i]) == std::tolower((unsigned char)s[i])) i++;
        p.resize(i);
    }
    return p;
}

// ── A usage line, read into slots and choices ─────────────
struct Slot {
    std::vector<std::string> words;   // exact words it can be ("player", "dev")
    std::vector<std::string> lists;   // lists it can come from ("item")
    bool any = false;                 // anything typed fits (a number, a name …)
};
struct Node;
using Seq = std::vector<Node>;
struct Node {
    bool             isSlot = true;
    Slot             slot;
    std::vector<Seq> alts;            // a choice: one of these
    bool             optional = false;
    bool             plain = false;   // a plain word of the usage line (not <…>), or a range
    bool             repeats = false; // <item>... : as many as you like
};

namespace detail {
inline bool isRange(const std::string& w) {   // 0-24, 4-256 (not "1": that's a word to offer)
    size_t dash = w.find('-');
    if (dash == std::string::npos || dash == 0 || dash + 1 == w.size()) return false;
    for (char c : w) if (!std::isdigit((unsigned char)c) && c != '-') return false;
    return true;
}
// In <a|b>: words that stand for a value to type, not a word to offer
inline bool valueWord(const std::string& w) {
    for (const char* v : { "kind", "slot", "name", "n", "count", "value" }) if (w == v) return true;
    return false;
}
inline Slot placeholder(const std::string& name, const Lists& lists) {
    Slot s;
    if (lists.count(name)) s.lists.push_back(name);
    s.any = true;
    return s;
}
inline Slot literal(const std::string& w) { Slot s; s.words.push_back(w); return s; }

// <...>: "item", "x y z", "1|2", "kind|item"
inline void angle(const std::string& in, const Lists& lists, Seq& out) {
    if (in.find('|') != std::string::npos) {
        Slot s;
        std::stringstream ss(in);
        std::string part;
        while (std::getline(ss, part, '|')) {
            if (part.empty()) continue;
            if (lists.count(part)) s.lists.push_back(part);
            else if (isRange(part) || valueWord(part)) s.any = true;
            else s.words.push_back(part);
        }
        Node n; n.slot = s; out.push_back(n);
        return;
    }
    std::istringstream ws(in);
    std::vector<std::string> words;
    for (std::string w; ws >> w;) words.push_back(w);
    bool letters = !words.empty();
    for (auto& w : words) if (w.size() != 1) letters = false;
    if (letters) { for (auto& w : words) { Node n; n.slot = placeholder(w, lists); out.push_back(n); } }
    else if (!words.empty()) { Node n; n.slot = placeholder(words[0], lists); out.push_back(n); }
}

struct Parser {
    const std::string& s;
    const Lists&       lists;
    size_t             i = 0;

    // Choices up to 'end' (']', or '\0': the end of the line)
    std::vector<Seq> alts(char end) {
        std::vector<Seq> out(1);
        while (i < s.size() && s[i] != end) {
            char c = s[i];
            if (std::isspace((unsigned char)c)) { i++; continue; }
            if (c == '|') { i++; out.emplace_back(); continue; }
            if (c == '<') {
                size_t e = s.find('>', i);
                if (e == std::string::npos) e = s.size();
                angle(s.substr(i + 1, e - i - 1), lists, out.back());
                i = e + 1; continue;
            }
            if (c == '[') {
                i++;
                Node n; n.isSlot = false; n.optional = true; n.alts = alts(']');
                if (i < s.size()) i++;   // ']'
                // [radius 4-256], [x y z], [low high seconds]: one choice of plain words describes values
                if (n.alts.size() == 1 && describes(n.alts[0])) n.alts[0] = values(n.alts[0]);
                out.back().push_back(n);
                continue;
            }
            size_t e = i;
            while (e < s.size() && !std::isspace((unsigned char)s[e]) && s[e] != '|' && s[e] != '[' && s[e] != ']' && s[e] != '<' && s[e] != end) e++;
            std::string w = s.substr(i, e - i);
            i = e;
            if (w == "..." && !out.back().empty()) { out.back().back().repeats = true; continue; }
            Node n; n.plain = true; n.slot = isRange(w) ? Slot{ {}, {}, true } : literal(w);
            out.back().push_back(n);
        }
        return out;
    }
    // A choice made only of plain words
    static bool describes(const Seq& q) {
        for (const Node& n : q) if (!n.plain) return false;
        return !q.empty();
    }
    // …read as values: one per word, a range belongs to the word before it
    Seq values(const Seq& q) const {
        Seq out;
        for (const Node& n : q) {
            if (n.slot.words.empty()) continue;   // a range
            Node v; v.slot = placeholder(n.slot.words[0], lists); out.push_back(v);
        }
        return out;
    }
};
} // namespace detail

// "give <item> [count] [player|dev]" -> after the command's name: its choices (more than one for "a | b" lines)
inline std::vector<Seq> parse(const std::string& name, const std::string& usage, const Lists& lists) {
    detail::Parser p{ usage, lists };
    std::vector<Seq> alts = p.alts('\0');
    for (Seq& q : alts)   // "wear <item> | wear off <slot|all>": the name again starts a choice
        if (!q.empty() && q[0].isSlot && q[0].slot.words.size() == 1 && lower(q[0].slot.words[0]) == lower(name))
            q.erase(q.begin());
    return alts;
}

// ── Walking the typed words through the choices ─────────
namespace detail {
struct Walk {
    const std::vector<std::string>& typed;   // the words already finished
    std::vector<const Slot*>        next;    // slots the word being typed could fill
    std::set<size_t> seq(const Seq& q, std::set<size_t> at) {
        for (const Node& n : q) { at = node(n, at); if (at.empty()) break; }
        return at;
    }
    std::set<size_t> node(const Node& n, const std::set<size_t>& at) {
        std::set<size_t> out;
        if (n.isSlot) {
            for (size_t p : at) {
                if (p == typed.size()) { next.push_back(&n.slot); continue; }
                if (!fits(n.slot, typed[p])) continue;
                out.insert(p + 1);
                if (n.repeats) for (const size_t q : node(n, { p + 1 })) out.insert(q);
            }
            return out;
        }
        if (n.optional) out = at;
        for (const Seq& q : n.alts) for (size_t p : seq(q, at)) out.insert(p);
        return out;
    }
    static bool fits(const Slot& s, const std::string& w) {
        if (s.any || !s.lists.empty()) return true;
        for (auto& x : s.words) if (lower(x) == lower(w)) return true;
        return false;
    }
};
} // namespace detail

// What can come at the word being typed. 'usageOf' gives a command's usage line (nullptr: no such command).
inline Result complete(const std::string& line,
                       const std::vector<std::string>& commands,
                       const std::function<const std::string*(const std::string&)>& usageOf,
                       const Lists& lists) {
    Result r;
    size_t sp = line.find_last_of(' ');
    r.start = sp == std::string::npos ? 0 : sp + 1;
    r.word  = line.substr(r.start);
    std::istringstream in(line.substr(0, r.start));
    std::vector<std::string> before;
    for (std::string w; in >> w;) before.push_back(w);

    std::set<std::string> found;
    if (before.empty()) {   // the command itself ("/" is optional)
        std::string w = r.word;
        if (!w.empty() && w[0] == '/') { w.erase(0, 1); r.start++; r.word = w; }
        for (auto& c : commands) if (startsWith(c, w)) found.insert(c);
    } else {
        std::string name = lower(before[0]);
        if (!name.empty() && name[0] == '/') name.erase(0, 1);
        const std::string* usage = usageOf(name);
        if (!usage) return r;
        r.usage = *usage;
        std::vector<std::string> typed(before.begin() + 1, before.end());
        detail::Walk walk{ typed, {} };
        Node top; top.isSlot = false; top.alts = parse(name, *usage, lists);
        walk.node(top, { 0 });
        for (const Slot* s : walk.next) {
            for (auto& w : s->words) if (startsWith(w, r.word)) found.insert(w);
            for (auto& l : s->lists) {
                auto it = lists.find(l);
                if (it == lists.end()) continue;
                for (auto& w : it->second()) if (startsWith(w, r.word)) found.insert(w);
            }
        }
    }
    r.options.assign(found.begin(), found.end());
    return r;
}

} // namespace completion
