// Headless checks for sound (audio/): the voice synth (audio/VoiceSynth.h),
// the material effects (audio/Sfx.h, audio/Materials.h), sound through
// walls (audio/Acoustics.h), voices saved with a look, NPC voices and
// barks (npcs.toml), the engine on a pretend device (no sound card
// needed: VOXELRPG_NULL_AUDIO), and the MP3 player's streams: radio,
// https (a little server of its own on localhost, with a test-only
// certificate: tests/data/test_localhost.*), audiobooks and their
// feeds. Run from the repo root.
#include "TestWorld.h"
#include "audio/AudioEngine.h"
#include "audio/VoiceSynth.h"
#include "audio/Sfx.h"
#include "audio/Acoustics.h"
#include "audio/MusicStream.h"
#include "game/MusicPlayer.h"
#include "audio/Net.h"
#include "audio/Rss.h"
#include <atomic>
#include <fstream>
#include <iterator>
#include <chrono>
#include <cstdlib>
#include <sstream>
#include <thread>

using namespace testworld;

#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef VOXEL_HAVE_OPENSSL
#include <openssl/ssl.h>
#endif
// A little web server on localhost for the MP3 player's network: an
// audiobook's feed and its chapter (byte ranges or not), a redirect, a
// chunked reply; plain or over TLS with the test certificate
struct TestServer {
    int fd = -1, port = 0;
    bool tls = false;
    std::thread th;
    std::atomic<bool> stopping{ false };
    std::string mp3;
#ifdef VOXEL_HAVE_OPENSSL
    SSL_CTX* ctx = nullptr;
#endif
    std::string base() const { return std::string(tls ? "https" : "http") + "://localhost:" + std::to_string(port); }
    std::string rss() const {
        return "<?xml version=\"1.0\"?><rss xmlns:itunes=\"http://www.itunes.com/dtds/podcast-1.0.dtd\" version=\"2.0\"><channel>"
               "<title><![CDATA[The Test Angler]]></title><item><title><![CDATA[Chapter 1]]></title>"
               "<enclosure url=\"" + base() + "/ch1_64kb.mp3\" length=\"0\" type=\"audio/mpeg\" />"
               "<itunes:duration><![CDATA[00:00:02]]></itunes:duration></item>"
               "<item><title>Chapter 2 &amp; more</title><enclosure url=\"" + base() + "/go\" type=\"audio/mpeg\"/></item></channel></rss>";
    }
    bool start(bool useTls) {
        tls = useTls;
#ifdef VOXEL_HAVE_OPENSSL
        if (tls) {
            ctx = SSL_CTX_new(TLS_server_method());
            if (SSL_CTX_use_certificate_file(ctx, "tests/data/test_localhost.pem", SSL_FILETYPE_PEM) != 1 ||
                SSL_CTX_use_PrivateKey_file(ctx, "tests/data/test_localhost.key", SSL_FILETYPE_PEM) != 1) return false;
        }
#else
        if (tls) return false;
#endif
        fd = socket(AF_INET, SOCK_STREAM, 0);
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (bind(fd, (sockaddr*)&a, sizeof(a)) != 0 || listen(fd, 8) != 0) return false;
        socklen_t len = sizeof(a);
        getsockname(fd, (sockaddr*)&a, &len);
        port = ntohs(a.sin_port);
        th = std::thread([this] { while (!stopping) { const int c = accept(fd, nullptr, nullptr); if (c < 0) break; serve(c); ::close(c); } });
        return true;
    }
    void stop() { stopping = true; ::shutdown(fd, SHUT_RDWR); ::close(fd); if (th.joinable()) th.join();
#ifdef VOXEL_HAVE_OPENSSL
        if (ctx) SSL_CTX_free(ctx);
#endif
    }
    void serve(int c) {
#ifdef VOXEL_HAVE_OPENSSL
        SSL* ssl = nullptr;
        if (tls) { ssl = SSL_new(ctx); SSL_set_fd(ssl, c); if (SSL_accept(ssl) != 1) { SSL_free(ssl); return; } }
        auto rd = [&](char* b, int n) { return ssl ? SSL_read(ssl, b, n) : (int)recv(c, b, n, 0); };
        auto wr = [&](const std::string& d) { size_t at = 0; while (at < d.size()) { const int k = ssl ? SSL_write(ssl, d.data() + at, (int)(d.size() - at)) : (int)send(c, d.data() + at, d.size() - at, MSG_NOSIGNAL); if (k <= 0) return; at += (size_t)k; } };
#else
        auto rd = [&](char* b, int n) { return (int)recv(c, b, n, 0); };
        auto wr = [&](const std::string& d) { size_t at = 0; while (at < d.size()) { const int k = (int)send(c, d.data() + at, d.size() - at, MSG_NOSIGNAL); if (k <= 0) return; at += (size_t)k; } };
#endif
        std::string req;
        char b[2048];
        while (req.find("\r\n\r\n") == std::string::npos && req.size() < 16384) { const int k = rd(b, sizeof(b)); if (k <= 0) break; req.append(b, (size_t)k); }
        std::istringstream ls(req);
        std::string verb, path;
        ls >> verb >> path;
        long long from = -1;
        const size_t rg = req.find("Range: bytes=");
        if (rg != std::string::npos) from = std::atoll(req.c_str() + rg + 13);
        if (path == "/book.rss") {
            const std::string body = rss();
            wr("HTTP/1.0 200 OK\r\nContent-Type: application/rss+xml\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
        } else if (path == "/chunked.rss") {
            const std::string body = rss();
            std::string out = "HTTP/1.1 200 OK\r\nContent-Type: application/rss+xml\r\nTransfer-Encoding: chunked\r\n\r\n";
            for (size_t i = 0; i < body.size(); i += 100) {
                const std::string part = body.substr(i, 100);
                char hex[16]; std::snprintf(hex, sizeof(hex), "%zx", part.size());
                out += std::string(hex) + "\r\n" + part + "\r\n";
            }
            wr(out + "0\r\n\r\n");
        } else if (path == "/ch1_64kb.mp3" && from > 0 && from < (long long)mp3.size()) {
            wr("HTTP/1.1 206 Partial Content\r\nContent-Type: audio/mpeg\r\nContent-Range: bytes " + std::to_string(from) + "-" + std::to_string(mp3.size() - 1) + "/" +
               std::to_string(mp3.size()) + "\r\nContent-Length: " + std::to_string(mp3.size() - (size_t)from) + "\r\n\r\n" + mp3.substr((size_t)from));
        } else if (path == "/ch1_64kb.mp3" || path == "/norange.mp3") {
            wr("HTTP/1.0 200 OK\r\nContent-Type: audio/mpeg\r\nContent-Length: " + std::to_string(mp3.size()) + "\r\n\r\n" + mp3);
        } else if (path == "/go") {
            wr("HTTP/1.0 302 Found\r\nLocation: /ch1_64kb.mp3\r\nContent-Length: 0\r\n\r\n");
        } else {
            wr("HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n");
        }
#ifdef VOXEL_HAVE_OPENSSL
        if (ssl) { SSL_shutdown(ssl); SSL_free(ssl); }
#endif
    }
};
#endif

// Drain a stream as the mixer would, until it ends: frames heard, and
// where it said it was when it ended
static size_t drain(music::Stream& s, double* lastPos = nullptr, double* firstPos = nullptr) {
    std::vector<float> o(4800 * 2);
    size_t frames = 0;
    bool first = true;
    for (int i = 0; i < 800 && s.state() != music::State::Ended && s.state() != music::State::Error; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        auto fd = s.feed();
        if (!fd) break;
        const size_t n = std::min<size_t>(fd->buffered(), 4800);
        if (!n) continue;
        if (first && firstPos) { *firstPos = s.position(); first = false; }
        fd->pull(o.data(), n, fd->rate());
        frames += n;
        if (lastPos) *lastPos = s.position();
    }
    return frames;
}

static float peak(const std::vector<float>& s) { float p = 0; for (float v : s) p = std::max(p, std::fabs(v)); return p; }
static bool finite(const std::vector<float>& s) { for (float v : s) if (!std::isfinite(v)) return false; return true; }

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    sound::gMaterials.bind();

    std::printf("the voice\n");
    {
        Voice v;
        auto u = voicesynth::speak(v, "Hello there, traveller. Are you lost?");
        check(u.syllables == 9, "a line becomes its syllables (" + std::to_string(u.syllables) + ")");
        check(u.seconds() > 1.0f && u.seconds() < 4.0f && finite(u.samples) && peak(u.samples) > 0.3f && peak(u.samples) <= 0.86f,
              "  about the length of saying it (" + std::to_string(u.seconds()).substr(0, 4) + " s), loud, never clipping");
        float open = 0, shut = 1;
        for (float m : u.mouth) { open = std::max(open, m); shut = std::min(shut, m); }
        check(u.mouth.size() > 60 && open > 0.6f && shut < 0.05f, "  the mouth opens and shuts with it");
        auto cues=voicesynth::speak(v,"Hello! Really? Stop! Help! Wow! Easy. Plain.");
        bool timed=cues.reactions.size()==7 && !cues.reactionAt(0) && !cues.reactionAt(cues.seconds());
        int expectedPoses[]={1,6,2,3,4,5,0};
        for (size_t k=0;timed && k<cues.reactions.size();++k) {
            auto key=cues.reactions[k];
            timed &= cues.reactionAt(key.start)==expectedPoses[k];
            if (k) timed &= cues.reactionAt(key.start-.001f)==expectedPoses[k-1];
        }
        check(timed,"  face cues follow sentence timings and release");
        check(voicesynth::speak(v,"The hillside is quiet.").reactions.empty(),"  whole words only, neutral by default");
        auto again = voicesynth::speak(v, "Hello there, traveller. Are you lost?");
        check(again.samples == u.samples, "  the same line in the same voice sounds the same");
        Voice fast = v; fast.speed = 1.0f;
        Voice slow = v; slow.speed = 0.0f;
        float tf = voicesynth::speak(fast, "one two three four five").seconds(), ts = voicesynth::speak(slow, "one two three four five").seconds();
        check(ts > tf * 1.6f, "speed: slow takes longer (" + std::to_string(ts).substr(0, 4) + " s vs " + std::to_string(tf).substr(0, 4) + ")");
        // pitch: the buzz's period, found by autocorrelation in the middle of a long vowel
        auto f0 = [](const voicesynth::Utterance& w) {
            size_t mid = w.samples.size() / 3, N = (size_t)w.rate / 10;
            float best = 0; int lag = 0;
            for (int L = w.rate / 450; L < w.rate / 55; L++) {
                float c = 0, e1 = 0, e2 = 0;
                for (size_t i = mid; i < mid + N; i++) { c += w.samples[i] * w.samples[i + L]; e1 += w.samples[i] * w.samples[i]; e2 += w.samples[i + L] * w.samples[i + L]; }
                c /= std::sqrt(e1 * e2) + 1e-9f;
                if (c > best) { best = c; lag = L; }
            }
            return lag ? (float)w.rate / lag : 0.0f;
        };
        Voice hi = v; hi.pitch = 0.95f; Voice lo = v; lo.pitch = 0.05f;
        float fh = f0(voicesynth::speak(hi, "aaaa aaaa")), fl = f0(voicesynth::speak(lo, "aaaa aaaa"));
        check(std::fabs(fh - hi.baseHz()) < hi.baseHz() * 0.15f && std::fabs(fl - lo.baseHz()) < lo.baseHz() * 0.15f,
              "pitch: the buzz is where the slider says (" + std::to_string((int)fh) + " Hz high, " + std::to_string((int)fl) + " Hz low)");
        check(voicesynth::speak(v, "").samples.empty() && voicesynth::speak(v, "...").samples.empty(), "  nothing to say: silence");
        for (int st = 0; st < Voice::STYLE_COUNT; st++) {
            Voice s2 = v; s2.style = st;
            auto w = voicesynth::speak(s2, "Bloop! What was that?");
            check(finite(w.samples) && peak(w.samples) > 0.3f, std::string("  style ") + Voice::styleName(st) + " speaks");
        }
    }

    std::printf("voices are saved with a look\n");
    {
        Appearance a;
        a.voice.pitch = 0.8f; a.voice.style = 2; a.voice.rough = 0.66f;
        std::stringstream ss;
        a.write(ss);
        Appearance b;
        std::string line;
        while (std::getline(ss, line)) { size_t eq = line.find('='); b.read(line.substr(0, eq), line.substr(eq + 1)); }
        check(b.voice == a.voice && b == a, "look_voice: written and read back");
        Appearance old;
        old.read("look_body", "1 17 0 0 0 0 0 0");
        check(old.voice == Voice(), "  an old save (no voice line) gets the default voice");
    }

    std::printf("NPC voices\n");
    {
        const NpcType* bandit = gNpcTypes.find("bandit");
        const NpcType* slime = gNpcTypes.find("slime");
        check(bandit && bandit->hasVoice && bandit->barksFor("spot") && bandit->barksFor("hurt") && bandit->barksFor("die"),
              "npcs.toml: the bandit has a voice and barks");
        check(slime && slime->hasVoice && slime->voice.style == 1 && slime->voice.pitch > 0.6f, "  the slime: high and chirpy");
        if (bandit) {
            Voice a = bandit->voice.varied(1, bandit->voiceVary), b2 = bandit->voice.varied(2, bandit->voiceVary);
            check(a != b2 && std::fabs(a.pitch - bandit->voice.pitch) <= bandit->voiceVary + 1e-3f, "  each bandit a little different");
        }
    }

    std::printf("effects by material\n");
    {
        const char* mats[] = { "stone", "wood", "dirt", "leaves", "fluid", "metal", "snow", "slime" };
        bool all = true;
        for (int k = 0; k < (int)sfx::Kind::COUNT; k++)
            for (const char* m : mats) {
                sfx::Buffer b = sfx::make((sfx::Kind)k, sound::gMaterials.get(m).tone, 1);
                all = all && !b.samples.empty() && finite(b.samples) && peak(b.samples) > 0.05f && peak(b.samples) <= 1.0f;
            }
        check(all, "every effect, every material: made, audible, not clipping");
        auto bright = [](const std::vector<float>& s) {      // zero crossings a sample: higher is brighter
            int zc = 0; float p = 0;
            for (float x : s) { if ((x < 0) != (p < 0)) zc++; p = x; }
            return s.empty() ? 0.0f : (float)zc / s.size();
        };
        float stone = bright(sfx::make(sfx::Kind::Step, sound::gMaterials.get("stone").tone, 0).samples);
        float dirt = bright(sfx::make(sfx::Kind::Step, sound::gMaterials.get("dirt").tone, 0).samples);
        check(stone > dirt * 2.0f, "  a step on stone is brighter than on dirt");
        auto a = sfx::make(sfx::Kind::Step, sound::gMaterials.get("stone").tone, 0).samples;
        auto b = sfx::make(sfx::Kind::Step, sound::gMaterials.get("stone").tone, 1).samples;
        check(a != b, "  takes differ (steps don't repeat exactly)");
        {   // being in water (Eddie, 2026-12-22: "We need swimming sounds")
            auto water = [&](sfx::Kind k, float size = 1.0f) { return sfx::make(k, sound::gMaterials.get("fluid").tone, 0, size); };
            auto loud = [](const std::vector<float>& s, float from, float to, int rate) { double e = 0; int n = 0; for (size_t i = (size_t)(from * rate); i < s.size() && i < (size_t)(to * rate); i++, n++) e += s[i] * s[i]; return n ? (float)std::sqrt(e / n) : 0.0f; };
            const auto big = water(sfx::Kind::Plunge, 1.6f), small = water(sfx::Kind::Plunge, 0.4f), stroke = water(sfx::Kind::Stroke), bed = water(sfx::Kind::Under);
            auto deep = [](const sfx::Buffer& w) { const float k = 1.0f - std::exp(-6.2832f * 220.0f / w.rate); float y = 0; double lo = 0, all = 1e-9; for (float x : w.samples) { y += (x - y) * k; lo += y * y; all += x * x; } return (float)(lo / all); };   // (the share of it under about 220 Hz)
            check(big.samples.size() > small.samples.size() && deep(big) > deep(small) * 1.1f, "  a big splash is longer and deeper than a small one (" + std::to_string((int)(100 * deep(big))) + "% low to " + std::to_string((int)(100 * deep(small))) + "%)");
            check(loud(big.samples, 0.0f, 0.2f, big.rate) > 3.0f * loud(big.samples, 0.9f, 1.2f, big.rate), "  and dies away");
            check(peak(stroke.samples) < 0.6f * peak(big.samples), "  a stroke is quieter than falling in");
            const float seam = std::fabs(bed.samples.front() - bed.samples.back());
            check(bed.loop && bright(bed.samples) < 0.02f && seam < 0.05f, "  under water: a low bed that loops without a click (" + std::to_string(seam) + ")");
            const std::string dir = std::getenv("SOUND_OUT") ? std::getenv("SOUND_OUT") : "";
            if (!dir.empty()) for (auto k : { sfx::Kind::Plunge, sfx::Kind::Stroke, sfx::Kind::Wade, sfx::Kind::Dive, sfx::Kind::Surface, sfx::Kind::Under }) {
                const auto w = water(k); std::ofstream o(dir + "/" + sound::SfxBank::kindName(k) + ".wav", std::ios::binary);
                auto u32 = [&](uint32_t v) { o.write((const char*)&v, 4); }; auto u16 = [&](uint16_t v) { o.write((const char*)&v, 2); };
                const uint32_t bytes = (uint32_t)w.samples.size() * 2;
                o.write("RIFF", 4); u32(36 + bytes); o.write("WAVEfmt ", 8); u32(16); u16(1); u16(1); u32((uint32_t)w.rate); u32((uint32_t)w.rate * 2); u16(2); u16(16); o.write("data", 4); u32(bytes);
                for (float x : w.samples) u16((uint16_t)(int16_t)std::lround(std::clamp(x, -1.0f, 1.0f) * 32767.0f));
            }
        }
        for(auto kind:{sfx::Kind::Surf,sfx::Kind::Cascade,sfx::Kind::Cicadas,sfx::Kind::Harbor}){
            auto bed=sfx::make(kind,sound::gMaterials.get("air").tone,0);
            check(bed.loop && bed.samples.size()>8*22050 && finite(bed.samples) && peak(bed.samples)<=0.51f,
                  "coastal ambience is a bounded loop");
        }
        auto wind = sfx::make(sfx::Kind::Wind, sound::gMaterials.get("air").tone, 0);
        check(wind.loop && wind.samples.size() > 22050 * 3, "the wind: a loop several seconds long");
        uint16_t stoneId = gRegistry.getIDByName("stone"), leaves = gRegistry.getIDByName("leaves"), grass = gRegistry.getIDByName("grass_blades");
        check(sound::MaterialTable::nameFor(stoneId) == "stone" && sound::MaterialTable::nameFor(leaves) == "leaves" &&
              sound::MaterialTable::nameFor(grass) == "plant", "blocks find their sound by material (and leaves, plants)");
    }

    std::printf("through walls\n");
    {
        uint16_t STONE = gRegistry.getIDByName("stone"), PLANKS = gRegistry.getIDByName("planks"), LEAVES = gRegistry.getIDByName("leaves");
        auto wallOf = [&](uint16_t id, int thick) {
            return [=](int x, int y, int z) -> uint16_t { (void)y; (void)z; return x >= 10 && x < 10 + thick ? id : 0; };
        };
        glm::vec3 ear(0.5f, 5.5f, 0.5f), src(30.5f, 5.5f, 0.5f);
        auto open = sound::throughWalls(ear, src, [](int, int, int) -> uint16_t { return 0; });
        auto stone3 = sound::throughWalls(ear, src, wallOf(STONE, 3));
        auto wood3 = sound::throughWalls(ear, src, wallOf(PLANKS, 3));
        auto leaf3 = sound::throughWalls(ear, src, wallOf(LEAVES, 3));
        auto hill = sound::throughWalls(ear, src, wallOf(STONE, 15));
        check(open.gain == 1.0f && open.solid == 0, "open air: nothing lost");
        check(stone3.solid == 3 && stone3.gain < wood3.gain && wood3.gain < leaf3.gain && leaf3.gain > 0.85f,
              "  stone muffles more than wood, leaves barely (" + std::to_string(stone3.gain).substr(0, 4) + " / " +
              std::to_string(wood3.gain).substr(0, 4) + " / " + std::to_string(leaf3.gain).substr(0, 4) + ")");
        check(stone3.cutoffHz < 3000.0f && open.cutoffHz > 15000.0f, "  and takes the highs first (" + std::to_string((int)stone3.cutoffHz) + " Hz left)");
        check(hill.gain < 0.05f, "  a hillside of stone: silence");
    }

    std::printf("the engine (a pretend device)\n");
    {
#ifdef _WIN32
        _putenv_s("VOXELRPG_NULL_AUDIO", "1");
#else
        setenv("VOXELRPG_NULL_AUDIO", "1", 1);
#endif
        sound::AudioEngine eng;
        bool ok = eng.init();
        check(ok, "it starts (no sound card needed)");
        if (ok) {
            eng.setListener(glm::vec3(0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));
            auto noWorld = [](int, int, int) -> uint16_t { return 0; };
            glm::vec3 mouth(0, 0, -20);
            auto where = [&](uint64_t who, glm::vec3& at) { if (who != 7) return false; at = mouth; return true; };
            sound::PlayDesc d; d.follow = 7; d.pos = mouth;
            auto line = std::make_shared<voicesynth::Utterance>(voicesynth::speak(Voice(), "Hello there, how are you today?"));
            eng.speak(line, d);
            sound::gSfx.get(sfx::Kind::Step, "stone", 0);
            sound::PlayDesc s; s.pos = glm::vec3(5, 0, 0);
            eng.play(sound::gSfx.get(sfx::Kind::Step, "stone", 0), s);
            check(eng.active() == 2 && eng.speaking(7), "  a line and a step play");
            float most = 0.0f;
            bool smiled=false;
            for (int i = 0; i < 60; i++) {
                eng.update(1.0f / 60, where, noWorld);
                auto face=eng.faceOf(7);
                most=std::max(most,face.mouth);
                smiled |= face.pose==faceCue::Happy;
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
            check(smiled && !eng.faceOf(8).pose,"  reaction follows only the speaker");
            check(most > 0.4f, "  the speaker's mouth opens as it plays (" + std::to_string(most).substr(0, 4) + ")");
            check(eng.active() == 1, "  the step has finished; the line goes on");
            mouth = glm::vec3(0, 0, -25);       // gone: the speaker's sound stops
            auto gone = [](uint64_t, glm::vec3&) { return false; };
            eng.update(0.016f, gone, noWorld);
            eng.update(0.016f, gone, noWorld);
            check(!eng.faceOf(7).pose,"  losing the speaker releases the expression");
            check(eng.active() == 0 && !eng.speaking(7), "  the speaker gone: its line stops");
            eng.shutdown();
        }
    }

    // ── Recordings (data/audio/sounds.toml) ──
    std::printf("\nrecordings\n");
    {
        sound::SfxBank bank;
        int sets = bank.loadRecorded();
        check(sets >= 10, "sounds.toml names its sets and the files read (" + std::to_string(sets) + ")");
        const auto* hit = bank.recorded(sfx::Kind::Hit, "dirt");
        check(hit && hit->size() == 10, "a blow on a body: 10 recordings");
        bool real = hit && !hit->empty() && (*hit)[0].samples.size() > 1000 && (*hit)[0].rate >= 22050;
        check(real, "decoded to sound (samples, a rate)");
        if (hit && hit->size() == 10) {
            const sfx::Buffer& heavy = bank.get(sfx::Kind::Hit, "dirt", 2, 2.0f);
            const sfx::Buffer& light = bank.get(sfx::Kind::Hit, "dirt", 2, 0.5f);
            check(&heavy == &(*hit)[7] && &light == &(*hit)[2], "a big blow takes a heavy one, a small blow a light one");
        }
        check(bank.recorded(sfx::Kind::Step, "stone") != nullptr, "stone footsteps are recorded");
        {   // spells, where they land
            check(bank.has(sfx::Kind::SpellHit, "heal") && bank.has(sfx::Kind::SpellHit, "rekindle") && !bank.has(sfx::Kind::SpellHit, "nothing") && bank.has(sfx::Kind::Cue, "revived") && bank.has(sfx::Kind::SpellHit, "ice_spike"),
                  "healing spells and ice land with their own recordings");
            const auto& ice = (*bank.recorded(sfx::Kind::SpellHit, "ice_spike"))[0];
            float early = 0.0f; for (size_t i = 0; i < ice.samples.size() && i < (size_t)(ice.rate / 12); i++) early = std::max(early, std::fabs(ice.samples[i]));
            check(ice.rate == (int)std::lround(32000 * 1.3) && early > 0.6f * peak(ice.samples), "  ice pitched up (pitch), and striking at once");
            std::string none; for (const char* sc : { "fire", "frost", "shock", "arcane", "wind", "nature", "bolt", "pillar", "stone_wall" }) if (!bank.has(sfx::Kind::SpellHit, sc)) none += std::string(" ") + sc;
            check(none.empty(), "  every school of magic lands with its own, and bolts and pillars theirs" + none);
            bool prompt = true;
            for (const char* sc : { "fire", "frost", "shock", "wind", "nature", "bolt" }) for (const auto& b2 : *bank.recorded(sfx::Kind::SpellHit, sc)) {
                float most = 0.0f; for (size_t i = 0; i < b2.samples.size() && i < (size_t)(b2.rate / 5); i++) most = std::max(most, std::fabs(b2.samples[i]));
                prompt = prompt && most > 0.6f * peak(b2.samples);
            }
            check(prompt, "  all of them striking within a fifth of a second");
            const auto* beam = bank.recorded(sfx::Kind::Channel, "arc_beam");
            check(beam && (*beam)[0].loop && bank.has(sfx::Kind::Channel, "arc_beam_end") && bank.has(sfx::Kind::Cast, "arc_beam"), "  the Arcane Beam lights, holds (a loop) and dies away");
            const auto& zap = bank.get(sfx::Kind::Zap, "air", 0); const auto soft = sfx::make(sfx::Kind::SpellHit, sound::gMaterials.get("air").tone, 0);
            check(!zap.samples.empty() && !soft.samples.empty() && zap.samples != soft.samples, "  the rest made in code, lightning its own");
        }
        {   // the menus, finds, the ATV, doing things (audio/Moments.h)
            std::string missing;
            for (const char* k : { "click", "move", "slide", "choice", "back", "open", "close", "coins", "cook", "pickup", "find", "chest_open", "chest_close" })
                if (!bank.recorded(sfx::Kind::Ui, k)) missing += std::string(" ui.") + k;
            for (const char* k : { "engine_start", "atv_land", "drink", "pour" }) if (!bank.recorded(sfx::Kind::Cue, k)) missing += std::string(" cue.") + k;
            const auto* motor = bank.recorded(sfx::Kind::Engine, "atv");
            check(missing.empty() && motor && (*motor)[0].loop, "the menus' sounds, the ATV's engine (a loop) and the rest" + missing);
            bool made = true;
            for (auto k : { sfx::Kind::Omen, sfx::Kind::Mist, sfx::Kind::Shimmer }) made = made && (float)bank.get(k, "air", 0).samples.size() / bank.get(k, "air", 0).rate > 2.0f && std::fabs(bank.get(k, "air", 0).samples.back()) < 0.05f;
            check(made && bank.get(sfx::Kind::Rumble, "air", 0).loop, "  and the golden pole's, made in code: long, and dying away");
        }
        {   // water and fishing (sounds.toml: a CC0 pack and a recording under water, chosen by Eddie, 2026-12-22)
            const auto* strokes = bank.recorded(sfx::Kind::Stroke, "fluid");
            check(strokes && strokes->size() == 7, "seven swim strokes, cut out of two recordings");
            bool cut = strokes != nullptr; float longest = 0.0f;
            if (strokes) for (const auto& b : *strokes) { const float s = (float)b.samples.size() / b.rate; longest = std::max(longest, s); cut = cut && s > 0.3f && s < 1.0f && peak(b.samples) > 0.05f && std::fabs(b.samples.back()) < 0.02f; }
            check(cut, "  each one stroke long (the longest " + std::to_string(longest) + " s), ending quiet");
            const auto* bed = bank.recorded(sfx::Kind::Under, "fluid");
            check(bed && bed->size() == 1 && (*bed)[0].loop && (*bed)[0].samples.size() / (*bed)[0].rate > 30 && std::fabs((*bed)[0].samples.front() - (*bed)[0].samples.back()) < 0.05f,
                  "under water: a long recording (.wav) that goes round without a step");
            std::string missing;
            for (const char* k : { "cast", "line", "plop", "nibble", "bite", "hook", "reel", "drag", "out", "breach", "off", "snap", "caught", "rare", "legendary", "escaped" })
                if (!bank.recorded(sfx::Kind::Fishing, k)) missing += std::string(" ") + k;
            const auto* reel = bank.recorded(sfx::Kind::Fishing, "reel");
            check(missing.empty() && reel && (*reel)[0].loop, "fishing has every cue, the reel a loop" + missing);
            for (auto k : { sfx::Kind::Plunge, sfx::Kind::Wade, sfx::Kind::Dive, sfx::Kind::Surface }) if (!bank.recorded(k, "fluid")) missing += std::string(" ") + sound::SfxBank::kindName(k);
            check(missing.empty() && bank.recorded(sfx::Kind::Plunge, "serpent") != bank.recorded(sfx::Kind::Plunge, "fluid"), "  and the water the rest, the serpent its own" + missing);
        }
        check(bank.recorded(sfx::Kind::Swing, "air") == nullptr && !bank.get(sfx::Kind::Swing, "air", 0).samples.empty(),
              "a sound with no recording is still made in code (a swing)");
    }

    std::printf("internet radio: the text side (audio/StreamParse.h)\n");
    {
        const music::Url u = music::parseUrl("http://ice1.somafm.com/bootliquor-128-mp3");
        check(u.ok && u.host == "ice1.somafm.com" && u.port == 80 && u.path == "/bootliquor-128-mp3", "a station's link, split");
        const music::Url p = music::parseUrl("http://127.0.0.1:8765/stream?x=1");
        check(p.ok && p.port == 8765 && p.path == "/stream?x=1", "a port and a query");
        check(!music::parseUrl("bootliquor").ok && music::parseUrl("https://a.b/c").port == 443, "not a link; https's port");
        const music::Response r = music::parseResponse("ICY 200 OK\r\nicy-name: Boot Liquor\r\nContent-Type: audio/mpeg\r\nicy-metaint:16000\r\n\r\n");
        check(r.status == 200 && r.header("icy-name") == "Boot Liquor" && r.header("content-type") == "audio/mpeg" && r.header("icy-metaint") == "16000",
              "an ICY reply: its status and headers");
        check(music::parseResponse("HTTP/1.1 302 Found\r\nLocation: http://ice2.x/y\r\n\r\n").header("location") == "http://ice2.x/y", "a redirect");
        check(music::icyTitle("StreamTitle='Johnny Cash - Ring of Fire';StreamUrl='';") == "Johnny Cash - Ring of Fire", "the song from the metadata");
        check(music::playlistUrl("[playlist]\nnumberofentries=2\nFile1=http://ice4.somafm.com/bootliquor-128-mp3\nTitle1=x\n") == "http://ice4.somafm.com/bootliquor-128-mp3"
              && music::playlistUrl("#EXTM3U\n#EXTINF:-1,x\nhttp://a.b/c\n") == "http://a.b/c", "a .pls's and an .m3u's first stream");
        check(music::isPlaylist("/bootliquor.pls", "") && music::isPlaylist("/x", "audio/x-scpls") && !music::isPlaylist("/bootliquor-128-mp3", "audio/mpeg"),
              "a playlist is told from a stream");
        // metadata taken out of the audio bytes
        std::string wire;
        const std::string audio = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdef";            // 32 bytes, metaint 16
        const std::string meta = "StreamTitle='Song';";
        std::string block(32, '\0'); block.replace(0, meta.size(), meta);
        wire += audio.substr(0, 16); wire += (char)2; wire += block; wire += audio.substr(16, 16); wire += (char)0;
        size_t at = 0;
        std::string title;
        music::IcyReader rd([&](char* b, int n) { const int k = (int)std::min<size_t>((size_t)n, std::min<size_t>(3, wire.size() - at)); std::memcpy(b, wire.data() + at, (size_t)k); at += (size_t)k; return k; },
                            16, [&](const std::string& t) { title = t; });
        char buf[64]; int got = 0;
        for (int r; (r = rd.read(buf + got, 64 - got)) > 0;) got += r;
        check(std::string(buf, (size_t)got) == audio && title == "Song", "the station's metadata taken out of the sound, its title kept");
    }

    std::printf("music: the feed and the decoders (audio/PcmFeed.h, MusicStream.cpp)\n");
    {
        sound::PcmFeed f(1.0f, 22050);
        std::vector<float> in(2000 * 2);
        for (int i = 0; i < 2000; i++) { in[(size_t)i * 2] = (float)i / 2000.0f; in[(size_t)i * 2 + 1] = -(float)i / 2000.0f; }
        check(f.push(in.data(), 2000) == 2000 && f.buffered() == 2000, "pushed");
        std::vector<float> out(3000 * 2);
        f.pull(out.data(), 3000, 44100);                                  // 3000 at twice the rate: 1500 used
        check(std::fabs(out[1000 * 2] - 500.0f / 2000.0f) < 0.002f && std::fabs(out[1001 * 2] - 500.5f / 2000.0f) < 0.002f && out[1000 * 2 + 1] < 0.0f,
              "resampled up: halfway frames between, both channels");
        check(f.buffered() >= 495 && f.buffered() <= 505, "what was played is gone (" + std::to_string(f.buffered()) + " left)");
        f.pull(out.data(), 3000, 44100);
        check(out.back() == 0.0f && f.underrunCount() == 1, "run dry: silence, counted");

        std::ifstream mf("tests/data/tone.mp3", std::ios::binary);
        const std::string mp3((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
        check(mp3.size() > 10000, "the test MP3 (tests/data/tone.mp3: 2 s, 440 / 660 Hz)");
        // as a station would send it: metadata every 4000 bytes
        auto wire2 = std::make_shared<std::string>();
        for (size_t i = 0; i < mp3.size(); i += 4000) {
            *wire2 += mp3.substr(i, 4000);
            if (i + 4000 < mp3.size()) {
                const std::string m = i == 0 ? "StreamTitle='Test Tone';" : "";
                std::string b(m.empty() ? 0 : 32, '\0'); if (!m.empty()) b.replace(0, m.size(), m);
                *wire2 += (char)(b.size() / 16); *wire2 += b;
            }
        }
        auto pos = std::make_shared<size_t>(0);
        music::Stream s;
        s.playBytes([wire2, pos](char* b, int n) { const int k = (int)std::min<size_t>((size_t)n, wire2->size() - *pos); std::memcpy(b, wire2->data() + *pos, (size_t)k); *pos += (size_t)k; return k; },
                    4000, "a test station");
        // drain it as the mixer would, until it ends
        std::vector<float> o(4800 * 2);
        double l2 = 0, r2 = 0; size_t frames = 0;
        for (int i = 0; i < 400 && s.state() != music::State::Ended && s.state() != music::State::Error; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            auto fd = s.feed();
            if (!fd) break;
            const size_t n = std::min<size_t>(fd->buffered(), 4800);
            if (!n) continue;
            fd->pull(o.data(), n, fd->rate());
            for (size_t k = 0; k < n; k++) { l2 += o[k * 2] * o[k * 2]; r2 += o[k * 2 + 1] * o[k * 2 + 1]; }
            frames += n;
        }
        check(s.state() == music::State::Ended, std::string("the stream decodes to its end (") + music::stateName(s.state()) + " " + s.error() + ")");
        check(frames > 80000 && frames < 95000, "about 2 s of sound at 44.1 kHz (" + std::to_string(frames) + " frames)");
        check(l2 / std::max<size_t>(1, frames) > 0.004 && r2 / std::max<size_t>(1, frames) > 0.004, "sound in both ears (the tone is 1/8 full scale)");
        check(s.title() == "Test Tone", "the song's title from the metadata (" + s.title() + ")");
        s.stop();
        check(s.state() == music::State::Idle && !s.feed(), "stopped");

        music::Stream fl;
        fl.playFile("tests/data/tone.mp3");
        size_t ff = 0;
        for (int i = 0; i < 400 && fl.state() != music::State::Ended && fl.state() != music::State::Error; i++) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            if (auto fd = fl.feed()) { const size_t n = std::min<size_t>(fd->buffered(), 4800); if (n) { fd->pull(o.data(), n, fd->rate()); ff += n; } }
        }
        check(fl.state() == music::State::Ended && ff > 80000 && fl.title() == "tone", "a file plays to its end, titled by its name (" + std::to_string(ff) + ")");
        music::Stream bad;
        bad.playUrl("ftp://example.com/x.mp3");
        for (int i = 0; i < 100 && bad.state() != music::State::Error; i++) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        check(bad.state() == music::State::Error && bad.error().find("not a link") != std::string::npos, "a link it can't play says so (" + bad.error() + ")");

        // the MP3 player's stations (game/MusicPlayer.h)
        music::Player mp;
        check(mp.loadStations() && mp.stations.size() >= 3, "radio_stations.toml loads");
        check(!mp.stations.empty() && mp.stations[0].name == "Boot Liquor" && music::parseUrl(mp.stations[0].url).ok &&
              music::parseUrl(mp.stations[0].url).scheme == "http", "the default station: Boot Liquor, an http:// stream");
        bool allOk = true;
        for (const auto& st : mp.stations) allOk = allOk && music::parseUrl(st.url).ok;
        check(allOk, "every station is an http:// or https:// link");

        // through the engine: a feed on you and one in the world
        sound::AudioEngine eng;
        if (eng.init()) {
            auto fd = std::make_shared<sound::PcmFeed>(1.0f, 48000);
            std::vector<float> one(4800 * 2, 0.5f);
            fd->push(one.data(), 4800);
            sound::PlayDesc d; d.inWorld = false; d.bus = sound::Bus::Music;
            const uint32_t id = eng.playFeed(fd, d);
            std::vector<float> mixed(480 * 2);
            eng.mix(mixed.data(), 480);
            check(id && mixed[100] > 0.2f && mixed[101] > 0.2f, "the engine plays a feed (" + std::to_string(mixed[100]) + ")");
            eng.stop(id);
            eng.shutdown();
        }
    }

    std::printf("audiobooks: feeds, the shelves, bookmarks (audio/Rss.h, game/MusicPlayer.h)\n");
    {
        const std::string xml =
            "<?xml version=\"1.0\" ?><rss version=\"2.0\"><channel>\n"
            "  <title><![CDATA[Captains Courageous by Rudyard Kipling (1865 - 1936)]]></title>\n"
            "  <itunes:image href=\"x.jpg\" />\n"
            "  <item>\n    <title><![CDATA[Chapter 1]]></title>\n    <itunes:episode><![CDATA[1]]></itunes:episode>\n"
            "    <enclosure url=\"https://www.archive.org/download/cc/captainscourageous_01_kipling_64kb.mp3\" length=\"0\" type=\"audio/mpeg\" />\n"
            "  <itunes:duration>\n    <![CDATA[00:28:41]]>\n  </itunes:duration>\n </item>\n"
            "  <item><title>Harvey &amp; Dan&#39;s &#x2018;We&#x2019;re Here&#x2019;</title>"
            "<media:content url='https://a.b/c_128kb.mp3' type='audio/mpeg'/><itunes:duration>95</itunes:duration></item>\n"
            "  <item><title>No sound in this one</title></item>\n"
            "</channel></rss>";
        const music::Feed f = music::parseRss(xml);
        check(f.title == "Captains Courageous by Rudyard Kipling (1865 - 1936)" && f.items.size() == 2, "a LibriVox feed: its title, the chapters with sound (" + std::to_string(f.items.size()) + ")");
        if (f.items.size() == 2) {
            check(f.items[0].title == "Chapter 1" && f.items[0].url.find("captainscourageous_01_kipling_64kb.mp3") != std::string::npos &&
                  std::fabs(f.items[0].seconds - (28 * 60 + 41)) < 0.5, "  a chapter: title, sound, length (28:41)");
            check(f.items[1].title == "Harvey & Dan's \xE2\x80\x98We\xE2\x80\x99re Here\xE2\x80\x99" && f.items[1].url == "https://a.b/c_128kb.mp3" && f.items[1].seconds == 95.0,
                  "  entities undone, media:content as the sound, a length in seconds (" + f.items[1].title + ")");
        }
        check(music::parseDuration("1:02:03") == 3723.0 && music::parseDuration("2:30") == 150.0 && music::clockText(3723) == "1:02:03" && music::clockText(75) == "1:15",
              "lengths read and shown");
        check(music::bytesPerSecondFromUrl("x/captainscourageous_01_kipling_64kb.mp3") == 8000 && music::bytesPerSecondFromUrl("c_128kb.mp3") == 16000 &&
              music::bytesPerSecondFromUrl("song.mp3") == 0, "a LibriVox file's bit rate from its name (where to resume)");

        music::Player mp;
        check(mp.loadBooks(), "audiobooks.toml loads");
        check(mp.shelves.size() == 3 && mp.shelves[0].name == "Fishing" && mp.shelves[1].name == "Classics" && mp.shelves[2].name == "Quiet Company",
              "three shelves: Fishing, Classics, Quiet Company");
        auto titlesOn = [&](int sh) { std::string t; for (int i : mp.booksOn(sh)) t += mp.books[(size_t)i].title + "|"; return t; };
        const std::string fishing = titlesOn(0), classics = titlesOn(1), quiet = titlesOn(2);
        check(fishing.find("The Compleat Angler") != std::string::npos && fishing.find("Captains Courageous") != std::string::npos &&
              fishing.find("Moby Dick") != std::string::npos && fishing.find("Walden") != std::string::npos && mp.booksOn(0).size() >= 10,
              "the Fishing shelf (" + std::to_string(mp.booksOn(0).size()) + " books)");
        check(classics.find("Aeneid") != std::string::npos && classics.find("Divine Comedy") != std::string::npos && classics.find("Gilgamesh") != std::string::npos &&
              classics.find("Odyssey") != std::string::npos && classics.find("Critias") != std::string::npos && classics.find("The Prince") != std::string::npos,
              "the Classics: the Aeneid, Dante, Gilgamesh, the Odyssey, Plato's Atlantis, The Prince");
        check(quiet.find("Werther") != std::string::npos && mp.booksOn(2).size() >= 3, "Quiet Company has Werther");
        bool allFeeds = true;
        for (const auto& b : mp.books) allFeeds = allFeeds && b.rss.rfind("https://librivox.org/rss/", 0) == 0 && !b.author.empty();
        check(allFeeds && mp.books.size() >= 20, "every book is a LibriVox feed with its author (" + std::to_string(mp.books.size()) + " books)");

        // bookmarks kept and read back
        mp.marks.clear();
        mp.marks["https://librivox.org/rss/6710"] = { 3, 754.6 };
        mp.saveMarks("saves/_marks_test.txt");
        music::Player mp2;
        mp2.loadMarks("saves/_marks_test.txt");
        std::remove("saves/_marks_test.txt");
        check(mp2.marks.count("https://librivox.org/rss/6710") && mp2.marks["https://librivox.org/rss/6710"].chapter == 3 &&
              (long)mp2.marks["https://librivox.org/rss/6710"].seconds == 754, "where you stopped in a book is kept (chapter 4 at 12:34)");
    }

#ifndef _WIN32
    std::printf("the network: a feed, a chapter resumed, https (audio/Net.h, on localhost)\n");
    {
        std::ifstream mf("tests/data/tone.mp3", std::ios::binary);
        const std::string mp3((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
        TestServer web;
        web.mp3 = mp3;
        check(web.start(false), "a test server on localhost");
        std::string body, why;
        bool ok = net::fetch(web.base() + "/book.rss", body, why);
        check(ok && music::parseRss(body).items.size() == 2, "a feed fetched over http (" + why + ")");
        check(net::fetch(web.base() + "/chunked.rss", body, why) && music::parseRss(body).items.size() == 2 && music::parseRss(body).title == "The Test Angler",
              "a chunked reply put back together");
        ok = net::fetch(web.base() + "/nothing", body, why);
        check(!ok && why.find("404") != std::string::npos, "a missing page says so (" + why + ")");

        // a chapter resumed 1 s in: a byte range asked for (206), through a redirect
        const int bps = (int)(mp3.size() / 2);
        music::Stream ch;
        double last = 0, first = 0;
        ch.playUrl(web.base() + "/go", 1.0, bps);
        size_t got = drain(ch, &last, &first);
        check(ch.state() == music::State::Ended, std::string("a chapter plays to its end, through a redirect (") + music::stateName(ch.state()) + " " + ch.error() + ")");
        check(got > 30000 && got < 60000, "resumed 1 s in: about the last second heard (" + std::to_string(got) + " frames)");
        check(first >= 0.99 && first < 1.3 && last > 1.7 && last < 2.3, "  and it knows where it is (" + std::to_string(first) + " .. " + std::to_string(last) + " s)");
        // a server that ignores ranges: the start decoded and thrown away
        music::Stream nr;
        nr.playUrl(web.base() + "/norange.mp3", 1.0, bps);
        got = drain(nr, &last, &first);
        check(nr.state() == music::State::Ended && got > 38000 && got < 52000 && last > 1.7, "no ranges: the first second skipped all the same (" + std::to_string(got) + ")");
        web.stop();

#ifdef VOXEL_HAVE_OPENSSL
        TestServer sec;
        sec.mp3 = mp3;
        check(sec.start(true), "a test https server (tests/data/test_localhost.pem)");
        ok = net::fetch(sec.base() + "/book.rss", body, why);
        check(!ok && why.find("trusted") != std::string::npos, "a certificate nobody vouches for is refused (" + why + ")");
        net::setCaFile("tests/data/test_localhost.pem");
        ok = net::fetch(sec.base() + "/book.rss", body, why);
        check(ok && music::parseRss(body).items.size() == 2, "trusted, the feed comes over https (" + why + ")");
        music::Stream hs;
        hs.playUrl(sec.base() + "/ch1_64kb.mp3");
        got = drain(hs, &last);
        check(hs.state() == music::State::Ended && got > 80000 && got < 95000, std::string("a chapter over https plays through (") + std::to_string(got) + " " + hs.error() + ")");
        // the player opens a book from its feed (on its thread) and lists the chapters
        music::Player bp;
        bp.books.push_back({ "fishing", "The Test Angler", "Nobody", "", sec.base() + "/book.rss" });
        bp.openBookAt(0);
        for (int i = 0; i < 300 && bp.load == music::Player::Load::Loading; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); bp.update(true, 0.0f); }
        check(bp.load == music::Player::Load::Ready && bp.chapters.items.size() == 2 && bp.chapters.items[1].title == "Chapter 2 & more",
              "the player opens a book: its chapters from the feed (" + bp.loadError + ")");
        net::setCaFile("");
        sec.stop();
#else
        std::printf("  (no OpenSSL in this build: https not checked)\n");
#endif
    }
#endif

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
