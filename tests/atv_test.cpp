// Headless checks for the ATV (sim/Atv.h): it rests on its springs,
// drives, steers, brakes, reverses, climbs a voxel hillside smoothly,
// stops at a wall (hurt if fast), jumps a ramp and lands, hops, and a
// landing on its back throws the rider. Run from anywhere.
#include "sim/Atv.h"
#include <cstdio>
#include <string>
#include <unordered_set>

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failures++;
}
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

int main() {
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
        Bench b; Atv a; a.place({ 0, 70, 0 }, 0.0f);
        a.rider = 7; a.roll = 2.8f;                          // upside down, 30 up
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

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
