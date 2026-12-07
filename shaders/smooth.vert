#version 330 core
// The smooth ground (render/SmoothMesher.h): the skin over the land's
// ground blocks, drawn instead of their cubes (Settings > Ground: Smooth).
// Lit like the cubes (shaders/chunk.frag); textured from three sides at
// once (triplanar), blending the section's ground materials by weight.

layout(location = 0) in uvec3 aPos;      // (voxels from the section's corner + 4) * 128
layout(location = 1) in vec3  aNormal;   // (bytes, normalised)
layout(location = 2) in vec4  aW0;       // material slots 0-3 (bytes, normalised: sum 1 with aW1)
layout(location = 3) in vec4  aW1;       // slots 4-7
layout(location = 4) in float aAO;       // how open it is round here (1 open; render/SmoothMesher.h)
layout(location = 5) in uvec2 aBark;     // a round trunk's bark: tile x, tile y + 1 (0: the ground's slots; render/TubeMesher.h)

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uChunkOrigin;
uniform vec3 uCamPos;

out vec3 vLocal;        // position in the section, voxels (the light texture)
out vec3 vWorld;
out vec3 vNormal;
out float vDist;
out vec4 vW0;
out vec4 vW1;
out float vAO;
flat out uvec2 vBark;

void main() {
    vec3 local = vec3(aPos) / 128.0 - 4.0;
    vLocal  = local;
    vec3 w  = local + uChunkOrigin;
    vWorld  = w;
    vNormal = aNormal;
    vDist   = length(w - uCamPos);
    vW0 = aW0;
    vW1 = aW1;
    vAO = aAO;
    vBark = aBark;
    gl_Position = uProjection * uView * vec4(w, 1.0);
}
