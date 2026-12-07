#version 460 core
// ── A far tree's picture card (render/TreeImpostors.h) ────
// One card a tree, turned to face the camera, as big as the tree's pictures
// reach (tree_impostors.toml radius) round their middle. Not drawn where the
// chunk it stands in is drawn from voxels (the near mask): the real tree is.

layout(location = 0) in vec2 aCorner;     // -1 .. 1
layout(location = 1) in vec4 aTree;       // its base (world voxels), its kind (the atlas's layer)
layout(location = 2) in float aScale;     // (a little bigger far off, where only every other tree is drawn)

uniform mat4 uViewProj;
uniform vec3 uCamPos;
uniform usampler2D uNearMask;
uniform ivec2 uWorldChunks;
uniform sampler2D uKinds;                 // a row a kind: middle + reach, bark, leaf colours

out vec3 vWorld;
out float vDist;
flat out vec3 vCenter;
flat out float vRadius;
flat out int vKind;
flat out int vLayer;

void main() {
    vKind = int(aTree.w + 0.5);
    vLayer = int(texelFetch(uKinds, ivec2(6, vKind), 0).r + 0.5);   // (its pictures' layer in the atlases)
    vec4 cr = texelFetch(uKinds, ivec2(0, vKind), 0);
    int cx = int(floor(aTree.x / 128.0)), cz = int(floor(aTree.z / 128.0));
    bool near = cx >= 0 && cz >= 0 && cx < uWorldChunks.x && cz < uWorldChunks.y && texelFetch(uNearMask, ivec2(cx, cz), 0).r != 0u;
    if (near || cr.w <= 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }   // (off screen: not drawn)
    vRadius = cr.w * aScale;
    vCenter = aTree.xyz + cr.xyz * aScale;
    vec3 toCam = normalize(uCamPos - vCenter);
    vec3 right = abs(toCam.y) < 0.999 ? normalize(cross(vec3(0.0, 1.0, 0.0), toCam)) : vec3(1.0, 0.0, 0.0);
    vec3 up = cross(toCam, right);
    vec3 p = vCenter + (right * aCorner.x + up * aCorner.y) * vRadius;
    vWorld = p;
    vDist = length(p - uCamPos);
    gl_Position = uViewProj * vec4(p, 1.0);
}
