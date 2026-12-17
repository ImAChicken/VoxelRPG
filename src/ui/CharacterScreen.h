#pragma once
#include "UIScreen.h"
#include "../character/Appearance.h"
#include "../character/AnimPreview.h"
#include "../character/Avatar.h"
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
    int previewLight=0;
    void setStylePage(int page) { stylePage=std::clamp(page,0,5); }

    // Start editing a look
    void begin(const Appearance& current) {
        original = edit = current;
        accepted = false;
        dragging = -1;
        mouseDown = mousePrev = true;     // ignore the click that opened us
        turn = 20.0f;
        spinning = false;
        nameFocus = false;
        confirmDelete = -1;
        status.clear();
        favorites.load();
        samples.path="data/avatars/looks.txt"; samples.load();
        exchangeStatus.clear(); confirmExport=false;
        exchange.path="saves/character_exchange.txt";
        sampleFaces.clear();
        for (auto& item:samples.list) {
            auto& a=item.second;
            sampleFaces.emplace_back();
            if (auto b=gAvatars.base(a.avatar))
                gAvatars.faceTexture(*b,a,false,0,sampleFaces.back());
        }
        undoLooks.clear(); redoLooks.clear(); beforeClick=current;
        zoom=0; spinningPreview=true; linked=false; loadPart=0;
        lockHair=lockFace=lockOutfit=false;
    }

    Appearance&       look()       { return edit; }
    const Appearance& look() const { return edit; }
    bool  wasAccepted() const { return accepted; }
    float previewTurn() const { return turn; }
    void  setTurn(float t) { turn = t; }             // (testing)
    float previewFocus() const { return focus; }     // 0 whole body … 1 head
    // True if Esc only left the name box (once per press)
    bool  escLeftTyping() { bool u = escUsed || nameFocus || lineFocus; escUsed = false; return u; }

    // The Voice tab's Speak: main plays it (audio), from the preview
    // so its mouth moves (CharacterScreen doesn't know the sound engine)
    std::function<void(const Voice&, const std::string&)> speakTest;
    // Typing in the test line or a favourite's name (keys go there)
    bool typing() const { return lineFocus || nameFocus; }

    struct Rect { int x = 0, y = 0, w = 0, h = 0; };

    // What the Animations tab wants the preview to play
    struct AnimView {
        bool  active = false;      // the tab is open
        int   state = -1;          // a game state (animpreview::states()), or
        int   clip = -1;           // a clip (gAnims)
        float time = 0.0f;         // s
    };
    AnimView animPreview() const {
        AnimView v;
        if (tab != 5) return v;
        v.active = true;
        if (animCat == 0) v.state = animSel; else v.clip = animSel;
        v.time = animTime;
        return v;
    }
    Rect previewRect() const { return preview; }

    // Text for the favorite's name (GLFW callbacks via main)
    void onChar(unsigned int c) {
        if (lineFocus && c >= 32 && c <= 126) { if (testLine.size() < 90) testLine += (char)c; return; }
        if (!nameFocus || c < 32 || c > 126 || c == '[' || c == ']') return;
        if (favName.size() < 24) favName += (char)c;
    }
    void onKey(int key) {
        if (lineFocus) {
            if (key == GLFW_KEY_BACKSPACE && !testLine.empty()) testLine.pop_back();
            if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) speakNow();
            if (key == GLFW_KEY_ESCAPE) { lineFocus = false; escUsed = true; }
            return;
        }
        if (!nameFocus) return;
        if (key == GLFW_KEY_BACKSPACE && !favName.empty()) favName.pop_back();
        if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) saveFavorite();
        if (key == GLFW_KEY_ESCAPE) { nameFocus = false; escUsed = true; }
    }

    ScreenResult update(UIRenderer& ui, float dt) override {
        const auto& theme = gResourcePacks.getTheme();
        float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown;
        double pmx = mx;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        caret += dt;

        ui.begin();
        ui.drawRect(0, 0, sw, sh, theme.overlay);

        // ── Layout ────────────────────────────────────────
        float pw = std::min(620.0f, sw * 0.52f), ph = std::min(720.0f, sh - 30.0f);
        float px = 20.0f, py = std::max(15.0f, (sh - ph) * 0.5f);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText("Character", px + 16, py + 12, theme.title, 2);

        if (clicked()) { beforeClick=edit; restoring=false; }
        auto restore=[&](auto& from,auto& to) {
            if (from.empty()) return;
            restoring=true; to.push_back(edit); edit=from.back(); from.pop_back();
        };
        const float cell=(pw-188)/4;
        if (button(ui,"Undo",px+158,py+5,cell,28)) restore(undoLooks,redoLooks);
        if (button(ui,"Redo",px+162+cell,py+5,cell,28)) restore(redoLooks,undoLooks);
        if (button(ui,spinningPreview?"Pause":"Spin",px+166+2*cell,py+5,cell,28)) spinningPreview=!spinningPreview;
        const char* views[]={"Auto","Body","Bust","Face"};
        if (button(ui,views[zoom],px+170+3*cell,py+5,cell,28)) zoom=(zoom+1)%4;

        // Tabs
        static const char* TABS[] = { "Body", "Face", "Hair", "Outfit", "Favorites", "Moves", "Voice", "Style" };
        {
            const int NT = edit.isAvatar() && avBase() ? 8 : 7;
            if (tab>=NT) tab=0;
            float tx = px + 16, tw = (pw - 32 - 4 * (NT - 1)) / (float)NT, ty = py + 40, th = 30;
            for (int i = 0; i < NT; i++) {
                float bx = tx + i * (tw + 4);
                bool sel = tab == i, hov = hovered(bx, ty, tw, th);
                ui.drawRect(bx, ty, tw, th, sel ? theme.buttonBgHover : (hov ? theme.bgHover : theme.buttonBg));
                ui.drawBorder(bx, ty, tw, th, sel ? theme.accent : theme.buttonBorder, sel ? 2.0f : 1.0f);
                int sc = ui.textWidth(TABS[i], 2) <= tw - 6 ? 2 : 1;
                ui.drawTextCentered(TABS[i], bx, ty, tw, th, sel || hov ? theme.textHover : theme.text, sc);
                if (hov && clicked() && tab != i) { tab = i; nameFocus = lineFocus = false; confirmDelete = -1; if (i == 5) turn = 20.0f; }
            }
            ui.drawRect(px + 16, ty + th + 6, pw - 32, 1, theme.border);
        }

        labelW = 140.0f;
        cx = px + 16 + labelW; cw = pw - 32 - labelW;
        y = py + 86;
        left = px + 16;

        switch (tab) {
        case 0: bodyTab(ui);      break;
        case 1: faceTab(ui);      break;
        case 2: hairTab(ui);      break;
        case 3: outfitTab(ui);    break;
        case 4: favoritesTab(ui, px, pw, py + ph - (float)theme.buttonH - 24); break;
        case 5: animationsTab(ui, px, pw, py + ph - (float)theme.buttonH - 24, dt); break;
        case 6: voiceTab(ui, px, pw); break;
        case 7: styleTab(ui); break;
        }

        // Buttons
        float bh = (float)theme.buttonH, by = py + ph - bh - 12;
        float bw = (pw - 32 - 20) / 3.0f;
        ScreenResult result = ScreenResult::Continue;
        if (button(ui, "Random", px + 16, by, bw, bh)) {
            uint32_t seed = (uint32_t)std::chrono::steady_clock::now().time_since_epoch().count();
            Appearance old=edit;
            edit = edit.isAvatar() ? Appearance::randomAvatar(seed, edit.avatar) : Appearance::random(seed);
            if (edit.isAvatar()) {   // (a hairstyle this base has: some come from a file that may not be there)
                std::vector<int> ids = gAvatars.hairChoices(gAvatars.base(edit.avatar));
                if (!ids.empty()) edit.avHair = ids[(size_t)(((seed * 2654435761u) >> 8) % ids.size())];
                if (lockHair) applyPart(old,1);
                if (lockFace) applyPart(old,2);
                if (lockOutfit) applyPart(old,3);
            }
        }
        if (button(ui, "Cancel", px + 16 + bw + 10, by, bw, bh)) {
            edit = original;
            result = ScreenResult::CloseMenu;
        }
        if (button(ui, "Done", px + 16 + (bw + 10) * 2, by, bw, bh)) {
            accepted = true;
            result = ScreenResult::CloseMenu;
        }

        // ── Preview area (the body is drawn into it after) ─
        float qx = px + pw + 20, qy = py, qw = sw - qx - 20, qh = ph;
        if (qw > 100) {
            ui.drawRect(qx, qy, qw, qh, theme.bg);
            ui.drawBorder(qx, qy, qw, qh, theme.border, 1.0f);
            const char* lights[]={"Studio","Sunset","Moon","World"};
            if (button(ui,lights[previewLight],qx+5,qy+qh-22,94,20)) previewLight=(previewLight+1)%4;
            const char* hint = "drag to turn";
            ui.drawText(hint, qx + (qw - ui.textWidth(hint, 1)) * 0.5f, qy + qh - 18, theme.textDim, 1);
            preview = { (int)qx + 1, (int)qy + 1, (int)qw - 2, (int)qh - 24 };

            bool over = mx >= qx && mx <= qx + qw && my >= qy && my <= qy + qh - 23;
            if (over && clicked()) spinning = true;
            if (!mouseDown) spinning = false;
            if (spinning) turn += (float)(mx - pmx) * 0.6f;
            else if (spinningPreview && dragging < 0 && !closeView() && tab != 5) turn += dt * 20.0f;   // slow turntable (not while watching animations)
            else if (spinningPreview && closeView() && !spinning) {            // face and voice tabs: ease to the front
                float d = std::remainder(0.0f - turn, 360.0f);
                turn += d * (1.0f - std::exp(-dt * 4.0f));
            }
        } else {
            preview = {};
        }
        // Face and Hair tabs move the camera in on the head
        float want = closeView() ? 1.0f : tab==7 && stylePage==1 ? 0.72f : tab == 2 ? (edit.extra == 3 ? 0.55f : 0.8f) : 0.0f;
        if (zoom) want=zoom==1 ? 0.f : zoom==2 ? 0.55f : 1.f;
        focus += (want - focus) * (1.0f - std::exp(-dt * 6.0f));

        // a voice slider let go: hear what it sounds like now
        if (!mouseDown && dragging >= VOICE_SLIDERS && dragging < VOICE_SLIDERS + 20) speakNow();
        if (!mouseDown) dragging = -1;
        edit.clamp();
        if (!mouseDown && mousePrev && !restoring && edit!=beforeClick) {
            undoLooks.push_back(beforeClick); redoLooks.clear();
            if (undoLooks.size()>64) undoLooks.erase(undoLooks.begin());
        }
        if (edit.style.wristL!=edit.style.wristR || edit.style.cuffL!=edit.style.cuffR || edit.style.sleevesL!=edit.style.sleevesR) linked=false;
        ui.end();
        return result;
    }

    // Esc from main: same as Cancel
    void cancel() { edit = original; accepted = false; nameFocus = lineFocus = false; }

private:
    GLFWwindow* window;
    Appearance  edit, original;
    bool   accepted = false;
    int    tab = 0;
public:
    // (scripts: a tab, the look being edited)
    void setTab(int t) { tab = t; }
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
    int    confirmDelete = -1, favPage = 0;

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
    void avStep(UIRenderer& ui, const char* name, const std::vector<std::string>& names, int& v, bool prettyNames = false) {
        if (names.empty()) return;
        std::vector<std::string> shown; for (const std::string& n : names) shown.push_back(prettyNames ? pretty(n) : n);
        std::vector<const char*> c; for (const std::string& n : shown) c.push_back(n.c_str());
        v = std::clamp(v, 0, (int)c.size() - 1);
        label(ui, name); stepper(ui, c.data(), (int)c.size(), v);
    }
    const AvatarBase* avBase() const { return gAvatars.base(edit.avatar); }
    std::vector<std::string> avPresets(const char* layer) const {
        const AvatarBase* b = avBase(); if (!b) return {};
        auto it = b->presetLabels.find(layer); return it == b->presetLabels.end() ? std::vector<std::string>() : it->second;
    }
    // Body: which body (the built one, or an avatar)
    void bodyPick(UIRenderer& ui) {
        if (!gAvatars.loaded()) return;
        static const char* BODIES[] = { "OG", look::AVATARS[0], look::AVATARS[1], look::AVATARS[2], look::AVATARS[3] };
        int n = std::min(1 + gAvatars.count(), 5), sel = edit.avatar + 1;
        label(ui, "Body");
        pickGrid(ui, BODIES, n, sel, 3);
        if (sel - 1 != edit.avatar) {
            int was = edit.avatar;
            if (sel == 0) { edit.avatar = -1; edit.style=AvatarStyle{}; }
            else if (was < 0) { Appearance s = Appearance::starter(sel - 1); gAvatars.starterHair(s); s.skin = edit.skin; s.eyes = edit.eyes; s.voice = edit.voice; s.heightVoxels = edit.heightVoxels; edit = s; }
            else edit.avatar = sel - 1;   // (another base: the same choices carry over)
        }
    }
    void avBodyTab(UIRenderer& ui) {
        bodyPick(ui);
        label(ui, "Height");
        int h = edit.heightVoxels - Appearance::MIN_HEIGHT;
        pickGrid(ui, look::HEIGHTS, look::count(look::HEIGHTS), h, 3);
        edit.heightVoxels = Appearance::MIN_HEIGHT + h;
        // its proportions, each from the base as made (the middle); the skin colour is on the Face tab
        struct S { const char* name; float* v; };
        std::vector<S> rows = { { "Shoulders", &edit.shoulders }, { "Chest", &edit.avChest } };
        if (edit.avatar <= 1) rows.push_back({ "Bust", &edit.avBust });   // (the two women)
        for (S r : { S{ "Waist", &edit.avWaist }, S{ "Hips", &edit.hips }, S{ "Butt", &edit.avButt }, S{ "Arms", &edit.limbs },
                     S{ "Legs", &edit.avThighs }, S{ "Arm length", &edit.avArmLen }, S{ "Leg length", &edit.avLegLen },
                     S{ "Torso length", &edit.avTorsoLen }, S{ "Neck", &edit.avNeck }, S{ "Head", &edit.head } }) rows.push_back(r);
        int id = 200;
        sliderStep = 32.0f;
        for (S& r : rows) { label(ui, r.name); slider(ui, id++, r.v, -1.0f, 1.0f); }
        sliderStep = 38.0f;
    }
    int stylePage=0, paletteSlot=0, zoom=0, loadPart=0;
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
    void applyPart(const Appearance& source, int part) {
        if (!part || !edit.isAvatar() || !source.isAvatar()) { edit=source; return; }
        auto& d=edit.style;
        const auto& s=source.style;
        if (part==1) {
            auto available=gAvatars.hairChoices(avBase());
            if (std::find(available.begin(),available.end(),source.avHair)!=available.end()) edit.avHair=source.avHair;
            edit.hair=source.hair;
            d.extension=s.extension; d.locks=s.locks; d.fringe=s.fringe; d.crest=s.crest; d.dye=s.dye;
            d.accent=s.accent; d.second=s.second; d.shine=s.shine;
        } else if (part==2) {
            edit.avEyes=source.avEyes; edit.avBrows=source.avBrows; edit.avMouth=source.avMouth;
            edit.eyes=source.eyes; edit.makeup=source.makeup; edit.makeupOn=source.makeupOn; edit.eyeHeight=source.eyeHeight;
            d.gaze=s.gaze; d.irisSize=s.irisSize; d.browWidth=s.browWidth; d.lips=s.lips;
            d.markX=s.markX; d.markY=s.markY;
            d.mood=s.mood; d.nose=s.nose; d.cheeks=s.cheeks; d.pupil=s.pupil; d.browLift=s.browLift;
            d.splitEyes=s.splitEyes; d.iris=s.iris; d.ink=s.ink; d.side=s.side; d.marks=s.marks;
        } else {
            edit.avTop=source.avTop; edit.avBottom=source.avBottom; edit.avWarmers=source.avWarmers;
            edit.avTopCol=source.avTopCol; edit.avBottomCol=source.avBottomCol; edit.avWarmersCol=source.avWarmersCol;
            edit.avLegs=source.avLegs; edit.avJeans=source.avJeans; edit.avUnder=source.avUnder;
            edit.topColor=source.topColor; edit.bottomColor=source.bottomColor; edit.legColor=source.legColor;
            edit.avShoes=source.avShoes;
            d.rightLeg=s.rightLeg; d.rightLegColour=s.rightLegColour;
            d.mask=s.mask; d.sleevesL=s.sleevesL; d.sleevesR=s.sleevesR;
            d.collar=s.collar; d.belt=s.belt; d.earrings=s.earrings; d.wings=s.wings;
            d.wristL=s.wristL; d.wristR=s.wristR; d.cuffL=s.cuffL; d.cuffR=s.cuffR;
            d.fabric=s.fabric; d.pattern=s.pattern; d.cloth=s.cloth; d.trim=s.trim; d.metal=s.metal;
        }
    }
    void styleTab(UIRenderer& ui) {
        auto& s=edit.style;
        static const char* pages[]={"Details","Hair","Gear","Dyes","Looks","Shape"};
        label(ui,"Style"); pickGrid(ui,pages,6,stylePage,6);
        y+=8;
        if (stylePage==0) {
            avStep(ui,"Mood",{"Natural","Happy","Angry","Worried","Surprised","Smug"},s.mood);
            avStep(ui,"Brow lift",{"Normal","Highest","Raised","Lower","Lowest"},s.browLift);
            avStep(ui,"Nose",gAvatars.spriteNames["noses"],s.nose);
            avStep(ui,"Cheeks",gAvatars.spriteNames["cheeks"],s.cheeks);
            avStep(ui,"Mark",{"None","Freckles","Stitches","Star","Stripes","Mole"},s.marks);
            avStep(ui,"Placement",{"Both","Left","Right"},s.side);
            avStep(ui,"Pupil",{"Original","Slit","Diamond","Cross"},s.pupil);
            avStep(ui,"Iris",{"Matching","Different"},s.splitEyes);
            label(ui,"Left eye"); swatches(ui,gPalettes.eyes,s.iris);
            label(ui,"Mark ink"); swatches(ui,gPalettes.cloth,s.ink);
        } else if (stylePage==1) {
            avStep(ui,"Hair dye",{"Solid","Split","Tips","Roots","Front","Streaks"},s.dye);
            avStep(ui,"Side locks",{"None","Short","Long","Left","Right"},s.locks);
            avStep(ui,"Fringe",{"None","Blunt","Swept","Split"},s.fringe);
            avStep(ui,"Crown",{"None","Cowlick","Ears","Horns"},s.crest);
            avStep(ui,"Extension",{"None","High tail","Twins","Short twins"},s.extension);
            avStep(ui,"Highlights",{"Natural","Use right dye"},s.shine);
            label(ui,"Left / dye"); swatches(ui,gPalettes.cloth,s.accent);
            label(ui,"Right"); swatches(ui,gPalettes.cloth,s.second);
        } else if (stylePage==2) {
            avStep(ui,"Mask",{"None","Band","Vent"},s.mask);
            avStep(ui,"Collar",{"None","Ribbon","Studded","Metal"},s.collar);
            avStep(ui,"Earrings",{"None","Both","Left","Right"},s.earrings);
            avStep(ui,"Belt",{"None","Classic","Studded"},s.belt);
            avStep(ui,"Back",{"None","Silver wings","Cloth wings","Split mantle"},s.wings);
            if (button(ui,linked?"Unlink sides":"Link sides",cx,y,cw,30)) {
                linked=!linked;
                if (linked) { s.wristR=s.wristL; s.cuffR=s.cuffL; s.sleevesR=s.sleevesL; }
            }
            y+=38;
            const std::vector<std::string> bands={"None","Band","Studded","Plate"};
            int old=s.wristL, leg=s.cuffL, sleeve=s.sleevesL;
            avStep(ui,linked?"Sleeves":"Left sleeve",{"None","Arm band","Gauntlet"},s.sleevesL);
            if (!linked) avStep(ui,"Right sleeve",{"None","Arm band","Gauntlet"},s.sleevesR);
            if (linked && sleeve!=s.sleevesL) s.sleevesR=s.sleevesL;
            avStep(ui,linked?"Wrists":"Left wrist",bands,s.wristL);
            if (!linked) avStep(ui,"Right wrist",bands,s.wristR);
            avStep(ui,linked?"Shins":"Left shin",bands,s.cuffL);
            if (!linked) avStep(ui,"Right shin",bands,s.cuffR);
            if (linked && old!=s.wristL) s.wristR=s.wristL;
            if (linked && leg!=s.cuffL) s.cuffR=s.cuffL;
        } else if (stylePage==3) {
            avStep(ui,"Recolour",{"Original","Top","Skirt / shorts","Both"},s.fabric);
            if (s.fabric) avStep(ui,"Pattern",{"Solid","Stripes","Check","Diagonal","Grid"},s.pattern);
            auto legs=avPresets("legs");
            legs.insert(legs.begin(),"Match left");
            avStep(ui,"Right leg",legs,s.rightLeg);
            avStep(ui,"Channel",{"Fabric","Trim","Metal","Hair dye","Right lock","Left eye","Mark ink","Base hair","Eyes","Right leg"},paletteSlot);
            glm::u8vec3* channels[]={&s.cloth,&s.trim,&s.metal,&s.accent,&s.second,&s.iris,&s.ink,&edit.hair,&edit.eyes,&s.rightLegColour};
            auto& colour=*channels[paletteSlot];
            label(ui,"Palette"); swatches(ui,gPalettes.cloth,colour);
            colourSliders(ui,300+paletteSlot*3,colour);
            float chip[]={float(colour.r),float(colour.g),float(colour.b),255};
            ui.drawRect(cx,y,cw*0.3f,30,chip);
            if (button(ui,"Copy",cx+cw*0.32f,y,cw*0.32f,30)) copied=colour;
            if (button(ui,"Paste",cx+cw*0.66f,y,cw*0.34f,30)) colour=copied;
        } else if (stylePage==5) {
            const std::vector<std::string> sizes={"Original","Narrow","Wide"};
            const std::vector<std::string> shift={"Centre","-6","-3","+3","+6"};
            avStep(ui,"Eye tilt",{"Original","Raised","Down","Sharp","Soft"},s.gaze);
            avStep(ui,"Iris size",{"Original","Small","Large"},s.irisSize);
            avStep(ui,"Brow width",sizes,s.browWidth);
            avStep(ui,"Mouth",sizes,s.lips);
            avStep(ui,"Mark X",shift,s.markX);
            avStep(ui,"Mark Y",shift,s.markY);
        } else {
            avStep(ui,"Apply",{"All","Hair","Face","Outfit"},loadPart);
            for (size_t i=0;i<samples.list.size() && i<5;i++) {
                auto& item=samples.list[i];
                const auto& a=item.second;
                const auto& face=sampleFaces[i];
                // Thumbnail of the face paint alongside the five outfit swatches.
                if (!face.empty()) for (int row=0;row<34;row++) for (int x=0;x<44;x++) {
                    size_t k=((row*2+47)*AvatarLibrary::FR + x*2+20)*4;
                    float pixel[]={float(face[k]),float(face[k+1]),float(face[k+2]),255};
                    ui.drawRect(left+x,y+2+row,1,1,pixel);
                }
                float sx=left+49;
                for (auto chip : {a.skin,a.hair,a.style.accent,a.style.cloth,a.style.trim}) {
                    float rgb[]={float(chip.r),float(chip.g),float(chip.b),255};
                    ui.drawRect(sx,y+2,14,34,rgb);
                    sx+=16;
                }
                if (button(ui,item.first.c_str(),cx,y,cw,38)) applyPart(item.second,loadPart);
                y+=48;
            }
            if (button(ui,"Reset style",cx,y,cw,30)) s=AvatarStyle{};
            y+=50;
            label(ui,"Random");
            auto lock=[&](int i,const char* text,bool& locked) {
                float w=(cw-8)/3;
                std::string name=std::string(locked?"Keep ":"Roll ")+text;
                if (button(ui,name.c_str(),cx+i*(w+4),y,w,30)) locked=!locked;
            };
            lock(0,"hair",lockHair); lock(1,"face",lockFace); lock(2,"outfit",lockOutfit);
            y+=46;
            label(ui,"Exchange");
            if (button(ui,confirmExport?"Replace?":"Export",cx,y,cw*0.49f,30)) {
                std::error_code ec;
                if (!confirmExport && std::filesystem::exists(exchange.path,ec)) {
                    confirmExport=true;
                    exchangeStatus="Replace saves/character_exchange.txt?";
                } else {
                    exchange.list={{"Avatar",edit}};
                    exchangeStatus=exchange.save()?"Saved saves/character_exchange.txt":"Could not export";
                    confirmExport=false;
                }
            }
            if (button(ui,"Import",cx+cw*0.51f,y,cw*0.49f,30)) {
                confirmExport=false;
                exchange.load();
                if (exchange.list.empty() || !gAvatars.base(exchange.list.front().second.avatar))
                    exchangeStatus="No modern look in saves/character_exchange.txt";
                else {
                    applyPart(exchange.list.front().second,loadPart);
                    exchangeStatus="Loaded saves/character_exchange.txt";
                }
            }
            ui.drawText(exchangeStatus,left,y+40,gResourcePacks.getTheme().text,1);
        }
    }

    void avFaceTab(UIRenderer& ui) {
        auto names = [](const char* set) {
            auto it = gAvatars.spriteNames.find(set); std::vector<std::string> v = it == gAvatars.spriteNames.end() ? std::vector<std::string>() : it->second;
            v.erase(std::remove(v.begin(), v.end(), std::string("Closed")), v.end());   // (the blink)
            return v;
        };
        label(ui, "Skin");
        swatches(ui, gPalettes.skin, edit.skin);
        avStep(ui, "Eyes", names("eyes"), edit.avEyes);
        avStep(ui, "Brows", names("brows"), edit.avBrows);
        avStep(ui, "Mouth", names("mouths"), edit.avMouth);
        label(ui, "Eye colour");
        swatches(ui, gPalettes.eyes, edit.eyes);
        colourSliders(ui, 120, edit.eyes);
        label(ui, "Lower lashes");
        {
            static const char* const ONOFF[] = { "Coloured", "Plain" };
            int m = edit.makeupOn ? 0 : 1;
            pickGrid(ui, ONOFF, 2, m, 2);
            edit.makeupOn = m == 0;
        }
        if (edit.makeupOn) { label(ui, "Lash colour"); swatches(ui, gPalettes.makeup, edit.makeup); }
        label(ui, "Eye height");
        float v = (float)-edit.eyeHeight;
        slider(ui, 90, &v, -(float)Appearance::EYE_SHIFT, (float)Appearance::EYE_SHIFT);
        edit.eyeHeight = -(int)std::lround(v);
    }
    void avHairTab(UIRenderer& ui) {
        label(ui, "Style");
        const std::vector<int> ids = gAvatars.hairChoices(gAvatars.base(edit.avatar));
        std::vector<const char*> h; int sel = -1;
        for (int i : ids) { if (i == edit.avHair) sel = (int)h.size(); h.push_back(gAvatars.hairLabels[(size_t)i].c_str()); }
        if (!h.empty()) { int s = sel; pickGrid(ui, h.data(), (int)h.size(), s, 3); if (s != sel && s >= 0) edit.avHair = ids[(size_t)s]; }
        label(ui, "Colour");
        swatches(ui, gPalettes.hair, edit.hair);
        colourSliders(ui, 150, edit.hair);
    }
    void avOutfitTab(UIRenderer& ui) {
        avStep(ui, "Underwear", avPresets("under"), edit.avUnder);
        label(ui, "  colour"); swatches(ui, gPalettes.cloth, edit.topColor);
        avStep(ui, edit.style.rightLeg ? "Left leg" : "Legwear", avPresets("legs"), edit.avLegs);
        label(ui, "  colour"); swatches(ui, gPalettes.cloth, edit.legColor);
        avStep(ui, "Jeans", avPresets("bottoms"), edit.avJeans);
        label(ui, "  colour"); swatches(ui, gPalettes.cloth, edit.bottomColor);
        auto wearCols = [&](const char* name, int& v) {
            if (const auto* p = gAvatars.wearPresets(name)) { std::vector<std::string> n; for (auto& q : *p) n.push_back(q.name); avStep(ui, "  colour", n, v); }
        };
        label(ui, "Top");
        pickGrid(ui, avlook::TOP_LABELS, 4, edit.avTop, 4);
        if (edit.avTop > 0) wearCols(avlook::TOPS[edit.avTop], edit.avTopCol);
        label(ui, "Bottom");
        pickGrid(ui, avlook::BOTTOM_LABELS, 3, edit.avBottom, 3);
        if (edit.avBottom > 0) wearCols(avlook::BOTTOMS[edit.avBottom], edit.avBottomCol);
        label(ui, "Leg warmers");
        pickGrid(ui, avlook::WARMER_LABELS, 2, edit.avWarmers, 2);
        if (edit.avWarmers > 0) wearCols("Legwarmers", edit.avWarmersCol);
        label(ui, "Shoes");
        pickGrid(ui, avlook::SHOE_LABELS, 5, edit.avShoes, 5);
    }

    void bodyTab(UIRenderer& ui) {
        if (edit.isAvatar() && gAvatars.base(edit.avatar)) { avBodyTab(ui); return; }
        bodyPick(ui);
        label(ui, "Build");
        pickGrid(ui, look::BUILDS, look::count(look::BUILDS), edit.build, 3);
        label(ui, "Height");
        int h = edit.heightVoxels - Appearance::MIN_HEIGHT;
        pickGrid(ui, look::HEIGHTS, look::count(look::HEIGHTS), h, 3);
        edit.heightVoxels = Appearance::MIN_HEIGHT + h;
        label(ui, "Face shape");
        pickGrid(ui, look::FACES, look::count(look::FACES), edit.face, 5);
        struct S { const char* name; float* v; float lo; };
        S rows[] = { { "Shoulders", &edit.shoulders, -1 }, { "Chest", &edit.chest, 0 },
                     { "Hips", &edit.hips, -1 }, { "Limbs", &edit.limbs, -1 }, { "Head", &edit.head, -1 } };
        int id = 0;
        for (S& r : rows) { label(ui, r.name); slider(ui, id++, r.v, r.lo, 1.0f); }
        label(ui, "Skin");
        swatches(ui, gPalettes.skin, edit.skin);
    }

    void faceTab(UIRenderer& ui) {
        if (edit.isAvatar() && gAvatars.base(edit.avatar)) { avFaceTab(ui); return; }
        // (too many eye styles for a grid: one at a time, < and >)
        label(ui, "Eyes");
        stepper(ui, look::EYES, look::count(look::EYES), edit.eyeStyle);
        label(ui, "Expression");
        pickGrid(ui, look::EXPRESSIONS, look::count(look::EXPRESSIONS), edit.expression, 3);
        label(ui, "Eye colour");
        swatches(ui, gPalettes.eyes, edit.eyes);
        colourSliders(ui, 120, edit.eyes);
        // Makeup: lids, blush, hearts … (the eye-sheet styles have it)
        label(ui, "Makeup");
        {
            static const char* const ONOFF[] = { "On", "Off" };
            int m = edit.makeupOn ? 0 : 1;
            pickGrid(ui, ONOFF, 2, m, 2);
            edit.makeupOn = m == 0;
        }
        if (edit.makeupOn) {
            label(ui, "Makeup colour");
            swatches(ui, gPalettes.makeup, edit.makeup);
            colourSliders(ui, 130, edit.makeup);
        }
        // Where the eyes sit on the face (the brows move with them)
        label(ui, "Eye height");
        {
            float v = (float)-edit.eyeHeight;          // right = higher
            slider(ui, 90, &v, -(float)Appearance::EYE_SHIFT, (float)Appearance::EYE_SHIFT);
            edit.eyeHeight = -(int)std::lround(v);
        }
    }

    void hairTab(UIRenderer& ui) {
        if (edit.isAvatar() && gAvatars.base(edit.avatar)) { avHairTab(ui); return; }
        label(ui, "Style");
        pickGrid(ui, look::HAIRSTYLES, look::count(look::HAIRSTYLES), edit.hairStyle, 3);
        label(ui, "Colour");
        swatches(ui, gPalettes.hair, edit.hair);
        label(ui, "Extra");
        pickGrid(ui, look::EXTRAS, look::count(look::EXTRAS), edit.extra, 3);
    }

    void outfitTab(UIRenderer& ui) {
        if (edit.isAvatar() && gAvatars.base(edit.avatar)) { avOutfitTab(ui); return; }
        label(ui, "Top");
        pickGrid(ui, look::TOPS, look::count(look::TOPS), edit.top, 3);
        label(ui, "Top colour");
        swatches(ui, gPalettes.cloth, edit.topColor);
        label(ui, "Bottom");
        pickGrid(ui, look::BOTTOMS, look::count(look::BOTTOMS), edit.bottom, 3);
        label(ui, "Bottom colour");
        swatches(ui, gPalettes.cloth, edit.bottomColor);
        label(ui, "Shoes");
        pickGrid(ui, look::SHOES, look::count(look::SHOES), edit.shoes, 3);
    }

    // How they sound (audio/Voice.h, audio/VoiceSynth.h). Every slider
    // speaks the test line when let go, so the range is easy to hear.
    void voiceTab(UIRenderer& ui, float px, float pw) {
        const auto& theme = gResourcePacks.getTheme();
        Voice& v = edit.voice;
        struct S { const char* name; float* val; const char* lo; const char* hi; };
        S rows[] = { { "Pitch", &v.pitch, "low", "high" }, { "Tune", &v.range, "flat", "sing-song" },
                     { "Size", &v.size, "tiny", "huge" }, { "Speed", &v.speed, "slow", "fast" },
                     { "Breath", &v.breath, "clear", "breathy" }, { "Rough", &v.rough, "smooth", "gravel" },
                     { "Nasal", &v.nasal, "open", "nasal" }, { "Loudness", &v.volume, "quiet", "loud" } };
        int id = VOICE_SLIDERS;
        for (S& r : rows) {
            label(ui, r.name);
            ui.drawText(r.lo, cx, y - 1, theme.textDim, 1);
            ui.drawText(r.hi, cx + cw - ui.textWidth(r.hi, 1), y - 1, theme.textDim, 1);
            y += 4;
            slider(ui, id++, r.val, 0.0f, 1.0f);
            y -= 6;
        }
        label(ui, "Style");
        static const char* STY[Voice::STYLE_COUNT] = { "Soft", "Chirpy", "Grunty" };
        int st = v.style;
        pickGrid(ui, STY, Voice::STYLE_COUNT, st, 3);
        if (st != v.style) { v.style = st; speakNow(); }
        // the test line: type anything, Enter or Speak plays it
        float x = px + 16, w = pw - 32, bh = (float)theme.buttonH;
        ui.drawText("Say something", x, y + 4, theme.text, 2);
        y += 26;
        float inW = w - 230;
        if (clicked()) lineFocus = hovered(x, y, inW, bh);
        {
            // a long line: the box shows its end (where you're typing)
            int fit = std::max(4, (int)((inW - 2.0f * theme.buttonPad - 4.0f) / std::max(1, ui.textWidth("M", 2))));
            std::string shown = (int)testLine.size() > fit ? testLine.substr(testLine.size() - fit) : testLine;
            drawInput(ui, shown, "type a line to hear", x, y, inW, lineFocus, std::fmod(caret, 1.0f) < 0.55f);
        }
        if (button(ui, "Speak", x + inW + 10, y, 100, bh)) speakNow();
        if (button(ui, "New voice", x + inW + 120, y, 110, bh)) {
            v = Voice::random((uint32_t)std::chrono::steady_clock::now().time_since_epoch().count());
            speakNow();
        }
        y += bh + 6;
        ui.drawText("sliders speak the line when let go; Enter speaks while typing", x, y, theme.textDim, 1);
    }

    void favoritesTab(UIRenderer& ui, float px, float pw, float bottom) {
        const auto& theme = gResourcePacks.getTheme();
        float bh = (float)theme.buttonH;
        float x = px + 16, w = pw - 32;

        if (edit.isAvatar()) avStep(ui,"Load",{"All","Hair","Face","Outfit"},loadPart);
        // name + save
        ui.drawText("Save this look as", x, y, theme.text, 2);
        y += 24;
        float inW = w - 110;
        if (clicked()) nameFocus = hovered(x, y, inW, bh);
        drawInput(ui, favName, "name", x, y, inW, nameFocus, std::fmod(caret, 1.0f) < 0.55f);
        if (button(ui, "Save", x + inW + 10, y, 100, bh)) saveFavorite();
        y += bh + 8;
        if (!status.empty()) ui.drawText(status, x, y, theme.accent, 1);
        y += 18;
        ui.drawRect(x, y, w, 1, theme.border);
        y += 10;

        if (favorites.list.empty()) {
            ui.drawText("No favorites yet.", x, y + 4, theme.textDim, 2);
            return;
        }
        // list, a page at a time
        float rowH = 40;
        int perPage = std::max(1, (int)((bottom - y - 40) / rowH));
        int pages = ((int)favorites.list.size() + perPage - 1) / perPage;
        favPage = std::clamp(favPage, 0, pages - 1);
        int first = favPage * perPage;
        for (int i = first; i < std::min((int)favorites.list.size(), first + perPage); i++) {
            const auto& [name, a] = favorites.list[i];
            bool cur = a == edit;
            ui.drawRect(x, y, w, rowH - 4, cur ? theme.bgHover : theme.inputBg);
            ui.drawBorder(x, y, w, rowH - 4, cur ? theme.accent : theme.border, 1.0f);
            // colour chips: skin, hair, top, bottom
            glm::u8vec3 chips[4] = { a.skin, a.hair, a.topColor, a.bottomColor };
            for (int k = 0; k < 4; k++) {
                float c[4] = { (float)chips[k].r, (float)chips[k].g, (float)chips[k].b, 255 };
                ui.drawRect(x + 8 + k * 14, y + 11, 12, 14, c);
            }
            float nx = x + 72, avail = w - 72 - 200;
            std::string shown = name;
            while (!shown.empty() && ui.textWidth(shown, 2) > avail) shown.pop_back();
            ui.drawText(shown, nx, y + (rowH - 4 - ui.textHeight(2)) * 0.5f, theme.text, 2);
            float bx = x + w - 196;
            if ((!loadPart || !edit.isAvatar() || a.isAvatar()) && button(ui, "Load", bx, y + 3, 90, rowH - 10)) {
                applyPart(a,loadPart); favName = name; status = "Loaded " + name; confirmDelete = -1;
            }
            const char* del = confirmDelete == i ? "Sure?" : "Delete";
            if (button(ui, del, bx + 98, y + 3, 90, rowH - 10)) {
                if (confirmDelete == i) {
                    status = "Deleted " + name;
                    favorites.remove((size_t)i);
                    confirmDelete = -1;
                    return;
                }
                confirmDelete = i;
            }
            y += rowH;
        }
        if (pages > 1) {
            char b[32]; std::snprintf(b, sizeof(b), "%d / %d", favPage + 1, pages);
            float yy = bottom - 34;
            if (button(ui, "<", x, yy, 40, 28)) favPage--;
            ui.drawTextCentered(b, x + 44, yy, 100, 28, theme.textDim, 2);
            if (button(ui, ">", x + 148, yy, 40, 28)) favPage++;
        }
    }

    void saveFavorite() {
        std::string n = favName;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        while (!n.empty() && n.front() == ' ') n.erase(n.begin());
        if (n.empty()) { status = "Type a name first"; nameFocus = true; return; }
        bool replaced = false;
        for (auto& e : favorites.list) if (e.first == n) replaced = true;
        favorites.put(n, edit);
        status = (replaced ? "Updated " : "Saved ") + n;
        favName.clear();
        nameFocus = false;
    }

    // ── Animations ────────────────────────────────────────
    // Categories: "Game" (the game's states) then each clip
    // category; a page of entries; the transport underneath
    std::vector<std::string> animCategories() const {
        std::vector<std::string> c = { "Game" };
        for (int i = 0; i < gAnims.count(); i++) {
            const std::string& k = gAnims.info(i).category;
            if (std::find(c.begin(), c.end(), k) == c.end()) c.push_back(k);
        }
        std::sort(c.begin() + 1, c.end());
        return c;
    }
    void animationsTab(UIRenderer& ui, float px, float pw, float bottom, float dt) {
        const auto& theme = gResourcePacks.getTheme();
        float x = px + 16, w = pw - 32;
        // categories
        std::vector<std::string> cats = animCategories();
        if (animCat >= (int)cats.size()) animCat = 0;
        std::vector<const char*> names;
        for (auto& c : cats) names.push_back(c.c_str());
        float saveCx = cx, saveCw = cw;
        cx = x; cw = w;
        int before = animCat;
        pickGrid(ui, names.data(), (int)names.size(), animCat, 4);
        if (animCat != before) { animSel = 0; animPage = 0; animTime = 0.0f; }
        // the entries of this category: (label, index)
        std::vector<std::pair<std::string, int>> list;
        if (animCat == 0) {
            const auto& st = animpreview::states();
            for (int i = 0; i < (int)st.size(); i++) list.push_back({ st[i].name, i });
        } else {
            for (int i = 0; i < gAnims.count(); i++)
                if (gAnims.info(i).category == cats[(size_t)animCat]) {
                    const ClipInfo& c = gAnims.info(i);
                    list.push_back({ c.name + "  [" + c.pack + "]", i });
                }
            std::sort(list.begin(), list.end());
        }
        bool found = false;
        for (auto& e : list) if (e.second == animSel) found = true;
        if (!found && !list.empty()) { animSel = list[0].second; animTime = 0.0f; }
        // a page of them
        float rowH = 26.0f, transportH = 150.0f;
        int perPage = std::max(1, (int)((bottom - transportH - y) / (rowH + 3)));
        int pages = std::max(1, ((int)list.size() + perPage - 1) / perPage);
        animPage = std::clamp(animPage, 0, pages - 1);
        for (int i = animPage * perPage; i < std::min((int)list.size(), (animPage + 1) * perPage); i++) {
            bool sel = list[(size_t)i].second == animSel, hov = hovered(x, y, w, rowH);
            ui.drawRect(x, y, w, rowH, sel ? theme.buttonBgHover : (hov ? theme.bgHover : theme.buttonBg));
            if (sel) ui.drawBorder(x, y, w, rowH, theme.accent, 2.0f);
            ui.drawText(list[(size_t)i].first, x + 8, y + (rowH - ui.textHeight(1)) * 0.5f, sel || hov ? theme.textHover : theme.text, 1);
            if (hov && clicked() && !sel) { animSel = list[(size_t)i].second; animTime = 0.0f; animPlaying = true; }
            y += rowH + 3;
        }
        // pages
        float ty = bottom - transportH + 6;
        if (pages > 1) {
            char pg[32]; std::snprintf(pg, sizeof(pg), "%d / %d", animPage + 1, pages);
            if (button(ui, "<", x, ty, 40, 26) && animPage > 0) animPage--;
            ui.drawTextCentered(pg, x + 44, ty, 90, 26, theme.text, 1);
            if (button(ui, ">", x + 138, ty, 40, 26) && animPage < pages - 1) animPage++;
        }
        ty += 34;
        // transport: what's playing, the time bar, play / speed / loop
        float dur = animCat == 0 ? animpreview::stateDuration(animSel)
                  : (animSel < gAnims.count() ? gAnims.info(animSel).duration : 1.0f);
        dur = std::max(dur, 0.01f);
        static const float SPEEDS[] = { 0.1f, 0.25f, 0.5f, 1.0f, 2.0f };
        static const char* SPEED_NAMES[] = { "0.1x", "0.25x", "0.5x", "1x", "2x" };
        if (animSpeed < 0 || animSpeed > 4) animSpeed = 3;
        if (animPlaying) {
            animTime += dt * SPEEDS[animSpeed];
            if (animTime > dur) { if (animLoop) animTime = std::fmod(animTime, dur); else { animTime = dur; animPlaying = false; } }
        }
        char info[96];
        bool loops = animCat != 0 && animSel < gAnims.count() && gAnims.info(animSel).loop;
        std::snprintf(info, sizeof(info), "%.2f / %.2f s%s", animTime, dur, loops ? "   - loops" : "");
        ui.drawText(info, x, ty, theme.textDim, 1);
        ty += 16;
        // the time bar (drag to scrub)
        float bx = x, bw = w, bh = 10;
        ui.drawRect(bx, ty, bw, bh, theme.inputBg);
        ui.drawRect(bx, ty, bw * std::clamp(animTime / dur, 0.0f, 1.0f), bh, theme.accent);
        ui.drawBorder(bx, ty, bw, bh, theme.border, 1.0f);
        if (clicked() && hovered(bx, ty - 6, bw, bh + 12)) dragging = 100;
        if (dragging == 100) { animTime = std::clamp((float)(mx - bx) / bw, 0.0f, 1.0f) * dur; animPlaying = false; }
        ty += bh + 10;
        float b1 = 90;
        if (button(ui, animPlaying ? "Pause" : "Play", x, ty, b1, 28)) {
            if (!animPlaying && animTime >= dur) animTime = 0.0f;
            animPlaying = !animPlaying;
        }
        if (button(ui, "<<", x + b1 + 6, ty, 40, 28)) animTime = 0.0f;
        float sx = x + b1 + 52;
        for (int i = 0; i < 5; i++) {
            float bw2 = 52;
            bool sel = i == animSpeed, hov = hovered(sx, ty, bw2, 28);
            ui.drawRect(sx, ty, bw2, 28, sel ? theme.buttonBgHover : (hov ? theme.bgHover : theme.buttonBg));
            ui.drawBorder(sx, ty, bw2, 28, sel ? theme.accent : theme.buttonBorder, sel ? 2.0f : 1.0f);
            ui.drawTextCentered(SPEED_NAMES[i], sx, ty, bw2, 28, sel || hov ? theme.textHover : theme.text, 1);
            if (hov && clicked()) animSpeed = i;
            sx += bw2 + 4;
        }
        if (button(ui, animLoop ? "Loop: on" : "Loop: off", sx + 6, ty, std::max(80.0f, x + w - sx - 6), 28)) animLoop = !animLoop;
        cx = saveCx; cw = saveCw;
    }

    // ── Widgets ───────────────────────────────────────────
    void label(UIRenderer& ui, const char* t) {
        const auto& theme = gResourcePacks.getTheme();
        int sc = ui.textWidth(t, 2) <= labelW - 8 ? 2 : 1;
        ui.drawText(t, left, y + (30 - ui.textHeight(sc)) * 0.5f, theme.text, sc);
    }

    bool button(UIRenderer& ui, const char* text, float x, float yy, float w, float h) {
        const auto& theme = gResourcePacks.getTheme();
        bool hov = hovered(x, yy, w, h);
        ui.drawRect(x, yy, w, h, hov ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(x, yy, w, h, theme.buttonBorder, 1.0f);
        int sc = ui.textWidth(text, 2) <= w - 6 ? 2 : 1;
        ui.drawTextCentered(text, x, yy, w, h, hov ? theme.textHover : theme.text, sc);
        return hov && clicked();
    }

    // Buttons in a grid, one selected; advances y
    void pickGrid(UIRenderer& ui, const char* const* opts, int n, int& selected, int cols) {
        const auto& theme = gResourcePacks.getTheme();
        float gap = 4.0f, bw = (cw - gap * (cols - 1)) / cols, h = 30.0f;
        int rows = (n + cols - 1) / cols;
        for (int i = 0; i < n; i++) {
            float bx = cx + (i % cols) * (bw + gap), by = y + (i / cols) * (h + gap);
            bool hov = hovered(bx, by, bw, h), sel = i == selected;
            ui.drawRect(bx, by, bw, h, sel ? theme.buttonBgHover : (hov ? theme.bgHover : theme.buttonBg));
            ui.drawBorder(bx, by, bw, h, sel ? theme.accent : theme.buttonBorder, sel ? 2.0f : 1.0f);
            int scale = ui.textWidth(opts[i], 2) <= bw - 6 ? 2 : 1;
            ui.drawTextCentered(opts[i], bx, by, bw, h, sel || hov ? theme.textHover : theme.text, scale);
            if (hov && clicked()) selected = i;
        }
        y += rows * (h + gap) + 6;
    }

    // A slider from lo to 1; advances y
    void slider(UIRenderer& ui, int id, float* v, float lo, float hi) {
        const auto& theme = gResourcePacks.getTheme();
        float x = cx, w = cw, sy = y + 11, th = 8.0f, t = (*v - lo) / (hi - lo);
        ui.drawRect(x, sy, w, th, theme.inputBg);
        ui.drawRect(x, sy, w * t, th, theme.buttonBg);
        if (lo < 0) ui.drawRect(x + w * 0.5f - 1, sy - 3, 2, th + 6, theme.border);   // the middle mark
        ui.drawBorder(x, sy, w, th, theme.border, 1.0f);
        float kx = x + w * t;
        ui.drawRect(kx - 6, sy - 6, 12, th + 12, dragging == id ? theme.textHover : theme.accent);
        gNav.setKind(x - 8, sy - 10, w + 16, th + 20, PadNav::Kind::Slider, (8.0f + w * t) / (w + 16.0f));   // pad: left / right
        if (clicked() && hovered(x - 8, sy - 10, w + 16, th + 20)) dragging = id;
        if (dragging == id) {
            float f = std::clamp((float)(mx - x) / w, 0.0f, 1.0f);
            *v = lo + f * (hi - lo);
            if (lo < 0 && std::fabs(*v) < 0.06f) *v = 0.0f;                 // snap to the middle
        }
        y += sliderStep;
    }
    float sliderStep = 38.0f;   // a slider row's height (the avatar Body tab packs its rows tighter)

    // One of many, a step at a time: < name (n / N) >; advances y
    void stepper(UIRenderer& ui, const char* const* opts, int n, int& selected) {
        const auto& theme = gResourcePacks.getTheme();
        const float h = 30.0f, bw = 40.0f;
        if (button(ui, "<", cx, y, bw, h)) selected = (selected + n - 1) % n;
        if (button(ui, ">", cx + cw - bw, y, bw, h)) selected = (selected + 1) % n;
        const std::string s = std::string(opts[std::clamp(selected, 0, n - 1)]) + "  (" + std::to_string(selected + 1) + "/" + std::to_string(n) + ")";
        const int sc = ui.textWidth(s, 2) <= cw - 2 * bw - 12 ? 2 : 1;
        ui.drawRect(cx + bw + 4, y, cw - 2 * bw - 8, h, theme.inputBg);
        ui.drawTextCentered(s, cx + bw + 4, y, cw - 2 * bw - 8, h, theme.text, sc);
        y += h + 8;
    }

    // Any colour: hue, saturation, brightness sliders under the
    // swatches (the swatches are the quick picks); advances y
    void colourSliders(UIRenderer& ui, int id, glm::u8vec3& c) {
        float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
        const float mx = std::max({ r, g, b }), mn = std::min({ r, g, b }), d = mx - mn;
        float hue = 0.0f;
        if (d > 1e-5f) {
            if (mx == r) hue = std::fmod((g - b) / d, 6.0f);
            else if (mx == g) hue = (b - r) / d + 2.0f;
            else hue = (r - g) / d + 4.0f;
            hue /= 6.0f;
            if (hue < 0.0f) hue += 1.0f;
        } else hue = hsvHue[id];                         // (grey: keep the hue it had)
        float sat = mx > 1e-5f ? d / mx : 0.0f, val = mx;
        const float h0 = hue, s0 = sat, v0 = val;
        label(ui, "  Hue");   slider(ui, id, &hue, 0.0f, 1.0f);
        label(ui, "  Sat.");  slider(ui, id + 1, &sat, 0.0f, 1.0f);
        label(ui, "  Light"); slider(ui, id + 2, &val, 0.0f, 1.0f);
        hsvHue[id] = hue;
        if (hue == h0 && sat == s0 && val == v0) return;
        // back to RGB
        const float hh = std::fmod(hue, 1.0f) * 6.0f, cc = val * sat, xx = cc * (1.0f - std::fabs(std::fmod(hh, 2.0f) - 1.0f)), m = val - cc;
        float rr = 0, gg = 0, bb = 0;
        if (hh < 1) { rr = cc; gg = xx; } else if (hh < 2) { rr = xx; gg = cc; } else if (hh < 3) { gg = cc; bb = xx; }
        else if (hh < 4) { gg = xx; bb = cc; } else if (hh < 5) { rr = xx; bb = cc; } else { rr = cc; bb = xx; }
        c = glm::u8vec3((uint8_t)std::lround((rr + m) * 255), (uint8_t)std::lround((gg + m) * 255), (uint8_t)std::lround((bb + m) * 255));
    }
    std::map<int, float> hsvHue;

    // Colour squares, wrapping; advances y
    void swatches(UIRenderer& ui, const std::vector<glm::u8vec3>& cols, glm::u8vec3& value) {
        const auto& theme = gResourcePacks.getTheme();
        float size = 26.0f, gap = 8.0f;
        int perRow = std::max(1, (int)((cw + gap) / (size + gap)));
        for (size_t i = 0; i < cols.size(); i++) {
            float sx = cx + (i % perRow) * (size + gap), sy = y + 2 + (i / perRow) * (size + gap);
            float c[4] = { (float)cols[i].r, (float)cols[i].g, (float)cols[i].b, 255.0f };
            bool sel = cols[i] == value, hov = hovered(sx, sy, size, size);
            ui.drawRect(sx, sy, size, size, c);
            float o = sel ? 3.0f : 0.0f;
            ui.drawBorder(sx - o, sy - o, size + 2 * o, size + 2 * o,
                          sel ? theme.textHover : (hov ? theme.accent : theme.border), sel ? 2.0f : 1.0f);
            if (hov && clicked()) value = cols[i];
        }
        int rows = ((int)cols.size() + perRow - 1) / perRow;
        y += std::max(1, rows) * (size + gap) + 6;
    }
};
