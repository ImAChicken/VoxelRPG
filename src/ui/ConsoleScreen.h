#pragma once
#include "UIRenderer.h"
#include "../render/ResourcePack.h"
#include "../game/Completion.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <deque>
#include <functional>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Console — the typed command line
// ══════════════════════════════════════════════════════════
// ` opens and closes it. Enter runs the line (see
// game/Commands.h), Up/Down walk back through earlier lines,
// Escape closes. While it is open the game ignores the
// keyboard.
//
// Tab completes the word being typed: a command, or what the
// command takes next (an item, a block, a spell, "player" …;
// game/Completion.h reads it from the usage line). Pressed
// again it goes through the matches; Shift+Tab goes back.
// While typing, the matches and the command's usage show
// above the line. PageUp/PageDown and the mouse wheel scroll
// back through what's been printed.
//
// Messages from commands, dev tools and the editor are
// printed here. When the console is closed the newest few
// still show for a few seconds in the top-left corner.
class Console {
public:
    static constexpr size_t MAX_LINES   = 200;
    static constexpr float  SHOW_CLOSED = 6.0f;   // seconds

    bool open = false;

    // What Tab can put in a line (main.cpp: CommandRegistry::complete)
    std::function<completion::Result(const std::string&)> completer;

    // What's been printed so far no longer shown over the game (it's still in the console)
    void quiet() { for (auto& l : lines) l.age = 1e6f; }
    void print(const std::string& text) {
        // Long messages wrap so nothing runs off screen
        const size_t width = 76;
        std::string rest = text;
        while (rest.size() > width) {
            size_t cut = rest.rfind(' ', width);
            if (cut == std::string::npos || cut < width / 2) cut = width;
            lines.push_back({ rest.substr(0, cut), 0.0f });
            rest = rest.substr(cut + (rest[cut] == ' ' ? 1 : 0));
        }
        lines.push_back({ rest, 0.0f });
        while (lines.size() > MAX_LINES) lines.pop_front();
        if (scroll > 0) scroll = std::min<int>(scroll + 1, maxScroll());   // stay on what's being read
    }

    void toggle() {
        open = !open;
        input.clear();
        cycling = false;
        scroll = 0;
        historyPos = (int)history.size();
        swallowNextChar = open;   // the ` that opened it
    }

    // Typed characters (GLFW char callback)
    void onChar(unsigned int c) {
        if (!open) return;
        if (swallowNextChar) { swallowNextChar = false; if (c == '`') return; }
        if (c == '`') return;
        if (c >= 32 && c < 127 && input.size() < 200) { input += (char)c; cycling = false; }
    }

    // Special keys (GLFW key callback). Returns true and
    // fills 'submitted' when Enter is pressed on a line.
    //   repeat — the key is being held (auto-repeat)
    //   mods   — GLFW modifier bits (Shift etc.)
    bool onKey(int key, bool repeat, int mods, std::string& submitted) {
        if (!open) return false;
        swallowNextChar = false;
        if (key == GLFW_KEY_TAB) { tab((mods & GLFW_MOD_SHIFT) != 0); return false; }
        if (key != GLFW_KEY_LEFT_SHIFT && key != GLFW_KEY_RIGHT_SHIFT) cycling = false;
        switch (key) {
        case GLFW_KEY_PAGE_UP:   onScroll( 6.0f); return false;
        case GLFW_KEY_PAGE_DOWN: onScroll(-6.0f); return false;
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
            if (input.empty()) return false;
            submitted = input;
            if (history.empty() || history.back() != input)
                history.push_back(input);
            historyPos = (int)history.size();
            scroll = 0;
            print("> " + input);
            input.clear();
            return true;
        case GLFW_KEY_BACKSPACE:
            if (!input.empty()) input.pop_back();
            return false;
        case GLFW_KEY_UP:
            if (historyPos > 0) input = history[--historyPos];
            return false;
        case GLFW_KEY_DOWN:
            if (historyPos < (int)history.size()) historyPos++;
            input = historyPos < (int)history.size()
                  ? history[historyPos] : "";
            return false;
        case GLFW_KEY_GRAVE_ACCENT:
            // Shift + ` types "~" (used in coordinates), and
            // holding ` must not close what it just opened
            if (repeat || (mods & GLFW_MOD_SHIFT)) return false;
            open = false;
            input.clear();
            return false;
        case GLFW_KEY_ESCAPE:
            open = false;
            input.clear();
            return false;
        default:
            return false;
        }
    }

    // Mouse wheel (and PageUp/PageDown): + goes back through what's been printed
    void onScroll(float dy) {
        if (!open) return;
        scroll = std::clamp(scroll + (int)std::lround(dy * 3.0f), 0, maxScroll());
    }

    // Tab (back: Shift+Tab). One match: it's filled in. More: what they all start with; then each in turn.
    void tab(bool back) {
        if (!completer) return;
        if (cycling && !cycleOptions.empty()) {
            int n = (int)cycleOptions.size();
            cycleIndex = ((cycleIndex + (back ? -1 : 1)) % n + n) % n;
            input = input.substr(0, cycleStart) + cycleOptions[cycleIndex];
            return;
        }
        completion::Result r = completer(input);
        if (r.options.empty()) return;
        std::string head = input.substr(0, r.start);
        if (r.options.size() == 1) { input = head + r.options[0] + " "; return; }
        std::string common = completion::commonPrefix(r.options);
        if (common.size() > r.word.size()) { input = head + common; return; }
        cycling      = true;
        cycleStart   = r.start;
        cycleOptions = r.options;
        cycleIndex   = back ? (int)r.options.size() - 1 : 0;
        input = head + cycleOptions[cycleIndex];
    }
    const std::string& typed() const { return input; }
    void setTyped(const std::string& s) { input = s; cycling = false; }   // (testing: script "console")

    void update(float dt) {
        for (auto& l : lines) l.age += dt;
        blink += dt;
    }

    void draw(UIRenderer& ui) {
        const auto& theme = gResourcePacks.getTheme();
        float sw = (float)ui.getWidth();
        float sh = (float)ui.getHeight();
        const float lineH = 18.0f;

        ui.begin();
        if (open) {
            // Box across the lower part of the screen
            const int shown = 14;
            float h = lineH * (shown + 1) + 16.0f;
            float y = sh - h - 70.0f;
            ui.drawRect(8.0f, y, sw - 16.0f, h, BACK);
            ui.drawBorder(8.0f, y, sw - 16.0f, h, theme.border, 1.0f);

            scroll = std::min(scroll, maxScroll());
            size_t last  = lines.size() - (size_t)scroll;
            size_t first = last > (size_t)shown ? last - shown : 0;
            float ly = y + 8.0f;
            for (size_t i = first; i < last; i++) {
                ui.drawText(lines[i].text, 16.0f, ly, colorFor(lines[i].text), 2);
                ly += lineH;
            }
            float iy = y + h - lineH - 6.0f;
            ui.drawRect(12.0f, iy - 3.0f, sw - 24.0f, lineH + 4.0f, theme.inputBg);
            std::string shownInput = "/ " + input;
            ui.drawText(shownInput, 16.0f, iy, theme.textHover, 2);
            if (((int)(blink * 2.0f)) % 2 == 0)
                ui.drawRect(16.0f + ui.textWidth(shownInput, 2), iy,
                            2.0f, 16.0f, theme.inputCursor);
            if (scroll > 0) {
                std::string more = std::to_string(scroll) + " newer below (PageDown)";
                ui.drawText(more, sw - 24.0f - ui.textWidth(more, 2), y + 8.0f, WARN, 2);
            }
            drawMatches(ui, 16.0f + ui.textWidth("/ ", 2), iy - 6.0f, theme);
        } else {
            // Newest few messages, fading out
            float ly = 46.0f;
            size_t first = lines.size() > 5 ? lines.size() - 5 : 0;
            for (size_t i = first; i < lines.size(); i++) {
                if (lines[i].age > SHOW_CLOSED) continue;
                float fade = 1.0f - lines[i].age / SHOW_CLOSED;
                float c[4] = {235, 235, 235, 255.0f * std::min(1.0f, fade * 2.0f)};
                float bg[4] = {0, 0, 0, 110.0f * std::min(1.0f, fade * 2.0f)};
                ui.drawRect(10.0f, ly - 2.0f,
                            (float)ui.textWidth(lines[i].text, 2) + 8.0f,
                            lineH, bg);
                ui.drawText(lines[i].text, 14.0f, ly, c, 2);
                ly += lineH;
            }
        }
        ui.end();
    }

private:
    // The matches for the word being typed (the one Tab is on, lit) and the command's usage, above the line
    template <class Theme>
    void drawMatches(UIRenderer& ui, float x, float bottom, const Theme& theme) {
        if (!completer) return;
        completion::Result r = completer(cycling ? input.substr(0, cycleStart) + "" : input);
        if (cycling) r.options = cycleOptions;
        const float lineH = 18.0f, maxRows = 8;
        bool showList = !r.options.empty() && (cycling || !r.word.empty() || !r.usage.empty())
                     && !(r.options.size() == 1 && r.options[0] == r.word);
        float y = bottom;
        if (!r.usage.empty()) {
            y -= lineH + 4.0f;
            float w = (float)ui.textWidth(r.usage, 2) + 12.0f;
            ui.drawRect(x - 6.0f, y - 2.0f, w, lineH + 2.0f, BACK);
            ui.drawText(r.usage, x, y, HINT, 2);
        }
        if (!showList) return;
        int n = (int)r.options.size(), rows = std::min(n, (int)maxRows);
        int sel = cycling ? cycleIndex : -1;
        int top = sel < 0 ? 0 : std::clamp(sel - rows / 2, 0, n - rows);   // keep the lit one in view
        float x0 = x + (float)ui.textWidth(input.substr(0, cycling ? cycleStart : r.start), 2);
        float w = 0.0f;
        for (int i = top; i < top + rows; i++) w = std::max(w, (float)ui.textWidth(r.options[i], 2));
        std::string more = n > rows ? std::to_string(n) + " matches (Tab)" : "";
        w = std::max(w, (float)ui.textWidth(more, 2)) + 16.0f;
        float h = rows * lineH + (more.empty() ? 0.0f : lineH) + 8.0f;
        y -= h + 2.0f;
        ui.drawRect(x0 - 8.0f, y, w, h, LIST);
        ui.drawBorder(x0 - 8.0f, y, w, h, theme.border, 1.0f);
        float ly = y + 4.0f;
        for (int i = top; i < top + rows; i++, ly += lineH) {
            if (i == sel) ui.drawRect(x0 - 6.0f, ly - 1.0f, w - 4.0f, lineH, LIT);
            ui.drawText(r.options[i], x0, ly, i == sel ? theme.textHover : NORMAL, 2);
        }
        if (!more.empty()) ui.drawText(more, x0, ly, HINT, 2);
    }
    int maxScroll() const { return std::max(0, (int)lines.size() - 14); }

    struct Line { std::string text; float age; };
    std::deque<Line>         lines;
    std::vector<std::string> history;
    int         historyPos = 0;
    std::string input;
    bool        swallowNextChar = false;
    int         scroll = 0;                  // lines back from the newest
    bool        cycling = false;             // Tab is going through cycleOptions
    std::vector<std::string> cycleOptions;
    int         cycleIndex = 0;
    size_t      cycleStart = 0;
    float       blink = 0.0f;

    const float BACK[4]  = {8, 8, 12, 215};
    const float TYPED[4] = {150, 200, 255, 255};
    const float NORMAL[4]= {225, 225, 225, 255};
    const float WARN[4]  = {255, 170, 110, 255};
    const float HINT[4]  = {150, 150, 165, 255};
    const float LIST[4]  = {16, 16, 24, 240};
    const float LIT[4]   = {70, 60, 40, 255};

    const float* colorFor(const std::string& s) const {
        if (s.rfind("> ", 0) == 0) return TYPED;
        if (s.find("unknown") != std::string::npos ||
            s.find("usage") != std::string::npos ||
            s.find("no ") == 0 || s.find("skipped") != std::string::npos)
            return WARN;
        return NORMAL;
    }
};
