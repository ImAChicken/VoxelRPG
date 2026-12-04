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
// the cool second tone's drifts: 0 warm .. 1 cool
float paintCool(vec2 xz) { return smoothstep(0.45, 0.75, pnFbm(xz * 0.022 + 31.7)); }
// the blue-green areas: broad, soft edged, now and then (worlds sit at
// different heights, so not by height yet: shader only, Eddie 2026-12-03)
float paintBlue(vec3 w) {
    float b = pnFbm(w.xz * 0.0055 + 71.3);
    return smoothstep(0.66, 0.8, b);
}

const vec3 GRASS_LIGHT = vec3(0.553, 0.722, 0.259);   // #8DB842
const vec3 GRASS_MID   = vec3(0.369, 0.604, 0.204);   // #5E9A34
const vec3 GRASS_COOL  = vec3(0.306, 0.549, 0.290);   // #4E8C4A
const vec3 GRASS_BLUE  = vec3(0.310, 0.561, 0.525);   // #4F8F86
const vec3 TIP_WARM    = vec3(0.784, 0.847, 0.416);   // #C8D86A
const vec3 TIP_COOL    = vec3(0.612, 0.761, 0.478);   // #9CC27A
const vec3 TIP_BLUE    = vec3(0.651, 0.812, 0.753);   // #A6CFC0

// the grass's own colour at a point (the ground under the blades and their roots)
vec3 paintGrass(vec3 w) {
    float m = paintMass(w.xz);
    vec3 c = mix(GRASS_MID, GRASS_LIGHT, m * 0.75);
    c = mix(c, mix(GRASS_COOL, GRASS_MID, m * 0.5), paintCool(w.xz) * 0.55);
    c = mix(c, mix(GRASS_BLUE, GRASS_BLUE * 1.18, m), paintBlue(w));
    return c;
}
// a blade's tip colour there (tone: 0 warm .. 1 cool)
vec3 paintTip(vec3 w, float tone) {
    vec3 t = mix(TIP_WARM, TIP_COOL, tone);
    return mix(t, TIP_BLUE, paintBlue(w));
}

// The grass seen from far off: its ground with the blades over it, as they come
// to at a distance (their roots a little darker than the ground, their tips light
// and warm, between them about two thirds of the ground hidden). The far land's
// grass (far.frag) and the near ground past the grass cards (smooth.frag) both
// take it, so the grass doesn't change colour where the far view begins
// (Eddie, 2026-12-04: "the low lod might also need the painted grass surface")
vec3 paintGrassFar(vec3 w) {
    vec3 ground = paintGrass(w);
    vec3 root = ground * 0.73, tip = paintTip(w, 0.5);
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
