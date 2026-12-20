#version 330 core
// Grass cards: see shaders/grasscard.vert. The clump's picture (white to grey,
// its own light and dark) coloured root to tip like the blades, lit the same
// way (one soft mass, wrap-around light, the sun's shadows), cut out by its alpha.

in vec3  vWorld;
in vec3  vNormal;
in vec2  vUV;
flat in float vLayer;
in float vShade;
in float vDist;
in float vTone;
flat in vec3 vRoot;
flat in vec3 vTip;

out vec4 outColor;

uniform sampler2DArray uCardTex;
uniform int   uGroundPaint;
uniform vec3  uCamPos;
uniform vec3  uSkyLight;
uniform vec3  uLightDir;
uniform vec3  uAmbient;
uniform vec3  uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;
#include "fog.glsl"
#include "terrainlight.glsl"
#include "vegetation.glsl"
#include "paint.glsl"

in float vPush;
void main() {
    vec4 tex = texture(uCardTex, vec3(vUV, vLayer));
    if (tex.a < 0.45) discard;
    float t = 1.0 - vUV.y;                                      // 0 the root .. 1 the top
    vec3 col = mix(vRoot, vTip, smoothstep(0.05, 1.15, t));
    col *= mix(0.78, 1.02, tex.r);                              // (the clump's own shading: the back tufts darker)
    col *= mix(0.94, 1.06, vTone);
    vec3 n = normalize(vNormal);
    vec3 viewDir = normalize(vWorld - uCamPos);
    float sunVis = sunLight(vWorld + vec3(0.0, 0.3, 0.0));
    float wrap = clamp((dot(n, uLightDir) + 0.6) / 1.6, 0.0, 1.0);
    vec3 localLight = elementLight(vWorld);
    vec3 lit = uSkyLight * vShade * (0.5 + 0.5 * wrap * sunVis) + uAmbient + localLight;
    vec3 rgb = col * lit;
    if (uVegetationShader == 1) {
        vec3 ramp = meadowLight(wrap * sunVis * vShade, t, vPush);
        rgb = col * (uSkyLight * vShade * ramp + uAmbient + localLight);
    } else if (uGroundPaint == 1) rgb = paintShade(rgb, wrap * sunVis * vShade);
    outColor = vec4(corruptVeil(mix(corruptSurface(rgb), fogColor(viewDir), fogAmount(vDist))), 1.0);
}
