// The stream decoders (audio/MusicStream.h). miniaudio's MP3 / file
// decoders are only here (miniaudio itself is compiled in AudioEngine.cpp;
// this file only uses its declarations); the network is audio/Net.cpp.
#include "MusicStream.h"
#include "Net.h"
#include <miniaudio.h>
#include <chrono>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

namespace music {

const char* stateName(State s) {
    switch (s) {
    case State::Idle: return "stopped";
    case State::Connecting: return "connecting";
    case State::Buffering: return "buffering";
    case State::Playing: return "playing";
    case State::Ended: return "ended";
    default: return "error";
    }
}

// ── A session ────────────────────────────────────────────
struct Stream::Session {
    std::atomic<bool> quit{ false };
    std::atomic<State> state{ State::Connecting };
    std::shared_ptr<sound::PcmFeed> feed = std::make_shared<sound::PcmFeed>();
    net::Cancel cancel;                       // what it has open (stop() cuts it off)
    // where in it you are: start + (frames decoded - frames still buffered) / rate
    std::atomic<double> start{ 0.0 };
    std::atomic<long long> decoded{ 0 };
    std::atomic<int> rate{ 0 };
    mutable std::mutex m;
    std::string title, error;
    void setTitle(const std::string& t) { std::lock_guard<std::mutex> g(m); title = t; }
    void fail(const std::string& why) {
        { std::lock_guard<std::mutex> g(m); error = why; }
        state = State::Error;
        std::cerr << "music: " << why << "\n";
    }
};
using SessionPtr = std::shared_ptr<Stream::Session>;

// Push decoded frames, waiting for room (or until told to stop)
static bool feedAll(const SessionPtr& s, const float* stereo, size_t frames) {
    size_t done = 0;
    while (done < frames) {
        if (s->quit) return false;
        const size_t k = s->feed->push(stereo + done * 2, frames - done);
        done += k;
        s->decoded += (long long)k;
        if (done < frames) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        if (s->state == State::Buffering && s->feed->seconds() >= 0.6f) s->state = State::Playing;
    }
    if (s->state == State::Buffering && s->feed->seconds() >= 0.6f) s->state = State::Playing;
    return true;
}

// MP3 from any byte source (a station, a chapter, memory in the tests).
//   skip        seconds to decode and throw away first (a chapter resumed
//               from a server that ignored the byte range)
//   endIsError  a station: the sound stopping is a fault; a chapter ends
static void decodeMp3(const SessionPtr& s, IcyReader& rd, bool endIsError, double skip = 0.0) {
    // (miniaudio's decoder over our reader: MP3 only, no seeking)
    struct Ctx { IcyReader* rd; const SessionPtr* s; };
    Ctx ctx{ &rd, &s };
    auto onRead = [](ma_decoder* d, void* out, size_t n, size_t* got) -> ma_result {
        Ctx* c = static_cast<Ctx*>(d->pUserData);
        *got = 0;
        if ((*c->s)->quit) return MA_AT_END;
        const int r = c->rd->read(static_cast<char*>(out), (int)std::min<size_t>(n, 1 << 20));
        if (r <= 0) return MA_AT_END;
        *got = (size_t)r;
        return MA_SUCCESS;
    };
    auto onSeek = [](ma_decoder*, ma_int64, ma_seek_origin) -> ma_result { return MA_NOT_IMPLEMENTED; };
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, 0);
    cfg.encodingFormat = ma_encoding_format_mp3;
    auto dec = std::make_unique<ma_decoder>();
    if (ma_decoder_init(onRead, onSeek, &ctx, &cfg, dec.get()) != MA_SUCCESS) {
        if (!s->quit) s->fail("couldn't read the stream as MP3");
        return;
    }
    s->feed->reset((int)dec->outputSampleRate);
    s->rate = (int)dec->outputSampleRate;
    s->state = State::Buffering;
    long long toSkip = (long long)(skip * dec->outputSampleRate);
    std::vector<float> buf((size_t)1152 * 4 * 2);
    while (!s->quit) {
        ma_uint64 n = 0;
        if (ma_decoder_read_pcm_frames(dec.get(), buf.data(), 1152 * 4, &n) != MA_SUCCESS && n == 0) break;
        if (n == 0) break;
        size_t from = 0;
        if (toSkip > 0) {
            const long long k = std::min<long long>(toSkip, (long long)n);
            toSkip -= k;
            from = (size_t)k;
            if (from >= n) continue;
        }
        if (!feedAll(s, buf.data() + from * 2, (size_t)n - from)) break;
    }
    ma_decoder_uninit(dec.get());
    if (s->quit) return;
    // (let what's buffered play out)
    while (!s->quit && s->feed->buffered() > 2048) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (endIsError) s->fail("the station stopped sending");
    else s->state = State::Ended;
}

// A station or a chapter: connect (http or https, redirects followed),
// follow a playlist to its stream, then decode
static void runUrl(SessionPtr s, std::string url, double startAt, int bytesPerSec) {
    for (int hop = 0; hop < 6 && !s->quit; hop++) {
        net::Request rq;
        rq.url = url;
        const long long from = startAt > 0.0 && bytesPerSec > 0 ? (long long)(startAt * bytesPerSec) : 0;
        if (from > 0) rq.headers = "Range: bytes=" + std::to_string(from) + "-\r\n";
        else rq.headers = "Icy-MetaData: 1\r\n";
        std::string why;
        auto body = net::open(rq, why, &s->cancel);
        if (!body) { if (!s->quit) s->fail(why); return; }
        const Response& r = body->head;
        const std::string host = parseUrl(body->url).host;
        if (r.status != 200 && r.status != 206) { s->fail(host + " said " + std::to_string(r.status)); return; }
        const std::string type = r.header("content-type");
        if (isPlaylist(parseUrl(body->url).path, type)) {
            std::string text;
            char buf[4096];
            for (int n; text.size() < 65536 && (n = body->read(buf, sizeof(buf))) > 0;) text.append(buf, (size_t)n);
            const std::string next = playlistUrl(text);
            if (next.empty()) { s->fail("the playlist names no stream"); return; }
            url = next;
            continue;
        }
        if (type.find("aac") != std::string::npos || type.find("ogg") != std::string::npos) {
            s->fail("this station sends " + type + ": only MP3 for now");
            return;
        }
        const std::string name = r.header("icy-name");
        if (!name.empty()) s->setTitle(name);
        const int metaint = std::atoi(r.header("icy-metaint").c_str());
        s->start = startAt;
        // a file (it says how long it is) ends; a station that stops has failed
        const bool endIsError = r.header("content-length").empty() && r.header("content-range").empty();
        IcyReader rd([body](char* b, int n) { return body->read(b, n); }, metaint, [s](const std::string& t) { s->setTitle(t); });
        decodeMp3(s, rd, endIsError, r.status == 206 ? 0.0 : startAt);
        return;
    }
    if (!s->quit) s->fail("too many redirects");
}

static void runFile(SessionPtr s, std::string path) {
    ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, 0);
    auto dec = std::make_unique<ma_decoder>();
    if (ma_decoder_init_file(path.c_str(), &cfg, dec.get()) != MA_SUCCESS) { s->fail("can't play " + path); return; }
    s->feed->reset((int)dec->outputSampleRate);
    s->state = State::Buffering;
    std::vector<float> buf(4096 * 2);
    while (!s->quit) {
        ma_uint64 got = 0;
        if (ma_decoder_read_pcm_frames(dec.get(), buf.data(), 4096, &got) != MA_SUCCESS && got == 0) break;
        if (got == 0) break;
        if (!feedAll(s, buf.data(), (size_t)got)) break;
    }
    ma_decoder_uninit(dec.get());
    if (s->quit) return;
    while (!s->quit && s->feed->buffered() > 2048) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    s->state = State::Ended;
}

// ── Stream ────────────────────────────────────────────────
Stream::Stream() = default;
Stream::~Stream() { stop(); }

void Stream::begin(int kind, const std::string& what, IcyReader::Recv recv, int metaint, double startAt, int bytesPerSec) {
    stop();
    auto s = std::make_shared<Session>();
    serial++;
    cur = s;
    if (kind == 1) {
        const size_t slash = what.find_last_of("/\\");
        std::string name = slash == std::string::npos ? what : what.substr(slash + 1);
        const size_t dot = name.rfind('.');
        if (dot != std::string::npos) name = name.substr(0, dot);
        s->setTitle(name);
    } else if (kind == 2) s->setTitle(what);
    std::thread([s, kind, what, recv, metaint, startAt, bytesPerSec]() {
        if (kind == 0) runUrl(s, what, startAt, bytesPerSec);
        else if (kind == 1) runFile(s, what);
        else {
            IcyReader rd(recv, metaint, [s](const std::string& t) { s->setTitle(t); });
            decodeMp3(s, rd, false);
        }
    }).detach();
}
void Stream::playUrl(const std::string& url, double startAt, int bytesPerSec) { begin(0, url, nullptr, 0, startAt, bytesPerSec); }
void Stream::playFile(const std::string& path) { begin(1, path); }
void Stream::playBytes(IcyReader::Recv recv, int metaint, const std::string& label) { begin(2, label, std::move(recv), metaint); }

void Stream::stop() {
    if (!cur) return;
    cur->quit = true;
    cur->cancel.cancel();                  // (a read waiting on a slow server wakes)
    cur.reset();
}

State Stream::state() const { return cur ? cur->state.load() : State::Idle; }
std::string Stream::title() const { if (!cur) return {}; std::lock_guard<std::mutex> g(cur->m); return cur->title; }
std::string Stream::error() const { if (!cur) return {}; std::lock_guard<std::mutex> g(cur->m); return cur->error; }
std::shared_ptr<sound::PcmFeed> Stream::feed() const { return cur ? cur->feed : nullptr; }
double Stream::position() const {
    if (!cur) return 0.0;
    const int r = cur->rate.load();
    if (r <= 0) return cur->start.load();
    const long long heard = std::max<long long>(0, cur->decoded.load() - (long long)cur->feed->buffered());
    return cur->start.load() + (double)heard / r;
}

} // namespace music
