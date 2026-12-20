#version 460 core

// ── A dropped item's model (render/DropRenderer.h) ────────
// Lit as loose voxel objects are (prop.frag), with a rim of light round
// the edges of one that glows (data/registry/drops.toml `glow`).

in vec3 vWorld;
in vec3 vNormal;
in vec3 vColor;

out vec4 outColor;

uniform vec4  uFlatLight;        // the world's light where it is: block r, g, b, sky (0..1)
uniform float uFlatShade;        // canopy over it
uniform vec3  uGlow;             // the rim's colour, brightness in it (0: none)
uniform vec3  uCamPos;
uniform vec3  uSkyLight, uLightDir, uAmbient;
uniform vec3  uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uNight;
uniform int   uLightCurve;
#include "terrainlight.glsl"
#include "corrupt.glsl"

vec3 fogColor(vec3 viewDir) {
    float s = pow(max(dot(viewDir, uSunDir), 0.0), 6.0);
    return mix(uFogHorizon, uFogSunGlow, s * 0.5 * (1.0 - uNight));
}
vec3 blockCurve(vec3 l) { return uLightCurve == 0 ? l * l * 1.5 : pow(l, vec3(1.1)) * 1.25; }

void main() {
    vec3 toCam = normalize(uCamPos - vWorld);
    vec3 n = normalize(vNormal);
    if (dot(n, toCam) < 0.0) n = -n;                 // (thin plates: both sides drawn)
    float sky = uFlatLight.a * uFlatLight.a;
    vec3 skyTint = mix(vec3(1.0), vec3(0.30, 0.50, 0.24), clamp(uFlatShade, 0.0, 1.0));
    float sunVis = sunLight(vWorld + n * 0.5);
    float facing = 0.62 * mix(0.82, 1.0, sunVis) + 0.38 * max(dot(n, uLightDir), 0.0) * sunVis;
    facing *= mix(1.0, 0.8 + 0.2 * n.y, 0.35);
    vec3 lit = uSkyLight * skyTint * sky * facing + blockCurve(uFlatLight.rgb) + uAmbient + elementLight(vWorld);
    float rim = pow(1.0 - clamp(dot(n, toCam), 0.0, 1.0), 2.0);
    float on = step(0.001, dot(uGlow, vec3(1.0)));
    vec3 rgb = vColor * max(lit, vec3(0.55 * on)) + uGlow * (0.10 + 0.9 * rim);
    float dist = length(vWorld - uCamPos);
    float fog = 1.0 - exp(-dist * uFogDensity);
    outColor = vec4(corruptVeil(mix(corruptSurface(rgb), fogColor(-toCam), fog)), 1.0);
}
