#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "render/SmoothMesher.h"
#include "world/TreeSkeleton.h"

// ══════════════════════════════════════════════════════════
// Round trunks (Settings > Trunks: Round): drawing a tree's tubes
// ══════════════════════════════════════════════════════════
// The tubes come from the tree's recipe (world/TreeSkeleton.h), not from its
// voxels. ChunkMesher::treeTrunks works out which of a tree's rods are whole
// in the world; this draws the pieces of the whole ones that start in the
// section, into its smooth mesh: each vertex carries the bark's tile
// (SmoothVertex::pad2, for Ground look: Textured) and, in the weights the
// ground uses for its slots, its place round and along the trunk, the tint
// and the pattern (shaders/smooth.frag `paintedBark`), wound counter-clockwise seen from
// outside (the smooth pass culls back faces). A piece's rings come from the
// skeleton alone, so two sections draw the same ring where their pieces
// meet: no seams. Where a rod next to a whole one is gone (chopped), the
// whole one's end is closed with a flat cap. (Claude, 2026-12-06)
namespace tubes {

struct Stats { int pieces = 0, tris = 0; };

// sk: the tree; off: its base in section-local voxels; whole[i]: rod i is
// whole in the world; bark(limb id): its tile code (tile x | (y + 1) << 8)
template <class BarkF>
inline Stats draw(const trees::Skeleton& sk, glm::vec3 off, int D, const std::vector<uint8_t>& whole, BarkF bark, SmoothMesh& out) {
    Stats st;
    // the bark on each vertex, in the weights the ground uses for its slots
    // (a tube has none): w0-1 its place round the trunk (tiles x 4096), w2-3
    // along it (tiles x 256), w4-6 the tint, w7 the pattern (bit 7: 2 tones)
    const trees::Bark& bk = sk.bark;
    const uint8_t tint[3] = { (uint8_t)std::lround(glm::clamp(bk.color.r, 0.0f, 1.0f) * 255.0f),
                              (uint8_t)std::lround(glm::clamp(bk.color.g, 0.0f, 1.0f) * 255.0f),
                              (uint8_t)std::lround(glm::clamp(bk.color.b, 0.0f, 1.0f) * 255.0f) };
    const uint8_t style = (uint8_t)((bk.style & 0x7F) | (bk.tones == 2 ? 0x80 : 0));
    float curU = 0.0f, curV = 0.0f;                        // (set before each vertex)
    auto vert = [&](glm::vec3 p, glm::vec3 nrm, int code) {
        SmoothVertex v;
        const glm::vec3 q = glm::clamp((p + smooth::POS_BIAS) * smooth::POS_SCALE, glm::vec3(0.0f), glm::vec3(65535.0f));
        v.x = (uint16_t)std::lround(q.x); v.y = (uint16_t)std::lround(q.y); v.z = (uint16_t)std::lround(q.z);
        nrm = glm::length(nrm) > 1e-5f ? glm::normalize(nrm) : glm::vec3(0, 1, 0);
        v.nx = (int8_t)std::lround(nrm.x * 127.0f); v.ny = (int8_t)std::lround(nrm.y * 127.0f); v.nz = (int8_t)std::lround(nrm.z * 127.0f);
        v.ao = 225;
        const uint32_t u = (uint32_t)std::lround(std::max(0.0f, curU) * 4096.0f) & 0xFFFFu;
        const uint32_t vv = (uint32_t)std::lround(std::max(0.0f, curV) * 256.0f) & 0xFFFFu;
        v.w[0] = (uint8_t)(u & 255); v.w[1] = (uint8_t)(u >> 8); v.w[2] = (uint8_t)(vv & 255); v.w[3] = (uint8_t)(vv >> 8);
        v.w[4] = tint[0]; v.w[5] = tint[1]; v.w[6] = tint[2]; v.w[7] = style;
        v.pad2[0] = (uint8_t)(code & 255); v.pad2[1] = (uint8_t)(code >> 8);
        out.verts.push_back(v);
        return (uint32_t)out.verts.size() - 1;
    };
    // K + 1 vertices: the last again on the first, with the bark's u run on round (no seam squeezed back)
    auto ring = [&](const trees::Ring& R, int K, int around, int code) {
        const uint32_t first = (uint32_t)out.verts.size();
        const glm::vec3 b = glm::cross(R.t, R.n);
        curV = R.s / trees::BARK_TILE;
        for (int k = 0; k <= K; k++) {
            const float a = (float)k / (float)K * 6.2831853f;
            const glm::vec3 radial = R.n * std::cos(a) + b * std::sin(a);
            curU = (float)k / (float)K * (float)around;
            vert(R.c + off + radial * R.r, radial, code);
        }
        return first;
    };
    auto inside = [&](glm::vec3 p) { return p.x >= 0.0f && p.y >= 0.0f && p.z >= 0.0f && p.x < (float)D && p.y < (float)D && p.z < (float)D; };
    for (const trees::Line& line : sk.lines) {
        const int K = line.K;
        const size_t n = line.rings.size();
        for (size_t i = 0; i + 1 < n; i++) {
            const trees::Ring &A = line.rings[i], &B = line.rings[i + 1];
            // the piece's rod: where its middle lies (its two rings' rods, the later if they differ)
            const int limb = B.limb;
            if (!whole[(size_t)A.limb] || !whole[(size_t)limb]) continue;
            if (!inside(glm::floor(A.c + off))) continue;           // (drawn by the section its first ring is in)
            const int code = bark(sk.limbs[(size_t)limb].id);
            const uint32_t r0 = ring(A, K, line.around, code), r1 = ring(B, K, line.around, code);
            for (int k = 0; k < K; k++) {
                const uint32_t k0 = (uint32_t)k, k1 = (uint32_t)(k + 1);
                out.idx.insert(out.idx.end(), { r0 + k0, r1 + k1, r1 + k0, r0 + k0, r0 + k1, r1 + k1 });
            }
            st.pieces++; st.tris += 2 * K;
            // the ends: a line's free end a cone; a cut (the next rod gone) a flat cap
            const bool startEnd = i == 0, lastEnd = i + 2 == n;
            const bool cutBefore = !startEnd && !whole[(size_t)line.rings[i - 1].limb];
            const bool cutAfter = !lastEnd && !whole[(size_t)line.rings[i + 2].limb];
            for (int e = 0; e < 2; e++) {
                const bool open = e == 0 ? ((startEnd && line.capStart) || cutBefore) : ((lastEnd && line.capEnd) || cutAfter);
                if (!open) continue;
                const trees::Ring& R = e == 0 ? A : B;
                const uint32_t rr = e == 0 ? r0 : r1;
                const glm::vec3 outDir = e == 0 ? -R.t : R.t;
                const bool cut = e == 0 ? cutBefore : cutAfter;
                curU = 0.0f; curV = R.s / trees::BARK_TILE;
                const uint32_t tip = vert(R.c + off + outDir * (cut ? 0.0f : R.r * 0.6f), outDir, code);
                for (int k = 0; k < K; k++) {
                    const uint32_t k0 = rr + (uint32_t)k, k1 = rr + (uint32_t)(k + 1);
                    if (e == 1) out.idx.insert(out.idx.end(), { k0, k1, tip });
                    else        out.idx.insert(out.idx.end(), { k0, tip, k1 });
                }
                st.tris += K;
            }
        }
    }
    return st;
}

} // namespace tubes
