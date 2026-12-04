#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <utility>
#include <vector>

// ══════════════════════════════════════════════════════════
// StreamOrder — which chunk columns to load and mesh next
// ══════════════════════════════════════════════════════════
// WorldStreamer's choice of work, GL-free (atv_test drives it at the
// ATV's top speed). Eddie, 2026-12-04: "it is easy to get to an unloaded
// chunk and be stalled or going over unrendered terrain on the ATV".
// Measured (2026-12-04): a column costs 7-45 ms to generate but 100-300
// ms to mesh, and the ATV crosses a chunk in under a second; nearest-
// first in every direction spent the workers on what's behind you.
// Two rules fix it:
//   1. Voxel data reaches DATA_RINGS rings past the meshes, and a load
//      sorts ahead of the meshes two rings in: loading is cheap, and
//      you stall only where the data isn't (physics reads it), never
//      where only the mesh isn't
//   2. Moving, a column is ranked by where you'll be: its distance from
//      your path over the next LOOKAHEAD seconds, plus AHEAD of how far
//      along that path it is. Standing still it's the plain ring
//      distance, as before
// (Claude, 2026-12-04)
namespace stream {

constexpr int   DATA_RINGS = 2;        // rings of voxel data past the meshed ones
constexpr float LOOKAHEAD  = 2.5f;     // seconds of travel the path reaches
constexpr float AHEAD      = 0.5f;     // a chunk along the path counts this much of how far it is
constexpr float CHUNK      = 128.0f;   // voxels a chunk (VOXEL_DIM; kept here so this stays GL- and world-free)

// Where the player is going: world voxels, and voxels a second
struct Motion { glm::vec2 pos{ 0.0f }; glm::vec2 vel{ 0.0f }; };

inline int ringDistance(int cx, int cz, int pcx, int pcz) { return std::max(std::abs(cx - pcx), std::abs(cz - pcz)); }

// How far off a column is for the work's order (chunks; the ring distance standing still)
inline float distance(int cx, int cz, int pcx, int pcz, const Motion& m, int reach) {
    const glm::vec2 p((float)pcx + 0.5f, (float)pcz + 0.5f), c((float)cx + 0.5f, (float)cz + 0.5f);
    glm::vec2 path = m.vel * (LOOKAHEAD / CHUNK);
    float L = glm::length(path);
    if (L < 0.25f) return (float)ringDistance(cx, cz, pcx, pcz);
    L = std::min(L, (float)reach);
    const glm::vec2 dir = path / glm::length(path);
    const float s = std::clamp(glm::dot(c - p, dir), 0.0f, L);
    const glm::vec2 off = c - (p + dir * s);
    // (rounded down to the ring the lateral offset is in, so the path's own column reads 0)
    const float lateral = std::max(std::floor(std::fabs(off.x) + 0.5f), std::floor(std::fabs(off.y) + 0.5f));
    return lateral + s * AHEAD;
}

enum class Kind { Load, Mesh };
struct Want { float priority; Kind kind; int cx, cz; };

// The world, as the order needs to see it
struct View {
    std::function<bool(int, int)> inWorld, loaded, busy, wantsMesh, neighboursLoaded, skipLoad;
};

// The work wanted round the player (the first area, with its motion) and any
// other centres (a portal's far side: ranked two rings further), best first
inline std::vector<Want> rank(const std::vector<std::pair<glm::ivec2, int>>& areas, const Motion& m, const View& v) {
    std::vector<Want> out;
    std::set<std::pair<int, int>> seen;
    for (size_t ai = 0; ai < areas.size(); ai++) {
        const glm::ivec2 ac = areas[ai].first;
        const int meshR = areas[ai].second, loadR = meshR + 1 + (ai ? 0 : DATA_RINGS);
        for (int cx = ac.x - loadR; cx <= ac.x + loadR; cx++)
            for (int cz = ac.y - loadR; cz <= ac.y + loadR; cz++) {
                if (!v.inWorld(cx, cz) || !seen.insert({ cx, cz }).second) continue;
                const int ring = ringDistance(cx, cz, ac.x, ac.y);
                const float d = ai ? (float)ring + 2.0f : distance(cx, cz, ac.x, ac.y, m, loadR);
                if (!v.loaded(cx, cz)) {
                    if ((v.skipLoad && v.skipLoad(cx, cz)) || v.busy(cx, cz)) continue;
                    out.push_back({ (d - 1.0f) * 2.0f, Kind::Load, cx, cz });   // (data two rings in sorts before a mesh)
                    continue;
                }
                // a column at ring d can be meshed once its neighbours are loaded
                if (ring <= meshR && v.wantsMesh(cx, cz) && !v.busy(cx, cz) && v.neighboursLoaded(cx, cz))
                    out.push_back({ (d + 1.0f) * 2.0f + 1.0f, Kind::Mesh, cx, cz });
            }
    }
    std::stable_sort(out.begin(), out.end(), [](const Want& a, const Want& b) { return a.priority < b.priority; });
    return out;
}

} // namespace stream
