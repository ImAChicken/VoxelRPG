#pragma once
// ══════════════════════════════════════════════════════════
// ChainBody — a body that's a line of bones (the sea serpent)
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-21: "It should be moved as a line with bones. This should make it very easy to make it slither and
// move in patterns ... Each bone should probably get its own hitbox and damage to do critical to the boss."
//
// Joint 0 is the head, joint i a step further back. What moves it (npc/Serpent.h) only says where the joints are;
// this turns that into a frame a bone (the model is skinned to them: character/MonsterModel.h, bones s0 ..) and a box a
// bone (what blades, arrows and spells meet). A hit's damage is multiplied by the share of the bone it landed on.
// Human::chain; the numbers are npcs.toml `chain = { … }`. No graphics. docs/engine/chain-bodies.md
// (Claude, 2026-12-21)
#include "../game/HitShapes.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

struct ChainDef {
    int   joints = 0;                       // 0: not one
    float step = 9.0f;                      // voxels between two joints
    float girth = 7.5f, tail = 1.0f;        // half its thickness: from the neck on, at the tail's end
    int   neck = 9;                         // joints it can raise out of the water
    glm::vec3 head{ 9.0f, 10.0f, 14.0f };   // the head's box: half its width, height, length …
    float headAhead = 8.0f;                 // … its middle this far ahead of joint 0
    // the share of a hit's damage by where it lands: the head (its critical spot), the neck, the body, the tail; and
    // the head's while its mouth is open
    float headShare = 2.0f, neckShare = 1.0f, bodyShare = 0.6f, tailShare = 0.4f, mouthShare = 3.0f;
    // how it swims and fights (npc/Serpent.h)
    float speed = 26.0f, fast = 52.0f, turn = 1.5f, rise = 44.0f, slither = 34.0f;   // (slither: over land, before its anger's haste)
    float bite = 30.0f, slam = 22.0f;
    // it notices you this near its head; then it's after you wherever you go, until you're over `keep` away or out of
    // its sight for `forget` s (it looks where it last saw you meanwhile)
    float sight = 170.0f, keep = 280.0f, forget = 10.0f;
    // its manner (npcs.toml `manner = "calm"`; the moon serpent, Eddie, 2026-12-22): it means nobody harm, comes to look at
    // whoever's by its water, and only fights whoever hurts it
    bool  calm = false;
    // `manner = "viper"`: a snake on the land, moved by an NPC's own body and brain (npc/Viper.h), its line only laid after it
    bool  land = false;
    int   ball = 0;                         // > 0: they knot together, this many to a ball (npc/ViperBall.h)
    int   swarm = 0;                        // > 0: they go about in a swarm, this many to one, along its head\'s trail (npc/ViperSwarm.h)
    float tall = 0.0f;                      // > 0: each bone's box reaches this far up (vox): one low on the ground a blade still meets
    // it fights with water, from a way off (a spell id, two ground effects'); empty: with its mouth and its body
    std::string jet, wave, whirl;
    bool water() const { return !jet.empty(); }
    bool on() const { return joints > 2; }
};

struct ChainBody {
    ChainDef def;
    std::vector<glm::vec3> at, was;         // the joints now and last tick, the head first (world voxels)
    std::vector<glm::vec3> up;              // each joint's back
    std::vector<glm::vec3> drift;           // how each joint's been moving (vox/s, smoothed): its silks trail behind that
    glm::vec3 look{ 0, 0, 1 }, lookWas{ 0, 0, 1 };      // the way the head points (it may turn off its neck's line)
    float tongue = 0.0f;                    // out of its mouth (0..1)
    float jaw = 0.0f, fins = 0.0f;          // how open the mouth, how spread the fins (0..1)
    bool  shut = false;                     // (of a ball: covered by the others just now, or just knocked out of it: a swing cuts only so many)
    bool  clump = false, solid = false;     // knotted in a ball of them; … and the one that carries it
    int   lastHit = -1;                     // the joint last hit, and s since (it flashes)
    float hitAge = 9.0f;

    // Laid out straight behind a head at p, facing f
    void lay(glm::vec3 p, glm::vec3 f) {
        at.resize((size_t)def.joints); up.assign(at.size(), glm::vec3(0, 1, 0));
        look = lookWas = glm::normalize(f);
        for (size_t i = 0; i < at.size(); i++) at[i] = p - look * (def.step * (float)i);
        was = at; drift.assign(at.size(), glm::vec3(0.0f));
    }
    // half its thickness at joint i
    float thick(int i) const {
        const float f = (float)i / std::max(1.0f, (float)def.joints - 1.0f), k = std::clamp((f - 0.4f) / 0.6f, 0.0f, 1.0f);
        return def.girth + (def.tail - def.girth) * k * k;
    }
    float share(int i) const {
        if (i <= 0) return jaw > 0.5f ? def.mouthShare : def.headShare;
        return i <= def.neck ? def.neckShare : i < def.joints * 7 / 10 ? def.bodyShare : def.tailShare;
    }
    bool critical(int i) const { return i == 0; }
    // the way the line runs at joint i, toward the head
    glm::vec3 along(const std::vector<glm::vec3>& p, int i) const {
        const int n = (int)p.size(), a = std::max(0, i - 1), b = std::min(n - 1, i + 1);
        const glm::vec3 d = p[(size_t)a] - p[(size_t)b];
        const float l = glm::length(d);
        return l > 1e-4f ? d / l : look;
    }
    // Once the joints are moved: each one's back, carried down the line from the head's so an arch keeps its spines
    // outward, and drawn to the sky wherever it runs level
    void settle(float dt = 1.0f / 60.0f) {
        if (drift.size() != at.size()) drift.assign(at.size(), glm::vec3(0.0f));
        if (was.size() == at.size() && dt > 1e-4f)
            for (size_t i = 0; i < at.size(); i++) drift[i] += ((at[i] - was[i]) / dt - drift[i]) * std::min(1.0f, dt * 5.0f);
        if (up.size() != at.size()) up.assign(at.size(), glm::vec3(0, 1, 0));
        glm::vec3 u(0, 1, 0);
        for (int i = 0; i < (int)at.size(); i++) {
            const glm::vec3 t = i == 0 ? look : along(at, i);
            const float level = 1.0f - t.y * t.y;
            glm::vec3 w = i == 0 ? (level > 0.05f ? glm::vec3(0, 1, 0) : up[0]) : u + glm::vec3(0, 1, 0) * (0.35f * level * level);
            w -= t * glm::dot(w, t);
            const float l = glm::length(w);
            if (l > 1e-3f) u = w / l;
            else { u = glm::cross(t, glm::vec3(1, 0, 0)); u = glm::length(u) > 1e-3f ? glm::normalize(u) : glm::vec3(0, 0, 1); }
            up[(size_t)i] = u;
        }
    }
    // Joint i's frame between last tick (0) and this (1): x its right, y its back, z toward the head
    glm::mat4 frame(int i, float k = 1.0f) const {
        const size_t j = (size_t)i;
        const glm::vec3 p = was.size() == at.size() ? glm::mix(was[j], at[j], k) : at[j];
        glm::vec3 t = i == 0 ? glm::mix(lookWas, look, k) : along(at, i);
        t = glm::length(t) > 1e-4f ? glm::normalize(t) : look;
        glm::vec3 r = glm::cross(up[j], t);
        r = glm::length(r) > 1e-4f ? glm::normalize(r) : glm::vec3(1, 0, 0);
        const glm::vec3 u = glm::cross(t, r);
        return glm::mat4(glm::vec4(r, 0), glm::vec4(u, 0), glm::vec4(t, 0), glm::vec4(p, 1));
    }
    hitshape::OBB box(int i) const {
        const glm::mat4 m = frame(i);
        if (def.tall > 0.0f && !clump) {              // (a post over the bone, upright however it lies)
            const float r = (i == 0 ? def.head.x : thick(i)) + 0.6f, half = std::max(r, def.tall * 0.5f);
            const glm::vec3 p = glm::vec3(m[3]) + (i == 0 ? look * def.headAhead : glm::vec3(0.0f));
            hitshape::OBB o = hitshape::place(glm::translate(glm::mat4(1.0f), p), glm::vec3(-r, -thick(i), -r), glm::vec3(r, half * 2.0f - thick(i), r));
            return o;
        }
        if (i == 0) return hitshape::place(m, glm::vec3(-def.head.x, -def.head.y, def.headAhead - def.head.z), glm::vec3(def.head.x, def.head.y, def.headAhead + def.head.z));
        const float r = thick(i), l = def.step * 0.5f;
        return hitshape::place(m, glm::vec3(-r, -r, -l), glm::vec3(r, r, l));
    }
    // How many of its joints can be hit, from its head on (in a ball, only what sticks out of it: the rest is under the others)
    int bare() const { return shut ? 0 : clump ? std::min(8, (int)at.size()) : (int)at.size(); }
    // The joint whose box is nearest a point, and how far outside it that is (0: in it)
    int nearest(glm::vec3 p, float* off = nullptr) const {
        int best = 0; float d = 1e9f;
        for (int i = 0; i < bare(); i++) {
            if (glm::length(at[(size_t)i] - p) > d + def.head.z * 2.0f + def.step) continue;
            const float e = glm::length(hitshape::closest(box(i), p) - p);
            if (e < d) { d = e; best = i; }
        }
        if (off) *off = d;
        return best;
    }
    // How far joint i's middle is from the head's own middle line (its skull to its snout): under the two's thickness,
    // it's in its own head
    float fromHead(int i) const {
        const glm::vec3 a = at[0], d = look * (def.headAhead + def.head.z * 0.8f), q = at[(size_t)i] - a;
        return glm::length(q - d * std::clamp(glm::dot(q, d) / std::max(1e-4f, glm::dot(d, d)), 0.0f, 1.0f));
    }
    // A hit's `bone` for joint i (under -1, so it's never taken for one of a person's), and back
    static int boneOf(int i) { return -2 - i; }
    static int jointOf(int bone) { return bone <= -2 ? -2 - bone : -1; }
    void struck(int i) { lastHit = i; hitAge = 0.0f; }
};
