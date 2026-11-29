#pragma once
// Plots between a road village's main roads (game/RoadVillage.h), cut by
// recursive splitting: the same as the Village Road Lab's "Recursive split"
// (Eddie picked it, 2026-11-28). Headless: it reads only the Layout.
//
//   raster   every pixel is RES voxels. For each, the distance to the
//            nearest painted road, which road that is and how far along
//            it (its arc length): lots are cut in those coordinates, so a
//            cut across a winding road stays across it
//   land     past the road's half width and its verge, within lotDepth of
//            a road (or anywhere a block is closed in by roads, with
//            fillBlocks), not water, not the square or a landmark's cell
//   split    each piece in two until it's about one lot: a piece by two
//            roads first goes to each road's side; then across its road
//            (lots side by side, each with frontage) when it's long beside
//            it, along it (a back lot) when it's deep; `diagonal` of the
//            cuts across are tilted 30-45 degrees (wedge lots)
//   plots    each with its frontage (the pixels on the verge), the road's
//            direction there and the way in from the road; no frontage
//            inside a closed block is a back lot (wants an alley), out at
//            the edge it's spare ground (a garden, a field)
#include "RoadVillage.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <functional>
#include <map>

namespace roadvillage {

struct PlotOptions {
    int   roadWidth = 13, verge = 4;
    int   lot = 90;              // about this square, voxels (30 ft)
    int   depth = 100;           // how far back from a road lots go
    int   minFront = 54;         // no lot narrower on its road than this (the narrowest home is 36-45)
    float diagonal = 0.0f;       // share of cuts tilted (0..1)
    bool  fillBlocks = false;    // also the land roads close in on every side
    uint32_t seed = 1;
};

struct Plot {
    std::vector<int> pix;        // raster indices
    std::vector<int> front;      // its pixels on the road's verge
    float area = 0, frontLen = 0;   // voxels², voxels
    glm::vec2 frontMid{ 0 };     // world x/z: the middle of its frontage
    glm::vec2 along{ 1, 0 };     // the road's direction there
    glm::vec2 in{ 0, 1 };        // from the road into the plot
    glm::vec2 mid{ 0 };          // its middle
    bool back = false, spare = false;
};

struct Plots {
    static constexpr int RES = 4;
    int P = 0;                   // pixels a side
    glm::ivec2 origin{ 0 };      // world x/z of pixel (0, 0)'s corner
    std::vector<int> id;         // P * P: the plot each pixel is in, -1 none
    std::vector<Plot> plots;
    int cuts = 0, diagonalCuts = 0, backCuts = 0, blocks = 0;
    int plotAt(int wx, int wz) const {
        int px = (int)std::floor((wx - origin.x) / (float)RES), pz = (int)std::floor((wz - origin.y) / (float)RES);
        return px < 0 || pz < 0 || px >= P || pz >= P ? -1 : id[(size_t)(pz * P + px)];
    }
    glm::vec2 world(int i) const { return glm::vec2(origin.x + (i % P + 0.5f) * RES, origin.y + (i / P + 0.5f) * RES); }
};

inline Plots makePlots(const Layout& L, const PlotOptions& po) {
    constexpr int RES = Plots::RES;
    Plots out;
    const int S = L.S, P = S * CELL / RES, n = P * P;
    out.P = P; out.origin = L.origin;
    const float half = po.roadWidth * 0.5f, edge = half + po.verge, reach = edge + po.depth;
    const float lotArea = (float)po.lot * po.lot, minArea = lotArea * 0.35f, minW = po.lot * 0.42f;
    Rng R(po.seed * 977u + 5u);
    auto wx = [&](int i) { return out.origin.x + (i % P + 0.5f) * RES; };
    auto wz = [&](int i) { return out.origin.y + (i / P + 0.5f) * RES; };
    // ── distance to the nearest road line, its direction, which road and how far along
    std::vector<float> dist((size_t)n, 1e9f), tx((size_t)n, 1), tz((size_t)n, 0), arc((size_t)n, 0);
    std::vector<int> lineOf((size_t)n, -1);
    for (size_t li = 0; li < L.lines.size(); li++) {
        const std::vector<glm::vec2>& p = L.lines[li].pts;
        float run = 0;
        for (size_t k = 0; k + 1 < p.size(); k++) {
            const glm::vec2 a = p[k], b = p[k + 1], dv = b - a;
            const float L2 = glm::dot(dv, dv);
            if (L2 < 1e-6f) continue;
            const float Ln = std::sqrt(L2), at0 = run; run += Ln;
            const glm::vec2 u = dv / Ln;
            const int x0 = std::max(0, (int)std::floor((std::min(a.x, b.x) - reach - out.origin.x) / RES));
            const int x1 = std::min(P - 1, (int)std::floor((std::max(a.x, b.x) + reach - out.origin.x) / RES));
            const int z0 = std::max(0, (int)std::floor((std::min(a.y, b.y) - reach - out.origin.y) / RES));
            const int z1 = std::min(P - 1, (int)std::floor((std::max(a.y, b.y) + reach - out.origin.y) / RES));
            for (int pz = z0; pz <= z1; pz++) for (int px = x0; px <= x1; px++) {
                const int i = pz * P + px;
                const glm::vec2 c(wx(i), wz(i));
                float t = glm::dot(c - a, dv) / L2; t = std::clamp(t, 0.0f, 1.0f);
                const float d = glm::length(a + dv * t - c);
                if (d < dist[(size_t)i]) { dist[(size_t)i] = d; tx[(size_t)i] = u.x; tz[(size_t)i] = u.y; lineOf[(size_t)i] = (int)li; arc[(size_t)i] = at0 + t * Ln; }
            }
        }
    }
    if (po.fillBlocks) {   // further away: carried out from nearer pixels (two chamfer passes)
        const float st = RES, sd = RES * 1.414f;
        auto relax = [&](int i, int j, float c) {
            if (dist[(size_t)j] + c < dist[(size_t)i]) { dist[(size_t)i] = dist[(size_t)j] + c; tx[(size_t)i] = tx[(size_t)j]; tz[(size_t)i] = tz[(size_t)j]; lineOf[(size_t)i] = lineOf[(size_t)j]; arc[(size_t)i] = arc[(size_t)j]; }
        };
        for (int z = 0; z < P; z++) for (int x = 0; x < P; x++) { int i = z * P + x;
            if (x > 0) relax(i, i - 1, st);
            if (z > 0) { relax(i, i - P, st); if (x > 0) relax(i, i - P - 1, sd); if (x < P - 1) relax(i, i - P + 1, sd); } }
        for (int z = P - 1; z >= 0; z--) for (int x = P - 1; x >= 0; x--) { int i = z * P + x;
            if (x < P - 1) relax(i, i + 1, st);
            if (z < P - 1) { relax(i, i + P, st); if (x < P - 1) relax(i, i + P + 1, sd); if (x > 0) relax(i, i + P - 1, sd); } }
    }
    // ── what each pixel is: 1 road, 2 verge, 3 water, 4 the square or a landmark's cell, 5 open land
    std::vector<uint8_t> kind((size_t)n);
    for (int pz = 0; pz < P; pz++) for (int px = 0; px < P; px++) {
        const int i = pz * P + px; const float d = dist[(size_t)i];
        const int fx = std::min(L.F - 1, (px * RES + RES / 2) / FV), fz = std::min(L.F - 1, (pz * RES + RES / 2) / FV);
        const int cell = (pz * RES / CELL) * S + (px * RES / CELL);
        const Kind k = L.kind[(size_t)cell];
        kind[(size_t)i] = d <= half ? 1 : d <= edge ? 2 : (!L.fw.empty() && L.fw[(size_t)(fz * L.F + fx)]) || k == Kind::Water ? 3
                        : k == Kind::Square || k == Kind::Landmark ? 4 : 5;
    }
    // ── blocks closed in by roads (they don't reach the map's edge)
    std::vector<uint8_t> enclosed((size_t)n, 0);
    if (po.fillBlocks) {
        std::vector<int> comp((size_t)n, -1); int c = 0;
        for (int s0 = 0; s0 < n; s0++) {
            if (kind[(size_t)s0] == 1 || comp[(size_t)s0] >= 0) continue;
            std::vector<int> q{ s0 }; comp[(size_t)s0] = c; bool border = false;
            for (size_t h = 0; h < q.size(); h++) {
                const int j = q[h], x = j % P, z = j / P;
                if (x == 0 || z == 0 || x == P - 1 || z == P - 1) border = true;
                const int nb[4] = { x > 0 ? j - 1 : -1, x < P - 1 ? j + 1 : -1, z > 0 ? j - P : -1, z < P - 1 ? j + P : -1 };
                for (int k : nb) if (k >= 0 && kind[(size_t)k] != 1 && comp[(size_t)k] < 0) { comp[(size_t)k] = c; q.push_back(k); }
            }
            if (!border) for (int j : q) enclosed[(size_t)j] = 1;
            c++;
        }
    }
    // ── connected pieces of a set of pixels
    std::vector<int> mark((size_t)n, 0), seen((size_t)n, 0); int stamp = 0;
    auto pieces = [&](const std::vector<int>& arr) {
        const int s = ++stamp; for (int i : arr) mark[(size_t)i] = s;
        std::vector<std::vector<int>> res;
        for (int i : arr) {
            if (seen[(size_t)i] == s) continue;
            std::vector<int> q{ i }; seen[(size_t)i] = s;
            for (size_t h = 0; h < q.size(); h++) {
                const int j = q[h], x = j % P;
                auto tryp = [&](int k) { if (mark[(size_t)k] == s && seen[(size_t)k] != s) { seen[(size_t)k] = s; q.push_back(k); } };
                if (x > 0) tryp(j - 1);
                if (x < P - 1) tryp(j + 1);
                if (j >= P) tryp(j - P);
                if (j + P < n) tryp(j + P);
            }
            res.push_back(std::move(q));
        }
        return res;
    };
    auto areaOf = [&](const std::vector<int>& p) { return (float)p.size() * RES * RES; };
    std::vector<int> all;
    for (int i = 0; i < n; i++) if (kind[(size_t)i] == 5 && (dist[(size_t)i] <= reach || enclosed[(size_t)i])) all.push_back(i);
    std::vector<std::vector<int>> blocks;
    for (auto& b : pieces(all)) if (areaOf(b) >= minArea) blocks.push_back(std::move(b));
    out.blocks = (int)blocks.size();
    // ── recursive splitting in road coordinates: u how far along its road, v how far back
    auto range = [&](const std::vector<int>& arr, auto f) { float lo = 1e30f, hi = -1e30f; for (int i : arr) { float q = f(i); lo = std::min(lo, q); hi = std::max(hi, q); } return hi - lo + RES; };
    auto U = [&](int i) { return arc[(size_t)i]; };
    auto V = [&](int i) { return dist[(size_t)i] - edge; };
    std::vector<std::vector<int>> raw;
    std::function<void(std::vector<int>, int)> split = [&](std::vector<int> piece, int lvl) {
        if (areaOf(piece) <= lotArea * (0.75f + 0.5f * R()) || lvl > 18) { raw.push_back(std::move(piece)); return; }
        // by more than one road: each pixel to its own road's side (small shares go with the biggest)
        std::map<int, std::vector<int>> by;
        for (int i : piece) by[lineOf[(size_t)i]].push_back(i);
        if (by.size() > 1) {
            std::vector<std::vector<int>> groups;
            for (auto& [l, g] : by) groups.push_back(std::move(g));
            std::sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
            std::vector<std::vector<int>> keep{ std::move(groups[0]) };
            for (size_t k = 1; k < groups.size(); k++) {
                if (areaOf(groups[k]) >= minArea) keep.push_back(std::move(groups[k]));
                else keep[0].insert(keep[0].end(), groups[k].begin(), groups[k].end());
            }
            if (keep.size() > 1) {
                out.cuts++;
                for (auto& g : keep) for (auto& pc : pieces(g)) split(std::move(pc), lvl + 1);
                return;
            }
            piece = std::move(keep[0]);
        }
        struct Cut { std::function<float(int)> key; bool back, diag; };
        const float eu = range(piece, U), ev = range(piece, V);
        std::vector<Cut> tries;
        Cut across{ U, false, false }, along{ V, true, false };
        if (eu >= ev * 0.9f) { tries.push_back(across); tries.push_back(along); } else { tries.push_back(along); tries.push_back(across); }
        if (po.diagonal > 0 && R() < po.diagonal) {
            const float k = (R() < 0.5f ? -1.0f : 1.0f) * std::tan(3.14159265f / 6 + R() * 3.14159265f / 12);
            tries.insert(tries.begin(), Cut{ [&, k](int i) { return arc[(size_t)i] + k * (dist[(size_t)i] - edge); }, false, true });
        }
        for (const Cut& cut : tries) {
            std::vector<float> proj(piece.size());
            for (size_t k = 0; k < piece.size(); k++) proj[k] = cut.key(piece[k]);
            std::vector<float> sorted = proj; std::sort(sorted.begin(), sorted.end());
            const float at = sorted[std::min(sorted.size() - 1, (size_t)(sorted.size() * (0.5f + (R() - 0.5f) * 0.24f)))];
            std::vector<int> A, B;
            for (size_t k = 0; k < piece.size(); k++) (proj[k] < at ? A : B).push_back(piece[k]);
            if (A.empty() || B.empty()) continue;
            std::vector<std::vector<int>> parts;
            for (auto& pc : pieces(A)) if (areaOf(pc) >= minArea * 0.25f) parts.push_back(std::move(pc));
            for (auto& pc : pieces(B)) if (areaOf(pc) >= minArea * 0.25f) parts.push_back(std::move(pc));
            bool ok = parts.size() >= 2;
            const float narrowest = cut.back ? minW : std::max(minW, (float)po.minFront);
            for (auto& pc : parts) if (areaOf(pc) < minArea * 0.6f || range(pc, cut.key) < narrowest) ok = false;
            if (!ok) continue;
            out.cuts++; if (cut.diag) out.diagonalCuts++; if (cut.back) out.backCuts++;
            for (auto& pc : parts) split(std::move(pc), lvl + 1);
            return;
        }
        raw.push_back(std::move(piece));
    };
    for (auto& b : blocks) split(std::move(b), 0);
    // ── the plots
    out.id.assign((size_t)n, -1);
    for (auto& pc : raw) {
        if (areaOf(pc) < minArea * 0.6f) continue;
        const int id = (int)out.plots.size();
        Plot pl;
        for (int i : pc) out.id[(size_t)i] = id;
        for (int i : pc) if (dist[(size_t)i] <= edge + RES * 1.01f) pl.front.push_back(i);
        pl.area = areaOf(pc); pl.frontLen = (float)pl.front.size() * RES;
        glm::vec2 m(0); for (int i : pc) m += glm::vec2(wx(i), wz(i)); pl.mid = m / (float)pc.size();
        const bool noRoad = pl.frontLen < po.lot * 0.3f;
        int inner = 0; for (int i : pc) inner += enclosed[(size_t)i];
        pl.back = noRoad && inner * 2 > (int)pc.size();
        pl.spare = noRoad && !pl.back;
        if (!pl.front.empty()) {
            glm::vec2 f(0); double c2 = 0, s2 = 0;
            for (int i : pl.front) { f += glm::vec2(wx(i), wz(i)); const double a = std::atan2(tz[(size_t)i], tx[(size_t)i]); c2 += std::cos(2 * a); s2 += std::sin(2 * a); }
            pl.frontMid = f / (float)pl.front.size();
            const float a = (float)(std::atan2(s2, c2) / 2);
            pl.along = glm::vec2(std::cos(a), std::sin(a));
            pl.in = glm::vec2(-pl.along.y, pl.along.x);
            if (glm::dot(pl.mid - pl.frontMid, pl.in) < 0) pl.in = -pl.in;
        }
        pl.pix = std::move(pc);
        out.plots.push_back(std::move(pl));
    }
    return out;
}

} // namespace roadvillage
