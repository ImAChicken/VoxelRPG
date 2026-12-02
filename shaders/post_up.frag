#version 330 core
// Bloom, step 3 (render/PostFx.h): back up a size, a 3 x 3 tent, added onto
// the level there (blending adds it)
in vec2 vUV;
out vec4 outColor;
uniform sampler2D uSrc;
uniform vec2 uTexel;
void main() {
    vec3 c = texture(uSrc, vUV).rgb * 4.0;
    c += (texture(uSrc, vUV + uTexel * vec2(-1, 0)).rgb + texture(uSrc, vUV + uTexel * vec2(1, 0)).rgb +
          texture(uSrc, vUV + uTexel * vec2(0, -1)).rgb + texture(uSrc, vUV + uTexel * vec2(0, 1)).rgb) * 2.0;
    c += texture(uSrc, vUV + uTexel * vec2(-1, -1)).rgb + texture(uSrc, vUV + uTexel * vec2(1, -1)).rgb +
         texture(uSrc, vUV + uTexel * vec2(-1, 1)).rgb + texture(uSrc, vUV + uTexel * vec2(1, 1)).rgb;
    outColor = vec4(c / 16.0, 1.0);
}
