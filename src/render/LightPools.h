#pragma once
#include <glm/glm.hpp>
#include <array>
#include <algorithm>

namespace fx {
// Render-only lights, rebuilt per view. Keep the strongest nearby sources
// when several overlapping spells go off together. See terrainlight.glsl.
struct LightPools {
    static constexpr int limit = 8;
    std::array<glm::vec4, limit> centers{}, colors{};
    std::array<float, limit> scores{};
    int count = 0;
    void add(glm::vec3 eye, glm::vec3 at, float radius, glm::vec3 color) {
        float d = glm::length(at - eye);
        if (radius <= 0 || d >= 160.f) return;
        color *= 1.f - glm::smoothstep(125.f, 160.f, d);
        float score = glm::length(color) / (1.f + d * d / (radius * radius));
        if (score <= 0.001f) return;
        int i = count;
        if (count == limit) {
            i = int(std::min_element(scores.begin(), scores.end()) - scores.begin());
            if (scores[i] >= score) return;
        } else ++count;
        centers[i] = glm::vec4(at, 1.f / (radius * radius));
        colors[i] = glm::vec4(color, 0.f);
        scores[i] = score;
    }
    glm::vec3 sample(glm::vec3 pos) const {
        glm::vec3 sum(0.f);
        for (int i = 0; i < count; ++i) {
            glm::vec3 v = glm::vec3(centers[i]) - pos;
            float f = std::max(0.f, 1.f - glm::dot(v, v) * centers[i].w);
            sum += glm::vec3(colors[i]) * f * f;
        }
        return glm::min(sum, glm::vec3(1.5f));
    }
};
}
