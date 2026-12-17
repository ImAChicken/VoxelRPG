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
const AtvTrick* atvTricks(int& n);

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
    glm::mat4 rotation() const;
    glm::mat4 model() const { return glm::translate(glm::mat4(1.0f), pos) * rotation(); }
    // … between the last two ticks (drawing: alpha 0 the last, 1 now)
    glm::vec3 prevPos{ 0.0f };
    float prevHeading = 0.0f, prevPitch = 0.0f, prevRoll = 0.0f;
    glm::mat4 modelAt(float alpha) const;
    // A point on the body (x forward, y up, z right) in the world
    glm::vec3 at(glm::vec3 local) const { return glm::vec3(model() * glm::vec4(local, 1.0f)); }
    glm::vec3 seat() const { return at(glm::vec3(SEAT_X, SEAT_Y, 0.0f)); }

    // Put it down on the ground at p (feet height), facing heading h
    void place(glm::vec3 feet, float h);

    // ── One tick ──────────────────────────────────────────
    void step(const AtvInput& in, float dt, const World& w);

    // The ground's top under (x, z), looking from y down: the first
    // air voxel above solid, smoothed with its neighbours where they're
    // within SMOOTH_STEP (a hillside's steps ride as a slope). -1e9: none
    float groundAt(float x, float z, float fromY, const World& w) const;

private:
    void sub(const AtvInput& in, float h, const World& w);
    // Would the body (above the wheels' reach) overlap solid ground here?
    bool blocked(glm::vec3 p, const World& w) const;
    float wheelExtAvg() const { return (wheelExt[0] + wheelExt[1] + wheelExt[2] + wheelExt[3]) * 0.25f; }
    // The low edge of the wall test, in the body's frame: CLIMB above where
    // the wheels' bottoms are (however squashed the springs), not below the axles
    float lowSample() const {
        return std::max(-WHEEL_R * 0.3f, 3.5f - WHEEL_R - wheelExtAvg());
    }
    void hurt(float d) { if (d <= 0.0f) return; health = std::max(0.0f, health - d); hurtNow += d; }
};
