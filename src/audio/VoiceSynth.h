#pragma once
#include "Voice.h"
#include "../character/FaceCue.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// VoiceSynth — mumble speech from text (no recordings)
// ══════════════════════════════════════════════════════════
// A formant synth, the classic source-filter voice:
//
//   source   a buzz at the voice's pitch (the vocal cords: a
//            Rosenberg glottal pulse), plus breath noise
//   filter   four resonances in a row (the formants). A vowel is
//            only where they sit: "ah" 730 / 1090 / 2440 Hz,
//            "ee" 270 / 2290 / 3010 … moved up or down by the
//            voice's size
//   text     each word becomes a few mumbled syllables: its vowel
//            groups pick the vowels, the consonant before each one
//            a short burst (p t k), hiss (s f h), hum (m n) or glide
//            (l r w). Not real words: the rhythm, length and tune of
//            the line, like Animal Crossing or Banjo-Kazooie. The
//            same line in the same voice always sounds the same
//
// It also says how open the mouth is at every moment (from the
// vowel and the loudness), so the face moves with it: mouthAt(t).
// Pure C++: the game plays the samples (audio/AudioEngine.h); the
// tests check them (tests/sound_test.cpp).
namespace voicesynth {

struct Utterance {
    int rate = 22050;
    std::vector<float> samples;          // mono, -1 .. 1
    std::vector<float> mouth;            // how open, 0 .. 1, MOUTH_HZ a second
    struct Cue { float start; int pose; };
    std::vector<Cue> reactions;
    int reactionAt(float t) const {
        if (t<0 || t>=seconds()) return faceCue::Rest;
        auto it=std::upper_bound(reactions.begin(),reactions.end(),t,
            [](float time,const Cue& cue){return time<cue.start;});
        return it==reactions.begin()?faceCue::Rest:(it-1)->pose;
    }
    int syllables = 0;
    static constexpr int MOUTH_HZ = 60;
    float seconds() const { return rate > 0 ? (float)samples.size() / rate : 0.0f; }
    float mouthAt(float t) const;
};

// ── Sounds ───────────────────────────────────────────────
enum class V : uint8_t { AA, AE, EH, IY, OW, UW, UH };       // vowels
struct VowelShape { float f[4]; float open; };
const VowelShape& vowel(V v);
enum class C : uint8_t { None, Plosive, VoicedPlosive, Fricative, VoicedFricative, Nasal, Liquid, Aspirate };
struct Consonant { C kind = C::None; float noiseHz = 0.0f; };
Consonant consonant(char c);
inline bool isVowel(char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y'; }
V vowelFor(const std::string& g);

// ── The plan: syllables, then samples ────────────────────
struct Syl {
    int pose=faceCue::Rest;
    Consonant onset, coda;
    V v = V::UH;
    float semis = 0.0f;       // pitch, semitones from the voice's
    float glide = 0.0f;       // more semitones by its end (a question rises)
    float loud = 1.0f;
    float pauseAfter = 0.0f;  // s of silence after it
    bool wordStart = false;
};

// Small, fast, repeatable noise
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 0x9e3779b9u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float unit() { return (next() & 0xffffff) / 16777216.0f; }     // 0 .. 1
    float signedUnit() { return unit() * 2.0f - 1.0f; }            // -1 .. 1
};
inline uint32_t hashText(const std::string& s, uint32_t h = 2166136261u) {
    for (unsigned char c : s) { h ^= c; h *= 16777619u; }
    return h;
}

std::vector<Syl> plan(const Voice& voice, const std::string& text, Rng& rng);

// A two-pole resonator (Klatt)
struct Reso {
    float a = 1, b = 0, c = 0, y1 = 0, y2 = 0;
    void set(float hz, float bw, float rate) {
        float T = 1.0f / rate;
        c = -std::exp(-2.0f * 3.14159265f * bw * T);
        b = 2.0f * std::exp(-3.14159265f * bw * T) * std::cos(2.0f * 3.14159265f * hz * T);
        a = 1.0f - b - c;
    }
    float run(float x) { float y = a * x + b * y1 + c * y2; y2 = y1; y1 = y; return y; }
    // Its gain at hz (a narrow one rings far louder at its centre
    // than at DC, which 'a' is set for)
    float gainAt(float hz, float rate) const {
        float w = 2.0f * 3.14159265f * hz / rate;
        float re = 1.0f - b * std::cos(w) - c * std::cos(2 * w), im = b * std::sin(w) + c * std::sin(2 * w);
        return std::fabs(a) / std::max(1e-6f, std::sqrt(re * re + im * im));
    }
};

// What the filter is asked for at one moment
struct Target {
    float f[4] = { 500, 1500, 2500, 3500 };
    float voiced = 0.0f;      // buzz loudness
    float noise = 0.0f;       // frication loudness
    float noiseHz = 3000.0f;
    float asp = 0.0f;         // aspiration (an 'h')
    float nasal = 0.0f;       // nasal murmur (m n)
    float open = 0.0f;        // the mouth
    float semis = 0.0f;
};

Utterance speak(const Voice& voiceIn, const std::string& text, int rate = 22050, uint32_t seed = 0);

} // namespace voicesynth
