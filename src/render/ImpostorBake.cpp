// ImpostorBake.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "ImpostorBake.h"

auto impostor::normalEncode(glm::vec3 n, uint8_t& b, uint8_t& a) -> void {
    n /= (std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z));
    glm::vec2 p(n.x, n.z);
    if (n.y < 0.0f) p = glm::vec2((1.0f - std::fabs(n.z)) * (n.x >= 0.0f ? 1.0f : -1.0f), (1.0f - std::fabs(n.x)) * (n.z >= 0.0f ? 1.0f : -1.0f));
    b = (uint8_t)std::lround(glm::clamp(p.x * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f);
    a = (uint8_t)std::lround(glm::clamp(p.y * 0.5f + 0.5f, 0.0f, 1.0f) * 255.0f);
}

auto impostor::Grey::at(int layer, float u, float v, bool wrap, float* a) const -> float {
        if (size <= 0) { if (a) *a = 1.0f; return 0.5f; }
        layer = std::clamp(layer, 0, layers - 1);
        float fu = u * (float)size, fv = v * (float)size;
        int x = (int)std::floor(fu), y = (int)std::floor(fv);
        if (wrap) { x = ((x % size) + size) % size; y = ((y % size) + size) % size; }
        else if (x < 0 || y < 0 || x >= size || y >= size) { if (a) *a = 0.0f; return 0.0f; }
        const size_t i = ((size_t)layer * size + (size_t)y) * size + (size_t)x;
        if (a) *a = alpha.empty() ? 1.0f : alpha[i] / 255.0f;
        return grey[i] / 255.0f;
    }

auto impostor::Canvas::put(int x, int y, float depth, uint8_t r, glm::vec3 n) -> void {
        const size_t i = (size_t)y * px + x;
        if (depth <= z[i]) return;
        z[i] = depth;
        uint8_t* o = &rgba[i * 4];
        o[0] = (uint8_t)(0x80 | r);
        o[1] = (uint8_t)std::lround(glm::clamp(128.0f + depth * 127.0f, 0.0f, 255.0f));
        normalEncode(glm::length(n) > 1e-6f ? glm::normalize(n) : glm::vec3(0, 1, 0), o[2], o[3]);
    }

auto impostor::bake(const Kind& k, const Grey& bark, const Grey& cards, const glm::vec3* probe) -> Baked {
    Baked out;
    // ── what it's made of ──
    auto key = [](int x, int y, int z) { return ((int64_t)(y + 1024) << 32) | ((int64_t)(x + 1024) << 16) | (int64_t)(z + 1024); };
    std::unordered_map<int64_t, uint16_t> leaf, wood;
    glm::ivec3 lo(1 << 20), hi(-(1 << 20));
    std::unordered_map<uint16_t, int> leafCount;
    for (const glm::ivec4& v : k.voxels) {
        const uint16_t id = (uint16_t)v.w;
        (k.isWood(id) ? wood : leaf)[key(v.x, v.y, v.z)] = id;
        if (!k.isWood(id)) leafCount[id]++;
        lo = glm::min(lo, glm::ivec3(v)); hi = glm::max(hi, glm::ivec3(v));
    }
    // the leaf blocks, most first (the tree's colours: up to 4)
    std::vector<std::pair<int, uint16_t>> byCount;
    for (auto& [id, n] : leafCount) byCount.push_back({ -n, id });
    std::sort(byCount.begin(), byCount.end());
    for (auto& [n, id] : byCount) if (out.leafBlocks.size() < 4) out.leafBlocks.push_back(id);
    auto leafIndex = [&](uint16_t id) { for (size_t i = 0; i < out.leafBlocks.size(); i++) if (out.leafBlocks[i] == id) return (int)i; return 0; };
    out.hasLeaves = !leaf.empty();
    // the trunk's tubes
    SmoothMesh tubeMesh;
    const glm::vec3 OFF(200.0f, 50.0f, 200.0f);
    if (k.skeleton) {
        std::vector<uint8_t> whole(k.skeleton->limbs.size(), 1);
        tubes::draw(*k.skeleton, OFF, 1 << 20, whole, [](uint16_t) { return 1 << 8; }, tubeMesh);
        for (const SmoothVertex& v : tubeMesh.verts) {
            const glm::vec3 p = smooth::position(v) - OFF;
            lo = glm::min(lo, glm::ivec3(glm::floor(p))); hi = glm::max(hi, glm::ivec3(glm::ceil(p)));
        }
    }
    // the leaf cards: the game's own, over the tree's box
    std::vector<leafcards::Vertex> cardVerts;
    const glm::ivec3 b0 = lo - glm::ivec3(2), size = hi - lo + glm::ivec3(5);
    const int D = std::max({ size.x, size.y, size.z });
    if (out.hasLeaves) {
        auto leafVar = [&](int x, int y, int z) -> int {
            auto it = leaf.find(key(b0.x + x, b0.y + y, b0.z + z));
            if (it == leaf.end()) return -1;
            const int v = k.leafCardOf(it->second);
            return v < 0 ? 0 : v;
        };
        auto tileOf = [&](int x, int y, int z, uint8_t& tx, uint8_t& ty) {
            auto it = leaf.find(key(b0.x + x, b0.y + y, b0.z + z));
            tx = (uint8_t)(it == leaf.end() ? 0 : leafIndex(it->second)); ty = 0;   // (the leaf block's index, here)
        };
        auto open = [&](int x, int y, int z) { const int64_t q = key(b0.x + x, b0.y + y, b0.z + z); return !leaf.count(q) && !wood.count(q); };
        leafcards::build(D, 0, 0, 0, leafVar, tileOf, open, cardVerts);
        for (const leafcards::Vertex& v : cardVerts) {
            const glm::vec3 p = leafcards::position(v) + glm::vec3(b0);
            lo = glm::min(lo, glm::ivec3(glm::floor(p))); hi = glm::max(hi, glm::ivec3(glm::ceil(p)));
        }
    }
    // the pictures' middle and reach: round the whole tree
    // (the reach: to its furthest point, not the box's corner: a crown is round, its box's corners empty)
    out.center = (glm::vec3(lo) + glm::vec3(hi) + 1.0f) * 0.5f;
    {
        float r2 = 1.0f;
        auto reach = [&](glm::vec3 p) { const glm::vec3 q = p - out.center; r2 = std::max(r2, glm::dot(q, q)); };
        for (const glm::ivec4& v : k.voxels) for (int c = 0; c < 8; c++) reach(glm::vec3(v.x + (c & 1), v.y + ((c >> 1) & 1), v.z + ((c >> 2) & 1)));
        for (const SmoothVertex& v : tubeMesh.verts) reach(smooth::position(v) - OFF);
        for (const leafcards::Vertex& v : cardVerts) reach(leafcards::position(v) + glm::vec3(b0));
        out.radius = std::sqrt(r2) + 0.5f;
    }
    const glm::vec3 C = out.center;
    auto crownNormal = [&](glm::ivec3 p) {
        glm::vec3 g(0.0f);
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++) for (int dz = -2; dz <= 2; dz++)
            if (leaf.count(key(p.x + dx, p.y + dy, p.z + dz))) g += glm::vec3((float)dx, (float)dy, (float)dz);
        glm::vec3 n = glm::length(g) > 0.01f ? -glm::normalize(g) : glm::vec3(0, 1, 0);
        return glm::normalize(n + glm::vec3(0.0f, 0.25f, 0.0f));
    };
    std::unordered_map<int64_t, glm::vec3> crownN;
    for (auto& [q, id] : leaf) {
        const glm::ivec3 p((int)((q >> 16) & 0xFFFF) - 1024, (int)(q >> 32) - 1024, (int)(q & 0xFFFF) - 1024);
        crownN[q] = crownNormal(p);
    }
    out.leaves.assign((size_t)VIEWS * LEAF_PX * VIEWS * LEAF_PX * 4, 0);
    out.trunk.assign((size_t)VIEWS * TRUNK_PX * VIEWS * TRUNK_PX * 4, 0);
    auto blit = [](std::vector<uint8_t>& dst, int px, int i, int j, const Canvas& cv) {
        const int W = VIEWS * px;
        for (int y = 0; y < px; y++)
            std::copy(cv.rgba.begin() + (size_t)y * px * 4, cv.rgba.begin() + (size_t)(y + 1) * px * 4,
                      dst.begin() + (((size_t)(j * px + y) * W) + (size_t)i * px) * 4);
    };
    Canvas cv;
    for (int view = 0; view < VIEWS * VIEWS + (probe ? 1 : 0); view++) {
            const int i = view % VIEWS, j = view / VIEWS;
            const bool isProbe = view == VIEWS * VIEWS;
            const glm::vec3 dir = isProbe ? glm::normalize(*probe) : viewDir(i, j);
            // ── the trunk ──
            cv.begin(TRUNK_PX, C, out.radius, dir);
            if (k.skeleton) {
                const trees::Bark& bk = k.skeleton->bark;
                for (size_t t = 0; t + 2 < tubeMesh.idx.size(); t += 3) {
                    const SmoothVertex* v[3] = { &tubeMesh.verts[tubeMesh.idx[t]], &tubeMesh.verts[tubeMesh.idx[t + 1]], &tubeMesh.verts[tubeMesh.idx[t + 2]] };
                    glm::vec3 p[3], n[3]; glm::vec2 uv[3];
                    for (int c = 0; c < 3; c++) {
                        p[c] = smooth::position(*v[c]) - OFF;
                        n[c] = glm::vec3(v[c]->nx, v[c]->ny, v[c]->nz) / 127.0f;
                        uv[c] = glm::vec2((float)(v[c]->w[0] | (v[c]->w[1] << 8)) / 4096.0f, (float)(v[c]->w[2] | (v[c]->w[3] << 8)) / 256.0f);
                    }
                    if (glm::dot(glm::cross(p[1] - p[0], p[2] - p[0]), dir) <= 0.0f) continue;   // (the far side)
                    cv.triangle(p[0], p[1], p[2], [&](glm::vec3 w, uint8_t& r, glm::vec3& nn) {
                        const glm::vec2 u = uv[0] * w.x + uv[1] * w.y + uv[2] * w.z;
                        nn = n[0] * w.x + n[1] * w.y + n[2] * w.z;
                        r = (uint8_t)barkToneOf(bark.at(bk.style, u.x, u.y, true), bk.tones);
                        return true;
                    });
                }
            } else {
                for (auto& [q, id] : wood) {
                    const glm::ivec3 p((int)((q >> 16) & 0xFFFF) - 1024, (int)(q >> 32) - 1024, (int)(q & 0xFFFF) - 1024);
                    const int style = k.barkOf(id);
                    cv.cube(p, [&](glm::ivec3 o) { return !wood.count(key(o.x, o.y, o.z)); }, [&](glm::vec3 n, uint8_t& r, glm::vec3& nn) {
                        nn = n;
                        r = (uint8_t)barkToneOf(bark.at(std::max(0, style), (float)(p.x + p.z) / trees::BARK_TILE, (float)p.y / trees::BARK_TILE, true), 4);
                        return true;
                    });
                }
            }
            if (isProbe) out.probeTrunk = cv.rgba; else blit(out.trunk, TRUNK_PX, i, j, cv);
            // ── the leaves: a dark core of their voxels, the cards over it ──
            cv.begin(LEAF_PX, C, out.radius, dir);
            for (auto& [q, id] : leaf) {
                const glm::ivec3 p((int)((q >> 16) & 0xFFFF) - 1024, (int)(q >> 32) - 1024, (int)(q & 0xFFFF) - 1024);
                const int li = leafIndex(id);
                const glm::vec3 cn = crownN[q];
                cv.cube(p, [&](glm::ivec3 o) { const int64_t kk = key(o.x, o.y, o.z); return !leaf.count(kk); }, [&](glm::vec3 n, uint8_t& r, glm::vec3& nn) {
                    (void)n; nn = cn; r = (uint8_t)(li << 2);          // (tone 0: the core's dark)
                    return true;
                });
            }
            for (size_t c = 0; c + 5 < cardVerts.size(); c += 6) {
                const leafcards::Vertex* q[6];
                for (int e = 0; e < 6; e++) q[e] = &cardVerts[c + e];
                const int var = (q[0]->corner >> 2) & 7, li = q[0]->tileX;
                const glm::vec3 n = glm::vec3(q[0]->nx, q[0]->ny, q[0]->nz) / 127.0f;
                for (int tri = 0; tri < 2; tri++) {
                    glm::vec3 p[3]; glm::vec2 uv[3];
                    for (int e = 0; e < 3; e++) {
                        const leafcards::Vertex* vv = q[tri * 3 + e];
                        p[e] = leafcards::position(*vv) + glm::vec3(b0);
                        uv[e] = glm::vec2((float)(vv->corner & 1), (float)((vv->corner >> 1) & 1));
                    }
                    cv.triangle(p[0], p[1], p[2], [&](glm::vec3 w, uint8_t& r, glm::vec3& nn) {
                        const glm::vec2 u = uv[0] * w.x + uv[1] * w.y + uv[2] * w.z;
                        float a = 0.0f;
                        const float g = cards.at(var, u.x, u.y, false, &a);     // (v as the game samples it: shaders/leaves.vert)
                        if (a < 0.5f) return false;
                        nn = n;
                        r = (uint8_t)((li << 2) | (g > 0.55f ? 1 : 0));
                        return true;
                    });
                }
            }
            if (isProbe) out.probeLeaves = cv.rgba; else blit(out.leaves, LEAF_PX, i, j, cv);
    }
    return out;
}
