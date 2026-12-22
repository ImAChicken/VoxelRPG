// The only file that compiles miniaudio (audio/AudioEngine.h says why).
// Our headers first: on Windows miniaudio brings in windows.h, whose
// macros (near, far, FAR, small, min, max …) would break code after it
#include "AudioEngine.h"
#include <chrono>

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <miniaudio.h>
// stb_vorbis decodes the recordings (.ogg; public domain, one file)
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.inl"   // (not .c: the game globs src/*.c, and it must only compile here)
#undef L
#undef C
#undef R
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

namespace sound {

static void onAudio(ma_device* dev, void* out, const void* in, ma_uint32 frames) {
    (void)in;
    static_cast<AudioEngine*>(dev->pUserData)->mix(static_cast<float*>(out), frames);
}

AudioEngine::~AudioEngine() { shutdown(); }

bool AudioEngine::init() {
    if (running) return true;
    auto* dev = new ma_device();
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = 48000;
    cfg.dataCallback = onAudio;
    cfg.pUserData = this;
    cfg.periodSizeInMilliseconds = 15;
    // VOXELRPG_NULL_AUDIO=1: a pretend device (no sound card: tests,
    // a headless box). The mixer runs and mouths move; nothing is heard
    static ma_context nullCtx;
    ma_context* ctx = nullptr;
    if (std::getenv("VOXELRPG_NULL_AUDIO")) {
        ma_backend b[] = { ma_backend_null };
        if (ma_context_init(b, 1, nullptr, &nullCtx) == MA_SUCCESS) ctx = &nullCtx;
    }
    if (ma_device_init(ctx, &cfg, dev) != MA_SUCCESS) {
        std::cerr << "No sound device: playing without sound\n";
        delete dev;
        return false;
    }
    deviceRate = (int)dev->sampleRate;
    if (ma_device_start(dev) != MA_SUCCESS) {
        std::cerr << "The sound device wouldn't start: playing without sound\n";
        ma_device_uninit(dev);
        delete dev;
        return false;
    }
    device = dev;
    running = true;
    std::cout << "Sound: " << dev->playback.name << " at " << deviceRate << " Hz\n";
    return true;
}

void AudioEngine::shutdown() {
    if (!device) return;
    auto* dev = static_cast<ma_device*>(device);
    ma_device_uninit(dev);
    delete dev;
    device = nullptr;
    running = false;
    std::lock_guard<std::mutex> g(lock);
    sources.clear();
}

void AudioEngine::setListener(glm::vec3 pos, glm::vec3 forward, glm::vec3 up) {
    ear = pos;
    if (glm::length(forward) > 1e-4f) fwd = glm::normalize(forward);
    if (glm::length(up) > 1e-4f) upv = glm::normalize(up);
}

uint32_t AudioEngine::play(const SampleData& s, int rate, bool loop, const PlayDesc& d) {
    if (!running || !s || s->empty()) return 0;
    Source src;
    src.data = s;
    src.rate = rate;
    src.loop = loop;
    src.desc = d;
    std::lock_guard<std::mutex> g(lock);
    src.id = nextId++;
    if (nextId == 0) nextId = 1;
    sources.push_back(std::move(src));
    place(sources.back(), 0.0f, nullptr);      // its first gains, before it's heard
    return sources.back().id;
}

uint32_t AudioEngine::play(const sfx::Buffer& b, const PlayDesc& d) {
    // the bank keeps the buffer; share its samples without a copy
    SampleData s(std::shared_ptr<const std::vector<float>>(), &b.samples);
    return play(s, b.rate, b.loop, d);
}

uint32_t AudioEngine::playFeed(std::shared_ptr<PcmFeed> feed, const PlayDesc& d) {
    if (!running || !feed) return 0;
    Source src;
    src.feed = std::move(feed);
    src.desc = d;
    std::lock_guard<std::mutex> g(lock);
    src.id = nextId++;
    if (nextId == 0) nextId = 1;
    sources.push_back(std::move(src));
    place(sources.back(), 0.0f, nullptr);
    return sources.back().id;
}

uint32_t AudioEngine::speak(std::shared_ptr<const voicesynth::Utterance> u, const PlayDesc& d) {
    if (!running || !u || u->samples.empty()) return 0;
    SampleData s(u, &u->samples);              // the samples live as long as the utterance
    PlayDesc v = d;
    v.bus = Bus::Voices;
    if (v.follow) stopFollowing(v.follow, Bus::Voices);   // one line at a time per mouth
    uint32_t id = play(s, u->rate, false, v);
    std::lock_guard<std::mutex> g(lock);
    for (Source& src : sources) if (src.id == id) src.utter = u;
    return id;
}

void AudioEngine::stop(uint32_t id) {
    std::lock_guard<std::mutex> g(lock);
    for (Source& s : sources) if (s.id == id) s.done = true;
}
void AudioEngine::stopFollowing(uint64_t entity, Bus bus) {
    std::lock_guard<std::mutex> g(lock);
    for (Source& s : sources) if (s.desc.follow == entity && s.desc.bus == bus) s.done = true;
}
void AudioEngine::setGain(uint32_t id, float gain) {
    std::lock_guard<std::mutex> g(lock);
    for (Source& s : sources) if (s.id == id) s.desc.gain = gain;
}
void AudioEngine::setPos(uint32_t id, glm::vec3 pos) {
    std::lock_guard<std::mutex> g(lock);
    for (Source& s : sources) if (s.id == id) s.desc.pos = pos;
}
void AudioEngine::setPitch(uint32_t id, float pitch) {
    std::lock_guard<std::mutex> g(lock);
    for (Source& s : sources) if (s.id == id) s.desc.pitch = std::clamp(pitch, 0.05f, 8.0f);
}
bool AudioEngine::playing(uint32_t id) const {
    std::lock_guard<std::mutex> g(lock);
    for (const Source& s : sources) if (s.id == id) return !s.done;
    return false;
}
size_t AudioEngine::active() const {
    std::lock_guard<std::mutex> g(lock);
    return sources.size();
}
AudioEngine::FaceSample AudioEngine::faceOf(uint64_t entity) const {
    std::lock_guard<std::mutex> g(lock);
    for (const Source& s : sources)
        if (s.utter && s.desc.follow == entity && !s.done) {
            float t=(float)(s.cursor / s.rate);
            return {s.utter->mouthAt(t),s.utter->reactionAt(t)};
        }
    return {};
}
bool AudioEngine::speaking(uint64_t entity) const {
    std::lock_guard<std::mutex> g(lock);
    for (const Source& s : sources) if (s.utter && s.desc.follow == entity && !s.done) return true;
    return false;
}

// Where it is to the ears: loudness in each, and how dull
void AudioEngine::place(Source& s, float dt, const std::function<uint16_t(int, int, int)>& blockAt) {
    // ears under water: everything out there is dull and further off (not the menus, nor music on your own headphones)
    const bool wet = s.desc.inWorld || s.desc.bus == Bus::Ambience;
    const float busGain = master * busVol[(int)s.desc.bus] * s.desc.gain * (wet ? 1.0f - 0.35f * under : 1.0f);
    const float wetCut = wet ? 20000.0f * std::pow(UNDER_HZ / 20000.0f, under) : 20000.0f;
    if (!s.desc.inWorld) {
        s.tgtL = s.tgtR = busGain * (s.feed ? 1.0f : 0.75f);
        s.tgtCut = wetCut;
        return;
    }
    glm::vec3 to = s.desc.pos - ear;
    float dist = glm::length(to);
    // distance: full within REF, then falling (voxels: 10 to a metre)
    const float REF = 15.0f, MAX_DIST = 520.0f;
    float att = dist <= REF ? 1.0f : REF / (REF + (dist - REF) * 0.9f);
    if (dist > MAX_DIST * 0.8f) att *= std::max(0.0f, (MAX_DIST - dist) / (MAX_DIST * 0.2f));   // fades to nothing at MAX_DIST
    // walls, ten times a second (spread over frames)
    s.occT -= dt;
    if (blockAt && muffling && s.occT <= 0.0f && dist < MAX_DIST) {
        s.through = throughWalls(ear, s.desc.pos, blockAt);
        s.occT = 0.1f;
    }
    if (!muffling) s.through = Through();
    // direction: which ear, and behind is a little duller
    float pan = 0.0f, front = 1.0f;
    if (dist > 0.5f) {
        glm::vec3 dir = to / dist;
        glm::vec3 right = glm::normalize(glm::cross(fwd, upv));
        pan = std::clamp(glm::dot(dir, right), -1.0f, 1.0f);
        front = glm::dot(dir, fwd);
    }
    float a = (pan + 1.0f) * 0.25f * 3.14159265f;              // equal power…
    float l = std::cos(a), r = std::sin(a);
    l = 0.35f * 0.7071f + 0.65f * l;                            // …never fully in one ear
    r = 0.35f * 0.7071f + 0.65f * r;
    float g = busGain * att * s.through.gain;
    s.tgtL = g * l;
    s.tgtR = g * r;
    float behind = front < 0.0f ? 1.0f + front * 0.45f : 1.0f;  // straight behind: 55% of the highs
    s.tgtCut = std::min(wetCut, s.through.cutoffHz * behind);
}

void AudioEngine::update(float dt, const std::function<bool(uint64_t, glm::vec3&)>& where,
                         const std::function<uint16_t(int, int, int)>& blockAt) {
    if (!running) return;
    clock += dt;
    under += ((underWater ? 1.0f : 0.0f) - under) * (1.0f - std::exp(-dt * 14.0f));
    std::lock_guard<std::mutex> g(lock);
    // finished ones go (the mixer only marks them)
    sources.erase(std::remove_if(sources.begin(), sources.end(), [](const Source& s) { return s.done; }), sources.end());
    for (Source& s : sources) {
        if (s.desc.follow && where) {
            glm::vec3 p;
            if (where(s.desc.follow, p)) s.desc.pos = p;
            else if (s.desc.bus == Bus::Voices) { s.done = true; continue; }   // the speaker is gone
        }
        place(s, dt, blockAt);
    }
}

void AudioEngine::mix(float* out, uint32_t frames) {
    std::fill(out, out + frames * 2, 0.0f);
    std::lock_guard<std::mutex> g(lock);
    const float ease = 1.0f - std::exp(-1.0f / (deviceRate * 0.02f));   // 20 ms gain glides
    for (Source& s : sources) {
        if (s.done) continue;
        if (s.feed) {
            // music: the feed's frames at our rate, then like the rest
            if (feedBuf.size() < (size_t)frames * 2) feedBuf.resize((size_t)frames * 2);
            s.feed->pull(feedBuf.data(), frames, deviceRate);
            if (s.fresh) { s.curL = s.tgtL; s.curR = s.tgtR; s.curCut = s.tgtCut; s.fresh = false; }
            for (uint32_t f = 0; f < frames; f++) {
                float l = feedBuf[f * 2], r = feedBuf[f * 2 + 1];
                s.curL += (s.tgtL - s.curL) * ease;
                s.curR += (s.tgtR - s.curR) * ease;
                if (s.desc.inWorld) {
                    float x = 0.5f * (l + r);
                    s.curCut += (s.tgtCut - s.curCut) * ease;
                    float c = 1.0f - std::exp(-6.2831853f * s.curCut / deviceRate);
                    s.lp1 += (x - s.lp1) * c;
                    s.lp2 += (s.lp1 - s.lp2) * c;
                    x = s.curCut >= 19000.0f ? x : s.lp2;
                    l = r = x;
                }
                out[f * 2] += l * s.curL;
                out[f * 2 + 1] += r * s.curR;
            }
            continue;
        }
        if (!s.data) continue;
        const std::vector<float>& d = *s.data;
        // (a recording empty or one sample long: nothing to play; a looping one
        // would wrap round by size - 1 = 0 and read past it)
        if (d.size() < 2) { s.done = true; continue; }
        const double step = (double)s.rate / deviceRate * s.desc.pitch;
        if (s.fresh) { s.curL = s.tgtL; s.curR = s.tgtR; s.curCut = s.tgtCut; s.fresh = false; }
        for (uint32_t f = 0; f < frames; f++) {
            size_t i = (size_t)s.cursor;
            if (i + 1 >= d.size()) {
                if (s.loop) { s.cursor = std::fmod(s.cursor, (double)d.size() - 1.0); i = (size_t)s.cursor; }
                else { s.done = true; break; }
            }
            float k = (float)(s.cursor - (double)i);
            float x = d[i] * (1.0f - k) + d[i + 1] * k;
            // the walls / behind: two gentle low-pass poles
            s.curCut += (s.tgtCut - s.curCut) * ease;
            float c = 1.0f - std::exp(-6.2831853f * s.curCut / deviceRate);
            s.lp1 += (x - s.lp1) * c;
            s.lp2 += (s.lp1 - s.lp2) * c;
            float y = s.curCut >= 19000.0f ? x : s.lp2;
            s.curL += (s.tgtL - s.curL) * ease;
            s.curR += (s.tgtR - s.curR) * ease;
            out[f * 2] += y * s.curL;
            out[f * 2 + 1] += y * s.curR;
            s.cursor += step;
        }
    }
    // never clip: a soft knee over the loud part
    for (uint32_t i = 0; i < frames * 2; i++) {
        float v = out[i];
        if (std::fabs(v) > 0.8f) v = std::copysign(0.8f + 0.2f * std::tanh((std::fabs(v) - 0.8f) / 0.2f), v);
        out[i] = v;
    }
}

// ── The banks ────────────────────────────────────────────
const char* SfxBank::kindName(sfx::Kind k) {
    static const char* N[] = { "step", "land", "break", "place", "chop", "hit", "block", "swing", "cast", "door", "blast", "splash", "plunge", "stroke", "wade", "dive", "surface", "fishing", "ui", "cue", "engine", "omen", "mist", "shimmer", "rumble", "eat", "spell_hit", "channel", "zap", "wind", "surf", "cascade", "cicadas", "harbor", "under" };
    return (size_t)k < sizeof(N) / sizeof(N[0]) ? N[(size_t)k] : "?";
}

// One recording to one channel: .ogg, or a plain .wav (16-bit)
static bool decodeFile(const std::string& full, float gain, sfx::Buffer& b) {
    int ch = 0, rate = 0, frames = 0;
    short* pcm = nullptr;
    std::vector<int16_t> wav;
    if (full.size() > 4 && full.compare(full.size() - 4, 4, ".wav") == 0) {
        ma_dr_wav w;
        if (!ma_dr_wav_init_file(&w, full.c_str(), nullptr)) return false;
        ch = (int)w.channels; rate = (int)w.sampleRate;
        wav.resize((size_t)w.totalPCMFrameCount * (size_t)ch);
        frames = (int)ma_dr_wav_read_pcm_frames_s16(&w, w.totalPCMFrameCount, wav.data());
        ma_dr_wav_uninit(&w);
    } else {
        frames = stb_vorbis_decode_filename(full.c_str(), &ch, &rate, &pcm);
        if (frames > 0 && pcm) wav.assign(pcm, pcm + (size_t)frames * ch);
        if (pcm) free(pcm);
    }
    if (frames <= 0 || ch <= 0 || rate <= 0) return false;
    b.rate = rate;
    b.samples.resize((size_t)frames);
    for (int i = 0; i < frames; i++) {
        float v = 0.0f;
        for (int c = 0; c < ch; c++) v += wav[(size_t)i * ch + c];
        b.samples[(size_t)i] = v / (32768.0f * ch) * gain;
    }
    return true;
}

int SfxBank::loadRecorded(const std::string& path, const std::string& dir) {
    recordedRead = true;
    takes.clear();
    const auto began = std::chrono::steady_clock::now();
    toml::table t;
    try { t = toml::parse_file(path); }
    catch (const std::exception&) { return 0; }       // no file: every sound made in code
    for (auto& [kind, kt] : t) {
        auto* materials = kt.as_table();
        if (!materials) continue;
        for (auto& [mat, mt] : *materials) {
            auto* e = mt.as_table();
            if (!e) continue;
            float gain = (float)(*e)["gain"].value_or(1.0);
            const float pitch = std::clamp((float)(*e)["pitch"].value_or(1.0), 0.25f, 4.0f);
            const bool loops = (*e)["loop"].value_or(false);                 // (goes round and round until it's stopped)
            std::vector<sfx::Buffer> got;
            if (auto* files = (*e)["files"].as_array())
                for (auto& f : *files) {
                    // "a.ogg", or a piece of one: { file = "a.ogg", from = 0.5, to = 1.0 } (one stroke out of four)
                    const toml::table* cut = f.as_table();
                    std::string name = cut ? (*cut)["file"].value_or(std::string()) : f.value_or(std::string());
                    if (name.empty()) continue;
                    std::string full = dir + "/" + name;
                    sfx::Buffer b;
                    if (!decodeFile(full, gain, b)) { std::cerr << path << ": can't read " << full << "\n"; continue; }
                    if (cut) {
                        const size_t n = b.samples.size();
                        const size_t from = std::min(n, (size_t)std::max(0.0, (*cut)["from"].value_or(0.0) * b.rate));
                        const size_t to = std::clamp((size_t)std::max(0.0, (*cut)["to"].value_or(1e6) * b.rate), from, n);
                        b.samples = std::vector<float>(b.samples.begin() + from, b.samples.begin() + to);
                        // (its cut ends eased, or they'd click)
                        const size_t m = b.samples.size(), in = std::min(m, (size_t)(b.rate * 0.004f)), out = std::min(m, (size_t)(b.rate * 0.06f));
                        if (from > 0) for (size_t i = 0; i < in; i++) b.samples[i] *= (float)i / in;
                        if (to < n) for (size_t i = 0; i < out; i++) b.samples[m - 1 - i] *= (float)i / out;
                    }
                    if (b.samples.size() < 2) { std::cerr << path << ": nothing in " << full << " there\n"; continue; }
                    b.loop = loops;
                    if (loops) {                             // its end faded into its start, so it goes round without a step
                        const size_t m = b.samples.size(), F = std::min(m / 4, (size_t)(b.rate * 0.12f));
                        for (size_t i = 0; i < F; i++) {
                            const float k = 1.5707963f * (float)i / F;
                            b.samples[i] = b.samples[i] * std::sin(k) + b.samples[m - F + i] * std::cos(k);
                        }
                        b.samples.resize(m - F);
                    }
                    b.rate = (int)std::lround(b.rate * pitch);
                    got.push_back(std::move(b));
                }
            if (!got.empty()) takes[std::string(kind.str()) + "." + std::string(mat.str())] = std::move(got);
        }
    }
    size_t n = 0;
    for (auto& [k, v] : takes) n += v.size();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    std::cout << "Sounds: " << n << " recordings for " << takes.size() << " kinds of sound (" << path << ", " << (int)ms << " ms)\n";
    return (int)takes.size();
}

bool SfxBank::has(sfx::Kind k, const std::string& material) {
    if (!recordedRead) loadRecorded();
    return takes.count(std::string(kindName(k)) + "." + material) > 0;
}

const std::vector<sfx::Buffer>* SfxBank::recorded(sfx::Kind k, const std::string& material) const {
    auto it = takes.find(std::string(kindName(k)) + "." + material);
    if (it == takes.end()) it = takes.find(std::string(kindName(k)) + ".any");
    return it == takes.end() ? nullptr : &it->second;
}

const sfx::Buffer& SfxBank::get(sfx::Kind k, const std::string& material, uint32_t variant, float size) {
    if (!recordedRead) loadRecorded();
    if (log) std::cout << "sound: " << kindName(k) << " " << material << " x" << size << "\n";
    if (const std::vector<sfx::Buffer>* r = recorded(k, material)) {
        // a big blow takes from the second half of the list (the heavy ones), a small from the first
        size_t n = r->size();
        if (n >= 4 && size != 1.0f) {
            size_t half = n / 2, base = size > 1.0f ? n - half : 0;
            return (*r)[base + variant % half];
        }
        return (*r)[variant % n];
    }
    variant %= VARIANTS;
    int sizeKey = (int)std::lround(size * 4.0f);
    auto key = std::make_tuple((int)k, material, variant, sizeKey);
    auto it = made.find(key);
    if (it != made.end()) return it->second;
    return made[key] = sfx::make(k, gMaterials.get(material).tone, variant, size);
}

std::shared_ptr<const voicesynth::Utterance> LineCache::get(const Voice& v, const std::string& text) {
    std::string key = v.text() + "|" + text;
    auto it = made.find(key);
    if (it != made.end()) return it->second;
    if (made.size() > 200) made.clear();       // plenty for barks; typed lines come and go
    auto u = std::make_shared<voicesynth::Utterance>(voicesynth::speak(v, text));
    made[key] = u;
    return u;
}

} // namespace sound
