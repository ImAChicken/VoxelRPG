// Headless checks for the ATV (sim/Atv.h): it rests on its springs,
// drives, steers, brakes, reverses, climbs a voxel hillside smoothly,
// stops at a wall (hurt if fast), jumps a ramp and lands, hops, and a
// landing on its back throws the rider. Then in the simulation: the
// Spectral ATV spell calls one, riding it, fighting from the saddle,
// running into someone, a wreck. Last, the chunk streaming keeping up with
// it at top speed (world/StreamOrder.h). Run from the repo root.
#include "TestWorld.h"
#include "sim/Atv.h"
#include "world/StreamOrder.h"
#include "worldgen/AtvPark.h"
#include <cstdlib>
#include <deque>
#include <map>
#include <cstdio>
#include <string>
#include <unordered_set>

using testworld::check;
using testworld::failures;
static std::string f1(float v) { char b[32]; std::snprintf(b, sizeof(b), "%.1f", v); return b; }

// A little world: ground height by column, plus solid boxes
struct Bench {
    std::function<int(int, int)> height = [](int, int) { return 40; };
    std::unordered_set<long long> extra;
    static long long k(int x, int y, int z) { return ((long long)(x + 4096) << 32) ^ ((long long)(y + 512) << 16) ^ (long long)(z + 4096); }
    Atv::World world() {
        Atv::World w;
        w.solid = [this](int x, int y, int z) { return y < height(x, z) || extra.count(k(x, y, z)) > 0; };
        w.water = [](int, int, int) { return false; };
        return w;
    }
    void box(int x0, int y0, int z0, int x1, int y1, int z1) { for (int x = x0; x <= x1; x++) for (int y = y0; y <= y1; y++) for (int z = z0; z <= z1; z++) extra.insert(k(x, y, z)); }
};
static void run(Atv& a, const AtvInput& in, float seconds, Bench& b, const std::function<void(Atv&)>& each = nullptr) {
    Atv::World w = b.world();
    for (int i = 0; i < (int)(seconds * 60.0f); i++) { a.step(in, 1.0f / 60.0f, w); if (each) each(a); }
}


// ── Streaming at the ATV's top speed (world/StreamOrder.h) ──
// WorldStreamer's loop with made-up workers: each job takes its measured
// time (2026-12-04, -O3 on 3 cores: a column's generate, then its light and
// mesh). The ATV drives a long bend at top speed; counted: seconds its
// column had no voxel data (it would stall) and seconds a column just
// ahead had no mesh (driving over nothing). 'old' is the order before:
// nearest first all round, loads one ring past the meshes
struct StreamRun { float stall = 0, unseen = 0; };
static StreamRun streamDrive(bool old, int workers, float loadMs, float meshMs, int meshR) {
    const int N = 128;
    std::vector<uint8_t> loaded(N * N, 0), meshed(N * N, 0), busy(N * N, 0);
    auto in = [&](int x, int z) { return x >= 0 && z >= 0 && x < N && z < N; };
    auto at = [&](int x, int z) { return (size_t)(z * N + x); };
    struct Job { bool load; int cx, cz; float left; };
    std::deque<Job> queue; std::vector<Job> running;
    int inFlight = 0;
    StreamRun r;
    glm::vec2 pos(20.5f * 128, 20.5f * 128), vel(0.0f);
    const float dt = 1.0f / 60.0f, settle = 8.0f, drive = 36.0f;
    float heading = 0.7f;
    for (float t = 0; t < settle + drive; t += dt) {
        if (t >= settle) {
            heading = 0.7f + 0.5f * std::sin((t - settle) / 5.0f);
            vel = glm::vec2(std::cos(heading), std::sin(heading)) * Atv::TOP_SPEED;
            pos += vel * dt;
        }
        const int pcx = (int)std::floor(pos.x / 128), pcz = (int)std::floor(pos.y / 128);
        // the workers
        for (Job& j : running) j.left -= dt * 1000.0f;
        for (size_t i = 0; i < running.size();) {
            if (running[i].left > 0) { i++; continue; }
            const Job j = running[i];
            (j.load ? loaded : meshed)[at(j.cx, j.cz)] = 1; busy[at(j.cx, j.cz)] = 0; inFlight--;
            running.erase(running.begin() + (long)i);
        }
        while ((int)running.size() < workers && !queue.empty()) { running.push_back(queue.front()); queue.pop_front(); }
        // the order
        std::vector<stream::Want> want;
        if (old) {
            for (int cx = pcx - meshR - 1; cx <= pcx + meshR + 1; cx++)
                for (int cz = pcz - meshR - 1; cz <= pcz + meshR + 1; cz++) {
                    if (!in(cx, cz) || busy[at(cx, cz)]) continue;
                    const int d = stream::ringDistance(cx, cz, pcx, pcz);
                    if (!loaded[at(cx, cz)]) { want.push_back({ (float)(d * 2), stream::Kind::Load, cx, cz }); continue; }
                    bool nb = true;
                    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) nb = nb && (!in(cx + dx, cz + dz) || loaded[at(cx + dx, cz + dz)]);
                    if (d <= meshR && !meshed[at(cx, cz)] && nb) want.push_back({ (float)((d + 1) * 2 + 1), stream::Kind::Mesh, cx, cz });
                }
            std::stable_sort(want.begin(), want.end(), [](const stream::Want& a, const stream::Want& b) { return a.priority < b.priority; });
        } else {
            stream::View v;
            v.inWorld = in;
            v.loaded = [&](int x, int z) { return loaded[at(x, z)] != 0; };
            v.busy = [&](int x, int z) { return busy[at(x, z)] != 0; };
            v.wantsMesh = [&](int x, int z) { return !meshed[at(x, z)]; };
            v.neighboursLoaded = [&](int x, int z) {
                for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) if (in(x + dx, z + dz) && !loaded[at(x + dx, z + dz)]) return false;
                return true;
            };
            stream::Motion m; m.pos = pos; m.vel = vel;
            want = stream::rank({ { glm::ivec2(pcx, pcz), meshR } }, m, v);
        }
        for (const stream::Want& w : want) {
            if (inFlight >= workers * 2) break;
            busy[at(w.cx, w.cz)] = 1; inFlight++;
            const Job j{ w.kind == stream::Kind::Load, w.cx, w.cz, w.kind == stream::Kind::Load ? loadMs : meshMs };
            if (j.load && !old) queue.push_front(j); else queue.push_back(j);
        }
        // what the rider meets
        if (t < settle) continue;
        if (!loaded[at(pcx, pcz)]) r.stall += dt;
        bool seen = true;
        for (float ahead : { 0.0f, 64.0f, 128.0f, 192.0f }) {
            const glm::vec2 q = pos + glm::normalize(vel) * ahead;
            const int qx = (int)std::floor(q.x / 128), qz = (int)std::floor(q.y / 128);
            seen = seen && meshed[at(qx, qz)];
        }
        if (!seen) r.unseen += dt;
    }
    return r;
}

// ── The ATV park's jumps (worldgen/AtvPark.h, data/registry/atv_park.toml) ──
// Each jump alone on the flat, as the generator floors it into columns: the
// ATV run up to the jump's design speed, then coasting up the ramp (the planner
// counts the climb and nothing else), flown by the real physics. It must land
// on its wheels unhurt, and near where the planner (tools/atv_park.html) said
struct ParkJump { bool flew = false, landed = false, hurt = false, thrown = false; float dist = 0, planned = 0, lipSpeed = 0; };
static ParkJump parkJump(const atvpark::Feature& f0, float pct) {
    atvpark::Layout L; L.w = 4000; L.d = 400;
    atvpark::Feature f = f0; f.x = 600; f.z = 200; f.rot = 0;
    L.features.push_back(f);
    Bench b; b.height = [L](int x, int z) { return 40 + (int)std::floor(atvpark::at(L, (float)x + 0.5f, (float)z + 0.5f).h); };
    const float target = Atv::TOP_SPEED * pct / 100.0f, lipX = f.x + atvpark::kickLen(f);
    Atv a; a.place({ f.x - target * target / (2.0f * Atv::ACCEL) * 1.5f - 60.0f, 44, f.z + 0.5f }, 0.0f);
    ParkJump r;
    r.planned = atvpark::fly(L, f, target).dist;
    Atv::World w = b.world();
    bool air = false;
    for (int i = 0; i < 60 * 12; i++) {
        AtvInput in; in.gas = a.pos.x < f.x - 4.0f && a.speed() < target;
        const float hp = a.health;
        a.step(in, 1.0f / 60.0f, w);
        r.hurt = r.hurt || a.health < hp; r.thrown = r.thrown || a.throwRider || a.bailed;
        if (!air && a.pos.x > lipX - 2.0f && a.airTime > 0.25f) { air = true; r.flew = true; r.lipSpeed = glm::length(a.vel); }
        if (air && a.grounded) { r.landed = true; r.dist = a.pos.x - lipX; break; }
    }
    return r;
}

// PARK_CAL=1: real takeoffs over a grid of kickers and speeds (for the planner's fit)
static void parkCalibrate() {
  for (int deck = 0; deck < 2; deck++)   // a kicker (a drop behind its lip), then a tabletop (a long deck behind it)
    for (float h : { 4.0f, 6.0f, 8.0f, 10.0f, 12.0f, 16.0f, 20.0f })
        for (float ang : { 18.0f, 24.0f, 30.0f })
            for (float pct : { 40.0f, 60.0f, 80.0f, 100.0f }) {
                atvpark::Layout L; L.w = 4000; L.d = 400;
                atvpark::Feature f; f.kind = deck ? "tabletop" : "kicker"; f.x = 600; f.z = 200; f.h = h; f.angle = ang; f.width = 28; f.deck = 600; f.land = 80;
                L.features.push_back(f);
                Bench b; b.height = [L](int x, int z) { return 40 + (int)std::floor(atvpark::at(L, (float)x + 0.5f, (float)z + 0.5f).h); };
                const float target = Atv::TOP_SPEED * pct / 100.0f, lipX = f.x + atvpark::kickLen(f);
                Atv a; a.place({ f.x - target * target / (2.0f * Atv::ACCEL) * 1.5f - 60.0f, 44, f.z + 0.5f }, 0.0f);
                Atv::World w = b.world();
                float vx = 0, vy = 0, y0 = 0, peak = -1e9f, dist = -1; bool air = false;
                for (int i = 0; i < 60 * 12; i++) {
                    AtvInput in; in.gas = a.pos.x < f.x - 4.0f && a.speed() < target;
                    a.step(in, 1.0f / 60.0f, w);
                    if (!air && a.pos.x > f.x && !a.grounded) { air = true; vx = a.vel.x; vy = a.vel.y; y0 = a.pos.y; }
                    if (air) peak = std::max(peak, a.pos.y);
                    if (air && a.grounded && a.pos.x > lipX) { dist = a.pos.x - lipX; break; }
                    if (air && a.grounded) air = false;
                }
                const float vl = std::sqrt(std::max(0.0f, target * target - 2 * atvpark::GRAVITY * h));
                std::printf("CAL%s h %.0f ang %.0f L %.1f pct %.0f vlip %.1f | vx %.1f vy %.1f eff %.1f deg speed %.1f | rise %.1f dist %.1f plan %.1f\n", deck ? "D" : "K",
                    h, ang, atvpark::kickLen(f), pct, vl, vx, vy, std::atan2(vy, vx) * 57.3f, std::hypot(vx, vy), peak - y0, dist, atvpark::fly(L, f, target).dist);
            }
}

int main() {
    if (std::getenv("PARK_CAL")) { parkCalibrate(); return 0; }
    std::printf("the ATV park's jumps, flown for real\n");
    {
        const atvpark::Layout P = atvpark::load();
        int n = 0;
        for (const atvpark::Feature& f : P.features) {
            if (!f.jump()) continue;
            n++;
            const ParkJump r = parkJump(f, f.speed);
            const float off = r.planned > 0 ? std::fabs(r.dist - r.planned) / r.planned : 1.0f;
            check(r.flew && r.landed && !r.hurt && !r.thrown && off < 0.2f,
                  "  " + f.kind + " at " + f1(f.x) + " " + f1(f.z) + ", " + f1(f.speed) + "% (" + f1(Atv::TOP_SPEED * f.speed / 100.0f) +
                  " vox/s): landed " + f1(r.dist) + " past the lip, planned " + f1(r.planned) + (r.hurt ? ", hurt" : "") + (r.thrown ? ", thrown" : "") +
                  (!r.flew ? ", never left the ground" : ""));
        }
        check(n >= 5, "  every jump in atv_park.toml flown (" + std::to_string(n) + ")");
    }

    std::printf("at rest\n");
    {
        Bench b; Atv a; a.place({ 0, 40, 0 }, 0.0f);
        float lo = 1e9f, hi = -1e9f;
        run(a, {}, 3.0f, b, [&](Atv& x) { lo = std::min(lo, x.pos.y); hi = std::max(hi, x.pos.y); });
        const float ride = a.pos.y - 40.0f - Atv::WHEEL_R;
        check(a.grounded && ride > 0.5f && ride < Atv::TRAVEL, "it sits on its springs (" + f1(ride) + " of " + f1(Atv::TRAVEL) + " travel left)");
        check(hi - lo < 2.5f && std::fabs(a.pitch) < 0.02f && std::fabs(a.roll) < 0.02f && a.health == Atv::MAX_HEALTH, "  settles level, unhurt (bobbed " + f1(hi - lo) + ")");
    }

    std::printf("driving on the flat\n");
    {
        Bench b; Atv a; a.place({ 0, 40, 0 }, 0.0f);
        AtvInput gas; gas.gas = true;
        float t60 = -1, t = 0;
        run(a, gas, 6.0f, b, [&](Atv& x) { t += 1.0f / 60.0f; if (t60 < 0 && x.speed() >= 100.0f) t60 = t; });
        check(a.speed() > Atv::TOP_SPEED * 0.85f && a.speed() <= Atv::TOP_SPEED + 1.0f, "gas: up to speed (" + f1(a.speed()) + " vox/s after 6 s; 100 at " + f1(t60) + " s)");
        check(std::fabs(a.pos.z) < 0.5f && std::fabs(a.pitch) < 0.1f, "  straight and level");
        // brake
        AtvInput brake; brake.lean = -1.0f;
        const float x0 = a.pos.x; float stopAt = -1; t = 0;
        run(a, brake, 3.0f, b, [&](Atv& x) { t += 1.0f / 60.0f; if (stopAt < 0 && std::fabs(x.speed()) < 1.0f) stopAt = t; });
        check(stopAt > 0 && stopAt < 1.6f, "stick back: brakes to a stop (" + f1(stopAt) + " s, " + f1(a.pos.x - x0) + " vox)");
        // reverse
        AtvInput rev; rev.lean = -1.0f; rev.gas = true;
        run(a, rev, 3.0f, b);
        check(a.speed() < -Atv::REVERSE_TOP * 0.8f && a.speed() >= -Atv::REVERSE_TOP - 1.0f, "stick back and gas: reverse (" + f1(a.speed()) + ")");
        // coasting
        Atv c; c.place({ 0, 40, 0 }, 0.0f);
        run(c, gas, 2.0f, b);
        const float v0 = c.speed();
        run(c, {}, 2.0f, b);
        check(c.speed() < v0 && c.speed() > v0 * 0.5f, "let go: it coasts, slowing (" + f1(v0) + " to " + f1(c.speed()) + ")");
    }

    std::printf("steering\n");
    {
        Bench b; Atv a; a.place({ 0, 40, 0 }, 0.0f);
        AtvInput in; in.gas = true; in.steer = 1.0f;
        float minX = 1e9f, maxX = -1e9f;
        run(a, in, 1.0f, b);
        const float h0 = a.heading;
        run(a, in, 6.0f, b, [&](Atv& x) { minX = std::min(minX, x.pos.x); maxX = std::max(maxX, x.pos.x); });
        check(a.heading > h0 + 3.0f, "full right lock, gas: it goes round (" + f1(a.heading - h0) + " rad in 6 s)");
        check(maxX - minX > 20.0f && maxX - minX < 200.0f, "  a sensible circle (" + f1(maxX - minX) + " vox across)");
        check(a.roll < -0.03f && a.roll > -0.6f && a.grounded, "  leans out of the turn, on its wheels (roll " + f1(a.roll) + ")");
    }

    std::printf("a voxel hillside (1 up every 2 across)\n");
    {
        Bench b; b.height = [](int x, int) { return x < 20 ? 40 : 40 + (x - 20) / 2; };
        Atv a; a.place({ 0, 40, 0 }, 0.0f);
        AtvInput gas; gas.gas = true;
        float worstJerk = 0, lastVy = 0; bool first = true; int air = 0;
        run(a, gas, 4.0f, b, [&](Atv& x) {
            if (x.pos.x > 30.0f && x.pos.x < 200.0f) { if (!first) worstJerk = std::max(worstJerk, std::fabs(x.vel.y - lastVy)); first = false; if (!x.grounded) air++; }
            lastVy = x.vel.y; });
        check(a.pos.x > 120.0f, "it climbs (" + f1(a.pos.x) + " along, " + f1(a.pos.y - 40) + " up)");
        check(a.pitch > 0.3f && a.pitch < 0.6f, "  nose up with the hill (" + f1(a.pitch) + " rad; the hill is 0.46)");
        check(worstJerk < 6.0f && air < 10, "  smooth: the steps ride as a ramp (worst " + f1(worstJerk) + " vox/s in a tick, " + std::to_string(air) + " ticks off the ground)");
        // and back down
        Atv d; d.place({ 120, 40 + 50, 0 }, 3.14159f);
        run(d, {}, 0.5f, b);
        const float sp0 = std::fabs(d.speed());
        run(d, {}, 2.0f, b);
        check(std::fabs(d.speed()) > sp0 + 10.0f, "  let go on the hill: it rolls down (" + f1(std::fabs(d.speed())) + " vox/s)");
    }

    std::printf("a wall\n");
    {
        Bench b; b.box(60, 40, -20, 62, 50, 20);
        Atv a; a.place({ 0, 40, 0 }, 0.0f);
        AtvInput gas; gas.gas = true;
        bool thrown = false;
        run(a, gas, 4.0f, b, [&](Atv& x) { thrown = thrown || x.throwRider; });
        check(a.pos.x < 60.0f - Atv::LENGTH * 0.5f + 1.0f, "it stops at a wall (" + f1(a.pos.x) + ")");
        check(a.health < Atv::MAX_HEALTH, "  hit fast, it's hurt (" + f1(a.health) + " left)");
        Bench s; s.box(30, 40, -20, 32, 41, 20);          // a 2-voxel kerb
        Atv k; k.place({ 0, 40, 0 }, 0.0f);
        AtvInput slow; slow.gas = true;
        run(k, slow, 3.0f, s);
        check(k.pos.x > 60.0f, "  but a 2-voxel kerb it rides over (" + f1(k.pos.x) + ")");
        // Eddie: "it does seem to get stuck on small bumps": 3 and 4 voxel steps,
        // slow and fast, and a step met with the springs squashed (just landed)
        for (int st : { 3, 4 }) for (float cap : { 25.0f, 90.0f }) {
            Bench s; s.height = [st](int x, int) { return x >= 60 ? 40 + st : 40; };
            Atv q; q.place({ 0, 44, 0 }, 0.0f);
            run(q, {}, 0.5f, s);
            float minSp = 1e9f; bool past = false;
            Atv::World sw = s.world();
            for (int i = 0; i < 420; i++) {
                AtvInput g; g.gas = q.speed() < cap; q.step(g, 1.0f / 60.0f, sw);
                if (q.pos.x > 30.0f && q.pos.x < 80.0f) minSp = std::min(minSp, q.speed());
                past = past || q.pos.x > 90.0f;
            }
            check(past && minSp > cap * 0.4f && q.health > Atv::MAX_HEALTH - 10.0f,
                  "  a " + std::to_string(st) + "-voxel step at " + f1(cap) + ": rolls up it (slowest " + f1(minSp) + ", health " + f1(q.health) + ")");
        }
        {
            Bench s; s.height = [](int x, int) { return x >= 100 ? 44 : 40; };
            Atv q; q.place({ 0, 60, 0 }, 0.0f); q.vel.x = 80.0f;   // dropping in at speed: lands squashed just before it
            AtvInput g; g.gas = true; bool past = false; float minSp = 1e9f;
            run(q, g, 3.0f, s, [&](Atv& x) { past = past || x.pos.x > 130.0f; if (x.pos.x > 70.0f && x.pos.x < 110.0f) minSp = std::min(minSp, x.speed()); });
            check(past && minSp > 40.0f, "  landing just before a 4-voxel step: still over it (slowest " + f1(minSp) + ")");
        }
        {
            // a stepped bank rising beside it (from the game: seed 42, it stopped dead here)
            Bench s; s.height = [](int, int z) { const int H[] = { 40, 43, 45, 46, 47, 48, 51, 55 }; return z < 5 ? 40 : H[std::min(7, z - 5)]; };
            Atv q; q.place({ 0, 44, 0 }, 0.0f);
            AtvInput g; g.gas = true;
            run(q, g, 3.0f, s);
            Bench fl; Atv r; r.place({ 0, 44, 0 }, 0.0f); run(r, g, 3.0f, fl);
            check(q.pos.x > r.pos.x * 0.9f && q.health > Atv::MAX_HEALTH - 1.0f, "  a bank rising just beside it: it drives on along it (" + f1(q.pos.x) + " vox; " + f1(r.pos.x) + " on the flat)");
        }
    }

    std::printf("a ramp jump\n");
    {
        Bench b; b.height = [](int x, int) { return x >= 60 && x < 90 ? 40 + (x - 60) * 2 / 3 : 40; };   // up 20 over 30, then a drop
        Atv a; a.place({ 0, 40, 0 }, 0.0f);
        AtvInput gas; gas.gas = true;
        float top = 0, airT = 0, landX = 0; bool wasAir = false, thrown = false;
        run(a, gas, 5.0f, b, [&](Atv& x) {
            top = std::max(top, x.pos.y - 40);
            if (!x.grounded) { airT += 1.0f / 60.0f; wasAir = true; }
            else if (wasAir && landX == 0) landX = x.pos.x;
            thrown = thrown || x.throwRider; });
        check(airT > 0.6f && landX > 110.0f, "off the end: airborne (" + f1(airT) + " s), lands well past it (x " + f1(landX) + ")");
        check(!thrown && a.grounded, "  lands on its wheels, rider on (health " + f1(a.health) + ")");
    }

    std::printf("tricks (the trick button)\n");
    {
        // the ramp jump again, the button pressed once in the air (early, then late)
        auto jump = [](float pressAfter, int presses, int& score, int& tricks, bool& bailed, std::string& first) {
            Bench b; b.height = [](int x, int) { return x >= 60 && x < 90 ? 40 + (x - 60) * 2 / 3 : 40; };
            Atv a; a.place({ 0, 40, 0 }, 0.0f); a.rider = 7;
            Atv::World w = b.world();
            float air = 0.0f; int pressed = 0; score = 0; tricks = 0; bailed = false; first.clear();
            for (int i = 0; i < 300; i++) {
                AtvInput in; in.gas = true;
                if (!a.grounded) air += 1.0f / 60.0f; else air = 0.0f;
                if (!a.grounded && air >= pressAfter && pressed < presses && a.trick < 0) { in.trick = true; pressed++; }
                a.step(in, 1.0f / 60.0f, w);
                if (a.trickStarted >= 0 && first.empty()) { int n = 0; first = atvTricks(n)[a.trickStarted].name; }
                a.trickStarted = -1;
                if (a.landedScore > 0) { score = a.landedScore; tricks = a.landedTricks; a.landedScore = 0; }
                if (a.bailed) { bailed = true; a.bailed = false; }
            }
        };
        int sc = 0, tr = 0; bool bail = false; std::string name;
        jump(0.15f, 1, sc, tr, bail, name);
        check(sc > 0 && tr == 1 && !bail, "one early in the air: \"" + name + "\", landed, scored (+" + std::to_string(sc) + ")");
        int sc2 = 0, tr2 = 0; bool bail2 = false; std::string n2;
        jump(0.15f, 9, sc2, tr2, bail2, n2);
        check((tr2 >= 2 && sc2 > sc) || bail2, "  again and again: more tricks, more points, or a bail (" + std::to_string(tr2) + ", +" + std::to_string(sc2) + ")");
        int sc3 = 0, tr3 = 0; bool bail3 = false; std::string n3;
        jump(0.0f, 99, sc3, tr3, bail3, n3);   // (pressing all the way down: the last one can't finish)
        check(bail3 && sc3 == 0, "  still in a trick when it lands: a bail, nothing scored, the rider thrown");
        Bench f; Atv g; g.place({ 0, 40, 0 }, 0.0f);
        AtvInput gas; gas.gas = true;
        run(g, gas, 1.5f, f);
        AtvInput t = gas; t.trick = true;
        run(g, t, 1.0f / 60.0f, f);
        float up = 0;
        run(g, gas, 0.5f, f, [&](Atv& x) { up = std::max(up, x.pitch); });
        check(up > 0.12f && g.grounded && g.trick < 0, "on the ground, moving: a wheelie (nose up " + f1(up) + ")");
        Atv e; e.place({ 0, 40, 0 }, 0.0f); run(e, {}, 1.0f, f);
        AtvInput tt; tt.trick = true; run(e, tt, 1.0f / 60.0f, f);
        check(e.emoteT > 0.0f && e.trick < 0, "standing still: an emote");
    }

    std::printf("steady in the air\n");
    {
        // off a ramp with one side higher (a twist at take-off): it comes down level
        Bench b; b.height = [](int x, int z) { return x >= 60 && x < 90 ? 40 + (x - 60) * 2 / 3 + (z > 0 && x > 80 ? 2 : 0) : 40; };
        Atv a; a.place({ 0, 40, 0 }, 0.0f); a.rider = 7;
        AtvInput gas; gas.gas = true;
        float worst = 0.0f, atLand = 0.0f; bool wasAir = false, thrown = false;
        run(a, gas, 5.0f, b, [&](Atv& x) {
            if (!x.grounded) { wasAir = true; worst = std::max(worst, std::fabs(x.roll)); }
            else if (wasAir && atLand == 0.0f) atLand = std::fabs(x.roll) + 1e-4f;
            thrown = thrown || x.throwRider; });
        check(wasAir && worst < 0.5f && atLand < 0.25f && !thrown, "a twisted take-off: it hardly rolls (most " + f1(worst) + " rad), lands level (" + f1(atLand) + ")");
        Atv s; s.place({ 0, 120, 0 }, 0.0f); s.rollVel = 4.0f;          // knocked spinning, high up
        run(s, {}, 1.5f, b);
        check(std::fabs(s.roll) < 0.2f, "  set spinning in the air, it steadies (roll " + f1(s.roll) + " after 1.5 s)");
        Atv p; p.place({ 0, 120, 0 }, 0.0f);
        AtvInput lean; lean.lean = 1.0f;
        run(p, lean, 0.6f, b);
        check(p.pitch < -0.6f, "  but leaning still tips it (pitch " + f1(p.pitch) + ")");
    }

    std::printf("the hop\n");
    {
        Bench b; Atv a; a.place({ 0, 40, 0 }, 0.0f);
        run(a, {}, 1.0f, b);
        AtvInput load; load.hop = true;
        const float y0 = a.pos.y;
        run(a, load, 0.7f, b);
        check(a.pos.y < y0 - 0.3f, "held: the springs load (sinks " + f1(y0 - a.pos.y) + ")");
        float top = 0;
        run(a, {}, 1.5f, b, [&](Atv& x) { top = std::max(top, x.pos.y - y0); });
        check(top > 8.0f && top < 20.0f, "  let go: it springs up (" + f1(top) + " vox)");
        Atv q; q.place({ 0, 40, 0 }, 0.0f);
        run(q, {}, 1.0f, b);
        run(q, load, 0.1f, b);
        float top2 = 0;
        run(q, {}, 1.5f, b, [&](Atv& x) { top2 = std::max(top2, x.pos.y - y0); });
        check(top2 < top * 0.7f, "  a tap hops less (" + f1(top2) + ")");
    }

    std::printf("a crash\n");
    {
        Bench b; Atv a; a.place({ 0, 48, 0 }, 0.0f);
        a.rider = 7; a.roll = 3.0f;                          // upside down, just up (no time to right itself)
        bool thrown = false;
        run(a, {}, 3.0f, b, [&](Atv& x) { thrown = thrown || x.throwRider; });
        check(thrown && a.health < Atv::MAX_HEALTH, "landing on its back: the rider's thrown, it's hurt (" + f1(a.health) + ")");
        Atv w; w.place({ 0, 40, 0 }, 0.0f);
        w.health = 1.0f; w.rider = 7;
        Bench c; c.box(150, 40, -20, 152, 52, 20);
        AtvInput gas; gas.gas = true;
        run(w, gas, 3.0f, c);
        check(w.wrecked() && w.throwRider, "out of health: wrecked, the rider off");
    }

    std::printf("in the simulation (sim/Simulation.h)\n");
    if (!testworld::loadData()) { std::printf("  (run from the repo root for these)\n"); failures++; }
    else {
        testworld::World w;
        Player& p = w.player({ 100.0f, (float)testworld::GROUND, 256.0f });
        p.facing = glm::vec3(1, 0, 0);
        const uint16_t BOOK = gItems.find("book_spectral_atv"), SWORD = gItems.find("iron_sword");
        check(BOOK && gItems.get(BOOK).spell == "spectral_atv" && gSpells.find("spectral_atv"), "the Spectral ATV spellbook casts spectral_atv");
        p.inventory.add(BOOK, 1);
        w.run(0.5f);
        auto cast = [&]() { HumanIntent in; in.useItem = BOOK; w.sim.setIntent(p.uuid, in); w.sim.step(testworld::DT); w.sim.setIntent(p.uuid, HumanIntent()); w.run(1.5f); };
        cast();
        Atv* a = w.sim.atvOf(p.uuid);
        check(a && a->health == Atv::MAX_HEALTH && a->pos.x > p.position.x + 6.0f, "cast: your ATV appears ahead of you, at full health");
        bool summoned = false;
        for (const SimEvent& e : w.sim.takeEvents()) summoned = summoned || e.kind == SimEvent::Kind::AtvSummoned;
        check(summoned, "  (an event for the ghost light)");
        if (a) {
            const uint32_t first = a->id;
            check(!w.sim.mountAtv(p, a->id + 99) && w.sim.mountAtv(p, a->id) && p.riding == a->id && a->rider == p.uuid, "on it (Interact by the seat)");
            HumanIntent go; go.rideGas = true;
            const float x0 = a->pos.x;
            for (int i = 0; i < 120; i++) { w.sim.setIntent(p.uuid, go); w.sim.step(testworld::DT); }
            check(a->pos.x > x0 + 60.0f && glm::length(p.position - (a->seat() - glm::vec3(0, Simulation::SEAT_SINK, 0))) < 0.01f,
                  "gas: it goes (" + f1(a->pos.x - x0) + " vox in 2 s), the rider on the seat");
            // fighting from the saddle: a bandit to the right
            p.inventory.add(SWORD, 1);
            p.inventory.equipFrom(p.inventory.find(SWORD), EquipSlot::Weapon1);
            p.combatStance = true;
            for (int i = 0; i < 60; i++) { HumanIntent stop; stop.rideLean = -1.0f; w.sim.setIntent(p.uuid, stop); w.sim.step(testworld::DT); }
            Npc* b = w.sim.npcs().spawn("bandit", a->pos + a->right() * 9.0f - glm::vec3(0, Atv::WHEEL_R + 1.5f, 0), -a->right());
            w.sim.takeEvents();
            bool swung = false, hitB = false;
            for (int i = 0; i < 60; i++) {
                HumanIntent sw; sw.rideSteer = 1.0f; sw.attackLight = i == 0;
                w.sim.setIntent(p.uuid, sw); w.sim.step(testworld::DT);
                swung = swung || p.attack.active();
                for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid && b && e.b == b->uuid) hitB = true;
            }
            check(swung && p.rideSide == 1, "RB in the saddle, steering right: a swing to the right");
            check(hitB, "  it hits the bandit beside you");
            // running into someone
            Npc* c = w.sim.npcs().spawn("bandit", a->pos + a->forward() * 60.0f - glm::vec3(0, Atv::WHEEL_R + 1.5f, 0), -a->forward());
            const float hp0 = c ? c->health : 0.0f;
            bool rammed = false;
            for (int i = 0; i < 150 && !rammed; i++) {
                HumanIntent g; g.rideGas = true; w.sim.setIntent(p.uuid, g); w.sim.step(testworld::DT);
                for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && c && e.b == c->uuid) rammed = true;
            }
            check(rammed && c && c->health < hp0, "riding into a bandit at speed hurts it (" + f1(hp0 - (c ? c->health : 0.0f)) + ")");
            // called again: the old one goes, a new one comes, at full health
            a->health = 40.0f;
            w.sim.dismountAtv(p);
            p.position = { 100.0f, (float)testworld::GROUND, 256.0f }; p.facing = glm::vec3(1, 0, 0);   // (back where there's room)
            w.run(0.5f);
            cast();
            Atv* n = w.sim.atvOf(p.uuid);
            int count = 0; for (const auto& v : w.sim.atvs()) count += v->owner == p.uuid;
            check(n && n->id != first && n->health == Atv::MAX_HEALTH && count == 1, "cast again: a new one at full health, the old one gone");
            // a wreck: the rider comes off
            if (n) p.position = n->seat() - glm::vec3(0, Simulation::SEAT_SINK, 0);
            if (n && w.sim.mountAtv(p, n->id)) {
                n->health = 1.0f;
                n->heading = n->prevHeading = 0.0f;                  // (facing +x, at the wall)
                w.wall((int)n->pos.x + 90, (int)n->pos.x + 92, (int)n->pos.z - 20, (int)n->pos.z + 20, 20);
                bool wrecked = false;
                for (int i = 0; i < 240 && !wrecked; i++) {
                    HumanIntent g; g.rideGas = true; w.sim.setIntent(p.uuid, g); w.sim.step(testworld::DT);
                    for (const SimEvent& e : w.sim.takeEvents()) wrecked = wrecked || e.kind == SimEvent::Kind::AtvWrecked;
                }
                check(wrecked && !w.sim.atvOf(p.uuid) && p.riding == 0, "out of health: wrecked, gone, you're off it");
            }
        }
    }

    // ── The chunks keep up at top speed (world/StreamOrder.h) ──
    std::printf("streaming at top speed\n");
    {
        struct Case { const char* name; int workers; float load, mesh; };
        // (keeping up: the slice on 7 workers; falling behind: the island on 3, and on 7 at half the speed)
        for (const Case& c : { Case{ "slice, 7 workers", 7, 7.0f, 132.0f }, Case{ "island, 3 workers", 3, 44.0f, 374.0f },
                               Case{ "island, 7 slow", 7, 88.0f, 748.0f } }) {
            const StreamRun o = streamDrive(true, c.workers, c.load, c.mesh, 6), n = streamDrive(false, c.workers, c.load, c.mesh, 6);
            std::printf("  %-18s before: stalled %4.1f s, nothing ahead %4.1f s | now: stalled %4.1f s, nothing ahead %4.1f s (of 36)\n",
                        c.name, o.stall, o.unseen, n.stall, n.unseen);
            check(n.stall <= o.stall && n.stall < 0.5f, std::string("  ") + c.name + ": the voxel data stays ahead of the ATV (stalled " + f1(n.stall) + " s)");
            check(n.unseen <= o.unseen * 0.35f + 0.05f, std::string("  ") + c.name + ": far less time with nothing drawn ahead (" + f1(o.unseen) + " s -> " + f1(n.unseen) + " s)");
        }
        if (std::getenv("STREAM_SWEEP"))
            for (int R : { 3, 4, 6, 8 }) for (int W : { 3, 7 }) for (float k : { 1.0f, 2.0f }) {
                const StreamRun o = streamDrive(true, W, 44.0f * k, 374.0f * k, R), n = streamDrive(false, W, 44.0f * k, 374.0f * k, R);
                std::printf("    sweep R%d W%d x%.0f: before %.1f / %.1f  now %.1f / %.1f\n", R, W, k, o.stall, o.unseen, n.stall, n.unseen);
            }
        // standing still, the order is the plain ring distance, as before
        stream::Motion still;
        bool same = true;
        for (int dx = -5; dx <= 5; dx++) for (int dz = -5; dz <= 5; dz++)
            same = same && stream::distance(10 + dx, 10 + dz, 10, 10, still, 7) == (float)stream::ringDistance(10 + dx, 10 + dz, 10, 10);
        stream::Motion east; east.vel = glm::vec2(Atv::TOP_SPEED, 0.0f);
        check(same && stream::distance(14, 10, 10, 10, east, 7) < stream::distance(6, 10, 10, 10, east, 7),
              "standing still: nearest first; driving east: east first");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
