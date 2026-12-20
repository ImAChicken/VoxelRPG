// The haze over the world (sky colour toward the sun, the seam with the far
// terrain), shared by shaders/chunk.frag and shaders/smooth.frag. Needs
// vWorld, uCamPos, uSunDir, uFogHorizon, uFogSunGlow, uNight, uFogDensity,
// uSeamStart, uSeamEnd, uSeamHaze declared before it
#include "aerial.glsl"
vec3 fogColor(vec3 viewDir) {
    float s = pow(max(dot(viewDir, uSunDir), 0.0), 6.0);
    vec3 base = mix(uFogHorizon, uFogSunGlow, s * 0.5 * (1.0 - uNight));
    return aerialColor(base, length(vWorld - uCamPos), viewDir);
}
// Haze at the voxel / far-terrain seam: measured along the square
// of voxel chunks (the larger of the X and Z distances), thickest
// right at its edge, thinning again further out so the distance
// stays clear
float seamFog(vec3 world) {
    vec2 d2 = abs(world.xz - uCamPos.xz);
    float d = max(d2.x, d2.y);
    return smoothstep(uSeamStart, uSeamEnd, d) * mix(1.0, 0.55, smoothstep(uSeamEnd + 200.0, uSeamEnd + 1400.0, d)) * uSeamHaze;
}
float fogAmount(float d) {
    float f = 1.0 - exp(-d * uFogDensity);
    return aerialFog(max(f, seamFog(vWorld)), d, (vWorld - uCamPos) / max(d, 0.01));
}

#include "corrupt.glsl"
