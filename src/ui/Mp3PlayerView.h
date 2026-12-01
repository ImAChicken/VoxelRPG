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
//                in Now Playing: the next / previous station or song)
//   right        choose (in Now Playing: play / stop)
//   left         back; at the top menu: put it away
// The menus:
//   Now Playing  what's on, the song (from the station), its state
//   Stations     radio_stations.toml's stations
//   My Music     your files in the music/ folder
//   Volume       the player's own volume
//   Output       your ears, or the radio it's paired with (E on a
//                radio pairs it; choose "Your ears" to unpair)
// While it's up the D-pad is the player's (InputManager::setDpadTaken).
class Mp3PlayerView {
public:
    enum class Screen : uint8_t { Root, NowPlaying, Stations, Music, Volume, Output };

    bool open = false;
    Screen screen = Screen::Root;
    int sel = 0;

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
        const float W = 330.0f, H = 470.0f;
        const float x = 30.0f, y = std::max(20.0f, (float)ui.getHeight() * 0.5f - H * 0.5f - 30.0f);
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
        // the click wheel
        const glm::vec2 c(x + W * 0.5f, y + H - 125.0f);
        static const float WHEEL[4] = { 250, 250, 252, 255 }, RING[4] = { 190, 194, 202, 255 }, HUB[4] = { 214, 217, 224, 255 }, PRESS[4] = { 160, 190, 235, 255 };
        disc(ui, c, 102.0f, RING);
        disc(ui, c, 100.0f, WHEEL);
        if (flashT > 0.0f && flashDir >= 0) {
            const glm::vec2 o[4] = { { 0, -66 }, { 0, 66 }, { -66, 0 }, { 66, 0 } };
            disc(ui, c + o[flashDir], 26.0f, PRESS);
        }
        disc(ui, c, 38.0f, RING);
        disc(ui, c, 36.0f, HUB);
        static const float LABEL[4] = { 120, 124, 134, 255 };
        label(ui, "MENU", c + glm::vec2(0, -70), LABEL);
        // the wheel's marks: play / pause below, skip back and on at the sides
        const glm::vec2 pp = c + glm::vec2(-10, 68), bk = c + glm::vec2(-72, 0), fw = c + glm::vec2(72, 0);
        ui.drawTriangle(pp + glm::vec2(-6, -8), pp + glm::vec2(-6, 8), pp + glm::vec2(6, 0), LABEL);
        ui.drawRect(pp.x + 10, pp.y - 8, 4, 16, LABEL);
        ui.drawRect(pp.x + 17, pp.y - 8, 4, 16, LABEL);
        for (int k = 0; k < 2; k++) {
            const float o = k * 10.0f;
            ui.drawTriangle(bk + glm::vec2(4 - o, -7), bk + glm::vec2(4 - o, 7), bk + glm::vec2(-6 - o, 0), LABEL);
            ui.drawTriangle(fw + glm::vec2(-4 + o, -7), fw + glm::vec2(-4 + o, 7), fw + glm::vec2(6 + o, 0), LABEL);
        }
        ui.drawRect(bk.x - 19, bk.y - 7, 3, 14, LABEL);
        ui.drawRect(fw.x + 16, fw.y - 7, 3, 14, LABEL);
        // what the D-pad does, beside it
        static const float HINT[4] = { 240, 242, 246, 235 }, HINTBG[4] = { 0, 0, 0, 120 };
        const char* hints[] = { "D-pad", "up / down  move", "right  choose", "left  back" };
        for (int i = 0; i < 4; i++) {
            const float hy = y + H - 92 + i * 22;
            ui.drawRect(x + W + 8, hy - 3, (float)ui.textWidth(hints[i], 2) + 12, 22, HINTBG);
            ui.drawText(hints[i], x + W + 14, hy, HINT, 2);
        }
        ui.end();
    }

private:
    bool was[4] = { false, false, false, false };
    int held = -1;
    float heldT = 0.0f, t = 0.0f, flashT = 0.0f;
    int flashDir = -1;

    static const char* rootItem(int i) {
        static const char* R[] = { "Now Playing", "Stations", "My Music", "Volume", "Output" };
        return R[i];
    }
    int count(const music::Player& p) const {
        switch (screen) {
        case Screen::Root: return 5;
        case Screen::Stations: return (int)p.stations.size();
        case Screen::Music: return (int)p.tracks.size();
        case Screen::Output: return p.radio ? 2 : 1;
        default: return 0;
        }
    }
    void back() {
        if (screen == Screen::Root) { open = false; return; }
        const Screen from = screen;
        screen = Screen::Root;
        sel = from == Screen::NowPlaying ? 0 : from == Screen::Stations ? 1 : from == Screen::Music ? 2 : from == Screen::Volume ? 3 : 4;
    }
    void choose(music::Player& p) {
        switch (screen) {
        case Screen::Root: {
            const Screen to[] = { Screen::NowPlaying, Screen::Stations, Screen::Music, Screen::Volume, Screen::Output };
            screen = to[std::clamp(sel, 0, 4)];
            sel = 0;
            if (screen == Screen::Stations && p.source == music::Player::Source::Station) sel = std::max(0, p.index);
            if (screen == Screen::Music) { p.scanMusic(); if (p.source == music::Player::Source::Track) sel = std::max(0, p.index); }
            if (screen == Screen::Output) sel = p.radio ? 1 : 0;
            break;
        }
        case Screen::Stations: if (!p.stations.empty()) { p.playStation(sel); screen = Screen::NowPlaying; } break;
        case Screen::Music: if (!p.tracks.empty()) { p.playTrack(sel); screen = Screen::NowPlaying; } break;
        case Screen::NowPlaying: p.toggle(); break;
        case Screen::Output: if (sel == 0) p.unpair(); break;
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
        const char* titles[] = { "MP3 Player", "Now Playing", "Stations", "My Music", "Volume", "Output" };
        ui.drawRect(sx, sy, sw, 24, BAR);
        const std::string tt = titles[(int)screen];
        ui.drawText(tt, sx + sw * 0.5f - (float)ui.textWidth(tt, 2) * 0.5f, sy + 4, INK, 2);
        if (p.playing()) ui.drawText(">", sx + 6, sy + 4, INK, 2);
        ui.drawRect(sx + sw - 26, sy + 7, 18, 10, INK);
        ui.drawRect(sx + sw - 8, sy + 10, 3, 4, INK);
        const float top = sy + 30, rowH = 24.0f;
        const int rows = (int)((sh - 34) / rowH);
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
                if (screen == Screen::Root || screen == Screen::Stations || screen == Screen::Music)
                    ui.drawText(">", sx + sw - 16, ry + 4, on ? SELINK : DIM, 2);
            }
        };
        switch (screen) {
        case Screen::Root: {
            std::vector<std::string> it;
            for (int i = 0; i < 5; i++) it.push_back(rootItem(i));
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
            std::vector<std::string> it = { "Your ears" };
            if (p.radio) it.push_back(p.radioName + " (paired)");
            list(it, {}, p.radio ? 1 : 0);
            ui.drawText("E on a radio pairs it", sx + 6, sy + sh - 28, DIM, 1);
            ui.drawText("right on Your ears: unpair", sx + 6, sy + sh - 14, DIM, 1);
            break;
        }
        }
    }
};
