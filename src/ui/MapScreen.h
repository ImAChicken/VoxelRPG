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
    void setMap(const std::string& key, worldmap::Map m);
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

    ScreenResult update(UIRenderer& ui, float dt) override;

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
    void upload();

    // ── Map ───────────────────────────────────────────────
    void drawMapTab(UIRenderer& ui, float x, float y, float w, float h);

    // ── Fish ──────────────────────────────────────────────
    // What can come up in this water, day or night: its own table (a slice
    // lake's), then what comes up anywhere (junk, chests, monsters)
    std::vector<const fishing::Catch*> catchesIn(const Water& wtr) const;
    void drawFishTab(UIRenderer& ui, float x, float y, float w, float h);
};
