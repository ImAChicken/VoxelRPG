// Water turned to light (world/Corruption.h State::glow*; Eddie, 2026-12-21: "the big lake should turn to glowing water.
// Same ring out effect as the grass"). Included by chunk.frag and far.frag. The ring starts at the beaten pole and runs out
// over one lake: only its water, known by its circle and its height.
// uGlowLake: where the ring started (x, z), how far out it is, how much (0: none). uGlowPool: the lake's middle (x, z), how
// far it reaches, its water's top. uGlowPal: the deep, the bright. uGlowStyle: 1 glowing, 0 plain (Settings > Glowing water)
uniform vec4 uGlowLake, uGlowPool;
uniform vec3 uGlowPal[2];
uniform int  uGlowStyle;
// how much of it a point of water is (0..1); 'front': the ring's own bright edge
float glowWater(vec3 p, out float front) {
    front = 0.0;
    if (uGlowLake.w <= 0.0) return 0.0;
    if (length(p.xz - uGlowPool.xy) > uGlowPool.z || abs(p.y - uGlowPool.w) > 6.0) return 0.0;
    float same = 1.0 - smoothstep(2.0, 5.0, abs(p.y - uGlowPool.w));       // (a river leaving it: fading as it falls away)
    float a = atan(p.z - uGlowLake.y, p.x - uGlowLake.x);
    float d = length(p.xz - uGlowLake.xy) + 5.0 * sin(a * 9.0) + 3.0 * sin(a * 23.0 + 1.7);     // (its edge a little ragged)
    front = exp(-abs(d - uGlowLake.z) / 9.0) * same * uGlowLake.w;
    return (1.0 - smoothstep(uGlowLake.z - 14.0, uGlowLake.z + 2.0, d)) * same * uGlowLake.w;
}
// its colour: lit from inside, day or night. web: the white lines on it (0..1); light: the day's, for the plain look
vec3 glowColor(vec3 p, float web, float t, vec3 light) {
    if (uGlowStyle == 0) return mix(uGlowPal[0], uGlowPal[1], 0.35 + 0.65 * web) * light;
    float d = length(p.xz - uGlowLake.xy);
    float beat = 0.5 + 0.5 * sin(d * 0.045 - t * 1.1), slow = 0.5 + 0.5 * sin(p.x * 0.031 + p.z * 0.027 + t * 0.35);
    vec3 c = mix(uGlowPal[0], uGlowPal[1], 0.22 + 0.22 * beat + 0.14 * slow);
    return c + uGlowPal[1] * web * (0.75 + 0.35 * beat);
}
