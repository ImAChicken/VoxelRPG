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
int bytesPerSecondFromUrl(const std::string& url);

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

    bool loadStations(const char* path = STATIONS);
    // The music folder's files (made, with a note, if it isn't there)
    void scanMusic(const char* dir = FOLDER);
    static std::string trackName(const std::string& path) {
        std::string n = std::filesystem::path(path).stem().string();
        return n.empty() ? path : n;
    }

    // ── Audiobooks ────────────────────────────────────────
    bool loadBooks(const char* path = BOOKS);
    std::vector<int> booksOn(int shelf) const {
        std::vector<int> out;
        if (shelf < 0 || shelf >= (int)shelves.size()) return out;
        for (int i = 0; i < (int)books.size(); i++) if (books[(size_t)i].shelf == shelves[(size_t)shelf].id) out.push_back(i);
        return out;
    }
    // Open a book: its chapters are fetched (on a thread) if they aren't here
    void openBookAt(int i);
    // Play chapter c of the open book from `at` seconds
    void playChapter(int c, double at = 0.0);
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
    void saveMarks(const char* path = MARKS);
    void loadMarks(const char* path = MARKS);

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
    void toggle();
    // The next / previous station or track
    void step(int d);

    // ── The output ────────────────────────────────────────
    void pair(uint32_t radioId, glm::vec3 pos, const std::string& name) { radio = radioId; radioPos = pos; radioName = name; rebind = true; }
    void unpair() { if (radio) { radio = 0; rebind = true; } }

    // ── Every frame ───────────────────────────────────────
    //   carried  you have an MP3 player on you
    //   volume   the player's own (0..1)
    void update(bool carried, float volume);

    // ── For the screen ────────────────────────────────────
    std::string sourceName() const {
        if (source == Source::Station && index >= 0 && index < (int)stations.size()) return stations[(size_t)index].name;
        if (source == Source::Track && index >= 0 && index < (int)tracks.size()) return trackName(tracks[(size_t)index]);
        if (source == Source::Book && index >= 0 && index < (int)books.size()) return books[(size_t)index].title;
        return "Nothing playing";
    }
    std::string title() const;
    std::string status() const;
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
    void startChapter(int c, double at);
    std::chrono::steady_clock::time_point lastMark{}, lastSave{};
    // Leaving a book (another chapter, a station, stop): keep the place
    void leaveBook();
    uint32_t voice = 0, bound = 0;
    bool rebind = false;
};

inline Player gMusic;

} // namespace music
