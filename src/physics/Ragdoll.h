#pragma once
#include "../character/CharacterModel.h"
#include "../entity/BodyMass.h"
#include "VoxelBall.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

// ══════════════════════════════════════════════════════════
// Ragdoll — an active ragdoll on top of the animation
// ══════════════════════════════════════════════════════════
// The animation stays in charge. The ragdoll is a second copy
// of the body made of 20 weighted points (joints plus head,
// hands and toes) tied together by fixed-length links, which
// the physics can push around.
//
//   Animated    normal play: the points simply follow the
//               animated skeleton (no simulation), so the body
//               looks exactly as the animation says
//   Reacting    after a hit: the points are simulated. Muscles
//               pull each joint back toward its animated angle
//               and a balance pull brings the core back over
//               the feet; both drop on impact and recover over
//               about half a second, then it is Animated again
//   Limp        knocked down: muscles at a faint tone, no
//               balance; the body falls and tumbles on the
//               voxels until it settles
//   Recovering  getting up: strength and balance return and
//               the drawn body blends back to the animation
//
// Weight matters everywhere: each point carries its share of
// the body and gear (entity/BodyMass.h). A hit's speed change
// is impulse / total mass, so heavy bodies stagger less and
// fall over less often; muscles have a force limit, so a
// heavy weapon makes its arm slower to come back.
//
// Muscles work on joint ANGLES (each limb relative to its
// parent), not world positions, so a limp body still keeps a
// faint shape and an active one keeps its pose while the
// whole body is pushed. Units: voxels, seconds, kilograms.
//
// Headless: no GL here. The renderer asks renderBones() for
// skeleton matrices while the ragdoll is visible.

enum RagPoint : int {
    RP_PELVIS, RP_WAIST, RP_NECK, RP_HEAD,
    RP_SHOULDER_L, RP_ELBOW_L, RP_WRIST_L, RP_HAND_L,
    RP_SHOULDER_R, RP_ELBOW_R, RP_WRIST_R, RP_HAND_R,
    RP_HIP_L, RP_KNEE_L, RP_ANKLE_L, RP_TOE_L,
    RP_HIP_R, RP_KNEE_R, RP_ANKLE_R, RP_TOE_R,
    RP_COUNT
};

using BoneMats = std::array<glm::mat4, BONE_COUNT>;

class Ragdoll {
public:
    enum class State : uint8_t { Animated, Reacting, Limp, Recovering };

    // ── Tuning ────────────────────────────────────────────
    static constexpr float GRAVITY       = 80.0f;   // vox/s²: twice the walking body's; a falling body reads better fast
    static constexpr int   SUBSTEPS      = 2;       // per physics tick (120 Hz)
    static constexpr int   ITERATIONS    = 6;       // constraint passes per substep
    static constexpr float DAMPING       = 0.996f;  // velocity kept per substep (air drag)
    static constexpr float FRICTION      = 0.55f;   // sliding speed lost per substep on contact
    static constexpr float MAX_SPEED     = 110.0f;  // vox/s, so points never skip through a voxel
    static constexpr float KNOCKDOWN_DV  = 35.0f;   // body speed change (vox/s) that knocks it down
    static constexpr float HIT_SPREAD    = 4.0f;    // vox: how far a hit spreads from where it lands
    static constexpr float MUSCLE_GAIN   = 0.35f;   // share of a joint's angle error fixed per substep
    static constexpr float MUSCLE_FORCE  = 1400.0f; // kg·vox/s² per joint at full strength (~holds 17 kg out at arm's length)
    static constexpr float BALANCE_GAIN  = 0.015f;
    static constexpr float BALANCE_ACCEL = 150.0f;  // vox/s² most the core is pulled toward the animated body
    static constexpr float LIMP_TONE     = 0.06f;   // muscle strength while limp
    static constexpr float REACT_RECOVER = 3.0f;    // per second, strength back toward 1 after a hit
    static constexpr float LIMP_MIN      = 1.2f;    // s down before getting up, once still
    static constexpr float LIMP_MAX      = 4.0f;    // s down at most
    static constexpr float SETTLED_SPEED = 4.0f;    // vox/s: below this the body is still
    static constexpr float RECOVER_TIME  = 0.8f;    // s to get back up
    // A hit that doesn't knock the body down (Settings > Hit physics;
    // Claude, 2026-11-22, Eddie: "the ragdoll is too much"):
    //   Off    the ragdoll stays out of it (the animation's lean and
    //          reaction clips show the hit)
    //   Light  a jolt: the drawn body takes at most LIGHT_SHOW of the
    //          ragdoll, fading out in LIGHT_FADE s, and the muscles
    //          keep at least LIGHT_STRENGTH (the default)
    //   Full   as before: the drawn body is all ragdoll, the muscles
    //          drop to 10% on a hard hit and come back over a second
    // Knockdowns and deaths are the ragdoll's whatever this says.
    enum class HitPhysics { Off, Light, Full };
    static inline HitPhysics hitPhysics = HitPhysics::Light;
    static constexpr float LIGHT_SHOW     = 0.3f;
    static constexpr float LIGHT_FADE     = 0.45f;
    static constexpr float LIGHT_STRENGTH = 0.6f;
    static constexpr float RECOVER_FACE_UP = 1.1f;  // s to get up off its back: the get-up clip plays (character/CharacterAnimator.h)
    static constexpr float FADE_TIME     = 0.15f;   // s to hand the drawn body back to the animation

    // Dev: simulate all the time (muscles at full strength), so
    // weight and collisions show in ordinary movement too
    bool alwaysActive = false;
    // Dead: once limp, never gets up (cleared by reset())
    bool stayDown = false;

    // ── Setup, every frame ────────────────────────────────
    // The body's proportions (call when the look changes;
    // cheap, so calling every frame is fine)
    void setModel(const CharacterModel& m);

    // How heavy each point is (from the body and its gear)
    void setMass(const BodyMass& bm);

    // The animated skeleton this tick, in world voxels
    // (CharacterRenderer::rootTransform × boneMatrices)
    void setTarget(const BoneMats& bones);

    // Forget the simulated body (teleport, respawn, fly mode).
    // The next target snaps it back into place.
    void reset();

    // ── Hits ──────────────────────────────────────────────
    // An impulse (kg·vox/s) landing at a world point. Spread
    // over the nearby points so they all get the same speed
    // change; total momentum is exactly the impulse.
    // totalKg = the whole body with gear: decides stagger vs
    // knockdown.
    void hit(glm::vec3 point, glm::vec3 impulse, float totalKg);

    // ── One physics tick ──────────────────────────────────
    // ground(x, y, z, h, n): the drawn ground's height and slope under a point
    // near y (Settings > Ground: Smooth; false or empty: the voxels are it).
    // Parts lie on it rather than on the voxels' tops (VoxelPhysics::drawnGround)
    using GroundFn = std::function<bool(float, float, float, float&, glm::vec3&)>;
    void step(float dt, const SolidFn& solid, const GroundFn& ground = {});

    // ── Queries ───────────────────────────────────────────
    State state()          const { return st; }
    bool  isLimp()         const { return st == State::Limp; }
    // Limp or getting up: no walking, jumping or dodging
    bool  controlsLocked() const { return st == State::Limp || st == State::Recovering; }
    // getting up, far enough along to roll out of it (a dodge pressed now)
    bool  canRollOut()     const { return st == State::Recovering && timer >= recoverFor * 0.35f; }
    // getting up: how long it takes, how far along (0..1), and
    // whether it lies on its back (then the animation plays the
    // get-up clip, turned to 'upYaw': feet first, head behind)
    float recoverTime()    const { return recoverFor; }
    float recoverProgress() const { return st == State::Recovering ? std::clamp(timer / recoverFor, 0.0f, 1.0f) : 0.0f; }
    bool  gettingUpFaceUp() const { return st == State::Recovering && faceUp; }
    float upYawDeg()       const { return upYaw; }
    float limpTime()       const { return st == State::Limp ? timer : 0.0f; }
    void  rollOut()              { if (canRollOut()) handBack(); }
    bool  simulating()     const { return st != State::Animated || alwaysActive; }
    float strengthNow()    const { return strength; }
    float shownWeight()    const { return renderWeight; }   // how much of the drawn body is the ragdoll (0..1)
    float bodyMass()       const { return totalMass; }
    glm::vec3 point(int i) const { return pos[i]; }
    float     pointRadius(int i) const { return radius[i]; }

    // How far the ragdoll has moved the head from where the
    // animation has it (blended between ticks, faded with the
    // drawn ragdoll). The first-person camera adds this, so a
    // shove jolts the view and a knockdown takes it down too.
    glm::vec3 headOffset(float alpha) const {
        if (!hasTarget || renderWeight <= 0.0f) return glm::vec3(0.0f);
        glm::vec3 h = glm::mix(snap[RP_HEAD], pos[RP_HEAD], alpha);
        return (h - target[RP_HEAD]) * renderWeight;
    }

    // True once, when the body should stand up again
    bool takeStandUp() { bool s = standUp; standUp = false; return s; }

    // Lowest point of the body (its bottom), for placing the
    // capsule under a limp body
    float bottom() const {
        float y = pos[0].y - radius[0];
        for (int i = 1; i < RP_COUNT; i++) y = std::min(y, pos[i].y - radius[i]);
        return y;
    }

    // The skeleton to draw. alpha blends between the last two
    // ticks; animBones is the plain animated skeleton at the
    // drawn position, blended in while the ragdoll hands back.
    // Returns false when the plain animation should be drawn.
    bool renderBones(float alpha, const BoneMats& animBones, BoneMats& out) const;

private:
    // The point at each bone's joint, and the point its part
    // reaches toward (-1: the bone is a cluster, see frames())
    static constexpr int JOINT[BONE_COUNT] = {
        RP_PELVIS, RP_WAIST, RP_NECK,
        RP_SHOULDER_L, RP_ELBOW_L, RP_WRIST_L,
        RP_SHOULDER_R, RP_ELBOW_R, RP_WRIST_R,
        RP_HIP_L, RP_KNEE_L, RP_ANKLE_L,
        RP_HIP_R, RP_KNEE_R, RP_ANKLE_R,
    };
    static constexpr int CHILD[BONE_COUNT] = {
        -1, -1, RP_HEAD,
        RP_ELBOW_L, RP_WRIST_L, RP_HAND_L,
        RP_ELBOW_R, RP_WRIST_R, RP_HAND_R,
        RP_KNEE_L, RP_ANKLE_L, RP_TOE_L,
        RP_KNEE_R, RP_ANKLE_R, RP_TOE_R,
    };
    static constexpr int PARENT[BONE_COUNT] = {
        -1, B_ROOT, B_SPINE,
        B_SPINE, B_SHOULDER_L, B_ELBOW_L,
        B_SPINE, B_SHOULDER_R, B_ELBOW_R,
        B_ROOT, B_HIP_L, B_KNEE_L,
        B_ROOT, B_HIP_R, B_KNEE_R,
    };
    // Joint limits: how far each part may swing from its
    // parent's rest direction (degrees)
    static constexpr float CONE[BONE_COUNT] = {
        0, 65, 55,              // pelvis, torso over pelvis, head over torso
        180, 0, 75,             // shoulder (free), elbow (hinge), wrist
        180, 0, 75,
        115, 0, 45,             // hip, knee (hinge), ankle
        115, 0, 45,
    };

    struct Link { int a, b; float len; };

    State st = State::Animated;
    bool  hasTarget = false, linksBuilt = false, haveModel = false, standUp = false;
    float timer = 0.0f, strength = 1.0f, balance = 1.0f, renderWeight = 0.0f;
    float recoverFor = RECOVER_TIME, upYaw = 0.0f, showPeak = 0.0f;
    bool  faceUp = false;
    // How it lies, as it starts to get up: on its back (chest up)
    // or not, and which way its feet point from its head
    void lyingHow();
    float totalMass = 70.0f;

    std::array<glm::vec3, RP_COUNT> pos{}, old{}, snap{}, target{}, kick{};
    std::array<float, RP_COUNT> mass{}, invMass{}, radius{};
    std::array<glm::vec3, BONE_COUNT> rest{};
    std::array<glm::vec3, RP_COUNT> contact{};   // last contact normal (0 = none)
    BoneMats targetBones{};
    glm::vec3 lastRoot{0};                       // the animated pelvis last tick
    glm::vec3 headLocal{0}, handLocal{0}, toeLocal{0};
    std::vector<Link> links;

public:
    Ragdoll() {
        mass.fill(3.5f);
        invMass.fill(1.0f / 3.5f);
        radius.fill(0.6f);
    }

private:
    // ── Points from a skeleton ────────────────────────────
    void pointsFrom(const BoneMats& B, std::array<glm::vec3, RP_COUNT>& p) const;

    // Fixed lengths, measured from the animated skeleton (the
    // parts are rigid, so any pose gives the same lengths).
    // The pelvis and the chest are each a rigid group of four.
    void buildLinks();

    // ── Frames ────────────────────────────────────────────
    // An orientation for each part, built the same way from
    // the animated points and the simulated points; the
    // difference between the two is how far the ragdoll has
    // turned that part. The pelvis and chest use their four
    // points; every limb is its parent's frame turned the
    // shortest way onto the limb (so twist follows the parent).
    static glm::vec3 safeNorm(glm::vec3 v, glm::vec3 fallback) {
        float l = glm::length(v);
        return l > 1e-6f ? v / l : fallback;
    }
    static glm::mat3 basis(glm::vec3 up, glm::vec3 left);
    // Shortest rotation taking unit vector a onto unit vector b
    static glm::mat3 arc(glm::vec3 a, glm::vec3 b);
    void frames(const std::array<glm::vec3, RP_COUNT>& p, std::array<glm::mat3, BONE_COUNT>& F) const;

    // ── One substep ───────────────────────────────────────
    const GroundFn* groundFn = nullptr;           // (during step)
    void substep(float h, const SolidFn& solid, bool first);

    // Muscles: pull each part back toward its animated angle
    // relative to its parent. Force-limited, so a part made
    // heavy by gear comes back more slowly; the parent takes
    // the equal and opposite push.
    void muscles(float h, const std::array<glm::mat3, BONE_COUNT>& Ft,
                 const std::array<glm::mat3, BONE_COUNT>& Fs);

    // Balance: the core and feet pulled toward the animated body
    // in the world (the "standing up" part of an active body).
    // Arms and head are left to their muscles.
    void balancePull(float h);

    // Joint limits: cones, and hinges for knees and elbows (a
    // knee only bends backward, an elbow only forward)
    void limits(const std::array<glm::mat3, BONE_COUNT>& F);
    // If a is more than maxDeg from r, the direction maxDeg from
    // r toward a
    static bool cone(glm::vec3 r, glm::vec3 a, float maxDeg, glm::vec3& out);

    // ── Collision with the voxels ─────────────────────────
    // Each point is a ball (physics/VoxelBall.h)
    bool collide(int i, const SolidFn& solid, glm::vec3& nOut);

    // ── Helpers ───────────────────────────────────────────
    float poseError() const {
        float e = 0.0f;
        for (int i = 0; i < RP_COUNT; i++) e += glm::length(pos[i] - target[i]);
        return e / RP_COUNT;
    }
    float maxSpeed(float dt) const {
        float v = 0.0f;
        for (int i = 0; i < RP_COUNT; i++) v = std::max(v, glm::length(pos[i] - snap[i]));
        return v / std::max(dt, 1e-6f);
    }
    void handBack();

    // Blend two bone matrices (both scale × rotation + move)
    static glm::mat4 blend(const glm::mat4& a, const glm::mat4& b, float t);
};
