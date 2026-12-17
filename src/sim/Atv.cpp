// Atv.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Atv.h"

auto atvTricks(int& n) -> const AtvTrick* {
    static const AtvTrick T[] = {
        { "Superman",     "Swim_Fwd_Loop",     0.85f, 250, 4.0f },
        { "Can-Can",      "Kick",              0.60f, 150, 1.5f },
        { "No-Hander",    "Celebration",       0.70f, 200, 2.5f },
        { "Heel Clicker", "LiftAir_Idle_Loop", 0.65f, 175, 3.0f },
    };
    n = (int)(sizeof(T) / sizeof(T[0]));
    return T;
}

auto Atv::rotation() const -> glm::mat4 {
        glm::mat4 R(1.0f);
        R = glm::rotate(R, -heading, glm::vec3(0, 1, 0));    // (+x forward, +z right after it)
        R = glm::rotate(R, pitch, glm::vec3(0, 0, 1));       // nose up: +x tips toward +y
        R = glm::rotate(R, roll, glm::vec3(1, 0, 0));        // right side down
        return R;
    }

auto Atv::modelAt(float alpha) const -> glm::mat4 {
        Atv t = *this;
        t.pos = prevPos + (pos - prevPos) * alpha;
        t.heading = prevHeading + (heading - prevHeading) * alpha;
        t.pitch = prevPitch + (pitch - prevPitch) * alpha;
        t.roll = prevRoll + (roll - prevRoll) * alpha;
        return t.model();
    }

auto Atv::place(glm::vec3 feet, float h) -> void {
        pos = feet + glm::vec3(0.0f, WHEEL_R + TRAVEL * 0.55f, 0.0f);
        heading = h; vel = glm::vec3(0.0f);
        pitch = roll = pitchVel = rollVel = yawRate = 0.0f;
        health = MAX_HEALTH; airTime = 0.0f; hopLoad = 0.0f;
        prevPos = pos; prevHeading = heading; prevPitch = pitch; prevRoll = roll;
    }

auto Atv::step(const AtvInput& in, float dt, const World& w) -> void {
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

auto Atv::groundAt(float x, float z, float fromY, const World& w) const -> float {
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

auto Atv::sub(const AtvInput& in, float h, const World& w) -> void {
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

auto Atv::blocked(glm::vec3 p, const World& w) const -> bool {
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
