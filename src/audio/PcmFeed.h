#pragma once
#include <algorithm>
#include <cstddef>
#include <mutex>
#include <vector>

// ══════════════════════════════════════════════════════════
// PcmFeed — stereo sound arriving as it's decoded (music, radio)
// ══════════════════════════════════════════════════════════
// A decoder thread pushes stereo frames at their own rate; the mixer
// (AudioEngine::mix, its own thread) pulls them at the device's rate,
// resampled on the way (linear). A ring a few seconds long: push
// takes what fits (the decoder waits for room), pull gives silence
// when it runs dry (an underrun: counted, so the player can say
// "buffering"). Both sides lock briefly.
namespace sound {

class PcmFeed {
public:
    explicit PcmFeed(float seconds = 4.0f, int rate = 44100) { reset(rate, seconds); }

    // Empty it, at a (new) source rate
    void reset(int rate, float seconds = 4.0f) {
        std::lock_guard<std::mutex> g(m);
        srcRate = rate > 0 ? rate : 44100;
        cap = (size_t)std::max(1.0f, seconds * (float)srcRate);
        ring.assign(cap * 2, 0.0f);
        head = count = 0;
        pos = 0.0;
        underruns = 0;
    }
    int rate() const { std::lock_guard<std::mutex> g(m); return srcRate; }
    // Frames waiting, and room for more
    size_t buffered() const { std::lock_guard<std::mutex> g(m); return count; }
    size_t room() const { std::lock_guard<std::mutex> g(m); return cap - count; }
    float seconds() const { std::lock_guard<std::mutex> g(m); return (float)count / (float)srcRate; }
    size_t underrunCount() const { std::lock_guard<std::mutex> g(m); return underruns; }

    // From the decoder: interleaved stereo frames. Returns how many fit
    size_t push(const float* stereo, size_t frames) {
        std::lock_guard<std::mutex> g(m);
        const size_t n = std::min(frames, cap - count);
        for (size_t i = 0; i < n; i++) {
            const size_t at = (head + count + i) % cap;
            ring[at * 2] = stereo[i * 2];
            ring[at * 2 + 1] = stereo[i * 2 + 1];
        }
        count += n;
        return n;
    }

    // To the mixer: 'frames' stereo frames at 'outRate' into out (it's
    // overwritten). Silence where there's nothing yet
    void pull(float* out, size_t frames, int outRate) {
        std::lock_guard<std::mutex> g(m);
        const double step = (double)srcRate / (double)(outRate > 0 ? outRate : 48000);
        size_t f = 0;
        for (; f < frames; f++) {
            const size_t i = (size_t)pos;
            if (i + 1 >= count) break;                       // dry
            const float k = (float)(pos - (double)i);
            const size_t a = (head + i) % cap, b = (head + i + 1) % cap;
            out[f * 2]     = ring[a * 2] * (1.0f - k) + ring[b * 2] * k;
            out[f * 2 + 1] = ring[a * 2 + 1] * (1.0f - k) + ring[b * 2 + 1] * k;
            pos += step;
        }
        if (f < frames) {
            if (count > 0 || f > 0) underruns++;
            std::fill(out + f * 2, out + frames * 2, 0.0f);
        }
        // drop what's been played past
        const size_t used = std::min((size_t)pos, count);
        head = (head + used) % cap;
        count -= used;
        pos -= (double)used;
    }

private:
    mutable std::mutex m;
    std::vector<float> ring;
    size_t cap = 0, head = 0, count = 0;
    double pos = 0.0;
    int srcRate = 44100;
    size_t underruns = 0;
};

} // namespace sound
