#pragma once
#include "../audio/AudioEngine.h"
#include "../audio/MusicStream.h"
#include <toml++/toml.hpp>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iostream>
#include <string>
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

class Player {
public:
    static constexpr const char* STATIONS = "data/registry/radio_stations.toml";
    static constexpr const char* FOLDER = "music";

    std::vector<Station> stations;
    std::vector<std::string> tracks;          // full paths, sorted by name

    enum class Source : uint8_t { None, Station, Track };
    Source source = Source::None;
    int index = -1;                           // which station / track

    // the radio it's paired with (0: none, your ears)
    uint32_t radio = 0;
    glm::vec3 radioPos{ 0.0f };
    std::string radioName;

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

    // ── Playing ───────────────────────────────────────────
    void playStation(int i) {
        if (i < 0 || i >= (int)stations.size()) return;
        source = Source::Station; index = i;
        stream.playUrl(stations[(size_t)i].url);
    }
    void playTrack(int i) {
        if (i < 0 || i >= (int)tracks.size()) return;
        source = Source::Track; index = i;
        stream.playFile(tracks[(size_t)i]);
    }
    void stopPlaying() { stream.stop(); }
    bool playing() const { const State s = stream.state(); return s == State::Connecting || s == State::Buffering || s == State::Playing; }
    // Play / stop what's chosen (the default station if nothing is)
    void toggle() {
        if (playing()) { stopPlaying(); return; }
        if (source == Source::Track && index >= 0) playTrack(index);
        else playStation(source == Source::Station && index >= 0 ? index : 0);
    }
    // The next / previous station or track
    void step(int d) {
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
        return "Nothing playing";
    }
    std::string title() const { return stream.title(); }
    std::string status() const {
        const State s = stream.state();
        if (s == State::Error) return stream.error();
        if (s == State::Playing) { auto f = stream.feed(); if (f && f->seconds() < 0.05f) return "buffering"; }
        return stateName(s);
    }
    State state() const { return stream.state(); }
    void shutdown() { stream.stop(); if (voice) sound::gAudio.stop(voice); voice = 0; }

private:
    Stream stream;
    uint32_t voice = 0, bound = 0;
    bool rebind = false;
};

inline Player gMusic;

} // namespace music
