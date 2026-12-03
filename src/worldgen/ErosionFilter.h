/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#pragma once
// ══════════════════════════════════════════════════════════
// ErosionFilter — erosion's look as a filter on any height function
// ══════════════════════════════════════════════════════════
// A C++ port of Rune Skovbo Johansen's "Advanced Terrain Erosion Filter"
// (Shadertoy wXcfWn; blog.runevision.com/2026/03/fast-and-gorgeous-
// erosion-filter.html), whose code he released under the Mozilla Public
// License 2.0; ported from the Rust/WGSL port in the bevy_erosion_filter
// crate (Korbin de Man, MPL-2.0), which keeps Rune's parameters and
// defaults. The gradient noise and hash are Inigo Quilez's (MIT). This
// file stays under the MPL 2.0 (the rest of the game isn't affected).
//
// What it does: no water is simulated. Per point, from the height and its
// slope, each octave lays stripes down the slope (gullies and ridges
// between), in cells with a random pivot each, blended smoothly with their
// neighbours ("Phacelle noise"); the next octave, half the size, runs
// down the slopes the last one made, so the gullies branch. Where the land
// is flat (peaks, valley floors) the stripes fade toward a "fade target"
// (-1 a valley's crease, +1 a peak's ridge), so peaks stay sharp and
// floors clean. Local: any point on its own, so chunks need no neighbours.
//
// Units: x, y and height in the same unit (the slope is dh/dx); `scale`
// is the biggest gullies' size in that unit. (Claude, 2026-12-02)
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

namespace erosion {

// ── Inigo Quilez's hash and gradient noise (MIT) ──────────
inline glm::vec2 hash2(glm::vec2 x) {
    const glm::vec2 k(0.3183099f, 0.3678794f);
    x = x * k + glm::vec2(k.y, k.x);
    const float s = glm::fract(x.x * x.y * (x.x + x.y));
    return -1.0f + 2.0f * glm::fract(16.0f * k * s);
}
// value, d/dx, d/dy
inline glm::vec3 noised(glm::vec2 p) {
    const glm::vec2 i = glm::floor(p), f = glm::fract(p);
    const glm::vec2 u = f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f);
    const glm::vec2 du = 30.0f * f * f * (f * (f - 2.0f) + 1.0f);
    const glm::vec2 ga = hash2(i), gb = hash2(i + glm::vec2(1, 0)), gc = hash2(i + glm::vec2(0, 1)), gd = hash2(i + glm::vec2(1, 1));
    const float va = glm::dot(ga, f), vb = glm::dot(gb, f - glm::vec2(1, 0)), vc = glm::dot(gc, f - glm::vec2(0, 1)), vd = glm::dot(gd, f - glm::vec2(1, 1));
    const float v = va + u.x * (vb - va) + u.y * (vc - va) + u.x * u.y * (va - vb - vc + vd);
    const glm::vec2 d = ga + u.x * (gb - ga) + u.y * (gc - ga) + u.x * u.y * (ga - gb - gc + gd)
                      + du * (glm::vec2(u.y, u.x) * (va - vb - vc + vd) + glm::vec2(vb, vc) - va);
    return { v, d.x, d.y };
}

// ── Helpers ───────────────────────────────────────────────
inline float clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }
inline float powInv(float t, float power) { return 1.0f - std::pow(1.0f - clamp01(t), power); }
inline float easeOut(float t) { const float v = 1.0f - clamp01(t); return 1.0f - v * v; }
inline float smoothStart(float t, float smoothing) { return t >= smoothing ? t - 0.5f * smoothing : 0.5f * t * t / smoothing; }
inline glm::vec2 safeNormalize(glm::vec2 n) { const float l = glm::length(n); return std::fabs(l) > 1e-10f ? n / l : n; }
inline float sgn(float v) { return v > 0.0f ? 1.0f : v < 0.0f ? -1.0f : 0.0f; }

// ── Phacelle noise (Rune Skovbo Johansen) ─────────────────
// Stripes across normDir at freq cycles a cell, blended over the 4 x 4
// cells round p (each cell's pivot jittered). Returns (cos wave, sin wave,
// side direction * freq * 2 pi): the sine times that direction is about the
// cosine's slope
inline glm::vec4 phacelle(glm::vec2 p, glm::vec2 normDir, float freq, float offsetCycles, float normalization) {
    constexpr float TAU = 6.2831853f;
    const glm::vec2 side = glm::vec2(-normDir.y, normDir.x) * freq * TAU;
    const float offset = offsetCycles * TAU;
    const glm::vec2 pi = glm::floor(p), pf = glm::fract(p);
    glm::vec2 phaseDir(0.0f);
    float weightSum = 0.0f;
    for (int i = -1; i <= 2; i++)
        for (int j = -1; j <= 2; j++) {
            const glm::vec2 g((float)i, (float)j);
            const glm::vec2 v = pf - g - hash2(pi + g) * 0.5f;
            // (a cell farther than 1.5 weighs nothing: exp(-2 d^2) - 0.01111 is below 0
            // past d^2 = 2.2499, so it's skipped before the exp, cos and sin; the same
            // sum, about half the work. VoxelRPG, Claude 2026-12-03)
            const float d2 = glm::dot(v, v);
            if (d2 >= 2.26f) continue;
            const float w = std::max(0.0f, std::exp(-d2 * 2.0f) - 0.01111f);
            if (w <= 0.0f) continue;
            weightSum += w;
            const float wave = glm::dot(v, side) + offset;
            phaseDir += glm::vec2(std::cos(wave), std::sin(wave)) * w;
        }
    const glm::vec2 interp = phaseDir / weightSum;
    const float mag = std::max(1.0f - normalization, glm::length(interp));
    const glm::vec2 n = interp / mag;
    return { n.x, n.y, side.x, side.y };
}

// ── The filter ────────────────────────────────────────────
struct Params {
    float scale = 0.15f;          // the biggest gullies (in the height's units)
    float strength = 0.22f;       // how deep, for their size
    float gullyWeight = 0.5f;     // gullies' share (vs the fade target): lower keeps peaks pointy
    float detail = 1.5f;          // how far fine gullies reach onto gentle slopes (lower: steep only)
    glm::vec4 rounding{ 0.1f, 0.0f, 0.1f, 2.0f };   // ridges', creases', the input's rounding; per octave
    glm::vec4 onset{ 1.25f, 1.25f, 2.8f, 1.5f };    // how steep before gullies start (input, octaves, ridge map x2)
    glm::vec2 assumedSlope{ 0.7f, 1.0f };            // pretend the input slopes this much (and how fully)
    float cellScale = 0.7f;       // stripes a cell
    float normalization = 0.5f;   // waves normalised above this length (no loops or spikes)
    int octaves = 5;
    float lacunarity = 2.0f, gain = 0.5f;
};
struct Result {
    glm::vec3 delta{ 0.0f };      // add to (height, d/dx, d/dy)
    float magnitude = 0.0f;       // the most it could move
    float ridgeMap = 0.0f;        // ridges +, creases - (drainage lines at the creases)
};
// p: where; base: (height, d/dx, d/dy); fadeTarget: -1 valley .. +1 peak
inline Result filter(glm::vec2 p, glm::vec3 base, float fadeTarget, const Params& P = Params()) {
    float strength = P.strength * P.scale;
    float fade = std::clamp(fadeTarget, -1.0f, 1.0f);
    glm::vec3 hs = base;
    float freq = 1.0f / (P.scale * P.cellScale);
    const glm::vec2 slope(hs.y, hs.z);
    const float slopeLen = std::max(1e-10f, glm::length(slope));
    float magnitude = 0.0f, roundingMult = 1.0f;
    const float roundingIn = (P.rounding.y + (P.rounding.x - P.rounding.y) * clamp01(fade + 0.5f)) * P.rounding.z;
    float mask = easeOut(smoothStart(slopeLen * P.onset.x, roundingIn * P.onset.x));
    float ridgeMask = easeOut(slopeLen * P.onset.z), ridgeFade = fade;
    glm::vec2 gully = slope + (slope / slopeLen * P.assumedSlope.x - slope) * P.assumedSlope.y;
    for (int o = 0; o < P.octaves; o++) {
        const glm::vec4 ph = phacelle(p * freq, safeNormalize(gully), P.cellScale, 0.25f, P.normalization);
        const glm::vec2 zw = glm::vec2(ph.z, ph.w) * -freq;
        const float sloping = std::fabs(ph.y);
        gully += sgn(ph.y) * zw * strength * P.gullyWeight;             // (straight gullies: the sine's sign)
        const glm::vec3 oct(ph.x, ph.y * zw.x, ph.y * zw.y);
        const glm::vec3 faded = glm::vec3(fade, 0, 0) + (oct * P.gullyWeight - glm::vec3(fade, 0, 0)) * mask;
        hs += faded * strength;
        magnitude += strength;
        fade = faded.x;
        const float roundingOct = (P.rounding.y + (P.rounding.x - P.rounding.y) * clamp01(ph.x + 0.5f)) * roundingMult;
        mask = powInv(mask, P.detail) * easeOut(smoothStart(sloping * P.onset.y, roundingOct * P.onset.y));
        ridgeFade = ridgeFade + (oct.x - ridgeFade) * ridgeMask;
        ridgeMask *= easeOut(sloping * P.onset.w);
        strength *= P.gain;
        freq *= P.lacunarity;
        roundingMult *= P.rounding.w;
    }
    Result r;
    r.delta = hs - base;
    r.magnitude = magnitude;
    r.ridgeMap = ridgeFade * (1.0f - ridgeMask);
    return r;
}

} // namespace erosion
