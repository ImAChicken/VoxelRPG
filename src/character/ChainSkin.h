#pragma once
// A chain body's skinning matrices (entity/ChainBody.h drawn with character/MonsterModel.h): the model's bones s0, s1 ..
// at the line's frames, and off its head a jaw, fins and a crest, open and spread as the body says. The model lies along
// -z at rest from joint 0 at the origin, a unit a voxel (tools/gen_sea_serpent.py). (Claude, 2026-12-21)
//
// Silks (tools/gen_moon_serpent.py, 2026-12-22): bones w<l|r|c><n>, in strands off any joint: each hangs from the one before
// it and trails behind the way that joint's been moving (ChainBody::drift), a slow wave running down it to its end; an l
// or r strand is a fin, folded back along the body as c.fins closes.
#include "../entity/ChainBody.h"
#include "MonsterModel.h"

inline void chainSkin(const ChainBody& c, const MonsterModel& m, float k, float time, std::vector<glm::mat4>& out) {
    out.assign(m.bones.size(), glm::mat4(1.0f));
    if (c.at.empty()) return;
    const glm::mat4 one(1.0f), head = c.frame(0, k);
    const float fold = 1.0f - std::clamp(c.fins, 0.0f, 1.0f), beat = std::sin(time * 5.0f);
    auto rest = [&](int i) { return -glm::vec3(m.bones[(size_t)i].invBind[3]); };
    std::vector<glm::mat4> silk;                             // (the strands' bones, placed: the ones after hang from them)
    for (size_t i = 0; i < m.bones.size(); i++) {
        const std::string& n = m.bones[i].name;
        if (n[0] == 's' && n.size() <= 3) { out[i] = c.frame(std::min((int)i, (int)c.at.size() - 1), k) * m.bones[i].invBind; continue; }
        const glm::vec3 at = rest((int)i);
        if (n[0] == 'w' && n.size() > 2 && m.bones[i].parent >= 0) {
            if (silk.empty()) silk.assign(m.bones.size(), one);
            // the joint it hangs from, and how many along its strand it is
            int j = m.bones[i].parent, deep = 0;
            while (m.bones[(size_t)j].name[0] == 'w' && m.bones[(size_t)j].parent >= 0) { j = m.bones[(size_t)j].parent; deep++; }
            const int joint = std::min(j, (int)c.at.size() - 1), up = m.bones[i].parent;
            const glm::mat4 F = c.frame(joint, k);
            const glm::vec3 v = joint < (int)c.drift.size() ? c.drift[(size_t)joint] * glm::mat3(F) : glm::vec3(0.0f);       // (in the joint's own axes)
            const float phase = time * 2.1f - (float)deep * 0.9f + (float)joint * 0.55f + (n[1] == 'r' ? 0.6f : 0.0f);
            const float soft = 0.05f + 0.045f * (float)std::min(deep, 3), s = n[1] == 'l' ? 1.0f : n[1] == 'r' ? -1.0f : 0.0f;
            float yaw = std::clamp(v.x / 90.0f, -0.35f, 0.35f) + soft * std::sin(phase * 0.8f + 1.3f);
            float pitch = std::clamp(-v.y / 90.0f, -0.35f, 0.35f) + soft * std::sin(phase);
            if (deep == 0 && s != 0.0f) yaw += s * (0.42f * fold - 0.10f) ;
            const glm::mat4 P = up == j ? F : silk[(size_t)up];
            const glm::vec3 off = up == j ? at - rest(j) : at - rest(up);
            silk[i] = P * glm::translate(one, off) * glm::rotate(one, yaw, glm::vec3(0, 1, 0)) * glm::rotate(one, pitch, glm::vec3(1, 0, 0));
            out[i] = silk[i] * m.bones[i].invBind;
            continue;
        }
        glm::vec3 axis(1, 0, 0); float a = 0;
        if (n == "tongue") { out[i] = head * glm::translate(one, at + glm::vec3(0.0f, 0.0f, 2.6f * (c.tongue - 1.0f))) * m.bones[i].invBind; continue; }     // (in its mouth, or out)
        if (n == "jaw") a = 0.62f * c.jaw;
        else if (n == "crest") a = -0.9f * fold - 0.04f * beat;
        else {
            const float s = n.back() == 'l' ? 1.0f : -1.0f;
            axis = glm::vec3(0, 1, 0);
            a = s * (n[0] == 'f' ? 0.75f * fold + 0.05f * beat : 0.3f * fold + 0.22f * std::sin(time * 3.4f));
        }
        out[i] = head * glm::translate(one, at) * glm::rotate(one, a, axis) * m.bones[i].invBind;
    }
}
