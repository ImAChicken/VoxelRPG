#pragma once
#include "UIScreen.h"
#include "WorldMap.h"
#include "JournalScreen.h"
#include "../game/Fishing.h"
#include "../game/Journal.h"
#include "../game/ItemRegistry.h"
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// MapScreen — the map (M; the inventory's and pause menu's Map button)
// ══════════════════════════════════════════════════════════
// Two tabs. Map: the world from above (ui/WorldMap.h: the New World
// screen's previews, from the world's own generator), its places marked
// and named, you as an arrow the way you face. Fish: what bites where,
// a list of the waters on the left (the Vertical Slice: each lake;
// elsewhere: sea, lake, river …), their catches on the right as the
// fish journal shows them (caught: its name, how many, the biggest;
// not yet: "???" and the hint). Opened with the water you're nearest
// picked. (Claude, 2026-12-08; Eddie: "We need a menu to open the map M
// on keyboard. Give a button in the inventory so we can access it from
// the controller. It should show where the player is on the map as well
// as landmarks. We should also have a tab in the map to show fish
// tables.")
class MapScreen : public UIScreen {
public:
    // One water the Fish tab lists: a slice lake (lake: its key) or a kind of water
    // (biome, group, tier: where you are, so a biome's or a climb's own fish show too)
    struct Water { std::string name, kind, lake, biome, group; int tier = 0; };

    explicit MapScreen(GLFWwindow* win) : window(win) {}
    // (the texture only while there's a GL context: main's MapScreen outlives the window, and quitting after the
    // map had been open crashed in glDeleteTextures)
    ~MapScreen() { if (tex && glfwGetCurrentContext()) glDeleteTextures(1, &tex); }

    // The map to show (made again only when it's another world's: 'key')
    void setMap(const std::string& key, worldmap::Map m) {
        if (key == mapKey && map.ok()) return;
        mapKey = key;
        map = std::move(m);
        layer = std::clamp(layer, 0, std::max(0, (int)map.layers.size() - 1));
        upload();
    }
    // Which layer the Map tab shows (worldmap::Map::layers: Places, Altitude, Biomes, Forest, Water)
    void setLayer(int l) { if (!map.layers.empty() && std::clamp(l, 0, (int)map.layers.size() - 1) != layer) { layer = std::clamp(l, 0, (int)map.layers.size() - 1); upload(); } }
    int layerCount() const { return (int)map.layers.size(); }
    bool hasMap(const std::string& key) const { return key == mapKey && map.ok(); }
    // You, this frame: where (world x, z), which way (radians, 0 = +x, as Camera's yaw), and
    // the waters to list on the Fish tab with the one to pick first (-1: the first)
    void open(glm::vec2 you, float yawRad, const journal::Journal* j, std::vector<Water> w, int nearest) {
        this->you = you; yaw = yawRad; this->j = j;
        waters = std::move(w);
        water = waters.empty() ? 0 : std::clamp(nearest, 0, (int)waters.size() - 1);
        page = 0;
    }
    void setTab(int t) { tab = std::clamp(t, 0, 1); page = 0; }   // (scripts, tests)
    void onEnter() override { mouseDown = mousePrev = true; }

    ScreenResult update(UIRenderer& ui, float dt) override {
        (void)dt;
        const auto& theme = gResourcePacks.getTheme();
        const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        click = mouseDown && !mousePrev;
        ScreenResult result = ScreenResult::Continue;

        const float pw = std::min(sw - 40.0f, 1100.0f), ph = std::min(sh - 40.0f, 760.0f);
        const float px = (sw - pw) * 0.5f, py = (sh - ph) * 0.5f;
        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(map.ok() ? map.title : std::string("Map"), px + 20, py + 16, theme.title, 3);
        // the tabs
        float tx = px + 20;
        const float ty = py + 60;
        for (int t = 0; t < 2; t++) {
            const std::string label = t == 0 ? "Map" : "Fish";
            const float w = bw(ui, label);
            const bool h = hovered(tx, ty, w);
            drawButton(ui, tab == t ? "[" + label + "]" : label, tx, ty, h, 2, w);
            if (click && h && tab != t) { tab = t; page = 0; }
            tx += w + 10;
        }
        const float wcl = bw(ui, "Close"), cx = px + pw - wcl - 20;
        const bool hc = hovered(cx, ty, wcl);
        drawButton(ui, "Close", cx, ty, hc, 2, wcl);
        if (click && hc) result = ScreenResult::CloseMenu;

        const float top = ty + (float)theme.buttonH + 16.0f;
        if (tab == 0) drawMapTab(ui, px + 20, top, pw - 40, py + ph - 20 - top);
        else drawFishTab(ui, px + 20, top, pw - 40, py + ph - 20 - top);
        ui.end();
        return result;
    }

private:
    GLFWwindow* window;
    worldmap::Map map;
    std::string mapKey;
    GLuint tex = 0;
    glm::vec2 you{ 0.0f };
    float yaw = 0.0f;
    const journal::Journal* j = nullptr;
    std::vector<Water> waters;
    int tab = 0, water = 0, page = 0, layer = 0;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false, click = false;

    float bw(UIRenderer& ui, const std::string& s) const { return (float)ui.textWidth(s, 2) + 40.0f; }
    bool hovered(float x, float y, float w) const {
        const float h = (float)gResourcePacks.getTheme().buttonH;
        return mx >= x && mx <= x + w && my >= y && my <= y + h;
    }

    // the layer showing, onto the texture
    const worldmap::Layer* shown() const { return layer >= 0 && layer < (int)map.layers.size() ? &map.layers[(size_t)layer] : nullptr; }
    void upload() {
        if (!map.ok()) return;
        const worldmap::Layer* L = shown();
        const bool own = L && L->n > 0 && !L->cols.empty();
        const int n = own ? L->n : map.n;
        const std::vector<uint32_t>& cols = own ? L->cols : map.cols;
        std::vector<uint8_t> px((size_t)n * n * 4);
        for (size_t i = 0; i < cols.size(); i++) {
            const uint32_t c = cols[i];
            px[i * 4 + 0] = (uint8_t)((c >> 16) & 255); px[i * 4 + 1] = (uint8_t)((c >> 8) & 255);
            px[i * 4 + 2] = (uint8_t)(c & 255);         px[i * 4 + 3] = 255;
        }
        if (!tex) glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, n, n, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    // ── Map ───────────────────────────────────────────────
    void drawMapTab(UIRenderer& ui, float x, float y, float w, float h) {
        const auto& theme = gResourcePacks.getTheme();
        if (!map.ok()) { ui.drawText("no map of this world", x, y, theme.textDim, 2); return; }
        // the layers: a row of buttons over the map
        if (map.layers.size() > 1) {
            float lx = x;
            for (int l = 0; l < (int)map.layers.size(); l++) {
                const std::string& nm = map.layers[(size_t)l].name;
                const float lw = (float)ui.textWidth(nm, 1) + 24.0f;
                const bool hv = hovered(lx, y, lw);
                drawButton(ui, l == layer ? "[" + nm + "]" : nm, lx, y, hv, 1, lw);
                if (click && hv) setLayer(l);
                lx += lw + 6.0f;
            }
            const float dy = (float)theme.buttonH + 8.0f;
            y += dy; h -= dy;
        }
        const worldmap::Layer* L = shown();
        const bool keys = L && !L->keys.empty();
        const float side = std::min(w, h - (keys ? 52.0f : 30.0f));
        const float mx0 = x + (w - side) * 0.5f, my0 = y;
        const glm::vec2 p[4] = { { mx0, my0 }, { mx0 + side, my0 }, { mx0 + side, my0 + side }, { mx0, my0 + side } };
        const glm::vec2 uv[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
        ui.drawTexturedQuad(tex, p, uv);
        ui.drawBorder(mx0, my0, side, side, theme.border, 1.0f);
        auto toScreen = [&](glm::vec2 world) { const glm::vec2 t = map.toMap(world); return glm::vec2(mx0 + t.x * side, my0 + t.y * side); };
        auto inside = [&](glm::vec2 s) { return s.x >= mx0 && s.y >= my0 && s.x <= mx0 + side && s.y <= my0 + side; };
        // the layer's arrows (the way water runs): a short dark line with a head
        if (L) for (const worldmap::Arrow& a : L->arrows) {
            const glm::vec2 s = toScreen(a.at);
            if (!inside(s)) continue;
            const float len = 5.0f + 7.0f * std::clamp(glm::length(a.dir), 0.0f, 1.0f);
            const glm::vec2 f = glm::normalize(a.dir), r(-f.y, f.x);
            float c[4] = { 10, 30, 60, 230 };
            const glm::vec2 tip = s + f * len, tail = s - f * len;
            ui.drawTriangle(tail + r * 0.8f, tail - r * 0.8f, tip - f * 3.0f, c);
            ui.drawTriangle(tip, tip - f * 5.0f + r * 3.5f, tip - f * 5.0f - r * 3.5f, c);
        }
        // the lakes' names
        for (const worldmap::Label& l : map.labels) {
            const glm::vec2 s = toScreen(l.at);
            const float tw = (float)ui.textWidth(l.text, 1);
            float shadow[4] = { 0, 0, 0, 160 };
            ui.drawText(l.text, s.x - tw * 0.5f + 1, s.y - 5, shadow, 1);
            ui.drawText(l.text, s.x - tw * 0.5f, s.y - 6, theme.text, 1);
        }
        // the places: a square with a dark edge, its name beside it
        for (const worldmap::Mark& m : map.marks) {
            const glm::vec2 s = toScreen(m.at);
            if (!inside(s)) continue;
            float edge[4] = { 20, 20, 24, 255 };
            ui.drawRect(s.x - m.r - 1, s.y - m.r - 1, m.r * 2 + 2, m.r * 2 + 2, edge);
            ui.drawRect(s.x - m.r, s.y - m.r, m.r * 2, m.r * 2, m.col);
            if (!m.label.empty()) {
                float shadow[4] = { 0, 0, 0, 170 };
                ui.drawText(m.label, s.x + m.r + 4, s.y - 5, shadow, 1);
                ui.drawText(m.label, s.x + m.r + 3, s.y - 6, theme.textHover, 1);
            }
        }
        // you: an arrow the way you face (pulsing a little so it's found at once)
        {
            const glm::vec2 s = glm::clamp(toScreen(you), glm::vec2(mx0, my0), glm::vec2(mx0 + side, my0 + side));
            const glm::vec2 f(std::cos(yaw), std::sin(yaw)), r(-f.y, f.x);
            const float k = 9.0f + 1.5f * std::sin((float)glfwGetTime() * 5.0f);
            float edge[4] = { 0, 0, 0, 255 }, col[4] = { 255, 60, 60, 255 };
            ui.drawTriangle(s + f * (k + 3.0f), s - f * (k * 0.6f + 2.0f) + r * (k * 0.75f + 2.5f), s - f * (k * 0.6f + 2.0f) - r * (k * 0.75f + 2.5f), edge);
            ui.drawTriangle(s + f * k, s - f * k * 0.6f + r * k * 0.75f, s - f * k * 0.6f - r * k * 0.75f, col);
        }
        char buf[96];
        std::snprintf(buf, sizeof buf, "you: %d, %d", (int)you.x, (int)you.y);
        ui.drawText(std::string("red arrow: you   ") + (L && layer > 0 ? L->legend : map.legend), x, my0 + side + 8, theme.textDim, 1);
        // the layer's key: swatches with names
        if (keys) {
            float kx = x, ky = my0 + side + 26;
            float edge[4] = { 20, 20, 24, 255 };
            for (const worldmap::Key& k : L->keys) {
                float c[4]; worldmap::setCol(c, k.col);
                const float tw = k.text.empty() ? 0.0f : (float)ui.textWidth(k.text, 1) + 6.0f;
                if (kx + 16 + tw > x + w) { kx = x; ky += 16; }
                ui.drawRect(kx - 1, ky - 1, 14, 14, edge);
                ui.drawRect(kx, ky, 12, 12, c);
                if (!k.text.empty()) ui.drawText(k.text, kx + 16, ky + 1, theme.textDim, 1);
                kx += 16 + tw + (k.text.empty() ? 0.0f : 10.0f);
            }
        }
        ui.drawText(buf, x + w - (float)ui.textWidth(buf, 1), my0 + side + 8, theme.textDim, 1);
    }

    // ── Fish ──────────────────────────────────────────────
    // What can come up in this water, day or night: its own table (a slice
    // lake's), then what comes up anywhere (junk, chests, monsters)
    std::vector<const fishing::Catch*> catchesIn(const Water& wtr) const {
        std::vector<const fishing::Catch*> fish, other;
        std::set<std::string> seen;
        for (const fishing::Catch& c : fishing::gFish.all) {
            bool fits = false;
            for (bool night : { false, true }) {
                fishing::Spot s; s.water = wtr.kind; s.lake = wtr.lake; s.night = night;
                s.biome = wtr.biome; s.group = wtr.group; s.tier = wtr.tier;
                fits = fits || c.fits(s);
            }
            if (!fits || !seen.insert(journal::keyOf(c)).second) continue;
            (c.junk || c.chest || c.monster() ? other : fish).push_back(&c);
        }
        fish.insert(fish.end(), other.begin(), other.end());
        return fish;
    }
    void drawFishTab(UIRenderer& ui, float x, float y, float w, float h) {
        const auto& theme = gResourcePacks.getTheme();
        if (waters.empty()) { ui.drawText("no water here to fish", x, y, theme.textDim, 2); return; }
        // the waters, down the left
        const float lw = 230.0f;
        float ly = y;
        for (int i = 0; i < (int)waters.size(); i++) {
            const bool hv = hovered(x, ly, lw);
            drawButton(ui, i == water ? "> " + waters[(size_t)i].name : waters[(size_t)i].name, x, ly, hv, 2, lw);
            if (click && hv && water != i) { water = i; page = 0; }
            ly += (float)theme.buttonH + 6.0f;
        }
        // its catches
        const float rx = x + lw + 20.0f, rw = w - lw - 20.0f;
        const std::vector<const fishing::Catch*> rows = catchesIn(waters[(size_t)water]);
        const float rowH = 52.0f;
        const int per = std::max(1, (int)((h - 50.0f) / rowH));
        const int pages = std::max(1, ((int)rows.size() + per - 1) / per);
        page = std::clamp(page, 0, pages - 1);
        int found = 0;
        for (const fishing::Catch* c : rows) found += j && j->find(journal::keyOf(*c)) ? 1 : 0;
        const std::string head = waters[(size_t)water].name + ":  " + std::to_string(found) + " of " + std::to_string(rows.size()) + " found";
        ui.drawText(head, rx, y, theme.text, 2);
        float ry = y + 30.0f;
        for (int k = page * per; k < std::min((int)rows.size(), (page + 1) * per); k++) {
            const fishing::Catch& c = *rows[(size_t)k];
            const journal::Entry* e = j ? j->find(journal::keyOf(c)) : nullptr;
            const uint16_t id = c.chest || c.monster() ? 0 : gItems.find(c.item);
            const ItemDef& d = gItems.get(id);
            const std::string name = !c.name.empty() ? c.name : id ? d.displayName : c.item;
            float sq[4] = { 60, 60, 66, 255 };
            if (e) {
                if (id) { sq[0] = d.color[0] * 255.0f; sq[1] = d.color[1] * 255.0f; sq[2] = d.color[2] * 255.0f; }
                else if (c.monster()) { sq[0] = 64; sq[1] = 158; sq[2] = 216; }
                else { sq[0] = 140; sq[1] = 100; sq[2] = 50; }
            }
            ui.drawRect(rx, ry + 6, 18, 18, sq);
            ui.drawText(e ? name : std::string("???"), rx + 28, ry + 2, e ? theme.text : theme.textDim, 2);
            if (!c.junk) {
                const float* rc = JournalScreen::rarityColor(c.rarity);
                ui.drawText(c.rarity, rx + rw - (float)ui.textWidth(c.rarity, 2), ry + 2, rc, 2);
            }
            std::string line = e ? JournalScreen::caughtLine(c, *e) : JournalScreen::hintLine(c);
            if (c.monster()) line = e ? "met " + std::to_string((long long)e->count) + "  -  it bites back" : "something big bites back";
            ui.drawText(line, rx + 28, ry + 26, theme.textDim, 1);
            ry += rowH;
        }
        if (pages > 1) {
            const float by = y + h - (float)theme.buttonH, w1 = bw(ui, "<");
            const bool h1 = hovered(rx, by, w1);
            drawButton(ui, "<", rx, by, h1, 2, w1);
            if (click && h1) page--;
            const std::string at = std::to_string(page + 1) + "/" + std::to_string(pages);
            ui.drawText(at, rx + w1 + 10, by + 10, theme.text, 2);
            const float x2 = rx + w1 + 20 + (float)ui.textWidth(at, 2);
            const bool h2 = hovered(x2, by, w1);
            drawButton(ui, ">", x2, by, h2, 2, w1);
            if (click && h2) page++;
        }
    }
};
