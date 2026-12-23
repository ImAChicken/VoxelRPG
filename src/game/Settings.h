#pragma once
#include <toml++/toml.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <initializer_list>
#include <fstream>
#include <iostream>

// ══════════════════════════════════════════════════════════
// Settings — player preferences (Esc -> Settings)
// ══════════════════════════════════════════════════════════
// Saved to data/settings.toml whenever the Settings screen
// changes something. Adding a setting: a field here, a line
// in load() and save(), and a row in ui/SettingsScreen.h.
struct GameSettings {
    // Defaults — also what "Reset to defaults" restores
    static constexpr float DEF_TOOLBAR_SCALE   = 1.0f;
    static constexpr float DEF_TOOLBAR_OPACITY = 1.0f;
    static constexpr float DEF_SENSITIVITY     = 0.1f;
    // View: real voxel chunks out to chunkDistance; the
    // distant terrain out to renderDistance (in chunks).
    // renderDistance at RENDER_ALL or more = the whole world.
    static constexpr float DEF_CHUNK_DISTANCE  = 6.0f;
    static constexpr float RENDER_MIN = 16.0f, RENDER_ALL = 160.0f;
    static constexpr float DEF_RENDER_DISTANCE = RENDER_ALL;

    float toolbarScale     = DEF_TOOLBAR_SCALE;     // 0.5 .. 2.0
    float toolbarOpacity   = DEF_TOOLBAR_OPACITY;   // 0.1 .. 1.0
    float mouseSensitivity = DEF_SENSITIVITY;       // degrees per pixel
    float chunkDistance    = DEF_CHUNK_DISTANCE;    // 2 .. 16 chunks
    float renderDistance   = DEF_RENDER_DISTANCE;   // 16 .. 160 chunks (160 = all)
    // Settings > Loading threads: the world streamer's workers (world/WorldStreamer.h). 0 Auto
    // (the CPU's threads less 2, at most 6: the main thread and the far view keep theirs), 1-4:
    // 2, 4, 6, 8. Eddie, 2026-12-07: 8 on a 5060 machine meshed each column at twice the time
    int loadThreads = 0;
    int loadThreadCount() const { static const int N[5] = { 0, 2, 4, 6, 8 }; return N[std::clamp(loadThreads, 0, 4)]; }   // (0: auto)
    static constexpr float DEF_EYE_HEIGHT = 16.0f;  // voxels (5'4"); the body is 17 tall
    float eyeHeight        = DEF_EYE_HEIGHT;        // 13 .. 17.5 voxels

    int  chunkDistanceInt() const { return (int)std::lround(chunkDistance); }
    bool renderAll()        const { return renderDistance >= RENDER_ALL - 0.5f; }

    // Characters
    int charEdges     = 1;   // 0 off, 1 lines, 2 lines + colour echo
    int charLineColor = 0;   // 0 black, 1 tinted by the surface
    int avatarLight = 1;    // 0 classic light bands, 1 painted shadows
    int charHairMesh  = 1;   // 0 voxels, 1 shards, 2 soft shards
    int startScene    = 1;   // behind the start menu: 0 plain, 1 your last character's world, them sitting at their bonfire
    int runeGlow      = 1;   // monsters' runes (the rune wolves): 0 plain paint, 1 glowing, their eyes lit as they cast

    // World look: every shader effect can go back to the plain
    // look, for speed and for building (Eddie, 2026-11-18)
    int plantStyle    = 1;   // 0 plain crossed pictures, 1 natural: each plant a little off its
                             // spot, rounded light, swaying in the wind (shaders/chunk.vert)
    int waterStyle    = 2;   // 0 plain, 1 moving: rivers run downstream, still water ripples; 2 waves: a moving surface, reflections, depth
    int aoStyle       = 1;   // ambient occlusion on the smooth ground: 0 off, 1 on (creases and hollows darker)
    int texFilter     = 1;   // 0 sharp (nearest everywhere: shimmers far off), 1 smooth far (mipmaps, AtlasTexture tile array)
    int groundStyle   = 1;   // 0 blocky (cubes), 1 smooth: one skin over the ground blocks (render/SmoothMesher.h)
    int glassStyle    = 1;   // 0 plain cubes, 1 panes: one see-through sheet, tinting what's behind
    int waterFalls    = 1;   // a waterfall's face (with Water look: Toon): 0 plain, 1 falling (white streaks running down it, spray at its foot)
    int waterPlants   = 1;   // with Water: Waves, the water plants (blocks.toml floats: lily pads): 0 still, 1 floating on the waves (shaders/chunk.vert)
    int glowWater     = 1;   // a lake turned to light (shaders/glowlake.glsl): 0 plain bright blue, lit as any water, 1 glowing
    int underwater    = 1;   // the view under the water: 0 plain, 1 drawn (the web overhead, blue with distance, light shafts: render/Underwater.h)
    int bodyFoam      = 1;   // where bodies meet the water: 0 nothing, 1 white foam round their waterline (render/WaterMask.h)
    int vegetationShader = 0; // 0 classic, 1 anime foliage
    int coastalAtmosphere = 1;
    int waterLook     = 1;   // the water's top with Waves: 0 plain, 1 toon (the web of foam, the shore by its distance, swash, the painted sky in it, a crisp glint), 2 toon with the older blots
    int plantSlope    = 1;   // plants on the smooth ground lit by the slope under them (1) or straight up (0)
    int plantFacing   = 1;   // the plants drawn as pictures (past the painted ones): 0 two crossed, 1 one turned to face you (shaders/chunk.vert)
    int shadowStyle   = 0;   // shadows from the sun: 0 off (the hills' and clouds' only), 1 low (one map), 2 high (a sharp near map and a wide one: render/Shadows.h)
    // The graphics as a whole (Eddie, 2026-12-02: "baked lighting first ... the ray traced real time shadows isn't
    // exactly high settings, it's another experience"): 0 CPU (low: for weak graphics), 1 Recommended (the baked
    // light with every other effect: the default), 2 Real-time light (the sun's real-time shadows and the rest at full),
    // 3 Custom (any row changed by hand). A preset sets the rows below (applyGraphics); the distances and the
    // render scale stay the player's
    int graphics      = 1;
    // speed (2026-12-02, Eddie's laptop: 5 fps in a dense forest); each has the old way as 0
    int shadowFar     = 1;   // the far shadow map: 0 redrawn every frame, 1 every few frames (or when the camera or sun has moved)
    int shadowTrees   = 1;   // trees in the shadow maps: 0 every leaf block, 1 the crowns' blobs for the leaf cubes under cards (no plants or cards in the far map)
    int nearLeafCubes = 1;   // leaf cubes under cards, within the cards' reach: 0 drawn (the shader throws them away), 1 skipped
    int cardDensity   = 1;   // leaf cards: 0 all of them, 1 thinning to a third toward the cards' reach
    int cardReach     = 3;   // how near the leaf cards are drawn: 0 150 voxels, 1 220, 2 300, 3 all the voxel chunks (thinning with distance; past them the far trees' pictures)
    int drawOrder     = 1;   // the world pass: 0 section by section (each switching programs four or five times), 1 by kind (each program once)
    int crownDetail   = 1;   // the crowns' blobs: 0 fine (on every voxel), 1 coarse (every other voxel: a quarter of the triangles)
    int farTrees      = 1;   // trees past the cards' reach: 1 the crowns' blobs (solid, cheaper; a thin crown has none), 0 their leaf
                             // blocks (Eddie, 2026-12-04: drawn as voxels only with this set, "but generally not")
    int monsterMotion = 1;   // monsters with a body.motion (npcs.toml): 0 their clips alone, 1 weight over them (character/MonsterMotion.h)
    int trunkStyle    = 1;   // tree trunks and branches: 0 cubes, 1 round (tubes traced through the logs: render/TubeMesher.h;
                             // Eddie, 2026-12-04: "tube structures to render the tree trunks in a less blocky way")
    int farForest     = 2;   // the far view's forests (render/FarTerrain.h): 0 flat (the canopy's colour), 1 trees (a crown each), 2 pictures (render/TreeImpostors.h; crowns where none are baked)
    int grassFarLook  = 1;   // the grass seen far off: 0 its ground's paint, 1 the grass's colour (blades and all; the near ground
                             // takes it on as the grass cards thin out, so the far land matches: shaders/paint.glsl paintGrassFar)
    int groundDetail  = 1;   // the painted ground's patterns (blocks.toml `ground`, data/textures/ground.png): 0 plain colour, 1 patterns
    int grassBiomes   = 1;   // the grass's colours: 0 one palette everywhere (data/registry/biomes.toml [default]), 1 each biome's own (render/BiomeColors.h)
    int dropGlow      = 1;   // items waiting to be picked up (data/registry/drops.toml): 0 plain (they still hang and turn), 1 glowing, with sparks and light round them
    int grassDistant  = 1;   // the distant grass: low cards over the land past the grass cards (shaders/grassfar.vert): 0 off, 1 on
    int grassCards    = 1;   // grass cards past the blades (Kenney's clumps): 0 off, 1 on (render/GrassField.h gGrassFar, shaders/grasscard.*)
    int plantPaint    = 1;   // placed grass and flowers near the camera: 0 their sprites, 1 drawn by the grass shader (blades, flower dots: render/GrassField.h)
    int detailBlocks  = 1;   // Settings > Building textures: 0 the detailed blocks drawn with their 'like' tiles, 1 their own hi-res pictures (game/DetailedBlocks.h)
    int relief        = 1;   // Settings > Surface depth: 0 flat faces, 1 on (stone, brick and boards walked into: chunk.frag), 2 high (more steps, their own shadows)
    int blockTint     = 1;   // grass, leaf and water blocks: 0 their tiles' own colours, 1 coloured by the shaders (the biomes' grass, the leaves' own, the water's): chunk.frag, tiles marked in main.cpp
    int groundPaint   = 1;   // the smooth ground's look: 0 its block textures, 1 painted (shaders/paint.glsl: big soft masses, the palette)
    int grassStyle    = 1;   // grass blades over grass blocks near the camera: 0 off, 1 short (32 voxels round), 2 full (48 round, denser): render/GrassField.h
    int leafStyle     = 2;   // leaves: 0 plain cubes, 1 soft (bigger leaf pictures, rounded light, swaying), 2 cards (a green cloud of leaf clusters: render/LeafCards.h)
    int glowStyle     = 1;   // after the scene: 0 off, 1 bloom on bright things and soft highlights (render/PostFx.h)
    int skyStyle      = 1;   // the sky: 0 a gradient, 1 painted (Kenney's skyboxes, art/skyboxes; render/SkyBox.h)
    int skyFarView    = 2;   // the sky world's distant islands (render/SkyFarView.h): 0 off, 1 tops only, 2 full
    int skyFarShape   = 1;   // … their shape: 0 blocky (coarse cubes), 1 smooth (surface nets)
    int skyWalls      = 1;   // the sky walls round a pocket's sky rooms (blocks.toml sky_wall): 0 their plain tile, 1 the sky behind them
    int roofStyle     = 1;   // 0 plain voxels, 1 smooth: one sloped surface with courses and overhanging eaves

    // Saving: ordinary worlds save themselves every few minutes
    // (dev worlds never do: see world/WorldSaveManager.h)
    int autosave = 1;        // 0 off, 1 on
    int controlHints = 1;    // 0 off, 1 on: what the buttons do now, bottom right (out of combat)
    float cameraShake = 1.0f; // 0 off .. 2 double: hits shake the camera (render/CameraShake.h)
    int damageNumbers = 1;   // 0 off, 1 on: damage pops up where a hit lands (yours and on you)
    int padGlyphs = 0;       // the controller's button pictures: 0 auto (by the controller), 1 Xbox, 2 PlayStation, 3 positions (ui/PadGlyphs.h)
    int chaseJump = 1;       // 0 off, 1 on: a jump just after a launch leaps after the body (game/CombatMoves.h)
    int comboDisplay = 0;    // 0 full, 1 counter only, 2 off: the combo so far, the move, what's next (ui/ComboView.h)
    int hitPhysics    = 1;   // 0 off, 1 light, 2 full: how much a hit that doesn't knock the body down shakes its ragdoll (physics/Ragdoll.h)
    int fishingRelaxed = 0;  // 0 normal, 1 relaxed: bites hook themselves, a wider arc, a faster catch bar, no drain when you let go (game/Fishing.h)
    int fishingEighths = 0;  // 0 the arc follows the stick with weight, 1 it snaps to eighths of the pool
    int rumble    = 2;       // 0 off, 1 light, 2 full: the controller shakes on hits (input/Rumble.h)
    int architecturalLight = 1;
    int lightCurve = 1;      // 0 classic, 1 gentle: how torch light fades with distance (the shaders' blockCurve)
    int particles = 2;       // 0 off, 1 fewer, 2 all: sparks, dust and splats (render/Particles.h)
    int sunShading = 1;      // 0 plain, 1 terrain: ground lit by the land's slope toward the sun (render/TerrainLight.h)
    int terrainShadows = 1;  // 0 off, 1 on: hills and mountains shade what's behind them from the sun
    int cloudShadows = 0;    // 0 off, 1 on: drifting cloud shade on the ground
    int renderScale = 0;     // 0 full, 1 auto (to hold 60 fps), 2 85%, 3 70%, 4 50% of the window's pixels each way (OpenGLRenderer::beginScene)
    int occlusion = 1;       // 0 off, 1 on: chunk sections hidden behind others last frame aren't drawn (OpenGLRenderer)

    // Sound (audio/AudioEngine.h). Every in-world effect can go back
    // to plain too: soundWalls 0 = only distance and direction
    float masterVolume   = 0.8f;   // 0 .. 1
    float effectsVolume  = 1.0f;   // steps, hits, blocks
    float menuVolume     = 0.8f;   // the menus' clicks, finds, jingles
    float voiceVolume    = 1.0f;   // talk and barks
    float ambienceVolume = 0.7f;   // the wind
    float musicVolume    = 0.8f;   // the MP3 player and radios (game/MusicPlayer.h)
    float playerVolume   = 0.6f;   // the MP3 player's own volume (its Volume screen)
    int   soundWalls     = 1;      // 0 plain, 1 muffled through walls by material

    std::filesystem::path path = "data/settings.toml";

    void resetToDefaults() {
        toolbarScale     = DEF_TOOLBAR_SCALE;
        toolbarOpacity   = DEF_TOOLBAR_OPACITY;
        mouseSensitivity = DEF_SENSITIVITY;
        chunkDistance    = DEF_CHUNK_DISTANCE;
        renderDistance   = DEF_RENDER_DISTANCE;
        eyeHeight        = DEF_EYE_HEIGHT;
        charEdges = 1; charLineColor = 0; charHairMesh = 1; avatarLight = 1; runeGlow = 1;
        plantStyle = 1; waterStyle = 2; roofStyle = 1; glassStyle = 1; groundStyle = 1; texFilter = 1; aoStyle = 1; skyStyle = 1; glowStyle = 1; leafStyle = 2; grassStyle = 1; grassCards = 1; grassDistant = 1; groundPaint = 1; blockTint = 1; relief = 1; detailBlocks = 1; plantPaint = 1; shadowStyle = 0; graphics = 1; shadowFar = 1; shadowTrees = 1; nearLeafCubes = 1; cardDensity = 1; cardReach = 3; farTrees = 1; trunkStyle = 1; crownDetail = 1; drawOrder = 1; plantSlope = 1; vegetationShader = 0; plantFacing = 1; coastalAtmosphere = 1; waterLook = 1; waterFalls = 1; waterPlants = 1; skyFarView = 2; skyFarShape = 1; skyWalls = 1;
        autosave = 1;
        controlHints = 1;
        fishingRelaxed = 0; fishingEighths = 0; comboDisplay = 0; padGlyphs = 0; chaseJump = 1;
        rumble = 2; particles = 2; architecturalLight = 1; lightCurve = 1; occlusion = 1; renderScale = 0; sunShading = 1; terrainShadows = 1; cloudShadows = 0; cameraShake = 1.0f; damageNumbers = 1; hitPhysics = 1;
        masterVolume = 0.8f; effectsVolume = 1.0f; menuVolume = 0.8f; voiceVolume = 1.0f; ambienceVolume = 0.7f; musicVolume = 0.8f; playerVolume = 0.6f; soundWalls = 1;
    }

    void clamp() {
        toolbarScale     = std::clamp(toolbarScale,     0.5f,  2.0f);
        toolbarOpacity   = std::clamp(toolbarOpacity,   0.1f,  1.0f);
        mouseSensitivity = std::clamp(mouseSensitivity, 0.02f, 0.4f);
        chunkDistance    = std::clamp(chunkDistance, 2.0f, 16.0f);
        renderDistance   = std::clamp(renderDistance, RENDER_MIN, RENDER_ALL);
        loadThreads      = std::clamp(loadThreads, 0, 4);
        eyeHeight        = std::clamp(eyeHeight, 13.0f, 17.5f);
        charEdges     = std::clamp(charEdges, 0, 2);
        charLineColor = std::clamp(charLineColor, 0, 1);
        avatarLight = std::clamp(avatarLight,0,1);
        charHairMesh  = std::clamp(charHairMesh, 0, 2);
        startScene    = std::clamp(startScene, 0, 1);
        runeGlow      = std::clamp(runeGlow, 0, 1);
        plantStyle    = std::clamp(plantStyle, 0, 1);
        waterStyle    = std::clamp(waterStyle, 0, 2);
        roofStyle     = std::clamp(roofStyle, 0, 1);
        glassStyle    = std::clamp(glassStyle, 0, 1);
        groundStyle   = std::clamp(groundStyle, 0, 1);
        texFilter     = std::clamp(texFilter, 0, 1);
        aoStyle       = std::clamp(aoStyle, 0, 1);
        skyFarView    = std::clamp(skyFarView, 0, 2);
        skyStyle      = std::clamp(skyStyle, 0, 1);
        glowStyle     = std::clamp(glowStyle, 0, 1);
        leafStyle     = std::clamp(leafStyle, 0, 2);
        grassStyle    = std::clamp(grassStyle, 0, 2);
        groundPaint   = std::clamp(groundPaint, 0, 1);
        blockTint     = std::clamp(blockTint, 0, 1);
        relief        = std::clamp(relief, 0, 2);
        detailBlocks  = std::clamp(detailBlocks, 0, 1);
        plantPaint    = std::clamp(plantPaint, 0, 1);
        grassCards    = std::clamp(grassCards, 0, 1);
        dropGlow      = std::clamp(dropGlow, 0, 1);
        grassDistant  = std::clamp(grassDistant, 0, 1);
        shadowStyle   = std::clamp(shadowStyle, 0, 2);
        graphics      = std::clamp(graphics, 0, 3);
        shadowFar     = std::clamp(shadowFar, 0, 1);
        shadowTrees   = std::clamp(shadowTrees, 0, 1);
        nearLeafCubes = std::clamp(nearLeafCubes, 0, 1);
        cardDensity   = std::clamp(cardDensity, 0, 1);
        cardReach     = std::clamp(cardReach, 0, 3);
        farTrees      = std::clamp(farTrees, 0, 1);
        farForest     = std::clamp(farForest, 0, 2);
        trunkStyle    = std::clamp(trunkStyle, 0, 1);
        monsterMotion = std::clamp(monsterMotion, 0, 1);
        grassFarLook  = std::clamp(grassFarLook, 0, 1);
        grassBiomes   = std::clamp(grassBiomes, 0, 1);
        groundDetail  = std::clamp(groundDetail, 0, 1);
        crownDetail   = std::clamp(crownDetail, 0, 1);
        drawOrder     = std::clamp(drawOrder, 0, 1);
        plantSlope    = std::clamp(plantSlope, 0, 1);
        plantFacing   = std::clamp(plantFacing, 0, 1);
        vegetationShader = std::clamp(vegetationShader, 0, 1);
        coastalAtmosphere = std::clamp(coastalAtmosphere,0,1);
        waterLook     = std::clamp(waterLook, 0, 2);
        waterFalls    = std::clamp(waterFalls, 0, 1);
        bodyFoam      = std::clamp(bodyFoam, 0, 1);
        underwater    = std::clamp(underwater, 0, 1);
        waterPlants   = std::clamp(waterPlants, 0, 1);
        glowWater     = std::clamp(glowWater, 0, 1);
        skyFarShape   = std::clamp(skyFarShape, 0, 1);
        skyWalls      = std::clamp(skyWalls, 0, 1);
        autosave      = std::clamp(autosave, 0, 1);
        controlHints  = std::clamp(controlHints, 0, 1);
        rumble        = std::clamp(rumble, 0, 2);
        fishingRelaxed = std::clamp(fishingRelaxed, 0, 1);
        comboDisplay = std::clamp(comboDisplay, 0, 2);
        padGlyphs = std::clamp(padGlyphs, 0, 3);
        chaseJump = std::clamp(chaseJump, 0, 1);
        fishingEighths = std::clamp(fishingEighths, 0, 1);
        cameraShake   = std::clamp(cameraShake, 0.0f, 2.0f);
        damageNumbers = std::clamp(damageNumbers, 0, 1);
        hitPhysics    = std::clamp(hitPhysics, 0, 2);
        particles     = std::clamp(particles, 0, 2);
        architecturalLight = std::clamp(architecturalLight,0,1);
        lightCurve    = std::clamp(lightCurve, 0, 1);
        occlusion     = std::clamp(occlusion, 0, 1);
        renderScale   = std::clamp(renderScale, 0, 4);
        sunShading    = std::clamp(sunShading, 0, 1);
        terrainShadows = std::clamp(terrainShadows, 0, 1);
        cloudShadows  = std::clamp(cloudShadows, 0, 1);
        for (float* v : { &masterVolume, &effectsVolume, &menuVolume, &voiceVolume, &ambienceVolume, &musicVolume, &playerVolume }) *v = std::clamp(*v, 0.0f, 1.0f);
        soundWalls    = std::clamp(soundWalls, 0, 1);
    }

    // ── Graphics presets (Settings > Graphics: Graphics) ──
    // Each row a preset sets, with its value in CPU / Recommended / Real-time light
    template <class F> void forGraphics(F&& f) {
        f(shadowStyle,   0, 0, 2);  f(shadowFar,     1, 1, 0);  f(shadowTrees, 1, 1, 0);
        f(nearLeafCubes, 1, 1, 1);  f(cardDensity,   1, 1, 0);  f(cardReach,   0, 3, 3);
        f(crownDetail,   1, 1, 0);  f(farTrees,      1, 1, 1);  f(farForest,   0, 2, 2);
        f(leafStyle,     1, 2, 2);  f(waterStyle,    1, 2, 2);  f(coastalAtmosphere,0,1,1); f(waterLook,   0, 1, 1);  f(waterFalls,  0, 1, 1);  f(waterPlants, 0, 1, 1);  f(underwater,  0, 1, 1);
        f(glowStyle,     0, 1, 1);  f(aoStyle,       0, 1, 1);  f(cloudShadows, 0, 0, 1);
        f(skyFarView,    1, 2, 2);  f(particles,     1, 2, 2);  f(grassStyle,  0, 1, 1);   // (Short in both: Eddie, "the short grass setting looks better, should be the default")
        f(grassCards,    0, 1, 1);
        f(grassDistant,  0, 1, 1);
        f(relief,        0, 1, 2);   // Surface depth: flat / on / high
    }
    void applyGraphics(int p) {
        if (p < 0 || p > 2) return;
        graphics = p;
        forGraphics([&](int& v, int a, int b, int c) { v = p == 0 ? a : p == 1 ? b : c; });
    }
    bool matchesGraphics(int p) {
        if (p < 0 || p > 2) return false;
        bool same = true;
        forGraphics([&](int& v, int a, int b, int c) { if (v != (p == 0 ? a : p == 1 ? b : c)) same = false; });
        return same;
    }

    bool load() {
        if (!std::filesystem::exists(path)) return false;
        try {
            auto t = toml::parse_file(path.string());
            toolbarScale     = (float)t["hud"]["toolbar_scale"].value_or((double)toolbarScale);
            toolbarOpacity   = (float)t["hud"]["toolbar_opacity"].value_or((double)toolbarOpacity);
            mouseSensitivity = (float)t["controls"]["mouse_sensitivity"].value_or((double)mouseSensitivity);
            chunkDistance  = (float)t["view"]["chunk_distance"].value_or((double)chunkDistance);
            renderDistance = (float)t["view"]["render_distance"].value_or((double)renderDistance);
            {   // (the file has the count: 0 auto)
                const int64_t n = t["view"]["load_threads"].value_or((int64_t)loadThreadCount());
                loadThreads = n <= 0 ? 0 : n <= 2 ? 1 : n <= 4 ? 2 : n <= 6 ? 3 : 4;
            }
            eyeHeight      = (float)t["view"]["eye_height"].value_or((double)eyeHeight);
            charEdges     = (int)t["characters"]["edges"].value_or((int64_t)charEdges);
            charLineColor = (int)t["characters"]["line_color"].value_or((int64_t)charLineColor);
            avatarLight = (int)t["characters"]["avatar_light"].value_or((int64_t)avatarLight);
            charHairMesh  = (int)t["characters"]["hair_mesh"].value_or((int64_t)charHairMesh);
            startScene    = (int)t["characters"]["start_scene"].value_or((int64_t)startScene);
            runeGlow      = (int)t["characters"]["rune_glow"].value_or((int64_t)runeGlow);
            plantStyle    = (int)t["world"]["plants"].value_or((int64_t)plantStyle);
            waterStyle    = (int)t["world"]["water"].value_or((int64_t)waterStyle);
            roofStyle     = (int)t["world"]["roofs"].value_or((int64_t)roofStyle);
            glassStyle    = (int)t["world"]["glass"].value_or((int64_t)glassStyle);
            groundStyle   = (int)t["world"]["ground"].value_or((int64_t)groundStyle);
            texFilter     = (int)t["world"]["textures"].value_or((int64_t)texFilter);
            aoStyle       = (int)t["world"]["occlusion"].value_or((int64_t)aoStyle);
            skyStyle      = (int)t["world"]["sky"].value_or((int64_t)skyStyle);
            glowStyle     = (int)t["world"]["glow"].value_or((int64_t)glowStyle);
            leafStyle     = (int)t["world"]["leaves"].value_or((int64_t)leafStyle);
            grassStyle    = (int)t["world"]["grass"].value_or((int64_t)grassStyle);
            groundPaint   = (int)t["world"]["ground_look"].value_or((int64_t)groundPaint);
            blockTint     = (int)t["world"]["block_colours"].value_or((int64_t)blockTint);
            relief        = (int)t["world"]["surface_depth"].value_or((int64_t)relief);
            detailBlocks  = (int)t["world"]["building_textures"].value_or((int64_t)detailBlocks);
            plantPaint    = (int)t["world"]["plants_close"].value_or((int64_t)plantPaint);
            grassCards    = (int)t["world"]["grass_far"].value_or((int64_t)grassCards);
            dropGlow      = (int)t["world"]["drop_glow"].value_or((int64_t)dropGlow);
            grassDistant  = (int)t["world"]["grass_distant"].value_or((int64_t)grassDistant);
            shadowStyle   = (int)t["world"]["shadows"].value_or((int64_t)shadowStyle);
            graphics      = (int)t["world"]["graphics"].value_or((int64_t)3);   // (a file from before presets: its rows as they are)
            shadowFar     = (int)t["world"]["shadow_far"].value_or((int64_t)shadowFar);
            shadowTrees   = (int)t["world"]["shadow_trees"].value_or((int64_t)shadowTrees);
            nearLeafCubes = (int)t["world"]["near_leaf_cubes"].value_or((int64_t)nearLeafCubes);
            cardDensity   = (int)t["world"]["card_density"].value_or((int64_t)cardDensity);
            cardReach     = (int)t["world"]["card_reach"].value_or((int64_t)cardReach);
            farTrees      = (int)t["world"]["far_tree_look"].value_or((int64_t)farTrees);   // (renamed from far_trees, 2026-12-04: the blobs the default for everyone)
            farForest     = (int)t["world"]["far_forest"].value_or((int64_t)farForest);
            trunkStyle    = (int)t["world"]["trunks"].value_or((int64_t)trunkStyle);
            monsterMotion = (int)t["world"]["monster_motion"].value_or((int64_t)monsterMotion);
            grassFarLook  = (int)t["world"]["grass_far_look"].value_or((int64_t)grassFarLook);
            grassBiomes   = (int)t["world"]["grass_biomes"].value_or((int64_t)grassBiomes);
            groundDetail  = (int)t["world"]["ground_detail"].value_or((int64_t)groundDetail);
            crownDetail   = (int)t["world"]["crown_detail"].value_or((int64_t)crownDetail);
            drawOrder     = (int)t["world"]["draw_order"].value_or((int64_t)drawOrder);
            plantSlope    = (int)t["world"]["plant_slope"].value_or((int64_t)plantSlope);
            plantFacing   = (int)t["world"]["plant_facing"].value_or((int64_t)plantFacing);
            vegetationShader = t["world"]["vegetation_shader"].value_or(0);
            coastalAtmosphere = (int)t["world"]["coastal_atmosphere"].value_or((int64_t)coastalAtmosphere);
            waterLook     = (int)t["world"]["water_look"].value_or((int64_t)waterLook);
            waterFalls    = (int)t["world"]["water_falls"].value_or((int64_t)waterFalls);
            bodyFoam      = (int)t["world"]["body_foam"].value_or((int64_t)bodyFoam);
            waterPlants   = (int)t["world"]["water_plants"].value_or((int64_t)waterPlants);
            glowWater     = (int)t["world"]["glow_water"].value_or((int64_t)glowWater);
            underwater    = (int)t["world"]["underwater"].value_or((int64_t)underwater);
            skyFarView    = (int)t["world"]["sky_far"].value_or((int64_t)skyFarView);
            skyFarShape   = (int)t["world"]["sky_far_shape"].value_or((int64_t)skyFarShape);
            skyWalls      = (int)t["world"]["sky_walls"].value_or((int64_t)skyWalls);
            autosave      = (int)t["game"]["autosave"].value_or((int64_t)autosave);
            controlHints  = (int)t["game"]["control_hints"].value_or((int64_t)controlHints);
            rumble        = (int)t["game"]["rumble"].value_or((int64_t)rumble);
            fishingRelaxed = (int)t["game"]["fishing_relaxed"].value_or((int64_t)fishingRelaxed);
            fishingEighths = (int)t["game"]["fishing_eighths"].value_or((int64_t)fishingEighths);
            cameraShake   = (float)t["game"]["camera_shake"].value_or((double)cameraShake);
            damageNumbers = (int)t["game"]["damage_numbers"].value_or((int64_t)damageNumbers);
            comboDisplay  = (int)t["game"]["combo_display"].value_or((int64_t)comboDisplay);
            chaseJump     = (int)t["game"]["chase_jump"].value_or((int64_t)chaseJump);
            padGlyphs     = (int)t["controls"]["pad_glyphs"].value_or((int64_t)padGlyphs);
            hitPhysics    = (int)t["game"]["hit_physics"].value_or((int64_t)hitPhysics);
            particles     = (int)t["game"]["particles"].value_or((int64_t)particles);
            architecturalLight = (int)t["game"]["architectural_light"].value_or((int64_t)architecturalLight);
            lightCurve    = (int)t["game"]["light_fade"].value_or((int64_t)lightCurve);
            occlusion     = (int)t["view"]["occlusion"].value_or((int64_t)occlusion);
            renderScale   = (int)t["view"]["render_scale"].value_or((int64_t)renderScale);
            sunShading    = (int)t["world"]["sun_shading"].value_or((int64_t)sunShading);
            terrainShadows = (int)t["world"]["terrain_shadows"].value_or((int64_t)terrainShadows);
            cloudShadows  = (int)t["world"]["cloud_shadows"].value_or((int64_t)cloudShadows);
            masterVolume   = (float)t["sound"]["master"].value_or((double)masterVolume);
            menuVolume     = (float)t["sound"]["menus"].value_or((double)menuVolume);
            effectsVolume  = (float)t["sound"]["effects"].value_or((double)effectsVolume);
            voiceVolume    = (float)t["sound"]["voices"].value_or((double)voiceVolume);
            ambienceVolume = (float)t["sound"]["ambience"].value_or((double)ambienceVolume);
            musicVolume    = (float)t["sound"]["music"].value_or((double)musicVolume);
            playerVolume   = (float)t["sound"]["mp3_player"].value_or((double)playerVolume);
            soundWalls     = (int)t["sound"]["walls"].value_or((int64_t)soundWalls);
            clamp();
            if (graphics < 3 && !matchesGraphics(graphics)) graphics = 3;   // (rows changed in the file by hand: Custom)
            return true;
        } catch (const std::exception& e) {
            std::cerr << "settings.toml error: " << e.what() << "\n";
            return false;
        }
    }

    bool save() const {
        std::ofstream f(path);
        if (!f) return false;
        f << "# VoxelRPG settings — change in game: Esc -> Settings\n\n"
          << "[hud]\n"
          << "toolbar_scale   = " << toolbarScale   << "   # 0.5 - 2.0\n"
          << "toolbar_opacity = " << toolbarOpacity << "   # 0.1 - 1.0\n\n"
          << "[controls]\n"
          << "mouse_sensitivity = " << mouseSensitivity << "   # 0.02 - 0.4\n"
          << "pad_glyphs = " << padGlyphs << "   # button pictures: 0 auto (by the controller), 1 Xbox, 2 PlayStation, 3 positions\n\n"
          << "[view]\n"
          << "chunk_distance  = " << chunkDistanceInt() << "   # chunks drawn as voxels, 2 - 16\n"
          << "render_distance = " << (int)std::lround(renderDistance) << "   # distant terrain, chunks, 16 - 160 (160 = whole world)\n"
          << "load_threads = " << loadThreadCount() << "   # threads loading the world: 0 auto (the CPU's less 2, at most 6), 2, 4, 6 or 8\n"
          << "eye_height      = " << eyeHeight << "   # first-person eye height, voxels (4 in each), 13 - 17.5\n"
          << "occlusion       = " << occlusion << "   # 0 off, 1 on: sections hidden behind others aren't drawn\n"
          << "render_scale    = " << renderScale << "   # 0 full, 1 auto, 2 85%, 3 70%, 4 50%: the 3D view drawn smaller and stretched\n\n"
          << "[characters]\n"
          << "edges      = " << charEdges     << "   # 0 off, 1 lines, 2 lines + colour echo\n"
          << "line_color = " << charLineColor << "   # 0 black, 1 tinted\n"
          << "avatar_light = " << avatarLight << "   # 0 classic, 1 painted shadows\n"
          << "hair_mesh  = " << charHairMesh  << "   # 0 voxels, 1 shards, 2 soft shards\n"
          << "start_scene = " << startScene << "   # behind the start menu: 0 plain, 1 your last character's world\n"
          << "rune_glow  = " << runeGlow      << "   # monsters' runes: 0 plain, 1 glowing (eyes lit as they cast)\n\n"
          << "[world]\n"
          << "plants = " << plantStyle << "   # 0 plain pictures, 1 natural: off-grid, rounded light, wind\n"
          << "water  = " << waterStyle << "   # 0 plain, 1 moving: rivers run downstream, 2 waves: a moving surface, reflections, depth\n"
          << "glass  = " << glassStyle << "   # 0 plain cubes, 1 panes: see-through sheets that tint what's behind\n"
          << "ground = " << groundStyle << "   # 0 blocky, 1 smooth: one skin over the ground (drawing only: still voxels)\n"
          << "textures = " << texFilter << "   # 0 sharp (shimmers far off), 1 smooth far (mipmaps)\n"
          << "occlusion = " << aoStyle << "   # ambient occlusion on the smooth ground: 0 off, 1 on\n"
          << "sky    = " << skyStyle << "   # 0 a gradient, 1 painted (Kenney's skyboxes)\n"
          << "glow   = " << glowStyle << "   # 0 off, 1 bloom on bright things and soft highlights\n"
          << "ground_look = " << groundPaint << "   # the smooth ground: 0 block textures, 1 painted\n"
          << "block_colours = " << blockTint << "   # grass, leaf and water blocks: 0 their tiles' own colours, 1 from the shaders\n"
          << "building_textures = " << detailBlocks << "   # the detailed blocks (the hammer's hand-painted materials): 0 plain tiles, 1 their pictures\n"
          << "surface_depth = " << relief << "   # stone, brick and boards: 0 flat, 1 depth, 2 high (with their own shadows)\n"
          << "plants_close = " << plantPaint << "   # placed grass and flowers near the camera: 0 sprites, 1 painted by the grass shader\n"
          << "grass = " << grassStyle << "   # grass blades near the camera: 0 off, 1 short, 2 full\n"
          << "grass_far = " << grassCards << "   # grass cards past the blades: 0 off, 1 Kenney's clumps (with grass on)\n"
          << "drop_glow = " << dropGlow << "   # items waiting to be picked up: 0 plain, 1 glowing\n"
          << "grass_distant = " << grassDistant << "   # the distant grass: 0 off, 1 low cards over the land past the grass cards, out to 8 times their reach\n"
          << "leaves = " << leafStyle << "   # 0 plain cubes, 1 soft: bigger, rounded light, swaying, 2 cards: a green cloud of leaf clusters\n"
          << "shadows = " << shadowStyle << "   # sun shadows: 0 off, 1 low, 2 high\n"
          << "graphics = " << graphics << "   # 0 CPU (low), 1 recommended (baked light, every other effect), 2 real-time light (the sun's shadows drawn every frame), 3 custom: the rows here\n"
          << "shadow_far = " << shadowFar << "   # the far shadow map: 0 every frame, 1 every few frames (faster)\n"
          << "shadow_trees = " << shadowTrees << "   # trees in the shadows: 0 every leaf block, 1 the crowns' blobs (faster)\n"
          << "near_leaf_cubes = " << nearLeafCubes << "   # leaf cubes under the cards near you: 0 drawn, 1 skipped (faster, same look)\n"
          << "card_density = " << cardDensity << "   # leaf cards: 0 all, 1 fewer far off (faster)\n"
          << "card_reach = " << cardReach << "   # leaf cards drawn within: 0 150 voxels, 1 220, 2 300, 3 all the voxel chunks (thinning far off)\n"
          << "far_tree_look = " << farTrees << "   # trees past the cards: 1 the crowns' blobs, 0 their leaf blocks (voxels)\n"
          << "monster_motion = " << monsterMotion << "   # 0 a monster's clips alone, 1 weight over them: lean, a lagging head, squash\n"
          << "trunks = " << trunkStyle << "   # tree trunks and branches: 0 cubes, 1 round\n"
          << "far_forest = " << farForest << "   # the far view's forests: 0 flat (the canopy's colour), 1 trees (a crown each), 2 pictures (each tree's baked pictures: tools tree_impostors)\n"
          << "grass_far_look = " << grassFarLook << "   # grass far off: 0 its ground's paint, 1 the grass's colour (matches the near grass)\n"
          << "grass_biomes = " << grassBiomes << "   # grass colours: 0 one palette everywhere, 1 each biome's own (data/registry/biomes.toml)\n"
          << "ground_detail = " << groundDetail << "   # the painted ground's patterns (a dirt path's pebbles and wear): 0 plain colour, 1 patterns\n"
          << "draw_order = " << drawOrder << "   # the world: 0 section by section, 1 by kind (fewer program switches; the same look)\n"
          << "crown_detail = " << crownDetail << "   # the crowns' blobs: 0 fine, 1 coarse (a quarter of the triangles)\n"
          << "vegetation_shader = " << vegetationShader << "   # 0 classic, 1 anime foliage\n"
          << "coastal_atmosphere = " << coastalAtmosphere << "\n"
          << "water_look = " << waterLook << "   # the water's top with waves: 0 plain, 1 toon (the web), 2 toon (the older blots)\n"
          << "water_falls = " << waterFalls << "   # a waterfall's face with the toon look: 0 plain, 1 falling (streaks, spray)\n"
          << "water_plants = " << waterPlants << "   # lily pads: 0 still, 1 floating on the waves (with water = 2)\n"
          << "glow_water = " << glowWater << "   # a lake turned to light: 0 plain blue, 1 glowing\n"
          << "underwater = " << underwater << "   # the view under the water: 0 plain, 1 drawn (blue, light shafts, the web overhead)\n"
          << "body_foam = " << bodyFoam << "   # where bodies meet the water: 0 nothing, 1 white foam round them\n"
          << "plant_slope = " << plantSlope << "   # plants on the smooth ground lit by its slope: 0 straight up, 1 the slope\n"
          << "plant_facing = " << plantFacing << "   # plants drawn as pictures: 0 two crossed, 1 one facing you\n"
          << "sky_far = " << skyFarView << "   # the sky world's distant islands: 0 off, 1 tops only (cheap), 2 full\n"
          << "sky_far_shape = " << skyFarShape << "   # their shape: 0 blocky (coarse cubes), 1 smooth (surface nets)\n"
          << "sky_walls = " << skyWalls << "   # the walls round a pocket's sky rooms: 0 plain blocks, 1 drawn as the sky behind them\n"
          << "roofs  = " << roofStyle << "   # 0 plain voxels, 1 smooth: sloped, with courses and overhanging eaves\n"
          << "sun_shading = " << sunShading << "   # 0 plain, 1 terrain: hillsides lit by their slope to the sun\n"
          << "terrain_shadows = " << terrainShadows << "   # 0 off, 1 on: hills shade what's behind them from the sun\n"
          << "cloud_shadows = " << cloudShadows << "   # 0 off, 1 on: drifting cloud shade on the ground\n\n"
          << "[game]\n"
          << "autosave = " << autosave << "   # 0 off, 1 on: worlds save every few minutes (dev worlds never do)\n"
          << "control_hints = " << controlHints << "   # 0 off, 1 on: what the buttons do now, bottom right\n"
          << "rumble = " << rumble << "   # 0 off, 1 light, 2 full: the controller shakes on hits\n"
          << "fishing_relaxed = " << fishingRelaxed << "   # 1: bites hook themselves, an easier reel\n"
          << "fishing_eighths = " << fishingEighths << "   # 1: the reel's arc snaps to eighths\n"
          << "camera_shake = " << cameraShake << "   # 0 off .. 2 double: hits shake the camera\n"
          << "damage_numbers = " << damageNumbers << "   # 0 off, 1 on: damage pops up where a hit lands\n"
          << "combo_display = " << comboDisplay << "   # 0 full, 1 counter only, 2 off: the combo, the move, what's next\n"
          << "chase_jump = " << chaseJump << "   # 0 off, 1 on: a jump just after a launch leaps after the body\n"
          << "hit_physics = " << hitPhysics << "   # 0 off, 1 light, 2 full: how much a hit that doesn't knock you down shakes the body\n"
          << "particles = " << particles << "   # 0 off, 1 fewer, 2 all: sparks, dust and splats\n"
          << "architectural_light = " << architecturalLight << "\n"
          << "light_fade = " << lightCurve << "   # 0 classic (squared), 1 gentle: how torch light fades\n\n"
          << "[sound]\n"
          << "master   = " << masterVolume << "   # 0 - 1\n"
          << "effects  = " << effectsVolume << "\n"
          << "menus    = " << menuVolume << "   # clicks, finds, jingles\n"
          << "voices   = " << voiceVolume << "\n"
          << "ambience = " << ambienceVolume << "   # the wind\n"
          << "music    = " << musicVolume << "   # the MP3 player and radios\n"
          << "mp3_player = " << playerVolume << "   # the MP3 player's own volume (its Volume screen)\n"
          << "walls    = " << soundWalls << "   # 0 plain, 1 muffled through walls by what they're made of\n";
        return (bool)f;
    }
};

// The one settings object (C++17 inline variable)
inline GameSettings gSettings;
