#version 460 core

// ── Distant terrain fragment shader ───────────────────────
// Lit by the sky of the moment and hazed exactly like the voxel
// chunks (shaders/chunk.frag), so the two meet without a seam.

in vec3 vColor;
in float vDist;
in vec3 vWorld;
in float vGlow;
in float vGust;
in float vWater;
uniform int uWaterToon;       // the near water's toon look (Settings > Water look: Toon), averaged

out vec4 outColor;

uniform vec3  uCamPos;
uniform vec3  uSkyLight, uAmbient, uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;
uniform vec3  uLightDir;
#include "terrainlight.glsl"

// Haze at the voxel / far-terrain seam: measured along the square
// of voxel chunks (the larger of the X and Z distances), thickest
// right at its edge, thinning again further out so the distance
// stays clear
float seamFog(vec3 world) {
    vec2 d2 = abs(world.xz - uCamPos.xz);
    float d = max(d2.x, d2.y);
    return smoothstep(uSeamStart, uSeamEnd, d) * mix(1.0, 0.55, smoothstep(uSeamEnd + 200.0, uSeamEnd + 1400.0, d)) * uSeamHaze;
}

void main() {
    vec3 viewDir = normalize(vWorld - uCamPos);
    float s = pow(max(dot(viewDir, uSunDir), 0.0), 6.0);
    vec3 fogCol = mix(uFogHorizon, uFogSunGlow, s * 0.5 * (1.0 - uNight));
    float fog = max(1.0 - exp(-vDist * uFogDensity), seamFog(vWorld));
    // open ground under the sky (the colour has slope shading in it)
    // the same light as the voxels' top faces (shaders/chunk.frag): the
    // plain look keeps its old flat 0.82
    float sunVis = sunLight(vWorld);
    vec3 n = uSunShading != 0 ? terrainNormal(vWorld.xz) : vec3(0.0, 1.0, 0.0);
    float facing = (uSunShading != 0 || uTerrainShadows != 0 || uCloudShadows != 0)
                 ? 0.62 * mix(0.82, 1.0, sunVis) + 0.38 * max(dot(n, uLightDir), 0.0) * sunVis
                 : 0.82;
    vec3 lit = vColor * (uSkyLight * facing * (1.0 + vGust * 0.12) + uAmbient);   // (a gust shows the leaves' paler undersides)
    if (vGlow > 0.5) { lit = vColor * 1.1; fog *= 0.3; }
    // water far off in the colour the near water's toon look comes to at a distance
    // (shaders/chunk.frag: its deep blue, a little sky by Fresnel, its web a pale
    // wash), not the water texture's average (Eddie, 2026-12-03: "far drawn chunk
    // water color does not match") (Claude)
    if (uWaterToon == 1 && vWater > 0.01) {
        vec3 L3 = uSkyLight * 0.9 + uAmbient;
        vec3 body = vec3(0.04, 0.32, 0.52) * L3;
        float facingV = max(-viewDir.y, 0.0);
        float fres = 0.02 + 0.98 * pow(1.0 - facingV, 5.0);
        vec3 skyRefl = mix(fogCol, uSkyLight * vec3(0.55, 0.7, 1.0), clamp(facingV * 1.4, 0.0, 1.0) * 0.6);
        float rw = clamp(fres + dot(skyRefl, vec3(0.333)) * 0.35 * (1.0 - facingV), 0.0, 1.0) * 0.45;
        vec3 w = mix(body, skyRefl, rw);
        vec3 white = vec3(0.92, 0.96, 1.0) * (L3 * 0.6 + uSkyLight * 0.35 * (1.0 - uNight) + 0.05);
        w = mix(w, white, 0.1);
        lit = mix(lit, w, clamp(vWater, 0.0, 1.0));
    }
    outColor = vec4(mix(lit, fogCol, fog), 1.0);
}
