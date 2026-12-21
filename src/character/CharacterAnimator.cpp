// CharacterAnimator.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "CharacterAnimator.h"

auto characterRoot(const CharacterModel& model, const Pose& p, glm::vec3 feet) -> glm::mat4 {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), feet);
    m = glm::rotate(m, glm::radians(90.0f - p.bodyYaw), glm::vec3(0, 1, 0));   // model +Z forward; yaw 0 faces +X
    m = glm::scale(m, glm::vec3(model.worldScale));                            // inches → world voxels (a giant: more)
    if (p.spinPitch != 0.0f) {
        float mid = model.heightIn * 0.35f;
        m = glm::translate(m, glm::vec3(0, mid, 0));
        m = glm::rotate(m, glm::radians(p.spinPitch), glm::vec3(1, 0, 0));
        m = glm::translate(m, glm::vec3(0, -mid, 0));
    }
    return m;
}

auto boneMatrices(const CharacterModel& m, const Pose& pose,
                         std::array<glm::mat4, BONE_COUNT>& mats) -> void {
    for (int b = 0; b < BONE_COUNT; b++) {
        const auto& def = m.bones[b];
        glm::mat4 local = glm::translate(glm::mat4(1.0f),
                                         def.offset + (b == B_ROOT ? pose.rootOffset : glm::vec3(0)));
        const glm::vec3& r = pose.rot[b];
        local = glm::rotate(local, glm::radians(r.y), glm::vec3(0, 1, 0));
        local = glm::rotate(local, glm::radians(r.x), glm::vec3(1, 0, 0));
        local = glm::rotate(local, glm::radians(r.z), glm::vec3(0, 0, 1));
        mats[b] = def.parent < 0 ? local : mats[def.parent] * local;   // parents come first in Bone order
    }
}

auto CharacterAnimator::update(const CharacterModel& model, const AnimInput& in, float dt) -> const Pose& {
        dt = std::clamp(dt, 0.0f, 0.1f);
        map_ = in.set ? in.set : &gAnimMap;                    // (this body's clips: its set's, or the shared ones)
        if (in.stopped && !firstFrame) return current();     // a hit's stop: held still
        plantedValid = false;                                  // (plantFeet again for this frame)
        time += dt;

        // ── The animation viewer: a clip exactly as it is ──
        if (in.previewClip >= 0) {
            Pose p;
            p.bodyYaw = in.facingYawDeg;
            if (gAnims.sample(in.previewClip, in.previewTime, model, p.rot, p.rootOffset)) {
                pose = shown = p;
                firstFrame = true;
                return shown;
            }
        }
        // ── An activity's clip (fishing): blended in and out ──
        if (in.activityClip >= 0) {
            Pose p;
            if (gAnims.sample(in.activityClip, in.activityTime, model, p.rot, p.rootOffset)) {
                const float k = firstFrame ? 1.0f : 1.0f - std::exp(-dt * ACTIVITY_BLEND);
                for (int i = 0; i < BONE_COUNT; i++) pose.rot[i] = glm::mix(pose.rot[i], p.rot[i], k);
                pose.rootOffset = glm::mix(pose.rootOffset, p.rootOffset, k);
                float diff = std::remainder(in.facingYawDeg - pose.bodyYaw, 360.0f);
                pose.bodyYaw += diff * (1.0f - std::exp(-dt * 14.0f));
                if (firstFrame) { pose.bodyYaw = in.facingYawDeg; firstFrame = false; }
                shown = pose;
                return shown;
            }
        }
        glm::vec2 flat(in.velocity.x, in.velocity.z);
        float speed = glm::length(flat);

        // ── Turn the body toward where it faces ──────────
        // (a somersault faces its way at once, a roll back too)
        const bool somersault = in.move == AnimInput::Move::Roll && in.dodgeSide == 0;
        float target = somersault ? in.moveYawDeg : in.facingYawDeg;
        float diff = std::remainder(target - pose.bodyYaw, 360.0f);
        pose.bodyYaw += diff * (1.0f - std::exp(-dt * 14.0f));
        if (firstFrame || (in.getUp >= 0.0f && lastGetUp < 0.0f) || (somersault && !wasSomersault)) { pose.bodyYaw = target; firstFrame = false; }
        wasSomersault = somersault;

        std::array<glm::vec3, BONE_COUNT> t{};    // target angles
        glm::vec3 rootOff(0.0f);
        float spin = 0.0f;
        float legLenVox = (model.thighLen + model.shinLen) / 4.0f;

        auto both = [&](Bone l, Bone r, glm::vec3 v) {      // mirror a side-to-side pose
            t[l] = v; t[r] = glm::vec3(v.x, -v.y, -v.z);
        };

        if (in.move == AnimInput::Move::Roll) {
            // ── Roll: tuck and somersault ────────────────
            float phase = std::clamp(in.moveProgress, 0.0f, 1.0f);
            spin = -360.0f * glm::smoothstep(0.0f, 0.94f, phase);
            both(B_HIP_L, B_HIP_R, {-100, 0, 4});
            both(B_KNEE_L, B_KNEE_R, {130, 0, 0});
            both(B_SHOULDER_L, B_SHOULDER_R, {-70, 0, 10});
            both(B_ELBOW_L, B_ELBOW_R, {-100, 0, 0});
            t[B_SPINE] = {40, 0, 0};
            t[B_HEAD]  = {30, 0, 0};
            rootOff.y = -model.rootHeight * 0.45f * std::sin(phase * 3.14159f);
            if (in.dodgeSide != 0) {
                // Procedural fallback: stay upright on a lateral dodge.
                spin = 0.0f;
                float hop = std::sin(phase * 3.14159f);
                rootOff.y = model.rootHeight * 0.10f * hop;
                t[B_SPINE] = {12, 0, -16.0f * in.dodgeSide * hop};
                t[B_HEAD] = {-5, 0, 8.0f * in.dodgeSide * hop};
                both(B_HIP_L, B_HIP_R, {-32 * hop, 0, 18 * hop});
                both(B_KNEE_L, B_KNEE_R, {55 * hop, 0, 0});
            }
        } else if (in.move == AnimInput::Move::Backstep) {
            float k = std::sin(std::clamp(in.moveProgress, 0.0f, 1.0f) * 3.14159f);
            t[B_SPINE] = {-12.0f * k, 0, 0};
            both(B_HIP_L, B_HIP_R, {-25.0f * k, 0, 3});
            t[B_HIP_R].x = 20.0f * k;
            both(B_KNEE_L, B_KNEE_R, {30.0f * k, 0, 0});
            both(B_SHOULDER_L, B_SHOULDER_R, {-20.0f * k, 0, 15});
            both(B_ELBOW_L, B_ELBOW_R, {-40, 0, 0});
        } else if (in.move == AnimInput::Move::AirDodge || in.frozen) {
            // ── Tucked in the air ────────────────────────
            both(B_HIP_L, B_HIP_R, {-70, 0, 6});
            both(B_KNEE_L, B_KNEE_R, {100, 0, 0});
            both(B_SHOULDER_L, B_SHOULDER_R, {-40, 0, 20});
            both(B_ELBOW_L, B_ELBOW_R, {-80, 0, 0});
            t[B_SPINE] = {20, 0, 0};
        } else if (in.flying) {
            // ── Flying: lean into the motion, legs trailing
            float lean = std::min(35.0f, speed * 0.4f);
            t[B_ROOT]  = {lean, 0, 0};
            both(B_HIP_L, B_HIP_R, {10, 0, 4});
            both(B_KNEE_L, B_KNEE_R, {25, 0, 0});
            both(B_SHOULDER_L, B_SHOULDER_R, {8, 0, 12 + 2.0f * std::sin(time * 2.0f)});
            both(B_ELBOW_L, B_ELBOW_R, {-15, 0, 0});
            t[B_HEAD] = {-lean * 0.8f, 0, 0};
            rootOff.y = std::sin(time * 1.6f) * 0.8f;
        } else if (!in.grounded) {
            // ── Jumping and falling ──────────────────────
            if (in.velocity.y > 0.0f) {
                t[B_HIP_L] = {-45, 0, 3};  t[B_KNEE_L] = {70, 0, 0};
                t[B_HIP_R] = {10, 0, -3};  t[B_KNEE_R] = {25, 0, 0};
                both(B_SHOULDER_L, B_SHOULDER_R, {-35, 0, 25});
                both(B_ELBOW_L, B_ELBOW_R, {-30, 0, 0});
            } else {
                both(B_HIP_L, B_HIP_R, {-20, 0, 6});
                both(B_KNEE_L, B_KNEE_R, {35, 0, 0});
                both(B_SHOULDER_L, B_SHOULDER_R, {-10, 0, 45});
                both(B_ELBOW_L, B_ELBOW_R, {-20, 0, 0});
            }
        } else {
            // ── On the ground: idle, walk, run, crouch ───
            // Stride: one full cycle (two steps) per
            // ~2.4 leg lengths travelled
            phase += dt * speed / (legLenVox * 2.4f) * 6.2832f;
            float move = std::clamp(speed / in.walkSpeed, 0.0f, 1.0f);
            float run  = std::clamp((speed - in.walkSpeed) / std::max(1.0f, in.sprintSpeed - in.walkSpeed), 0.0f, 1.0f);
            float amp  = move * 32.0f + run * 16.0f;
            if (in.crouching) amp *= 0.45f;
            if (in.combat)    amp *= 0.7f;
            float sp = std::sin(phase), cp = std::cos(phase);

            t[B_HIP_L] = {-amp * sp, 0, 2};
            t[B_HIP_R] = { amp * sp, 0, -2};
            t[B_KNEE_L] = {5 + amp * 1.1f * std::max(0.0f, std::sin(phase + 1.3f)), 0, 0};
            t[B_KNEE_R] = {5 + amp * 1.1f * std::max(0.0f, std::sin(phase + 1.3f + 3.1416f)), 0, 0};
            t[B_ANKLE_L] = {-amp * 0.3f * cp, 0, 0};
            t[B_ANKLE_R] = { amp * 0.3f * cp, 0, 0};

            float armAmp = amp * (0.75f + 0.25f * run);
            t[B_SHOULDER_L] = { armAmp * sp, 0, 5};
            t[B_SHOULDER_R] = {-armAmp * sp, 0, -5};
            float elbow = -10.0f - 15.0f * move - 60.0f * run;
            t[B_ELBOW_L] = {elbow, 0, 0};
            t[B_ELBOW_R] = {elbow, 0, 0};

            t[B_SPINE] = {move * 4.0f + run * 10.0f, amp * 0.25f * sp, 0};
            t[B_HEAD]  = {-(move * 4.0f + run * 10.0f), -amp * 0.2f * sp, 0};

            // Idle: breathe and sway a little
            float idle = 1.0f - move;
            t[B_SPINE].x     += idle * 1.2f * std::sin(time * 1.8f);
            t[B_SHOULDER_L].z += idle * (2.0f + 1.5f * std::sin(time * 1.8f));
            t[B_SHOULDER_R].z -= idle * (2.0f + 1.5f * std::sin(time * 1.8f));

            if (in.combat) {
                // Guard: arms up, feet apart, knees soft
                t[B_HIP_L].z += 10; t[B_HIP_R].z -= 10;
                t[B_KNEE_L].x += 18; t[B_KNEE_R].x += 18;
                t[B_HIP_L].x -= 10; t[B_HIP_R].x -= 10;
                t[B_SPINE].x += 8;
                t[B_SHOULDER_L] = {-55 + armAmp * 0.2f * sp, 0, 15};
                t[B_SHOULDER_R] = {-65 - armAmp * 0.2f * sp, 0, -10};
                t[B_ELBOW_L] = {-85, 0, 0};
                t[B_ELBOW_R] = {-75, 0, 0};
            }
            if (in.crouching) {
                // Deep and hunched, to fit the 10-voxel (40 in)
                // crouching collision body
                t[B_HIP_L].x -= 105; t[B_HIP_R].x -= 105;
                t[B_KNEE_L].x += 135; t[B_KNEE_R].x += 135;
                t[B_ANKLE_L].x -= 32; t[B_ANKLE_R].x -= 32;
                t[B_SPINE].x += 50;
                t[B_HEAD].x  -= 38;
                t[B_SHOULDER_L].x -= 20; t[B_SHOULDER_R].x -= 20;
                t[B_ELBOW_L].x -= 30; t[B_ELBOW_R].x -= 30;
            }
        }

        // ── Animation clips over the procedural targets ──
        // (data/animations/anim_map.toml; a state without a
        // clip keeps the procedural pose above)
        bool clipRoll = false;
        if ((*map_).useClips && gAnims.count() > 0) clipTargets(model, in, dt, speed, t, rootOff, clipRoll);
        if (clipRoll) {
            spin = 0.0f;
            // Let the existing directional gait take the landing. A side
            // hop can plant earlier than a full forward/backward rotation.
            float exit = glm::smoothstep(in.dodgeSide ? 0.72f : 0.84f, 1.0f, in.moveProgress);
            if (exit > 0.0f && in.grounded) {
                AnimInput gait = in;
                gait.move = AnimInput::Move::None;
                auto legs = t;
                glm::vec3 base(0.0f);
                bool ignored = false;
                clipTargets(model, gait, dt, speed, legs, base, ignored);
                for (int b = 0; b < BONE_COUNT; b++) t[b] = blendRot(t[b], legs[b], exit);
                rootOff = glm::mix(rootOff, base, exit);
            }
        }
        // Lying down: the body tipped onto its back about the hips,
        // head toward where it faces from (Routine sets the feet)
        // (about +x, model +z forward: -90 tips the head back, face up)
        if (in.lying) {
            spin = -90.0f; rootOff = glm::vec3(0.0f);
            // laid out straight: arms at the sides, legs together
            for (int b = 0; b < BONE_COUNT; b++) t[b] = glm::vec3(0.0f);
            both(B_HIP_L, B_HIP_R, { 0, 0, 1 });
            both(B_KNEE_L, B_KNEE_R, { 4, 0, 0 });
            both(B_SHOULDER_L, B_SHOULDER_R, { 0, 0, 6 });
            both(B_ELBOW_L, B_ELBOW_R, { -12, 0, 0 });
            t[B_SPINE].x = 1.0f * std::sin(time * 0.9f);      // breathing, slowly
        }

        // Carrying an axe: the fist turned so the head hangs
        // forward beside the leg, the arm a little out
        if (in.carryAxe && !in.combat) {
            t[B_WRIST_R].x += 55.0f;
            t[B_SHOULDER_R].z -= 6.0f;
            t[B_ELBOW_R].x -= 10.0f;
        }

        // The head follows the camera's up/down look
        t[B_HEAD].x += std::clamp(-in.lookPitchDeg, -40.0f, 40.0f) * 0.7f;

        // ── Ease every joint toward its target ───────────
        float k = 1.0f - std::exp(-dt * 14.0f);
        for (int b = 0; b < BONE_COUNT; b++) pose.rot[b] = blendRot(pose.rot[b], t[b], k);
        pose.rootOffset += (rootOff - pose.rootOffset) * k;
        pose.spinPitch = spin;

        // ── Actions over the base pose ───────────────────
        // An axe swing (game/AxeSwing.h) is keyed, not eased:
        // it is laid over the eased pose as it is
        // A guard eases in and out; an attack (game/Combat.h)
        // is keyed like the swing
        guardW += ((in.guard ? 1.0f : 0.0f) - guardW) * (1.0f - std::exp(-dt * 16.0f));
        shown = pose;
        if (in.swing >= 0.0f) axeswing::apply(in.swing, shown.rot, in.lookPitchDeg);
        int guardClip = !(*map_).useClips ? -1 : (in.shield && (*map_).guardShield >= 0) ? (*map_).guardShield : (*map_).guard;
        if (guardW > 0.01f && guardClip >= 0) {
            std::array<glm::vec3, BONE_COUNT> g = shown.rot; glm::vec3 ro(0.0f);
            gAnims.sample(guardClip, gAnims.info(guardClip).duration * 0.5f, model, g, ro);
            for (int b = B_SPINE; b < BONE_COUNT; b++)
                if (b <= B_WRIST_R && gAnims.drives(b)) shown.rot[b] = blendRot(shown.rot[b], g[b], guardW);   // upper body only
        } else if (guardW > 0.01f) {
            // the blade held up across the body, the off hand behind it
            auto put = [&](int b, glm::vec3 v) { shown.rot[b] += (v - shown.rot[b]) * guardW; };
            put(B_SHOULDER_R, {-80, 35, -30});
            put(B_ELBOW_R,    {-95, 0, 0});
            put(B_WRIST_R,    {-10, 0, -55});
            put(B_SHOULDER_L, {-70, -20, 25});
            put(B_ELBOW_L,    {-100, 0, 0});
            put(B_SPINE,      {10, 0, 0});
        }
        // a running heavy, charging: the charged attack's clip held just
        // before its strike, on the upper body, eased in and out
        runW += ((in.runCharge ? 1.0f : 0.0f) - runW) * (1.0f - std::exp(-dt * 14.0f));
        if (in.runCharge) runChargeDef = in.runCharge;
        if (runW > 0.01f && runChargeDef && !in.attack) {
            const std::string& key = (*map_).attackKey(runChargeDef->id, runChargeDef->pose);
            const int c = (*map_).attackClip(key);
            if (c >= 0) {
                auto st = (*map_).strikes.find(key);
                const float u = st != (*map_).strikes.end() ? st->second.from * 0.85f : 0.4f;
                std::array<glm::vec3, BONE_COUNT> g = shown.rot; glm::vec3 ro(0.0f);
                gAnims.sample(c, gAnims.info(c).duration * u, model, g, ro);
                for (int b = B_SPINE; b < BONE_COUNT; b++)
                    if (b <= B_WRIST_R && gAnims.drives(b)) shown.rot[b] = blendRot(shown.rot[b], g[b], runW);   // upper body only
            }
        }
        // a thrust turns the held item to point along it: in over
        // the wind-up, held through the hit window, out in recovery
        shown.heldTurn = 0.0f;
        if (in.attack && in.attack->thrust) {
            float t = in.attackT, a0 = in.attack->activeStart, a1 = in.attack->activeEnd, d = in.attack->duration;
            float up = std::clamp(t / std::max(a0 * 0.8f, 1e-3f), 0.0f, 1.0f);
            float down = 1.0f - std::clamp((t - a1) / std::max((d - a1) * 0.7f, 1e-3f), 0.0f, 1.0f);
            float w = std::min(up, down);
            shown.heldTurn = w * w * (3 - 2 * w);
        }
        static const std::string noKey;
        const std::string& atkKey = in.attack ? (*map_).attackKey(in.attack->id, in.attack->pose) : noKey;
        int atkClip = in.attack ? (*map_).attackClip(atkKey) : -1;
        if (in.attack && atkClip >= 0) {
            // the clip over the attack's duration, its marked strike
            // on the attack's hit window (AnimMap::attackClipAt),
            // eased in and out of the base pose
            float d = std::max(in.attack->duration, 1e-3f);
            float u = 0.0f; int useClip = atkClip;
            (*map_).attackSample(atkKey, atkClip, in.attackT, d, in.attack->activeStart, in.attack->activeEnd, useClip, u);
            std::array<glm::vec3, BONE_COUNT> a = shown.rot; glm::vec3 ro(0.0f);
            gAnims.sample(useClip, u * gAnims.info(useClip).duration, model, a, ro);
            auto ss = [](float a0, float b0, float x) { float v = std::clamp((x - a0) / (b0 - a0), 0.0f, 1.0f); return v * v * (3 - 2 * v); };
            // Keep the contact pose through activeEnd. Let longer recoveries
            // ease back to locomotion earlier while the feet start moving.
            float recover = d - 0.12f;
            if (in.attack->blade && in.attack->effect != "arrow" && in.grounded)
                recover = std::max(in.attack->activeEnd, d - glm::mix(0.12f, 0.23f, glm::smoothstep(0.0f, 12.0f, speed)));
            float w = ss(0.0f, 0.06f, in.attackT) * (1.0f - ss(std::min(recover, d - 0.001f), d, in.attackT));
            for (int b = 0; b < BONE_COUNT; b++) if (gAnims.drives(b)) shown.rot[b] = blendRot(shown.rot[b], a[b], w);
            // a swing in deep water: the standing clip raised, so the blade clears the surface
            if (in.swimming) shown.rootOffset.y += (*map_).swimSwingLift * w;
        } else if (in.attack) {
            float drop = 0.0f;
            shown.heldTurn = 0.0f;
            combatanim::apply(in.attack->pose, in.attack->duration, in.attackT, shown.rot, drop);
            if (!in.grounded) shown.rootOffset.y -= drop;
        }

        // ── Hit reactions ────────────────────────────────
        bool ownRoot = reactions(model, in, dt);

        // ── Inertialization: no snaps between motions ────
        // When what plays changes at once (an attack starts, a combo
        // goes to its next swing, a dodge cancels a swing, a roll
        // ends), the new pose starts where the body actually was: the
        // difference is kept as an offset that fades out over
        // INERT_TIME, so the limbs carry on into the new motion
        // instead of jumping to it
        {
            bool changed = in.attack != lastAttack || (in.attack && in.attackT + 1e-4f < lastAttackT) ||
                           in.move != lastMove || in.grounded != lastGrounded ||
                           in.react != lastReact || (in.react != React::None && in.reactAge + 1e-4f < lastReactAge) ||
                           (in.exposed > 0.0f) != lastExposed;
            // (not into a fall or a get-up: the ragdoll covers those)
            if (changed && haveLast) {
                for (int b = 0; b < BONE_COUNT; b++) inertOff[b] = angleDiff(lastOut[b], shown.rot[b]);
                inertT = 0.0f;
            }
            lastAttack = in.attack; lastAttackT = in.attackT; lastMove = in.move; lastGrounded = in.grounded;
            lastReact = in.react; lastReactAge = in.reactAge; lastExposed = in.exposed > 0.0f;
            lastGetUp = in.getUp;
            inertT += dt;
            if (inertT < INERT_TIME) {
                float u = std::clamp(inertT / INERT_TIME, 0.0f, 1.0f);
                float f = 1.0f - u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);    // smootherstep down to 0
                for (int b = 0; b < BONE_COUNT; b++) shown.rot[b] += inertOff[b] * f;
            }
            lastOut = shown.rot;
            haveLast = true;
        }

        if (in.roar>=0 && in.roar<1 && !in.dead && !in.attack && in.react==React::None) {
            // Plant the feet, pull in for a breath, then throw the hammer arm up.
            float u=in.roar;
            float pull=glm::smoothstep(0.f,.16f,u)*(1-glm::smoothstep(.16f,.32f,u));
            float shout=glm::smoothstep(.15f,.33f,u)*(1-glm::smoothstep(.72f,1.f,u));
            shown.rot[B_SPINE].x+=14*pull-10*shout;
            shown.rot[B_HEAD].x+=15*pull-24*shout;
            auto spread=[&](int bone,glm::vec3 goal) {
                shown.rot[bone]=glm::mix(shown.rot[bone],goal,shout);
            };
            spread(B_SHOULDER_R,{-125,0,-48});
            spread(B_ELBOW_R,{-22,0,0});
            spread(B_SHOULDER_L,{-34,0,60});
            spread(B_ELBOW_L,{-25,0,0});
        }

        // ── Keep the feet on the ground ──────────────────
        // Lower the body until the lower foot touches down,
        // so bent knees (crouch, stride, a swing's step) never
        // float
        if (in.grounded && in.move != AnimInput::Move::Roll && !in.flying && !ownRoot) {
            std::array<glm::mat4, BONE_COUNT> mats;
            Pose probe = shown;
            probe.rootOffset.y = 0.0f;
            boneMatrices(model, probe, mats);
            float low = std::min(mats[B_ANKLE_L][3].y, mats[B_ANKLE_R][3].y);
            float want = model.footHeight - low;                // ≤ 0 when the legs bend
            pose.rootOffset.y = shown.rootOffset.y = std::min(0.0f, want);
        }
        return shown;
    }
