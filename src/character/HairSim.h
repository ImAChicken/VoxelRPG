#pragma once
// ── Hair that swings ──────────────────────────────────────
// An avatar's hairstyle has chains down the hair that hangs free (tools/avatars/hair_bones.py: long hair, side
// locks, ponytails, twin tails); each chain is a few points that fall with gravity, carry on moving when the head
// moves (and lag behind it), are pulled back toward the hairstyle's shape (more near the root), keep their lengths,
// and stay out of the head, neck, chest and shoulders (spheres). Each segment of a chain is a bone; the hair's
// points are weighted to them (and the head). Steps at 60 a second whatever the frame rate; a jump (teleport,
// first frame) puts it back to the hairstyle's shape.
// No GL here: the renderer turns local() into skin matrices (CharacterRenderer.h, drawAvatar).
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <vector>
#include <algorithm>
#include <cmath>

// the turn taking direction a to direction b (both unit length)
inline glm::quat hairTurn(glm::vec3 a, glm::vec3 b) {
    float c = glm::dot(a, b);
    if (c > 0.99999f) return glm::quat(1, 0, 0, 0);
    glm::vec3 ax = glm::cross(a, b);
    if (glm::length(ax) < 1e-6f) { ax = glm::cross(a, glm::vec3(1, 0, 0)); if (glm::length(ax) < 1e-6f) ax = glm::cross(a, glm::vec3(0, 1, 0)); }
    return glm::angleAxis(std::acos(std::clamp(c, -1.0f, 1.0f)), glm::normalize(ax));
}

struct HairSphere { int joint = 0; glm::vec3 c{0.0f}; float r = 0.0f; };   // model space (metres), on a joint

class HairSim {
public:
    // settings (per second / per step at 60 a second)
    float gravity  = 9.8f;     // m/s²
    float damping  = 0.88f;    // how much of its speed a point keeps each step
    float stiffRoot = 0.20f, stiffTip = 0.06f;   // the pull back toward the hairstyle's shape, root → tip
    float maxBend  = 0.70f;    // radians a joint may bend away from the hairstyle's shape (more folds the mesh)
    float margin   = 0.012f;   // how far outside the spheres (metres)

    // the chains' points at rest (shaped, metres, model space); a chain of k points has k-1 bones; links: pairs of
    // neighbouring chains whose points keep their distance apart (the hair moves as a sheet, not loose strands)
    void setup(const std::vector<std::vector<glm::vec3>>& chains, const std::vector<std::pair<int, int>>& links = {}) {
        C.clear(); nb = 0; K.clear();
        for (const auto& r : chains) {
            if (r.size() < 2) continue;
            Chain c; c.rest = r; c.first = nb; nb += (int)r.size() - 1;
            c.x.assign(r.size(), glm::vec3(0.0f)); c.px = c.x;
            C.push_back(std::move(c));
        }
        for (auto [a, b] : links)
            if (a >= 0 && b >= 0 && a < (int)C.size() && b < (int)C.size() && a != b) K.push_back({ a, b });
        L.assign((size_t)nb, glm::mat4(1.0f));
        ready = false; acc = 0.0f;
    }
    void clear() { C.clear(); nb = 0; L.clear(); K.clear(); ready = false; }
    float linkStiff = 0.8f;    // how much of a link's stretch is taken back each pass
    int  bones() const { return nb; }
    void reset() { ready = false; }

    // head: the head's skin matrix (rest metres → the world); spheres: world centre (xyz) and radius (w); dt seconds
    void step(const glm::mat4& head, const std::vector<glm::vec4>& spheres, float dt) {
        if (!nb) return;
        const float S = glm::length(glm::vec3(head[0]));               // world units a metre
        auto target = [&](const glm::vec3& r) { return glm::vec3(head * glm::vec4(r, 1.0f)); };
        // a jump: back to the hairstyle's shape
        if (ready && glm::length(target(C[0].rest[0]) - C[0].x[0]) > 1.5f * S) ready = false;
        if (!ready) {
            for (Chain& c : C) for (size_t j = 0; j < c.rest.size(); j++) c.x[j] = c.px[j] = target(c.rest[j]);
            ready = true; acc = 0.0f;
        }
        const glm::quat hq = glm::normalize(glm::quat_cast(glm::mat3(head) / std::max(S, 1e-6f)));
        const float h = 1.0f / 60.0f;
        acc = std::min(acc + std::max(dt, 0.0f), 0.25f);
        while (acc >= h) {
            acc -= h;
            const glm::vec3 g(0.0f, -gravity * S * h * h, 0.0f);
            for (Chain& c : C) {
                const size_t k = c.rest.size();
                c.x[0] = c.px[0] = target(c.rest[0]);
                for (size_t j = 1; j < k; j++) {
                    glm::vec3 v = (c.x[j] - c.px[j]) * damping;
                    c.px[j] = c.x[j];
                    c.x[j] += v + g;
                    float t = (float)j / (float)(k - 1);
                    c.x[j] += (target(c.rest[j]) - c.x[j]) * (stiffRoot + (stiffTip - stiffRoot) * t);
                }
            }
            for (int it = 0; it < 3; it++) {
                for (Chain& c : C) {
                    glm::quat turn = hq;                               // how the segment above has turned from rest
                    for (size_t j = 1; j < c.rest.size(); j++) {     // each segment its length, and not bent too far
                        float len = glm::length(c.rest[j] - c.rest[j - 1]) * S;
                        glm::vec3 d = c.x[j] - c.x[j - 1]; float l = glm::length(d);
                        if (l < 1e-6f) continue;
                        d /= l;
                        glm::vec3 r = glm::normalize(c.rest[j] - c.rest[j - 1]);
                        glm::vec3 want = turn * r;                     // where it would point, bent like the one above
                        float a = std::acos(std::clamp(glm::dot(d, want), -1.0f, 1.0f));
                        if (a > maxBend) d = hairTurn(want, d) == glm::quat(1, 0, 0, 0) ? want
                                           : glm::normalize(glm::slerp(glm::quat(1, 0, 0, 0), hairTurn(want, d), maxBend / a) * want);
                        c.x[j] = c.x[j - 1] + d * len;
                        turn = hairTurn(glm::normalize(turn * r), d) * turn;
                    }
                }
                for (auto [a, b] : K) {                              // neighbouring chains their distance apart
                    Chain &A = C[(size_t)a], &B = C[(size_t)b];
                    size_t k = std::min(A.rest.size(), B.rest.size());
                    for (size_t j = 1; j < k; j++) {
                        float d0 = glm::length(A.rest[j] - B.rest[j]) * S;
                        glm::vec3 d = B.x[j] - A.x[j]; float l = glm::length(d);
                        if (l < 1e-6f) continue;
                        glm::vec3 fix = d * ((l - d0) / l * 0.5f * linkStiff);
                        A.x[j] += fix; B.x[j] -= fix;
                    }
                }
                for (Chain& c : C)                                   // and out of the body (last: that wins)
                    for (size_t j = 1; j < c.rest.size(); j++)
                        for (const glm::vec4& s : spheres) {
                            glm::vec3 e = c.x[j] - glm::vec3(s);
                            float rr = s.w + margin * S, m = glm::length(e);
                            if (m >= rr) continue;
                            if (m < 1e-6f) { e = glm::vec3(0, 0, -1); m = 1.0f; }      // (dead centre: out the back)
                            c.x[j] = glm::vec3(s) + e / m * rr;
                        }
            }
        }
        // each segment's bone: turned from the head's turn so its rest direction points where it hangs now
        const glm::mat4 inv = glm::inverse(head);
        for (const Chain& c : C)
            for (size_t j = 0; j + 1 < c.rest.size(); j++) {
                glm::vec3 a = hq * (c.rest[j + 1] - c.rest[j]), b = c.x[j + 1] - c.x[j];
                glm::quat q = hq;
                if (glm::length(a) > 1e-6f && glm::length(b) > 1e-6f) q = hairTurn(glm::normalize(a), glm::normalize(b)) * hq;
                glm::mat4 M = glm::translate(glm::mat4(1.0f), c.x[j]) * glm::mat4_cast(q);
                M = glm::scale(M, glm::vec3(S));
                M = glm::translate(M, -c.rest[j]);
                L[(size_t)(c.first + (int)j)] = inv * M;
            }
    }
    // per bone: its matrix after the head's (skin = head skin × local)
    const std::vector<glm::mat4>& local() const { return L; }
    // a chain's points in the world (tests)
    const std::vector<glm::vec3>& points(int chain) const { return C[(size_t)chain].x; }
    int chains() const { return (int)C.size(); }

private:
    struct Chain { std::vector<glm::vec3> rest, x, px; int first = 0; };
    std::vector<Chain> C;
    std::vector<std::pair<int, int>> K;
    std::vector<glm::mat4> L;
    int  nb = 0;
    bool ready = false;
    float acc = 0.0f;
};
