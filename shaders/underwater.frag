#version 460 core
// Under the water, the last pass (render/Underwater.h; Eddie, 2026-12-21: "see the same surface texture with a few
// additional shader passes to make it look underwater"): the scene bent a little by the moving water, the surface's
// web thrown as light on what faces up, the water's own blue thickening with distance (red goes first), darker the
// deeper you are, and the light shafts over it all
in vec2 vUV;
out vec4 outColor;
uniform sampler2D uScene, uDepth, uRays;
uniform mat4  uInvViewProj;
uniform vec3  uCam, uLightDir, uWind, uSkyLight;
uniform float uTime, uSurface, uSky;
uniform vec4  uGlow;                 // the water's own light (a lake turned to it), and how much
#include "waves.glsl"
vec3 placeAt(vec2 uv) {
    vec4 h = uInvViewProj * vec4(vec3(uv, texture(uDepth, uv).r) * 2.0 - 1.0, 1.0);
    return h.xyz / h.w;
}
void main() {
    // the wobble: slow, small, none at the screen's edges (nothing to bring in from there)
    vec2 e = smoothstep(vec2(0.0), vec2(0.06), vUV) * smoothstep(vec2(0.0), vec2(0.06), 1.0 - vUV);
    vec2 uv = vUV + e.x * e.y * 0.0024 * vec2(sin(vUV.y * 19.0 + uTime * 1.5) + 0.6 * sin(vUV.y * 41.0 - uTime * 2.1),
                                              cos(vUV.x * 23.0 + uTime * 1.3));
    vec3 c = texture(uScene, uv).rgb;
    vec3 p = placeAt(uv), to = p - uCam;
    float dist = length(to);
    vec3 dir = to / max(dist, 1e-3);
    vec3 light = uSkyLight * uSky;
    float under = uSurface - p.y;                                     // how deep this point is
    c *= 1.0 + 0.075 * clamp(under, 0.0, 18.0);      // (the baked light fades fast under water: some of it back)
    // the web's light on the bottom and on backs: only near, only facing up, softer the deeper
    // (its slope from the nearer neighbour each way, so an edge against something behind doesn't read as one)
    vec2 px = 1.0 / vec2(textureSize(uDepth, 0));
    vec3 l = p - placeAt(uv - vec2(px.x, 0.0)), r = placeAt(uv + vec2(px.x, 0.0)) - p;
    vec3 b = p - placeAt(uv - vec2(0.0, px.y)), t = placeAt(uv + vec2(0.0, px.y)) - p;
    vec3 n = cross(dot(l, l) < dot(r, r) ? l : r, dot(b, b) < dot(t, t) ? b : t);
    float up = abs(n.y) / max(length(n), 1e-6);
    float near = 1.0 - smoothstep(28.0, 60.0, dist);
    if (under > 0.3 && near > 0.0) {
        vec2 q = (p.xz + uLightDir.xz / max(uLightDir.y, 0.4) * under) / 7.0;
        float soft = 0.05 + min(under, 40.0) * 0.004;
        float web = 1.0 - smoothstep(0.0, soft, wvBlobs(q, uTime, 0.015));
        float lit = web * smoothstep(0.35, 0.85, up) * near * exp(-0.022 * under);
        c = c * (1.0 + 0.9 * lit) + light * vec3(0.20, 0.40, 0.40) * lit;       // (some of it on its own: the bottom's dark)
    }
    // the water between
    vec3 through = exp(-vec3(0.042, 0.016, 0.012) * dist);
    float deep = exp(-0.018 * max(uSurface - uCam.y, 0.0));
    vec3 blue = mix(vec3(0.015, 0.190, 0.340), vec3(0.060, 0.420, 0.590), smoothstep(-0.7, 0.8, dir.y)) * light * mix(0.45, 1.0, deep);
    blue = mix(blue, uGlow.rgb * mix(0.55, 1.0, smoothstep(-0.7, 0.8, dir.y)), uGlow.a);
    c += uGlow.rgb * uGlow.a * 0.10;                        // (it lights what's in it)
    c = mix(blue, c * vec3(0.80, 0.97, 1.0), through);
    c += vec3(0.45, 0.85, 0.95) * (light + uGlow.rgb * uGlow.a * 0.7) * texture(uRays, uv).r * 0.55;
    vec2 v = vUV - 0.5;
    outColor = vec4(c * (1.0 - 0.45 * dot(v, v)), 1.0);
}
