// MainMenuScreen.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "MainMenuScreen.h"

auto MainMenuScreen::update(UIRenderer& ui, float dt) -> ScreenResult {
        const auto& theme = gResourcePacks.getTheme();
        int sw = ui.getWidth();
        int sh = ui.getHeight();

        // Handle input
        handleInput();

        ui.begin();

        // Full screen dark overlay
        ui.drawRect(0, 0, (float)sw, (float)sh, theme.overlay);

        // Title
        std::string title = "VoxelRPG";
        int titleW = ui.textWidth(title, theme.titleScale);
        float titleX = (sw - titleW) * 0.5f;
        ui.drawText(title, titleX, 80.0f,
                    theme.title, theme.titleScale);

        // Subtitle
        std::string sub = "A voxel adventure";
        int subW = ui.textWidth(sub, 2);
        ui.drawText(sub, (sw - subW) * 0.5f, 80.0f +
                    theme.titleScale * 8 + 12,
                    theme.textDim, 2);

        float panelW = 500.0f;
        float panelX = (sw - panelW) * 0.5f;

        if (state == State::Main) {
            result = drawMainButtons(ui, panelX, 200.0f,
                                     panelW, theme);
        } else if (state == State::NewWorld) {
            // Wider: settings on the left, island map on the right
            float nw = std::min(1000.0f, (float)sw - 20.0f);
            result = drawNewWorldPanel(ui, (sw - nw) * 0.5f, std::min(146.0f, std::max(10.0f, (float)sh - 570.0f)),
                                       nw, theme);
        } else if (state == State::LoadWorld) {
            result = drawLoadWorldPanel(ui, panelX, 180.0f,
                                        panelW, theme);
        } else if (state == State::Join) {
            result = drawJoinPanel(ui, panelX, 190.0f, panelW, theme);
        }

        ui.end();

        return result;
    }

auto MainMenuScreen::getNewWorldSeed() const -> uint64_t {
        if (worldSeed.empty()) return 42;
        try { return std::stoull(worldSeed); }
        catch (...) {
            // Use string hash as seed
            uint64_t h = 14695981039346656037ULL;
            for (char c : worldSeed) {
                h ^= (uint8_t)c;
                h *= 1099511628211ULL;
            }
            return h;
        }
    }

auto MainMenuScreen::drawJoinPanel(UIRenderer& ui, float px, float py, float pw, const UITheme& theme) -> ScreenResult {
        const float pad = (float)theme.panelPad, bh = (float)theme.buttonH;
        float ph = 250.0f;
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Join Server", px + pad, py + pad, theme.title, 2);
        float labW = 110.0f, cx = px + pad + labW, cw = pw - 2 * pad - labW, y = py + 54.0f;
        cursorTimer += 0.016f;
        bool cur = std::fmod(cursorTimer, 1.0f) < 0.5f;
        ui.drawText("Address", px + pad, y + (bh - 16) * 0.5f, theme.text, 2);
        if (isHovered(cx, y, cw, bh) && justClicked()) joinField = 0;
        drawInput(ui, joinAddress, "127.0.0.1", cx, y, cw, joinField == 0, cur);
        y += bh + 10.0f;
        ui.drawText("Name", px + pad, y + (bh - 16) * 0.5f, theme.text, 2);
        if (isHovered(cx, y, cw, bh) && justClicked()) joinField = 1;
        drawInput(ui, joinName, "your name", cx, y, cw, joinField == 1, cur);
        y += bh + 8.0f;
        ui.drawText(joinMessage.empty() ? "address or address:port   your name is your character on that server" : joinMessage,
                    px + pad, y, joinMessage.empty() ? theme.textDim : theme.accent, 1);
        y += 26.0f;
        float bw = (pw - 2 * pad - 12.0f) * 0.5f;
        bool hj = isHovered(px + pad, y, bw, bh), hb = isHovered(px + pad + bw + 12.0f, y, bw, bh);
        drawButton(ui, "Join", px + pad, y, hj, 2, bw);
        drawButton(ui, "Back", px + pad + bw + 12.0f, y, hb, 2, bw);
        bool go = (hj && justClicked()) || joinEnter;
        joinEnter = false;
        if (hb && justClicked()) state = State::Main;
        if (go) {
            if (joinName.empty()) { joinMessage = "type a name first"; joinField = 1; return ScreenResult::Continue; }
            std::filesystem::create_directories("saves");
            std::ofstream f("saves/last_server.txt");
            f << joinAddress << "\n" << joinName << "\n";
            return ScreenResult::JoinServer;
        }
        return ScreenResult::Continue;
    }

auto MainMenuScreen::drawMainButtons(UIRenderer& ui,
                                  float px, float py,
                                  float pw,
                                  const UITheme& theme) -> ScreenResult {
        float bw = (float)theme.buttonW;
        float bh = (float)theme.buttonH;
        float bx = px + (pw - bw) * 0.5f;
        float gap = 12.0f;

        struct Btn { std::string label; float y; };
        Btn buttons[] = {
            { "New World",  py },
            { "Load World", py + (bh + gap) },
            { "Quit",       py + (bh + gap) * 3 },
            { "Join Server", py + (bh + gap) * 2 },
        };

        for (int i = 0; i < 4; i++) {
            bool hov = isHovered(bx, buttons[i].y, bw, bh);
            drawButton(ui, buttons[i].label,
                       bx, buttons[i].y, hov);
            if (hov && justClicked()) {
                if (i == 0) {
                    state = State::NewWorld;
                    scanSaves();
                    newDev = false; copyFrom = false;
                    worldName.clear();
                    worldSeed.clear();
                    worldMode  = GameMode::Survival;
                    worldType  = WorldType::Island;
                    islandSize = 96;
                    nameActive = true;
                }
                else if (i == 1) {
                    state = State::LoadWorld;
                    scanSaves();
                }
                else if (i == 2) return ScreenResult::Quit;
                else if (i == 3) {
                    state = State::Join;
                    joinMessage.clear();
                    joinField = joinName.empty() ? 1 : 0;
                    if (joinAddress.empty() && joinName.empty()) {
                        std::ifstream f("saves/last_server.txt");
                        std::getline(f, joinAddress);
                        std::getline(f, joinName);
                    }
                }
            }
        }
        return ScreenResult::Continue;
    }

auto MainMenuScreen::choiceRow(UIRenderer& ui, const UITheme& theme, float x, float y, float w,
                  const std::vector<std::string>& labels, int selected, bool enabled) -> int {
        float gap = 6.0f;
        float cw  = (w - gap * (labels.size() - 1)) / labels.size();
        float ch  = (float)theme.buttonH;
        int clicked = -1;
        // one text size for the whole row: large if every label fits
        int scale = 2;
        for (const auto& l : labels) if (ui.textWidth(l, 2) > cw - 6) scale = 1;
        for (size_t i = 0; i < labels.size(); i++) {
            float cx  = x + (cw + gap) * i;
            bool  hov = enabled && isHovered(cx, y, cw, ch);
            bool  on  = enabled && (int)i == selected;
            ui.drawRect(cx, y, cw, ch, (on || hov) ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(cx, y, cw, ch, on ? theme.accent : theme.buttonBorder,
                          on ? 2.0f : 1.0f);
            ui.drawTextCentered(labels[i], cx, y, cw, ch,
                                !enabled ? theme.textDim : on ? theme.textHover : theme.text, scale);
            if (hov && justClicked()) clicked = (int)i;
        }
        return clicked;
    }

auto MainMenuScreen::smallButton(UIRenderer& ui, const UITheme& theme, const char* text, float x, float y, float w, float h) -> bool {
        bool hov = isHovered(x, y, w, h);
        ui.drawRect(x, y, w, h, hov ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(x, y, w, h, theme.buttonBorder, 1.0f);
        ui.drawTextCentered(text, x, y, w, h, hov ? theme.textHover : theme.text, ui.textWidth(text, 2) <= w - 8 ? 2 : 1);
        return hov && justClicked();
    }
