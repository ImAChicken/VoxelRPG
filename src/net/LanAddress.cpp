// net/LanAddress.h. The sockets' own headers stay in here. (Claude, 2026-12-23)
#include "LanAddress.h"
#include <cstring>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using Sock = SOCKET;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using Sock = int;
#endif

namespace net {
std::string lanAddress() {
#ifdef _WIN32
    WSADATA d;
    if (WSAStartup(MAKEWORD(2, 2), &d) != 0) return "";
#endif
    std::string found;
    auto text = [](const sockaddr_in& a) {
        char b[64] = {};
        inet_ntop(AF_INET, &a.sin_addr, b, sizeof(b));
        const std::string s = b;
        return s.rfind("127.", 0) == 0 || s == "0.0.0.0" ? std::string() : s;
    };
    // which way out: a UDP socket "connected" to an address far off (that sends nothing) knows its own end
    const Sock s = socket(AF_INET, SOCK_DGRAM, 0);
#ifdef _WIN32
    const bool open = s != INVALID_SOCKET;
#else
    const bool open = s >= 0;
#endif
    if (open) {
        sockaddr_in to{};
        to.sin_family = AF_INET; to.sin_port = htons(9);
        inet_pton(AF_INET, "192.0.2.1", &to.sin_addr);           // (an address kept for documentation: nobody's)
        sockaddr_in me{};
        socklen_t n = sizeof(me);
        if (connect(s, reinterpret_cast<sockaddr*>(&to), sizeof(to)) == 0 && getsockname(s, reinterpret_cast<sockaddr*>(&me), &n) == 0) found = text(me);
#ifdef _WIN32
        closesocket(s);
#else
        close(s);
#endif
    }
    // no way out (a network with no router): by this machine's name
    char host[256] = {};
    if (found.empty() && gethostname(host, sizeof(host) - 1) == 0) {
        addrinfo want{}, *all = nullptr;
        want.ai_family = AF_INET;
        if (getaddrinfo(host, nullptr, &want, &all) == 0) {
            for (addrinfo* a = all; a && found.empty(); a = a->ai_next) found = text(*reinterpret_cast<const sockaddr_in*>(a->ai_addr));
            freeaddrinfo(all);
        }
    }
#ifdef _WIN32
    WSACleanup();
#endif
    return found;
}
}
