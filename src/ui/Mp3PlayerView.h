#pragma once
#include "UIRenderer.h"
#include "../game/MusicPlayer.h"
#include "../game/Settings.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Mp3PlayerView — the MP3 player in your hand, like an old iPod
// ══════════════════════════════════════════════════════════
// Use the MP3 player and it comes up at the left of the screen; the
// game goes on around it. Worked with the D-pad only (the arrow keys
// on a keyboard), the way a click wheel works:
//   up / down    move through the list (in Volume: louder / quieter;
//                in Now Playing: the next / previous station, song or
//                chapter)
//   right        choose (in Now Playing: play / stop)
//   left         back; at the top menu: put it away
// Drawn as a D-pad, each arm labelled with what it does on this screen.
// The menus:
//   Now Playing  what's on, the song (from the station), its state
//   Stations     radio_stations.toml's stations
//   Audiobooks   shelves (Fishing, Classics, Quiet Company) -> books ->
//                chapters (fetched from the book's feed); "Resume" at
//                the top carries on where you stopped
//   My Music     your files in the music/ folder
//   Volume       the player's own volume
//   Output       your ears, or the radio it's paired with (E on a
//                radio pairs it; choose "Your ears" to unpair)
// While it's up the D-pad is the player's (InputManager::setDpadTaken).
class Mp3PlayerView {
public:
    enum class Screen : uint8_t { Root, NowPlaying, Stations, Music, Volume, Output, Shelves, Books, Chapters };

    bool open = false;
    Screen screen = Screen::Root;
    int sel = 0;
    int shelf = 0, bookSel = 0;               // where you are in the audiobooks

    void show(music::Player& p) {
        open = true; screen = Screen::Root; sel = 0; held = -1; heldT = 0.0f;
        for (bool& w : was) w = true;                    // (the press that opened it doesn't count)
        p.scanMusic();
    }
    void hide() { open = false; }

    // Each frame while open: the D-pad (or arrows) held now
    void input(music::Player& p, float dt, bool up, bool down, bool left, bool right);

    void draw(UIRenderer& ui, const music::Player& p, float dt);

private:
    // Where the sound can come out: your ears, the radio it's paired
    // with, the ATV you're on (Player::offerId)
    struct Out { uint32_t id; std::string name; };
    static std::vector<Out> outputs(const music::Player& p) {
        std::vector<Out> o = { { 0u, "Your ears" } };
        if (p.offerId && p.radio != p.offerId) o.push_back({ p.offerId, p.offerName });
        if (p.radio) o.push_back({ p.radio, p.radioName + " (paired)" });
        return o;
    }
    bool was[4] = { false, false, false, false };
    int held = -1;
    float heldT = 0.0f, t = 0.0f, flashT = 0.0f;
    int flashDir = -1;

    struct DpadWords { std::string up, down, left, right; };
    DpadWords words() const;
    static constexpr int ROOT_ITEMS = 6;
    static const char* rootItem(int i) {
        static const char* R[ROOT_ITEMS] = { "Now Playing", "Stations", "Audiobooks", "My Music", "Volume", "Output" };
        return R[i];
    }
    // the chapters screen: "Resume ..." first when the book has a bookmark
    static bool hasResume(const music::Player& p) {
        const music::Bookmark* m = p.mark(p.openBook);
        return p.load == music::Player::Load::Ready && m && (m->chapter > 0 || m->seconds > 5.0);
    }
    int count(const music::Player& p) const;
    void back();
    void choose(music::Player& p);

    // ── Drawing ───────────────────────────────────────────
    static void disc(UIRenderer& ui, glm::vec2 c, float r, const float* col);
    static void label(UIRenderer& ui, const std::string& s, glm::vec2 c, const float* col) {
        const float w = (float)ui.textWidth(s, 2);
        ui.drawText(s, c.x - w * 0.5f, c.y - 8.0f, col, 2);
    }
    static std::string fit(UIRenderer& ui, std::string s, float w, int scale = 2) {
        if ((float)ui.textWidth(s, scale) <= w) return s;
        while (!s.empty() && (float)ui.textWidth(s + "..", scale) > w) s.pop_back();
        return s + "..";
    }
    // a line too long to fit scrolls along (like the iPod's song titles)
    std::string marquee(UIRenderer& ui, const std::string& s, float w, int scale = 2) const;

    void drawScreen(UIRenderer& ui, const music::Player& p, float sx, float sy, float sw, float sh);
};
