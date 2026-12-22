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
in float vCrown;
uniform int uWaterToon;       // the near water's toon look (Settings > Water look: Toon), averaged

out vec4 outColor;

uniform vec3  uCamPos;
uniform vec3  uSkyLight, uAmbient, uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;
uniform vec3  uLightDir;
#include "terrainlight.glsl"
#include "vegetation.glsl"
#include "paint.glsl"
#include "glowlake.glsl"

// The painted ground far off (Settings > Ground look: Painted). The far land
// is coloured from each block's texture average (render/FarTerrain.h); the
// colours that are a painted material's come as keys with their class, so a
// far grassland is told by its colour and painted with the near ground's own
// palette, masses and blue-green areas (the two meet without a seam). Mixed
// colours (a biome's tint, a forest's edge) keep as much of their own as they
// are off the key.
uniform int  uGroundPaint;
uniform int  uPaintKeyCount;
uniform vec3 uPaintKey[16];
uniform int  uPaintKeyClass[16];
uniform int  uGrassFarLook;          // Settings > Grass far off: 1 the grass's colour (paint.glsl paintGrassFar), 0 its ground's
vec3 farPaint(vec3 rgb, vec3 w) {
    float best = 0.0; int cls = 0;
    for (int i = 0; i < uPaintKeyCount; i++) {
        float m = 1.0 - smoothstep(0.035, 0.16, length(rgb - uPaintKey[i]));
        if (m > best) { best = m; cls = uPaintKeyClass[i]; }
    }
    if (cls == 0) return rgb;
    vec3 wb = vec3(w.x, w.y * 0.2, w.z);                     // (rock's bands broader far off: the near ones would shimmer)
    vec3 c = paintColor(cls, cls == 4 ? wb : w, rgb);
    if (cls == 1) c = uGrassFarLook == 1 ? paintGrassFar(w) : c * 0.9;   // (the grass as it reads from afar; plain: its ground, darker)
    // the steep faces rock, as on the near ground (shaders/smooth.frag): the far
    // land's own slope, from its triangles
    vec3 fn = normalize(cross(dFdx(w), dFdy(w)));
    float up = abs(fn.y);
    if (cls == 1 || cls == 2 || cls == 3) c = mix(c, paintColor(4, wb, rgb), 1.0 - smoothstep(0.5, 0.72, up));
    return mix(rgb, c, best);
}

// Haze at the voxel / far-terrain seam: measured along the square
// of voxel chunks (the larger of the X and Z distances), thickest
// right at its edge, thinning again further out so the distance
// stays clear
float seamFog(vec3 world) {
    vec2 d2 = abs(world.xz - uCamPos.xz);
    float d = max(d2.x, d2.y);
    return smoothstep(uSeamStart, uSeamEnd, d) * mix(1.0, 0.55, smoothstep(uSeamEnd + 200.0, uSeamEnd + 1400.0, d)) * uSeamHaze;
}

#include "corrupt.glsl"
#include "aerial.glsl"
void main() {
    vec3 viewDir = normalize(vWorld - uCamPos);
    float s = pow(max(dot(viewDir, uSunDir), 0.0), 6.0);
    vec3 fogCol = mix(uFogHorizon, uFogSunGlow, s * 0.5 * (1.0 - uNight));
    float fog = max(1.0 - exp(-vDist * uFogDensity), seamFog(vWorld));
    fog = aerialFog(fog, vDist, viewDir);
    fogCol = aerialColor(fogCol, vDist, viewDir);
    // open ground under the sky (the colour has slope shading in it)
    // the same light as the voxels' top faces (shaders/chunk.frag): the
    // plain look keeps its old flat 0.82
    float sunVis = sunLight(vWorld);
    vec3 n = uSunShading != 0 ? terrainNormal(vWorld.xz) : vec3(0.0, 1.0, 0.0);
    float facing = (uSunShading != 0 || uTerrainShadows != 0 || uCloudShadows != 0)
                 ? 0.62 * mix(0.82, 1.0, sunVis) + 0.38 * max(dot(n, uLightDir), 0.0) * sunVis
                 : 0.82;
    vec3 base = vColor;
    if (uGroundPaint == 1 && vWater < 0.5 && vGlow < 0.5 && vCrown < 0.5) base = farPaint(vColor, vWorld);
    vec3 lit = base * (uSkyLight * facing * (1.0 + vGust * 0.12) + uAmbient);   // (a gust shows the leaves' paler undersides)
    if (uGroundPaint == 1 && vWater < 0.5 && vGlow < 0.5) lit = paintShade(lit, facing * sunVis);   // (a crown too: the same light and shade)
    if (uVegetationShader == 1 && vCrown > 0.5) {
        // The cheapest crown mesh has no stored normals. Its vertex colours
        // already describe volume, so use a midtone instead of terrain slope.
        lit = vColor * (uSkyLight * canopyLight(vec3(0, 1, 0), uLightDir, sunVis, 0.25, 0.5)
                      * (0.88 + vGust * 0.12) + uAmbient);
    }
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
    if (vWater > 0.01 && uGlowLake.w > 0.0) {            // (a lake turned to light: shaders/glowlake.glsl)
        float gf, g = glowWater(vWorld, gf);
        lit = mix(lit, glowColor(vWorld, 0.12, 0.0, uSkyLight * 0.9 + uAmbient), g * clamp(vWater, 0.0, 1.0)) + uGlowPal[1] * gf;
    }
    outColor = vec4(corruptVeil(mix(corruptSurface(lit), fogCol, fog)), 1.0);
}
