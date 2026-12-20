// ── The painted ground's colours (Settings > Ground look: Painted) ──
// (Claude, 2026-12-03; Eddie: "Procedural painted is probably the right move",
// the palette picked against the toon water, two tones of grass and blue-green
// areas, his reference: the grass as big masses of light and shade.) One
// colour function a material, shared by the ground (shaders/smooth.frag) and
// the grass blades (shaders/grass.*), so a blade's root is the ground's own
// colour under it. Large slow masses (the same noise thins and thickens the
// grass), soft blends, no fine texture; the shade's coolness comes from the
// light (paintShade), not from here.
//
// Classes (OpenGLRenderer::setGroundPaint, from the blocks' names): 0 not
// painted (its texture's average), 1 grass, 2 dirt and paths, 3 sand, 4 rock,
// 5 snow and ice

float pnHash(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}
float pnNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(pnHash(i), pnHash(i + vec2(1, 0)), f.x), mix(pnHash(i + vec2(0, 1)), pnHash(i + vec2(1, 1)), f.x), f.y);
}
float pnFbm(vec2 p) { return pnNoise(p) * 0.55 + pnNoise(p * 2.07 + 5.3) * 0.3 + pnNoise(p * 4.3 + 11.1) * 0.15; }

// the grass's light-and-shade masses: 0 a trough .. 1 a sunny swell (slow)
float paintMass(vec2 xz) { return smoothstep(0.25, 0.8, pnFbm(xz * 0.045)); }
// the drifts between a biome's two grass pairs: 0 its A .. 1 its B (slow)
float paintCool(vec2 xz) { return smoothstep(0.45, 0.75, pnFbm(xz * 0.022 + 31.7)); }

// ── The biomes' grass (data/registry/biomes.toml, render/BiomeColors.h) ──
// Each biome two pairs, A and B, a base (the ground, the blades' roots) and a
// tip. The world's map (terrainlight::Map: a cell a biome, softened across the
// borders) holds them as 4 layers: base A, tip A, base B, tip B. No map (a
// world without one, or before it's ready; Settings > Grass colours: One
// palette): the [default] pairs everywhere. (Claude, 2026-12-07; Eddie: "give
// biomes 2 sets of 2 colors for the grass", "The blue green drifts should be a
// biomes pair": they were a layer of their own here, everywhere)
uniform sampler2DArray uBiomeGrass;
uniform vec4 uBiomeMap;          // 1 / the world's width, 1 / its depth, a cell (voxels), 1 on
uniform vec3 uGrassPal[4];       // the default's base A, tip A, base B, tip B
vec3 biomeGrass(vec2 xz, int k) {
    if (uBiomeMap.w < 0.5) return uGrassPal[k];
    // the borders wander a little (not the cells' straight edges)
    vec2 warp = vec2(pnNoise(xz * 0.013), pnNoise(xz * 0.013 + 17.3)) - 0.5;
    vec2 uv = (xz + warp * uBiomeMap.z * 3.0) * uBiomeMap.xy;
    return texture(uBiomeGrass, vec3(uv, float(k))).rgb;
}

// Everything the grass's colour needs at a point, gathered once: the biome's two
// pairs (one border warp, four reads), the A-to-B drift and the light-and-shade
// mass. A shader wanting the ground and a tip both takes this once (it was each
// helper on its own: about 37 noise values and 10 map reads a blade vertex)
// The fountain's lawn (world/Corruption.h; portals.toml lawn; Eddie, 2026-12-20: "a
// bright green in the circle like neighborhood grass"): the circle's middle x, z, how
// far out it has spread, how much of it; its base and tip
uniform vec4 uLawn;
uniform vec3 uLawnPal[2];
struct Grass { vec3 baseA, tipA, baseB, tipB; float drift, mass; };
Grass grassAt(vec2 xz) {
    Grass g;
    if (uBiomeMap.w < 0.5) { g.baseA = uGrassPal[0]; g.tipA = uGrassPal[1]; g.baseB = uGrassPal[2]; g.tipB = uGrassPal[3]; }
    else {
        vec2 warp = vec2(pnNoise(xz * 0.013), pnNoise(xz * 0.013 + 17.3)) - 0.5;
        vec2 uv = (xz + warp * uBiomeMap.z * 3.0) * uBiomeMap.xy;
        g.baseA = texture(uBiomeGrass, vec3(uv, 0.0)).rgb; g.tipA = texture(uBiomeGrass, vec3(uv, 1.0)).rgb;
        g.baseB = texture(uBiomeGrass, vec3(uv, 2.0)).rgb; g.tipB = texture(uBiomeGrass, vec3(uv, 3.0)).rgb;
    }
    g.drift = paintCool(xz);
    g.mass = paintMass(xz);
    if (uLawn.w > 0.0) {
        float k = uLawn.w * (1.0 - smoothstep(uLawn.z - 12.0, uLawn.z + 4.0, length(xz - uLawn.xy)));
        g.baseA = mix(g.baseA, uLawnPal[0], k); g.baseB = mix(g.baseB, uLawnPal[0], k);
        g.tipA = mix(g.tipA, uLawnPal[1], k);   g.tipB = mix(g.tipB, uLawnPal[1], k);
        g.mass = mix(g.mass, 0.5, 0.7 * k);     // (even, as mown)
    }
    return g;
}
// the grass's own colour (the ground under the blades and their roots): its biome's
// base, drifting from A to B; lighter toward the tip on the sunny swells
vec3 grassGround(Grass g) { return mix(mix(g.baseA, g.baseB, g.drift), mix(g.tipA, g.tipB, g.drift), 0.34 * g.mass); }
// a blade's tip colour (tone: 0 warm .. 1 cool: a blade of A or of B, more of B in its drifts)
vec3 grassTip(Grass g, float tone) { return mix(g.tipA, g.tipB, clamp(g.drift + (tone - 0.5) * 0.5, 0.0, 1.0)); }
vec3 paintGrass(vec3 w) { return grassGround(grassAt(w.xz)); }
vec3 paintTip(vec3 w, float tone) { return grassTip(grassAt(w.xz), tone); }

// The grass seen from far off: its ground with the blades over it, as they come
// to at a distance (their roots a little darker than the ground, their tips light
// and warm, between them about two thirds of the ground hidden). The far land's
// grass (far.frag) and the near ground past the grass cards (smooth.frag) both
// take it, so the grass doesn't change colour where the far view begins
// (Eddie, 2026-12-04: "the low lod might also need the painted grass surface")
vec3 paintGrassFar(vec3 w) {
    Grass g = grassAt(w.xz);
    vec3 ground = grassGround(g);
    vec3 root = ground * 0.73, tip = grassTip(g, 0.5);
    vec3 blades = mix(root, tip, 0.58);
    return mix(ground, blades, 0.64);
}

vec3 paintColor(int cls, vec3 w, vec3 fallback) {
    float m = paintMass(w.xz);
    float fine = pnNoise(w.xz * 0.6) * 0.05 - 0.025;      // (a breath of variation, no texture)
    vec3 c;
    if (cls == 1)      c = paintGrass(w);
    else if (cls == 2) c = mix(vec3(0.541, 0.373, 0.235), vec3(0.659, 0.478, 0.306), pnFbm(w.xz * 0.08));   // #8A5F3C .. #A87A4E
    else if (cls == 3) c = mix(vec3(0.831, 0.722, 0.475), vec3(0.910, 0.824, 0.604), pnFbm(w.xz * 0.06) * 0.7 + m * 0.3);   // #D4B879 .. #E8D29A
    else if (cls == 4) {                                    // warm grey, in soft bands up the face
        float band = pnNoise(vec2(w.y * 0.35, (w.x + w.z) * 0.02));
        c = mix(vec3(0.494, 0.467, 0.424), vec3(0.643, 0.608, 0.541), band * 0.7 + pnFbm(w.xz * 0.05) * 0.3);   // #7E776C .. #A49B8A
    }
    else if (cls == 5) c = mix(vec3(0.839, 0.886, 0.918), vec3(0.957, 0.965, 0.969), pnFbm(w.xz * 0.05));   // #D6E2EA .. #F4F6F7
    else               c = fallback;
    return c * (1.0 + fine);
}

// the flowers' colours (main.cpp plantCode order): poppy, buttercup, daisy, cornflower, bellflower, campion,
// marigold, other; the grass shader's petal blobs (grass.vert) and the flower sprites past them (chunk.frag)
const vec3 PAINT_FLOWER[8] = vec3[8](vec3(0.86, 0.20, 0.18), vec3(0.98, 0.84, 0.24), vec3(0.97, 0.96, 0.90), vec3(0.36, 0.52, 0.93),
                                     vec3(0.62, 0.46, 0.90), vec3(0.95, 0.56, 0.70), vec3(0.98, 0.60, 0.16), vec3(0.95, 0.70, 0.80));

// the shade's colour: where the light is low, leaning toward the water's blue
// (lit warm, shade cool: what makes it read as painted)
vec3 paintShade(vec3 rgb, float lightAmount) {
    float s = clamp(1.0 - lightAmount, 0.0, 1.0);
    return mix(rgb, rgb * vec3(0.80, 0.92, 1.14), s * 0.6);
}
