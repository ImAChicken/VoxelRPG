#version 330 core
// Grass cards: a ring of grass clumps past the blades (Settings > Grass far:
// Cards; render/GrassField.h gGrassFar, OpenGLRenderer::drawGrass). No
// vertices kept: each instance is a card, made here from its number. The
// instance picks a cell of the coarse map round the camera (a cell every few
// voxels) and a card in it; the card stands on the ground there, turned to
// the camera about the up axis, its top swaying with the wind. Coming in
// where the blades thin out, the cards thin in (fewer, shorter); toward the
// ring's far edge they thin out again, and past it the painted ground carries
// on. Its picture: Kenney's grass clumps (data/textures/grass_cards.png,
// tools/gen_grass_cards.py), white to grey, coloured here like the blades.

uniform mat4  uView, uProjection;
uniform vec3  uCamPos;
uniform float uGrassLift;        // the eye over the ground past standing height (voxels): the distances' vertical side
uniform float uTime;
uniform vec3  uWind;              // way x, z, strength (render/Wind.h)
uniform sampler2D uCardMap;       // per cell: top, flags (1 grass, 2 under leaves, 4 x plant, 128 sparse), the cell's x, z
uniform int   uCardN;             // the map's width (cells)
uniform ivec2 uCardCentre;        // the camera's cell
uniform int   uCardStep;          // voxels a cell
uniform int   uCardCells;         // cells round the camera drawn
uniform int   uCardsPer;          // cards a cell
uniform vec2  uCardInner;         // fading in between these distances (voxels: where the blades thin out)
uniform vec2  uCardOuter;         // fading out between these
uniform float uGrassHeight;       // the blades' height (voxels): a card a little taller
uniform int   uCardLayers;
uniform int   uGroundPaint;       // Settings > Ground look: 1 the painted palette (shaders/paint.glsl)
uniform vec3  uGrassTint;         // (textured: the grass block's colour)

out vec3  vWorld;
out vec3  vNormal;
out vec2  vUV;
flat out float vLayer;
out float vShade;
out float vDist;
out float vTone;
out float vPush;
flat out vec3 vRoot;
flat out vec3 vTip;
#include "paint.glsl"

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float vnoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash12(i), hash12(i + vec2(1, 0)), f.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), f.x), f.y);
}
vec4 cellAt(ivec2 w) {
    vec4 c = texelFetch(uCardMap, ivec2(((w.x % uCardN) + uCardN) % uCardN, ((w.y % uCardN) + uCardN) % uCardN), 0);
    return (c.z == float(w.x) && c.w == float(w.y)) ? c : vec4(0.0);
}
void nothing() {
    vPush = 0.0;
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vWorld = vec3(0.0); vNormal = vec3(0, 1, 0); vUV = vec2(0.0); vLayer = 0.0; vShade = 0.0; vDist = 0.0; vTone = 0.0;
    vRoot = vec3(0.0); vTip = vec3(0.0);
}

void main() {
    int side = uCardCells * 2;
    int cell = gl_InstanceID / uCardsPer, k = gl_InstanceID % uCardsPer;
    ivec2 cc = uCardCentre + ivec2(cell % side, cell / side) - uCardCells;
    vec4 c = cellAt(cc);
    if (mod(c.y, 2.0) < 0.5) { nothing(); return; }            // (no grass here)
    int plant = int(floor(mod(c.y, 128.0) / 4.0 + 0.01));
    bool sparse = mod(c.y, 256.0) >= 128.0;                   // (leaf litter: a few poking through)
    if (plant == 1 || plant == 2) { nothing(); return; }        // (placed grass: its own sprite or blades)
    float st = float(uCardStep);
    vec2 ck = vec2(cc) + vec2(float(k) * 1.618, float(k) * 2.414);
    vec2 p = (vec2(cc) + 0.08 + 0.84 * vec2(hash12(ck), hash12(ck + 7.31))) * st;
    float d = length(vec2(length(p - uCamPos.xz), uGrassLift));   // (the eye's height over the ground counted: OpenGLRenderer grassLift)
    // Each clump uses the whole transition. Short starts earlier so the
    // blades are still dense while the cards are small.
    float start = min(uCardInner.x, uCardInner.y - 36.0);
    float fade = smoothstep(start, uCardInner.y, d) * (1.0 - smoothstep(uCardOuter.x, uCardOuter.y, d));
    float r1 = hash12(ck + 3.7), r2 = hash12(ck + 11.9), r3 = hash12(ck + 5.3);
    // Sparse placement depends only on the cell, never on camera distance.
    float growth = sparse && r1 >= 0.35 ? 0.0 : sqrt(fade);
    if (growth <= 0.0) { nothing(); return; }
    // the ground: the cells round it blended (a neighbour a step away not counted)
    vec2 q = p / st - 0.5;
    ivec2 b = ivec2(floor(q));
    vec2 f = q - vec2(b);
    float hs[4]; float own = c.x;
    for (int i = 0; i < 4; i++) {
        vec4 n = cellAt(b + ivec2(i & 1, i >> 1));
        hs[i] = (n.z == 0.0 && n.w == 0.0) || abs(n.x - own) > 4.5 ? own : n.x;   // (cells are 3 apart: a slope steps a few between them)
    }
    float ground = mix(mix(hs[0], hs[1], f.x), mix(hs[2], hs[3], f.x), f.y);
    // Match the outer blades (0.45..1.0 times 0.75), keeping clumps wide.
    float massHere = uGroundPaint == 1 ? paintMass(p) : 0.6;
    float H = growth * uGrassHeight * mix(0.48, 0.76, r2 * r2) * mix(0.85, 1.15, massHere);
    float W = growth * st * mix(0.8, 1.1, r3);
    int v = gl_VertexID;                                        // a strip: 0 bottom-left, 1 bottom-right, 2 top-left, 3 top-right
    vec2 uv = vec2(float(v & 1), float(v >> 1));
    vec2 toCam = uCamPos.xz - p;
    toCam = length(toCam) > 1e-3 ? normalize(toCam) : vec2(0.0, 1.0);
    float yaw = (r2 - 0.5) * 0.7;                               // (not all square on: a little each way)
    vec2 fwd = vec2(cos(yaw) * toCam.x - sin(yaw) * toCam.y, sin(yaw) * toCam.x + cos(yaw) * toCam.y);
    vec2 right = vec2(-fwd.y, fwd.x);
    // the wind: the same gusts the blades have, the card's top pushed downwind
    vec2 wd = uWind.xy;
    float along = dot(p, wd);
    float gust = 0.5 + 0.5 * sin(along * 0.045 - uTime * 1.6) * (0.6 + 0.4 * sin(along * 0.013 + p.x * 0.007 - uTime * 0.4));
    float flutter = 0.7 + 0.3 * sin(uTime * (2.4 + uWind.z * 2.0) + r1 * 6.2832);
    float push = clamp(uWind.z * (0.3 + 0.7 * gust) * flutter * 0.3, 0.0, 0.7);
    vPush = push;
    vec2 sway = (length(wd) > 1e-3 ? normalize(wd) : vec2(0.0)) * push * H * 0.5 * uv.y;
    // looking down on it: tipped back away from the eye, so it isn't edge-on from above
    float steep = smoothstep(0.45, 0.92, normalize(uCamPos - vec3(p.x, ground, p.y)).y);
    sway -= toCam * H * 0.75 * steep * uv.y;
    vec3 pos = vec3(p.x + right.x * (uv.x - 0.5) * W + sway.x,
                    ground - 0.5 + uv.y * (H + 0.5) - length(sway) * 0.3 * uv.y,
                    p.y + right.y * (uv.x - 0.5) * W + sway.y);
    vWorld = pos;
    // lit as one soft mass, as the blades
    float nx = vnoise(p * 0.15) - 0.5, nz = vnoise(p * 0.15 + 17.0) - 0.5;
    vNormal = normalize(vec3(nx * 0.8, 1.0, nz * 0.8));
    vUV = vec2(uv.x, 1.0 - uv.y);                               // (the picture's top row at the card's top)
    vLayer = floor(hash12(ck + 19.7) * float(uCardLayers));
    vShade = mod(floor(c.y / 2.0), 2.0) > 0.5 ? 0.85 : 1.0;   // (under leaves: the shadow already darkens it; much more and the blades vanish into the ground)
    vDist = length(pos - uCamPos);
    vTone = vnoise(p * 0.09 + 31.0) * 0.7 + vnoise(p * 0.6) * 0.3;
    if (uGroundPaint == 1) {
        Grass g = grassAt(p);                                     // (paint.glsl: the colours gathered once)
        float tone = step(hash12(ck + 23.1), g.drift * 0.7 + 0.15);
        vRoot = grassGround(g) * mix(0.86, 0.94, tone);           // (near the ground's own: a card's foot must not draw a line)
        vTip = grassTip(g, tone);
    } else {
        vRoot = uGrassTint * 0.8;
        vTip = uGrassTint * vec3(1.25, 1.2, 0.85);
    }
    gl_Position = uProjection * uView * vec4(pos, 1.0);
}
