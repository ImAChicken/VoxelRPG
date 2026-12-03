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
// The water's web (Eddie's Wind Waker reference, 2026-12-02: its foam is the thin
// gaps between packed blobs; our own way of making them, no code or layout of
// its): a jittered grid of points drifting in small circles, the plane split
// into each point's cell (the points nearest it), and the distance to the
// cell's border taken as a smooth minimum over the borders with all its
// neighbours, so the cells' corners come out rounded and the lines meet in
// small pools; the whole warped a little so the borders bend. Returns how far
// inside a cell (in cells, > 0), < 0 in the gaps between them: the web. 'gap'
// widens the gaps. (Claude, 2026-12-03: the true border distance, so every line
// runs on unbroken, the same width all along; before, each cell's own blob of
// circles cut against an approximate half-way line left lines that thinned,
// blurred and broke off)
vec2 wvHash2(vec2 p) { return vec2(wvHash(p), wvHash(p + vec2(41.3, 17.9))); }
vec2 wvPoint(vec2 g, float t) {
    float a = 6.2832 * wvHash(g);
    return g + 0.5 + 0.32 * vec2(sin(t * 0.5 + a), cos(t * 0.4 + a * 1.7));
}
float wvBlobs(vec2 p, float t, float gap) {
    p += (vec2(wvNoise(p * 1.7), wvNoise(p * 1.7 + vec2(5.0, 0.0))) - 0.5) * 0.44;
    vec2 c = floor(p);
    // the nearest point
    vec2 mr = vec2(0.0), mg = c;
    float md = 99.0;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        vec2 g = c + vec2(i, j);
        vec2 r = wvPoint(g, t) - p;
        float d = dot(r, r);
        if (d < md) { md = d; mr = r; mg = g; }
    }
    // the distance to its borders with every neighbour, smoothly the least
    const float K = 0.06;
    float s = 0.0;
    for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) {
        if (i == 0 && j == 0) continue;
        vec2 r = wvPoint(mg + vec2(i, j), t) - p;
        vec2 dr = r - mr;
        float l = length(dr);
        if (l < 1e-4) continue;
        float b = dot(0.5 * (mr + r), dr / l);
        s += exp(-b / K);
    }
    return -K * log(max(s, 1e-30)) - gap;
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
