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
int paintOf(ivec2 t) { int i = t.y * uAtlasCols + t.x; return i >= 0 && i < 256 ? (uPaintClass[i] & 255) : 0; }   // (bits 8+: the tile's tint, chunk.frag)
vec3 tileAverage(ivec2 t) { return textureLod(uTiles, vec3(0.5, 0.5, float(t.y * uAtlasCols + t.x)), 12.0).rgb; }
// painted: the top's material on the flat, the under's as it steepens (a
// grass slope shows its earth), rock on the steepest
// the grass past its cards (Settings > Grass far off: Grass): from where they
// start thinning out to where they end, the ground takes on the grass's colour
// as seen from afar, so it meets the far land's (far.frag) the same. x < 0: off
uniform vec2 uGrassFar;
uniform float uGrassLift;          // the eye over the ground past standing height (OpenGLRenderer grassLift): grass distances count it

// the ground's patterns (Settings > Ground detail; Claude, 2026-12-07; Eddie: "The paths
// currently look very flat"): a block with `ground` (blocks.toml) shows its pattern
// (data/textures/ground.png, tools/gen_ground_textures.py) on the flat, lying across
// the ground a tile every GROUND_TILE voxels, cut into 4 flat tones of its colour like
// the bark, and tilting the light by the pattern's slopes (a pebble's lit side and its
// shaded side: bump, the normal's lean, blended as the materials are)
uniform sampler2DArray uGround;
uniform int  uGroundDetail;
uniform int  uGroundLook[256];       // each atlas tile's: 0 none, 1 + its entry
uniform vec4 uGroundLooks[16];       // an entry: its tint, its pattern's layer
const float GROUND_TILE = 16.0;
float groundTone(float g) {
    float lv = clamp(g, 0.0, 0.999) * 4.0;
    float w = max(fwidth(lv), 1e-3);
    float step = clamp((fract(lv) - 1.0) / w + 1.0, 0.0, 1.0);
    return min(floor(lv) + step, 3.0) / 3.0;
}
int groundLookOf(ivec2 t) { int i = t.y * uAtlasCols + t.x; return uGroundDetail == 1 && i >= 0 && i < 256 ? uGroundLook[i] : 0; }
vec3 groundPattern(int k, vec3 wp, inout vec3 bump, float weight) {
    vec4 L = uGroundLooks[k - 1];
    vec2 uv = wp.xz / GROUND_TILE;
    // the pattern's grey, and over it the big lighter and darker worn patches from world
    // noise (they never repeat as the tile does)
    float g = texture(uGround, vec3(uv, L.w)).r + (pnFbm(wp.xz * 0.045) - 0.5) * 0.8;
    const float e = 1.0 / 256.0;
    float gx = texture(uGround, vec3(uv + vec2(e, 0.0), L.w)).r - texture(uGround, vec3(uv - vec2(e, 0.0), L.w)).r;
    float gz = texture(uGround, vec3(uv + vec2(0.0, e), L.w)).r - texture(uGround, vec3(uv - vec2(0.0, e), L.w)).r;
    bump += weight * vec3(-gx, 0.0, -gz) * 1.5;
    return L.rgb * (0.6 + 0.6 * groundTone(g));
}
vec3 paintedMaterial(int s, vec3 wp, vec3 n, inout vec3 bump, float weight) {
    ivec4 t = slotTiles(s);
    float flatness = smoothstep(0.45, 0.8, n.y);
    int look = groundLookOf(t.xy);
    vec3 top = look > 0 ? groundPattern(look, wp, bump, weight * flatness) : paintColor(paintOf(t.xy), wp, tileAverage(t.xy));
    if (uGrassFar.x >= 0.0 && paintOf(t.xy) == 1) {
        float far = smoothstep(uGrassFar.x, uGrassFar.y, length(vec2(length(wp.xz - uCamPos.xz), uGrassLift)));
        if (far > 0.0) top = mix(top, paintGrassFar(wp), far);           // (only where it shows: it's a second gather)
    }
    vec3 under = paintColor(paintOf(t.zw), wp, tileAverage(t.zw));
    vec3 c = mix(under, top, flatness);
    if (n.y < 0.35) c = mix(c, paintColor(4, wp, c), smoothstep(0.35, 0.1, n.y) * 0.6);
    return c;
}
// a round trunk's bark, painted (Ground look: Painted; Eddie, 2026-12-06:
// "We should use 2 or 4 tone textures and set colors like with the leaves"):
// the tree's bark pattern (data/textures/bark.png, tools/gen_bark_textures.py)
// wrapped round and along the tube, its grey cut into 2 or 4 flat tones (crisp
// at any distance: each step a pixel wide) and tinted with the tree's bark
// colour (decorations.toml bark_color), as the leaf cards are tinted. The
// vertex brings it all in the ground's slot weights (render/TubeMesher.h):
// round (tiles x 4096) and along (x 256) in vW0, the tint and the pattern in vW1
uniform sampler2DArray uBark;
float barkTone(float g, float n) {
    float lv = clamp(g, 0.0, 0.999) * n;
    float w = max(fwidth(lv), 1e-3);
    float base = floor(lv);
    float step = clamp((fract(lv) - 1.0) / w + 1.0, 0.0, 1.0);   // (the last pixel of a band blends into the next)
    return min(base + step, n - 1.0) / (n - 1.0);
}
vec3 paintedBark() {
    float u = (vW0.y * 255.0 * 256.0 + vW0.x * 255.0) / 4096.0;
    float v = (vW0.w * 255.0 * 256.0 + vW0.z * 255.0) / 256.0;
    int code = int(vW1.w * 255.0 + 0.5);
    float n = (code & 128) != 0 ? 2.0 : 4.0;
    float g = texture(uBark, vec3(u, v, float(code & 127))).r;
    return vW1.rgb * (0.5 + 0.75 * barkTone(g, n));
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
uniform int uCoastal;
uniform float uTime;
#include "reef.glsl"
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
    vec3 bump = vec3(0.0);
    if (vBark.y > 0u) {
        // a round trunk: its own bark tile (render/TubeMesher.h), painted or textured
        ivec2 bt = ivec2(int(vBark.x), int(vBark.y) - 1);
        rgb = uGroundPaint == 1 ? paintedBark() : texturedBark(bt, vLocal, bw);
    } else {
        for (int s = 0; s < 8; s++) {
            if (w[s] < 0.02) continue;
            rgb += w[s] * (uGroundPaint != 1 ? material(s, vLocal, bw, n.y) : paintedMaterial(s, vWorld, n, bump, w[s]));
            sum += w[s];
        }
        rgb /= max(sum, 0.001);
        bump /= max(sum, 0.001);
    }
    // the light's normal: the surface's, leaned by a ground pattern's slopes
    vec3 nl = normalize(n + bump);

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
    if (vBark.y > 0u) {
        // a trunk stands under its own crown: the leaves' green on the sky's light
        // (meant for the ground in their shade) mostly greyed, so the bark keeps
        // its own colour; and a little light comes in from round about, so a
        // trunk in deep shade isn't black
        skyTint = mix(skyTint, vec3(dot(skyTint, vec3(0.3, 0.55, 0.15))), 0.8);
        sky = max(sky, 0.3);
    }
    vec3 block = blockCurve(L.rgb);
    float sunVis = sunLight(vWorld + n * 0.5);
    float facing = 0.62 * mix(0.82, 1.0, sunVis) + 0.38 * max(dot(nl, uLightDir), 0.0) * sunVis;
    float shade = mix(0.6, 1.0, n.y * 0.5 + 0.5);        // the cubes' face shading, smoothly (tops 1, sides ~0.8, under 0.6)
    facing *= mix(1.0, shade, 0.35);
    // ambient occlusion: the sky's light and the floor light less in creases
    // and hollows (the sun too, a little: it's soft light, not a shadow)
    float ao = uAO == 1 ? vAO : 1.0;
    vec3 lit = uSkyLight * skyTint * sky * facing * mix(1.0, ao, 0.8) + block * mix(1.0, shade, 0.5) * mix(1.0, ao, 0.5) + uAmbient * ao + elementLight(vWorld);

    rgb = reefLight(rgb * lit,n.y,sky*sunVis);
    if (uGroundPaint == 1) rgb = paintShade(rgb, sunVis * max(dot(nl, uLightDir), 0.0) * sky);
    vec3 viewDir = normalize(vWorld - uCamPos);
    outColor = vec4(corruptVeil(mix(corruptSurface(reefFog(rgb)), fogColor(viewDir), fogAmount(vDist))), 1.0);
}
