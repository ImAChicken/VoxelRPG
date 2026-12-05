#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "render/SmoothMesher.h"

// ══════════════════════════════════════════════════════════
// Round trunks (Settings > Trunks: Round)
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-02: "render the trunk different as well"; 2026-12-04:
// "we discussed creating tube structures to render the tree trunks in a
// less blocky way" / "Lets do it" (ROADMAP, the trees' look: a skeleton,
// not surface nets).
//
// The log voxels stay voxels (chopping, collision, light); only their
// drawing changes. A section's logs, with a halo round it, are traced into
// a skeleton:
//   nodes   a trunk's logs (a log over or under them) in each layer's
//           4-connected clusters: a compact one (1 x 1 up to 8 x 8) one node at
//           its middle, as thick as its area; a branch (lying flat, or a
//           straggly cluster) a node per voxel
//   edges   between nodes whose voxels touch: up a layer (26 round) or across
//           in the same layer (8 round)
//   smooth  a node with two neighbours moved halfway toward their middle,
//           twice: the stair steps of a leaning trunk or a diagonal branch
//           become a slope
//   tubes   each edge a tapered tube (6 to 16 sides by thickness), its ends'
//           rings turned along the chain where it runs on (so the pieces meet
//           without a seam); a branch's tip closed with a little cone, the
//           trunk's foot sunk into the ground (the smooth ground runs under
//           it: a round log counts as open there)
// Each section draws the edges whose lower node is its own, so a tree
// across sections is drawn once. Into the section's smooth mesh (render/
// SmoothMesher.h), the bark one of its material slots: lit, shaded and
// shadowed as the ground is. Only a tree's logs go round (a group of logs
// with a leaf block against it: ChunkMesher::traceLogs); something built of
// logs stays cubes. Settings > Trunks: Cubes is the old look. (Claude, 2026-12-04)
namespace tubes {

constexpr int HALO = 6;          // voxels of the neighbours traced round a section

struct Stats { int nodes = 0, edges = 0, tris = 0; };

// at(x, y, z): the block at a section-local voxel (-HALO .. D + HALO - 1);
// isTube(id): a round log; slotOf(id): its material slot in 'out' (-1: none
// free: it isn't drawn); logs: every round log voxel in reach (local coords)
// with its block
struct Log { glm::ivec3 p; uint16_t id; };

inline Stats build(int D, const std::vector<Log>& logs, const std::function<int(uint16_t)>& slotOf, SmoothMesh& out) {
    Stats st;
    if (logs.empty()) return st;
    auto key = [](int x, int y, int z) -> int64_t { return ((int64_t)(y + 64) << 40) | ((int64_t)(x + 64) << 20) | (int64_t)(z + 64); };
    std::unordered_map<int64_t, int> at;
    at.reserve(logs.size() * 2);
    for (size_t i = 0; i < logs.size(); i++) at[key(logs[i].p.x, logs[i].p.y, logs[i].p.z)] = (int)i;
    auto find = [&](int x, int y, int z) { auto it = at.find(key(x, y, z)); return it == at.end() ? -1 : it->second; };

    // ── nodes: each layer's clusters ──
    struct Node { glm::vec3 p{ 0 }; float r = 0.42f; glm::ivec3 anchor{ 0 }; uint16_t id = 0; std::vector<int> nb; bool base = false; };
    std::vector<Node> nodes;
    std::vector<int> nodeOf(logs.size(), -1);
    std::vector<int> seen(logs.size(), 0);
    // a layer's 4-connected logs (only those whose 'upright' matches, when asked)
    auto cluster = [&](size_t i, const std::vector<uint8_t>* upright, std::vector<int>& seenBy, int mark) {
        std::vector<int> cl{ (int)i };
        seenBy[i] = mark;
        for (size_t q = 0; q < cl.size(); q++) {
            const glm::ivec3 p = logs[(size_t)cl[q]].p;
            const int nx[4][2] = { {1,0},{-1,0},{0,1},{0,-1} };
            for (const auto& o : nx) {
                const int j = find(p.x + o[0], p.y, p.z + o[1]);
                if (j < 0 || seenBy[(size_t)j] == mark) continue;
                if (upright && (*upright)[(size_t)j] != (*upright)[i]) continue;
                seenBy[(size_t)j] = mark; cl.push_back(j);
            }
        }
        return cl;
    };
    // one node in the middle of a compact cluster (a trunk's cross-section),
    // as thick as its area; false: not compact
    auto oneNode = [&](const std::vector<int>& cl) {
        glm::ivec3 lo(1 << 20), hi(-(1 << 20));
        glm::vec3 sum(0.0f);
        for (int j : cl) { lo = glm::min(lo, logs[(size_t)j].p); hi = glm::max(hi, logs[(size_t)j].p); sum += glm::vec3(logs[(size_t)j].p); }
        const int w = hi.x - lo.x + 1, d = hi.z - lo.z + 1, n = (int)cl.size();
        if (w > 8 || d > 8 || n * 2 < w * d) return false;     // (a big tree's trunk is 5 or 6 across: a node a voxel there drew a lattice of thin tubes)
        Node nd;
        nd.p = sum / (float)n + glm::vec3(0.5f);
        nd.r = std::max(0.42f, std::sqrt((float)n / 3.14159f) * 1.08f);
        nd.anchor = glm::ivec3(glm::floor(nd.p));
        nd.id = logs[(size_t)cl[0]].id;
        for (int j : cl) nodeOf[(size_t)j] = (int)nodes.size();
        nodes.push_back(nd);
        return true;
    };
    auto nodeEach = [&](const std::vector<int>& cl) {
        for (int j : cl) {
            Node nd;
            nd.p = glm::vec3(logs[(size_t)j].p) + glm::vec3(0.5f);
            nd.anchor = logs[(size_t)j].p;
            nd.id = logs[(size_t)j].id;
            nodeOf[(size_t)j] = (int)nodes.size();
            nodes.push_back(nd);
        }
    };
    // A trunk's voxels go on up or down: a log over or under them, straight or
    // one over (a leaning trunk's layer has most of its voxels one over from
    // the next). The trunk's in a layer, 4-connected and compact, are one node;
    // the rest (a branch lying flat, a knob on the bark) a node a voxel
    std::vector<uint8_t> upright(logs.size(), 0);
    for (size_t i = 0; i < logs.size(); i++) {
        const glm::ivec3 p = logs[i].p;
        for (int dy = -1; dy <= 1 && !upright[i]; dy += 2)
            for (int dx = -1; dx <= 1 && !upright[i]; dx++)
                for (int dz = -1; dz <= 1 && !upright[i]; dz++) upright[i] = find(p.x + dx, p.y + dy, p.z + dz) >= 0;
    }
    for (size_t i = 0; i < logs.size(); i++) {
        if (seen[i]) continue;
        const std::vector<int> cl = cluster(i, &upright, seen, 1);
        if (upright[i] && oneNode(cl)) continue;
        nodeEach(cl);
    }
    // ── edges: voxels touching, up a layer or across ──
    std::unordered_set<int64_t> edgeSet;
    std::vector<std::pair<int, int>> edges;
    for (size_t i = 0; i < logs.size(); i++) {
        const glm::ivec3 p = logs[i].p;
        const int a = nodeOf[i];
        for (int dy = 0; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
                for (int dz = -1; dz <= 1; dz++) {
                    if (dy == 0 && dx == 0 && dz == 0) continue;
                    const int j = find(p.x + dx, p.y + dy, p.z + dz);
                    if (j < 0) continue;
                    const int b = nodeOf[(size_t)j];
                    if (a == b) continue;
                    const int lo = std::min(a, b), hi = std::max(a, b);
                    if (edgeSet.insert(((int64_t)lo << 32) | (uint32_t)hi).second) {
                        edges.push_back({ lo, hi });
                        nodes[(size_t)lo].nb.push_back(hi);
                        nodes[(size_t)hi].nb.push_back(lo);
                    }
                }
    }
    // Three nodes all touching (a step in a branch: along, then up; the
    // corner's two voxels touch too): the longest of the three joins goes, the
    // other two carry it. Else each such corner is three tubes over each other
    {
        auto len = [&](int a, int b) { return glm::length(nodes[(size_t)a].p - nodes[(size_t)b].p); };
        auto joined = [&](int a, int b) { const int lo = std::min(a, b), hi = std::max(a, b); return edgeSet.count(((int64_t)lo << 32) | (uint32_t)hi) > 0; };
        std::vector<std::pair<int, int>> kept;
        for (const auto& [a, c] : edges) {
            const float L = len(a, c) - 1e-3f;
            bool drop = false;
            for (int b : nodes[(size_t)a].nb) if (b != c && joined(b, c) && len(a, b) < L && len(b, c) < L) { drop = true; break; }
            if (!drop) kept.push_back({ a, c });
        }
        edges.swap(kept);
        for (Node& n : nodes) n.nb.clear();
        for (const auto& [a, c] : edges) { nodes[(size_t)a].nb.push_back(c); nodes[(size_t)c].nb.push_back(a); }
    }
    // the feet: nothing under them (the ground)
    for (Node& n : nodes) {
        bool below = false;
        for (int k : n.nb) below = below || nodes[(size_t)k].p.y < n.p.y - 0.5f;
        n.base = !below && find(n.anchor.x, n.anchor.y - 1, n.anchor.z) < 0;
    }
    // ── smoothing: the stair steps out ──
    for (int pass = 0; pass < 2; pass++) {
        std::vector<glm::vec3> np(nodes.size());
        for (size_t i = 0; i < nodes.size(); i++) {
            const Node& n = nodes[i];
            np[i] = n.nb.size() == 2 ? n.p * 0.5f + (nodes[(size_t)n.nb[0]].p + nodes[(size_t)n.nb[1]].p) * 0.25f : n.p;
        }
        for (size_t i = 0; i < nodes.size(); i++) nodes[i].p = np[i];
        // (and the thickness: a layer a little wider than the next is a bulge, not a ring)
        std::vector<float> nr(nodes.size());
        for (size_t i = 0; i < nodes.size(); i++) {
            const Node& n = nodes[i];
            nr[i] = n.nb.size() == 2 ? n.r * 0.5f + (nodes[(size_t)n.nb[0]].r + nodes[(size_t)n.nb[1]].r) * 0.25f : n.r;
        }
        for (size_t i = 0; i < nodes.size(); i++) nodes[i].r = nr[i];
    }
    st.nodes = (int)nodes.size(); st.edges = (int)edges.size();

    // ── the tubes ──
    auto inside = [&](const Node& n) { return n.anchor.x >= 0 && n.anchor.y >= 0 && n.anchor.z >= 0 && n.anchor.x < D && n.anchor.y < D && n.anchor.z < D; };
    auto vert = [&](glm::vec3 p, glm::vec3 nrm, int slot) {
        SmoothVertex v;
        const glm::vec3 q = glm::clamp((p + smooth::POS_BIAS) * smooth::POS_SCALE, glm::vec3(0.0f), glm::vec3(65535.0f));
        v.x = (uint16_t)std::lround(q.x); v.y = (uint16_t)std::lround(q.y); v.z = (uint16_t)std::lround(q.z);
        nrm = glm::length(nrm) > 1e-5f ? glm::normalize(nrm) : glm::vec3(0, 1, 0);
        v.nx = (int8_t)std::lround(nrm.x * 127.0f); v.ny = (int8_t)std::lround(nrm.y * 127.0f); v.nz = (int8_t)std::lround(nrm.z * 127.0f);
        v.ao = 225;
        for (auto& w : v.w) w = 0;
        v.w[slot] = 255;
        out.verts.push_back(v);
        return (uint32_t)out.verts.size() - 1;
    };
    // a ring's first vertex points along 'ref' (laid flat on the ring): ref
    // carried from node to node along each tree (twistFree), so a tube's two
    // rings line up and the next piece's rings start where this one's end
    // (a ref picked fresh a ring had them jump a quarter turn where a trunk's
    // lean crossed the pick's threshold: twisted pieces, crossed shading)
    auto basis = [](glm::vec3 d, glm::vec3 ref, glm::vec3& u, glm::vec3& v) {
        u = ref - d * glm::dot(ref, d);
        if (glm::length(u) < 1e-3f) { u = glm::cross(std::fabs(d.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), d); }
        u = glm::normalize(u); v = glm::cross(d, u);
    };
    // the way a node's ring faces for an edge leaving it toward 'other'
    auto ringDir = [&](int ni, int other) {
        const Node& n = nodes[(size_t)ni];
        glm::vec3 e = nodes[(size_t)other].p - n.p;
        e = glm::length(e) > 1e-5f ? glm::normalize(e) : glm::vec3(0, 1, 0);
        if (n.nb.size() == 2) {
            glm::vec3 c = nodes[(size_t)n.nb[1]].p - nodes[(size_t)n.nb[0]].p;
            if (glm::length(c) > 1e-5f) { c = glm::normalize(c); return glm::dot(c, e) < 0.0f ? -c : c; }
        }
        return e;
    };
    auto ring = [&](glm::vec3 c, glm::vec3 d, glm::vec3 ref, float r, int K, int slot) {
        glm::vec3 u, v; basis(d, ref, u, v);
        const uint32_t first = (uint32_t)out.verts.size();
        for (int k = 0; k < K; k++) {
            const float a = (float)k / (float)K * 6.2831853f;
            const glm::vec3 radial = u * std::cos(a) + v * std::sin(a);
            vert(c + radial * r, radial, slot);
        }
        return first;
    };
    auto tipRadius = [&](const Node& n) { return n.nb.size() == 1 && !n.base ? n.r * 0.7f : n.r; };
    auto sides = [](float r) { return r < 0.6f ? 6 : r < 1.2f ? 8 : r < 2.5f ? 12 : 16; };
    // twistFree: each node's ref, carried out from a foot (or any node) over the
    // tree, the least turn a step; and each tree's sides (its thickest part's,
    // so every ring of a tree has as many and the pieces meet vertex to vertex)
    std::vector<glm::vec3> ref(nodes.size(), glm::vec3(0.0f));
    std::vector<int> treeK(nodes.size(), 6);
    {
        std::vector<int> tree(nodes.size(), -1), order;
        auto nodeDir = [&](int i) {
            const Node& n = nodes[(size_t)i];
            if (n.nb.empty()) return glm::vec3(0, 1, 0);
            return ringDir(i, n.nb[0]);
        };
        std::vector<int> starts;
        for (size_t i = 0; i < nodes.size(); i++) if (nodes[i].base) starts.push_back((int)i);
        for (size_t i = 0; i < nodes.size(); i++) starts.push_back((int)i);
        int trees = 0;
        std::vector<float> treeR;
        for (int st0 : starts) {
            if (tree[(size_t)st0] >= 0) continue;
            const int t = trees++;
            treeR.push_back(0.0f);
            glm::vec3 d = nodeDir(st0), u, v;
            basis(d, glm::vec3(1, 0, 0), u, v);
            ref[(size_t)st0] = u;
            tree[(size_t)st0] = t;
            std::vector<int> q{ st0 };
            for (size_t qi = 0; qi < q.size(); qi++) {
                const int n = q[qi];
                treeR[(size_t)t] = std::max(treeR[(size_t)t], tipRadius(nodes[(size_t)n]));
                for (int m : nodes[(size_t)n].nb) {
                    if (tree[(size_t)m] >= 0) continue;
                    tree[(size_t)m] = t;
                    const glm::vec3 dm = ringDir(m, n);
                    glm::vec3 um, vm; basis(dm, ref[(size_t)n], um, vm);
                    ref[(size_t)m] = um;
                    q.push_back(m);
                }
            }
        }
        for (size_t i = 0; i < nodes.size(); i++) treeK[i] = sides(treeR[(size_t)tree[i]]);
    }
    for (const auto& [ai, bi] : edges) {
        // the edge belongs to the section of its lower (then first) node
        const Node &A0 = nodes[(size_t)ai], &B0 = nodes[(size_t)bi];
        const bool aFirst = A0.anchor.y < B0.anchor.y || (A0.anchor.y == B0.anchor.y && (A0.anchor.x < B0.anchor.x || (A0.anchor.x == B0.anchor.x && A0.anchor.z <= B0.anchor.z)));
        const int a = aFirst ? ai : bi, b = aFirst ? bi : ai;
        const Node &A = nodes[(size_t)a], &B = nodes[(size_t)b];
        if (!inside(A)) continue;
        const int slot = slotOf(A.id);
        if (slot < 0) continue;
        const float ra = tipRadius(A), rb = tipRadius(B);
        const int K = treeK[(size_t)a];
        glm::vec3 pa = A.p, pb = B.p;
        const glm::vec3 da = ringDir(a, b), db = -ringDir(b, a);
        if (A.base && A.p.y < B.p.y) pa -= glm::vec3(0.0f, 0.8f, 0.0f);       // (a foot sunk into the ground)
        // (both rings from its first node's ref: two nodes' refs carried round
        // the tree by different ways can disagree, and the piece would twist)
        const glm::vec3 er = glm::dot(ref[(size_t)a], ref[(size_t)a]) > 0.5f ? ref[(size_t)a] : ref[(size_t)b];
        const uint32_t r0 = ring(pa, da, er, ra, K, slot), r1 = ring(pb, db, er, rb, K, slot);
        for (int k = 0; k < K; k++) {
            const uint32_t k1 = (uint32_t)((k + 1) % K);
            out.idx.insert(out.idx.end(), { r0 + (uint32_t)k, r1 + (uint32_t)k, r1 + k1, r0 + (uint32_t)k, r1 + k1, r0 + k1 });
        }
        st.tris += 2 * K;
        // a tip: a little cone past the last ring
        for (int end = 0; end < 2; end++) {
            const Node& n = end ? B : A;
            if (n.nb.size() != 1 || n.base) continue;
            const glm::vec3 outDir = end ? db : -da;
            const uint32_t rr = end ? r1 : r0;
            const uint32_t tip = vert((end ? pb : pa) + outDir * n.r * 0.6f, outDir, slot);
            for (int k = 0; k < K; k++) {
                const uint32_t k1 = (uint32_t)((k + 1) % K);
                if (end) out.idx.insert(out.idx.end(), { rr + (uint32_t)k, tip, rr + k1 });
                else     out.idx.insert(out.idx.end(), { rr + (uint32_t)k, rr + k1, tip });
            }
            st.tris += K;
        }
    }
    // a log on its own (no other log touching): a short tube along its own way
    for (size_t i = 0; i < nodes.size(); i++) {
        const Node& n = nodes[i];
        if (!n.nb.empty() || !inside(n)) continue;
        const int slot = slotOf(n.id);
        if (slot < 0) continue;
        const glm::vec3 ax(0, 1, 0);
        const uint32_t r0 = ring(n.p - ax * 0.5f, ax, glm::vec3(1, 0, 0), n.r, 8, slot), r1 = ring(n.p + ax * 0.5f, ax, glm::vec3(1, 0, 0), n.r, 8, slot);
        for (int k = 0; k < 8; k++) {
            const uint32_t k1 = (uint32_t)((k + 1) % 8);
            out.idx.insert(out.idx.end(), { r0 + (uint32_t)k, r1 + (uint32_t)k, r1 + k1, r0 + (uint32_t)k, r1 + k1, r0 + k1 });
        }
        const uint32_t top = vert(n.p + ax * 0.5f, ax, slot), bot = vert(n.p - ax * 0.5f, -ax, slot);
        for (int k = 0; k < 8; k++) {
            const uint32_t k1 = (uint32_t)((k + 1) % 8);
            out.idx.insert(out.idx.end(), { r1 + (uint32_t)k, top, r1 + k1, r0 + (uint32_t)k, r0 + k1, bot });
        }
        st.tris += 32;
    }
    return st;
}

} // namespace tubes
