#version 330 core
// The crowns' soft middles (render/CrownMesher.h; Settings > Leaves: Cards):
// a rounded blob inside each crown, behind its leaf cards. Coloured with the
// leaf block's own colour (its tile's average, as the cards are)

layout(location = 0) in uvec3 aPos;      // (voxels from the section's corner + 8) * 128
layout(location = 1) in vec3  aNormal;   // out of the blob
layout(location = 2) in uvec2 aTile;     // the leaf block's atlas tile

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uChunkOrigin;
uniform vec3 uCamPos;
uniform sampler2DArray uTiles;
uniform int   uAtlasCols;

out vec3  vNormal;
out vec3  vLocal;
out vec3  vWorld;
out float vDist;
flat out vec3 vTint;

void main() {
    vec3 local = vec3(aPos) / 128.0 - 8.0;
    vNormal = normalize(aNormal);
    float layer = float(aTile.y) * float(uAtlasCols) + float(aTile.x);
    vTint = textureLod(uTiles, vec3(0.5, 0.5, layer), 12.0).rgb;
    vLocal = local;
    vec3 w = local + uChunkOrigin;
    vWorld = w;
    vDist = length(w - uCamPos);
    gl_Position = uProjection * uView * vec4(w, 1.0);
}
