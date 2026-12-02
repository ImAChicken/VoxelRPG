#pragma once
#include "../audio/AudioEngine.h"
#include "../audio/MusicStream.h"
#include "../audio/Net.h"
#include "../audio/Rss.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

// ══════════════════════════════════════════════════════════
// The MP3 player: what it plays, and where the sound comes out
// ══════════════════════════════════════════════════════════
// Eddie (2026-11-30): "an mp3 player item ... simple ipod like
// controls using only the d pad ... select a list of stations from
// here and adjust volume ... a radio object ... that will output the
// mp3 player sound there instead of playing from the player. Like a
// Bluetooth device."
//
//   stations  internet radio, data/registry/radio_stations.toml
//             (the first is the default: Boot Liquor). Edit it to add
//             your own (http:// MP3 streams)
//   my music  your own files in the music/ folder (.mp3 .flac .wav),
//             played in order, on to the next at the end
//   audiobooks LibriVox books on shelves (data/registry/audiobooks.toml):
//             a book's chapters come from its RSS feed (fetched when
//             you open it), play one after another, and where you
//             stopped is kept per book (saves/audiobook_bookmarks.txt)
//   output    in your ears (Music bus, not placed), or paired with a
//             radio: from the radio, placed in the world like any
//             sound (heard further off, through walls)
//   volume    gSettings.playerVolume (the player's own), under the
//             Music slider in Settings
// The sound only plays while you carry an MP3 player (one in a chest
// or the bank goes quiet). Single player only for now (a radio others
// hear needs the server to carry the stream).
// The menu is ui/Mp3PlayerView.h; the decoding audio/MusicStream.h.
namespace music {

struct Station { std::string name, url, genre; };
struct Shelf { std::string id, name; };
struct Book { std::string shelf, title, author, reader, rss; };
struct Bookmark { int chapter = 0; double seconds = 0.0; };

// LibriVox names its files "..._64kb.mp3": 64 kbit/s is 8000 bytes a
// second, which says where to ask for a resumed chapter to begin
inline int bytesPerSecondFromUrl(const std::string& url) {
    const size_t kb = url.rfind("kb.mp3");
    if (kb == std::string::npos) return 0;
    size_t b = kb;
    while (b > 0 && std::isdigit((unsigned char)url[b - 1])) b--;
    if (b == kb || b == 0 || url[b - 1] != '_') return 0;
    return std::atoi(url.substr(b, kb - b).c_str()) * 125;
}

class Player {
public:
    static constexpr const char* STATIONS = "data/registry/radio_stations.toml";
    static constexpr const char* FOLDER = "music";
    static constexpr const char* BOOKS = "data/registry/audiobooks.toml";
    static constexpr const char* MARKS = "saves/audiobook_bookmarks.txt";

    std::vector<Station> stations;
    std::vector<std::string> tracks;          // full paths, sorted by name
    std::vector<Shelf> shelves;
    std::vector<Book> books;

    enum class Source : uint8_t { None, Station, Track, Book };
    Source source = Source::None;
    int index = -1;                           // which station / track / book

    // The book open on the player (its chapters, once fetched)
    enum class Load : uint8_t { None, Loading, Ready, Failed };
    int openBook = -1;
    Load load = Load::None;
    std::string loadError;
    Feed chapters;
    int chapter = -1;                         // the chapter playing (source Book)
    std::map<std::string, Bookmark> marks;    // by the book's feed

    // the radio it's paired with (0: none, your ears)
    uint32_t radio = 0;
    glm::vec3 radioPos{ 0.0f };
    std::string radioName;
    // A speaker on offer that isn't a radio: the ATV you're riding (its
    // id with ATV_BIT; the game sets it each frame). The Output menu lists
    // it; chosen, it pairs like a radio and the game keeps radioPos on it
    static constexpr uint32_t ATV_BIT = 0x80000000u;
    uint32_t offerId = 0;
    glm::vec3 offerPos{ 0.0f };
    std::string offerName;
    bool pairedToAtv() const { return (radio & ATV_BIT) != 0; }

    bool loadStations(const char* path = STATIONS) {
        std::vector<Station> out;
        try {
            toml::table t = toml::parse_file(path);
            if (auto* arr = t["station"].as_array())
                for (auto& e : *arr) {
                    auto* s = e.as_table(); if (!s) continue;
                    Station st;
                    st.name = (*s)["name"].value_or(std::string());
                    st.url = (*s)["url"].value_or(std::string());
                    st.genre = (*s)["genre"].value_or(std::string());
                    if (!st.url.empty()) { if (st.name.empty()) st.name = st.url; out.push_back(st); }
                }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        stations = out;
        std::cout << "Radio stations: " << stations.size() << " from " << path << "\n";
        return true;
    }
    // The music folder's files (made, with a note, if it isn't there)
    void scanMusic(const char* dir = FOLDER) {
        tracks.clear();
        namespace fs = std::filesystem;
        std::error_code ec;
        if (!fs::exists(dir, ec)) {
            fs::create_directories(dir, ec);
            return;
        }
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            std::string ext = it->path().extension().string();
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext == ".mp3" || ext == ".flac" || ext == ".wav") tracks.push_back(it->path().string());
        }
        std::sort(tracks.begin(), tracks.end());
    }
    static std::string trackName(const std::string& path) {
        std::string n = std::filesystem::path(path).stem().string();
        return n.empty() ? path : n;
    }

    // ── Audiobooks ────────────────────────────────────────
    bool loadBooks(const char* path = BOOKS) {
        std::vector<Shelf> sh;
        std::vector<Book> bk;
        try {
            toml::table t = toml::parse_file(path);
            if (auto* arr = t["shelf"].as_array())
                for (auto& e : *arr) if (auto* x = e.as_table()) {
                    Shelf s{ (*x)["id"].value_or(std::string()), (*x)["name"].value_or(std::string()) };
                    if (!s.id.empty()) { if (s.name.empty()) s.name = s.id; sh.push_back(s); }
                }
            if (auto* arr = t["book"].as_array())
                for (auto& e : *arr) if (auto* x = e.as_table()) {
                    Book b;
                    b.shelf = (*x)["shelf"].value_or(std::string());
                    b.title = (*x)["title"].value_or(std::string());
                    b.author = (*x)["author"].value_or(std::string());
                    b.reader = (*x)["reader"].value_or(std::string());
                    b.rss = (*x)["rss"].value_or(std::string());
                    if (b.rss.empty()) continue;
                    if (b.title.empty()) b.title = b.rss;
                    bool known = false;
                    for (const auto& s : sh) known = known || s.id == b.shelf;
                    if (!known) { sh.push_back({ b.shelf.empty() ? "more" : b.shelf, b.shelf.empty() ? "More" : b.shelf }); b.shelf = sh.back().id; }
                    bk.push_back(b);
                }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        shelves = sh;
        books = bk;
        loadMarks();
        std::cout << "Audiobooks: " << books.size() << " on " << shelves.size() << " shelves from " << path << "\n";
        return true;
    }
    std::vector<int> booksOn(int shelf) const {
        std::vector<int> out;
        if (shelf < 0 || shelf >= (int)shelves.size()) return out;
        for (int i = 0; i < (int)books.size(); i++) if (books[(size_t)i].shelf == shelves[(size_t)shelf].id) out.push_back(i);
        return out;
    }
    // Open a book: its chapters are fetched (on a thread) if they aren't here
    void openBookAt(int i) {
        if (i < 0 || i >= (int)books.size()) return;
        if (openBook == i && (load == Load::Ready || load == Load::Loading)) return;
        if (job) job->cancel.cancel();
        openBook = i;
        chapters = Feed();
        loadError.clear();
        load = Load::Loading;
        auto j = std::make_shared<Job>();
        j->url = books[(size_t)i].rss;
        job = j;
        std::thread([j]() {
            std::string why;
            const bool ok = net::fetch(j->url, j->body, why, 8u << 20, &j->cancel);
            std::lock_guard<std::mutex> g(j->m);
            j->ok = ok; j->why = why; j->done = true;
        }).detach();
    }
    // Play chapter c of the open book from `at` seconds
    void playChapter(int c, double at = 0.0) {
        if (openBook < 0 || load != Load::Ready || c < 0 || c >= (int)chapters.items.size()) return;
        leaveBook();
        nowFeed = chapters;                   // (the book playing keeps its chapters while you browse others)
        source = Source::Book; index = openBook;
        startChapter(c, at);
    }
    // Carry on from the bookmark (or the start)
    void resumeBook() {
        if (openBook < 0 || load != Load::Ready) return;
        const Bookmark* m = mark(openBook);
        playChapter(m ? std::min(m->chapter, (int)chapters.items.size() - 1) : 0, m ? m->seconds : 0.0);
    }
    const Bookmark* mark(int book) const {
        if (book < 0 || book >= (int)books.size()) return nullptr;
        auto it = marks.find(books[(size_t)book].rss);
        return it == marks.end() ? nullptr : &it->second;
    }
    bool playingBook() const { return source == Source::Book && playing(); }
    double position() const { return stream.position(); }
    double chapterLength() const {
        if (source != Source::Book || chapter < 0 || chapter >= (int)nowFeed.items.size()) return 0.0;
        return nowFeed.items[(size_t)chapter].seconds;
    }
    void saveMarks(const char* path = MARKS) {
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        std::ofstream f(path);
        f << "# where you stopped in each audiobook: chapter, seconds, feed\n";
        for (const auto& [rss, m] : marks) f << m.chapter << " " << (long)m.seconds << " " << rss << "\n";
        marksDirty = false;
    }
    void loadMarks(const char* path = MARKS) {
        std::ifstream f(path);
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            std::istringstream ls(line);
            Bookmark m; long sec = 0; std::string rss;
            if (ls >> m.chapter >> sec >> rss) { m.seconds = (double)sec; marks[rss] = m; }
        }
    }

    // ── Playing ───────────────────────────────────────────
    void playStation(int i) {
        if (i < 0 || i >= (int)stations.size()) return;
        leaveBook();
        source = Source::Station; index = i;
        stream.playUrl(stations[(size_t)i].url);
    }
    void playTrack(int i) {
        if (i < 0 || i >= (int)tracks.size()) return;
        leaveBook();
        source = Source::Track; index = i;
        stream.playFile(tracks[(size_t)i]);
    }
    void stopPlaying() { leaveBook(); stream.stop(); }
    bool playing() const { const State s = stream.state(); return s == State::Connecting || s == State::Buffering || s == State::Playing; }
    // Play / stop what's chosen (the default station if nothing is)
    void toggle() {
        if (playing()) { stopPlaying(); return; }
        if (source == Source::Book && index >= 0) {
            const Bookmark* m = mark(index);
            if (!nowFeed.items.empty()) startChapter(m ? std::min(m->chapter, (int)nowFeed.items.size() - 1) : 0, m ? m->seconds : 0.0);
            else { openBookAt(index); resumeWhenLoaded = true; }
        }
        else if (source == Source::Track && index >= 0) playTrack(index);
        else playStation(source == Source::Station && index >= 0 ? index : 0);
    }
    // The next / previous station or track
    void step(int d) {
        if (source == Source::Book) {
            if (!nowFeed.items.empty()) { leaveBook(); startChapter(std::clamp(chapter + d, 0, (int)nowFeed.items.size() - 1), 0.0); }
            return;
        }
        if (source == Source::Track && !tracks.empty()) playTrack(((index + d) % (int)tracks.size() + (int)tracks.size()) % (int)tracks.size());
        else if (!stations.empty()) playStation(((std::max(0, index) + d) % (int)stations.size() + (int)stations.size()) % (int)stations.size());
    }

    // ── The output ────────────────────────────────────────
    void pair(uint32_t radioId, glm::vec3 pos, const std::string& name) { radio = radioId; radioPos = pos; radioName = name; rebind = true; }
    void unpair() { if (radio) { radio = 0; rebind = true; } }

    // ── Every frame ───────────────────────────────────────
    //   carried  you have an MP3 player on you
    //   volume   the player's own (0..1)
    void update(bool carried, float volume) {
        if (!carried) { if (playing()) stopPlaying(); unpair(); }
        // a song from your folder ended: the next one
        if (source == Source::Track && stream.state() == State::Ended && !tracks.empty()) step(1);
        // a book's chapters arrived
        if (job) {
            std::unique_lock<std::mutex> g(job->m);
            if (job->done) {
                const bool ok = job->ok;
                const std::string body = job->body, why = job->why;
                g.unlock();
                job.reset();
                if (ok) {
                    chapters = parseRss(body);
                    load = chapters.items.empty() ? Load::Failed : Load::Ready;
                    loadError = chapters.items.empty() ? "no chapters in the feed" : std::string();
                } else { load = Load::Failed; loadError = why; }
                if (resumeWhenLoaded && load == Load::Ready) resumeBook();
                resumeWhenLoaded = false;
            }
        }
        // a chapter ended: the next, or the book is done
        if (source == Source::Book && stream.state() == State::Ended) {
            if (chapter + 1 < (int)nowFeed.items.size()) startChapter(chapter + 1, 0.0);
            else { if (index >= 0 && index < (int)books.size()) { marks[books[(size_t)index].rss] = { 0, 0.0 }; marksDirty = true; } stream.stop(); }
        }
        // where you are in the book, kept as it plays (and saved now and then)
        const auto now = std::chrono::steady_clock::now();
        if (source == Source::Book && stream.state() == State::Playing && now - lastMark > std::chrono::seconds(5)) {
            lastMark = now;
            if (index >= 0 && index < (int)books.size()) { marks[books[(size_t)index].rss] = { chapter, stream.position() }; marksDirty = true; }
        }
        if (marksDirty && now - lastSave > std::chrono::seconds(30)) { lastSave = now; saveMarks(); }
        auto feed = stream.feed();
        if (!feed) { if (voice) { sound::gAudio.stop(voice); voice = 0; } bound = 0; return; }
        if (stream.session() != bound || rebind || (voice && !sound::gAudio.playing(voice))) {
            if (voice) sound::gAudio.stop(voice);
            sound::PlayDesc d;
            d.bus = sound::Bus::Music;
            d.inWorld = radio != 0;
            d.pos = radioPos;
            d.gain = volume;
            voice = sound::gAudio.playFeed(feed, d);
            bound = stream.session();
            rebind = false;
        }
        if (voice) { sound::gAudio.setGain(voice, volume * (radio ? 2.0f : 1.0f)); if (radio) sound::gAudio.setPos(voice, radioPos); }
    }

    // ── For the screen ────────────────────────────────────
    std::string sourceName() const {
        if (source == Source::Station && index >= 0 && index < (int)stations.size()) return stations[(size_t)index].name;
        if (source == Source::Track && index >= 0 && index < (int)tracks.size()) return trackName(tracks[(size_t)index]);
        if (source == Source::Book && index >= 0 && index < (int)books.size()) return books[(size_t)index].title;
        return "Nothing playing";
    }
    std::string title() const {
        if (source == Source::Book) {
            if (chapter >= 0 && chapter < (int)nowFeed.items.size()) return nowFeed.items[(size_t)chapter].title;
            return {};
        }
        return stream.title();
    }
    std::string status() const {
        const State s = stream.state();
        if (s == State::Error) return stream.error();
        if (s == State::Playing) { auto f = stream.feed(); if (f && f->seconds() < 0.05f) return "buffering"; }
        if (source == Source::Book && s == State::Playing) {
            const double len = chapterLength();
            return clockText(stream.position()) + (len > 0.0 ? " / " + clockText(len) : std::string());
        }
        if (source == Source::Book && resumeWhenLoaded) return "fetching the chapters";
        return stateName(s);
    }
    State state() const { return stream.state(); }
    void shutdown() { leaveBook(); if (marksDirty) saveMarks(); stream.stop(); if (voice) sound::gAudio.stop(voice); voice = 0; }

private:
    Stream stream;
    struct Job {
        std::string url, body, why;
        bool done = false, ok = false;
        std::mutex m;
        net::Cancel cancel;
    };
    std::shared_ptr<Job> job;
    Feed nowFeed;                             // the chapters of the book playing
    bool resumeWhenLoaded = false, marksDirty = false;
    void startChapter(int c, double at) {
        if (index < 0 || index >= (int)books.size() || c < 0 || c >= (int)nowFeed.items.size()) return;
        chapter = c;
        const std::string& url = nowFeed.items[(size_t)c].url;
        stream.playUrl(url, at, bytesPerSecondFromUrl(url));
        marks[books[(size_t)index].rss] = { c, at };
        marksDirty = true;
    }
    std::chrono::steady_clock::time_point lastMark{}, lastSave{};
    // Leaving a book (another chapter, a station, stop): keep the place
    void leaveBook() {
        if (source != Source::Book || index < 0 || index >= (int)books.size()) return;
        const State s = stream.state();
        if (s == State::Playing || s == State::Buffering) {
            marks[books[(size_t)index].rss] = { chapter, stream.position() };
            marksDirty = true;
        }
    }
    uint32_t voice = 0, bound = 0;
    bool rebind = false;
};

inline Player gMusic;

} // namespace music
