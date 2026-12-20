#version 460 core

// ── A dropped item's model (render/DropRenderer.h) ────────
// Plain coloured faces, lit by one sample of the world's light.

layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;

uniform mat4 uModel, uView, uProjection;

out vec3 vWorld;
out vec3 vNormal;
out vec3 vColor;

void main() {
    vec4 w = uModel * vec4(aPos, 1.0);
    vWorld = w.xyz;
    vNormal = normalize(mat3(uModel) * aNormal);
    vColor = aColor;
    gl_Position = uProjection * uView * w;
}
