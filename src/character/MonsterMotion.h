#pragma once
// ══════════════════════════════════════════════════════════
// MonsterMotion — weight on top of a monster's clips
// ══════════════════════════════════════════════════════════
// A monster's clips on their own look stiff: the body pivots on the
// spot, slides sideways on forward-walking legs, stands bolt upright
// as it stops and starts, and freezes for every hit. This is the
// layer over them (npcs.toml body.motion; Settings > Characters >
// Monster motion turns it off):
//
//   turn     the drawn body swings round after the way it faces, the
//            chest and head leading; its feet step as it turns
//   legs     the legs point the way it's going (backwards: the walk
//            run backwards) while the chest stays on you
//   lean     it leans into a start, back into a stop, over in a turn
//   loose    head (a mushroom's cap) and arms lag and settle: springs
//   squash   stretched in the air, squashed as it lands
//   flinch   a hit rocks the spine and the body goes on with what it
//            was doing, instead of the whole-body hit clip
//
// On four legs (motion.four: the wolves; Eddie, 2026-12-20: "Wolves are
// stiff too right now") it's the whole body that points the way it goes:
// it banks into its turns and bends along its back, its nose comes up as
// it springs away and dips as it pulls up, it lies along the slope it's
// on, and its neck (`spine`) turns to keep its eyes on you.
//
// Only looks: where it's hit and what it hits go by Npc::facing. The
// same for a server's bodies on a client. Headless (mushroom_test).
// (Claude, 2026-12-20; Eddie: "the mushroom king does not have a good
// enough movement for now. Way too stiff.")
#include "MonsterModel.h"

struct MonsterMotionDef {
    bool  on = false;
    float turn = 10.0f;                 // how briskly it swings round (rad/s of the spring; a swing doubles it)
    float lean = 1.0f, loose = 1.0f, squash = 1.0f, flinch = 1.0f;   // × how much of each
    std::vector<std::string> spine;     // bones from the waist up, sharing the twist and lean
    std::vector<std::string> swing;     // bones that lag (the head, the arms, a tail)
    bool  four = false;                 // on four legs: spine is its neck, and
    std::vector<std::string> back;      // … the bones its back bends along
};

struct MonsterMotionInput {
    glm::vec3 pos{0.0f}, vel{0.0f};     // where it's drawn, vox/s
    glm::vec3 facing{0, 0, 1};
    bool  airborne = false, attacking = false, dead = false;
    float sinceHurt = 99.0f;
    float scale = 1.0f;                 // vox a model unit
    glm::vec2 slope{0.0f};              // (four) the ground's rise over run: along its body, and to its +x side
};

class MonsterMotion {
public:
    void update(const MonsterMotionDef& d, const MonsterMotionInput& in, float dt) {
        const float want = std::atan2(in.facing.x, in.facing.z);
        if (!started || glm::length(in.pos - last.pos) > 20.0f) {      // (new, or carried through a portal: no swinging round)
            *this = MonsterMotion();
            started = true; ang = want; slowVel = in.vel; last = in;
        }
        dt = std::clamp(dt, 0.0f, 0.1f);
        // a fresh hit: the spine rocks back, one side or the other
        if (in.sinceHurt + 1e-4f < last.sinceHurt && !in.dead) {
            side = -side;
            flinchV += glm::vec2(-3.2f, 1.6f * side) * d.flinch;
        }
        // down again: squashed by how fast it was falling
        if (last.airborne && !in.airborne) squashV -= std::clamp(fall * 0.07f, 0.0f, 4.0f) * d.squash;
        fall = in.airborne ? std::max(0.0f, -in.vel.y) : 0.0f;

        const float speed = glm::length(glm::vec2(in.vel.x, in.vel.z));
        float legsWant = 0.0f;
        if (d.four) {
            back = false;
            if (speed > 3.0f && !in.airborne && !in.attacking && !in.dead) legsWant = wrap(std::atan2(in.vel.x, in.vel.z) - ang);
        } else if (speed > 2.0f && !in.airborne && !in.attacking && !in.dead) {
            float rel = wrap(std::atan2(in.vel.x, in.vel.z) - ang);
            back = std::fabs(rel) > (back ? 1.4f : 1.9f);
            if (back) rel = wrap(rel + PI);
            legsWant = std::clamp(rel, -1.2f, 1.2f);
        } else if (speed <= 2.0f) back = false;

        const float was = angle();
        for (float left = dt; left > 1e-6f;) {                        // (small steps: the springs hold at any frame rate)
            const float h = std::min(left, 1.0f / 120.0f); left -= h;
            if (!in.dead) {
                const float w = d.turn * (in.attacking ? 2.0f : 1.0f);
                angV += (w * w * wrap(want - ang) - 2.0f * w * angV) * h;
                ang = wrap(ang + angV * h);
            } else angV = 0.0f;
            if (d.four) legs = wrap(legs + wrap(legsWant - legs) * std::min(1.0f, h * (in.attacking ? 14.0f : 7.0f)));
            else legs += (legsWant - legs) * std::min(1.0f, h * 9.0f);
            slowVel += (in.vel - slowVel) * std::min(1.0f, h * 6.0f);
            spring(flinch.x, flinchV.x, 0.0f, 13.0f, 0.32f, h);
            spring(flinch.y, flinchV.y, 0.0f, 13.0f, 0.32f, h);
            const float air = in.airborne ? std::clamp(std::fabs(in.vel.y) * 0.003f, 0.0f, 0.12f) * d.squash : 0.0f;
            spring(squash, squashV, air, 15.0f, 0.38f, h);
            squash = std::clamp(squash, -0.25f, 0.2f);
        }
        // leaning: the change of speed, and a little of the speed itself
        const glm::vec3 dv = in.vel - slowVel;
        const glm::vec2 a = local(glm::vec2(dv.x, dv.z)), v = local(glm::vec2(in.vel.x, in.vel.z));
        lean = glm::vec2(std::clamp(a.y * 0.016f + v.y * 0.0045f, -0.35f, 0.4f),
                         std::clamp(a.x * 0.014f + angV * speed * 0.0016f, -0.3f, 0.3f)) * d.lean;
        if (d.four) {
            // the body's own way: how fast it comes round, its change of speed along it, the slope under it
            const float rate = dt > 1e-5f ? std::clamp(wrap(angle() - was) / dt, -8.0f, 8.0f) : 0.0f;
            const float ease = std::min(1.0f, dt * 8.0f);
            yaw += (rate - yaw) * ease;
            const float fwdDv = dv.x * std::sin(angle()) + dv.z * std::cos(angle());
            float p = std::clamp(-fwdDv * 0.012f, -0.28f, 0.28f) * d.lean, r = std::clamp(yaw * speed * 0.0022f, -0.32f, 0.32f) * d.lean;
            if (in.airborne) p += -std::clamp(std::atan2(in.vel.y, std::max(speed, 8.0f)) * 0.45f, -0.4f, 0.4f) * d.lean;
            else { p -= std::atan(std::clamp(in.slope.x, -1.0f, 1.0f)); r -= std::atan(std::clamp(in.slope.y, -0.8f, 0.8f)) * 0.7f; }
            if (in.attacking && !in.airborne) r *= 0.4f;
            if (in.dead) { p = -std::atan(std::clamp(in.slope.x, -1.0f, 1.0f)); r = -std::atan(std::clamp(in.slope.y, -1.0f, 1.0f)); }
            tilt += (glm::vec2(p, r) - tilt) * ease;
            curve += (std::clamp(yaw * 0.11f, -0.5f, 0.5f) * d.lean - curve) * ease;
        }
        twist = in.dead ? 0.0f : std::clamp(wrap(want - ang), -0.9f, 0.9f);
        dead = in.dead;
        step = dt;
        last = in;
    }

    // The drawn body's turn about up (radians; 0 looks along +z) and its scale
    float angle() const { return ang + legs; }
    float chest() const { return ang + twist; }                       // … and which way its chest looks
    glm::vec2 leaning() const { return lean; }
    glm::vec3 scale() const { const float y = 1.0f + squash, w = 1.0f / std::sqrt(y); return glm::vec3(w, y, w); }
    bool  backwards() const { return back; }                          // (the walk plays backwards)
    // how fast its feet go for how fast it turns on the spot, vox/s
    float shuffle() const { return std::fabs(angV) > 1.0f && !last.airborne ? std::fabs(angV) * 3.0f : 0.0f; }
    glm::vec2 tilting() const { return tilt; }                        // (four) its nose down, its +x side down
    glm::mat4 root(glm::vec3 at, float sc) const {
        return glm::translate(glm::mat4(1.0f), at) * turned()
             * glm::scale(glm::mat4(1.0f), scale() * sc);
    }

    // The clip's pose, bent: once a frame, after update
    void apply(const MonsterModel& m, const MonsterMotionDef& d, MonsterPose& p) {
        if (p.size() != m.bones.size()) return;
        if (&m != model) { model = &m; ids(d); }
        if (dead) { for (Loose& l : loose) l.on = false; return; }    // (its Death clip as it is)
        std::vector<glm::mat4> g;
        if (d.four) {
            // along the back into the turn (and rocked by a hit), then the neck round to what it's watching
            const glm::vec3 up(0, 1, 0), right(1, 0, 0);
            for (int b : backs) { m.globals(p, g); bend(m, p, g, b, glm::angleAxis((curve + flinch.y * 0.7f) / (float)backs.size(), up)); }
            const float look = std::clamp(wrap(twist - legs - curve), -1.15f, 1.15f) * (std::fabs(wrap(twist - legs)) > 2.4f ? 0.35f : 1.0f);
            gaze += (look - gaze) * std::min(1.0f, step * 9.0f);
            for (int b : spine) { m.globals(p, g); bend(m, p, g, b, glm::angleAxis((gaze + flinch.y * 0.6f) / (float)spine.size(), up) * glm::angleAxis((flinch.x * 1.3f - tilt.x * 0.6f) / (float)spine.size(), right)); }
        } else if (!spine.empty()) {
            // in the root's frame: the legs' turn undone, the head leading the turn, the lean and the flinch
            const float n = (float)spine.size(), c = std::cos(legs), s = std::sin(legs);
            const glm::vec2 l = lean + flinch;                        // x: forward, y: to its +x side, as the chest faces
            const glm::vec3 fwd(-s, 0.0f, c), right(c, 0.0f, s);      // the chest's ways, seen from the turned root
            const glm::quat q = glm::angleAxis((twist - legs) / n, glm::vec3(0, 1, 0))
                              * glm::angleAxis(l.x / n, right) * glm::angleAxis(-l.y / n, fwd);
            for (int b : spine) { m.globals(p, g); bend(m, p, g, b, q); }
        }
        // what hangs loose: each a weight on a spring, beyond its bone's end
        const glm::mat4 R = root(last.pos, last.scale);
        const float L = 6.0f;                                         // vox from the joint to the weight
        for (Loose& l : loose) {
            m.globals(p, g);
            const glm::vec3 joint = glm::vec3(R * g[(size_t)l.bone][3]);
            glm::vec3 dir = l.child >= 0 ? glm::vec3(R * g[(size_t)l.child][3]) - joint : glm::mat3(R) * glm::vec3(0, 1, 0);
            if (glm::length(dir) < 1e-4f) continue;
            dir = glm::normalize(dir);
            const glm::vec3 home = joint + dir * L;
            if (!l.on || glm::length(l.at - home) > 12.0f) { l.on = true; l.at = home; l.vel = last.vel; l.home = home; continue; }
            const glm::vec3 hv = step > 1e-5f ? (home - l.home) / step : glm::vec3(0.0f);
            for (float left = step; left > 1e-6f;) {
                const float h = std::min(left, 1.0f / 120.0f); left -= h;
                const glm::vec3 now = home - hv * left;               // (where the joint carries it, partway through the frame)
                l.vel += ((now - l.at) * (W * W) + (hv * 0.85f - l.vel) * (2.0f * 0.42f * W)) * h;
                l.at += l.vel * h;
            }
            l.home = home;
            glm::vec3 to = l.at - joint;
            if (glm::length(to) < 1e-3f) continue;
            to = glm::normalize(to);
            const glm::vec3 axis = glm::cross(dir, to);
            const float sn = glm::length(axis);
            if (sn < 1e-5f) continue;
            const float a = std::min(std::atan2(sn, glm::dot(dir, to)) * d.loose, 0.38f);
            // the world's axis in the model's frame
            const glm::vec3 ax = glm::normalize(glm::transpose(glm::mat3(turned())) * (axis / sn));
            bend(m, p, g, l.bone, glm::angleAxis(a, ax));
        }
    }

private:
    static constexpr float PI = 3.14159265f, W = 15.0f;               // W: the loose springs, rad/s
    struct Loose { int bone = -1, child = -1; bool on = false; glm::vec3 at{0.0f}, vel{0.0f}, home{0.0f}; };
    const MonsterModel* model = nullptr;
    std::vector<int> spine, backs;
    std::vector<Loose> loose;
    MonsterMotionInput last;
    bool  started = false, back = false, dead = false;
    float ang = 0.0f, angV = 0.0f, legs = 0.0f, twist = 0.0f, side = 1.0f, fall = 0.0f, step = 0.0f;
    float squash = 0.0f, squashV = 0.0f;
    glm::vec2 lean{0.0f}, flinch{0.0f}, flinchV{0.0f};
    glm::vec3 slowVel{0.0f};
    glm::vec2 tilt{0.0f};                                             // (four) pitch, roll
    float yaw = 0.0f, curve = 0.0f, gaze = 0.0f;                      // (four) how fast it's turning, its back's bend, its neck's

    glm::mat4 turned() const {
        return glm::rotate(glm::mat4(1.0f), angle(), glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1.0f), tilt.x, glm::vec3(1, 0, 0))
             * glm::rotate(glm::mat4(1.0f), -tilt.y, glm::vec3(0, 0, 1));
    }
    static float wrap(float a) { return std::remainder(a, 2.0f * PI); }
    static void spring(float& x, float& v, float to, float w, float damp, float h) {
        v += (w * w * (to - x) - 2.0f * damp * w * v) * h; x += v * h;
    }
    // a world x/z way → (to its +x side, forward), as the body faces
    glm::vec2 local(glm::vec2 v) const {
        const float s = std::sin(ang), c = std::cos(ang);
        return { v.x * c - v.y * s, v.x * s + v.y * c };
    }
    static glm::quat rotation(const glm::mat4& m) {
        return glm::normalize(glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2])))));
    }
    // turn bone b (and all it carries) about its own joint by q, given in the model's frame
    static void bend(const MonsterModel& m, MonsterPose& p, const std::vector<glm::mat4>& g, int b, const glm::quat& q) {
        const MonsterModel::Bone& B = m.bones[(size_t)b];
        const glm::quat up = rotation(B.parent >= 0 ? g[(size_t)B.parent] : B.base);
        p[(size_t)b].r = glm::normalize(glm::inverse(up) * q * up * p[(size_t)b].r);
    }
    void ids(const MonsterMotionDef& d) {
        auto find = [&](const std::string& n) { for (size_t i = 0; i < model->bones.size(); i++) if (model->bones[i].name == n) return (int)i; return -1; };
        spine.clear(); loose.clear(); backs.clear();
        for (const std::string& n : d.back) if (int b = find(n); b >= 0) backs.push_back(b);
        for (const std::string& n : d.spine) if (int b = find(n); b >= 0) spine.push_back(b);
        for (const std::string& n : d.swing)
            if (int b = find(n); b >= 0) {
                Loose l; l.bone = b;
                for (size_t i = 0; i < model->bones.size(); i++) if (model->bones[i].parent == b) { l.child = (int)i; break; }
                loose.push_back(l);
            }
    }
};
