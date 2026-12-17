#pragma once
#include "VoxelBall.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// ══════════════════════════════════════════════════════════
// RigidVoxelBody — a loose, heavy piece of voxels (a felled tree)
// ══════════════════════════════════════════════════════════
// Made from voxels taken out of the world. Simulated as a few
// dozen to ~160 weighted balls (each standing for a 3×3×3 or
// larger cell of voxels) that are integrated, pushed out of the
// voxel world, then snapped back into the body's exact shape at
// the best-fitting rotation ("shape matching"). So it falls,
// tips over, hits the ground and rolls like one rigid thing,
// and stays stable on any terrain.
//
// Its voxels never change while it moves: it is drawn from its
// original voxels with transform(), and occupies() says whether
// a world point is inside it (so bodies, the axe and dropped
// items can touch it). Once still it sleeps until woken; it
// stays a loose object for good (it is never written back into
// the world's voxels).
//
// Units: voxels, seconds, kilograms. Headless.
struct VoxelPiece {
    glm::ivec3 p;      // where the voxel was in the world
    uint16_t   id;     // its block
};

class RigidVoxelBody {
public:
    // ── Tuning ────────────────────────────────────────────
    static constexpr float KG_PER_VOXEL = 0.6f;     // a 4-inch cube of green wood
    static constexpr float GRAVITY      = 80.0f;    // vox/s², as the ragdoll
    static constexpr int   SUBSTEPS     = 2;
    static constexpr int   ITERATIONS   = 3;
    static constexpr float DAMPING      = 0.998f;   // per substep
    static constexpr float FRICTION     = 0.5f;     // sliding speed lost per substep on contact
    static constexpr float STICK_SPEED  = 3.0f;     // vox/s: slower sliding than this stops dead (static friction)
    static constexpr int   MAX_POINTS   = 160;
    static constexpr int   REST_CONTACTS = 3;       // points touching before rest damping applies
    static constexpr float REST_SPEED   = 1e6f;     // grounded bodies are always damped: a heavy log lands with a thud
    static constexpr float REST_DAMP    = 0.92f;    // speed kept per substep while resting
    static constexpr float STUCK_WEIGHT = 30.0f;    // how much more a point held by friction counts in the fit
    // The hinge: the uncut wood at the base holds the cut to the
    // stump while the tree tips, so it rotates over its base
    // instead of spinning free; it breaks once the trunk leans
    // past HINGE_BREAK (cos of the angle from upright), touches
    // the ground away from the cut, or after HINGE_TIME, and the
    // log is free
    static constexpr float HINGE_BREAK  = 0.26f;    // ~75°
    static constexpr float HINGE_TIME   = 3.0f;
    static constexpr float STILL_SPEED  = 1.2f;     // vox/s
    static constexpr float STILL_TIME   = 0.6f;     // s still before it counts as settled
    static constexpr float MAX_LIFE     = 15.0f;    // s, settles regardless

    // Build from voxels. push: the way it should tip (only the
    // horizontal part counts); pivot: where it is cut (it tips
    // over this point); tip: starting angular speed, rad/s.
    void build(const std::vector<VoxelPiece>& voxels, glm::vec3 push, glm::vec3 pivot, float tip = 0.6f);

    // One physics tick
    void step(float dt, const SolidFn& solid);

    // ── Queries ───────────────────────────────────────────
    bool  settled()  const { return isSettled; }
    float massKg()   const { return totalMass; }
    float age()      const { return life; }
    const std::vector<VoxelPiece>& voxels() const { return pieces; }
    size_t    pointCount()        const { return x.size(); }
    glm::vec3 point(size_t i)     const { return x[i]; }
    float     pointRadius()       const { return radius; }
    float     pointMass(size_t i) const { return mass[i]; }
    glm::vec3 pointVelocity(size_t i, float dt) const { return (x[i] - old[i]) * (float)SUBSTEPS / dt; }

    // Original world coordinates → where they are now; alpha
    // blends between the last two ticks (for drawing)
    glm::mat4 transform(float alpha = 1.0f) const {
        glm::vec3 cc = glm::mix(prevC, c, alpha);
        glm::quat qq = glm::slerp(prevQ, q, alpha);
        return glm::translate(glm::mat4(1.0f), cc) * glm::mat4_cast(qq) * glm::translate(glm::mat4(1.0f), -c0);
    }
    // Where the body's own "up" (the trunk) points now
    glm::vec3 axisUp() const { return glm::mat3_cast(q) * glm::vec3(0, 1, 0); }

    // Is world point p inside one of the body's voxels?
    bool occupies(glm::vec3 p) const {
        glm::vec3 d = p - c;
        if (glm::dot(d, d) > boundR * boundR) return false;
        glm::vec3 local = glm::transpose(glm::mat3_cast(q)) * d + c0;
        return occupied.count(key(glm::ivec3(glm::floor(local)))) > 0;
    }
    float     boundRadius() const { return boundR; }
    glm::vec3 centre()      const { return c; }
    glm::quat rotation()    const { return q; }
    bool      isHinged()    const { return hinged; }

    // Put it at a pose and let it sleep (loading a save)
    void setPose(glm::vec3 centre, glm::quat rot);

    // Wake a sleeping body (something it rested on is gone)
    void wake() {
        if (!isSettled) return;
        isSettled = false;
        stillFor = 0.0f;
        life = HINGE_TIME + 0.01f;
    }

private:
    std::vector<VoxelPiece> pieces;
    std::unordered_set<int64_t> occupied;
    std::vector<glm::vec3> rest, x, old, contact;
    std::vector<float> mass, weight;
    glm::vec3 c0{0}, c{0}, prevC{0};
    glm::quat q{1, 0, 0, 0}, prevQ{1, 0, 0, 0};
    float totalMass = 0.0f, radius = 1.0f, life = 0.0f, stillFor = 0.0f, boundR = 1.0f;
    int   cell = 3;
    bool  isSettled = false;
    bool  hinged = false;
    glm::vec3 hingeAt{0}, hingeAxis{1, 0, 0};
    float hingeAngle = 0.0f, hingeSpin = 0.0f, hingeInertia = 1.0f;

    static int64_t key(glm::ivec3 p) {
        return ((int64_t)(p.x & 0x1FFFFF) << 42) | ((int64_t)(p.y & 0x1FFFFF) << 21) | (int64_t)(p.z & 0x1FFFFF);
    }

    // The hinged phase: the tree turns about the cut as one piece,
    // sped up by gravity's pull on its centre of mass (torque /
    // moment of inertia about the hinge). Released, with the
    // motion it has, once it leans past HINGE_BREAK, something
    // away from the cut touches the world, or HINGE_TIME passes.
    void hingeStep(float dt, const SolidFn& solid);

    // Shape matching: move the points onto the body's shape at
    // the rotation that best fits where they are (Müller et al.,
    // "A Robust Method to Extract the Rotational Part of
    // Deformations", 2016). Weighted by mass, and points held
    // by friction count much more, so the fit keeps them put.
    void match();
};
