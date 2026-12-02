#version 330 core
// Leaf cards (render/LeafCards.h; Settings > Leaves: Cards): a crown drawn
// as cards of leaf clusters, lit as one rounded mass (each card's normal
// points out of the crown), swaying a little in the wind, tinted with the
// leaf block's colour (its tile's average: the top of the tiles' mipmaps)

layout(location = 0) in uvec3 aPos;      // (voxels from the section's corner + 8) * 128
layout(location = 1) in vec3  aNormal;   // out of the crown
layout(location = 2) in uvec4 aInfo;     // corner | variant << 2, tileX, tileY, depth
layout(location = 3) in uint  aPhase;

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uChunkOrigin;
uniform vec3 uCamPos;
uniform float uTime;
uniform vec3  uWind;                     // direction (xz), strength
uniform sampler2DArray uTiles;           // the atlas tiles, mipmapped (the colour)
uniform int   uAtlasCols;
uniform sampler3D uLight;

out vec2  vUV;
flat out float vVariant;
out vec3  vNormal;
out vec3  vLocal;
out vec3  vWorld;
out float vDist;
flat out vec3 vTint;
out float vDepth;

void main() {
    vec3 local = vec3(aPos) / 128.0 - 8.0;
    uint corner = aInfo.x & 3u;
    vUV = vec2(float(corner & 1u), float((corner >> 1) & 1u));
    vVariant = float((aInfo.x >> 2) & 7u);
    vNormal = normalize(aNormal);
    vDepth = float(aInfo.w) / 255.0;
    // the tree's colour: its leaf tile's average
    float layer = float(aInfo.z) * float(uAtlasCols) + float(aInfo.y);
    vTint = textureLod(uTiles, vec3(0.5, 0.5, layer), 12.0).rgb;
    // the wind: the card as a whole, more out in the open and at its top edge
    vec3 wp = local + uChunkOrigin;
    float ph = float(aPhase) / 255.0 * 6.2831853;
    float sky = texture(uLight, (local * 0.5 + 1.0) / 66.0).a;
    float along = dot(wp.xz, uWind.xy);
    float gust = 0.55 + 0.45 * sin(along * 0.035 - uTime * 1.3);
    vec3 sway = vec3(uWind.x, 0.0, uWind.y) * (0.6 + 0.4 * sin(uTime * 1.7 + ph))
              + vec3(sin(uTime * 2.6 + ph), 0.4 * sin(uTime * 3.1 + ph * 1.7), cos(uTime * 2.2 + ph)) * 0.3;
    local += sway * uWind.z * gust * (0.15 + 0.85 * sky) * (0.35 + 0.65 * vUV.y) * 0.45;
    vLocal = local;
    vec3 w = local + uChunkOrigin;
    vWorld = w;
    vDist = length(w - uCamPos);
    gl_Position = uProjection * uView * vec4(w, 1.0);
}
