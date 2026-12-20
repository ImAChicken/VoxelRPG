#version 330 core
// Leaf cards: see shaders/leaves.vert. The cluster's grey is light and shade
// within it; the crown's normal is its light; wrap-around light (a crown is
// soft, not a hard ball), light through it from behind toward the sun,
// darker deeper in. Edges kept crisp at any size (the alpha's own slope)

in vec2  vUV;
flat in float vVariant;
in vec3  vNormal;
in vec3  vLocal;
in vec3  vWorld;
in float vDist;
flat in vec3 vTint;
in float vDepth;

out vec4 outColor;

uniform sampler2DArray uCards;           // data/textures/leaf_cards.png, a layer a variant
uniform sampler3D  uLight;
uniform vec3  uCamPos;
uniform vec3  uSkyLight;
uniform vec3  uLightDir;
uniform vec3  uAmbient;
uniform vec3  uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;
uniform int   uLightCurve;
uniform int   uShadowPass;
uniform float uCardRange;
#include "fog.glsl"
#include "terrainlight.glsl"
#include "vegetation.glsl"
vec3 blockCurve(vec3 l) { return uLightCurve == 0 ? l * l * 1.5 : pow(l, vec3(1.1)) * 1.25; }

// the baked light from the open cells round a point only (as shaders/smooth.frag)
vec4 lightAt(vec3 p) {
    vec3 f = p * 0.5 + 1.0 - 0.5;
    ivec3 i0 = ivec3(floor(f));
    vec3 t = f - vec3(i0);
    ivec3 hiC = textureSize(uLight, 0) - 1;
    vec4 sum = vec4(0.0); float ws = 0.0;
    for (int k = 0; k < 8; k++) {
        ivec3 o = ivec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
        vec4 L = texelFetch(uLight, clamp(i0 + o, ivec3(0), hiC), 0);
        float w = (o.x == 1 ? t.x : 1.0 - t.x) * (o.y == 1 ? t.y : 1.0 - t.y) * (o.z == 1 ? t.z : 1.0 - t.z);
        float open = (L.r + L.g + L.b + L.a) > 0.001 ? 1.0 : 0.0;
        sum += w * open * L; ws += w * open;
    }
    return ws > 1e-4 ? sum / ws : vec4(0.0);
}

void main() {
    vec4 tex = texture(uCards, vec3(vUV, vVariant));
    // a card seen flat on reads as a billboard, one seen edge on as a sliver:
    // both thin away, their leaf shapes shrinking (the alpha cut raised), so the
    // crown shows the cards at an angle (Eddie: "the ones with normals pointing
    // to the camera should be faded out"); not in the sun's maps
    float thr = 0.5;
    if (uShadowPass == 0) {
        vec3 vd = normalize(vWorld - uCamPos);
        vec3 pn = normalize(cross(dFdx(vWorld), dFdy(vWorld)));
        float face = abs(dot(pn, vd));
        float fade = max(smoothstep(0.78, 0.97, face) * 0.8, 1.0 - smoothstep(0.08, 0.24, face));
        if (uVegetationShader == 1) fade = 0.0;
        fade = max(fade, smoothstep(uCardRange * 0.8, uCardRange, vDist));   // (the cards' reach: past it the leaf blocks)
        thr = mix(0.5, 1.02, fade);
        // far off (Card reach: All, where fewer cards are drawn) each card's leaves fuller,
        // so a thinned crown still reads as leaves over its blob
        thr = mix(thr, min(thr, 0.25), smoothstep(300.0, 700.0, vDist));
        // and only the crown's outer, lit cards (Eddie: "make sure they are covered by some of the
        // brighter leaf cards"): the deep, darker ones are dropped there, the blob is the inside
        if (vDepth > mix(1.01, 0.4, smoothstep(300.0, 500.0, vDist))) discard;
    }
    // crisp edges at any distance: the alpha sharpened by how fast it changes here
    float a = (tex.a - thr) / max(fwidth(tex.a), 1e-3) + 0.5;
    if (a < 0.5) discard;
    if (uShadowPass == 1) { outColor = vec4(0.0); return; }   // (the sun's shadow maps: depth only)
    vec3 n = normalize(vNormal);
    vec3 viewDir = normalize(vWorld - uCamPos);
    vec4 L = lightAt(vLocal + n * 1.2);
    float sky = L.a * L.a;
    float sunVis = sunLight(vWorld + n * 0.5);
    float wrap = clamp((dot(n, uLightDir) + 0.6) / 1.6, 0.0, 1.0);
    float facing = 0.5 + 0.5 * wrap * sunVis;
    float inside = mix(1.0, 0.55, vDepth);                     // deeper in the crown: darker
    // light through the leaves, looking toward the sun
    float through = pow(max(dot(viewDir, uSunDir), 0.0), 5.0) * sunVis * (1.0 - uNight) * 0.55;
    vec3 base = vTint * (0.55 + 0.75 * tex.r);
    vec3 lit = uSkyLight * sky * (facing * inside + through) + blockCurve(L.rgb) + uAmbient + elementLight(vWorld);
    vec3 rgb = base * lit;
    if (uVegetationShader == 1) {
        vec3 ramp = canopyLight(n, uLightDir, sunVis, vDepth, tex.r);
        rgb = vTint * (0.88 + 0.24 * tex.r) *
              (uSkyLight * sky * (ramp + through * 0.25) + blockCurve(L.rgb) + uAmbient);
    }
    outColor = vec4(corruptVeil(mix(corruptSurface(rgb), fogColor(viewDir), fogAmount(vDist))), 1.0);
}
