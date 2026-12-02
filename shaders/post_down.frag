#version 330 core
// Bloom, step 2 (render/PostFx.h): half the size again, a box of 4 bilinear taps
in vec2 vUV;
out vec4 outColor;
uniform sampler2D uSrc;
uniform vec2 uTexel;
void main() {
    vec3 c = texture(uSrc, vUV + uTexel * vec2(-1, -1)).rgb + texture(uSrc, vUV + uTexel * vec2(1, -1)).rgb +
             texture(uSrc, vUV + uTexel * vec2(-1, 1)).rgb + texture(uSrc, vUV + uTexel * vec2(1, 1)).rgb;
    outColor = vec4(c * 0.25, 1.0);
}
