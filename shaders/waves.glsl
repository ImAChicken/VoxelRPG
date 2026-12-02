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
