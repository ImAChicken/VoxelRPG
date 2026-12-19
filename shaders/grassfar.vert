#version 330 core
// Distant grass: low cards over the whole land past the grass cards (Settings >
// Grass distant: Cards; OpenGLRenderer::drawGrassDistant). Eddie, 2026-12-07:
// "we need to render grass in the far chunks like with the trees with some low
// res cards in the distance. Since we have noise dictating placement and color,
// it should be very easy and cheap".
//
// Nothing kept on the CPU: each instance is a card, made here from its number.
// The draws are rings round the camera on a grid fixed in the world, its
// spacing doubling ring to ring (uFarStep), each a square annulus of cells
// (uRingIn .. uRingOut). Where a card stands and how tall: the world's height
// map (render/TerrainLight.h: the ground per cell, and in its second channel
// whether the cell's top is grass); its colour: the biome grass (paint.glsl
// grassAt), as the blades, cards and far land. Its picture: the grass cards'
// Kenney clumps, drawn by grasscard.frag.
//
// How many: so many a voxel squared falling as 1 / distance², the same number
// on screen near or far; each ring's grid is finer than that and keeps a share
// of its cards (the ring's spacing over the wanted one, squared), so there's no
// step where the spacing doubles. A card is as wide as the wanted spacing, as
// tall as the grass (a little taller far off, so the far meadows keep a soft
// edge against the sky). Fading in where the grass cards fade out, out at the
// far edge.

uniform mat4  uView, uProjection;
uniform vec3  uCamPos;
uniform float uGrassLift;        // the eye over the ground past standing height (voxels): the distances' vertical side
uniform float uTime;
uniform vec3  uWind;
uniform sampler2D uTerrainH;      // (terrainlight.glsl) r: the ground per cell; g: its top is grass (0 / 1)
uniform vec4  uTerrainMap;        // 1 / world width, 1 / world depth, cell size, 1 when the map is ready
uniform float uFarStep;           // this ring's grid (voxels)
uniform int   uRingIn, uRingOut;  // this ring: cells from the camera's, a square annulus
uniform vec3  uRingD;             // overlap start, full coverage, outer edge
uniform int   uCardsPer;          // cards a cell
uniform vec2  uFarSpacing;        // the wanted spacing at uFarSpacing.y voxels off is uFarSpacing.x (it grows with distance)
uniform vec4  uFarFade;           // fading in from .x to .y; out from .z to .w (voxels)
uniform float uGrassHeight;
uniform int   uCardLayers;
uniform int   uGroundPaint;
uniform vec3  uGrassTint;
uniform int   uPass;              // 0 all; 1 only over the voxel chunks (with the world); 2 only past them (in the far view's pass)
uniform usampler2D uNearMask;     // (passes 1, 2) the far view's chunks drawn from voxels: 1 near
uniform ivec2 uWorldChunks;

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
void nothing() {
    vPush = 0.0;
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
    vWorld = vec3(0.0); vNormal = vec3(0, 1, 0); vUV = vec2(0.0); vLayer = 0.0; vShade = 0.0; vDist = 0.0; vTone = 0.0;
    vRoot = vec3(0.0); vTip = vec3(0.0);
}

void main() {
    if (uTerrainMap.w < 0.5) { nothing(); return; }
    // the cell: the ring's square annulus counted out (two full bands, then the middle rows' two sides)
    int cell = gl_InstanceID / uCardsPer, k = gl_InstanceID % uCardsPer;
    int so = uRingOut * 2, si = uRingIn * 2, wb = uRingOut - uRingIn;
    ivec2 xy;
    if (cell < wb * so) xy = ivec2(cell % so, cell / so);
    else if (cell < 2 * wb * so) { int i = cell - wb * so; xy = ivec2(i % so, so - wb + i / so); }
    else { int i = cell - 2 * wb * so; int j = i % (2 * wb); xy = ivec2(j < wb ? j : j + si, wb + i / (2 * wb)); }
    ivec2 centre = ivec2(floor(uCamPos.xz / uFarStep));
    ivec2 w = centre + xy - uRingOut;
    vec2 ck = vec2(w) + vec2(float(k) * 1.618, float(k) * 2.414);
    vec2 p = (vec2(w) + 0.08 + 0.84 * vec2(hash12(ck), hash12(ck + 7.31))) * uFarStep;
    float d = length(vec2(length(p - uCamPos.xz), uGrassLift));   // (the eye's height over the ground counted: OpenGLRenderer grassLift)
    if (d < uRingD.x || d >= uRingD.z) { nothing(); return; }
    if (uPass != 0) {
        ivec2 c = ivec2(floor(p / 128.0));
        bool near = c.x >= 0 && c.y >= 0 && c.x < uWorldChunks.x && c.y < uWorldChunks.y && texelFetch(uNearMask, c, 0).r != 0u;
        if (near != (uPass == 1)) { nothing(); return; }
    }
    // how many: the wanted spacing grows with distance; this grid keeps its share
    float want = max(uFarStep, uFarSpacing.x * d / uFarSpacing.y);
    float share = (uFarStep / want) * (uFarStep / want);
    float fade = smoothstep(uFarFade.x, uFarFade.y, d) * (1.0 - smoothstep(uFarFade.z, uFarFade.w, d));
    vec2 hg = texture(uTerrainH, p * uTerrainMap.xy).rg;
    float grass = smoothstep(0.35, 0.75, hg.y);
    float r1 = hash12(ck + 3.7), r2 = hash12(ck + 11.9), r3 = hash12(ck + 5.3);
    float band = uRingD.x < uRingD.y ? smoothstep(uRingD.x, uRingD.y, d) : 1.0;
    if (uRingD.z < uFarFade.w) band *= 1.0 - smoothstep(0.9 * uRingD.z, uRingD.z, d);
    // Distance fades scale every surviving card, independent of density.
    float growth = sqrt(band * fade) * smoothstep(0.0, 0.20, share * grass - r1 * 0.80);
    if (growth <= 0.0) { nothing(); return; }
    // the card: as wide as the spacing it stands for, the same height distribution as the nearer cards
    float massHere = uGroundPaint == 1 ? paintMass(p) : 0.6;
    float H = growth * uGrassHeight * mix(0.48, 0.76, r2 * r2) * mix(0.85, 1.15, massHere);
    float W = growth * want * mix(0.9, 1.25, r3);
    float ground = hg.x - 1.0 - want * 0.06;                   // (sunk a little: the map is a cell's middle, the land between may rise)
    int v = gl_VertexID;                                        // a strip: 0 bottom-left, 1 bottom-right, 2 top-left, 3 top-right
    vec2 uv = vec2(float(v & 1), float(v >> 1));
    vec2 toCam = uCamPos.xz - p;
    toCam = length(toCam) > 1e-3 ? normalize(toCam) : vec2(0.0, 1.0);
    float yaw = (r2 - 0.5) * 0.7;
    vec2 fwd = vec2(cos(yaw) * toCam.x - sin(yaw) * toCam.y, sin(yaw) * toCam.x + cos(yaw) * toCam.y);
    vec2 right = vec2(-fwd.y, fwd.x);
    // the wind's slow gusts, as the cards near (no flutter this far)
    vec2 wd = uWind.xy;
    float along = dot(p, wd);
    float gust = 0.5 + 0.5 * sin(along * 0.045 - uTime * 1.6);
    float push = clamp(uWind.z * (0.3 + 0.7 * gust) * 0.25, 0.0, 0.6);
    vPush = push;
    vec2 sway = (length(wd) > 1e-3 ? normalize(wd) : vec2(0.0)) * push * H * 0.5 * uv.y;
    float steep = smoothstep(0.45, 0.92, normalize(uCamPos - vec3(p.x, ground, p.y)).y);
    sway -= toCam * H * 0.75 * steep * uv.y;
    vec3 pos = vec3(p.x + right.x * (uv.x - 0.5) * W + sway.x,
                    ground + uv.y * (H + 1.0 + want * 0.06),
                    p.y + right.y * (uv.x - 0.5) * W + sway.y);
    vWorld = pos;
    vNormal = vec3(0.0, 1.0, 0.0);
    vUV = vec2(uv.x, 1.0 - uv.y);
    vLayer = floor(hash12(ck + 19.7) * float(uCardLayers));
    vShade = 1.0;
    vDist = length(pos - uCamPos);
    vTone = 0.5;
    // its colours (only for the corners a triangle takes its flat values from: 2 and 3)
    vRoot = vec3(0.0); vTip = vec3(0.0);
    if (v >= 2) {
        if (uGroundPaint == 1) {
            Grass g = grassAt(p);
            float tone = step(hash12(ck + 23.1), g.drift * 0.7 + 0.15);
            vRoot = grassGround(g) * mix(0.86, 0.94, tone);
            vTip = grassTip(g, tone);
        } else {
            vRoot = uGrassTint * 0.8;
            vTip = uGrassTint * vec3(1.25, 1.2, 0.85);
        }
    }
    gl_Position = uProjection * uView * vec4(pos, 1.0);
}
