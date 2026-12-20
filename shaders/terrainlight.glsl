// ── Sun and shade from the shape of the land ─────────────
// (src/render/TerrainLight.h; pulled into chunk, prop, roof and far
// shaders by Shader's #include). Each part is a setting; off (or no
// map yet) leaves the plain look.
uniform sampler2D uTerrainH;     // ground height per cell (voxels)
uniform sampler2D uTerrainS;     // shadow height per cell for the light now: lower is behind a hill
uniform vec4  uTerrainMap;       // 1 / world width, 1 / world depth, cell size, 1 when the map is ready
uniform int   uSunShading, uTerrainShadows, uCloudShadows;
uniform vec3  uClouds;           // wind direction (xz), seconds

vec2 tlUV(vec2 xz) { return xz * uTerrainMap.xy; }
float terrainHeight(vec2 xz) { return texture(uTerrainH, tlUV(xz)).r; }

// The ground's smooth normal (the height map's slope across a cell each way)
vec3 terrainNormal(vec2 xz) {
    float c = uTerrainMap.z;
    float l = terrainHeight(xz - vec2(c, 0.0)), r = terrainHeight(xz + vec2(c, 0.0));
    float d = terrainHeight(xz - vec2(0.0, c)), u = terrainHeight(xz + vec2(0.0, c));
    return normalize(vec3(l - r, 2.0 * c, d - u));
}
// How near p is to the ground the map knows (1 on it, 0 a few voxels off):
// only there does the smooth normal stand in for a face's own
float nearTerrain(vec3 p) {
    if (uSunShading == 0 || uTerrainMap.w < 0.5) return 0.0;
    return 1.0 - smoothstep(uTerrainMap.z * 0.6, uTerrainMap.z * 1.6, abs(p.y - terrainHeight(p.xz)));
}

// Value noise for the clouds
float tlHash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float tlNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(tlHash(i), tlHash(i + vec2(1, 0)), f.x), mix(tlHash(i + vec2(0, 1)), tlHash(i + vec2(1, 1)), f.x), f.y);
}
float cloudLight(vec2 xz) {
    if (uCloudShadows == 0) return 1.0;
    vec2 q = xz / 900.0 - uClouds.xy * uClouds.z * 0.012;
    float n = tlNoise(q) * 0.55 + tlNoise(q * 2.1 + 7.3) * 0.3 + tlNoise(q * 4.3 + 2.1) * 0.15;
    return 1.0 - 0.6 * smoothstep(0.52, 0.68, n);
}
// ── Shadows from the sun (src/render/Shadows.h; Settings > Shadows) ──
uniform sampler2DArrayShadow uShadowMap;
uniform mat4  uShadowMat[2];
uniform vec4  uShadowInfo;       // maps in use (0 off), 1 / their size, -, how dark
// 0..1: how much of the sun gets past what's between: the near map where it
// reaches, else the far one; 3 x 3 samples (soft edges); fading out at the
// far map's edge
// (-1 where no map reaches)
float shadowMapLight(vec3 p) {
    int n = int(uShadowInfo.x + 0.5);
    for (int c = 0; c < 2; c++) {
        if (c >= n) break;
        vec4 q = uShadowMat[c] * vec4(p, 1.0);
        vec3 s = q.xyz * 0.5 + 0.5;
        float edge = max(abs(s.x - 0.5), abs(s.y - 0.5)) * 2.0;
        if (edge > 0.97 || s.z > 1.0 || s.z < 0.0) continue;
        float bias = c == 0 ? 0.0004 : 0.0009;
        float sum = 0.0;
        for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++)
            sum += texture(uShadowMap, vec4(s.xy + vec2(i, j) * uShadowInfo.y, float(c), s.z - bias));
        float lit = sum / 9.0;
        if (c == n - 1) lit = mix(lit, 1.0, smoothstep(0.82, 0.96, edge));
        return mix(1.0, lit, uShadowInfo.w);
    }
    return -1.0;
}

// 0..1: how much of the sun (or moon) gets to p: past the hills, through the clouds
float sunLight(vec3 p) {
    float v = 1.0;
    // the shadow maps where they reach (sharper, and they hold the hills too);
    // the hills' coarse map past them, where its blocky cells don't show
    float sm = shadowMapLight(p);
    if (sm >= 0.0) return sm * cloudLight(p.xz);
    if (uTerrainShadows != 0 && uTerrainMap.w > 0.5) {
        float s = texture(uTerrainS, tlUV(p.xz)).r;
        float bias = uTerrainMap.z * 0.75;        // (the map is coarse: the ground itself stays lit)
        v = smoothstep(s - bias - 8.0, s - bias, p.y);
    }
    return v * cloudLight(p.xz);
}

// At most eight close, transient lights. xyz position, w inverse radius squared.
uniform int uPoolCount;
uniform vec4 uPoolCenter[8], uPoolColor[8];
vec3 elementLight(vec3 p) {
    vec3 sum = vec3(0);
    for (int i = 0; i < uPoolCount; ++i) {
        vec3 delta = p - uPoolCenter[i].xyz;
        float f = max(0.0, 1.0 - dot(delta, delta) * uPoolCenter[i].w);
        sum += uPoolColor[i].rgb * (f * f);
    }
    return min(sum, vec3(1.5));
}
