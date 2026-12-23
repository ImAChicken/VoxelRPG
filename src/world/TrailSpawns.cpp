// TrailSpawns.h's functions: naming the trails, reading and writing trail_spawns.toml
#include "TrailSpawns.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

namespace trails {

glm::vec2 Trail::at(float share, glm::vec2* way) const {
    if (pts.empty()) return glm::vec2(0.0f);
    const float d = std::clamp(share, 0.0f, 1.0f) * length;
    size_t i = 1;
    while (i + 1 < pts.size() && dist[i] < d) i++;
    if (i >= pts.size()) return pts.back();
    const float l = std::max(dist[i] - dist[i - 1], 1e-3f);
    if (way) {                                      // (over a few points: the road, not its wiggle)
        const size_t a = i >= 3 ? i - 3 : 0, b = std::min(i + 2, pts.size() - 1);
        const glm::vec2 w = pts[b] - pts[a];
        *way = glm::length(w) > 1e-3f ? glm::normalize(w) : glm::vec2(0.0f, 1.0f);
    }
    return glm::mix(pts[i - 1], pts[i], std::clamp((d - dist[i - 1]) / l, 0.0f, 1.0f));
}

float Trail::nearest(glm::vec2 p, float& share, float& side) const {
    float best = 1e18f;
    for (size_t i = 1; i < pts.size(); i++) {
        const glm::vec2 a = pts[i - 1], ab = pts[i] - a;
        const float u = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        const glm::vec2 off = p - (a + ab * u);
        const float d = glm::length(off);
        if (d >= best) continue;
        best = d;
        share = (dist[i - 1] + u * (dist[i] - dist[i - 1])) / std::max(length, 1e-3f);
    }
    glm::vec2 way(0.0f, 1.0f);
    const glm::vec2 on = at(share, &way);
    side = glm::dot(p - on, glm::vec2(-way.y, way.x));
    return best;
}

std::vector<Trail> of(const slice::Chart& c) {
    auto lake = [&](int i) { return i >= 0 && i < (int)c.lakes.size() ? c.lakes[(size_t)i].key : std::string("start"); };
    auto far = [&](int i) { return i >= 0 && i < (int)c.lakes.size() ? c.lakes[(size_t)i].roadDist : -1.0f; };
    std::vector<Trail> out;
    std::map<std::string, int> used;
    for (const slice::Road& r : c.roads) {
        if (r.pts.size() < 2) continue;
        Trail t;
        int a = r.a, b = r.b;
        const bool turn = !r.ring && !r.spur && far(b) < far(a);      // (from the end nearer the start)
        if (turn) std::swap(a, b);
        t.id = r.spur ? "spur" : r.ring ? lake(a) + "-ring" : lake(a) + "-" + lake(b);
        if (int n = ++used[t.id]; n > 1) t.id += "-" + std::to_string(n);
        for (const glm::vec2& p : r.pts) t.pts.push_back(slice::Chart::world(p));
        if (turn) std::reverse(t.pts.begin(), t.pts.end());
        t.dist.push_back(0.0f);
        for (size_t i = 1; i < t.pts.size(); i++) t.dist.push_back(t.dist.back() + glm::length(t.pts[i] - t.pts[i - 1]));
        t.length = t.dist.back();
        out.push_back(std::move(t));
    }
    return out;
}

bool Table::load(const std::string& path) {
    std::vector<Spawn> made;
    try {
        toml::table doc = toml::parse_file(path);
        if (auto* arr = doc["spawn"].as_array())
            for (auto& e : *arr) {
                auto* t = e.as_table();
                if (!t) continue;
                Spawn s;
                if (auto* w = (*t)["worlds"].as_array()) for (auto& x : *w) if (auto v = x.value<std::string>()) s.worlds.push_back(*v);
                s.trail = (*t)["trail"].value_or(std::string("*"));
                s.at = std::clamp((float)(*t)["at"].value_or(0.5), 0.0f, 1.0f);
                s.night = (*t)["when"].value_or(std::string()) == "night";
                s.side = (float)(*t)["side"].value_or(0.0);
                s.spread = std::clamp((float)(*t)["spread"].value_or((double)s.spread), 3.0f, 40.0f);
                s.respawn = std::max(0.0f, (float)(*t)["respawn"].value_or((double)s.respawn));
                if (auto* n = (*t)["npcs"].as_table())
                    for (auto& [k, v] : *n) if (int c = std::clamp((int)v.value_or((int64_t)1), 0, 30)) s.npcs.push_back({ std::string(k.str()), c });
                s.line = (int)t->source().begin.line;
                made.push_back(std::move(s));
            }
    } catch (const toml::parse_error& e) {
        std::cerr << path << ": " << e.description() << " (line " << e.source().begin.line << ")\n";
        return false;                               // (what was there stays)
    }
    // where each is in the file: its [[spawn]] line to the last of its own lines
    std::ifstream f(path);
    std::vector<std::string> text;
    for (std::string l; std::getline(f, l);) text.push_back(l);
    size_t k = 0;
    auto starts = [](const std::string& l, const char* w) { const size_t a = l.find_first_not_of(" \t"); return a != std::string::npos && l.compare(a, std::string(w).size(), w) == 0; };
    for (size_t i = 0; i < text.size() && k < made.size(); i++) {
        if (!starts(text[i], "[[spawn]]")) continue;
        size_t j = i + 1;
        while (j < text.size() && text[j].find('=') != std::string::npos && !starts(text[j], "#") && !starts(text[j], "[")) j++;
        made[k].line = (int)i; made[k].lines = (int)(j - i); k++;
    }
    spawns = std::move(made);
    loaded = true; revision++;
    std::cout << "Trail spawns: " << spawns.size() << " from " << path << "\n";
    return true;
}

static bool writeBack(const std::vector<std::string>& text, const std::string& path) {
    std::ofstream f(path, std::ios::trunc);
    for (const std::string& l : text) f << l << "\n";
    return (bool)f.flush();
}
static std::vector<std::string> readText(const std::string& path) {
    std::ifstream f(path);
    std::vector<std::string> text;
    for (std::string l; std::getline(f, l);) { if (!l.empty() && l.back() == '\r') l.pop_back(); text.push_back(l); }
    return text;
}

bool Table::add(const Spawn& s, const std::string& path) {
    std::vector<std::string> text = readText(path);
    while (!text.empty() && text.back().empty()) text.pop_back();
    char b[96];
    text.push_back("");
    text.push_back("[[spawn]]");
    if (!s.worlds.empty()) {
        std::string w;
        for (const std::string& x : s.worlds) w += (w.empty() ? "\"" : ", \"") + x + "\"";
        text.push_back("worlds = [" + w + "]");
    }
    text.push_back("trail = \"" + s.trail + "\"");
    std::snprintf(b, sizeof b, "at = %.3f", s.at); text.push_back(b);
    if (std::fabs(s.side) >= 0.5f) { std::snprintf(b, sizeof b, "side = %.0f", s.side); text.push_back(b); }
    std::string n;
    for (auto& [id, c] : s.npcs) n += (n.empty() ? " " : ", ") + id + " = " + std::to_string(c);
    text.push_back("npcs = {" + n + " }");
    return writeBack(text, path) && load(path);
}

bool Table::remove(size_t i, const std::string& path) {
    if (i >= spawns.size() || spawns[i].lines <= 0) return false;
    std::vector<std::string> text = readText(path);
    size_t a = (size_t)spawns[i].line, b = a + (size_t)spawns[i].lines;
    if (b > text.size() || text[a].find("[[spawn]]") == std::string::npos) return false;   // (the file was changed since: reload first)
    if (b < text.size() && text[b].empty()) b++;
    text.erase(text.begin() + (std::ptrdiff_t)a, text.begin() + (std::ptrdiff_t)b);
    return writeBack(text, path) && load(path);
}

// How closely a spawn's `trail` names this trail: most for its very name, then a pattern ("start-*", "*-ring") by how
// much of the name it spells out, 1 for any ("*"), 0 not it
static int names(const std::string& want, const std::string& id) {
    if (want == id) return 1000;
    if (want == "*") return 1;
    const size_t star = want.find('*');
    if (star == std::string::npos) return 0;
    const std::string a = want.substr(0, star), b = want.substr(star + 1);
    return id.size() >= a.size() + b.size() && id.compare(0, a.size(), a) == 0 && id.compare(id.size() - b.size(), b.size(), b) == 0 ? 1 + (int)(a.size() + b.size()) : 0;
}

std::vector<Placed> resolve(const Table& t, const std::vector<Trail>& list, const std::string& world) {
    // (Slice 3 has a list of its own; without one it'd go by Slice 2's, as its Glimmer twin does)
    bool ownList = false;
    for (const Spawn& s : t.spawns) for (const std::string& w : s.worlds) ownList = ownList || w == world;
    auto here = [&](const Spawn& s) {
        if (s.worlds.empty()) return true;
        for (const std::string& w : s.worlds) if (w == world || (!ownList && w == "slice2" && (world == "slice2_glimmer" || world == "slice3"))) return true;
        return false;
    };
    // each trail goes by the ones that name it most closely, a world's own before those for any
    auto fits = [&](const Spawn& s, const Trail& tr) { const int k = here(s) ? names(s.trail, tr.id) : 0; return k ? k * 2 + (s.worlds.empty() ? 0 : 1) : 0; };
    std::vector<Placed> out;
    std::map<std::string, int> used;
    for (const Trail& tr : list) {
        int best = 0;
        for (const Spawn& s : t.spawns) best = std::max(best, fits(s, tr));
        for (const Spawn& s : t.spawns) {
            if (!best || s.npcs.empty() || fits(s, tr) != best) continue;
            Placed p;
            p.spawn = &s;
            p.key = tr.id + "@" + std::to_string((int)std::lround(s.at * 1000.0f));
            if (int n = ++used[p.key]; n > 1) p.key += "." + std::to_string(n);
            p.pos = tr.at(s.at, &p.way);
            p.pos += glm::vec2(-p.way.y, p.way.x) * s.side;
            std::ostringstream o;
            o << (int)std::lround(p.pos.x) << ' ' << (int)std::lround(p.pos.y) << ' ' << s.spread;
            for (auto& [id, c] : s.npcs) o << ' ' << id << ' ' << c;
            if (s.night) o << " night";
            uint32_t h = 2166136261u;
            for (char ch : o.str()) h = (h ^ (uint8_t)ch) * 16777619u;
            p.made = h;
            out.push_back(p);
        }
    }
    return out;
}

} // namespace trails
