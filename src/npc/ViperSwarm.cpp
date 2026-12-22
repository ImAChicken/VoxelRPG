// ViperSwarm.h's function bodies
#include "ViperSwarm.h"
#include <algorithm>
#include <cmath>

auto ViperSwarm::drop(glm::vec3 at) -> void {
    if (!crumbs.empty()) {
        // (a new head, a little way back: the trail goes on from where it is)
        while (crumbs.size() > 2 && glm::length(crumbs[1] - at) < glm::length(crumbs[0] - at)) crumbs.pop_front();
        if (glm::length(at - crumbs.front()) < CRUMB) return;
    }
    crumbs.push_front(at);
    while ((int)crumbs.size() > CRUMBS) crumbs.pop_back();
}

auto ViperSwarm::along(glm::vec3 headAt, float back, float aside) const -> glm::vec3 {
    glm::vec3 a = headAt, way(0.0f);
    for (const glm::vec3& c : crumbs) {
        const glm::vec3 d = c - a; const float l = glm::length(d);
        if (l < 1e-3f) continue;
        way = -d / l;
        if (back <= l) { a += d * (back / l); back = 0.0f; break; }
        back -= l; a = c;
    }
    way.y = 0; const float l = glm::length(way);
    if (l < 1e-3f) return a;
    way /= l;
    if (back > 0.0f) a -= way * std::min(back, 60.0f);      // (past the last of them: on behind)
    return a + glm::vec3(-way.z, 0, way.x) * aside;
}

auto ViperSwarm::nestOf(int k) -> glm::vec3 {
    const float a = 2.39996f * (float)(k + 1), r = 6.0f * std::sqrt((float)(k + 1));
    return glm::vec3(std::cos(a) * r, 0, std::sin(a) * r);
}
