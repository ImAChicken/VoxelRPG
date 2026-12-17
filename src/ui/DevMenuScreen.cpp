// DevMenuScreen.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "DevMenuScreen.h"

DevMenuScreen::DevMenuScreen(GLFWwindow* win) : window(win) {
        for (const devmenu::ItemPage& pg : devmenu::itemPages())     // (game/DevMenuPages.h)
            addPage(pg.title, [this, &pg](UIRenderer& ui, const PageArea& a) { drawItemGrid(ui, a, devmenu::itemsOn(pg)); });
        addPage("Structures", [this](UIRenderer& ui, const PageArea& a) {
            drawStructures(ui, a);
        });
    }

auto DevMenuScreen::update(UIRenderer& ui, float dt) -> ScreenResult {
        (void)dt;
        if (!player || !dev) return ScreenResult::CloseMenu;
        const auto& theme = gResourcePacks.getTheme();
        float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        pollMouse();
        hoverText.clear();
        hoverHint.clear();

        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);

        float pw = std::min(1060.0f, sw - 40.0f);
        float ph = std::min(640.0f,  sh - 40.0f);
        float px = (sw - pw) * 0.5f, py = (sh - ph) * 0.5f;
        drawPanel(ui, px, py, pw, ph);
        // ── Tabs ──────────────────────────────────────────
        // The title goes when the tabs need the whole row
        float tabsW = 0.0f;
        for (const Page& pg : pages) tabsW += (float)ui.textWidth(pg.title, 2) + 30.0f;
        bool titleFits = tabsW < pw - 186.0f;
        if (titleFits) ui.drawText("Dev Menu", px + 16, py + 14, theme.title, 2);
        float tx = px + (titleFits ? 170.0f : 16.0f), ty = py + 8;
        for (size_t i = 0; i < pages.size(); i++) {      // (more than a row: they wrap, and the rest moves down)
            float w = (float)ui.textWidth(pages[i].title, 2) + 24.0f;
            if (tx + w > px + pw - 16.0f && tx > px + 16.0f) { tx = px + 16.0f; ty += 36.0f; }
            bool on = (i == current), hov = hovered(tx, ty, w, 30);
            ui.drawRect(tx, ty, w, 30,
                        on ? theme.buttonBgHover : (hov ? theme.bgHover : theme.buttonBg));
            ui.drawBorder(tx, ty, w, 30, on ? theme.accent : theme.buttonBorder,
                          on ? 2.0f : 1.0f);
            ui.drawTextCentered(pages[i].title, tx, ty, w, 30,
                                on ? theme.textHover : theme.text, 2);
            if (hov && clicked()) { current = i; scroll = 0.0f; }
            tx += w + 6.0f;
        }
        const float tabRows = ty - (py + 8);           // extra rows' height

        // ── Which inventory receives items ────────────────
        float gy = py + 50.0f + tabRows;
        ui.drawText("Giving to:", px + 16, gy + 8, theme.textDim, 2);
        toggle(ui, "Dev inventory",    px + 190, gy, !giveToPlayer, false);
        toggle(ui, "Player inventory", px + 486, gy,  giveToPlayer, true);
        char mat[96];
        std::snprintf(mat, sizeof(mat), "Material: %s",
                      DevTools::blockName(dev->material).c_str());
        ui.drawText(mat, px + pw - 16 - ui.textWidth(mat, 2), gy + 8,
                    theme.accent, 2);

        // ── Current page ──────────────────────────────────
        PageArea area { px + 16, py + 92 + tabRows, pw - 32, ph - 92 - 120 - tabRows };
        if (current < pages.size()) pages[current].draw(ui, area);

        // ── Toolbar of the receiving inventory ────────────
        drawToolbar(ui, px + 16, py + ph - 110, pw - 32);

        // ── Back ──────────────────────────────────────────
        float bw = (float)theme.buttonW, bh = (float)theme.buttonH;
        float bx = px + pw - bw - 16, by = py + ph - bh - 12;
        bool backHov = hovered(bx, by, bw, bh);
        drawButton(ui, "Back", bx, by, backHov);
        ScreenResult result = ScreenResult::Continue;
        if (backHov && clicked()) result = ScreenResult::CloseMenu;

        // ── Hover description, beside the toolbar title ───
        float hx = px + 16 + ui.textWidth("Player inventory", 2) + 32;
        if (!hoverText.empty())
            ui.drawText(hoverText, hx, py + ph - 116, theme.textHover, 2);
        if (!hoverHint.empty())
            ui.drawText(hoverHint, hx, py + ph - 97, theme.textDim, 1);

        ui.end();
        return result;
    }

auto DevMenuScreen::pollMouse() -> void {
        mousePrev = mousePressed;
        rightPrev = rightPressed;
        gNav.cursor(window, &mx, &my);
        mousePressed = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        rightPressed = gNav.button(window, GLFW_MOUSE_BUTTON_RIGHT);
    }

auto DevMenuScreen::toggle(UIRenderer& ui, const std::string& label, float x, float y,
                bool on, bool toPlayer) -> void {
        const auto& theme = gResourcePacks.getTheme();
        float w = 288.0f, h = 30.0f;
        bool hov = hovered(x, y, w, h);
        ui.drawRect(x, y, w, h, on ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(x, y, w, h, on ? theme.accent : theme.buttonBorder,
                      on ? 2.0f : 1.0f);
        ui.drawTextCentered(label, x, y, w, h, on ? theme.textHover : theme.text, 2);
        if (hov && clicked()) giveToPlayer = toPlayer;
    }

auto DevMenuScreen::drawItemGrid(UIRenderer& ui, const PageArea& a,
                      const std::vector<uint16_t>& ids) -> void {
        const auto& theme = gResourcePacks.getTheme();
        const float tileW = 248.0f, tileH = 36.0f, gap = 6.0f;
        int cols = std::max(1, (int)((a.w + gap) / (tileW + gap)));
        int rows = ((int)ids.size() + cols - 1) / cols;
        float contentH = rows * (tileH + gap);

        // Mouse wheel scrolls a long page
        gNav.scrollArea(a.x, a.y, a.w, a.h);           // the pad scrolls it (ui/PadNav.h)
        if (mx >= a.x && mx <= a.x + a.w && my >= a.y && my <= a.y + a.h) {   // (not hovered(): that makes it a button for the pad)
            scroll -= (gInput.getScrollDelta() + gNav.scroll()) * 40.0f;
            scroll = std::clamp(scroll, 0.0f, std::max(0.0f, contentH - a.h));
        }

        if (ids.empty())
            ui.drawText("Nothing in this category yet.", a.x, a.y + 8,
                        theme.textDim, 2);

        for (size_t i = 0; i < ids.size(); i++) {
            int col = (int)i % cols, row = (int)i / cols;
            float x = a.x + col * (tileW + gap);
            float y = a.y + row * (tileH + gap) - scroll;
            if (y < a.y - 1 || y + tileH > a.y + a.h + 1) continue;   // clipped

            const ItemDef& d = gItems.get(ids[i]);
            bool hov = hovered(x, y, tileW, tileH);
            bool isMat = d.is(IC_BLOCK) && d.blockID == dev->material;
            ui.drawRect(x, y, tileW, tileH, hov ? theme.bgHover : theme.inputBg);
            ui.drawBorder(x, y, tileW, tileH,
                          isMat ? theme.accent : theme.border, isMat ? 2.0f : 1.0f);
            swatch(ui, d, x + 6, y + 6, 24);
            ui.drawText(fit(d.displayName, 13), x + 38, y + 10,
                        hov ? theme.textHover : theme.text, 2);

            if (hov) {
                hoverText = describe(d);
                hoverHint = hint(d);
                if (clicked()) give(d);
                if (rightClicked() && d.is(IC_BLOCK)) dev->setMaterial(d.blockID);
            }
        }
    }

auto DevMenuScreen::drawStructures(UIRenderer& ui, const PageArea& a) -> void {
        const auto& theme = gResourcePacks.getTheme();
        const float tileW = 248.0f, tileH = 36.0f, gap = 6.0f;
        int cols = std::max(1, (int)((a.w + gap) / (tileW + gap)));
        float y = a.y;
        int col = 0;

        auto tile = [&](const std::string& name, const float* swatch, bool on) -> bool {
            float x = a.x + col * (tileW + gap);
            bool hov = hovered(x, y, tileW, tileH);
            ui.drawRect(x, y, tileW, tileH, hov ? theme.bgHover : theme.inputBg);
            ui.drawBorder(x, y, tileW, tileH, on ? theme.accent : theme.border,
                          on ? 2.0f : 1.0f);
            ui.drawRect(x + 6, y + 6, 24, 24, swatch);
            ui.drawText(fit(name, 13), x + 38, y + 10, hov ? theme.textHover : theme.text, 2);
            if (++col == cols) { col = 0; y += tileH + gap; }
            return hov;
        };
        auto newRow = [&]() { if (col) { col = 0; y += tileH + gap; } };

        ui.drawText("Structures  (Builder's Hammer)", a.x, y + 4, theme.textDim, 2);
        y += 28;
        for (uint16_t id : gStructures.all()) {
            const StructureType* t = gStructures.get(id);
            const VoxelTypeDef& b = gRegistry.get(t->kind == StructureKind::Tree
                                                  ? (uint16_t)BLOCK_LEAVES : t->block);
            float c[4] = { b.color[0] * 255, b.color[1] * 255, b.color[2] * 255, 255 };
            if (tile(t->displayName, c, build && build->selected == id)) {
                hoverText = t->displayName + "  " + t->feet();
                hoverHint = "click: hold the Builder's Hammer with this chosen";
                if (clicked() && build) {
                    build->select(id);
                    holdItem("builders_hammer");
                }
            }
        }
        newRow();
        y += 8;
        ui.drawText("Saved with /save  (Paste Tool, plain blocks)", a.x, y + 4,
                    theme.textDim, 2);
        y += 28;
        int saved = 0;
        for (const StructureEntry& e : structures) {
            if (e.builtIn) continue;
            saved++;
            float c[4] = {200, 140, 200, 255};
            if (tile(e.name, c, false)) {
                hoverText = e.name + "  [saved]";
                hoverHint = "click: load it and hold the Paste Tool";
                if (clicked() && dev->loadCatalogEntry(e)) holdItem("dev_paste");
            }
        }
        if (!saved)
            ui.drawText("Copy something and /save <name> to add it here.",
                        a.x, y + 6, theme.textDim, 2);
    }

auto DevMenuScreen::holdItem(const char* name) -> void {
        Inventory& inv = player->devInventory;
        uint16_t item = gItems.find(name);
        if (!item) return;
        for (int i = Inventory::FIRST_MAIN; i < Inventory::HOTBAR; i++)
            if (inv.slots[i].itemID == item) { inv.select(i); return; }
        inv.setSlot(inv.selected, item, 1);
    }

auto DevMenuScreen::give(const ItemDef& d) -> void {
        Inventory& inv = target();
        if (d.is(IC_WORN)) {                       // worn gear: put on, or take off if already on
            if (inv.worn((WornSlot)d.worn).itemID == d.id) inv.takeOff((WornSlot)d.worn);
            else                                            inv.wear(d.id);
            return;
        }
        if (d.is(IC_WEAPON) && !d.is(IC_TOOL)) {
            inv.equipItem(d.id, (int)inv.weaponSlot());   // the active weapon slot
            return;
        }
        int count = 1;
        if (d.is(IC_BLOCK) && !inv.infinite) count = 64;
        if (d.is(IC_DECOR) && !inv.infinite) count = std::min<int>(16, d.maxStack);
        inv.setSlot(inv.selected, d.id, count);
        if (d.is(IC_BLOCK)) dev->setMaterial(d.blockID);
    }

auto DevMenuScreen::drawToolbar(UIRenderer& ui, float x, float y, float w) -> void {
        const auto& theme = gResourcePacks.getTheme();
        Inventory& inv = target();
        ui.drawText(giveToPlayer ? "Player inventory" : "Dev inventory",
                    x, y, theme.textDim, 2);
        const float slot = 46.0f, gap = 5.0f;
        float sx = x, sy = y + 22;
        for (int i = 0; i <= Inventory::HOTBAR; i++) {
            bool weaponSlot = (i == Inventory::HOTBAR);
            if (weaponSlot) sx += 20.0f;
            if (i == Inventory::OFFHAND) sx += 8.0f;
            const ItemStack& s = weaponSlot ? inv.weapon() : inv.slots[i];
            bool on  = !weaponSlot && (i == inv.selected || i == inv.offhand);
            bool hov = hovered(sx, sy, slot, slot);
            ui.drawRect(sx, sy, slot, slot, hov ? theme.bgHover : theme.bg);
            ui.drawBorder(sx, sy, slot, slot, on ? theme.accent : theme.border,
                          on ? 3.0f : 1.0f);
            if (!s.empty()) {
                const ItemDef& d = gItems.get(s.itemID);
                swatch(ui, d, sx + 10, sy + 10, 32);
                if (s.count > 1 && !inv.infinite) {
                    std::string c = std::to_string(s.count);
                    ui.drawText(c, sx + slot - 4 - ui.textWidth(c, 1),
                                sy + slot - 12, theme.textHover, 1);
                }
                if (hov) { hoverText = describe(d); hoverHint = hint(d); }
            }
            if (weaponSlot)
                ui.drawText(inv.activeWeapon ? "weapon 2" : "weapon 1", sx, sy + slot + 4, theme.textDim, 1);
            if (i == 0) ui.drawText("off-hand", sx, sy + slot + 4, theme.textDim, 1);
            if (hov && clicked() && !weaponSlot) inv.pressHotbarKey(i);
            if (hov && rightClicked()) {
                if (weaponSlot) inv.unequip(inv.weaponSlot());
                else            inv.setSlot(i, 0, 0);
            }
            sx += slot + gap;
        }
        (void)w;
    }

auto DevMenuScreen::describe(const ItemDef& d) -> std::string {
        std::string t = d.displayName + "  [";
        bool first = true;
        auto tag = [&](bool on, const char* n) {
            if (!on) return;
            if (!first) t += ", ";
            t += n; first = false;
        };
        tag(d.is(IC_BLOCK), "block"); tag(d.is(IC_TOOL), "tool");
        tag(d.is(IC_WEAPON), "weapon"); tag(d.is(IC_SPELLBOOK), "spellbook"); tag(d.shield, "shield"); tag(d.is(IC_DEV), "dev");
        if (d.is(IC_WORN)) tag(true, wornSlotKey((WornSlot)d.worn));
        if (d.is(IC_DECOR)) {
            const decor::Def* dd = decor::current()->get(d.decor);
            tag(true, !dd ? "decoration" : dd->layer == decor::Layer::Plant ? "plant"
                    : dd->layer == decor::Layer::Landmark ? "landmark" : "decoration");
        }
        t += "]";
        char b[64];
        if (d.is(IC_TOOL)) { std::snprintf(b, sizeof(b), "  dig x%.0f", d.toolPower); t += b; }
        if (d.is(IC_WEAPON)) { std::snprintf(b, sizeof(b), "  dmg %.0f", d.damage); t += b; }
        if (d.weight > 0.0f) { std::snprintf(b, sizeof(b), "  %.1f kg", d.weight); t += b; }
        return t.size() > 46 ? t.substr(0, 46) : t;
    }

auto DevMenuScreen::hint(const ItemDef& d) -> std::string {
        if (d.is(IC_DEV))    return DevTools::toolHint(d.devTool);
        if (d.is(IC_DECOR))  return "put in slot, then left click the ground to place it";
        if (d.is(IC_BLOCK))  return "left click: put in slot   right click: set dev material";
        if (d.is(IC_WEAPON) && !d.is(IC_TOOL)) return "left click: put in the weapon slot (used with R in Survival)";
        return "left click: put in the selected slot";
    }
