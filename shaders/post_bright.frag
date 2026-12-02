#version 330 core
// Bloom, step 1 (render/PostFx.h): what's brighter than white, at half size.
// Four taps (a box half a texel round), then only the part over the
// threshold, easing in (a soft knee) so it doesn't pop on and off
in vec2 vUV;
out vec4 outColor;
uniform sampler2D uSrc;
uniform vec2 uSrcScale;      // the part of the source in use (render scale)
uniform vec2 uTexel;         // one source texel, in uv
uniform float uThreshold, uKnee;
void main() {
    vec2 uv = vUV * uSrcScale;
    vec3 c = 0.25 * (texture(uSrc, uv + uTexel * vec2(-1, -1)).rgb + texture(uSrc, uv + uTexel * vec2(1, -1)).rgb +
                     texture(uSrc, uv + uTexel * vec2(-1, 1)).rgb + texture(uSrc, uv + uTexel * vec2(1, 1)).rgb);
    float b = max(c.r, max(c.g, c.b));
    float soft = clamp(b - uThreshold + uKnee, 0.0, 2.0 * uKnee);
    soft = soft * soft / (4.0 * uKnee + 1e-4);
    float over = max(soft, b - uThreshold) / max(b, 1e-4);
    outColor = vec4(c * over, 1.0);
}
