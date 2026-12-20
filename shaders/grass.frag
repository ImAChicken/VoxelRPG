#version 330 core
// Grass blades: see shaders/grass.vert. Two greens mixed by slow noise, the
// root darker and the tip lighter, darker where the wind has them bent over;
// lit as one soft mass (wrap-around light), the sun's shadows and the hills'
// (terrainlight.glsl sunLight), darker under leaves; no texture

in vec3  vWorld;
in vec3  vNormal;
in float vT;
in float vShade;
in float vDist;
in float vTone;
in float vPush;
flat in float vDot;
in vec2  vUV;
flat in vec3 vRoot;
flat in vec3 vTip;
uniform int uGroundPaint;

out vec4 outColor;

uniform vec3  uCamPos;
uniform vec3  uSkyLight;
uniform vec3  uLightDir;
uniform vec3  uAmbient;
uniform vec3  uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;
uniform vec3  uGrassTint;          // the grass block's colour (its top tile's average; Ground look: Textured)
#include "fog.glsl"
#include "terrainlight.glsl"
#include "vegetation.glsl"
#include "paint.glsl"

void main() {
    vec3 n = normalize(vNormal);
    // a flower's petal blob: round, five soft lobes, a warm middle
    if (vDot > 0.5) {
        float r = length(vUV), a = atan(vUV.y, vUV.x);
        if (r > 0.78 + 0.18 * cos(a * 5.0)) discard;
    }
    vec3 viewDir = normalize(vWorld - uCamPos);
    // root to tip: the ground's own colour at the root (in the grass's shade), the tone's tip colour up top
    vec3 col = mix(vRoot, vTip, smoothstep(0.05, 1.0, vT));
    if (vDot > 0.5) col = length(vUV) < 0.28 ? mix(vRoot, vec3(0.95, 0.78, 0.25), 0.7) : vRoot * mix(1.08, 0.9, length(vUV));
    col *= mix(0.94, 1.06, vTone);
    if (uVegetationShader == 0) col *= 1.0 - clamp(vPush, 0.0, 1.0) * 0.18;         // bent over: a little darker
    float sunVis = sunLight(vWorld + vec3(0.0, 0.3, 0.0));
    float wrap = clamp((dot(n, uLightDir) + 0.6) / 1.6, 0.0, 1.0);
    vec3 localLight = elementLight(vWorld);
    vec3 lit = uSkyLight * vShade * (0.5 + 0.5 * wrap * sunVis) + uAmbient + localLight;
    vec3 rgb = col * lit;
    if (uVegetationShader == 1 && vDot < 0.5) {
        vec3 ramp = meadowLight(wrap * sunVis * vShade, vT, vPush);
        rgb = col * (uSkyLight * vShade * ramp + uAmbient + localLight);
    } else if (uGroundPaint == 1) rgb = paintShade(rgb, wrap * sunVis * vShade);
    outColor = vec4(corruptVeil(mix(corruptSurface(rgb), fogColor(viewDir), fogAmount(vDist))), 1.0);
}
