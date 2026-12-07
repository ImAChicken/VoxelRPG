#version 330 core
// The smooth ground: see shaders/smooth.vert. The light, the canopy, the
// sun and the haze are the cubes' (shaders/chunk.frag), from a real
// normal instead of a face's.

in vec3 vLocal;
in vec3 vWorld;
in vec3 vNormal;
in float vDist;
in vec4 vW0;
in vec4 vW1;
in float vAO;
flat in uvec2 vBark;    // a round trunk's bark tile (x, y + 1; 0: the ground's slots)
uniform int uAO;                     // Settings > Ambient occlusion

out vec4 outColor;

uniform sampler2D  uAtlas;
uniform sampler2DArray uTiles;       // the tiles one a layer, mipmapped (Settings > Textures)
uniform int        uTexFilter;
uniform int        uAtlasCols;
uniform vec2       uTileUV;          // size of one tile in atlas UVs
uniform float      uVoxelsPerTile;   // voxels one tile stretches over
uniform vec3       uCamPos;
uniform ivec4      uSlots[8];        // the section's ground materials: top tile x, y; under tile x, y
ivec4 slotTiles(int s) { return uSlots[s]; }
uniform usampler2D uCanopy;
uniform sampler3D  uLight;           // the section's baked light (66³ cells, RGB block light, A sky)
uniform sampler3D  uTint;

uniform vec3  uSkyLight;
uniform vec3  uLightDir;
uniform vec3  uAmbient;
uniform vec3  uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;
uniform int   uLightCurve;

#include "fog.glsl"
#include "terrainlight.glsl"
#include "paint.glsl"
uniform int uGroundPaint;            // Settings > Ground look: 1 painted (shaders/paint.glsl), 0 the tiles
uniform int uPaintClass[256];        // each atlas tile's painted material (OpenGLRenderer::setGroundPaint)
vec3 blockCurve(vec3 l) { return uLightCurve == 0 ? l * l * 1.5 : pow(l, vec3(1.1)) * 1.25; }

// The baked light at a point (section voxels), blended from the 8 cells
// round it, but only the open ones: a cell inside the ground is dark, and
// blending it in darkens the skin wherever it passes close to one, which
// on a slope is once a step (bands: Eddie, "banding at elevation
// changes"). The cubes pin their light to the air cell in front of each
// face instead (shaders/chunk.frag); the skin has no faces to pin to
vec4 lightAt(vec3 p) {
    vec3 f = p * 0.5 + 1.0 - 0.5;                 // cell coords, centres on whole numbers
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

// one tile, laid across a plane (pos: voxels across it)
vec4 tile(vec2 t, vec2 pos) {
    if (uTexFilter == 1) return texture(uTiles, vec3(pos / uVoxelsPerTile, t.y * float(uAtlasCols) + t.x));
    return texture(uAtlas, (t + fract(pos / uVoxelsPerTile)) * uTileUV);
}

// a material from three sides: the top tile from above, the under tile
// from below and the sides (grass on the flat, dirt as it steepens)
int paintOf(ivec2 t) { int i = t.y * uAtlasCols + t.x; return i >= 0 && i < 256 ? uPaintClass[i] : 0; }
vec3 tileAverage(ivec2 t) { return textureLod(uTiles, vec3(0.5, 0.5, float(t.y * uAtlasCols + t.x)), 12.0).rgb; }
// painted: the top's material on the flat, the under's as it steepens (a
// grass slope shows its earth), rock on the steepest
// the grass past its cards (Settings > Grass far off: Grass): from where they
// start thinning out to where they end, the ground takes on the grass's colour
// as seen from afar, so it meets the far land's (far.frag) the same. x < 0: off
uniform vec2 uGrassFar;
vec3 paintedMaterial(int s, vec3 wp, vec3 n) {
    ivec4 t = slotTiles(s);
    float flatness = smoothstep(0.45, 0.8, n.y);
    vec3 top = paintColor(paintOf(t.xy), wp, tileAverage(t.xy));
    if (uGrassFar.x >= 0.0 && paintOf(t.xy) == 1) top = mix(top, paintGrassFar(wp), smoothstep(uGrassFar.x, uGrassFar.y, length(wp.xz - uCamPos.xz)));
    vec3 under = paintColor(paintOf(t.zw), wp, tileAverage(t.zw));
    vec3 c = mix(under, top, flatness);
    if (n.y < 0.35) c = mix(c, paintColor(4, wp, c), smoothstep(0.35, 0.1, n.y) * 0.6);
    return c;
}
// a round trunk's bark, painted (Ground look: Painted; Eddie, 2026-12-04: "use
// 2 tones for the tree trunks like with the rest of the terrain"): the bark
// tile's colour in a light and a dark tone, in soft streaks running up the
// trunk (broad round it, long up it: big masses, as the ground's), no
// texture. Textured: the tile, as the log cubes have it
vec3 paintedBark(ivec2 t, vec3 wp) {
    // the bark tile's own tones, smeared into streaks: sampled 4 x 4 (a low
    // mip), stretched long up the trunk and wavered round it, then split into
    // its light and dark tone (the tile's flat average alone read as a
    // silhouette, near black in a crown's shade)
    float layer = float(t.y * uAtlasCols + t.x);
    vec3 avg = tileAverage(t);
    float around = (wp.x + wp.z) * 0.30 + (wp.x - wp.z) * 0.11 + pnNoise(wp.xz * 0.2 + wp.y * 0.03) * 0.6;
    vec3 c = textureLod(uTiles, vec3(around, wp.y * 0.045, layer), 2.0).rgb;
    float lum = dot(c - avg, vec3(0.299, 0.587, 0.114));
    vec3 light = avg * 1.30 + 0.015, dark = avg * 0.78;
    return mix(dark, light, smoothstep(-0.012, 0.012, lum));
}
vec3 texturedBark(ivec2 t, vec3 p, vec3 bw) {
    return bw.y * tile(vec2(t), p.xz).rgb + bw.x * tile(vec2(t), vec2(p.z, -p.y)).rgb + bw.z * tile(vec2(t), vec2(p.x, -p.y)).rgb;
}
vec3 material(int s, vec3 p, vec3 bw, float up) {
    ivec4 t = slotTiles(s);
    vec3 c = vec3(0.0);
    if (bw.y > 0.0) c += bw.y * (up > 0.0 ? tile(vec2(t.xy), p.xz).rgb : tile(vec2(t.zw), p.xz).rgb);
    if (bw.x > 0.0) c += bw.x * tile(vec2(t.zw), vec2(p.z, -p.y)).rgb;
    if (bw.z > 0.0) c += bw.z * tile(vec2(t.zw), vec2(p.x, -p.y)).rgb;
    return c;
}

uniform int uShadowPass;
void main() {
    if (uShadowPass == 1) { outColor = vec4(0.0); return; }   // (the sun's shadow maps: depth only)
    vec3 n = normalize(vNormal);
    // which sides it's seen from: mostly the one it faces (sharpened, so a
    // slope is mostly one or the other, not a smear of both)
    vec3 bw = pow(abs(n), vec3(4.0));
    bw /= (bw.x + bw.y + bw.z);
    bw = max(bw - 0.02, 0.0);
    bw /= (bw.x + bw.y + bw.z);

    float w[8] = float[8](vW0.x, vW0.y, vW0.z, vW0.w, vW1.x, vW1.y, vW1.z, vW1.w);
    vec3 rgb = vec3(0.0); float sum = 0.0;
    if (vBark.y > 0u) {
        // a round trunk: its own bark tile (render/TubeMesher.h), painted or textured
        ivec2 bt = ivec2(int(vBark.x), int(vBark.y) - 1);
        rgb = uGroundPaint == 1 ? paintedBark(bt, vWorld) : texturedBark(bt, vLocal, bw);
    } else {
        for (int s = 0; s < 8; s++) {
            if (w[s] < 0.02) continue;
            rgb += w[s] * (uGroundPaint != 1 ? material(s, vLocal, bw, n.y) : paintedMaterial(s, vWorld, n));
            sum += w[s];
        }
        rgb /= max(sum, 0.001);
    }

    // the light: half a voxel out from the surface, blended from cell to cell
    vec3 p  = vLocal + n * 0.75;
    vec3 tc = p * 0.5 + 1.0;
    vec4 L  = lightAt(p);
    float sky = L.a * L.a;
    uvec3 cn = texelFetch(uCanopy, clamp(ivec2(floor(p.xz * 0.5)) + 1, ivec2(0), textureSize(uCanopy, 0) - 1), 0).rgb;
    vec3 skyTint = vec3(1.0);
    if (cn.r > 0u) {
        float cy = (vWorld.y + n.y * 0.5) * 0.5;
        float top = float(cn.b) + 1.0, bottom = float(cn.g);
        float above = cy < bottom ? float(cn.r) : float(cn.r) * clamp((top - cy) / max(1.0, top - bottom), 0.0, 1.0);
        skyTint = mix(vec3(1.0), vec3(0.30, 0.50, 0.24), clamp(above / 5.0, 0.0, 1.0));
    }
    skyTint *= texture(uTint, tc / 66.0).rgb;
    vec3 block = blockCurve(L.rgb);
    float sunVis = sunLight(vWorld + n * 0.5);
    float facing = 0.62 * mix(0.82, 1.0, sunVis) + 0.38 * max(dot(n, uLightDir), 0.0) * sunVis;
    float shade = mix(0.6, 1.0, n.y * 0.5 + 0.5);        // the cubes' face shading, smoothly (tops 1, sides ~0.8, under 0.6)
    facing *= mix(1.0, shade, 0.35);
    // ambient occlusion: the sky's light and the floor light less in creases
    // and hollows (the sun too, a little: it's soft light, not a shadow)
    float ao = uAO == 1 ? vAO : 1.0;
    vec3 lit = uSkyLight * skyTint * sky * facing * mix(1.0, ao, 0.8) + block * mix(1.0, shade, 0.5) * mix(1.0, ao, 0.5) + uAmbient * ao;

    rgb *= lit;
    if (uGroundPaint == 1) rgb = paintShade(rgb, sunVis * max(dot(n, uLightDir), 0.0) * sky);
    vec3 viewDir = normalize(vWorld - uCamPos);
    outColor = vec4(mix(rgb, fogColor(viewDir), fogAmount(vDist)), 1.0);
}
