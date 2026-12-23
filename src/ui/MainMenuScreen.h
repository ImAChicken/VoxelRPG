#pragma once
#include "UIScreen.h"
#include "../game/GameMode.h"
#include "../worldgen/IslandChart.h"
#include "../worldgen/WorldType.h"
#include "ItemIcon.h"
#include "WorldMap.h"
#include "../world/WorldSaveManager.h"
#include "../game/Characters.h"
#include "../game/ServerWorlds.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <GLFW/glfw3.h>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <algorithm>

// The start menu (Eddie, 2026-12-23: "There should be 3 options on the menu, choose character, world generator, and quit"):
//   Home         those three
//   Characters   the one last played, New Character, the rest: a click plays. New Character is the creator (its Name tab)
//   Main         World Generator: New World, Load World, Join Server, and who plays them ("Play as": the world's own
//                character, or one of yours). Joining as yours is the CharJoin page, as the world's own the Join page
// Esc (or the pad's B) goes back a page: goBack
class MainMenuScreen : public UIScreen {
public:
    MainMenuScreen(GLFWwindow* win) : window(win) {
        scanSaves();
        scanCharacters();
    }

    ScreenResult update(UIRenderer& ui, float dt) override;

    // Join Server: where, and as whom (remembered in saves/last_server.txt)
    std::string getJoinAddress() const { return joinAddress.empty() ? std::string("127.0.0.1") : joinAddress; }
    std::string getJoinName() const { return joinName; }
    // Back on the Join page with a line saying what went wrong
    void showJoinError(const std::string& why) { state = State::Join; joinMessage = why; mousePrevPressed = mousePressed = true; }

    // Choose Character (game/Characters.h): the character picked (PlayCharacter: to its home island)
    std::string getCharacter() const { return charPicked; }
    // World Generator's "Play as": one of your characters, or "" the world's own
    std::string getPlayAs() const { return playAsMine ? playAsName : std::string(); }
    void setPlayAs(const std::string& name) { playAsMine = !name.empty(); if (playAsMine) playAsName = name; }   // (scripts)
    void showCharacters(const std::string& message = "") { state = State::Characters; scanCharacters(); charMessage = message; mousePrevPressed = mousePressed = true; }
    void setTab(int t) { state = t == 0 ? State::Characters : t == 1 ? State::Main : t == 3 ? State::LoadWorld : State::Home; scanCharacters(); scanSaves(); if (t == 4) openJoin(); }   // (scripts)
    // A world's drawn behind it (main.cpp Title): no backdrop on the first pages, which stand to the left
    void setScene(bool on) { scene = on; }
    // The character the cursor's on (Choose Character), to be shown there
    const std::string& hoveredCharacter() const { return overChar; }
    bool choosing() const { return state == State::Characters; }
    // A page back; false: there's none (the start menu itself)
    bool goBack();

    void showNew(WorldType t, int size, int trails) {      // (scripts: the New World page on that type)
        state = State::NewWorld; worldType = t; genParams.sliceSize = size; genParams.sliceTrails = trails;
    }

    // The character's Join page (Eddie, 2026-12-20: "The join server tab should allow a connection to a new server or
    // open your home worlds as well"): a server's worlds, asked for by main.cpp (takeListRequest, then
    // setServerWorlds), the busiest first; picked: JoinCharacter (getCharacter, getJoinWorldAddress, getJoinWorld).
    // The character's home worlds: PlayCharacterAt (getHomeKey: Realm::MAIN or an instance id)
    std::string takeListRequest() { std::string a; a.swap(cjListWanted); return a; }
    void setServerWorlds(const std::string& address, const std::vector<serverworlds::Row>& rows, const std::string& message) {
        cjListAddr = address; cjRows = rows; cjMessage = message; cjListing = false;
    }
    std::string getJoinWorldAddress() const { return cjListAddr; }
    std::string getJoinWorld() const { return cjWorld; }
    std::string getHomeKey() const { return cjHome; }
    void showCharJoinError(const std::string& why) { state = State::CharJoin; cjMessage = why; mousePrevPressed = mousePressed = true; }
    void openCharJoin(const std::string& character) { setPlayAs(character); enterCharJoin(); }   // (scripts)
    void askWorldsOf(const std::string& address) { cjAddress = address; cjListWanted = address; cjListing = true; cjRows.clear(); cjListAddr = address; }   // (scripts)
    // (scripts) pick row n (from 1) of the server's worlds ("world") or the home worlds ("home"), as a click would
    bool scriptPick(const std::string& kind, int n) {
        if (kind == "world" && n >= 1 && n <= (int)cjRows.size()) { cjWorld = cjRows[(size_t)n - 1].world; scriptResult = ScreenResult::JoinCharacter; return true; }
        if (kind == "home" && n >= 1 && n <= (int)cjHomes.size()) { cjHome = cjHomes[(size_t)n - 1].first; scriptResult = ScreenResult::PlayCharacterAt; return true; }
        return false;
    }
    ScreenResult scriptResult = ScreenResult::Continue;

    // After NewWorld is returned, caller gets these
    std::string getNewWorldName() const { return worldName; }
    uint64_t    getNewWorldSeed() const;
    GameMode    getNewWorldMode() const { return worldMode; }
    WorldType   getNewWorldType() const { return worldType == WorldType::Slice2 && glimmerStart ? WorldType::Slice2Glimmer : worldType; }
    int         getNewWorldSize() const { return worldSizeFor(worldType, islandSize); }
    int         getNewWorldBiome() const { return worldType == WorldType::SingleBiome ? singleBiome : -1; }
    TerrainStyle getNewWorldTerrain() const { return terrain; }
    const WorldGenParams& getNewWorldParams() const { return genParams; }
    const FlatOptions& getNewWorldFlat() const { return flat; }
    // Roaming enemy spawns (sim/Roaming.h): the Enemies row; left as
    // is, on unless the world is flat or a dev world
    // The Portal row: a gate by the spawn (game/Gate.h); -1 the default
    bool        getNewWorldPortal() const { if (getNewWorldType() == WorldType::Slice2Glimmer) return true;   // (you arrive by it)
                                            return portal >= 0 ? portal == 1 : !(newDev || worldType == WorldType::Dungeon); }
    // The Extras row's Plants: false leaves plants, bushes, logs and stones off dry land (WorldSaveManager getLandPlants)
    bool        getNewWorldLandPlants() const { return landPlants || worldType == WorldType::Flat || worldType == WorldType::Dungeon; }
    bool        getNewWorldRoaming() const { return roaming >= 0 ? roaming == 1 : !(newDev || worldType == WorldType::Flat || worldType == WorldType::Dungeon); }

    // Coming back from a world: always start at the main
    // page, not whichever panel was open before
    void onEnter() override {
        state = State::Home;
        scanCharacters();
        mousePrevPressed = mousePressed = true;
    }
    std::string getLoadWorldName() const { return selectedWorld; }
    bool        getLoadWorldDev() const { return selectedDev; }
    // New World: in devworlds/? a copy of which dev world ("" = new terrain)?
    bool        getNewWorldDev() const { return newDev; }
    std::string getNewWorldCopyOf() const { return copyFrom && !devSaves.empty() ? copyOf : std::string(); }
    // New dev world on new terrain: lay out the showcase chests (game/DevKit.h)?
    bool        getNewWorldKit() const { return newDev && !copyFrom && kit; }
    bool        getNewWorldVillage() const { return !copyFrom && worldType == WorldType::Flat && flat.village; }

private:
    enum class State { Home, Characters, Main, NewWorld, LoadWorld, Join, CharJoin };

    GLFWwindow* window;
    State       state       = State::Home;

    // Choose Character
    std::vector<std::string> chars;            // every character, the last played first (characters::byRecent)
    std::string charMessage;
    std::string deleteArm;                     // Delete pressed once on this one: press again to delete
    std::string charPicked;                    // PlayCharacter's, JoinCharacter's
    int         charPage = 0;
    std::string overChar;                      // the row the cursor's on
    bool        scene = false;
    // World Generator: who plays
    bool        playAsMine = false;
    std::string playAsName;
    void scanCharacters() {
        chars = characters::byRecent();
        deleteArm.clear(); charMessage.clear();
        if (std::find(chars.begin(), chars.end(), playAsName) == chars.end()) playAsName = chars.empty() ? std::string() : chars.front();
        if (chars.empty()) playAsMine = false;
    }
    ScreenResult drawHome(UIRenderer& ui, const UITheme& theme);
    ScreenResult drawCharacterPanel(UIRenderer& ui, float px, float py, float pw, const UITheme& theme);
    // "Play as": the world's own character, or one of yours. True if it was changed
    bool playAsRow(UIRenderer& ui, const UITheme& theme, float x, float y, float w, const char* own);
    void openJoin();                           // the Join page that goes with it
    ScreenResult result     = ScreenResult::Continue;

    // New world inputs
    std::string worldName;
    std::string worldSeed;
    GameMode    worldMode   = GameMode::Survival;  // default mode
    WorldType   worldType   = WorldType::Island;
    // the Dungeon type's preview: its tiles and the layout of this seed
    std::unique_ptr<dungeon::TileSet> dungeonTiles;
    dungeon::Layout dungeonPreview;
    uint64_t dungeonSeed = ~0ull;
    bool dungeonOk = false;
    int         islandSize  = 96;                  // chunks per side
    int         singleBiome = island::Forest;      // single-biome worlds
    TerrainStyle terrain    = TerrainStyle::GuidedRivers;
    WorldGenParams genParams;                       // the World Settings sliders
    FlatOptions flat;                               // flat worlds
    int         roaming = -1;                       // Enemies row: 1 roaming, 0 none, -1 the default
    int         portal = -1;                        // Portal row: 1 at the spawn, 0 none, -1 the default
    bool        landPlants = true;                  // Extras row: Plants
    bool        genOpen  = false;                   // World Settings showing
    int         genPage  = 0;                       // 0 Terrain, 1 Features, 2 Biomes
    int         genDrag  = -1;                      // slider being dragged
    uint64_t    previewParams = 0;
    int         previewBiome = -1;

    // The island map shown on the right, rebuilt whenever
    // the seed or size changes
    island::Chart preview;
    // the Starter Island's preview (worldgen/StarterGenerator.h preview)
    static constexpr int STARTER_N = 96;
    std::unique_ptr<StarterGenerator> starterGen;
    uint64_t starterSeed = ~0ull;
    std::vector<uint32_t> starterCells;
    float starterLo = 0.0f, starterBox = 1.0f;
    std::unique_ptr<valley::Chart> valleyChart;   // Valley worlds' preview
    std::vector<uint32_t> valleyCols;
    uint64_t      valleySeed = ~0ull;
    float         valleyMs   = 0.0f;
    std::unique_ptr<slice::Chart> sliceChart;     // the Vertical Slice's preview
    bool          glimmerStart = false;           // Vertical Slice 2: the Start row (Beach / Glimmer portal)
    std::unique_ptr<slice::Chart> slice2Chart;    // Vertical Slice 2's preview, and the seed it's of
    std::vector<uint32_t> slice2Cols;
    uint64_t      slice2Seed = ~0ull;
    bool          slice2Glim = false;
    int           slice3Shown = -1;               // (Slice 3) the size and trails the preview is of; -1 Slice 2's
    int           slice2Found = -1;               // (the Glimmer portal: the seed it stepped to, -1 none)
    std::vector<uint32_t> sliceCols;
    uint64_t      sliceSeed = ~0ull;
    float         sliceMs   = 0.0f;
    uint64_t      previewSeed = ~0ull;
    int           previewSize = 0;
    float         previewMs   = 0.0f;
    bool        nameActive  = true;   // which input is focused
    float       cursorTimer = 0.0f;
    bool        showCursor  = true;

    // Load world list
    std::vector<std::string> saves;
    int         hoveredSave = -1;
    std::string selectedWorld;
    bool        selectedDev = false;
    std::vector<std::string> devSaves;   // devworlds/
    bool        newDev = false;          // New World: save in devworlds/
    bool        copyFrom = false;        // New World: start as a copy of a dev world
    std::string copyOf;
    bool        kit = true;                  // new dev worlds: start with the showcase chests
    std::string copyInfoFor;                 // the preview's cached facts about copyOf
    std::vector<std::string> copyInfo;

    // Join Server
    std::string joinAddress, joinName, joinMessage;
    int  joinField = 0;                  // 0 address, 1 name
    bool joinEnter = false;

    ScreenResult drawJoinPanel(UIRenderer& ui, float px, float py, float pw, const UITheme& theme);

    // The character's Join page (State::CharJoin)
    std::string cjAddress, cjMessage, cjListWanted, cjListAddr, cjWorld, cjHome;
    std::vector<serverworlds::Row> cjRows;
    std::vector<std::string> cjKnown;                                  // saves/servers.txt
    std::vector<std::pair<std::string, std::string>> cjHomes;          // the character's home worlds: key, label
    bool cjTyping = true, cjEnter = false, cjListing = false;
    void enterCharJoin();
    ScreenResult drawCharJoinPanel(UIRenderer& ui, float px, float py, float pw, const UITheme& theme);

    // Button hover states
    int hoveredBtn = -1;

    // Mouse state
    double mouseX = 0, mouseY = 0;
    bool   mousePressed = false;
    bool   mousePrevPressed = false;

    void scanSaves() {
        saves = WorldSaveManager::list(false);
        // (a character's home island is played from Choose Character)
        saves.erase(std::remove_if(saves.begin(), saves.end(), [](const std::string& s) { return s.rfind("home-", 0) == 0; }), saves.end());
        devSaves = WorldSaveManager::list(true);
    }

    void handleInput() {
        mousePrevPressed = mousePressed;
        gNav.cursor(window, &mouseX, &mouseY);
        mousePressed =
            gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
    }

    bool justClicked() const {
        return mousePressed && !mousePrevPressed;
    }

    bool isHovered(float x, float y, float w, float h) const {
        gNav.add(x, y, w, h);                    // every rectangle asked about: the controller can reach it
        return mouseX >= x && mouseX <= x+w &&
               mouseY >= y && mouseY <= y+h;
    }

    ScreenResult drawMainButtons(UIRenderer& ui,
                                  float px, float py,
                                  float pw,
                                  const UITheme& theme);

    // A row of choices; returns the index clicked, or -1
    int choiceRow(UIRenderer& ui, const UITheme& theme, float x, float y, float w,
                  const std::vector<std::string>& labels, int selected, bool enabled = true);

    // Who will play it, right-aligned in a page's heading
    void playedBy(UIRenderer& ui, const UITheme& theme, float right, float y) {
        const std::string t = playAsMine ? "played by " + playAsName : "played by its own character";
        ui.drawText(t, right - (float)ui.textWidth(t, 1), y + 5.0f, playAsMine ? theme.accent : theme.textDim, 1);
    }
    // A label at the left of a row (dimmed when the row is off)
    void rowLabel(UIRenderer& ui, const UITheme& theme, const char* text, float x, float y, float h, bool enabled) {
        ui.drawText(text, x, y + (h - ui.textHeight(2)) * 0.5f, enabled ? theme.text : theme.textDim, 2);
    }
    bool smallButton(UIRenderer& ui, const UITheme& theme, const char* text, float x, float y, float w, float h);
    // < value >: click the left third for the previous one,
    // anywhere else for the next. Returns the (new) value.
    template <class NameFn>
    int cyclePicker(UIRenderer& ui, const UITheme& theme, float x, float y, float w, float h,
                    const std::vector<int>& values, int current, NameFn name) {
        if (values.empty()) return current;
        int at = 0;
        for (int k = 0; k < (int)values.size(); k++) if (values[(size_t)k] == current) at = k;
        bool hov = isHovered(x, y, w, h);
        ui.drawRect(x, y, w, h, hov ? theme.buttonBgHover : theme.inputBg);
        ui.drawBorder(x, y, w, h, hov ? theme.accent : theme.border, 1.0f);
        ui.drawText("<", x + 8, y + (h - ui.textHeight(2)) * 0.5f, theme.textDim, 2);
        ui.drawText(">", x + w - 8 - ui.textWidth(">", 2), y + (h - ui.textHeight(2)) * 0.5f, theme.textDim, 2);
        std::string n = name(values[(size_t)at]);
        ui.drawTextCentered(n, x, y, w, h, hov ? theme.textHover : theme.accent, ui.textWidth(n, 2) <= w - 50 ? 2 : 1);
        if (hov && justClicked()) {
            int nv = (int)values.size();
            at = (mouseX < x + w / 3.0f) ? (at + nv - 1) % nv : (at + 1) % nv;
        }
        return values[(size_t)at];
    }

    ScreenResult drawNewWorldPanel(UIRenderer& ui,
                                    float px, float py,
                                    float pw,
                                    const UITheme& theme) {
        float pad = (float)theme.panelPad;
        float ph  = 560.0f;
        drawPanel(ui, px, py, pw, ph);

        float lx = px + pad;
        float ly = py + pad;
        float iw = 440.0f;                      // left column width

        if (genOpen) {
            drawWorldSettings(ui, theme, lx, ly, iw, py + ph - pad);
            float mapX = lx + iw + 30.0f;
            drawPreview(ui, theme, mapX, py + pad, px + pw - pad - mapX, ph - pad * 2);
            return ScreenResult::Continue;
        }

        ui.drawText("New World", lx, ly, theme.title, 2);
        playedBy(ui, theme, lx + iw, ly);
        ly += 30.0f;
        const float bh = (float)theme.buttonH, rowGap = 6.0f;
        const float labW = 128.0f, cx = lx + labW, cw = iw - labW;

        // ── Name and seed ─────────────────────────────────
        rowLabel(ui, theme, "Name", lx, ly, bh, true);
        if (isHovered(cx, ly, cw, bh) && justClicked()) nameActive = true;
        drawInput(ui, worldName, "My World", cx, ly, cw, nameActive, showCursor);
        ly += bh + rowGap;

        // ── Where it's kept, and what it starts as ────────
        rowLabel(ui, theme, "Save in", lx, ly, bh, true);
        {
            int c = choiceRow(ui, theme, cx, ly, cw, { "Worlds", "Dev worlds" }, newDev ? 1 : 0);
            if (c >= 0) newDev = c == 1;
        }
        ly += bh + rowGap;
        rowLabel(ui, theme, "Start", lx, ly, bh, true);
        {
            int c = choiceRow(ui, theme, cx, ly, cw, { "New terrain", "Copy a dev world" }, copyFrom ? 1 : 0);
            if (c >= 0) copyFrom = c == 1;
        }
        ly += bh + rowGap;
        if (newDev && !copyFrom) {
            rowLabel(ui, theme, "Kit", lx, ly, bh, true);
            int c = choiceRow(ui, theme, cx, ly, cw, { "None", "Showcase chests" }, kit ? 1 : 0);
            if (c >= 0) kit = c == 1;
            ly += bh + rowGap;
        }
        if (copyFrom) {
            rowLabel(ui, theme, "Copy of", lx, ly, bh, !devSaves.empty());
            if (devSaves.empty()) {
                fitText(ui, "no dev worlds yet", cx + 8, ly + (bh - 16) * 0.5f, cw, theme.textDim);
            } else {
                std::vector<int> idx;
                int cur = 0;
                for (int k = 0; k < (int)devSaves.size(); k++) { idx.push_back(k); if (devSaves[(size_t)k] == copyOf) cur = k; }
                int k = cyclePicker(ui, theme, cx, ly, cw, bh, idx, cur, [this](int i) { return devSaves[(size_t)i]; });
                copyOf = devSaves[(size_t)k];
            }
            ly += bh + 10.0f;
            wrapText(ui, std::string("Everything in it comes along: the ground and what is built on it, spawners, NPCs, ") +
                     "your inventory and where you stand. The copy is a new world under the name above" +
                     (newDev ? ", kept with the dev worlds." : "; it saves as you play."), cx, ly, cw, theme.textDim);
        }

        if (!copyFrom) {
        rowLabel(ui, theme, "Seed", lx, ly, bh, true);
        {
            float rw = 110.0f;
            if (isHovered(cx, ly, cw - rw - 6, bh) && justClicked()) nameActive = false;
            drawInput(ui, worldSeed, "42", cx, ly, cw - rw - 6, !nameActive, showCursor);
            if (smallButton(ui, theme, "Random", cx + cw - rw, ly, rw, bh)) {
                std::random_device rd;
                worldSeed = std::to_string(rd() % 1000000u);
            }
        }
        ly += bh + rowGap;

        // ── Mode players start in ─────────────────────────
        rowLabel(ui, theme, "Mode", lx, ly, bh, true);
        {
            const GameMode choices[3] = { GameMode::Survival, GameMode::Dev, GameMode::Spectator };
            int sel = worldMode == GameMode::Survival ? 0 : worldMode == GameMode::Dev ? 1 : 2;
            int c = choiceRow(ui, theme, cx, ly, cw,
                              { rulesFor(choices[0], false).name, rulesFor(choices[1], false).name,
                                rulesFor(choices[2], false).name }, sel);
            if (c >= 0) worldMode = choices[c];
        }
        ly += bh + rowGap;

        // ── World type, and what it is ────────────────────
        rowLabel(ui, theme, "Type", lx, ly, bh, true);
        {
            static const WorldType ORDER[] = { WorldType::Starter, WorldType::Island, WorldType::Valley, WorldType::Slice,   // (Slice: which of them is the Version row below)
                                               WorldType::Caribbean, WorldType::Sky, WorldType::SingleBiome, WorldType::Classic, WorldType::Flat, WorldType::Dungeon };
            constexpr int TYPES = (int)(sizeof(ORDER) / sizeof(ORDER[0]));
            // two rows: the names don't fit in one (shorter names
            // on the buttons; the blurb under them says what each is)
            for (int row = 0; row < 2; row++) {
                const int k0 = row == 0 ? 0 : 5, k1 = row == 0 ? 5 : TYPES;
                std::vector<std::string> names;
                int sel = -1;
                for (int k = k0; k < k1; k++) {
                    names.push_back(ORDER[k] == WorldType::Caribbean ? "Resort" : ORDER[k] == WorldType::SingleBiome ? "Biome" : ORDER[k] == WorldType::Sky ? "Mushroom" : ORDER[k] == WorldType::Starter ? "Starter" : ORDER[k] == WorldType::Slice ? "Slice" :
                                    worldTypeName(ORDER[k]));
                    if (ORDER[k] == worldType || (ORDER[k] == WorldType::Slice && isSlice2(worldType))) sel = k - k0;
                }
                int c = choiceRow(ui, theme, cx, ly, cw, names, sel);
                if (c >= 0) worldType = ORDER[k0 + c] == WorldType::Slice ? (isSlice2(worldType) || worldType == WorldType::Slice ? worldType : WorldType::Slice3) : ORDER[k0 + c];
                if (row == 0) ly += bh + 4.0f;
            }
        }
        ly += bh + 6.0f;
        ly += wrapText(ui, worldTypeBlurb(worldType), cx, ly, cw, theme.textDim) + 4.0f;

        // ── Options of this type only ─────────────────────
        {
            float lineY = ly + 6.0f;
            float lineCol[4] = { theme.border[0], theme.border[1], theme.border[2], theme.border[3] };
            ui.drawRect(lx, lineY, iw, 1.0f, lineCol);
            ly += 16.0f;
        }
        if (worldType == WorldType::Island) {
            rowLabel(ui, theme, "Size", lx, ly, bh, true);
            int sel = islandSize <= 72 ? 0 : islandSize <= 96 ? 1 : 2;
            int c = choiceRow(ui, theme, cx, ly, cw, { "Small", "Medium", "Large" }, sel);
            if (c >= 0) islandSize = ISLAND_SIZES[c];
            ly += bh + rowGap;
        }
        if (worldType == WorldType::Slice || isSlice2(worldType)) {
            rowLabel(ui, theme, "Version", lx, ly, bh, true);
            static const WorldType V[3] = { WorldType::Slice, WorldType::Slice2, WorldType::Slice3 };
            int c = choiceRow(ui, theme, cx, ly, cw, { "Slice 1", "Slice 2", "Slice 3" }, worldType == V[0] ? 0 : worldType == V[1] ? 1 : 2);
            if (c >= 0) worldType = V[c];
            ly += bh + rowGap;
        }
        if (worldType == WorldType::Slice2) {
            // where you start: the spawn beach, or the Glimmer portal (the first seed up with a
            // Glimmer meadow; Eddie, 2026-12-13: "an option to open the world normally or open
            // the glimmer portal". An unlock later)
            rowLabel(ui, theme, "Start", lx, ly, bh, true);
            int c = choiceRow(ui, theme, cx, ly, cw, { "Beach", "Glimmer portal" }, glimmerStart ? 1 : 0);
            if (c >= 0) glimmerStart = c == 1;
            ly += bh + rowGap;
        }
        if (worldType == WorldType::Slice3) {
            // (Eddie, 2026-12-21: "a few size toggles ... toggles for the windiness of the trails")
            std::vector<std::string> names;
            for (int i = 0; i < slice2::SIZES3; i++) names.push_back(slice2::size3(i).name);
            rowLabel(ui, theme, "Size", lx, ly, bh, true);
            int c = choiceRow(ui, theme, cx, ly, cw, names, genParams.sliceSize);
            if (c >= 0) genParams.sliceSize = c;
            ly += bh + rowGap;
            names.clear();
            for (int i = 0; i < slice2::WINDS3; i++) names.push_back(slice2::wind3(i).name);
            rowLabel(ui, theme, "Trails", lx, ly, bh, true);
            c = choiceRow(ui, theme, cx, ly, cw, names, genParams.sliceTrails);
            if (c >= 0) genParams.sliceTrails = c;
            ly += bh + rowGap;
        }
        if (worldType == WorldType::SingleBiome) {
            rowLabel(ui, theme, "Biome", lx, ly, bh, true);
            std::vector<int> all = singleBiomeChoices();
            singleBiome = cyclePicker(ui, theme, cx, ly, cw, bh, all, singleBiome,
                                      [](int b) { return std::string(island::biomeInfo(b).name); });
            ly += bh + rowGap;
        }
        if (worldTypeShaped(worldType)) {
            rowLabel(ui, theme, "Rivers", lx, ly, bh, true);
            std::vector<std::string> opts;
            for (int t = 0; t < (int)TerrainStyle::COUNT; t++) opts.push_back(terrainStyleName((TerrainStyle)t));
            int c = choiceRow(ui, theme, cx, ly, cw, opts, (int)terrain);
            if (c >= 0) terrain = (TerrainStyle)c;
            ly += bh + rowGap;
            std::string label = genParams.isDefault() ? "World settings..." : "World settings...  (changed)";
            if (smallButton(ui, theme, label.c_str(), cx, ly, cw, bh)) { genOpen = true; genDrag = -1; }
            ly += bh + rowGap;
        }
        if (worldType == WorldType::Classic) {
            fitText(ui, "32 x 32 chunks of hills and forest.", lx, ly + 6, iw, theme.textDim);
            ly += bh + rowGap;
        }
        if (worldType == WorldType::Dungeon) {
            rowLabel(ui, theme, "Theme", lx, ly, bh, true);
            choiceRow(ui, theme, cx, ly, cw, { "Crypt" }, 0);
            ly += bh + rowGap;
        }
        if (worldType != WorldType::Flat && worldType != WorldType::Dungeon) {
            // two toggles in a row (the page has no height for a row each): roaming spawns
            // (sim/Roaming.h; console roaming on|off later), and what grows on dry land besides trees
            // and grass blades (console landplants). A flat world has its own Grows and Extras rows
            rowLabel(ui, theme, "Extras", lx, ly, bh, true);
            const char* names[2] = { "Enemies", "Plants" };
            const float g = 6.0f, w2 = (cw - g) / 2.0f;
            for (int k = 0; k < 2; k++) {
                const float bx = cx + k * (w2 + g);
                const bool on = k == 0 ? getNewWorldRoaming() : landPlants;
                const bool hov = isHovered(bx, ly, w2, bh);
                ui.drawRect(bx, ly, w2, bh, (on || hov) ? theme.buttonBgHover : theme.buttonBg);
                ui.drawBorder(bx, ly, w2, bh, on ? theme.accent : theme.buttonBorder, on ? 2.0f : 1.0f);
                ui.drawTextCentered(names[k], bx, ly, w2, bh, on ? theme.textHover : theme.textDim, 2);
                if (hov && justClicked()) { if (k == 0) roaming = on ? 0 : 1; else landPlants = !landPlants; }
            }
            ly += bh + rowGap;
        }
        if (worldType != WorldType::Dungeon && !(worldType == WorldType::Slice2 && glimmerStart)) {
            rowLabel(ui, theme, "Portal", lx, ly, bh, true);
            int c = choiceRow(ui, theme, cx, ly, cw, { "At spawn", "None" }, getNewWorldPortal() ? 0 : 1);
            if (c >= 0) portal = c == 0 ? 1 : 0;
            ly += bh + rowGap;
        }
        if (worldType == WorldType::Flat) {
            rowLabel(ui, theme, "Ground", lx, ly, bh, true);
            {
                const auto& G = FlatOptions::grounds();
                std::vector<int> idx;
                int cur = 0;
                for (int k = 0; k < (int)G.size(); k++) { idx.push_back(k); if (flat.ground == G[(size_t)k].first) cur = k; }
                int k = cyclePicker(ui, theme, cx, ly, cw, bh, idx, cur,
                                    [&G](int i) { return std::string(G[(size_t)i].second); });
                flat.ground = G[(size_t)k].first;
            }
            ly += bh + rowGap;
            // what grows: three toggles in a row
            rowLabel(ui, theme, "Grows", lx, ly, bh, true);
            {
                bool* v[3] = { &flat.trees, &flat.plants, &flat.decor };
                const char* names[3] = { "Trees", "Plants", "Decor" };
                float g = 6.0f, w3 = (cw - g * 2) / 3.0f;
                for (int k = 0; k < 3; k++) {
                    float bx = cx + k * (w3 + g);
                    bool hov = isHovered(bx, ly, w3, bh), on = *v[k];
                    ui.drawRect(bx, ly, w3, bh, (on || hov) ? theme.buttonBgHover : theme.buttonBg);
                    ui.drawBorder(bx, ly, w3, bh, on ? theme.accent : theme.buttonBorder, on ? 2.0f : 1.0f);
                    ui.drawTextCentered(names[k], bx, ly, w3, bh, on ? theme.textHover : theme.textDim, 2);
                    if (hov && justClicked()) *v[k] = !*v[k];
                }
            }
            ly += bh + 4.0f;
            ly += wrapText(ui, "plants: grass and flowers. decor: bushes, logs, stones", cx, ly, cw, theme.textDim) + 4.0f;
            bool any = flat.anyDecoration();
            rowLabel(ui, theme, "Biome", lx, ly, bh, any);
            if (any) {
                std::vector<int> all = singleBiomeChoices();
                flat.biome = cyclePicker(ui, theme, cx, ly, cw, bh, all, flat.biome,
                                         [](int b) { return std::string(island::biomeInfo(b).name); });
            } else {
                fitText(ui, "nothing grows", cx + 8, ly + (bh - 16) * 0.5f, cw, theme.textDim);
            }
            ly += bh + rowGap;
            // a village to test building in, from the blueprints; roaming
            // enemies (sim/Roaming.h): two toggles in a row
            rowLabel(ui, theme, "Extras", lx, ly, bh, true);
            {
                const char* names[2] = { "Village", "Enemies" };
                float g = 6.0f, w2 = (cw - g) / 2.0f;
                for (int k = 0; k < 2; k++) {
                    float bx = cx + k * (w2 + g);
                    bool on = k == 0 ? flat.village : getNewWorldRoaming();
                    bool hov = isHovered(bx, ly, w2, bh);
                    ui.drawRect(bx, ly, w2, bh, (on || hov) ? theme.buttonBgHover : theme.buttonBg);
                    ui.drawBorder(bx, ly, w2, bh, on ? theme.accent : theme.buttonBorder, on ? 2.0f : 1.0f);
                    ui.drawTextCentered(names[k], bx, ly, w2, bh, on ? theme.textHover : theme.textDim, 2);
                    if (hov && justClicked()) { if (k == 0) flat.village = !flat.village; else roaming = on ? 0 : 1; }
                }
            }
            ly += bh + rowGap;
        }

        }   // !copyFrom

        // ── Buttons: under the preview, so the options have the
        // whole left column (2026-11-29, Claude)
        float bw = (float)theme.buttonW;
        float mapX = lx + iw + 30.0f;
        float mapW = px + pw - pad - mapX;
        ly = py + ph - pad - bh;                // buttons sit on the panel's bottom edge
        float createX = mapX;
        float backX   = mapX + mapW - bw;
        bool createHov = isHovered(createX, ly, bw, bh);
        bool backHov   = isHovered(backX,   ly, bw, bh);
        drawButton(ui, "Create World", createX, ly, createHov);
        drawButton(ui, "Back",         backX,   ly, backHov);

        // ── Preview, right column, above the buttons ──────
        drawPreview(ui, theme, mapX, py + pad, mapW, ph - pad * 2 - bh - 10.0f);

        if (createHov && justClicked() && !(copyFrom && devSaves.empty())) {
            if (worldName.empty()) worldName = copyFrom ? copyOf : "New World";
            return ScreenResult::NewWorld;
        }
        if (backHov && justClicked()) state = State::Main;

        handleTextInput();
        return ScreenResult::Continue;
    }

    // ── World Settings ────────────────────────────────────
    // Sliders for every generation value, defaults as tuned.
    // Pages: Terrain, Features, Biomes (a weight per biome)
    void drawWorldSettings(UIRenderer& ui, const UITheme& theme, float lx, float ly, float iw, float bottom) {
        ui.drawText("World Settings", lx, ly, theme.title, 2);
        ly += 28.0f;
        {   // page tabs
            static const char* PAGES[3] = { "Terrain", "Features", "Biomes" };
            float tw = (iw - 8) / 3.0f;
            for (int i = 0; i < 3; i++) {
                float tx = lx + i * (tw + 4);
                bool on = genPage == i, hov = isHovered(tx, ly, tw, 28);
                ui.drawRect(tx, ly, tw, 28, on || hov ? theme.buttonBgHover : theme.buttonBg);
                ui.drawBorder(tx, ly, tw, 28, on ? theme.accent : theme.buttonBorder, on ? 2.0f : 1.0f);
                ui.drawTextCentered(PAGES[i], tx, ly, tw, 28, on ? theme.textHover : theme.text, 2);
                if (hov && justClicked()) { genPage = i; genDrag = -1; }
            }
        }
        ly += 40.0f;
        if (!mousePressed) genDrag = -1;

        // one slider: label left, value right, track under
        auto slider = [&](int id, const char* label, float& v, float lo, float hi, float def, bool whole,
                          float x, float y, float w, int scale) {
            bool changed = v != def;
            ui.drawText(label, x, y, changed ? theme.accent : theme.text, scale);
            char b[24];
            if (whole) std::snprintf(b, sizeof(b), lo >= 30.0f ? "%d deg" : "%d", (int)(v + 0.5f));
            else       std::snprintf(b, sizeof(b), "x%.2f", v);
            ui.drawText(b, x + w - ui.textWidth(b, scale), y, changed ? theme.accent : theme.textDim, scale);
            float ty = y + (scale == 2 ? 20.0f : 12.0f), th = 6.0f;
            float t = (v - lo) / (hi - lo);
            ui.drawRect(x, ty, w, th, theme.inputBg);
            ui.drawRect(x, ty, w * t, th, theme.buttonBg);
            float dmark = x + w * (def - lo) / (hi - lo);
            ui.drawRect(dmark - 1, ty - 3, 2, th + 6, theme.border);          // the default
            ui.drawBorder(x, ty, w, th, theme.border, 1.0f);
            ui.drawRect(x + w * t - 5, ty - 5, 10, th + 10, genDrag == id ? theme.textHover : theme.accent);
            if (justClicked() && isHovered(x - 6, ty - 8, w + 12, th + 16)) genDrag = id;
            if (genDrag == id) {
                float f = std::clamp((float)(mouseX - x) / w, 0.0f, 1.0f);
                v = lo + f * (hi - lo);
                if (whole) v = (float)(int)(v + 0.5f);
                else if (std::fabs(v - def) < (hi - lo) * 0.02f) v = def;   // snap to the default
            }
        };

        if (genPage < 2) {
            const char* page = genPage == 0 ? "Terrain" : "Features";
            const auto& P = WorldGenParams::params();
            int id = 0;
            for (size_t i = 0; i < P.size(); i++) {
                if (std::string(P[i].page) != page) continue;
                slider((int)i, P[i].name, genParams.v[i], P[i].lo, P[i].hi, P[i].def, P[i].whole, lx, ly, iw, 2);
                ly += 44.0f;
                id++;
            }
        } else {
            ui.drawText("How often each biome is chosen", lx, ly, theme.textDim, 1);
            ly += 16.0f;
            std::vector<int> all = singleBiomeChoices();
            int rows = ((int)all.size() + 1) / 2;
            float cw = (iw - 16) / 2.0f;
            for (int k = 0; k < (int)all.size(); k++) {
                int b = all[k];
                float x = lx + (k / rows) * (cw + 16), y = ly + (k % rows) * 30.0f;
                slider(100 + b, island::biomeInfo(b).name, genParams.biomeWeight[(size_t)b], 0.0f, 3.0f, 1.0f, false,
                       x, y, cw, 1);
            }
        }
        genParams.clamp();

        // Defaults / Done
        float bh = 32.0f, bw = (iw - 10) / 2.0f, by = bottom - bh;
        bool defHov = isHovered(lx, by, bw, bh), doneHov = isHovered(lx + bw + 10, by, bw, bh);
        for (int k = 0; k < 2; k++) {
            float x = lx + k * (bw + 10);
            bool hov = k ? doneHov : defHov;
            ui.drawRect(x, by, bw, bh, hov ? theme.buttonBgHover : theme.buttonBg);
            ui.drawBorder(x, by, bw, bh, theme.buttonBorder, 1.0f);
            ui.drawTextCentered(k ? "Done" : (genPage == 2 ? "Reset biomes" : "Reset page"), x, by, bw, bh,
                                hov ? theme.textHover : theme.text, 2);
        }
        if (defHov && justClicked()) {
            if (genPage == 2) genParams.biomeWeight.fill(1.0f);
            else {
                const char* page = genPage == 0 ? "Terrain" : "Features";
                for (size_t i = 0; i < genParams.v.size(); i++)
                    if (std::string(WorldGenParams::params()[i].page) == page) genParams.v[i] = WorldGenParams::params()[i].def;
            }
        }
        if (doneHov && justClicked()) { genOpen = false; genDrag = -1; }
    }

    // The right-hand column: the island map, or a note for
    // world types without a map
    // Valley worlds: the chart from above (worldgen/ValleyChart.h), its
    // biome cells shaded by height, the lake, the river and its
    // tributaries, the waterfalls and the gate (2026-11-29, Claude)
    void drawValleyPreview(UIRenderer& ui, const UITheme& theme, float x, float y, float w, float h) {
        const uint64_t seed = getNewWorldSeed();
        if (seed != valleySeed || !valleyChart) {
            valleySeed = seed;
            valley::Params P;
            P.seed = (uint32_t)(seed % 1000000007ull) + 1u;   // as ValleyGenerator does
            valley::applyStyle(P, valley::styleForSeed(seed));   // (a new valley's style: by its seed, as createWorld picks it)
            auto t0 = std::chrono::steady_clock::now();
            valleyChart = std::make_unique<valley::Chart>(valley::build(P));
            valleyMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
            // colours at half the chart's size (128 x 128 rectangles)
            static const uint32_t COL[valley::BIOMES] = { 0x3c78c8, 0xeef2f6, 0x8a8a86, 0x9a8a5a, 0x2f6a3e, 0x3e7a34,
                                                          0x8fbf5a, 0xa6cc62, 0xb8a868, 0x6a8a5a, 0xd8cc94 };
            const valley::Chart& C = *valleyChart;
            const int G = valley::Chart::G, S = G / 2;
            valleyCols.assign((size_t)S * S, 0);
            for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
                const int x2 = i * 2, y2 = j * 2, k = y2 * G + x2;
                const bool still = C.lake[(size_t)k] || (!C.pond.empty() && C.pond[(size_t)k] >= 0);   // (the lakes, the basin, the ponds)
                uint32_t c = still ? COL[valley::LAKE] : COL[C.biomeAt(k)];
                auto el = [&](int a, int b) { a = std::clamp(a, 0, G - 1); b = std::clamp(b, 0, G - 1); return C.H[(size_t)(b * G + a)]; };
                float shade = still ? 1.0f : std::clamp(1.0f + (el(x2 - 2, y2 - 2) - el(x2 + 2, y2 + 2)) * 6.0f, 0.6f, 1.35f);
                const uint32_t r = (uint32_t)std::min(255.0f, ((c >> 16) & 255) * shade), g = (uint32_t)std::min(255.0f, ((c >> 8) & 255) * shade),
                               b = (uint32_t)std::min(255.0f, (c & 255) * shade);
                valleyCols[(size_t)(j * S + i)] = (r << 16) | (g << 8) | b;
            }
        }
        const valley::Chart& C = *valleyChart;
        const int G = valley::Chart::G, S = G / 2;
        ui.drawText("Valley", x, y, theme.title, 2);
        float top = y + 32;
        float side = std::min(w, h - (top - y) - 60.0f);
        float cell = side / S, mx = x + (w - side) * 0.5f, my = top;
        for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
            const uint32_t c = valleyCols[(size_t)(j * S + i)];
            float col[4] = { (float)((c >> 16) & 255), (float)((c >> 8) & 255), (float)(c & 255), 255.0f };
            float x0 = std::floor(mx + i * cell), y0 = std::floor(my + j * cell);
            float x1 = std::floor(mx + (i + 1) * cell), y1 = std::floor(my + (j + 1) * cell);
            ui.drawRect(x0, y0, x1 - x0, y1 - y0, col);
        }
        const float k = side / G;   // chart samples to pixels
        auto line = [&](const valley::Line& L, float scale) {
            float c[4] = { 60, 130, 220, 255 };
            for (size_t n = 0; n < L.pts.size(); n++) {
                const float r = std::max(1.0f, L.width[n] * k * scale);
                ui.drawRect(mx + L.pts[n].x * k - r, my + L.pts[n].y * k - r, r * 2, r * 2, c);
            }
        };
        for (const valley::Line& t : C.tribs) line(t, 0.6f);
        line(C.river, 0.8f);
        for (const valley::Fall& f : C.falls) {
            float c[4] = { 255, 255, 255, 255 };
            ui.drawRect(mx + f.at.x * k - 3, my + f.at.y * k - 3, 6, 6, c);
        }
        {   // where you start: by the river, where it reaches the basin lake
            float c[4] = { 240, 200, 60, 255 };
            const glm::vec2 g = C.river.pts.back();
            ui.drawRect(mx + g.x * k - 4, std::min(my + side - 8, my + g.y * k - 4), 8, 8, c);
        }
        ui.drawBorder(mx, my, side, side, theme.border, 1.0f);
        float ty = my + side + 8;
        char buf[160];
        const int nf = (int)C.falls.size(), nt = (int)C.tribs.size();
        const int np = std::max(0, (int)C.ponds.size() - 1);   // (the first is the basin lake)
        std::snprintf(buf, sizeof buf, "%s   %d waterfall%s, %d stream%s, %d pond%s", valleyChart->P.style == valley::STYLE_CANYON ? "Canyon country" : "Northeast woods",
                      nf, nf == 1 ? "" : "s", nt, nt == 1 ? "" : "s", np, np == 1 ? "" : "s");
        fitText(ui, buf, x, ty, w, theme.text);
        fitText(ui, "yellow: where you start   white: waterfalls", x, ty + 22, w, theme.textDim);
    }

    // The Vertical Slice: its chart from above (worldgen/SliceChart.h), as the
    // browser mock-up draws it: sections by kind, lakes, roads, and its places
    // (the start, the portal, the fishing shack, the bonfires, the landmarks)
    // (2026-12-04, Claude)
    void drawSlicePreview(UIRenderer& ui, const UITheme& theme, float x, float y, float w, float h) {
        const uint64_t seed = getNewWorldSeed();
        const int G = slice::G, S = G / 2;
        if (seed != sliceSeed || !sliceChart) {
            sliceSeed = seed;
            slice::Params P;
            P.seed = (uint32_t)(seed % 1000000007ull);     // (as SliceGenerator does)
            if (!P.seed) P.seed = slice::DEFAULT_SEED;
            auto t0 = std::chrono::steady_clock::now();
            sliceChart = std::make_unique<slice::Chart>(slice::build(P));
            sliceMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const slice::Chart& C = *sliceChart;
            sliceCols.assign((size_t)S * S, 0);
            for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
                const int k = (j * 2) * G + i * 2;
                uint32_t c = 0;
                if (C.water[(size_t)k]) c = 0x347cbe;
                else if (C.road[(size_t)k]) c = 0xf2deaa;
                else if (C.shore[(size_t)k]) c = 0xd6c48c;
                else switch (C.kindAt(k)) {
                    case slice::MOUNTAIN: c = 0x8a8480; break;
                    case slice::MAPLE:    c = 0xb0482c; break;
                    case slice::PLAINS:   c = 0x96c460; break;
                    case slice::WOODS:    c = 0xbabe5c; break;
                    case slice::HOLLOW:   c = 0x9268c4; break;
                    default:              c = 0x96c460; break;
                }
                // (the sections' edges a shade darker)
                if (!C.water[(size_t)k] && i < S - 1 && j < S - 1 && (C.cellOf[(size_t)k] != C.cellOf[(size_t)k + 2] || C.cellOf[(size_t)k] != C.cellOf[(size_t)(k + 2 * G)])) {
                    const uint32_t r = ((c >> 16) & 255) * 4 / 5, g = ((c >> 8) & 255) * 4 / 5, b = (c & 255) * 4 / 5;
                    c = (r << 16) | (g << 8) | b;
                }
                sliceCols[(size_t)(j * S + i)] = c;
            }
        }
        const slice::Chart& C = *sliceChart;
        ui.drawText("Vertical Slice", x, y, theme.title, 2);
        const float top = y + 32;
        const float side = std::min(w, h - (top - y) - 60.0f);
        const float cell = side / S, mx = x + (w - side) * 0.5f, my = top;
        for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
            const uint32_t c = sliceCols[(size_t)(j * S + i)];
            float col[4] = { (float)((c >> 16) & 255), (float)((c >> 8) & 255), (float)(c & 255), 255.0f };
            const float x0 = std::floor(mx + i * cell), y0 = std::floor(my + j * cell);
            const float x1 = std::floor(mx + (i + 1) * cell), y1 = std::floor(my + (j + 1) * cell);
            ui.drawRect(x0, y0, x1 - x0, y1 - y0, col);
        }
        const float k = side / G;   // samples to pixels
        auto dot = [&](int s, float r, const float c[4]) {
            if (s < 0) return;
            ui.drawRect(mx + (s % G + 0.5f) * k - r, my + (s / G + 0.5f) * k - r, r * 2, r * 2, c);
        };
        static const float FIRE[4] = { 255, 154, 31, 255 }, LANDMARK[4] = { 255, 210, 63, 255 }, PORTAL[4] = { 124, 242, 224, 255 },
                           SHACK[4] = { 255, 255, 255, 255 }, START[4] = { 255, 92, 138, 255 };
        for (int f : C.fires) dot(f, 3.0f, FIRE);
        for (const slice::Landmark& L : C.landmarks) dot(L.k, 3.0f, LANDMARK);
        dot(C.shack, 3.0f, SHACK);
        dot(C.portal, 4.0f, PORTAL);
        dot(C.start, 4.0f, START);
        for (const slice::Lake& L : C.lakes) {
            const std::string n = L.name;
            const float tw = (float)ui.textWidth(n, 1);
            ui.drawText(n, mx + (L.cx + 0.5f) * k - tw * 0.5f, my + (L.cy + 0.5f) * k - 6.0f, theme.text, 1);
        }
        ui.drawBorder(mx, my, side, side, theme.border, 1.0f);
        const float ty = my + side + 8;
        char buf[160];
        int roads = 0; float len = 0;
        for (const slice::Road& r : C.roads) if (!r.ring && !r.spur) { roads++; len += r.length(); }
        std::snprintf(buf, sizeof buf, "%d lakes, %d roads (%.0f ft), %d landmarks, %d bonfires", (int)C.lakes.size(), roads, len / 3.0f,
                      (int)C.landmarks.size(), (int)C.fires.size());
        fitText(ui, buf, x, ty, w, theme.text);
        fitText(ui, "pink: start  cyan: portal  white: fishing shack  orange: bonfires  yellow: landmarks", x, ty + 22, w, theme.textDim);
    }

    // Vertical Slice 2: its chart from above (worldgen/SliceChart2.h), coloured by biome as
    // the in-game map (ui/WorldMap.h slice2Colour): the sea, cliffs, lakes, rivers, roads and
    // trails, its places. With the Glimmer portal start, the seed it steps to (the first up
    // with a Glimmer meadow) and the portal there
    void drawSlice2Preview(UIRenderer& ui, const UITheme& theme, float x, float y, float w, float h) {
        const uint64_t seed = getNewWorldSeed();
        const int S = slice::G / 2;
        const bool three = worldType == WorldType::Slice3, glimmerStart = !three && this->glimmerStart;
        const int want3 = three ? genParams.sliceSize * 16 + genParams.sliceTrails : -1;
        if (seed != slice2Seed || glimmerStart != slice2Glim || want3 != slice3Shown || !slice2Chart) {
            slice2Seed = seed; slice2Glim = glimmerStart; slice2Found = -1; slice3Shown = want3;
            slice2::Params P;
            P.seed = (int)(seed % 1000000007ull);
            if (!P.seed) P.seed = (int)slice2::DEFAULT_SEED;
            if (three) P = slice2::params3(P.seed, genParams.sliceSize, genParams.sliceTrails);
            slice2Chart = std::make_unique<slice::Chart>();
            if (glimmerStart) slice2Found = slice2::glimmerSeed(P.seed, slice2Chart.get());
            if (!glimmerStart || slice2Found < 0) *slice2Chart = slice2::build(P);
            slice2Cols = worldmap::slice2Colours(*slice2Chart, S);
        }
        const slice::Chart& C = *slice2Chart;
        ui.drawText(three ? "Vertical Slice 3" : "Vertical Slice 2", x, y, theme.title, 2);
        int from, G; worldmap::slice2View(C, from, G);          // (the part of the chart shown: its corner, its side)
        const float top = y + 32;
        const float side = std::min(w, h - (top - y) - 60.0f);
        const float cell = side / S, mx = x + (w - side) * 0.5f, my = top;
        for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
            const uint32_t c = slice2Cols[(size_t)(j * S + i)];
            float col[4] = { (float)((c >> 16) & 255), (float)((c >> 8) & 255), (float)(c & 255), 255.0f };
            const float x0 = std::floor(mx + i * cell), y0 = std::floor(my + j * cell);
            const float x1 = std::floor(mx + (i + 1) * cell), y1 = std::floor(my + (j + 1) * cell);
            ui.drawRect(x0, y0, x1 - x0, y1 - y0, col);
        }
        const float k = side / G;
        auto dot = [&](int s, float r, const float c[4]) {
            if (s < 0) return;
            ui.drawRect(mx + (s % slice::G - from + 0.5f) * k - r, my + (s / slice::G - from + 0.5f) * k - r, r * 2, r * 2, c);
        };
        static const float FIRE[4] = { 255, 154, 31, 255 }, LANDMARK[4] = { 255, 210, 63, 255 }, PORTAL[4] = { 124, 242, 224, 255 },
                           SHACK[4] = { 255, 255, 255, 255 }, START[4] = { 255, 92, 138, 255 }, RARE[4] = { 255, 92, 240, 255 };
        for (int f : C.fires) dot(f, 3.0f, FIRE);
        for (const slice::Landmark& L : C.landmarks) dot(L.k, 3.0f, LANDMARK);
        dot(C.rare, 4.0f, RARE);
        dot(C.shack, 3.0f, SHACK);
        dot(glimmerStart && C.glimmer >= 0 ? C.glimmer : C.portal, 4.0f, PORTAL);
        if (!glimmerStart) dot(C.start, 4.0f, START);
        for (const slice::Lake& L : C.lakes) {
            const float tw = (float)ui.textWidth(L.name, 1);
            ui.drawText(L.name, mx + (L.cx - from + 0.5f) * k - tw * 0.5f, my + (L.cy - from + 0.5f) * k - 6.0f, theme.text, 1);
        }
        ui.drawBorder(mx, my, side, side, theme.border, 1.0f);
        const float ty = my + side + 8;
        char buf[200];
        if (glimmerStart)
            std::snprintf(buf, sizeof buf, slice2Found >= 0 ? "Glimmer portal: seed %d has a Glimmer meadow (the world's seed)" : "No Glimmer meadow in 200 seeds from %d",
                          slice2Found >= 0 ? slice2Found : (int)(seed % 1000000007ull));
        else
            std::snprintf(buf, sizeof buf, "%d lakes, %d rivers, %d landmarks%s", (int)C.lakes.size(), (int)C.rivers.size(), (int)C.landmarks.size(),
                          C.rare >= 0 ? ", and a Glimmer meadow" : "");
        fitText(ui, buf, x, ty, w, theme.text);
        wrapText(ui, glimmerStart ? "cyan: the Glimmer portal  pink: rare landmark  white: shack  orange: bonfires  yellow: landmarks"
                                 : "pink: start  cyan: portal  magenta: rare landmark  white: shack  orange: bonfires  yellow: landmarks", x, ty + 22, w, theme.textDim);
    }

    void drawPreview(UIRenderer& ui, const UITheme& theme, float x, float y, float w, float h) {
        if (copyFrom) {
            // the dev world being copied: what its world file says
            ui.drawText("Copy of a dev world", x, y, theme.title, 2);
            if (devSaves.empty()) {
                wrapText(ui, "There are no dev worlds yet. Make one: New World, Save in: Dev worlds. "
                             "Stage enemies, spawners and items in it, then Esc, Save.", x, y + 34, w, theme.textDim);
                return;
            }
            if (copyInfoFor != copyOf) {
                copyInfoFor = copyOf;
                copyInfo.clear();
                std::ifstream f(std::string(WorldSaveManager::rootFor(true)) + "/" + copyOf + "/world.vxrp");
                for (std::string l; std::getline(f, l);) {
                    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
                    if (l.rfind("type=", 0) == 0) copyInfo.push_back(std::string("type: ") + worldTypeName(worldTypeFromKey(l.substr(5))));
                    else if (l.rfind("size=", 0) == 0) copyInfo.push_back("size: " + l.substr(5) + " x " + l.substr(5) + " chunks");
                    else if (l.rfind("mode=", 0) == 0) copyInfo.push_back("starts in: " + l.substr(5));
                    else if (l.rfind("flat.ground=", 0) == 0) copyInfo.push_back("ground: " + std::string(FlatOptions::groundLabel(l.substr(12))));
                }
                std::error_code ec;
                int structs = 0, npcs = 0;
                std::ifstream sf(std::string(WorldSaveManager::rootFor(true)) + "/" + copyOf + "/structures.dat");
                for (std::string l; std::getline(sf, l);) if (l.rfind("inst ", 0) == 0) structs++;
                std::ifstream nf(std::string(WorldSaveManager::rootFor(true)) + "/" + copyOf + "/npcs.dat");
                for (std::string l; std::getline(nf, l);) if (!l.empty() && l.rfind("npcs ", 0) != 0) npcs++;
                copyInfo.push_back(std::to_string(structs) + " structures, " + std::to_string(npcs) + " NPCs");
            }
            fitText(ui, copyOf, x, y + 34, w, theme.accent);
            float ty = y + 66;
            for (const std::string& l : copyInfo) { fitText(ui, l, x, ty, w, theme.text); ty += 24; }
            return;
        }
        if (worldType == WorldType::Classic) {
            ui.drawText("Classic", x, y, theme.title, 2);
            ui.drawText("Rolling hills and forest.", x, y + 30, theme.text, 2);
            ui.drawText("32 x 32 chunks, 0.26 mi", x, y + 52, theme.textDim, 2);
            return;
        }
        if (worldType == WorldType::Flat) {
            // the field: its ground block, and what grows on it
            ui.drawText("Flat", x, y, theme.title, 2);
            float iy = y + 34;
            uint16_t block = gRegistry.getIDByName(flat.ground);
            uint16_t item = block ? gItems.itemForBlock(block) : 0;
            float s = std::min(140.0f, w * 0.5f);
            if (item) drawItemIcon(ui, gItems.get(item), x, iy, s);
            float tx = x + s + 18, ty = iy + 8;
            fitText(ui, std::string(FlatOptions::groundLabel(flat.ground)) + " field", tx, ty, w - s - 18, theme.text);
            ty += 24;
            fitText(ui, "32 x 32 chunks, 0.26 mi", tx, ty, w - s - 18, theme.textDim);
            ty += 22;
            fitText(ui, "no hills, water or structures", tx, ty, w - s - 18, theme.textDim);
            iy += s + 24;
            auto line = [&](const char* what, bool on) {
                fitText(ui, what, x, iy, w, on ? theme.text : theme.textDim);
                iy += 24;
            };
            line(flat.trees ? "trees in patches" : "no trees", flat.trees);
            line(flat.plants ? "grass and flowers" : "no grass or flowers", flat.plants);
            line(flat.decor ? "bushes, logs and stones" : "no bushes, logs or stones", flat.decor);
            if (flat.anyDecoration())
                fitText(ui, std::string("as they grow in: ") + island::biomeInfo(flat.biome).name, x, iy + 6, w, theme.accent);
            return;
        }

        if (worldType == WorldType::Dungeon) {
            // the layout from above, one level beside the next, coloured
            // by what each tile is for (dungeon/Layout.h)
            uint64_t dseed = getNewWorldSeed();
            if (!dungeonTiles) { dungeonTiles = std::make_unique<dungeon::TileSet>(); dungeonTiles->load("crypt"); dungeonSeed = ~0ull; }
            if (dseed != dungeonSeed) {
                dungeonSeed = dseed;
                dungeonOk = !dungeonTiles->all().empty() && dungeonPreview.generate(*dungeonTiles, dseed);
            }
            ui.drawText("Dungeon: crypt", x, y, theme.title, 2);
            if (!dungeonOk) {
                fitText(ui, dungeonTiles->all().empty() ? "no tiles in data/dungeons/crypt/tiles" : "couldn't grow one from this seed: " + dungeonPreview.failure,
                        x, y + 34, w, theme.textDim);
                return;
            }
            const auto& L = dungeonPreview;
            fitText(ui, std::to_string(L.mainRooms) + " rooms on the path, " + std::to_string(L.sideRooms) + " side rooms, " +
                    std::to_string(L.tiles.size()) + " tiles", x, y + 30, w, theme.text);
            int levels = 0;
            for (const auto& t : L.tiles) levels = std::max(levels, t.level + 1);
            // the used part of the grid
            glm::ivec3 lo(1 << 20), hi(-(1 << 20));
            for (const auto& t : L.tiles) { lo = glm::min(lo, t.at); hi = glm::max(hi, t.at + L.variantOf(t).cells); }
            float gap = 16.0f, top = y + 62;
            float spanX = (float)(hi.x - lo.x), spanZ = (float)(hi.z - lo.z);
            float s = std::min((w - gap * (levels - 1)) / std::max(1.0f, spanX * levels), (h - (top - y) - 30) / std::max(1.0f, spanZ));
            for (int lv = 0; lv < levels; lv++) {
                float ox = x + lv * (spanX * s + gap);
                float frame[4] = { theme.border[0], theme.border[1], theme.border[2], 120 };
                ui.drawBorder(ox - 2, top - 2, spanX * s + 4, spanZ * s + 4, frame, 1.0f);
                fitText(ui, lv == 0 ? "top level" : "level " + std::to_string(lv + 1), ox, top + spanZ * s + 6, spanX * s, theme.textDim);
                for (const auto& t : L.tiles) {
                    if (t.level != lv) continue;
                    glm::ivec3 c = L.variantOf(t).cells;
                    float col[4] = { 110, 110, 120, 255 };
                    auto setc = [&](float r, float g, float b) { col[0] = r; col[1] = g; col[2] = b; };
                    if (t.role == "portal") setc(150, 80, 240);
                    else if (t.role == "boss") setc(230, 40, 120);
                    else if (t.role == "main") setc(210, 170, 90);
                    else if (t.role == "stair") setc(90, 200, 230);
                    else if (t.role == "side") setc(90, 180, 100);
                    else if (t.role == "cap") setc(80, 80, 90);
                    else if (t.pathIndex >= 0) setc(150, 130, 100);
                    ui.drawRect(ox + (t.at.x - lo.x) * s + 1, top + (t.at.z - lo.z) * s + 1, c.x * s - 2, c.z * s - 2, col);
                }
            }
            float ky = top + spanZ * s + 34;
            fitText(ui, "portal  path  side  stair  boss", x, ky, w, theme.textDim);
            return;
        }

        if (worldType == WorldType::Starter) {
            // the island from above, from its own generator: the same
            // colours and hill shading as the island chart, its places marked
            const uint64_t sseed = getNewWorldSeed();
            if (!starterGen || sseed != starterSeed) {
                starterSeed = sseed;
                starterGen = std::make_unique<StarterGenerator>(sseed, SkyGenerator::sizeChunks(StarterGenerator::LAYOUT));
                starterCells = starterGen->preview(STARTER_N, starterLo, starterBox);
            }
            const float side = std::min(w, h - 50.0f), cell = side / STARTER_N;
            const float mx = x + (w - side) * 0.5f, my = y;
            for (int j = 0; j < STARTER_N; j++)
            for (int i = 0; i < STARTER_N; i++) {
                const uint32_t c = starterCells[(size_t)j * STARTER_N + i];
                float col[4] = { (float)((c >> 16) & 255), (float)((c >> 8) & 255), (float)(c & 255), 255.0f };
                const float x0 = std::floor(mx + i * cell), y0 = std::floor(my + j * cell);
                ui.drawRect(x0, y0, std::floor(mx + (i + 1) * cell) - x0, std::floor(my + (j + 1) * cell) - y0, col);
            }
            ui.drawBorder(mx, my, side, side, theme.border, 1.0f);
            // the places (as the chart's markers: a square with a black edge)
            const auto& P = starterGen->places();
            const float zLo = starterGen->island("start") ? starterGen->island("start")->z - starterBox * 0.5f : 0.0f;
            auto mark = [&](glm::vec2 at, float r, float g, float b, const char* label) {
                const float cx = mx + (at.x - starterLo) / starterBox * side, cy = my + (at.y - zLo) / starterBox * side;
                const float rr = std::max(3.0f, side / 90.0f);
                float edge[4] = { 0, 0, 0, 255 }, c[4] = { r, g, b, 255 };
                ui.drawRect(cx - rr - 1, cy - rr - 1, rr * 2 + 2, rr * 2 + 2, edge);
                ui.drawRect(cx - rr, cy - rr, rr * 2, rr * 2, c);
                if (label) ui.drawText(label, cx + rr + 3, cy - 6, theme.textHover, 1);
            };
            mark(P.bonfire, 255, 255, 255, "Spawn");
            mark(P.home, 196, 106, 58, nullptr);
            mark(P.gate, 143, 111, 224, "Portal");
            const StarterGenerator::Island* is = starterGen->island("start");
            const int across = is ? (int)std::lround(is->radius * 2.0f) : 0;
            char buf[160];
            std::snprintf(buf, sizeof(buf), "one island, about %d voxels (%d ft) across", across, across / 3);
            fitText(ui, buf, mx, my + side + 8, side, theme.textDim);
            fitText(ui, "A home, a dock, a bonfire and the portal; starts with a sword, a rod, two spells and a grappling hook",
                    mx, my + side + 28, side, theme.textDim);
            return;
        }

        if (worldType == WorldType::Valley) { drawValleyPreview(ui, theme, x, y, w, h); return; }
        if (worldType == WorldType::Slice) { drawSlicePreview(ui, theme, x, y, w, h); return; }
        if (worldType == WorldType::Caribbean) {
            CaribbeanGenerator coast(int(getNewWorldSeed()%1000000),32);
            const float colors[][4]={{.04f,.21f,.46f,1},{.08f,.68f,.77f,1},{.97f,.82f,.52f,1},{.21f,.57f,.27f,1},{.88f,.32f,.37f,1}};
            for(int j=0;j<80;j++) for(int i=0;i<80;i++) {
                int level=coast.getSurfaceY(2048+(i-40)*48,2048+(j-40)*48);
                ui.drawRect(x+i*w/80,y+j*h/80,w/80+1,h/80+1,colors[level<143?0:level<160?1:level<168?2:3]);
            }
            for (const auto& lot : coast.villageSites()) if (lot.name.find("coast_palm")!=0 && lot.name!="coast_banana")
                ui.drawRect(x+w*(.5f+(lot.at.x-2048)/3840.f),y+h*(.5f+(lot.at.y-2048)/3840.f),4,4,colors[4]);
            return;
        }
        if (worldType == WorldType::Slice2 || worldType == WorldType::Slice3) { drawSlice2Preview(ui, theme, x, y, w, h); return; }

        // Rebuild the chart when the seed, size or biome changes
        uint64_t seed = getNewWorldSeed() % 1000000ull;
        int wantSize  = worldType == WorldType::SingleBiome ? CLASSIC_WORLD_SIZE : islandSize;
        int wantBiome = worldType == WorldType::SingleBiome ? singleBiome : -1;
        if (seed != previewSeed || wantSize != previewSize || wantBiome != previewBiome ||
            (!mousePressed && genParams.hash() != previewParams)) {
            previewParams = genParams.hash();
            auto t0 = std::chrono::steady_clock::now();
            preview = wantBiome >= 0 ? island::singleBiomeChart((int)seed, wantBiome, wantSize)
                                     : island::collapseIsland((int)seed, wantSize, genParams);
            previewMs = std::chrono::duration<float, std::milli>(
                std::chrono::steady_clock::now() - t0).count();
            previewSeed = seed;
            previewSize = wantSize;
            previewBiome = wantBiome;
        }

        const int S = preview.size;
        float side = std::min(w, h - 50.0f);
        float cell = side / S;
        float map  = side;
        float mx = x + (w - map) * 0.5f, my = y;

        // One rectangle per cell, coloured by biome
        for (int j = 0; j < S; j++)
        for (int i = 0; i < S; i++) {
            uint32_t c = island::biomeInfo(preview.at(i, j)).color;
            // Hill shading: lit from the north-west, so the
            // mountain and the valleys stand out
            auto el = [&](int x, int y) {
                x = std::clamp(x, 0, S - 1); y = std::clamp(y, 0, S - 1);
                return preview.elev[(size_t)y * S + x];
            };
            float shade = std::clamp(1.0f + (el(i - 1, j - 1) - el(i + 1, j + 1)) * 3.0f, 0.6f, 1.35f);
            float col[4] = { std::min(255.0f, ((c >> 16) & 255) * shade),
                             std::min(255.0f, ((c >> 8) & 255) * shade),
                             std::min(255.0f, (c & 255) * shade), 255.0f };
            float x0 = std::floor(mx + i * cell), y0 = std::floor(my + j * cell);
            float x1 = std::floor(mx + (i + 1) * cell), y1 = std::floor(my + (j + 1) * cell);
            ui.drawRect(x0, y0, x1 - x0, y1 - y0, col);
        }
        ui.drawBorder(mx, my, map, map, theme.border, 1.0f);

        // Markers
        for (const auto& m : preview.markers) {
            float c[4] = {255, 255, 255, 255};
            if (m.kind == "village") { c[0] = 255; c[1] = 160; c[2] = 60; }
            else if (m.kind == "cave") { c[0] = 20; c[1] = 20; c[2] = 20; }
            else if (m.kind == "spring") { c[0] = 80; c[1] = 230; c[2] = 220; }
            else if (m.kind == "lava") { c[0] = 255; c[1] = 90; c[2] = 20; }
            else if (m.kind == "fork") { c[0] = 250; c[1] = 220; c[2] = 120; }
            float r = std::max(3.0f, cell * 0.8f);
            float cx = mx + (m.x + 0.5f) * cell, cy = my + (m.y + 0.5f) * cell;
            float edge[4] = {0, 0, 0, 255};
            ui.drawRect(cx - r - 1, cy - r - 1, r * 2 + 2, r * 2 + 2, edge);
            ui.drawRect(cx - r, cy - r, r * 2, r * 2, c);
            if (m.kind == "spawn" || m.kind == "peak")
                ui.drawText(m.label, cx + r + 3, cy - 6, theme.textHover, 1);
        }

        // Under the map: size, and what the mouse is over
        float ty = my + map + 8;
        char buf[160];
        double miles = S * 128 * 4.0 / 12.0 / 5280.0;
        std::snprintf(buf, sizeof(buf), "%d x %d chunks, %.1f mi", S, S, miles);
        fitText(ui, buf, mx, ty, map, theme.textDim);
        ty += 20;
        if (mouseX >= mx && mouseY >= my && mouseX < mx + map && mouseY < my + map) {
            int ci = (int)((mouseX - mx) / cell), cj = (int)((mouseY - my) / cell);
            int b = preview.at(ci, cj);
            int lb = preview.baseAt(ci, cj);
            float hv = preview.height.empty() ? 0.0f : preview.height[(size_t)cj * S + ci];
            if (lb != b)
                std::snprintf(buf, sizeof(buf), "%s + %s, %d ft", island::biomeInfo(lb).name,
                              island::biomeInfo(b).name, (int)std::lround((hv - 160.0f) / 3.0f));
            else
                std::snprintf(buf, sizeof(buf), "%s, %d ft", island::biomeInfo(b).name,
                              (int)std::lround((hv - 160.0f) / 3.0f));
            fitText(ui, buf, mx, ty, map, theme.textHover);
        } else {
            fitText(ui, "Point at the map for details", mx, ty, map, theme.textDim);
        }
    }

    // Text at scale 1 wrapped to maxW; returns the height used
    float wrapText(UIRenderer& ui, const std::string& t, float x, float y, float maxW, const float* col) {
        std::string line, word;
        float lh = (float)ui.textHeight(1) + 5.0f, used = 0.0f;
        auto flush = [&]() { if (!line.empty()) { ui.drawText(line, x, y + used, col, 1); used += lh; line.clear(); } };
        for (size_t i = 0; i <= t.size(); i++) {
            if (i == t.size() || t[i] == ' ') {
                std::string cand = line.empty() ? word : line + " " + word;
                if (!line.empty() && ui.textWidth(cand, 1) > maxW) { flush(); line = word; }
                else line = cand;
                word.clear();
            } else word += t[i];
        }
        flush();
        return used;
    }

    // Text at scale 2, dropping to scale 1 if it would run past maxW
    void fitText(UIRenderer& ui, const std::string& t, float x, float y, float maxW, const float* col) {
        int scale = ui.textWidth(t, 2) <= maxW ? 2 : 1;
        ui.drawText(t, x, y, col, scale);
    }

    // Two lists side by side: ordinary worlds (saves/) and
    // dev worlds (devworlds/: stages that save only when asked)
    ScreenResult drawLoadWorldPanel(UIRenderer& ui,
                                     float px, float py,
                                     float pw,
                                     const UITheme& theme) {
        (void)px; (void)pw;
        float pad  = (float)theme.panelPad;
        float rowH = 34.0f, gap = 4.0f;
        float W = std::min(860.0f, (float)ui.getWidth() - 20.0f);
        float X = ((float)ui.getWidth() - W) * 0.5f;
        size_t most = std::max(saves.size(), devSaves.size());
        int fit = std::max(4, (int)(((float)ui.getHeight() - py - 140.0f) / (rowH + gap)));
        float ph = pad * 2 + 70.0f + (float)std::min<size_t>(std::max<size_t>(most, 1), (size_t)fit) * (rowH + gap) + 50.0f;
        drawPanel(ui, X, py, W, ph);
        ui.drawText("Load World", X + pad, py + pad, theme.title, 2);
        playedBy(ui, theme, X + W - pad, py + pad);
        float colW = (W - pad * 3) * 0.5f;
        ScreenResult res = ScreenResult::Continue;
        auto column = [&](const char* title, const char* note, const std::vector<std::string>& list, bool dev, float cx) {
            float y = py + pad + 34.0f;
            ui.drawText(title, cx, y, theme.text, 2);
            ui.drawText(note, cx, y + 20, theme.textDim, 1);
            y += 38.0f;
            if (list.empty()) { ui.drawText(dev ? "none yet: New World, Save in: Dev worlds" : "No saved worlds found.", cx, y + 8, theme.textDim, 1); return; }
            for (int i = 0; i < (int)list.size() && i < fit; i++) {
                bool hov = isHovered(cx, y, colW, rowH);
                ui.drawRect(cx, y, colW, rowH, hov ? theme.buttonBgHover : theme.buttonBg);
                ui.drawBorder(cx, y, colW, rowH, dev ? theme.accent : theme.buttonBorder, 1.0f);
                fitText(ui, list[(size_t)i], cx + 10, y + (rowH - 16) * 0.5f, colW - 20, hov ? theme.textHover : theme.text);
                if (hov && justClicked()) { selectedWorld = list[(size_t)i]; selectedDev = dev; res = ScreenResult::LoadWorld; }
                y += rowH + gap;
            }
        };
        column("Worlds", "saved as you play", saves, false, X + pad);
        column("Dev worlds", "stages: save only when you do", devSaves, true, X + pad * 2 + colW);

        float bw = (float)theme.buttonW, bh = (float)theme.buttonH;
        float bx = X + (W - bw) * 0.5f, by = py + ph - pad - bh;
        bool backHov = isHovered(bx, by, bw, bh);
        drawButton(ui, "Back", bx, by, backHov);
        if (backHov && justClicked()) state = State::Main;
        return res;
    }

    void handleTextInput() {
        // Cursor blink
        cursorTimer += 0.016f;
        if (cursorTimer > 0.5f) {
            cursorTimer = 0.0f;
            showCursor = !showCursor;
        }
    }

public:
    // Called by GLFW char callback
    void onChar(unsigned int codepoint) {
        if (codepoint < 32 || codepoint > 126) return;
        if (state == State::CharJoin) {
            const bool ok = std::isalnum((int)codepoint) || codepoint == '.' || codepoint == ':' || codepoint == '-';
            if (ok && cjAddress.size() < 60) cjAddress += (char)codepoint;
            return;
        }
        if (state == State::Join) {
            std::string& t = joinField == 0 ? joinAddress : joinName;
            bool ok = joinField == 0 ? (std::isalnum((int)codepoint) || codepoint == '.' || codepoint == ':' || codepoint == '-')
                                     : (std::isalnum((int)codepoint) || codepoint == '_' || codepoint == '-');
            if (ok && t.size() < (joinField == 0 ? 60u : 24u)) t += (char)codepoint;
            return;
        }
        std::string& target = nameActive ? worldName : worldSeed;
        if (target.size() < 32)
            target += (char)codepoint;
    }

    void onKey(int key) {
        if (state == State::CharJoin) {
            if (key == GLFW_KEY_BACKSPACE && !cjAddress.empty()) cjAddress.pop_back();
            if (key == GLFW_KEY_ENTER) cjEnter = true;
            return;
        }
        if (state == State::Join) {
            std::string& t = joinField == 0 ? joinAddress : joinName;
            if (key == GLFW_KEY_BACKSPACE && !t.empty()) t.pop_back();
            if (key == GLFW_KEY_TAB) joinField = 1 - joinField;
            if (key == GLFW_KEY_ENTER) joinEnter = true;
            return;
        }
        std::string& target = nameActive ? worldName : worldSeed;
        if (key == GLFW_KEY_BACKSPACE && !target.empty())
            target.pop_back();
        if (key == GLFW_KEY_TAB)
            nameActive = !nameActive;
    }
};
