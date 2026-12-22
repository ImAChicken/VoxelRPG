#version 460 core

// ── Chunk fragment shader ─────────────────────────────────
// Each voxel face shows a 4 × 4 pixel piece of its 16 × 16
// atlas tile, so the full tile spans 4 voxels and then
// repeats. Greedy quads can be 128 voxels wide, so the
// repeat has to happen here, per pixel:
//
//   1. fract() wraps the position into 0..1 within one tile
//   2. add the tile's column/row in the atlas grid
//   3. scale from "tiles" to real atlas UVs
//
// The lookup can never leave its own tile, so neighbouring
// tiles never bleed in.

in      vec2  vFacePos;
flat in vec2  vTile;
flat in float vShade;
in      float vDist;
in      vec3  vLocal;
in      vec3  vWorld;
flat in vec3  vNormal;
flat in float vGlow;
in      vec2  vSpriteUV;
flat in float vSprite;
flat in vec3  vSpriteInfo;          // sprites: picture size in tiles, its own number (chunk.vert)
uniform sampler2DArray uGrassCards; // Kenney's grass clumps (data/textures/grass_cards.png; unit 15)
uniform int   uGrassCardLayers;
uniform int   uGroundPaint;         // Settings > Ground look (paint.glsl)
uniform int   uPlantLook;           // 1: placed grass and flower sprites drawn as the grass shader's plants (Settings > Plants up close: Painted)
in      vec3  vSpriteNormal;
in      float vSpriteLow;
flat in float vPane;
in float vWave;
in float vWaveAmp;
in float vCalm;
in float vDepthW;
in float vShore;
in float vShoreD;        // voxels from the land (0 .. 3.5: Mesher.h shoreDistances)
uniform int   uWaterFalls;        // 1: a waterfall's face falls (Settings > Waterfalls), with the toon look
uniform int uCoastal;
uniform int   uWaterLook;         // 1: toon layers on the water (Settings > Water look)
uniform int   uDepthOn;           // 1: the scene's depth behind the water is here (OpenGLRenderer::beginWater)
uniform sampler2D uSceneDepth;
uniform sampler2D uBodyFoam;      // where bodies meet the water, seen from above (render/WaterMask.h; unit 24)
uniform vec4  uBodyFoamRect;      // its corner x0, z0, 1 / span; w 1: drawn this frame
uniform vec4  uDepthInfo;         // near, far, 1 / width, 1 / height
uniform int   uReflOn;            // the painted sky, for the water to reflect (render/Sky.h gSkyRefl)
uniform sampler2D uRefl0, uRefl1, uRefl2;
uniform vec3  uReflW, uReflTurn;
vec3 reflPano(sampler2D t, vec3 d, float turn) {
    float c = cos(turn), s = sin(turn);
    vec3 r = vec3(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);
    return textureLod(t, vec2(atan(r.z, r.x) / 6.2831853 + 0.5, acos(clamp(r.y, -1.0, 1.0)) / 3.14159265), 1.5).rgb;
}
float linDepth(float z) {
    float n = uDepthInfo.x, f = uDepthInfo.y;
    return 2.0 * n * f / (f + n - (z * 2.0 - 1.0) * (f - n));
}
flat in float vOnSkin;
flat in float vLeaf;
uniform float uCardRange;         // leaf cards are drawn this near (voxels; OpenGLRenderer CARD_RANGE)
uniform int uLeafStyle;
uniform int   uPlantStyle;
// Window glass (blocks.toml render = "pane", filter): uTint is the
// colour the sky light came through glass in (world/LightBake.h tint;
// white where none). uPanePass 1: drawing the panes themselves, with
// dual-source blending (OpenGLRenderer::beginPanes): outColor is the
// pane's own light, outFilter what it lets through of what's behind
uniform sampler3D uTint;
uniform int       uPanePass;
// Water (Settings: Water): 0 plain, 1 moving. uFlow: which way it
// runs over each cell column (world/LightBake.h flow; rivers from
// the generator), uWaterTiles: water's top and side tiles
uniform int       uWaterStyle;
uniform sampler2D uFlow;
uniform vec4      uWaterTiles;
uniform float     uTime;

layout(location = 0, index = 0) out vec4 outColor;
layout(location = 0, index = 1) out vec4 outFilter;

uniform sampler2D uAtlas;
uniform sampler2DArray uTiles;        // the tiles one a layer, mipmapped (Settings > Textures)
uniform sampler2DArray uHeights;      // a pack's drawn heights, one a layer (heights.png; Surface depth)
// The detailed blocks (game/DetailedBlocks.h; render/DetailTextures.h): hi-res pictures and their
// depth, one a layer; a face's tile x past the atlas's columns says one (layer y * 240 + x - 16)
uniform sampler2DArray uDetail;
uniform sampler2DArray uDetailH;
uniform vec4  uDetailSpan[64];        // each layer: voxels it covers (across, up), its depth, -
uniform int   uTexFilter;
uniform int   uShadowPass;
uniform vec2  uSkyTile;               // the sky wall's tile (-1: none)
uniform int   uSkyWalls;              // Settings > Sky walls this frame: 1 the sky (uSkyCopy, unit 23), 0 its tile
uniform sampler2D uSkyCopy;
uniform int   uAtlasCols;
uniform int   uPaintClass[256];   // each atlas tile's painted class (OpenGLRenderer::setGroundPaint: 6 grass plant, 8 + c a flower of colour c),
                                  // bits 8+ its tint (Settings > Block colours): 1 grass top, 2 grass side, 3 leaves, 4 water
uniform int   uBlockTint;         // Settings > Block colours: 0 the tiles' own, 1 from the shaders
                                  // bits 12+ of uPaintClass: the tile's depth (0..15), Settings > Surface depth
uniform float uVoxelsPerTile;   // voxels one tile stretches over
uniform int   uRelief;            // Settings > Surface depth: 0 flat, 1 on, 2 high (more steps, its own shadows)
const float RELIEF_FAR   = 44.0;  // voxels: past this the faces are flat (faded out from 60% of it)
const float RELIEF_DEPTH = 0.55;  // voxels: the deepest groove (a mortar line, a gap between planks) at full depth

// ── Surface depth (Eddie, 2026-12-11: "Screenspace displacement mapping textures on our buildings ...
// Want to try to recreate the crimson desert look. Cheap voxel terrain, but make it look nice") ──
// Parallax occlusion: each pixel of a face walks along the view ray into the face, against a height
// read from the tile's own picture (its brightness against the tile's average: mortar and the gaps
// between planks and stones are dark, so they're the grooves), and shows the texture where the ray
// meets it. The same heights bend the face's normal (the light) and shade the grooves; High also
// walks toward the sun for the stones' own shadows. Only near (RELIEF_FAR), only tiles marked with a
// depth (main.cpp: building stone, brick, planks, rock ...), never sprites, water, leaves or glass
// (avgL < 0: the tile's grooves are its light pixels, mortar lighter than the bricks: AtlasTexture lightGrooves;
// avgL > 9: drawn, heights.png; avgL > 19: a detailed block's, uDetailH. sc: voxels the picture covers)
float reliefH(vec2 fp, float layer, float lod, float avgL, vec2 sc) {
    if (avgL > 19.0) return textureLod(uDetailH, vec3(fp / sc, layer), lod).r;           // (a detailed block)
    if (avgL > 9.0) return textureLod(uHeights, vec3(fp / sc, layer), lod).r;            // (drawn: heights.png)
    float l = dot(textureLod(uTiles, vec3(fp / sc, layer), lod).rgb, vec3(0.299, 0.587, 0.114));
    float k = (l / abs(avgL) - 1.0) * 1.6;
    return clamp(0.5 + (avgL < 0.0 ? -k : k), 0.0, 1.0);
}
// the face's two directions in the world, as chunk.vert lays the texture (facePos x, y)
void faceAxes(vec3 n, out vec3 T, out vec3 B) {
    if (abs(n.y) > 0.5)  { T = vec3(1, 0, 0); B = vec3(0, 0, 1); }
    else if (n.z > 0.5)  { T = vec3(1, 0, 0); B = vec3(0, -1, 0); }
    else if (n.z < -0.5) { T = vec3(-1, 0, 0); B = vec3(0, -1, 0); }
    else if (n.x < -0.5) { T = vec3(0, 0, 1); B = vec3(0, -1, 0); }
    else                 { T = vec3(0, 0, -1); B = vec3(0, -1, 0); }
}
uniform float uGrassLift;          // the eye over the ground past standing height (OpenGLRenderer grassLift): grass distances count it
uniform float uPlantReach;        // placed grass and flowers drawn by the grass shader this near (0: off)
uniform vec2  uTileUV;          // size of one tile in atlas UVs
uniform vec3  uCamPos;
uniform usampler2D uCanopy;     // leaves over each cell column: count, lowest and highest leaf cell
uniform sampler3D uLight;       // the baked light layer for this section (66³ cells, RGB = block light, A = sky)

// ── Lighting and haze, shared with the distant terrain ──
uniform vec3  uSkyLight;        // full sky light now (sun by day, blue moon by night)
uniform vec3  uLightDir;        // toward the sun or moon
uniform vec3  uAmbient;         // the floor, deep inside rock
uniform vec3  uFogHorizon, uFogSunGlow, uSunDir;
uniform float uFogDensity, uSeamStart, uSeamEnd, uSeamHaze, uNight;

#include "fog.glsl"
uniform vec3 uWind;
#include "waves.glsl"

// How bright block light is by its baked level (0..1). Settings >
// Graphics > Light fade: 0 classic (squared: bright close, gone well
// before the light's reach), 1 gentle (carries out to its full reach)
uniform int uLightCurve;
#include "terrainlight.glsl"
#include "vegetation.glsl"
#include "paint.glsl"

// A placed grass or flower sprite as the grass shader draws its plants
// (Settings > Plants up close: Painted), for past the reach the grass shader
// draws them in: the picture a Kenney clump coloured root to tip like the
// blades (the painted ground's own colour at the root), a flower three round
// five-lobed heads in its colour (paint.glsl PAINT_FLOWER) over it. Eddie,
// 2026-12-03: "We also need new plant billboards that more closely match the
// shader plants"
vec4 paintedPlant(int pc, vec2 spriteUV, vec3 info, vec3 w) {
    vec2 uvn = clamp(spriteUV / info.xy, 0.0, 1.0);                // 0 top-left .. 1 bottom-right of the whole picture
    float layer = floor(info.z * float(max(uGrassCardLayers, 1)));
    vec4 tex = texture(uGrassCards, vec3(uvn.x, uvn.y * 0.95 + 0.05, layer));   // (a little of the card's top left off: the clump fills the sprite)
    float t = 1.0 - uvn.y;                                          // 0 the root .. 1 the top
    float tone = step(0.5, fract(info.z * 7.13));
    vec3 ground = vec3(0.36, 0.55, 0.2), tip = ground * vec3(1.25, 1.2, 0.85);
    if (uGroundPaint == 1) { Grass g = grassAt(w.xz); ground = grassGround(g); tip = grassTip(g, tone); }   // (gathered once)
    vec3 root = ground * mix(0.68, 0.78, tone);
    vec3 col = mix(root, tip, smoothstep(0.02, 0.95, t)) * mix(0.84, 1.03, tex.r);   // (lighter than the cards: a sprite is lit darker at its base)
    float a = tex.a;
    if (pc >= 8) {
        // three heads up top, on the clump's tallest
        vec3 fc = PAINT_FLOWER[min(pc - 8, 7)];
        for (int i = 0; i < 3; i++) {
            float fi = float(i);
            vec2 c = vec2(0.25 + 0.25 * fi + (fract(info.z * (3.1 + fi)) - 0.5) * 0.12, 0.16 + fract(info.z * (5.7 + fi)) * 0.14);
            vec2 q = (uvn - c) / vec2(0.11, 0.11 * info.x / info.y);
            float r = length(q), ang = atan(q.y, q.x);
            if (r < 0.78 + 0.18 * cos(ang * 5.0)) { col = r < 0.28 ? mix(fc, vec3(0.95, 0.78, 0.25), 0.7) : fc * mix(1.08, 0.9, r); a = 1.0; }
        }
    }
    return vec4(col, a);
}
vec3 blockCurve(vec3 l) { return uLightCurve == 0 ? l * l * 1.5 : pow(l, vec3(1.1)) * 1.25; }

#include "glowlake.glsl"
#include "reef.glsl"
void main() {
    // a sky wall (blocks.toml sky_wall; docs/world/dungeons.md "Skybox blocks"): the sky drawn behind the world
    // this frame, copied before the world (OpenGLRenderer::copySky), so a wall of them is open sky going on
    // for ever and hides what's past it. Settings > Sky walls: Plain draws its tile (uSkyWalls 0)
    if (uSkyWalls == 1 && vSprite < 0.5 && vTile == uSkyTile && uShadowPass == 0) {
        outColor = vec4(texelFetch(uSkyCopy, ivec2(gl_FragCoord.xy), 0).rgb, 1.0);
        outFilter = vec4(0.0);
        return;
    }
    vec2 facePos = vFacePos;
    float waterGlint = 0.0;
    if (uWaterStyle == 1 && vSprite < 0.5 && (vTile == uWaterTiles.xy || vTile == uWaterTiles.zw)) {
        // moving water: rivers carry the surface downstream (faster
        // where they drop), falls at their steps run down, still
        // water barely drifts
        vec2 fl = texture(uFlow, (vLocal.xz * 0.5 + 1.0) / 66.0).rg;
        float run = length(fl);
        if (vNormal.y > 0.5) {
            facePos -= fl * uTime * 9.0;
            facePos += vec2(sin(uTime * 0.7 + vWorld.z * 0.21), cos(uTime * 0.6 + vWorld.x * 0.19)) * (0.35 - 0.25 * min(run, 1.0));
            // streaks along the current
            vec2 across = run > 0.01 ? vec2(-fl.y, fl.x) / run : vec2(0.0);
            float lines = sin(dot(vWorld.xz, across) * 1.7 + sin(dot(vWorld.xz, fl) * 0.3 - uTime * 3.0) * 1.5);
            waterGlint = run * smoothstep(0.8, 1.0, lines) * (0.5 + 0.5 * sin(dot(vWorld.xz, fl) * 0.11 - uTime * 1.3)) * 0.14;
        } else if (abs(vNormal.y) < 0.5 && run > 0.05) {
            facePos.y -= uTime * 14.0;                   // a fall: down the face
            waterGlint = 0.06;
        }
    }
    // a detailed block's face (game/DetailedBlocks.h): its layer and the voxels its picture covers
    bool detailed = vSprite < 0.5 && vTile.x >= float(uAtlasCols);
    int  dLayer = detailed ? int(vTile.y) * 240 + int(vTile.x) - 16 : 0;
    vec2 detailSc = detailed ? uDetailSpan[clamp(dLayer, 0, 63)].xy : vec2(uVoxelsPerTile);
    // ── Surface depth: walk the view ray into the face (see reliefH) ──
    vec3 reliefN = vec3(0.0);           // the bent normal (0: none)
    // (out here: derivatives in step for every pixel)
    float reliefLod = max(detailed ? textureQueryLod(uDetail, facePos / detailSc).x : textureQueryLod(uTiles, facePos / uVoxelsPerTile).x, 0.0);
    float reliefShade = 1.0;            // the grooves' own shade, and High's self-shadow
    {
        int rti = int(vTile.y) * uAtlasCols + int(vTile.x);
        float depth = detailed ? uDetailSpan[clamp(dLayer, 0, 63)].z
                    : rti >= 0 && rti < 256 ? float((uPaintClass[rti] >> 12) & 15) / 15.0 : 0.0;
        if (uRelief > 0 && uShadowPass == 0 && depth > 0.0 && vSprite < 0.5 && vWave < 0.5 && vLeaf < 0.5 && vOnSkin < 0.5 && vDist < RELIEF_FAR) {
            float fade = 1.0 - smoothstep(RELIEF_FAR * 0.6, RELIEF_FAR, vDist);
            float D = RELIEF_DEPTH * depth * fade;
            float layer = detailed ? float(dLayer) : vTile.y * float(uAtlasCols) + vTile.x;
            vec2 sc = detailSc;
            float avgL = 20.0;                                          // (a detailed block: its own heights)
            if (!detailed) {
                avgL = max(dot(textureLod(uTiles, vec3(0.5, 0.5, layer), 12.0).rgb, vec3(0.299, 0.587, 0.114)), 0.03);
                if (((uPaintClass[rti] >> 16) & 1) == 1) avgL = -avgL;     // (light grooves)
                if (((uPaintClass[rti] >> 17) & 1) == 1) avgL = 10.0;      // (its heights drawn)
            }
            float lod = reliefLod;
            vec3 T, B; faceAxes(vNormal, T, B);
            vec3 V = normalize(uCamPos - vWorld);
            vec3 vt = vec3(dot(V, T), dot(V, B), dot(V, vNormal));
            vec2 dir = -vt.xy / max(vt.z, 0.3) * D;            // facePos across the full depth (steep looks: held back)
            int steps = uRelief == 2 ? 20 : 10;
            float stepD = 1.0 / float(steps);
            float rayD = 0.0;                                   // 0 the surface .. 1 the deepest
            vec2 fp = facePos;
            float h = reliefH(fp, layer, lod, avgL, sc), prevH = h, prevRay = 0.0;
            for (int i = 0; i < 20; i++) {
                if (i >= steps || 1.0 - h <= rayD) break;
                prevH = h; prevRay = rayD;
                rayD += stepD;
                fp = facePos + dir * rayD;
                h = reliefH(fp, layer, lod, avgL, sc);
            }
            // between the last two steps, where the ray crossed
            float a = (1.0 - prevH) - prevRay, b = rayD - (1.0 - h);
            float t = a / max(a + b, 1e-4);
            float hitD = mix(prevRay, rayD, t);
            facePos = facePos + dir * hitD;
            // the bent normal from the heights around it (a texel apart)
            vec2 e = detailed ? sc * (2.0 / 256.0) : vec2(uVoxelsPerTile / 16.0);   // (a texel or two)
            float hx = reliefH(facePos + vec2(e.x, 0.0), layer, lod, avgL, sc) - reliefH(facePos - vec2(e.x, 0.0), layer, lod, avgL, sc);
            float hy = reliefH(facePos + vec2(0.0, e.y), layer, lod, avgL, sc) - reliefH(facePos - vec2(0.0, e.y), layer, lod, avgL, sc);
            float hHere = reliefH(facePos, layer, lod, avgL, sc);
            reliefN = normalize(vNormal - (T * hx * (D / (2.0 * e.x)) + B * hy * (D / (2.0 * e.y))));
            reliefShade = mix(1.0, 0.55 + 0.45 * hHere, depth * fade * 0.8);   // the grooves darker (light gets in less)
            // High: the face's own shadows, walking toward the sun
            if (uRelief == 2) {
                vec3 Ls = vec3(dot(uLightDir, T), dot(uLightDir, B), dot(uLightDir, vNormal));
                if (Ls.z > 0.05) {
                    vec2 sdir = Ls.xy / max(Ls.z, 0.2) * D;
                    float lit = 1.0, sd = 1.0 - hHere;
                    for (int i = 1; i <= 6; i++) {
                        float r = sd * float(i) / 6.0;
                        float hs = reliefH(facePos + sdir * r, layer, lod, avgL, sc);
                        lit = min(lit, 1.0 - clamp(((hs - hHere) - r) * 2.5, 0.0, 1.0) * 0.38);
                    }
                    reliefShade *= mix(1.0, lit, fade);
                }
            }
        }
    }
    vec2 inTile = fract(facePos / uVoxelsPerTile);
    vec2 uv     = (vTile + inTile) * uTileUV;
    if (vSprite > 0.5) uv = (vTile + vSpriteUV) * uTileUV;      // sprites: the whole picture once

    vec4 color;
    // leaves under cards (Settings > Leaves: Cards; render/LeafCards.h): a dark
    // solid core, the crown's inside (the cards over it are the leaves)
    // (far off, past the cards' reach, the leaf blocks themselves: the trees' far look)
    bool leafCore = uLeafStyle == 2 && vLeaf > 1.5 && vDist < uCardRange;
    // (near, the crowns' soft middles stand in for these cubes: render/CrownMesher.h;
    // they still cast in the sun's maps)
    if (leafCore && uShadowPass == 0) discard;
    // leaves, soft: the leaf picture twice the size (clumps of leaves, not a pixel grid)
    if (uLeafStyle == 1 && vLeaf > 0.5) {
        facePos *= 0.5;
        inTile = fract(facePos / uVoxelsPerTile);
        uv = (vTile + inTile) * uTileUV;
    }
    if (detailed)                                                 // a detailed block: its own picture (render/DetailTextures.h)
        color = texture(uDetail, vec3(facePos / detailSc, float(dLayer)));
    else if (uTexFilter == 1 && vSprite < 0.5)                    // Settings > Textures: Smooth far (mipmaps; AtlasTexture tile array)
        color = texture(uTiles, vec3(facePos / uVoxelsPerTile, vTile.y * float(uAtlasCols) + vTile.x));
    else
        color = texture(uAtlas, uv);
    if (leafCore) color = vec4(textureLod(uTiles, vec3(0.5, 0.5, vTile.y * float(uAtlasCols) + vTile.x), 12.0).rgb * 0.42, 1.0);
    // ── Block colours from the shaders (Settings > Block colours; Eddie, 2026-12-09: "Leaf and grass blocks
    // may want to be in greyscale so color can be applied. Same with water so it can match the color of our
    // shader") ── A tinted tile's own colours are kept only as light and shade (its brightness against its
    // average: a tile drawn in greys works the same), coloured by what the rest of the world uses: grass by
    // the biomes' grass (paint.glsl, as the blades and the painted ground), a grass block's side only where
    // its picture is green (the turf, not the earth), leaves by their tile's average (as the leaf cards and
    // crowns), water by the water's own colour
    if (uBlockTint == 1 && vSprite < 0.5 && !leafCore && !detailed) {
        int ti = int(vTile.y) * uAtlasCols + int(vTile.x);
        int tc = ti >= 0 && ti < 256 ? (uPaintClass[ti] >> 8) : 0;
        if (tc > 0) {
            vec3 avg = textureLod(uTiles, vec3(0.5, 0.5, vTile.y * float(uAtlasCols) + vTile.x), 12.0).rgb;
            const vec3 LUM = vec3(0.299, 0.587, 0.114);
            float d = clamp(dot(color.rgb, LUM) / max(dot(avg, LUM), 0.02), 0.35, 1.8);
            vec3 tint = avg;
            if (tc <= 2 && uGroundPaint == 1) tint = grassGround(grassAt(vWorld.xz));
            if (tc == 4) tint = vec3(0.22, 0.46, 0.52);                 // (the waves' body: shallow, toward deep)
            vec3 t = tint * mix(1.0, d, 0.85);
            if (tc == 2) color.rgb = mix(color.rgb, t, smoothstep(0.01, 0.08, color.g - max(color.r, color.b)));
            else color.rgb = t;
        }
    }

    // placed grass and flowers near the camera: the grass shader draws them
    // (Settings > Plants up close); across the last fifth of its reach the
    // sprite's shape grows back in as the painted one thins out
    if (vSprite > 0.5 && uPlantLook == 1) {
        int ti = int(vTile.y) * uAtlasCols + int(vTile.x);
        int pc = ti >= 0 && ti < 256 ? (uPaintClass[ti] & 255) : 0;
        if (pc == 6 || pc >= 8) color = paintedPlant(pc, vSpriteUV, vSpriteInfo, vWorld);
    }
    if (vSprite > 0.5 && uPlantReach > 0.0 && uShadowPass == 0) {
        int ti = int(vTile.y) * uAtlasCols + int(vTile.x);
        int pc = ti >= 0 && ti < 256 ? (uPaintClass[ti] & 255) : 0;
        if (pc == 6 || pc >= 7) {
            float back = smoothstep(uPlantReach * 0.8, uPlantReach, length(vec2(length(vWorld.xz - uCamPos.xz), uGrassLift)));   // (as the grass shader counts it: across the ground, with the lift)
            // A moving alpha cutoff drops every opaque texel together. Anchor
            // the coverage pattern in sprite UVs so it travels with the plant.
            if (back <= 0.0) discard;
            if (back < 1.0) {
                vec2 cell = floor(vSpriteUV * 16.0);
                float rank = fract(52.982 * fract(dot(cell, vec2(0.06711, 0.00584)) + vSpriteInfo.z));
                if (rank >= back) discard;
            }
        }
    }
    // Cut-out pixels (gaps between leaves)
    if (color.a < 0.1) discard;
    if (uShadowPass == 1) {                     // (the sun's shadow maps: depth only; render/Shadows.h)
        if (vSprite > 0.5) discard;             // (plants cast none: grass shading itself all over)
        outColor = vec4(0.0); return;
    }
    outFilter = vec4(0.0);

    // light half a voxel out in front of the face, so a face takes
    // the light of the air it faces
    // Across the face the light blends smoothly from cell to cell;
    // along the normal it is pinned to the centre of the cell holding
    // that air voxel (and the next cell out, whichever is brighter), so
    // a face never blends in the solid cell behind it — otherwise
    // ground at odd and even heights would shade differently
    vec3 cellN = vOnSkin > 0.5 ? vec3(0.0, 1.0, 0.0) : vNormal;   // (a plant's slope: still the air cell over its root)
    vec3 p  = vLocal + cellN * 0.5;
    vec3 an = abs(cellN);
    vec3 tc = mix(p * 0.5 + 1.0, floor(p * 0.5) + 1.5, an);
    vec4 L  = max(texture(uLight, tc / 66.0), texture(uLight, (tc + cellN) / 66.0));
    float sky = L.a * L.a;                       // a gentler fall-off into shade
    // Under leaves the sky comes through filtered: dim, and mostly
    // green (the bake lets it through and counts the leaves above)
    uvec3 cn = texelFetch(uCanopy, clamp(ivec2(floor(p.xz * 0.5)) + 1, ivec2(0), textureSize(uCanopy, 0) - 1), 0).rgb;
    vec3 skyTint = vec3(1.0);
    if (cn.r > 0u) {
        float cy = (vWorld.y + cellN.y * 0.5) * 0.5;
        float top = float(cn.b) + 1.0, bottom = float(cn.g);
        float above = cy < bottom ? float(cn.r) : float(cn.r) * clamp((top - cy) / max(1.0, top - bottom), 0.0, 1.0);
        float shade = clamp(above / 5.0, 0.0, 1.0);
        skyTint = mix(vec3(1.0), vec3(0.30, 0.50, 0.24), shade);
    }
    skyTint *= texture(uTint, tc / 66.0).rgb;       // through coloured glass
    vec3 block = blockCurve(L.rgb);
    // sun / moon side brighter, the rest lit by the sky dome
    vec3 nrm = vNormal;
    if (vSprite > 0.5 && uPlantStyle == 1) nrm = normalize(vSpriteNormal);    // a rounded clump
    if (vOnSkin > 0.5) nrm = normalize(mix(normalize(nrm + vNormal - vec3(0.0, 1.0, 0.0)), vNormal, 0.4));  // tipped with the slope it grows on, and closer to it
    if (dot(reliefN, reliefN) > 0.5) nrm = reliefN;              // Surface depth: the stones' and boards' own slopes
    // leaves, soft: lit as a rounded mass, not as cubes. Out from the canopy:
    // up near its top, down near its bottom (the column's leaves, uCanopy),
    // and outward where it thins toward its edge (the next columns')
    if (uLeafStyle == 1 && vLeaf > 0.5) {
        ivec2 c0 = ivec2(floor(p.xz * 0.5)) + 1, hiC = textureSize(uCanopy, 0) - 1;
        uvec3 cc = texelFetch(uCanopy, clamp(c0, ivec2(0), hiC), 0).rgb;
        float lo = float(cc.g), hi = float(cc.b) + 1.0;
        float h = clamp(((vWorld.y * 0.5) - lo) / max(1.0, hi - lo), 0.0, 1.0) * 2.0 - 1.0;   // -1 bottom .. 1 top
        float gx = float(texelFetch(uCanopy, clamp(c0 + ivec2(2, 0), ivec2(0), hiC), 0).r) - float(texelFetch(uCanopy, clamp(c0 - ivec2(2, 0), ivec2(0), hiC), 0).r);
        float gz = float(texelFetch(uCanopy, clamp(c0 + ivec2(0, 2), ivec2(0), hiC), 0).r) - float(texelFetch(uCanopy, clamp(c0 - ivec2(0, 2), ivec2(0), hiC), 0).r);
        vec3 rounded = normalize(vec3(-gx * 0.35, h * 1.2 + 0.25, -gz * 0.35) + vNormal * 0.35);
        nrm = rounded;
    }
    // Sun shading: tops of the ground (and plants on it) turn with the hillside
    if ((vNormal.y > 0.5 || vSprite > 0.5) && vOnSkin < 0.5) {
        float nt = nearTerrain(vWorld);
        if (nt > 0.0) nrm = normalize(mix(nrm, terrainNormal(vWorld.xz), nt * (vSprite > 0.5 ? 0.5 : 0.8)));
    }
    float sunVis = sunLight(vWorld + vNormal * 0.5);
    float facing = 0.62 * mix(0.82, 1.0, sunVis) + 0.38 * max(dot(nrm, uLightDir), 0.0) * sunVis;
    facing *= mix(1.0, vShade, 0.35);
    if (vSprite > 0.5 && uPlantStyle == 1) facing *= mix(0.72, 1.0, clamp(vSpriteLow * 1.4, 0.0, 1.0));   // darker in among the stems
    vec3 lit = uSkyLight * skyTint * sky * facing + block * mix(1.0, vShade, 0.5) + uAmbient;
    // the crown's core under leaf cards: one flat colour, the same on every
    // side (only a backdrop for the cards, Eddie: "all the voxels should just
    // be a single color"): no face shading, no sun direction
    if (leafCore) lit = uSkyLight * skyTint * sky * 0.72 + block + uAmbient;
    if (uVegetationShader == 1 && vLeaf > 0.5 && !leafCore)
        lit = uSkyLight * skyTint * sky * canopyLight(nrm, uLightDir, sunVis, 1.0 - vShade, 0.5) + block + uAmbient;
    lit += elementLight(vWorld);
    if (vGlow > 0.5) lit = vec3(1.15);           // glowing blocks show at full brightness

    vec3 rgb = color.rgb * lit * reliefShade;
    if (vGlow >= 2.0) {
        int links = int(vGlow) - 2;
        vec2 p = fract(vFacePos) - 0.5;
        bool alongX = (links & (p.x < 0.0 ? 1 : 2)) != 0;
        bool alongY = (links & (p.y < 0.0 ? 4 : 8)) != 0;
        float d = length(p);
        if (alongX) d = min(d, abs(p.y));
        if (alongY) d = min(d, abs(p.x));
        float aa = clamp(length(fwidth(vFacePos)), 0.025, 0.35);
        float tube = 1.0 - smoothstep(0.18-aa, 0.18+aa, d);
        rgb = vec3(0.035,0.021,0.05) + color.rgb * (tube + 0.7*exp(-6.0*d))
              + vec3(0.63) * (1.0-smoothstep(0.045,0.08+aa,d));
    }
    rgb += waterGlint * lit;                     // light on the moving water
    vec3 viewDir = normalize(vWorld - uCamPos);
    float alpha = color.a;
    // ── The water's top with waves (Settings > Water: Waves) ──
    // Its slope from the same waves the vertices move by, plus fine ripples
    // everywhere; the sky reflected, more at a glancing look (Fresnel); the
    // sun's glint; darker and less see-through deep, clear in the shallows;
    // foam along the shore
    if (vWave > 0.5) {
        // From below the sea, look through a refracted sky window.
        float waterWeb = 0.0;                    // (its white lines, for the glow)
        if(uSubmerged!=0 && !gl_FrontFacing) {
            vec2 tilt;
            waveAt(vWorld.xz,uTime,tilt);
            vec3 inward=normalize(vec3(tilt.x*vWaveAmp,-1.0,tilt.y*vWaveAmp));
            vec3 ray=refract(viewDir,inward,1.333);
            float window=smoothstep(0.0,0.36,ray.y);
            if(uSubmerged==2) {
                // The same web as from above (Eddie, 2026-12-21: "see the same surface texture"), carried by the
                // same flow in two phases: white lines on a bright blue, the sky through it overhead. The screen
                // passes add the water between (render/Underwater.h)
                vec2 fl=texture(uFlow,(vLocal.xz*0.5+1.0)/66.0).rg;
                float pA=fract(uTime/8.0), pB=fract(uTime/8.0+0.5);
                float share=length(fl)>0.001 ? abs(2.0*pA-1.0) : 0.0;
                vec2 cA=(vWorld.xz-(share>0.0 ? fl*pA*72.0 : fl*0.0))/7.0;
                float ca=length(fwidth(vWorld.xz))/7.0;
                float gap=0.02+ca*0.3, aw=max(ca*0.7,0.012);
                float web=0.0, web2=0.0;
                if(uWaterLook>=1) {
                    web=1.0-smoothstep(-aw,aw,wvBlobs(cA,uTime,gap));
                    web2=1.0-smoothstep(-aw,aw*2.0,wvBlobs(cA*1.35+vec2(31.3,17.1),uTime*1.3,0.03+ca*0.4));
                    if(share>0.0) web=mix(web,1.0-smoothstep(-aw,aw,wvBlobs((vWorld.xz-fl*pB*72.0+vec2(13.7,7.1))/7.0,uTime,gap)),share);
                    float fine=1.0-smoothstep(0.2,0.55,ca);
                    web*=fine; web2*=fine;
                }
                if(uBodyFoamRect.w>0.5) {                              // the foam round whoever's at the surface
                    vec2 fuv=(vWorld.xz-uBodyFoamRect.xy)*uBodyFoamRect.z; fuv.y=1.0-fuv.y;
                    if(all(greaterThan(fuv,vec2(0.0))) && all(lessThan(fuv,vec2(1.0))))
                        web=max(web,smoothstep(0.25,0.45,textureLod(uBodyFoam,fuv,2.0).a*2.2+textureLod(uBodyFoam,fuv,3.3).a*3.0)*smoothstep(4.0,11.0,length(vWorld-uCamPos)));
                }
                vec3 day=uSkyLight*max(sky,0.12);
                vec3 blue=mix(vec3(0.03,0.30,0.46),vec3(0.20,0.66,0.80),window)*day;
                blue*=1.0+0.22*web2;
                float sunSpot=pow(max(dot(length(ray)>0.0 ? ray : viewDir,uSunDir),0.0),48.0)*(1.0-uNight);
                vec3 c=mix(blue,vec3(0.90,0.98,1.0)*day,web*0.85)+uSkyLight*sunSpot*0.7*sky;
                { float gf, g=glowWater(vWorld,gf); c=mix(c,glowColor(vWorld,web,uTime,day),g*0.85)+uGlowPal[1]*gf; }
                outColor=vec4(corruptVeil(c),max(web,1.0-0.45*window));
                return;
            }
            vec3 ceiling=mix(vec3(0.01,0.26,0.48)*uSkyLight,
                             fogColor(ray)*0.74+vec3(0.01,0.11,0.14)*uSkyLight,window);
            outColor=vec4(reefFog(ceiling),1.0-0.55*window);
            return;
        }
        vec2 fl = texture(uFlow, (vLocal.xz * 0.5 + 1.0) / 66.0).rg;
        vec2 wp = vWorld.xz - fl * uTime * 9.0;
        vec2 g;
        waveAt(wp, uTime, g);
        g *= vWaveAmp;
        float detailW=1.0-smoothstep(28.0,132.0,vDist);
        vec2 g2=vec2(0);
        if(detailW>0.0) waveAt(wp * 3.1 + vec2(17.0, 5.0), uTime * 1.7, g2);       // fine ripples
        g = g * mix(0.12,1.0,detailW) + g2 * (0.035*detailW);
        vec3 n = normalize(vec3(-g.x, 1.0, -g.y));
        float facingV = max(dot(-viewDir, n), 0.0);
        float fres = 0.02 + 0.98 * pow(1.0 - facingV, 5.0);
        vec3 r = reflect(viewDir, n);
        r.y = abs(r.y);
        vec3 skyRefl = mix(fogColor(r), uSkyLight * vec3(0.55, 0.7, 1.0), clamp(r.y * 1.4, 0.0, 1.0) * 0.6) * (0.25 + 0.75 * sky) * skyTint;
        vec3 deepC = vec3(0.035, 0.13, 0.20), shallowC = vec3(0.16, 0.40, 0.40);
        vec3 body = mix(shallowC, deepC, vDepthW) * mix(vec3(1.0), color.rgb * 2.2, 0.25) * lit;
        float sunVisW = sunLight(vWorld + vec3(0.0, 0.5, 0.0));
        float spec = pow(max(dot(r, uSunDir), 0.0), mix(18.0,105.0,detailW)) * mix(0.09,0.72,detailW) * sunVisW * sky * (1.0 - uNight);
        float foam = smoothstep(0.3, 1.0, vCalm) * (0.55 + 0.45 * sin(dot(vWorld.xz, vec2(0.9, 1.3)) + uTime * 1.3));
        bool tropicalSea=uCoastal!=0 && abs(vWorld.y-160.0)<1.0;
        if(tropicalSea && vDist>=104.0) {
            // The coastal pass below supplies the whole color beyond the blend.
            rgb=body;
            alpha=1.0;
        } else if (uWaterLook >= 1) {
            // ── Toon (Settings > Water look) ──
            // how much water is in front of the ground here (the scene's depth
            // behind it), straight down: the shore's line where it meets anything
            float thick = 99.0;
            if (uDepthOn == 1) {
                float zs = texture(uSceneDepth, gl_FragCoord.xy * uDepthInfo.zw).r;
                thick = max(linDepth(zs) - linDepth(gl_FragCoord.z), 0.0) * max(abs(viewDir.y), 0.25);
            }
            float run2 = min(length(fl), 1.0);
            // the flow in two phases (Claude, 2026-12-03): a pattern carried by a flow that
            // changes from place to place (a bend, a step down) is pulled out further the
            // longer it's carried, into streaks along the step; so two copies, each carried
            // for FP seconds and then started again, half a period apart, crossfaded (the one
            // starting again unseen). Still water: one copy
            const float FP = 8.0;
            float fp0 = fract(uTime / FP), fp1 = fract(uTime / FP + 0.5);
            float fw = run2 > 0.001 ? abs(2.0 * fp0 - 1.0) : 0.0;          // (the second copy's share)
            vec2 wpA = vWorld.xz - fl * fp0 * FP * 9.0, wpB = vWorld.xz - fl * fp1 * FP * 9.0 + vec2(13.7, 7.1);
            if (run2 > 0.001) {
                vec2 gA, gB;
                float hA = waveAt(wpA, uTime, gA), hB = waveAt(wpB, uTime, gB);
                vec2 gm = mix(gA, gB, fw) * vWaveAmp, g2m;
                waveAt(mix(wpA, wpB, step(0.5, fw)) * 3.1 + vec2(17.0, 5.0), uTime * 1.7, g2m);
                gm = gm * mix(0.12,1.0,detailW)+g2m*(0.035*detailW);
                n = normalize(vec3(-gm.x, 1.0, -gm.y));
                facingV = max(dot(-viewDir, n), 0.0);
                fres = 0.02 + 0.98 * pow(1.0 - facingV, 5.0);
                r = reflect(viewDir, n); r.y = abs(r.y);
            }
            float h; { vec2 gq; h = run2 > 0.001 ? mix(waveAt(wpA, uTime, gq), waveAt(wpB, uTime, gq), fw) : waveAt(wp, uTime, gq); }
            if (run2 <= 0.001) wpA = wp;
            // a clear, bright blue (deeper, darker), the toon palette
            body = mix(vec3(0.10, 0.50, 0.66), vec3(0.02, 0.26, 0.47), vDepthW) * lit;
            // the painted sky in it
            if (uReflOn == 1) {
                vec3 pr = uReflW.x * reflPano(uRefl0, r, uReflTurn.x) + uReflW.y * reflPano(uRefl1, r, uReflTurn.y) + uReflW.z * reflPano(uRefl2, r, uReflTurn.z);
                skyRefl = mix(skyRefl, pr * (0.35 + 0.65 * sky) * skyTint, 0.8);
            }
            // the water's own pattern (after Eddie's Wind Waker reference, our
            // own code): two layers of round blots drifting apart, wobbling
            // sideways, shifted with the waves' height as seen at an angle; the
            // first a second blue, the second the foam (more on a running river,
            // by the shore, on the crests; the troughs pull it under)
            vec2 bp = (uWaterLook == 2 ? wp : vWorld.xz) * 0.25;
            bp += viewDir.xz / max(-viewDir.y, 0.2) * h * 0.02;                 // (parallax)
            float d1 = uTime * 0.07 + (bp.x + bp.y), d2 = uTime * 0.5 + (bp.x + bp.y + 0.25) * 1.3;
            vec2 wob = vec2(sin(d1) * 0.15 + sin(d2) * 0.05, cos(d1) * 0.15 + cos(d2) * 0.05);
            float crest = smoothstep(-0.5, 0.6, h);
            float amount = clamp(0.25 + 0.6 * run2 + 0.4 * vCalm, 0.0, 1.0) * crest;
            float aa = length(fwidth(bp)) * 1.2;
            float tone, openFoam;
            float near = 1.0 - smoothstep(0.0, 3.5, vShoreD);                // (1 at the land, 0 from 3.5 voxels out)
            if (uWaterLook == 2) {                                          // (Toon (blots): the look before the web)
                tone = wvBlots(bp + wob, 0.0, aa);
                openFoam = wvBlots(vec2(9.7, 3.1) - bp - wob.yx, -0.035 + 0.11 * amount, aa) * step(0.05, amount);
            } else {
                // the web: the thin gaps between packed blobs (waves.glsl wvBlobs),
                // a blob about 7 voxels across; wider on a running river and near
                // the land; a second, finer layer of blobs a second blue under it.
                // Faded to the colour it averages to where it's too fine to draw
                vec2 cpOff = viewDir.xz / max(-viewDir.y, 0.2) * h * 0.02 + wob * 0.6;
                vec2 cp = wpA / 7.0 + cpOff, cpB = wpB / 7.0 + cpOff;
                float ca = length(fwidth(cp));                              // (cells a pixel)
                // kept out to where a cell is a few pixels across (Eddie, 2026-12-03: "the
                // voronoi fades at a very close distance"); its lines at least most of a
                // pixel wide on the way, so they thin out evenly instead of breaking up
                // ... sooner the lower the look across the water (Eddie, 2026-12-03: "at this angle
                // we don't need it drawn that far. Though from above, it should definitely be drawn
                // that far"): looking along it the cells crowd into thin stripes toward the far
                // shore, so at a glance across (under about 6 degrees) it fades 2.5 times nearer;
                // from 30 degrees up, as far as before
                float glance = mix(2.5, 1.0, smoothstep(0.1, 0.5, -viewDir.y));
                float fine = 1.0 - smoothstep(0.2, 0.55, ca * glance);
                float gap = 0.015 + 0.02 * clamp(0.6 * run2 + 0.5 * near * near, 0.0, 1.0);
                float gapE = gap + ca * 0.3;
                // (each copy cut crisp, then the two crossfaded: mixing their distances
                // instead kept only where both copies' lines crossed, the web in pieces)
                float web = wvBlobs(cp, uTime, gapE);
                float wa = max(fwidth(web) * 0.7, 1e-4);                     // (a true distance: its edge a pixel wide)
                openFoam = 1.0 - smoothstep(-wa, wa, web);
                vec2 cq = cp * 1.35 + vec2(31.3, 17.1) - wob.yx;
                float web2 = wvBlobs(cq, uTime * 1.3, 0.03 + ca * 0.4);
                float wa2 = max(fwidth(web2) * 0.7, 1e-4);
                tone = 1.0 - smoothstep(-wa2, wa2, web2);
                if (fw > 0.0) {
                    float webB = wvBlobs(cpB, uTime, gapE);
                    openFoam = mix(openFoam, 1.0 - smoothstep(-wa, wa, webB), fw);
                    float web2B = wvBlobs(cpB * 1.35 + vec2(31.3, 17.1) - wob.yx, uTime * 1.3, 0.03 + ca * 0.4);
                    tone = mix(tone, 1.0 - smoothstep(-wa2, wa2, web2B), fw);
                }
                openFoam *= fine; tone *= fine;
                // far: what the web averages to (its lines' share of the surface), a pale wash
                float wash = clamp(4.0 * gapE, 0.0, 0.3);
                openFoam = mix(openFoam, wash, 1.0 - fine) * step(0.02, crest + 0.3);
            }
            body = mix(body, body * vec3(0.78, 0.88, 0.98), tone);
            // fine ripples for the light (a sum of noise octaves)
            vec2 rp = (uWaterLook == 2 ? wp : mix(wpA, wpB, step(0.5, fw))) * 1.3;
            vec2 rs = wvRippleSlope(rp, uTime);
            // the ripples (and the glints off them) only where they're bigger than a pixel or
            // two: far off they only sparkle (Eddie: "specular effects are very visible from far away")
            float rf = detailW*(1.0 - smoothstep(0.25, 0.8, length(fwidth(rp))));
            n = normalize(n + vec3(-rs.x, 0.0, -rs.y) * 0.25 * rf);
            r = reflect(viewDir, n); r.y = abs(r.y);
            spec = pow(max(dot(r, uSunDir), 0.0), mix(18.0,105.0,detailW)) * mix(0.09,0.72,detailW) * sunVisW * sky * (1.0 - uNight);
            // the shore's line: a crisp white band where the water thins to the
            // ground, broken up, breathing with the swash; and a thinner line
            // a little further out
            float sw = swashAt(vWorld.xz, uTime);
            float bn = wvNoise(vWorld.xz * 1.4 + vec2(uTime * 0.3, -uTime * 0.2));
            float shoreFoam;
            if (uWaterLook == 2) {
                float band = 1.0 - smoothstep(0.10, 0.34 + 0.18 * sw, thick + (bn - 0.5) * 0.12);
                shoreFoam = step(0.5, band);
                float ring = abs(thick - (0.55 + 0.35 * (1.0 - sw)));
                shoreFoam = max(shoreFoam, step(ring, 0.035) * step(0.45, bn) * (1.0 - smoothstep(0.9, 1.4, thick)));
            } else {
                // the shore by its distance from the land, the same from any
                // camera (Mesher.h shoreDistances): a solid white edge breathing
                // with the swash, and rings rolling in to it, broken up
                float sd = vShoreD + (bn - 0.5) * 0.45;
                float sa = max(fwidth(vShoreD), 0.02);
                float band = 1.0 - smoothstep(0.42 + 0.3 * sw - sa, 0.42 + 0.3 * sw + sa, sd);
                float ph = fract(sd * 0.42 + uTime * 0.16);
                float ring = (1.0 - smoothstep(0.08, 0.08 + sa * 0.42 + 0.02, ph)) * step(0.4, wvNoise(vWorld.xz * 0.6 + 3.0))
                           * (1.0 - smoothstep(2.0, 3.2, sd)) * step(0.7, sd);
                // and a hair-thin line where it meets anything standing in it (a post, a
                // lily pad, a leg: the depth behind it)
                float touch = 1.0 - smoothstep(0.04, 0.09, thick);
                shoreFoam = max(max(band, ring), touch);
            }
            // a crisp glint: the highlight cut to a few bright flecks
            float glint = smoothstep(0.32, 0.72, spec) * 0.32 * rf;
            vec3 white = vec3(0.92, 0.96, 1.0) * (lit * 0.6 + uSkyLight * 0.35 * (1.0 - uNight) + 0.05);
            float rw = clamp(fres + dot(skyRefl, vec3(0.333)) * 0.35 * (1.0 - facingV), 0.0, 1.0);   // (bright sky in it wins)
            if (uWaterLook == 1) rw *= 0.45;                                // (the web's look: flat colour first, a little sky)
            rgb = mix(body, skyRefl, rw);
            rgb += (spec * 0.35 + glint) * uSkyLight * sunVisW;
            float f = max(openFoam*detailW, shoreFoam*mix(0.42,1.0,detailW));
            rgb = mix(rgb, white, f);
            waterWeb = f;
            alpha = clamp(mix(0.55, 0.93, vDepthW) + fres * 0.5, 0.0, 1.0);
            alpha = max(alpha * smoothstep(0.0, 0.22, thick), f * smoothstep(0.0, 0.05, thick));   // (soft where it meets the ground; the foam stays)
            alpha *= 1.0 - smoothstep(0.85, 1.0, vShore);
        } else {
            rgb = mix(body, skyRefl, fres) + spec * uSkyLight + foam * 0.32 * lit;
            waterWeb = clamp(foam, 0.0, 1.0) * 0.6;
            alpha = clamp(mix(0.62, 0.93, vDepthW) + fres * 0.5 + foam * 0.2, 0.0, 1.0);
            alpha *= 1.0 - smoothstep(0.75, 1.0, vShore);    // (its overlap onto the shore thins away at its outer edge; the ground cuts it first)
        }
        if(tropicalSea) {
            // Use actual scene depth near the camera, with mesh depth at the horizon.
            float depth=vDepthW;
            if(uDepthOn!=0) {
                float behind=texture(uSceneDepth,gl_FragCoord.xy*uDepthInfo.zw).r;
                float thickness=max(linDepth(behind)-linDepth(gl_FragCoord.z),0.0)*max(abs(viewDir.y),0.18);
                depth=mix(smoothstep(1.0,24.0,thickness),depth,smoothstep(85.0,210.0,length(vWorld-uCamPos)));
            }
            vec3 sea=mix(vec3(0.035,0.72,0.96),vec3(0.012,0.32,0.86),smoothstep(0.0,0.60,depth));
            sea=mix(sea,vec3(0.008,0.095,0.53),smoothstep(0.48,1.0,depth));
            float swell=swashAt(vWorld.xz,uTime);
            float edge=vShoreD+0.32*swell+0.38*(wvNoise(wp*0.68)-0.5);
            float wash=1.0-smoothstep(0.20,0.74,edge);
            float crest=abs(fract(edge*0.39+uTime*0.12)-0.5);
            wash=max(wash,(1.0-smoothstep(0.02,0.10,crest))*(1.0-smoothstep(0.55,2.8,edge))*0.69);
            float dusk=(1.0-smoothstep(0.0,0.36,abs(uSunDir.y)))*(1.0-uNight);
            float path=pow(max(dot(r,uSunDir),0.0),12.0)*dusk*sunVisW;
            vec3 copper=mix(vec3(1.0,0.22,0.34),vec3(1.0,0.61,0.22),max(0.0,n.y-abs(n.x)));
            rgb=mix(mix(sea*lit,skyRefl,clamp(fres*0.62,0.0,0.65)),rgb,0.16*(1.0-smoothstep(64.0,104.0,vDist)));
            rgb+=copper*path*mix(0.26,0.75,detailW)+uSkyLight*spec*0.12;
            rgb=mix(rgb,vec3(0.85,0.98,1.0)*lit,wash*mix(0.38,0.93,detailW));
            alpha=mix(0.36,0.96,depth)+0.42*fres;
            alpha=min(1.0,max(alpha,wash*0.94))*(1.0-smoothstep(0.75,1.0,vShore));
        }
        float lakeLight = 0.0;                   // (how much of its own light the water has: the foam on it takes it)
        {   // ── Water turned to light (shaders/glowlake.glsl) ──
            float gFront, g = glowWater(vWorld, gFront);
            lakeLight = uGlowStyle == 1 ? g : 0.0;
            if (g > 0.001 || gFront > 0.001) {
                vec3 L3 = lit * 0.8 + uSkyLight * 0.25;
                rgb = mix(rgb, glowColor(vWorld, waterWeb, uTime, L3) + spec * uSkyLight * 0.4, g);
                rgb += mix(uGlowPal[1], vec3(1.0), 0.45) * gFront * (uGlowStyle == 1 ? 1.3 : 0.6);       // (the ring, running out)
                alpha = mix(alpha, max(alpha, 0.93) * smoothstep(0.0, 0.10, max(alpha, 0.0)), g);
            }
        }
        if (uBodyFoamRect.w > 0.5) {
            // ── Foam where a body meets the water (Eddie, 2026-12-21: "a white foam should fill that part of the
            // waters surface and a bit out from the player") ──
            // the mask holds each body's outline at the waterline; its blurrier levels reach out from it, about one
            // and two voxels, broken up by drifting noise so the edge is ragged and moves
            vec2 fuv = (vWorld.xz - uBodyFoamRect.xy) * uBodyFoamRect.z;
            fuv.y = 1.0 - fuv.y;                                             // (the mask's picture runs with -z up)
            if (all(greaterThan(fuv, vec2(0.0))) && all(lessThan(fuv, vec2(1.0)))) {
                float core = textureLod(uBodyFoam, fuv, 0.0).a;
                float near1 = textureLod(uBodyFoam, fuv, 2.0).a;            // (a voxel round)
                float near2 = textureLod(uBodyFoam, fuv, 3.3).a;            // (two and a half)
                float fn = wvNoise(vWorld.xz * 0.9 + vec2(uTime * 0.35, -uTime * 0.27));
                float fn2 = wvNoise(vWorld.xz * 2.3 - vec2(uTime * 0.6, uTime * 0.45));
                float reach = near1 * 2.2 + near2 * 3.0;
                float edge = 0.18 + 0.22 * fn + 0.10 * fn2;
                float fa = max(fwidth(reach) * 0.8, 0.02);
                float bodyFoam = max(smoothstep(0.2, 0.5, core), smoothstep(edge - fa, edge + fa, reach));
                // a thinner second line a little further out, breaking up
                float ring = smoothstep(0.06 - fa, 0.06 + fa, near2 * 3.0) * (1.0 - smoothstep(edge - fa * 3.0, edge, reach));
                ring *= smoothstep(0.55, 0.75, fn2);
                bodyFoam = max(bodyFoam, ring * 0.85);
                vec3 white = vec3(0.92, 0.96, 1.0) * (lit * 0.6 + uSkyLight * 0.35 * (1.0 - uNight) + 0.05);
                white = max(white, vec3(0.88, 0.97, 1.0) * lakeLight);           // (white on a glowing lake at midnight too)
                bodyFoam *= smoothstep(4.0, 11.0, length(vWorld - uCamPos));   // (your own, seen from inside it in first person: a slab over the view)
                rgb = mix(rgb, white, bodyFoam);
                alpha = max(alpha, bodyFoam * 0.96);
            }
        }
        if (uFantasyNight > 0.001) {
            // A broken path of reflected moonlight across the wave normals.
            float facingMoon = max(dot(r, uLightDir), 0.0);
            float path = pow(facingMoon, 34.0);
            vec2 waveUV = vWorld.xz * vec2(0.24, 0.68);
            float facets = wvNoise(waveUV + vec2(uTime*0.32, -uTime*0.72));
            float glimmer = smoothstep(0.46, 0.84, facets + 0.14*sin(vWorld.z*1.2 + uTime*1.6));
            rgb += sky * uFantasyNight * (vec3(0.01,0.07,0.10) +
                   vec3(0.53,0.79,0.81) * path * mix(0.32,0.22+0.78*glimmer,detailW));
        }
    }
    // with waves, water's sides (where water stands over lower ground: a
    // waterfall's face, a pool's edge) in the same water colour, not the old tile
    else if (uWaterStyle == 2 && vSprite < 0.5 && abs(vNormal.y) < 0.5 && (vTile == uWaterTiles.xy || vTile == uWaterTiles.zw)) {
        rgb = mix(vec3(0.10, 0.30, 0.33), vec3(0.035, 0.13, 0.20), 0.5) * mix(vec3(1.0), color.rgb * 2.2, 0.3) * lit + waterGlint * lit;
        alpha = 0.85;
        if (uWaterLook >= 1 && uWaterFalls == 1) {
            // ── A waterfall's face (Settings > Waterfalls: Falling) ──
            // the toon blue, lighter, with white streaks running down it: value
            // noise stretched tall (thin across, long down), sampled higher as
            // time goes on so it falls; two layers at different speeds, the
            // finer one fainter; fades to the colour it averages to far off
            float along = abs(vNormal.x) > abs(vNormal.z) ? vWorld.z : vWorld.x;
            vec2 s1 = vec2(along * 3.2, vWorld.y * 0.20 + uTime * 1.7);
            vec2 s2 = vec2(along * 5.6 + 7.3, vWorld.y * 0.36 + uTime * 2.7);
            float fa = length(fwidth(s1));
            float fine = 1.0 - smoothstep(0.25, 0.7, fa);
            float n1 = wvNoise(s1), n2 = wvNoise(s2);
            float st = smoothstep(0.66 - fa * 0.5, 0.66 + fa * 0.5, n1);
            float st2 = smoothstep(0.72 - fa * 0.8, 0.72 + fa * 0.8, n2) * 0.7;
            float streak = mix(0.3, max(st, st2), fine);
            vec3 fallBlue = mix(vec3(0.16, 0.56, 0.72), vec3(0.08, 0.40, 0.60), n1) * lit;
            vec3 white = vec3(0.92, 0.96, 1.0) * (lit * 0.6 + uSkyLight * 0.35 * (1.0 - uNight) + 0.05);
            rgb = mix(fallBlue, white, streak) + waterGlint * lit * 0.5;
            alpha = mix(0.82, 0.96, streak);
        }
    }
    if (vWave < 0.5 && vSprite < 0.5 && uGlowLake.w > 0.0 && (vTile == uWaterTiles.xy || vTile == uWaterTiles.zw)) {      // (the plain water too)
        float gf, g = glowWater(vWorld, gf);
        rgb = mix(rgb, glowColor(vWorld, clamp(color.r * 1.2, 0.0, 1.0) * 0.4, uTime, lit), g) + uGlowPal[1] * gf;
    }
    if(vWave<0.5 && vSprite<0.5) rgb=reefLight(rgb,vNormal.y,sky*max(uSunDir.y,0.0));
    rgb=reefFog(rgb);
    float fog = fogAmount(vDist);
    if (vGlow > 0.5) fog *= 0.3;                 // lights shine through the haze
    outColor = vec4(corruptVeil(mix(corruptSurface(rgb), fogColor(viewDir), fog)), alpha);

    if (vPane > 0.5) {
        // Glass: the lead and frame (dark texels) are solid; the panes
        // mostly let through what's behind, filtered by their colour
        // (the texel's own hue), with a little of their own colour and
        // a sheen toward the sky
        float lum = max(color.r, max(color.g, color.b));
        float solid = color.a < 0.99 ? color.a : smoothstep(0.42, 0.28, lum);
        float own = mix(0.16, 1.0, solid);
        vec3 hue = color.rgb / max(lum, 0.05);
        vec3 pass = mix(vec3(1.0), hue, 0.65) * 0.86 * (1.0 - own);
        float sheen = pow(1.0 - abs(dot(normalize(vNormal), -viewDir)), 3.0) * 0.25 * (1.0 - solid);
        vec3 c = rgb * own + uSkyLight * sky * sheen;
        outColor = vec4(mix(c, fogColor(viewDir) * own, fog), 1.0);
        outFilter = vec4(mix(pass, vec3(1.0 - own), fog), 1.0);
        if (uPanePass == 0) discard;              // (never drawn with the solid world)
    }
}
