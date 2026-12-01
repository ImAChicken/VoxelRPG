#pragma once
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Rss — a podcast feed's episodes (an audiobook's chapters)
// ══════════════════════════════════════════════════════════
// Just enough of RSS for the MP3 player: the channel's title, then for
// each <item> its title, its <enclosure url=...> (or <media:content
// url=...>) and its <itunes:duration> (hh:mm:ss, mm:ss or seconds).
// CDATA and the usual entities are undone. LibriVox gives every book a
// feed like this (one item per chapter); so does every podcast.
// No network here, so the tests check it all (audio/Net.h fetches).
namespace music {

struct Episode {
    std::string title, url;
    double seconds = 0.0;                     // 0: not said
};
struct Feed {
    std::string title;
    std::vector<Episode> items;
};

namespace rss_detail {
inline void utf8(std::string& out, unsigned long c) {
    if (c < 0x80) out += (char)c;
    else if (c < 0x800) { out += (char)(0xC0 | (c >> 6)); out += (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { out += (char)(0xE0 | (c >> 12)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
    else { out += (char)(0xF0 | (c >> 18)); out += (char)(0x80 | ((c >> 12) & 0x3F)); out += (char)(0x80 | ((c >> 6) & 0x3F)); out += (char)(0x80 | (c & 0x3F)); }
}
inline std::string entities(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '&') { out += s[i]; continue; }
        const size_t semi = s.find(';', i);
        if (semi == std::string::npos || semi - i > 10) { out += s[i]; continue; }
        const std::string e = s.substr(i + 1, semi - i - 1);
        if (e == "amp") out += '&';
        else if (e == "lt") out += '<';
        else if (e == "gt") out += '>';
        else if (e == "quot") out += '"';
        else if (e == "apos") out += '\'';
        else if (!e.empty() && e[0] == '#') utf8(out, std::strtoul(e.c_str() + (e.size() > 1 && (e[1] == 'x' || e[1] == 'X') ? 2 : 1), nullptr,
                                                                e.size() > 1 && (e[1] == 'x' || e[1] == 'X') ? 16 : 10));
        else { out += s.substr(i, semi - i + 1); }
        i = semi;
    }
    return out;
}
// A tag's text: CDATA kept as it is, the rest with entities undone, trimmed
inline std::string text(const std::string& raw) {
    std::string out;
    size_t i = 0;
    while (i < raw.size()) {
        const size_t c = raw.find("<![CDATA[", i);
        if (c == std::string::npos) { out += entities(raw.substr(i)); break; }
        out += entities(raw.substr(i, c - i));
        const size_t e = raw.find("]]>", c + 9);
        if (e == std::string::npos) { out += raw.substr(c + 9); break; }
        out += raw.substr(c + 9, e - c - 9);
        i = e + 3;
    }
    // (comments and stray tags out; whitespace folded)
    std::string clean;
    bool space = false;
    for (char ch : out) {
        if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
        if (ch == ' ') { space = !clean.empty(); continue; }
        if (space) { clean += ' '; space = false; }
        clean += ch;
    }
    return clean;
}
// Where <name ...> starts at or after from (not <namespace...>), or npos
inline size_t openTag(const std::string& x, const std::string& name, size_t from, size_t until = std::string::npos) {
    for (size_t p = x.find("<" + name, from); p != std::string::npos && p < until; p = x.find("<" + name, p + 1)) {
        const char c = p + 1 + name.size() < x.size() ? x[p + 1 + name.size()] : '\0';
        if (c == '>' || c == ' ' || c == '/' || c == '\t' || c == '\n' || c == '\r') return p;
    }
    return std::string::npos;
}
// <name ...>inner</name> within [from, until)
inline bool inner(const std::string& x, const std::string& name, size_t from, size_t until, std::string& out) {
    const size_t p = openTag(x, name, from, until);
    if (p == std::string::npos) return false;
    const size_t gt = x.find('>', p);
    if (gt == std::string::npos || gt >= until) return false;
    if (x[gt - 1] == '/') { out.clear(); return true; }
    const size_t end = x.find("</" + name, gt);
    if (end == std::string::npos || end > until) return false;
    out = text(x.substr(gt + 1, end - gt - 1));
    return true;
}
// An attribute of the first <name ...> within [from, until)
inline std::string attr(const std::string& x, const std::string& name, const std::string& key, size_t from, size_t until) {
    const size_t p = openTag(x, name, from, until);
    if (p == std::string::npos) return {};
    const size_t gt = x.find('>', p);
    const std::string tag = x.substr(p, (gt == std::string::npos ? x.size() : gt) - p);
    for (size_t k = tag.find(key); k != std::string::npos; k = tag.find(key, k + 1)) {
        if (k == 0 || !std::isspace((unsigned char)tag[k - 1])) continue;
        size_t e = k + key.size();
        while (e < tag.size() && std::isspace((unsigned char)tag[e])) e++;
        if (e >= tag.size() || tag[e] != '=') continue;
        e++;
        while (e < tag.size() && std::isspace((unsigned char)tag[e])) e++;
        if (e >= tag.size() || (tag[e] != '"' && tag[e] != '\'')) continue;
        const char q = tag[e];
        const size_t close = tag.find(q, e + 1);
        if (close == std::string::npos) return {};
        return entities(tag.substr(e + 1, close - e - 1));
    }
    return {};
}
} // namespace rss_detail

// "00:28:41", "28:41", "1721" -> seconds
inline double parseDuration(const std::string& s) {
    double total = 0.0, part = 0.0;
    bool any = false;
    for (char c : s) {
        if (c >= '0' && c <= '9') { part = part * 10 + (c - '0'); any = true; }
        else if (c == ':') { total = (total + part) * 60.0; part = 0.0; }
        else if (c == '.') break;
    }
    return any ? total + part : 0.0;
}

inline Feed parseRss(const std::string& xml) {
    using namespace rss_detail;
    Feed f;
    const size_t firstItem = openTag(xml, "item", 0);
    const size_t chan = openTag(xml, "channel", 0);
    inner(xml, "title", chan == std::string::npos ? 0 : chan, firstItem, f.title);
    for (size_t p = firstItem; p != std::string::npos;) {
        const size_t end = xml.find("</item>", p);
        const size_t stop = end == std::string::npos ? xml.size() : end;
        Episode e;
        inner(xml, "title", p, stop, e.title);
        e.url = attr(xml, "enclosure", "url", p, stop);
        if (e.url.empty()) e.url = attr(xml, "media:content", "url", p, stop);
        std::string d;
        if (inner(xml, "itunes:duration", p, stop, d)) e.seconds = parseDuration(d);
        if (!e.url.empty()) {
            if (e.title.empty()) e.title = "Part " + std::to_string(f.items.size() + 1);
            f.items.push_back(e);
        }
        if (end == std::string::npos) break;
        p = openTag(xml, "item", end);
    }
    return f;
}

// "[1:]02:03" for the MP3 player's screen
inline std::string clockText(double seconds) {
    const long t = seconds > 0.0 ? (long)seconds : 0;
    const long h = t / 3600, m = (t / 60) % 60, s = t % 60;
    char buf[32];
    if (h) std::snprintf(buf, sizeof(buf), "%ld:%02ld:%02ld", h, m, s);
    else std::snprintf(buf, sizeof(buf), "%ld:%02ld", m, s);
    return buf;
}

} // namespace music
