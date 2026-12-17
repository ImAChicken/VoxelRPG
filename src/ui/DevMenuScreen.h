#pragma once
#include "UIScreen.h"
#include "ItemIcon.h"
#include "../entity/Player.h"
#include "../game/DevTools.h"
#include "../game/BuildTool.h"
#include "../game/ItemRegistry.h"
#include "../game/DevMenuPages.h"
#include "../input/InputManager.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <functional>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Dev Menu — every block, tool and weapon in one place
// ══════════════════════════════════════════════════════════
// Opened from the pause menu (Esc -> Dev Menu) outside
// Survival. Tabs along the top; each tab is a PAGE. Adding a
// page later is one addPage() call in the constructor — a
// page is just a title and a draw function.
//
// Item pages (Blocks … Other, game/DevMenuPages.h): every item is on at least one: "Other" has whatever no other page
// shows, so a new kind of item can't go missing from the menu (dev_menu_test checks it).
//   left click   put the item in the selected toolbar slot
//                (weapons go to the weapon slot)
//   right click  on a block: make it the dev tools' material
//
// "Giving to" picks which inventory receives items: the dev
// inventory (default) or the player inventory, so you can
// kit out your Survival character from here too.
//
// Toolbar along the bottom: left click selects a slot,
// right click empties it.
class DevMenuScreen : public UIScreen {
public:
    explicit DevMenuScreen(GLFWwindow* win);

    void setPage(int i) { if (i >= 0 && i < (int)pages.size()) { current = (size_t)i; scroll = 0.0f; } }   // (testing: script "devmenu")

    // What the menu edits; set before showing it
    void setContext(Player* p, DevTools* d, BuildTool* b) {
        player = p; dev = d; build = b;
    }

    void onEnter() override {
        giveToPlayer = false;
        scroll = 0.0f;
        structures = structureCatalog();     // pick up new /save files
        mousePressed = rightPressed = true;   // ignore the click that opened us
    }

    // ── Pages ─────────────────────────────────────────────
    struct PageArea { float x, y, w, h; };
    struct Page {
        std::string title;
        std::function<void(UIRenderer&, const PageArea&)> draw;
    };
    void addPage(const std::string& title,
                 std::function<void(UIRenderer&, const PageArea&)> draw) {
        pages.push_back({ title, std::move(draw) });
    }

    ScreenResult update(UIRenderer& ui, float dt) override;

private:
    GLFWwindow* window;
    Player*     player = nullptr;
    DevTools*   dev    = nullptr;
    BuildTool*  build  = nullptr;

    std::vector<Page> pages;
    std::vector<StructureEntry> structures;
    size_t current      = 0;
    bool   giveToPlayer = false;
    float  scroll       = 0.0f;
    std::string hoverText, hoverHint;

    double mx = 0, my = 0;
    bool mousePressed = false, mousePrev = false;
    bool rightPressed = false, rightPrev = false;

    Inventory& target() {
        return giveToPlayer ? player->inventory : player->devInventory;
    }

    // ── Input ─────────────────────────────────────────────
    void pollMouse();
    bool clicked()      const { return mousePressed && !mousePrev; }
    bool rightClicked() const { return rightPressed && !rightPrev; }
    bool hovered(float x, float y, float w, float h) const {
        gNav.add(x, y, w, h);                    // every rectangle asked about: the controller can reach it
        return mx >= x && mx <= x + w && my >= y && my <= y + h;
    }

    void toggle(UIRenderer& ui, const std::string& label, float x, float y,
                bool on, bool toPlayer);

    // ── A grid of every item in one category ──────────────
    // (but: those also in 'except': the Blocks page leaves the detailed ones to their own)


    void drawItemGrid(UIRenderer& ui, const PageArea& a,
                      const std::vector<uint16_t>& ids);

    // ── Structures page ───────────────────────────────────
    // Top: every structure in structures.toml (building
    // pieces, doors, trees). Click one: the Builder's Hammer
    // goes in your hand with it chosen, and it is placed as a
    // real structure (a tree you can chop, a door that opens).
    // Below: files saved with /save — those go in the
    // clipboard and are placed as plain blocks with the Paste
    // Tool. Both use arrows / Page Up / Page Down to fine-tune.
    void drawStructures(UIRenderer& ui, const PageArea& a);

    // Select an item in the dev inventory, adding it to the
    // selected slot if it is not there yet
    void holdItem(const char* name);

    // Put an item into the receiving inventory
    void give(const ItemDef& d);

    void drawToolbar(UIRenderer& ui, float x, float y, float w);

    // A coloured square standing in for an icon. Tools and
    // weapons get a letter so they can be told apart.
    static void swatch(UIRenderer& ui, const ItemDef& d, float x, float y, float s) {
        drawItemIcon(ui, d, x, y, s, 255.0f, d.is(IC_DECOR) ? decorMark(d) : nullptr);
    }

    static const char* decorMark(const ItemDef& d) {
        const decor::Def* dd = decor::current()->get(d.decor);
        if (!dd) return "?";
        return dd->layer == decor::Layer::Plant ? "P" : dd->layer == decor::Layer::Landmark ? "L" : "B";
    }

    static std::string fit(const std::string& s, size_t n) {
        return s.size() <= n ? s : s.substr(0, n - 1) + ".";
    }

    static std::string describe(const ItemDef& d);

    // Second line: how to use it
    static std::string hint(const ItemDef& d);
};
