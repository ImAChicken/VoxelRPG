// MainMenuScreen.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "MainMenuScreen.h"
#include "../world/Realm.h"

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

        if (state == State::Characters || state == State::Main) drawTabs(ui, theme, 172.0f);
        if (state == State::Characters) {
            float cw = std::min(640.0f, (float)sw - 20.0f);
            result = drawCharacterPanel(ui, (sw - cw) * 0.5f, 214.0f, cw, theme);
        } else if (state == State::Main) {
            result = drawMainButtons(ui, panelX, 222.0f,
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
        } else if (state == State::CharJoin) {
            float cw = std::min(640.0f, (float)sw - 20.0f);
            result = drawCharJoinPanel(ui, (sw - cw) * 0.5f, std::min(180.0f, std::max(10.0f, (float)sh - 560.0f)), cw, theme);
            if (scriptResult != ScreenResult::Continue) { result = scriptResult; scriptResult = ScreenResult::Continue; }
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

// The two tabs at the top (Eddie, 2026-12-20: "a new tab called select character at the top, and
// we should put the old new world load world under a tab called world generator")
auto MainMenuScreen::drawTabs(UIRenderer& ui, const UITheme& theme, float y) -> void {
        const char* names[2] = { "Select Character", "World Generator" };
        const float tw = (float)std::max(ui.textWidth(names[0], 2), ui.textWidth(names[1], 2)) + 40.0f, th = (float)theme.buttonH - 6.0f, gap = 12.0f;
        float x = ((float)ui.getWidth() - (tw * 2 + gap)) * 0.5f;
        for (int i = 0; i < 2; i++, x += tw + gap) {
            const bool on = tab == i, hov = isHovered(x, y, tw, th);
            ui.drawRect(x, y, tw, th, on ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(x, y, tw, th, on ? theme.accent : theme.buttonBorder, on ? 2.0f : 1.0f);
            ui.drawTextCentered(names[i], x, y, tw, th, on ? theme.accent : hov ? theme.textHover : theme.text, 2);
            if (hov && justClicked() && !on) {
                tab = i;
                state = i == 0 ? State::Characters : State::Main;
                scanCharacters(); scanSaves();
                deleteArm = -1; charMessage.clear();
            }
        }
    }

// Select Character: a character is kept apart from any world (game/Characters.h); playing one goes to
// its own Starter fish island. Create New makes one (its look from the creator, its kit once)
auto MainMenuScreen::drawCharacterPanel(UIRenderer& ui, float px, float py, float pw, const UITheme& theme) -> ScreenResult {
        const float pad = (float)theme.panelPad, bh = (float)theme.buttonH, rowH = 32.0f, gap = 4.0f;
        const int fit = std::max(3, std::min(8, (int)(((float)ui.getHeight() - py - 300.0f) / (rowH + gap))));
        const int shown = std::min((int)chars.size(), fit);
        const float listH = (float)std::max(shown, 1) * (rowH + gap);
        const float ph = pad * 2 + 34.0f + listH + 12.0f + bh + 26.0f + 24.0f + bh + 22.0f + bh;
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Characters", px + pad, py + pad, theme.title, 2);
        {
            const char* note = "your pack, bank and journal go with you";
            ui.drawText(note, px + pw - pad - (float)ui.textWidth(note, 1), py + pad + 6.0f, theme.textDim, 1);
        }
        float y = py + pad + 34.0f;
        const float lw = pw - pad * 2;
        if (chars.empty()) ui.drawText("No characters yet: make one below.", px + pad, y + 8, theme.textDim, 1);
        for (int i = 0; i < shown; i++) {
            const bool sel = i == charSel, hov = isHovered(px + pad, y, lw, rowH);
            ui.drawRect(px + pad, y, lw, rowH, sel || hov ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(px + pad, y, lw, rowH, sel ? theme.accent : theme.buttonBorder, sel ? 2.0f : 1.0f);
            const std::string& n = chars[(size_t)i];
            fitText(ui, n, px + pad + 10, y + (rowH - 16) * 0.5f, lw - 200, sel ? theme.accent : hov ? theme.textHover : theme.text);
            const char* note = "home: own fish island";
            ui.drawText(note, px + pad + lw - 10 - (float)ui.textWidth(note, 1), y + (rowH - 8) * 0.5f, theme.textDim, 1);
            if (hov && justClicked()) { charSel = i; deleteArm = -1; charTyping = false; charMessage.clear(); }
            y += rowH + gap;
        }
        y = py + pad + 34.0f + listH + 12.0f;
        // Play / Delete the one picked
        const float bw = (lw - 12.0f) * 0.5f;
        const bool any = charSel >= 0 && charSel < (int)chars.size();
        const bool hp = isHovered(px + pad, y, bw, bh), hd = isHovered(px + pad + bw + 12.0f, y, bw, bh);
        drawButton(ui, "Play", px + pad, y, hp && any, 2, bw);
        drawButton(ui, deleteArm == charSel && any ? "Delete? click again" : "Delete", px + pad + bw + 12.0f, y, hd && any, 2, bw);
        ScreenResult res = ScreenResult::Continue;
        if (any && hp && justClicked()) {
            charPicked = chars[(size_t)charSel]; charMade = false; res = ScreenResult::PlayCharacter;
        }
        if (any && hd && justClicked()) {
            if (deleteArm != charSel) deleteArm = charSel;
            else {
                const std::string n = chars[(size_t)charSel];
                charMessage = characters::remove(n) ? "deleted " + n + " (its home island is kept in saves/" + characters::homeWorld(n) + ")" : "couldn't delete " + n;
                deleteArm = -1; charSel = -1; scanCharacters();
            }
        }
        y += bh + 26.0f;
        // Create New: a name, then the character creator once you're on your island
        ui.drawText("Create New", px + pad, y, theme.text, 2);
        y += 24.0f;
        cursorTimer += 0.016f;
        const bool cur = std::fmod(cursorTimer, 1.0f) < 0.5f;
        const float iw = lw - 160.0f;
        if (isHovered(px + pad, y, iw, bh) && justClicked()) { charTyping = true; deleteArm = -1; }
        drawInput(ui, newCharName, "a name for them", px + pad, y, iw, charTyping, cur);
        const bool hc = isHovered(px + pad + iw + 12.0f, y, 148.0f, bh);
        drawButton(ui, "Create", px + pad + iw + 12.0f, y, hc, 2, 148.0f);
        const bool make = (hc && justClicked()) || (charEnter && charTyping);
        charEnter = false;
        if (make) {
            const std::string n = characters::clean(newCharName);
            if (n.empty()) { charMessage = "type a name first"; charTyping = true; }
            else if (characters::exists(n)) charMessage = n + " already exists: pick them above";
            else { charPicked = n; charMade = true; newCharName.clear(); charTyping = false; res = ScreenResult::PlayCharacter; }
        }
        y += bh + 6.0f;
        ui.drawText(charMessage.empty() ? "a new character gets the starter kit and their own fish island" : charMessage,
                    px + pad, y, charMessage.empty() ? theme.textDim : theme.accent, 1);
        y += 16.0f;
        // Join a Server as the one picked (its home worlds there too); Quit
        const bool hj = isHovered(px + pad, y, bw, bh), hq = isHovered(px + pad + bw + 12.0f, y, bw, bh);
        drawButton(ui, "Join a Server", px + pad, y, hj && any, 2, bw);
        drawButton(ui, "Quit", px + pad + bw + 12.0f, y, hq, 2, bw);
        if (any && hj && justClicked()) { charPicked = chars[(size_t)charSel]; enterCharJoin(); }
        if (hq && justClicked()) return ScreenResult::Quit;
        return res;
    }

// The character's Join page: the servers it's been to (and a new address), a server's worlds once asked
// for, the busiest first, and its own home worlds (its Starter island, the instances its realm has open)
auto MainMenuScreen::enterCharJoin() -> void {
        state = State::CharJoin;
        cjKnown = serverworlds::known();
        if (cjAddress.empty() && !cjKnown.empty()) cjAddress = cjKnown.front();
        cjRows.clear(); cjListAddr.clear(); cjMessage.clear(); cjListing = false; cjTyping = true;
        cjHomes.clear();
        realm::Realm r;
        const std::string home = characters::homeWorld(charPicked);
        if (std::filesystem::exists(std::string(WorldSaveManager::rootFor(false)) + "/" + home + "/world.vxrp")) {
            r.load(home, false);
            cjHomes.push_back({ realm::Realm::MAIN, "Its island" });
            for (const realm::Instance& i : r.instances) {
                const realm::DungeonKind* k = realm::gDungeonKinds.find(i.kind);
                if (k && k->type != WorldType::Pocket) cjHomes.push_back({ i.id, k->name + (k->persistent ? "" : " (" + realm::Realm::clock(i.left) + " left)") });
            }
        }
        mousePrevPressed = mousePressed = true;
    }

auto MainMenuScreen::drawCharJoinPanel(UIRenderer& ui, float px, float py, float pw, const UITheme& theme) -> ScreenResult {
        const float pad = (float)theme.panelPad, bh = (float)theme.buttonH, rowH = 28.0f, gap = 4.0f, lw = pw - pad * 2;
        const int known = std::min((int)cjKnown.size(), 4), rows = std::min((int)cjRows.size(), 6), homes = std::min((int)cjHomes.size(), 5);
        auto block = [&](int n) { return n > 0 ? 22.0f + (float)n * (rowH + gap) + 8.0f : 0.0f; };
        const float ph = pad * 2 + 34.0f + bh + 22.0f + block(known) + block(std::max(rows, cjListAddr.empty() ? 0 : 1)) + 22.0f + std::max(1, homes) * (rowH + gap) + 12.0f + bh;
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Join as " + charPicked, px + pad, py + pad, theme.title, 2);
        float y = py + pad + 34.0f;
        ScreenResult res = ScreenResult::Continue;
        // a server by its address: its worlds asked for
        cursorTimer += 0.016f;
        const bool cur = std::fmod(cursorTimer, 1.0f) < 0.5f;
        const float lbw = (float)ui.textWidth("Its worlds", 2) + 32.0f, iw = lw - lbw - 12.0f;
        if (isHovered(px + pad, y, iw, bh) && justClicked()) cjTyping = true;
        drawInput(ui, cjAddress, "a server's address (address or address:port)", px + pad, y, iw, cjTyping, cur);
        const bool hl = isHovered(px + pad + iw + 12.0f, y, lbw, bh);
        drawButton(ui, "Its worlds", px + pad + iw + 12.0f, y, hl, 2, lbw);
        auto ask = [&](const std::string& a) { cjListWanted = a; cjListing = true; cjRows.clear(); cjListAddr = a; cjMessage = "asking " + a + "..."; };
        if ((hl && justClicked()) || cjEnter) { if (realm::Realm::validAddress(cjAddress)) ask(cjAddress); else cjMessage = "type an address first"; }
        cjEnter = false;
        y += bh + 6.0f;
        ui.drawText(cjMessage.empty() ? "your character goes with you: its pack, bank and journal" : cjMessage, px + pad, y, cjMessage.empty() ? theme.textDim : theme.accent, 1);
        y += 16.0f;
        auto row = [&](const std::string& text, const std::string& note, float ry) {
            const bool hov = isHovered(px + pad, ry, lw, rowH);
            ui.drawRect(px + pad, ry, lw, rowH, hov ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(px + pad, ry, lw, rowH, theme.buttonBorder, 1.0f);
            fitText(ui, text, px + pad + 10, ry + (rowH - 16) * 0.5f, lw - 40 - (float)ui.textWidth(note, 1), hov ? theme.textHover : theme.text);
            ui.drawText(note, px + pad + lw - 10 - (float)ui.textWidth(note, 1), ry + (rowH - 8) * 0.5f, theme.textDim, 1);
            return hov && justClicked();
        };
        // the servers it's been to
        if (known > 0) {
            ui.drawText("Servers you've been to", px + pad, y + 4, theme.text, 1);
            y += 22.0f;
            for (int i = 0; i < known; i++, y += rowH + gap)
                if (row(cjKnown[(size_t)i], "its worlds", y)) { cjAddress = cjKnown[(size_t)i]; ask(cjAddress); }
            y += 8.0f;
        }
        // the server's worlds, the busiest first
        if (!cjListAddr.empty()) {
            ui.drawText(cjListAddr + ": its worlds, the busiest first", px + pad, y + 4, theme.text, 1);
            y += 22.0f;
            if (rows == 0) { ui.drawText(cjListing ? "asking..." : "none to show", px + pad + 10, y + 8, theme.textDim, 1); y += rowH + gap; }
            for (int i = 0; i < rows; i++, y += rowH + gap)
                if (row(serverworlds::rowText(cjRows[(size_t)i]), "join here", y) && !cjListing) {
                    cjWorld = cjRows[(size_t)i].world; res = ScreenResult::JoinCharacter;
                }
            y += 8.0f;
        }
        // its own worlds
        ui.drawText("Its home worlds", px + pad, y + 4, theme.text, 1);
        y += 22.0f;
        if (homes == 0) { ui.drawText("none yet: Play makes its island", px + pad + 10, y + 8, theme.textDim, 1); y += rowH + gap; }
        for (int i = 0; i < homes; i++, y += rowH + gap)
            if (row(cjHomes[(size_t)i].second, "play here", y)) { cjHome = cjHomes[(size_t)i].first; res = ScreenResult::PlayCharacterAt; }
        y += 12.0f;
        const float qw = (float)theme.buttonW, qx = px + (pw - qw) * 0.5f;
        const bool hb = isHovered(qx, y, qw, bh);
        drawButton(ui, "Back", qx, y, hb);
        if (hb && justClicked()) { state = State::Characters; cjListing = false; }
        return res;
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
