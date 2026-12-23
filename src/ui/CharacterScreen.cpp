// CharacterScreen.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "CharacterScreen.h"
#include "../game/ItemRegistry.h"
#include "../entity/BodyMass.h"

auto CharacterScreen::begin(const Appearance& current) -> void {
        original = edit = current;
        making = charFocus = createNow = false;
        if (tab == NAME_TAB) tab = 0;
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
        previewGear.clear(); listenDemo=false; testReaction(0); hairPage=hairChannel=facePage=previewPose=0; zoom=0; spinningPreview=true; linked=false; loadPart=0;
        lockHair=lockFace=lockOutfit=false;
    }

auto CharacterScreen::animPreview() const -> AnimView {
        AnimView v;
        if (tab != 5) return v;
        v.active = true;
        if (animCat == 0) v.state = animSel; else v.clip = animSel;
        v.time = animTime;
        return v;
    }

auto CharacterScreen::onKey(int key) -> void {
        if (making && tab == NAME_TAB && charFocus) {
            if (key == GLFW_KEY_BACKSPACE && !newName.empty()) { newName.pop_back(); nameNote.clear(); }
            if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) { nameNote = characters::nameTrouble(newName); if (nameNote.empty()) charFocus = false; }
            return;
        }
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

auto CharacterScreen::update(UIRenderer& ui, float dt) -> ScreenResult {
        previewResponse.tick(dt);
        previewHitAge=std::min(1.f,previewHitAge+dt);
        const auto& theme = gResourcePacks.getTheme();
        float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
        mousePrev = mouseDown;
        double pmx = mx;
        gNav.cursor(window, &mx, &my);
        mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);
        caret += dt;

        ui.begin();
        if (!inScene) ui.drawRect(0, 0, sw, sh, theme.overlay);

        // ── Layout ────────────────────────────────────────
        float pw = std::min(620.0f, sw * 0.52f), ph = std::min(720.0f, sh - 30.0f);
        float px = 20.0f, py = std::max(15.0f, (sh - ph) * 0.5f);
        drawPanel(ui, px, py, pw, ph);
        ui.drawText(making ? "New" : "Character", px + 16, py + 12, theme.title, 2);

        if (clicked()) { beforeClick=edit; restoring=false; }
        auto restore=[&](auto& from,auto& to) {
            if (from.empty()) return;
            restoring=true; to.push_back(edit); edit=from.back(); from.pop_back();
        };
        const float cell=(pw-188)/4;
        if (button(ui,"Undo",px+158,py+5,cell,28)) restore(undoLooks,redoLooks);
        if (button(ui,"Redo",px+162+cell,py+5,cell,28)) restore(redoLooks,undoLooks);
        if (button(ui,spinningPreview?"Pause":closeView()?"Center":"Spin",px+166+2*cell,py+5,cell,28)) spinningPreview=!spinningPreview;
        const char* views[]={"Auto","Body","Bust","Face"};
        if (button(ui,views[zoom],px+170+3*cell,py+5,cell,28)) zoom=(zoom+1)%4;

        // Tabs
        static const char* TABS[] = { "Body", "Face", "Hair", "Outfit", "Presets", "Moves", "Voice", "Design", "Gear", "Name" };
        {
            std::vector<int> order = edit.isAvatar() && avBase() ? std::vector<int>{0,1,2,3,7,8,5,6,4} : std::vector<int>{0,1,2,3,4,5,6};
            if (making) order.insert(order.begin(), NAME_TAB);
            if (std::find(order.begin(), order.end(), tab) == order.end()) tab = 0;
            const int NT = (int)order.size();
            float tx = px + 16, tw = (pw - 32 - 4 * (NT - 1)) / (float)NT, ty = py + 40, th = 30;
            for (int index = 0; index < NT; index++) {
                const int i = order[(size_t)index];
                float bx = tx + index * (tw + 4);
                bool sel = tab == i, hov = hovered(bx, ty, tw, th);
                ui.drawRect(bx, ty, tw, th, sel ? theme.buttonBgHover : (hov ? theme.bgHover : theme.buttonBg));
                ui.drawBorder(bx, ty, tw, th, sel ? theme.accent : theme.buttonBorder, sel ? 2.0f : 1.0f);
                int sc = ui.textWidth(TABS[i], 2) <= tw - 6 ? 2 : 1;
                ui.drawTextCentered(TABS[i], bx, ty, tw, th, sel || hov ? theme.textHover : theme.text, sc);
                if (hov && clicked() && tab != i) { tab = i; nameFocus = lineFocus = false; charFocus = i == NAME_TAB; confirmDelete = -1; if (i == 5 && spinningPreview) turn = 20.0f; }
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
        case NAME_TAB: nameTab(ui, px, pw); break;
        case 8: {
            // Keep scripted previews and the picker on the same transient list.
            std::array<std::vector<const ItemDef*>,WORN_SLOTS> slots;
            for (const auto& item:gItems.all())
                if (item.worn>=0 && item.worn<WORN_SLOTS && !item.gear.shape.empty())
                    slots[item.worn].push_back(&item);
            ui.drawText("Preview only. Your inventory and presets stay unchanged.",left,y+4,theme.textDim,1);
            y+=28;
            for (int slot=0;slot<WORN_SLOTS;slot++) {
                std::vector<std::string> names{"None"};
                const auto& items=slots[slot];
                int choice=0;
                for (auto* item:items) {
                    names.push_back(item->displayName.empty()?pretty(item->name):item->displayName);
                    if (std::find(previewGear.begin(),previewGear.end(),item->gear)!=previewGear.end())
                        choice=int(names.size())-1;
                }
                int before=choice;
                avStep(ui,pretty(wornSlotKey(WornSlot(slot))).c_str(),names,choice);
                if (choice==before) continue;
                for (auto* item:items)
                    previewGear.erase(std::remove(previewGear.begin(),previewGear.end(),item->gear),previewGear.end());
                if (choice) previewGear.push_back(items[choice-1]->gear);
            }
            if (button(ui,"Remove all gear",cx,y,cw,30)) previewGear.clear();
            y+=40;
            avStep(ui,"Preview wind",{"Still","Breeze","Gusts"},previewWind);
            ui.drawText("Open Moves to test this gear in motion.",left,y+4,theme.textDim,1);
            break;
        }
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
        if (button(ui, making ? "Create" : "Done", px + 16 + (bw + 10) * 2, by, bw, bh) || createNow) {
            createNow = false;
            nameNote = making ? characters::nameTrouble(newName) : std::string();
            if (nameNote.empty()) { accepted = true; result = ScreenResult::CloseMenu; }
            else { tab = NAME_TAB; charFocus = true; nameFocus = lineFocus = false; }     // (it wants a name first)
        }

        // ── Preview area (the body is drawn into it after) ─
        float qx = px + pw + 20, qy = py, qw = sw - qx - 20, qh = ph;
        if (qw > 100) {
            if (!inScene) {
                ui.drawRect(qx, qy, qw, qh, theme.bg);
                ui.drawBorder(qx, qy, qw, qh, theme.border, 1.0f);
            }
            const char* lights[]={"Studio","Sunset","Moon","World"};
            // Keep controls outside the viewport so the 3D pass cannot cover them.
            const int cols=qw>=490 ? 8 : qw>=246 ? 4 : 2;
            const float width=(qw-8)/cols, toolbar=qh-8-(8/cols)*32;
            auto control=[&](int index,const char* title,bool active=false) {
                float x=qx+6+(index%cols)*width, top=qy+toolbar+(index/cols)*32;
                bool hit=button(ui,title,x,top,width-4,28);
                if (active) ui.drawBorder(x,top,width-4,28,theme.accent,2);
                return hit;
            };
            if (control(0,lights[previewLight])) previewLight=(previewLight+1)%4;
            static constexpr float angles[]={-90,-45,0,45,90,180};
            static const char* names[]={"Left","-45","Front","+45","Right","Back"};
            for (int i=0;i<6;i++) {
                bool held=!spinningPreview && std::abs(std::remainder(turn-angles[i],360.f))<.5f;
                if (control(i+1,names[i],held)) setTurn(angles[i]);
            }
            if (control(7,"Speak")) speakNow();
            preview = { (int)qx + 1, (int)qy + 1, (int)qw - 2, (int)toolbar - 4 };

            bool over = mx >= qx && mx <= qx + qw && my >= qy && my < qy + toolbar - 3;
            if (over && clicked()) spinning = true;
            if (!mouseDown) spinning = false;
            if (spinning) {
                if (mx!=pmx) setTurn(turn+(float)(mx-pmx)*.6f);
            }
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

// A new character's name, and what they start with
auto CharacterScreen::nameTab(UIRenderer& ui, float px, float pw) -> void {
        const auto& theme = gResourcePacks.getTheme();
        const float bh = (float)theme.buttonH, sw = 130.0f, w = pw - 32 - sw - 8;
        ui.drawText("Name", left, y + 4, theme.text, 2);
        y += 30;
        if (clicked()) charFocus = hovered(px + 16, y, w, bh);
        else hovered(px + 16, y, w, bh);
        drawInput(ui, newName, "what are they called?", px + 16, y, w, charFocus, std::fmod(caret, 1.0f) < 0.55f);
        if (button(ui, "Suggest", px + 16 + w + 8, y, sw, bh)) { newName = characters::suggestName((uint32_t)std::chrono::steady_clock::now().time_since_epoch().count()); nameNote.clear(); }   // (a controller can't type one)
        y += bh + 8;
        ui.drawText(nameNote.empty() ? "up to 24 letters, numbers, spaces, - and _" : nameNote, left, y, nameNote.empty() ? theme.textDim : theme.accent, 1);
        y += 34;
        bodyPick(ui);
    }

auto CharacterScreen::avStep(UIRenderer& ui, const char* name, const std::vector<std::string>& names, int& v, bool prettyNames) -> void {
        if (names.empty()) return;
        std::vector<std::string> shown; for (const std::string& n : names) shown.push_back(prettyNames ? pretty(n) : n);
        std::vector<const char*> c; for (const std::string& n : shown) c.push_back(n.c_str());
        v = std::clamp(v, 0, (int)c.size() - 1);
        label(ui, name); stepper(ui, c.data(), (int)c.size(), v);
    }

auto CharacterScreen::bodyPick(UIRenderer& ui) -> void {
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

auto CharacterScreen::avBodyTab(UIRenderer& ui) -> void {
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
        sliderStep = 29.0f;
        for (S& r : rows) {
            label(ui,r.name);
            if (r.v==&edit.avWaist) {
                // Keep zero in the centre and give extra fullness the last quarter.
                float u=*r.v>1.f ? .5f+(*r.v-1.f)/5.f : *r.v>0 ? *r.v*.5f : *r.v;
                slider(ui,id++,&u,-1.f,1.f);
                *r.v=u>.5f ? 1.f+(u-.5f)*5.f : u>0 ? u*2.f : u;
            } else slider(ui,id++,r.v,-1.f,1.f);
        }
        sliderStep = 38.0f;
        int depth=edit.style.bellyDepth+2;
        avStep(ui,"Belly depth",{"Flat","Trim","Original","Full","Round"},depth);
        edit.style.bellyDepth=depth-2;
    }

auto CharacterScreen::applyPart(const Appearance& source, int part) -> void {
        if (!part || !edit.isAvatar() || !source.isAvatar()) { edit=source; return; }
        auto& d=edit.style;
        const auto& s=source.style;
        if (part==1) {
            auto available=gAvatars.hairChoices(avBase());
            if (std::find(available.begin(),available.end(),source.avHair)!=available.end()) edit.avHair=source.avHair;
            edit.hair=source.hair;
            d.cut=s.cut; d.extension=s.extension; d.locks=s.locks; d.fringe=s.fringe; d.crest=s.crest; d.dye=s.dye;
            d.accent=s.accent; d.second=s.second; d.shine=s.shine;
            d.hairline=s.hairline; d.temples=s.temples; d.tintOn=s.tintOn; d.tintRGB=s.tintRGB;
        } else if (part==2) {
            edit.avEyes=source.avEyes; edit.avBrows=source.avBrows; edit.avMouth=source.avMouth;
            edit.eyes=source.eyes; edit.makeup=source.makeup; edit.makeupOn=source.makeupOn; edit.eyeHeight=source.eyeHeight;
            d.ears=s.ears; d.jawWidth=s.jawWidth; d.chinShape=s.chinShape; d.cheekFill=s.cheekFill;
            d.noseSize=s.noseSize; d.eyeSpacing=s.eyeSpacing;
            d.gaze=s.gaze; d.irisSize=s.irisSize; d.irisDesign=s.irisDesign; d.browWidth=s.browWidth; d.lips=s.lips;
            d.moustache=s.moustache; d.beard=s.beard; d.moustache3D=s.moustache3D; d.beard3D=s.beard3D; d.glasses=s.glasses;
            d.browAngle=s.browAngle; d.browWeight=s.browWeight; d.beardLength=s.beardLength;
            d.customBeard=s.customBeard; d.beardColour=s.beardColour;
            d.markX=s.markX; d.markY=s.markY;
            d.mood=s.mood; d.nose=s.nose; d.cheeks=s.cheeks; d.pupil=s.pupil; d.browLift=s.browLift;
            d.splitEyes=s.splitEyes; d.iris=s.iris; d.ink=s.ink; d.side=s.side; d.marks=s.marks;
        } else {
            edit.avTop=source.avTop; edit.avBottom=source.avBottom; edit.avWarmers=source.avWarmers;
            edit.avTopCol=source.avTopCol; edit.avBottomCol=source.avBottomCol; edit.avWarmersCol=source.avWarmersCol;
            edit.avLegs=source.avLegs; edit.avJeans=source.avJeans; edit.avUnder=source.avUnder;
            edit.topColor=source.topColor; edit.bottomColor=source.bottomColor; edit.legColor=source.legColor;
            edit.avShoes=source.avShoes;
            d.suit=s.suit; d.jacket=s.jacket; d.noTie=s.noTie;
            d.coat=s.coat; d.shirt=s.shirt; d.trousers=s.trousers; d.tie=s.tie;
            if (s.outer==7) d.accent=s.accent;
            d.outer=s.outer; d.arms=s.arms; d.lower=s.lower; d.gaiters=s.gaiters; d.gloves=s.gloves;
            d.rightLeg=s.rightLeg; d.rightLegColour=s.rightLegColour;
            d.mask=s.mask; d.sleevesL=s.sleevesL; d.sleevesR=s.sleevesR;
            d.collar=s.collar; d.belt=s.belt; d.earrings=s.earrings; d.wings=s.wings;
            d.wristL=s.wristL; d.wristR=s.wristR; d.cuffL=s.cuffL; d.cuffR=s.cuffR;
            d.fabric=s.fabric; d.pattern=s.pattern; d.cloth=s.cloth; d.trim=s.trim; d.metal=s.metal;
        }
    }

auto CharacterScreen::styleTab(UIRenderer& ui) -> void {
        auto& s=edit.style;
        static const char* pages[]={"Details","Hair","Trim","Dyes","Tools","Shape","Layers","Suit"};
        label(ui,"Design"); pickGrid(ui,pages,8,stylePage,8);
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
            avStep(ui,"Cut",{"Library","Kite bob","Tide sweep","Reed fall","Original","Crew fade","Rough crop","Side part","Quiff","Hawk","Curtains","High part","Curls","Waves","Ranger sweep","Amethyst"},s.cut);
            avStep(ui,"Hair dye",{"Solid","Split","Tips","Roots","Front","Streaks"},s.dye);
            avStep(ui,"Side locks",{"None","Short","Long","Left","Right"},s.locks);
            if (s.cut==0 || s.cut==4) avStep(ui,"Fringe",{"None","Blunt","Swept","Split"},s.fringe);
            avStep(ui,"Crown",{"None","Cowlick","Ears","Horns","Round ears"},s.crest);
            if (s.cut==0 || s.cut==4) avStep(ui,"Extension",{"None","High tail","Twins","Short twins"},s.extension);
            avStep(ui,"Highlights",{"Natural","Use right dye"},s.shine);
            label(ui,"Left / dye"); swatches(ui,gPalettes.cloth,s.accent);
            label(ui,"Right"); swatches(ui,gPalettes.cloth,s.second);
        } else if (stylePage==2) {
            avStep(ui,"Mask",{"None","Band","Vent"},s.mask);
            avStep(ui,"Collar",{"None","Ribbon","Studded","Metal"},s.collar);
            avStep(ui,"Ears",{"Natural","Pointed","Long pointed"},s.ears);
            avStep(ui,"Earrings",{"None","Both","Left","Right"},s.earrings);
            avStep(ui,"Belt",{"None","Classic","Studded"},s.belt);
            avStep(ui,"Back",{"None","Silver wings","Cloth wings","Split mantle","Quiver"},s.wings);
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
            avStep(ui,"Channel",{"Fabric","Trim","Metal",s.outer==7?"Apron":"Hair dye","Right lock","Left eye","Mark ink","Base hair","Eyes","Right leg"},paletteSlot);
            glm::u8vec3* channels[]={&s.cloth,&s.trim,&s.metal,&s.accent,&s.second,&s.iris,&s.ink,&edit.hair,&edit.eyes,&s.rightLegColour};
            auto& colour=*channels[paletteSlot];
            label(ui,"Palette"); swatches(ui,gPalettes.cloth,colour);
            colourSliders(ui,300+paletteSlot*3,colour);
            float chip[]={float(colour.r),float(colour.g),float(colour.b),255};
            ui.drawRect(cx,y,cw*0.3f,30,chip);
            if (button(ui,"Copy",cx+cw*0.32f,y,cw*0.32f,30)) copied=colour;
            if (button(ui,"Paste",cx+cw*0.66f,y,cw*0.34f,30)) colour=copied;
        } else if (stylePage==7) {
            avStep(ui,"Suit",{"Off","On"},s.suit);
            avStep(ui,"Jacket",{"Buttoned","Open","None"},s.jacket);
            avStep(ui,"Tie",{"On","Off"},s.noTie);
            avStep(ui,"Colour",{"Jacket","Trousers","Shirt","Tie"},suitSlot);
            glm::u8vec3* colours[]={&s.coat,&s.trousers,&s.shirt,&s.tie};
            auto& colour=*colours[suitSlot];
            swatches(ui,gPalettes.cloth,colour);
            colourSliders(ui,350+suitSlot*3,colour);
            if (button(ui,"Copy",cx,y,cw*.48f,30)) copied=colour;
            if (button(ui,"Paste",cx+cw*.52f,y,cw*.48f,30)) colour=copied;
        } else if (stylePage==6) {
            avStep(ui,"Outerwear",{"None","Crop moto","Sun plate","Bomber","Sailor crop","Harbor shirt","Ranger tunic","Work apron","Boardwalk blouse","Maple kimono","Indigo haori","Steel cuirass","Forest leathers","Open Boardwalk"},s.outer);
            avStep(ui,"Arms",{"None","Solo bolero","Pauldrons","Puff sleeves"},s.arms);
            avStep(ui,"Lower",{"None","Box pleats","Cargo","Sailor skirt","Trail shorts","Sweatpants","Boardwalk shorts","Maple dress","Indigo pants","Plate boots","Ranger boots"},s.lower);
            avStep(ui,"Gloves",{"None","Leather"},s.gloves);
            avStep(ui,"Boot tops",{"None","Laced","Greaves","Leather boots"},s.gaiters);
            label(ui,"Fabric"); swatches(ui,gPalettes.cloth,s.cloth);
            label(ui,"Trim"); swatches(ui,gPalettes.cloth,s.trim);
            label(ui,"Metal"); swatches(ui,gPalettes.cloth,s.metal);
        } else if (stylePage==5) {
            const std::vector<std::string> sizes={"Original","Narrow","Wide"};
            const std::vector<std::string> shift={"Centre","-6","-3","+3","+6"};
            avStep(ui,"Eye tilt",{"Original","Raised","Down","Sharp","Soft"},s.gaze);
            avStep(ui,"Iris size",{"Original","Small","Large"},s.irisSize);
            avStep(ui,"Brow width",sizes,s.browWidth);
            avStep(ui,"Mustache",{"None","Pencil","Chevron","Handlebar"},s.moustache);
            if (s.moustache) avStep(ui,"Finish",{"Painted","Sculpted"},s.moustache3D);
            avStep(ui,"Beard",{"None","Stubble","Goatee","Short","Full","Bushy"},s.beard);
            if (s.beard) avStep(ui,"Finish",{"Painted","Sculpted","Salt & pepper"},s.beard3D);
            avStep(ui,"Glasses",{"None","Round","Square","Browline"},s.glasses);
            avStep(ui,"Mouth",sizes,s.lips);
            avStep(ui,"Mark X",shift,s.markX);
            avStep(ui,"Mark Y",shift,s.markY);
        } else {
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

auto CharacterScreen::avFaceTab(UIRenderer& ui) -> void {
        static const char* pages[]={"Features","Proportions","Colours","Grooming","Expressions"};
        label(ui,"Face");
        pickGrid(ui,pages,5,facePage,5);
        auto& s=edit.style;
        if (facePage==4) {
            static const char* poses[]={"Auto","Happy","Angry","Worried","Surprised","Smug","Skeptical","Flinch","Focus","Tired","Grit","Relief"};
            label(ui,"Preview");
            pickGrid(ui,poses,faceCue::Count,previewPose,3);
            label(ui,"Test event");
            const char* events[]={"Test hit","Spotted","Parry","Dodge","Guard break","Block","Landing","Low health","Recovery"};
            for (int i=0;i<9;i++) {
                float width=(cw-8)/3;
                if (button(ui,events[i],cx+(i%3)*(width+4),y,width,30)) testReaction(i+1);
                if (i%3==2) y+=34;
            }
            y+=10;
            avStep(ui,"Resting face",{"Natural","Happy","Angry","Worried","Surprised","Smug"},s.mood);
            y+=14;
            const char* lines[]={"Hello there! Are you sure?", "Stop! Help me!", "Wow! That was easy."};
            for (auto line:lines) {
                if (button(ui,line,cx,y,cw,32)) {
                    testReaction(0); previewPose=0;
                    if (speakTest) speakTest(edit.voice,line);
                }
                y+=38;
            }
            if (button(ui,listenDemo?"Stop listening demo":"Preview listening",cx,y,cw,30)) listenDemo=!listenDemo;
            return;
        }
        if (facePage==3) {
            avStep(ui,"Brow angle",{"Original","Lift","Dip","High lift","Deep dip"},s.browAngle);
            avStep(ui,"Brow weight",{"Original","Bold","Heavy"},s.browWeight);
            avStep(ui,"Mustache",{"None","Pencil","Chevron","Handlebar"},s.moustache);
            if (s.moustache) avStep(ui,"Finish",{"Painted","Sculpted"},s.moustache3D);
            avStep(ui,"Beard",{"None","Stubble","Goatee","Short","Full","Bushy"},s.beard);
            if (s.beard) avStep(ui,"Finish",{"Painted","Sculpted","Salt & pepper"},s.beard3D);
            if (s.beard>1 && s.beard3D)
                avStep(ui,"Length",{"Original","Medium","Long","Extra long"},s.beardLength);
            int linkedColour=s.customBeard;
            avStep(ui,"Facial hair",{"Match hair","Custom"},s.customBeard);
            if (s.customBeard) {
                if (!linkedColour && s.beardColour==glm::u8vec3(0)) s.beardColour=edit.hair;
                colourSliders(ui, 680, s.beardColour);
            }
            return;
        }
        if (facePage==1) {
            auto adjust=[&](const char* title,int& value,const char* low,const char* high) {
                int pos=value+2;
                avStep(ui,title,{std::string("Very ")+low,low,"Original",high,std::string("Very ")+high},pos,false);
                value=pos-2;
            };
            adjust("Jaw width",s.jawWidth,"Narrow","Wide");
            adjust("Chin",s.chinShape,"Pointed","Square");
            adjust("Cheeks",s.cheekFill,"Lean","Full");
            adjust("Nose size",s.noseSize,"Small","Large");
            adjust("Eye spacing",s.eyeSpacing,"Close","Wide");
            if (button(ui,"Reset proportions",cx,y+12,cw,32))
                s.jawWidth=s.chinShape=s.cheekFill=s.noseSize=s.eyeSpacing=0;
            return;
        }
        auto names = [](const char* set) {
            auto it = gAvatars.spriteNames.find(set); std::vector<std::string> v = it == gAvatars.spriteNames.end() ? std::vector<std::string>() : it->second;
            v.erase(std::remove(v.begin(), v.end(), std::string("Closed")), v.end());   // (the blink)
            return v;
        };
        if (!facePage) {
            avStep(ui, "Eyes", names("eyes"), edit.avEyes);
            avStep(ui, "Iris", names("irises"), edit.style.irisDesign);
            avStep(ui, "Brows", names("brows"), edit.avBrows);
            avStep(ui, "Mouth", names("mouths"), edit.avMouth);
            avStep(ui,"Nose",names("noses"),s.nose);
            label(ui,"Eye height");
            float height=(float)-edit.eyeHeight;
            slider(ui,90,&height,-(float)Appearance::EYE_SHIFT,(float)Appearance::EYE_SHIFT);
            edit.eyeHeight=-(int)std::lround(height);
            return;
        }
        label(ui,"Skin");
        swatches(ui,gPalettes.skin,edit.skin);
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

    }

auto CharacterScreen::avHairTab(UIRenderer& ui) -> void {
        static const char* pages[]={"Style","Hairline","Colours"};
        label(ui,"Hair"); pickGrid(ui,pages,3,hairPage,3);
        auto& style=edit.style;
        if (hairPage==1) {
            int height=style.hairline+2;
            avStep(ui,"Height",{"Lowest","Low","Original","High","Highest"},height);
            style.hairline=height-2;
            avStep(ui,"Temples",{"Original","Slight","Moderate","Deep","Deepest"},style.temples);
            if (button(ui,"Reset hairline",cx,y+8,cw,32)) style.hairline=style.temples=0;
            return;
        }
        if (hairPage==2) {
            const char* channels[]={"Base","Roots","Tips","Highlights"};
            label(ui,"Colour"); pickGrid(ui,channels,4,hairChannel,4);
            if (hairChannel) {
                int& on=style.tintOn[hairChannel-1];
                avStep(ui,"Tint",{"Natural","Custom"},on);
                if (!on) return;
            }
            auto& colour=hairChannel?style.tintRGB[hairChannel-1]:edit.hair;
            label(ui,"Palette"); swatches(ui,gPalettes.hair,colour);
            colourSliders(ui,150,colour);
            return;
        }
        avStep(ui,"Preview wind",{"Still","Breeze","Gusts"},previewWind);
        avStep(ui,"Cut",{"Library","Kite bob","Tide sweep","Reed fall","Original","Crew fade","Rough crop","Side part","Quiff","Hawk","Curtains","High part","Curls","Waves","Ranger sweep","Amethyst"},edit.style.cut);
        if (edit.style.cut==0 || edit.style.cut==4) {
            const std::vector<int> ids = gAvatars.hairChoices(gAvatars.base(edit.avatar));
            std::vector<const char*> h; int sel = -1;
            for (int i : ids) { if (i == edit.avHair) sel = (int)h.size(); h.push_back(gAvatars.hairLabels[(size_t)i].c_str()); }
            if (!h.empty()) { int s = sel; pickGrid(ui, h.data(), (int)h.size(), s, 3, 25.f); if (s != sel && s >= 0) edit.avHair = ids[(size_t)s]; }
        }
        // Base colour and optional tints live together under Colours.
    }

auto CharacterScreen::avOutfitTab(UIRenderer& ui) -> void {
        avStep(ui,"Fit view",{"Normal","Wireframe","Bone weights"},previewFit);
        avStep(ui, "Base / swim", avPresets("under"), edit.avUnder);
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

auto CharacterScreen::bodyTab(UIRenderer& ui) -> void {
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

auto CharacterScreen::faceTab(UIRenderer& ui) -> void {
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

auto CharacterScreen::hairTab(UIRenderer& ui) -> void {
        if (edit.isAvatar() && gAvatars.base(edit.avatar)) { avHairTab(ui); return; }
        label(ui, "Style");
        pickGrid(ui, look::HAIRSTYLES, look::count(look::HAIRSTYLES), edit.hairStyle, 3);
        label(ui, "Colour");
        swatches(ui, gPalettes.hair, edit.hair);
        label(ui, "Extra");
        pickGrid(ui, look::EXTRAS, look::count(look::EXTRAS), edit.extra, 3);
    }

auto CharacterScreen::outfitTab(UIRenderer& ui) -> void {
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

auto CharacterScreen::voiceTab(UIRenderer& ui, float px, float pw) -> void {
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

auto CharacterScreen::favoritesTab(UIRenderer& ui, float px, float pw, float bottom) -> void {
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

        static const char* groups[]={"Built-in","My presets"};
        int oldPage=presetPage;
        pickGrid(ui,groups,2,presetPage,2);
        if (oldPage!=presetPage) { nameFocus=false; confirmDelete=-1; favPage=0; }
        if (!presetPage) {
            int rows=std::max(1,int((bottom-y)/42));
            if ((int)samples.list.size()>rows) {
                rows=std::max(1,int((bottom-y-40)/42));
                int pages=((int)samples.list.size()+rows-1)/rows;
                if (button(ui,"<",x,bottom-34,40,28)) --favPage;
                if (button(ui,">",x+w-40,bottom-34,40,28)) ++favPage;
                favPage=std::clamp(favPage,0,pages-1);
            } else favPage=0;
            int first=favPage*rows;
            for (int i=first;i<std::min(first+rows,(int)samples.list.size());i++) {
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
                if (button(ui,item.first.c_str(),cx,y,cw,38)) {
                    applyPart(item.second,loadPart);
                    favName.clear();
                    status="Loaded "+item.first;
                }
                y+=42;
            }
            return;
        }
        if (favorites.list.empty()) {
            ui.drawText("No saved presets yet.", x, y + 4, theme.textDim, 2);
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

auto CharacterScreen::saveFavorite() -> void {
        std::string n = favName;
        while (!n.empty() && n.back() == ' ') n.pop_back();
        while (!n.empty() && n.front() == ' ') n.erase(n.begin());
        if (n.empty()) { status = "Type a name first"; nameFocus = true; return; }
        bool replaced = false;
        for (auto& e : favorites.list) if (e.first == n) replaced = true;
        if (!favorites.put(n, edit)) {
            status="Could not save preset";
            return;
        }
        presetPage=1;
        if (!replaced) favPage=(int)favorites.list.size();
        confirmDelete=-1;
        status = (replaced ? "Updated " : "Saved ") + n;
        favName.clear();
        nameFocus = false;
    }

auto CharacterScreen::animCategories() const -> std::vector<std::string> {
        std::vector<std::string> c = { "Game" };
        for (int i = 0; i < gAnims.count(); i++) {
            const std::string& k = gAnims.info(i).category;
            if (std::find(c.begin(), c.end(), k) == c.end()) c.push_back(k);
        }
        std::sort(c.begin() + 1, c.end());
        return c;
    }

auto CharacterScreen::animationsTab(UIRenderer& ui, float px, float pw, float bottom, float dt) -> void {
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

auto CharacterScreen::button(UIRenderer& ui, const char* text, float x, float yy, float w, float h) -> bool {
        const auto& theme = gResourcePacks.getTheme();
        bool hov = hovered(x, yy, w, h);
        ui.drawRect(x, yy, w, h, hov ? theme.buttonBgHover : theme.buttonBg);
        ui.drawBorder(x, yy, w, h, theme.buttonBorder, 1.0f);
        int sc = ui.textWidth(text, 2) <= w - 6 ? 2 : 1;
        ui.drawTextCentered(text, x, yy, w, h, hov ? theme.textHover : theme.text, sc);
        return hov && clicked();
    }

auto CharacterScreen::pickGrid(UIRenderer& ui, const char* const* opts, int n, int& selected, int cols, float rowHeight) -> void {
        const auto& theme = gResourcePacks.getTheme();
        float gap = 4.0f, bw = (cw - gap * (cols - 1)) / cols, h = rowHeight;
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

auto CharacterScreen::slider(UIRenderer& ui, int id, float* v, float lo, float hi) -> void {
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

auto CharacterScreen::stepper(UIRenderer& ui, const char* const* opts, int n, int& selected) -> void {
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

auto CharacterScreen::colourSliders(UIRenderer& ui, int id, glm::u8vec3& c) -> void {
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

auto CharacterScreen::swatches(UIRenderer& ui, const std::vector<glm::u8vec3>& cols, glm::u8vec3& value) -> void {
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
