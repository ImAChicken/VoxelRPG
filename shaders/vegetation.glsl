// Shared by live leaves, the crown mesh and the existing far forest.
// Keep the ramp in sky light so torches, night and fog still work.
uniform int uVegetationShader;
vec3 canopyLight(vec3 n, vec3 lightDir, float visibility, float depth, float stroke) {
    float direct = dot(n, lightDir);
    float value = (0.44 + 0.46 * direct + 0.10 * n.y) * visibility
                + 0.17 * (stroke - 0.5) - 0.18 * depth;
    vec3 shade = mix(vec3(0.31, 0.46, 0.62), vec3(0.71, 0.85, 0.79),
                     smoothstep(0.24, 0.32, value));
    shade = mix(shade, vec3(1.16, 1.10, 0.83), smoothstep(0.60, 0.68, value));
    shade += vec3(0.22, 0.13, 0.04) * smoothstep(0.89, 0.96, value);
    return shade * (1.0 - 0.36 * depth);
}

// Use the same bend as the vertex shader, including distant card gusts.
vec3 meadowLight(float exposure, float height, float bend) {
    vec3 shade = mix(vec3(0.46, 0.65, 0.81), vec3(0.90, 1.00, 0.91),
                     smoothstep(0.38, 0.48, exposure));
    shade += vec3(0.25, 0.13, 0.01) * smoothstep(0.77, 0.87, exposure);
    return shade * mix(0.85, 1.05, height) * (1.0 - 0.25 * bend);
}
