// Sfx.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Sfx.h"

auto sfx::strike(std::vector<float>& out, int rate, const Tone& t, float at, float loud, float length, voicesynth::Rng& rng) -> void {
    size_t start = (size_t)(at * rate), n = (size_t)(length * rate);
    if (out.size() < start + n) out.resize(start + n, 0.0f);
    voicesynth::Reso body, grit, click;
    body.set(t.body, t.bodyQ > 0 ? t.body / t.bodyQ : 400.0f, (float)rate);
    grit.set(std::min(t.noiseHz, rate * 0.45f), t.noiseHz * 0.8f, (float)rate);
    click.set(std::min(t.clickHz, rate * 0.45f), t.clickHz * 0.5f, (float)rate);
    float bodyNorm = 1.0f / std::max(1.0f, body.gainAt(t.body, (float)rate));
    float gritNorm = 1.0f / std::max(1.0f, grit.gainAt(std::min(t.noiseHz, rate * 0.45f), (float)rate));
    float clickNorm = 1.0f / std::max(1.0f, click.gainAt(std::min(t.clickHz, rate * 0.45f), (float)rate));
    for (size_t i = 0; i < n; i++) {
        float s = (float)i / rate;
        float env = std::exp(-s / std::max(0.005f, t.decay));
        float attack = std::min(1.0f, s / 0.002f);
        float noise = rng.signedUnit();
        float v = 0.0f;
        v += click.run(s < 0.004f ? noise : 0.0f) * clickNorm * 1.2f;
        if (t.bodyQ > 0) v += body.run(s < 0.003f ? noise : 0.0f) * bodyNorm * 3.0f;
        float g = grit.run(noise) * gritNorm;
        if (t.crackle > 0.0f) g *= (rng.unit() < 0.04f + t.crackle * 0.1f) ? 3.0f : 0.25f;   // grains
        v += g * 0.7f;
        out[start + i] += v * env * attack * loud;
    }
}

auto sfx::ringOut(std::vector<float>& out, int rate, float at, float baseHz, float loud, float length, voicesynth::Rng& rng) -> void {
    static const float P[] = { 1.0f, 2.76f, 5.40f, 8.93f };
    size_t start = (size_t)(at * rate), n = (size_t)(length * rate);
    if (out.size() < start + n) out.resize(start + n, 0.0f);
    float ph[4] = { rng.unit(), rng.unit(), rng.unit(), rng.unit() };
    for (size_t i = 0; i < n; i++) {
        float s = (float)i / rate, v = 0.0f;
        for (int k = 0; k < 4; k++) {
            ph[k] += baseHz * P[k] / rate;
            v += std::sin(6.2831853f * ph[k]) * std::exp(-s * (3.0f + k * 4.0f)) / (1 + k);
        }
        out[start + i] += v * loud * 0.6f * std::min(1.0f, s / 0.001f);
    }
}

auto sfx::bubbles(std::vector<float>& out, int rate, float at, int count, float loud, voicesynth::Rng& rng) -> void {
    for (int b = 0; b < count; b++) {
        float t0 = at + rng.unit() * 0.25f, f = 400.0f + rng.unit() * 900.0f, len = 0.03f + rng.unit() * 0.04f;
        size_t start = (size_t)(t0 * rate), n = (size_t)(len * rate);
        if (out.size() < start + n) out.resize(start + n, 0.0f);
        float ph = 0.0f;
        for (size_t i = 0; i < n; i++) {
            float s = (float)i / rate;
            ph += f * (1.0f + s * 12.0f) / rate;
            out[start + i] += std::sin(6.2831853f * ph) * std::exp(-s * 40.0f) * loud * 0.4f;
        }
    }
}

auto sfx::sweep(std::vector<float>& out, int rate, float at, float length, float fromHz, float toHz, float loud,
                  voicesynth::Rng& rng, float q) -> void {
    size_t start = (size_t)(at * rate), n = (size_t)(length * rate);
    if (out.size() < start + n) out.resize(start + n, 0.0f);
    voicesynth::Reso r;
    for (size_t i = 0; i < n; i++) {
        float k = (float)i / n;
        if ((i & 31) == 0) { float f = fromHz * std::pow(toHz / fromHz, k); r.set(std::min(f, rate * 0.45f), f / q, (float)rate); }
        float env = std::sin(3.14159265f * k);
        out[start + i] += r.run(rng.signedUnit()) * env * loud * 0.25f;
    }
}

auto sfx::make(Kind kind, const Tone& toneIn, uint32_t variant, float size, int rate) -> Buffer {
    Buffer b;
    b.rate = rate;
    voicesynth::Rng rng(0x51ed270bu ^ (uint32_t)kind * 2654435761u ^ variant * 40503u);
    Tone t = toneIn;
    // each take a little different
    float detune = 1.0f + (rng.unit() - 0.5f) * 0.16f;
    t.body *= detune; t.noiseHz *= detune; t.clickHz *= detune;
    std::vector<float>& s = b.samples;
    switch (kind) {
    case Kind::Step:
        strike(s, rate, t, 0.0f, 0.7f, t.decay * 4 + 0.03f, rng);
        if (t.crackle > 0.0f) strike(s, rate, t, 0.015f + rng.unit() * 0.02f, 0.35f, t.decay * 3 + 0.03f, rng);
        if (t.wet > 0.0f) bubbles(s, rate, 0.01f, 3, t.wet, rng);
        if (t.ring > 0.0f) ringOut(s, rate, 0.0f, t.body * 1.5f, t.ring * 0.4f, 0.25f, rng);
        normalise(s, 0.55f);
        break;
    case Kind::Land: {
        Tone heavy = t; heavy.body *= 0.6f; heavy.decay *= 1.6f; heavy.noiseHz *= 0.7f;
        strike(s, rate, heavy, 0.0f, 1.0f, heavy.decay * 4 + 0.05f, rng);
        if (t.wet > 0.0f) bubbles(s, rate, 0.02f, 8, t.wet, rng);
        normalise(s, 0.7f * std::min(1.0f, 0.6f + size * 0.4f));
        break;
    }
    case Kind::Break: {
        // a crack, then pieces landing
        Tone crack = t; crack.decay *= 1.5f;
        strike(s, rate, crack, 0.0f, 1.0f, crack.decay * 5 + 0.05f, rng);
        int bits = 3 + (int)(size * 3);
        for (int i = 0; i < bits; i++) strike(s, rate, t, 0.05f + rng.unit() * 0.22f, 0.25f + rng.unit() * 0.3f, t.decay * 2 + 0.03f, rng);
        if (t.ring > 0.0f) ringOut(s, rate, 0.0f, t.body * 1.2f, t.ring, 0.6f, rng);
        if (t.wet > 0.0f) bubbles(s, rate, 0.0f, 10, t.wet, rng);
        normalise(s, 0.8f);
        break;
    }
    case Kind::Place: {
        Tone thunk = t; thunk.body *= 0.8f;
        strike(s, rate, thunk, 0.0f, 1.0f, thunk.decay * 3 + 0.04f, rng);
        normalise(s, 0.6f);
        break;
    }
    case Kind::Chop: {
        Tone wood = t; wood.bodyQ = std::max(wood.bodyQ, 8.0f); wood.decay = std::max(wood.decay, 0.07f);
        strike(s, rate, wood, 0.0f, 1.0f, 0.3f, rng);
        normalise(s, 0.8f);
        break;
    }
    case Kind::Hit: {
        // a thump into a body: a low knock with a falling pitch, and a slap
        size_t n = (size_t)(0.18f * rate);
        s.resize(n, 0.0f);
        float ph = 0.0f;
        for (size_t i = 0; i < n; i++) {
            float x = (float)i / rate;
            ph += (110.0f - 50.0f * std::min(1.0f, x / 0.08f)) * detune / rate;
            s[i] += std::sin(6.2831853f * ph) * std::exp(-x * 22.0f) * 0.9f;
        }
        Tone slap; slap.bodyQ = 0; slap.noiseHz = 1400; slap.decay = 0.03f;
        strike(s, rate, slap, 0.0f, 0.6f, 0.1f, rng);
        normalise(s, 0.8f * std::min(1.0f, 0.5f + size * 0.5f));
        break;
    }
    case Kind::Block: {
        // on a guard: the guard's material clanks (a shield's wood, a blade's metal)
        strike(s, rate, t, 0.0f, 1.0f, t.decay * 4 + 0.05f, rng);
        if (t.ring > 0.0f) ringOut(s, rate, 0.0f, 900.0f * detune, t.ring, 0.5f, rng);
        normalise(s, 0.75f);
        break;
    }
    case Kind::Swing:
        sweep(s, rate, 0.0f, 0.22f, 500.0f, 2200.0f, 1.0f, rng, 2.0f);
        normalise(s, 0.35f);
        break;
    case Kind::Cast: {
        sweep(s, rate, 0.0f, 0.4f, 300.0f, 3000.0f, 1.0f, rng, 3.0f);
        size_t n = (size_t)(0.45f * rate);
        if (s.size() < n) s.resize(n, 0.0f);
        float ph[3] = { 0, 0, 0 };
        for (size_t i = 0; i < n; i++) {
            float x = (float)i / rate, env = std::sin(3.14159265f * x / 0.45f);
            for (int k = 0; k < 3; k++) { ph[k] += (600.0f + k * 450.0f) * (1.0f + x * 2.0f) * detune / rate; s[i] += std::sin(6.2831853f * ph[k]) * env * 0.15f; }
        }
        normalise(s, 0.5f);
        break;
    }
    case Kind::Door: {
        // a creak (a slow, wobbling saw through a wood body), then the knock
        size_t n = (size_t)(0.45f * rate);
        s.resize(n, 0.0f);
        voicesynth::Reso r; r.set(t.body, 120.0f, (float)rate);
        float norm = 1.0f / std::max(1.0f, r.gainAt(t.body, (float)rate));
        float ph = 0.0f;
        for (size_t i = 0; i < n; i++) {
            float x = (float)i / rate;
            ph += (35.0f + 25.0f * std::sin(x * 18.0f) + rng.signedUnit() * 6.0f) / rate;
            float saw = 2.0f * (ph - std::floor(ph)) - 1.0f;
            s[i] += r.run(saw) * norm * std::sin(3.14159265f * std::min(1.0f, x / 0.35f)) * 0.5f;
        }
        strike(s, rate, t, 0.36f, 0.9f, 0.12f, rng);
        normalise(s, 0.6f);
        break;
    }
    case Kind::Blast: {
        size_t n = (size_t)(1.4f * rate);
        s.resize(n, 0.0f);
        voicesynth::Reso lo; lo.set(80.0f, 120.0f, (float)rate);
        float norm = 1.0f / std::max(1.0f, lo.gainAt(80.0f, (float)rate));
        for (size_t i = 0; i < n; i++) {
            float x = (float)i / rate;
            float v = lo.run(rng.signedUnit()) * norm * 2.5f + rng.signedUnit() * std::exp(-x * 30.0f) * 0.5f;
            s[i] = v * std::exp(-x * 3.0f) * std::min(1.0f, x / 0.004f);
        }
        for (int i = 0; i < 8; i++) strike(s, rate, t, 0.1f + rng.unit() * 0.8f, 0.2f, 0.08f, rng);   // debris
        normalise(s, 0.95f);
        break;
    }
    case Kind::Fishing:                 // (no recording for a cue: a small splash, as before there were any)
    case Kind::Splash: {
        Tone w; w.bodyQ = 0; w.noiseHz = 2200; w.decay = 0.12f;
        strike(s, rate, w, 0.0f, 1.0f, 0.4f, rng);
        bubbles(s, rate, 0.03f, 12, 1.0f, rng);
        normalise(s, 0.6f);
        break;
    }
    // ── The menus and moments (audio/Moments.h) ──
    case Kind::Ui: {                    // (no recording: a small tick)
        Tone tick; tick.clickHz = 2600; tick.body = 1500; tick.bodyQ = 6; tick.noiseHz = 3000; tick.decay = 0.012f;
        strike(s, rate, tick, 0.0f, 1.0f, 0.06f, rng);
        normalise(s, 0.25f);
        break;
    }
    case Kind::Cue:
        strike(s, rate, t, 0.0f, 1.0f, t.decay * 4 + 0.05f, rng);
        normalise(s, 0.5f);
        break;
    case Kind::Engine: {                // (no recording: a rough little single-cylinder, a second of it, whole cycles)
        const size_t n = (size_t)rate;
        s.resize(n, 0.0f);
        float lp = 0.0f;
        for (size_t i = 0; i < n; i++) {
            const float x = (float)i / rate, p = x * 38.0f - std::floor(x * 38.0f);
            const float bang = std::exp(-p * 7.0f) * (0.8f + 0.2f * std::sin(6.2831853f * 19.0f * x));
            lp += 0.12f * ((bang * (0.7f + 0.3f * rng.signedUnit()) - 0.12f) - lp);
            s[i] = lp + 0.25f * std::sin(6.2831853f * 76.0f * x) * bang;
        }
        normalise(s, 0.6f);
        b.loop = true;
        break;
    }
    case Kind::Eat: {
        Tone bite; bite.clickHz = 1900; bite.bodyQ = 0; bite.noiseHz = 1500; bite.decay = 0.045f; bite.crackle = 0.8f;
        for (int i = 0; i < 3; i++) strike(s, rate, bite, 0.21f * i + 0.03f * rng.unit(), 1.0f - 0.2f * i, 0.17f, rng);
        normalise(s, 0.45f);
        break;
    }
    case Kind::SpellHit:                // (no recording: a soft burst)
        sweep(s, rate, 0.0f, 0.28f, 1600.0f, 260.0f, 1.0f, rng, 1.0f);
        { Tone pop; pop.bodyQ = 0; pop.noiseHz = 900; pop.decay = 0.05f; strike(s, rate, pop, 0.0f, 0.8f, 0.2f, rng); }
        normalise(s, 0.55f);
        break;
    case Kind::Channel:                 // (only ever played from a recording: SoundDirector asks first)
    case Kind::Zap: {
        const float len = 0.55f;
        s.resize((size_t)(len * rate), 0.0f);
        float arc = 0.0f, hp = 0.0f, ph = 0.0f;
        for (size_t i = 0; i < s.size(); i++) {
            const float x = (float)i / rate, env = std::exp(-x * 7.0f);
            if (rng.unit() < 0.010f + 0.03f * env) arc = 1.0f;           // it jumps, and jumps again
            arc *= 0.985f;
            const float nz = rng.signedUnit();
            hp += 0.35f * (nz - hp);
            ph += 118.0f / rate; ph -= std::floor(ph);
            s[i] = ((nz - hp) * arc * 1.4f + (ph < 0.5f ? 0.22f : -0.22f) * (0.4f + arc)) * env + nz * std::exp(-x * 160.0f);
        }
        normalise(s, 0.6f);
        break;
    }
    case Kind::Omen: {
        const float len = 4.2f;
        s.resize((size_t)(len * rate), 0.0f);
        const float hz[] = { 48.0f, 50.9f, 72.0f, 101.8f, 144.0f, 152.6f };          // (each pair a semitone apart: they beat)
        float ph[6] = { 0, 0, 0, 0, 0, 0 };
        for (size_t i = 0; i < s.size(); i++) {
            const float x = (float)i / rate, sink = 1.0f - 0.05f * std::min(1.0f, x / len);
            const float env = (0.55f * std::exp(-x * 2.2f) + 0.75f * std::pow(std::sin(3.14159265f * std::min(1.0f, x / len)), 1.3f)) * std::min(1.0f, x / 0.004f);
            float v = 0.0f;
            for (int k = 0; k < 6; k++) {
                ph[k] += hz[k] * sink / rate; ph[k] -= std::floor(ph[k]);
                const float sine = std::sin(6.2831853f * ph[k]);
                v += (sine + 0.35f * sine * sine * sine) / (1.0f + 0.45f * k);
            }
            s[i] = v * env * 0.25f;
        }
        sweep(s, rate, 0.2f, 3.6f, 140.0f, 1500.0f, 0.7f, rng, 2.5f);                // the air drawn in
        ringOut(s, rate, 0.0f, 116.0f, 0.55f, 3.0f, rng);                              // the pole itself, struck
        normalise(s, 0.9f);
        break;
    }
    case Kind::Mist: {
        const float len = 2.8f;
        s.resize((size_t)(len * rate), 0.0f);
        voicesynth::Reso r, lo;
        lo.set(95.0f, 80.0f, (float)rate);
        const float ln = 1.0f / std::max(1.0f, lo.gainAt(95.0f, (float)rate));
        for (size_t i = 0; i < s.size(); i++) {
            const float x = (float)i / rate, u = x / len;
            if ((i & 31) == 0) { const float f = 170.0f * std::pow(8.0f, std::sin(3.14159265f * std::pow(u, 0.6f))); r.set(f, f * 0.8f, (float)rate); }
            const float env = std::pow(std::sin(3.14159265f * std::pow(u, 0.55f)), 1.4f), nz = rng.signedUnit();
            s[i] = r.run(nz) * env * 0.12f + lo.run(nz) * ln * env * 1.4f;
        }
        normalise(s, 0.75f);
        break;
    }
    case Kind::Shimmer: {
        const float len = 4.0f;
        s.resize((size_t)(len * rate), 0.0f);
        const float hz[] = { 523.3f, 659.3f, 784.0f, 987.8f, 1174.7f, 1568.0f, 1975.5f, 2349.3f };   // (a wide, open chord, climbing)
        for (int k = 0; k < 8; k++) {
            const float at = 0.16f * k + 0.05f * rng.unit(), vib = 4.0f + 2.0f * rng.unit();
            float ph1 = 0.0f, ph2 = 0.0f;
            for (size_t i = (size_t)(at * rate); i < s.size(); i++) {
                const float x = (float)i / rate - at, f = hz[k] * (1.0f + 0.0015f * std::sin(6.2831853f * vib * x));
                ph1 += f / rate; ph2 += f * 1.003f / rate;
                s[i] += (std::sin(6.2831853f * ph1) + std::sin(6.2831853f * ph2)) * std::min(1.0f, x / 0.03f) * std::exp(-x * 1.25f) * std::min(1.0f, (len - at - x) / 0.4f) / (2.0f + 0.7f * k);
            }
        }
        sweep(s, rate, 0.0f, 2.4f, 900.0f, 5200.0f, 0.35f, rng, 1.2f);
        normalise(s, 0.55f);
        break;
    }
    case Kind::Rumble: {
        const size_t n = (size_t)(7.0f * rate), F = (size_t)(0.5f * rate);
        s.resize(n, 0.0f);
        float a = 0.0f, c = 0.0f;
        for (size_t i = 0; i < n; i++) {
            const float x = (float)i / rate;
            a += 0.028f * (rng.signedUnit() - a); c += 0.028f * (a - c);                // (about 100 Hz)
            s[i] = c * 6.0f * (0.75f + 0.25f * std::sin(6.2831853f * 0.6f * x)) + 0.35f * std::sin(6.2831853f * 41.0f * x) + 0.30f * std::sin(6.2831853f * 43.5f * x);
        }
        for (size_t i = 0; i < F; i++) { const float k = 1.5707963f * (float)i / F; s[i] = s[i] * std::sin(k) + s[n - F + i] * std::cos(k); }
        s.resize(n - F);
        normalise(s, 0.7f);
        b.loop = true;
        break;
    }
    // ── Being in water (Eddie, 2026-12-22: "We need swimming sounds") ──
    // Water has no note of its own: what you hear is noise shaped by the hole a body makes (a low swell), its edge
    // tearing (the bright hiss) and the air it traps (bubbles: small ones high, big ones low)
    case Kind::Plunge: {
        const float len = 0.7f + 0.35f * size;
        s.resize((size_t)(len * rate), 0.0f);
        voicesynth::Reso low, mid;
        const float lowHz = 190.0f / std::sqrt(std::max(0.3f, size)) * detune, midHz = 850.0f * detune;
        low.set(lowHz, lowHz * 0.9f, (float)rate); mid.set(midHz, 900.0f, (float)rate);
        const float ln = 1.0f / std::max(1.0f, low.gainAt(lowHz, (float)rate)), mn = 1.0f / std::max(1.0f, mid.gainAt(midHz, (float)rate));
        float hp = 0.0f, spray = 0.0f;
        for (size_t i = 0; i < s.size(); i++) {
            const float x = (float)i / rate, n = rng.signedUnit();
            const float slap = std::exp(-x * 26.0f) * std::min(1.0f, x / 0.002f);
            // the hole: a swell just after, then it closes with a second, deeper one
            const float hole = std::exp(-std::pow((x - 0.06f) / 0.07f, 2.0f)) + 0.7f * std::exp(-std::pow((x - 0.24f - 0.05f * size) / 0.10f, 2.0f));
            // the spray: up at once, pattering down in grains
            if (rng.unit() < 0.03f) spray = 0.4f + 0.6f * rng.unit();
            spray *= 0.9992f;
            hp += 0.45f * (n - hp);
            const float fall = std::min(1.0f, x / 0.05f) * std::exp(-x * (5.0f / (0.6f + 0.5f * size)));
            s[i] = mid.run(n) * mn * (slap * 1.6f + hole * 0.5f) + low.run(n) * ln * hole * (0.6f + 1.5f * size) + (n - hp) * fall * (0.10f + 0.35f * spray);
        }
        bubbles(s, rate, 0.10f, 6 + (int)(size * 5), 0.45f, rng);
        bubbles(s, rate, 0.28f, 5 + (int)(size * 4), 0.30f, rng);
        normalise(s, 0.75f * std::min(1.0f, 0.55f + 0.3f * size));
        break;
    }
    case Kind::Stroke:
        // the hand in, the pull (a swell of water pushed back), and what drips off it
        sweep(s, rate, 0.0f, 0.42f, 420.0f * detune, 760.0f * detune, 1.0f, rng, 0.9f);
        sweep(s, rate, 0.10f, 0.38f, 1500.0f * detune, 900.0f * detune, 0.35f, rng, 0.8f);
        { Tone in; in.bodyQ = 0; in.noiseHz = 1700; in.decay = 0.05f; strike(s, rate, in, 0.0f, 0.22f, 0.15f, rng); }
        bubbles(s, rate, 0.12f, 3 + (int)(rng.unit() * 3), 0.10f, rng);
        normalise(s, 0.42f);
        break;
    case Kind::Wade: {
        // a leg pushing through: a slosh, and the water folding back behind it
        Tone in; in.bodyQ = 0; in.noiseHz = 1100.0f * detune; in.decay = 0.06f;
        strike(s, rate, in, 0.0f, 0.55f, 0.2f, rng);
        sweep(s, rate, 0.03f, 0.26f, 900.0f * detune, 380.0f * detune, 1.0f, rng, 1.0f);
        bubbles(s, rate, 0.05f, 3, 0.16f, rng);
        normalise(s, 0.42f * std::min(1.0f, 0.6f + 0.4f * size));
        break;
    }
    case Kind::Dive:
        // the water closing over your ears
        sweep(s, rate, 0.0f, 0.55f, 1100.0f, 170.0f, 1.0f, rng, 1.0f);
        for (int i = 0; i < 9; i++) {
            const float at = 0.08f + rng.unit() * 0.55f, f = 170.0f + rng.unit() * 380.0f, len = 0.05f + rng.unit() * 0.07f;
            const size_t start = (size_t)(at * rate), n = (size_t)(len * rate);
            if (s.size() < start + n) s.resize(start + n, 0.0f);
            float ph = 0.0f;
            for (size_t k = 0; k < n; k++) { const float x = (float)k / rate; ph += f * (1.0f + x * 6.0f) / rate; s[start + k] += std::sin(6.2831853f * ph) * std::sin(3.14159265f * (float)k / n) * 0.14f; }
        }
        normalise(s, 0.5f);
        break;
    case Kind::Surface:
        // up through it: a rush, then drips
        sweep(s, rate, 0.0f, 0.34f, 350.0f, 1900.0f, 1.0f, rng, 0.9f);
        sweep(s, rate, 0.16f, 0.5f, 2600.0f, 1500.0f, 0.45f, rng, 0.8f);
        for (int i = 0; i < 6; i++) bubbles(s, rate, 0.25f + 0.11f * i, 1, 0.13f * (1.0f - 0.12f * i), rng);
        normalise(s, 0.5f);
        break;
    case Kind::Under: {
        // under water: a low, slow press on the ears, and now and then a bubble going by
        const size_t n = (size_t)(9.0f * rate), F = (size_t)(0.25f * rate);
        s.resize(n, 0.0f);
        float a = 0.0f, b2 = 0.0f;
        for (size_t i = 0; i < n; i++) {
            const float x = (float)i / n;
            a += 0.030f * (rng.signedUnit() - a); b2 += 0.030f * (a - b2);          // (two soft poles, about 110 Hz)
            s[i] = b2 * (1.0f + 0.3f * std::sin(6.2831853f * 2.0f * x) + 0.2f * std::sin(6.2831853f * 5.0f * x + 1.0f));
        }
        normalise(s, 0.5f);
        for (int i = 0; i < 7; i++) {
            const float f = 240.0f + rng.unit() * 260.0f, len = 0.06f + rng.unit() * 0.05f;
            const size_t start = F + (size_t)((0.02f + 0.13f * i + 0.05f * rng.unit()) * (float)(n - 3 * F)), m = (size_t)(len * rate);
            float ph = 0.0f;
            for (size_t k = 0; k < m && start + k < n - F; k++) { const float t2 = (float)k / rate; ph += f * (1.0f + t2 * 7.0f) / rate; s[start + k] += std::sin(6.2831853f * ph) * std::sin(3.14159265f * (float)k / m) * 0.11f; }
        }
        for (size_t i = 0; i < F; i++) { const float k = (float)i / F; s[i] = s[i] * k + s[n - F + i] * (1.0f - k); }     // (no seam)
        s.resize(n - F);
        normalise(s, 0.45f);
        b.loop = true;
        break;
    }
    case Kind::Surf:
    case Kind::Cascade:
    case Kind::Cicadas:
    case Kind::Harbor:
    case Kind::Wind: {
        // a 4 s loop of soft gusting noise (the engine fades it with exposure)
        size_t n = (size_t)((kind==Kind::Wind ? 4.0f : 9.0f) * rate);
        s.resize(n, 0.0f);
        voicesynth::Reso band;
        float brown = 0.0f;
        for (size_t i = 0; i < n; i++) {
            float x = (float)i / n;
            float gust = 0.6f + 0.25f * std::sin(6.2831853f * x * 2) + 0.15f * std::sin(6.2831853f * x * 5 + 1.3f);   // whole cycles: loops cleanly
            if ((i & 63) == 0) band.set(250.0f + gust * 500.0f, 300.0f, (float)rate);
            brown = brown * 0.985f + rng.signedUnit() * 0.15f;
            s[i] = (band.run(rng.signedUnit()) * 0.12f + brown * 0.5f) * gust;
        }
        if(kind!=Kind::Wind) {
            float low=0, slow=0;
            for(size_t i=0;i<n;i++){
                float t=float(i)/rate;
                float hiss=rng.signedUnit();
                low+=0.22f*(hiss-low);
                slow+=0.035f*(low-slow);
                if(kind==Kind::Surf) {
                    float wash=0.5f+0.5f*std::sin(t*1.45f+0.47f*std::sin(t*0.78f));
                    s[i]=(0.2f+wash)*(slow+low*0.35f)+hiss*0.15f*wash*wash;
                } else if(kind==Kind::Cascade) {
                    s[i]=(low+0.25f*hiss+1.4f*slow)*(0.84f+0.12f*std::sin(t*4.1f));
                } else if(kind==Kind::Cicadas) {
                    float chirp=std::max(0.f,std::sin(13*t+std::sin(t)))*std::max(0.f,std::sin(t*2.9f));
                    s[i]=chirp*(0.6f+0.4f*std::sin(t*197))*(std::sin(23100*t+3*std::sin(t*43))+hiss*0.25f);
                } else {
                    // Distant crowd murmur and the occasional pair of dock knocks.
                    float pulse=std::fmod(t,3.42f);
                    float knock=std::exp(-pulse*24)+0.7f*std::exp(-std::abs(pulse-0.31f)*38);
                    s[i]=slow*(0.52f+0.28f*std::sin(t*2.1f)+0.15f*std::sin(t*5.9f))
                         +knock*(0.10f*std::sin(t*920)+0.23f*low);
                }
            }
        }
        // fold the end into the start so the loop has no seam
        const size_t F = (size_t)(0.25f * rate);
        for (size_t i = 0; i < F; i++) {
            float k = (float)i / F;
            s[i] = s[i] * k + s[n - F + i] * (1.0f - k);
        }
        s.resize(n - F);
        normalise(s, 0.5f);
        b.loop = true;
        break;
    }
    default: break;
    }
    return b;
}
