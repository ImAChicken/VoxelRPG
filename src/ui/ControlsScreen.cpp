// ControlsScreen.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "ControlsScreen.h"

auto ControlsScreen::onKey(int key) -> void {
        if (padCapturing >= 0) { if (key == GLFW_KEY_ESCAPE) padCapturing = -1; return; }
        if (capturing < 0) {
            if (key == GLFW_KEY_ESCAPE) wantBack = true;
            return;
        }
        const ActionInfo& info = InputManager::actionTable()[capturing];
        // Esc cancels — unless Esc is what's being bound to Pause
        if (key == GLFW_KEY_ESCAPE && info.action != InputAction::Pause) {
            capturing = -1;
            return;
        }
        InputBinding b;
        b.type = InputBinding::Type::Key;
        b.code = key;
        assign(b);
    }

auto ControlsScreen::onScroll(float dy) -> void {
        if (capturing < 0) { scrollInput += dy; return; }
        InputBinding b;
        b.type = dy > 0 ? InputBinding::Type::MouseScrollUp
                        : InputBinding::Type::MouseScrollDown;
        assign(b);
    }

auto ControlsScreen::update(UIRenderer& ui, float dt) -> ScreenResult {
        (void)dt;
        const auto& theme = gResourcePacks.getTheme();
        const auto& table = InputManager::actionTable();
        float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        // waiting for a key: the pad's B gives up (a pad has no keys to give)
        bool padB = gInput.padNow().down[pad::B];
        if (capturing >= 0 && padB && !padBWas) capturing = -1;
        padBWas = padB;
        pollMouse();

        // A mouse button pressed while waiting becomes the
        // binding (after the click that started the wait has
        // been let go)
        if (capturing >= 0) {
            if (!anyButtonDown()) captureArmed = true;
            else if (captureArmed) {
                for (int btn = 0; btn < 5; btn++)
                    if (glfwGetMouseButton(window, btn) == GLFW_PRESS) {
                        InputBinding b;
                        b.type = InputBinding::Type::MouseButton;
                        b.code = btn;
                        assign(b);
                        mouseDown = mousePrev = true;   // don't also click a row
                        break;
                    }
            }
        }

        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);
        float pw = std::min(1000.0f, sw - 40.0f), ph = std::min(660.0f, sh - 30.0f);
        float px = (sw - pw) * 0.5f, py = (sh - ph) * 0.5f;
        drawPanel(ui, px, py, pw, ph);
        { float solid[4] = { theme.bg[0], theme.bg[1], theme.bg[2], 245.0f }; ui.drawRect(px + 1, py + 1, pw - 2, ph - 2, solid); }   // (the world doesn't show through)
        ui.drawText("Controls", px + 16, py + 14, theme.title, 2);
        // the two tabs, top right
        {
            const char* names[2] = { "Keyboard", "Controller" };
            float tw = (float)ui.textWidth("Controller", 2) + 24.0f, tx = px + 190;
            for (int t = 0; t < 2; t++) {
                float x = tx + t * (tw + 8);
                bool on = (t == 1) == padTab, hov = hovered(x, py + 10, tw, 26) && !isCapturing();
                ui.drawRect(x, py + 10, tw, 26, on ? theme.buttonBgHover : (hov ? theme.bgHover : theme.inputBg));
                ui.drawBorder(x, py + 10, tw, 26, on ? theme.accent : theme.border, on ? 2.0f : 1.0f);
                ui.drawTextCentered(names[t], x, py + 10, tw, 26, on ? theme.textHover : theme.text, 2);
                if (hov && clicked()) { padTab = t == 1; scroll = 0.0f; }
            }
        }
        if (padTab) return padRows(ui, px, py, pw, ph);
        ui.drawText(capturing >= 0 ? "Press a key, mouse button or wheel   (Esc cancels)"
                                   : "Click a binding to change it",
                    px + 16, py + 46, capturing >= 0 ? theme.accent : theme.textDim, 2);

        // ── Rows ──────────────────────────────────────────
        const float rowH = 30.0f, headH = 28.0f;
        float listX = px + 16, listY = py + 76, listW = pw - 32;
        float listH = ph - 76 - 60;

        // Total height for scrolling
        float total = 0.0f;
        std::string sec;
        for (const ActionInfo& a : table) {
            if (sec != a.section) { sec = a.section; total += headH; }
            total += rowH;
        }
        if (capturing < 0) {
            scroll -= (scrollInput + gNav.scroll()) * 40.0f;
        }
        scrollInput = 0.0f;
        scroll = std::clamp(scroll, 0.0f, std::max(0.0f, total - listH));
        gNav.scrollArea(listX, listY, listW, listH);    // the pad scrolls it (ui/PadNav.h)
        scrollBar(ui, px + pw - 9.0f, listY, listH, total);

        float y = listY - scroll;
        sec.clear();
        for (size_t i = 0; i < table.size(); i++) {
            const ActionInfo& a = table[i];
            if (sec != a.section) {
                sec = a.section;
                if (visible(y, headH, listY, listH)) heading(ui, sectionTitle(sec), listX, y, listW);
                y += headH;
            }
            if (visible(y, rowH, listY, listH)) {
                InputBinding b = gInput.getBinding(a.action);
                std::string clash = conflictWith(i);
                // (the box narrows for a long name, down to 200, before the name goes small)
                const float clashW = clash.empty() ? 0.0f : (float)ui.textWidth("also " + clash, 1) + 12.0f;
                float bw = std::clamp(listW - 10 - 24 - clashW - (float)ui.textWidth(a.label, 2), 200.0f, 290.0f), bh = rowH - 4;
                float bx = listX + listW - 10 - bw;
                label(ui, a.label, listX + 12, y + 8, bx - listX - 24 - clashW, clash.empty() ? theme.text : RED);

                bool hov = hovered(bx, y + 2, bw, bh) && capturing < 0;
                bool waiting = (capturing == (int)i);
                ui.drawRect(bx, y + 2, bw, bh,
                            waiting ? theme.buttonBgHover : (hov ? theme.bgHover : theme.inputBg));
                ui.drawBorder(bx, y + 2, bw, bh,
                              waiting ? theme.accent : (clash.empty() ? theme.border : RED),
                              waiting ? 2.0f : 1.0f);
                ui.drawTextCentered(waiting ? "..." : InputManager::bindingLabel(b),
                                    bx, y + 2, bw, bh, theme.textHover, 2);
                if (!clash.empty())
                    ui.drawText("also " + clash, bx - 12 - ui.textWidth("also " + clash, 1),
                                y + 11, RED, 1);
                if (hov && clicked()) { capturing = (int)i; captureArmed = false; }
            }
            y += rowH;
        }

        // ── Buttons ───────────────────────────────────────
        float bw = (float)theme.buttonW, bh = (float)theme.buttonH;
        float by = py + ph - bh - 14;
        float resetX = px + 16, backX = px + pw - bw - 16;
        bool resetHov = hovered(resetX, by, bw + 110, bh) && capturing < 0;
        bool backHov  = hovered(backX, by, bw, bh) && capturing < 0;
        ui.drawRect(resetX, by, bw + 110, bh, resetHov ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(resetX, by, bw + 110, bh, theme.buttonBorder, 1.0f);
        ui.drawTextCentered("Reset to defaults", resetX, by, bw + 110, bh,
                            resetHov ? theme.textHover : theme.text, 2);
        drawButton(ui, "Back", backX, by, backHov);

        ScreenResult result = ScreenResult::Continue;
        if (resetHov && clicked()) {
            gInput.resetToDefaults();
            gInput.saveKeyboard();
        }
        if ((backHov && clicked()) || wantBack) {
            wantBack = false;
            capturing = -1;
            result = ScreenResult::CloseMenu;
        }
        ui.end();
        gNav.pause(isCapturing());
        return result;
    }

auto ControlsScreen::sectionTitle(const std::string& s) -> std::string {
        if (s == "movement") return "Movement";
        if (s == "actions")  return "Actions";
        if (s == "camera")   return "Camera";
        if (s == "dev")      return "Dev / building";
        if (s == "system")   return "System";
        return s;
    }

auto ControlsScreen::padLabel(const pad::Map& m) -> std::string {
        int q = (int)m.action - (int)InputAction::ToolbarSlot1;
        if (m.layer == pad::Layer::Quick && q >= 0 && q < 8) return "Quick option " + std::to_string(q + 1);
        if (m.action == InputAction::QuickLayer) return "Quick options (hold)";
        const ActionInfo* i = InputManager::infoFor(m.action);
        return i ? i->label : "?";
    }

auto ControlsScreen::layerTitle(pad::Layer l) -> const char* {
        switch (l) {
        case pad::Layer::Both:   return "Always";
        case pad::Layer::Combat: return "Combat";
        case pad::Layer::Quick:  return "Quick button held (Start)";
        case pad::Layer::Tool:   return "A tool in hand (hammer ...): over Out of combat";
        case pad::Layer::ToolAlt: return "Tool, its alt button held (Y)";
        default:                 return "Out of combat";
        }
    }

auto ControlsScreen::padClash(size_t i) const -> std::string {
        const auto& L = pad::layout();
        const pad::Map& a = L[i];
        for (size_t j = 0; j < L.size(); j++) {
            if (j == i) continue;
            const pad::Map& b = L[j];
            if (b.button != a.button || pad::mayShare(a.action, b.action)) continue;
            bool overlap = a.layer == b.layer || (a.layer == pad::Layer::Both && b.layer != pad::Layer::Quick) ||
                           (b.layer == pad::Layer::Both && a.layer != pad::Layer::Quick);
            if (overlap) return padLabel(b);
        }
        return "";
    }

auto ControlsScreen::padRows(UIRenderer& ui, float px, float py, float pw, float ph) -> ScreenResult {
        const auto& theme = gResourcePacks.getTheme();
        const pad::State& st = gInput.padNow();
        // a new press while waiting: that button
        if (padCapturing >= 0 && st.connected) {
            for (int b = 0; b < pad::COUNT; b++)
                if (st.down[b] && !padWas[b] && b != pad::Guide) {
                    pad::current()[(size_t)padCapturing].button = (pad::Button)b;
                    gInput.savePad();
                    padCapturing = -1;
                    break;
                }
        }
        padWas = st.down;
        ui.drawText(padCapturing >= 0 ? (st.connected ? "Press a button on the controller   (Esc cancels)"
                                                      : "No controller connected   (Esc cancels)")
                                      : "Click a button to change it",
                    px + 16, py + 46, padCapturing >= 0 ? theme.accent : theme.textDim, 2);
        const float rowH = 34.0f, headH = 28.0f;
        float listX = px + 16, listY = py + 76, listW = pw - 32, listH = ph - 76 - 60;
        const auto& L = pad::layout();
        const std::vector<pad::Layer>& order = pad::allLayers();
        float total = 0.0f;
        for (pad::Layer l : order) {
            total += headH;
            for (const pad::Map& m : L) if (m.layer == l) total += rowH;
        }
        if (padCapturing < 0) scroll -= (scrollInput + gNav.scroll()) * 40.0f;
        scrollInput = 0.0f;
        scroll = std::clamp(scroll, 0.0f, std::max(0.0f, total - listH));
        gNav.scrollArea(listX, listY, listW, listH);    // the pad scrolls it (ui/PadNav.h)
        scrollBar(ui, px + pw - 9.0f, listY, listH, total);
        float y = listY - scroll;
        for (pad::Layer l : order) {
            if (visible(y, headH, listY, listH)) heading(ui, layerTitle(l), listX, y, listW);
            y += headH;
            for (size_t i = 0; i < L.size(); i++) {
                if (L[i].layer != l) continue;
                if (visible(y, rowH, listY, listH)) {
                    std::string clash = padClash(i);
                    label(ui, padLabel(L[i]), listX + 12, y + 10, listW - 300 - 24, clash.empty() ? theme.text : RED);
                    float bx = listX + listW - 300, bw = 290, bh = rowH - 4;
                    bool hov = hovered(bx, y + 2, bw, bh) && !isCapturing();
                    bool waiting = padCapturing == (int)i;
                    ui.drawRect(bx, y + 2, bw, bh, waiting ? theme.buttonBgHover : (hov ? theme.bgHover : theme.inputBg));
                    ui.drawBorder(bx, y + 2, bw, bh, waiting ? theme.accent : (clash.empty() ? theme.border : RED), waiting ? 2.0f : 1.0f);
                    if (waiting) ui.drawTextCentered("...", bx, y + 2, bw, bh, theme.textHover, 2);
                    else {
                        const char* n = pad::buttonName(L[i].button);
                        float tw = (float)ui.textWidth(n, 2), gw = bh - 2;
                        float x0 = bx + (bw - gw - 8 - tw) * 0.5f;
                        padglyph::draw(ui, L[i].button, x0, y + 3, gw);
                        ui.drawText(n, x0 + gw + 8, y + 10, theme.textHover, 2);
                    }
                    if (!clash.empty())
                        ui.drawText("also " + clash, bx - 12 - ui.textWidth("also " + clash, 1), y + 13, RED, 1);
                    if (hov && clicked()) { padCapturing = (int)i; padWas = st.down; }
                }
                y += rowH;
            }
        }
        // buttons
        float bw = (float)theme.buttonW, bh = (float)theme.buttonH;
        float by = py + ph - bh - 14;
        float resetX = px + 16, backX = px + pw - bw - 16;
        bool resetHov = hovered(resetX, by, bw + 110, bh) && !isCapturing();
        bool backHov  = hovered(backX, by, bw, bh) && !isCapturing();
        ui.drawRect(resetX, by, bw + 110, bh, resetHov ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(resetX, by, bw + 110, bh, theme.buttonBorder, 1.0f);
        ui.drawTextCentered("Reset to defaults", resetX, by, bw + 110, bh, resetHov ? theme.textHover : theme.text, 2);
        drawButton(ui, "Back", backX, by, backHov);
        ScreenResult result = ScreenResult::Continue;
        if (resetHov && clicked()) { pad::resetLayout(); gInput.savePad(); }
        if ((backHov && clicked()) || wantBack) { wantBack = false; padCapturing = -1; result = ScreenResult::CloseMenu; }
        ui.end();
        gNav.pause(isCapturing());       // binding a pad button: the pad is the screen's, not the menu's
        return result;
    }

auto ControlsScreen::conflictWith(size_t i) const -> std::string {
        const auto& table = InputManager::actionTable();
        InputBinding mine = gInput.getBinding(table[i].action);
        for (size_t j = 0; j < table.size(); j++) {
            if (j == i) continue;
            if (InputManager::allowedToShare(table[i].action, table[j].action)) continue;
            if (mine.sameAs(gInput.getBinding(table[j].action)))
                return table[j].label;
        }
        return "";
    }
