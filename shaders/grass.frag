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

out vec4 outColor;

uniform vec3  uCamPos;
uniform vec3  uSkyLight;
uniform vec3  uLightDir;
uniform vec3  uAmbient;
uniform vec3  uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;
uniform vec3  uGrassTint;          // the grass block's colour (its top tile's average)
#include "fog.glsl"
#include "terrainlight.glsl"

void main() {
    vec3 n = normalize(vNormal);
    vec3 viewDir = normalize(vWorld - uCamPos);
    vec3 greenA = uGrassTint * vec3(0.86, 1.04, 0.78);
    vec3 greenB = uGrassTint * vec3(1.12, 1.08, 0.80);
    vec3 col = mix(greenA, greenB, smoothstep(0.3, 0.7, vTone));
    col *= mix(0.55, 1.32, vT);                         // the root in the grass's own shade, the tip in the light
    col = mix(col, col * vec3(1.12, 1.08, 0.72), vT * 0.55);   // the tips toward yellow (they read against the ground)
    col *= 1.0 - clamp(vPush, 0.0, 1.0) * 0.18;         // bent over: a little darker
    float sunVis = sunLight(vWorld + vec3(0.0, 0.3, 0.0));
    float wrap = clamp((dot(n, uLightDir) + 0.6) / 1.6, 0.0, 1.0);
    vec3 lit = uSkyLight * vShade * (0.5 + 0.5 * wrap * sunVis) + uAmbient;
    vec3 rgb = col * lit;
    outColor = vec4(mix(rgb, fogColor(viewDir), fogAmount(vDist)), 1.0);
}
