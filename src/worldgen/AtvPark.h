#pragma once
// ══════════════════════════════════════════════════════════
// AtvPark — the ATV park: a fenced dirt lot of jumps, berms and bowls
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-04: "the ATV track is effectively supposed to be an in game
// toy. A fun thing for players to meander around doing ... a play area", "a
// uniform lot is best". Laid out in the browser first (tools/atv_park.html,
// the "ATV park planner" artifact), which writes data/registry/atv_park.toml;
// this reads that file and is the same shape maths, line for line:
//
//   the lot      LOT.w x LOT.d voxels, flat at its own height; a fence round
//                it with a gate in the middle of the side at +z (local)
//   a feature    a shape added to the lot (ramps, mounds: the highest wins)
//                or cut into it (the bowl, the pond, the mud: the deepest),
//                then the two summed. Each in its own frame: u along its
//                heading (rot 0 heads +x, 90 heads +z), v to its side
//   kicker       a curved ramp, h·(u/L)², its lip at the angle, L = 2h/tan a;
//                its back 1:1 down
//   tabletop     a kicker, a flat deck, a landing easing down
//   gap          a kicker, nothing, then a landing: a 1:1 face up, an 8
//                voxel flat, a long ramp easing down
//   berm         a banked turn: an arc of bank rising to its outer edge
//   whoops       a row of bumps; bowl: a dish with a rim; hill: a climb, a
//                top, an easing back; pond: water; mud: a shallow mud pit
//   bales        hay bales (props: thatch blocks), stacked beside the handle
// Every shape's sides slope off 1:1 (a run's width, then down). Heights are
// in voxels above the lot; the generator floors them into columns and the
// smooth ground skin rounds them back into slopes.
// GL-free and world-free: worldgen/SliceGenerator.h places it, atv_test
// drives its jumps with the real ATV. (Claude, 2026-12-04)
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace atvpark {

constexpr float PI = 3.14159265358979f;
constexpr float GRAVITY = 46.0f, TOP_SPEED = 140.0f;   // (sim/Atv.h: the planner flies the same numbers)

struct Feature {
    std::string kind;
    float x = 0, z = 0, rot = 0;
    float speed = 50, h = 4, angle = 20, width = 22, deck = 30, land = 40, gap = 100, landH = 10;
    float r = 30, wid = 18, sweep = 90, len = 60, period = 12, depth = 4, rim = 4, top = 16, back = 50;
    int n = 4;
    bool jump() const { return kind == "kicker" || kind == "tabletop" || kind == "gap"; }
};

struct Layout {
    int w = 640, d = 448, gate = 48;
    std::string ground = "dirt", mud = "mud", post = "timber_post", rail = "planks", bale = "thatch";
    std::vector<Feature> features;
};

enum Mat : int { DIRT = 0, OUTSIDE = 1, WATER = 2, MUD = 3 };
struct Sample { float h = 0; int mat = DIRT; };

inline float smooth01(float t) { return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }
inline float radians(float d) { return d * PI / 180.0f; }
inline float kickLen(const Feature& f) { return 2.0f * f.h / std::tan(radians(f.angle)); }
inline float kickH(const Feature& f, float u) { const float L = kickLen(f); return u < 0 || u > L ? 0.0f : f.h * (u / L) * (u / L); }
// a run's sides: full height across its width, sloping off 1:1 beyond it
inline float side(float v, float w, float h) { const float o = std::fabs(v) - w / 2; return o <= 0 ? 1.0f : std::max(0.0f, 1.0f - o / std::max(h, 1.0f)); }

// one feature at a lot point: what it adds (≥ 0), what it cuts (≤ 0), its material
struct Part { bool any = false; float add = 0, cut = 0; int mat = DIRT; bool hasCut = false; };
inline Part feature(const Feature& f, float x, float z) {
    Part P;
    const float c = std::cos(radians(f.rot)), s = std::sin(radians(f.rot)), dx = x - f.x, dz = z - f.z;
    const float u = dx * c + dz * s, v = -dx * s + dz * c;
    auto addOnly = [&](float h) { P.any = true; P.add = h; return P; };
    if (f.kind == "kicker") {
        const float L = kickLen(f); if (u < 0 || u > L + f.h) return P;
        const float h = u <= L ? kickH(f, u) : f.h * (1 - (u - L) / f.h);
        return addOnly(h * side(v, f.width, h));
    }
    if (f.kind == "tabletop") {
        const float L = kickLen(f), e = L + f.deck + f.land; if (u < 0 || u > e) return P;
        const float h = u <= L ? kickH(f, u) : u <= L + f.deck ? f.h : f.h * (1 - smooth01((u - L - f.deck) / f.land));
        return addOnly(h * side(v, f.width, h));
    }
    if (f.kind == "gap") {
        const float L = kickLen(f), s0 = L + f.gap, wall = f.landH, flat = 8.0f;
        if (u < 0 || u > s0 + flat + f.land) return P;
        float h = 0;
        if (u <= L) h = kickH(f, u); else if (u <= L + f.h) h = f.h * (1 - (u - L) / f.h);
        if (u >= s0 - wall) {
            const float g = u < s0 ? f.landH * (u - (s0 - wall)) / wall : u < s0 + flat ? f.landH : f.landH * (1 - smooth01((u - s0 - flat) / f.land));
            h = std::max(h, g);
        }
        return addOnly(h * side(v, f.width, h));
    }
    if (f.kind == "berm") {
        const float d = std::hypot(dx, dz);
        float a = std::atan2(dz, dx) * 180.0f / PI - f.rot; a = std::fmod(std::fmod(a, 360.0f) + 360.0f, 360.0f);
        const float off = a <= f.sweep ? 0.0f : std::min(a - f.sweep, 360.0f - a);   // degrees past either end
        const float end = 1.0f - off / 25.0f; if (end <= 0) return P;
        const float r0 = f.r, r1 = f.r + f.wid;
        const float h = d < r0 ? 0.0f : d <= r1 ? f.h * std::pow((d - r0) / f.wid, 1.5f) : std::max(0.0f, f.h - (d - r1));
        return addOnly(h * std::min(1.0f, end));
    }
    if (f.kind == "whoops") {
        if (u < 0 || u > f.len) return P;
        const float h = f.h * 0.5f * (1 - std::cos(2 * PI * u / f.period));
        return addOnly(h * side(v, f.width, f.h));
    }
    if (f.kind == "bowl") {
        const float d = std::hypot(dx, dz); if (d > f.r + 12) return P;
        P.any = true; P.hasCut = true;
        P.cut = d < f.r ? -f.depth * (1 - (d / f.r) * (d / f.r)) : 0.0f;
        P.add = f.rim * std::max(0.0f, 1 - std::fabs(d - f.r) / 8);
        return P;
    }
    if (f.kind == "hill") {
        const float e = f.len + f.top + f.back; if (u < 0 || u > e) return P;
        const float h = u <= f.len ? f.h * u / f.len : u <= f.len + f.top ? f.h : f.h * (1 - smooth01((u - f.len - f.top) / f.back));
        return addOnly(h * side(v, f.width, h));
    }
    if (f.kind == "pond") {
        const float d = std::hypot(dx, dz); if (d > f.r) return P;
        P.any = true; P.hasCut = true; P.cut = -f.depth * smooth01(1 - d / f.r) - 0.01f; P.mat = WATER;
        return P;
    }
    if (f.kind == "mud") {
        if (u < 0 || u > f.len || std::fabs(v) > f.width / 2) return P;
        const float t = std::min({ u, f.len - u, f.width / 2 - std::fabs(v) });
        P.any = true; P.hasCut = true; P.cut = -f.depth * smooth01(t / 4); P.mat = MUD;
        return P;
    }
    return P;
}

// The lot at a point (lot coordinates: 0..w, 0..d): its height above the lot, its material
inline Sample at(const Layout& L, float x, float z) {
    Sample S;
    if (x < 0 || z < 0 || x > (float)L.w || z > (float)L.d) { S.mat = OUTSIDE; return S; }
    float add = 0, cut = 0;
    for (const Feature& f : L.features) {
        const Part p = feature(f, x, z);
        if (!p.any) continue;
        if (p.add > add) add = p.add;
        if (p.hasCut && p.cut < cut) { cut = p.cut; if (p.mat != DIRT) S.mat = p.mat; }
    }
    S.h = add + cut;
    return S;
}

// The fence and the bales, as voxels: put(x, z, up, what) with (x, z) in lot
// coordinates and 'up' voxels above the ground there (0: the first voxel on it);
// what: 0 a post, 1 a rail, 2 a bale. Posts every 8 voxels (2 wide, 10 tall), two
// rails, the gate open in the middle of the side at z = d
template <class Put>
void props(const Layout& L, Put&& put) {
    auto cell = [&](int x, int z) {
        if (z >= L.d - 2 && std::abs(2 * x + 1 - L.w) < L.gate) return;          // (the gate)
        const bool ns = z < 2 || z >= L.d - 2, ew = x < 2 || x >= L.w - 2;
        if ((ns && x % 8 < 2) || (ew && z % 8 < 2)) { for (int y = 0; y < 10; y++) put(x, z, y, 0); return; }
        if (z == 0 || z == L.d - 1 || x == 0 || x == L.w - 1) { put(x, z, 4, 1); put(x, z, 8, 1); }
    };
    for (int x = 0; x < L.w; x++) for (int z : { 0, 1, L.d - 2, L.d - 1 }) cell(x, z);
    for (int z = 2; z < L.d - 2; z++) for (int x : { 0, 1, L.w - 2, L.w - 1 }) cell(x, z);
    // the bales: 6 x 4 x 4 each, along the heading from 14 past the handle, stacked in a pyramid
    for (const Feature& f : L.features) {
        if (f.kind != "bales") continue;
        const float c = std::cos(radians(f.rot)), s = std::sin(radians(f.rot));
        int n = 0;
        for (int row = 0; n < f.n && row < 4; row++)
            for (int i = 0; i < 4 - row && n < f.n; i++, n++) {
                const float u0 = 14.0f + ((float)i + (float)row / 2.0f) * 6.5f;
                for (float du = -3.0f; du < 3.0f; du += 0.5f)
                    for (float dv = -2.0f; dv < 2.0f; dv += 0.5f) {
                        const int x = (int)std::floor(f.x + c * (u0 + du) - s * dv), z = (int)std::floor(f.z + s * (u0 + du) + c * dv);
                        if (x < 2 || z < 2 || x >= L.w - 2 || z >= L.d - 2) continue;
                        for (int y = 0; y < 4; y++) put(x, z, row * 4 + y, 2);
                    }
            }
    }
}

// The sample layout (tools/atv_park.html "Sample layout", fitted): used when the file is missing
inline Layout sampleLayout() {
    Layout L;
    auto F = [&](const char* k, float x, float z, float rot) { Feature f; f.kind = k; f.x = x; f.z = z; f.rot = rot; L.features.push_back(f); return &L.features.back(); };
    Feature* f;
    f = F("kicker", 56, 432, 270); f->speed = 60; f->h = 6; f->angle = 28; f->width = 24;
    f = F("kicker", 56, 328, 270); f->speed = 60; f->h = 7; f->angle = 28; f->width = 24;
    f = F("kicker", 56, 212, 270); f->speed = 60; f->h = 7; f->angle = 28; f->width = 24;
    f = F("berm", 150, 140, 180); f->r = 40; f->wid = 20; f->h = 11; f->sweep = 90;
    f = F("gap", 150, 58, 0); f->speed = 80; f->h = 12; f->angle = 26; f->gap = 136; f->landH = 11; f->land = 74; f->width = 30;
    f = F("berm", 520, 130, 270); f->r = 40; f->wid = 20; f->h = 11; f->sweep = 90;
    f = F("whoops", 590, 190, 90); f->len = 130; f->width = 26; f->h = 2.5f; f->period = 12;
    f = F("berm", 520, 376, 0); f->r = 40; f->wid = 20; f->h = 11; f->sweep = 90;
    f = F("tabletop", 236, 350, 0); f->speed = 65; f->h = 10; f->angle = 26; f->deck = 75; f->land = 104; f->width = 30;
    f = F("bowl", 250, 230, 0); f->r = 50; f->depth = 13; f->rim = 4;
    f = F("hill", 420, 300, 270); f->len = 64; f->h = 30; f->top = 18; f->back = 56; f->width = 44;
    f = F("pond", 160, 400, 0); f->r = 30; f->depth = 5;
    f = F("mud", 330, 140, 0); f->len = 70; f->width = 34; f->depth = 1.5f;
    f = F("bales", 500, 250, 0); f->n = 6;
    f = F("bales", 236, 425, 0); f->n = 4;
    return L;
}

// data/registry/atv_park.toml (the planner's "Layout for the game"); the sample if it can't be read
inline Layout load(const std::string& path = "data/registry/atv_park.toml") {
    toml::table t;
    try { t = toml::parse_file(path); }
    catch (const std::exception& e) { std::cerr << "ATV park: can't read " << path << " (" << e.what() << "): the sample layout\n"; return sampleLayout(); }
    Layout L;
    if (auto* lot = t["lot"].as_table()) {
        L.w = std::clamp((int)(*lot)["width"].value_or(640.0), 128, 1024);
        L.d = std::clamp((int)(*lot)["depth"].value_or(448.0), 128, 1024);
        L.gate = std::clamp((int)(*lot)["gate"].value_or(48.0), 16, 200);
        L.ground = (*lot)["ground"].value_or(L.ground); L.mud = (*lot)["mud"].value_or(L.mud);
        L.post = (*lot)["post"].value_or(L.post); L.rail = (*lot)["rail"].value_or(L.rail); L.bale = (*lot)["bale"].value_or(L.bale);
    }
    if (auto* arr = t["feature"].as_array())
        for (auto& e : *arr) {
            auto* ft = e.as_table();
            if (!ft) continue;
            Feature f;
            f.kind = (*ft)["kind"].value_or(std::string());
            auto num = [&](const char* k, float& v) { if (auto n = (*ft)[k].value<double>()) v = (float)*n; };
            num("x", f.x); num("z", f.z); num("rot", f.rot); num("speed", f.speed); num("h", f.h); num("angle", f.angle);
            num("width", f.width); num("deck", f.deck); num("land", f.land); num("gap", f.gap); num("landH", f.landH);
            num("r", f.r); num("wid", f.wid); num("sweep", f.sweep); num("len", f.len); num("period", f.period);
            num("depth", f.depth); num("rim", f.rim); num("top", f.top); num("back", f.back);
            if (auto n = (*ft)["n"].value<double>()) f.n = (int)*n;
            if (!f.kind.empty()) L.features.push_back(f);
        }
    if (L.features.empty()) { std::cerr << "ATV park: " << path << " has no features: the sample layout\n"; return sampleLayout(); }
    return L;
}

// The real ATV's takeoffs (tests/atv_test.cpp PARK_CAL=1, 2026-12-04), measured over lip
// heights CAL_H, lip angles CAL_A and approach speeds CAL_P (% of top speed): off a kicker
// or a gap (CAL_K: a drop behind the lip) and off a tabletop (CAL_D: a deck behind it,
// which pushes it on up a little). Each entry (along, up) is the launch that, flown as a
// point from the lip, lands where the real ATV landed: its angle as it left, its speed
// fitted to that distance (the wheels hang below the chassis: it touches down before a
// point would). A small kicker is soaked up by the springs (up < 0: no air); it leaves at
// about four fifths of the lip's angle once the lip is 8 or more high; a run-up never
// quite reaches top speed. The planner (tools/atv_park.html) holds the same tables:
// re-measure both if sim/Atv.h changes (PARK_CAL=1 prints them; tools: see AGENTS.md)
constexpr float CAL_H[7] = { 4, 6, 8, 10, 12, 16, 20 }, CAL_A[3] = { 18, 24, 30 }, CAL_P[4] = { 40, 60, 80, 100 };
constexpr float CAL_K[7][3][4][2] = {
  {{ { 42.1f, -10.0f }, { 65.4f, -10.0f }, { 88.2f, -10.0f }, { 111.0f, -10.0f } },   // h 4
   { { 42.1f, -10.0f }, { 65.4f, -10.0f }, { 88.2f, -10.0f }, { 111.0f, -10.0f } },
   { { 42.1f, -10.0f }, { 65.4f, -10.0f }, { 88.2f, -10.0f }, { 111.0f, -10.0f } }},
  {{ { 40.6f, -10.0f }, { 65.8f, 8.6f }, { 84.7f, 13.8f }, { 91.5f, 15.1f } },   // h 6
   { { 40.6f, -10.0f }, { 59.2f, 9.7f }, { 78.5f, 14.3f }, { 88.8f, 15.9f } },
   { { 36.7f, 3.2f }, { 59.9f, 12.9f }, { 82.4f, 16.6f }, { 94.2f, 18.0f } }},
  {{ { 39.2f, -10.0f }, { 72.2f, 13.7f }, { 97.3f, 23.4f }, { 106.9f, 26.1f } },   // h 8
   { { 39.2f, -10.0f }, { 72.5f, 18.7f }, { 95.1f, 26.9f }, { 105.3f, 28.8f } },
   { { 42.5f, 5.5f }, { 71.7f, 21.9f }, { 95.9f, 28.3f }, { 105.2f, 30.7f } }},
  {{ { 37.7f, -10.0f }, { 69.7f, 10.5f }, { 96.4f, 24.0f }, { 106.9f, 28.1f } },   // h 10
   { { 37.7f, -10.0f }, { 71.8f, 21.9f }, { 97.9f, 34.2f }, { 106.9f, 38.4f } },
   { { 41.8f, 4.2f }, { 73.7f, 28.4f }, { 98.4f, 38.7f }, { 108.1f, 40.4f } }},
  {{ { 36.1f, -10.0f }, { 65.0f, 8.1f }, { 93.8f, 20.1f }, { 104.6f, 24.4f } },   // h 12
   { { 36.1f, -10.0f }, { 69.2f, 18.7f }, { 95.5f, 34.1f }, { 106.9f, 39.2f } },
   { { 36.1f, -10.0f }, { 69.8f, 30.7f }, { 97.7f, 46.0f }, { 107.8f, 47.1f } }},
  {{ { 32.6f, -10.0f }, { 55.9f, 6.3f }, { 86.9f, 20.9f }, { 97.8f, 24.5f } },   // h 16
   { { 32.6f, -10.0f }, { 62.8f, 15.9f }, { 91.5f, 29.9f }, { 102.4f, 35.0f } },
   { { 32.6f, -10.0f }, { 65.2f, 25.9f }, { 92.9f, 44.4f }, { 103.9f, 51.5f } }},
  {{ { 28.8f, -10.0f }, { 57.8f, -10.0f }, { 81.0f, 16.5f }, { 93.7f, 21.5f } },   // h 20
   { { 28.8f, -10.0f }, { 55.4f, 12.3f }, { 86.7f, 29.8f }, { 98.8f, 34.5f } },
   { { 28.8f, -10.0f }, { 59.4f, 22.4f }, { 89.4f, 39.7f }, { 100.7f, 46.2f } }},
};
constexpr float CAL_D[7][3][4][2] = {
  {{ { 42.1f, -10.0f }, { 65.4f, -10.0f }, { 88.2f, -10.0f }, { 111.0f, -10.0f } },   // h 4
   { { 42.1f, -10.0f }, { 65.4f, -10.0f }, { 88.2f, -10.0f }, { 111.0f, -10.0f } },
   { { 42.1f, -10.0f }, { 65.4f, -10.0f }, { 88.2f, -10.0f }, { 111.0f, -10.0f } }},
  {{ { 40.6f, -10.0f }, { 90.6f, 9.4f }, { 104.1f, 17.0f }, { 114.1f, 19.1f } },   // h 6
   { { 40.6f, -10.0f }, { 64.5f, -10.0f }, { 125.3f, 13.0f }, { 122.2f, 17.6f } },
   { { 40.6f, -10.0f }, { 64.5f, -10.0f }, { 122.3f, 15.8f }, { 131.0f, 18.0f } }},
  {{ { 39.2f, -10.0f }, { 92.8f, 12.3f }, { 104.2f, 25.3f }, { 112.8f, 28.9f } },   // h 8
   { { 39.2f, -10.0f }, { 80.6f, 21.7f }, { 100.1f, 31.9f }, { 109.9f, 34.9f } },
   { { 39.2f, -10.0f }, { 75.3f, 25.7f }, { 99.2f, 33.6f }, { 109.3f, 34.8f } }},
  {{ { 37.7f, -10.0f }, { 62.6f, -10.0f }, { 105.4f, 21.6f }, { 113.6f, 26.6f } },   // h 10
   { { 37.7f, -10.0f }, { 76.9f, 22.0f }, { 100.8f, 36.6f }, { 109.7f, 41.1f } },
   { { 37.7f, -10.0f }, { 75.4f, 30.8f }, { 99.9f, 42.6f }, { 109.8f, 43.7f } }},
  {{ { 36.1f, -10.0f }, { 61.7f, -10.0f }, { 104.9f, 18.3f }, { 113.8f, 23.1f } },   // h 12
   { { 36.1f, -10.0f }, { 77.0f, 18.0f }, { 98.0f, 34.2f }, { 108.7f, 40.1f } },
   { { 36.1f, -10.0f }, { 71.4f, 30.3f }, { 98.8f, 48.2f }, { 108.8f, 49.3f } }},
  {{ { 32.6f, -10.0f }, { 59.8f, -10.0f }, { 95.6f, 20.6f }, { 104.1f, 24.9f } },   // h 16
   { { 32.6f, -10.0f }, { 74.5f, 14.8f }, { 94.9f, 30.1f }, { 105.2f, 35.5f } },
   { { 32.6f, -10.0f }, { 66.6f, 28.4f }, { 93.9f, 47.0f }, { 104.4f, 54.0f } }},
  {{ { 28.8f, -10.0f }, { 57.8f, -10.0f }, { 96.6f, 15.1f }, { 102.8f, 20.7f } },   // h 20
   { { 28.8f, -10.0f }, { 86.6f, 8.5f }, { 89.6f, 29.6f }, { 101.0f, 35.0f } },
   { { 28.8f, -10.0f }, { 61.3f, 25.6f }, { 90.6f, 42.0f }, { 101.6f, 48.1f } }},
};
inline void calIndex(const float* arr, int n, float x, int& i, float& t) {
    i = 0; while (i < n - 2 && x > arr[i + 1]) i++;
    t = std::clamp((x - arr[i]) / (arr[i + 1] - arr[i]), 0.0f, 1.0f);
}
inline void takeoff(bool deck, float h, float angle, float pct, float& along, float& up) {
    const auto& V = deck ? CAL_D : CAL_K;
    int hi, ai, pi; float ht, at, pt;
    calIndex(CAL_H, 7, h, hi, ht); calIndex(CAL_A, 3, angle, ai, at); calIndex(CAL_P, 4, pct, pi, pt);
    along = up = 0;
    for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) for (int c = 0; c < 2; c++) {
        const float w = (a ? ht : 1 - ht) * (b ? at : 1 - at) * (c ? pt : 1 - pt);
        along += w * V[hi + a][ai + b][pi + c][0]; up += w * V[hi + a][ai + b][pi + c][1];
    }
}

// The planner's flight (tools/atv_park.html jump()): off the lip with the real ATV's
// takeoff, falling at its gravity until it meets the lot. Returns the distance from
// the lip (voxels) and the speed into the ground there; stall: no air (rolls over)
struct Flight { bool stall = false; float dist = 0, air = 0, impact = 0; };
inline Flight fly(const Layout& L, const Feature& f, float vIn) {
    Flight F;
    const float Lk = kickLen(f), lip = f.h, c = std::cos(radians(f.rot)), s = std::sin(radians(f.rot));
    float vu = 0, vy = 0;
    takeoff(f.kind == "tabletop", f.h, f.angle, vIn / TOP_SPEED * 100.0f, vu, vy);
    if (vy < 3.0f) { F.stall = true; return F; }
    float u = Lk, y = lip + 0.01f, t = 0;
    const float dt = 1.0f / 240.0f;
    while (t < 8) {
        u += vu * dt; y += vy * dt; vy -= GRAVITY * dt; t += dt;
        const float x = f.x + c * u, z = f.z + s * u, g = at(L, x, z).h;
        if (u > Lk + 2 && y <= g) {
            const float slope = at(L, x + c, z + s).h - g, nl = std::hypot(slope, 1.0f);
            F.dist = u - Lk; F.air = t; F.impact = std::fabs(vu * -slope + vy) / nl;
            return F;
        }
    }
    F.dist = u - Lk; F.air = t;
    return F;
}

} // namespace atvpark
