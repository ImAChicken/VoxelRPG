#pragma once
// A chain body's skinning matrices (entity/ChainBody.h drawn with character/MonsterModel.h): the model's bones s0, s1 ..
// at the line's frames, and off its head a jaw, fins and a crest, open and spread as the body says. The model lies along
// -z at rest from joint 0 at the origin, a unit a voxel (tools/gen_sea_serpent.py). (Claude, 2026-12-21)
#include "../entity/ChainBody.h"
#include "MonsterModel.h"

inline void chainSkin(const ChainBody& c, const MonsterModel& m, float k, float time, std::vector<glm::mat4>& out) {
    out.assign(m.bones.size(), glm::mat4(1.0f));
    if (c.at.empty()) return;
    const glm::mat4 head = c.frame(0, k);
    const float fold = 1.0f - std::clamp(c.fins, 0.0f, 1.0f), beat = std::sin(time * 5.0f);
    for (size_t i = 0; i < m.bones.size(); i++) {
        const std::string& n = m.bones[i].name;
        if (n[0] == 's' && n.size() <= 3) { out[i] = c.frame(std::min((int)i, (int)c.at.size() - 1), k) * m.bones[i].invBind; continue; }
        glm::vec3 axis(1, 0, 0); float a = 0;
        if (n == "jaw") a = 0.62f * c.jaw;
        else if (n == "crest") a = -0.9f * fold - 0.04f * beat;
        else {
            const float s = n.back() == 'l' ? 1.0f : -1.0f;
            axis = glm::vec3(0, 1, 0);
            a = s * (n[0] == 'f' ? 0.75f * fold + 0.05f * beat : 0.3f * fold + 0.22f * std::sin(time * 3.4f));
        }
        const glm::vec3 at = -glm::vec3(m.bones[i].invBind[3]);
        out[i] = head * glm::translate(glm::mat4(1.0f), at) * glm::rotate(glm::mat4(1.0f), a, axis) * m.bones[i].invBind;
    }
}
