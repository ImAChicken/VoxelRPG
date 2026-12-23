#pragma once
#include "UIScreen.h"
#include "ItemIcon.h"
#include "ItemCard.h"
#include "../entity/Player.h"
#include "../game/Inventory.h"
#include "../game/CombatKit.h"
#include "../input/InputManager.h"
#include "PadGlyphs.h"
#include "KeyText.h"
#include "PauseMenuScreen.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstdio>
#include <functional>
#include <string>

// ══════════════════════════════════════════════════════════
// Inventory screen (I)
// ══════════════════════════════════════════════════════════
// Three windows side by side:
//   left    the pause menu's buttons (Resume, Character,
//           Controls, Settings, Save … : pauseButtons()), so the
//           pad, which opens this with Select + Start, has them;
//           an open chest takes their place
//   middle  the 50 slots: the hotbar on top (slots 1 and 2
//           are the off-hand), then the pack
//   right   equipment (Survival): armour and amulet (and the other
//           worn gear, small), then the two LOADOUTS side by side
//           (game/CombatKit.h) — primary weapon, off hand (empty:
//           the primary blocks and parries), 3 items each for X,
//           Y and B, 2 charms — and at the bottom the 8 quick
//           options (Start held). Nothing placed here leaves the
//           inventory: equipment and loadouts only point at items,
//           so one item can sit in several places. In Test Play,
//           the plain equipment list.
//
// Mouse:
//   drag              move or swap items (equipment follows)
//   right drag        move half a stack
//   drag onto equip   equip it there (or set that loadout slot);
//                     drag one away, or right / shift click it,
//                     to clear it
//   shift click       equip / take off
//   click a hotbar    select it (off-hand: in hand / out)
//   1..0 over a slot  swap it with that hotbar slot
//   {drop_item} over a slot  drop one on the ground (Ctrl: the stack)
//   drag out of the windows  drop what's dragged (right drag: half)
//   {interact} or double click over food  eat one
//   click a slot      its card stays, with Eat / Drop buttons (the pad reaches them)
// I or Esc closes; X swaps weapons. Dropping and eating are requests
// (WorldRequest Op::Drop / Op::Eat: done here or on the server), through
// onDrop / onEat, which main.cpp sets.
//
// With a chest open (E on one: world/Chests.h), or a body being
// searched (its pack: game/Container.h), its slots fill the
// left window. Drag between it and your slots; shift click sends
// a stack across (instead of equipping).
class InventoryScreen : public UIScreen {
public:
    explicit InventoryScreen(GLFWwindow* win) : window(win) {}

    // chest: the open chest's contents (null: none), and its name
    void setContext(Player* p, Inventory* chestInv = nullptr, const std::string& chestTitle = "") {
        player = p; chest = chestInv; chestName = chestTitle;
    }

    bool hasBox() const { return chest != nullptr; }          // a chest's open beside it

    // What the pause menu would offer (the left panel's buttons)
    void setPauseContext(bool remoteGame, bool devMenuOk, bool devWorldNow, const std::string& lanNow) {
        remote = remoteGame; devMenuAllowed = devMenuOk; devWorld = devWorldNow; lanLine = lanNow;
    }
    // A line under the buttons for a moment ("world saved")
    void notice(const std::string& text) { noticeText = text; noticeAge = 0.0f; }
    // A drop it wouldn't take: why, in red where the item's name goes
    void refuse(const std::string& text) { refusal = text; refusalAge = 0.0f; }

    // What dropping and eating from here do (main.cpp: a request, done here or on a server)
    std::function<void(uint16_t item, int count, int slot)> onDrop;
    std::function<void(uint16_t item)> onEat;

    void pin(int s) { pinned = s; }          // (a script's click)
    void onEnter() override {
        pinned = -1; lastClick = -1;
        mouseDown = mousePrev = true;      // ignore the opening click
        rightDown = rightPrev = true;
        drag = -1; dragEquip = -1; dragChest = false; dragRef = nullptr;
    }

    ScreenResult update(UIRenderer& ui, float dt) override;

private:
    GLFWwindow* window = nullptr;
    Player*     player = nullptr;
    double mx = 0, my = 0, dragX = 0, dragY = 0;
    uint16_t cardItem = 0;          // the item whose card shows (under the pointer)
    int cardCount = 0;
    bool   mouseDown = false, mousePrev = false, rightDown = false, rightPrev = false;
    bool   remote = false, devMenuAllowed = false, devWorld = false;
    std::string lanLine;                  // our world opened to LAN: its address (PauseMenuScreen::setLan)
    std::string noticeText, refusal;
    float  refusalAge = 99.0f;
    float  noticeAge = 99.0f;
    bool   keyPrev[Inventory::HOTBAR] = {};
    float  slot = 48.0f;
    int    hoverSlot = -1, hoverEquip = -1, hoverChest = -1;
    bool   delPrev = false;
    int    pinned = -1;                 // the slot whose card stays up (a click on it), with its buttons
    float  pinX = 0, pinY = 0;          // where that slot was drawn
    itemcard::Box pinBox;               // and its card (last frame: the pointer over it isn't over the slots)
    int    lastClick = -1;              // for a double click (eat)
    double lastClickAt = 0.0;
    void dropFrom(Inventory& inv, int s, int n);
    void eatFrom(Inventory& inv, int s);
    int    drag = -1, dragEquip = -1;
    // loadout slots (CombatKit): they hold an item id, not an item
    enum RefKind { RefOff, RefButton, RefCharm, RefQuick };
    uint16_t* hoverRef = nullptr;
    uint16_t* dragRef = nullptr;
    RefKind   hoverRefKind = RefButton, dragRefKind = RefButton;
    bool   dragHalf = false, dragChest = false;
    Inventory* chest = nullptr;          // an open chest's contents
    std::string chestName;

    bool hovered(float x, float y, float w, float h) const {
        gNav.add(x, y, w, h);                    // every rectangle asked about: the controller can reach it
        return mx >= x && mx < x + w && my >= y && my < y + h;
    }

    bool button(UIRenderer& ui, const std::string& text, float x, float y, float w, float h);

    // One slot of the player's inventory, or (inChest) of the open chest
    void drawSlot(UIRenderer& ui, const Inventory& inv, int i, float x, float y, bool inChest = false, float size = 0.0f);

    void drawEquip(UIRenderer& ui, const Inventory& inv, int e, float x, float y, float s);

    // ── Loadouts (game/CombatKit.h) ───────────────────────
    static bool refFits(RefKind k, uint16_t id);
    static const char* refName(RefKind k) {
        switch (k) {
        case RefOff: return "an off hand"; case RefCharm: return "a charm slot";
        case RefQuick: return "a quick slot"; default: return "an ability slot";
        }
    }
    static const char* refHint(RefKind k);
    // One loadout slot: the item it names, or 'empty' (a word)
    void refSlot(UIRenderer& ui, uint16_t& id, RefKind kind, float x, float y, float s, const char* empty = nullptr);
    void drawLoadouts(UIRenderer& ui, Inventory& inv, float rx, float py, float rw, float ph);
    // An equipment slot in the loadout layout: a box and, if given,
    // its name under it
    void drawEquipBox(UIRenderer& ui, const Inventory& inv, int e, float x, float y, float s, const char* name);

    // The item's icon (ui/ItemIcon.h: blocks in their textures)
    static void swatch(UIRenderer& ui, const ItemDef& d, float x, float y, float s) {
        drawItemIcon(ui, d, x, y, s);
    }

    static std::string tags(const ItemDef& d);

    static float carried(const Inventory& inv) {
        float kg = 0.0f;
        for (const ItemStack& s : inv.slots) if (!s.empty()) kg += gItems.get(s.itemID).weight * s.count;
        return kg;
    }
};
