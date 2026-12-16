// Headless checks for hair that swings (character/HairSim.h) and the bases' hair bones
// (data/avatars/<id>/hair_bones.bin, tools/avatars/hair_bones.py).
//
// Run from the repo root (it reads data/avatars).
#include "character/HairSim.h"
#include "character/Avatar.h"
#include <cstdio>
#include <string>

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failures++;
}

// a head at p (S world units a metre, no turn)
static glm::mat4 headAt(glm::vec3 p, float S) { return glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(S)); }

int main() {
    const float S = 39.37f;   // (inches: the world's)
    // a strand hanging 0.3 m straight down from the back of a head at the origin
    std::vector<std::vector<glm::vec3>> chain = { { { 0, 0, -0.1f }, { 0, -0.1f, -0.1f }, { 0, -0.2f, -0.1f }, { 0, -0.3f, -0.1f } } };
    HairSim h; h.setup(chain);
    check(h.bones() == 3, "a chain of 4 points has 3 bones");

    std::printf("still head\n");
    for (int i = 0; i < 120; i++) h.step(headAt(glm::vec3(0.0f), S), {}, 1.0f / 60.0f);
    glm::vec3 tip = h.points(0)[3];
    check(glm::length(tip - glm::vec3(0, -0.3f, -0.1f) * S) < 0.02f * S, "the strand stays in its shape (tip within 2 cm)");
    bool ident = true;
    for (const glm::mat4& L : h.local()) for (int c = 0; c < 4; c++) if (glm::length(L[c] - glm::mat4(1.0f)[c]) > 0.02f) ident = false;
    check(ident, "at rest its bones are the head's (local ≈ identity)");

    std::printf("the head moves sideways, then stops\n");
    float lag = 0.0f; glm::vec3 head(0.0f);
    for (int i = 0; i < 20; i++) {                 // 1 m/s along +x for a third of a second
        head.x += S / 60.0f; h.step(headAt(head, S), {}, 1.0f / 60.0f);
        lag = std::max(lag, head.x - h.points(0)[3].x);
    }
    check(lag > 0.01f * S, "the tip lags behind the head (" + std::to_string(lag / S * 100.0f) + " cm)");
    for (int i = 0; i < 240; i++) h.step(headAt(head, S), {}, 1.0f / 60.0f);
    tip = h.points(0)[3];
    check(std::abs(tip.x - head.x) < 0.02f * S, "and settles back under it after 4 s");
    float len = glm::length(h.points(0)[1] - h.points(0)[0]);
    check(std::abs(len - 0.1f * S) < 0.002f * S, "its segments keep their length");

    std::printf("a sphere in the way\n");
    HairSim g; g.setup(chain);
    std::vector<glm::vec4> sph = { glm::vec4(0.0f, -0.2f * S, -0.08f * S, 0.06f * S) };   // round the strand's middle (a little in front)
    for (int i = 0; i < 180; i++) g.step(headAt(glm::vec3(0.0f), S), sph, 1.0f / 60.0f);
    bool outside = true;
    for (int j = 1; j < 4; j++) if (glm::length(g.points(0)[(size_t)j] - glm::vec3(sph[0])) < sph[0].w - 0.001f * S) outside = false;
    check(outside, "its points stay outside the sphere");

    std::printf("two linked strands\n");
    {   // side by side 6 cm apart; one longer so they swing differently: the link keeps them near their spacing
        std::vector<std::vector<glm::vec3>> two = { { { -0.03f, 0, -0.1f }, { -0.03f, -0.1f, -0.1f }, { -0.03f, -0.2f, -0.1f } },
                                                    { { 0.03f, 0, -0.1f }, { 0.03f, -0.15f, -0.1f }, { 0.03f, -0.3f, -0.1f } } };
        HairSim a, b; a.setup(two); b.setup(two, { { 0, 1 } });
        float worstA = 0, worstB = 0; glm::vec3 hp(0.0f);
        for (int i = 0; i < 90; i++) {
            hp.x += (i < 30 ? 1.5f : 0.0f) * S / 60.0f; hp.z += (i < 30 ? 1.0f : 0.0f) * S / 60.0f;
            a.step(headAt(hp, S), {}, 1.0f / 60.0f); b.step(headAt(hp, S), {}, 1.0f / 60.0f);
            worstA = std::max(worstA, std::abs(glm::length(a.points(1)[1] - a.points(0)[1]) - 0.06f * S));
            worstB = std::max(worstB, std::abs(glm::length(b.points(1)[1] - b.points(0)[1]) - 0.06f * S));
        }
        check(worstB < worstA, "linked, they keep closer to their spacing (" + std::to_string(worstB / S * 100) + " cm off, unlinked " + std::to_string(worstA / S * 100) + " cm)");
    }

    std::printf("a jump\n");
    h.step(headAt(glm::vec3(500.0f, 0, 0), S), {}, 1.0f / 60.0f);
    check(glm::length(h.points(0)[3] - (glm::vec3(500.0f, 0, 0) + glm::vec3(0, -0.3f, -0.1f) * S)) < 0.01f * S, "a teleport puts it back in shape at once");

    std::printf("the bases' hair bones\n");
    int n = gAvatars.load("data/avatars");
    check(n >= 4, "the avatar bases load (" + std::to_string(n) + ")");
    for (const AvatarBase& B : gAvatars.bases) {
        int hairs = 0, rigged = 0, linked = 0; bool sane = true;
        for (const AvatarMesh& m : B.meshes) {
            if (m.kind != AvatarPart::Hair) continue;
            hairs++;
            auto it = B.hairRigs.find(m.name);
            if (it == B.hairRigs.end()) continue;
            rigged++; if (!it->second.links.empty()) linked++;
            int bones = 0; for (auto& c : it->second.chains) bones += (int)c.size() - 1;
            if (bones > AV_HAIR_BONES) sane = false;
            for (const auto& p : it->second.pts) {
                int sum = p[4] + p[5] + p[6] + p[7];
                if (sum != 255) sane = false;
                for (int j = 0; j < 4; j++) if (p[(size_t)j + 4] && p[(size_t)j] > bones) sane = false;
            }
        }
        check(rigged == hairs && hairs > 0, B.id + ": every hairstyle has its bones (" + std::to_string(rigged) + "/" + std::to_string(hairs) + ")");
        check(sane, B.id + ": weights add up and point at its own bones");
        check(linked > hairs / 2, B.id + ": most hairstyles have linked chains (" + std::to_string(linked) + ")");
        check(B.hairSpheres.size() >= 4, B.id + ": the spheres the hair stays out of (" + std::to_string(B.hairSpheres.size()) + ")");
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
