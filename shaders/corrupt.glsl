// The corruption (world/Corruption.h): the red ground, the ring and its wall of mist.
// Included by fog.glsl and by the shaders that have their own haze (far,
// impostor, prop, roof); each has vWorld, uCamPos and uNight before it.
// ── The corruption (world/Corruption.h) ───────────────────
// uCorruptA: the pole's x, z, how far out the ground is red, the mode (0
// none, 1 the ground going red round the pole, 3 a pocket world: all red).
// uCorruptB: the circle's radius (the ring and the wall stand on it), the
// wall's top (y), the ring's glow (0..1), how much wall there is (0..1).
// Main sets them each frame (FrameLight corruptA / B).
// The ring glows on the ground at the circle while the corruption spreads;
// when the circle is complete the mist rises out of it (its top climbing)
// into a wall CORRUPT_WALL thick, opaque, and you cross behind it; on the
// other side it sinks back into the ground (Eddie, 2026-12-17: "a ring on
// the ground where the mist will be and then have it slowly grow then
// dramatically rise and transport you")
uniform vec4 uCorruptA;
uniform vec4 uCorruptB;
// its colours, by the pocket (portals.toml): the mist (day to night already mixed), how red the ground (w); the ring
uniform vec4 uCorruptMist;
uniform vec3 uCorruptRing;
const float CORRUPT_WALL = 48.0;
const float CORRUPT_DENSITY = 0.2;      // per voxel: 48 of it hide everything
const float CORRUPT_FADE = 40.0;        // the wall's top fades over this many voxels
// blood red, keeping how light it was
vec3 corruptColor(vec3 c) {
    float l = dot(c, vec3(0.35, 0.5, 0.15));
    return mix(vec3(0.075, 0.032, 0.12), vec3(1.0, 0.19, 0.10), smoothstep(0.0, 0.60, l));
}
// The surface: red inside the circle copied so far (all of a pocket), and the ring's glow
vec3 corruptSurface(vec3 rgb) {
    int m = int(uCorruptA.w + 0.5);
    if (m == 0) return rgb;
    float dist = length(vWorld.xz - uCorruptA.xy);
    float k = m == 3 ? 1.0 : 1.0 - smoothstep(uCorruptA.z - 12.0, uCorruptA.z + 4.0, dist);
    rgb = mix(rgb, corruptColor(rgb), 0.52 * k * uCorruptMist.w);
    float g = uCorruptB.z;
    if (g > 0.001) {
        float w = 1.5 + 9.0 * g;                                   // (a thin line, widening as it grows)
        float r = 1.0 - smoothstep(0.0, w, abs(dist - uCorruptB.x));
        rgb = mix(rgb, uCorruptRing * (0.9 + 0.9 * g), r * (0.35 + 0.65 * g));
    }
    return rgb;
}
// Where the way eye + D t (t 0..1) is inside the upright cylinder of radius r round the pole: (t0, t1), empty when t1 <= t0
vec2 corruptChord(vec3 eye, vec3 D, float r) {
    vec2 o = eye.xz - uCorruptA.xy;
    float a = dot(D.xz, D.xz), b = dot(D.xz, o), c = dot(o, o) - r * r;
    if (a < 1e-6) return c > 0.0 ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    float disc = b * b - a * c;
    if (disc <= 0.0) return vec2(1.0, 0.0);
    float s = sqrt(disc);
    return vec2(max((-b - s) / a, 0.0), min((-b + s) / a, 1.0));
}
// How much mist the way from the eye to 'p' goes through: its length
// inside the wall's shell, thinning out over the wall's top (so it rises
// and sinks as its top moves)
float corruptVeilAmount(vec3 eye, vec3 p) {
    if (uCorruptB.w <= 0.001) return 0.0;
    vec3 D = p - eye;
    vec2 o = corruptChord(eye, D, uCorruptB.x + CORRUPT_WALL);
    if (o.y <= o.x) return 0.0;
    vec2 i = corruptChord(eye, D, uCorruptB.x);
    float t = (o.y - o.x) - max(i.y - i.x, 0.0);        // (the inner cylinder's part is clear)
    if (t <= 1e-5) return 0.0;
    float enter = (i.y > i.x && i.x <= 0.0) ? i.y : o.x; // (from inside: the wall starts where the clear part ends)
    float low = min(eye.y + D.y * enter, eye.y + D.y * o.y);
    float h = 1.0 - smoothstep(uCorruptB.y - CORRUPT_FADE, uCorruptB.y, low);
    if (h <= 0.0) return 0.0;
    return (1.0 - exp(-t * length(D) * CORRUPT_DENSITY)) * h * uCorruptB.w;
}
vec3 corruptMist() {
    return uCorruptMist.rgb;      // (Sky.h draws the same against the sky)
}
vec3 corruptVeil(vec3 col) {
    float v = corruptVeilAmount(uCamPos, vWorld);
    return v > 0.0 ? mix(col, corruptMist(), v) : col;
}
