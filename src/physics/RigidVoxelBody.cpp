// RigidVoxelBody.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "RigidVoxelBody.h"

auto RigidVoxelBody::build(const std::vector<VoxelPiece>& voxels, glm::vec3 push, glm::vec3 pivot, float tip) -> void {
        pieces = voxels;
        occupied.clear();
        for (const VoxelPiece& v : pieces) occupied.insert(key(v.p));
        totalMass = KG_PER_VOXEL * (float)pieces.size();

        // centre of mass (voxel centres)
        c0 = glm::vec3(0.0f);
        for (const VoxelPiece& v : pieces) c0 += glm::vec3(v.p) + 0.5f;
        c0 /= std::max<size_t>(pieces.size(), 1);

        // cluster into cells, growing them until few enough points
        cell = 3;
        for (;;) {
            std::unordered_map<int64_t, std::pair<glm::vec3, int>> cells;
            for (const VoxelPiece& v : pieces) {
                glm::ivec3 c = glm::ivec3(glm::floor(glm::vec3(v.p) / (float)cell));
                auto& e = cells[key(c)];
                e.first += glm::vec3(v.p) + 0.5f;
                e.second++;
            }
            if ((int)cells.size() <= MAX_POINTS || cell >= 12) {
                rest.clear(); mass.clear();
                for (auto& [k, e] : cells) {
                    rest.push_back(e.first / (float)e.second - c0);
                    mass.push_back(KG_PER_VOXEL * e.second);
                }
                break;
            }
            cell++;
        }
        radius = cell * 0.45f;
        boundR = 0.0f;
        for (const VoxelPiece& v : pieces) boundR = std::max(boundR, glm::length(glm::vec3(v.p) + 0.5f - c0));
        boundR += 1.0f;
        const size_t n = rest.size();
        x.resize(n); old.resize(n); contact.assign(n, glm::vec3(0.0f)); weight.assign(n, 1.0f);
        for (size_t i = 0; i < n; i++) x[i] = c0 + rest[i];

        // starting tip: the top moves along 'push' about the cut
        glm::vec3 dir(push.x, 0.0f, push.z);
        float l = glm::length(dir);
        dir = l > 1e-4f ? dir / l : glm::vec3(1, 0, 0);
        old = x;

        // the hinge: turns about a level axis through the cut, so
        // the top goes along 'dir'
        hingeAt = pivot;
        hingeAxis = glm::cross(glm::vec3(0, 1, 0), dir);
        hingeAngle = 0.0f;
        hingeSpin = tip;
        hingeInertia = 0.0f;
        for (size_t i = 0; i < n; i++) {
            glm::vec3 r = c0 + rest[i] - pivot;
            glm::vec3 perp = r - glm::dot(r, hingeAxis) * hingeAxis;
            hingeInertia += mass[i] * (glm::dot(perp, perp) + radius * radius * 0.4f);
        }
        hinged = true;
        c = prevC = c0;
        q = prevQ = glm::quat(1, 0, 0, 0);
        life = stillFor = 0.0f;
        isSettled = false;
    }

auto RigidVoxelBody::step(float dt, const SolidFn& solid) -> void {
        if (isSettled || rest.empty()) return;
        prevC = c; prevQ = q;
        if (hinged) { hingeStep(dt, solid); life += dt; return; }
        const float h = dt / SUBSTEPS;
        const glm::vec3 g(0.0f, -GRAVITY * h * h, 0.0f);
        float moved = 0.0f;
        std::vector<glm::vec3> start = x;
        for (int sub = 0; sub < SUBSTEPS; sub++) {
            for (size_t i = 0; i < x.size(); i++) {
                glm::vec3 v = (x[i] - old[i]) * DAMPING;
                old[i] = x[i];
                x[i] += v + g;
            }
            std::fill(contact.begin(), contact.end(), glm::vec3(0.0f));
            std::fill(weight.begin(), weight.end(), 1.0f);
            for (int it = 0; it < ITERATIONS; it++) {
                for (size_t i = 0; i < x.size(); i++) {
                    glm::vec3 n;
                    if (!collideBall(x[i], radius, solid, n)) continue;
                    contact[i] = n;
                    // friction on positions: this substep's sideways
                    // movement along the surface is undone (sticking)
                    // or cut (sliding), so contact pushes can't
                    // ratchet the body around
                    glm::vec3 d = x[i] - old[i];
                    glm::vec3 dt_ = d - glm::dot(d, n) * n;
                    bool stick = glm::length(dt_) < STICK_SPEED * h;
                    x[i] -= stick ? dt_ : dt_ * FRICTION;
                    if (stick) weight[i] = STUCK_WEIGHT;
                }
                match();
            }
            // Resting: lying on the ground and slow. Contact
            // corrections shared across the rigid shape can feed
            // a slow creep; bleed it away so a log comes to rest.
            {
                int touching = 0;
                float mean = 0.0f;
                for (size_t i = 0; i < x.size(); i++) {
                    if (contact[i] != glm::vec3(0.0f)) touching++;
                    mean += glm::length(x[i] - old[i]);
                }
                mean /= (float)x.size() * h;
                if (touching >= REST_CONTACTS && mean < REST_SPEED)
                    for (size_t i = 0; i < x.size(); i++) old[i] = x[i] - (x[i] - old[i]) * REST_DAMP;
            }
            for (size_t i = 0; i < x.size(); i++) {      // friction where it touches
                glm::vec3 n = contact[i];
                if (n == glm::vec3(0.0f)) continue;
                glm::vec3 v = x[i] - old[i];
                float vn = glm::dot(v, n);
                glm::vec3 vt = v - vn * n;
                vt = glm::length(vt) < STICK_SPEED * h ? glm::vec3(0.0f) : vt * (1.0f - FRICTION);
                v = vt;                                    // no bounce: the push-out is not kept as speed
                old[i] = x[i] - v;
            }
        }
        for (size_t i = 0; i < x.size(); i++) moved = std::max(moved, glm::length(x[i] - start[i]));
        life += dt;

        stillFor = moved / dt < STILL_SPEED ? stillFor + dt : 0.0f;
        if (stillFor >= STILL_TIME || life >= MAX_LIFE) isSettled = true;
    }

auto RigidVoxelBody::setPose(glm::vec3 centre, glm::quat rot) -> void {
        c = prevC = centre;
        q = prevQ = glm::normalize(rot);
        glm::mat3 R = glm::mat3_cast(q);
        for (size_t i = 0; i < x.size(); i++) old[i] = x[i] = c + R * rest[i];
        hinged = false;
        isSettled = true;
        life = MAX_LIFE;
    }

auto RigidVoxelBody::hingeStep(float dt, const SolidFn& solid) -> void {
        const float h = dt / SUBSTEPS;
        float M = 0.0f;
        for (float m : mass) M += m;
        auto place = [&](float angle, std::vector<glm::vec3>& out) {
            glm::mat3 R = glm::mat3_cast(glm::angleAxis(angle, hingeAxis));
            for (size_t i = 0; i < out.size(); i++) out[i] = hingeAt + R * (c0 + rest[i] - hingeAt);
        };
        bool release = false;
        for (int sub = 0; sub < SUBSTEPS && !release; sub++) {
            glm::mat3 R = glm::mat3_cast(glm::angleAxis(hingeAngle, hingeAxis));
            glm::vec3 com = hingeAt + R * (c0 - hingeAt);
            float torque = glm::dot(hingeAxis, glm::cross(com - hingeAt, glm::vec3(0, -GRAVITY * M, 0)));
            hingeSpin += torque / hingeInertia * h;
            hingeAngle += hingeSpin * h;
            place(hingeAngle, x);
            // touching anything away from the cut?
            for (size_t i = 0; i < x.size() && !release; i++) {
                if (glm::length(c0 + rest[i] - hingeAt) < radius + 4.0f) continue;
                glm::vec3 p = x[i], n;
                if (collideBall(p, radius, solid, n)) release = true;
            }
        }
        q = glm::angleAxis(hingeAngle, hingeAxis);
        c = hingeAt + glm::mat3_cast(q) * (c0 - hingeAt);
        // Verlet history = where it was a substep ago, so it keeps
        // its spin when released
        place(hingeAngle - hingeSpin * h, old);
        if (release || std::cos(hingeAngle) < HINGE_BREAK || life > HINGE_TIME) hinged = false;
    }

auto RigidVoxelBody::match() -> void {
        float W = 0.0f;
        glm::vec3 xm(0.0f), rm(0.0f);
        for (size_t i = 0; i < x.size(); i++) {
            float w = mass[i] * weight[i];
            xm += x[i] * w; rm += rest[i] * w; W += w;
        }
        xm /= W; rm /= W;
        glm::mat3 A(0.0f);
        for (size_t i = 0; i < x.size(); i++)
            A += glm::outerProduct(x[i] - xm, rest[i] - rm) * (mass[i] * weight[i]);
        for (int k = 0; k < 12; k++) {
            glm::mat3 R = glm::mat3_cast(q);
            glm::vec3 w = (glm::cross(R[0], A[0]) + glm::cross(R[1], A[1]) + glm::cross(R[2], A[2])) /
                          (std::fabs(glm::dot(R[0], A[0]) + glm::dot(R[1], A[1]) + glm::dot(R[2], A[2])) + 1e-9f);
            float a = glm::length(w);
            if (a < 1e-7f) break;
            q = glm::normalize(glm::angleAxis(a, w / a) * q);
        }
        glm::mat3 R = glm::mat3_cast(q);
        c = xm - R * rm;                 // the body's centre of mass (rest offsets are about it)
        for (size_t i = 0; i < x.size(); i++) x[i] = c + R * rest[i];
    }
