// The water's waves (Settings > Water: Waves), shared by shaders/chunk.vert
// (moving the surface) and shaders/chunk.frag (its slope, for the light and
// the reflection). Four travelling waves of different lengths at angles to
// the wind (uWind.xy), each a sine; in voxels and seconds. Needs uTime, uWind
// declared before it. waveAt(p, t, grad): height (about -1 .. 1) and its slope
vec2 waveDir(int i) {
    vec2 w = length(uWind.xy) > 0.01 ? normalize(uWind.xy) : vec2(1.0, 0.0);
    float a = i == 0 ? 0.0 : i == 1 ? 0.55 : i == 2 ? -0.75 : 1.4;
    return vec2(w.x * cos(a) - w.y * sin(a), w.x * sin(a) + w.y * cos(a));
}
float waveAt(vec2 p, float t, out vec2 grad) {
    const float L[4] = float[4](14.0, 8.5, 5.0, 2.9);      // lengths (voxels)
    const float A[4] = float[4](0.45, 0.28, 0.17, 0.10);    // heights (sum 1)
    float h = 0.0;
    grad = vec2(0.0);
    for (int i = 0; i < 4; i++) {
        float k = 6.2832 / L[i];
        float w = sqrt(9.0 * k);                             // deep water: longer waves run faster
        vec2 d = waveDir(i);
        float ph = dot(d, p) * k - w * t + float(i) * 1.7;
        h += A[i] * sin(ph);
        grad += A[i] * k * cos(ph) * d;
    }
    return h;
}

// ── Toon layers (Settings > Water look: Toon) ──
// Value noise and its sum, for the foam's shapes
float wvHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float wvNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(wvHash(i), wvHash(i + vec2(1, 0)), f.x), mix(wvHash(i + vec2(0, 1)), wvHash(i + vec2(1, 1)), f.x), f.y);
}
float wvFbm(vec2 p) {
    float s = 0.0, a = 0.5;
    for (int i = 0; i < 4; i++) { s += a * wvNoise(p); p = p * 2.03 + vec2(1.7, 9.2); a *= 0.5; }
    return s / 0.9375;
}
// The swash: 0..1, how far up the shore the water has run now; slow sets
// rolling along the shore (a smooth function of where it is: corners shared
// by neighbouring cells agree)
float swashAt(vec2 p, float t) {
    float along = wvNoise(p * 0.07) * 6.2832;
    float s = 0.5 + 0.5 * sin(t * 0.9 + along + dot(p, vec2(0.05, 0.035)));
    return s * s * (3.0 - 2.0 * s);
}

// Foam as scattered round blots (after Eddie's Wind Waker reference: ideas only,
// our own code): each cell of a grid holds two circles of hashed place and size;
// 1 inside any, crisp ('aa' its edge's width: the pattern's change a pixel).
// 'grow' widens them all (more foam)
float wvBlots(vec2 p, float grow, float aa) {
    vec2 c = floor(p);
    float inside = 0.0;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        vec2 cell = c + vec2(i, j);
        for (int k = 0; k < 2; k++) {
            vec2 h = vec2(wvHash(cell + float(k) * 17.13), wvHash(cell + float(k) * 31.7 + 5.3));
            float r = mix(0.05, 0.19, wvHash(cell * 1.7 + float(k) * 3.1)) + grow;
            vec2 d = p - (cell + h);
            float e = r - length(d);
            inside = max(inside, clamp(e / max(aa, 1e-4), 0.0, 1.0));
        }
    }
    return inside;
}
// Fine ripples: a sum of value-noise octaves, sharpened (the peaks narrow,
// the troughs wide), for the light's glints; its slope by differences
float wvRipple(vec2 p, float t) {
    float n = wvNoise(p + vec2(t * 0.7, t * 0.6)) * 0.5 + wvNoise(p * 3.0 + vec2(t)) * 0.3
            + wvNoise(p * 6.0 + vec2(0.0, t * 0.5)) * 0.15 + wvNoise(p * 9.0) * 0.05;
    return pow(n, 4.0);
}
vec2 wvRippleSlope(vec2 p, float t) {
    float e = 0.05;
    float c = wvRipple(p, t);
    return vec2(wvRipple(p + vec2(e, 0.0), t) - c, wvRipple(p + vec2(0.0, e), t) - c) / e;
}
