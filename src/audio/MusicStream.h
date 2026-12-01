#pragma once
#include "PcmFeed.h"
#include "StreamParse.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

// ══════════════════════════════════════════════════════════
// MusicStream — one song or station, decoded on its own thread
// ══════════════════════════════════════════════════════════
// Three ways in:
//   playUrl    an internet radio station or an audiobook's chapter:
//              http:// or https:// (audio/Net.h), redirects followed,
//              a .pls / .m3u followed to its first stream; MP3 only
//              (AAC stations say so). The song's title from the
//              station's ICY metadata. startAt: begin that many seconds
//              in (a byte range asked for at bytesPerSec; a server
//              that won't do ranges is decoded from the start and the
//              first part thrown away)
//   playFile   a file on disk: .mp3, .flac, .wav
//   playBytes  any byte source (the tests: an MP3 in memory)
// The sound goes into feed() (audio/PcmFeed.h); the game plays that
// feed through AudioEngine::playFeed, on you or from a radio.
//
// Each play is a session with its own thread and its own feed; stop()
// or the next play leaves the old one to wind down on its own (never
// waits: a station that won't answer can't hang the game). The network
// is audio/Net.cpp; miniaudio's decoders live in MusicStream.cpp only.
namespace music {

enum class State : uint8_t { Idle, Connecting, Buffering, Playing, Ended, Error };
const char* stateName(State s);

class Stream {
public:
    Stream();
    ~Stream();
    void playUrl(const std::string& url, double startAt = 0.0, int bytesPerSec = 0);
    void playFile(const std::string& path);
    void playBytes(IcyReader::Recv recv, int metaint, const std::string& label);
    void stop();

    State state() const;
    std::string title() const;          // the song now (a station's metadata, or the file's name)
    std::string error() const;          // what went wrong (State::Error)
    std::shared_ptr<sound::PcmFeed> feed() const;   // this session's sound (null when stopped)
    double position() const;            // seconds into it that you're hearing now
    uint32_t session() const { return serial; }      // bumps on every play: a new feed to play

    struct Session;                     // (MusicStream.cpp)
private:
    std::shared_ptr<Session> cur;
    uint32_t serial = 0;
    void begin(int kind, const std::string& what, IcyReader::Recv recv = nullptr, int metaint = 0, double startAt = 0.0, int bytesPerSec = 0);
};

} // namespace music
