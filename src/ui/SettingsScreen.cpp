// SettingsScreen.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "SettingsScreen.h"

// The tabs and their rows. Every row says what it does (the line above the
// buttons): keep that to a sentence or two, in the UI font's letters (no %).
// Layout cleanup (Eddie, 2026-12-17: "fix all the settings menus and such to be
// more usable. Lets not delete or hide any features, just cleanup layout").
SettingsScreen::SettingsScreen(GLFWwindow* win) : window(win) {
    // ── Game ──────────────────────────────────────────────
    page("Game");
    heading("Screen");
    addSlider("Toolbar size", &gSettings.toolbarScale, 0.5f, 2.0f, [](float v) { return times(v); },
              "How big the toolbar at the bottom of the screen is.");
    addSlider("Toolbar opacity", &gSettings.toolbarOpacity, 0.1f, 1.0f, [](float v) { return outOf100(v); },
              "How solid the toolbar is: lower lets the world show through it.");
    addChoice("Control hints", &gSettings.controlHints, { "Off", "On" },
              "What the buttons do right now, shown at the bottom right (out of combat).");
    addChoice("Damage numbers", &gSettings.damageNumbers, { "Off", "On" },
              "Damage pops up where a hit lands, yours and on you.");
    addChoice("Combo display", &gSettings.comboDisplay, { "Full", "Counter only", "Off" },
              "The combo so far, the move you're in and what can follow it.");
    heading("Mouse and controller");
    addSlider("Mouse sensitivity", &gSettings.mouseSensitivity, 0.02f, 0.4f,
              [](float v) { return times(v / GameSettings::DEF_SENSITIVITY); },
              "How far the camera turns as the mouse moves.");
    addChoice("Controller rumble", &gSettings.rumble, { "Off", "Light", "Full" },
              "The controller shakes when you hit or are hit.");
    addChoice("Button pictures", &gSettings.padGlyphs, { "Auto", "Xbox", "PlayStation", "Positions" },
              "Which controller's buttons the prompts show. Auto goes by the controller plugged in.");
    heading("Combat");
    addSlider("Camera shake", &gSettings.cameraShake, 0.0f, 2.0f,
              [](float v) { return v < 0.01f ? std::string("off") : times(v); },
              "How much hits shake the camera.");
    addChoice("Hit physics", &gSettings.hitPhysics, { "Off", "Light", "Full" },
              "How much a hit that doesn't knock a body down still shakes it.");
    addChoice("Chase jump", &gSettings.chaseJump, { "Off", "On" },
              "A jump just after you launch an enemy leaps up after it.");
    heading("Fishing");
    addChoice("Fishing", &gSettings.fishingRelaxed, { "Normal", "Relaxed" },
              "Relaxed: bites hook themselves, a wider arc, a faster catch bar, nothing lost when you let go.");
    addChoice("Fishing reel", &gSettings.fishingEighths, { "Arc", "Eighths" },
              "Arc follows the stick with some weight; Eighths snaps to eight places round the pool.");
    heading("Start menu");
    addChoice("Behind it", &gSettings.startScene, { "Plain", "Your world" },
              "Your last character by their bonfire, their world loaded as the game starts. Plain starts quicker.");
    heading("Saving");
    addChoice("Auto save", &gSettings.autosave, { "Off", "On" },
              "Worlds save themselves every few minutes. Dev worlds never do.");

    // ── Display: the preset, distances, speed ─────────────
    page("Display");
    presetRow();
    heading("How far you see");
    addSlider("Chunk distance", &gSettings.chunkDistance, 2.0f, 16.0f, [](float v) { return chunks(v, false); },
              "How far the full world is drawn, every block. The biggest cost on slower machines.");
    addSlider("Render distance", &gSettings.renderDistance, GameSettings::RENDER_MIN, GameSettings::RENDER_ALL,
              [](float v) { return chunks(v, v >= GameSettings::RENDER_ALL - 0.5f); },
              "How far the distant land is drawn, past the full world.");
    heading("Speed");
    addChoice("Render scale", &gSettings.renderScale, { "Full", "Auto", "x0.85", "x0.70", "x0.50" },
              "Draw the world at fewer pixels and stretch it. Auto lowers it to hold 60 frames a second.");
    addChoice("Loading threads", &gSettings.loadThreads, { "Auto", "2", "4", "6", "8" },
              "How many threads build the world as you move. Auto picks from your processor.");
    addChoice("Hidden chunk culling", &gSettings.occlusion, { "Off", "On" },
              "Skip the parts of the world hidden behind others. Try Off if the world flickers when you turn.");
    addChoice("Draw order", &gSettings.drawOrder, { "By section", "By kind" },
              "By kind draws each sort of thing at once, which is faster. By section is the older way.");
    addChoice("Particles", &gSettings.particles, { "Off", "Fewer", "All" },
              "Sparks, dust, splashes and spray.");
    addChoice("Item glow", &gSettings.dropGlow, { "Plain", "Glowing" },
              "Glowing: items waiting to be picked up shine and light the ground. Plain: they only hang and turn.");
    heading("Shadow speed");
    addChoice("Far shadows", &gSettings.shadowFar, { "Every frame", "Every few" },
              "With real-time shadows: redraw the far shadows every frame, or only every few frames.");
    addChoice("Shadow trees", &gSettings.shadowTrees, { "Leaf blocks", "Blobs" },
              "What trees cast shadows from: every leaf block, or rounded blobs (faster).");
    heading("Tree speed");
    addChoice("Card reach", &gSettings.cardReach, { "150", "220", "300", "All" },
              "How far, in blocks, trees are drawn with leaf cards. Past that they're pictures.");
    addChoice("Card density", &gSettings.cardDensity, { "All", "Fewer far" },
              "Fewer far thins the leaf cards toward the edge of their reach.");
    addChoice("Leaf cubes near", &gSettings.nearLeafCubes, { "Drawn", "Skipped" },
              "The leaf blocks inside carded trees: skipped is faster and looks the same.");
    addChoice("Crown blobs", &gSettings.crownDetail, { "Fine", "Coarse" },
              "The rounded shapes inside tree crowns. Coarse uses a quarter of the triangles.");
    addChoice("Far trees", &gSettings.farTrees, { "Leaf voxels", "Blobs" },
              "Trees past the leaf cards: their crowns as blobs, or every leaf block.");

    // ── World: ground, buildings, water, sky ──────────────
    page("World");
    presetRow();
    heading("Ground");
    addChoice("Ground", &gSettings.groundStyle, { "Blocky", "Smooth" },
              "Smooth draws one rounded skin over the ground blocks.");
    addChoice("Ground look", &gSettings.groundPaint, { "Textured", "Painted" },
              "The smooth ground with its block textures, or painted in big soft colours.");
    addChoice("Ground detail", &gSettings.groundDetail, { "Plain", "Patterns" },
              "Patterns on the painted ground (paving, gravel and so on).");
    addChoice("Textures", &gSettings.texFilter, { "Sharp", "Smooth far" },
              "Smooth far stops textures shimmering in the distance.");
    addChoice("Block colours", &gSettings.blockTint, { "Textures", "Shaders" },
              "Grass, leaves and water coloured by their textures, or by the biome they're in.");
    addChoice("Surface depth", &gSettings.relief, { "Flat", "On", "High" },
              "Stone, brick and boards look carved in up close.");
    addChoice("Ambient occlusion", &gSettings.aoStyle, { "Off", "On" },
              "Creases and hollows in the smooth ground are darker.");
    heading("Buildings");
    addChoice("Building textures", &gSettings.detailBlocks, { "Plain", "Detailed" },
              "Detailed blocks drawn with their own fine pictures, or the plain block they're like.");
    addChoice("Roofs", &gSettings.roofStyle, { "Plain", "Smooth" },
              "Smooth draws roofs as one sloped surface with courses and overhanging eaves.");
    addChoice("Glass", &gSettings.glassStyle, { "Plain", "Panes" },
              "Panes draws glass as a thin sheet that tints what's behind it.");
    heading("Water");
    addChoice("Water", &gSettings.waterStyle, { "Plain", "Moving", "Waves" },
              "Moving: rivers flow and still water ripples. Waves: a moving surface with reflections and depth.");
    addChoice("Water plants", &gSettings.waterPlants, { "Still", "Floating" },
              "With Waves: lily pads and their flowers rise and dip with the water under them.");
    addChoice("Caribbean atmosphere", &gSettings.coastalAtmosphere, { "Off", "On" },
              "Island surf, coastal sounds and wildlife. Select Waves for turquoise shallows.");
    addChoice("Water look", &gSettings.waterLook, { "Plain", "Toon", "Toon (blots)" },
              "With Waves: toon water has a web of foam, shores and a crisp glint.");
    addChoice("Waterfalls", &gSettings.waterFalls, { "Plain", "Falling" },
              "With toon water: white streaks run down waterfalls, with spray at their foot.");
    addChoice("Glowing water", &gSettings.glowWater, { "Plain", "Glowing" },
              "The big lake once the last boss has fallen: lit from inside, or only bright blue.");
    addChoice("Under water", &gSettings.underwater, { "Plain", "Drawn" },
              "Below the surface: blue with distance, shafts of light, the foam overhead.");
    addChoice("Water foam", &gSettings.bodyFoam, { "Off", "On" },
              "White foam round anyone standing or swimming in water, where they meet it.");
    heading("Sky");
    addChoice("Sky", &gSettings.skyStyle, { "Gradient", "Painted" },
              "A plain gradient, or painted skies with clouds.");
    addChoice("Glow", &gSettings.glowStyle, { "Off", "Bloom" },
              "Bright things glow softly.");
    addChoice("Sky far view", &gSettings.skyFarView, { "Off", "Tops only", "Full" },
              "In the sky world: the distant islands.");
    addChoice("Sky far shape", &gSettings.skyFarShape, { "Blocky", "Smooth" },
              "In the sky world: the distant islands' shape.");
    addChoice("Sky walls", &gSettings.skyWalls, { "Plain", "Sky" },
              "The walls round floating rooms: plain blocks, or open sky.");

    // ── Nature: grass, plants, trees ──────────────────────
    page("Nature");
    presetRow();
    heading("Grass");
    addChoice("Grass", &gSettings.grassStyle, { "Off", "Short", "Full" },
              "Grass blades near you. Full reaches further and is denser.");
    addChoice("Grass far", &gSettings.grassCards, { "Off", "Cards" },
              "Clumps of grass past the blades.");
    addChoice("Grass distant", &gSettings.grassDistant, { "Off", "Cards" },
              "Low grass over the land past the clumps.");
    addChoice("Grass far off", &gSettings.grassFarLook, { "Ground", "Grass" },
              "The colour of grassy land far away: its ground, or the grass on it.");
    addChoice("Grass colours", &gSettings.grassBiomes, { "One palette", "Biomes" },
              "Every biome's own grass colours, or one palette everywhere.");
    heading("Plants");
    addChoice("Plants", &gSettings.plantStyle, { "Plain", "Windy" },
              "Windy: plants sit a little off their spot and sway in the wind.");
    addChoice("Plants up close", &gSettings.plantPaint, { "Sprites", "Painted" },
              "Grass and flowers near you: their pictures, or drawn like the grass blades.");
    addChoice("Plant pictures", &gSettings.plantFacing, { "Crossed", "Facing" },
              "Plants further off: two crossed pictures, or one turned to face you.");
    addChoice("Plants on slopes", &gSettings.plantSlope, { "Upright light", "Slope light" },
              "Plants on the smooth ground lit like the slope under them, or as if upright.");
    heading("Trees");
    addChoice("Vegetation shader", &gSettings.vegetationShader, { "Classic", "Anime" },
              "Cel shading for trees and grass. Use Leaves > Cards for camera-facing brush shapes.");
    addChoice("Leaves", &gSettings.leafStyle, { "Plain", "Soft", "Cards" },
              "Plain cubes, soft swaying leaves, or cards: a cloud of leaf clusters.");
    addChoice("Trunks", &gSettings.trunkStyle, { "Cubes", "Round" },
              "Trunks and branches as blocks, or round.");
    addChoice("Far forest", &gSettings.farForest, { "Flat", "Crowns", "Pictures" },
              "Forests in the distant land: a flat colour, a crown each, or pictures of the trees.");

    // ── Light: the sun, shadows, lamps ────────────────────
    page("Light");
    presetRow();
    heading("Sun and shadows");
    addChoice("Real-time shadows", &gSettings.shadowStyle, { "Off", "Low", "High" },
              "Shadows cast by the sun as it moves. High is sharper near you. The biggest graphics cost.");
    addChoice("Sun shading", &gSettings.sunShading, { "Plain", "Terrain" },
              "Ground lit by how it slopes toward the sun.");
    addChoice("Terrain shadows", &gSettings.terrainShadows, { "Off", "On" },
              "Hills and mountains shade the land behind them.");
    addChoice("Cloud shadows", &gSettings.cloudShadows, { "Off", "On" },
              "Drifting cloud shade on the ground.");
    heading("Lamps and torches");
    addChoice("Light bake", &gSettings.architecturalLight, { "Classic", "Architectural" },
              "Architectural adds downward post lights, window daylight and stronger wall blocking.");
    addChoice("Light fade", &gSettings.lightCurve, { "Classic", "Gentle" },
              "How torch and lamp light fades with distance.");

    // ── Characters ────────────────────────────────────────
    page("Characters");
    presetRow();
    heading("Outlines");
    addChoice("Character edges", &gSettings.charEdges, { "Off", "Lines", "Lines + echo" },
              "Lines round people and monsters. Echo adds a soft coloured edge.");
    addChoice("Edge line colour", &gSettings.charLineColor, { "Black", "Tinted" },
              "The lines in black, or tinted by what they outline.");
    heading("Look");
    addChoice("Avatar light", &gSettings.avatarLight, { "Classic", "Painted" },
              "Characters lit in bands, or with painted shadows.");
    addChoice("Hair mesh", &gSettings.charHairMesh, { "Voxels", "Shards", "Soft shards" },
              "How hair is drawn.");
    addChoice("Rune glow", &gSettings.runeGlow, { "Plain", "Glowing" },
              "Runes on monsters glow, their eyes light up as they cast, the moon serpent shines at night, and will-o'-wisps light the ground.");
    addChoice("Monster motion", &gSettings.monsterMotion, { "Plain", "Weighty" },
              "Big monsters lean, sway and rock when hit, or play their animations as they are.");

    // ── Sound ─────────────────────────────────────────────
    page("Sound");
    heading("Volume");
    addSlider("Volume", &gSettings.masterVolume, 0.0f, 1.0f, [](float v) { return outOf100(v); },
              "Everything.");
    addSlider("Effects", &gSettings.effectsVolume, 0.0f, 1.0f, [](float v) { return outOf100(v); },
              "Steps, hits, blocks and the rest of the world.");
    addSlider("Menus", &gSettings.menuVolume, 0.0f, 1.0f, [](float v) { return outOf100(v); },
              "Clicks in the menus, finds, and the jingles for a catch.");
    addSlider("Voices", &gSettings.voiceVolume, 0.0f, 1.0f, [](float v) { return outOf100(v); },
              "Talk and shouts.");
    addSlider("Wind", &gSettings.ambienceVolume, 0.0f, 1.0f, [](float v) { return outOf100(v); },
              "The wind.");
    addSlider("Music", &gSettings.musicVolume, 0.0f, 1.0f, [](float v) { return outOf100(v); },
              "The MP3 player and radios.");
    heading("Effects");
    addChoice("Through walls", &gSettings.soundWalls, { "Plain", "Muffled" },
              "Muffled: sounds behind walls are quieter and duller, by what the wall is made of.");
}

void SettingsScreen::presetRow() {
    // the whole set at once (game/Settings.h applyGraphics); any row it sets
    // changed by hand makes it Custom. The distances and render scale stay yours
    addChoice("Graphics preset", &gSettings.graphics, { "CPU (low)", "Recommended", "Real-time light", "Custom" },
              "Sets the graphics rows on these tabs at once. Change any of them and it shows Custom.");
}

auto SettingsScreen::update(UIRenderer& ui, float dt) -> ScreenResult {
    (void)dt;
    const auto& theme = gResourcePacks.getTheme();
    const float sw = (float)ui.getWidth(), sh = (float)ui.getHeight();
    mousePrev = mouseDown;
    gNav.cursor(window, &mx, &my);
    mouseDown = gNav.button(window, GLFW_MOUSE_BUTTON_LEFT);

    ui.begin();
    // Lighter overlay on the Game tab, so the toolbar behind stays
    // visible while you adjust it; the panel itself is solid
    float dim[4] = { 0, 0, 0, shown == 0 ? 90.0f : 150.0f };
    ui.drawRect(0, 0, sw, sh, dim);

    // the panel: wide enough for the tabs, as tall as the window allows
    const float pw = std::min(900.0f, sw - 20.0f);
    const float px = (sw - pw) * 0.5f;
    // tabs in rows that fit the panel
    std::vector<float> tabW;
    for (const char* t : pages) tabW.push_back((float)ui.textWidth(t, 2) + 20.0f);
    int tabRows = 1;
    { float x = 0.0f; for (float w : tabW) { if (x > 0.0f && x + w > pw - 32.0f) { tabRows++; x = 0.0f; } x += w + 8.0f; } }
    float tallest = 0.0f;
    for (int pg = 0; pg < (int)pages.size(); pg++) {
        float h = 0.0f;
        for (const Row& r : rows) if (r.page == pg) h += heightOf(r);
        tallest = std::max(tallest, h);
    }
    const float HELP_H = 52.0f;                              // the line explaining the row under the cursor
    const float head = 44.0f + 38.0f * tabRows + 10.0f;
    const float foot = HELP_H + (float)theme.buttonH + 28.0f;
    const float ph = std::min(head + tallest + foot, sh - 20.0f);
    const float py = std::max(10.0f, (sh - ph) * 0.5f);
    drawPanel(ui, px, py, pw, ph);
    { float solid[4] = { theme.bg[0], theme.bg[1], theme.bg[2], 245.0f }; ui.drawRect(px + 1, py + 1, pw - 2, ph - 2, solid); }
    ui.drawText("Settings", px + 16, py + 14, theme.title, 2);

    // the tabs
    {
        float tx = px + 16, ty = py + 44;
        for (int pg = 0; pg < (int)pages.size(); pg++) {
            const float tw = tabW[(size_t)pg];
            if (tx > px + 16 && tx + tw > px + pw - 16) { tx = px + 16; ty += 38.0f; }
            const bool on = pg == shown, hov = hovered(tx, ty, tw, 30);
            ui.drawRect(tx, ty, tw, 30, on ? theme.buttonBgHover : (hov ? theme.bgHover : theme.inputBg));
            ui.drawBorder(tx, ty, tw, 30, on ? theme.accent : theme.border, on ? 2.0f : 1.0f);
            ui.drawTextCentered(pages[(size_t)pg], tx, ty, tw, 30, on ? theme.textHover : theme.text, 2);
            if (hov && clicked()) { shown = pg; dragging = -1; scroll = 0.0f; }
            tx += tw + 8;
        }
    }

    const float listTop = py + head, listH = ph - head - foot;
    float total = 0.0f;
    for (const Row& r : rows) if (r.page == shown) total += heightOf(r);
    scroll -= (scrollInput + gNav.scroll()) * 40.0f;
    scrollInput = 0.0f;
    scroll = std::clamp(scroll, 0.0f, std::max(0.0f, total - listH));
    gNav.scrollArea(px, listTop, pw, listH);
    if (total > listH) {        // (a bar down the side: there's more below)
        const float bx = px + pw - 9.0f, th = std::max(30.0f, listH * listH / total);
        const float ty = listTop + (listH - th) * (scroll / std::max(1.0f, total - listH));
        ui.drawRect(bx, listTop, 4.0f, listH, theme.inputBg);
        ui.drawRect(bx, ty, 4.0f, th, theme.accent);
    }
    auto inList = [&](float yy, float h) { return yy >= listTop - 1.0f && yy + h <= listTop + listH + 1.0f; };

    const int graphicsWas = gSettings.graphics;
    const Row* help = nullptr;                               // the row under the cursor
    const float left = px + 24, right = px + pw - 28;
    const float vw = 300.0f, vx = right - vw;                // the choices' value boxes
    float y = listTop - scroll;
    for (size_t k = 0; k < rows.size(); k++) {
        Row& r = rows[k];
        if (r.page != shown) continue;
        const float h = heightOf(r);
        if (!inList(y, h)) { y += h; continue; }
        if (r.kind == Row::Kind::Heading) {
            ui.drawText(r.label, px + 16, y + 14, theme.accent, 2);
            const float lx = px + 24 + (float)ui.textWidth(r.label, 2);
            ui.drawRect(lx, y + 21, right - lx, 1.0f, theme.border);
        } else if (r.kind == Row::Kind::Choice) {
            const float vh = 32.0f;
            if (over(px, y, pw, h - 4)) help = &r;
            ui.drawText(r.label, left, y + 8, theme.text, 2);
            gNav.setKind(vx, y, vw, vh, PadNav::Kind::Choice);                 // pad: left / right step it
            const bool hov = hovered(vx, y, vw, vh);
            if (hov) help = &r;
            ui.drawRect(vx, y, vw, vh, hov ? theme.buttonBgHover : theme.inputBg);
            ui.drawBorder(vx, y, vw, vh, hov ? theme.accent : theme.border, 1.0f);
            ui.drawText("<", vx + 8, y + 8, theme.textDim, 2);
            ui.drawText(">", vx + vw - 8 - ui.textWidth(">", 2), y + 8, theme.textDim, 2);
            ui.drawTextCentered(r.names[(size_t)*r.i], vx, y, vw, vh, hov ? theme.textHover : theme.accent, 2);
            if (hov && clicked()) {
                const int n = (int)r.names.size();
                *r.i = (mx < vx + vw * 0.3f) ? (*r.i + n - 1) % n : (*r.i + 1) % n;
                gSettings.save();
            }
        } else {
            if (over(px, y, pw, h - 4)) help = &r;
            ui.drawText(r.label, left, y + 4, theme.text, 2);
            const std::string val = r.format(*r.f);
            ui.drawText(val, right - ui.textWidth(val, 2), y + 4, theme.accent, 2);
            const float tx = left, tw = right - left, ty = y + 30, th = 8;
            const float t = (*r.f - r.lo) / (r.hi - r.lo);
            ui.drawRect(tx, ty, tw, th, theme.inputBg);
            ui.drawRect(tx, ty, tw * t, th, theme.buttonBgHover);
            ui.drawBorder(tx, ty, tw, th, theme.border, 1.0f);
            ui.drawRect(tx + tw * t - 6, ty - 6, 12, th + 12, dragging == (int)k ? theme.textHover : theme.accent);
            gNav.setKind(tx, ty - 10, tw, th + 20, PadNav::Kind::Slider, t);   // pad: left / right move it
            if (clicked() && mx >= tx - 8 && mx <= tx + tw + 8 && my >= ty - 10 && my <= ty + th + 10)
                dragging = (int)k;
            if (dragging == (int)k) {
                help = &r;
                const float f = std::clamp((float)(mx - tx) / tw, 0.0f, 1.0f);
                *r.f = r.lo + f * (r.hi - r.lo);
            }
        }
        y += h;
    }

    // the graphics preset: chosen, it sets its rows; a row changed by hand
    // (or a preset's row stepped away from it) makes it Custom
    if (gSettings.graphics != graphicsWas) {
        if (gSettings.graphics < 3) gSettings.applyGraphics(gSettings.graphics);
        gSettings.save();
    } else if (gSettings.graphics < 3 && !gSettings.matchesGraphics(gSettings.graphics)) {
        gSettings.graphics = 3;
        gSettings.save();
    }
    if (!mouseDown && dragging >= 0) {     // let go: save
        dragging = -1;
        gSettings.clamp();
        gSettings.save();
    }

    // what the row under the cursor does
    const float helpY = py + ph - foot + 8.0f;
    ui.drawRect(px + 16, helpY - 6, pw - 32, 1.0f, theme.border);
    if (help && !help->help.empty()) {
        float ly = helpY;
        for (const std::string& line : wrap(ui, help->help, pw - 48, 2)) {
            if (ly > helpY + 24) break;
            ui.drawText(line, px + 24, ly, theme.textDim, 2);
            ly += 22.0f;
        }
    } else {
        ui.drawText("Point at a setting to see what it does.", px + 24, helpY, theme.textDim, 2);
    }

    const float bw = (float)theme.buttonW, bh = (float)theme.buttonH;
    const float by = py + ph - bh - 14;
    const float resetX = px + 16, backX = px + pw - bw - 16;
    const bool resetHov = hovered(resetX, by, bw + 110, bh);
    const bool backHov  = hovered(backX, by, bw, bh);
    ui.drawRect(resetX, by, bw + 110, bh, resetHov ? theme.buttonBgHover : theme.buttonBg);
    ui.drawBorder(resetX, by, bw + 110, bh, theme.buttonBorder, 1.0f);
    ui.drawTextCentered("Reset to defaults", resetX, by, bw + 110, bh, resetHov ? theme.textHover : theme.text, 2);
    drawButton(ui, "Back", backX, by, backHov);

    ScreenResult result = ScreenResult::Continue;
    if (resetHov && clicked()) {
        gSettings.resetToDefaults();
        gSettings.save();
    }
    if (backHov && clicked()) {
        gSettings.save();
        result = ScreenResult::CloseMenu;
    }
    ui.end();
    return result;
}

auto SettingsScreen::chunks(float v, bool all) -> std::string {
    if (all) return "whole world";
    int n = (int)std::lround(v);
    char b[40];
    std::snprintf(b, sizeof(b), "%d chunks  %d ft", n, (int)std::lround(n * 128 / 3.0));
    return b;
}

auto SettingsScreen::wrap(UIRenderer& ui, const std::string& text, float width, int scale) -> std::vector<std::string> {
    std::vector<std::string> out;
    std::string line, word;
    auto flush = [&] {
        if (word.empty()) return;
        const std::string tryLine = line.empty() ? word : line + " " + word;
        if (!line.empty() && (float)ui.textWidth(tryLine, scale) > width) { out.push_back(line); line = word; }
        else line = tryLine;
        word.clear();
    };
    for (char c : text) { if (c == ' ') flush(); else word += c; }
    flush();
    if (!line.empty()) out.push_back(line);
    return out;
}
