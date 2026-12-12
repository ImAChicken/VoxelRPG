// Headless checks for animation clips (character/AnimClips.h):
// the converted Quaternius packs load, and retargeting puts our
// skeleton where the source skeleton is.
//
// Run from the repo root (it reads data/animations).
#include "character/AnimClips.h"
#include "character/CharacterAnimator.h"
#include "character/AnimMap.h"
#include <cmath>
#include <cstdio>
#include <string>

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failures++;
}

// Direction of a bone (model space) for a set of joint angles
static glm::vec3 dirOf(const CharacterModel& m, const Pose& p, int bone, glm::vec3 local) {
    std::array<glm::mat4, BONE_COUNT> M;
    boneMatrices(m, p, M);
    return glm::normalize(glm::vec3(M[bone] * glm::vec4(local, 0.0f)));
}
static glm::vec3 posOf(const CharacterModel& m, const Pose& p, int bone) {
    std::array<glm::mat4, BONE_COUNT> M;
    boneMatrices(m, p, M);
    return glm::vec3(M[bone][3]);
}

int main() {
    int n = gAnims.load("data/animations", "data/animations/retarget.toml");
    std::printf("loaded\n");
    check(n >= 80, "both Quaternius packs load (" + std::to_string(n) + " clips)");
    for (int b = 0; b < BONE_COUNT; b++) if (!gAnims.drives(b)) check(false, "bone " + std::to_string(b) + " is driven");
    CharacterModel model = CharacterModel::build(Appearance{});
    const glm::vec3 DOWN(0, -1, 0);

    std::printf("T-pose\n");
    {
        int c = gAnims.find("ual1/A_TPose");
        check(c >= 0, "the T-pose clip is there");
        Pose p;
        gAnims.sample(c, 0.0f, model, p.rot, p.rootOffset);
        glm::vec3 l = dirOf(model, p, B_SHOULDER_L, DOWN), r = dirOf(model, p, B_SHOULDER_R, DOWN);
        std::printf("    left arm %.2f %.2f %.2f, right arm %.2f %.2f %.2f\n", l.x, l.y, l.z, r.x, r.y, r.z);
        check(l.x > 0.95f && r.x < -0.95f, "our arms stand straight out to the sides");
        glm::vec3 t = dirOf(model, p, B_HIP_L, DOWN);
        check(t.y < -0.95f, "legs straight down");
        check(glm::length(p.rootOffset) < 0.5f, "hips where they rest");
    }

    std::printf("idle and walk\n");
    {
        int idle = gAnims.find("Idle_Loop");
        Pose p;
        gAnims.sample(idle, 0.5f, model, p.rot, p.rootOffset);
        glm::vec3 l = dirOf(model, p, B_SHOULDER_L, DOWN);
        check(l.y < -0.8f, "idle: arms hang down (" + std::to_string(l.y) + ")");
        int walk = gAnims.find("Walk_Loop");
        check(walk >= 0 && gAnims.info(walk).loop, "walk is a loop");
        float dur = gAnims.info(walk).duration;
        float maxAhead = -1, minAhead = 1, bothSame = 0;
        for (int i = 0; i < 20; i++) {
            Pose q;
            gAnims.sample(walk, dur * i / 20.0f, model, q.rot, q.rootOffset);
            glm::vec3 leg = dirOf(model, q, B_HIP_L, DOWN), arm = dirOf(model, q, B_SHOULDER_L, DOWN);
            maxAhead = std::max(maxAhead, leg.z); minAhead = std::min(minAhead, leg.z);
            bothSame += (leg.z * arm.z > 0.02f) ? 1 : 0;
        }
        check(maxAhead > 0.2f && minAhead < -0.1f, "the left leg swings forward and back");
        check(bothSame < 6, "the left arm swings against the left leg");
        Pose a, b;
        gAnims.sample(walk, 0.0f, model, a.rot, a.rootOffset);
        gAnims.sample(walk, dur, model, b.rot, b.rootOffset);
        float d = 0; for (int i = 0; i < BONE_COUNT; i++) d = std::max(d, glm::length(a.rot[i] - b.rot[i]));
        check(d < 3.0f, "it loops back to where it started");
    }

    std::printf("sword\n");
    {
        int c = gAnims.find("Sword_Regular_A");
        check(c >= 0 && !gAnims.info(c).loop && gAnims.info(c).category == "Combat", "a sword attack, one-shot, in Combat");
        float dur = gAnims.info(c).duration;
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i <= 30; i++) {
            Pose p;
            gAnims.sample(c, dur * i / 30.0f, model, p.rot, p.rootOffset);
            glm::vec3 hand = posOf(model, p, B_WRIST_R);
            lo = std::min(lo, hand.x); hi = std::max(hand.x, hi);
        }
        check(hi - lo > 10.0f, "the sword hand sweeps across the body (" + std::to_string(hi - lo) + " in)");
    }

    // ── Hit reactions (CharacterAnimator::reactions) ──
    std::printf("hit reactions\n");
    {
        check(gAnimMap.load("data/animations/anim_map.toml"), "anim_map.toml loads");
        check(gAnimMap.stagger >= 0 && gAnimMap.getUp >= 0 && gAnimMap.knockdown >= 0 && gAnimMap.guardBreak >= 0,
              "the reaction clips are there (stagger, get up, knockdown, guard break)");
        const float DT = 1.0f / 60.0f;
        // facing +X (yaw 0): a hit from in front pushes toward -X
        auto settle = [&](CharacterAnimator& an, AnimInput& in) { for (int i = 0; i < 60; i++) an.update(model, in, DT); };
        {
            CharacterAnimator an; AnimInput in; settle(an, in);
            float rest = an.current().rot[B_SPINE].x;
            in.hurtCount = 1; in.hurtDir = glm::vec3(-1, 0, 0); in.hurtOffset = glm::vec3(0, 4.0f, 0); in.hurtSize = 1.0f;
            float most = 0.0f;
            for (int i = 0; i < 12; i++) { an.update(model, in, DT); most = std::min(most, an.lean().x); }
            std::printf("    a hit from in front: leans back %.1f deg (spine %.1f -> %.1f)\n", -most, rest, an.current().rot[B_SPINE].x);
            check(most < -6.0f && most > -25.0f, "a hit from in front leans the body back, a little");
            for (int i = 0; i < 60; i++) an.update(model, in, DT);
            check(std::fabs(an.lean().x) < 1.0f, "and it settles within a second");
        }
        {
            CharacterAnimator an; AnimInput in; settle(an, in);
            // pushed toward the body's left (model +X = world -Z at yaw 0)
            in.hurtCount = 1; in.hurtDir = glm::vec3(0, 0, -1); in.hurtSize = 1.0f;
            float most = 0.0f;
            for (int i = 0; i < 12; i++) { an.update(model, in, DT); most = std::min(most, an.lean().z); }
            check(most < -5.0f, "a push to the left tips the body to the left (roll " + std::to_string(most) + ")");
            // the same count again: no new kick
            for (int i = 0; i < 90; i++) an.update(model, in, DT);
            check(glm::length(an.lean()) < 1.0f, "no kick while the count stays the same");
        }
        {
            // a stumble: the clip shows (differs from the stance), gone at the end
            CharacterAnimator base, an; AnimInput in; in.combat = true;
            settle(base, in); settle(an, in);
            in.react = React::Stumble; in.reactDir = glm::vec3(-1, 0, 0);
            const float full = 0.65f;
            float most = 0.0f;
            for (int i = 0; i * DT < full; i++) {
                in.reactAge = i * DT; in.reactLeft = full - in.reactAge;
                const Pose& p = an.update(model, in, DT);
                AnimInput b2 = in; b2.react = React::None;
                const Pose& q = base.update(model, b2, DT);
                for (int b = 0; b < BONE_COUNT; b++) most = std::max(most, glm::length(CharacterAnimator::angleDiff(p.rot[b], q.rot[b])));
            }
            check(most > 8.0f, "a stumble plays its clip (" + std::to_string(most) + " deg off the stance)");
            in.react = React::None; in.reactAge = 0.0f; in.reactLeft = 0.0f;
            for (int i = 0; i < 30; i++) { an.update(model, in, DT); base.update(model, in, DT); }
            float after = 0.0f;
            for (int b = 0; b < BONE_COUNT; b++) after = std::max(after, glm::length(CharacterAnimator::angleDiff(an.current().rot[b], base.current().rot[b])));
            check(after < 2.0f, "and back to the stance after (" + std::to_string(after) + ")");
        }
        {
            // getting up off the back: lying at the start, standing at the end
            CharacterAnimator an; AnimInput in; settle(an, in);
            in.getUp = 0.0f; in.facingYawDeg = 90.0f;
            const Pose& p0 = an.update(model, in, DT);
            float lowY = posOf(model, p0, B_HEAD).y;
            check(std::fabs(p0.bodyYaw - 90.0f) < 0.5f, "it turns to lie the way the body lies at once");
            for (int i = 0; i <= 66; i++) { in.getUp = std::min(1.0f, i / 66.0f); an.update(model, in, DT); }
            float highY = posOf(model, an.current(), B_HEAD).y;
            std::printf("    getting up: head %.1f in -> %.1f in\n", lowY, highY);
            check(lowY < model.heightIn * 0.35f, "it starts lying down");
            check(highY > model.heightIn * 0.75f, "and ends on its feet");
        }
    }

    // ── Walking any way (AnimMap::dirs, CharacterAnimator gait) ──
    std::printf("\nwalking any way (strafing, backing off)\n");
    {
        check(gAnimMap.directions(gAnimMap.walk) && gAnimMap.directions(gAnimMap.run) && gAnimMap.directions(gAnimMap.crouchWalk),
              "the walk, the jog and the crouch have their 8 ways");
        const float DT = 1.0f / 60.0f;
        // a pose walking at 8 vox/s the way 'deg' (+ right) of facing +X (yaw 0)
        auto walking = [&](float deg, float& way) {
            CharacterAnimator an; AnimInput in; in.facingYawDeg = 0.0f;
            const float r = glm::radians(deg);
            in.velocity = glm::vec3(std::cos(r) * 8.0f, 0.0f, std::sin(r) * 8.0f);
            for (int i = 0; i < 120; i++) an.update(model, in, DT);
            way = an.walkWay();
            return an.current();
        };
        auto apart = [&](const Pose& a, const Pose& b) { float d = 0; for (int k = 0; k < BONE_COUNT; k++) d += glm::length(a.rot[k] - b.rot[k]); return d; };
        float w0, w90, w180, w270, w45;
        const Pose ahead = walking(0.0f, w0), right = walking(90.0f, w90), back = walking(180.0f, w180), left = walking(-90.0f, w270);
        walking(45.0f, w45);
        std::printf("    the way it reads: ahead %.0f, right %.0f, back %.0f, left %.0f, ahead-right %.0f deg\n", w0, w90, w180, w270, w45);
        check(std::fabs(w0) < 2 && std::fabs(w90 - 90) < 3 && std::fabs(std::fabs(w180) - 180) < 3 && std::fabs(w270 + 90) < 3 && std::fabs(w45 - 45) < 3,
              "it reads the way it walks against where it faces (+ right)");
        check(apart(ahead, right) > 40.0f && apart(ahead, back) > 40.0f && apart(right, left) > 40.0f,
              "ahead, sideways and backwards walk differently (" + std::to_string((int)apart(ahead, right)) + ", " +
              std::to_string((int)apart(ahead, back)) + ", " + std::to_string((int)apart(right, left)) + " deg over the joints)");
        // its feet: sideways the legs swing across the body (the hips roll), ahead they swing along it
        auto hipSwing = [&](float deg, int axis) {
            CharacterAnimator an; AnimInput in; in.facingYawDeg = 0.0f;
            const float r = glm::radians(deg);
            in.velocity = glm::vec3(std::cos(r) * 8.0f, 0.0f, std::sin(r) * 8.0f);
            float lo = 1e9f, hi = -1e9f;
            for (int i = 0; i < 200; i++) { an.update(model, in, DT); if (i > 80) { float v = an.current().rot[B_HIP_L][axis]; lo = std::min(lo, v); hi = std::max(hi, v); } }
            return hi - lo;
        };
        const float fwdPitch = hipSwing(0.0f, 0), sidePitch = hipSwing(90.0f, 0), sideRoll = hipSwing(90.0f, 2), fwdRoll = hipSwing(0.0f, 2);
        std::printf("    the left hip's swing: ahead %.0f pitch / %.0f roll, sideways %.0f pitch / %.0f roll (deg)\n", fwdPitch, fwdRoll, sidePitch, sideRoll);
        check(sideRoll > fwdRoll * 1.5f, "sideways the legs swing out to the side");
        // facing where it goes: no sideways at all, even while the body turns
        {
            CharacterAnimator an; AnimInput in;
            for (int i = 0; i < 60; i++) { in.facingYawDeg = i < 30 ? 0.0f : 180.0f; const float r = glm::radians(in.facingYawDeg);
                in.velocity = glm::vec3(std::cos(r) * 8.0f, 0.0f, std::sin(r) * 8.0f); an.update(model, in, DT); }
            check(std::fabs(an.walkWay()) < 5.0f, "turning to go back the way it came: it turns, it doesn't backpedal");
        }
    }

    // ── Animation sets (AnimMap.h AnimSets): the Restless Dead's zombie clips ──
    std::printf("\nanimation sets (the zombie)\n");
    {
        gAnimSets.load("data/animations/anim_map.toml", gAnimMap);
        const int zi = gAnimSets.find("zombie");
        const AnimMap* Z = gAnimSets.get(zi);
        check(Z != nullptr, "anim_map.toml [sets.zombie] loads");
        if (Z) {
            check(Z->walk == gAnims.find("Zombie_Walk_Fwd_Loop") && Z->run == gAnims.find("Zombie_Run_Fwd_Loop") &&
                  Z->idle == gAnims.find("Zombie_Idle_Loop") && Z->spawn == gAnims.find("Zombie_Spawn"),
                  "its walk, run, idle and rise are the zombie clips");
            check(gAnimMap.walk == gAnims.find("Walk_Loop") && gAnimMap.spawn < 0, "the shared map is left as it was");
            check(Z->stagger == gAnimMap.stagger && Z->getUp == gAnimMap.getUp, "what it leaves out is the shared map's (reactions)");
            check(gAnimMap.attackClip("claws_scratch") == gAnims.find("Zombie_Scratch") && gAnimMap.attackClip("claws_bite") == gAnims.find("Zombie_Bite"),
                  "its claws scratch and bite with the zombie clips");
            const float DT = 1.0f / 60.0f;
            auto walkPose = [&](const AnimMap* set) {
                CharacterAnimator an; AnimInput in; in.set = set; in.velocity = glm::vec3(8.0f, 0.0f, 0.0f);
                for (int i = 0; i < 90; i++) an.update(model, in, DT);
                return an.current();
            };
            const Pose a = walkPose(nullptr), b = walkPose(Z);
            float diff = 0.0f;
            for (int k = 0; k < BONE_COUNT; k++) diff += glm::length(a.rot[k] - b.rot[k]);
            check(diff > 30.0f, "a body with the set walks differently (" + std::to_string((int)diff) + " deg over the joints)");
            // rising: early in it the head is low (out of the ground), at the end it stands
            CharacterAnimator an; AnimInput in; in.set = Z;
            float early = 1e9f, late = -1e9f;
            for (int i = 0; i <= 60; i++) {
                in.rise = (float)i / 60.0f;
                an.update(model, in, DT);
                std::array<glm::mat4, BONE_COUNT> M;
                worldBoneMatrices(model, an.current(), glm::vec3(0.0f), M);
                const float hy = M[B_HEAD][3].y;
                if (i == 6) early = hy;
                if (i == 60) late = hy;
            }
            float standing = 0.0f;
            {
                CharacterAnimator an2; AnimInput in2; in2.set = Z;
                for (int i = 0; i < 90; i++) an2.update(model, in2, DT);
                std::array<glm::mat4, BONE_COUNT> M;
                worldBoneMatrices(model, an2.current(), glm::vec3(0.0f), M);
                standing = M[B_HEAD][3].y;
            }
            std::printf("    rising: head at %.1f early, %.1f at the end, %.1f standing idle (voxels over the feet)\n", early, late, standing);
            check(std::fabs(late - standing) < standing * 0.25f, "it ends about as tall as it stands (no pop)");
            check(early < late * 0.7f, "rising: low at first, standing at the end");
        }
    }

    std::printf("\nfeet on the drawn ground (smooth ground: CharacterAnimator::plantFeet)\n");
    {
        // standing at x 100 facing +x; the ground under one foot drawn 0.6
        // voxels higher (a step in the skin), under the other where the voxels are
        const glm::vec3 feet(100.0f, 40.0f, 100.0f);
        const float DT = 1.0f / 60.0f;
        CharacterAnimator an; AnimInput in;
        for (int i = 0; i < 60; i++) an.update(model, in, DT);
        std::array<glm::mat4, BONE_COUNT> m0;
        worldBoneMatrices(model, an.current(), feet, m0);
        const float zL = m0[B_ANKLE_L][3].z, zR = m0[B_ANKLE_R][3].z;
        const bool leftUp = zL > zR;                                     // (the step under the foot with the larger z)
        const float midZ = (zL + zR) * 0.5f;
        auto ground = [&](float, float, float z, float& h) { h = 40.0f + (z > midZ ? 0.6f : 0.0f); return true; };
        for (int i = 0; i < 60; i++) { an.update(model, in, DT); an.plantFeet(model, feet, ground, DT); }
        std::array<glm::mat4, BONE_COUNT> m1;
        worldBoneMatrices(model, an.current(), feet, m1);
        const int up = leftUp ? B_ANKLE_L : B_ANKLE_R, down = leftUp ? B_ANKLE_R : B_ANKLE_L;
        const float rise = m1[up][3].y - m0[up][3].y, stay = m1[down][3].y - m0[down][3].y;
        const float slide = glm::length(glm::vec2(m1[up][3].x - m0[up][3].x, m1[up][3].z - m0[up][3].z));
        std::printf("    the foot on the step rose %.2f vox (slid %.2f), the other moved %.2f\n", rise, slide, stay);
        check(std::fabs(rise - 0.6f) < 0.06f && std::fabs(stay) < 0.03f, "a foot on higher drawn ground is lifted onto it; the other stays");
        check(slide < 0.15f, "  straight up, not sliding off");
        // both feet on ground drawn lower: the body comes down to it
        auto low = [&](float, float, float, float& h) { h = 39.6f; return true; };
        for (int i = 0; i < 60; i++) { an.update(model, in, DT); an.plantFeet(model, feet, low, DT); }
        std::array<glm::mat4, BONE_COUNT> m2;
        worldBoneMatrices(model, an.current(), feet, m2);
        check(std::fabs((m2[B_ANKLE_L][3].y - m0[B_ANKLE_L][3].y) + 0.4f) < 0.03f && std::fabs((m2[B_ANKLE_R][3].y - m0[B_ANKLE_R][3].y) + 0.4f) < 0.03f,
              "  both on lower drawn ground: the body down to it");
        // off smooth ground: back to the voxels
        auto none = [&](float, float, float, float&) { return false; };
        for (int i = 0; i < 60; i++) { an.update(model, in, DT); an.plantFeet(model, feet, none, DT); }
        check(glm::length(an.footPlant()) < 0.01f, "  off it, the feet ease back to the voxels");
        // standing still, the drawn ground is asked a few times a second, not every frame for each foot
        // (each ask reads a thousand-odd voxels: a crowd standing about dragged the frames; 2026-12-03)
        int asks = 0;
        auto counted = [&](float, float, float, float& h) { asks++; h = 40.0f; return true; };
        for (int i = 0; i < 60; i++) { an.update(model, in, DT); an.plantFeet(model, feet, counted, DT); }
        std::printf("    standing for 60 frames: %d asks of the ground (120 if every frame)\n", asks);
        check(asks > 0 && asks <= 30, "  standing still, the feet ask the ground a few times a second");
    }

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
