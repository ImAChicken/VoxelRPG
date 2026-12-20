#pragma once
// ══════════════════════════════════════════════════════════
// MonsterAnimator — which of a monster's own clips plays
// ══════════════════════════════════════════════════════════
// A monster (character/MonsterModel.h) moves with the clips it came
// with, picked from what its body is doing: dead, just hit, attacking,
// in the air, walking or running, standing. A new clip fades in over
// the old one. Headless (the renderer and tests use it).
// (Claude, 2026-11-22: the mushroom monsters)
#include "MonsterModel.h"
#include "MonsterMotion.h"

// The clips a monster plays, by name (npcs.toml body.clips; a name
// the model doesn't have: that part falls back as noted)
struct MonsterClipNames {
    std::string idle = "Idle", walk = "Walk", run = "Run", jump = "Jump";
    std::string attack = "Bite_Front", attack2;      // attack2: a second attack, if any
    std::string cast;                                 // a spell cast (npcs.toml casts), if it has a clip for it
    std::string hit = "HitRecieve", death = "Death";
    std::vector<std::string> calm;                    // standing about out of a fight: now and then one of these in place of idle
    std::string wary;                                 // standing in a fight (a snarl, its head low)
    float walkSpeed = 10.0f;                          // vox/s its walk clip shows (faster plays it faster)
    float runSpeed  = 20.0f;
    MonsterMotionDef motion;                          // weight on top of the clips (MonsterMotion.h), if it has any
};

// A swing posed by hand (npcs.toml swings `poses`): at 'at' s into the
// swing, the clip at its 't'. Between two keys of one clip its time runs
// from the one to the other (backwards too, or held), so a wind-up can be
// slow and the blow fast; between two clips it crosses over. ease: how the
// time to this key runs: 0 even, 1 gathering speed, -1 slowing down
struct MonsterKey { float at = 0.0f; std::string clip; float t = 0.0f; int ease = 0; };

// What the body is doing this frame
struct MonsterAnimInput {
    bool  dead = false;
    float sinceHurt = 99.0f;        // s since the last hit landed
    bool  attacking = false;        // in an attack (a lunge, a swing)
    bool  secondAttack = false;     // … and it's the second kind
    const std::string* attackClip = nullptr;   // … or this clip (a swing's: NpcType::swings)
    float attackRate = 1.0f;        // how fast the attack clip plays
    const std::vector<MonsterKey>* keys = nullptr;   // … or posed by these (NpcType::Swing poses), with
    float attackTime = 0.0f;        // s into the swing
    bool  motion = false;           // MonsterMotion is on: no whole-body hit clip, smoother changes
    bool  backwards = false;        // … and it's walking backwards
    bool  fighting = false;         // in a fight: stands wary
    uint32_t seed = 0;              // its own: no two stand in step
    bool  airborne = false;
    float speed = 0.0f;             // vox/s along the ground
};

class MonsterAnimator {
public:
    enum class Role { None, Idle, Walk, Run, Air, Attack, Hit, Dead };
    static constexpr float FADE = 0.15f, FADE_MOTION = 0.22f, KEY_FADE = 0.14f;

    void update(const MonsterModel& m, const MonsterClipNames& names, const MonsterAnimInput& in, float dt) {
        if (&m != model) { model = &m; ids(names); role = Role::None; rng = in.seed * 2654435761u + 77u; }
        Role want = Role::Idle;
        int attackId = in.attackClip ? model->clip(*in.attackClip) : (in.secondAttack ? clAttack2 : clAttack);
        // (an attack plays through a hit: the swing is still coming)
        if (in.dead && clDeath >= 0) want = Role::Dead;
        else if (in.attacking && (attackId >= 0 || in.keys)) want = Role::Attack;
        else if (!in.motion && !in.dead && in.sinceHurt < hitFor() && clHit >= 0) want = Role::Hit;
        else if (in.airborne && clJump >= 0) want = Role::Air;
        // (with weight, a gait once taken is kept a while: no flicker between the two)
        else if (in.speed > names.walkSpeed * (!in.motion ? 1.35f : role == Role::Run ? 1.1f : 1.45f) && clRun >= 0) want = Role::Run;
        else if (in.speed > 0.8f && clWalk >= 0) want = Role::Walk;
        // a fresh hit restarts the flinch; a new attack its swing
        bool again = (want == Role::Hit && in.sinceHurt + 1e-4f < lastHurt) ||
                     (want == Role::Idle && role == Role::Idle && restless(in, dt)) ||
                     (want == Role::Attack && (!wasAttacking || in.keys != keys || (in.keys && in.attackTime < keyT - 0.25f)));
        lastHurt = in.sinceHurt; wasAttacking = in.attacking;
        if (want != role || again) {
            prev = cur; prevT = t; fade = role == Role::None ? 1.0f : 0.0f;
            // (smooth: from exactly how it stood, whatever it was in the middle of)
            from.clear();
            if (in.motion || in.keys || keys) from = shown;
            fadeFor = in.motion && !in.dead ? FADE_MOTION : FADE;
            const bool stride = (role == Role::Walk || role == Role::Run) && (want == Role::Walk || want == Role::Run);
            const float phase = stride ? t / std::max(model->seconds(cur), 0.01f) : 0.0f;   // (a walk into a run: the same foot)
            role = want; t = 0.0f;
            keys = want == Role::Attack ? in.keys : nullptr;
            keyT = in.attackTime;
            switch (want) {
            case Role::Dead:   cur = clDeath; loop = false; break;
            case Role::Hit:    cur = clHit;   loop = false; break;
            case Role::Attack: cur = attackId; loop = false; break;
            case Role::Air:    cur = clJump;  loop = false; t = model->seconds(clJump) * 0.3f; break;   // (past the crouch)
            case Role::Run:    cur = clRun;   loop = true; break;
            case Role::Walk:   cur = clWalk;  loop = true; break;
            default:
                cur = in.fighting && clWary >= 0 ? clWary : resting >= 0 ? resting : clIdle; loop = true;
                wasFighting = in.fighting;
                if (first) { t = roll() * model->seconds(cur); first = false; }
                break;
            }
            if (stride) t = phase * model->seconds(cur);
        }
        float rate = 1.0f;
        if (role == Role::Walk) rate = std::clamp(in.speed / std::max(names.walkSpeed, 0.1f), 0.6f, 1.8f);
        if (role == Role::Run)  rate = std::clamp(in.speed / std::max(names.runSpeed, 0.1f), in.motion ? 0.55f : 0.7f, 1.6f);
        if (role == Role::Attack) rate = in.attackRate;
        if (in.backwards && (role == Role::Walk || role == Role::Run)) rate = -rate;
        t += dt * rate;
        prevT += dt;
        // (a swing's own clock: a server's comes in steps, so it runs on and is drawn to it)
        if (keys) {
            keyT += dt * in.attackRate;
            keyT += (in.attackTime - keyT) * (std::fabs(in.attackTime - keyT) > 0.2f ? 1.0f : std::min(1.0f, dt * 12.0f));
        }
        fade = std::min(1.0f, fade + dt / fadeFor);
    }

    void pose(MonsterPose& out) {
        if (!model) return;
        if (keys && !keys->empty()) keyed(*model, *keys, keyT, out);
        else model->sample(cur, t, loop, out);
        if (fade < 1.0f && !from.empty()) {
            MonsterPose old = from;
            MonsterModel::blend(old, out, fade * fade * (3.0f - 2.0f * fade));
            out.swap(old);
        } else if (fade < 1.0f && prev >= 0) {
            MonsterPose old;
            model->sample(prev, prevT, true, old);
            MonsterModel::blend(old, out, fade);
            out.swap(old);
        }
        shown = out;
    }
    // A swing's pose by its keys, T s into it
    static void keyed(const MonsterModel& m, const std::vector<MonsterKey>& K, float T, MonsterPose& out) {
        size_t i = 0;
        while (i + 1 < K.size() && K[i + 1].at <= T) i++;
        auto at = [&](size_t k, float T, MonsterPose& p) {            // key k's clip, T s into the swing
            float ct = K[k].t;
            if (k + 1 < K.size() && K[k + 1].clip == K[k].clip) {
                float u = std::clamp((T - K[k].at) / std::max(K[k + 1].at - K[k].at, 1e-3f), 0.0f, 1.0f);
                if (K[k + 1].ease > 0) u = u * u;
                else if (K[k + 1].ease < 0) u = 1.0f - (1.0f - u) * (1.0f - u);
                ct += (K[k + 1].t - K[k].t) * u;
            }
            m.sample(m.clip(K[k].clip), ct, false, p);
        };
        at(i, T, out);
        // over from the last clip: (the start of its run of keys)
        size_t s = i;
        while (s > 0 && K[s - 1].clip == K[i].clip) s--;
        const float in = T - K[s].at;
        if (s > 0 && in < KEY_FADE) {
            MonsterPose old;
            at(s - 1, K[s].at, old);
            const float u = std::clamp(in / KEY_FADE, 0.0f, 1.0f);
            MonsterModel::blend(old, out, u * u * (3.0f - 2.0f * u));
            out.swap(old);
        }
    }
    Role now() const { return role; }
    float time() const { return t; }

private:
    const MonsterModel* model = nullptr;
    int clIdle = -1, clWalk = -1, clRun = -1, clJump = -1, clAttack = -1, clAttack2 = -1, clHit = -1, clDeath = -1;
    Role role = Role::None;
    int cur = -1, prev = -1;
    float t = 0.0f, prevT = 0.0f, fade = 1.0f;
    bool loop = true, wasAttacking = false;
    float lastHurt = 99.0f, fadeFor = FADE, keyT = 0.0f;
    const std::vector<MonsterKey>* keys = nullptr;
    MonsterPose shown, from;            // the last pose shown, and the one it's fading from

    int clWary = -1, resting = -1;
    std::vector<int> clCalm;
    bool first = true, wasFighting = false;
    float restFor = 0.0f;
    uint32_t rng = 1;
    float roll() { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 16777216.0f; }
    // standing: time for another way of standing about (or a fight began, or ended)
    bool restless(const MonsterAnimInput& in, float dt) {
        if (in.fighting != wasFighting) { resting = -1; restFor = 3.0f; return clWary >= 0; }
        if (in.fighting || clCalm.empty()) return false;
        restFor -= dt;
        if (restFor > 0.0f) return false;
        resting = resting < 0 ? clCalm[(size_t)(roll() * 0.999f * (float)clCalm.size())] : -1;
        restFor = resting >= 0 ? model->seconds(resting) : 3.0f + roll() * 7.0f;
        return true;
    }

    float hitFor() const { return clHit >= 0 ? std::min(model->seconds(clHit), 0.7f) : 0.0f; }
    void ids(const MonsterClipNames& n) {
        auto f = [&](const std::string& s) { return s.empty() ? -1 : model->clip(s); };
        clIdle = f(n.idle); clWalk = f(n.walk); clRun = f(n.run); clJump = f(n.jump);
        clAttack = f(n.attack); clAttack2 = f(n.attack2); clHit = f(n.hit); clDeath = f(n.death);
        clWary = f(n.wary); clCalm.clear(); resting = -1; restFor = 2.0f + roll() * 6.0f;
        for (const std::string& c : n.calm) if (int k = f(c); k >= 0) clCalm.push_back(k);
        if (clHit < 0) clHit = f("HitReact");          // the kit spells it both ways
    }
};
