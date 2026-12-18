// VoiceSynth.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "VoiceSynth.h"

auto voicesynth::Utterance::mouthAt(float t) const -> float {
        if (mouth.empty() || t < 0.0f) return 0.0f;
        float f = t * MOUTH_HZ;
        size_t i = (size_t)f;
        if (i + 1 >= mouth.size()) return i < mouth.size() ? mouth[i] : 0.0f;
        float k = f - (float)i;
        return mouth[i] * (1 - k) + mouth[i + 1] * k;
    }

auto voicesynth::vowel(V v) -> const VowelShape& {
    static const VowelShape S[] = {
        { { 730, 1090, 2440, 3400 }, 1.00f },   // AA  "father"
        { { 660, 1720, 2410, 3400 }, 0.85f },   // AE  "cat"
        { { 530, 1840, 2480, 3500 }, 0.60f },   // EH  "bed"
        { { 270, 2290, 3010, 3600 }, 0.30f },   // IY  "see"
        { { 570,  840, 2410, 3300 }, 0.70f },   // OW  "go"
        { { 300,  870, 2240, 3300 }, 0.35f },   // UW  "too"
        { { 520, 1190, 2390, 3400 }, 0.55f },   // UH  "but"
    };
    return S[(int)v];
}

auto voicesynth::consonant(char c) -> Consonant {
    switch (c) {
    case 'p': return { C::Plosive, 900 };   case 't': return { C::Plosive, 3500 };
    case 'k': case 'c': case 'q': return { C::Plosive, 1800 };
    case 'b': return { C::VoicedPlosive, 800 }; case 'd': return { C::VoicedPlosive, 3000 };
    case 'g': return { C::VoicedPlosive, 1600 };
    case 's': case 'x': return { C::Fricative, 5800 }; case 'f': return { C::Fricative, 4000 };
    case 'h': return { C::Aspirate, 2000 };
    case 'z': return { C::VoicedFricative, 5200 }; case 'v': return { C::VoicedFricative, 3500 };
    case 'j': return { C::VoicedFricative, 2600 };
    case 'm': case 'n': return { C::Nasal, 0 };
    case 'l': case 'r': case 'w': return { C::Liquid, 0 };
    default: return { C::None, 0 };
    }
}

auto voicesynth::vowelFor(const std::string& g) -> V {
    if (g.rfind("ee", 0) == 0 || g.rfind("ea", 0) == 0 || g.rfind("ie", 0) == 0) return V::IY;
    if (g.rfind("oo", 0) == 0 || g.rfind("ou", 0) == 0) return V::UW;
    switch (g[0]) {
    case 'a': return g.size() > 1 ? V::EH : V::AE;
    case 'e': return V::EH; case 'i': case 'y': return V::IY;
    case 'o': return V::OW; default: return V::UH;
    }
}

auto voicesynth::plan(const Voice& voice, const std::string& text, Rng& rng) -> std::vector<Syl> {
    std::vector<Syl> out;
    std::string word;
    // Do not change the text, pauses or RNG. Attach one cue to each sentence.
    size_t first=0;
    int pose=faceCue::Rest;
    auto finish=[&](char end) {
        if (first==out.size()) return;
        if (!pose && end=='?') pose=faceCue::Skeptical;
        if (!pose && end=='!') pose=faceCue::Surprised;
        for (;first<out.size();++first) out[first].pose=pose;
        pose=faceCue::Rest;
    };
    const float range = 1.0f + voice.range * 5.0f;               // semitones a syllable may wander
    auto flushWord = [&]() {
        if (word.empty()) return;
        if (word=="stop" || word=="angry" || word=="hate" || word=="thief") pose=faceCue::Angry;
        else if (word=="help" || word=="sorry" || word=="afraid" || word=="hurt" || word=="ouch") pose=faceCue::Worried;
        else if (word=="wow" || word=="whoa" || word=="amazing") pose=faceCue::Surprised;
        else if (word=="easy" || word=="obviously" || word=="ha") pose=faceCue::Smug;
        else if (!pose && (word=="hello" || word=="hi" || word=="welcome" || word=="thanks" || word=="great")) pose=faceCue::Happy;
        // vowel groups, and the consonants around them
        std::vector<std::pair<std::string, std::string>> groups;   // (consonants before, vowels)
        std::string cons, tail;
        for (size_t i = 0; i < word.size(); i++) {
            char c = word[i];
            bool vw = isVowel(c) && !(c == 'y' && i == 0);
            if (vw) {
                std::string g(1, c);
                while (i + 1 < word.size() && isVowel(word[i + 1])) g += word[++i];
                groups.push_back({ cons, g });
                cons.clear();
            } else cons += c;
        }
        tail = cons;
        // a silent final e ("make", "stone")
        if (groups.size() > 1 && groups.back().second == "e" && tail.empty()) groups.pop_back();
        if (groups.empty()) groups.push_back({ word.substr(0, 1), "u" });   // "hmm", "shh"
        if (groups.size() > 4) groups.resize(4);                            // a mumble, not a reading
        for (size_t g = 0; g < groups.size(); g++) {
            Syl s;
            const std::string& c = groups[g].first;
            if (!c.empty()) s.onset = consonant(c.back());
            s.v = vowelFor(groups[g].second);
            s.semis = rng.signedUnit() * range * 0.5f + (g == 0 ? range * 0.35f : 0.0f);   // first syllable stressed
            s.wordStart = g == 0;
            out.push_back(s);
        }
        if (!tail.empty()) out.back().coda = consonant(tail[0]);
        out.back().pauseAfter = 0.035f;
        word.clear();
    };
    for (char ch : text) {
        char c = (char)std::tolower((unsigned char)ch);
        if (std::isalpha((unsigned char)c)) { word += c; continue; }
        flushWord();
        if (out.empty()) continue;
        if (c == ',' || c == ';' || c == ':' || c == '-') out.back().pauseAfter = 0.16f;
        if (c == '.' || c == '!' || c == '?') {
            finish(c);
            out.back().pauseAfter = 0.3f;
            if (c == '?') out.back().glide = 3.0f + voice.range * 6.0f;         // rises
            if (c == '!') for (size_t i = out.size(); i-- > 0 && out.size() - i <= 4;) { out[i].loud = 1.25f; out[i].semis += 2.0f; }
            if (c == '.') out.back().glide = -1.5f - voice.range * 2.0f;        // falls
        }
    }
    flushWord();
    finish(0);
    // the line drifts down as it goes (declination), the style shapes it
    for (size_t i = 0; i < out.size(); i++) {
        float t = out.size() > 1 ? (float)i / (out.size() - 1) : 0.0f;
        out[i].semis -= t * (1.0f + voice.range * 2.0f);
        if (voice.style == 1) { out[i].semis += 3.0f + rng.signedUnit() * 2.0f; out[i].glide += 2.0f; }   // chirpy: up, skipping
        if (voice.style == 2) {                                                                             // grunty: low, open, rough
            out[i].semis -= 4.0f;
            if (out[i].v == V::IY || out[i].v == V::EH) out[i].v = V::UH;
            if (out[i].onset.kind == C::Fricative || out[i].onset.kind == C::Liquid) out[i].onset = { C::Aspirate, 900 };
        }
    }
    return out;
}

auto voicesynth::speak(const Voice& voiceIn, const std::string& text, int rate, uint32_t seed) -> Utterance {
    Voice voice = voiceIn;
    voice.clamp();
    Utterance u;
    u.rate = rate;
    Rng rng(hashText(text, seed ^ hashText(voice.text())));
    std::vector<Syl> syls = plan(voice, text, rng);
    u.syllables = (int)syls.size();
    if (syls.empty()) return u;

    // ── the timeline: (start time, target) keys ──────────
    struct Key { float t; Target tg; };
    std::vector<Key> keys;
    const float syl = 1.0f / voice.syllablesPerSecond() * (voice.style == 1 ? 0.8f : voice.style == 2 ? 1.15f : 1.0f);
    const float fs = voice.formantScale();
    const bool soft = voice.style == 0;
    float t = 0.05f;
    Target rest;                                        // silence, mouth shut
    keys.push_back({ 0.0f, rest });
    auto shaped = [&](V v) {
        Target tg;
        const VowelShape& s = vowel(v);
        for (int i = 0; i < 4; i++) tg.f[i] = s.f[i] * fs;
        tg.open = s.open;
        return tg;
    };
    for (const Syl& s : syls) {
        if (s.pose!=(u.reactions.empty()?faceCue::Rest:u.reactions.back().pose))
            u.reactions.push_back({t,s.pose});
        Target vw = shaped(s.v);
        vw.voiced = s.loud;
        vw.semis = s.semis;
        vw.nasal = voice.nasal * 0.5f;
        // the consonant before it
        float cons = 0.0f;
        Target ct = vw;
        ct.open = 0.15f;
        switch (s.onset.kind) {
        case C::Plosive: case C::VoicedPlosive: {
            // closure (quiet, mouth shut), then a burst into the vowel
            Target close = vw; close.voiced = s.onset.kind == C::VoicedPlosive ? 0.25f : 0.0f; close.open = 0.0f;
            keys.push_back({ t, close });
            float hold = syl * 0.12f;
            Target burst = vw; burst.voiced = s.onset.kind == C::VoicedPlosive ? 0.4f : 0.0f;
            burst.noise = soft ? 0.15f : 0.32f; burst.noiseHz = s.onset.noiseHz; burst.open = 0.3f;
            keys.push_back({ t + hold, burst });
            cons = hold + syl * 0.06f;
            break;
        }
        case C::Fricative: case C::VoicedFricative:
            ct.voiced = s.onset.kind == C::VoicedFricative ? 0.35f : 0.0f;
            ct.noise = soft ? 0.16f : 0.3f; ct.noiseHz = s.onset.noiseHz; ct.open = 0.2f;
            keys.push_back({ t, ct });
            cons = syl * 0.2f;
            break;
        case C::Aspirate:
            ct.voiced = 0.0f; ct.asp = 0.6f; ct.open = vw.open * 0.7f;
            keys.push_back({ t, ct });
            cons = syl * 0.16f;
            break;
        case C::Nasal:
            ct.voiced = 0.6f; ct.nasal = 1.0f; ct.open = 0.0f;
            ct.f[0] = 260 * fs; ct.f[1] = 1000 * fs;
            keys.push_back({ t, ct });
            cons = syl * 0.18f;
            break;
        case C::Liquid:
            ct.voiced = 0.8f; ct.open = 0.35f;
            ct.f[0] = 350 * fs; ct.f[1] = 1100 * fs; ct.f[2] = 2000 * fs;
            keys.push_back({ t, ct });
            cons = syl * 0.14f;
            break;
        default: break;
        }
        t += cons;
        // the vowel, gliding in pitch to its end
        keys.push_back({ t, vw });
        float vowelLen = std::max(0.05f, syl - cons - (s.coda.kind != C::None ? syl * 0.15f : 0.0f));
        Target end = vw; end.semis = s.semis + s.glide;
        keys.push_back({ t + vowelLen * 0.85f, end });
        t += vowelLen;
        // a dip between syllables, so they're heard as beats (the
        // rhythm is most of what makes mumble sound like talk)
        if (s.coda.kind == C::None && s.pauseAfter <= 0.0f) {
            Target dip = end; dip.voiced *= 0.3f; dip.open *= 0.4f;
            keys.push_back({ t - syl * 0.1f, dip });
        }
        // a closing consonant (the word's last)
        if (s.coda.kind != C::None) {
            Target cd = end;
            cd.open = 0.1f;
            if (s.coda.kind == C::Nasal) { cd.nasal = 1.0f; cd.voiced = 0.5f; cd.open = 0.0f; }
            else if (s.coda.kind == C::Fricative || s.coda.kind == C::VoicedFricative) { cd.voiced *= 0.2f; cd.noise = 0.2f; cd.noiseHz = s.coda.noiseHz; }
            else if (s.coda.kind == C::Plosive || s.coda.kind == C::VoicedPlosive) { cd.voiced = 0.0f; cd.open = 0.0f; }
            keys.push_back({ t, cd });
            t += syl * 0.15f;
        }
        if (s.pauseAfter > 0.0f) {
            Target quiet = end; quiet.voiced = 0.0f; quiet.noise = 0.0f; quiet.asp = 0.0f; quiet.nasal = 0.0f; quiet.open = 0.0f;
            keys.push_back({ t, quiet });
            t += s.pauseAfter;
        }
    }
    Target last = keys.back().tg; last.voiced = 0; last.noise = 0; last.asp = 0; last.nasal = 0; last.open = 0;
    keys.push_back({ t, last });
    t += 0.12f;

    // ── render ───────────────────────────────────────────
    const size_t n = (size_t)(t * rate);
    u.samples.assign(n, 0.0f);
    Reso cascade[4], fric, nasalR;
    float fricNorm = 1.0f;
    nasalR.set(260.0f * fs, 100.0f, (float)rate);
    Target cur = rest;
    const float smooth = 1.0f - std::exp(-1.0f / (rate * 0.012f));     // 12 ms glides between sounds
    const float f0Base = voice.baseHz();
    float phase = 0.0f, gPrev = 0.0f, shimmer = 1.0f, jitter = 1.0f, f0 = f0Base;
    float dcIn = 0.0f, dcOut = 0.0f;
    size_t k = 0;
    int retune = 0;
    float mouthSum = 0.0f;
    int mouthN = 0;
    const int perMouth = rate / Utterance::MOUTH_HZ;
    for (size_t i = 0; i < n; i++) {
        float time = (float)i / rate;
        while (k + 1 < keys.size() && keys[k + 1].t <= time) k++;
        const Target& tg = keys[k].tg;
        // ease every value toward the current key
        for (int j = 0; j < 4; j++) cur.f[j] += (tg.f[j] - cur.f[j]) * smooth;
        cur.voiced += (tg.voiced - cur.voiced) * smooth;
        cur.noise += (tg.noise - cur.noise) * smooth * 2.0f;
        cur.noiseHz += (tg.noiseHz - cur.noiseHz) * smooth;
        cur.asp += (tg.asp - cur.asp) * smooth;
        cur.nasal += (tg.nasal - cur.nasal) * smooth;
        cur.open += (tg.open * std::min(1.0f, tg.voiced + tg.asp + 0.2f) - cur.open) * smooth;
        cur.semis += (tg.semis - cur.semis) * smooth * 0.6f;
        // the filters follow (every 32 samples is plenty)
        if (retune-- <= 0) {
            retune = 32;
            const float bw[4] = { 60.0f + voice.nasal * 90.0f + voice.breath * 60.0f, 90.0f, 140.0f, 220.0f };
            for (int j = 0; j < 4; j++) cascade[j].set(std::min(cur.f[j], rate * 0.45f), bw[j] * fs, (float)rate);
            float fh = std::min(cur.noiseHz, rate * 0.45f);
            fric.set(fh, cur.noiseHz * 0.35f, (float)rate);
            fricNorm = 1.0f / std::max(1.0f, fric.gainAt(fh, (float)rate));   // the hiss as loud whatever its pitch
        }
        // the buzz: a glottal pulse each period, jittered by roughness
        f0 = f0Base * std::pow(2.0f, cur.semis / 12.0f);
        phase += f0 * jitter / rate;
        if (phase >= 1.0f) {
            phase -= 1.0f;
            jitter = 1.0f + rng.signedUnit() * voice.rough * 0.06f;
            shimmer = 1.0f + rng.signedUnit() * voice.rough * 0.5f;
        }
        const float open = 0.45f, close = 0.18f;
        float g = phase < open ? 0.5f * (1.0f - std::cos(3.14159265f * phase / open))
                : phase < open + close ? std::cos(1.5707963f * (phase - open) / close) : 0.0f;
        float buzz = (g - gPrev) * 6.0f;                   // lips radiate the change
        gPrev = g;
        float noise = rng.signedUnit();
        float breathy = voice.breath * 0.5f + cur.asp;
        float src = buzz * cur.voiced * shimmer * (1.0f - voice.breath * 0.5f) + noise * breathy * (0.25f + g * 0.5f) * (cur.voiced + cur.asp);
        float y = src;
        for (int j = 0; j < 4; j++) y = cascade[j].run(y);
        y *= 0.35f;
        y += fric.run(noise) * fricNorm * cur.noise * 0.5f;
        y += nasalR.run(buzz * cur.voiced) * cur.nasal * 0.6f;
        // remove any DC
        float hp = y - dcIn + 0.995f * dcOut;
        dcIn = y; dcOut = hp;
        u.samples[i] = hp;
        // the mouth, 60 times a second
        mouthSum += cur.open;
        if (++mouthN >= perMouth) { u.mouth.push_back(std::clamp(mouthSum / mouthN, 0.0f, 1.0f)); mouthSum = 0.0f; mouthN = 0; }
    }
    // loud enough, never clipping
    float peak = 0.0f;
    for (float s : u.samples) peak = std::max(peak, std::fabs(s));
    if (peak > 1e-6f) {
        float gain = 0.85f * voice.volume / peak;
        for (float& s : u.samples) s *= gain;
    }
    return u;
}
