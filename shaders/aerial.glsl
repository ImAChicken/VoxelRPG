// Keep the same optical depth across voxel, tree-card and far-terrain passes.
// uFantasyNight is zero in daylight and during the pole encounters.
uniform float uFantasyNight;
float aerialFog(float base, float dist, vec3 ray) {
    if (uFantasyNight <= 0.0) return base;
    float low = 1.0 - smoothstep(0.04, 0.48, abs(ray.y));
    float nearBand = 0.21 * smoothstep(42.0, 380.0, dist);
    float farBand = 0.44 * smoothstep(290.0, 2200.0, dist);
    float depth = (nearBand + farBand) * (0.58 + 0.42 * low);
    return mix(base, max(base, depth), uFantasyNight);
}
vec3 aerialColor(vec3 base, float dist, vec3 ray) {
    if (uFantasyNight <= 0.0) return base;
    float valley = 1.0 - smoothstep(0.02, 0.32, abs(ray.y));
    vec3 blue = mix(vec3(0.105,0.21,0.43), vec3(0.12,0.34,0.51), valley);
    float layer = smoothstep(38.0, 250.0, dist) * (1.0 - smoothstep(1200.0, 4000.0, dist));
    return mix(base, blue, layer * uFantasyNight);
}
