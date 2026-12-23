#pragma once
#include "UIScreen.h"
#include "../character/Appearance.h"
#include "../character/AnimPreview.h"
#include "../character/Avatar.h"
#include "../character/FaceCue.h"
#include "../game/Characters.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Character creator
// ══════════════════════════════════════════════════════════
// Esc -> Character. Tabs of settings on the left, a turning
// preview on the right (drag it to turn it yourself). Every
// change shows at once; Done keeps it, Cancel (or Esc) puts
// the old look back.
//
// Favorites: looks saved under a name, shared by every world
// (saves/character_favorites.txt).
//
// Animations: a viewer for every animation the body can play —
// the game's own states (as the game shows them) and every clip
// in data/animations by category — with play / pause, speed,
// loop and a time bar. main reads animPreview() to drive the
// preview body.
//
// Colours and spacing come from the resource pack's UI theme;
// swatches from data/characters/palettes.toml (a pack can
// replace it with its own characters/palettes.toml).
//
// The preview itself is 3D, drawn by main after this screen
// (CharacterRenderer::drawPreview) into previewRect().
class CharacterScreen : public UIScreen {
public:
    explicit CharacterScreen(GLFWwindow* win) : window(win) {}

    FavoriteLooks favorites;
    std::vector<GearLook> previewGear;
    int previewLight=0, previewWind=0, previewFit=0, hairPage=0, hairChannel=0;
    void setStylePage(int page) { stylePage=std::clamp(page,0,7); }

    // Start editing a look
    void begin(const Appearance& current);
    // Making a new character (the start menu's New Character; Eddie, 2026-12-23: "The character name should be selected in
    // one of the tabs in this menu instead of before getting there"): a Name tab first, and Create, which wants a name
    void beginNew(const Appearance& start) { begin(start); making = true; tab = NAME_TAB; newName.clear(); nameNote.clear(); charFocus = true; }
    // In the start menu's scene: the body there is the preview, so no backdrop and no box for one
    void setInScene(bool on) { inScene = on; }
    bool isNew() const { return making; }
    std::string characterName() const { return characters::clean(newName); }
    void setName(const std::string& n) { newName = n; }          // (scripts)
    void pressCreate() { createNow = true; }                       // (scripts)

    Appearance&       look()       { return edit; }
    const Appearance& look() const { return edit; }
    bool  wasAccepted() const { return accepted; }
    float previewTurn() const { return turn; }
    void  setTurn(float t) { turn = t; spinningPreview = false; }
    float previewFocus() const { return focus; }     // 0 whole body … 1 head
    // True if Esc only left the name box (once per press)
    bool  escLeftTyping() { bool u = escUsed || nameFocus || lineFocus; escUsed = false; return u; }

    // The Voice tab's Speak: main plays it (audio), from the preview
    // so its mouth moves (CharacterScreen doesn't know the sound engine)
    std::function<void(const Voice&, const std::string&)> speakTest;
    // Typing in the test line or a favourite's name (keys go there)
    bool typing() const { return lineFocus || nameFocus || (charFocus && making && tab == NAME_TAB); }

    struct Rect { int x = 0, y = 0, w = 0, h = 0; };

    // What the Animations tab wants the preview to play
    struct AnimView {
        bool  active = false;      // the tab is open
        int   state = -1;          // a game state (animpreview::states()), or
        int   clip = -1;           // a clip (gAnims)
        float time = 0.0f;         // s
    };
    AnimView animPreview() const;
    Rect previewRect() const { return preview; }

    // Text for the favorite's name (GLFW callbacks via main)
    void onChar(unsigned int c) {
        if (making && tab == NAME_TAB && charFocus) {
            const bool ok = c < 128 && (std::isalnum((int)c) || c == '-' || c == '_' || (c == ' ' && !newName.empty() && newName.back() != ' '));
            if (ok && newName.size() < 24) { newName += (char)c; nameNote.clear(); }
            return;
        }
        if (lineFocus && c >= 32 && c <= 126) { if (testLine.size() < 90) testLine += (char)c; return; }
        if (!nameFocus || c < 32 || c > 126 || c == '[' || c == ']') return;
        if (favName.size() < 24) favName += (char)c;
    }
    void onKey(int key);

    ScreenResult update(UIRenderer& ui, float dt) override;

    // Esc from main: same as Cancel
    void cancel() { edit = original; charFocus = false; accepted = false; nameFocus = lineFocus = false; }

private:
    GLFWwindow* window;
    Appearance  edit, original;
    bool   accepted = false;
    int    tab = 0;
    static constexpr int NAME_TAB = 9;
    bool   making = false, charFocus = false, createNow = false, inScene = false;
    std::string newName, nameNote;
    void nameTab(UIRenderer& ui, float px, float pw);
public:
    // (scripts: a tab, the look being edited)
    void setTab(int t) { tab = t; }
    void setFacePage(int p) { facePage=std::clamp(p,0,4); }
    void setReaction(int p) { previewPose=std::clamp(p,0,int(faceCue::Count)-1); }
    float previewHitAge=1;
    bool listenDemo=false;
    bool listening() const { return listenDemo && tab==1 && facePage==4; }
    faceCue::Response previewResponse;
    void testReaction(int action) {
        using faceCue::Beat;
        previewHitAge=(action==1 || action==8)?0.f:1.f;
        previewResponse.begin(action==2?Beat::Spotted:action==3?Beat::Parry:
                              action==4?Beat::Dodge:action==5?Beat::Broken:action==6?Beat::Block:
                              action==7?Beat::Landing:action==8?Beat::Critical:action==9?Beat::Recover:Beat::None);
    }
    int previewReaction() const { return tab==1 && facePage==4 ? previewPose : 0; }
    void setAnim(int cat, int sel) { animCat = cat; animSel = sel; animPage = 0; animTime = 0.0f; }   // (scripts: the Moves tab's choice)
    Appearance& editing() { return edit; }
private:
    int    dragging = -1;
    bool   spinning = false;
    float  turn = 20.0f, focus = 0.0f, caret = 0.0f;
    double mx = 0, my = 0;
    bool   mouseDown = false, mousePrev = false;
    Rect   preview;

    // animations tab
    int    animCat = 0, animSel = 0, animPage = 0, animSpeed = 3;
    float  animTime = 0.0f;
    bool   animPlaying = true, animLoop = true;

    // voice tab
    std::string testLine = "Hello there! Nice weather today.";
    bool   lineFocus = false;
    static constexpr int VOICE_SLIDERS = 200;   // slider ids
    void speakNow() { if (speakTest) speakTest(edit.voice, testLine.empty() ? std::string("Hello.") : testLine); }

    // favorites tab
    std::string favName, status;
    bool   nameFocus = false, escUsed = false;
    int    confirmDelete = -1, favPage = 0, presetPage = 0;

    // row layout, set each frame
    float labelW = 140, cx = 0, cw = 0, y = 0, left = 0;

    bool clicked() const { return mouseDown && !mousePrev; }
    bool hovered(float x, float yy, float w, float h) const {
        gNav.add(x, yy, w, h);                    // every rectangle asked about: the controller can reach it
        return mx >= x && mx <= x + w && my >= yy && my <= yy + h;
    }

    // ── Tabs ──────────────────────────────────────────────
    // ── Avatars (character/Avatar.h): the base models' own choices ──
    // a preset's name as shown ("cups+briefs" → "Cups + briefs")
    static std::string pretty(std::string s) {
        std::string o;
        for (char c : s) { if (c == '+') o += " + "; else o += c == '_' ? ' ' : c; }
        if (!o.empty()) o[0] = (char)std::toupper((unsigned char)o[0]);
        return o;
    }
    // one of a list (a stepper): its names from the avatars' data
    void avStep(UIRenderer& ui, const char* name, const std::vector<std::string>& names, int& v, bool prettyNames = false);
    const AvatarBase* avBase() const { return gAvatars.base(edit.avatar); }
    std::vector<std::string> avPresets(const char* layer) const {
        const AvatarBase* b = avBase(); if (!b) return {};
        auto it = b->presetLabels.find(layer); return it == b->presetLabels.end() ? std::vector<std::string>() : it->second;
    }
    // Body: which body (the built one, or an avatar)
    void bodyPick(UIRenderer& ui);
    void avBodyTab(UIRenderer& ui);
    int previewPose=0, facePage=0, stylePage=0, suitSlot=0, paletteSlot=0, zoom=0, loadPart=0;
    bool linked=false, spinningPreview=true, lockHair=false, lockFace=false, lockOutfit=false;
    glm::u8vec3 copied{255};
    FavoriteLooks samples, exchange;
    std::string exchangeStatus;
    bool confirmExport=false;
    std::vector<std::vector<uint8_t>> sampleFaces;
    std::vector<Appearance> undoLooks, redoLooks;
    Appearance beforeClick;
    bool restoring=false;
    bool closeView() const { return tab==1 || tab==6 || (tab==7 && (stylePage==0 || stylePage==5)); }

    // Reuse a part of any modern favorite without changing the base or proportions.
    void applyPart(const Appearance& source, int part);
    void styleTab(UIRenderer& ui);

    void avFaceTab(UIRenderer& ui);
    void avHairTab(UIRenderer& ui);
    void avOutfitTab(UIRenderer& ui);

    void bodyTab(UIRenderer& ui);

    void faceTab(UIRenderer& ui);

    void hairTab(UIRenderer& ui);

    void outfitTab(UIRenderer& ui);

    // How they sound (audio/Voice.h, audio/VoiceSynth.h). Every slider
    // speaks the test line when let go, so the range is easy to hear.
    void voiceTab(UIRenderer& ui, float px, float pw);

    void favoritesTab(UIRenderer& ui, float px, float pw, float bottom);

    void saveFavorite();

    // ── Animations ────────────────────────────────────────
    // Categories: "Game" (the game's states) then each clip
    // category; a page of entries; the transport underneath
    std::vector<std::string> animCategories() const;
    void animationsTab(UIRenderer& ui, float px, float pw, float bottom, float dt);

    // ── Widgets ───────────────────────────────────────────
    void label(UIRenderer& ui, const char* t) {
        const auto& theme = gResourcePacks.getTheme();
        int sc = ui.textWidth(t, 2) <= labelW - 8 ? 2 : 1;
        ui.drawText(t, left, y + (30 - ui.textHeight(sc)) * 0.5f, theme.text, sc);
    }

    bool button(UIRenderer& ui, const char* text, float x, float yy, float w, float h);

    // Buttons in a grid, one selected; advances y
    void pickGrid(UIRenderer& ui, const char* const* opts, int n, int& selected, int cols, float rowHeight=30.f);

    // A slider from lo to 1; advances y
    void slider(UIRenderer& ui, int id, float* v, float lo, float hi);
    float sliderStep = 38.0f;   // a slider row's height (the avatar Body tab packs its rows tighter)

    // One of many, a step at a time: < name (n / N) >; advances y
    void stepper(UIRenderer& ui, const char* const* opts, int n, int& selected);

    // Any colour: hue, saturation, brightness sliders under the
    // swatches (the swatches are the quick picks); advances y
    void colourSliders(UIRenderer& ui, int id, glm::u8vec3& c);
    std::map<int, float> hsvHue;

    // Colour squares, wrapping; advances y
    void swatches(UIRenderer& ui, const std::vector<glm::u8vec3>& cols, glm::u8vec3& value);
};
