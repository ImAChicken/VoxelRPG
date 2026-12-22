#version 460 core

// ── Chunk vertex shader ───────────────────────────────────
// Vertices are 8 bytes: position in voxels relative to the
// chunk corner, the face direction, and the atlas tile.
// Matches struct ChunkVertex in src/render/Mesher.h.

layout(location = 0) in uvec4 aPosFace;   // x, y, z, face
layout(location = 1) in uvec4 aTile;      // tileX, tileY, -, -

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uChunkOrigin;     // world position of the chunk corner
uniform vec3 uCamPos;          // for the distance haze
// Plants (Settings: Plants): 0 plain crossed pictures, 1 natural:
// each plant a little off its grid spot, lit as a rounded clump,
// swaying in the wind (render/Wind.h: uWind = way x, z, strength)
uniform int   uPlantStyle;
uniform int   uShadowPass;
uniform vec2  uSkyTile;       // the sky wall's tile (OpenGLRenderer; -1 none)
uniform int   uPlantFacing;    // Settings > Plant pictures: 1 one picture turned to face you, not two crossed (past the painted plants)
uniform float uGrassLift;          // the eye over the ground past standing height (OpenGLRenderer grassLift): grass distances count it
uniform float uPlantReach;     // (as chunk.frag: the painted plants this near; 0 none)
uniform float uTime;
uniform vec3  uWind;
uniform sampler3D  uLight;     // the section's baked light (sky in A): open ground feels the wind
uniform usampler2D uCanopy;    // leaves above each column: a forest floor is sheltered

out      vec2  vFacePos;       // position across the face, in voxels
flat out vec2  vTile;          // atlas tile (column, row)
flat out float vShade;
out      float vDist;          // distance from the camera
out      vec3  vLocal;         // position in the section, voxels (for the light texture)
out      vec3  vWorld;
flat out vec3  vNormal;
uniform int uOutdoorLights;
uniform int uCoastal;
flat out float vGlow;          // 1 for blocks that give off light: drawn at full brightness
out      vec2  vSpriteUV;      // sprites: position in the picture, in tiles (0 = top left)
flat out float vSprite;        // 1 for sprite quads (flowers, reeds)
flat out vec3  vSpriteInfo;    // sprites: the picture's size in tiles (x, y), and a number of its own 0..1 (the painted clump's pick)
out      vec3  vSpriteNormal;  // sprites: the rounded clump's normal here
out      float vSpriteLow;     // sprites: 0 at the ground .. 1 at the top (the base is shaded)
flat out float vPane;          // 1 for window glass sheets (Mesher.h panes)
// the water's top with waves (Settings > Water: Waves; Mesher.h emitWaterTop)
out      float vWave;          // 1 on a wave surface
out      float vWaveAmp;       // how high its waves are here (voxels)
out      float vCalm;          // 0 open water .. 1 at the shore
out      float vDepthW;        // 0 shallow .. 1 deep
out      float vShore;         // 1 on the water's overlap onto the land (faded out)
out      float vShoreD;        // voxels from the land, 0 .. 3.5 (Mesher.h shoreDistances)
const float WATER_REST = 0.12;
uniform int uWaterLook;          // the water's toon layers (Settings > Water look)   // the water's top rests this far under its block's top (voxels)
flat out float vOnSkin;        // 1: a plant on the smooth ground, vNormal its slope
uniform int uPlantNormals;     // 1: plants lit by the skin's slope under them
// smooth::groundDir (render/SmoothMesher.h): the same 32 directions
vec3 groundDir(uint c) {
    if (c == 0u || c > 31u) return vec3(0.0, 1.0, 0.0);
    int code = int(c);
    int r = code <= 8 ? 0 : code <= 16 ? 1 : code <= 24 ? 2 : 3;
    int k = code - 1 - r * 8;
    float n = r == 3 ? 7.0 : 8.0;
    float t = radians(r == 0 ? 18.0 : r == 1 ? 35.0 : r == 2 ? 50.0 : 65.0);
    float az = float(k) * 6.2831853 / n;
    return vec3(sin(t) * cos(az), cos(t), sin(t) * sin(az));
}
flat out float vLeaf;          // 1 on a leaf (cut-out) face (Mesher.h pad0 bit 7)
uniform int   uLeafStyle;      // Settings > Leaves: 0 plain, 1 soft (bigger, rounded, swaying)
uniform int   uWaterStyle;
uniform int   uFloatPlants;    // Settings > Water plants (with Water: Waves): 1 the water plants ride the waves
const float FLOAT_SINK = 0.4;  // how deep they sit in it (voxels)
uniform sampler2D uFlow;       // rivers' flow (as the fragment shader reads it)
#include "waves.glsl"

float hash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

// Fake directional light: top brightest, bottom darkest
// Order matches enum Face: +Y, -Y, +Z, -Z, -X, +X
const float FACE_SHADE[6] = float[6](
    1.0, 0.6, 0.8, 0.8, 0.7, 0.7);

// How the waves move the water's top at a point of the section (-1..1), and how high they are there ('amp', voxels). The
// water's own corners and the water plants' (below) both ask here, so a pad goes up and down with the water under it
float waterHeight(vec3 local, float calm, float deep, out float amp) {
    vec2 fl = texture(uFlow, (local.xz * 0.5 + 1.0) / 66.0).rg;
    float run = min(length(fl), 1.0);
    amp = 0.28 * (1.0 - calm) * mix(1.0, 0.45, run) * mix(0.55, 1.0, deep);
    vec2 g;
    // the height at the 2-voxel grid's corners round it, blended: a corner
    // between them (a cell cut at a rectangle's edge, the shore's 1-voxel
    // cells) lands exactly on its bigger neighbour's edge (no cracks)
    vec2 wq = local.xz + uChunkOrigin.xz;
    vec2 e0 = floor(wq * 0.5) * 2.0, ef = (wq - e0) * 0.5;
    vec2 fo = fl * uTime * 9.0;
    if(uCoastal!=0 && abs(local.y+uChunkOrigin.y-160.0)<1.0) amp*=0.72;
    float h00 = waveAt(e0 - fo, uTime, g), h10 = waveAt(e0 + vec2(2.0, 0.0) - fo, uTime, g);
    float h01 = waveAt(e0 + vec2(0.0, 2.0) - fo, uTime, g), h11 = waveAt(e0 + vec2(2.0) - fo, uTime, g);
    return mix(mix(h00, h10, ef.x), mix(h01, h11, ef.x), ef.y);
}

void main() {
    vec3 local = vec3(aPosFace.xyz);
    uint face  = aPosFace.w & 15u;
    vWave = 0.0; vWaveAmp = 0.0; vCalm = 0.0; vDepthW = 0.0; vOnSkin = 0.0; vShore = 0.0; vShoreD = 3.5;
    vLeaf = (face < 6u && (aTile.z & 128u) != 0u) ? ((aTile.z & 64u) != 0u ? 2.0 : 1.0) : 0.0;   // 2: under leaf cards
    // a plant on the smooth ground: lifted onto the skin (Mesher.h sprites(), face bits 4-7)
    uint liftCode = aPosFace.w >> 4u;
    if (face >= 6u && face <= 7u && liftCode != 0u) local.y += (float(liftCode) - 8.0) / 8.0;

    vPane = 0.0;
    // ── Panes: one sheet through the middle of the voxels (Mesher.h panes()) ──
    if (face >= 8u) {
        vec3 n;
        if (face == 8u) { local.z += 0.5; vFacePos = vec2(local.x, -local.y); n = vec3(0, 0, 1); }
        else            { local.x += 0.5; vFacePos = vec2(local.z, -local.y); n = vec3(1, 0, 0); }
        vPane = 1.0;
        vSprite = 0.0;
        vSpriteInfo = vec3(1.0, 1.0, 0.0);
        vSpriteUV = vec2(0.0);
        vSpriteNormal = n;
        vSpriteLow = 1.0;
        vTile  = vec2(aTile.xy);
        vShade = 0.8;
        vGlow  = float(aTile.z & 1u);
        vNormal = n;
        vLocal = local;
        vec3 w = local + uChunkOrigin;
        vWorld = w;
        vDist  = length(w - uCamPos);
        gl_Position = uProjection * uView * vec4(w, 1.0);
        return;
    }
    // ── Sprites: two crossed pictures (see Mesher.h sprites()) ──
    if (face >= 6u) {
        // on the smooth ground: the first corner carries the skin's normal
        // under the plant (smooth::groundCode; flat values come from it)
        const bool onSkin = liftCode != 0u;
        uint gcode = ((aTile.z >> 4) & 15u) | (((aTile.w >> 7) & 1u) << 4);
        local.xz -= 8.0;
        float cu = float(aTile.w & 1u), cv = float((aTile.w >> 1) & 1u);
        float rawCu = cu;
        vec3 n = vec3(0, 1, 0);
        vSpriteLow = cv;
        // the plant's middle: the corner, back by half its footprint
        float halfW = float((aTile.z >> 2) & 3u) + 0.5;
        vec2 sgn = face == 6u ? vec2(rawCu > 0.5 ? -1.0 : 1.0) : vec2(rawCu > 0.5 ? -1.0 : 1.0, rawCu > 0.5 ? 1.0 : -1.0);
        vec2 mid = local.xz + sgn * halfW;
        // Plant pictures: Facing: the first picture turned about the up axis to face you, as
        // wide as it was across; the second folded to nothing (half the pixels; the mesh is
        // the same, so the setting changes at once). Eddie, 2026-12-07: "doesn't have to be a
        // crossed pair of billboards either. just 1 facing the camera"
        // Near (where the grass shader paints the plants, the sprites coming back over its last
        // 20%; or 48 voxels, plants up close as sprites) the cross stays: reeds and ferns up close
        vec2 facingAlong = vec2(0.0);
        float facingFrom = uPlantReach > 0.0 ? uPlantReach * 0.8 : 48.0;
        if (uPlantFacing == 1 && length(vec2(length(mid + uChunkOrigin.xz - uCamPos.xz), uGrassLift)) > facingFrom) {
            if (face == 7u) local.xz = mid;
            else {
                vec2 toCam = uCamPos.xz - (mid + uChunkOrigin.xz);
                facingAlong = length(toCam) > 1e-3 ? normalize(vec2(-toCam.y, toCam.x)) : vec2(1.0, 0.0);
                local.xz = mid + facingAlong * (rawCu * 2.0 - 1.0) * halfW * 1.4142;
            }
        }
        if (uPlantStyle == 1) {
            vec2 wmid = mid + uChunkOrigin.xz;
            // off its grid spot, the whole plant together
            vec2 jit = vec2(hash12(wmid), hash12(wmid + 17.3)) - 0.5;
            local.xz += jit * 0.8;
            // a rounded clump: the normal leans out toward each edge
            vec2 along = facingAlong != vec2(0.0) ? facingAlong : (face == 6u ? vec2(1.0, 1.0) : vec2(1.0, -1.0)) * 0.7071;
            float across = rawCu * 2.0 - 1.0;
            n = normalize(vec3(along.x * across * 0.9, 1.0, along.y * across * 0.9));
            // wind: the root stays put and each corner bends by its height
            // above the root (Mesher.h pad0 bits 4-7), more than in
            // proportion, so a stem and the flower on it lean as one and
            // the tips move most; open sky (baked sky light) only, not
            // under leaves (canopy), stronger up high; gusts roll across
            // the land downwind; each plant its own phase
            float rootH = float((aTile.z >> 4) & 15u);
            if (onSkin && ((aTile.w >> 1) & 1u) == 0u) rootH = 0.0;     // (a root on the skin: its bits are the normal)
            if (rootH > 0.0) {
                vec3 lp = vec3(mid.x, local.y - 0.5, mid.y);
                float sky = texture(uLight, (lp * 0.5 + 1.0) / 66.0).a;
                uvec3 cn = texelFetch(uCanopy, clamp(ivec2(floor(mid * 0.5)) + 1, ivec2(0), textureSize(uCanopy, 0) - 1), 0).rgb;
                float shelter = 0.0;
                if (cn.r > 0u && lp.y * 0.5 + uChunkOrigin.y * 0.5 < float(cn.b) + 1.0)
                    shelter = clamp(float(cn.r) / 3.0, 0.0, 0.85);
                float high = clamp((uChunkOrigin.y + local.y - 150.0) / 140.0, 0.45, 1.35);
                float open = sky * sky * (1.0 - shelter) * high;
                vec2 wd = uWind.xy;
                float along2 = dot(wmid, wd);
                float gust = 0.5 + 0.5 * sin(along2 * 0.045 - uTime * 1.6) * (0.6 + 0.4 * sin(along2 * 0.013 + wmid.x * 0.007 - uTime * 0.4));
                float phase = hash12(wmid + 3.1) * 6.2832;
                float flutter = 0.65 + 0.35 * sin(uTime * (2.2 + uWind.z * 1.8) + phase);
                float push = uWind.z * open * (0.25 + 0.75 * gust) * flutter * 0.9;
                float bend = min(pow(rootH / 2.0, 1.3), 3.0);    // 1 voxel up: 0.4, 2: 1, 4: 2.5
                if(uCoastal!=0 && local.y+uChunkOrigin.y<160.0 && all(equal(aTile.xy,uvec2(11,9))))
                    local.xz+=vec2(0.34,0.11)*sin(wmid.x*0.3+wmid.y*0.21+uTime*1.45)*bend;
                else local.xz += wd * push * bend;
                local.y  -= (push * bend) * (push * bend) * 0.15;   // bends over, a little lower
            }
        }
        vSpriteNormal = n;
        float tw = float(((aTile.w >> 2) & 3u) + 1u), th = float(((aTile.w >> 4) & 7u) + 1u);
        if ((aTile.z & 2u) != 0u) cu = 1.0 - cu;
        vSpriteUV = vec2(mix(0.01, tw - 0.01, cu), mix(0.01, th - 0.01, 1.0 - cv));   // never touch the next tile
        vSprite   = 1.0;
        // Use the fixed stem centre for every corner, including camera-facing and swaying sprites.
        vSpriteInfo = vec3(tw, th, fract(sin(dot(floor(mid + uChunkOrigin.xz), vec2(12.9898, 78.233))) * 43758.5453));
        // Scale crossed plants around the stem after computing their tint seed.
        // All stacked pieces share one centre and height above the same root.
        float plantDist = length(vec2(length(mid + uChunkOrigin.xz - uCamPos.xz), uGrassLift));
        float closePlant = 1.0 - smoothstep(8.0, 48.0, plantDist);
        float stemHeight = onSkin && cv == 0.0 ? 0.0 : float((aTile.z >> 4) & 15u);
        local.y += stemHeight * 0.20 * closePlant;
        local.xz -= sgn * halfW * 0.18 * closePlant;
        vFacePos  = vec2(0.0);
        vTile     = vec2(aTile.xy);
        vShade    = 0.9;
        vGlow     = float(aTile.z & 1u);
        vNormal   = vec3(0, 1, 0);       // lit like the ground it grows from
        vOnSkin   = 0.0;
        if (onSkin && uPlantNormals == 1) { vNormal = groundDir(gcode); vOnSkin = 1.0; }   // (Settings > Plants on slopes)
        vLocal    = local;
        vec3 w = local + uChunkOrigin;
        vWorld = w;
        vDist  = length(w - uCamPos);
        gl_Position = uProjection * uView * vec4(w, 1.0);
        return;
    }
    vSprite = 0.0;
    vSpriteInfo = vec3(1.0, 1.0, 0.0);
    vSpriteUV = vec2(0.0);
    vSpriteNormal = vec3(0, 1, 0);
    vSpriteLow = 1.0;

    // Lay the texture across the face using the vertex
    // position itself, so it lines up from voxel to voxel
    // and from chunk to chunk no matter how big the quad is.
    // The signs keep side textures upright and unmirrored.
    if      (face <= 1u) vFacePos = vec2( local.x,  local.z);   // top / bottom
    else if (face == 2u) vFacePos = vec2( local.x, -local.y);   // +Z
    else if (face == 3u) vFacePos = vec2(-local.x, -local.y);   // -Z
    else if (face == 4u) vFacePos = vec2( local.z, -local.y);   // -X
    else                 vFacePos = vec2(-local.z, -local.y);   // +X

    vTile  = vec2(aTile.xy);
    vShade = FACE_SHADE[min(face, 5u)];
    // Glow + bit 1 marks connected neon. Bits 2..5 encode left/right/up/down.
    vGlow = aTile.z == 33u ? float(uOutdoorLights) : (aTile.z & 3u) == 3u ? 2.0 + float((aTile.z >> 2u) & 15u) : float(aTile.z & 1u);
    const vec3 NORMALS[6] = vec3[6](vec3(0,1,0), vec3(0,-1,0), vec3(0,0,1), vec3(0,0,-1), vec3(-1,0,0), vec3(1,0,0));
    vNormal = NORMALS[min(face, 5u)];
    vLocal = local;

    // the water's top: moved by the waves (less toward the shore; along the
    // current on a river), kept under the rim at its crests
    if (uWaterStyle == 2 && face == 0u && (aTile.z & 3u) == 2u) {
        vWave = 1.0;
        vCalm = float((aTile.z >> 4) & 3u) / 3.0;
        vDepthW = float((aTile.z >> 2) & 3u) / 3.0;
        vShoreD = float(((aTile.z >> 6) & 1u) | (((aTile.w >> 6) & 3u) << 1)) * 0.5;
        float h = waterHeight(local, vCalm, vDepthW, vWaveAmp);
        // resting a little under the block's top (the waves rise over it);
        // where a river steps down a level the corners meet halfway (Mesher.h
        // waterCorner: pad1 bits 1-5, the average top round the corner)
        float level = (float((aTile.w >> 1) & 31u) - 12.0) / 12.0;
        local.y += level - WATER_REST + vWaveAmp * h;
        vShore = float(aTile.w & 1u);              // (the overlap onto the land: faded out)
        // the swash: the overlap's outer edge rises and falls, so the water
        // runs up the beach and slides back (Settings > Water look: Toon)
        if (uWaterLook >= 1 && vShore > 0.5) local.y += 0.16 * swashAt(local.xz + uChunkOrigin.xz, uTime) - 0.04;
        vLocal = local;
    }
    // water plants (blocks.toml floats; Mesher.h floatCell): on the waves, by the water's own height under each corner,
    // and sitting FLOAT_SINK voxels down in it rather than on top (Settings > Water plants: Floating). The light is
    // still read where the voxel is (vLocal)
    float bob = 0.0;
    if (uFloatPlants == 1 && face < 6u && vWave < 0.5 && (aTile.w & 64u) != 0u) {
        float amp, h = waterHeight(local, float((aTile.z >> 4) & 3u) / 3.0, float((aTile.z >> 2) & 3u) / 3.0, amp);
        bob = amp * h - WATER_REST - FLOAT_SINK;
    }
    // leaves: swaying with the wind (Settings > Leaves: Soft). A smooth function
    // of where it is, so corners shared by neighbouring faces move together (no
    // cracks); more out in the open, gusts rolling through downwind
    if (uLeafStyle == 1 && vLeaf > 0.5) {               // (not under cards: the cards sway)
        vec3 wp = local + uChunkOrigin;
        float sky = texture(uLight, (local * 0.5 + 1.0) / 66.0).a;
        float along = dot(wp.xz, uWind.xy);
        float gust = 0.55 + 0.45 * sin(along * 0.035 - uTime * 1.3);
        vec3 sway = vec3(uWind.x, 0.0, uWind.y) * (0.5 + 0.5 * sin(uTime * 1.9 + dot(wp, vec3(0.31, 0.17, 0.23))))
                  + vec3(sin(uTime * 2.7 + wp.y * 0.4 + wp.x * 0.21), sin(uTime * 2.3 + wp.z * 0.37) * 0.5, cos(uTime * 2.5 + wp.z * 0.29)) * 0.25;
        local += sway * uWind.z * gust * sky * 0.35;
        vLocal = local;
    }
    if (uCoastal!=0 && aTile.z==16u && (aTile.w & 64u) == 0u && uLeafStyle!=0) {
        vec3 q=local+uChunkOrigin;
        local.y+=uWind.z*(0.12*sin(dot(q.xz,uWind.xy)*0.52+uTime*2.4)+0.04*sin(q.z*1.6+uTime*4.1));
    }
    vec3 world = local + uChunkOrigin + vec3(0.0, bob, 0.0);
    vWorld = world;
    vDist = length(world - uCamPos);
    // A hair outward along the quad's edges (Mesher.h emitQuad: which
    // way in aTile.w), more with distance: seals the pinholes where
    // merged quads meet, which otherwise show the sky through walls
    uint e = vWave > 0.5 ? 0u : aTile.w;          // (the water's top: its own data there)
    vec3 grow = vec3(float(e & 1u) * (float((e >> 1) & 1u) * 2.0 - 1.0),
                     float((e >> 2) & 1u) * (float((e >> 3) & 1u) * 2.0 - 1.0),
                     float((e >> 4) & 1u) * (float((e >> 5) & 1u) * 2.0 - 1.0));
    world += grow * (0.002 + vDist * 0.0007);
    gl_Position = uProjection * uView * vec4(world, 1.0);
    // a sky wall (blocks.toml sky_wall) casts no sun shadow: light comes through it as under an open sky
    if (uShadowPass == 1 && vec2(aTile.xy) == uSkyTile) gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
}
