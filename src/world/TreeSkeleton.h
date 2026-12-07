#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include "world/Decorations.h"

// ══════════════════════════════════════════════════════════
// TreeSkeleton — a tree kind's wood as smooth tubes, from its recipe
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-06: "Doesn't really look good is there a particular
// method or shader that may give a better result" / "New tube method
// then". The round trunks were first traced back out of the log voxels,
// which are already a jittery copy of the tree: knobs, pinches and flat
// facets. The recipes (world/Decorations.h) draw every trunk and branch
// as a tapered rod (decor::Limb), so the tubes are built from those:
//   chains   rods that run on end to start (a trunk of one rod a layer, a
//            branch of three kinked pieces) join into one line
//   smooth   each line cut every voxel, then eased (Laplacian, the ends
//            held) so the trunk's wander and a branch's kinks become curves
//   rings    every ~1.25 voxels along it, turned without twisting (parallel
//            transport), as many sides on the whole line (6 to 16 by its
//            thickest); a branch starts inside the trunk (no join to make)
//   caps     a line's free end gets a cone, unless it's buried in another rod
//            or in the ground
// Built once per tree kind (TerrainGenerator); a section draws each piece
// whose first ring is in it (render/TubeMesher.h), when the rod it comes from
// is whole in the world: a chopped rod's voxels show as cubes instead.
// Each piece knows its rod, so the mesher can tell. (Claude, 2026-12-06)
namespace trees {

// The bark (tools/gen_bark_textures.py makes data/textures/bark.png in this
// order; Eddie, 2026-12-06: "2 or 4 tone textures and set colors like with
// the leaves"): a grey pattern cut into 2 or 4 tones and tinted
inline const char* const BARK_STYLES[] = { "furrowed", "birch", "smooth", "plated", "charred" };
constexpr int BARK_STYLE_COUNT = 5;
constexpr float BARK_TILE = 8.0f;        // voxels the pattern spans, round the trunk and along it
inline int barkStyleOf(const std::string& name) {
    for (int i = 0; i < BARK_STYLE_COUNT; i++) if (name == BARK_STYLES[i]) return i;
    return -1;
}
struct Bark {
    int style = 0;                       // BARK_STYLES
    glm::vec3 color{ 0.4f, 0.3f, 0.2f }; // the tint
    int tones = 4;                       // 2 or 4
};

struct Ring {
    glm::vec3 c, t, n;      // centre, along the line, the ring's first vertex way (from the base, voxels)
    float r;
    float s = 0.0f;         // how far along the line (voxels): the bark's v
    int limb;               // the rod it lies on
};
struct Line {
    std::vector<Ring> rings;
    int K = 8;              // sides
    int around = 1;         // the bark's tiles round it (whole: it meets itself)
    bool capStart = false, capEnd = false;
};
struct Skeleton {
    std::vector<decor::Limb> limbs;      // (vox relative to the base)
    std::vector<Line> lines;
    glm::ivec3 lo{ 0 }, hi{ 0 };         // the wood's box, from the base (voxels, inclusive)
    Bark bark;
};

// A tree standing in the world
struct Place {
    std::shared_ptr<const Skeleton> sk;
    glm::ivec3 base{ 0 };                // the shape's base, world voxels
};
using Places = std::vector<Place>;

inline int sidesFor(float r) { return r < 0.6f ? 6 : r < 1.2f ? 8 : r < 2.5f ? 12 : 16; }

inline std::shared_ptr<const Skeleton> build(const decor::Shape& sh, const Bark& bark = Bark()) {
    if (sh.limbs.empty()) return nullptr;
    auto sk = std::make_shared<Skeleton>();
    sk->limbs = sh.limbs;
    sk->bark = bark;
    sk->lo = glm::ivec3(1 << 20); sk->hi = glm::ivec3(-(1 << 20));
    for (const decor::Limb& l : sk->limbs)
        for (const decor::Vox& v : l.vox) {
            const glm::ivec3 p(v.dx, v.dy, v.dz);
            sk->lo = glm::min(sk->lo, p); sk->hi = glm::max(sk->hi, p);
        }
    const size_t L = sk->limbs.size();
    auto A = [&](size_t i) { return glm::vec3(sk->limbs[i].a[0], sk->limbs[i].a[1], sk->limbs[i].a[2]); };
    auto B = [&](size_t i) { return glm::vec3(sk->limbs[i].b[0], sk->limbs[i].b[1], sk->limbs[i].b[2]); };
    // ── chains: a rod runs on into the one starting where it ends ──
    std::vector<int> next(L, -1), prev(L, -1);
    for (size_t i = 0; i < L; i++) {
        int found = -1, count = 0;
        for (size_t j = 0; j < L; j++)
            if (j != i && glm::length(A(j) - B(i)) < 1e-3f) { found = (int)j; count++; }
        if (count == 1 && prev[(size_t)found] < 0) { next[i] = found; prev[(size_t)found] = (int)i; }
    }
    // is a point inside some other rod (than those in 'skip')?
    auto buried = [&](glm::vec3 p, const std::vector<int>& chain) {
        for (size_t j = 0; j < L; j++) {
            if (std::find(chain.begin(), chain.end(), (int)j) != chain.end()) continue;
            const glm::vec3 a = A(j), b = B(j), ab = b - a;
            const float t = glm::clamp(glm::dot(p - a, ab) / std::max(1e-6f, glm::dot(ab, ab)), 0.0f, 1.0f);
            const float r = sk->limbs[j].r0 + (sk->limbs[j].r1 - sk->limbs[j].r0) * t;
            if (glm::length(p - (a + ab * t)) < r * 0.9f) return true;
        }
        return false;
    };
    for (size_t s0 = 0; s0 < L; s0++) {
        if (prev[s0] >= 0) continue;
        std::vector<int> chain;
        for (int i = (int)s0; i >= 0; i = next[(size_t)i]) chain.push_back(i);
        // ── cut every voxel or so ──
        struct P { glm::vec3 p; float r; int limb; };
        std::vector<P> pts;
        for (size_t k = 0; k < chain.size(); k++) {
            const decor::Limb& l = sk->limbs[(size_t)chain[k]];
            const glm::vec3 a = A((size_t)chain[k]), b = B((size_t)chain[k]);
            const int n = std::max(1, (int)std::ceil(glm::length(b - a)));
            for (int q = k == 0 ? 0 : 1; q <= n; q++) {
                const float t = (float)q / (float)n;
                pts.push_back({ a + (b - a) * t, l.r0 + (l.r1 - l.r0) * t, chain[k] });
            }
        }
        if (pts.size() < 2) continue;
        // ── eased: the wander and the kinks become curves (ends held) ──
        for (int pass = 0; pass < 6; pass++) {
            std::vector<P> np = pts;
            for (size_t i = 1; i + 1 < pts.size(); i++) {
                np[i].p = pts[i].p * 0.5f + (pts[i - 1].p + pts[i + 1].p) * 0.25f;
                np[i].r = pts[i].r * 0.5f + (pts[i - 1].r + pts[i + 1].r) * 0.25f;
            }
            pts.swap(np);
        }
        // ── rings every ~1.25 voxels along it ──
        std::vector<float> acc(pts.size(), 0.0f);
        for (size_t i = 1; i < pts.size(); i++) acc[i] = acc[i - 1] + glm::length(pts[i].p - pts[i - 1].p);
        const float total = acc.back();
        if (total < 1e-3f) continue;
        const int m = std::max(1, (int)std::round(total / 1.25f));
        Line line;
        size_t seg = 0;
        float maxR = 0.0f;
        for (int k = 0; k <= m; k++) {
            const float s = total * (float)k / (float)m;
            while (seg + 2 < pts.size() && acc[seg + 1] < s) seg++;
            const float u = glm::clamp((s - acc[seg]) / std::max(1e-6f, acc[seg + 1] - acc[seg]), 0.0f, 1.0f);
            Ring R;
            R.c = glm::mix(pts[seg].p, pts[seg + 1].p, u);
            R.r = std::max(0.4f, pts[seg].r + (pts[seg + 1].r - pts[seg].r) * u);
            R.limb = u < 0.5f ? pts[seg].limb : pts[seg + 1].limb;
            R.s = s;
            line.rings.push_back(R);
            maxR = std::max(maxR, R.r);
        }
        float sumR = 0.0f;
        for (const Ring& R : line.rings) sumR += R.r;
        line.around = std::max(1, (int)std::round(6.2831853f * sumR / (float)line.rings.size() / BARK_TILE));
        // the way along, and the rings turned without twisting
        const size_t n = line.rings.size();
        for (size_t i = 0; i < n; i++) {
            const glm::vec3 d = line.rings[std::min(n - 1, i + 1)].c - line.rings[i == 0 ? 0 : i - 1].c;
            line.rings[i].t = glm::length(d) > 1e-6f ? glm::normalize(d) : glm::vec3(0, 1, 0);
        }
        {
            const glm::vec3 t0 = line.rings[0].t;
            glm::vec3 n0 = glm::cross(std::fabs(t0.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), t0);
            line.rings[0].n = glm::normalize(n0);
            for (size_t i = 1; i < n; i++) {
                glm::vec3 v = line.rings[i - 1].n - line.rings[i].t * glm::dot(line.rings[i - 1].n, line.rings[i].t);
                if (glm::length(v) < 1e-4f) v = glm::cross(line.rings[i].t, glm::vec3(1, 0, 0));
                line.rings[i].n = glm::normalize(v);
            }
        }
        line.K = sidesFor(maxR);
        // (an end under the base is in the ground: no cap)
        line.capStart = !buried(line.rings.front().c, chain) && line.rings.front().c.y > 0.0f;
        line.capEnd = !buried(line.rings.back().c, chain) && line.rings.back().c.y > 0.0f;
        sk->lines.push_back(std::move(line));
    }
    return sk;
}

} // namespace trees
