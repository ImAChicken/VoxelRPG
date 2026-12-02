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
    void input(music::Player& p, float dt, bool up, bool down, bool left, bool right) {
        const bool now[4] = { up, down, left, right };
        int press = -1;
        for (int d = 0; d < 4; d++) if (now[d] && !was[d]) { press = d; held = d; heldT = 0.0f; }
        // up / down repeat while held (long lists, the volume)
        if (press < 0 && held >= 0 && held <= 1 && now[held]) {
            heldT += dt;
            if (heldT > 0.45f) { heldT -= 0.11f; press = held; }
        }
        if (held >= 0 && !now[held]) held = -1;
        for (int d = 0; d < 4; d++) was[d] = now[d];
        if (press < 0) return;
        flashDir = press; flashT = 0.15f;
        const int n = count(p);
        switch (press) {
        case 0:
            if (screen == Screen::Volume) gSettings.playerVolume = std::min(1.0f, gSettings.playerVolume + 0.05f);
            else if (screen == Screen::NowPlaying) p.step(-1);
            else if (n > 0) sel = (sel - 1 + n) % n;
            break;
        case 1:
            if (screen == Screen::Volume) gSettings.playerVolume = std::max(0.0f, gSettings.playerVolume - 0.05f);
            else if (screen == Screen::NowPlaying) p.step(1);
            else if (n > 0) sel = (sel + 1) % n;
            break;
        case 2: back(); break;
        case 3: choose(p); break;
        }
    }

    void draw(UIRenderer& ui, const music::Player& p, float dt) {
        if (!open) return;
        t += dt;
        flashT = std::max(0.0f, flashT - dt);
        const float W = 340.0f, H = 500.0f;
        // (clear of the health bars at the bottom left)
        const float x = 30.0f, y = std::max(16.0f, (float)ui.getHeight() * 0.5f - H * 0.5f - 90.0f);
        ui.begin();
        // the body
        static const float BODY[4] = { 232, 234, 238, 250 }, EDGE[4] = { 170, 174, 182, 255 }, SHADOW[4] = { 0, 0, 0, 70 };
        ui.drawRect(x + 5, y + 6, W, H, SHADOW);
        ui.drawRect(x, y, W, H, BODY);
        ui.drawBorder(x, y, W, H, EDGE, 2.0f);
        // the screen
        const float sx = x + 22, sy = y + 22, sw = W - 44, sh = 210;
        static const float SCREEN[4] = { 212, 224, 236, 255 }, BEZEL[4] = { 40, 42, 48, 255 };
        ui.drawRect(sx - 4, sy - 4, sw + 8, sh + 8, BEZEL);
        ui.drawRect(sx, sy, sw, sh, SCREEN);
        drawScreen(ui, p, sx, sy, sw, sh);
        // the D-pad (Eddie: "a glyph similar to a controller dpad. More
        // obvious"): a cross, an arrow on each arm, the one pressed lit,
        // and beside each what it does on this screen
        const glm::vec2 c(x + W * 0.5f, y + H - 122.0f);
        static const float PAD[4] = { 58, 60, 68, 255 }, PADEDGE[4] = { 30, 32, 38, 255 }, ARROW[4] = { 222, 226, 234, 255 },
                           LIT[4] = { 96, 150, 235, 255 }, HUB[4] = { 46, 48, 56, 255 }, WORD[4] = { 70, 74, 86, 255 };
        const float arm = 30.0f, reach = 74.0f;                   // half an arm's width; centre to an arm's end
        ui.drawRect(c.x - arm - 2, c.y - reach - 2, arm * 2 + 4, reach * 2 + 4, PADEDGE);
        ui.drawRect(c.x - reach - 2, c.y - arm - 2, reach * 2 + 4, arm * 2 + 4, PADEDGE);
        ui.drawRect(c.x - arm, c.y - reach, arm * 2, reach * 2, PAD);
        ui.drawRect(c.x - reach, c.y - arm, reach * 2, arm * 2, PAD);
        const glm::vec2 dirs[4] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };   // up, down, left, right
        for (int d = 0; d < 4; d++) {
            const glm::vec2 v = dirs[d], side(-v.y, v.x);
            if (flashT > 0.0f && flashDir == d) {
                const glm::vec2 lo = c + v * (arm + 2.0f) - glm::abs(side) * (arm - 3.0f);
                const glm::vec2 hi = c + v * (reach - 3.0f) + glm::abs(side) * (arm - 3.0f);
                ui.drawRect(std::min(lo.x, hi.x), std::min(lo.y, hi.y), std::fabs(hi.x - lo.x), std::fabs(hi.y - lo.y), LIT);
            }
            const glm::vec2 tip = c + v * (reach - 14.0f), base = c + v * (reach - 34.0f);
            ui.drawTriangle(tip, base + side * 13.0f, base - side * 13.0f, ARROW);
        }
        disc(ui, c, 18.0f, HUB);
        // what each way does here
        const DpadWords w = words();
        auto word = [&](const std::string& s, float wx, float wy, bool centre) {
            const float tw = (float)ui.textWidth(s, 2);
            ui.drawText(s, centre ? wx - tw * 0.5f : wx, wy, WORD, 2);
        };
        word(w.up, c.x, c.y - reach - 24, true);
        word(w.down, c.x, c.y + reach + 8, true);
        word(w.left, c.x - reach - 8 - (float)ui.textWidth(w.left, 2), c.y - 8, false);
        word(w.right, c.x + reach + 8, c.y - 8, false);
        ui.end();
    }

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
    DpadWords words() const {
        switch (screen) {
        case Screen::Root:       return { "up", "down", "close", "open" };
        case Screen::Shelves:
        case Screen::Books:      return { "up", "down", "back", "open" };
        case Screen::NowPlaying: return { "prev", "next", "back", "play" };
        case Screen::Volume:     return { "louder", "quieter", "back", "" };
        case Screen::Output:     return { "up", "down", "back", "pick" };
        default:                 return { "up", "down", "back", "play" };
        }
    }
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
    int count(const music::Player& p) const {
        switch (screen) {
        case Screen::Root: return ROOT_ITEMS;
        case Screen::Shelves: return (int)p.shelves.size();
        case Screen::Books: return (int)p.booksOn(shelf).size();
        case Screen::Chapters: return p.load == music::Player::Load::Ready ? (int)p.chapters.items.size() + (hasResume(p) ? 1 : 0) : 0;
        case Screen::Stations: return (int)p.stations.size();
        case Screen::Music: return (int)p.tracks.size();
        case Screen::Output: return (int)outputs(p).size();
        default: return 0;
        }
    }
    void back() {
        if (screen == Screen::Root) { open = false; return; }
        if (screen == Screen::Chapters) { screen = Screen::Books; sel = bookSel; return; }
        if (screen == Screen::Books) { screen = Screen::Shelves; sel = shelf; return; }
        const Screen from = screen;
        screen = Screen::Root;
        sel = from == Screen::NowPlaying ? 0 : from == Screen::Stations ? 1 : from == Screen::Shelves ? 2 : from == Screen::Music ? 3 : from == Screen::Volume ? 4 : 5;
    }
    void choose(music::Player& p) {
        switch (screen) {
        case Screen::Root: {
            const Screen to[ROOT_ITEMS] = { Screen::NowPlaying, Screen::Stations, Screen::Shelves, Screen::Music, Screen::Volume, Screen::Output };
            screen = to[std::clamp(sel, 0, ROOT_ITEMS - 1)];
            sel = 0;
            if (screen == Screen::Shelves) sel = std::clamp(shelf, 0, std::max(0, (int)p.shelves.size() - 1));
            if (screen == Screen::Stations && p.source == music::Player::Source::Station) sel = std::max(0, p.index);
            if (screen == Screen::Music) { p.scanMusic(); if (p.source == music::Player::Source::Track) sel = std::max(0, p.index); }
            if (screen == Screen::Output) { const auto o = outputs(p); sel = 0; for (int i = 0; i < (int)o.size(); i++) if (o[(size_t)i].id == p.radio) sel = i; }
            break;
        }
        case Screen::Stations: if (!p.stations.empty()) { p.playStation(sel); screen = Screen::NowPlaying; } break;
        case Screen::Shelves:
            if (!p.shelves.empty()) {
                shelf = sel; screen = Screen::Books; sel = 0;
                const std::vector<int> on = p.booksOn(shelf);
                for (int i = 0; i < (int)on.size(); i++) if (on[(size_t)i] == p.openBook) sel = i;
            }
            break;
        case Screen::Books: {
            const std::vector<int> on = p.booksOn(shelf);
            if (on.empty()) break;
            bookSel = sel;
            p.openBookAt(on[(size_t)std::clamp(sel, 0, (int)on.size() - 1)]);
            screen = Screen::Chapters;
            sel = 0;
            break;
        }
        case Screen::Chapters:
            if (p.load == music::Player::Load::Ready) {
                if (hasResume(p) && sel == 0) p.resumeBook();
                else p.playChapter(sel - (hasResume(p) ? 1 : 0));
                screen = Screen::NowPlaying;
            }
            break;
        case Screen::Music: if (!p.tracks.empty()) { p.playTrack(sel); screen = Screen::NowPlaying; } break;
        case Screen::NowPlaying: p.toggle(); break;
        case Screen::Output: {
            const auto o = outputs(p);
            if (sel >= 0 && sel < (int)o.size()) {
                if (o[(size_t)sel].id == 0) p.unpair();
                else if (o[(size_t)sel].id == p.offerId && p.radio != p.offerId) {
                    p.pair(p.offerId, p.offerPos, p.offerName);
                    if (!p.playing()) p.toggle();
                }
            }
            break;
        }
        default: break;
        }
    }

    // ── Drawing ───────────────────────────────────────────
    static void disc(UIRenderer& ui, glm::vec2 c, float r, const float* col) {
        const int N = 40;
        for (int i = 0; i < N; i++) {
            const float a0 = 6.2831853f * i / N, a1 = 6.2831853f * (i + 1) / N;
            ui.drawTriangle(c, c + glm::vec2(std::cos(a0), std::sin(a0)) * r, c + glm::vec2(std::cos(a1), std::sin(a1)) * r, col);
        }
    }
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
    std::string marquee(UIRenderer& ui, const std::string& s, float w, int scale = 2) const {
        if ((float)ui.textWidth(s, scale) <= w) return s;
        const std::string loop = s + "     ";
        const size_t n = loop.size();
        const size_t at = (size_t)(t * 4.0f) % n;
        std::string out;
        for (size_t i = 0; i < n && (float)ui.textWidth(out + loop[(at + i) % n], scale) <= w; i++) out += loop[(at + i) % n];
        return out;
    }

    void drawScreen(UIRenderer& ui, const music::Player& p, float sx, float sy, float sw, float sh) {
        static const float INK[4] = { 30, 34, 44, 255 }, DIM[4] = { 90, 98, 112, 255 }, BAR[4] = { 186, 200, 216, 255 },
                           SEL[4] = { 64, 120, 210, 255 }, SELINK[4] = { 255, 255, 255, 255 };
        // the title bar: the screen's name, a play mark, a little battery
        const char* titles[] = { "MP3 Player", "Now Playing", "Stations", "My Music", "Volume", "Output", "Audiobooks", "", "" };
        ui.drawRect(sx, sy, sw, 24, BAR);
        std::string tt = titles[(int)screen];
        if (screen == Screen::Books && shelf >= 0 && shelf < (int)p.shelves.size()) tt = p.shelves[(size_t)shelf].name;
        if (screen == Screen::Chapters && p.openBook >= 0) tt = fit(ui, p.books[(size_t)p.openBook].title, sw - 70);
        ui.drawText(tt, sx + sw * 0.5f - (float)ui.textWidth(tt, 2) * 0.5f, sy + 4, INK, 2);
        if (p.playing()) ui.drawText(">", sx + 6, sy + 4, INK, 2);
        ui.drawRect(sx + sw - 26, sy + 7, 18, 10, INK);
        ui.drawRect(sx + sw - 8, sy + 10, 3, 4, INK);
        const float top = sy + 30, rowH = 24.0f;
        const int rows = (int)((sh - 34 - 16) / rowH);        // (room under the list for a footer line)
        auto list = [&](const std::vector<std::string>& items, const std::vector<std::string>& sub, int mark) {
            if (items.empty()) return;
            const int first = std::clamp(sel - rows / 2, 0, std::max(0, (int)items.size() - rows));
            for (int i = first; i < std::min((int)items.size(), first + rows); i++) {
                const float ry = top + (i - first) * rowH;
                const bool on = i == sel;
                if (on) ui.drawRect(sx, ry, sw, rowH, SEL);
                std::string s = (i == mark ? "* " : "") + items[(size_t)i];
                if (!sub.empty() && on && !sub[(size_t)i].empty()) s += " - " + sub[(size_t)i];
                ui.drawText(on ? marquee(ui, s, sw - 30) : fit(ui, s, sw - 30), sx + 6, ry + 4, on ? SELINK : INK, 2);
                if (screen == Screen::Root || screen == Screen::Stations || screen == Screen::Music || screen == Screen::Shelves || screen == Screen::Books)
                    ui.drawText(">", sx + sw - 16, ry + 4, on ? SELINK : DIM, 2);
            }
        };
        switch (screen) {
        case Screen::Root: {
            std::vector<std::string> it;
            for (int i = 0; i < ROOT_ITEMS; i++) it.push_back(rootItem(i));
            list(it, {}, -1);
            // a strip at the bottom: what's on
            const std::string on = p.playing() ? p.sourceName() : std::string("Stopped");
            ui.drawText(fit(ui, on, sw - 12, 1), sx + 6, sy + sh - 14, DIM, 1);
            break;
        }
        case Screen::Stations: {
            std::vector<std::string> it, sub;
            for (const auto& s : p.stations) { it.push_back(s.name); sub.push_back(s.genre); }
            if (it.empty()) ui.drawText("No stations (radio_stations.toml)", sx + 6, top + 4, DIM, 1);
            list(it, sub, p.source == music::Player::Source::Station ? p.index : -1);
            break;
        }
        case Screen::Shelves: {
            std::vector<std::string> it, sub;
            for (int i = 0; i < (int)p.shelves.size(); i++) { it.push_back(p.shelves[(size_t)i].name); sub.push_back(std::to_string(p.booksOn(i).size()) + " books"); }
            if (it.empty()) ui.drawText("No audiobooks (audiobooks.toml)", sx + 6, top + 4, DIM, 1);
            list(it, sub, -1);
            ui.drawText("Free LibriVox recordings, streamed", sx + 6, sy + sh - 14, DIM, 1);
            break;
        }
        case Screen::Books: {
            std::vector<std::string> it, sub;
            int mark = -1;
            const std::vector<int> on = p.booksOn(shelf);
            for (int i = 0; i < (int)on.size(); i++) {
                const music::Book& b = p.books[(size_t)on[(size_t)i]];
                it.push_back(b.title);
                sub.push_back(b.author);
                if (p.source == music::Player::Source::Book && p.index == on[(size_t)i]) mark = i;
            }
            list(it, sub, mark);
            if (sel >= 0 && sel < (int)on.size()) {
                const music::Book& b = p.books[(size_t)on[(size_t)sel]];
                const std::string who = b.author + (b.reader.empty() ? std::string() : ", read by " + b.reader);
                ui.drawText(fit(ui, who, sw - 12, 1), sx + 6, sy + sh - 14, DIM, 1);
            }
            break;
        }
        case Screen::Chapters: {
            if (p.load == music::Player::Load::Loading) {
                ui.drawText("Fetching chapters" + std::string((size_t)((int)(t * 3.0f) % 4), '.'), sx + 6, top + 6, INK, 2);
                ui.drawText("from librivox.org", sx + 6, top + 36, DIM, 1);
            } else if (p.load == music::Player::Load::Failed) {
                ui.drawText("Couldn't get the chapters", sx + 6, top + 6, INK, 2);
                ui.drawText(fit(ui, p.loadError, sw - 12, 1), sx + 6, top + 36, SEL, 1);
                ui.drawText("left, then right to try again", sx + 6, top + 52, DIM, 1);
            } else if (p.load == music::Player::Load::Ready) {
                std::vector<std::string> it, sub;
                const music::Bookmark* m = p.mark(p.openBook);
                if (hasResume(p)) {
                    const int c = std::clamp(m->chapter, 0, (int)p.chapters.items.size() - 1);
                    it.push_back("Resume: " + p.chapters.items[(size_t)c].title);
                    sub.push_back("at " + music::clockText(m->seconds));
                }
                for (const auto& e : p.chapters.items) { it.push_back(e.title); sub.push_back(e.seconds > 0.0 ? music::clockText(e.seconds) : std::string()); }
                int mark = -1;
                if (p.source == music::Player::Source::Book && p.index == p.openBook && p.chapter >= 0) mark = p.chapter + (hasResume(p) ? 1 : 0);
                list(it, sub, mark);
            }
            break;
        }
        case Screen::Music: {
            std::vector<std::string> it;
            for (const auto& s : p.tracks) it.push_back(music::Player::trackName(s));
            if (it.empty()) {
                ui.drawText("No songs yet.", sx + 6, top + 4, INK, 2);
                ui.drawText("Put .mp3 .flac or .wav files", sx + 6, top + 34, DIM, 1);
                ui.drawText("in the game's music folder.", sx + 6, top + 48, DIM, 1);
            }
            list(it, {}, p.source == music::Player::Source::Track ? p.index : -1);
            break;
        }
        case Screen::NowPlaying: {
            ui.drawText(marquee(ui, p.sourceName(), sw - 12), sx + 6, top + 6, INK, 2);
            const std::string song = p.title();
            if (!song.empty() && song != p.sourceName()) ui.drawText(marquee(ui, song, sw - 12), sx + 6, top + 36, DIM, 2);
            const std::string st = p.status();
            ui.drawText(fit(ui, st, sw - 12, 1), sx + 6, top + 70, p.state() == music::State::Error ? SEL : DIM, 1);
            // a little level bar that moves while it plays
            if (p.state() == music::State::Playing) {
                for (int i = 0; i < 16; i++) {
                    const float h = 6.0f + 14.0f * (0.5f + 0.5f * std::sin(t * (3.0f + i * 0.7f) + i));
                    ui.drawRect(sx + 8 + i * ((sw - 16) / 16.0f), top + 120 - h, (sw - 16) / 16.0f - 3, h, BAR);
                }
            }
            ui.drawText(std::string(p.radio ? "On the " + p.radioName : std::string("In your ears")), sx + 6, top + 132, DIM, 1);
            ui.drawText("right play/stop, up/down skip", sx + 6, sy + sh - 14, DIM, 1);
            break;
        }
        case Screen::Volume: {
            const float v = gSettings.playerVolume;
            ui.drawText(std::to_string((int)std::lround(v * 100)) + "%", sx + 6, top + 10, INK, 3);
            ui.drawRect(sx + 6, top + 60, sw - 12, 16, BAR);
            ui.drawRect(sx + 6, top + 60, (sw - 12) * v, 16, SEL);
            ui.drawText("up: louder   down: quieter", sx + 6, top + 90, DIM, 1);
            break;
        }
        case Screen::Output: {
            std::vector<std::string> it;
            int mark = 0;
            const auto o = outputs(p);
            for (int i = 0; i < (int)o.size(); i++) { it.push_back(o[(size_t)i].name); if (o[(size_t)i].id == p.radio) mark = i; }
            list(it, {}, mark);
            ui.drawText(p.offerId ? "right: play it from there" : "E on a radio pairs it", sx + 6, sy + sh - 28, DIM, 1);
            ui.drawText("right on Your ears: unpair", sx + 6, sy + sh - 14, DIM, 1);
            break;
        }
        }
    }
};
