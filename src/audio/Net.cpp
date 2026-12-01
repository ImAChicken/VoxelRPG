// GET over http:// and https:// (audio/Net.h). Sockets, WinHTTP and
// OpenSSL live only in this file.
#include "Net.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
#else
#include <csignal>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
#ifdef VOXEL_HAVE_OPENSSL
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#endif
#include <algorithm>
#include <cstring>
#include <vector>

namespace net {

using music::Url;
using music::parseUrl;
using music::parseResponse;

// ── Sockets (blocking, with timeouts) ────────────────────
#ifdef _WIN32
using sock_t = SOCKET;
static const sock_t NO_SOCK = INVALID_SOCKET;
static void closeSock(sock_t s) { if (s != NO_SOCK) closesocket(s); }
static void shutSock(sock_t s) { if (s != NO_SOCK) shutdown(s, SD_BOTH); }
static bool netUp() {
    static bool ok = [] { WSADATA w; return WSAStartup(MAKEWORD(2, 2), &w) == 0; }();
    return ok;
}
#else
using sock_t = int;
static const sock_t NO_SOCK = -1;
static void closeSock(sock_t s) { if (s != NO_SOCK) ::close(s); }
static void shutSock(sock_t s) { if (s != NO_SOCK) ::shutdown(s, SHUT_RDWR); }
static bool netUp() {
    static bool ok = [] { std::signal(SIGPIPE, SIG_IGN); return true; }();   // (a server hanging up mid-write is an error, not the end of the game)
    return ok;
}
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

// ── TLS (OpenSSL; Windows uses WinHTTP below) ────────────
static std::mutex caMutex;
static std::string caFile;
#ifdef VOXEL_HAVE_OPENSSL
static SSL_CTX* tlsCtx = nullptr;
static SSL_CTX* tlsContext() {
    std::lock_guard<std::mutex> g(caMutex);
    if (tlsCtx) return tlsCtx;
    SSL_CTX* c = SSL_CTX_new(TLS_client_method());
    if (!c) return nullptr;
    SSL_CTX_set_min_proto_version(c, TLS1_2_VERSION);
    SSL_CTX_set_verify(c, SSL_VERIFY_PEER, nullptr);
    if (!caFile.empty()) SSL_CTX_load_verify_locations(c, caFile.c_str(), nullptr);
    else SSL_CTX_set_default_verify_paths(c);
    tlsCtx = c;
    return tlsCtx;
}
#endif
void setCaFile(const std::string& pemPath) {
    std::lock_guard<std::mutex> g(caMutex);
    caFile = pemPath;
#ifdef VOXEL_HAVE_OPENSSL
    if (tlsCtx) { SSL_CTX_free(tlsCtx); tlsCtx = nullptr; }   // (made again, trusting these)
#endif
}
bool httpsAvailable() {
#if defined(_WIN32) || defined(VOXEL_HAVE_OPENSSL)
    return true;
#else
    return false;
#endif
}

// ── A reply over a socket (plain or TLS) ─────────────────
class SockBody : public Body {
public:
    sock_t s = NO_SOCK;
#ifdef VOXEL_HAVE_OPENSSL
    SSL* ssl = nullptr;
#endif
    std::string pending;                      // read past the head
    size_t pendAt = 0;
    std::atomic<bool> dead{ false };
    bool chunked = false, chunkEnd = false;
    long long chunkLeft = -1;                 // -1: a size line next; 0: a chunk's CRLF, then a size line

    ~SockBody() override {
#ifdef VOXEL_HAVE_OPENSSL
        if (ssl) SSL_free(ssl);
#endif
        closeSock(s);
    }
    void abort() override { dead = true; shutSock(s); }

    bool sendAll(const std::string& d) {
        size_t at = 0;
        while (at < d.size()) {
            int r;
#ifdef VOXEL_HAVE_OPENSSL
            if (ssl) r = SSL_write(ssl, d.data() + at, (int)(d.size() - at)); else
#endif
            r = (int)send(s, d.data() + at, (int)(d.size() - at), 0);
            if (r <= 0) return false;
            at += (size_t)r;
        }
        return true;
    }
    int rawRead(char* b, int n) {
        if (pendAt < pending.size()) {
            const int k = (int)std::min<size_t>((size_t)n, pending.size() - pendAt);
            std::memcpy(b, pending.data() + pendAt, (size_t)k);
            pendAt += (size_t)k;
            if (pendAt >= pending.size()) { pending.clear(); pendAt = 0; }
            return k;
        }
        if (dead) return -1;
#ifdef VOXEL_HAVE_OPENSSL
        if (ssl) {
            const int r = SSL_read(ssl, b, n);
            if (r > 0) return r;
            return SSL_get_error(ssl, r) == SSL_ERROR_ZERO_RETURN ? 0 : (dead ? -1 : 0);
        }
#endif
        return (int)recv(s, b, n, 0);
    }
    bool rawLine(std::string& line) {
        line.clear();
        char c;
        while (line.size() < 1024) {
            if (rawRead(&c, 1) <= 0) return false;
            if (c == '\n') { if (!line.empty() && line.back() == '\r') line.pop_back(); return true; }
            line += c;
        }
        return false;
    }
    int read(char* b, int n) override {
        if (!chunked) return rawRead(b, n);
        if (chunkEnd) return 0;
        if (chunkLeft <= 0) {
            std::string line;
            if (chunkLeft == 0 && !rawLine(line)) return -1;              // the CRLF after a chunk
            if (!rawLine(line)) return -1;
            chunkLeft = std::strtoll(line.c_str(), nullptr, 16);
            if (chunkLeft <= 0) { chunkEnd = true; return 0; }
        }
        const int k = rawRead(b, (int)std::min<long long>(n, chunkLeft));
        if (k > 0) chunkLeft -= k;
        return k;
    }
};

static std::string hostField(const Url& u) {
    const bool usual = (u.scheme == "https" && u.port == 443) || (u.scheme == "http" && u.port == 80);
    return usual ? u.host : u.host + ":" + std::to_string(u.port);
}

static std::shared_ptr<Body> sockOpen(const Url& u, const std::string& extra, std::string& why) {
    auto b = std::make_shared<SockBody>();
    b->s = connectTo(u.host, u.port, why);
    if (b->s == NO_SOCK) return nullptr;
    const bool tls = u.scheme == "https";
    if (tls) {
#ifdef VOXEL_HAVE_OPENSSL
        SSL_CTX* ctx = tlsContext();
        if (!ctx) { why = "TLS wouldn't start"; return nullptr; }
        b->ssl = SSL_new(ctx);
        SSL_set_fd(b->ssl, (int)b->s);
        SSL_set_tlsext_host_name(b->ssl, u.host.c_str());
        SSL_set1_host(b->ssl, u.host.c_str());
        if (SSL_connect(b->ssl) != 1) {
            const long v = SSL_get_verify_result(b->ssl);
            why = v != X509_V_OK ? std::string("the certificate of ") + u.host + " isn't trusted (" + X509_verify_cert_error_string(v) + ")"
                                 : "a secure connection to " + u.host + " failed";
            return nullptr;
        }
#else
        why = "https isn't in this build";
        return nullptr;
#endif
    }
    // (http: HTTP/1.0, which every ICY station takes; https: 1.1, chunked replies understood)
    const std::string req = "GET " + u.path + (tls ? " HTTP/1.1\r\n" : " HTTP/1.0\r\n") + "Host: " + hostField(u) +
                            "\r\nUser-Agent: VoxelRPG/1.0\r\nAccept: */*\r\n" + extra + "Connection: close\r\n\r\n";
    if (!b->sendAll(req)) { why = "couldn't ask " + u.host; return nullptr; }
    // the head (what came after it is the body's start)
    std::string got;
    char buf[4096];
    size_t end = std::string::npos, skip = 0;
    while (got.size() < 65536) {
        const int r = b->rawRead(buf, sizeof(buf));
        if (r <= 0) break;
        got.append(buf, (size_t)r);
        if ((end = got.find("\r\n\r\n")) != std::string::npos) { skip = 4; break; }
        if ((end = got.find("\n\n")) != std::string::npos) { skip = 2; break; }
    }
    if (end == std::string::npos) { why = got.empty() ? "no answer from " + u.host : "a garbled answer from " + u.host; return nullptr; }
    b->head = parseResponse(got.substr(0, end + skip));
    b->pending = got.substr(end + skip);
    std::string te = b->head.header("transfer-encoding");
    for (char& c : te) c = (char)std::tolower((unsigned char)c);
    b->chunked = te.find("chunked") != std::string::npos;
    if (b->head.status == 0) { why = "no answer from " + u.host; return nullptr; }
    return b;
}

// ── https on Windows: WinHTTP ────────────────────────────
#ifdef _WIN32
static std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
static std::string narrow(const wchar_t* w, size_t len) {
    if (!len) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, (int)len, nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, (int)len, &s[0], n, nullptr, nullptr);
    return s;
}
class WinBody : public Body {
public:
    HINTERNET ses = nullptr, con = nullptr, req = nullptr;
    std::mutex m;
    bool closed = false;
    ~WinBody() override { close(); }
    void close() {
        std::lock_guard<std::mutex> g(m);
        if (closed) return;
        closed = true;
        if (req) WinHttpCloseHandle(req);
        if (con) WinHttpCloseHandle(con);
        if (ses) WinHttpCloseHandle(ses);
    }
    void abort() override { close(); }        // (a read waiting on the request fails at once)
    int read(char* b, int n) override {
        HINTERNET r;
        { std::lock_guard<std::mutex> g(m); if (closed) return -1; r = req; }
        DWORD got = 0;
        if (!WinHttpReadData(r, b, (DWORD)n, &got)) return -1;
        return (int)got;
    }
};
static std::shared_ptr<Body> winOpen(const Url& u, const std::string& extra, std::string& why) {
    auto b = std::make_shared<WinBody>();
#ifdef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
    b->ses = WinHttpOpen(L"VoxelRPG/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
#endif
    if (!b->ses) b->ses = WinHttpOpen(L"VoxelRPG/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!b->ses) { why = "secure connections aren't available"; return nullptr; }
    WinHttpSetTimeouts(b->ses, 15000, 15000, 15000, 15000);
    b->con = WinHttpConnect(b->ses, wide(u.host).c_str(), (INTERNET_PORT)u.port, 0);
    if (!b->con) { why = "can't find " + u.host; return nullptr; }
    b->req = WinHttpOpenRequest(b->con, L"GET", wide(u.path).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!b->req) { why = "couldn't ask " + u.host; return nullptr; }
    const std::wstring hdr = wide(extra);
    if (!WinHttpSendRequest(b->req, hdr.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr.c_str(), hdr.empty() ? 0 : (DWORD)-1L,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(b->req, nullptr)) {
        const DWORD e = GetLastError();
        why = e == ERROR_WINHTTP_SECURE_FAILURE ? "the certificate of " + u.host + " isn't trusted"
            : e == ERROR_WINHTTP_NAME_NOT_RESOLVED ? "can't find " + u.host
            : e == ERROR_WINHTTP_TIMEOUT ? "no answer from " + u.host
            : "can't connect to " + u.host + " (" + std::to_string((unsigned long)e) + ")";
        return nullptr;
    }
    DWORD len = 0;
    WinHttpQueryHeaders(b->req, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, WINHTTP_NO_OUTPUT_BUFFER, &len, WINHTTP_NO_HEADER_INDEX);
    std::vector<wchar_t> raw(len / sizeof(wchar_t) + 1, L'\0');
    if (!WinHttpQueryHeaders(b->req, WINHTTP_QUERY_RAW_HEADERS_CRLF, WINHTTP_HEADER_NAME_BY_INDEX, raw.data(), &len, WINHTTP_NO_HEADER_INDEX)) {
        why = "a garbled answer from " + u.host;
        return nullptr;
    }
    b->head = parseResponse(narrow(raw.data(), len / sizeof(wchar_t)));
    if (b->head.status == 0) { why = "no answer from " + u.host; return nullptr; }
    return b;
}
#endif

// ── open / fetch ─────────────────────────────────────────
static std::string resolve(const Url& from, const std::string& loc) {
    if (loc.find("://") != std::string::npos) return loc;
    if (loc.rfind("//", 0) == 0) return from.scheme + ":" + loc;
    const std::string root = from.scheme + "://" + hostField(from);
    if (!loc.empty() && loc[0] == '/') return root + loc;
    std::string dir = from.path.substr(0, from.path.find('?'));
    dir = dir.substr(0, dir.rfind('/') + 1);
    return root + dir + loc;
}

std::shared_ptr<Body> open(const Request& r, std::string& why, Cancel* cancel) {
    why.clear();
    std::string url = r.url;
    for (int hop = 0; hop <= r.maxRedirects; hop++) {
        if (cancel && cancel->cancelled()) { why = "stopped"; return nullptr; }
        const Url u = parseUrl(url);
        if (!u.ok) { why = "not a link: " + url; return nullptr; }
        std::shared_ptr<Body> b;
#ifdef _WIN32
        b = u.scheme == "https" ? winOpen(u, r.headers, why) : sockOpen(u, r.headers, why);
#else
        if (u.scheme == "https" && !httpsAvailable()) { why = "https isn't in this build (no OpenSSL)"; return nullptr; }
        b = sockOpen(u, r.headers, why);
#endif
        if (!b) return nullptr;
        b->url = url;
        if (cancel) cancel->set(b);
        const int st = b->head.status;
        const std::string loc = b->head.header("location");
        if (st >= 300 && st < 400 && !loc.empty()) {
            b->abort();
            if (cancel) cancel->clear();
            url = resolve(u, loc);
            continue;
        }
        return b;
    }
    why = "too many redirects";
    return nullptr;
}

bool fetch(const std::string& url, std::string& out, std::string& why, size_t maxBytes, Cancel* cancel) {
    out.clear();
    Request rq;
    rq.url = url;
    auto b = open(rq, why, cancel);
    if (!b) return false;
    if (b->head.status != 200) { why = parseUrl(url).host + " said " + std::to_string(b->head.status); return false; }
    char buf[16384];
    for (int n; out.size() < maxBytes && (n = b->read(buf, sizeof(buf))) > 0;) out.append(buf, (size_t)n);
    if (cancel) cancel->clear();
    if (cancel && cancel->cancelled()) { why = "stopped"; return false; }
    return true;
}

} // namespace net
