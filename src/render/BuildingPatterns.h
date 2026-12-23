#pragma once
// ── The building materials' patterns: masks, coloured by data ──────────────
// (Claude, 2026-12-23; Eddie: "we want greyscale or rgb so we can assign
// color and reuse textures".) Bricks, cut stone, rubble, pavers, herringbone
// and shingles, drawn here in code, so there are no picture files to license
// or to unzip. A pattern has no colour of its own. Its channels say:
//   R  light and shade (LEVEL is the material's own colour as it is)
//   G  how much of this is the joint: mortar, the gap between boards
//   B  which stone, brick or shingle this is, 0..1, the same all over it
//   A  how high it stands, for Surface depth (chunk.frag's parallax): 0 the bottom of a joint, 1 the tops
// and paint() puts a material's three colours on them (detailed.toml: color,
// joint, accent), so one brick pattern is every brick.
//
// Every pattern repeats without a seam: whatever is drawn from a position is
// drawn from it wrapped. The five plainer ones (limewash, boards, pantiles,
// reed, paving) are CoastalPatterns.h's: greyscale, no joint of their own,
// their heights read from their brightness (DetailTextures::heights).
// A new pattern: a branch in mask(), its name in NAMES. DETAIL_SHEET=<file.ppm>
// flat_test draws every material. No OpenGL here.
#include "CoastalPatterns.h"
#include <array>

namespace buildpattern {
constexpr float LEVEL = 184.0f;
inline const char* const NAMES[] = { "brick", "ashlar", "blocks", "rubble", "fieldstone", "cobbles", "setts", "herringbone", "shingles",
                                     "limewash", "boards", "pantiles", "reed", "paving" };
using coastfinish::hash; using coastfinish::cloud; using coastfinish::frac;

inline float smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
// a piece's number: mixed twice (one hash alone gives neighbours in a row much the same)
inline float number(int a, int b) { return frac(hash(a, b) * 7.13f + hash(b * 3 + 11, a * 5 + 3) * 3.71f); }
inline int wrap(int a, int n) { return ((a % n) + n) % n; }

// One point of a stone-like piece: how far in from its edge (0 the joint's
// middle, in tile widths), where on it (-1..1 across and down), its number
struct Piece { float edge = 0.0f, px = 0.0f, py = 0.0f, id = 0.0f; };

// Rows of pieces, each row cut at uneven places: rows' tops from `tops` (ending
// in 1), `cols` pieces a row, their cuts moved by up to `uneven` of a piece
inline Piece coursed(float u, float v, const float* tops, int rows, int cols, float uneven, float shift, int seed) {
    int r = 0; while (r < rows - 1 && v >= tops[r + 1]) r++;
    const float h = tops[r + 1] - tops[r];
    float x = u * cols - r * shift;
    auto cut = [&](int c) { return (float)c + (hash(wrap(c, cols) + 17 * seed, r + 31 * seed) - 0.5f) * uneven; };
    int c = (int)std::floor(x);
    if (x < cut(c)) c--; else if (x >= cut(c + 1)) c++;
    const float a = cut(c), b = cut(c + 1);
    Piece p;
    p.px = ((x - a) / (b - a)) * 2.0f - 1.0f;
    p.py = ((v - tops[r]) / h) * 2.0f - 1.0f;
    p.edge = std::min(std::min(x - a, b - x) / cols, std::min(v - tops[r], tops[r + 1] - v));
    p.id = number(wrap(c, cols) + 5 * seed, r + 77 + 13 * seed);
    return p;
}

// Stones packed at random: nx by ny of them, their middles jittered; the edge is
// the true distance to the line between two (so the joints are one width all over)
inline Piece packed(float u, float v, int nx, int ny, float jitter, int seed) {
    const float x = u * nx, y = v * ny, sx = 1.0f / nx, sy = 1.0f / ny;
    const int cx = (int)std::floor(x), cy = (int)std::floor(y);
    auto at = [&](int i, int j) {
        const int a = wrap(i, nx), b = wrap(j, ny);
        return glm::vec2((i + 0.5f + (hash(a + 7 * seed, b) - 0.5f) * jitter) * sx, (j + 0.5f + (hash(a, b + 7 * seed + 50) - 0.5f) * jitter) * sy);
    };
    const glm::vec2 q(u, v); glm::vec2 near(0.0f); int ni = 0, nj = 0; float d = 1e9f;
    for (int j = cy - 2; j <= cy + 2; j++) for (int i = cx - 2; i <= cx + 2; i++) {
        const glm::vec2 s = at(i, j); const float e = glm::dot(q - s, q - s);
        if (e < d) { d = e; near = s; ni = i; nj = j; }
    }
    Piece p; p.edge = 1e9f;
    for (int j = nj - 2; j <= nj + 2; j++) for (int i = ni - 2; i <= ni + 2; i++) {
        if (i == ni && j == nj) continue;
        const glm::vec2 s = at(i, j), n = s - near;
        // (eased between the two nearest lines, so the corners are rounded)
        const float e = glm::dot((near + s) * 0.5f - q, n) / std::max(glm::length(n), 1e-5f);
        const float k = 0.018f, h = std::max(k - std::fabs(e - p.edge), 0.0f) / k;
        p.edge = p.edge > 1e8f ? e : std::min(p.edge, e) - h * h * k * 0.25f;
    }
    p.px = (q.x - near.x) / (0.5f * sx); p.py = (q.y - near.y) / (0.5f * sy);
    p.id = number(wrap(ni, nx) + 3 * seed, wrap(nj, ny) + 91);
    return p;
}

// Boards laid herringbone, on the slant: LONG times as long as wide, `n` widths to half the tile (a multiple of LONG)
inline Piece herringbone(float u, float v, int n, int LONG) {
    const float x = (u + v) * n, y = (u - v) * n + 64.0f * LONG;
    const int i = (int)std::floor(x), j = (int)std::floor(y), m = wrap(i - j, 2 * LONG);
    const float fx = frac(x), fy = frac(y);
    int si = i, sj = j; float along, across;
    if (m < LONG) { si = i - m; along = (m + fx) / LONG; across = fy; }
    else { const int o = 2 * LONG - 1 - m; sj = j - o; along = (o + fy) / LONG; across = fx; }
    Piece p;
    const float w = 1.0f / (n * 1.41421356f);
    p.edge = std::min(std::min(across, 1.0f - across), std::min(along, 1.0f - along) * LONG) * w;
    p.px = along * 2.0f - 1.0f; p.py = across * 2.0f - 1.0f;
    p.id = number(wrap(si + sj, 2 * n) + (m < LONG ? 0 : 400), wrap(si - sj, 2 * n) + 200);
    return p;
}

// Does its mask have heights of its own (A)?
inline bool hasHeights(const std::string& name) { return coastfinish::tile(name, 1).empty(); }

inline std::vector<unsigned char> mask(const std::string& name, int size) {
    if (auto plain = coastfinish::tile(name, size); !plain.empty()) {       // (greyscale: no joint, one piece)
        for (size_t i = 0; i < plain.size(); i += 4) { plain[i + 1] = 0; plain[i + 2] = 0; }
        return plain;
    }
    enum Kind { Brick, Ashlar, Blocks, Rubble, Field, Cobbles, Setts, Herring, Shingles } kind;
    if (name == "brick") kind = Brick; else if (name == "ashlar") kind = Ashlar; else if (name == "blocks") kind = Blocks;
    else if (name == "rubble") kind = Rubble; else if (name == "fieldstone") kind = Field; else if (name == "cobbles") kind = Cobbles;
    else if (name == "setts") kind = Setts; else if (name == "herringbone") kind = Herring; else if (name == "shingles") kind = Shingles;
    else return {};
    constexpr float tau = 6.2831853f;
    std::array<float, 13> even{};
    const int rows = kind == Brick ? 10 : kind == Blocks ? 4 : 6;
    for (int r = 0; r <= rows; r++) even[(size_t)r] = (float)r / rows;
    static const float courses[] = { 0.0f, 0.22f, 0.36f, 0.62f, 0.78f, 1.0f };
    std::vector<unsigned char> out((size_t)size * size * 4, 255);
    for (int j = 0; j < size; j++) for (int i = 0; i < size; i++) {
        const float u0 = (i + 0.5f) / size, v0 = (j + 0.5f) / size;
        // drawn by hand: every line wanders a little
        const float wob = kind == Rubble || kind == Field || kind == Cobbles ? 0.010f : kind == Setts ? 0.007f : 0.0035f;
        const float u = u0 + wob * (std::sin(tau * (v0 * 5.0f + 0.3f * std::sin(tau * u0 * 2.0f))) * 0.6f + cloud(u0, v0, 16));
        const float v = frac(v0 + wob * (std::sin(tau * (u0 * 4.0f + 0.2f)) * 0.6f + cloud(v0, u0, 14)) + 1.0f);
        const float grain = cloud(u0, v0, 48) * 0.07f + cloud(u0, v0, 20) * 0.08f + (hash(i, j) - 0.5f) * 0.02f;
        Piece p; float gap = 0.005f, bevel = 0.016f, light = 1.0f, joint = 0.0f, high = 1.0f;
        if (kind == Shingles) {
            // split shakes, each hanging a different length over the row below; its foot catches the light, the row's shadow under it
            int r = (int)std::floor(v * rows);
            Piece hung; bool found = false;
            for (int k = 1; k >= 0 && !found; k--) {                // (the row above's feet come down over this one)
                const int rr = wrap(r - k, rows); const float top = (float)rr / rows;
                const Piece q = coursed(u, top + 0.5f / rows, even.data(), rows, 7, 0.55f, 0.37f, 4);
                const float foot = 1.0f + (q.id - 0.35f) * 0.26f, down = v * rows - (float)(r - k);
                if (down < foot) { hung = q; hung.py = down / foot; hung.edge = std::min((1.0f - std::fabs(q.px)) * 0.07f, (foot - down) / rows); found = true; }
            }
            p = hung; gap = 0.0035f; bevel = 0.010f;
            const float line = p.px * 3.0f + p.id * 9.0f + 0.25f * std::sin(tau * (v0 * 3.0f + p.id));
            light += 0.075f * std::sin(tau * line) + 0.04f * std::sin(tau * (line * 2.7f + 0.3f)) + grain * 0.8f;
            light *= 0.66f + 0.42f * smooth(0.0f, 0.75f, p.py);      // (under the row above it's dark)
            if ((1.0f - p.py) / rows < 0.012f) light *= 1.12f;
            high = 0.25f + 0.62f * p.py + 0.13f * p.id + 0.03f * std::sin(tau * line);     // (each steps out over the next)
        } else {
            switch (kind) {
            case Brick:   p = coursed(u, v, even.data(), rows, 4, 0.10f, 0.5f, 1); gap = 0.0065f; bevel = 0.012f; break;
            case Ashlar:  p = coursed(u, v, courses, 5, 3, 0.55f, 0.43f, 2); gap = 0.0055f; bevel = 0.017f; break;
            case Blocks:  p = coursed(u, v, even.data(), rows, 2, 0.16f, 0.5f, 3); gap = 0.0055f; bevel = 0.020f; break;
            case Setts:   p = coursed(u, v, even.data(), rows, 6, 0.16f, 0.0f, 6); gap = 0.008f; bevel = 0.020f; break;
            case Rubble:  p = packed(u, v, 5, 6, 0.85f, 1); gap = 0.009f; bevel = 0.022f; break;
            case Field:   p = packed(u, v, 4, 8, 0.80f, 2); gap = 0.007f; bevel = 0.017f; break;
            case Cobbles: p = packed(u, v, 6, 7, 0.70f, 3); gap = 0.011f; bevel = 0.040f; break;
            default:      p = herringbone(u, v, 8, 4); gap = 0.0030f; bevel = 0.007f; break;
            }
            light += (p.id - 0.5f) * (kind == Herring ? 0.26f : 0.20f) + grain * (kind == Brick ? 1.5f : 1.15f);
            if (kind == Herring) {                                   // (the grain runs along each board)
                const float line = p.py * 1.6f + p.id * 7.0f + 0.18f * std::sin(tau * (p.px * 0.7f + p.id * 3.0f));
                light += 0.060f * std::sin(tau * line) + 0.035f * std::sin(tau * (line * 2.6f + 0.4f));
                high = 0.90f + 0.10f * p.id + 0.02f * std::sin(tau * line);
            } else {
                // painted from above: its top lighter, its foot darker; a stone's roundness by how far in
                const float round = kind == Cobbles ? 0.20f : kind == Rubble ? 0.12f : 0.06f;
                light += -p.py * round * 0.8f + smooth(gap, gap + 0.06f, p.edge) * round - round * 0.6f;
                // (its top rounded off as far in as it's round; no two stand out quite the same)
                const float dome = kind == Cobbles ? 0.075f : kind == Rubble ? 0.050f : kind == Field ? 0.035f : kind == Setts ? 0.030f : 0.014f;
                high = (kind == Brick || kind == Ashlar || kind == Blocks ? 0.84f : 0.72f) + 0.16f * p.id - 0.45f * (1.0f - smooth(gap, gap + dome, p.edge)) + grain * 0.35f;
                // a chip or a stroke here and there
                const float chip = cloud(frac(u0 + p.id), v0, 26);
                if (chip > 0.27f) light *= 0.90f; else if (chip < -0.30f) light *= 1.07f;
            }
        }
        // the joint, the worn edge: lit along the top and the left, shaded along the foot and the right
        joint = 1.0f - smooth(gap * 0.65f, gap * 1.25f, p.edge);
        if (p.edge < gap + bevel) {
            const float t = 1.0f - smooth(gap, gap + bevel, p.edge);
            const bool side = std::fabs(p.px) > std::fabs(p.py);
            const float to = kind == Herring || kind == Shingles ? -0.4f : side ? (p.px < 0 ? 0.6f : -0.7f) : (p.py < 0 ? 1.0f : -1.0f);
            light *= 1.0f + 0.17f * t * to;
        }
        light = light * (1.0f - joint) + joint * (0.52f + grain * 1.5f);
        unsigned char* o = &out[((size_t)j * size + i) * 4];
        o[0] = (unsigned char)std::clamp(LEVEL * light + 0.5f, 0.0f, 255.0f);
        o[1] = (unsigned char)(joint * 255.0f + 0.5f);
        o[2] = (unsigned char)(std::clamp(p.id, 0.0f, 1.0f) * 255.0f + 0.5f);
        o[3] = (unsigned char)(std::clamp(high * (1.0f - joint) + joint * 0.04f, 0.0f, 1.0f) * 255.0f + 0.5f);
    }
    return out;
}

// A material's colours on a mask. color: its own; joint: the mortar's or the gaps' (as lit as the
// stones: its darkness is in R already); accent: what some of the pieces are more or less like
inline void paint(std::vector<unsigned char>& px, glm::vec3 color, glm::vec3 joint, glm::vec3 accent) {
    for (size_t i = 0; i + 3 < px.size(); i += 4) {
        const float light = px[i] / LEVEL, g = px[i + 1] / 255.0f, id = px[i + 2] / 255.0f;
        const glm::vec3 c = glm::mix(glm::mix(color, accent, id * (0.35f + 0.65f * id)), joint, g) * light;
        for (int k = 0; k < 3; k++) px[i + (size_t)k] = (unsigned char)std::clamp(c[k] * 255.0f + 0.5f, 0.0f, 255.0f);
        px[i + 3] = 255;                                  // (a wall is solid)
    }
}
}
