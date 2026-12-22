#pragma once
#include "VoiceSynth.h"     // Rng, Reso
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Sfx — sound effects made from what things are made of
// ══════════════════════════════════════════════════════════
// No recordings yet: every effect is built from noise, clicks and
// ringing tones, shaped by the MATERIAL (blocks.toml material:
// stone, dirt, wood, organic, fluid, metal …; audio/Materials.h).
// A footstep on stone is a short bright click with grit; on wood a
// hollow knock; on dirt a soft thud; in leaves and grass a crackle;
// in water a splash. Breaking is the same, bigger, with debris. A
// few variants each (seed), so steps don't repeat exactly. Pure
// C++ like the voice (tests/sound_test.cpp checks them); recordings
// can replace any of them later (data/audio/materials.toml).
namespace sfx {

enum class Kind : uint8_t {
    Step,       // a foot down
    Land,       // a jump comes down
    Break,      // a block breaks
    Place,      // a block / piece goes down
    Chop,       // an axe in wood
    Hit,        // a blow lands on a body
    Block,      // a blow on a guard (material: the guard's)
    Swing,      // a weapon cuts the air
    Cast,       // a spell leaves the hand
    Door,       // a door opens / shuts
    Blast,      // an explosion
    Splash,     // something small into water (a bobber, a nibble)
    Plunge,     // a body into water: the slap, the hole closing, the spray coming down
    Stroke,     // an arm through the water (or a blade)
    Wade,       // a leg through shallow water
    Dive,       // the head going under
    Surface,    // … and coming up, streaming
    Fishing,    // the rod's own, its cue where the material goes (sounds.toml [fishing.reel] …)
    Ui,         // the menus, by cue ([ui.click] …; audio/Moments.h)
    Cue,        // things that happen once somewhere, by cue ([cue.engine_start] …)
    Engine,     // a motor turning over (a loop, played faster to rev it)
    Omen,       // the golden pole touched: a low cluster and a struck, ringing dread
    Mist,       // a wall of it rising, or closing round you
    Shimmer,    // light arriving: high, soft, one note after another
    Rumble,     // the ground turning (a loop)
    Eat,        // a few bites
    SpellHit,   // a spell lands ([spell_hit.<its id, or its school>])
    Channel,    // a spell held on (a loop: [channel.<its id, or its school>]), and [channel.<…>_end] as it's let go
    Zap,        // lightning, small: a crack and its buzz
    Wind, Surf, Cascade, Cicadas, Harbor, Under, // the wind bed (a long loop); … Under: the ears under water
    COUNT
};

// How a material sounds when struck (audio/Materials.h fills these
// from the material's name)
struct Tone {
    float clickHz = 3000.0f;   // the bright tick at the start
    float body = 600.0f;       // the main resonance (a knock's note)
    float bodyQ = 6.0f;        // how long it rings (0: no note, just noise)
    float noiseHz = 1500.0f;   // the grit / rustle
    float decay = 0.05f;       // s
    float crackle = 0.0f;      // 0 .. 1: grains (leaves, gravel, snow)
    float wet = 0.0f;          // 0 .. 1: bubbles (water)
    float ring = 0.0f;         // 0 .. 1: metal partials
};

struct Buffer {
    int rate = 22050;
    std::vector<float> samples;
    bool loop = false;
};

// A short shaped burst: click + resonant body + filtered noise
void strike(std::vector<float>& out, int rate, const Tone& t, float at, float loud, float length, voicesynth::Rng& rng);
// Metal: a few inharmonic partials ringing on
void ringOut(std::vector<float>& out, int rate, float at, float baseHz, float loud, float length, voicesynth::Rng& rng);
// Bubbles: short rising sine chirps (water)
void bubbles(std::vector<float>& out, int rate, float at, int count, float loud, voicesynth::Rng& rng);
// A filtered noise sweep (a swing, a cast's whoosh, the wind)
void sweep(std::vector<float>& out, int rate, float at, float length, float fromHz, float toHz, float loud,
                  voicesynth::Rng& rng, float q = 1.5f);

inline void normalise(std::vector<float>& s, float to) {
    float peak = 0.0f;
    for (float v : s) peak = std::max(peak, std::fabs(v));
    if (peak > 1e-6f) for (float& v : s) v *= to / peak;
}

// One effect. 'tone': the material struck (or underfoot); 'variant'
// picks one of a few takes; 'size' scales it (a big break, a heavy landing)
Buffer make(Kind kind, const Tone& toneIn, uint32_t variant, float size = 1.0f, int rate = 22050);

} // namespace sfx
