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
in      vec3  vSpriteNormal;
in      float vSpriteLow;
flat in float vPane;
in float vWave;
in float vWaveAmp;
in float vCalm;
in float vDepthW;
in float vShore;
flat in float vOnSkin;
flat in float vLeaf;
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
uniform int   uTexFilter;
uniform int   uShadowPass;
uniform int   uAtlasCols;
uniform vec2  uTileUV;          // size of one tile in atlas UVs
uniform vec3  uCamPos;
uniform float uVoxelsPerTile;   // voxels one tile stretches over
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
vec3 blockCurve(vec3 l) { return uLightCurve == 0 ? l * l * 1.5 : pow(l, vec3(1.1)) * 1.25; }

void main() {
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
    vec2 inTile = fract(facePos / uVoxelsPerTile);
    vec2 uv     = (vTile + inTile) * uTileUV;
    if (vSprite > 0.5) uv = (vTile + vSpriteUV) * uTileUV;      // sprites: the whole picture once

    vec4 color;
    // leaves under cards (Settings > Leaves: Cards; render/LeafCards.h): a dark
    // solid core, the crown's inside (the cards over it are the leaves)
    bool leafCore = uLeafStyle == 2 && vLeaf > 1.5;
    // leaves, soft: the leaf picture twice the size (clumps of leaves, not a pixel grid)
    if (uLeafStyle == 1 && vLeaf > 0.5) {
        facePos *= 0.5;
        inTile = fract(facePos / uVoxelsPerTile);
        uv = (vTile + inTile) * uTileUV;
    }
    if (uTexFilter == 1 && vSprite < 0.5)                         // Settings > Textures: Smooth far (mipmaps; AtlasTexture tile array)
        color = texture(uTiles, vec3(facePos / uVoxelsPerTile, vTile.y * float(uAtlasCols) + vTile.x));
    else
        color = texture(uAtlas, uv);
    if (leafCore) color = vec4(textureLod(uTiles, vec3(0.5, 0.5, vTile.y * float(uAtlasCols) + vTile.x), 12.0).rgb * 0.42, 1.0);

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
    if (vGlow > 0.5) lit = vec3(1.15);           // glowing blocks show at full brightness

    vec3 rgb = color.rgb * lit;
    rgb += waterGlint * lit;                     // light on the moving water
    vec3 viewDir = normalize(vWorld - uCamPos);
    float alpha = color.a;
    // ── The water's top with waves (Settings > Water: Waves) ──
    // Its slope from the same waves the vertices move by, plus fine ripples
    // everywhere; the sky reflected, more at a glancing look (Fresnel); the
    // sun's glint; darker and less see-through deep, clear in the shallows;
    // foam along the shore
    if (vWave > 0.5) {
        vec2 fl = texture(uFlow, (vLocal.xz * 0.5 + 1.0) / 66.0).rg;
        vec2 wp = vWorld.xz - fl * uTime * 9.0;
        vec2 g;
        waveAt(wp, uTime, g);
        g *= vWaveAmp;
        vec2 g2;
        waveAt(wp * 3.1 + vec2(17.0, 5.0), uTime * 1.7, g2);       // fine ripples
        g += g2 * 0.035;
        vec3 n = normalize(vec3(-g.x, 1.0, -g.y));
        float facingV = max(dot(-viewDir, n), 0.0);
        float fres = 0.02 + 0.98 * pow(1.0 - facingV, 5.0);
        vec3 r = reflect(viewDir, n);
        r.y = abs(r.y);
        vec3 skyRefl = mix(fogColor(r), uSkyLight * vec3(0.55, 0.7, 1.0), clamp(r.y * 1.4, 0.0, 1.0) * 0.6) * (0.25 + 0.75 * sky) * skyTint;
        vec3 deepC = vec3(0.035, 0.13, 0.20), shallowC = vec3(0.16, 0.40, 0.40);
        vec3 body = mix(shallowC, deepC, vDepthW) * mix(vec3(1.0), color.rgb * 2.2, 0.25) * lit;
        float sunVisW = sunLight(vWorld + vec3(0.0, 0.5, 0.0));
        float spec = pow(max(dot(r, uSunDir), 0.0), 180.0) * 2.5 * sunVisW * sky * (1.0 - uNight);
        float foam = smoothstep(0.3, 1.0, vCalm) * (0.55 + 0.45 * sin(dot(vWorld.xz, vec2(0.9, 1.3)) + uTime * 1.3));
        rgb = mix(body, skyRefl, fres) + spec * uSkyLight + foam * 0.32 * lit;
        alpha = clamp(mix(0.62, 0.93, vDepthW) + fres * 0.5 + foam * 0.2, 0.0, 1.0);
        alpha *= 1.0 - smoothstep(0.75, 1.0, vShore);    // (its overlap onto the shore thins away at its outer edge; the ground cuts it first)
    }
    // with waves, water's sides (where water stands over lower ground: a
    // waterfall's face, a pool's edge) in the same water colour, not the old tile
    else if (uWaterStyle == 2 && vSprite < 0.5 && abs(vNormal.y) < 0.5 && (vTile == uWaterTiles.xy || vTile == uWaterTiles.zw)) {
        rgb = mix(vec3(0.10, 0.30, 0.33), vec3(0.035, 0.13, 0.20), 0.5) * mix(vec3(1.0), color.rgb * 2.2, 0.3) * lit + waterGlint * lit;
        alpha = 0.85;
    }
    float fog = fogAmount(vDist);
    if (vGlow > 0.5) fog *= 0.3;                 // lights shine through the haze
    outColor = vec4(mix(rgb, fogColor(viewDir), fog), alpha);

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
