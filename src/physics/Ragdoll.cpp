// Ragdoll.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Ragdoll.h"

auto Ragdoll::setModel(const CharacterModel& m) -> void {
        float s = m.heightIn / 67.4f;
        float headH = m.heightIn - m.rootHeight - m.bones[B_SPINE].offset.y - m.bones[B_HEAD].offset.y;
        glm::vec3 head(0.0f, headH * 0.5f, 0.0f);
        glm::vec3 hand(0.0f, -2.5f * s, 0.0f);
        glm::vec3 toe(0.0f, -m.footHeight * 0.6f, 4.5f * s);
        if (head != headLocal || hand != handLocal || toe != toeLocal) linksBuilt = false;
        headLocal = head; handLocal = hand; toeLocal = toe;

        auto dir = [](glm::vec3 v) { float l = glm::length(v); return l > 1e-5f ? v / l : glm::vec3(0, -1, 0); };
        rest[B_HEAD]       = dir(headLocal);
        rest[B_SHOULDER_L] = dir(m.bones[B_ELBOW_L].offset);
        rest[B_ELBOW_L]    = dir(m.bones[B_WRIST_L].offset);
        rest[B_WRIST_L]    = dir(handLocal);
        rest[B_SHOULDER_R] = dir(m.bones[B_ELBOW_R].offset);
        rest[B_ELBOW_R]    = dir(m.bones[B_WRIST_R].offset);
        rest[B_WRIST_R]    = dir(handLocal);
        rest[B_HIP_L]      = dir(m.bones[B_KNEE_L].offset);
        rest[B_KNEE_L]     = dir(m.bones[B_ANKLE_L].offset);
        rest[B_ANKLE_L]    = dir(toeLocal);
        rest[B_HIP_R]      = dir(m.bones[B_KNEE_R].offset);
        rest[B_KNEE_R]     = dir(m.bones[B_ANKLE_R].offset);
        rest[B_ANKLE_R]    = dir(toeLocal);

        // collision sizes, in voxels, scaled with the body
        const float R[RP_COUNT] = {
            1.5f, 1.4f, 0.9f, 1.25f,
            0.8f, 0.6f, 0.5f, 0.5f,
            0.8f, 0.6f, 0.5f, 0.5f,
            0.9f, 0.7f, 0.5f, 0.45f,
            0.9f, 0.7f, 0.5f, 0.45f,
        };
        for (int i = 0; i < RP_COUNT; i++) radius[i] = R[i] * s * (m.worldScale / 0.25f);
        haveModel = true;
    }

auto Ragdoll::setMass(const BodyMass& bm) -> void {
        mass.fill(0.0f);
        auto put = [&](int p, float kg) { mass[p] += kg; };
        auto seg = [&](int s) { return bm.segment(s); };
        put(RP_HEAD, seg(SEG_HEAD));
        float th = seg(SEG_THORAX);
        put(RP_WAIST, th * 0.35f); put(RP_NECK, th * 0.15f);
        put(RP_SHOULDER_L, th * 0.25f); put(RP_SHOULDER_R, th * 0.25f);
        float pv = seg(SEG_PELVIS);
        put(RP_PELVIS, pv * 0.5f); put(RP_HIP_L, pv * 0.25f); put(RP_HIP_R, pv * 0.25f);
        for (int side = 0; side < 2; side++) {
            int o = side * 3;                 // segment offset (L then R)
            int sh = side ? RP_SHOULDER_R : RP_SHOULDER_L;
            float ua = seg(SEG_UPPER_ARM_L + o), fa = seg(SEG_FOREARM_L + o), ha = seg(SEG_HAND_L + o);
            put(sh, ua * 0.5f);     put(sh + 1, ua * 0.5f + fa * 0.5f);
            put(sh + 2, fa * 0.5f + ha * 0.3f); put(sh + 3, ha * 0.7f);
            int hp = side ? RP_HIP_R : RP_HIP_L;
            float tg = seg(SEG_THIGH_L + o), sk = seg(SEG_SHANK_L + o), ft = seg(SEG_FOOT_L + o);
            put(hp, tg * 0.5f);     put(hp + 1, tg * 0.5f + sk * 0.5f);
            put(hp + 2, sk * 0.5f + ft * 0.4f); put(hp + 3, ft * 0.6f);
        }
        totalMass = 0.0f;
        for (int i = 0; i < RP_COUNT; i++) {
            mass[i] = std::max(mass[i], 0.05f);
            invMass[i] = 1.0f / mass[i];
            totalMass += mass[i];
        }
    }

auto Ragdoll::setTarget(const BoneMats& bones) -> void {
        if (!haveModel) return;
        targetBones = bones;
        pointsFrom(bones, target);
        if (!hasTarget) {
            pos = old = snap = target;
            lastRoot = target[RP_PELVIS];
            hasTarget = true;
        }
        if (!linksBuilt) buildLinks();
    }

auto Ragdoll::reset() -> void {
        stayDown = false;
        st = State::Animated;
        hasTarget = false;
        renderWeight = 0.0f;
        kick.fill(glm::vec3(0.0f));
        standUp = false;
    }

auto Ragdoll::hit(glm::vec3 point, glm::vec3 impulse, float totalKg) -> void {
        if (!hasTarget) return;
        float dv = glm::length(impulse) / std::max(totalKg, 1.0f);
        if (st == State::Animated || st == State::Reacting) {
            if (dv >= KNOCKDOWN_DV) {
                st = State::Limp;
                timer = 0.0f;
            } else if (hitPhysics == HitPhysics::Off) {
                return;                         // the animation shows it
            } else if (hitPhysics == HitPhysics::Light) {
                float f = std::clamp(dv / KNOCKDOWN_DV, 0.0f, 1.0f);
                float k = std::clamp(1.0f - 0.5f * f, LIGHT_STRENGTH, 0.95f);
                strength = std::min(strength, k);
                balance  = std::min(balance, k);
                // (a hit on a hit: never less shown than now)
                showPeak = std::min(LIGHT_SHOW, std::max(renderWeight, LIGHT_SHOW * (0.35f + 0.65f * f)));
                renderWeight = showPeak;
                st = State::Reacting;
                timer = 0.0f;
            } else {
                st = State::Reacting;
                timer = 0.0f;
                float k = std::clamp(1.0f - 1.2f * dv / KNOCKDOWN_DV, 0.1f, 0.8f);
                strength = std::min(strength, k);
                balance  = std::min(balance, k * k);   // balance is lost faster than strength
                renderWeight = 1.0f;
            }
            if (st == State::Limp) renderWeight = 1.0f;
        } else if (st == State::Recovering && dv >= KNOCKDOWN_DV * 0.5f) {
            st = State::Limp;               // knocked back down while getting up
            timer = 0.0f;
        }
        float denom = 0.0f;
        std::array<float, RP_COUNT> w{};
        for (int i = 0; i < RP_COUNT; i++) {
            glm::vec3 d = pos[i] - point;
            w[i] = std::exp(-glm::dot(d, d) / (HIT_SPREAD * HIT_SPREAD));
            denom += mass[i] * w[i];
        }
        if (denom < 1e-6f) {                // far from every point: push the whole body
            for (int i = 0; i < RP_COUNT; i++) w[i] = 1.0f;
            denom = totalMass;
        }
        for (int i = 0; i < RP_COUNT; i++) kick[i] += impulse * (w[i] / denom);
    }

auto Ragdoll::step(float dt, const SolidFn& solid, const GroundFn& ground) -> void {
        groundFn = ground ? &ground : nullptr;
        if (!hasTarget || !linksBuilt) return;
        snap = pos;
        const float h = dt / SUBSTEPS;

        switch (st) {
        case State::Animated:
            if (!alwaysActive) {
                old = pos;
                pos = target;                     // follow the animation exactly
                lastRoot = target[RP_PELVIS];
                renderWeight = std::max(0.0f, renderWeight - dt / FADE_TIME);
                return;
            }
            strength = balance = 1.0f;
            renderWeight = 1.0f;
            break;
        case State::Reacting: {
            timer += dt;
            float k = 1.0f - std::exp(-dt * REACT_RECOVER);
            strength += (1.0f - strength) * k;
            balance  += (1.0f - balance) * k;
            if (renderWeight < 1.0f) {          // light: the jolt fades out of the drawn body
                float t = std::clamp(timer / LIGHT_FADE, 0.0f, 1.0f);
                renderWeight = showPeak * (1.0f - t * t * (3.0f - 2.0f * t));
            }
            break;
        }
        case State::Limp:
            timer += dt;
            strength = LIMP_TONE;
            balance  = 0.0f;
            break;
        case State::Recovering: {
            timer += dt;
            float t = std::clamp(timer / recoverFor, 0.0f, 1.0f);
            strength = LIMP_TONE + (1.0f - LIMP_TONE) * t;
            balance  = t;
            // off its back the animation gets up by itself (the get-up
            // clip): hand the drawn body to it in the first half
            float r = faceUp ? std::min(1.0f, t * 2.2f) : t;
            renderWeight = 1.0f - r * r * (3.0f - 2.0f * r);
            break;
        }
        }

        // Staggering (or always active), the body is still on its
        // own feet: it rides along with the animated body's
        // movement (running, jumping) and the hit is a wobble on
        // top. Limp, it is on its own.
        if (st == State::Reacting || st == State::Animated) {
            glm::vec3 d = target[RP_PELVIS] - lastRoot;
            for (int i = 0; i < RP_COUNT; i++) { pos[i] += d; old[i] += d; snap[i] += d; }
        }
        lastRoot = target[RP_PELVIS];

        for (int sub = 0; sub < SUBSTEPS; sub++) substep(h, solid, sub == 0);

        // ── State changes ─────────────────────────────────
        if (st == State::Reacting) {
            if ((timer > 0.5f && strength > 0.95f && poseError() < 0.4f) || timer > 2.5f)
                handBack();
        } else if (st == State::Limp) {
            if (stayDown) {
                // dead: lies where it falls
            } else if ((timer > LIMP_MIN && maxSpeed(dt) < SETTLED_SPEED) || timer > LIMP_MAX) {
                st = State::Recovering;
                timer = 0.0f;
                standUp = true;                 // physics puts the capsule back on its feet
                lyingHow();
            }
        } else if (st == State::Recovering) {
            if (timer >= recoverFor) handBack();
        } else if (st == State::Animated && alwaysActive) {
            // nothing: stays simulated
        }
    }

auto Ragdoll::renderBones(float alpha, const BoneMats& animBones, BoneMats& out) const -> bool {
        if (!hasTarget || !linksBuilt || renderWeight <= 0.0f) return false;
        std::array<glm::vec3, RP_COUNT> q;
        for (int i = 0; i < RP_COUNT; i++) q[i] = glm::mix(snap[i], pos[i], alpha);
        std::array<glm::mat3, BONE_COUNT> Fq, Ft;
        frames(q, Fq);
        frames(target, Ft);
        for (int b = 0; b < BONE_COUNT; b++) {
            int j = JOINT[b];
            glm::mat3 R = Fq[b] * glm::transpose(Ft[b]);
            glm::mat4 M = glm::translate(glm::mat4(1.0f), q[j]) * glm::mat4(R) *
                          glm::translate(glm::mat4(1.0f), -target[j]) * targetBones[b];
            out[b] = renderWeight >= 1.0f ? M : blend(animBones[b], M, renderWeight);
        }
        return true;
    }

auto Ragdoll::lyingHow() -> void {
        glm::vec3 up = pos[RP_NECK] - pos[RP_PELVIS];
        glm::vec3 left = pos[RP_SHOULDER_L] - pos[RP_SHOULDER_R];
        glm::vec3 fwd = glm::cross(left, up);          // model X left, Y up: X × Y = Z, the chest's front
        float n = glm::length(fwd);
        faceUp = n > 1e-4f && fwd.y / n > 0.3f;
        glm::vec3 feet = pos[RP_PELVIS] - pos[RP_HEAD];
        feet.y = 0.0f;
        if (glm::length(feet) < 1e-3f) faceUp = false;
        else upYaw = glm::degrees(std::atan2(feet.z, feet.x));
        recoverFor = faceUp ? RECOVER_FACE_UP : RECOVER_TIME;
    }

auto Ragdoll::pointsFrom(const BoneMats& B, std::array<glm::vec3, RP_COUNT>& p) const -> void {
        auto J = [&](int b) { return glm::vec3(B[b][3]); };
        auto at = [&](int b, glm::vec3 local) { return glm::vec3(B[b] * glm::vec4(local, 1.0f)); };
        p[RP_PELVIS] = J(B_ROOT);  p[RP_WAIST] = J(B_SPINE);
        p[RP_NECK]   = J(B_HEAD);  p[RP_HEAD]  = at(B_HEAD, headLocal);
        p[RP_SHOULDER_L] = J(B_SHOULDER_L); p[RP_ELBOW_L] = J(B_ELBOW_L);
        p[RP_WRIST_L] = J(B_WRIST_L);       p[RP_HAND_L]  = at(B_WRIST_L, handLocal);
        p[RP_SHOULDER_R] = J(B_SHOULDER_R); p[RP_ELBOW_R] = J(B_ELBOW_R);
        p[RP_WRIST_R] = J(B_WRIST_R);       p[RP_HAND_R]  = at(B_WRIST_R, handLocal);
        p[RP_HIP_L] = J(B_HIP_L);   p[RP_KNEE_L] = J(B_KNEE_L);
        p[RP_ANKLE_L] = J(B_ANKLE_L); p[RP_TOE_L] = at(B_ANKLE_L, toeLocal);
        p[RP_HIP_R] = J(B_HIP_R);   p[RP_KNEE_R] = J(B_KNEE_R);
        p[RP_ANKLE_R] = J(B_ANKLE_R); p[RP_TOE_R] = at(B_ANKLE_R, toeLocal);
    }

auto Ragdoll::buildLinks() -> void {
        links.clear();
        auto add = [&](int a, int b) { links.push_back({ a, b, glm::length(target[a] - target[b]) }); };
        const int pel[4] = { RP_PELVIS, RP_WAIST, RP_HIP_L, RP_HIP_R };
        const int tor[4] = { RP_WAIST, RP_NECK, RP_SHOULDER_L, RP_SHOULDER_R };
        for (int i = 0; i < 4; i++)
            for (int j = i + 1; j < 4; j++) { add(pel[i], pel[j]); add(tor[i], tor[j]); }
        add(RP_NECK, RP_HEAD);
        for (int b = 0; b < BONE_COUNT; b++)
            if (CHILD[b] >= 0 && b != B_HEAD) add(JOINT[b], CHILD[b]);
        linksBuilt = true;
    }

auto Ragdoll::basis(glm::vec3 up, glm::vec3 left) -> glm::mat3 {
        glm::vec3 y = safeNorm(up, glm::vec3(0, 1, 0));
        glm::vec3 x = left - glm::dot(left, y) * y;
        x = safeNorm(x, std::fabs(y.x) < 0.9f ? glm::normalize(glm::cross(y, glm::vec3(0, 0, 1)))
                                               : glm::normalize(glm::cross(y, glm::vec3(1, 0, 0))));
        return glm::mat3(x, y, glm::cross(x, y));
    }

auto Ragdoll::arc(glm::vec3 a, glm::vec3 b) -> glm::mat3 {
        float c = glm::dot(a, b);
        if (c > 0.99999f) return glm::mat3(1.0f);
        if (c < -0.99999f) {
            glm::vec3 axis = std::fabs(a.x) < 0.9f ? glm::cross(a, glm::vec3(1, 0, 0)) : glm::cross(a, glm::vec3(0, 1, 0));
            return glm::mat3_cast(glm::angleAxis(3.14159265f, glm::normalize(axis)));
        }
        glm::vec3 axis = glm::cross(a, b);
        glm::quat q(1.0f + c, axis.x, axis.y, axis.z);
        return glm::mat3_cast(glm::normalize(q));
    }

auto Ragdoll::frames(const std::array<glm::vec3, RP_COUNT>& p, std::array<glm::mat3, BONE_COUNT>& F) const -> void {
        F[B_ROOT]  = basis(p[RP_WAIST] - p[RP_PELVIS], p[RP_HIP_L] - p[RP_HIP_R]);
        F[B_SPINE] = basis(p[RP_NECK] - p[RP_WAIST], p[RP_SHOULDER_L] - p[RP_SHOULDER_R]);
        for (int b = B_HEAD; b < BONE_COUNT; b++) {     // parents come first in Bone order
            const glm::mat3& Fp = F[PARENT[b]];
            glm::vec3 a = safeNorm(p[CHILD[b]] - p[JOINT[b]], Fp * rest[b]);
            F[b] = arc(Fp * rest[b], a) * Fp;
        }
    }

auto Ragdoll::substep(float h, const SolidFn& solid, bool first) -> void {
        // integrate: Verlet, with gravity and the hits waiting
        const glm::vec3 g(0.0f, -GRAVITY * h * h, 0.0f);
        const float vmax = MAX_SPEED * h;
        for (int i = 0; i < RP_COUNT; i++) {
            glm::vec3 v = (pos[i] - old[i]) * DAMPING;
            if (first) { v += kick[i] * invMass[i] * h; kick[i] = glm::vec3(0.0f); }
            float l = glm::length(v);
            if (l > vmax) v *= vmax / l;
            old[i] = pos[i];
            pos[i] += v + g;
        }

        std::array<glm::mat3, BONE_COUNT> Ft, Fs;
        frames(target, Ft);
        frames(pos, Fs);
        muscles(h, Ft, Fs);
        balancePull(h);

        contact.fill(glm::vec3(0.0f));
        for (int it = 0; it < ITERATIONS; it++) {
            for (const Link& L : links) {
                glm::vec3 d = pos[L.b] - pos[L.a];
                float len = glm::length(d);
                if (len < 1e-6f) continue;
                float wsum = invMass[L.a] + invMass[L.b];
                glm::vec3 corr = d * ((len - L.len) / (len * wsum));
                pos[L.a] += corr * invMass[L.a];
                pos[L.b] -= corr * invMass[L.b];
            }
            frames(pos, Fs);
            limits(Fs);
            for (int i = 0; i < RP_COUNT; i++) {
                glm::vec3 n;
                if (collide(i, solid, n)) contact[i] = n;
            }
        }

        // friction: points touching the ground lose sliding speed
        // and stop moving into the surface
        for (int i = 0; i < RP_COUNT; i++) {
            glm::vec3 n = contact[i];
            if (n == glm::vec3(0.0f)) continue;
            glm::vec3 v = pos[i] - old[i];
            float vn = glm::dot(v, n);
            glm::vec3 vt = v - vn * n;
            v = std::max(vn, 0.0f) * n + vt * (1.0f - FRICTION);
            old[i] = pos[i] - v;
        }
    }

auto Ragdoll::muscles(float h, const std::array<glm::mat3, BONE_COUNT>& Ft,
                 const std::array<glm::mat3, BONE_COUNT>& Fs) -> void {
        if (strength <= 0.0f) return;
        const float gain = MUSCLE_GAIN * strength;
        const float maxF = MUSCLE_FORCE * strength * h * h;
        auto drive = [&](int c, int j, glm::vec3 want) {
            glm::vec3 d = (want - pos[c]) * gain;
            float lim = maxF * invMass[c], l = glm::length(d);
            if (l > lim) d *= lim / l;
            pos[c] += d;
            pos[j] -= d * (mass[c] * invMass[j]);
        };
        // the chest over the pelvis
        {
            glm::mat3 R = Fs[B_ROOT] * glm::transpose(Ft[B_ROOT]);
            for (int c : { RP_NECK, RP_SHOULDER_L, RP_SHOULDER_R })
                drive(c, RP_WAIST, pos[RP_WAIST] + R * (target[c] - target[RP_WAIST]));
        }
        // the head and limbs over their parents
        for (int b = B_HEAD; b < BONE_COUNT; b++) {
            int p = PARENT[b], j = JOINT[b], c = CHILD[b];
            glm::mat3 R = Fs[p] * glm::transpose(Ft[p]);
            drive(c, j, pos[j] + R * (target[c] - target[j]));
        }
    }

auto Ragdoll::balancePull(float h) -> void {
        if (balance <= 0.0f) return;
        static constexpr int CORE[] = { RP_PELVIS, RP_WAIST, RP_NECK, RP_SHOULDER_L, RP_SHOULDER_R,
                                        RP_HIP_L, RP_HIP_R, RP_KNEE_L, RP_KNEE_R,
                                        RP_ANKLE_L, RP_ANKLE_R, RP_TOE_L, RP_TOE_R };
        const float lim = BALANCE_ACCEL * balance * h * h;
        for (int i : CORE) {
            glm::vec3 d = (target[i] - pos[i]) * (BALANCE_GAIN * balance);
            float l = glm::length(d);
            if (l > lim) d *= lim / l;
            pos[i] += d;
        }
    }

auto Ragdoll::limits(const std::array<glm::mat3, BONE_COUNT>& F) -> void {
        auto place = [&](int c, int j, glm::vec3 dir) {
            float len = glm::length(pos[c] - pos[j]);
            glm::vec3 want = pos[j] + dir * len;
            glm::vec3 d = want - pos[c];
            float wsum = invMass[c] + invMass[j];
            pos[c] += d * (invMass[c] / wsum);
            pos[j] -= d * (invMass[j] / wsum);
        };
        // chest over pelvis: the neck's direction from the waist
        {
            glm::vec3 up = F[B_ROOT][1];
            glm::vec3 a = safeNorm(pos[RP_NECK] - pos[RP_WAIST], up);
            glm::vec3 dir;
            if (cone(up, a, CONE[B_SPINE], dir)) place(RP_NECK, RP_WAIST, dir);
        }
        for (int b = B_HEAD; b < BONE_COUNT; b++) {
            int j = JOINT[b], c = CHILD[b];
            const glm::mat3& Fp = F[PARENT[b]];
            glm::vec3 r = Fp * rest[b];
            glm::vec3 a = safeNorm(pos[c] - pos[j], r);
            bool knee  = b == B_KNEE_L || b == B_KNEE_R;
            bool elbow = b == B_ELBOW_L || b == B_ELBOW_R;
            if (knee || elbow) {
                // in the parent's frame: rest points down (-y),
                // +z is forward, +x to the body's left
                glm::vec3 l = glm::transpose(Fp) * a;
                glm::vec3 k = l;
                if (knee)  { k.z = std::min(k.z, 0.1f);  k.x = std::clamp(k.x, -0.2f, 0.2f); k.y = std::min(k.y, 0.85f); }
                else       { k.z = std::max(k.z, -0.1f); k.x = std::clamp(k.x, -0.3f, 0.3f); k.y = std::min(k.y, 0.9f); }
                if (k != l) place(c, j, Fp * safeNorm(k, glm::vec3(0, -1, 0)));
            } else if (CONE[b] < 180.0f) {
                glm::vec3 dir;
                if (cone(r, a, CONE[b], dir)) place(c, j, dir);
            }
        }
    }

auto Ragdoll::cone(glm::vec3 r, glm::vec3 a, float maxDeg, glm::vec3& out) -> bool {
        float c = std::clamp(glm::dot(r, a), -1.0f, 1.0f);
        float maxRad = glm::radians(maxDeg);
        if (std::acos(c) <= maxRad) return false;
        glm::vec3 axis = glm::cross(r, a);
        float l = glm::length(axis);
        if (l < 1e-6f) axis = std::fabs(r.x) < 0.9f ? glm::cross(r, glm::vec3(1, 0, 0)) : glm::cross(r, glm::vec3(0, 1, 0));
        out = glm::mat3_cast(glm::angleAxis(maxRad, glm::normalize(axis))) * r;
        return true;
    }

auto Ragdoll::collide(int i, const SolidFn& solid, glm::vec3& nOut) -> bool {
        bool hit = collideBall(pos[i], radius[i], solid, nOut);
        // the drawn ground: a part that's sunk below the skin comes up onto it
        // (only near solid ground: the question costs a few hundred voxels)
        if (groundFn && *groundFn) {
            const glm::vec3 p = pos[i];
            const float r = radius[i];
            const int gx = (int)std::floor(p.x), gz = (int)std::floor(p.z), gy = (int)std::floor(p.y - r - 1.0f);
            if (solid(gx, gy, gz) || solid(gx, gy + 1, gz)) {
                float gh = 0.0f; glm::vec3 gn(0.0f, 1.0f, 0.0f);
                if ((*groundFn)(p.x, p.y - r, p.z, gh, gn) && p.y - r < gh) {
                    pos[i].y = gh + r;
                    nOut = glm::length(gn) > 0.5f ? gn : glm::vec3(0.0f, 1.0f, 0.0f);
                    hit = true;
                }
            }
        }
        return hit;
    }

auto Ragdoll::handBack() -> void {
        st = State::Animated;
        timer = 0.0f;
        strength = balance = 1.0f;
        // renderWeight fades to 0 over FADE_TIME (step), unless
        // the ragdoll stays active
    }

auto Ragdoll::blend(const glm::mat4& a, const glm::mat4& b, float t) -> glm::mat4 {
        float sa = glm::length(glm::vec3(a[0])), sb = glm::length(glm::vec3(b[0]));
        glm::quat qa = glm::quat_cast(glm::mat3(a) / std::max(sa, 1e-6f));
        glm::quat qb = glm::quat_cast(glm::mat3(b) / std::max(sb, 1e-6f));
        glm::quat q = glm::slerp(qa, qb, t);
        float s = sa + (sb - sa) * t;
        glm::mat4 m = glm::mat4(glm::mat3_cast(q) * s);
        m[3] = glm::vec4(glm::mix(glm::vec3(a[3]), glm::vec3(b[3]), t), 1.0f);
        return m;
    }
