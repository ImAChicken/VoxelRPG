// ViperBall.h's function bodies
#include "ViperBall.h"

namespace {
float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }
// a number 0..1 of a snake's own, the k-th
float own(uint64_t seed, uint32_t k) { uint64_t h = (seed + 0x9E3779B97F4A7C15ull * (k + 1)); h ^= h >> 30; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 27; h *= 0x94D049BB133111EBull; h ^= h >> 31; return (float)(h >> 40) / 16777216.0f; }
}

auto ViperBall::tick(float dt) -> void {
    time += dt;
    radius += (sizeOf(count) - radius) * std::min(1.0f, dt * 2.0f);
    glm::vec3 v(vel.x, 0, vel.z); const float speed = glm::length(v);
    if (speed > 0.5f) turned = glm::normalize(glm::angleAxis(speed * dt / std::max(radius, 2.0f), glm::normalize(glm::cross(glm::vec3(0, 1, 0), v))) * turned);
    centre = glm::vec3(foot.x, std::max(foot.y, floor) + radius * (0.86f + 0.03f * std::sin(time * 2.1f)), foot.z);
}

auto ViperBall::lay(ChainBody& b, uint64_t seed, float grip, float dt) const -> void {
    const int n = (int)b.at.size(); if (n < 8) return;
    const float L = b.def.step;
    b.was = b.at; b.lookWas = b.look; b.hitAge += dt;
    // its own way round the ball: a tilted round that wanders to either side, nearer in or further out, and it creeps along it
    const float z = 2.0f * own(seed, 0) - 1.0f, az = 6.2831853f * own(seed, 1), s = std::sqrt(std::max(0.0f, 1 - z * z));
    glm::vec3 c(s * std::cos(az), z, s * std::sin(az)); c = turned * c;
    glm::vec3 a = glm::cross(c, std::fabs(c.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)); a = glm::normalize(a);
    const glm::vec3 e = glm::cross(c, a);
    const float deep = 0.60f + 0.42f * std::sqrt(own(seed, 2)), R = std::max(2.2f, radius * deep - 0.5f), side = own(seed, 3) < 0.5f ? 1.0f : -1.0f;
    const float wob = 0.30f + 0.30f * own(seed, 4), ph = 6.2831853f * own(seed, 5), creep = (fighting ? 5.0f : 2.6f) * (0.7f + 0.6f * own(seed, 6));
    const float at0 = 6.2831853f * own(seed, 7) + side * time * creep / R;
    const glm::vec3 up = slope;
    auto path = [&](float th) {
        const float w = wob * std::sin(2.0f * th + ph + time * 0.5f);
        const float r = R * (1.0f + 0.10f * std::sin(3.0f * th + ph * 1.7f + time * 0.8f));
        glm::vec3 p = glm::normalize((a * std::cos(th) + e * std::sin(th)) + c * w) * r; p.y *= 0.88f;
        p += centre;
        // (not into the ground under it: spread along it)
        const float under = (floor + b.def.girth) - (p.y + (up.x * (p.x - foot.x) + up.z * (p.z - foot.z)) / std::max(up.y, 0.3f)); if (under > 0) p.y += under;
        return p;
    };
    // the heads: raised off it toward its prey, waving; the few that face it most are the ones thrown in a lash
    const int  neck = 6;
    glm::vec3 root = path(at0 - side * (neck * L) / R), radial = glm::normalize(root - centre);
    const glm::vec3 to = prey + glm::vec3(0, 6, 0) - root; const float far = glm::length(to);
    const float faces = glm::dot(radial, far > 1e-3f ? to / far : radial);
    float out = fighting ? 0.75f : 0.30f, throwIt = 0.0f, draw = 0.0f; b.jaw += ((fighting ? 0.25f : 0.0f) - b.jaw) * std::min(1.0f, dt * 6.0f);
    if (lash >= 0.0f && !rolling && faces > 0.15f) {
        const float t = lash - 0.10f * own(seed, 8);                             // (not all at one instant)
        draw = ease(t / std::max(0.1f, hitAt - 0.1f)); throwIt = t < hitAt - 0.1f ? 0.0f : t < hitAt + 0.12f ? ease((t - hitAt + 0.1f) / 0.09f) : 1.0f - ease((t - hitAt - 0.12f) / std::max(0.1f, (length - hitAt) * 0.6f));
        b.jaw = std::max(b.jaw, draw * (t < hitAt + 0.2f ? 1.0f : 0.0f));
    }
    const int lift = neck + (int)std::lround(6.0f * throwIt);                    // (thrown, more of it leaves the ball)
    // along its path from where its raised part ends, sampled finely, each bone just as long as it is
    float th = at0 - side * (lift * L) / R; const float st = side * 0.35f / R;
    std::vector<glm::vec3> want((size_t)n);
    want[(size_t)lift] = path(th); glm::vec3 last = want[(size_t)lift];
    for (int i = lift + 1; i < n; i++) {
        glm::vec3 p = last;
        for (int k = 0; k < 24; k++) { th -= st; p = path(th); if (glm::length(p - last) >= L) break; }
        const glm::vec3 d = p - last; const float l = glm::length(d); p = last + (l > 1e-4f ? d / l : -radial) * L;
        want[(size_t)i] = last = p;
    }
    // the raised part: off along the path, bending out from the ball toward its prey
    glm::vec3 dir = glm::normalize(want[(size_t)lift] - want[(size_t)lift + 1]); radial = glm::normalize(want[(size_t)lift] - centre + glm::vec3(0, 0.15f * radius, 0));
    const glm::vec3 sway = a * std::sin(time * (1.7f + own(seed, 9)) + ph) + e * std::cos(time * (1.3f + own(seed, 10)) + ph);
    glm::vec3 aim = radial * out + sway * 0.28f + (fighting && far > 1e-3f ? to / far * std::max(0.0f, 0.55f + 0.4f * faces) : glm::vec3(0.0f));
    if (draw > 0.0f) aim = glm::mix(aim, radial * 0.9f - to / std::max(far, 1.0f) * 0.25f + glm::vec3(0, 0.5f, 0), draw * (1 - throwIt));
    if (throwIt > 0.0f) aim = glm::mix(aim, glm::normalize(prey + glm::vec3(0, 6.0f + 3.0f * own(seed, 11), 0) - want[(size_t)lift]), throwIt);
    aim = glm::length(aim) > 1e-3f ? glm::normalize(aim) : radial;
    for (int i = lift - 1; i >= 0; i--) {
        const float u = ease((float)(lift - i) / (throwIt > 0.3f ? 3.0f : 4.5f));
        const glm::vec3 d = glm::mix(dir, aim, u * (throwIt > 0.0f ? 1.0f : 0.85f));
        glm::vec3 p = want[(size_t)i + 1] + (glm::length(d) > 1e-3f ? glm::normalize(d) : aim) * L;
        p.y = std::max(p.y, floor + b.def.girth);
        want[(size_t)i] = p;
    }
    // drawn to it, looser at the ends (they trail a little as it goes), its bones kept their lengths. Just back, it's pulled in by degrees
    for (int i = 0; i < n; i++) {
        const float hold = (throwIt > 0.0f || draw > 0.0f) && i < lift ? 30.0f : 11.0f + 5.0f * own(seed, 12);
        b.at[(size_t)i] += vel * dt * std::min(1.0f, grip * 1.5f);
        b.at[(size_t)i] = glm::mix(b.at[(size_t)i], want[(size_t)i], std::min(1.0f, dt * (2.0f + hold * grip)));
    }
    for (int k = 0; k < 2; k++) for (int i = 1; i < n; i++) {
        const glm::vec3 d = b.at[(size_t)i] - b.at[(size_t)i - 1]; const float l = glm::length(d);
        const glm::vec3 fix = d * ((L - l) / std::max(l, 1e-3f));
        if (k == 0 && i > 1) { b.at[(size_t)i - 1] -= fix * 0.5f; b.at[(size_t)i] += fix * 0.5f; } else b.at[(size_t)i] += fix;
    }
    // which way it looks and its back: out from the ball, not at the sky
    const glm::vec3 along0 = b.at[0] - b.at[1]; const float l0 = glm::length(along0);
    glm::vec3 look = l0 > 1e-3f ? along0 / l0 : aim;
    if (fighting && far > 1e-3f) look = glm::normalize(look + to / far * std::max(0.0f, faces) * 0.8f);
    b.look = glm::normalize(glm::mix(b.look, look, std::min(1.0f, dt * 12.0f)));
    if (b.up.size() != b.at.size()) b.up.assign(b.at.size(), glm::vec3(0, 1, 0));
    for (int i = 0; i < n; i++) {
        const glm::vec3 t = i == 0 ? b.look : b.along(b.at, i);
        glm::vec3 o = b.at[(size_t)i] - centre + glm::vec3(0, i < neck ? radius * 0.5f : 0.0f, 0); o -= t * glm::dot(o, t);
        if (glm::length(o) > 0.05f) b.up[(size_t)i] = glm::normalize(o);
    }
    const float f = std::fmod(time + 3.0f * own(seed, 13), 2.2f);
    b.tongue = b.jaw > 0.3f || f > 0.7f ? 0.0f : std::max(0.0f, std::sin(f * 26.0f)) * 0.6f + 0.4f;
}
