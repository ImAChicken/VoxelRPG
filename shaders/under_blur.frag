#version 460 core
// Under the water, pass 2 (render/Underwater.h): the shafts softened, along uStep (once across, once up)
in vec2 vUV;
out vec4 outColor;
uniform sampler2D uSrc;
uniform vec2 uStep;
void main() {
    float s = texture(uSrc, vUV).r * 0.28;
    s += (texture(uSrc, vUV + uStep).r + texture(uSrc, vUV - uStep).r) * 0.22;
    s += (texture(uSrc, vUV + uStep * 2.0).r + texture(uSrc, vUV - uStep * 2.0).r) * 0.14;
    outColor = vec4(s, 0.0, 0.0, 1.0);
}
