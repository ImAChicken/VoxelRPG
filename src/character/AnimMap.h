#pragma once
#include "AnimClips.h"
#include <toml++/toml.hpp>
#include <iostream>
#include <string>
#include <array>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// AnimMap — which clip plays for which state
// ══════════════════════════════════════════════════════════
// data/animations/anim_map.toml: locomotion states and moveset
// attacks → clips in gAnims. -1 = no clip (the procedural
// animation plays instead). Resolve again after gAnims reloads.
struct AnimMap {
    bool useClips = true;
    int idle = -1, walk = -1, run = -1, sprint = -1, crouchIdle = -1, crouchWalk = -1,
        combatIdle = -1, airUp = -1, airDown = -1, roll = -1, guard = -1, guardShield = -1,
        swimIdle = -1, swim = -1;
    float swimSwingLift = 0.0f;          // … and an attack's clip in the water (so the blade clears it)
    float swimLift = 0.0f;               // inches: the swim clips' body raised (so the head clears the water)
    // a roll across where the body faces: a hop to the side. The part of
    // each clip a roll plays (fractions: the dodge, not the stand-up after)
    int dodgeLeft = -1, dodgeRight = -1;
    float rollSpan[2] = { 0.0f, 1.0f }, dodgeSpan[2] = { 0.0f, 1.0f };
    float walkSpeed = 9.6f, runSpeed = 52.7f, sprintSpeed = 81.2f, crouchSpeed = 7.4f;   // the clips' own speeds
    float walkToRun = 18.0f, runToSprint = 46.0f, blendWidth = 5.0f;                       // where they hand over
    // Hit reactions (CharacterAnimator's reaction layer): a stumble
    // (high: hit on the head), a broken guard, parried and open, the
    // fall's shape while knocked down, dying, getting up off the back
    int stagger = -1, staggerHigh = -1, guardBreak = -1, exposed = -1, knockdown = -1, death = -1, getUp = -1;
    // in the air (a launch, a juggle): thrown up, hit from the left or
    // the right, falling (looped)
    int launch = -1, airHitL = -1, airHitR = -1, airFall = -1;
    float getUpFrom = 0.1f;            // s into the get-up clip it starts (the clip's first moment just lies there)
    // A set's (below) rising out of the ground as it first appears (a zombie's), -1: none
    int spawn = -1;
    // Walking any way, not only forward (Eddie, 2026-12-11: "the sideways walk blending system"):
    // a forward loop's 8 clips by the way it goes against where the body faces, from ahead clockwise
    // (ahead, ahead-right, right, back-right, back, back-left, left, ahead-left); -1 a way it hasn't
    // (that way blends from its neighbours). anim_map.toml [directions]. A set (below) shares them:
    // they're keyed by the forward clip, so the zombie's walk finds its own
    std::unordered_map<int, std::array<int, 8>> dirs;
    const std::array<int, 8>* directions(int forward) const {
        auto it = dirs.find(forward);
        return it == dirs.end() ? nullptr : &it->second;
    }
    float lean = 1.0f;                 // × how far hits lean the body (the lean spring; 0: off)
    std::unordered_map<std::string, int> attacks;      // moveset attack id → clip
    // Where each attack clip strikes (fractions of the clip): the
    // clip is played so this part fills the attack's hit window
    // (movesets.toml 'active'); none = stretched evenly
    struct Strike { float from = -1.0f, to = -1.0f; };
    std::unordered_map<std::string, Strike> strikes;
    // An attack's recovery clip ('rec', the packs' *_Rec): the swing
    // clip plays to its end at the strike's own pace after the hit
    // window, then the recovery fills the rest of the attack. A combo's
    // next swing cuts in (combo_from) before or during it
    std::unordered_map<std::string, int> recs;

    bool load(const char* path) {
        *this = AnimMap();
        try {
            auto t = toml::parse_file(path);
            useClips = t["use_clips"].value_or(true);
            auto clip = [&](const char* key) {
                std::string n = t["locomotion"][key].value_or(std::string());
                int c = n.empty() ? -1 : gAnims.find(n);
                if (!n.empty() && c < 0) std::cerr << path << ": no clip '" << n << "' (" << key << ")\n";
                return c;
            };
            if (auto* d = t["directions"].as_table())
                for (auto& [k, v] : *d) {
                    const int fwd = gAnims.find(std::string(k.str()));
                    auto* arr = v.as_array();
                    if (fwd < 0 || !arr || arr->size() != 8) { std::cerr << path << ": [directions] " << k.str() << ": a known clip and 8 names\n"; continue; }
                    std::array<int, 8> ways{};
                    for (size_t i = 0; i < 8; i++) {
                        const std::string n = (*arr)[i].value_or(std::string());
                        ways[i] = n.empty() ? -1 : gAnims.find(n);
                        if (!n.empty() && ways[i] < 0) std::cerr << path << ": [directions] " << k.str() << ": no clip '" << n << "'\n";
                    }
                    ways[0] = fwd;
                    dirs[fwd] = ways;
                }
            idle = clip("idle"); walk = clip("walk"); run = clip("run"); sprint = clip("sprint");
            crouchIdle = clip("crouch_idle"); crouchWalk = clip("crouch_walk"); combatIdle = clip("combat_idle");
            airUp = clip("air_up"); airDown = clip("air_down"); roll = clip("roll"); guard = clip("guard"); guardShield = clip("guard_shield");
            dodgeLeft = clip("dodge_left"); dodgeRight = clip("dodge_right");
            swimIdle = clip("swim_idle"); swim = clip("swim");
            swimLift = (float)t["locomotion"]["swim_lift"].value_or(0.0);
            swimSwingLift = (float)t["locomotion"]["swim_swing_lift"].value_or(0.0);
            auto span = [&](const char* key, float* out) {
                if (auto* a = t["locomotion"][key].as_array(); a && a->size() == 2) {
                    out[0] = (float)(*a)[0].value_or(0.0); out[1] = (float)(*a)[1].value_or(1.0);
                }
            };
            span("roll_span", rollSpan); span("dodge_span", dodgeSpan);
            auto react = [&](const char* key) {
                std::string n = t["reactions"][key].value_or(std::string());
                int c = n.empty() ? -1 : gAnims.find(n);
                if (!n.empty() && c < 0) std::cerr << path << ": no clip '" << n << "' (reactions." << key << ")\n";
                return c;
            };
            stagger = react("stagger"); staggerHigh = react("stagger_high"); guardBreak = react("guard_break");
            exposed = react("exposed"); knockdown = react("knockdown"); death = react("death"); getUp = react("get_up");
            launch = react("launch"); airHitL = react("air_hit_l"); airHitR = react("air_hit_r"); airFall = react("air_fall");
            getUpFrom = std::max(0.0f, (float)t["reactions"]["get_up_from"].value_or(0.1));
            lean = std::max(0.0f, (float)t["reactions"]["lean"].value_or(1.0));
            walkSpeed = (float)t["speeds"]["walk"].value_or(9.6);
            runSpeed = (float)t["speeds"]["run"].value_or(52.7);
            sprintSpeed = (float)t["speeds"]["sprint"].value_or(81.2);
            crouchSpeed = (float)t["speeds"]["crouch_walk"].value_or(7.4);
            walkToRun = (float)t["switch"]["walk_to_run"].value_or(18.0);
            runToSprint = (float)t["switch"]["run_to_sprint"].value_or(46.0);
            blendWidth = std::max(0.5f, (float)t["switch"]["blend"].value_or(5.0));
            // [attacks] by moveset attack id; [casts] by spell cast pose
            // (spells.toml anim: push, overhead …), kept as "cast_<pose>",
            // the pose of every spell's cast attack (game/Spells.h)
            for (const char* tableName : { "attacks", "casts" })
            if (auto* a = t[tableName].as_table())
                for (auto& [k0, v] : *a) {
                    struct { std::string s; const std::string& str() const { return s; } } k{ std::string(tableName) == "casts" ? "cast_" + std::string(k0.str()) : std::string(k0.str()) };
                    // "Clip"  or  { clip = "Clip", strike = [from, to] }
                    std::string n = v.value_or(std::string());
                    Strike st;
                    if (auto* tb = v.as_table()) {
                        n = (*tb)["clip"].value_or(std::string());
                        std::string rn = (*tb)["rec"].value_or(std::string());
                        if (!rn.empty()) {
                            int rc = gAnims.find(rn);
                            if (rc < 0) std::cerr << path << ": no clip '" << rn << "' (attack " << k.str() << " rec)\n";
                            else recs[std::string(k.str())] = rc;
                        }
                        if (auto* s = (*tb)["strike"].as_array(); s && s->size() == 2) {
                            st.from = (float)(*s)[0].value_or(-1.0);
                            st.to = (float)(*s)[1].value_or(-1.0);
                            if (!(st.from >= 0.0f && st.to > st.from && st.to <= 1.0f)) {
                                std::cerr << path << ": attack " << k.str() << ": strike must be [from, to] in 0..1\n";
                                st = Strike();
                            }
                        }
                    }
                    int c = gAnims.find(n);
                    if (c < 0) std::cerr << path << ": no clip '" << n << "' (attack " << k.str() << ")\n";
                    else { attacks[std::string(k.str())] = c; if (st.from >= 0.0f) strikes[std::string(k.str())] = st; }
                }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        return true;
    }
    // Where in the clip (0..1) to be, t seconds into an attack
    // with this hit window and duration: the strike marked in
    // the clip lines up with [activeStart, activeEnd]
    float attackClipAt(const std::string& id, float t, float duration, float activeStart, float activeEnd) const {
        float d = std::max(duration, 1e-3f);
        auto it = strikes.find(id);
        if (it == strikes.end() || activeEnd <= activeStart || activeStart <= 0.0f || activeEnd >= d)
            return std::clamp(t / d, 0.0f, 1.0f);
        const Strike& s = it->second;
        if (t < activeStart) return s.from * std::max(t, 0.0f) / activeStart;
        if (t <= activeEnd)  return s.from + (s.to - s.from) * (t - activeStart) / (activeEnd - activeStart);
        return std::min(1.0f, s.to + (1.0f - s.to) * (t - activeEnd) / (d - activeEnd));
    }
    // Which clip and where in it (0..1), t seconds into an attack: the
    // swing (attackClipAt), and with a recovery clip, the swing at the
    // strike's pace to its end, then the recovery over what's left
    void attackSample(const std::string& id, int clip, float t, float duration, float activeStart, float activeEnd,
                      int& outClip, float& u) const {
        outClip = clip;
        auto r = recs.find(id);
        auto s = strikes.find(id);
        if (r == recs.end() || s == strikes.end() || clip < 0 || activeEnd <= activeStart || t <= activeEnd) {
            u = attackClipAt(id, t, duration, activeStart, activeEnd);
            return;
        }
        // seconds of attack per clip fraction, as the strike plays
        const float pace = (activeEnd - activeStart) / std::max(s->second.to - s->second.from, 1e-3f);
        const float swingEnd = std::min(duration, activeEnd + (1.0f - s->second.to) * pace);
        if (t <= swingEnd || swingEnd >= duration - 1e-3f) {
            u = std::min(1.0f, s->second.to + (t - activeEnd) / pace);
            return;
        }
        outClip = r->second;
        u = std::clamp((t - swingEnd) / (duration - swingEnd), 0.0f, 1.0f);
    }
    // The key an attack's clip is found by: its id, else its pose (a
    // spell's cast: "cast_push")
    const std::string& attackKey(const std::string& id, const std::string& pose) const {
        return attacks.count(id) ? id : pose;
    }
    int attackClip(const std::string& id) const {
        if (!useClips) return -1;
        auto it = attacks.find(id);
        return it == attacks.end() ? -1 : it->second;
    }
};
inline AnimMap gAnimMap;

// ── Animation sets: a kind of body's own walk, run, idle … ──────────
// anim_map.toml [sets.<name>]: the shared map with some of its clips
// swapped (Eddie, 2026-12-09: the zombies on UAL2's zombie clips). An
// NPC type picks one with npcs.toml anim_set = "<name>"; everything a
// set leaves out stays the shared map's. Keys, all optional:
//   idle walk run sprint combat_idle      clips (locomotion)
//   walk_speed run_speed sprint_speed     vox/s each clip moves at
//   get_up death knockdown stagger        clips (reactions)
//   spawn                                 a clip it rises with when it
//                                         first appears (npc rise)
// Attacks aren't per set: they're the moveset's (anim_map [attacks]).
struct AnimSets {
    std::vector<std::string> names;
    std::vector<AnimMap> maps;
    int find(const std::string& n) const {
        for (size_t i = 0; i < names.size(); i++) if (names[i] == n) return (int)i;
        return -1;
    }
    const AnimMap* get(int i) const { return i >= 0 && i < (int)maps.size() ? &maps[(size_t)i] : nullptr; }
    void load(const char* path, const AnimMap& base) {
        names.clear(); maps.clear();
        try {
            auto t = toml::parse_file(path);
            auto* sets = t["sets"].as_table();
            if (!sets) return;
            for (auto& [k, v] : *sets) {
                auto* st = v.as_table();
                if (!st) continue;
                AnimMap m = base;
                const std::string name(k.str());
                auto clip = [&](const char* key, int& out) {
                    std::string n = (*st)[key].value_or(std::string());
                    if (n.empty()) return;
                    const int c = gAnims.find(n);
                    if (c < 0) std::cerr << path << ": set " << name << ": no clip '" << n << "' (" << key << ")\n";
                    else out = c;
                };
                clip("idle", m.idle); clip("walk", m.walk); clip("run", m.run); clip("sprint", m.sprint);
                clip("combat_idle", m.combatIdle); clip("get_up", m.getUp); clip("death", m.death);
                clip("knockdown", m.knockdown); clip("stagger", m.stagger); clip("spawn", m.spawn);
                m.walkSpeed = (float)(*st)["walk_speed"].value_or((double)m.walkSpeed);
                m.runSpeed = (float)(*st)["run_speed"].value_or((double)m.runSpeed);
                m.sprintSpeed = (float)(*st)["sprint_speed"].value_or((double)m.sprintSpeed);
                names.push_back(name);
                maps.push_back(std::move(m));
            }
        } catch (const toml::parse_error&) {}     // (AnimMap::load has said what's wrong)
    }
};
inline AnimSets gAnimSets;
