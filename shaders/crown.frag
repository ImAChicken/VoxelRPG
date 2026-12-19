#version 330 core
// The crowns' soft middles: see shaders/crown.vert. A soft gradient, no
// texture: lighter at the crown's top and toward the sun, darker underneath
// and deep in the middle (the canopy's extent, uCanopy, says where in the
// crown a point is); lit the way the cards are, so the two read as one mass

in vec3  vNormal;
in vec3  vLocal;
in vec3  vWorld;
in float vDist;
flat in vec3 vTint;

out vec4 outColor;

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

uniform usampler2D uCanopy;     // leaves over each cell column: count, lowest and highest leaf cell

void main() {
    if (uShadowPass == 1) { outColor = vec4(0.0); return; }   // (the sun's shadow maps: depth only)
    vec3 n = normalize(vNormal);
    vec3 viewDir = normalize(vWorld - uCamPos);
    // where in the crown: 0 its bottom .. 1 its top (this column's leaves)
    uvec3 cc = texelFetch(uCanopy, clamp(ivec2(floor(vLocal.xz * 0.5)) + 1, ivec2(0), textureSize(uCanopy, 0) - 1), 0).rgb;
    float lo = float(cc.g) * 2.0, hi = float(cc.b) * 2.0 + 2.0;
    float up = cc.r > 0u ? clamp((vWorld.y - lo) / max(2.0, hi - lo), 0.0, 1.0) : 0.6;
    vec4 L = lightAt(vLocal + n * 1.5);
    float sky = L.a * L.a;
    float sunVis = sunLight(vWorld + n * 0.8);
    float wrap = clamp((dot(n, uLightDir) + 0.6) / 1.6, 0.0, 1.0);
    float facing = 0.45 + 0.45 * wrap * sunVis;
    float grad = mix(0.42, 0.82, smoothstep(0.0, 1.0, up)) * mix(0.8, 1.0, n.y * 0.5 + 0.5);
    vec3 lit = uSkyLight * sky * facing * grad + blockCurve(L.rgb) * 0.8 + uAmbient;
    vec3 rgb = vTint * 0.85 * lit;
    if (uVegetationShader == 1) {
        vec3 ramp = canopyLight(n, uLightDir, sunVis, 0.52 * (1.0 - up), 0.4);
        rgb = vTint * (uSkyLight * sky * ramp * mix(0.68, 0.96, up) + blockCurve(L.rgb) * 0.8 + uAmbient);
    }
    outColor = vec4(corruptVeil(mix(corruptSurface(rgb), fogColor(viewDir), fogAmount(vDist))), 1.0);
}
