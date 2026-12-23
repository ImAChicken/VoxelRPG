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

        // Over a world the first pages leave it be, but for a shade down their side; the rest (and with no world) dim it all
        const bool open = scene && (state == State::Home || state == State::Characters);
        if (open) {
            const float edge = std::min(760.0f, (float)sw * 0.62f); const int steps = 64;
            for (int i = 0; i < steps; i++) {
                const float k = 1.0f - (float)i / (float)steps; const float c[4] = { 8.0f, 10.0f, 16.0f, 170.0f * k * k * (3.0f - 2.0f * k) };
                const float x0 = std::floor(edge * (float)i / (float)steps), x1 = std::floor(edge * (float)(i + 1) / (float)steps);   // (whole pixels: no seams)
                ui.drawRect(x0, 0, x1 - x0, (float)sh, c);
            }
        } else ui.drawRect(0, 0, (float)sw, (float)sh, theme.overlay);

        // Title
        std::string title = "VoxelRPG";
        int titleW = ui.textWidth(title, theme.titleScale);
        float titleX = open ? 60.0f : (sw - titleW) * 0.5f;
        if (open) { const float dark[4] = { 6.0f, 6.0f, 8.0f, 210.0f }; ui.drawText(title, titleX + 3.0f, 83.0f, dark, theme.titleScale); ui.drawText("A voxel adventure", 62.0f, 80.0f + theme.titleScale * 8 + 14, dark, 2); }   // (whatever's behind it)
        ui.drawText(title, titleX, 80.0f,
                    theme.title, theme.titleScale);

        // Subtitle
        std::string sub = "A voxel adventure";
        int subW = ui.textWidth(sub, 2);
        ui.drawText(sub, open ? 60.0f : (sw - subW) * 0.5f, 80.0f +
                    theme.titleScale * 8 + 12,
                    open ? theme.text : theme.textDim, 2);

        overChar.clear();
        float panelW = 500.0f;
        float panelX = (sw - panelW) * 0.5f;

        if (state == State::Home) {
            result = drawHome(ui, theme);
        } else if (state == State::Characters) {
            float cw = open ? std::min(520.0f, (float)sw * 0.48f) : std::min(620.0f, (float)sw - 20.0f);
            result = drawCharacterPanel(ui, open ? 40.0f : (sw - cw) * 0.5f, 180.0f, cw, theme);
        } else if (state == State::Main) {
            const float gw = std::min(600.0f, (float)sw - 20.0f);
            result = drawMainButtons(ui, (sw - gw) * 0.5f, 180.0f,
                                     gw, theme);
        } else if (state == State::NewWorld) {
            // Wider: settings on the left, island map on the right
            float nw = std::min(1000.0f, (float)sw - 20.0f);
            result = drawNewWorldPanel(ui, (sw - nw) * 0.5f, std::min(146.0f, std::max(10.0f, (float)sh - 570.0f)),
                                       nw, theme);
        } else if (state == State::LoadWorld) {
            result = drawLoadWorldPanel(ui, panelX, 180.0f,
                                        panelW, theme);
        } else if (state == State::Join) {
            const float jw = std::min(600.0f, (float)sw - 20.0f);
            result = drawJoinPanel(ui, (sw - jw) * 0.5f, 180.0f, jw, theme);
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
        float ph = 250.0f + bh + 10.0f;
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Join Server", px + pad, py + pad, theme.title, 2);
        float labW = 130.0f, cx = px + pad + labW, cw = pw - 2 * pad - labW, y = py + 54.0f;
        ui.drawText("Play as", px + pad, y + (bh - 16) * 0.5f, theme.text, 2);
        if (playAsRow(ui, theme, cx, y, cw, "The server's own") && playAsMine) { openJoin(); return ScreenResult::Continue; }
        y += bh + 10.0f;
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
        ui.drawText(joinMessage.empty() ? "your name is your character on that server" : joinMessage,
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

// The start menu itself: three choices
auto MainMenuScreen::drawHome(UIRenderer& ui, const UITheme& theme) -> ScreenResult {
        const char* names[3] = { "Choose Character", "World Generator", "Quit" };
        const float bw = std::max((float)theme.buttonW, 300.0f), bh = (float)theme.buttonH + 8.0f, gap = 14.0f;
        const float bx = scene ? 60.0f : ((float)ui.getWidth() - bw) * 0.5f;
        float y = std::max(200.0f, (float)ui.getHeight() * 0.42f);
        ScreenResult res = ScreenResult::Continue;
        for (int i = 0; i < 3; i++, y += bh + gap) {
            const bool hov = isHovered(bx, y, bw, bh);
            ui.drawRect(bx, y, bw, bh, hov ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(bx, y, bw, bh, hov ? theme.accent : theme.buttonBorder, hov ? 2.0f : 1.0f);
            ui.drawTextCentered(names[i], bx, y, bw, bh, hov ? theme.textHover : theme.text, 2);
            if (!hov || !justClicked()) continue;
            if (i == 0) { state = State::Characters; charPage = 0; scanCharacters(); }
            else if (i == 1) { state = State::Main; scanCharacters(); scanSaves(); }
            else res = ScreenResult::Quit;
        }
        return res;
    }

auto MainMenuScreen::goBack() -> bool {
        switch (state) {
        case State::Home:       return false;
        case State::Characters:
        case State::Main:       state = State::Home; break;
        case State::NewWorld:   if (genOpen) { genOpen = false; genDrag = -1; } else state = State::Main; break;
        default:                state = State::Main; cjListing = false; break;
        }
        mousePrevPressed = mousePressed = true;
        return true;
    }

// Choose Character (Eddie, 2026-12-23: "The choose character screen should have your last played at the top, then new
// character underneath, then the rest of the saved characters below"): a click on one plays it, on its own Starter
// fish island. A character is kept apart from any world (game/Characters.h)
auto MainMenuScreen::drawCharacterPanel(UIRenderer& ui, float px, float py, float pw, const UITheme& theme) -> ScreenResult {
        const float pad = (float)theme.panelPad, bh = (float)theme.buttonH, lw = pw - pad * 2, big = 52.0f, rowH = 34.0f, gap = 5.0f, dw = 84.0f;
        const int rest = std::max(0, (int)chars.size() - 1);
        const float fixed = pad * 2 + 34.0f + (chars.empty() ? 0.0f : 20.0f + big + 12.0f) + bh + 12.0f + 18.0f + bh;
        const int fit = std::max(2, (int)(((float)ui.getHeight() - py - 16.0f - fixed - 24.0f - 34.0f) / (rowH + gap)));
        const int pages = std::max(1, (rest + fit - 1) / fit);
        charPage = std::clamp(charPage, 0, pages - 1);
        const int from = 1 + charPage * fit, shown = rest > 0 ? std::min(fit, (int)chars.size() - from) : 0;
        const float ph = fixed + (rest > 0 ? 24.0f + (float)(pages > 1 ? fit : shown) * (rowH + gap) + (pages > 1 ? 34.0f : 0.0f) : 0.0f);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Choose Character", px + pad, py + pad, theme.title, 2);
        float y = py + pad + 34.0f;
        ScreenResult res = ScreenResult::Continue;
        std::string gone;
        // one of them: a click plays it; Delete asks twice
        auto row = [&](const std::string& n, float h, bool last) {
            const float w = lw - dw - 8.0f, dx = px + pad + w + 8.0f;
            const bool hov = isHovered(px + pad, y, w, h), hd = isHovered(dx, y, dw, h), armed = deleteArm == n;
            if (hov || hd) overChar = n;
            ui.drawRect(px + pad, y, w, h, hov ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(px + pad, y, w, h, last || hov ? theme.accent : theme.buttonBorder, last ? 2.0f : 1.0f);
            const int d = characters::daysAgo(n);
            const std::string note = d < 0 ? "" : d == 0 ? "today" : d == 1 ? "yesterday" : std::to_string(d) + " days ago";
            fitText(ui, n, px + pad + 12, y + (h - 16) * 0.5f, w - 40.0f - (float)ui.textWidth(note, 1), hov ? theme.textHover : last ? theme.accent : theme.text);
            ui.drawText(note, px + pad + w - 12 - (float)ui.textWidth(note, 1), y + (h - 8) * 0.5f, theme.textDim, 1);
            ui.drawRect(dx, y, dw, h, hd ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(dx, y, dw, h, armed ? theme.accent : theme.buttonBorder, armed ? 2.0f : 1.0f);
            ui.drawTextCentered(armed ? "Sure?" : "Delete", dx, y, dw, h, armed ? theme.accent : hd ? theme.textHover : theme.textDim, 1);
            if (hov && justClicked()) { charPicked = n; res = ScreenResult::PlayCharacter; }
            if (hd && justClicked()) { if (armed) gone = n; else { deleteArm = n; charMessage = "Delete " + n + " for good, with everything they carry? Click again"; } }
        };
        if (!chars.empty()) {
            ui.drawText("Last played", px + pad, y + 4, theme.textDim, 1);
            y += 20.0f;
            row(chars.front(), big, true);
            y += big + 12.0f;
        }
        {
            const bool hov = isHovered(px + pad, y, lw, bh);
            ui.drawRect(px + pad, y, lw, bh, hov ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(px + pad, y, lw, bh, hov ? theme.accent : theme.buttonBorder, 1.0f);
            ui.drawTextCentered("+  New Character", px + pad, y, lw, bh, hov ? theme.textHover : theme.text, 2);
            if (hov && justClicked()) res = ScreenResult::NewCharacter;
            y += bh + 12.0f;
        }
        if (rest > 0) {
            ui.drawText("Your characters", px + pad, y + 6, theme.textDim, 1);
            y += 24.0f;
            const float top = y;
            for (int i = 0; i < shown; i++) { row(chars[(size_t)(from + i)], rowH, false); y += rowH + gap; }
            if (pages > 1) {
                y = top + (float)fit * (rowH + gap);
                if (smallButton(ui, theme, "<", px + pad, y, 60.0f, 28.0f)) { charPage = (charPage + pages - 1) % pages; deleteArm.clear(); }
                if (smallButton(ui, theme, ">", px + pw - pad - 60.0f, y, 60.0f, 28.0f)) { charPage = (charPage + 1) % pages; deleteArm.clear(); }
                ui.drawTextCentered(std::to_string(charPage + 1) + " / " + std::to_string(pages), px + pad, y, lw, 28.0f, theme.textDim, 2);
                y += 34.0f;
            }
        }
        ui.drawText(charMessage, px + pad, y + 2, theme.accent, 1);
        y += 18.0f;
        const float qw = (float)theme.buttonW, qx = px + (pw - qw) * 0.5f;
        const bool hb = isHovered(qx, y, qw, bh);
        drawButton(ui, "Back", qx, y, hb);
        if (hb && justClicked()) goBack();
        if (!gone.empty()) {
            const bool ok = characters::remove(gone);
            scanCharacters();
            charMessage = ok ? "deleted " + gone + " (their island is kept in saves/" + characters::homeWorld(gone) + ")" : "couldn't delete " + gone;
        }
        return res;
    }

// Who plays (Eddie, 2026-12-23: "an option to use a selected character or world specific character")
auto MainMenuScreen::playAsRow(UIRenderer& ui, const UITheme& theme, float x, float y, float w, const char* own) -> bool {
        const float bh = (float)theme.buttonH, gap = 6.0f, hw = (w - gap) * 0.5f;
        const bool was = playAsMine; const std::string name = playAsName;
        const bool hov = isHovered(x, y, hw, bh);
        ui.drawRect(x, y, hw, bh, !playAsMine || hov ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(x, y, hw, bh, !playAsMine ? theme.accent : theme.buttonBorder, !playAsMine ? 2.0f : 1.0f);
        ui.drawTextCentered(own, x, y, hw, bh, !playAsMine ? theme.textHover : theme.text, ui.textWidth(own, 2) <= hw - 8 ? 2 : 1);
        if (hov && justClicked()) playAsMine = false;
        const float mx = x + hw + gap;
        if (chars.empty()) {
            ui.drawRect(mx, y, hw, bh, theme.buttonBg);
            ui.drawBorder(mx, y, hw, bh, theme.buttonBorder, 1.0f);
            ui.drawTextCentered("no characters yet", mx, y, hw, bh, theme.textDim, 1);
            return was != playAsMine;
        }
        // yours: the first click picks it, then < and > go through them
        std::vector<int> idx; int cur = 0;
        for (int i = 0; i < (int)chars.size(); i++) { idx.push_back(i); if (chars[(size_t)i] == playAsName) cur = i; }
        const bool pick = !playAsMine && isHovered(mx, y, hw, bh) && justClicked();
        const int k = cyclePicker(ui, theme, mx, y, hw, bh, idx, cur, [this](int i) { return chars[(size_t)i]; });
        if (pick) playAsMine = true; else if (playAsMine) playAsName = chars[(size_t)k];
        if (playAsMine) ui.drawBorder(mx, y, hw, bh, theme.accent, 2.0f);
        return was != playAsMine || name != playAsName;
    }

auto MainMenuScreen::openJoin() -> void {
        if (playAsMine) { enterCharJoin(); return; }
        state = State::Join;
        joinMessage.clear();
        joinField = joinName.empty() ? 1 : 0;
        if (joinAddress.empty() && joinName.empty()) {
            std::ifstream f("saves/last_server.txt");
            std::getline(f, joinAddress);
            std::getline(f, joinName);
            joinField = joinName.empty() ? 1 : 0;
        }
        mousePrevPressed = mousePressed = true;
    }

// The character's Join page: the servers it's been to (and a new address), a server's worlds once asked
// for, the busiest first, and its own home worlds (its Starter island, the instances its realm has open)
auto MainMenuScreen::enterCharJoin() -> void {
        state = State::CharJoin;
        charPicked = playAsName;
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
        const float ph = pad * 2 + 34.0f + bh + 10.0f + bh + 22.0f + block(known) + block(std::max(rows, cjListAddr.empty() ? 0 : 1)) + 22.0f + std::max(1, homes) * (rowH + gap) + 12.0f + bh;
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Join Server", px + pad, py + pad, theme.title, 2);
        float y = py + pad + 34.0f;
        ScreenResult res = ScreenResult::Continue;
        ui.drawText("Play as", px + pad, y + (bh - 16) * 0.5f, theme.text, 2);
        if (playAsRow(ui, theme, px + pad + 130.0f, y, lw - 130.0f, "The server's own")) { cjListing = false; openJoin(); return res; }
        y += bh + 10.0f;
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
        ui.drawText("Or one of " + charPicked + "'s own worlds", px + pad, y + 4, theme.text, 1);
        y += 22.0f;
        if (homes == 0) { ui.drawText("none yet: play them once to make their island", px + pad + 10, y + 8, theme.textDim, 1); y += rowH + gap; }
        for (int i = 0; i < homes; i++, y += rowH + gap)
            if (row(cjHomes[(size_t)i].second, "play here", y)) { cjHome = cjHomes[(size_t)i].first; res = ScreenResult::PlayCharacterAt; }
        y += 12.0f;
        const float qw = (float)theme.buttonW, qx = px + (pw - qw) * 0.5f;
        const bool hb = isHovered(qx, y, qw, bh);
        drawButton(ui, "Back", qx, y, hb);
        if (hb && justClicked()) goBack();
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

        const float pad = (float)theme.panelPad;
        drawPanel(ui, px, py, pw, pad * 2 + 34.0f + (bh + gap) * 4 + 22.0f + 18.0f + bh);
        ui.drawText("World Generator", px + pad, py + pad, theme.title, 2);
        float y = py + pad + 34.0f;
        for (int i = 0; i < 3; i++, y += bh + gap) {
            const char* names[3] = { "New World", "Load World", "Join Server" };
            const bool hov = isHovered(bx, y, bw, bh);
            drawButton(ui, names[i], bx, y, hov);
            if (!hov || !justClicked()) continue;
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
            } else if (i == 1) { state = State::LoadWorld; scanSaves(); }
            else openJoin();
        }
        y += 6.0f;
        ui.drawText("Play as", px + pad, y + (bh - 16) * 0.5f, theme.text, 2);
        playAsRow(ui, theme, px + pad + 130.0f, y, pw - pad * 2 - 130.0f, "The world's own");
        y += bh + 8.0f;
        ui.drawText(playAsMine ? "they bring their pack, and keep what they find"
                               : "each world has a character of its own, kept with it", px + pad, y, theme.textDim, 1);
        y += 28.0f;
        const bool hb = isHovered(bx, y, bw, bh);
        drawButton(ui, "Back", bx, y, hb);
        if (hb && justClicked()) goBack();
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
