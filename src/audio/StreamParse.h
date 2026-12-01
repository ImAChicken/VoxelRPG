#pragma once
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// The text side of internet radio (audio/MusicStream.cpp uses these)
// ══════════════════════════════════════════════════════════
// No sockets here, so the tests can check it all:
//   Url          http://host:port/path, split
//   Response     an HTTP / ICY reply's status line and headers
//   icyTitle     "StreamTitle='Artist - Song';" -> "Artist - Song"
//   playlistUrl  the first stream in a .pls or .m3u
//   IcyReader    the audio bytes of a stream with the station's
//                metadata (every icy-metaint bytes: a length byte,
//                then length x 16 bytes of text) taken out
namespace music {

struct Url {
    std::string scheme, host, path = "/";
    int port = 80;
    bool ok = false;
};
inline Url parseUrl(std::string s) {
    Url u;
    while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back();
    while (!s.empty() && std::isspace((unsigned char)s.front())) s.erase(s.begin());
    const size_t sep = s.find("://");
    if (sep == std::string::npos) return u;
    u.scheme = s.substr(0, sep);
    for (char& c : u.scheme) c = (char)std::tolower((unsigned char)c);
    std::string rest = s.substr(sep + 3);
    const size_t slash = rest.find('/');
    std::string hostPort = slash == std::string::npos ? rest : rest.substr(0, slash);
    u.path = slash == std::string::npos ? "/" : rest.substr(slash);
    u.port = u.scheme == "https" ? 443 : 80;
    const size_t colon = hostPort.rfind(':');
    if (colon != std::string::npos && hostPort.find(']') == std::string::npos) {
        u.port = std::atoi(hostPort.c_str() + colon + 1);
        hostPort = hostPort.substr(0, colon);
    }
    u.host = hostPort;
    u.ok = !u.host.empty() && u.port > 0 && (u.scheme == "http" || u.scheme == "https");
    return u;
}

// A reply's head: "HTTP/1.0 200 OK" or "ICY 200 OK", then "Key: value" lines
struct Response {
    int status = 0;
    std::vector<std::pair<std::string, std::string>> headers;   // keys lower-cased
    std::string header(const std::string& key) const {
        for (const auto& [k, v] : headers) if (k == key) return v;
        return {};
    }
};
inline Response parseResponse(const std::string& head) {
    Response r;
    size_t at = 0;
    bool first = true;
    while (at < head.size()) {
        size_t end = head.find('\n', at);
        if (end == std::string::npos) end = head.size();
        std::string line = head.substr(at, end - at);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        at = end + 1;
        if (first) {
            first = false;
            const size_t sp = line.find(' ');
            if (sp != std::string::npos) r.status = std::atoi(line.c_str() + sp + 1);
            continue;
        }
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string k = line.substr(0, colon), v = line.substr(colon + 1);
        for (char& c : k) c = (char)std::tolower((unsigned char)c);
        while (!v.empty() && std::isspace((unsigned char)v.front())) v.erase(v.begin());
        while (!v.empty() && std::isspace((unsigned char)v.back())) v.pop_back();
        r.headers.push_back({ k, v });
    }
    return r;
}

// The song in a block of ICY metadata ("" if it doesn't say)
inline std::string icyTitle(const std::string& meta) {
    const std::string key = "StreamTitle='";
    const size_t a = meta.find(key);
    if (a == std::string::npos) return {};
    const size_t from = a + key.size();
    size_t b = meta.find("';", from);
    if (b == std::string::npos) b = meta.rfind('\'');
    if (b == std::string::npos || b < from) return {};
    std::string t = meta.substr(from, b - from);
    t.erase(std::remove_if(t.begin(), t.end(), [](char c) { return c == '\0'; }), t.end());
    return t;
}

// Is this a playlist (.pls / .m3u) rather than the stream itself?
inline bool isPlaylist(const std::string& path, const std::string& contentType) {
    std::string p = path.substr(0, path.find('?'));
    for (char& c : p) c = (char)std::tolower((unsigned char)c);
    auto ends = [&](const char* e) { const size_t n = std::char_traits<char>::length(e); return p.size() >= n && p.compare(p.size() - n, n, e) == 0; };
    std::string ct = contentType;
    for (char& c : ct) c = (char)std::tolower((unsigned char)c);
    return ends(".pls") || ends(".m3u") || ends(".m3u8") || ct.find("scpls") != std::string::npos ||
           ct.find("mpegurl") != std::string::npos;
}
// The first stream a playlist names ("File1=http://…" in a .pls, a
// line starting http in an .m3u)
inline std::string playlistUrl(const std::string& body) {
    size_t at = 0;
    while (at < body.size()) {
        size_t end = body.find('\n', at);
        if (end == std::string::npos) end = body.size();
        std::string line = body.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && std::isspace((unsigned char)line.back())) line.pop_back();
        while (!line.empty() && std::isspace((unsigned char)line.front())) line.erase(line.begin());
        const size_t eq = line.find('=');
        if (line.rfind("File", 0) == 0 && eq != std::string::npos) line = line.substr(eq + 1);
        if (line.rfind("http://", 0) == 0 || line.rfind("https://", 0) == 0) return line;
    }
    return {};
}

// The stream's audio bytes with the metadata taken out. 'recv' reads
// up to n raw bytes (0 or less: the stream ended or failed); metaint 0:
// the station sends none. onTitle: each new song's title
class IcyReader {
public:
    using Recv = std::function<int(char* buf, int n)>;
    IcyReader(Recv recv, int metaint, std::function<void(const std::string&)> onTitle = nullptr)
        : rx(std::move(recv)), metaint(metaint), toMeta(metaint), onTitle(std::move(onTitle)) {}

    // Up to n audio bytes into out; how many (0: the end)
    int read(char* out, int n) {
        int got = 0;
        while (got < n) {
            if (metaint > 0 && toMeta == 0) {
                if (!readMeta()) return got;
                toMeta = metaint;
                continue;
            }
            int want = n - got;
            if (metaint > 0) want = std::min(want, toMeta);
            const int r = rx(out + got, want);
            if (r <= 0) return got;
            got += r;
            if (metaint > 0) toMeta -= r;
        }
        return got;
    }
    const std::string& title() const { return last; }

private:
    Recv rx;
    int metaint, toMeta;
    std::function<void(const std::string&)> onTitle;
    std::string last;

    bool exact(char* buf, int n) {
        int got = 0;
        while (got < n) { const int r = rx(buf + got, n - got); if (r <= 0) return false; got += r; }
        return true;
    }
    bool readMeta() {
        unsigned char len = 0;
        if (!exact(reinterpret_cast<char*>(&len), 1)) return false;
        if (len == 0) return true;
        std::string meta((size_t)len * 16, '\0');
        if (!exact(&meta[0], (int)meta.size())) return false;
        const std::string t = icyTitle(meta);
        if (!t.empty() && t != last) { last = t; if (onTitle) onTitle(t); }
        return true;
    }
};

} // namespace music
