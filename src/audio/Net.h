#pragma once
#include "StreamParse.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>

// ══════════════════════════════════════════════════════════
// net — GET a link over http:// or https://, for the MP3 player
// ══════════════════════════════════════════════════════════
// The streams (audio/MusicStream.cpp), the audiobooks' chapter lists
// and later podcasts all come through here:
//   open    send a GET, follow redirects (http <-> https), and hand
//           back the reply's head and a reader for its body
//   fetch   a whole small body as text (an RSS feed, a playlist)
// http:// is plain sockets (so old ICY stations, whose replies start
// "ICY 200 OK", still work). https:// is the system's own TLS on
// Windows (WinHTTP: its certificates, its proxy settings) and OpenSSL
// elsewhere (the build finds it; without it https says so). Certificates
// are always checked.
// Everything blocks: call it from a thread of your own. Cancel lets
// another thread cut a read short (the MP3 player switching station).
// Sockets, WinHTTP and OpenSSL are only in Net.cpp (no windows.h here).
namespace net {

// A reply being read
class Body {
public:
    virtual ~Body() = default;
    virtual int read(char* buf, int n) = 0;   // bytes read; 0 at the end; < 0 on an error
    virtual void abort() = 0;                 // any thread: a read waiting now returns
    music::Response head;
    std::string url;                          // where it was got (after redirects)
};

// What a thread has open, so another can stop it
class Cancel {
public:
    void set(const std::shared_ptr<Body>& b) {
        std::lock_guard<std::mutex> g(m);
        cur = b;
        if (stopped && cur) cur->abort();
    }
    void clear() { std::lock_guard<std::mutex> g(m); cur.reset(); }
    void cancel() {
        std::lock_guard<std::mutex> g(m);
        stopped = true;
        if (cur) cur->abort();
    }
    bool cancelled() const { return stopped; }
private:
    std::mutex m;
    std::shared_ptr<Body> cur;
    std::atomic<bool> stopped{ false };
};

struct Request {
    std::string url;
    std::string headers;                      // extra "Key: value\r\n" lines
    int maxRedirects = 8;
};

// The reply (any status: check head.status), or null and why
std::shared_ptr<Body> open(const Request& r, std::string& why, Cancel* cancel = nullptr);
// A whole body (status 200) as text, at most maxBytes
bool fetch(const std::string& url, std::string& out, std::string& why, size_t maxBytes = 8u << 20, Cancel* cancel = nullptr);

bool httpsAvailable();                        // false: a build without TLS
void setCaFile(const std::string& pemPath);   // trust only these certificates (the tests' own)

} // namespace net
