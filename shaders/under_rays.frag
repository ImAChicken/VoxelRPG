#version 460 core
// Under the water, pass 1 (render/Underwater.h): light shafts, at a quarter of the size. Along each pixel's
// line of sight, up to where it hits something, a few points are asked how much light comes down to them: each
// is followed back up toward the sun to the surface, and the surface's own web of foam (waves.glsl wvBlobs, the
// same one drawn on it) is read there. So the shafts hang from the pattern overhead and move with it
in vec2 vUV;
out vec4 outColor;
uniform sampler2D uDepth;
uniform mat4  uInvViewProj;
uniform vec3  uCam, uLightDir, uWind;
uniform float uTime, uSurface;
#include "waves.glsl"
void main() {
    vec4 h = uInvViewProj * vec4(vec3(vUV, texture(uDepth, vUV).r) * 2.0 - 1.0, 1.0);
    vec3 to = h.xyz / h.w - uCam;
    float dist = length(to);
    vec3 dir = to / max(dist, 1e-3);
    float reach = min(dist, 72.0);
    if (dir.y > 1e-3) reach = min(reach, max(uSurface - uCam.y, 0.0) / dir.y);      // (not past the surface)
    vec2 slope = uLightDir.xz / max(uLightDir.y, 0.4);
    const int STEPS = 12;
    float jitter = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float sum = 0.0;
    for (int i = 0; i < STEPS; i++) {
        float d = reach * (float(i) + jitter) / float(STEPS);
        vec3 p = uCam + dir * d;
        float under = max(uSurface - p.y, 0.0);
        float web = wvBlobs((p.xz + slope * under) / 7.0, uTime, 0.03);
        sum += (1.0 - smoothstep(0.0, 0.10, web)) * exp(-0.035 * under - 0.030 * d);
    }
    outColor = vec4(sum * reach / float(STEPS) / 30.0, 0.0, 0.0, 1.0);
}
