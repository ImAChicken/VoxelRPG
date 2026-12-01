// The stream decoders (audio/MusicStream.h). Sockets and miniaudio's
// MP3 / file decoders are only here; miniaudio itself is compiled in
// AudioEngine.cpp (this file only uses its declarations).
#include "MusicStream.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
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

// ── Sockets (blocking, with timeouts) ────────────────────
#ifdef _WIN32
using sock_t = SOCKET;
static const sock_t NO_SOCK = INVALID_SOCKET;
static void closeSock(sock_t s) { if (s != NO_SOCK) closesocket(s); }
static bool netUp() {
    static bool ok = [] { WSADATA w; return WSAStartup(MAKEWORD(2, 2), &w) == 0; }();
    return ok;
}
#else
using sock_t = int;
static const sock_t NO_SOCK = -1;
static void closeSock(sock_t s) { if (s != NO_SOCK) ::close(s); }
static bool netUp() { return true; }
#endif

static sock_t connectTo(const std::string& host, int port, std::string& why) {
    if (!netUp()) { why = "no network"; return NO_SOCK; }
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    const std::string ps = std::to_string(port);
    if (getaddrinfo(host.c_str(), ps.c_str(), &hints, &res) != 0 || !res) { why = "can't find " + host; return NO_SOCK; }
    sock_t s = NO_SOCK;
    for (addrinfo* a = res; a; a = a->ai_next) {
        s = (sock_t)socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == NO_SOCK) continue;
#ifdef _WIN32
        DWORD ms = 15000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, sizeof(ms));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&ms, sizeof(ms));
#else
        timeval tv{ 15, 0 };
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
        if (connect(s, a->ai_addr, (int)a->ai_addrlen) == 0) break;
        closeSock(s);
        s = NO_SOCK;
    }
    freeaddrinfo(res);
    if (s == NO_SOCK) why = "can't connect to " + host;
    return s;
}
static int recvSome(sock_t s, char* buf, int n) { return (int)recv(s, buf, n, 0); }
static bool sendAll(sock_t s, const std::string& d) {
    size_t at = 0;
    while (at < d.size()) {
        const int r = (int)send(s, d.data() + at, (int)(d.size() - at), 0);
        if (r <= 0) return false;
        at += (size_t)r;
    }
    return true;
}

// ── A session ────────────────────────────────────────────
struct Stream::Session {
    std::atomic<bool> quit{ false };
    std::atomic<State> state{ State::Connecting };
    std::shared_ptr<sound::PcmFeed> feed = std::make_shared<sound::PcmFeed>();
    std::atomic<long long> sock{ -1 };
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
        done += s->feed->push(stereo + done * 2, frames - done);
        if (done < frames) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        if (s->state == State::Buffering && s->feed->seconds() >= 0.6f) s->state = State::Playing;
    }
    if (s->state == State::Buffering && s->feed->seconds() >= 0.6f) s->state = State::Playing;
    return true;
}

// MP3 from any byte source (a station, or memory in the tests)
static void decodeMp3(const SessionPtr& s, IcyReader& rd, bool endIsError) {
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
    s->state = State::Buffering;
    std::vector<float> buf((size_t)1152 * 4 * 2);
    while (!s->quit) {
        ma_uint64 n = 0;
        if (ma_decoder_read_pcm_frames(dec.get(), buf.data(), 1152 * 4, &n) != MA_SUCCESS && n == 0) break;
        if (n == 0) break;
        if (!feedAll(s, buf.data(), (size_t)n)) break;
    }
    ma_decoder_uninit(dec.get());
    if (s->quit) return;
    // (let what's buffered play out)
    while (!s->quit && s->feed->buffered() > 2048) std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (endIsError) s->fail("the station stopped sending");
    else s->state = State::Ended;
}

// A station: connect, follow redirects and playlists, then decode
static void runUrl(SessionPtr s, std::string url) {
    for (int hop = 0; hop < 6 && !s->quit; hop++) {
        const Url u = parseUrl(url);
        if (!u.ok) { s->fail("not a link: " + url); return; }
        if (u.scheme == "https") { s->fail("https streams aren't supported yet: use the station's http:// link"); return; }
        std::string why;
        const sock_t sk = connectTo(u.host, u.port, why);
        if (sk == NO_SOCK) { s->fail(why); return; }
        s->sock = (long long)sk;
        if (s->quit) { closeSock(sk); return; }
        const std::string req = "GET " + u.path + " HTTP/1.0\r\nHost: " + u.host + (u.port != 80 ? ":" + std::to_string(u.port) : std::string()) +
                                "\r\nUser-Agent: VoxelRPG/1.0\r\nIcy-MetaData: 1\r\nAccept: */*\r\nConnection: close\r\n\r\n";
        if (!sendAll(sk, req)) { closeSock(sk); s->fail("couldn't ask " + u.host + " for the stream"); return; }
        // the reply's head
        std::string head;
        char c;
        while (head.size() < 16384) {
            if (recvSome(sk, &c, 1) <= 0) break;
            head += c;
            if (head.size() >= 4 && head.compare(head.size() - 4, 4, "\r\n\r\n") == 0) break;
            if (head.size() >= 2 && head.compare(head.size() - 2, 2, "\n\n") == 0) break;
        }
        const Response r = parseResponse(head);
        if (r.status >= 300 && r.status < 400 && !r.header("location").empty()) {
            closeSock(sk);
            std::string loc = r.header("location");
            if (loc.rfind("/", 0) == 0) loc = u.scheme + "://" + u.host + ":" + std::to_string(u.port) + loc;
            url = loc;
            continue;
        }
        if (r.status != 200) { closeSock(sk); s->fail(r.status ? "the station said " + std::to_string(r.status) : "no answer from " + u.host); return; }
        const std::string type = r.header("content-type");
        if (isPlaylist(u.path, type)) {
            std::string body;
            char buf[4096];
            for (int n; body.size() < 65536 && (n = recvSome(sk, buf, sizeof(buf))) > 0;) body.append(buf, (size_t)n);
            closeSock(sk);
            const std::string next = playlistUrl(body);
            if (next.empty()) { s->fail("the playlist names no stream"); return; }
            url = next;
            continue;
        }
        if (type.find("aac") != std::string::npos || type.find("ogg") != std::string::npos) {
            closeSock(sk);
            s->fail("this station sends " + type + ": only MP3 stations for now");
            return;
        }
        const std::string name = r.header("icy-name");
        if (!name.empty()) s->setTitle(name);
        const int metaint = std::atoi(r.header("icy-metaint").c_str());
        IcyReader rd([sk](char* b, int n) { return recvSome(sk, b, n); }, metaint, [s](const std::string& t) { s->setTitle(t); });
        decodeMp3(s, rd, true);
        closeSock(sk);
        s->sock = -1;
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

void Stream::begin(int kind, const std::string& what, IcyReader::Recv recv, int metaint) {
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
    std::thread([s, kind, what, recv, metaint]() {
        if (kind == 0) runUrl(s, what);
        else if (kind == 1) runFile(s, what);
        else {
            IcyReader rd(recv, metaint, [s](const std::string& t) { s->setTitle(t); });
            decodeMp3(s, rd, false);
        }
    }).detach();
}
void Stream::playUrl(const std::string& url) { begin(0, url); }
void Stream::playFile(const std::string& path) { begin(1, path); }
void Stream::playBytes(IcyReader::Recv recv, int metaint, const std::string& label) { begin(2, label, std::move(recv), metaint); }

void Stream::stop() {
    if (!cur) return;
    cur->quit = true;
    // a socket waiting on a slow station: shut it so its thread wakes
    const long long sk = cur->sock.exchange(-1);
    if (sk >= 0) {
#ifdef _WIN32
        shutdown((sock_t)sk, SD_BOTH);
#else
        shutdown((sock_t)sk, SHUT_RDWR);
#endif
    }
    cur.reset();
}

State Stream::state() const { return cur ? cur->state.load() : State::Idle; }
std::string Stream::title() const { if (!cur) return {}; std::lock_guard<std::mutex> g(cur->m); return cur->title; }
std::string Stream::error() const { if (!cur) return {}; std::lock_guard<std::mutex> g(cur->m); return cur->error; }
std::shared_ptr<sound::PcmFeed> Stream::feed() const { return cur ? cur->feed : nullptr; }

} // namespace music
