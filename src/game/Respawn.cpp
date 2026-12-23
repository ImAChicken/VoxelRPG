// game/Respawn.h: where a dead player can come back, and how it's written down.
#include "Respawn.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ostream>
#include <sstream>

namespace respawn {

namespace {
// "x y z world name…" (the world's name can have spaces: it's the rest of the line)
void writeSpot(std::ostream& out, const char* key, const Spot& s) {
    if (!s.set()) return;
    char b[96];
    std::snprintf(b, sizeof(b), "%.2f %.2f %.2f ", s.pos.x, s.pos.y, s.pos.z);
    out << key << "=" << b << s.world << "\n";
    if (!s.what.empty()) out << key << "_what=" << s.what << "\n";
}
bool readSpot(const std::string& value, Spot& s) {
    std::istringstream in(value);
    glm::vec3 p;
    if (!(in >> p.x >> p.y >> p.z)) return false;
    std::string w;
    std::getline(in, w);
    size_t a = w.find_first_not_of(' ');
    if (a == std::string::npos) return false;
    s.pos = p;
    s.world = w.substr(a);
    return true;
}
} // namespace

void Points::write(std::ostream& out) const {
    writeSpot(out, "respawn_bonfire", bonfire);
    writeSpot(out, "respawn_bed", bed);
    writeSpot(out, "respawn_portal", portal);
    for (const Spot& f : fires) { Spot q = f; q.what.clear(); writeSpot(out, "respawn_fire", q); }      // (a line each)
}

void Points::restedAt(const Spot& fire) {
    if (!fire.set()) return;
    bonfire = fire;
    fires.erase(std::remove_if(fires.begin(), fires.end(), [&](const Spot& f) { return f.world == fire.world; }), fires.end());
    fires.push_back(fire);
    if (fires.size() > FIRES) fires.erase(fires.begin());
}

bool Points::read(const std::string& key, const std::string& value) {
    if (key == "respawn_fire") {
        Spot f;
        if (readSpot(value, f)) { fires.erase(std::remove_if(fires.begin(), fires.end(), [&](const Spot& o) { return o.world == f.world; }), fires.end()); fires.push_back(f); }
        return true;
    }
    if (key == "respawn_bonfire") { readSpot(value, bonfire); return true; }
    if (key == "respawn_portal") { readSpot(value, portal); return true; }
    if (key == "respawn_bed") { readSpot(value, bed); return true; }
    if (key == "respawn_bed_what") { bed.what = value; return true; }
    if (key == "respawn_bonfire_what") { bonfire.what = value; return true; }
    if (key == "respawn_portal_what") { portal.what = value; return true; }
    return false;
}

std::vector<Option> options(const Points& p, const std::string& here, const Spot& fallback,
                            const std::function<bool(const std::string&)>& alive,
                            const std::function<std::string(const std::string&)>& label) {
    std::vector<Option> out;
    auto where = [&](const Spot& s) {
        const std::string l = s.world == here ? std::string() : label(s.world);
        return l.empty() ? std::string() : " (" + l + ")";
    };
    // the portal: always there (the world's own spawn when there's no portal to go to)
    Option po;
    po.where = Where::Portal;
    if (p.portal.set() && alive(p.portal.world)) {
        po.spot = p.portal;
        po.label = "Respawn at the portal" + where(p.portal);
    } else {
        po.spot = fallback;
        po.label = (fallback.what.empty() ? std::string("Respawn at the world's spawn") : "Respawn at the " + fallback.what) + where(fallback);
    }
    out.push_back(po);
    // the bonfire, the bed: if you've rested at one and its world is still there
    auto rested = [&](Where w, const Spot& s, const char* plain) {
        if (!s.set() || !alive(s.world)) return;
        Option o;
        o.where = w;
        o.spot = s;
        std::string what = s.what.empty() ? std::string(plain) : s.what;
        for (char& c : what) c = (char)std::tolower((unsigned char)c);
        o.label = "Respawn at the " + what + where(s);
        out.push_back(o);
    };
    rested(Where::Bonfire, p.bonfire, "bonfire");
    rested(Where::Bed, p.bed, "bed");
    return out;
}

std::string reviveLine(float deadFor) {
    const float left = REVIVE_WINDOW - deadFor;
    if (left <= 0.0f) return "Too late to be revived. Pick where to come back.";
    return "A heal can still bring you back: " + std::to_string((int)std::ceil(left)) + " s";
}

std::string writeOptions(const std::vector<Option>& o, float deadFor) {
    std::string t;
    for (const Option& x : o) t += std::string("option ") + key(x.where) + " " + x.label + "\n";
    char b[48];
    std::snprintf(b, sizeof(b), "dead %.2f\n", deadFor);
    return t + b;
}

Remote readOptions(const std::string& text) {
    Remote r;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        std::istringstream ls(line);
        std::string w;
        ls >> w;
        if (w == "dead") ls >> r.deadFor;
        else if (w == "option") {
            std::string k, label;
            ls >> k;
            std::getline(ls, label);
            size_t a = label.find_first_not_of(' ');
            label = a == std::string::npos ? std::string() : label.substr(a);
            if (k == "bonfire" || k == "portal" || k == "bed")
                r.options.push_back({ k == "bonfire" ? Where::Bonfire : k == "bed" ? Where::Bed : Where::Portal, label });
        }
    }
    return r;
}

} // namespace respawn
