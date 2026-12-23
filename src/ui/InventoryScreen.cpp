// InventoryScreen.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "InventoryScreen.h"

auto InventoryScreen::update(UIRenderer& ui, float dt) -> ScreenResult {
        noticeAge += dt; refusalAge += dt;
        if (!player) return ScreenResult::CloseMenu;
        ScreenResult menuResult = ScreenResult::Continue;
        Inventory& inv = player->activeInventory();
        const auto& theme = gResourcePacks.getTheme();
        float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown; rightPrev = rightDown;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        rightDown = gNav.button(window, GLFW_MOUSE_BUTTON_RIGHT);
        bool shift = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                     glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS ||
                     gNav.shift();                     // the pad's X (ui/PadNav.h)

        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);

        // ── Layout ────────────────────────────────────────
        const float gap = 4.0f, pad = 16.0f, sideW = 250.0f, between = 12.0f;
        const bool loadouts = player->mode == GameMode::Survival;      // the kit is the player's own inventory
        const float rightW = loadouts ? 300.0f : sideW;
        slot = std::clamp((sw - sideW - rightW - 2 * between - 2 * pad - 9 * gap - 40.0f) / 10.0f, 30.0f, 52.0f);
        float gridW = 10 * slot + 9 * gap;
        float midW = gridW + 2 * pad;
        float es = std::clamp((sh - 20.0f - 46.0f - 16.0f - 44.0f) / EQUIP_SLOTS - 4.0f, 22.0f, 32.0f);   // equipment slot size
        float needGrid = 52.0f + slot + 22.0f + 4 * slot + 3 * gap + 90.0f;
        float needEquip = 46.0f + EQUIP_SLOTS * (es + 4.0f) + 16.0f + 44.0f;
        float ph = std::min(sh - 20.0f, std::max(needGrid, needEquip));
        float total = sideW + between + midW + between + rightW;
        float x0 = std::max(10.0f, (sw - total) * 0.5f), py = std::max(10.0f, (sh - ph) * 0.5f);
        float lx = x0, mxp = lx + sideW + between, rx = mxp + midW + between;

        hoverSlot = -1; hoverEquip = -1; hoverChest = -1; hoverRef = nullptr;

        // ── Left: an open chest, or the pause menu's buttons ─
        drawPanel(ui, lx, py, sideW, ph);
        bool takeAll = false, storeAll = false;
        if (chest) {
            ui.drawText(chestName, lx + pad, py + 14, theme.title, 2);
            if (chest->showcase) ui.drawText("take: a copy   del: remove", lx + pad, py + 34, theme.accent, 1);   // a showcase
            const int cols = 5;
            float cs = std::min(slot, (sideW - 2 * pad - (cols - 1) * gap) / cols);
            int rows = (Inventory::SLOTS + cols - 1) / cols;
            cs = std::min(cs, (ph - 60.0f - 40.0f - (rows - 1) * gap) / rows);   // room for the buttons below
            // Take all / Store all (your pack: not the hotbar or what's equipped)
            float bw = (sideW - 2 * pad - gap) * 0.5f, bh = 26.0f, by = py + ph - pad - bh;
            bool pressed = mouseDown && !mousePrev;
            const char* names[2] = { "Take all", "Store all" };
            for (int i = 0; i < 2; i++) {
                float bx = lx + pad + i * (bw + gap);
                bool hov = mx >= bx && mx < bx + bw && my >= by && my < by + bh;
                drawButton(ui, names[i], bx, by, hov, 1, bw);
                if (hov && pressed) (i == 0 ? takeAll : storeAll) = true;
            }
            for (int i = 0; i < std::min(chest->capacity, (int)Inventory::SLOTS); i++)   // a pack may be smaller
                drawSlot(ui, *chest, i, lx + pad + (i % cols) * (cs + gap), py + 46 + (i / cols) * (cs + gap), true, cs);
        } else {
            ui.drawText("Menu", lx + pad, py + 14, theme.title, 2);
            if (!noticeText.empty() && noticeAge < 2.5f) ui.drawText(noticeText, lx + pad, py + 36, theme.accent, 1);
            else if (remote && !lanLine.empty()) ui.drawText(lanLine, lx + pad, py + 36, theme.accent, 1);
            else if (remote) ui.drawText("on a server - the world keeps running", lx + pad, py + 36, theme.textDim, 1);
            else ui.drawText("the world keeps running", lx + pad, py + 36, theme.textDim, 1);
            bool pressed = mouseDown && !mousePrev;
            float bw = sideW - 2 * pad, bh = std::min(32.0f, (float)theme.buttonH), by = py + 58.0f;
            for (const PauseButton& b : pauseButtons(remote, devMenuAllowed, devWorld, !lanLine.empty())) {
                if (by + bh > py + ph - pad) break;
                bool hov = mx >= lx + pad && mx < lx + pad + bw && my >= by && my < by + bh;
                drawButton(ui, b.label, lx + pad, by, hov, 1, bw);
                if (hov && pressed && drag < 0 && dragEquip < 0) menuResult = b.result;
                by += bh + 8.0f;
            }
            // the controls here, under the buttons (the device used last;
            // ui/KeyText.h names the buttons)
            const bool padNow = gInput.padLastUsed();
            static const char* PAD[] = {
                "{nudge} / stick: move around",
                "{button:A}: pick, click (a slot: its card, Eat / Drop)",
                "hold {button:A}, move: drag a stack",
                "hold {button:Y}, move: drag half",
                "{button:X}: equip / take off",
                "{button:B}: back to the game",
                "{inventory}: close",
            };
            static const char* KEYS[] = {
                "drag: move a stack",
                "right drag: half a stack",
                "shift click: equip / take off",
                "click: its card (Eat / Drop); hotbar: hold it",
                "{drop_item} on a slot: drop one (Ctrl: all)",
                "drag out of the windows: drop it",
                "{interact} or double click food: eat",
                "1 - 0 on a slot: to the hotbar",
                "{swap_weapon}: swap weapons",
                "{inventory} or {pause}: close",
            };
            const int nPad = (int)(sizeof(PAD) / sizeof(PAD[0])), nKeys = (int)(sizeof(KEYS) / sizeof(KEYS[0]));
            const int nLines = padNow ? nPad : nKeys;
            const float lh = padNow ? 24.0f : 17.0f;
            float cy = std::max(by + 14.0f, py + ph - pad - nLines * lh - 18.0f);
            if (cy + 18.0f + nLines * lh <= py + ph) {
                ui.drawText("Controls", lx + pad, cy, theme.title, 1);
                cy += 18.0f + (padNow ? 6.0f : 0.0f);
                for (int i = 0; i < nLines; i++, cy += lh)
                    keytext::draw(ui, padNow ? PAD[i] : KEYS[i], lx + pad, cy, theme.text, 1, theme.accent);
            }
        }

        // ── Middle: the slots ─────────────────────────────
        drawPanel(ui, mxp, py, midW, ph);
        ui.drawText(player->mode == GameMode::Survival ? "Inventory" : "Inventory - Test Play", mxp + pad, py + 14, theme.title, 2);
        float gx = mxp + pad, gy = py + 52;
        ui.drawText("off-hand", gx, gy - 12, theme.textDim, 1);
        ui.drawText("hotbar", gx + 2 * (slot + gap) + 8, gy - 12, theme.textDim, 1);
        for (int i = 0; i < Inventory::HOTBAR; i++) {
            float sx = gx + i * (slot + gap) + (i >= Inventory::OFFHAND ? 0.0f : 0.0f);
            drawSlot(ui, inv, i, sx, gy);
        }
        float py2 = gy + slot + 22;
        ui.drawText("pack", gx, py2 - 12, theme.textDim, 1);
        for (int i = Inventory::HOTBAR; i < Inventory::SLOTS; i++) {
            int k = i - Inventory::HOTBAR;
            drawSlot(ui, inv, i, gx + (k % 10) * (slot + gap), py2 + (k / 10) * (slot + gap));
        }
        float infoY = py2 + 4 * (slot + gap) + 8;

        // ── Right: equipment ──────────────────────────────
        drawPanel(ui, rx, py, rightW, ph);
        ui.drawText("Equipment", rx + pad, py + 14, theme.title, 2);
        if (loadouts) drawLoadouts(ui, inv, rx, py, rightW, ph);
        else {
            float ey = py + 46, rowH = es + 4;
            for (int e = 0; e < EQUIP_SLOTS; e++) {
                if (e == EQUIP_WORN_FIRST || e == (int)EquipSlot::Ring1) ey += 8;     // groups
                drawEquip(ui, inv, e, rx + pad, ey, es);
                ey += rowH;
            }
            if (button(ui, keytext::plain("Swap weapons  {swap_weapon}"), rx + pad, ey + 6, rightW - 2 * pad, 26)) inv.swapWeapons();
        }

        // the pinned card covers the slots under it
        if (pinned >= 0 && (inv.slots[pinned].empty() || chest)) pinned = -1;
        const bool overPin = pinned >= 0 && mx >= pinBox.x && mx < pinBox.x + pinBox.w && my >= pinBox.y && my < pinBox.y + pinBox.h;
        if (overPin) { hoverSlot = hoverChest = hoverEquip = -1; hoverRef = nullptr; }

        // ── Info line: what's under the mouse ─────────────
        const ItemStack* hs = nullptr;
        int hsEquip = -1;
        cardItem = 0; cardCount = 0;
        if (hoverSlot >= 0 && !inv.slots[hoverSlot].empty()) { hs = &inv.slots[hoverSlot]; hsEquip = inv.equippedAs(hoverSlot); }
        if (hoverEquip >= 0 && !inv.equipped((EquipSlot)hoverEquip).empty()) { hs = &inv.equipped((EquipSlot)hoverEquip); hsEquip = hoverEquip; }
        if (hoverChest >= 0 && !chest->slots[hoverChest].empty()) hs = &chest->slots[hoverChest];
        if (hoverRef && *hoverRef) { int k = inv.find(*hoverRef); if (k >= 0) hs = &inv.slots[k]; }
        if (!refusal.empty() && refusalAge < 3.0f && drag < 0 && !dragRef) {
            static const float RED[4] = { 235, 90, 70, 255 };
            ui.drawText(refusal, gx, infoY + 6, RED, 1);
        } else if (hoverRef && !*hoverRef && drag < 0 && !dragRef) {
            ui.drawText(refHint(hoverRefKind), gx, infoY, theme.textHover, 2);
            hs = nullptr;
        } else if (hs && drag < 0 && dragEquip < 0 && !dragRef) {
            cardItem = hs->itemID; cardCount = hs->count;
            const ItemDef& d = gItems.get(hs->itemID);
            std::string t = d.displayName;
            if (hs->count > 1) t += "  x" + std::to_string(hs->count);
            ui.drawText(t, gx, infoY, theme.textHover, 2);
            std::string s2 = tags(d);
            if (hsEquip >= 0) s2 += "   equipped: " + std::string(equipSlotName((EquipSlot)hsEquip));
            ui.drawText(CombatKit::itemKind(hs->itemID), gx + ui.textWidth(t, 2) + 14, infoY + 6, theme.accent, 1);   // what it is, where it goes
            ui.drawText(s2, gx, infoY + 22, theme.textDim, 1);
        } else {
            if (gInput.padLastUsed())      // (ui/PadNav.h: A holds like the mouse button, X shift clicks, Y right drags)
                keytext::draw(ui, chest ? "hold {button:A} and move: move   {button:X}: send across   hold {button:Y}: half   {button:B}: close"
                                        : "hold {button:A} and move: move   {button:X}: equip   hold {button:Y}: half   {button:B}: resume",
                              gx, infoY + 6, theme.textDim, 1, theme.accent);
            else ui.drawText(chest ? "drag to move   shift click: send across   right drag: half"
                                   : "drag to move   shift click: equip   right drag: half", gx, infoY + 6, theme.textDim, 1);
            char w[64];
            std::snprintf(w, sizeof(w), "carrying %.1f kg", carried(inv));
            ui.drawText(w, gx, infoY + 22, theme.textDim, 1);
        }

        if (chest && takeAll)
            for (int i = 0; i < chest->capacity; i++) if (!chest->slots[i].empty()) Inventory::sendAcross(*chest, i, inv);
        if (chest && storeAll)
            for (int i = Inventory::HOTBAR; i < Inventory::SLOTS; i++)
                if (!inv.slots[i].empty() && !inv.isEquipped(i)) Inventory::sendAcross(inv, i, *chest);
        // Delete over a showcase slot: off the shelf
        bool del = glfwGetKey(window, GLFW_KEY_DELETE) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_BACKSPACE) == GLFW_PRESS;
        if (del && !delPrev && chest && chest->showcase && hoverChest >= 0) chest->slots[hoverChest].clear();
        delPrev = del;

        // ── Mouse ─────────────────────────────────────────
        bool press = mouseDown && !mousePrev, rpress = rightDown && !rightPrev;
        bool release = !mouseDown && mousePrev, rrelease = !rightDown && rightPrev;
        const float allW = sideW + between + midW + between + rightW;
        const bool outside = mx < x0 || mx >= x0 + allW || my < py || my >= py + ph;   // off every window
        if (press && !overPin && hoverSlot < 0) pinned = -1;                          // a click elsewhere: the card goes
        if ((press || rpress) && drag < 0 && dragEquip < 0 && !dragRef) {
            if (hoverChest >= 0 && !chest->slots[hoverChest].empty()) {
                if (shift && press) Inventory::sendAcross(*chest, hoverChest, inv);
                else { drag = hoverChest; dragChest = true; dragHalf = rpress; dragX = mx; dragY = my; }
            } else if (hoverSlot >= 0 && !inv.slots[hoverSlot].empty()) {
                if (shift && press) { if (chest) Inventory::sendAcross(inv, hoverSlot, *chest); else inv.toggleEquip(hoverSlot); }
                else { drag = hoverSlot; dragChest = false; dragHalf = rpress; dragX = mx; dragY = my; }
            } else if (hoverRef && *hoverRef) {
                if (rpress || shift) *hoverRef = 0;          // right / shift click: clear it
                else { dragRef = hoverRef; dragRefKind = hoverRefKind; dragX = mx; dragY = my; }
            } else if (hoverEquip >= 0 && !inv.equipped((EquipSlot)hoverEquip).empty()) {
                if (shift && press) inv.unequip((EquipSlot)hoverEquip);
                else { dragEquip = hoverEquip; dragX = mx; dragY = my; }
            } else if (press && hoverSlot >= 0 && hoverSlot < Inventory::HOTBAR) {
                inv.pressHotbarKey(hoverSlot);              // empty hotbar slot: select it
            }
        }
        if (drag >= 0 && ((dragHalf && rrelease) || (!dragHalf && release))) {
            bool moved = std::abs(mx - dragX) + std::abs(my - dragY) > 4.0;
            Inventory& from = dragChest ? *chest : inv;
            if (hoverSlot >= 0 && (dragChest || hoverSlot != drag)) Inventory::moveAcross(from, drag, inv, hoverSlot, dragHalf);
            else if (hoverChest >= 0 && (!dragChest || hoverChest != drag)) Inventory::moveAcross(from, drag, *chest, hoverChest, dragHalf);
            else if (hoverEquip >= 0 && !dragChest) {
                if (!Inventory::fits(inv.slots[drag].itemID, (EquipSlot)hoverEquip))
                    refuse(CombatKit::whyNot(inv.slots[drag].itemID, equipSlotName((EquipSlot)hoverEquip)));
                inv.equipFrom(drag, (EquipSlot)hoverEquip);
            }
            else if (hoverRef && !dragChest && refFits(hoverRefKind, inv.slots[drag].itemID)) *hoverRef = inv.slots[drag].itemID;
            else if (hoverRef && !dragChest) refuse(CombatKit::whyNot(inv.slots[drag].itemID, refName(hoverRefKind)));
            else if (!moved && !dragChest && hoverSlot == drag && !dragHalf) {
                if (drag < Inventory::HOTBAR) inv.pressHotbarKey(drag);
                const double now = glfwGetTime();
                if (lastClick == drag && now - lastClickAt < 0.35 && gItems.get(inv.slots[drag].itemID).food()) {
                    eatFrom(inv, drag);                      // a double click on food: eat one
                    lastClick = -1;
                } else {
                    pinned = pinned == drag ? -1 : drag;     // a click: its card stays, with its buttons
                    lastClick = drag; lastClickAt = now;
                }
            }
            else if (moved && outside && !dragChest && !inv.slots[drag].empty()) {
                const int n = inv.slots[drag].count;          // dragged off the windows: dropped
                dropFrom(inv, drag, dragHalf ? (n + 1) / 2 : n);
            }
            drag = -1; dragChest = false;
        }
        if (dragEquip >= 0 && release) {
            int s = inv.equip[dragEquip];
            if (hoverEquip >= 0 && hoverEquip != dragEquip) {
                // to another equipment slot it fits (weapon 1 <-> 2, ring <-> ring)
                int other = inv.equip[hoverEquip];
                if (s >= 0 && Inventory::fits(inv.slots[s].itemID, (EquipSlot)hoverEquip)) {
                    inv.equip[hoverEquip] = s;
                    inv.equip[dragEquip] = (other >= 0 && Inventory::fits(inv.slots[other].itemID, (EquipSlot)dragEquip)) ? other : -1;
                }
            } else if (hoverEquip < 0) {
                inv.unequip((EquipSlot)dragEquip);           // dragged away: take it off
            }
            dragEquip = -1;
        }
        // a loadout slot dragged: onto another (swap, if each fits
        // the other's place), or away (cleared)
        if (dragRef && release) {
            uint16_t mine = *dragRef;
            if (hoverRef && hoverRef != dragRef) {
                uint16_t theirs = *hoverRef;
                if (refFits(hoverRefKind, mine) && (!theirs || refFits(dragRefKind, theirs))) { *hoverRef = mine; *dragRef = theirs; }
                else if (!refFits(hoverRefKind, mine)) refuse(CombatKit::whyNot(mine, refName(hoverRefKind)));
            } else if (!hoverRef) *dragRef = 0;
            dragRef = nullptr;
        }

        // 1..0 over a slot (yours or the chest's): swap it with that hotbar slot
        if ((hoverSlot >= 0 || hoverChest >= 0) && drag < 0) {
            for (int k = 0; k < Inventory::HOTBAR; k++) {
                int key = k == 9 ? GLFW_KEY_0 : GLFW_KEY_1 + k;
                bool down = glfwGetKey(window, key) == GLFW_PRESS;
                if (down && !keyPrev[k]) {
                    if (hoverChest >= 0) Inventory::moveAcross(*chest, hoverChest, inv, k);
                    else if (hoverSlot != k) inv.move(hoverSlot, k);
                }
                keyPrev[k] = down;
            }
        } else {
            for (int k = 0; k < Inventory::HOTBAR; k++)
                keyPrev[k] = glfwGetKey(window, k == 9 ? GLFW_KEY_0 : GLFW_KEY_1 + k) == GLFW_PRESS;
        }

        // {drop_item} over a slot: one on the ground (Ctrl: the stack); {interact} over food: eat one
        if (hoverSlot >= 0 && drag < 0 && dragEquip < 0 && !dragRef && !inv.slots[hoverSlot].empty()) {
            const bool ctrl = glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS;
            if (gInput.isPressed(InputAction::DropItem)) dropFrom(inv, hoverSlot, ctrl ? inv.slots[hoverSlot].count : 1);
            else if (gInput.isPressed(InputAction::Interact) && gItems.get(inv.slots[hoverSlot].itemID).food()) eatFrom(inv, hoverSlot);
        }

        // the dragged item follows the mouse
        int dragging = drag >= 0 ? drag : (dragEquip >= 0 ? inv.equip[dragEquip] : (dragRef ? inv.find(*dragRef) : -1));
        const Inventory& dragInv = (drag >= 0 && dragChest) ? *chest : inv;
        if (dragging >= 0 && !dragInv.slots[dragging].empty())
            swatch(ui, gItems.get(dragInv.slots[dragging].itemID), (float)mx - slot * 0.35f, (float)my - slot * 0.35f, slot * 0.7f);
        // what's under the pointer: its card (ui/ItemCard.h), not while dragging
        else if (cardItem && !overPin && hoverSlot != pinned) itemcard::draw(ui, cardItem, (float)mx, (float)my, cardCount);
        // a clicked slot's card stays beside it, with what can be done with the item
        if (pinned >= 0 && drag < 0 && !inv.slots[pinned].empty()) {
            const ItemStack& s = inv.slots[pinned];
            const bool food = gItems.get(s.itemID).food();
            const float bh = 26.0f, bgap = 8.0f;
            pinBox = itemcard::draw(ui, s.itemID, pinX + slot * 0.5f, pinY + slot * 0.5f, s.count, bh + 10.0f);
            std::vector<std::pair<std::string, int>> acts;        // label, what: 0 eat, 1 drop one, 2 drop all
            if (food) acts.push_back({ "Eat", 0 });
            if (s.count > 1) { acts.push_back({ "Drop one", 1 }); acts.push_back({ "Drop all", 2 }); }
            else acts.push_back({ "Drop", 2 });
            float bx = pinBox.x + 12.0f;
            const float by2 = pinBox.y + pinBox.h - 12.0f - bh;
            const int slotNow = pinned;
            for (const auto& [label, what] : acts) {
                const float bw = (float)ui.textWidth(label, 1) + 28.0f;
                if (button(ui, label, bx, by2, bw, bh)) {
                    if (what == 0) eatFrom(inv, slotNow);
                    else dropFrom(inv, slotNow, what == 1 ? 1 : inv.slots[slotNow].count);
                }
                bx += bw + bgap;
            }
        } else pinBox = itemcard::Box();

        ui.end();
        return menuResult;          // a pause button, or Continue
    }

auto InventoryScreen::dropFrom(Inventory& inv, int s, int n) -> void {
        if (!Inventory::valid(s) || inv.slots[s].empty() || n <= 0 || !onDrop) return;
        onDrop(inv.slots[s].itemID, std::min<int>(n, inv.slots[s].count), s);
    }

auto InventoryScreen::eatFrom(Inventory& inv, int s) -> void {
        if (!Inventory::valid(s) || inv.slots[s].empty() || !onEat) return;
        if (gItems.get(inv.slots[s].itemID).food()) onEat(inv.slots[s].itemID);
    }

auto InventoryScreen::button(UIRenderer& ui, const std::string& text, float x, float y, float w, float h) -> bool {
        const auto& theme = gResourcePacks.getTheme();
        bool hov = hovered(x, y, w, h);
        ui.drawRect(x, y, w, h, hov ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(x, y, w, h, theme.buttonBorder, 1.0f);
        ui.drawTextCentered(text, x, y, w, h, hov ? theme.textHover : theme.text, 1);
        return hov && mouseDown && !mousePrev;
    }

auto InventoryScreen::drawSlot(UIRenderer& ui, const Inventory& inv, int i, float x, float y, bool inChest, float size) -> void {
        const auto& theme = gResourcePacks.getTheme();
        float sz = size > 0.0f ? size : slot;
        bool hov = hovered(x, y, sz, sz);
        if (hov) (inChest ? hoverChest : hoverSlot) = i;
        if (!inChest && i == pinned) { pinX = x; pinY = y; }
        const ItemStack& s = inv.slots[i];
        bool sel = !inChest && (i == inv.selected || i == inv.offhand);
        bool off = !inChest && i < Inventory::OFFHAND;
        bool eq = !inChest && !s.empty() && inv.isEquipped(i);
        bool fromHere = drag == i && dragChest == inChest;
        float tint[4] = { theme.bg[0], theme.bg[1], theme.bg[2], theme.bg[3] };
        if (off) { tint[0] *= 0.8f; tint[1] *= 0.9f; tint[2] = std::min(255.0f, tint[2] * 1.4f + 10.0f); }
        ui.drawRect(x, y, sz, sz, hov ? theme.bgHover : tint);
        ui.drawBorder(x, y, sz, sz, sel ? theme.textHover : (eq ? theme.accent : theme.border), sel ? 3.0f : (eq ? 2.0f : 1.0f));
        if (!s.empty() && !fromHere) {
            const ItemDef& d = gItems.get(s.itemID);
            float m = sz * 0.18f;
            swatch(ui, d, x + m, y + m, sz - 2 * m);
            if (s.count > 1 && !inv.infinite) {
                std::string c = std::to_string(s.count);
                ui.drawText(c, x + sz - 3 - ui.textWidth(c, 1), y + sz - 11, theme.textHover, 1);
            }
            if (eq) ui.drawText("E", x + 3, y + sz - 11, theme.accent, 1);
        }
        if (!inChest && i < Inventory::HOTBAR) {
            char num[2] = { (char)(i == 9 ? '0' : '1' + i), 0 };
            ui.drawText(num, x + 3, y + 3, sel ? theme.textHover : theme.textDim, 1);
        }
    }

auto InventoryScreen::drawEquip(UIRenderer& ui, const Inventory& inv, int e, float x, float y, float s) -> void {
        const auto& theme = gResourcePacks.getTheme();
        bool hov = hovered(x, y, 220.0f, s);
        if (hov) hoverEquip = e;
        const ItemStack& st = inv.equipped((EquipSlot)e);
        bool active = (e == (int)EquipSlot::Weapon1 || e == (int)EquipSlot::Weapon2) && e == (int)inv.weaponSlot();
        // would the dragged item fit here
        int dragging = drag >= 0 ? drag : -1;
        bool fits = dragging >= 0 && !inv.slots[dragging].empty() && Inventory::fits(inv.slots[dragging].itemID, (EquipSlot)e);
        ui.drawRect(x, y, s, s, hov ? theme.bgHover : theme.bg);
        ui.drawBorder(x, y, s, s, fits ? theme.textHover : (active ? theme.accent : theme.border), fits || active ? 2.0f : 1.0f);
        if (!st.empty() && dragEquip != e) swatch(ui, gItems.get(st.itemID), x + 4, y + 4, s - 8);
        std::string label = equipSlotName((EquipSlot)e);
        if (active) label += "  - drawn";
        ui.drawText(label, x + s + 8, y + 2, active ? theme.accent : theme.textDim, 1);
        std::string item = st.empty() ? (e >= (int)EquipSlot::Ring1 ? "empty - none yet" : "empty")
                                      : gItems.get(st.itemID).displayName;
        ui.drawText(item.size() > 22 ? item.substr(0, 21) + "." : item, x + s + 8, y + s - 12,
                    st.empty() ? theme.textDim : theme.text, 1);
    }

auto InventoryScreen::refFits(RefKind k, uint16_t id) -> bool {
        if (!id) return false;
        switch (k) {
        case RefOff:   return CombatKit::fitsOff(id);
        case RefCharm: return CombatKit::fitsCharm(id);
        default:       return CombatKit::fitsButton(id);
        }
    }

auto InventoryScreen::refHint(RefKind k) -> const char* {
        switch (k) {
        case RefOff:    return "Off hand: shield, weapon, spellbook";
        case RefCharm:  return "Charm slot: equip a charm";
        case RefQuick:  return "Quick slot: spellbooks";
        default:        return "Ability slot: spellbooks";
        }
    }

auto InventoryScreen::refSlot(UIRenderer& ui, uint16_t& id, RefKind kind, float x, float y, float s, const char* empty) -> void {
        const auto& theme = gResourcePacks.getTheme();
        bool hov = hovered(x, y, s, s);
        if (hov) { hoverRef = &id; hoverRefKind = kind; }
        int dragging = drag >= 0 && !dragChest ? drag : -1;
        uint16_t dragId = dragging >= 0 ? player->activeInventory().slots[dragging].itemID : (dragRef ? *dragRef : 0);
        bool fits = dragId && refFits(kind, dragId);
        ui.drawRect(x, y, s, s, hov ? theme.bgHover : theme.bg);
        ui.drawBorder(x, y, s, s, fits ? theme.textHover : theme.border, fits ? 2.0f : 1.0f);
        if (id && dragRef != &id) swatch(ui, gItems.get(id), x + 3, y + 3, s - 6);
        else if (!id && empty) {
            float w = (float)ui.textWidth(empty, 1);
            ui.drawText(empty, x + (s - w) * 0.5f, y + (s - 8) * 0.5f, theme.textDim, 1);
        }
    }

auto InventoryScreen::drawLoadouts(UIRenderer& ui, Inventory& inv, float rx, float py, float rw, float ph) -> void {
        const auto& theme = gResourcePacks.getTheme();
        CombatKit& kit = player->kit;
        kit.tidy(inv);
        const float pad = 16.0f, g = 3.0f;
        const float labelW = 64.0f;
        float colW = (rw - 2 * pad - labelW - 12.0f) * 0.5f;
        float ks = std::clamp((colW - 2 * g) / 3.0f, 20.0f, 30.0f);
        // the height it needs, shrunk to fit
        float need = 46 + (ks + 8) + (ks * 0.7f + 14) + 16 + 6 * (ks + 6) + 14 + 13 + (ks + 14) + 14 + 2 * (ks + 18) + 10;
        if (need > ph) ks = std::max(18.0f, ks - (need - ph) / 10.0f);
        float x0 = rx + pad, y = py + 44;
        auto label = [&](const std::string& t, float yy, float h) { ui.drawText(t, x0, yy + (h - 8) * 0.5f, theme.textDim, 1); };

        // armour and amulet
        drawEquipBox(ui, inv, (int)EquipSlot::Torso, x0, y, ks, "Armour");
        drawEquipBox(ui, inv, (int)EquipSlot::Amulet, x0 + rw * 0.5f - pad, y, ks, "Amulet");
        y += ks + 8;
        // the other worn gear, small
        {
            float ss = ks * 0.7f;
            label("worn", y, ss);
            const int other[] = { (int)EquipSlot::Head, (int)EquipSlot::Hands, (int)EquipSlot::Legs, (int)EquipSlot::Feet,
                                  (int)EquipSlot::Back, (int)EquipSlot::Ring1, (int)EquipSlot::Ring2 };
            for (int i = 0; i < 7; i++) drawEquipBox(ui, inv, other[i], x0 + labelW - 24 + i * (ss + g), y, ss, nullptr);
            y += ss + 14;
        }

        // the two loadouts, side by side
        float cx[2] = { x0 + labelW, x0 + labelW + colW + 12.0f };
        for (int k = 0; k < 2; k++) {
            bool inHand = inv.activeWeapon == k;
            std::string h = "Loadout " + std::to_string(k + 1) + (inHand ? " *" : "");
            ui.drawText(h, cx[k], y, inHand ? theme.accent : theme.text, 1);
        }
        y += 16;
        // the weapon slot: the Weapon 1 / 2 equipment slots
        label("Weapon", y, ks);
        for (int k = 0; k < 2; k++) drawEquipBox(ui, inv, k == 0 ? (int)EquipSlot::Weapon1 : (int)EquipSlot::Weapon2, cx[k], y, ks, nullptr);
        y += ks + 6;
        // off hand: empty means the primary blocks and parries
        label("Off hand", y, ks);
        bool anyEmpty = false;
        for (int k = 0; k < 2; k++) {
            refSlot(ui, kit.sets[k].off, RefOff, cx[k], y, ks);
            anyEmpty = anyEmpty || !kit.sets[k].off;
        }
        y += ks + 2;
        if (anyEmpty) { ui.drawText("empty: block and parry", cx[0], y, theme.textDim, 1); }
        y += 12;
        ui.drawText("Ability slots", x0, y, theme.text, 1);   // (CombatKit::fitsAbility: spellbooks, things with a cast)
        y += 13;
        // the pad's button, or (keyboard last used) the keys: use / next
        const bool padNames = gInput.padLastUsed();
        auto key = [](InputAction a) { return InputManager::bindingLabel(gInput.getBinding(a)); };
        const char* names[3] = { "X", "Y", "B" };
        for (int b = 0; b < 3; b++) {
            InputAction use = (InputAction)((int)InputAction::UseSlotX + b), next = (InputAction)((int)InputAction::CycleSlotX + b);
            // pad: the use and next buttons' pictures (ui/PadGlyphs.h)
            int pu = padglyph::buttonFor(use, pad::Layer::Combat), pn = padglyph::buttonFor(next, pad::Layer::Combat);
            if (padNames && pu >= 0 && padglyph::draw(ui, pu, x0, y + (ks - 22) * 0.5f, 22.0f)) {
                if (pn >= 0) padglyph::draw(ui, pn, x0 + 24, y + (ks - 22) * 0.5f, 22.0f);
            } else
                label(padNames ? std::string(names[b]) : key(use) + " " + key(next), y, ks);
            for (int k = 0; k < 2; k++)
                for (int i = 0; i < CombatKit::PER_SLOT; i++)
                    refSlot(ui, kit.sets[k].slots[b][i], RefButton, cx[k] + i * (ks + g), y, ks);
            y += ks + 6;
        }
        label("Charms", y, ks);
        for (int k = 0; k < 2; k++)
            for (int i = 0; i < CombatKit::CHARMS; i++) refSlot(ui, kit.sets[k].charms[i], RefCharm, cx[k] + i * (ks + g), y, ks);
        y += ks + 14;

        // the 8 quick options (Start held), the pad's buttons as names
        if (padNames) {
            ui.drawText("Quick - hold", x0, y, theme.text, 1);
            padglyph::draw(ui, pad::quickButton(), x0 + ui.textWidth("Quick - hold ", 1), y - 5, 18.0f);
        } else ui.drawText("Quick - hold " + key(InputAction::QuickLayer), x0, y, theme.text, 1);
        y += 14;
        const char* padQn[8] = { "Left", "Up", "Right", "Down", "X", "Y", "B", "A" };
        std::string keyQn[8];
        for (int i = 0; i < 8; i++) keyQn[i] = key((InputAction)((int)InputAction::ToolbarSlot1 + i));
        float cell = (rw - 2 * pad) / 4.0f, qs = ks;
        for (int i = 0; i < CombatKit::QUICK; i++) {
            float qx = x0 + (i % 4) * cell + (cell - qs) * 0.5f, qy = y + (i / 4) * (qs + 18);
            int qb = padNames ? pad::buttonOf((InputAction)((int)InputAction::ToolbarSlot1 + i), pad::Layer::Quick) : -1;
            if (qb >= 0 && padglyph::draw(ui, qb, qx + (qs - 20.0f) * 0.5f, qy - 8, 20.0f)) {}   // the button's picture, above
            else {
                std::string qn = padNames ? std::string(padQn[i]) : keyQn[i];
                ui.drawText(qn, qx + (qs - ui.textWidth(qn, 1)) * 0.5f, qy, theme.textDim, 1);   // the button, above
            }
            refSlot(ui, kit.quick[i], RefQuick, qx, qy + 11, qs);
        }
    }

auto InventoryScreen::drawEquipBox(UIRenderer& ui, const Inventory& inv, int e, float x, float y, float s, const char* name) -> void {
        const auto& theme = gResourcePacks.getTheme();
        bool hov = hovered(x, y, s, s);
        if (hov) hoverEquip = e;
        const ItemStack& st = inv.equipped((EquipSlot)e);
        bool fits = drag >= 0 && !dragChest && !inv.slots[drag].empty() && Inventory::fits(inv.slots[drag].itemID, (EquipSlot)e);
        ui.drawRect(x, y, s, s, hov ? theme.bgHover : theme.bg);
        ui.drawBorder(x, y, s, s, fits ? theme.textHover : theme.border, fits ? 2.0f : 1.0f);
        if (!st.empty() && dragEquip != e) swatch(ui, gItems.get(st.itemID), x + 3, y + 3, s - 6);
        if (name) {
            ui.drawText(name, x + s + 6, y + 2, theme.textDim, 1);
            std::string item = st.empty() ? "empty" : gItems.get(st.itemID).displayName;
            const float room = 82.0f;                      // to the next box
            while (item.size() > 2 && ui.textWidth(item, 1) > room) item = item.substr(0, item.size() - 2) + ".";
            ui.drawText(item, x + s + 6, y + s - 11, st.empty() ? theme.textDim : theme.text, 1);
        }
    }

auto InventoryScreen::tags(const ItemDef& d) -> std::string {
        std::string t;
        auto add = [&](bool on, const std::string& n) { if (on) { if (!t.empty()) t += ", "; t += n; } };
        add(d.is(IC_BLOCK), "block"); add(d.is(IC_TOOL), "tool"); add(d.is(IC_WEAPON), "weapon");
        add(d.is(IC_SPELLBOOK), "spellbook: casts it from a combat slot");
        add(d.shield, "shield: in a loadout's off hand, guards");
        add(d.is(IC_DEV), "dev"); add(d.is(IC_WORN), std::string("worn: ") + wornSlotKey((WornSlot)d.worn));
        add(!d.accessory.empty(), d.accessory);
        char b[48];
        if (d.canFight()) { std::snprintf(b, sizeof(b), "damage %.0f", d.damage); add(true, b); }
        if (d.canFight() && !d.is(IC_WEAPON)) add(true, "fights when equipped");
        if (d.weight > 0.0f) { std::snprintf(b, sizeof(b), "%.1f kg", d.weight); add(true, b); }
        return t;
    }
