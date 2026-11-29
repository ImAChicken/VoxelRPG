#pragma once
// ══════════════════════════════════════════════════════════
// HomeGen — villager homes generated as build plans
// ══════════════════════════════════════════════════════════
// (Claude, 2026-11-27; Eddie: "We may want new villager homes built
// from our new build tool first", "go ahead with the game version".
// Worked out first in the browser: the Home Plan Lab.)
//
// A home is laid out on the hammer's 3 ft grid (one square: 9 voxels,
// plan::GRID), the street at +y (+z in the world, before it's turned):
//   footprint   a rectangle, an L or a T (a wing on the back), or for
//               the smith a workshop wing on one side; sizes from the
//               household and the lot
//   rooms       the household's list, each a share of the floor; a
//               wing takes one room. Sometimes a 1-square hall runs
//               front to back; a townhouse has a 2-square hall with
//               the stair, the landing over it upstairs
//   split       like a treemap: two groups of about equal area, the
//               part cut across its longer side in that ratio, down
//               to one room each; no room under 2 squares across; the
//               main room's group kept to the street
//   doors       the front door into the hall or main room; every other
//               room a door to a room it may open from (a bedroom never
//               through a bedroom, unless there's no other way: that
//               costs), on a shared wall at least 2 squares
//               long (a door is 9 voxels wide), in its middle. A room
//               with no way in rules the layout out
//   windows     on outside walls by room type, never beside a door,
//               spread apart; mirrored about the front door if asked
//   furniture   a bed in each bedroom (3 squares long: a bed is 18
//               voxels), head to a wall, clear of doors, far from the
//               door; a hearth in the kitchen, a forge in the workshop
//               (2 × 2 squares, against an outside wall)
//   scoring     room areas off target, long thin rooms, doors, rooms
//               with no window, a kitchen away from the main room,
//               bedrooms with no bed: many candidates, the lowest wins
// toPlan() makes the plan: a foundation per part, a wall for every
// straight run of room edges (each level), doors and windows as the
// walls' openings, the upper floor's deck, the stair, and a gable over
// each part; a wing's roof runs on into the main roof up to its ridge,
// and where two roofs overlap the higher one shows (BuildPlan.h's
// roofs), so they meet in valleys. furnish() (world/PlanManager.h's
// caller) sets the beds, hearth and forge as structures.
// Headless (tests/home_test.cpp). The console's `home` builds one.
#include "BuildPlan.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace homegen {

enum class Kind : uint8_t { Single, Family, Smith, Town, Bakery, COUNT };   // (Bakery: the smith's layout, an oven in the workshop: world/VillageEconomy.h)
inline const char* kindName(Kind k) { static const char* N[] = { "single", "family", "smith", "town", "bakery" }; return N[(int)k < (int)Kind::COUNT ? (int)k : 0]; }
inline bool kindFrom(const std::string& s, Kind& k) {
    for (int i = 0; i < (int)Kind::COUNT; i++) if (s == kindName((Kind)i)) { k = (Kind)i; return true; }
    if (s == "townhouse") { k = Kind::Town; return true; }
    return false;
}

enum class Room : uint8_t { Main, Kitchen, Bed, Hall, Landing, Workshop, Storage, COUNT };
struct RoomInfo { const char* name; int winLo, winHi; bool light; uint8_t via; };   // via: bits of the rooms it may open from
constexpr uint8_t B(Room r) { return (uint8_t)(1u << (int)r); }
inline const RoomInfo& info(Room r) {
    static const RoomInfo I[] = {
        { "main room", 2, 3, true,  B(Room::Hall) },
        { "kitchen",   1, 2, true,  (uint8_t)(B(Room::Main) | B(Room::Hall)) },
        { "bedroom",   1, 2, true,  (uint8_t)(B(Room::Main) | B(Room::Hall) | B(Room::Landing)) },
        { "hall",      0, 1, false, 0 },
        { "landing",   0, 1, false, 0 },
        { "workshop",  2, 2, true,  (uint8_t)(B(Room::Main) | B(Room::Kitchen)) },
        { "store",     0, 0, false, (uint8_t)(B(Room::Kitchen) | B(Room::Hall) | B(Room::Main) | B(Room::Landing)) },
    };
    return I[(int)r];
}

static const int DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };    // N E S W (S: the street)

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};
struct RoomBox : Rect { Room type = Room::Main; float share = 0.0f; int id = 0; int windows = 0; bool bed = false; };
struct Edge { int x = 0, y = 0, d = 0; };             // side d of square (x, y)
struct Door { std::vector<Edge> run; int a = 0, b = -1; bool front = false, wide = false; };   // b -1: outside
struct Window { Edge e; int room = 0; };
struct Furn { std::string kind; Rect cells; int face = 0; };   // face: the wall it's against (a bed: its head)
struct Floor {
    std::vector<RoomBox> rooms;
    std::vector<int> cell;                              // W * H: a room, -1 none
    std::vector<Door> doors;
    std::vector<Window> windows;
    std::vector<Furn> furn;
};
struct Part : Rect { bool wing = false; };
struct Score { float area = 0, shape = 0, doors = 0, light = 0, kitchen = 0, beds = 0, through = 0, total = 0; };
struct Home {
    Kind kind = Kind::Single;
    int W = 0, H = 0;
    std::vector<Part> parts;
    std::vector<uint8_t> inFp;
    std::vector<Floor> floors;
    bool hasStair = false;
    Rect stair;                                         // 1 square wide
    int stairUp = 2;                                    // the way it climbs (N E S W)
    Score score;
    int n = 0;                                          // which candidate
    int front = 2;                                      // the street side (after turning)
    int through = 0;                                    // bedrooms reached only through a kitchen or another bedroom
    bool fp(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H && inFp[(size_t)(y * W + x)]; }
};
struct Options {
    Kind kind = Kind::Family;
    int lot = 1;                                        // 0 small, 1 medium, 2 large
    uint32_t seed = 1;
    int tries = 40;
    bool wings = true, hall = true, sym = false;
};

// mulberry32, as in the lab
struct Rng {
    uint32_t a;
    explicit Rng(uint32_t s) : a(s) {}
    float operator()() {
        a += 0x6D2B79F5u;
        uint32_t t = a;
        t = (t ^ (t >> 15)) * (t | 1u);
        t ^= t + (t ^ (t >> 7)) * (t | 61u);
        return (float)((t ^ (t >> 14)) / 4294967296.0);
    }
    int range(int lo, int hi) { return lo + (int)std::floor((*this)() * (float)(hi - lo + 1)); }
};

namespace detail {

struct Want { Room type; float share; };

// Split a rectangle among rooms like a treemap
inline bool treemap(Rect r, std::vector<Want> rooms, Rng& R, std::vector<RoomBox>& out) {
    if (rooms.size() == 1) {
        RoomBox b; static_cast<Rect&>(b) = r; b.type = rooms[0].type; b.share = rooms[0].share;
        out.push_back(b);
        return r.w >= 2 && r.h >= 2;
    }
    std::vector<Want> A, Bv; float wa = 0, wb = 0, bal = 1e9f;
    for (int t = 0; t < 8; t++) {
        std::vector<Want> order = rooms;
        for (size_t i = order.size(); i > 1; i--) std::swap(order[i - 1], order[(size_t)(R() * (float)i) % i]);
        std::stable_sort(order.begin(), order.end(), [&](const Want& a, const Want& b) { return a.share > b.share; });
        std::vector<Want> a2, b2; float sa = 0, sb = 0;
        for (const Want& w : order) { if (sa <= sb) { a2.push_back(w); sa += w.share; } else { b2.push_back(w); sb += w.share; } }
        if (b2.empty()) continue;
        if (std::fabs(sa - sb) < bal) { bal = std::fabs(sa - sb); A = a2; Bv = b2; wa = sa; wb = sb; }
    }
    if (Bv.empty()) return false;
    auto cutFor = [&](bool alongY) {
        int len = alongY ? r.h : r.w;
        if (len < 4) return -1;
        return std::clamp((int)std::lround(len * wa / (wa + wb)), 2, len - 2);
    };
    bool alongY = r.h > r.w || (r.h == r.w && R() < 0.5f);
    int c = cutFor(alongY);
    if (c < 0) { alongY = !alongY; c = cutFor(alongY); }
    if (c < 0) return false;
    auto hasMain = [](const std::vector<Want>& g) { for (const Want& w : g) if (w.type == Room::Main || w.type == Room::Workshop) return true; return false; };
    if (alongY) {
        std::vector<Want> top = A, bot = Bv; int cut = c;
        if (hasMain(A) && !hasMain(Bv)) { top = Bv; bot = A; cut = r.h - c; }
        return treemap({ r.x, r.y, r.w, cut }, top, R, out) && treemap({ r.x, r.y + cut, r.w, r.h - cut }, bot, R, out);
    }
    if (R() < 0.5f) { std::swap(A, Bv); c = r.w - c; }
    return treemap({ r.x, r.y, c, r.h }, A, R, out) && treemap({ r.x + c, r.y, r.w - c, r.h }, Bv, R, out);
}

inline Score scoreOf(const Home& h) {
    Score s;
    for (const Floor& fl : h.floors) {
        float total = 0, shares = 0;
        for (const RoomBox& r : fl.rooms) if (r.share > 0) { total += (float)(r.w * r.h); shares += r.share; }
        for (const RoomBox& r : fl.rooms) {
            if (r.share <= 0) continue;
            float target = total * r.share / shares, a = (float)(r.w * r.h);
            s.area += std::fabs(a / target - 1.0f) * 6.0f;
            float asp = (float)std::max(r.w, r.h) / (float)std::min(r.w, r.h);
            if (asp > 1.6f) s.shape += (asp - 1.6f) * 4.0f;
            if (info(r.type).light && r.windows == 0) s.light += 8.0f;
            if (r.type == Room::Bed && !r.bed) s.beds += 12.0f;
        }
        for (const Door& d : fl.doors) if (!d.front) s.doors += 0.6f;
        const RoomBox* k = nullptr; const RoomBox* m = nullptr;
        for (const RoomBox& r : fl.rooms) { if (r.type == Room::Kitchen) k = &r; if (r.type == Room::Main) m = &r; }
        if (k && m) {
            bool touch = false;
            for (int y = k->y; y < k->y + k->h && !touch; y++) for (int x = k->x; x < k->x + k->w && !touch; x++)
                for (int d = 0; d < 4; d++) { int nx = x + DX[d], ny = y + DY[d]; if (nx >= 0 && ny >= 0 && nx < h.W && ny < h.H && fl.cell[(size_t)(ny * h.W + nx)] == m->id) touch = true; }
            if (!touch) s.kitchen += 4.0f;
        }
    }
    s.through = 5.0f * (float)h.through;
    s.total = s.area + s.shape + s.doors + s.light + s.kitchen + s.beds + s.through;
    return s;
}

} // namespace detail

// One candidate; why: the reason it didn't work ("" if it did)
inline Home candidate(const Options& o, Rng& R, std::string& why) {
    using detail::Want;
    Home H; H.kind = o.kind; why.clear();
    const int lot = std::clamp(o.lot, 0, 2);
    struct Region { int part; std::vector<Want> rooms; };
    struct FloorWant { std::vector<Region> regions; int spine = 0; bool landing = false; };
    std::vector<FloorWant> F;
    auto P = [&](int x, int y, int w, int h, bool wing) { Part p; p.x = x; p.y = y; p.w = w; p.h = h; p.wing = wing; H.parts.push_back(p); };
    switch (o.kind) {
    case Kind::Single: {
        int w = R.range(4, 5) + lot, d = R.range(4, 5) + (lot > 1 ? 1 : 0);
        P(0, 0, w, d, false);
        F.push_back({ { { 0, { { Room::Main, 0.6f }, { Room::Bed, 0.4f } } } } });
        break;
    }
    case Kind::Family: {
        int w = R.range(6, 7) + lot, d = R.range(5, 6) + (lot ? 1 : 0);
        bool wing = o.wings && R() < 0.65f;
        std::vector<Want> list = { { Room::Main, 0.34f }, { Room::Kitchen, 0.2f }, { Room::Bed, 0.22f }, { Room::Bed, 0.16f } };
        if (lot == 2) { list.push_back({ Room::Bed, 0.14f }); list.push_back({ Room::Storage, 0.07f }); }
        if (wing) {
            int ww = R.range(3, 4), wd = R.range(3, 4) + (lot > 1 ? 1 : 0);
            bool T = R() < 0.35f;
            int wx = T ? (w - ww) / 2 : (R() < 0.5f ? 0 : w - ww);
            P(0, wd, w, d, false);
            P(wx, 0, ww, wd, true);
            bool takeK = R() < 0.55f;
            auto it = std::find_if(list.begin(), list.end(), [&](const Want& x) { return x.type == (takeK ? Room::Kitchen : Room::Bed); });
            Want wr = *it; list.erase(it);
            F.push_back({ { { 0, list }, { 1, { wr } } } });
        } else {
            P(0, 0, w, d, false);
            F.push_back({ { { 0, list } } });
        }
        if (o.hall && R() < 0.45f && w >= 6) F[0].spine = 2;   // (2 squares: a front door is 9 voxels wide)
        break;
    }
    case Kind::Smith:
    case Kind::Bakery: {
        int w = R.range(5, 6) + lot, d = R.range(5, 6);
        int ww = R.range(3, 4) + (lot ? 1 : 0), wd = d - R.range(0, 1);
        bool left = R() < 0.5f;
        P(left ? ww : 0, 0, w, d, false);
        P(left ? 0 : w, d - wd, ww, wd, true);
        F.push_back({ { { 0, { { Room::Main, 0.42f }, { Room::Kitchen, 0.26f }, { Room::Bed, 0.32f } } }, { 1, { { Room::Workshop, 1.0f } } } } });
        break;
    }
    default: {   // townhouse
        int w = R.range(5, 6) + (lot > 1 ? 1 : 0), d = R.range(6, 7) + (lot ? 1 : 0);
        P(0, 0, w, d, false);
        std::vector<Want> ground = { { Room::Main, 0.56f }, { Room::Kitchen, 0.44f } };
        if (lot == 2) ground.push_back({ Room::Storage, 0.14f });
        std::vector<Want> up = { { Room::Bed, 0.4f }, { Room::Bed, 0.34f } };
        up.push_back(lot ? Want{ Room::Bed, 0.26f } : Want{ Room::Storage, 0.2f });
        F.push_back({ { { 0, ground } }, 2, false });
        F.push_back({ { { 0, up } }, 2, true });
        break;
    }
    }
    // the grid
    for (const Part& p : H.parts) { H.W = std::max(H.W, p.x + p.w); H.H = std::max(H.H, p.y + p.h); }
    H.inFp.assign((size_t)(H.W * H.H), 0);
    for (const Part& p : H.parts) for (int y = p.y; y < p.y + p.h; y++) for (int x = p.x; x < p.x + p.w; x++) H.inFp[(size_t)(y * H.W + x)] = 1;
    const Part& M = H.parts[0];
    // the hall's place (one for every floor)
    int spineX = -1;
    if (F[0].spine) {
        int sw = F[0].spine;
        std::vector<int> opts;
        if (M.w - sw >= 2) { opts.push_back(M.x); opts.push_back(M.x + M.w - sw); }
        if (M.w - sw >= 4) opts.push_back(M.x + (M.w - sw) / 2 + (R() < 0.5f ? 0 : (M.w - sw) % 2));
        if (opts.empty()) { for (FloorWant& f : F) f.spine = 0; }
        else spineX = opts[(size_t)(R() * (float)opts.size()) % opts.size()];
    }
    for (size_t f = 0; f < F.size(); f++) {
        Floor fl;
        fl.cell.assign((size_t)(H.W * H.H), -1);
        struct Reg { Rect r; std::vector<Want> rooms; };
        std::vector<Reg> regs;
        for (const Region& rg : F[f].regions) {
            const Part& p = H.parts[(size_t)rg.part];
            if (F[f].spine && rg.part == 0 && spineX >= 0) {
                int sw = F[f].spine;
                RoomBox hall; hall.x = spineX; hall.y = p.y; hall.w = sw; hall.h = p.h; hall.type = F[f].landing ? Room::Landing : Room::Hall;
                fl.rooms.push_back(hall);
                Rect L{ p.x, p.y, spineX - p.x, p.h }, Rr{ spineX + sw, p.y, p.x + p.w - spineX - sw, p.h };
                if (L.w <= 0 || Rr.w <= 0) regs.push_back({ L.w > 0 ? L : Rr, rg.rooms });
                else {
                    std::vector<Want> A, Bv; float wa = 0, wb = 0;
                    float cap0 = (float)(L.w * L.h), cap1 = (float)(Rr.w * Rr.h);
                    std::vector<Want> sorted = rg.rooms;
                    std::stable_sort(sorted.begin(), sorted.end(), [](const Want& a, const Want& b) { return a.share > b.share; });
                    for (const Want& w : sorted) { if (wa / cap0 <= wb / cap1) { A.push_back(w); wa += w.share; } else { Bv.push_back(w); wb += w.share; } }
                    if (R() < 0.3f && A.size() > 1 && !Bv.empty()) { Bv.push_back(A.back()); A.pop_back(); }
                    regs.push_back({ L, A }); regs.push_back({ Rr, Bv });
                }
            } else regs.push_back({ Rect{ p.x, p.y, p.w, p.h }, rg.rooms });
        }
        for (const Reg& rg : regs) {
            if (rg.rooms.empty()) { if (rg.r.w * rg.r.h > 0) { why = "a side of the hall with no room"; return H; } continue; }
            if (!detail::treemap(rg.r, rg.rooms, R, fl.rooms)) { why = "a room under 6 ft wide"; return H; }
        }
        for (size_t k = 0; k < fl.rooms.size(); k++) {
            RoomBox& r = fl.rooms[k]; r.id = (int)k;
            for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) fl.cell[(size_t)(y * H.W + x)] = (int)k;
        }
        H.floors.push_back(std::move(fl));
    }
    // the stair: in the hall's column against the outside wall, its foot at the back, climbing to the street
    if (H.floors.size() > 1 && spineX >= 0) {
        bool left = spineX == M.x ? true : spineX + 2 == M.x + M.w ? false : R() < 0.5f;
        H.hasStair = true;
        H.stair = { left ? spineX : spineX + 1, M.y, 1, 4 };
        H.stairUp = 2;
        if (M.h < 6) { why = "too short for the stair"; return H; }
    }
    auto stairCell = [&](int x, int y) { return H.hasStair && H.stair.has(x, y); };
    // ── doors
    for (size_t f = 0; f < H.floors.size(); f++) {
        Floor& fl = H.floors[f];
        auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= H.W || y >= H.H ? -1 : fl.cell[(size_t)(y * H.W + x)]; };
        // the longest straight run (2 squares or more) of a shared wall, clear of the stair
        auto runBetween = [&](int a, int b) {
            std::vector<Edge> best;
            const RoomBox& r = fl.rooms[(size_t)a];
            for (int d = 0; d < 4; d++) {
                std::vector<Edge> run;
                auto flush = [&]() { if (run.size() >= 2 && run.size() > best.size()) best = run; run.clear(); };
                bool horiz = d == 0 || d == 2;
                int n = horiz ? r.w : r.h;
                for (int i = 0; i < n; i++) {
                    int x = horiz ? r.x + i : (d == 1 ? r.x + r.w - 1 : r.x), y = horiz ? (d == 2 ? r.y + r.h - 1 : r.y) : r.y + i;
                    int nx = x + DX[d], ny = y + DY[d];
                    bool ok = (b < 0 ? (!H.fp(nx, ny) || (f > 0 && at(nx, ny) < 0)) : at(nx, ny) == b) && !stairCell(x, y) && !stairCell(nx, ny);
                    if (ok) run.push_back({ x, y, d }); else flush();
                }
                flush();
            }
            // a long one: the middle 2 (or 3) squares
            if (best.size() > 3) { size_t k = (best.size() - 2) / 2; best = std::vector<Edge>(best.begin() + (long)k, best.begin() + (long)k + 2); }
            return best;
        };
        std::vector<bool> reached(fl.rooms.size(), false);
        if (f == 0) {
            int entry = -1;
            for (const RoomBox& r : fl.rooms) if (r.type == Room::Hall) entry = r.id;
            if (entry < 0) for (const RoomBox& r : fl.rooms) if (r.type == Room::Main) entry = r.id;
            // its street side only
            const RoomBox& r = fl.rooms[(size_t)entry];
            std::vector<Edge> run;
            std::vector<Edge> best;
            for (int x = r.x; x < r.x + r.w; x++) {
                int y = r.y + r.h - 1;
                if (!H.fp(x, y + 1) && !stairCell(x, y)) run.push_back({ x, y, 2 });
                else { if (run.size() > best.size()) best = run; run.clear(); }
            }
            if (run.size() > best.size()) best = run;
            if (best.size() < 2) { why = "no room for the front door"; return H; }
            if (best.size() > 3) { size_t k = (best.size() - 2) / 2; best = std::vector<Edge>(best.begin() + (long)k, best.begin() + (long)k + 2); }
            Door d; d.run = best; d.a = entry; d.front = true;
            fl.doors.push_back(d);
            reached[(size_t)entry] = true;
            for (const RoomBox& q : fl.rooms) if (q.type == Room::Workshop) {
                std::vector<Edge> e = runBetween(q.id, -1);
                std::vector<Edge> street;
                for (const Edge& x : e) if (x.d == 2) street.push_back(x);
                if (street.size() >= 2) { Door w; w.run = street; w.a = q.id; w.front = true; w.wide = true; fl.doors.push_back(w); }
            }
        } else {
            for (const RoomBox& r : fl.rooms) if (r.type == Room::Landing) reached[(size_t)r.id] = true;
        }
        for (int guard = 0; guard < 20; guard++) {
            bool grew = false;
            for (size_t k = 0; k < fl.rooms.size(); k++) {
                if (reached[k]) continue;
                const uint8_t via = info(fl.rooms[k].type).via;
                Door best; bool have = false; bool bestHall = false;
                for (size_t q = 0; q < fl.rooms.size(); q++) {
                    if (!reached[q] || !(via & B(fl.rooms[q].type))) continue;
                    std::vector<Edge> e = runBetween((int)q, (int)k);
                    if (e.empty()) continue;
                    bool hall = fl.rooms[q].type == Room::Hall || fl.rooms[q].type == Room::Landing;
                    if (!have || (hall && !bestHall)) { best.run = e; best.a = (int)q; best.b = (int)k; have = true; bestHall = hall; }
                }
                if (have) { fl.doors.push_back(best); reached[k] = true; grew = true; }
            }
            if (!grew) break;
        }
        // a bedroom no other way: through the kitchen or another bedroom (it costs)
        for (int guard = 0; guard < 6; guard++) {
            bool grew = false;
            for (size_t k = 0; k < fl.rooms.size(); k++) {
                if (reached[k] || fl.rooms[k].type != Room::Bed) continue;
                for (size_t q = 0; q < fl.rooms.size() && !reached[k]; q++) {
                    if (!reached[q] || (fl.rooms[q].type != Room::Kitchen && fl.rooms[q].type != Room::Bed)) continue;
                    std::vector<Edge> e = runBetween((int)q, (int)k);
                    if (e.empty()) continue;
                    Door d; d.run = e; d.a = (int)q; d.b = (int)k;
                    fl.doors.push_back(d); reached[k] = true; grew = true; H.through++;
                }
            }
            if (!grew) break;
        }
        for (size_t k = 0; k < fl.rooms.size(); k++)
            if (!reached[k]) { why = std::string("a ") + info(fl.rooms[k].type).name + " with no way in"; return H; }
    }
    // ── windows and furniture
    for (size_t f = 0; f < H.floors.size(); f++) {
        Floor& fl = H.floors[f];
        auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= H.W || y >= H.H ? -1 : fl.cell[(size_t)(y * H.W + x)]; };
        auto outside = [&](int x, int y) { return !H.fp(x, y) || at(x, y) < 0; };
        // squares beside a door (either side of its wall), and the door's own
        auto doorNear = [&](int x, int y, int d) {
            for (const Door& q : fl.doors) for (const Edge& e : q.run) {
                if (e.d == d && std::abs(e.x - x) + std::abs(e.y - y) <= 1) return true;
                if (q.b >= 0) { int ox = e.x + DX[e.d], oy = e.y + DY[e.d]; if (((e.d + 2) & 3) == d && std::abs(ox - x) + std::abs(oy - y) <= 1) return true; }
            }
            return false;
        };
        for (RoomBox& r : fl.rooms) {
            std::vector<Edge> ext;
            for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++)
                for (int d = 0; d < 4; d++) if (outside(x + DX[d], y + DY[d]) && !doorNear(x, y, d) && !stairCell(x, y)) ext.push_back({ x, y, d });
            const RoomInfo& I = info(r.type);
            int want = std::min((int)ext.size(), I.winLo + (int)std::floor(R() * (float)(I.winHi - I.winLo + 1)));
            std::vector<Edge> chosen;
            for (int k = 0; k < want; k++) {
                const Edge* best = nullptr; float bs = -1e9f;
                for (const Edge& q : ext) {
                    bool taken = false, beside = false;
                    for (const Edge& c : chosen) {
                        if (c.x == q.x && c.y == q.y && c.d == q.d) taken = true;
                        if (c.d == q.d && std::abs(c.x - q.x) + std::abs(c.y - q.y) <= 1) beside = true;
                    }
                    if (taken || beside) continue;
                    float spread = 3.0f;
                    for (const Edge& c : chosen) spread = std::min(spread, (float)(std::abs(c.x - q.x) + std::abs(c.y - q.y) + (c.d == q.d ? 0 : 2)));
                    if (chosen.empty()) spread = 3.0f;
                    float pref = q.d == 2 ? 0.0f : q.d == 0 ? 1.5f : 0.6f;
                    float s = spread - pref + R() * 0.3f;
                    if (s > bs) { bs = s; best = &q; }
                }
                if (best) chosen.push_back(*best);
            }
            for (const Edge& e : chosen) fl.windows.push_back({ e, r.id });
            r.windows = (int)chosen.size();
        }
        if (o.sym) {
            const Door* fd = nullptr;
            for (const Door& q : H.floors[0].doors) if (q.front && !q.wide) fd = &q;
            if (fd) {
                float cx = 0; for (const Edge& e : fd->run) cx += (float)e.x + 0.5f; cx /= (float)fd->run.size();
                std::vector<Window> add;
                for (const Window& w : fl.windows) {
                    if (w.e.d != 2) continue;
                    int mx = (int)std::lround(2.0f * cx - ((float)w.e.x + 0.5f) - 0.5f), y = w.e.y;
                    if (mx == w.e.x || !H.fp(mx, y) || at(mx, y) < 0 || !outside(mx, y + 1) || doorNear(mx, y, 2) || stairCell(mx, y)) continue;
                    bool have = false;
                    for (const Window& o2 : fl.windows) if (o2.e.d == 2 && o2.e.x == mx && o2.e.y == y) have = true;
                    for (const Window& o2 : add) if (o2.e.x == mx && o2.e.y == y) have = true;
                    if (!have) add.push_back({ { mx, y, 2 }, at(mx, y) });
                }
                for (const Window& w : add) { fl.windows.push_back(w); fl.rooms[(size_t)w.room].windows++; }
            }
        }
        // the squares a door opens onto, either side
        std::vector<std::pair<int, int>> doorSq;
        for (const Door& q : fl.doors) for (const Edge& e : q.run) {
            doorSq.push_back({ e.x, e.y });
            if (q.b >= 0) doorSq.push_back({ e.x + DX[e.d], e.y + DY[e.d] });
        }
        auto nearDoorSq = [&](int x, int y) { for (auto [dx2, dy2] : doorSq) if (dx2 == x && dy2 == y) return true; return false; };
        auto doorDist = [&](int x, int y, int room) {
            int best = 99;
            for (const Door& q : fl.doors) if (q.a == room || q.b == room) for (const Edge& e : q.run) {
                int ex = q.a == room ? e.x : e.x + DX[e.d], ey = q.a == room ? e.y : e.y + DY[e.d];
                best = std::min(best, std::abs(ex - x) + std::abs(ey - y));
            }
            return best;
        };
        for (RoomBox& r : fl.rooms) {
            if (r.type == Room::Bed) {
                // the head's square against the wall (side d), the foot 2 squares on
                Furn best; float bs = -1e9f; bool have = false;
                for (int y = r.y; y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) for (int d = 0; d < 4; d++) {
                    if (at(x + DX[d], y + DY[d]) == r.id) continue;
                    int fx = x - DX[d] * 2, fy = y - DY[d] * 2;
                    if (!r.has(fx, fy)) continue;
                    bool clear = true;
                    for (int k = 0; k <= 2; k++) { int cx = x - DX[d] * k, cy = y - DY[d] * k; if (nearDoorSq(cx, cy) || stairCell(cx, cy)) clear = false; }
                    if (!clear) continue;
                    float s = (float)doorDist(x, y, r.id) + R() * 0.2f;
                    for (const Window& w : fl.windows) if (w.e.x == x && w.e.y == y && w.e.d == d) s -= 0.6f;
                    if (s > bs) { bs = s; have = true; best.kind = "bed"; best.face = d; best.cells = { std::min(x, fx), std::min(y, fy), std::abs(x - fx) + 1, std::abs(y - fy) + 1 }; }
                }
                r.bed = have;
                if (have) fl.furn.push_back(best);
            }
            if (r.type == Room::Kitchen || r.type == Room::Workshop) {
                // 2 × 2 squares against an outside wall, clear of doors and windows
                Furn best; bool have = false; float bs = -1e9f;
                for (int y = r.y; y + 1 < r.y + r.h; y++) for (int x = r.x; x + 1 < r.x + r.w; x++) for (int d = 0; d < 4; d++) {
                    // the two squares along side d must face outside
                    int ax = d == 1 ? x + 1 : x, ay = d == 2 ? y + 1 : y;
                    int bx = (d == 0 || d == 2) ? ax + 1 : ax, by = (d == 1 || d == 3) ? ay + 1 : ay;
                    if (!outside(ax + DX[d], ay + DY[d]) || !outside(bx + DX[d], by + DY[d])) continue;
                    bool clear = true;
                    for (int yy = y; yy < y + 2; yy++) for (int xx = x; xx < x + 2; xx++) if (nearDoorSq(xx, yy) || stairCell(xx, yy)) clear = false;
                    for (const Window& w : fl.windows) if (w.e.d == d && ((w.e.x == ax && w.e.y == ay) || (w.e.x == bx && w.e.y == by))) clear = false;
                    if (!clear) continue;
                    float s = (float)doorDist(x, y, r.id) + (d == 0 ? 0.5f : 0.0f) + R() * 0.1f;
                    if (s > bs) { bs = s; have = true; best.kind = r.type == Room::Kitchen ? "hearth" : o.kind == Kind::Bakery ? "oven" : "forge"; best.face = d; best.cells = { x, y, 2, 2 }; }
                }
                if (have) fl.furn.push_back(best);
            }
        }
    }
    H.score = detail::scoreOf(H);
    return H;
}

// Many candidates, best first; 'bad' counts why the rest didn't work
struct Result { std::vector<Home> homes; std::map<std::string, int> bad; };
inline Result generate(const Options& o) {
    Result res;
    for (int k = 0; k < std::max(1, o.tries); k++) {
        Rng R(o.seed * 7919u + (uint32_t)k * 104729u + 17u);
        std::string why;
        Home h = candidate(o, R, why);
        if (!why.empty()) { res.bad[why]++; continue; }
        h.n = k + 1;
        res.homes.push_back(std::move(h));
    }
    std::stable_sort(res.homes.begin(), res.homes.end(), [](const Home& a, const Home& b) { return a.score.total < b.score.total; });
    return res;
}

// ── Turning: a quarter turn clockwise (seen from above, +x east, +y the street) ──
inline Home turned(const Home& h, int quarters) {
    Home r = h;
    for (int q = 0; q < (quarters & 3); q++) {
        Home s = r;
        const int W = r.W, Hh = r.H;
        s.W = Hh; s.H = W;
        auto P = [&](int x, int y) { return std::pair<int, int>(Hh - 1 - y, x); };   // (x, y) → (H-1-y, x)
        auto R = [&](const Rect& a) { Rect b; b.x = Hh - a.y - a.h; b.y = a.x; b.w = a.h; b.h = a.w; return b; };
        auto E = [&](const Edge& e) { auto [x, y] = P(e.x, e.y); return Edge{ x, y, (e.d + 1) & 3 }; };
        s.inFp.assign((size_t)(s.W * s.H), 0);
        for (int y = 0; y < Hh; y++) for (int x = 0; x < W; x++) { auto [nx, ny] = P(x, y); s.inFp[(size_t)(ny * s.W + nx)] = r.inFp[(size_t)(y * W + x)]; }
        for (size_t i = 0; i < r.parts.size(); i++) { Rect b = R(r.parts[i]); static_cast<Rect&>(s.parts[i]) = b; }
        for (size_t f = 0; f < r.floors.size(); f++) {
            const Floor& a = r.floors[f]; Floor& b = s.floors[f];
            for (size_t k = 0; k < a.rooms.size(); k++) static_cast<Rect&>(b.rooms[k]) = R(a.rooms[k]);
            b.cell.assign((size_t)(s.W * s.H), -1);
            for (int y = 0; y < Hh; y++) for (int x = 0; x < W; x++) { auto [nx, ny] = P(x, y); b.cell[(size_t)(ny * s.W + nx)] = a.cell[(size_t)(y * W + x)]; }
            for (size_t k = 0; k < a.doors.size(); k++) for (size_t j = 0; j < a.doors[k].run.size(); j++) b.doors[k].run[j] = E(a.doors[k].run[j]);
            for (size_t k = 0; k < a.windows.size(); k++) b.windows[k].e = E(a.windows[k].e);
            for (size_t k = 0; k < a.furn.size(); k++) { b.furn[k].cells = R(a.furn[k].cells); b.furn[k].face = (a.furn[k].face + 1) & 3; }
        }
        if (r.hasStair) { s.stair = R(r.stair); s.stairUp = (r.stairUp + 1) & 3; }
        s.front = (r.front + 1) & 3;
        r = std::move(s);
    }
    return r;
}

// ── As a build plan ──────────────────────────────────────
// Plan-local voxels: square (x, y) runs from x * GRID to (x + 1) * GRID
// (its walls on the grid lines). origin: the world voxel of square
// (0, 0)'s corner, on the 3 ft grid, at the ground.
struct PlanLook { int wallH = plan::WALL_H; float pitch = 0.75f; };
inline plan::Plan toPlan(const Home& h, glm::ivec3 origin, const std::string& palette, PlanLook look = {}) {
    using namespace plan;
    Plan p;
    p.origin = origin;
    p.palette = palette;
    p.floor = FLOOR;
    const int G = GRID;
    for (const Part& q : h.parts) { Foundation f; f.a = { q.x, q.y }; f.b = { q.x + q.w - 1, q.y + q.h - 1 }; p.foundations.push_back(f); }
    const int levels = (int)h.floors.size();
    for (int lv = 0; lv < levels; lv++) {
        const Floor& fl = h.floors[(size_t)lv];
        auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= h.W || y >= h.H ? -1 : fl.cell[(size_t)(y * h.W + x)]; };
        // the wall edges on each grid line: horizontal lines (y) and vertical (x)
        std::vector<std::vector<uint8_t>> Hz((size_t)h.H + 1, std::vector<uint8_t>((size_t)h.W, 0)), Vt((size_t)h.W + 1, std::vector<uint8_t>((size_t)h.H, 0));
        for (int y = 0; y < h.H; y++) for (int x = 0; x < h.W; x++) {
            int c = at(x, y);
            if (c < 0) continue;
            if (at(x, y - 1) != c) Hz[(size_t)y][(size_t)x] = 1;
            if (at(x, y + 1) != c) Hz[(size_t)y + 1][(size_t)x] = 1;
            if (at(x - 1, y) != c) Vt[(size_t)x][(size_t)y] = 1;
            if (at(x + 1, y) != c) Vt[(size_t)x + 1][(size_t)y] = 1;
        }
        // an edge as (horizontal?, line, square along)
        auto lineOf = [](const Edge& e, bool& horiz, int& line, int& along) {
            horiz = e.d == 0 || e.d == 2;
            line = e.d == 0 ? e.y : e.d == 2 ? e.y + 1 : e.d == 3 ? e.x : e.x + 1;
            along = horiz ? e.x : e.y;
        };
        auto addRuns = [&](bool horiz) {
            const auto& Lines = horiz ? Hz : Vt;
            for (size_t line = 0; line < Lines.size(); line++) {
                const auto& row = Lines[line];
                for (size_t i = 0; i < row.size();) {
                    if (!row[i]) { i++; continue; }
                    size_t j = i; while (j < row.size() && row[j]) j++;
                    Wall w;
                    w.level = lv;
                    if (horiz) { w.a = { (int)i * G, (int)line * G }; w.b = { (int)j * G, (int)line * G }; }
                    else { w.a = { (int)line * G, (int)i * G }; w.b = { (int)line * G, (int)j * G }; }
                    // its openings: the doors' and windows' runs on this line, within it
                    for (const Door& d : fl.doors) {
                        bool hz; int ln, al; lineOf(d.run[0], hz, ln, al);
                        if (hz != horiz || ln != (int)line) continue;
                        int lo = 1 << 30, hi = -(1 << 30);
                        for (const Edge& e : d.run) { bool h2; int l2, a2; lineOf(e, h2, l2, a2); lo = std::min(lo, a2); hi = std::max(hi, a2); }
                        if (lo < (int)i || hi >= (int)j) continue;
                        Opening o;
                        o.fill = Fill::Door;
                        o.width = d.wide ? 13 : 9;
                        o.height = std::min(24, look.wallH - 4);
                        o.sill = 0;
                        o.along = (lo + hi + 1) * G / 2 - (int)i * G;
                        w.openings.push_back(o);
                    }
                    for (const Window& wn : fl.windows) {
                        bool hz; int ln, al; lineOf(wn.e, hz, ln, al);
                        if (hz != horiz || ln != (int)line || al < (int)i || al >= (int)j) continue;
                        Opening o;
                        o.fill = Fill::Window;
                        o.width = 5; o.sill = 9; o.height = std::min(12, look.wallH - o.sill - 4);
                        o.along = (al - (int)i) * G + G / 2;
                        w.openings.push_back(o);
                    }
                    std::sort(w.openings.begin(), w.openings.end(), [](const Opening& a, const Opening& b) { return a.along < b.along; });
                    p.walls.push_back(w);
                    i = j;
                }
            }
        };
        addRuns(true); addRuns(false);
        if (lv > 0) {
            // the deck: over the main part (it's what the upper floor stands on)
            const Part& m = h.parts[0];
            Deck d; d.level = lv; d.a = { m.x, m.y }; d.b = { m.x + m.w - 1, m.y + m.h - 1 };
            p.decks.push_back(d);
        }
    }
    for (int lv = 0; lv < levels; lv++) p.levelH.push_back(look.wallH);
    if (h.hasStair) {
        // 6 wide in its square, its foot just off the back wall, climbing on
        Stair s;
        s.level = 0; s.width = 6; s.dir = h.stairUp == 1 ? 0 : h.stairUp == 2 ? 1 : h.stairUp == 3 ? 2 : 3;
        const Rect& r = h.stair;
        // a square's free columns are k * G + 2 .. k * G + 7 (its walls on the grid lines)
        const glm::ivec2 f = s.fwd(), sd = s.side();
        const int x0 = r.x * G + 2, x1 = (r.x + r.w) * G - 2, z0 = r.y * G + 2, z1 = (r.y + r.h) * G - 2;
        glm::ivec2 foot;
        // along: its foot just off the end it climbs away from
        if (f.x != 0) foot.x = f.x > 0 ? x0 : x1; else foot.y = f.y > 0 ? z0 : z1;
        // across: its columns at + side * j (j in jlo..jhi) filling the 6 free ones
        if (sd.x != 0) foot.x = sd.x > 0 ? x0 - s.jlo() : x0 + s.jhi();
        else foot.y = sd.y > 0 ? z0 - s.jlo() : z0 + s.jhi();
        s.at = foot;
        p.stairs.push_back(s);
    }
    // ── roofs: a gable over each part, the main one on the top storey;
    // a wing's runs on into the main roof up to its ridge
    const Part& m = h.parts[0];
    int mainAxis = m.w >= m.h ? 0 : 1;
    const Part* wing = nullptr;
    int attach = -1;                                    // the main part's side the wing is on (N E S W)
    for (const Part& q : h.parts) if (q.wing) {
        wing = &q;
        if (q.y + q.h == m.y) attach = 0; else if (q.x == m.x + m.w) attach = 1; else if (q.y == m.y + m.h) attach = 2; else if (q.x + q.w == m.x) attach = 3;
    }
    if (wing && attach >= 0) mainAxis = (attach == 0 || attach == 2) ? 0 : 1;   // the ridge along the side the wing joins
    else if (h.kind == Kind::Town) mainAxis = (h.front == 0 || h.front == 2) ? 1 : 0;   // the gable to the street
    auto gable = [&](Rect r, int axis, int level) {
        Roof rf;
        rf.a = { r.x * G, r.y * G }; rf.b = { (r.x + r.w) * G, (r.y + r.h) * G };
        rf.style = RoofStyle::Gable; rf.axis = axis; rf.level = level;
        float half = (axis == 0 ? r.h : r.w) * G * 0.5f;
        rf.peak = std::max(6, (int)std::lround(half * look.pitch));
        rf.overhang = 3;
        return rf;
    };
    p.roofs.push_back(gable(m, mainAxis, levels - 1));
    if (wing && attach >= 0) {
        Rect r = *wing;
        int wAxis = (attach == 0 || attach == 2) ? 1 : 0;
        Roof rf = gable(r, wAxis, 0);
        // on into the main roof, to its ridge (the main ridge's line)
        if (attach == 0) rf.b.y = (m.y * 2 + m.h) * G / 2;
        if (attach == 2) rf.a.y = (m.y * 2 + m.h) * G / 2;
        if (attach == 1) rf.a.x = (m.x * 2 + m.w) * G / 2;
        if (attach == 3) rf.b.x = (m.x * 2 + m.w) * G / 2;
        p.roofs.push_back(rf);
    }
    return p;
}

} // namespace homegen
