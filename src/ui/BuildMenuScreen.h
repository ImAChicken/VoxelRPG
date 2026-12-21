#pragma once
#include "../game/BuildPlan.h"
#include "UIScreen.h"
#include "ItemIcon.h"
#include "KeyText.h"
#include "../entity/Player.h"
#include "../game/BuildTool.h"
#include "../game/Palettes.h"
#include "../game/Blueprint.h"
#include "../game/StructureRegistry.h"
#include "../input/InputManager.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Build menu — what the Builder's Hammer can place
// ══════════════════════════════════════════════════════════
// Opened by right clicking with the hammer (Survival and
// Test Play). Three tabs:
//   Pieces      every structure marked menu = true in
//               structures.toml, filtered by part group
//               (foundations, walls, roofs …) along the top. A wall,
//               post or door chosen: its sizes on the right (width,
//               height for every wall and post, the opening)
//   Palettes    what walls, posts and doors are made of (game/
//               Palettes.h): equip one, edit it (a block per role, the
//               plain walls' finish), make a new one; a picture of
//               a wall and door in it, outside and in
//   Blueprints  whole buildings (data/blueprints): pick one to
//               place, or "Copy a building" to save one from
//               the world. The style column restyles them as
//               they go down (stone walls, a tile roof …)
// Click a piece or blueprint to pick it and go back to building.
// Esc or right click closes without changing anything; the
// mouse wheel scrolls a long list.
class BuildMenuScreen : public UIScreen {
public:
    explicit BuildMenuScreen(GLFWwindow* win) : window(win) {}

    void setContext(Player* p, BuildTool* b) {
        player = p; build = b;
        tab = (b && b->mode == HammerMode::Plan) ? 3 : (b && b->mode != HammerMode::Piece) ? 2 : (tab == 1 || tab == 4 ? tab : 0);
    }

    void openSigns() { tab=4; }
    void onEnter() override {
        mouseDown = mousePrev = true;      // ignore the opening click
        rightDown = rightPrev = true;
        scroll = 0.0f;
    }

    ScreenResult update(UIRenderer& ui, float dt) override;

private:
    GLFWwindow* window;
    Player*     player = nullptr;
    BuildTool*  build  = nullptr;
    int         tab = 0;
    float       scroll = 0.0f;
    ScreenResult result = ScreenResult::Continue;
    double mx = 0, my = 0;
    bool mouseDown = false, mousePrev = false, rightDown = false, rightPrev = false;
    const float RED[4] = {255, 110, 90, 255};

    // The part groups in menu order, with their names
    struct Group { const char* id; const char* label; };
    static const std::vector<Group>& groups();
    static bool known(const std::string& group) {
        for (const Group& g : groups()) if (*g.id && group == g.id) return true;
        return false;
    }

    // ── Pieces ────────────────────────────────────────────
    void piecesTab(UIRenderer& ui, float px, float top, float pw, float bottom);

    // ── Blueprints ────────────────────────────────────────
    void blueprintsTab(UIRenderer& ui, float px, float top, float pw, float bottom);

    // ── Build: buildings as plans (game/BuildPlan.h) ──────
    // The tools (BuildTool::planTool), the sizes new ones take, the
    // Paint tool's block. The equipped palette (Palettes tab) gives
    // every role's block; a plan keeps the one it was laid with.
    void buildTab(UIRenderer& ui, float px, float top, float pw, float bottom);

    // ── Sizes (Pieces tab, a made piece chosen) ───────────
    // Width (this piece), height (every wall and post: a storey
    // matches), the opening; each kept to what works (a door 3 x 7
    // ft at least: StructureRegistry::resolve)
    void sizesPanel(UIRenderer& ui, const StructureType& t, float x, float y, float w, float bottom);

    // ── Palettes ──────────────────────────────────────────
    std::string palEdit;          // the palette shown in the editor
    void palettesTab(UIRenderer& ui, float px, float top, float pw, float bottom);

    // ── Drawing blocks ────────────────────────────────────
    static std::string blockName(const std::string& b);
    // A square of a block's side texture (its colour without the atlas)
    static void swatch(UIRenderer& ui, const std::string& block, float x, float y, float s);
    // A piece seen straight on, each voxel in its own bit of its block's
    // texture (4 voxels a tile, like the world), deeper ones darker:
    // the outside face (outside = true) or the inside (mirrored). A door
    // may stand in its hole
    static void elevation(UIRenderer& ui, const VoxelVolume& v, const VoxelVolume* door, float x, float y, float s, bool outside);

    // A value with - and + (returns -1, 0 or +1)
    int stepper(UIRenderer& ui, float x, float y, float w, const std::string& label, const std::string& value);
    // A < value > row: the left half steps back, the right half on (the
    // pad's left / right too). block: a swatch beside the value
    int arrows(UIRenderer& ui, float x, float y, float w, const std::string& label, const std::string& value,
               const std::string& block, float h = 34.0f);

    // A label and a value button that cycles when clicked
    bool choice(UIRenderer& ui, float x, float y, float w, const std::string& label, const std::string& value);

    void scrollBy(float total, float shown) {
        scroll -= (gInput.getScrollDelta() + gNav.scroll()) * 40.0f;
        scroll = std::clamp(scroll, 0.0f, std::max(0.0f, total - shown));
    }

    static std::string costText(const std::map<uint16_t, int>& cost) {
        std::string s;
        for (auto& [item, n] : cost) s += (s.empty() ? "" : ", ") + std::to_string(n) + " " + gItems.get(item).displayName;
        return s.empty() ? std::string("free") : s;
    }

    template <class C> bool affordable(const C& cost) const {
        for (auto& [item, n] : cost)
            if (player->inventory.count(item) < n) return false;
        return true;
    }
    bool clicked() const { return mouseDown && !mousePrev; }
    bool hovered(float x, float y, float w, float h) const {
        gNav.add(x, y, w, h);                    // every rectangle asked about: the controller can reach it
        return mx >= x && mx <= x + w && my >= y && my <= y + h;
    }
};
