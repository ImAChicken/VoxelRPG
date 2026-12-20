#version 460 core
// ── A far tree's picture card: the trunk's picture under the leaves' ──
// (render/ImpostorBake.h says what the pixels hold; render/TreeImpostors.h.)
// The three views nearest the camera's way to the tree, blended; in each,
// the leaves over the trunk (the trunk only where it stands clearly in front
// of them), each lit here, now, from the way it faces: its 2 or 4 tones of the
// tree's bark colour, or its 2 tones of its leaf block's colour, as the near
// trees (shaders/smooth.frag paintedBark, leaves.frag)

in vec3 vWorld;
in float vDist;
flat in vec3 vCenter;
flat in float vRadius;
flat in int vKind;
flat in int vLayer;

out vec4 outColor;

uniform vec3  uCamPos;
uniform sampler2DArray uLeafPics;         // a kind a layer: VIEWS x VIEWS views of LEAF_PX
uniform sampler2DArray uTrunkPics;        // the same, of TRUNK_PX
uniform sampler2D uKinds;
uniform int   uViews, uLeafPx, uTrunkPx;
uniform vec3  uSkyLight, uAmbient, uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;
uniform vec3  uLightDir;
uniform int   uGroundPaint;
#include "terrainlight.glsl"
#include "vegetation.glsl"
#include "paint.glsl"

vec2 domeEncode(vec3 d) {
    d.y = max(d.y, 0.0);
    d /= (abs(d.x) + abs(d.y) + abs(d.z));
    return vec2(d.x + d.z, d.x - d.z) * 0.5 + 0.5;
}
vec3 domeDecode(vec2 uv) {
    uv = uv * 2.0 - 1.0;
    vec2 p = vec2(uv.x + uv.y, uv.x - uv.y) * 0.5;
    return normalize(vec3(p.x, max(0.0, 1.0 - abs(p.x) - abs(p.y)), p.y));
}
vec3 normalDecode(vec2 e) {
    vec2 p = e * 2.0 - 1.0;
    vec3 n = vec3(p.x, 1.0 - abs(p.x) - abs(p.y), p.y);
    if (n.y < 0.0) n.xz = (1.0 - abs(n.zx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.z >= 0.0 ? 1.0 : -1.0);
    return normalize(n);
}
float seamFog(vec3 world) {
    vec2 d2 = abs(world.xz - uCamPos.xz);
    float d = max(d2.x, d2.y);
    return smoothstep(uSeamStart, uSeamEnd, d) * mix(1.0, 0.55, smoothstep(uSeamEnd + 200.0, uSeamEnd + 1400.0, d)) * uSeamHaze;
}

// one view's pixel under this point of the card: lit colour and whether it's drawn
bool viewSample(ivec2 view, out vec3 rgb) {
    vec3 d = domeDecode(vec2(view) / float(uViews - 1));
    vec3 right = abs(d.y) < 0.999 ? normalize(cross(vec3(0.0, 1.0, 0.0), d)) : vec3(1.0, 0.0, 0.0);
    vec3 up = cross(d, right);
    vec3 q = vWorld - vCenter;
    // (the card's point carried along the view's way onto that view's own plane)
    vec2 uv = vec2(dot(q, right), dot(q, up)) / vRadius;
    vec2 f = vec2(uv.x * 0.5 + 0.5, 0.5 - uv.y * 0.5);
    rgb = vec3(0.0);
    if (any(lessThan(f, vec2(0.0))) || any(greaterThanEqual(f, vec2(1.0)))) return false;
    uvec4 L = uvec4(texelFetch(uLeafPics, ivec3(view * uLeafPx + ivec2(f * float(uLeafPx)), vLayer), 0) * 255.0 + 0.5);
    uvec4 T = uvec4(texelFetch(uTrunkPics, ivec3(view * uTrunkPx + ivec2(f * float(uTrunkPx)), vLayer), 0) * 255.0 + 0.5);
    bool leafOn = (L.r & 128u) != 0u, trunkOn = (T.r & 128u) != 0u;
    if (!leafOn && !trunkOn) return false;
    // the leaves over the trunk, unless the trunk is clearly nearer
    bool leaf = leafOn && !(trunkOn && float(T.g) > float(L.g) + 6.0);
    uvec4 P = leaf ? L : T;
    vec3 n = normalDecode(vec2(P.b, P.a) / 255.0);
    float tone = float(P.r & 3u);
    vec3 base;
    if (leaf) {
        base = texelFetch(uKinds, ivec2(2 + int((P.r >> 2) & 3u), vKind), 0).rgb * (0.55 + 0.75 * tone);
    } else {
        vec4 bk = texelFetch(uKinds, ivec2(1, vKind), 0);
        base = bk.rgb * (0.5 + 0.75 * tone / max(bk.a - 1.0, 1.0));
    }
    float wrap = clamp((dot(n, uLightDir) + (leaf ? 0.6 : 0.2)) / (leaf ? 1.6 : 1.2), 0.0, 1.0);
    float sunVis = sunLight(vCenter);
    float facing = 0.55 + 0.45 * wrap * sunVis;
    rgb = base * (uSkyLight * facing + uAmbient);
    if (leaf && uVegetationShader == 1) {
        vec3 tint = base / (0.55 + 0.75 * tone);
        rgb = tint * (0.88 + 0.24 * tone) * (uSkyLight * canopyLight(n, uLightDir, sunVis, 0.0, tone) + uAmbient);
    } else if (uGroundPaint == 1) rgb = paintShade(rgb, wrap * sunVis);
    return true;
}

#include "corrupt.glsl"
#include "aerial.glsl"
void main() {
    // the three views nearest the way from the tree to the camera, and their weights
    vec2 g = domeEncode(normalize(uCamPos - vCenter)) * float(uViews - 1);
    ivec2 i0 = ivec2(clamp(floor(g), vec2(0.0), vec2(float(uViews - 2))));
    vec2 t = clamp(g - vec2(i0), 0.0, 1.0);
    ivec2 v[3]; float w[3];
    if (t.x + t.y < 1.0) { v[0] = i0; v[1] = i0 + ivec2(1, 0); v[2] = i0 + ivec2(0, 1); w[0] = 1.0 - t.x - t.y; w[1] = t.x; w[2] = t.y; }
    else { v[0] = i0 + ivec2(1, 1); v[1] = i0 + ivec2(0, 1); v[2] = i0 + ivec2(1, 0); w[0] = t.x + t.y - 1.0; w[1] = 1.0 - t.x; w[2] = 1.0 - t.y; }
    vec3 sum = vec3(0.0); float cover = 0.0;
    for (int k = 0; k < 3; k++) {
        if (w[k] <= 0.001) continue;
        vec3 c;
        if (viewSample(v[k], c)) { sum += c * w[k]; cover += w[k]; }
    }
    if (cover < 0.5) discard;
    vec3 lit = sum / cover;
    vec3 viewDir = normalize(vWorld - uCamPos);
    float s = pow(max(dot(viewDir, uSunDir), 0.0), 6.0);
    vec3 fogCol = mix(uFogHorizon, uFogSunGlow, s * 0.5 * (1.0 - uNight));
    float fog = max(1.0 - exp(-vDist * uFogDensity), seamFog(vWorld));
    fog = aerialFog(fog, vDist, viewDir);
    fogCol = aerialColor(fogCol, vDist, viewDir);
    outColor = vec4(corruptVeil(mix(corruptSurface(lit), fogCol, fog)), 1.0);
}
