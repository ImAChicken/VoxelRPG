#version 330 core
// Grass blades round the camera (render/GrassField.h; Settings > Grass).
// No vertices kept anywhere: each instance is a blade, made here from its
// number. The instance picks a voxel column in one of the tiles round the camera
// and a blade in it; the map says where the grass block's top is and
// whether blades grow there. A blade is 5 points (a strip: two at the root,
// two halfway, the tip), tapering, leaning its own way and with the wind.
// Near, every blade a voxel has; further, fewer; past the reach, none.

uniform mat4  uView, uProjection;
uniform vec3  uCamPos;
uniform float uGrassLift;        // the eye over the ground past standing height (voxels): the distances' vertical side
uniform float uTime;
uniform vec3  uWind;              // way x, z, strength (render/Wind.h)
uniform sampler2D uGrassMap;      // per column: top, flags (1 blades, 2 under leaves), its world x, z
uniform int   uGrassN;
uniform ivec2 uGrassCentre;
uniform int   uGrassStep;         // voxels a cell of this map (1 near, 2 the mid map: render/GrassField.h)
uniform isamplerBuffer uTiles;    // the tiles drawn (their corners: world cells), from uTileFirst on (OpenGLRenderer::drawGrass)
uniform int   uTileFirst, uTileSize;
uniform int   uRingKind;          // 0 the near map: inside the circle; 1 the mid map: outside it
uniform float uNearR;             // the circle (voxels)
uniform int   uMidStep;           // the mid map's cell (voxels): a voxel's side of the circle is its mid cell's
uniform int   uGrassPer;          // instances a cell (the most blades a cell of this ring can have)
uniform float uGrassDens;         // blades a voxel near
uniform float uGrassD0;           // that many out to here (voxels); then fewer as the square of the distance, each wider
uniform float uGrassDensMin;      // never fewer than this a voxel (before the fade at the reach)
uniform float uGrassReach;        // none past here (voxels), thinning from 0.8 of it
uniform float uGrassHeight;       // their height, at most (voxels)

out vec3  vWorld;
out vec3  vNormal;
out float vT;                     // 0 the root .. 1 the tip
out float vShade;                 // 1 open, lower under leaves
out float vDist;
out float vTone;                  // which green (noise)
out float vPush;                  // how far the wind has it over
flat out float vDot;              // 1: a flower's petal blob (a camera-facing quad), not a blade
out vec2  vUV;                    // across the blob (-1 .. 1)
uniform float uPlantReach;        // placed grass and flowers drawn here this near (0: their sprites; Settings > Plants up close)
flat out vec3 vRoot;              // the blade's colour at its root (the painted ground's own there) and tip
flat out vec3 vTip;
uniform int  uGroundPaint;        // Settings > Ground look: 1 the painted palette (shaders/paint.glsl)
uniform vec3 uGrassTint;          // (textured: the grass block's colour)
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
vec4 colAt(ivec2 w) {
    vec4 c = texelFetch(uGrassMap, ivec2(((w.x % uGrassN) + uGrassN) % uGrassN, ((w.y % uGrassN) + uGrassN) % uGrassN), 0);
    return (c.z == float(w.x) && c.w == float(w.y)) ? c : vec4(0.0);
}

void nothing() { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vWorld = vec3(0.0); vNormal = vec3(0, 1, 0); vT = 0.0; vShade = 0.0; vDist = 0.0; vTone = 0.0; vPush = 0.0; vRoot = vec3(0.0); vTip = vec3(0.0); vDot = 0.0; vUV = vec2(0.0); }

void main() {
    // the cell: its tile (a list kept for this draw) and the cell in it
    int cell = gl_InstanceID / uGrassPer, k = gl_InstanceID % uGrassPer;
    int tt = uTileSize * uTileSize;
    ivec2 w = texelFetch(uTiles, uTileFirst + cell / tt).xy + ivec2((cell % tt) % uTileSize, (cell % tt) / uTileSize);
    float st = float(uGrassStep);
    vec2 cellMid = (vec2(w) + 0.5) * st;
    // which side of the circle: the mid cell's middle decides, for both maps
    ivec2 mc = uRingKind == 0 ? ivec2(floor(vec2(w) / float(uMidStep))) : w;
    float mapDistance = length(vec2(length((vec2(mc) + 0.5) * float(uMidStep) - uCamPos.xz), uGrassLift));
    float mid = smoothstep(uNearR - 8.0, uNearR, mapDistance);
    float mapWeight = uRingKind == 0 ? 1.0 - mid : mid;
    if (mapWeight <= 0.0) { nothing(); return; }
    float d = length(vec2(length(cellMid - uCamPos.xz), uGrassLift));   // (the eye's height over the ground counted: OpenGLRenderer grassLift)
    // how many here: all of them near, then fewer as the square of the distance
    // (each wider: the same cover on screen), a floor, thinning out at the reach;
    // thicker on the sunny swells of the ground's masses, thinner in the troughs
    float massHere = uGroundPaint == 1 ? paintMass(cellMid) : 0.6;
    // (as the distance to the power 1.5, past uGrassD0: gentler than the square, so the
    // field a few steps ahead looks like the one underfoot; Eddie: "The terrain a few feet
    // ahead looks completely different")
    float dens = max(uGrassDens * min(1.0, pow(uGrassD0 / max(d, 1.0), 1.5)), uGrassDensMin);
    float widen = clamp(sqrt(uGrassDens / dens), 1.0, 3.0);
    float keep = dens * st * st * (1.0 - smoothstep(uGrassReach * 0.8, uGrassReach, d)) * mix(0.7, 1.0, massHere);
    vec4 c = colAt(w);
    if (mod(c.y, 2.0) < 0.5) { nothing(); return; }
    // a placed plant in the column (render/GrassField.h): grass drawn as more,
    // taller blades; a flower as three petal blobs over the blades; thinning out
    // across the last fifth of the reach as its sprite comes back (the mid map: a plant on any of its cell's columns)
    int plant = int(floor(mod(c.y, 128.0) / 4.0 + 0.01));
    bool sparse = mod(c.y, 256.0) >= 128.0;                   // (leaf litter: a few poking through)
    float plantH = floor(c.y / 256.0 + 0.01);                 // the placed plant's height (voxels: its sprite's stack)
    // Enlarge placed plants only, inside even the shortest sprite transition.
    float closePlant = 1.0 - smoothstep(8.0, 48.0, d);
    float pf = uPlantReach > 0.0 ? 1.0 - smoothstep(uPlantReach * 0.8, uPlantReach, d) : 0.0;
    if ((plant == 1 || plant == 2) && pf <= 0.0) { nothing(); return; }   // (its sprite draws it: no blades under placed grass)
    bool flower = plant >= 3 && pf > 0.0 && k < (uGrassStep == 1 ? 3 : 2);
    if (sparse) keep *= 0.3;
    if (plant == 1 || plant == 2 || flower) keep = float(uGrassPer);       // (every blade a placed tuft has)
    // A coarse cell enumerates the same four one-voxel patches as the
    // detailed map. Rotate the order per patch to avoid a visible lattice.
    bool field = plant == 0;
    int rotation = int(4.0 * hash12(vec2(mc) + 41.0));
    int slot = uRingKind == 0 ? ((w.x & 1) + 2 * (w.y & 1)) : ((k + rotation) & 3);
    ivec2 anchor = mc * 2 + ivec2(slot & 1, slot >> 1);
    int blade = uRingKind == 0 ? k : k / 4;
    vec2 seed = field ? vec2(anchor) : vec2(w) * st;
    vec2 wk = seed + float(field ? blade : k) * vec2(1.618, 2.414);
    // Ease the last blade through its stable density threshold.
    float rank = float(k) + 0.1 + 0.8 * hash12(vec2(w) + 91.7);
    if (field) {
        // Both maps compare the same ordered rank with blades per four voxels.
        rank = float(4 * blade + ((slot - rotation + 4) & 3)) + 0.2 + 0.6 * hash12(vec2(mc) + 91.7);
        keep *= 4.0 / (st * st);
    }
    float growth = smoothstep(-0.2, 0.2, keep - rank);
    // Preserve tip height while the two maps exchange coverage.
    growth *= field ? 1.0 : sqrt(mapWeight);
    // Tufts used to start at full width the instant they entered plant reach.
    if (plant == 1 || plant == 2) growth *= sqrt(pf);
    if (growth <= 0.0) { nothing(); return; }
    // where in the cell, and the ground there: the cells' tops round it,
    // blended (the drawn ground's skin runs smooth between them), a
    // neighbour that's a ledge away not counted
    vec2 p = (vec2(w) + 0.06 + 0.88 * vec2(hash12(wk), hash12(wk + 7.31))) * st;
    if (field) p = seed + 0.06 + 0.88 * vec2(hash12(wk), hash12(wk + 7.31));
    // placed grass: a tight clump round the voxel's middle (the far sprite's tuft), not spread over it
    // (the sprites are 3 voxels wide: a clump about that wide, thicker in the middle)
    if ((plant == 1 || plant == 2) && uGrassStep == 1) {
        vec2 o = vec2(hash12(wk), hash12(wk + 7.31)) - 0.5;
        p = vec2(w) + 0.5 + o * (0.6 + 1.8 * hash12(wk + 41.3));
    }
    vec2 q = p / st - 0.5;
    ivec2 b = ivec2(floor(q));
    vec2 f = q - vec2(b);
    float hs[4]; float own = c.x;
    float ledge = uGrassStep == 1 ? 1.5 : 1.6 * st;         // (a single voxel's step is the smooth slope: blended; two, a ledge)
    for (int i = 0; i < 4; i++) {
        vec4 n = colAt(b + ivec2(i & 1, i >> 1));
        hs[i] = (n.z == 0.0 && n.w == 0.0) || abs(n.x - own) > ledge ? own : n.x;
    }
    float ground = mix(mix(hs[0], hs[1], f.x), mix(hs[2], hs[3], f.x), f.y);
    // the blade: its height, its way across, its own lean
    float r1 = hash12(wk + 3.7), r2 = hash12(wk + 11.9), r3 = hash12(wk + 5.3);
    float H = uGrassHeight * mix(0.45, 1.0, r1) * mix(1.0, 0.75, smoothstep(uGrassReach * 0.5, uGrassReach, d))
            * mix(0.8, 1.15, massHere);
    // placed grass as tall as its sprite (its stack of voxels), the middle blades the tallest
    if (plant == 1 || plant == 2) {
        float tuftH = max(plantH, plant == 2 ? 3.0 : 1.5) * mix(0.55, 1.05, r1) * (1.0 - 0.35 * length(p - (vec2(w) + 0.5) * st));
        H = mix(H, max(tuftH, H) * (1.0 + 0.25 * closePlant), pf);
    }
    H *= growth;
    float yaw = r2 * 6.2832;
    vec2 across = vec2(cos(yaw), sin(yaw));
    // Keep the short blades readable when walking parallel to their plane.
    vec2 eyeXZ = uCamPos.xz - p;
    if (field && dot(eyeXZ, eyeXZ) > 0.001) {
        vec2 right = normalize(vec2(-eyeXZ.y, eyeXZ.x));
        across = normalize(right + across * 0.65);
    }
    vec2 lean = vec2(cos(yaw + 1.5708), sin(yaw + 1.5708)) * (r3 - 0.5) * 0.5;
    // the wind: gusts rolling across the land downwind, each blade its own flutter
    vec2 wd = uWind.xy;
    float along = dot(p, wd);
    float gust = 0.5 + 0.5 * sin(along * 0.045 - uTime * 1.6) * (0.6 + 0.4 * sin(along * 0.013 + p.x * 0.007 - uTime * 0.4));
    float flutter = 0.7 + 0.3 * sin(uTime * (2.4 + uWind.z * 2.0) + r1 * 6.2832);
    float push = clamp(uWind.z * (0.3 + 0.7 * gust) * flutter * 0.35 * (mod(floor(c.y / 2.0), 2.0) > 0.5 ? 0.4 : 1.0), 0.0, 0.9);
    vDot = 0.0; vUV = vec2(0.0);
    if (flower) {
        // a petal blob on its stem's height, facing the camera, swaying with the blades
        int v = gl_VertexID;
        vec2 cq = v == 0 ? vec2(-1, -1) : v == 1 ? vec2(1, -1) : v == 2 ? vec2(-1, 1) : vec2(1, 1);
        float hgt = max(uGrassHeight * mix(1.0, 1.35, r1), plantH * mix(0.8, 1.0, r1)) * (k == 0 ? 1.0 : 0.85);
        hgt *= 1.0 + 0.20 * closePlant;
        vec3 head = vec3(p.x, ground - 0.04 + hgt, p.y);
        head.xz += (lean + (length(wd) > 1e-3 ? normalize(wd) : vec2(0.0)) * push) * hgt * 0.35;
        vec3 toCam = normalize(uCamPos - head);
        vec3 right = normalize(cross(vec3(0.0, 1.0, 0.0), toCam));
        vec3 up = normalize(cross(toCam, right));
        float size = 0.42 * (1.0 + 0.30 * closePlant) * sqrt(mapWeight) * pf * mix(0.85, 1.15, r3);
        vec3 pos = head + (right * cq.x + up * cq.y) * size;
        vDot = 1.0; vUV = cq;
        vec3 fc = PAINT_FLOWER[min(plant - 3, 7)];
        vRoot = fc; vTip = fc;
        vWorld = pos; vNormal = normalize(vec3(0.0, 1.0, 0.0) + toCam * 0.4); vT = 1.0;
        vShade = mod(floor(c.y / 2.0), 2.0) > 0.5 ? 0.85 : 1.0;   // (under leaves: the shadow already darkens it; much more and the blades vanish into the ground)
        vDist = length(pos - uCamPos); vTone = 0.5; vPush = 0.0;
        gl_Position = uProjection * uView * vec4(pos, 1.0);
        return;
    }
    // the point: two at the root, two halfway, the tip
    int v = gl_VertexID;
    float t = v < 2 ? 0.0 : v < 4 ? 0.55 : 1.0;
    float s = v == 4 ? 0.0 : ((v & 1) == 0 ? -1.0 : 1.0);
    float width = growth * 0.17 * widen * (plant == 1 || plant == 2 ? 1.0 + 0.12 * min(plantH, 5.0) * pf + 0.18 * closePlant : 1.0) * (1.0 - t * 0.85);   // (a tall tuft's blades broader)
    if (field) width *= sqrt(mapWeight);
    // bent as an arc, its length kept: the lean and the wind tip it over by
    // an angle (at most about 60 degrees), more toward the tip
    vec2 tilt = lean + (length(wd) > 1e-3 ? normalize(wd) : vec2(0.0)) * push;
    // looking down on it: an upright blade is edge-on (gone, from straight above), so the steeper
    // the look the more it lies over, face up (Eddie: "grass does not render looking straight down")
    vec3 toEye = normalize(uCamPos - vec3(p.x, ground, p.y));
    float steep = smoothstep(0.45, 0.92, toEye.y);
    tilt += vec2(-across.y, across.x) * (r3 > 0.5 ? 1.0 : -1.0) * steep * 0.95;
    float ang = min(length(tilt), 1.05) * t;
    vec2 way = length(tilt) > 1e-4 ? normalize(tilt) : vec2(1.0, 0.0);
    vec2 bend = way * sin(ang) * t * H;
    float up = cos(ang) * t * H;
    vec3 pos = vec3(p.x + across.x * s * width + bend.x, ground - 0.04 + up, p.y + across.y * s * width + bend.y);
    vWorld = pos;
    // the light: one soft mass (the field's own slow noise, not each blade's face)
    float nx = vnoise(p * 0.15) - 0.5, nz = vnoise(p * 0.15 + 17.0) - 0.5;
    vNormal = normalize(vec3(nx * 0.8 + bend.x * 0.6, 1.0, nz * 0.8 + bend.y * 0.6));
    vT = t;
    vShade = mod(floor(c.y / 2.0), 2.0) > 0.5 ? 0.85 : 1.0;   // (under leaves: the shadow already darkens it; much more and the blades vanish into the ground)
    vDist = length(pos - uCamPos);
    vTone = vnoise(p * 0.09 + 31.0) * 0.7 + vnoise(p * 0.6) * 0.3;
    // its colours: the ground's at the root; at the tip one of two tones, the
    // cool one more likely in the cool drifts (paint.glsl), pale teal in the blue areas
    // (the grass's colours gathered once: paint.glsl grassAt)
    vec3 groundCol;
    if (uGroundPaint == 1) {
        Grass g = grassAt(p);
        float tone = step(hash12(wk + 23.1), g.drift * 0.7 + 0.15);
        groundCol = grassGround(g);
        vRoot = groundCol * mix(0.62, 0.72, tone);
        vTip = grassTip(g, tone);
    } else {
        vRoot = uGrassTint * 0.55;
        vTip = uGrassTint * vec3(1.25, 1.2, 0.85);
        groundCol = uGrassTint * 0.8;
    }
    // further off, less root-to-tip contrast: the wide far blades would show mostly their pale tips
    float farOff = smoothstep(uGrassD0, uGrassReach * 0.7, d) * 0.6;
    vTip = mix(vTip, groundCol * 1.06, farOff);
    vRoot = mix(vRoot, groundCol * 0.82, farOff);
    vPush = push;
    gl_Position = uProjection * uView * vec4(pos, 1.0);
}
