#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>

// ══════════════════════════════════════════════════════════
// Atv — a four-wheeler to ride (Eddie, 2026-12-01: "the same
// movement physics" as ATV Offroad Fury 2's feel; our own code)
// ══════════════════════════════════════════════════════════
// An arcade vehicle on voxel ground, headless (sim/Simulation.h
// owns them; tests/atv_test.cpp drives one):
//   the body     a plank on four springs: each wheel finds the ground
//                under it, its spring pushes up at that corner, so the
//                body bounces, pitches and rolls with the land, lands
//                jumps and leans on slopes. Gravity pulls it down hills
//   the ground   each wheel reads the top of the column under it,
//                smoothed across neighbours that are a step or two
//                apart (a voxel staircase on a hillside rides like a
//                ramp), sharp where they're further apart (a real ledge
//                stops you or launches you)
//   driving      gas pushes it along its heading, up to TOP_SPEED;
//                stick back and gas: reverse; stick back alone: brake.
//                Steering turns it like a bicycle (sharper slow, gentler
//                fast); grip takes out sideways sliding (a little drift)
//   the hop      hold to load the springs (the body sinks), let go to
//                spring up: longer held, bigger hop
//   the air      no grip; the stick leans it (back: nose up, forward:
//                nose down; sideways: a little turn)
//   crashes      a wall hit hard, a landing on its side or upside down,
//                a long fall: damage, and the rider thrown (thrown())
//   health       MAX_HEALTH; at 0 it's wrecked (the game breaks it up)
// Units: voxels (4 in), seconds. y up. heading: radians, 0 = +x,
// turning toward +z (the camera's yaw convention).
struct AtvInput {
    float steer = 0.0f;       // -1 left .. 1 right
    float lean = 0.0f;        // the stick's forward / back: -1 back .. 1 forward
    bool  gas = false;        // A / W
    bool  hop = false;        // held: LB / Space
    bool  trick = false;      // pressed (one-shot): L3 / Ctrl. In the air a trick; on the ground a wheelie (moving) or an emote (still)
};

// The tricks, in the order the button cycles them (Eddie: "a simple
// trick/emote button is easier for now"). The rider's pose is a clip
// that's close (the swim clip lies flat: a superman), lifted off the
// seat by 'lift' at the middle of it
struct AtvTrick { const char* name; const char* clip; float time; int points; float lift; };
inline const AtvTrick* atvTricks(int& n) {
    static const AtvTrick T[] = {
        { "Superman",     "Swim_Fwd_Loop",     0.85f, 250, 4.0f },
        { "Can-Can",      "Kick",              0.60f, 150, 1.5f },
        { "No-Hander",    "Celebration",       0.70f, 200, 2.5f },
        { "Heel Clicker", "LiftAir_Idle_Loop", 0.65f, 175, 3.0f },
    };
    n = (int)(sizeof(T) / sizeof(T[0]));
    return T;
}

class Atv {
public:
    // ── The machine (voxels; 1 voxel = 4 in) ──────────────
    static constexpr float LENGTH      = 18.0f;    // 6 ft
    static constexpr float WIDTH       = 12.0f;    // 4 ft
    static constexpr float HEIGHT      = 9.0f;     // the body, wheels' bottom to the seat
    static constexpr float AXLE_X      = 6.0f;     // axles this far ahead / behind the middle
    static constexpr float AXLE_Z      = 5.0f;     // wheels this far either side
    static constexpr float WHEEL_R     = 3.0f;     // wheel radius (2 ft tyres)
    static constexpr float TRAVEL      = 3.0f;     // suspension travel
    static constexpr float SEAT_Y      = 7.0f;     // the seat above the axles
    static constexpr float SEAT_X      = -1.5f;    // a little behind the middle
    // ── The feel (tuned by hand) ──────────────────────────
    static constexpr float GRAVITY     = 46.0f;    // vox/s² (people: 40; a touch heavier)
    static constexpr float TOP_SPEED   = 140.0f;   // vox/s (about 32 mph; a sprint is 60)
    static constexpr float REVERSE_TOP = 35.0f;
    static constexpr float ACCEL       = 75.0f;    // vox/s² on the flat
    static constexpr float BRAKE       = 160.0f;
    static constexpr float COAST       = 14.0f;    // slowing with nothing pressed
    static constexpr float GRIP        = 9.0f;     // sideways speed taken out a second (grounded)
    static constexpr float MAX_STEER   = 0.62f;    // rad at a crawl
    static constexpr float FAST_STEER  = 0.20f;    // rad at top speed
    static constexpr float SPRING      = 8.5f;     // per wheel, per voxel of compression (mass 1): rests ~45% down
    static constexpr float DAMP        = 2.4f;
    static constexpr float TILT_INERTIA = 9.0f;    // how hard pitching / rolling is
    static constexpr float TILT_DAMP   = 2.2f;
    static constexpr float AIR_LEAN    = 4.5f;     // rad/s² from the stick, airborne
    static constexpr float AIR_TURN    = 1.6f;     // rad/s from the stick, airborne
    static constexpr float AIR_RIGHT   = 7.0f;     // rad/s² per rad of roll, airborne: brought back level
    static constexpr float AIR_STEADY  = 3.5f;     // 1/s: an airborne roll (and, not leaning, pitch) spin dying away
    static constexpr float HOP_MAX     = 34.0f;    // vox/s up, a full hop
    static constexpr float HOP_CHARGE  = 0.6f;     // s to load fully
    static constexpr float SMOOTH_STEP = 4.0f;     // columns this close in height are smoothed into a ramp
    static constexpr float CLIMB       = 5.0f;     // ground rising more than this above the wheels' bottoms is a wall
    static constexpr float MAX_HEALTH  = 100.0f;
    static constexpr float HIT_SPEED   = 55.0f;    // into a wall faster than this hurts
    static constexpr float LAND_SPEED  = 70.0f;    // landing faster than this (down) hurts
    static constexpr int   SUBSTEPS    = 4;
    static constexpr float WHEELIE     = 4.5f;     // rad/s the nose kicks up (the trick button, moving on the ground)
    static constexpr float EMOTE_TIME  = 1.6f;     // s (the trick button, standing still)

    // ── State ─────────────────────────────────────────────
    uint32_t  id = 0;
    uint64_t  owner = 0;          // whose (the Spectral ATV spell calls this one)
    uint64_t  rider = 0;          // who's on it (0: nobody)
    glm::vec3 pos{ 0.0f };        // the middle of the chassis at axle height
    glm::vec3 vel{ 0.0f };
    float heading = 0.0f, yawRate = 0.0f;
    float pitch = 0.0f, roll = 0.0f;           // rad: nose up +, right side down +
    float pitchVel = 0.0f, rollVel = 0.0f;
    float health = MAX_HEALTH;
    float hopLoad = 0.0f;         // s the hop's been held
    float steerAngle = 0.0f;      // the front wheels now (for drawing)
    float wheelSpin = 0.0f;       // rad (for drawing)
    float airTime = 0.0f;         // s off the ground
    // tricks (atvTricks): the one going on (-1 none) and how far in; what
    // this jump has scored so far; an emote on the ground (s left)
    int   trick = -1;
    float trickT = 0.0f;
    int   nextTrick = 0, jumpScore = 0, jumpTricks = 0;
    float emoteT = 0.0f;
    // news for the game (one-shots, read and cleared by the simulation)
    int   landedScore = 0, landedTricks = 0;    // a jump's tricks landed
    bool  bailed = false;                       // landed mid-trick: lost, and thrown
    int   trickStarted = -1;                    // a trick just begun
    float trickLift() const {
        if (trick < 0) return 0.0f;
        int n = 0; const AtvTrick* T = atvTricks(n);
        const AtvTrick& t = T[trick % n];
        return t.lift * std::sin(3.14159f * std::clamp(trickT / t.time, 0.0f, 1.0f));
    }
    float wheelExt[4] = { TRAVEL, TRAVEL, TRAVEL, TRAVEL };   // how far each wheel hangs below its mount (drawing)
    bool  grounded = false;
    bool  inWater = false;
    // one-shot news for the game (cleared by takeNews)
    bool  throwRider = false;     // a crash: the rider comes off
    float hurtNow = 0.0f;         // damage taken this step
    bool  wrecked() const { return health <= 0.0f; }
    std::unordered_map<uint64_t, float> rammed;   // who it's just hit (s before it can again)

    // The world: is this voxel solid / water?
    struct World {
        std::function<bool(int, int, int)> solid;
        std::function<bool(int, int, int)> water;
    };

    glm::vec3 forward() const { return { std::cos(heading), 0.0f, std::sin(heading) }; }
    glm::vec3 right() const { return { -std::sin(heading), 0.0f, std::cos(heading) }; }
    float speed() const { return glm::dot(vel, forward()); }

    // The body's turn (heading, pitch, roll) as a matrix; its model
    // matrix puts the chassis middle at pos
    glm::mat4 rotation() const {
        glm::mat4 R(1.0f);
        R = glm::rotate(R, -heading, glm::vec3(0, 1, 0));    // (+x forward, +z right after it)
        R = glm::rotate(R, pitch, glm::vec3(0, 0, 1));       // nose up: +x tips toward +y
        R = glm::rotate(R, roll, glm::vec3(1, 0, 0));        // right side down
        return R;
    }
    glm::mat4 model() const { return glm::translate(glm::mat4(1.0f), pos) * rotation(); }
    // … between the last two ticks (drawing: alpha 0 the last, 1 now)
    glm::vec3 prevPos{ 0.0f };
    float prevHeading = 0.0f, prevPitch = 0.0f, prevRoll = 0.0f;
    glm::mat4 modelAt(float alpha) const {
        Atv t = *this;
        t.pos = prevPos + (pos - prevPos) * alpha;
        t.heading = prevHeading + (heading - prevHeading) * alpha;
        t.pitch = prevPitch + (pitch - prevPitch) * alpha;
        t.roll = prevRoll + (roll - prevRoll) * alpha;
        return t.model();
    }
    // A point on the body (x forward, y up, z right) in the world
    glm::vec3 at(glm::vec3 local) const { return glm::vec3(model() * glm::vec4(local, 1.0f)); }
    glm::vec3 seat() const { return at(glm::vec3(SEAT_X, SEAT_Y, 0.0f)); }

    // Put it down on the ground at p (feet height), facing heading h
    void place(glm::vec3 feet, float h) {
        pos = feet + glm::vec3(0.0f, WHEEL_R + TRAVEL * 0.55f, 0.0f);
        heading = h; vel = glm::vec3(0.0f);
        pitch = roll = pitchVel = rollVel = yawRate = 0.0f;
        health = MAX_HEALTH; airTime = 0.0f; hopLoad = 0.0f;
        prevPos = pos; prevHeading = heading; prevPitch = pitch; prevRoll = roll;
    }

    // ── One tick ──────────────────────────────────────────
    void step(const AtvInput& in, float dt, const World& w) {
        hurtNow = 0.0f;
        prevPos = pos; prevHeading = heading; prevPitch = pitch; prevRoll = roll;
        // the trick button: a trick in the air (one at a time), else a wheelie or an emote
        if (in.trick) {
            if (!grounded && trick < 0 && airTime > 0.12f) { int n = 0; atvTricks(n); trick = nextTrick++ % n; trickT = 0.0f; trickStarted = trick; }
            else if (grounded && std::fabs(speed()) > 15.0f) pitchVel += WHEELIE;
            else if (grounded && emoteT <= 0.0f) emoteT = EMOTE_TIME;
        }
        if (trick >= 0) {
            int n = 0; const AtvTrick* T = atvTricks(n);
            trickT += dt;
            if (trickT >= T[trick % n].time) { jumpScore += T[trick % n].points; jumpTricks++; trick = -1; }
        }
        emoteT = std::max(0.0f, emoteT - dt);
        const float h = dt / SUBSTEPS;
        for (int s = 0; s < SUBSTEPS; s++) sub(in, h, w);
        wheelSpin += speed() * dt / WHEEL_R;
        if (wrecked()) throwRider = rider != 0;
    }

    // The ground's top under (x, z), looking from y down: the first
    // air voxel above solid, smoothed with its neighbours where they're
    // within SMOOTH_STEP (a hillside's steps ride as a slope). -1e9: none
    float groundAt(float x, float z, float fromY, const World& w) const {
        auto top = [&](int cx, int cz) -> float {
            const int y0 = (int)std::floor(fromY) + 2, y1 = y0 - 40;
            for (int y = y0; y > y1; y--) if (w.solid(cx, y, cz)) return (float)(y + 1);
            return -1e9f;
        };
        const float fx = x - 0.5f, fz = z - 0.5f;
        const int ix = (int)std::floor(fx), iz = (int)std::floor(fz);
        const float u = fx - ix, v = fz - iz;
        const float a = top(ix, iz), b = top(ix + 1, iz), c = top(ix, iz + 1), d = top(ix + 1, iz + 1);
        const float own = top((int)std::floor(x), (int)std::floor(z));
        if (own < -1e8f) return own;
        auto near = [&](float q) { return q > -1e8f && std::fabs(q - own) <= SMOOTH_STEP ? q : own; };
        const float A = near(a), B = near(b), C = near(c), D = near(d);
        return (A * (1 - u) + B * u) * (1 - v) + (C * (1 - u) + D * u) * v;
    }

private:
    void sub(const AtvInput& in, float h, const World& w) {
        const glm::vec3 fwd = forward(), rt = right();
        // ── the springs ───────────────────────────────────
        const float ax[4] = { AXLE_X, AXLE_X, -AXLE_X, -AXLE_X }, az[4] = { -AXLE_Z, AXLE_Z, -AXLE_Z, AXLE_Z };
        float force = 0.0f, pitchT = 0.0f, rollT = 0.0f;
        int touching = 0;
        float landHit = 0.0f;
        // loading the hop: the springs rest shorter (the body sinks)
        const float load = std::min(1.0f, hopLoad / HOP_CHARGE);
        for (int i = 0; i < 4; i++) {
            const glm::vec3 mount = at(glm::vec3(ax[i], 0.0f, az[i]));
            // a round wheel: an edge ahead of (or behind) its middle lifts it before it gets
            // there, by less the further off it is, so it rolls up a step instead of hitting it
            float g = -1e9f;
            for (float d : { -2.4f, -1.2f, 0.0f, 1.2f, 2.4f }) {
                const glm::vec3 q = mount + fwd * d;
                const float gq = groundAt(q.x, q.z, mount.y + WHEEL_R, w);
                if (gq > -1e8f) g = std::max(g, gq - (WHEEL_R - std::sqrt(WHEEL_R * WHEEL_R - d * d)));
            }
            wheelExt[i] = TRAVEL;
            if (g < -1e8f) continue;
            const float ext = mount.y - WHEEL_R - g;         // how far the wheel could drop to the ground
            if (ext >= TRAVEL) continue;                      // hanging: not touching
            touching++;
            // the mount's speed up / down (the body's motion at that corner)
            const float vUp = vel.y + pitchVel * ax[i] - rollVel * az[i];
            const float comp = TRAVEL - std::max(ext, 0.0f);
            float f = SPRING * comp * (1.0f - 0.45f * load) - DAMP * vUp;
            if (ext < 0.0f) {                                  // bottomed out: the chassis is pushed up hard
                f += SPRING * 8.0f * (-ext);
                if (-vUp > LAND_SPEED * 0.5f) landHit = std::max(landHit, -vUp);
            }
            f = std::max(0.0f, f);
            force += f;
            pitchT += f * ax[i];
            rollT -= f * az[i];
            wheelExt[i] = std::clamp(ext, 0.0f, TRAVEL);
        }
        const bool wasGrounded = grounded;
        grounded = touching > 0;
        // in water: dragged, and buoyed a little
        inWater = w.water && w.water((int)std::floor(pos.x), (int)std::floor(pos.y + 1.0f), (int)std::floor(pos.z));
        // ── landing ───────────────────────────────────────
        if (grounded && !wasGrounded) {
            const float down = -vel.y;
            if (down > LAND_SPEED) hurt((down - LAND_SPEED) * 0.8f);
            // on its side or upside down: a crash
            if (std::fabs(roll) > 1.1f || std::fabs(pitch) > 1.25f) { hurt(18.0f); throwRider = rider != 0; jumpScore = 0; }
            // tricks: mid-trick is a bail (lost, and thrown); else the jump's tricks score (more for more air)
            if (trick >= 0) { bailed = true; throwRider = rider != 0; trick = -1; jumpScore = 0; jumpTricks = 0; }
            else if (jumpScore > 0 && !throwRider) {
                landedScore = jumpScore * jumpTricks + (int)(airTime * 40.0f);
                landedTricks = jumpTricks;
            }
            jumpScore = 0; jumpTricks = 0;
            airTime = 0.0f;
        }
        if (landHit > LAND_SPEED) hurt((landHit - LAND_SPEED) * 0.4f);
        if (!grounded) airTime += h;
        // ── forces ────────────────────────────────────────
        vel.y += (force - GRAVITY) * h;
        if (inWater) { vel *= std::exp(-2.5f * h); vel.y += GRAVITY * 0.55f * h; }
        // tilt: the springs' torques, gravity righting it a little, damping
        pitchVel += pitchT / TILT_INERTIA * h;
        rollVel += rollT / TILT_INERTIA * h;
        pitchVel *= std::exp(-(grounded ? TILT_DAMP : 0.4f) * h);
        rollVel *= std::exp(-(grounded ? TILT_DAMP : 0.6f) * h);
        // ── driving (on the ground) ───────────────────────
        float vf = glm::dot(vel, fwd), vl = glm::dot(vel, rt);
        const float sp = std::fabs(vf);
        const float steerMax = MAX_STEER + (FAST_STEER - MAX_STEER) * std::min(1.0f, sp / TOP_SPEED);
        steerAngle += (in.steer * steerMax - steerAngle) * std::min(1.0f, 10.0f * h);
        if (grounded) {
            const float traction = std::min(1.0f, touching / 2.0f);
            const bool back = in.lean < -0.5f;
            if (in.gas && back) vf -= ACCEL * 0.6f * traction * h * (vf > -REVERSE_TOP ? 1.0f : 0.0f);   // reverse
            else if (in.gas) {
                if (vf < 0.0f) vf += BRAKE * traction * h;                                        // (stopping a reverse first)
                else vf += ACCEL * traction * h * std::max(0.0f, 1.0f - vf / TOP_SPEED);
            } else if (back) vf -= std::copysign(std::min(sp, BRAKE * traction * h), vf);             // braking
            else vf -= std::copysign(std::min(sp, COAST * h), vf);                                    // coasting
            // gravity along the slope (the body's pitch is the land's)
            vf -= GRAVITY * std::sin(pitch) * h * traction;
            vl += GRAVITY * std::sin(roll) * h * traction * 0.5f;
            vl *= std::exp(-GRIP * traction * h);                                                       // grip
            yawRate = vf / (AXLE_X * 2.0f) * std::tan(steerAngle);                                     // a bicycle's turn
            rollVel -= yawRate * vf * 0.06f * h;                                                       // leaning out of the turn
        } else {
            // airborne: lean with the stick, turn a little. The rider keeps it
            // steady (Eddie: "it seems to roll super easy in the air"): its roll
            // is brought back level, and a pitch spin dies away unless leaning
            pitchVel += in.lean * -AIR_LEAN * h;               // stick forward: nose down
            rollVel += (-roll * AIR_RIGHT - rollVel * AIR_STEADY) * h;
            if (std::fabs(in.lean) < 0.3f) pitchVel -= pitchVel * AIR_STEADY * 0.5f * h;
            yawRate += (in.steer * AIR_TURN - yawRate) * std::min(1.0f, 4.0f * h);
        }
        const float vy = vel.y;
        vel = fwd * vf + rt * vl + glm::vec3(0.0f, vy, 0.0f);
        // ── the hop ───────────────────────────────────────
        if (in.hop && grounded) hopLoad += h;
        else if (!in.hop && hopLoad > 0.0f) {
            if (grounded) vel.y += HOP_MAX * (0.35f + 0.65f * std::min(1.0f, hopLoad / HOP_CHARGE));
            hopLoad = 0.0f;
        }
        // ── move, stopped by walls ────────────────────────
        heading += yawRate * h;
        pitch += pitchVel * h;
        roll += rollVel * h;
        if (grounded) { pitch = std::clamp(pitch, -1.2f, 1.2f); roll = std::clamp(roll, -1.0f, 1.0f); }
        const glm::vec3 move = vel * h;
        glm::vec3 next = pos;
        for (int axis : { 0, 2 }) {
            glm::vec3 tryP = next; tryP[axis] += move[axis];
            if (blocked(tryP, w)) {
                const float into = std::fabs(vel[axis]);
                if (into > HIT_SPEED) { hurt((into - HIT_SPEED) * 0.6f); if (into > HIT_SPEED * 1.6f) throwRider = rider != 0; }
                vel[axis] *= -0.15f;
            } else next = tryP;
        }
        next.y += move.y;
        // never sink into the ground: the chassis floor stays above it
        const float g0 = groundAt(next.x, next.z, next.y + WHEEL_R, w);
        if (g0 > -1e8f && next.y < g0 + 1.0f) { next.y = g0 + 1.0f; if (vel.y < 0.0f) vel.y = 0.0f; }
        pos = next;
    }
    // Would the body (above the wheels' reach) overlap solid ground here?
    bool blocked(glm::vec3 p, const World& w) const {
        const glm::mat3 R(rotation());
        for (float u : { -LENGTH * 0.5f, -LENGTH * 0.25f, 0.0f, LENGTH * 0.25f, LENGTH * 0.5f })
            for (float v : { -WIDTH * 0.5f, 0.0f, WIDTH * 0.5f })
                for (int high = 0; high < 2; high++) {
                    const float y = high ? HEIGHT - WHEEL_R : lowSample();
                    const glm::vec3 q = p + R * glm::vec3(u, y, v);
                    const int qx = (int)std::floor(q.x), qy = (int)std::floor(q.y), qz = (int)std::floor(q.z);
                    if (!w.solid(qx, qy, qz)) continue;
                    if (high) return true;                                     // the top of the body: anything's a wall
                    // low down: ground it can climb (a step, a bank beside it) isn't a wall,
                    // only a column rising more than CLIMB above where the wheels are
                    const float wheels = q.y - (y + WHEEL_R + wheelExtAvg());
                    int top = qy;
                    while (top < qy + 12 && w.solid(qx, top + 1, qz)) top++;
                    if ((float)(top + 1) - wheels > CLIMB) return true;
                }
        return false;
    }
    float wheelExtAvg() const { return (wheelExt[0] + wheelExt[1] + wheelExt[2] + wheelExt[3]) * 0.25f; }
    // The low edge of the wall test, in the body's frame: CLIMB above where
    // the wheels' bottoms are (however squashed the springs), not below the axles
    float lowSample() const {
        return std::max(-WHEEL_R * 0.3f, 3.5f - WHEEL_R - wheelExtAvg());
    }
    void hurt(float d) { if (d <= 0.0f) return; health = std::max(0.0f, health - d); hurtNow += d; }
};
