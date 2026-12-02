#version 330 core
// The scene onto the window (render/PostFx.h): the bloom added, then the
// highlights rolled off. The roll-off leaves everything under the knee
// exactly as it was (the game's colours were tuned without it); above it,
// brightness eases toward white instead of clipping flat. A hair of noise
// keeps skies from banding in 8 bits
in vec2 vUV;
out vec4 outColor;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform vec2 uSceneScale;    // the part of the scene buffer drawn into (render scale)
uniform float uBloomStrength;
uniform float uKneeT;        // where the roll-off starts (0..1)
vec3 shoulder(vec3 x) {
    vec3 over = max(x - uKneeT, 0.0);
    vec3 rolled = uKneeT + (1.0 - uKneeT) * (1.0 - exp(-over / (1.0 - uKneeT)));
    return mix(x, rolled, step(uKneeT, x));
}
float hash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
void main() {
    vec2 uv = vUV * uSceneScale;
    vec3 c = texture(uScene, uv).rgb + texture(uBloom, vUV).rgb * uBloomStrength;
    c = shoulder(c);
    c += (hash(gl_FragCoord.xy) - 0.5) / 255.0;
    outColor = vec4(c, 1.0);
}
