#include <algorithm>
#include <map>
#include <set>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <functional>
#include <iostream>
#include <thread>
#include <atomic>
#include <memory>
#include <unordered_map>
#include <string>
#include <vector>
#include <random>
#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>

// ── Interfaces ────────────────────────────────────────────
// Game code talks to these, never to OpenGL or a physics
// library directly.
//   swap renderer: change make_unique<OpenGLRenderer>()
//   swap physics:  change make_unique<VoxelPhysics>()
#include "renderer/IRenderer.h"
#include "renderer/OpenGLRenderer.h"
#include "physics/IPhysics.h"
#include "physics/VoxelPhysics.h"
#include "input/InputAction.h"
#include "input/InputManager.h"
#include "entity/Player.h"
#include "entity/PlayerController.h"
#include "game/GameMode.h"
#include "game/ItemRegistry.h"
#include "game/DevTools.h"
#include "game/Commands.h"
#include "game/PlayerInteraction.h"
#include "game/DevKit.h"
#include "server/GameSession.h"
#include "npc/Shift.h"
#include "input/PadMappings.h"
#include "client/ClientWorld.h"
#include "net/EnetTransport.h"
#include "game/LockOn.h"
#include "ui/ItemIcon.h"

// ── Game systems ──────────────────────────────────────────
#include "render/Camera.h"
#include "render/Mesher.h"
#include "world/VoxelMemo.h"
#include "world/GroundCache.h"
#include "chunk/Chunk.h"
#include "chunk/ChunkManager.h"
#include "chunk/ChunkLoader.h"
#include "render/FarTerrain.h"
#include "render/SkyFarView.h"
#include "game/Grapple.h"
#include "render/CharacterRenderer.h"
#include "character/HumanAnim.h"
#include "character/ChainSkin.h"
#include "npc/Serpent.h"
#include "render/OutlineFx.h"
#include "render/Wind.h"
#include "render/Particles.h"
#include "render/WeaponEffects.h"
#include "render/ElementEffects.h"
#include "render/ParticleRenderer.h"
#include "render/WaterMask.h"
#include "audio/Moments.h"
#include "render/CameraShake.h"
#include "render/Trails.h"
#include "input/Rumble.h"
#include "ui/CharacterScreen.h"
#include "chunk/TerrainGenerator.h"
#include "voxel/VoxelRegistry.h"
#include "render/ResourcePack.h"
#include "ui/UIRenderer.h"
#include "ui/MainMenuScreen.h"
#include "server/LanHost.h"
#include "game/Wake.h"
#include "ui/PauseMenuScreen.h"
#include "ui/HudScreen.h"
#include "ui/FishingView.h"
#include "ui/ComboView.h"
#include "game/Fishing.h"
#include "game/Rarity.h"
#include "game/FishRequest.h"
#include "worldgen/IslandGenerator.h"
#include "ui/DevMenuScreen.h"
#include "ui/ConsoleScreen.h"
#include "ui/ControlsScreen.h"
#include "ui/SettingsScreen.h"
#include "game/Settings.h"
#include "game/StructureRegistry.h"
#include "game/BuildTool.h"
#include "ui/BuildMenuScreen.h"
#include "ui/StationScreen.h"
#include "ui/RoastScreen.h"
#include "ui/RestScreen.h"
#include "ui/CookScreen.h"
#include "ui/ItemList.h"
#include "game/Hands.h"
#include "ui/MarketScreen.h"
#include "ui/BankScreen.h"
#include "ui/JournalScreen.h"
#include "ui/MapScreen.h"
#include "ui/TradeScreen.h"
#include "ui/Mp3PlayerView.h"
#include "game/MusicPlayer.h"
#include "game/Blueprint.h"
#include "game/Kits.h"
#include "game/Characters.h"
#include "game/ServerWorlds.h"
#include "game/Village.h"
#include "game/Villagers.h"
#include "game/Dialogue.h"
#include "game/Portals.h"
#include "server/Worlds.h"
#include "game/PortalGun.h"
#include "render/PortalView.h"
#include "render/GpuTimers.h"
#include "ui/InventoryScreen.h"
#include "world/StructureManager.h"
#include "world/Chests.h"
#include "world/Woodcutting.h"
#include "sim/Simulation.h"
#include "game/DebugView.h"
#include "render/PropRenderer.h"
#include "render/DropRenderer.h"
#include "render/AtvModel.h"
#include "render/RoofRenderer.h"
#include "render/BoxRenderer.h"
#include "render/WispView.h"
#include "worldgen/WorldType.h"
#include "render/Sky.h"
#include "game/Impact.h"
#include "render/EncounterSky.h"
#include "world/WorldMemory.h"
#include "world/LightBake.h"
#include "world/WorldSaveManager.h"
#include "world/WorldEditor.h"
#include "world/WorldStreamer.h"
#include "audio/SoundDirector.h"
#include "app/CrashReport.h"
#include <ctime>
#include "app/Log.h"
#include "app/Screenshot.h"

constexpr int WIN_W = 1280;
constexpr int WIN_H = 720;

// ── Game state ────────────────────────────────────────────
// MainMenu — menu on screen, cursor visible
// Playing  — in the world, cursor captured
// Paused   — pause menu drawn over the world
// DevMenu  — dev menu drawn over the world (from Paused)
// Console  — typing a command; the world keeps drawing
// Controls — key bindings screen (from Paused)
// Settings — settings screen (from Paused)
enum class GameState {
    MainMenu,
    Playing,
    Paused,
    DevMenu,
    Console,
    Controls,
    Settings,
    BuildMenu,
    Inventory,      // the inventory screen (I)
    Station,        // a crafting station's menu (E on a workbench …)
    Roast,          // roasting at a bonfire or campfire (ui/RoastScreen.h)
    Rest,           // sat resting by a fire: what to do there (ui/RestScreen.h)
    Cook,           // the cooking pot's menu (ui/CookScreen.h)
    Market,         // selling at a fish market (ui/MarketScreen.h)
    Bank,           // your bank, at a bank chest (ui/BankScreen.h)
    Journal,        // the fish journal (ui/JournalScreen.h), from the pause menu
    Map,            // the map (ui/MapScreen.h): M, or the Map button in the inventory / pause menu
    Trade,          // buying and selling at a trader (ui/TradeScreen.h), at a trade chest
    Character,      // character creator
};

// Seconds between automatic saves while in a world
constexpr float AUTOSAVE_SECONDS = 180.0f;

// Game modes are per player, not global — see
// game/GameMode.h and Player::mode.

GameState gState    = GameState::MainMenu;

std::unique_ptr<IRenderer> gRenderer;

// Lets the GLFW text callbacks reach the main menu and
// the console
MainMenuScreen* gMainMenu = nullptr;
Console*        gConsole  = nullptr;
ControlsScreen* gControls = nullptr;
SettingsScreen* gSettingsScreen = nullptr;
CharacterScreen* gCharScreen = nullptr;

// A gate's "Connect: a server": the address being typed (game/Portals.h askServer), null when not
std::string* gGateTyping = nullptr;

// Lines typed into the console, waiting to be run by the
// main loop (the key callback only collects them)
std::vector<std::string> gConsoleLines;

// ── GLFW callbacks ────────────────────────────────────────
void scrollCallback(GLFWwindow* window,
                    double xoffset, double yoffset) {
    (void)window; (void)xoffset;
    gInput.onScroll((float)yoffset);
    gListWheel += (float)yoffset;        // the item lists in the menus (ui/ItemList.h)
    if (gState == GameState::Controls && gControls)
        gControls->onScroll((float)yoffset);
    if (gState == GameState::Settings && gSettingsScreen)
        gSettingsScreen->onScroll((float)yoffset);
    if (gState == GameState::Console && gConsole)
        gConsole->onScroll((float)yoffset);
}

void charCallback(GLFWwindow* window,
                  unsigned int codepoint) {
    (void)window;
    gInput.onChar(codepoint);
    if (gState == GameState::MainMenu && gMainMenu)
        gMainMenu->onChar(codepoint);
    if (gState == GameState::Console && gConsole)
        gConsole->onChar(codepoint);
    if (gState == GameState::Character && gCharScreen)
        gCharScreen->onChar(codepoint);
    if (gState == GameState::Playing && gGateTyping && gGateTyping->size() < 60 &&
        (std::isalnum((int)codepoint) || codepoint == '.' || codepoint == ':' || codepoint == '-'))
        *gGateTyping += (char)codepoint;
}

void keyCallback(GLFWwindow* window, int key,
                 int scancode, int action, int mods) {
    (void)window; (void)scancode;
    if (action == GLFW_PRESS || action == GLFW_REPEAT) {
        if (gState == GameState::MainMenu && gMainMenu)
            gMainMenu->onKey(key);
        if (gState == GameState::Controls && gControls &&
            action == GLFW_PRESS)
            gControls->onKey(key);
        if (gState == GameState::Character && gCharScreen)
            gCharScreen->onKey(key);
        if (gState == GameState::Console && gConsole) {
            std::string line;
            if (gConsole->onKey(key, action == GLFW_REPEAT, mods, line))
                gConsoleLines.push_back(line);
        }
    }
}

// Where the player aims a bow: degrees up from its chest to what
// the crosshair is on (a point well down the camera's line), so a
// third-person camera above and behind still shoots where it looks
// Sections drawn in portal views (this frame; the last one's, for dbg)
// Bodies further than this (vox) get no outline pass (it draws each body again)
static constexpr float EDGE_RANGE = 240.0f;
static int portalSectionDraws = 0, portalSectionDrawsShown = 0, lastFrameDraws = 0, lastFrameVerts = 0, lastFrameSkipped = 0, lastFrameHidden = 0;

static float conversationGaze(AnimInput& in,const Human& self,const Human& other) {
    auto d=other.position-self.position;
    d.y+=other.eyeHeight-self.eyeHeight;
    float range=std::hypot(d.x,d.z);
    if (range<.1f) return 0;
    float yaw=std::remainder(in.facingYawDeg-glm::degrees(std::atan2(d.z,d.x)),360.f);
    in.lookPitchDeg=std::clamp(glm::degrees(std::atan2(d.y,range)),-24.f,24.f)
                    *std::clamp((100.f-std::abs(yaw))/35.f,0.f,1.f);
    return yaw;
}

static void reactToWorld(Character& model,const Human& h,float dt) {
    auto voice=sound::gAudio.faceOf(h.uuid);
    model.effects.step(dt,h.health,h.stamina,h.maxStamina,h.maxHealth);
    bool aiming=h.attack.active() && (h.attack.def().effect=="arrow" || h.attack.charging() || h.attack.charge()>0);
    bool falling=!h.grounded && !h.flying && !h.attack.active() && h.velocity.y < -38.f;
    model.effects.motion(falling,h.grounded,h.flying);
    int pose=model.effects.pose(voice.pose,h.stunned(),h.has(spell::Status::Freeze),
        falling,aiming || h.guarding,h.has(spell::Status::Burn),h.has(spell::Status::Poison),h.attack.active());
    model.setTalk(voice.mouth,pose);
}

static float aimPitchOf(const Human& p, const Camera& cam) {
    glm::vec3 chest = p.position + glm::vec3(0.0f, p.height * 0.78f, 0.0f);
    glm::vec3 to = cam.position + cam.front * 90.0f - chest;
    float flat = glm::length(glm::vec2(to.x, to.z));
    return glm::degrees(std::atan2(to.y, std::max(flat, 1.0f)));
}

void framebufferCallback(GLFWwindow* window,
                         int w, int h) {
    (void)window;
    // Minimised windows report 0 × 0 — ignore those
    if (gRenderer && w > 0 && h > 0) gRenderer->resize(w, h);
}

// ══════════════════════════════════════════════════════════
static glm::vec2 gStreamVel(0.0f);

// The leaf cubes under the cards are never drawn when: near, Leaf cubes near: Skipped; past the
// cards (only with a Card reach short of All), Far tree look: Blobs; in the shadows, Shadow trees:
// Blobs, which needs the cards' reach to be All. Then the mesher leaves them out
// (BlockRenderTable::dropCardLeaves). Eddie, 2026-12-07: frame drops streaming the slice
static bool dropCardLeaves() {
    return gSettings.nearLeafCubes == 1 && gSettings.farTrees == 1 && gSettings.shadowTrees == 1 && gSettings.cardReach == 3;
}
// (gStreamVel: where the camera is heading, voxels a second; the streaming stats)

int main() {
    // Everything printed also goes to logs/game.txt, and a crash leaves a
    // report in logs/ (app/Log.h, app/CrashReport.h): testers send those
    applog::start("game.txt");
    crash::install("VoxelRPG", true);
    std::string shotToast;                     // F2: "Screenshot saved: …", shown for a moment
    float shotToastT = 0.0f;
    {
        std::time_t now = std::time(nullptr);
        char when[32];
        std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
        std::cout << "Starting VoxelRPG... (" << when << ", network version " << proto::VERSION << ")\n";
    }
    std::cout.flush();

    // ── Window + OpenGL context ───────────────────────────
    if (!glfwInit()) {
        std::cerr << "GLFW init failed\n";
        return -1;
    }
    padmap::install();                         // data/controls/gamecontrollerdb.txt, and every controller found logged

    glfwWindowHint(GLFW_STENCIL_BITS, 8);      // portals draw their far side through a stencil
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_PROFILE,
                   GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(
        WIN_W, WIN_H, "VoxelRPG", nullptr, nullptr);
    if (!window) {
        std::cerr << "Window creation failed\n";
        glfwTerminate();
        return -1;
    }

    glfwMakeContextCurrent(window);

    if (!gladLoadGLLoader(
            (GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "GLAD init failed\n";
        glfwTerminate();
        return -1;
    }

    glfwSetScrollCallback(window,          scrollCallback);
    glfwSetCharCallback(window,            charCallback);
    glfwSetKeyCallback(window,             keyCallback);
    glfwSetFramebufferSizeCallback(window, framebufferCallback);

    // ── Input bindings ────────────────────────────────────
    // Edit data/controls/keyboard.toml to rebind anything
    gInput.loadKeyboard("data/controls/keyboard.toml");
    gInput.loadPad("data/controls/pad.toml");          // the controller (written by the Controls screen)

    // Player preferences (Esc -> Settings)
    gSettings.load();

    // ── Data — must load BEFORE the renderer ──────────────
    // The renderer needs the resource pack to find its font
    if (!gRegistry.load("data/registry/blocks.toml")) {
        std::cerr << "Registry load failed\n";
        glfwTerminate();
        return -1;
    }

    // Items: every block, plus tools / weapons / dev tools
    gItems.load(gRegistry, "data/registry/items.toml");
    gCrops.load();                                   // crops.toml (needs the items and blocks)
    economy::gRules.load();                          // village_economy.toml
    gMovesets.load("data/registry/movesets.toml");
    gSpells.load();
    gGroundEffects.load();
    drops::gDropKinds.load();
    fishing::gFish.load();                          // fish.toml (game/Fishing.h)
    trade::gTraders.load();                         // traders.toml (game/Trade.h; needs the items)
    cooking::gRecipes.load();                       // recipes.toml (game/Cooking.h; needs the items)
    music::gMusic.loadStations();                   // radio_stations.toml (game/MusicPlayer.h)
    music::gMusic.loadBooks();                      // audiobooks.toml
    gHeldModels.loadDir("data/models/held");
    gFactions.load("data/registry/factions.toml");

    // Sound (audio/): how materials sound, then the device. No device:
    // the game runs silent
    sound::gMaterials.load("data/audio/materials.toml");
    sound::gMaterials.bind();
    sound::gAudio.init();
    if (sound::gAudio.ok()) sound::gSfx.loadRecorded();       // (now, not at the first footstep)
    gLoot.load("data/registry/loot.toml");
    gKits.load("data/registry/kits.toml");
    gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml"); gVillagers.load(); dialogue::gDialogue.load();
    realm::gDungeonKinds.load();
    encounterSky::rules.load();
    gAnims.load("data/animations", "data/animations/retarget.toml");
    gAnimMap.load("data/animations/anim_map.toml"); gAnimSets.load("data/animations/anim_map.toml", gAnimMap);
    std::cout << "Monster models: " << gMonsters.load("data/models/monsters") << " from data/models/monsters\n";
    gClothing.load();
    gHairProfiles.load();
    std::cout << "Avatars: " << gAvatars.load("data/avatars") << " from data/avatars\n";
    gOutlineFx.load("data/registry/outline.toml");
    gParticles.load("data/registry/particles.toml");
    fx::ElementEffects elements;
    elements.load(gParticles);
    fx::WeaponEffects weaponFx;
    weaponFx.load(gParticles);
    decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    biomecolors::table().load("data/registry/biomes.toml");   // the biomes' grass colours (render/BiomeColors.h; terrainlight::Map colours the world from them)
    gItems.addDecor(*decor::current());

    // Multi-block structures: building pieces, doors, trees
    gStructures.load("data/registry/structures.toml"); gStructures.addDecorTrees(*decor::current()); gBlueprints.load(); gBuildPalettes.load();
    buildItemIcons();   // tools, weapons and gear drawn from their models (ui/ItemIcon.h)

    if (!gResourcePacks.load("data/resourcepacks")) {
        std::cerr << "Resource pack load failed\n";
        glfwTerminate();
        return -1;
    }

    // ── Renderer ──────────────────────────────────────────
    gRenderer = std::make_unique<OpenGLRenderer>();
    if (!gRenderer->init(WIN_W, WIN_H)) {
        std::cerr << "Renderer init failed\n";
        glfwTerminate();
        return -1;
    }

    // The renderer owns the one and only atlas texture
    if (!gRenderer->loadAtlas(
            gResourcePacks.getAtlasPath().string(),
            gResourcePacks.getTileSize(),
            gResourcePacks.getAtlasCols())) {
        std::cerr << "Atlas load failed\n";
        glfwTerminate();
        return -1;
    }

    // The world is drawn through the concrete OpenGL renderer
    auto* glr = static_cast<OpenGLRenderer*>(gRenderer.get());

    // What the mesher needs to know about each block:
    // which atlas tiles it uses and whether it is see-through
    std::shared_ptr<const BlockRenderTable> blockTable =
        BlockRenderTable::build(gRegistry, gResourcePacks, gSettings.glassStyle == 1, gSettings.groundStyle == 1, gSettings.waterStyle == 2, gSettings.leafStyle == 2, gSettings.crownDetail == 1 ? 2 : 1, gSettings.trunkStyle == 1, dropCardLeaves(), gSettings.detailBlocks == 1);

    // ── Characters ────────────────────────────────────────
    // The player's body (drawn in third person) and the one
    // shown in the character creator. Freed before the GL
    // context goes, at the end of main.
    // Swatches (a pack may bring its own) and painted faces
    auto loadCharacterArt = [&]() {
        gPalettes.setDefaults();
        gPalettes.load("data/characters/palettes.toml");
        auto packPal = gResourcePacks.findFile("characters/palettes.toml");
        if (std::filesystem::exists(packPal)) gPalettes.load(packPal);
        if (!gFaces.load()) std::cerr << "Character face art missing\n";
    };
    loadCharacterArt();
    auto hairMesh = []() { return (HairMesh)gSettings.charHairMesh; };
    auto edgeStyle = []() { EdgeStyle e; e.mode = gSettings.charEdges; e.color = gSettings.charLineColor; return e; };

    CharacterRenderer charRenderer;
    if (!charRenderer.init()) std::cerr << "Character renderer failed to start\n";
    BoxRenderer blobs;                        // bodies with no skeleton (slimes): stacked boxes
    if (!blobs.init()) std::cerr << "Box renderer failed to start\n";
    WispView wisps;                           // the will-o'-wisps' lights (render/WispView.h)
    // bolts from the sky where a ground effect went off (look.bolt: the lightning strike), for a moment
    struct GroundBolt { glm::vec3 at{ 0.0f }, color{ 1.0f }; float age = 0.0f, radius = 4.0f; uint32_t seed = 1; bool pillar = false; };   // (pillar: fire out of the ground instead)
    std::vector<GroundBolt> groundBolts;
    ParticleRenderer particleRenderer;        // sparks, puffs, dust (render/Particles.h)
    bool eyeUnderNow = false;                 // the eye (and the ears) under water this frame (for the sounds: audio/SoundDirector.h)
    WaterMask waterMask;                      // where bodies meet the water, for its foam (render/WaterMask.h)
    if (!particleRenderer.init()) std::cerr << "Particle renderer failed to start\n";
    Trails trails;                            // slash trails behind blades in their hit windows
    if (!trails.init()) std::cerr << "Trail renderer failed to start\n";
    // damage numbers (Settings: Damage numbers): where hits landed, rising and fading
    struct WorldPopup { glm::vec3 at, vel; std::string text; float age = 0.0f, life = 0.9f; float rgb[3]; int scale = 2; };
    std::vector<WorldPopup> popups;
    PropRenderer props;                       // logs, wood, leaves: drawn like the world
    if (!props.init()) std::cerr << "Prop renderer failed to start\n";
    RoofRenderer roofs;                       // roofs drawn smooth, eaves overhanging (Settings → Roofs)
    if (!roofs.init()) std::cerr << "Roof renderer failed to start\n";
    DebugDraw debugDraw;                      // the debug overlay's lines (F3, game/DebugView.h)
    GpuTimers gpuTimers;                      // the GPU's time per pass, on the debug overlay (render/GpuTimers.h)
    if (!debugDraw.init()) std::cerr << "Debug lines failed to start\n";
    std::vector<std::array<glm::vec3, 3>> axeTrail;   // the last axe swing's blade, for the overlay
    bool wasSwinging = false;
    props.setBlocks(blockTable); roofs.setBlocks(blockTable);
    auto playerBody  = std::make_unique<Character>();
    auto previewBody = std::make_unique<Character>();

    // The look a new world's player starts with: whatever was
    // last chosen in the character creator
    const char* DEFAULT_CHARACTER = "saves/default_character.txt";
    auto loadDefaultCharacter = [&]() {
        // (none chosen yet: the first avatar, the builder's woman)
        Appearance a = Appearance::starter(0); gAvatars.starterHair(a);
        std::ifstream f(DEFAULT_CHARACTER);
        std::string line;
        Appearance saved;
        bool current = false;   // (chosen since there were avatars: older choices give way to them as the default)
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t eq = line.find('=');
            if (eq != std::string::npos) { saved.read(line.substr(0, eq), line.substr(eq + 1)); if (line.rfind("look_v=", 0) == 0) current = std::atoi(line.c_str() + 7) >= 3; }
        }
        return current ? saved : a;
    };
    auto saveDefaultCharacter = [&](const Appearance& a) {
        std::filesystem::create_directories("saves");
        std::ofstream f(DEFAULT_CHARACTER);
        a.write(f);
    };
    float frameDt = 0.016f;    // last frame's length, for animation

    // ── Light and sky ─────────────────────────────────────
    // The clock (time of day), the sky dome, what the world
    // remembers of chunks out of reach (lowres.dat: their ground
    // and lights), and the glowing points of distant lights
    SkyRenderer   skyRenderer;
    if (!skyRenderer.init()) std::cerr << "Sky shader failed\n";
    WorldMemory   memory;
    DistantLights distantLights;
    distantLights.init();
    uint32_t      memorySeen = 0;
    // (w: the world it's for; under a course's stones, 120 voxels of open air and it's day again)
    auto lightTable = [&](const GameSession* w) { return light::LightTable::build(gRegistry, w && w->course() ? 60 : 0, gSettings.architecturalLight!=0, w && w->sim.day.outdoorLights()); };

    // ── Screens ───────────────────────────────────────────
    MainMenuScreen  mainMenu(window);
    PauseMenuScreen pauseMenu(window);
    DevMenuScreen   devMenu(window);
    ControlsScreen  controlsScreen(window);
    SettingsScreen  settingsScreen(window);
    CharacterScreen characterScreen(window);
    BuildMenuScreen buildMenu(window);
    StationScreen   stationScreen(window);
    RoastScreen     roastScreen(window);
    RestScreen      restScreen(window);
    CookScreen      cookScreen(window);
    MarketScreen    marketScreen(window);
    BankScreen      bankScreen(window);
    JournalScreen   journalScreen(window);
    MapScreen       mapScreen(window);
    TradeScreen     tradeScreen(window);
    Mp3PlayerView   mp3View;            // the MP3 player in hand (game/MusicPlayer.h)
    int mp3BookChapter = -1;
    bool rideWasThird = false;          // the camera before getting on an ATV (put back after)
    int trickTotal = 0;                 // ATV trick points this session (sim/Atv.h)
    float rideUpHeld = 0.0f;            // s D-pad up's been held while riding (0.4: the MP3 player's menu)
    int scriptRideFrames = 0;           // (script "atv drive": the ride input held for this many frames)
    HumanIntent scriptRide;
    std::map<std::string, glm::vec3> restSpots;     // the bonfire or bed you last rested at, per world (this session)            // (script "mp3 book n c": the chapter to play once the book's feed is in)
    float           radioCheckT = 0.0f;
    InventoryScreen inventoryScreen(window);
    bool inventoryOpenedFrame = false;
    Hud             hud;
    Console         console;
    gMainMenu = &mainMenu;
    gConsole  = &console;
    gControls = &controlsScreen;
    gSettingsScreen = &settingsScreen;
    gCharScreen = &characterScreen;
    // the Voice tab's test line: spoken from the preview (its mouth moves)
    characterScreen.speakTest = [](const Voice& v, const std::string& line) { sound::gSounds.sayPreview(v, line); };

    // Messages from commands, tools and saving go to the
    // console (and the terminal)
    auto say = [&console](const std::string& msg) {
        std::string m = keytext::plain(msg);     // {interact} → the key bound to it (ui/KeyText.h)
        console.print(m);
        std::cout << m << "\n";
    };

    // ── Building and commands ─────────────────────────────
    // DevTools holds the dev operations shared by the tool
    // items and the console commands; PlayerInteraction is
    // the player's hands (break / place / use tool).
    DevTools          dev;
    PlayerInteraction hands;
    // ── Fishing (game/Fishing.h): the rod in hand, its view ──
    fishing::Rod rod;
    FishingView fishView;
    ComboView comboView;                    // the combo so far, the move, what's next (ui/ComboView.h)
    glm::vec3 rodTip(0.0f);                 // where the line leaves the rod (world), this frame
    glm::vec2 reelMouse(0.0f);              // the mouse as a stick in the reel window
    // its edits make their sounds (breaking, placing, doors …: audio/SoundDirector.h)
    hands.onRequest = [](const WorldRequest& q, uint16_t before, uint16_t placed) { sound::gSounds.onRequest(q, before, placed); };
    BuildTool         build;       // the Builder's Hammer
    hud.build = &build;
    CommandRegistry   commands;
    registerDefaultCommands(commands);
    console.completer = [&commands](const std::string& line) { return commands.complete(line); };   // Tab
    dev.log   = say;
    hands.log = say;

    // ── Game objects ──────────────────────────────────────
    // Created when a world is opened, destroyed on Save and
    // Quit. Declaration order matters: the streamer's worker
    // threads use 'gen' and 'world', so it is declared last
    // and therefore destroyed first.
    // The game itself (sim/Simulation.h): every body, the fixed
    // tick, combat. This window shows one of its players.
    // Every world open at once (server/Worlds.h), and the one this
    // window shows: the player's (the focus). With no world open it's
    // the lobby, an empty session whose simulation holds the player
    Worlds           worlds;
    GameSession*     here = &worlds.lobby();
    Camera           camera;
    Player&          player = here->sim.addPlayer();
    PlayerController controller;

    // Left-over frame time not yet turned into physics ticks
    float physicsTime = 0.0f;

    // Put the player's body where the camera is (feet below
    // the eyes) and bring it to rest
    auto bodyToCamera = [&]() {
        player.position = camera.position -
            glm::vec3(0.0f, Human::eyeStand, 0.0f);
        player.resetMotion();
        player.crouching = false;
        player.flying    = false;
        player.height    = Human::STAND_HEIGHT;
        player.eyeHeight = Human::eyeStand;
        controller.reset(player);
        physicsTime = 0.0f;
    };
    // The open world: the same GameSession the headless server
    // runs (server/GameSession.h). The names below are its parts.
    // (its parts: here->gen, world, editor, structs (doors, trees,
    // buildings), chests (what each holds), wood (felled trees, logs),
    // physics, sim)
    worlds.log = say;
    worlds.lobby().log = say;
    // Meshes for woodcutting's logs (by log id), drawn like the
    // world (render/PropRenderer.h)
    std::unordered_map<uint32_t, PropRenderer::Mesh> logMeshes;
    DropRenderer dropRenderer;                // dropped items (render/DropRenderer.h)
    if (!dropRenderer.init()) std::cerr << "Drop renderer failed to start\n";
    // the grass seen through each portal (its link and end): maps of its own, round where your eye would be there
    struct PortalGrass {
        GrassField blades{ 1, 240 }, mid{ 2, 192 }, cards{ 4, 192 };
        const void* world = nullptr;
        uint32_t used = 0;
        ~PortalGrass() { for (GrassField* f : { &blades, &mid, &cards }) if (f->tex) glDeleteTextures(1, &f->tex); }
    };
    std::map<uint64_t, std::unique_ptr<PortalGrass>> portalGrass;
    PropRenderer::Mesh atvBodyMesh, atvWheelMesh;      // the ATV (render/AtvModel.h), shared by every one
    PropRenderer::Mesh ghost;                 // the hammer's piece as it will be (a ghost)
    std::string ghostKey;
    glm::ivec3 ghostLitAt(1 << 30);
    auto dropWoodMeshes = [&]() {
        for (auto& [k, m] : logMeshes) m.release();
        logMeshes.clear();
    };
    // Enemies live in the simulation; their bodies to draw (by id)
    EntityId talkingTo = 0;           // the NPC this player is in a menu with
    // Portals (game/Portals.h): the realm (instances), the gates' menu,
    // a trip between worlds. A trip fades out, reopens the far world
    // with the same player (travelKeep), and fades back in
    PortalDirector portals;
    portals.serversAllowed = true;    // (this game can join another's server through a gate: Realm::servers)
    std::string gateAddress;          // "Connect: a server": the address typed (gGateTyping points here meanwhile)
    bool gateBackHeld = false;
    // Through a gate onto a server: the world we left, to come back to (its gate's Home on the server)
    std::string serverHome; bool serverHomeDev = false; bool backFromServer = false;
    PortalGun portalGun;              // the portal gun's two ends (game/PortalGun.h; dev)
    // (the farStreamers map is declared further down: it's looked up at call time)
    std::function<void(const std::string&)> dropFarStreamer;
    portals.beforeRemove = [&](const std::string& worldName) { portals.rescueGround(worldName, [&](const std::string& n) { return worlds.get(n); }); if (dropFarStreamer) dropFarStreamer(worldName); worlds.close(worldName, portals.realm.keptWorld(worldName)); };   // (a kept world is saved, not thrown away)
    bool  travelling = false;         // enterWorld: reopening for a trip (keep the player)
    std::string travelKeep;           // the player as it was, written out
    // The character playing (game/Characters.h): its file holds everything it carries, each world only
    // where it is. Set by the main menu (Choose Character, or World Generator's "Playing as"; "" there:
    // the world type's default character, resolved in enterWorld)
    std::string playingAs;
    // ── The start menu's scene ────────────────────────────
    // Eddie, 2026-12-23: "Instead of having the current background at the start menu, the last characters last opened world
    // should be opened behind the start menu", them sitting at its bonfire (game/Wake.h). It is the game itself, opened on
    // them: choosing them only takes the menu away (titlePlay). With nobody yet it's a new Starter island and a character
    // to be made, theirs once they are. Off: Settings > Start menu
    struct Title {
        bool on = false, want = true;      // up; to be opened at the next chance (at the start, and back from a world)
        bool placed = false, ready = false;   // sat down by the fire; and the ground round it drawn
        bool play = false;                 // straight on into the game once it's ready (a character that wasn't here)
        bool fresh = false;                // nobody's yet: a new island, and whoever's made here has it
        bool safe = false, known = false, wasThird = false, edit = false;
        std::string who, over;             // whose; the one shown instead (the cursor's on them)
        float t = 0.0f, placedT = 0.0f, shade = 1.0f, glide = 0.0f, simT = 0.0f, swing = -34.0f, dist = 22.0f;
        glm::vec3 fire{ 0.0f }, seat{ 0.0f }, camAt{ 0.0f }, camAim{ 0.0f, 0.0f, 1.0f }, fromAt{ 0.0f }, fromFront{ 0, 0, 1 };
        bool camSet = false;
        AnimInput editIn; std::string editHeld; float mouth = 0.0f; int pose = 0;     // (the creator's: what the body here does)
        struct Look { Appearance look; std::vector<GearLook> gear; };
        std::map<std::string, Look> looks;
    } title;
    bool creating = false;            // the creator open from the start menu, on a new character: no world behind it
    bool carrying = false;            // on a server with our own character (Hello's character): saved from what it sends back
    int   fadePhase = 0;              // 0 none, 1 going dark, 2 coming back
    float fade = 0.0f, fadeHold = 0.0f;
    std::string talkLine;             // what it last said (game/Dialogue.h)
    EntityId tradeNpc = 0;            // the shopkeeper whose trade menu is open (npcs.toml `trader`), 0 none
    float talkCloseIn = -1.0f;        // after goodbye: the menu closes in this many s
    int talkSel = 0;                  // the question picked with the D-pad / arrow keys
    // Dying (game/Respawn.h): the death menu's pick, how long you've been down (on a server: counted here from the
    // server's word)
    int   deathSel = 0;
    float deathClock = 0.0f;
    bool talkUpHeld = false, talkDownHeld = false, talkEnterHeld = false;
    pad::State talkPadPrev;           // last frame's buttons (the talk box reads presses)
    uint32_t talkRng = 0x2f6b1d3u;
    bool pendingVillage = false;      // a new flat world with a village: built once you stand on the ground
    glm::ivec3 villageAt{ 0 };        // where its square goes (picked when you land)
    bool villageAtSet = false;
    int  villageWait = 0;             // frames waited for its ground to load
    bool pendingKit = false;          // a new dev world: lay out the showcase chests (game/DevKit.h)
    LockOn lockOn;                    // the camera held on an enemy (TAB: game/LockOn.h)
    std::unordered_map<uint64_t, std::unique_ptr<Character>> npcBodies;
    // bodies drawn as monster models (npcs.toml body.model): which clip
    // each plays, and its bones' matrices this frame (CharacterRenderer)
    std::unordered_map<uint64_t, MonsterAnimator> monAnims;
    std::unordered_map<uint64_t, MonsterMotion> monMotions;
    std::unordered_map<uint64_t, std::vector<uint8_t>> chainOver;     // (a chain body's joints over the water, for its splashes)
    std::unordered_map<uint64_t, std::vector<glm::mat4>> monSkins;
    std::unique_ptr<WorldStreamer>    streamer;
    // other worlds seen through a portal here (world/PortalLinks.h): a
    // little of each streamed round its far end, by world name. Walking
    // through swaps one with 'streamer' (seamless: nothing reloads)
    std::map<std::string, std::unique_ptr<WorldStreamer>> farStreamers;
    static constexpr int FAR_MESH_RADIUS = 2;
    static constexpr float DROP_DRAW = 320.0f;     // dropped items drawn this near (docs/rendering/lod.md)
    // ... and each such world's distant terrain and what's been seen of it
    // (kept, not made again, when you cross back: no horizon popping in)
    // (a sky world's far view is its own too: the starter island's, left on, hung in every world after it)
    struct FarKept { std::unique_ptr<FarTerrain> view; std::unique_ptr<SkyFarView> sky; WorldMemory memory; int seen = 0; };
    std::map<std::string, FarKept> farKept;
    dropFarStreamer = [&](const std::string& name) {
        farKept.erase(name);
        auto it = farStreamers.find(name);
        if (it == farStreamers.end()) return;
        if (GameSession* w = worlds.get(name)) worlds.setStreamed(w, false);
        farStreamers.erase(it);
    };
    std::unique_ptr<FarTerrain>       farView;   // distant terrain
    std::unique_ptr<SkyFarView>       skyFar;    // the sky world's distant islands (a coarse voxel copy)
    grapple::Target grappleAim;                  // what the grapple would catch where you look (game/Grapple.h)
    bool scriptCamOn = false; glm::vec3 scriptCam(0.0f);  // script "camat"
    grapple::PointCache grapplePoints;           // the grapple points around you (aim picks from them)
    const void* grapplePointsIn = nullptr;       // … in this world
    std::string grappleButton;                   // the button that throws it ("{use_slot_b}" …), for the label
    // The build camera (the hammer's Build tab, B): over the ground looking
    // down at a focus point, WASD moving it, the wheel zooming, the mouse
    // turning round it; the body stays where it is
    struct BuildCam { bool on = false; glm::vec3 focus{ 0.0f }; float dist = 70.0f; } buildCam;
    std::unordered_map<uint64_t, float> animOwed;   // NPCs animated less often far off: the time owed them
    uint32_t animFrame = 0;
    // where the time goes with people about (dbg; ms this frame, Claude 2026-12-03)
    double tSimMs = 0.0, tPoseMs = 0.0, tFeetMs = 0.0; int tPosed = 0;
    auto msSince = [](std::chrono::steady_clock::time_point a) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); };
    GroundCache feetGround;        // (the feet's drawn ground, kept: world/GroundCache.h)
    float autosaveTimer = 0.0f;

    // ── Playing on a server (client/ClientWorld.h) ────────
    // 'remote' is the connection and the mirror of the server's
    // world, built into 'session' so everything below draws and
    // predicts on it like a local world. The local simulation
    // then holds only this player (its prediction) and PUPPETS:
    // the other players and NPCs, as Npcs that never think, moved
    // from the server's snapshots.
    std::unique_ptr<ClientWorld> remote;

    // ── Fishing (game/Fishing.h) ──────────────────────────
    // Which water the bobber is in: by the island's biome; elsewhere
    // (a river through plains, a classic world) by how much of the
    // surface round it is water
    auto fishWaterKind = [&](glm::vec3 at) -> std::string {
        if (auto* st = dynamic_cast<const StarterGenerator*>(here->gen.get())) {     // its lake and stream
            std::string k = st->waterKindAt(at.x, at.z);
            return k.empty() ? std::string("lake") : k;
        }
        if (dynamic_cast<const SkyGenerator*>(here->gen.get())) return "pool";
        if (auto* vg = dynamic_cast<const ValleyGenerator*>(here->gen.get())) return vg->waterKindAt(at.x, at.z);   // the high lake, else the river
        if (auto* sg = dynamic_cast<const SliceGenerator*>(here->gen.get())) return sg->waterKindAt(at.x, at.z);   // (lakes: which one is Spot::lake; Slice 2's sea and rivers)
        if (auto* cg = dynamic_cast<const CaribbeanGenerator*>(here->gen.get())) return cg->waterKindAt(at.x, at.z);   // (its sea, its stream)
        const glm::ivec3 c(glm::floor(at.x), (int)std::floor(at.y - 0.5f), glm::floor(at.z));
        std::string byBiome;
        {
            using namespace island;
            switch (here->gen->column(c.x, c.z).eco) {
            case DeepOcean: case Ocean: case Shallows: case RockyShallows: case Beach: case SeaCliffs: case MarshBeach: byBiome = "sea"; break;
            case SwampShallows: case Swamp: case Marsh: case SwampBeach: case SwampRiver: byBiome = "swamp"; break;
            case MountainRiver: case LowlandRiver: case Delta: case RiverFork: byBiome = "river"; break;
            case MountainLake: case LowMountainLake: case PlainsLake: case ForestLake: byBiome = "lake"; break;
            case HotSpring: byBiome = "spring"; break;
            default: break;
            }
        }
        int water = 0, all = 0;
        for (int dz = -16; dz <= 16; dz += 2)
            for (int dx = -16; dx <= 16; dx += 2) {
                all++;
                if (here->editor->typeAt(c + glm::ivec3(dx, 0, dz)) == BLOCK_WATER) water++;
            }
        const float share = all ? (float)water / (float)all : 0.0f;
        const bool island = dynamic_cast<const IslandGenerator*>(here->gen.get()) != nullptr;
        if (!island && byBiome.empty() && share > 0.92f) return "sea";
        return fishing::waterKindFor(byBiome, c.y + 1, island ? IslandGenerator::SEA_LEVEL : -1, share);
    };
    // The whole spot (game/Fishing.h Spot): the water kind, the biome
    // under the bobber (its key and group), and the fish tags of blocks
    // within a few voxels of it (blocks.toml fish_tag)
    auto fishSpot = [&](glm::vec3 at) -> fishing::Spot {
        fishing::Spot s;
        s.water = fishWaterKind(at);
        const glm::ivec3 c(glm::floor(at.x), (int)std::floor(at.y - 0.5f), glm::floor(at.z));
        s.tier = here->gen->climbTier(c.x, c.z);
        if (auto* sg = dynamic_cast<const SliceGenerator*>(here->gen.get())) {       // (the Vertical Slice: each lake its own fish; one turned to light, others again)
            s.lake = sg->lakeKeyAt(at.x, at.z);
            if (!s.lake.empty() && s.lake == here->corruption.glowLake && here->corruption.glowsAt(at)) s.lake += "_glow";
        }
        for (const auto& n : here->sim.npcs().all()) if (!n->dead()) s.out.push_back(n->typeId);        // (a monster there's only one of)
        if (auto* cg = dynamic_cast<const CaribbeanGenerator*>(here->gen.get())) s.lake = cg->fishKeyAt(at.x, at.z);   // (the Caribbean: the reef and the stream their own)
        const uint8_t eco = here->gen->column(c.x, c.z).eco;
        if (eco != decor::ECO_NONE) {
            const auto& bi = island::biomeInfo(eco);
            s.biome = fishing::biomeKey(bi.name);
            s.group = fishing::biomeKey(bi.group);
        }
        for (int dy = -6; dy <= 2; dy++)
            for (int dz = -4; dz <= 4; dz++)
                for (int dx = -4; dx <= 4; dx++) {
                    const uint16_t id = here->editor->typeAt(c + glm::ivec3(dx, dy, dz));
                    if (id == BLOCK_AIR || id == BLOCK_WATER) continue;
                    const std::string& tag = gRegistry.get(id).fishTag;
                    if (!tag.empty() && !s.tagged(tag)) s.tags.push_back(tag);
                }
        return s;
    };
    // Where the line leaves the rod: its tip, from the hand as the
    // body is posed (else in front of the eyes)
    auto rodTipNow = [&]() -> glm::vec3 {
        hitshape::Posed ph;
        if (here->sim.bodyPoses().posed(player.uuid, ph) && ph.held && ph.model && ph.now && !ph.held->hitBoxes.empty()) {
            const HeldModelDef& hm = *ph.held;
            glm::mat4 F(1.0f);
            F[0] = glm::vec4(hm.along, 0.0f); F[1] = glm::vec4(hm.edge, 0.0f); F[2] = glm::vec4(hm.across, 0.0f);
            F[3] = glm::vec4(heldGrip(*ph.model), 1.0f);
            glm::vec3 tip(-1e9f);
            for (const auto& b : hm.hitBoxes)
                if (b.second.x > tip.x) tip = glm::vec3(b.second.x, (b.first.y + b.second.y) * 0.5f, (b.first.z + b.second.z) * 0.5f);
            return glm::vec3((*ph.now)[B_WRIST_R] * F * glm::vec4(tip, 1.0f));
        }
        return player.position + glm::vec3(0.0f, player.eyeHeight, 0.0f) + camera.front * 4.0f;
    };
    uint32_t fishSound = 1;
    int scriptUse = 0; bool scriptUsePress = false;           // (test scripts: usehold, for the rod)
    // A fishing sound by its cue (data/audio/sounds.toml [fishing.*]). onYou: a jingle, not a place in the world
    auto fishCue = [&](const char* cue, glm::vec3 at, float gain = 1.0f, bool onYou = false) -> uint32_t {
        sound::PlayDesc d; d.pos = at; d.gain = gain; d.inWorld = !onYou;
        if (onYou) d.bus = sound::Bus::Interface;
        else d.pitch = 0.95f + 0.1f * (float)((fishSound * 7919u) % 97u) / 97.0f;
        return sound::gAudio.play(sound::gSfx.get(sfx::Kind::Fishing, cue, fishSound++), d);
    };
    // The reel turning: a loop, up while you hold it, gone when the fish is
    uint32_t reelSound = 0; float reelGain = 0.0f, dragWait = 0.0f; bool wasOnFish = false;
    auto reelTurns = [&](float dt) {
        const bool on = rod.reeling() && rod.reel.reeling && gState == GameState::Playing;
        reelGain += ((on ? 1.0f : 0.0f) - reelGain) * (1.0f - std::exp(-dt * 16.0f));
        if (on && !sound::gAudio.playing(reelSound)) {
            const sfx::Buffer& b = sound::gSfx.get(sfx::Kind::Fishing, "reel", 0);
            if (b.loop) { sound::PlayDesc d; d.pos = player.position; d.gain = 0.0f; reelSound = sound::gAudio.play(b, d); }
        }
        if (reelSound) {
            if ((!rod.reeling() || gState != GameState::Playing) && reelGain < 0.03f) { sound::gAudio.stop(reelSound); reelSound = 0; }
            else { sound::gAudio.setGain(reelSound, reelGain); sound::gAudio.setPos(reelSound, player.position + glm::vec3(0.0f, player.height * 0.6f, 0.0f)); }
        }
        // it gets out from under your arc while you pull: the drag runs
        dragWait = std::max(0.0f, dragWait - dt);
        if (on && wasOnFish && !rod.reel.inArc && dragWait <= 0.0f) { fishCue("drag", rodTip); dragWait = 3.0f; }
        wasOnFish = on && rod.reel.inArc;
    };
    // ── Resting by a fire (Eddie, 2026-12-12: "players hold interact to rest at a bonfire. While
    // sitting, this is where they get the option to roast fish") ──
    // Hold E on a bonfire or bed (game/PlayerInteraction.h): healed, it's where you come back (as
    // before), and the body sits down facing it (UAL2's GroundSit_Enter, then its idle loop), the
    // camera behind them; once sat, the Rest menu (ui/RestScreen.h: roast fish, get up). Leaving it,
    // being hit or dying stands them up (GroundSit_Exit). The body's clip is its activity clip, as
    // fishing's and the ATV's are.
    struct Rest { int phase = 0; float t = 0.0f; glm::vec3 face{ 0, 0, 1 }; bool wasThird = false; std::string where; bool fire = true; } rest;
    auto sitDown = [&](glm::vec3 at, const std::string& where, bool fire) {
        glm::vec3 d = at - player.position; d.y = 0.0f;
        rest.face = glm::length(d) > 0.01f ? glm::normalize(d) : player.facing;
        rest.phase = 1; rest.t = 0.0f; rest.where = where; rest.fire = fire;
        rest.wasThird = controller.thirdPersonWanted;
        controller.thirdPersonWanted = true;               // (see yourself sat by it)
        controller.seated = true;
        player.facing = rest.face;
        camera.setLook(glm::degrees(std::atan2(rest.face.z, rest.face.x)) + 35.0f, -24.0f);   // (from behind a shoulder, down at them and the fire)
    };
    auto standUp = [&]() { if (rest.phase == 1 || rest.phase == 2) { rest.phase = 3; rest.t = 0.0f; } };
    auto restFrame = [&](float dt) {
        if (!rest.phase) return;
        static int cIn = -2, cIdle = -2, cOut = -2;
        if (cIn == -2) { cIn = gAnims.find("GroundSit_Enter"); cIdle = gAnims.find("GroundSit_Idle_Loop"); cOut = gAnims.find("GroundSit_Exit"); }
        auto len = [&](int c) { return c >= 0 ? gAnims.info(c).duration : 0.5f; };
        rest.t += dt;
        if ((player.dead() || player.sinceHurt < 0.15f) && rest.phase != 3) {
            // hit or dead: up at once (no menu, no slow standing)
            rest.phase = 0; player.activityClip = -1; controller.seated = false; controller.thirdPersonWanted = rest.wasThird;
            if (gState == GameState::Rest || gState == GameState::Roast) {
                gState = GameState::Playing;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                camera.firstMouse = true;
                gInput.resetMouseDelta(window);
            }
            return;
        }
        int clip = -1; float at = 0.0f;
        if (rest.phase == 1) {
            clip = cIn; at = rest.t;
            if (rest.t >= len(cIn)) {
                rest.phase = 2; rest.t = 0.0f;
                restScreen.open(&player.activeInventory(), rest.where, rest.fire);
                restScreen.onEnter();
                gState = GameState::Rest;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
        }
        if (rest.phase == 2) { clip = cIdle; at = std::fmod(rest.t, std::max(0.1f, len(cIdle))); }
        if (rest.phase == 3) {
            clip = cOut; at = rest.t;
            if (rest.t >= len(cOut)) {
                rest.phase = 0; clip = -1;
                controller.seated = false;
                controller.thirdPersonWanted = rest.wasThird;
            }
        }
        player.activityClip = clip;
        player.activityTime = at;
        if (rest.phase) player.facing = rest.face;
    };
    auto fishingFrame = [&](float dt) {
        fishing::World w;
        w.water = [&](glm::ivec3 c) { return here->editor->typeAt(c) == BLOCK_WATER; };
        w.solid = [&](glm::ivec3 c) { return here->physics->solidAt(c.x, c.y, c.z); };
        w.kind  = fishWaterKind;
        w.spot  = fishSpot;
        w.night = SkyState::at(here->sim.day.time).night > 0.5f;
        // the stick: the controller's left stick, WASD, or the mouse
        glm::vec2 stick(0.0f);
        glm::vec2 padS = gInput.padMove();
        if (glm::length(padS) > 0.35f) stick = glm::vec2(padS.x, -padS.y);
        else {
            glm::vec2 k(0.0f);
            if (gInput.isHeld(InputAction::MoveForward)) k.y -= 1.0f;
            if (gInput.isHeld(InputAction::MoveBackward)) k.y += 1.0f;
            if (gInput.isHeld(InputAction::StrafeLeft)) k.x -= 1.0f;
            if (gInput.isHeld(InputAction::StrafeRight)) k.x += 1.0f;
            stick = glm::length(k) > 0.0f ? glm::normalize(k) : reelMouse;
        }
        // (the menu's buttons are the HUD's; the reel's button is use)
        const bool menus = talkingTo != 0 || portals.menuOpen;
        const bool press = !menus && (gInput.isPressed(InputAction::UseRight) || scriptUsePress);
        const bool hold  = !menus && (gInput.isHeld(InputAction::UseRight) || scriptUse > 0);
        scriptUsePress = false; if (scriptUse > 0) scriptUse--;
        rodTip = rodTipNow();
        rod.waitScale = player.lureWait();                   // (a lure on the rod: bites come sooner)
        player.baitScale(rod.rareScale);                     // (bait on the hook: rarer fish bite more)
        fishView.lureLine = player.lure ? gItems.get(player.lure).displayName + ": " + std::to_string(player.lureBites) + " bites left" : std::string();
        if (player.bait && player.activeInventory().count(player.bait) > 0)
            fishView.lureLine += (fishView.lureLine.empty() ? "" : "   ") + gItems.get(player.bait).displayName + ": " + std::to_string(player.activeInventory().count(player.bait));
        using E = fishing::Event;
        const E ev = rod.update(dt, press, hold, rodTip, camera.front, stick, w,
                                gSettings.fishingRelaxed != 0, gSettings.fishingEighths != 0);
        // the journal (game/Journal.h): a first catch or a record says so on the card
        auto logCatch = [&](const fishing::Catch* c, float size) -> std::string {
            if (!c) return {};
            journal::Journal copy;                                   // (on a server the server logs it: game/FishRequest.h)
            journal::Journal& j = remote ? (copy = player.journal) : player.journal;
            const journal::Journal::Logged l = j.log(*c, size, rod.spot.water);
            return l.first ? "  -  new in your journal!" : l.record ? "  -  your biggest yet!" : "";
        };
        auto give = [&](const fishing::Catch* c, bool fish) {
            if (c && remote) {
                // on a server: what's landed is the server's (game/FishRequest.h); the card is drawn here
                remote->request(fishreq::landed(*c, rod.bobber, rod.size, rod.spot.water));
                const uint16_t id = gItems.find(c->item);
                const std::string name = !c->name.empty() ? c->name : id ? gItems.get(id).displayName : std::string("something");
                fishView.cardGood = !c->monster();
                if (c->monster()) { fishView.cardTitle = "It's a " + name + "!"; fishView.cardLine = "and it's not happy" + logCatch(c, 0.0f); }
                else if (c->chest) { fishView.cardTitle = "Pulled up a " + (c->name.empty() ? std::string("Chest") : c->name); fishView.cardLine = "opening it..." + logCatch(c, 0.0f); }
                else if (fish) {
                    char line[96];
                    std::snprintf(line, sizeof(line), "%d in   %s", (int)std::round(rod.size), c->rarity.c_str());
                    fishView.cardTitle = "Caught a " + name; fishView.cardLine = line + logCatch(c, rod.size);
                } else { fishView.cardTitle = "Pulled up " + name; fishView.cardLine = "not a fish" + logCatch(c, 0.0f); }
                return;
            }
            if (c && c->monster()) {
                // a monster on the line (fish.toml [[monster]]): out of the water at you. Eddie,
                // 2026-12-08: "Having a small chance of fishing one of these guys up can be fun"
                const NpcType* t = gNpcTypes.find(c->npc);
                fishView.cardGood = false;
                if (!t || remote) {
                    fishView.cardTitle = "Something huge";
                    fishView.cardLine = "it snapped the line";
                    return;
                }
                const glm::vec3 from = rod.bobber + glm::vec3(0.0f, 1.0f, 0.0f);
                glm::vec3 to = player.position - from; to.y = 0.0f;
                const glm::vec3 dir = glm::length(to) > 1e-3f ? glm::normalize(to) : glm::vec3(0, 0, 1);
                if (here->sim.landMonster(c->npc, rod.bobber, player)) {
                    gParticles.burst("splash", rod.bobber, glm::vec3(0, 1, 0), 1.0f, 2.5f, 1.0f);
                    rumble::gRumble.kick(0.8f, 1.0f, 0.5f);
                }
                fishView.cardTitle = "It's a " + (c->name.empty() ? t->name : c->name) + "!";
                fishView.cardLine = "and it's not happy" + logCatch(c, 0.0f);
                return;
            }
            if (c && c->chest) {
                // a chest pulled up: its loot table into the pack
                const std::string name = c->name.empty() ? std::string("Chest") : c->name;
                fishView.cardGood = true;
                fishView.cardTitle = "Pulled up a " + name;
                std::string got;
                for (const auto& [item, count] : gLoot.roll(c->loot, (uint32_t)rod.rng())) {
                    const ItemDef& d = gItems.get(item);
                    const int left = player.activeInventory().add(item, count);
                    if (left > 0) say("no room for " + std::to_string(left) + " " + d.displayName + ": it sank again");
                    got += (got.empty() ? "" : ", ") + (count > 1 ? std::to_string(count) + " " : std::string()) + d.displayName;
                }
                fishView.cardLine = (got.empty() ? std::string("empty") : got) + logCatch(c, 0.0f);
                return;
            }
            uint16_t id = c ? gItems.find(c->item) : 0;
            const ItemDef& d = gItems.get(id);
            const std::string name = c && !c->name.empty() ? c->name : id ? d.displayName : std::string("something");
            if (id && player.activeInventory().add(id, 1) > 0) say("no room for the " + name + ": it slipped back in");
            fishView.cardGood = true;
            fishView.cardTitle = (fish ? "Caught a " : "Pulled up ") + name;
            if (fish) {
                char line[96];
                std::snprintf(line, sizeof(line), "%d in   %s", (int)std::round(rod.size), c ? c->rarity.c_str() : "");
                fishView.cardLine = line + logCatch(c, rod.size);
            } else fishView.cardLine = "not a fish" + logCatch(c, 0.0f);
        };
        switch (ev) {
        case E::Cast:    fishCue("cast", rodTip); fishCue("line", rodTip); break;
        case E::Land:    fishCue("plop", rod.bobber); break;
        case E::NothingHere: fishCue("plop", rod.bobber); say("nothing seems to bite here"); break;
        case E::Clunk:   say("it needs to land in water"); break;
        case E::Nibble:  fishCue("nibble", rod.bobber); rumble::gRumble.kick(0.05f, 0.15f, 0.08f); break;
        case E::Bite:    fishCue("bite", rod.bobber); rumble::gRumble.kick(0.5f, 0.9f, 0.35f);
                         gParticles.burst("splash", rod.bobber, glm::vec3(0, 1, 0), 1.0f, 1.0f, 1.0f);
                         if (remote) remote->request(fishreq::bite());                      // (on a server it does both)
                         else {
                             if (std::string worn = player.lureBite(); !worn.empty()) say(worn);   // (every bite wears the lure)
                             if (std::string used = player.baitBite(); !used.empty()) say(used);   // (and takes a bait)
                         }
                         break;
        case E::Missed:  fishCue("off", rod.bobber); say("it got off the hook"); break;
        case E::Hooked:  fishCue("hook", rodTip); rumble::gRumble.kick(0.3f, 0.5f, 0.2f); fishView.cardTitle.clear(); break;
        case E::Caught:
            if (rod.hooked && rod.hooked->monster()) fishCue("breach", rod.bobber);       // (its fight's its own music)
            else {
                const int r = rod.hooked ? fishing::Table::rarityIndex(*rod.hooked) : 0;
                fishCue("out", rod.bobber);
                fishCue(r >= 3 ? "legendary" : r == 2 || (rod.hooked && rod.hooked->chest) ? "rare" : "caught", player.position, 1.0f, true);
            }
            gParticles.burst("splash", rod.bobber, glm::vec3(0, 1, 0), 1.0f, 1.5f, 1.0f); rumble::gRumble.kick(0.4f, 0.6f, 0.3f); give(rod.hooked, true); break;
        case E::Junk:    if (rod.hooked && rod.hooked->monster()) fishCue("breach", rod.bobber); else fishCue("out", rod.bobber, 0.7f); give(rod.hooked, false); break;
        case E::Escaped: fishCue("snap", rodTip); fishCue("escaped", player.position, 1.0f, true); fishView.cardGood = false; fishView.cardTitle = "It got away"; fishView.cardLine = "the line went slack"; break;
        default: break;
        }
        // the body: the cast, waiting, reeling (UAL2's fishing clips)
        using P = fishing::Rod::Phase;
        static int cCast = -2, cWait = -2, cReel = -2, cFail = -2;
        if (cCast == -2) { cCast = gAnims.find("Fish_Cast"); cWait = gAnims.find("Fish_Cast_Idle_Loop"); cReel = gAnims.find("Fish_Reel"); cFail = gAnims.find("Fish_Reel_Failed"); }
        auto clipLen = [&](int c) { return c >= 0 ? gAnims.info(c).duration : 1.0f; };
        int clip = -1; float at = 0.0f;
        switch (rod.phase) {
        case P::Winding: clip = cCast; at = rod.wind * 0.6f; break;
        case P::Flying:  clip = cCast; at = std::min(clipLen(cCast), 0.6f + rod.t); break;
        case P::Waiting: case P::Bite: clip = cWait; at = std::fmod(rod.t, std::max(0.1f, clipLen(cWait))); break;
        case P::Reeling: clip = cReel; at = std::fmod(rod.t, std::max(0.1f, clipLen(cReel))); break;
        case P::Done:    clip = rod.caught ? cWait : cFail; at = rod.caught ? 0.0f : std::min(rod.t, clipLen(cFail)); break;
        default: break;
        }
        player.activityClip = clip;
        player.activityTime = at;
    };
    std::string joinedAddress, joinedName;     // the server joined (to join again after a portal: ClientWorld::travel)
    std::string remoteBox;                    // a chest open on a server (Msg::Container: its id, "b<id>" a body's pack), its items as last sent
    bool remoteBoxOpen = false;
    std::string remoteBoxSent;
    bool travelRejoin = false;
    uint64_t localUuid = player.uuid;         // this player's id off line
    float remoteTime = 0.0f;                  // ticks owed while a menu is open
    std::unordered_map<uint64_t, bool> puppetDown;
    std::unordered_map<std::string, std::string> itemForModel;   // held model → an item that shows it
    auto syncPuppetsOf = [&](ClientWorld& cw, GameSession& into, float dtFrame) {
        if (itemForModel.empty())
            for (uint16_t id : gItems.inCategory(IC_TOOL | IC_WEAPON | IC_SPELLBOOK | IC_SHIELD | IC_DEV)) {
                const ItemDef& d = gItems.get(id);
                if (!d.heldModel.empty() && !itemForModel.count(d.heldModel)) itemForModel[d.heldModel] = d.name;
            }
        auto& list = into.sim.npcs().all();
        list.erase(std::remove_if(list.begin(), list.end(), [&](auto& n) { return n->puppet && (!cw.bodies.count(n->uuid) || n->uuid == player.uuid); }), list.end());
        for (auto& [id, body] : cw.bodies) {
            if (id == player.uuid) continue;         // (you, seen by a watch connection: you're the body)
            Npc* n = into.sim.npcs().find(id);
            if (!n) {
                auto made = std::make_unique<Npc>();
                made->uuid = id;
                made->puppet = made->untouchable = true;
                made->typeId = body.info.type;
                made->type = gNpcTypes.find(body.info.type);
                if (made->type) made->animSet = gAnimSets.find(made->type->animSet);   // (a puppet: its kind's clips too)
                made->name = body.info.name;
                made->summoner = body.info.summoner;     // (a summons: on its summoner's side, for lock-on and its bar; the server keeps its time)
                made->appearance = body.look;
                if (made->appearance.scale != 1.0f) made->setScale(made->appearance.scale);   // a giant
                if (made->type) { made->faction = gFactions.find(made->type->faction); NpcManager::applyBody(*made, *made->type); }
                if (made->type && made->type->pack > 0)      // (its pack is the server's: this copy only holds what's sent, Msg::Container)
                    made->pack = Container(made->type->pack, std::string(), 0);
                n = made.get();
                list.push_back(std::move(made));
                puppetDown[id] = false;
            }
            if (!n->type) {                      // a player: what it wears can change
                n->wearing.clear();
                std::istringstream gs(body.info.gear);
                for (std::string w; gs >> w;) n->wearing.push_back(w);
            }
            proto::BodyState st;
            if (!cw.sample(id, st)) continue;
            using B = proto::BodyState;
            n->position = n->prevPosition = st.pos;
            n->velocity = st.vel;
            n->facing = st.facing;
            if (st.health < n->health) n->sinceHurt = 0.0f; else n->sinceHurt += dtFrame;
            n->health = st.health; n->maxHealth = st.maxHealth;
            n->grounded = st.flags & B::F_GROUNDED; n->crouching = st.flags & B::F_CROUCH;
            n->sprinting = st.flags & B::F_SPRINT;  n->flying = st.flags & B::F_FLY;
            n->guarding = st.flags & B::F_GUARD;
            if (n->viper) {}                          // (laid once what it's doing is known, below)
            else if (n->chain) Serpent::drag(*n->chain, st.pos + glm::vec3(0, 6, 0), st.facing);   // (its head where the server says, the line after it)
            if (into.sim.hasWorld()) into.sim.physicsRef().probeWater(*n);    // (swimming: its clips and foam, from the water here)
            n->move = (Human::Move)st.move; n->moveTimer = st.moveTimer;
            // a reaction shown here (set from the server's hit events, below)
            n->reactAge += dtFrame;
            n->exposed = std::max(0.0f, n->exposed - dtFrame);
            if (n->hitstun > 0.0f && (n->hitstun -= dtFrame) <= 0.0f) { n->hitstun = 0.0f; n->react = React::None; }
            auto im = itemForModel.find(st.held);
            n->weaponItem = im == itemForModel.end() ? std::string() : im->second;
            n->offModel = st.off;                // the left hand (a shield: its guard pose)
            {
                auto om = itemForModel.find(st.off);
                n->guardStyle.shield = om != itemForModel.end() && gItems.get(gItems.find(om->second)).shield;
            }
            const AttackDef* ad = st.attack.empty() ? nullptr : gMovesets.attack(st.attack);
            n->puppetSwing = (st.flags & B::F_SWING) ? st.swingT : -1.0f;
            n->attack = AttackState();
            if (ad) {
                n->attack.kind = (st.flags & B::F_CAST) ? AttackKind::Cast : AttackKind::Light;   // (a cast: its cast clip)
                n->attack.d = ad; n->attack.t = st.attackT; n->attack.dir = st.attackDir; n->attack.focus = st.attackFocus;
            }
            // a monster's swing (its clip: npcs.toml swings) and a hopper's lunge, as the server has them
            n->swing = (st.flags & B::F_MON_SWING) ? (int)st.monSwing : -1;
            n->swingT = st.monSwingT;
            n->hop.lunging = st.flags & B::F_LUNGE;
            n->shownFight = st.flags & B::F_COMBAT;
            if (n->viper) into.sim.layViper(*n, std::min(dtFrame, 0.05f));
            // knocked down or dead: it falls here too (for looks; the server decides what's hit)
            bool down = st.flags & (B::F_DEAD | B::F_LIMP);
            if (down && !puppetDown[id]) {
                n->ragdoll.stayDown = st.flags & B::F_DEAD;
                n->hit(n->bodyPoint(0.6f), -n->facing * 46.0f * n->mass);
            } else if (!down && puppetDown[id]) {
                n->ragdoll.stayDown = false;
                if (n->ragdoll.isLimp()) n->ragdoll.reset();
            }
            puppetDown[id] = down;
        }
    };
    auto syncPuppets = [&](float dtFrame) { if (remote) syncPuppetsOf(*remote, *here, dtFrame); };

    // ── The far sides of a server's portals ───────────────
    // Each seamless link out of this world (RealmState's links) has its
    // far world watched by a second connection (ClientWorld::watch) into
    // a copy of that world here ("srv:<its name>", in worlds), streamed
    // round the far end like single player's far sides, its bodies as
    // puppets. The links themselves are only drawn (viewOnly): the server
    // moves the body through.
    struct Watch {
        std::unique_ptr<ClientWorld> cw;
        GameSession* s = nullptr;
        std::thread worker;                       // (its generator, built off the main thread)
        std::atomic<bool> building{ false };
    };
    std::map<std::string, std::unique_ptr<Watch>> watches;    // by the server's world name
    // The columns a server has changed come from it, not from the seed: which they are, asked of the
    // connection that fills this streamer's world (it outlives the streamer, and may stop being 'remote')
    auto serversColumns = [](WorldStreamer& to, ClientWorld* from) {
        to.skipLoad = [from](int cx, int cz) { return from->isModified(cx, cz); };
    };
    std::function<void(const std::string&)> endWalkFn;         // (a way into another game's server, closed: endWalk below)
    std::function<bool(const Simulation::Transfer&)> crossHomeFn;   // (through a server's gate home: crossHome below)
    realm::Realm homeRealm;                                    // our home save's realm while we're on a server (the way home)
    std::unique_ptr<ClientWorld> menuLister;                   // the main menu's character Join page: a server's worlds asked for
    std::string menuListAddr;
    float menuListWait = 0.0f;
    auto dropWatch = [&](const std::string& world) {
        auto it = watches.find(world);
        if (it == watches.end()) return;
        Watch& w = *it->second;
        if (w.worker.joinable()) w.worker.join();
        if (w.cw) { w.cw->leave(); w.cw->receive(); }
        if (dropFarStreamer) dropFarStreamer("srv:" + world);
        if (w.s) {
            for (auto& n : w.s->sim.npcs().all()) puppetDown.erase(n->uuid);
            if (w.s == &worlds.lobby()) w.s->close();          // (the world you came from, after a seamless swap)
            else worlds.close(w.s, false);
        }
        watches.erase(it);
    };
    auto dropWatches = [&]() { while (!watches.empty()) dropWatch(watches.begin()->first); };
    // Through a portal into a watched world (the server's name for it):
    // the body moves into our copy of it, and the two connections swap
    // (the watch one is yours now, this one watches the world left).
    // fromServer: the server's Swap came first (the camera moves too);
    // else the game saw you cross itself and the server's word follows
    // (pendingCross: if it doesn't come, join again)
    struct PendingCross { bool active = false; float waited = 0.0f; } pendingCross;
    std::function<bool(const std::string&, const Simulation::Transfer&, bool)> crossIntoWatched;
    // One tick on a server: this tick's input goes out, the local
    // simulation predicts it, the fallen bodies' ragdolls move
    // the server's ground effects (Msg::Ground): each one left is copied into our world (drawn by its age, never
    // hitting: Simulation::mirror), each one gone off becomes the event that draws its bolt, shakes and sounds
    auto takeServerGrounds = [&](std::vector<SimEvent>* out) {
        for (const proto::GroundMsg& g : remote->grounds) {
            const int di = gGroundEffects.indexOf(g.id);
            const ground::Def* gd = gGroundEffects.at(di);
            if (!gd) continue;                                 // (one this game doesn't know: an older data folder)
            if (g.what == 0) here->sim.mirrorGround(g.id, g.owner, g.at, g.dir, g.power, g.delay, g.pips);
            else here->sim.groundActedThere(di, g.at);         // (one that ends when it acts, a rune set off: its copy goes)
            if (!out) continue;
            SimEvent e;
            e.kind = g.what == 0 ? SimEvent::Kind::Quake : SimEvent::Kind::GroundActed;
            e.a = g.owner; e.at = g.at; e.dir = g.dir; e.ground = di; e.delay = g.delay;
            e.amount = g.what == 0 ? gd->growTo : g.amount;
            e.count = g.what == 0 ? g.pips : g.count;
            out->push_back(e);
        }
        remote->grounds.clear();
    };
    // the server's spells and projectiles (Msg::Spell): copies that fly and stand but reach nobody
    // (SpellSystem::show, Simulation::mirrorShot; yours are already here, predicted), gone when the server
    // says; and every spell's flash, as the event that draws its particles and plays its sound
    auto takeServerSpells = [&](std::vector<SimEvent>* out) {
        SpellSystem& ss = here->sim.spells();
        for (const proto::SpellMsg& m : remote->spells) {
            using M = proto::SpellMsg;
            if (m.what == M::Shot) { if (m.owner != player.uuid) here->sim.mirrorShot(m.num, m.owner, m.id, m.drop.empty() ? 0 : gItems.find(m.drop), m.from, m.dir, m.gravity, m.range); continue; }
            if (m.what == M::ShotGone) { here->sim.shotGone(m.num, m.owner, m.at); continue; }
            const spell::Def* d = gSpells.find(m.id);
            if (!d) continue;                                  // (one this game doesn't know: an older data folder)
            if (m.what == M::Cast) { if (m.owner != player.uuid || m.child) ss.show(*d, m.owner, m.from, m.dir, m.at, m.power, m.num); continue; }
            if (m.what == M::Gone) { ss.gone(*d, m.owner, m.num, m.at); continue; }
            // a flash; an aura on or off on someone else (yours is predicted here)
            if (m.owner != player.uuid && (m.stage == SpellSystem::AuraOn || m.stage == SpellSystem::AuraOff))
                if (Npc* n = here->sim.npcs().find(m.owner); n && n->puppet) n->aura = m.stage == SpellSystem::AuraOn ? d : nullptr;
            if (!out) continue;
            SimEvent e;
            e.kind = SimEvent::Kind::Spell; e.spell = d->index; e.stage = m.stage; e.at = m.at; e.dir = m.dir; e.a = m.owner; e.b = m.b;
            out->push_back(e);
        }
        remote->spells.clear();
    };
    auto remoteTick = [&](const HumanIntent& in) {
        if (!remote->groundReady()) return;      // wait with the server until the ground is here
        player.aimPitch = aimPitchOf(player, camera);
        remote->sendInput(in, player.facing, player.aimPitch);
        here->sim.setIntent(player.uuid, in);
        { const auto t0 = std::chrono::steady_clock::now(); here->sim.step(PHYSICS_STEP); tSimMs += msSince(t0); }
        remote->afterPrediction();
        for (auto& n : here->sim.npcs().all()) if (n->puppet && here->physics) here->physics->stepRagdoll(*n, PHYSICS_STEP);
        // through a server's portal, as the game sees it: crossed at once (no
        // flash of the world behind the gate while the server's word comes);
        // the server, with the same inputs, moves the body the same way
        for (const Simulation::Transfer& t : here->sim.takeTransfers()) {
            if (t.id != player.uuid) continue;
            if (t.world.rfind("srv:", 0) == 0) crossIntoWatched(t.world.substr(4), t, false);
            else if (crossHomeFn && crossHomeFn(t)) return;   // (through the server's gate home: ours alone)
        }
    };

    // ── Save everything ───────────────────────────────────
    // Edited chunks (only those — untouched terrain is
    // rebuilt from the seed and comes out identical) and the
    // player file: position, view, mode, health, both
    // inventories, dev tool settings.
    //   Single player trusts itself: every save is committed
    //   (server/SaveStaging.h), the player file and the far
    //   view's memory going in with the rest.
    // the player, written out (player.dat; and carried on a trip)
    auto writePlayer = [&](std::ostream& out) {
        player.write(out);
        build.write(out);
        out << "look=" << camera.yaw << " " << camera.pitch << "\n";
        out << "thirdperson=" << (controller.thirdPersonWanted ? 1 : 0) << "\n";
        dev.write(out);
    };
    // The player belongs to the realm (world/Realm.h): in an instance
    // their file still goes in the main world's folder, marked away
    // (opened again from the menu, they come out at its gate)
    // The character's own file and where it is in this realm (players/<name>.dat in the main world's
    // folder; away=1 inside an instance: opened again, it's straight back in)
    auto saveCharacter = [&](bool away) {
        if (playingAs.empty() || (remote && !carrying)) return;
        std::ostringstream out;
        writePlayer(out);
        if (away) out << "away=1\n";
        std::string mine, place;
        characters::split(out.str(), mine, place);
        if (remote) {
            // on a server: what it carries as the server has it (its snapshots: pack, bank, journal,
            // meals); the dev inventory isn't a server's, so it's kept as it was. Where it stands there
            // is the server's to keep
            std::string kept, fresh;
            characters::readLines(characters::load(playingAs), [&](const std::string& k, const std::string& v) { if (k.rfind("dev.", 0) == 0) kept += k + "=" + v + "\n"; });
            characters::readLines(mine, [&](const std::string& k, const std::string& v) { if (k.rfind("dev.", 0) != 0) fresh += k + "=" + v + "\n"; });
            mine = fresh + kept;
        }
        if (!characters::save(playingAs, mine)) std::cerr << "couldn't save the character " << playingAs << "\n";
        if (!remote) { characters::writeFile(characters::placeFile(portals.realm.folder(), playingAs), place); characters::setLastWorld(playingAs, portals.realm.main, portals.realm.dev); }
    };
    auto saveWorld = [&]() {
        if (remote) saveCharacter(false);          // (ours, as the server has it: game/Characters.h)
        if (!here->world || remote) return;        // a server's world is the server's to save
        const bool away = portals.inInstance();
        here->save(true, [&](const std::string& stage) {
            memory.save(stage + "/lowres.dat");
            if (skyFar) skyFar->save(stage + "/skyfar.dat");
            if (away || !playingAs.empty()) return;
            std::ofstream out(stage + "/player.dat");    // (a World Generator world's own player: in the world, as always)
            writePlayer(out);
        });
        if (playingAs.empty() && away) {
            std::ofstream out(portals.realm.folder() + "/player.dat");
            writePlayer(out);
            out << "away=1\n";
        }
        saveCharacter(away);                       // (a character's own file: game/Characters.h)
        portals.realm.save();
        worlds.saveAll(true, here);                // every other world open (the one the player came from …)
        autosaveTimer = 0.0f;
        say("world saved");
    };

    // Every other world streamed for a portal goes (a world opened or left
    // the old way: everything starts again)
    auto dropFarStreamers = [&]() {
        for (auto& [name, fs] : farStreamers) if (GameSession* w = worlds.get(name)) worlds.setStreamed(w, false);
        farStreamers.clear();
        farKept.clear();
    };

    // A frame of a loading screen: a title, a line, a bar (under 0: none)
    auto loadScreen = [&](const std::string& title, const std::string& line, float bar) {
        glfwPollEvents();
        gRenderer->beginFrame();
        UIRenderer* ui = gRenderer->getUIRenderer();
        const auto& theme = gResourcePacks.getTheme();
        float sw = (float)ui->getWidth(), sh = (float)ui->getHeight();
        ui->begin();
        ui->drawRect(0, 0, sw, sh, theme.bg);
        ui->drawTextCentered(title, 0, sh * 0.5f - 60, sw, 30, theme.title, 3);
        ui->drawTextCentered(line, 0, sh * 0.5f - 18, sw, 20, theme.textDim, 2);
        if (bar >= 0.0f) {
            float bw = std::min(520.0f, sw - 80.0f), bx = (sw - bw) * 0.5f, by = sh * 0.5f + 20;
            ui->drawRect(bx, by, bw, 14, theme.inputBg);
            ui->drawRect(bx, by, bw * std::clamp(bar, 0.0f, 1.0f), 14, theme.accent);
            ui->drawBorder(bx, by, bw, 14, theme.border, 1.0f);
        }
        ui->end();
        gRenderer->endFrame();
        glfwSwapBuffers(window);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    };

    // ── Our own world opened to LAN (server/LanHost.h) ────
    // The server's told to stop, and waited for: it saves the world. Then where we were goes back into
    // the files single player reads
    LanHost lan;
    std::string lanAt;                              // the address friends type
    auto lanLine = [&]() {                          // the pause menu's line: the address, and who's come
        if (!lan.on() || !remote) return std::string();
        std::set<std::string> who;
        for (const auto& b : remote->bodies) if (b.second.info.kind == 0) who.insert(b.second.info.name);
        return "LAN: " + lanAt + (who.empty() ? std::string() : "   " + std::to_string(who.size()) + (who.size() == 1 ? " friend near" : " friends near"));
    };
    auto lanStop = [&]() {
        lan.askStop();
        const auto t0 = std::chrono::steady_clock::now();
        while (!lan.gone() && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(120)) loadScreen("Closing LAN", "saving the world", -1.0f);
        if (!lan.gone()) { std::cerr << "LAN: the server didn't stop in two minutes; ended\n"; lan.process().kill(); lan.process().wait(5.0f); }
        lan.finish();
        pauseMenu.setLan("");
        std::cout << "LAN closed: " << lan.world() << "\n";
    };

    // Leave the world: save (unless told not to: a dev world
    // left without saving), then tear everything down.
    // Streamer first: it stops the worker threads and frees
    // the GPU meshes before the world goes away.
    auto leaveWorld = [&](bool save) {
        if (endWalkFn) endWalkFn("");
        mp3View.hide();
        music::gMusic.unpair();
        pendingKit = false;
        pendingVillage = false;
        lockOn.clear();
        gParticles.clear(); elements.clear();
        rumble::gRumble.stop();
        trails.clear(); popups.clear(); gCamShake.clear();
        if (save) saveWorld();
        else if (remote) saveCharacter(false);      // (leaving a server: our character as it has it, saved or not)
        if (remote && lan.on()) { std::ostringstream me; writePlayer(me); lan.left(me.str()); }   // (hosting: as the server had us)
        if (remote && carrying && !lan.on()) {
            // (Eddie: "Quiting from a server ... should load the player at the starter Island bonfire")
            const std::string home = characters::homeWorld(playingAs);
            characters::setLastWorld(playingAs, home, false);
            realm::Realm r; if (r.load(home, false) && !r.here.empty()) { r.here.clear(); r.save(); }
        }
        if (remote) remote->leave();
        dropFarStreamers();
        streamer.reset();
        farView.reset();
        skyFar.reset();
        dev.attach(nullptr);
        hands.wood = nullptr; hands.ground = nullptr;
        hands.farms = nullptr;
        hands.remote = nullptr;
        cookScreen.send = roastScreen.send = nullptr;
        marketScreen.send = bankScreen.send = tradeScreen.send = nullptr;
        dev.send = nullptr;
        dropWoodMeshes();
        npcBodies.clear();
        if (remote) {
            dropWatches();
            worlds.lobby().nameRemote("");
            remote->receive();               // lets the goodbye out
            remote.reset();
            puppetDown.clear();
            player.riding = 0; player.rideSpeed = 0.0f; player.rideSide = 0;   // (a server's ATV stays there)
            player.uuid = localUuid;
            pauseMenu.setRemote(false);
            carrying = false;
        }
        // every world closes (saved above); the player waits in the lobby
        if (here != &worlds.lobby()) {
            Worlds::move(player.uuid, *here, worlds.lobby());
            here = &worlds.lobby();
        }
        here->close();
        worlds.closeAll(false);
        if (lan.on()) lanStop();
    };

    // Switch the player to another game mode. The body is
    // put wherever the camera is, so you can fly somewhere
    // as a spectator and drop in to play from there.
    auto changeMode = [&](GameMode mode) {
        player.setMode(mode);
        bodyToCamera();
        std::cout << "Game mode: "
                  << player.rules().name << "\n";
    };

    // The sky world's distant islands (render/SkyFarView.h): each
    // block's colour from afar, whether it fills a cell, whether it glows
    auto makeSkyFar = [&](const std::string& savedAt) {
        auto looks = std::make_shared<SkyFarView::LookTable>(blockTable->blocks.size());
        for (size_t id = 1; id < blockTable->blocks.size() && id < gRegistry.size(); id++) {
            const BlockRenderInfo& info = blockTable->get((uint16_t)id);
            const VoxelTypeDef& d = gRegistry.get((uint16_t)id);
            SkyFarView::BlockLook& L = (*looks)[id];
            L.color = glr->tileAverage(info.tileX[FACE_TOP], info.tileY[FACE_TOP]);
            L.kind = d.isFluid() ? 2 : (d.isPlant() || d.sprite || d.opacity == VoxelOpacity::None) ? 0 : 1;
            if (d.name == "sky_wall" && gSettings.skyWalls == 1) L.kind = 0;   // (drawn as the sky: nothing from afar)
            L.glow = d.glows() && L.kind == 1;
        }
        if (here->corruption.pocket)                          // (a pocket's lawn: as paint.glsl grassAt turns its grass)
            if (const realm::DungeonKind& pk = realm::gDungeonKinds.pocket(here->corruption.kind); pk.lawn)
                for (const char* g : { "grass", "dry_grass" })
                    if (const uint16_t id = gRegistry.getIDByName(g); id && id < looks->size())
                        (*looks)[id].color = glm::u8vec3(glm::mix(pk.lawnBase, pk.lawnTip, 0.45f) * 255.0f);
        skyFar = std::make_unique<SkyFarView>(*here->gen, here->world->sizeX(), here->world->sizeZ(), looks);
        skyFar->load(savedAt);
        skyFar->setMode(gSettings.skyFarView);
        skyFar->setSmooth(gSettings.skyFarShape == 1);
        if (!skyFar->initGL()) { std::cerr << "Sky far view shaders failed to load\n"; skyFar.reset(); }
    };
    // The distant view of the focused world, coloured with each block's
    // average atlas colour (render/FarTerrain.h)
    auto makeFarView = [&]() {
        // the sky world's islands float: a height map can't draw them
        // (its own far view: render/SkyFarView.h)
        if (dynamic_cast<const SkyGenerator*>(here->gen.get())) { farView.reset(); makeSkyFar(here->info.getWorldPath() + "/skyfar.dat"); return; }
        // a corrupted pocket (world/Corruption.h) floats too, and all of it is near: no far view (a height map
        // drew its island as a blob with walls hanging to the world's floor)
        // ... unless it has a far island (worldgen/PocketCourse.h): then the sky world's far view, which draws what floats
        if (dynamic_cast<const PocketGenerator*>(here->gen.get())) { farView.reset(); if (here->course()) makeSkyFar(here->info.getWorldPath() + "/skyfar.dat"); return; }
        auto colors = std::make_shared<FarTerrain::ColorTable>(blockTable->blocks.size());
        for (size_t id = 0; id < blockTable->blocks.size(); id++) {
            const BlockRenderInfo& info = blockTable->get((uint16_t)id);
            (*colors)[id] = glr->tileAverage(info.tileX[FACE_TOP], info.tileY[FACE_TOP]);
        }
        farView = std::make_unique<FarTerrain>(*here->gen, here->world->sizeX(), here->world->sizeZ(), colors);
        if (!farView->initGL()) {
            std::cerr << "Distant terrain shaders failed to load\n";
            farView.reset();
        }
    };

    // ── Open a world (new or saved) ───────────────────────
    //   mode — default mode for a new world; a saved world
    //          uses the one stored in its file
    // Returns immediately. Nothing is generated here — the
    // streamer brings chunks in on background threads, so the
    // window never freezes however big the world is.
    bool newLandPlants = true;     // the next new world's plants on dry land (WorldSaveManager getLandPlants): read before its generator is built
    auto enterWorld = [&](bool isNew,
                          const std::string& name,
                          uint64_t seed,
                          GameMode mode,
                          WorldType type,
                          int size,
                          int biome = -1,
                          TerrainStyle terrain = TerrainStyle::GuidedRivers,
                          const WorldGenParams& genParams = WorldGenParams(),
                          const FlatOptions& flat = FlatOptions(),
                          bool devWorld = false) {     // in devworlds/
        if (!isNew && LanHost::recover(name, devWorld)) say("This world was open to LAN when the game stopped: everything's back as the server saved it.");
        dropFarStreamers();
        streamer.reset();
        farView.reset();
        skyFar.reset();
        // From the menu every world is closed (leaveWorld); on a trip
        // the one being left keeps running (server/Worlds.h), and the
        // one going to may already be open (its gate watched)
        GameSession* target = nullptr;
        if (isNew) {
            std::cout << "Creating world: " << name
                      << " seed=" << seed << "\n";
            target = worlds.create(name, seed, mode, type, size, biome, terrain, genParams, flat, devWorld);
        } else {
            std::cout << "Loading world: " << name << (devWorld ? " (dev world)" : "") << "\n";
            target = worlds.begin(name, devWorld);
        }
        if (!target) { say("couldn't open " + name); target = &worlds.lobby(); }
        if (!isNew) {
            if (!target->recovered.empty()) say(target->recovered);
            seed = target->info.getSeed();
            mode = target->info.getDefaultMode();
            type = target->info.getWorldType();
        }
        // the player goes with it
        if (target != here) {
            Worlds::move(player.uuid, *here, *target);
            here = target;
        }
        worlds.setFocus(here);
        portalGun = PortalGun();               // (its ends belong to the world it was used in)
        controller.tripsSeen = player.portalTrips;
        const bool ready = here->open();       // already running (a trip back): no generator, no attach

        hud.devWorld = here->info.isDevWorld();
        // opened from the menu: it's a main world, the realm's root
        if (!travelling) {
            portals.leaveRemote(); portals.realm.load(name, devWorld); portals.travel = PortalDirector::Travel(); portals.menuOpen = false;
            worlds.pin(here);                  // the realm's main world stays open
        }

        // World size first: the chunk grid and streamer are
        // built for it
        size = here->info.getWorldSize();
        std::cout << worldTypeName(type) << " world, " << size << " x "
                  << size << " chunks\n";

        // The generator. Island ground is baked with erosion
        // (a few seconds the first time, then read from the world
        // folder), so it's built on a worker thread while a
        // progress screen keeps the window alive
        if (isNew && !newLandPlants) here->info.setLandPlants(false);
        newLandPlants = true;
        if (!ready) {
            const bool baking = worldTypeShaped(type) && here->info.getTerrainStyle() != TerrainStyle::NoErosion;
            gBakeProgress = 0.0f; gBakeStage = 0;
            std::atomic<bool> done{ false };
            std::thread worker([&] {
                here->buildGenerator();
                done = true;
            });
            while (baking && !done) {
                glfwPollEvents();
                gRenderer->beginFrame();
                UIRenderer* ui = gRenderer->getUIRenderer();
                const auto& theme = gResourcePacks.getTheme();
                float sw = (float)ui->getWidth(), sh = (float)ui->getHeight();
                ui->begin();
                ui->drawRect(0, 0, sw, sh, theme.bg);
                ui->drawTextCentered("Shaping the land", 0, sh * 0.5f - 60, sw, 30, theme.title, 3);
                ui->drawTextCentered(bakeStageName(gBakeStage), 0, sh * 0.5f - 18, sw, 20, theme.textDim, 2);
                float bw = std::min(520.0f, sw - 80.0f), bx = (sw - bw) * 0.5f, by = sh * 0.5f + 20;
                ui->drawRect(bx, by, bw, 14, theme.inputBg);
                ui->drawRect(bx, by, bw * std::clamp(gBakeProgress.load(), 0.0f, 1.0f), 14, theme.accent);
                ui->drawBorder(bx, by, bw, 14, theme.border, 1.0f);
                ui->end();
                gRenderer->endFrame();
                glfwSwapBuffers(window);
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
            }
            worker.join();
        }
        // The rest of the world from its folder: voxels' home,
        // physics, structures, containers, logs, NPCs, the clock
        if (!ready) here->attach();

        // Chunks come in around the camera (a chunk the player
        // edited is read from the save folder, everything else is
        // rebuilt from the seed: GameSession::chunkSource)
        streamer = std::make_unique<WorldStreamer>(
            *here->world, here->chunkSource(), blockTable, lightTable(here), gSettings.loadThreadCount());
        {   // where rivers run (the generator knows; the water moves that way)
            const TerrainGenerator* g = here->gen.get();
            streamer->flowAt = [g](int x, int z) { return g->flowAt(x, z); };
            streamer->treesAt = [g](int cx, int cz) { auto t = std::make_shared<trees::Places>(); g->treesNear(cx * VOXEL_DIM - 2, cz * VOXEL_DIM - 2, cx * VOXEL_DIM + VOXEL_DIM + 1, cz * VOXEL_DIM + VOXEL_DIM + 1, *t); return std::shared_ptr<const trees::Places>(t); };
        }
        memory = WorldMemory();
        memory.load(here->info.getWorldPath() + "/lowres.dat");
        memorySeen = 0;

        // The distant view, coloured with each block's
        // average atlas colour
        makeFarView();

        dropWoodMeshes();
        hands.wood = here->wood.get(); hands.ground = here->ground.get();
        hands.chests = &here->chests;
        hands.farms = here->farms.get();
        build.reset();
        dev.resetForNewWorld();
        dev.attach(here->editor.get());
        hands.clearTarget();
        autosaveTimer = 0.0f;

        // Spawn point. A spectator
        // starts high enough to clear the tallest tree
        // (about 85 voxels); a body starts just above the
        // ground and drops onto it once the chunk arrives.
        // The world type decides where players appear (the
        // island's spawn marker; the classic world's centre)
        glm::ivec3 sp = here->gen->spawnPoint(here->world->sizeX(), here->world->sizeZ());
        int spawnX = sp.x, spawnZ = sp.z, ground = sp.y;

        player.resetForNewWorld();
        player.appearance = loadDefaultCharacter();   // a saved player overrides it below
        playerBody->resetAnimation();
        player.spawnPoint = glm::vec3(
            (float)spawnX, (float)ground, (float)spawnZ);
        player.spawnChosen = false;                 // (a saved one is read below)
        camera = Camera();
        controller.thirdPersonWanted = false;

        // A returning player picks up exactly where they
        // left off: position, view, mode and inventories.
        // A new player starts at the spawn in the world's
        // default mode.
        float lookYaw = camera.yaw, lookPitch = camera.pitch;
        bool away = false;                   // saved inside an instance: out at the gate
        std::string kitPending;              // a new character's kit, given on its first arrival
        auto readPlayer = [&](const std::string& key, const std::string& value) {
            if (key == "look")
                std::sscanf(value.c_str(), "%f %f", &lookYaw, &lookPitch);
            else if (key == "thirdperson")
                controller.thirdPersonWanted = (value == "1");
            else if (key == "away")
                away = value == "1";
            else if (!player.read(key, value) && !build.read(key, value))
                dev.read(key, value);
        };
        bool returning;
        if (travelling) {
            // a trip: the same player, as they were a moment ago
            std::istringstream in(travelKeep);
            for (std::string line; std::getline(in, line);) {
                size_t eq = line.find('=');
                if (eq != std::string::npos) readPlayer(line.substr(0, eq), line.substr(eq + 1));
            }
            returning = true;
        } else {
            // Who plays it (Eddie, 2026-12-20: "The selected character should always load into it's starter
            // Island world. The other worlds should use the world specific character unless we use a dev
            // tool to select a different character"): a World Generator world's own player, in its
            // player.dat (new: its world type's kit, kits.toml [world]); else a character (game/Characters.h):
            // everything it carries, then where it is in this world
            if (playingAs.empty()) {
                returning = !isNew && here->info.loadPlayer(readPlayer);
                if (!returning) kitPending = gKits.nameFor(worldTypeKey(type));
            } else {
            if (!characters::exists(playingAs)) {
                std::ostringstream look;
                loadDefaultCharacter().write(look);
                characters::create(playingAs, look.str(), gKits.nameFor(worldTypeKey(type)));
            }
            characters::readLines(characters::load(playingAs), [&](const std::string& k, const std::string& v) {
                if (k == "kit_pending") kitPending = v;
                else if (k == "new_character") {}             // (from before 2026-12-23: made, its look chosen on arrival)
                else readPlayer(k, v);
            });
            const std::string place = characters::loadPlace(portals.realm.folder(), playingAs);
            characters::readLines(place, readPlayer);
            returning = !isNew && !place.empty();
            }
            if (backFromServer) { backFromServer = false; away = true; portals.realm.here.clear(); }   // (home from a server: out at the gate)
            if (!kitPending.empty()) {
                // its kit, once (kits.toml; Eddie: "We need a starter kit")
                Kits::give(player.inventory, gKits.kit(kitPending), true, &player.kit);
                Kits::give(player.devInventory, gKits.dev, false);
                say("you start with the " + kitPending + " kit");
            }
            std::cout << "playing as " << (playingAs.empty() ? std::string("this world's own player") : playingAs) << (kitPending.empty() ? "" : " (new)") << "\n";
        }
        player.inventory.finishLoad();
        player.devInventory.finishLoad();

        if (!travelling && !away) portals.realm.here.clear();    // opened from the menu: in the main world
        // saved inside an instance that's still open: straight back in, where they stood (resume below)
        const std::string awayIn = !travelling && away && portals.realm.find(portals.realm.here) ? portals.realm.here : std::string();
        const glm::vec3 awayPos = player.position;
        const float awayYaw = lookYaw;
        if (returning) {
            mode = player.mode;
            if (travelling || away) {
                // through a gate: in front of the far one, facing out
                glm::vec3 f(0, 0, 1);
                if (away) { portals.travel = PortalDirector::Travel(); portals.travel.here = ""; }
                const bool cameThrough = travelling && !portals.travel.toSaved;   // (not a saved game, not a respawn)
                player.position = portals.arrival(*here, f) + glm::vec3(0.0f, 0.5f, 0.0f);
                player.velocity = glm::vec3(0.0f);
                player.facing = f;
                if (cameThrough) player.respawnAt.portal = { here->name(), player.position, "", false };   // (game/Respawn.h)
                lookYaw = glm::degrees(std::atan2(f.z, f.x));
                lookPitch = 0.0f;
                if (away && awayIn.empty()) { portals.travel = PortalDirector::Travel(); say("back through the gate"); }
            }
            camera.position = player.position +
                glm::vec3(0.0f, Human::eyeStand, 0.0f);
            camera.setLook(lookYaw, lookPitch);
            if (!travelling && !away) say("welcome back");
            if (!awayIn.empty()) {
                if (const realm::Instance* in = portals.realm.find(awayIn)) {
                    const float yr = glm::radians(awayYaw);
                    portals.resume(*in, awayPos, glm::vec3(std::cos(yr), 0.0f, std::sin(yr)));
                    fade = 1.0f; fadePhase = 1;            // (dark from the start: the main world isn't shown)
                    say("back in the " + portals.nameOf(*in) + " (" + portals.realm.leftText(*in) + (portals.realm.kept(*in) ? ")" : " left)"));
                }
            }
        } else {
            float above = rulesFor(mode, false).hasBody
                        ? Human::eyeStand + 3.0f : 105.0f;
            camera.position = glm::vec3(
                (float)spawnX, (float)ground + above, (float)spawnZ);
            // (the kit is the character's, given once when it was made: game/Characters.h)
        }
        changeMode(mode);

        gState = GameState::Playing;
        if (!kitPending.empty() && !playingAs.empty()) saveCharacter(false);    // (the kit's given: never twice, whatever happens next)
        portals.serverArmed = false;                      // (arrived, maybe in front of a gate onto a server: step out first)
        // Capture the cursor first, then reset the mouse
        // delta, so the camera does not jump on the first frame
        glfwSetInputMode(window, GLFW_CURSOR,
                         GLFW_CURSOR_DISABLED);
        camera.firstMouse = true;
        gInput.resetMouseDelta(window);

        std::cout << "World streaming on "
                  << streamer->workerCount()
                  << " worker thread(s)\n";
    };

    // Choose Character's Play (and the script's `play`): the character to its own Starter fish island
    auto playCharacter = [&](const std::string& name, bool made) {
        // Choose Character: to its own Starter fish island (made the first time)
        playingAs = name;
        characters::remember(name);                    // (the last played: at the top of Choose Character)
        if (made && !characters::exists(playingAs)) {
            std::ostringstream look;
            loadDefaultCharacter().write(look);
            characters::create(playingAs, look.str(), gKits.nameFor(worldTypeKey(WorldType::Starter)));
        }
        const std::string home = characters::homeWorld(playingAs);
        if (std::filesystem::exists(std::string(WorldSaveManager::rootFor(false)) + "/" + home + "/world.vxrp"))
            enterWorld(false, home, 0, GameMode::Survival, WorldType::Classic, 0);
        else {
            uint64_t seed = 1469598103934665603ull;
            for (char ch : playingAs) { seed ^= (uint8_t)ch; seed *= 1099511628211ull; }
            enterWorld(true, home, seed, GameMode::Survival, WorldType::Starter, worldSizeFor(WorldType::Starter, 0));
            here->info.setRoamingSpawns(false);        // a safe home (GameSession::keepPeace)
            here->info.setSpawnPortal(true);           // its gate: the way to everywhere else
            here->sim.roaming.enabled = false;
        }
    };

    // ── Through a portal into another world, seamlessly ───
    // (world/PortalLinks.h, server/Worlds.h) The player is already in
    // the far world's simulation; the game's focus follows: the far
    // world's streamer (already loading round the far end) becomes the
    // main one, the world left is kept streamed round its end so you
    // can look back through, and what the hands and tools work on
    // changes. Nothing reloads; no fade.
    auto switchFocus = [&](GameSession* to) {
        if (!to || to == here) return;
        GameSession* from = here;
        if (auto* gl = dynamic_cast<OpenGLRenderer*>(gRenderer.get())) gl->resetOcclusion();   // (its answers were the old world's)
        std::unique_ptr<WorldStreamer> next;
        if (auto it = farStreamers.find(to->name()); it != farStreamers.end()) { next = std::move(it->second); farStreamers.erase(it); }
        else {
            const bool servers = remote && to->name().rfind("srv:", 0) == 0;      // (crossed before its far side was streamed)
            next = std::make_unique<WorldStreamer>(*to->world, servers ? remote->chunkSource() : to->chunkSource(), blockTable, lightTable(to));
            if (servers) serversColumns(*next, remote.get());
            const TerrainGenerator* g = to->gen.get();
            next->flowAt = [g](int x, int z) { return g->flowAt(x, z); };
            next->treesAt = [g](int cx, int cz) { auto t = std::make_shared<trees::Places>(); g->treesNear(cx * VOXEL_DIM - 2, cz * VOXEL_DIM - 2, cx * VOXEL_DIM + VOXEL_DIM + 1, cz * VOXEL_DIM + VOXEL_DIM + 1, *t); return std::shared_ptr<const trees::Places>(t); };
        }
        next->meshRadius = -1;
        next->setWorkers(gSettings.loadThreadCount());   // (the world you're in: Settings > Loading threads; a far side had 2)
        if (streamer) {
            streamer->meshRadius = remote ? -1 : FAR_MESH_RADIUS;    // (a server's: the whole of it, ready to cross back)
            streamer->setWorkers(2);  // (the world left: its end of the portal only, as a far side)
            streamer->setExtraCentres({});
            farStreamers[from->name()] = std::move(streamer);
            worlds.setStreamed(from, true);
        }
        streamer = std::move(next);
        // the distant terrain: this world's kept, the other's made (or kept from before)
        {
            FarKept& k = farKept[from->name()];
            k.view = std::move(farView); k.sky = std::move(skyFar); k.memory = std::move(memory); k.seen = memorySeen;
        }
        here = to;
        worlds.setStreamed(here, false);
        worlds.setFocus(here);
        if (auto fk = farKept.find(here->name()); fk != farKept.end() && (fk->second.view || fk->second.sky)) {
            farView = std::move(fk->second.view); skyFar = std::move(fk->second.sky); memory = std::move(fk->second.memory); memorySeen = fk->second.seen;
            farKept.erase(fk);
        } else {
            memory = WorldMemory();
            memory.load(here->info.getWorldPath() + "/lowres.dat");
            memorySeen = 0;
            makeFarView();
        }
        dropWoodMeshes();
        hands.wood = here->wood.get(); hands.ground = here->ground.get();
        hands.chests = &here->chests;
        hands.farms = here->farms.get();
        dev.attach(here->editor.get());
        hands.clearTarget();
        portalGun = PortalGun();
        lockOn.clear(); gParticles.clear(); elements.clear(); trails.clear(); popups.clear();
        player.spawnPoint = glm::vec3(here->gen->spawnPoint(here->world->sizeX(), here->world->sizeZ()));
        player.spawnChosen = false;                 // (a rest spot belongs to the world it's in)
        if (auto rsIt = restSpots.find(here->name()); rsIt != restSpots.end()) player.chooseSpawn(rsIt->second);   // (back to a world: its bonfire still yours)
        hud.devWorld = here->info.isDevWorld();
        // came out of a portal here (game/Respawn.h); not into or out of a world whose crossing isn't travel (portals.toml
        // respawn_portal = false: the corrupted pocket; Eddie: "I wanted the intentional world travel portal to be last spawn")
        auto travelCounts = [&](const std::string& name) {
            for (const realm::Instance& i : portals.realm.instances)
                if (portals.realm.worldName(i) == name)
                    if (const realm::DungeonKind* k = portals.realm.kindOf(i)) return k->respawnPortal;
            return true;
        };
        if (travelCounts(from->name()) && travelCounts(here->name()))
            player.respawnAt.portal = { here->name(), player.position, "", false };
        portals.arrivedSeamless(here->name());
        std::cout << "through to " << here->name() << "\n";
    };

    // ── Dying (game/Respawn.h): where you can come back, single player ──
    // A world of this realm: the main one, or an instance still open (a bonfire in one that closed is no choice)
    auto worldAlive = [&](const std::string& name) {
        if (here && name == here->name() && !portals.realm.loaded()) return true;
        if (!portals.realm.loaded()) return false;
        if (name == portals.realm.main) return true;
        for (const realm::Instance& i : portals.realm.instances) if (portals.realm.worldName(i) == name) return true;
        return false;
    };
    // ── The corruption (world/Corruption.h): the golden pole's pocket world, single player ──
    std::string pocketDrop;                 // a pocket that closed with you in it: removed next frame
    float corruptCooldown = 0.0f;           // s before the veil takes you again
    float pocketReady = 0.0f;               // s the pocket's ground under you has been loaded (then you cross)
    float pocketFloor = 0.0f;               // in a pocket: where you last stood (falling far below it: off the island)
    // The ring's wall of mist (shaders/corrupt.glsl): risen (1) or rising from the ground when the circle is
    // complete; after a crossing, standing (corruptWall 1) and sinking back into the ground
    const float CORRUPT_RISE_S = 1.6f, CORRUPT_SINK_S = 2.5f;
    float corruptRise = 1.0f;
    float corruptWall = 0.0f;
    // ... and home again, the red fading into the night the pocket leaves (portals.toml ends_at): 1 to 0, once the wall's
    // well down (the sky, the light and the ground together)
    float corruptRed = 0.0f;
    const float CORRUPT_FADE_S = 5.0f;
    SkyState skyUnder, skyOver; float skyFade = 1.0f;         // (this frame's: the sky under the fading one, that one, how much of it is left)
    auto fadeRed = [&](float dt) { if (corruptWall < 0.55f) corruptRed = std::max(0.0f, corruptRed - dt / CORRUPT_FADE_S); };
    // Over to the other side where you stand: the same land, copied, so nothing moves
    auto crossCorruption = [&](GameSession* to, const std::string& toInstance) -> bool {
        if (!to || !to->world || to == here) return false;
        Simulation::Transfer t;
        t.id = player.uuid; t.world = to->name();
        const std::string from = here->name();
        if (here->corruption.pocket && corruption::strayed(here->corruption, player.position)) {   // (out on its course: beside the circle)
            const TerrainGenerator* g = to->gen.get();
            glm::vec3 at;
            if (corruption::wayOut(here->corruption, player.position, [g](int x, int z, int& y) {
                    const TerrainColumn col = g->column(x, z); y = col.ground; return col.waterLevel <= col.ground; }, at)) {
                t.through = glm::translate(glm::mat4(1.0f), at - player.position);
                player.velocity = glm::vec3(0.0f);
            }
        }
        to->sim.day = here->sim.day;                          // (one time of day on both sides: a pocket can keep the world's sky)
        if (!Worlds::transfer(*here, *to, t)) return false;
        switchFocus(to);
        portals.realm.here = toInstance;
        portals.realm.save();
        corruptCooldown = 2.0f;
        corruptWall = 1.0f;                                   // (standing on this side too; it sinks after)
        corruptRed = 1.0f;
        std::cout << "corruption: crossed from " << from << " to " << to->name() << "\n";
        return true;
    };
    // The golden pole touched
    auto touchPole = [&](glm::ivec3 origin) {
        if (remote) { remote->gate("pole " + std::to_string(origin.x) + " " + std::to_string(origin.y) + " " + std::to_string(origin.z)); return; }   // (the server's: RealmServer::touchPole)
        const std::string said = portals.touchPole(*here, origin);   // (game/Portals.cpp)
        if (!said.empty()) say(said);
    };
    // Each frame: open the pocket when it's ready, take you in where you stand, bring you back when it closes
    auto tickCorruptionHere = [&](float dt) {
        corruptCooldown = std::max(0.0f, corruptCooldown - dt);
        corruptWall = std::max(0.0f, corruptWall - dt / CORRUPT_SINK_S);
        fadeRed(dt);
        corruptRise = std::min(1.0f, corruptRise + dt / CORRUPT_RISE_S);
        if (!pocketDrop.empty()) { const std::string id = pocketDrop; pocketDrop.clear(); portals.removeInstance(id); }
        corruption::State& c = here->corruption;
        for (const std::string& n : here->notices) say(n);                  // (the sky rooms' waves: GameSession::tickArena)
        here->notices.clear();
        if (c.pocket) {
            if (worldAlive(c.world)) worlds.open(c.world, portals.realm.dev);   // (the world it came from: kept, to go back to; once
                                                                            //  it's closed, so is this: Realm::tick)
            // Off the island's edge: nothing under it but the red. Falling past the deepest its underside goes
            // below where you last stood kills, straight to the death menu (as the sky world's void: Simulation
            // voidKills); the respawn is outside the pocket (pocketWayOut)
            if (player.grounded || player.dead()) pocketFloor = player.position.y;
            else if (player.position.y < corruption::killHeight(c, pocketFloor)) {
                player.health = 0.0f;
                player.deadFor = respawn::REVIVE_WINDOW;
                pocketFloor = player.position.y;
                say(realm::gDungeonKinds.pocket(c.kind).sayFall);
            }
            return;
        }
        if (here->corruptionOpened) { here->corruptionOpened = false; corruptRise = 0.0f; say("The circle is complete. The mist rises."); }
        if (c.phase != corruption::Phase::Open) { pocketReady = 0.0f; return; }
        if (!portals.realm.find(c.instance)) {                // (closed while you were away: the land is itself again)
            c.phase = corruption::Phase::Done;
            here->pocketSkyEnds();
            corruptRed = 1.0f;
            c.save(here->info.getWorldPath());
            say(realm::gDungeonKinds.pocket(c.kind).sayGone);
            return;
        }
        GameSession* P = worlds.open(c.world, portals.realm.dev);
        if (!P || !P->world) return;
        worlds.watch(P->name(), player.position);
        if (!c.inside(player.position) || player.dead() || corruptCooldown > 0.0f || corruptRise < 1.0f) { pocketReady = 0.0f; return; }
        if (!P->world->isLoaded((int)std::floor(player.position.x / VOXEL_DIM), (int)std::floor(player.position.z / VOXEL_DIM))) { pocketReady = 0.0f; return; }
        pocketReady += dt;
        if (pocketReady < 0.75f) return;                      // (its meshes round you a moment to catch up)
        pocketReady = 0.0f;
        const corruption::State was = c;
        crossCorruption(P, was.instance);                     // (dying in there: back out here, past the veil: pocketWayOut)
    };
    // On a server (RealmServer::tickCorruptions moves you): its state comes with the realm's text ("corrupt"
    // lines); here only the wall's rise and sink, the spread's clock between the server's words
    std::string corruptLastWorld;
    bool corruptLastSide = false;               // the last world was one with a crossing (a pocket, or an open circle)
    auto readRemoteCorruption = [&](const std::string& text) {
        std::string lines;
        std::istringstream in(text);
        for (std::string l; std::getline(in, l);) if (l.rfind("corrupt ", 0) == 0) lines += l.substr(8) + "\n";
        corruption::State& c = here->corruption;
        const corruption::State was = c;
        if (lines.empty()) { c = corruption::State(); return; }
        c.read(lines);
        if (was.phase == corruption::Phase::Spreading && c.phase == corruption::Phase::Spreading && std::fabs(was.t - c.t) < 0.75f)
            c.t = was.t;                                      // (its clock runs here between)
        if (was.glows() && c.glows() && std::fabs(was.glowAge - c.glowAge) < 0.75f) c.glowAge = was.glowAge;
        if (!c.pocket && was.phase == corruption::Phase::Spreading && c.phase == corruption::Phase::Open) corruptRise = 0.0f;
        if (!was.pocket && !c.pocket && was.phase == corruption::Phase::Open && c.phase == corruption::Phase::Done) corruptRed = 1.0f;
    };
    auto tickCorruptionRemote = [&](float dt) {
        corruptWall = std::max(0.0f, corruptWall - dt / CORRUPT_SINK_S);
        fadeRed(dt);
        corruptRise = std::min(1.0f, corruptRise + dt / CORRUPT_RISE_S);
        corruption::State& c = here->corruption;
        if (c.phase == corruption::Phase::Spreading) c.t += dt;
        c.glowTick(dt);
        if (here->name() != corruptLastWorld) {               // moved across (the server's Swap): the wall stands, then sinks
            if (corruptLastSide && !corruptLastWorld.empty()) corruptWall = corruptRed = 1.0f;
            corruptLastWorld = here->name();
        }
        corruptLastSide = c.pocket || c.phase == corruption::Phase::Open;
    };
    portals.closeHere = [&](const std::string& id) -> bool {
        if (!here->corruption.pocket) return false;
        const corruption::State c = here->corruption;
        GameSession* src = worlds.open(c.world, portals.realm.dev);
        if (!src || !src->world || !crossCorruption(src, c.instance)) return false;
        src->corruption.finish(c);                            // (the land is itself again, the pole spent)
        src->pocketSkyEnds();                                 // (midnight, behind the wall of mist as it sinks)
        src->corruption.save(src->info.getWorldPath());
        pocketDrop = id;
        corruptCooldown = 3.0f;
        return true;
    };
    auto worldLabel = [&](const std::string& name) -> std::string {
        if (name == portals.realm.main) return "home";
        for (const realm::Instance& i : portals.realm.instances) if (portals.realm.worldName(i) == name) return portals.nameOf(i);
        return "";
    };
    // Dying in a pocket: back in the world it came from, just outside the veil on your side of it, on dry ground
    // (the big lake is beside the pole). Worked out each time, so no portal used since can stand in for it
    auto pocketWayOut = [&](respawn::Spot& out) -> bool {
        const corruption::State& c = here->corruption;
        if (!c.pocket || c.world.empty() || !worldAlive(c.world)) return false;
        GameSession* src = worlds.open(c.world, portals.realm.dev);
        if (!src || !src->gen) return false;
        const TerrainGenerator* g = src->gen.get();
        glm::vec3 at;
        if (!corruption::wayOut(c, player.position, [g](int x, int z, int& y) {
                const TerrainColumn col = g->column(x, z); y = col.ground; return col.waterLevel <= col.ground; }, at)) return false;
        out = { c.world, at, "", false };
        return true;
    };
    auto deathOptions = [&]() {
        respawn::Spot fallback{ here->name(), glm::vec3(here->gen->spawnPoint(here->world->sizeX(), here->world->sizeZ())), "", true };
        respawn::Points at = player.respawnAt;
        if (respawn::Spot out; pocketWayOut(out)) {           // (never the pocket's own spawn: it's the fight)
            fallback = out;
            // the portal you came through (into the slice: crossing into the pocket doesn't count, respawn_portal);
            // only with none, or one in here, just outside the circle
            if (at.portal.world.empty() || at.portal.world == here->name() || !worldAlive(at.portal.world)) at.portal = out;
            if (at.bonfire.world == here->name()) at.bonfire = respawn::Spot();
            if (at.bed.world == here->name()) at.bed = respawn::Spot();
        }
        return respawn::options(at, here->name(), fallback, worldAlive, worldLabel);
    };
    // Picked: here (the Simulation stands you up there), or whole again and a trip there (the gate's fade, arriving
    // where the spot is: PortalDirector::Travel::toSaved)
    auto respawnPick = [&](const respawn::Option& o) {
        if (o.spot.world == here->name()) {
            here->sim.respawn(player, o.spot.pos, o.spot.ground);
            return;
        }
        player.health = player.maxHealth;
        player.stamina = player.maxStamina;
        player.deadFor = 0.0f;
        player.resetMotion();
        const glm::vec3 facing = player.facing;
        if (o.spot.world == portals.realm.main) {
            portals.goHome("");
            portals.travel.toSaved = true;
            portals.travel.savedPos = o.spot.pos;
            portals.travel.savedFacing = facing;
        } else {
            for (const realm::Instance& i : portals.realm.instances)
                if (portals.realm.worldName(i) == o.spot.world) portals.resume(i, o.spot.pos, facing);
        }
        std::cout << "respawn: to " << o.spot.world << "\n";
    };

    crossIntoWatched = [&](const std::string& world, const Simulation::Transfer& t, bool fromServer) -> bool {
        auto it = watches.find(world);
        if (it == watches.end() || !it->second->cw || it->second->building || !it->second->s || !it->second->s->world) return false;
        GameSession* to = it->second->s;
        const std::string left = here->name().rfind("srv:", 0) == 0 ? here->name().substr(4) : std::string();
        const glm::vec3 before = player.position;
        if (!Worlds::transfer(*here, *to, t)) return false;
        std::printf("through to %s (seamless%s): %.1f %.1f %.1f -> %.1f %.1f %.1f\n", to->name().c_str(), fromServer ? "" : ", seen here first",
                    before.x, before.y, before.z, player.position.x, player.position.y, player.position.z);
        std::unique_ptr<Watch> w = std::move(it->second);
        watches.erase(it);
        std::unique_ptr<ClientWorld> old = std::move(remote);
        remote = std::move(w->cw);
        remote->becomePlayer(player.uuid, true);          // (where you are: here, you went through)
        if (!fromServer) old->crossed(world);             // (seen here first: the server finishes it if its body stops short)
        old->becomeWatcher();
        GameSession* was = here;
        switchFocus(to);
        if (!left.empty()) { w->cw = std::move(old); w->s = was; watches[left] = std::move(w); }
        else old->leave();
        for (auto& n : here->sim.npcs().all()) if (n->puppet) puppetDown[n->uuid] = n->ragdoll.isLimp();
        // the view comes too when this is the start of a frame (the streamers
        // update before the camera does)
        if (fromServer) camera.position = glm::vec3(t.through * glm::vec4(camera.position, 1.0f));
        pendingCross.active = !fromServer; pendingCross.waited = 0.0f;
        return true;
    };

    // ── Join a server ─────────────────────────────────────
    // Connects (a screen shows how it's going; Esc gives up),
    // builds the same world from the settings the server sends,
    // and starts playing on the mirror. Returns "" or what went
    // wrong.
    // character: our character's lines to give the server (game/Characters.h; "" to be its own player
    // of that name, or, joining again after a portal on that server, as it already has us)
    // What the game sends a server instead of doing itself: requests, the menus that make or move items, dev edits
    auto remoteHooks = [&]() {
        hands.remote = [&remote](const WorldRequest& q) { if (remote) remote->request(q); };
        cookScreen.send = roastScreen.send = hands.remote;             // (cooking and roasting: the server makes it)
        marketScreen.send = bankScreen.send = tradeScreen.send = hands.remote;   // (selling, the bank, trading: game/ShopRequest.h)
        dev.send = [&](EditBatch&& b) {                                  // dev tools: an admin's edits, made by the server (Msg::DevEdit)
            if (remote && !remote->devEdit(b)) say("too big for one edit on a server (64 x 64 x 64 voxels at most)");
        };
    };
    // world: one of the server's worlds (Msg::WorldList), come into by its gate (a watch connection, then Msg::Arrive);
    // "" its own choice (your file's world, or the main one)
    auto joinServer = [&](const std::string& address, const std::string& name, const std::string& character = "", const std::string& world = "") -> std::string {
        joinedAddress = address; joinedName = name;
        dropWatches();
        streamer.reset();
        farView.reset();
        here->close();
        std::string host; int port;
        net::splitAddress(address, host, port);
        auto conn = net::enetConnect(host, port);
        if (!conn) return "couldn't look up " + host;
        portals.leaveRemote();                    // (the server tells this client its realm: Msg::RealmState)
        portals.travel = PortalDirector::Travel();
        portals.menuOpen = false;
        player.resetForNewWorld();
        player.inventory = Inventory();
        player.appearance = loadDefaultCharacter();
        localUuid = player.uuid;
        remote = std::make_unique<ClientWorld>(conn, "servercache", &player, &*here);
        if (world.empty()) remote->join(name, player.appearance, character);
        else remote->watch(name, world, glm::vec3(0.0f));          // (round its gate: ServerHost::gateAt)
        remoteHooks();
        auto& screen = loadScreen;
        auto fail = [&](const std::string& why) { remote.reset(); player.uuid = localUuid; here->close(); return why; };
        // 1. the answer
        while (remote->state == ClientWorld::State::Connecting) {
            remote->receive();
            screen("Joining " + address, "Esc: cancel", -1.0f);
            if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS || glfwWindowShouldClose(window)) return fail("cancelled");
        }
        if (remote->state == ClientWorld::State::Refused) return fail(remote->refusedWhy);
        if (remote->state != ClientWorld::State::Joined) return fail("no answer from " + address);
        // 2. the same world, from its settings (island worlds bake:
        //    on a worker, the connection kept alive meanwhile)
        {
            gBakeProgress = 0.0f; gBakeStage = 0;
            std::atomic<bool> done{ false };
            std::thread worker([&] { remote->buildGenerator(); done = true; });
            while (!done) {
                remote->keepAlive();
                screen("Shaping the land", bakeStageName(gBakeStage), gBakeProgress.load());
            }
            worker.join();
        }
        // 3. into a world picked from its list: out of its gate, a player there now (Msg::Arrive)
        if (!world.empty()) {
            Gate g; bool found = false;
            const auto t0 = std::chrono::steady_clock::now();
            while (!found && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(10)) {
                remote->receive();
                if (remote->state != ClientWorld::State::Joined) return fail(remote->refusedWhy.empty() ? "the connection closed" : remote->refusedWhy);
                std::istringstream in(remote->realmText);
                for (std::string line; std::getline(in, line) && !found;) {
                    std::istringstream ls(line); std::string k;
                    found = (ls >> k) && k == "gate" && (ls >> g.base.x >> g.base.y >> g.base.z >> g.axis >> g.side);
                }
                screen("Finding its gate", "Esc: cancel", -1.0f);
                if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS || glfwWindowShouldClose(window)) return fail("cancelled");
            }
            player.position = found ? g.arrival() : glm::vec3(here->gen->spawnPoint(here->world->sizeX(), here->world->sizeZ())) + glm::vec3(0.0f, 2.0f, 0.0f);
            player.velocity = glm::vec3(0.0f);
            if (found) player.facing = g.arrivalFacing();
            proto::ArriveMsg a;
            a.character = character;
            a.look = proto::kvText([&](std::ostream& o) { player.appearance.write(o); });
            a.at = player.position; a.facing = player.facing;
            remote->arrive(a);
            remote->realmChanged = !remote->realmText.empty();
            while (remote->myId == 0 && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(20)) {
                remote->receive();
                if (remote->state != ClientWorld::State::Joined) return fail(remote->refusedWhy.empty() ? "the connection closed" : remote->refusedWhy);
                screen("Coming through its gate", "Esc: cancel", -1.0f);
                if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS || glfwWindowShouldClose(window)) return fail("cancelled");
            }
            if (remote->myId == 0) return fail("no answer from " + address);
        }
        if (!lan.on()) serverworlds::remember(address);          // (our own world opened to LAN: not one to go back to)
        std::cout << "Joined " << address << " as " << name << ": " << worldTypeName(here->info.getWorldType()) << " world, "
                  << here->world->sizeX() << " x " << here->world->sizeZ() << " chunks\n";
        hud.devWorld = false;
        pauseMenu.setRemote(true);
        streamer = std::make_unique<WorldStreamer>(*here->world, remote->chunkSource(), blockTable, lightTable(here), gSettings.loadThreadCount());
        if (const TerrainGenerator* g = remote->gen.get()) {
            streamer->flowAt = [g](int x, int z) { return g->flowAt(x, z); };
            streamer->treesAt = [g](int cx, int cz) { auto t = std::make_shared<trees::Places>(); g->treesNear(cx * VOXEL_DIM - 2, cz * VOXEL_DIM - 2, cx * VOXEL_DIM + VOXEL_DIM + 1, cz * VOXEL_DIM + VOXEL_DIM + 1, *t); return std::shared_ptr<const trees::Places>(t); };
        }
        // columns the server has changed come from the server, not the seed
        serversColumns(*streamer, remote.get());
        memory.load(remote->cacheFolder() + "/lowres.dat");
        memorySeen = 0;
        if (dynamic_cast<const SkyGenerator*>(here->gen.get())) makeSkyFar(remote->cacheFolder() + "/skyfar.dat");
        else if (dynamic_cast<const PocketGenerator*>(here->gen.get())) { farView.reset(); if (here->course()) makeSkyFar(remote->cacheFolder() + "/skyfar.dat"); }   // (a pocket: as makeFarView)
        else {
            auto colors = std::make_shared<FarTerrain::ColorTable>(blockTable->blocks.size());
            for (size_t id = 0; id < blockTable->blocks.size(); id++) {
                const BlockRenderInfo& info = blockTable->get((uint16_t)id);
                (*colors)[id] = glr->tileAverage(info.tileX[FACE_TOP], info.tileY[FACE_TOP]);
            }
            farView = std::make_unique<FarTerrain>(*here->gen, here->world->sizeX(), here->world->sizeZ(), colors);
            if (!farView->initGL()) farView.reset();
        }
        dropWoodMeshes();
        hands.wood = here->wood.get(); hands.ground = here->ground.get();
        hands.chests = &here->chests;
        hands.farms = here->farms.get();
        build.reset();
        dev.resetForNewWorld();
        dev.attach(nullptr);
        hands.clearTarget();
        playerBody->resetAnimation();
        player.spawnPoint = glm::vec3(here->gen->spawnPoint(here->world->sizeX(), here->world->sizeZ()));
        player.spawnChosen = false;                 // (a rest spot belongs to the world it's in)
        if (auto rsIt = restSpots.find(here->name()); rsIt != restSpots.end()) player.chooseSpawn(rsIt->second);   // (back to a world: its bonfire still yours)
        camera = Camera();
        controller.thirdPersonWanted = false;
        camera.position = player.position + glm::vec3(0.0f, Human::eyeStand, 0.0f);
        controller.reset(player);
        physicsTime = 0.0f;
        remoteTime = 0.0f;
        if (!lan.on()) say("joined " + address + " as " + name);
        gState = GameState::Playing;
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        camera.firstMouse = true;
        gInput.resetMouseDelta(window);
        return "";
    };
    // Into the world a trip's asked for (portals.travel), the same player: this window's side of it (the fade's at its darkest)
    auto tripNow = [&]() {
        std::ostringstream keep;
        writePlayer(keep);
        travelKeep = keep.str();
        const std::string target = portals.travel.world;
        const bool devRealm = portals.realm.dev;
        // the world being left keeps running (server/Worlds.h);
        // only what this window draws of it goes
        saveWorld();
        lockOn.clear(); gParticles.clear(); elements.clear(); trails.clear(); popups.clear(); gCamShake.clear();
        streamer.reset(); farView.reset();
        dev.attach(nullptr);
        hands.wood = nullptr; hands.ground = nullptr;
        dropWoodMeshes();
        npcBodies.clear();
        travelling = true;
        enterWorld(false, target, 0, GameMode::Survival, WorldType::Classic, 0, -1,
                   TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), devRealm);
        travelling = false;
        portals.arrived();
    };

    // ── The start menu's scene (Title, above) ─────────────
    const bool scripted = std::getenv("VOXELRPG_SCRIPT") != nullptr && std::getenv("VOXELRPG_SCENE") == nullptr;   // (test scripts open their own worlds)
    const char* OPENING = "saves/opening.txt";       // there while one's being opened: still there at the start, it crashed on them
    auto stopSitting = [&]() { rest.phase = 0; player.activityClip = -1; controller.seated = false; };
    // The scene away, its world closed (saved, but for one nobody's in yet)
    auto closeTitle = [&]() {
        if (!title.on) return;
        const bool keep = !title.fresh, third = title.wasThird;
        title = Title(); title.want = false;
        stopSitting();
        controller.showBody = false; controller.thirdPersonWanted = third;
        leaveWorld(keep);
        playingAs.clear();
        std::error_code ec; std::filesystem::remove(OPENING, ec);      // (left before it had all loaded: that's no crash)
    };
    // Open the game on a character ("": nobody yet), by the bonfire they wake at (game/Wake.h). play: straight on into it
    auto openTitle = [&](const std::string& who, bool play) {
        title = Title(); title.want = false; title.who = who; title.play = play; title.fresh = who.empty();
        loadScreen(play ? who : std::string("VoxelRPG"), "", -1.0f);
        std::string world = characters::freshHome(); bool dev = false;
        auto there = [](const std::string& w, bool d) { return std::filesystem::exists(std::string(WorldSaveManager::rootFor(d)) + "/" + w + "/world.vxrp"); };
        respawn::Points spots; bool away = false;
        auto place = [&](const std::string& w, bool d) {
            spots = respawn::Points(); away = false;
            characters::readLines(characters::loadPlace(std::string(WorldSaveManager::rootFor(d)) + "/" + w, who), [&](const std::string& k, const std::string& v) { if (k == "away") away = v == "1"; else spots.read(k, v); });
        };
        if (!who.empty()) {
            const characters::LastWorld last = characters::lastWorld(who);
            world = characters::homeWorld(who);
            if (last.world != world && there(last.world, last.dev)) {
                // a World Generator world they were taken into: if there's a bonfire in it for them
                WorldSaveManager info; place(last.world, last.dev);
                if (info.loadWorld(last.world, last.dev) && (wake::hasFires(info.getWorldType()) || spots.fireIn(last.world))) { world = last.world; dev = last.dev; }
            }
            place(world, dev);
            // a save that can't be read opens as a world of nothing much, and saving that would finish it: left alone
            WorldSaveManager info;
            if (there(world, dev) && (!info.loadWorld(world, dev) || !(wake::hasFires(info.getWorldType()) || spots.fireIn(world)))) throw std::runtime_error("saves/" + world + " can't be read");
        }
        std::string inside;
        if (there(world, dev)) { realm::Realm r; if (r.load(world, dev)) inside = wake::worldFor(r, spots, away); }
        { std::filesystem::create_directories("saves"); std::ofstream(OPENING) << who << "\n"; }
        if (who.empty()) {
            playingAs.clear();
            if (there(world, false)) enterWorld(false, world, 0, GameMode::Survival, WorldType::Classic, 0);
            else {
                std::random_device rd;
                enterWorld(true, world, ((uint64_t)rd() << 20) ^ rd(), GameMode::Survival, WorldType::Starter, worldSizeFor(WorldType::Starter, 0));
                here->info.setRoamingSpawns(false); here->info.setSpawnPortal(true); here->sim.roaming.enabled = false;
            }
        } else if (world == characters::homeWorld(who)) playCharacter(who, false);
        else { playingAs = who; characters::remember(who); enterWorld(false, world, 0, GameMode::Survival, WorldType::Classic, 0, -1, TerrainStyle::GuidedRivers, WorldGenParams(), FlatOptions(), dev); }
        if (!here->world || !here->gen) throw std::runtime_error("the world didn't open");
        // (it may have been on its way back to where they stood: they wake by a fire instead)
        portals.travel = PortalDirector::Travel(); portals.menuOpen = false; fade = 0.0f; fadePhase = 0; hud.travelFade = 0.0f;
        if (const realm::Instance* in = inside.empty() ? nullptr : portals.realm.find(inside)) {
            loadScreen(play ? who : std::string("VoxelRPG"), portals.nameOf(*in), -1.0f);
            portals.resume(*in, glm::vec3(here->gen->spawnPoint(here->world->sizeX(), here->world->sizeZ())), glm::vec3(0, 0, 1));
            tripNow();
        } else { portals.realm.here.clear(); portals.realm.save(); }
        fade = 0.0f; fadePhase = 0; corruptRed = 0.0f;                 // (nor the red of a corrupted world they quit in)
        // the fire: theirs in this world, or its first
        if (const respawn::Spot* f = player.respawnAt.fireIn(here->name())) { title.known = true; title.seat = title.fire = f->pos; }
        else if (!wake::firstFire(*here, title.fire)) title.fire = glm::vec3(here->gen->spawnPoint(here->world->sizeX(), here->world->sizeZ()));
        player.position = title.fire + glm::vec3(0.0f, 1.0f, 0.0f); player.velocity = glm::vec3(0.0f);
        if (player.dead()) player.health = player.maxHealth;
        player.ragdoll.reset(); player.combatStance = false;
        const WorldType kind = here->info.getWorldType();
        title.safe = kind == WorldType::Starter || kind == WorldType::Caribbean;
        if (title.safe) here->sim.day.time = 0.42f;                   // (Eddie: "the time should be set to day"; the day's number stays)
        title.wasThird = controller.thirdPersonWanted;
        controller.reset(player);
        controller.thirdPersonWanted = true; controller.showBody = true; controller.seated = true;
        camera.position = title.fire + glm::vec3(0.0f, 16.0f, 0.0f);
        physicsTime = 0.0f;
        title.on = true;
        gState = GameState::MainMenu;
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    };
    // … and if that goes wrong, false, with nothing left open
    auto openTitleSafely = [&](const std::string& who, bool play) {
        std::string what;
        try { openTitle(who, play); return true; }
        catch (const std::exception& e) { what = e.what(); }
        std::cerr << "start menu: couldn't open on " << (who.empty() ? std::string("a new island") : who) << ": " << what << "\n";
        title = Title(); title.want = false; stopSitting(); controller.showBody = false;
        travelling = false; fade = 0.0f; fadePhase = 0;
        try { leaveWorld(false); } catch (const std::exception& e) { std::cerr << "  closing it: " << e.what() << "\n"; }
        playingAs.clear();
        gState = GameState::MainMenu;
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        std::error_code ec; std::filesystem::remove(OPENING, ec);
        return false;
    };
    // The last character played, or nobody yet
    auto openLast = [&]() {
        if (scripted || gSettings.startScene == 0) return;
        const std::vector<std::string> all = characters::byRecent();
        std::string who = all.empty() ? std::string() : all.front();
        std::error_code ec;
        static bool first = true;
        if (first && !who.empty() && std::filesystem::exists(OPENING, ec) && characters::firstLine(OPENING) == who) {
            // the game went down while opening it the last time: not again by itself (it's still in the list, to choose)
            std::cerr << "start menu: the last start stopped while opening " << who << "'s world; a new island instead\n";
            who.clear();
        }
        first = false;
        if (!openTitleSafely(who, false) && !who.empty()) openTitleSafely("", false);
    };
    // Their body sat down by the fire
    auto titleSit = [&]() {
        glm::vec3 d = title.fire - title.seat; d.y = 0.0f;
        rest.face = glm::length(d) > 0.01f ? glm::normalize(d) : glm::vec3(0, 0, 1);
        rest.phase = 2; rest.t = 0.0f; rest.where = "Bonfire"; rest.fire = true; rest.wasThird = title.wasThird;
        controller.seated = true;
        player.facing = rest.face;
    };
    // … and the camera across it from them, the menu's side left clear
    auto titleCamera = [&](float dt) {
        const float focus = title.edit ? characterScreen.previewFocus() : 0.0f;
        const float tall = title.edit ? (float)characterScreen.look().heightVoxels : 10.0f;
        const glm::vec3 subject = title.seat + glm::vec3(0.0f, title.edit ? glm::mix(tall * 0.5f, tall * 0.9f, focus) : 6.0f, 0.0f);
        const float dist = title.edit ? glm::mix(19.0f, 7.5f, focus) : title.dist;
        const float rise = glm::radians(title.edit ? glm::mix(8.0f, 2.0f, focus) : 14.0f);
        const float yaw = std::atan2(rest.face.z, rest.face.x) + glm::radians(title.swing);
        const glm::vec3 out(std::cos(yaw) * std::cos(rise), std::sin(rise), std::sin(yaw) * std::cos(rise));
        const glm::vec3 at = subject + out * dist;
        const glm::vec3 right = glm::normalize(glm::cross(-out, glm::vec3(0, 1, 0)));
        const float aspect = (float)std::max(1, gRenderer->getScreenWidth()) / (float)std::max(1, gRenderer->getScreenHeight());
        const float half = dist * std::tan(glm::radians(Camera::FOV_DEG * 0.5f)) * aspect;
        const glm::vec3 aim = subject - right * half * (title.edit ? 0.52f : 0.40f);     // (them to the right of the menu)
        const float k = title.camSet ? 1.0f - std::exp(-dt * 5.0f) : 1.0f;
        title.camAt = glm::mix(title.camAt, at, k); title.camAim = glm::mix(title.camAim, aim, k); title.camSet = true;
        const glm::vec3 f = glm::normalize(title.camAim - title.camAt);
        camera.position = title.camAt;
        camera.setLook(glm::degrees(std::atan2(f.z, f.x)), glm::degrees(std::asin(std::clamp(f.y, -1.0f, 1.0f))));
        if (title.edit) {                                          // (the creator's turn: front is toward the camera)
            const float turn = yaw + glm::radians(characterScreen.previewTurn());
            player.facing = glm::vec3(std::cos(turn), 0.0f, std::sin(turn));
        }
    };
    // Where to look from: across the fire, a little to one side. The place that sees the most of them and the fire, with
    // nothing right in front of it, nor on the menu's side
    auto titleAngle = [&]() {
        auto full = [&](glm::vec3 p) {
            const uint16_t id = here->world->typeAtVoxel((int)std::floor(p.x), (int)std::floor(p.y), (int)std::floor(p.z));
            if (!id) return false;
            const auto& d = gRegistry.get(id);
            return d.isSolid() || d.opacity == VoxelOpacity::Full;
        };
        auto clear = [&](glm::vec3 from, glm::vec3 to) {
            const float l = glm::length(to - from); const glm::vec3 d = (to - from) / std::max(l, 1e-3f);
            for (float s = 0.0f; s < l - 1.5f; s += 0.6f) if (full(from + d * s)) return false;
            return true;
        };
        const float base = std::atan2(rest.face.z, rest.face.x), rise = glm::radians(14.0f);
        const glm::vec3 across(-rest.face.z, 0.0f, rest.face.x);
        float best = -1e9f;
        for (float d : { 22.0f, 18.0f, 14.0f })
            for (float a : { -34.0f, 34.0f, -52.0f, 52.0f, -18.0f, 18.0f, -72.0f, 72.0f, -95.0f, 95.0f, -125.0f, 125.0f }) {
                const float y = base + glm::radians(a);
                const glm::vec3 out(std::cos(y) * std::cos(rise), std::sin(rise), std::sin(y) * std::cos(rise)), at = title.seat + glm::vec3(0.0f, 6.0f, 0.0f) + out * d;
                const glm::vec3 right = glm::normalize(glm::cross(-out, glm::vec3(0, 1, 0)));
                float score = -std::fabs(a) * 0.012f + (d - 14.0f) * 0.06f;
                for (glm::vec3 p : { glm::vec3(0, 9, 0), glm::vec3(0, 5, 0), glm::vec3(0, 2, 0), across * 3.0f + glm::vec3(0, 5, 0), across * -3.0f + glm::vec3(0, 5, 0) }) score += clear(at, title.seat + p) ? 2.0f : -1.5f;
                score += clear(at, title.fire + glm::vec3(0, 5, 0)) ? 1.0f : 0.0f;
                for (float side : { -9.0f, -5.0f, 0.0f, 4.0f }) for (float up : { -3.0f, 1.0f, 5.0f }) if (!clear(at, at - out * 9.0f + right * side + glm::vec3(0, up, 0))) score -= 0.6f;
                if (score > best) { best = score; title.swing = a; title.dist = d; }
            }
    };
    auto titleFrame = [&](float dt) {
        title.t += dt;
        if (!portals.inInstance()) portals.tickMainGate(*here, here->info.getSpawnPortal());
        portals.syncGates([&](const std::string& n) { return worlds.get(n); });
        here->tickVillages({ player.position }, [](const std::string&) {});
        here->tickSky({ player.position }, [](const std::string&) {});
        here->tickStarter();
        here->tickValley({ player.position });
        if (!title.placed && wake::loadedRound(*here, title.fire, 16)) {
            glm::vec3 real(0.0f);
            const bool built = wake::fireNear(*here, title.fire, 34.0f, real);
            if (built || title.t > 8.0f) {
                if (built) title.fire = real;
                // where they sat when they rested there, if there's still room; else beside it
                glm::vec3 seat = title.seat;
                const int x = (int)std::floor(seat.x), y = (int)std::floor(seat.y + 0.01f), z = (int)std::floor(seat.z);
                auto solid = [&](int yy) { return gRegistry.get(here->world->typeAtVoxel(x, yy, z)).isSolid(); };
                const bool good = title.known && solid(y - 1) && !solid(y) && !solid(y + 6);
                if (!good && !wake::seat(*here, title.fire, glm::vec3(here->gen->spawnPoint(here->world->sizeX(), here->world->sizeZ())), seat))
                    seat = title.fire + glm::vec3(9.0f, 1.0f, 0.0f);
                title.seat = player.position = seat; player.velocity = glm::vec3(0.0f); player.grounded = true;
                controller.reset(player);
                playerBody->resetAnimation();
                title.placed = true;
                titleSit();
                titleAngle();
            }
        }
        if (!title.placed) { camera.position = title.fire + glm::vec3(0.0f, 16.0f, 0.0f); return; }
        title.placedT += dt;
        // the safe islands go on living (their villagers); anywhere else everyone holds still: nobody's fought from a menu
        if (title.safe) {
            title.simT = std::min(title.simT + dt, 0.1f);
            while (title.simT >= PHYSICS_STEP) { here->sim.setIntent(player.uuid, HumanIntent()); here->sim.step(PHYSICS_STEP); title.simT -= PHYSICS_STEP; }
            here->sim.takeEvents(); here->sim.takeTransfers();
            player.position = title.seat; player.velocity = glm::vec3(0.0f);
        }
        controller.renderPosition = title.seat;
        if (!title.ready) {
            titleAngle();
            title.camSet = false;
            const WorldStreamer::Stats st = streamer->stats(glm::vec2(title.seat.x, title.seat.z), glm::vec2(0.0f));
            title.ready = title.placedT > 0.5f && ((st.waiting < 8 && st.uploads < 4) || title.placedT > 7.0f);
            if (title.ready) { std::error_code ec; std::filesystem::remove(OPENING, ec); }
        } else title.shade = std::max(0.0f, title.shade - dt / 0.8f);
        titleCamera(dt);
    };
    // Dark until there's something to see
    auto titleShade = [&]() {
        if (title.shade <= 0.0f && !title.play) return;
        UIRenderer* ui = gRenderer->getUIRenderer();
        const auto& theme = gResourcePacks.getTheme();
        const float sw = (float)ui->getWidth(), sh = (float)ui->getHeight();
        const float c[4] = { theme.bg[0], theme.bg[1], theme.bg[2], 255.0f * (title.play ? 1.0f : title.shade) };
        ui->begin();
        ui->drawRect(0, 0, sw, sh, c);
        if (title.play) ui->drawTextCentered(title.who, 0, sh * 0.5f - 60, sw, 30, theme.title, 3);
        ui->end();
    };
    // Into the game, as they sit: the menu's gone, they get up, and the camera comes round behind them
    auto titlePlay = [&]() {
        const bool third = title.wasThird; const float glide = title.play ? 0.0f : 1.4f;
        const glm::vec3 at = title.camAt, front = glm::normalize(title.camAim - title.camAt);
        title = Title(); title.want = false; title.glide = glide; title.fromAt = at; title.fromFront = front;
        controller.reset(player);
        controller.showBody = glide > 0.0f; controller.thirdPersonWanted = true; controller.seated = true;
        rest.wasThird = third;
        camera = Camera();
        camera.setLook(glm::degrees(std::atan2(rest.face.z, rest.face.x)) + 35.0f, -24.0f);        // (as sitDown)
        standUp();
        console.quiet();                                           // (what loading had to say)
        autosaveTimer = 0.0f; physicsTime = 0.0f;
        gState = GameState::Playing;
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        camera.firstMouse = true;
        gInput.resetMouseDelta(window);
    };
    // The camera on its way there (title.camAt, camAim: where it's drawn from this frame). false: it's arrived
    auto titleGlide = [&](float dt) {
        if (title.glide <= 0.0f) return false;
        title.glide -= dt;
        if (title.glide <= 0.0f) { controller.showBody = false; return false; }
        const float u = std::clamp(1.0f - title.glide / 1.4f, 0.0f, 1.0f), k = u * u * (3.0f - 2.0f * u);
        // round them, not through them: the way swings about the body
        const glm::vec3 mid = player.position + glm::vec3(0.0f, 9.0f, 0.0f), a = title.fromAt - mid, b = camera.position - mid;
        const float ya = std::atan2(a.z, a.x), dy = std::remainder(std::atan2(b.z, b.x) - ya, 6.2831853f), y = ya + dy * k;
        const float r = glm::mix(glm::length(glm::vec2(a.x, a.z)), std::max(3.0f, glm::length(glm::vec2(b.x, b.z))), k);
        title.camAt = glm::mix(mid + glm::vec3(std::cos(y) * r, glm::mix(a.y, b.y, k), std::sin(y) * r), camera.position, std::pow(k, 6.0f));
        const glm::vec3 round = glm::normalize(glm::mix(title.fromFront, glm::normalize(mid - title.camAt), std::min(1.0f, u * 3.0f)));
        title.camAim = glm::normalize(glm::mix(round, camera.front, std::pow(k, 3.0f)));
        return true;
    };
    // Choose Character: the one in the scene, at once; anybody else once their own world's there
    auto playAsIs = [&](const std::string& who) {
        if (title.on && title.who == who && title.placed) { titlePlay(); return; }
        closeTitle();
        if (openTitleSafely(who, true)) return;
        mainMenu.showCharacters("couldn't open " + who + "'s world (logs/game.txt says why)");
        title.want = true;
    };
    // The one the cursor's on, shown in the scene: their look and what they wear, from their file
    std::string scriptOver;                                  // (scripts: scene over <name>)
    auto titleOver = [&](const std::string& who) {
        if (who.empty()) { if (!mainMenu.choosing()) title.over.clear(); return; }      // (off the list's rows: the last one stays till the page is left)
        if (who == title.who) { title.over.clear(); return; }
        if (!title.looks.count(who)) {
            Player p; Title::Look l;
            characters::readLines(characters::load(who), [&](const std::string& k, const std::string& v) { p.read(k, v); });
            p.inventory.finishLoad(); p.devInventory.finishLoad();
            l.look = p.appearance; l.gear = gearLooksOf(p.inventory);
            title.looks[who] = std::move(l);
        }
        title.over = who;
    };
    // The creator, from the start menu: in the scene, standing where they sat, if there is one
    auto openCreator = [&]() {
        characterScreen.beginNew(loadDefaultCharacter());
        previewBody->resetAnimation();
        creating = true;
        title.over.clear();
        title.edit = title.on;
        if (title.on) { stopSitting(); controller.seated = true; }
        gState = GameState::Character;
    };
    // What the creator would have its preview do, done by the body in the scene
    auto titleCreator = [&]() {
        title.editHeld.clear();
        AnimInput idle;
        CharacterScreen::AnimView av = characterScreen.animPreview();
        if (av.active && av.state >= 0) idle = animpreview::stateInput(av.state, av.time);
        if (av.active && av.clip >= 0) {
            idle.previewClip = av.clip; idle.previewTime = av.time;
            const std::string& n = gAnims.info(av.clip).name;
            if (n.find("Sword") != std::string::npos) title.editHeld = "sword";
            if (n.find("TreeChopping") != std::string::npos) title.editHeld = "axe";
        }
        if (av.active && (idle.combat || idle.attack)) title.editHeld = "sword";
        if (av.active && idle.swing >= 0.0f) title.editHeld = "axe";
        title.editIn = idle;
        auto sample = sound::gAudio.faceOf(sound::SoundDirector::PREVIEW);
        int held = characterScreen.previewReaction();
        if (int response = characterScreen.previewResponse.pose()) held = response;
        title.mouth = sample.mouth; title.pose = held ? held : sample.pose;
    };
    // Made, or not: back to the list; onto the island they were made on; or to one of their own
    auto closeCreator = [&](bool made) {
        title.edit = false;
        if (title.on && title.placed) titleSit();
        gState = GameState::MainMenu;
        if (!made) { mainMenu.showCharacters(); return; }
        const std::string name = characterScreen.characterName();
        const Appearance look = characterScreen.look();
        saveDefaultCharacter(look);
        std::ostringstream lines; look.write(lines);
        if (!characters::create(name, lines.str(), gKits.nameFor(worldTypeKey(WorldType::Starter)))) { mainMenu.showCharacters("couldn't save " + name); return; }
        if (!(title.on && title.fresh && title.placed)) { playAsIs(name); return; }
        // the island behind the menu is theirs, and what its nobody was given (its kit) with it: no loading
        playingAs = title.who = name; title.fresh = false;
        player.appearance = look;
        characters::setHome(name, portals.realm.main);
        characters::remember(name);
        saveCharacter(false);
        std::cout << "playing as " << name << " (new, on " << portals.realm.main << ")\n";
        titlePlay();
    };

    // The world we were hosting, or tried to, opened again alone, where we were in it
    auto backAlone = [&](const std::string& world, bool dev, const std::string& what) {
        enterWorld(false, world, 0, GameMode::Survival, WorldType::Classic, 0, -1, TerrainStyle::GuidedRivers, WorldGenParams(), FlatOptions(), dev);
        say(what);
    };
    // Open to LAN (Eddie, 2026-12-23: "Yes let's do open to LAN"): this world saved and closed, the server started on
    // it in the background, and us joined to it as anyone else would be, where we stood (server/LanHost.h)
    auto openLan = [&]() {
        if (remote || !here->world || !portals.realm.loaded()) return;
        if (here->info.isDevWorld()) { say("a dev world can't be opened to LAN"); return; }
        if (here->corruption.pocket) { say("Finish what you've started here first, then open to LAN."); return; }
        if (player.dead()) { say("not while you're down"); return; }
        const std::string world = portals.realm.main, inWorld = here->name(), who = playingAs;
        const bool dev = portals.realm.dev;
        std::string name = who.empty() ? mainMenu.getJoinName() : who;
        if (LanHost::serverName(name).empty()) name = "Host";
        const float yaw = camera.yaw, pitch = camera.pitch;
        const bool third = controller.thirdPersonWanted;
        std::ostringstream me; player.write(me);
        leaveWorld(true);
        loadScreen("Opening to LAN", "starting the server", -1.0f);
        std::string why = lan.begin(world, dev, who, name, me.str(), inWorld, ChildProcess::beside("VoxelRPG-Server"));
        if (why.empty()) {
            LanHost::State st = LanHost::State::Starting;
            const auto t0 = std::chrono::steady_clock::now();
            while ((st = lan.poll()) == LanHost::State::Starting) {
                loadScreen("Opening to LAN", "your world is opening on the server   Esc: cancel", -1.0f);
                if (glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS || glfwWindowShouldClose(window)) { why = "cancelled"; break; }
                if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(180)) { why = "the server took too long"; break; }
            }
            if (st == LanHost::State::Failed) why = "the server stopped (logs/server.txt says why)";
            if (why.empty()) {
                carrying = !who.empty(); serverHome.clear();
                why = joinServer(lan.joinAddress(), lan.hostName(), who.empty() ? std::string() : characters::load(who));
                if (!why.empty()) carrying = false;
            }
        }
        if (!why.empty()) {
            loadScreen("Opening to LAN", "putting things back", -1.0f);
            lan.giveUp();
            backAlone(world, dev, "Couldn't open to LAN: " + why);
            return;
        }
        camera.setLook(yaw, pitch);
        controller.thirdPersonWanted = third;
        lanAt = lan.shareAddress();
        std::cout << "LAN open: " << world << " on port " << lan.port() << "\n";      // (not the address: logs/ is pushed)
        pauseMenu.setLan(lanLine());
        say("Open to LAN: the address is in the pause menu. Friends: World Generator, Join Server");
    };

    // Back to the main menu's Join page, saying why
    auto dropToMenu = [&](const std::string& why) {
        leaveWorld(false);
        gState = GameState::MainMenu;
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        glfwSetWindowTitle(window, "VoxelRPG");
        mainMenu.onEnter();
        title.want = true;
        mainMenu.showJoinError(why);
    };

    // ── Through a gate onto another game's server, and home again ──
    // (world/Realm.h servers) Walking into a gate paired with a server: this world saved and closed, the
    // server joined with our character (it takes it as it comes); its gate's Home brings us back out at
    // our own gate with the character as the server had it
    auto goHomeFromServer = [&]() {
        if (serverHome.empty()) return;
        const std::string home = serverHome; const bool dev = serverHomeDev;
        leaveWorld(true);                          // (our character, as the server has it: saveCharacter)
        serverHome.clear();
        backFromServer = true;
        enterWorld(false, home, 0, GameMode::Survival, WorldType::Classic, 0, -1, TerrainStyle::GuidedRivers, WorldGenParams(), FlatOptions(), dev);
        portals.cooldown = 3.0f;
        say("home through the gate");
    };
    auto serverTripGo = [&]() {
        const std::string addr = portals.serverTrip;
        portals.serverTrip.clear();
        if (playingAs.empty()) { say("no character to take through"); return; }
        const std::string home = portals.realm.main; const bool dev = portals.realm.dev;
        leaveWorld(true);                          // (this world and the character saved; every world here closed)
        std::string name = playingAs;
        for (char& ch : name) if (ch == ' ') ch = '_';
        carrying = true;
        serverHome = home; serverHomeDev = dev;
        const std::string why = joinServer(addr, name, characters::load(playingAs));
        if (!why.empty()) {
            carrying = false;
            serverHome.clear();
            backFromServer = true;
            enterWorld(false, home, 0, GameMode::Survival, WorldType::Classic, 0, -1, TerrainStyle::GuidedRivers, WorldGenParams(), FlatOptions(), dev);
            portals.cooldown = 3.0f;
            say("The gate couldn't reach " + addr + ": " + why);
        } else { gState = GameState::Playing; homeRealm.load(home, dev); }
    };

    // ── Walking into another game's server, through our own gate ──
    // (Eddie, 2026-12-20: "a 45 second connection into an option instance or persistent world on another
    // server. They should have an option to select and worlds should be sorted by player count. For now,
    // this portal should only work for the connecting player.") The address typed at the gate: a short
    // connection asks which worlds it has (Msg::WorldList), the gate's menu lists them busiest first; the one
    // picked is watched (a watch connection round its gate, a copy of it here, drawn through our gate) for
    // SERVER_WALK_SECONDS. Walking through: our worlds are saved and closed, the watch connection becomes our
    // player connection (Msg::Arrive, carrying our character), and nothing loads. Only our own game has the
    // link, so only we can walk it; the far gate leads nowhere for that server's own players.
    static constexpr float SERVER_WALK_SECONDS = 45.0f;
    struct ServerWalk {
        std::string address, world, label;           // the server, its name for the world, what we call it
        std::unique_ptr<ClientWorld> lister;         // asking for its worlds
        float listWait = 0.0f;
        std::unique_ptr<Watch> watch;                // the world picked, watched
        std::string from;                            // our world with the gate (its name)
        Gate near, far;
        bool farKnown = false, warned = false;
        float left = 0.0f;                           // (counts once the way is open: the far gate known)
        float waited = 0.0f;                         // (till then: a server opening a kept world takes a while)
        std::vector<std::pair<std::string, std::string>> listed;   // the last list: world, label (busiest first; console portal walk <n>)
    } walk;
    auto walkName = [&]() { std::string n = playingAs; for (char& ch : n) if (ch == ' ') ch = '_'; return n; };
    // the gate of the world we're in (the main world's, a dungeon's entry, a trip world's)
    auto gateOfHere = [&](Gate& g) -> bool {
        if (!portals.inInstance()) { if (!portals.realm.hasGate || !portals.realm.gateBuilt) return false; g = portals.mainGate(); return true; }
        if (const dungeon::Run* r = here->dungeon()) { if (!r->hasEntryGate()) return false; g = r->entryGate(); return true; }
        return portals.tripGate(*here, g);
    };
    auto endWalk = [&](const std::string& why) {
        walk.lister.reset();
        if (GameSession* s = worlds.get(walk.from)) s->portals.removeKind("server");
        if (walk.watch) {
            Watch& W = *walk.watch;
            if (W.worker.joinable()) W.worker.join();
            if (W.cw) { W.cw->leave(); W.cw->receive(); }
            if (dropFarStreamer) dropFarStreamer("srv:" + walk.world);
            if (W.s) { for (auto& n : W.s->sim.npcs().all()) puppetDown.erase(n->uuid); worlds.close(W.s, false); }
            walk.watch.reset();
        }
        walk.world.clear(); walk.label.clear(); walk.from.clear(); walk.farKnown = walk.warned = false; walk.left = walk.waited = 0.0f;
        if (!why.empty()) say(why);
    };
    endWalkFn = endWalk;
    // the address typed at the gate: ask the server for its worlds
    auto askServerWorlds = [&](const std::string& address) {
        endWalk("");
        if (playingAs.empty()) { say("Only a character can walk into another server (Choose Character)."); return; }
        std::string h; int port;
        net::splitAddress(address, h, port);
        auto conn = net::enetConnect(h, port);
        if (!conn) { say("The gate couldn't find " + address + "."); return; }
        walk.address = address;
        walk.lister = std::make_unique<ClientWorld>(conn);
        walk.lister->askWorlds(walkName());
        walk.listWait = 0.0f;
        say("The gate reaches for " + address + "...");
    };
    // a world picked from the list: watched, and our gate opens onto it for SERVER_WALK_SECONDS
    auto startWalk = [&](const std::string& world, const std::string& label) {
        Gate g;
        if (!gateOfHere(g)) { say("There's no gate here to open."); return; }
        const std::string key = realm::Realm::keyOf(portals.realm.here);
        if (!portals.realm.linkOf(key).empty()) { say("Disconnect the gate from its other world first."); return; }
        if (!portals.realm.serverOf(key).empty()) portals.realm.disconnect(key);   // (the old way onto a server, joined with a loading screen: this replaces it)
        std::string h; int port;
        net::splitAddress(walk.address, h, port);
        auto conn = net::enetConnect(h, port);
        if (!conn) { say("The gate couldn't find " + walk.address + "."); return; }
        endWalk("");
        walk.world = world; walk.label = label; walk.from = here->name(); walk.near = g;
        walk.left = SERVER_WALK_SECONDS; walk.waited = 0.0f;
        walk.watch = std::make_unique<Watch>();
        walk.watch->s = worlds.addRemote("srv:" + world);
        walk.watch->cw = std::make_unique<ClientWorld>(conn, "servercache", &player, walk.watch->s);
        walk.watch->cw->watch(walkName(), world, glm::vec3(0.0f));   // (no point: the server's gate there)
        say("The gate reaches for " + label + " at " + walk.address + "...");
    };
    // Through our gate into the watched world: the body moves into our copy of it, our worlds close (saved),
    // the watch connection is our player connection now
    auto crossIntoServer = [&](const Simulation::Transfer& t) -> bool {
        if (!walk.watch || !walk.watch->cw || walk.watch->building || !walk.watch->s || !walk.watch->s->world || !walk.farKnown) return false;
        const std::string home = portals.realm.main; const bool homeDev = portals.realm.dev;
        saveWorld();                                         // (this world, every other open, the character)
        GameSession* to = walk.watch->s;
        if (!Worlds::transfer(*here, *to, t)) return false;
        std::printf("walked into %s at %s (seamless): %.1f %.1f %.1f\n", walk.world.c_str(), walk.address.c_str(), player.position.x, player.position.y, player.position.z);
        localUuid = player.uuid;
        joinedAddress = walk.address; joinedName = walkName();
        carrying = true; serverHome = home; serverHomeDev = homeDev;
        homeRealm.load(home, homeDev);                       // (our home worlds, for the server's gates: the way home)
        remote = std::move(walk.watch->cw);
        proto::ArriveMsg a;
        a.character = characters::load(playingAs);
        a.look = proto::kvText([&](std::ostream& o) { player.appearance.write(o); });
        a.at = player.position; a.facing = player.facing;
        remote->arrive(a);
        remote->realmChanged = !remote->realmText.empty();   // (its realm, read as a player's: its gates, for its menus and the way home)
        remoteHooks();
        if (GameSession* s = worlds.get(walk.from)) s->portals.removeKind("server");
        walk.watch.reset(); walk.world.clear(); walk.from.clear(); walk.farKnown = false; walk.left = 0.0f;
        switchFocus(to);
        // our own worlds close (saved above): the server's is the only one now
        for (GameSession* s : worlds.all()) if (s != here) { if (dropFarStreamer) dropFarStreamer(s->name()); worlds.close(s, false); }
        if (here != &worlds.lobby()) { if (dropFarStreamer) dropFarStreamer(worlds.lobby().name()); worlds.lobby().close(); }
        portals.leaveRemote();                               // (the server tells us its realm: Msg::RealmState)
        portals.travel = PortalDirector::Travel();
        pauseMenu.setRemote(true);
        hud.devWorld = false;
        dev.attach(nullptr);
        for (auto& n : here->sim.npcs().all()) if (n->puppet) puppetDown[n->uuid] = n->ragdoll.isLimp();
        say("into " + joinedAddress + " as " + playingAs);
        return true;
    };
    // Each frame in our own world: the list asked for, the world watched, its clock
    auto tickWalk = [&](float frameDt) {
        if (walk.lister) {
            ClientWorld& L = *walk.lister;
            L.receive();
            walk.listWait += frameDt;
            if (L.listed) {
                const std::vector<serverworlds::Row> rows = serverworlds::parse(L.worldList);   // (busiest first)
                walk.lister.reset();
                serverworlds::remember(walk.address);
                walk.listed.clear();
                for (const serverworlds::Row& r : rows) walk.listed.push_back({ r.world, r.label });
                if (rows.empty()) { say(walk.address + " has no worlds a gate can open onto."); return; }
                portals.menuOpen = true; portals.sel = 0; portals.options.clear();
                portals.menuTitle = "Portal: " + walk.address;
                portals.menuLine = "Its worlds, the busiest first. The way stays open " + std::to_string((int)SERVER_WALK_SECONDS) + " seconds, for you alone.";
                for (const serverworlds::Row& r : rows) portals.options.push_back({ serverworlds::rowText(r), "walk:" + r.world + "\t" + r.label });
                portals.options.push_back({ "Cancel", "leave" });
            } else if (L.state == ClientWorld::State::Refused || L.state == ClientWorld::State::Closed || walk.listWait > 8.0f) {
                const std::string why = L.state == ClientWorld::State::Refused ? L.refusedWhy : "no answer";
                walk.lister.reset();
                say("The gate couldn't reach " + walk.address + ": " + why + ".");
            }
        }
        if (!walk.watch) return;
        Watch& W = *walk.watch;
        if (walk.farKnown) walk.left -= frameDt;
        else if ((walk.waited += frameDt) > 60.0f) { endWalk(walk.label + " didn't answer the gate."); return; }
        if (W.cw && (W.cw->state == ClientWorld::State::Refused || W.cw->state == ClientWorld::State::Closed)) {
            endWalk("The way to " + walk.label + " failed: " + (W.cw->refusedWhy.empty() ? std::string("the connection closed") : W.cw->refusedWhy) + ".");
            return;
        }
        if (here->name() != walk.from || walk.left <= 0.0f) { endWalk(walk.left <= 0.0f ? "The way to " + walk.label + " closes." : ""); return; }
        if (!walk.warned && walk.left < 10.0f) { walk.warned = true; say("The way to " + walk.label + " closes in 10 seconds."); }
        if (W.building) { W.cw->keepAlive(); return; }
        if (W.worker.joinable()) W.worker.join();
        W.cw->receive();
        if (W.cw->needsGenerator()) {
            W.building = true;
            ClientWorld* cw = W.cw.get();
            std::atomic<bool>* b = &W.building;
            W.worker = std::thread([cw, b] { cw->buildGenerator(); *b = false; });
            return;
        }
        if (!W.s->world) return;
        // its gate (the far world's RealmState: "gate <x y z> <axis> <side>")
        if (!walk.farKnown && W.cw->realmChanged) {
            W.cw->realmChanged = false;
            std::istringstream in(W.cw->realmText);
            for (std::string line; std::getline(in, line);) {
                std::istringstream ls(line);
                std::string k; Gate g;
                if (!(ls >> k) || k != "gate" || !(ls >> g.base.x >> g.base.y >> g.base.z >> g.axis >> g.side)) continue;
                walk.far = g; walk.farKnown = true;
                break;
            }
            if (walk.farKnown)
                if (GameSession* s = worlds.get(walk.from)) {
                    PortalEnd a = walk.near.end(), b = walk.far.end();
                    a.back = PortalEnd::Back::Turn;              // (either side of the arch leads in, as a gate's own pair)
                    b.world = "srv:" + walk.world;
                    s->portals.removeKind("server");
                    s->portals.add(a, b, false, "server");
                    say("The gate opens onto " + walk.label + " for " + std::to_string((int)SERVER_WALK_SECONDS) + " seconds. Walk through, only you can.");
                }
        }
        W.cw->advance(frameDt / PHYSICS_STEP);
        W.s->sim.day.time = W.cw->clockTime;
        auto& fs = farStreamers["srv:" + walk.world];
        if (!fs) {
            fs = std::make_unique<WorldStreamer>(*W.s->world, W.cw->chunkSource(), blockTable, lightTable(W.s));
            serversColumns(*fs, W.cw.get());
            const TerrainGenerator* g = W.s->gen.get();
            fs->flowAt = [g](int x, int z) { return g->flowAt(x, z); };
            fs->treesAt = [g](int cx, int cz) { auto t = std::make_shared<trees::Places>(); g->treesNear(cx * VOXEL_DIM - 2, cz * VOXEL_DIM - 2, cx * VOXEL_DIM + VOXEL_DIM + 1, cz * VOXEL_DIM + VOXEL_DIM + 1, *t); return std::shared_ptr<const trees::Places>(t); };
        }
        if (walk.farKnown) { const glm::ivec2 c = W.s->world->worldToChunk(walk.far.end().centre); fs->update(c.x, c.y); }
        syncPuppetsOf(*W.cw, *W.s, frameDt);
    };

    // ── The way home from a server, seamless ──────────────
    // (Eddie, 2026-12-20: "Seemless way home. Whether on a server or home, there needs to be a list of available
    // worlds and instances per save.") On a server we came to with our character (carrying), its gates' menus
    // list our home save's worlds too: the main island and its instances with a gate (homeRealm, read from
    // realm.dat). The one picked is opened here, behind the server's gate (a portal of kind "home" in our copy of
    // the server's world, kept through RealmState: applyRealm) for SERVER_WALK_SECONDS. Walking through: the
    // server's connection closes, the body is in our own world, and we're playing at home again, nothing loading.
    struct HomeWalk {
        std::string key, world, label, from;         // Realm::MAIN or an instance id; its world; what it's called; the server world's copy
        PortalLink link;
        float left = 0.0f;
        bool active() const { return !world.empty(); }
    } homeWalk;
    auto homeLabel = [&](const std::string& key) -> std::string {
        if (key == realm::Realm::MAIN) return "your island";
        const realm::Instance* i = homeRealm.find(key);
        const realm::DungeonKind* k = i ? realm::gDungeonKinds.find(i->kind) : nullptr;
        return k ? "your " + k->name : key;
    };
    // the home worlds a server's gate can open onto: (key, label)
    auto homeWorlds = [&]() {
        std::vector<std::pair<std::string, std::string>> out;
        if (!homeRealm.loaded()) return out;
        if (homeRealm.hasGate && homeRealm.gateBuilt) out.push_back({ realm::Realm::MAIN, homeLabel(realm::Realm::MAIN) });
        for (const realm::Instance& i : homeRealm.instances)
            if (homeRealm.hasGateway(i.id) && i.left > 0.0f) out.push_back({ i.id, homeLabel(i.id) });
        return out;
    };
    auto endHomeWalk = [&](const std::string& why) {
        if (!homeWalk.active()) return;
        if (here && here->name() == homeWalk.from) here->portals.removeKind("home");
        if (dropFarStreamer) dropFarStreamer(homeWalk.world);
        if (GameSession* s = worlds.get(homeWalk.world)) worlds.close(s, true);
        homeWalk = HomeWalk();
        if (!why.empty()) say(why);
    };
    // open the way from the server's gate here onto one of our home worlds
    auto startHomeWalk = [&](const std::string& key) {
        if (!remote || !carrying || serverHome.empty() || !homeRealm.loaded()) { say("you didn't come here through a gate"); return; }
        endHomeWalk("");
        // the server's gate nearest us
        const Gate* near = nullptr;
        for (const Gate& g : portals.remoteGates)
            if (!near || glm::length(g.centre() - player.position) < glm::length(near->centre() - player.position)) near = &g;
        if (!near || glm::length(near->centre() - player.position) > 160.0f) { say("There's no gate here to open."); return; }
        const realm::Instance* inst = key == realm::Realm::MAIN ? nullptr : homeRealm.find(key);
        if (key != realm::Realm::MAIN && !inst) { say("that world of yours isn't open any more"); return; }
        const std::string world = inst ? homeRealm.worldName(*inst) : homeRealm.main;
        std::string why;
        GameSession* s = worlds.open(world, homeRealm.dev, &why);
        if (!s || !s->world) { say("Your world couldn't open: " + why); return; }
        Gate far;
        if (!inst) { far.base = homeRealm.gate; far.axis = homeRealm.gateAxis; }
        else if (const dungeon::Run* r = s->dungeon(); r && r->hasEntryGate()) far = r->entryGate();
        else if (!portals.tripGate(*s, far)) { worlds.close(s, false); say("that world of yours has no gate"); return; }
        homeWalk.key = key; homeWalk.world = world; homeWalk.label = homeLabel(key); homeWalk.from = here->name();
        homeWalk.left = SERVER_WALK_SECONDS;
        PortalEnd a = near->end(), b = far.end();
        a.back = PortalEnd::Back::Turn;
        b.world = world;
        homeWalk.link.a = a; homeWalk.link.b = b; homeWalk.link.twoWay = false; homeWalk.link.kind = "home"; homeWalk.link.viewOnly = false;
        here->portals.removeKind("home");
        here->portals.add(a, b, false, "home");
        if (PortalLink* l = here->portals.findKind("home")) homeWalk.link = *l;
        // its far side drawn through the gate (and the streamer the world's when we cross)
        auto& fs = farStreamers[world];
        if (!fs) {
            fs = std::make_unique<WorldStreamer>(*s->world, s->chunkSource(), blockTable, lightTable(s), 2);
            fs->meshRadius = FAR_MESH_RADIUS;
            const TerrainGenerator* g = s->gen.get();
            fs->flowAt = [g](int x, int z) { return g->flowAt(x, z); };
            fs->treesAt = [g](int cx, int cz) { auto t = std::make_shared<trees::Places>(); g->treesNear(cx * VOXEL_DIM - 2, cz * VOXEL_DIM - 2, cx * VOXEL_DIM + VOXEL_DIM + 1, cz * VOXEL_DIM + VOXEL_DIM + 1, *t); return std::shared_ptr<const trees::Places>(t); };
            worlds.setStreamed(s, true);
        }
        say("The gate opens onto " + homeWalk.label + " for " + std::to_string((int)SERVER_WALK_SECONDS) + " seconds. Walk through, only you can.");
    };
    // each frame on a server: the way's clock, its far side streamed
    auto tickHomeWalk = [&](float frameDt) {
        if (!homeWalk.active()) return;
        if (!remote || here->name() != homeWalk.from || (homeWalk.left -= frameDt) <= 0.0f) { endHomeWalk(remote && homeWalk.left <= 0.0f ? "The way to " + homeWalk.label + " closes." : ""); return; }
        GameSession* s = worlds.get(homeWalk.world);
        auto fs = farStreamers.find(homeWalk.world);
        if (!s || !s->world || fs == farStreamers.end()) { endHomeWalk(""); return; }
        const glm::ivec2 c = s->world->worldToChunk(homeWalk.link.b.centre);
        fs->second->update(c.x, c.y);
        worlds.watch(s->name(), homeWalk.link.b.centre);
    };
    // through the server's gate into our own world: the server left, the body ours again
    auto crossHome = [&](const Simulation::Transfer& t) -> bool {
        GameSession* to = homeWalk.active() ? worlds.get(homeWalk.world) : nullptr;
        if (!to || !to->world || !remote) return false;
        saveCharacter(false);                                  // (the character as the server has it)
        GameSession* was = here;
        if (!Worlds::transfer(*here, *to, t)) return false;
        std::printf("walked home into %s (seamless): %.1f %.1f %.1f\n", to->name().c_str(), player.position.x, player.position.y, player.position.z);
        const std::string key = homeWalk.key, label = homeWalk.label, home = serverHome; const bool homeDev = serverHomeDev;
        homeWalk = HomeWalk();
        // the server's connection closes; our own game again
        remote->leave(); remote->receive();
        dropWatches();
        remote.reset();
        puppetDown.clear();
        player.riding = 0; player.rideSpeed = 0.0f; player.rideSide = 0;
        player.uuid = localUuid;
        pauseMenu.setRemote(false);
        carrying = false;
        hands.remote = nullptr;
        cookScreen.send = roastScreen.send = nullptr;
        marketScreen.send = bankScreen.send = tradeScreen.send = nullptr;
        dev.send = nullptr;
        serverHome.clear();
        portals.leaveRemote(); portals.realm.load(home, homeDev); portals.travel = PortalDirector::Travel(); portals.menuOpen = false;
        portals.realm.here = key == realm::Realm::MAIN ? std::string() : key;
        portals.realm.save();
        portals.cooldown = 3.0f;
        homeRealm = realm::Realm();
        switchFocus(to);
        if (key == realm::Realm::MAIN) worlds.pin(to);
        // the server's worlds, copied here: gone
        for (GameSession* s : worlds.all()) if (s->name().rfind("srv:", 0) == 0 || s == was) { if (dropFarStreamer) dropFarStreamer(s->name()); worlds.close(s, false); }
        if (&worlds.lobby() != here) { if (dropFarStreamer) dropFarStreamer(worlds.lobby().name()); worlds.lobby().nameRemote(""); worlds.lobby().close(); }
        say("home through the gate, into " + label);
        return true;
    };
    endWalkFn = [&](const std::string& why) { endWalk(why); endHomeWalk(""); };
    crossHomeFn = [&](const Simulation::Transfer& t) { return homeWalk.active() && t.world == homeWalk.world && crossHome(t); };

    // ── Draw the world ────────────────────────────────────
    // Used while playing and behind the pause menu
    std::vector<float> scriptFrames;          // a test script's `frames`: each frame's ms since the last one, and the grass's CPU share
    float scriptGrassSum = 0.0f, scriptGrassWorst = 0.0f;
    auto drawWorldScene = [&]() {
        if (!here->world || !streamer) return;

        float aspect = (float)gRenderer->getScreenWidth() /
                       (float)std::max(1,
                           gRenderer->getScreenHeight());
        gRenderer->setCamera(gCamShake.apply(camera), aspect);   // shaken by hits (a copy: the look itself never drifts)

        glm::ivec2 pc = here->world->worldToChunk(camera.position);

        // ── This frame's light and haze ───────────────────
        {
            FrameLight& fl = gFrameLight;
            fl.pools.count = 0;
            elements.collect(fl.pools, camera.position);
            for (const auto& bolt : here->sim.spells().bolts()) {
                if (!bolt.d) continue;
                if (const auto* e = elements.find(bolt.d->school))
                    fl.pools.add(camera.position, bolt.pos, e->radius * 0.8f, e->color * e->glow);
                else if (bolt.d->look.light > 0)
                    fl.pools.add(camera.position, bolt.pos, 4.f * bolt.d->look.light, bolt.d->look.color * 0.5f);
            }
            // the moon serpent's glow on the water and the shore, at night
            if (gSettings.runeGlow == 1 && gFrameLight.sky.night > 0.05f)
                for (const auto& np : here->sim.npcs().all())
                    if (np->chain && np->type && np->type->lights != glm::vec3(0.0f) && !np->dead())
                        for (size_t j = 1; j < np->chain->at.size(); j += 5) fl.pools.add(camera.position, np->chain->at[j], 34.0f, np->type->lights * (0.26f * gFrameLight.sky.night));
            // the will-o'-wisps: their flames, and their light on what's round them
            wisps.update(here->sim.npcs().all(), camera.position, frameDt, [&](const char* id, glm::vec3 at) { if (gSettings.particles > 0) gParticles.burst(id, at, { 0, 1, 0 }); });
            if (gSettings.runeGlow == 1)
                for (const auto& [id, l] : wisps.looks) fl.pools.add(camera.position, l.at, (30.0f + 14.0f * l.flare) * l.size, l.color * (l.lit * (0.55f + 0.5f * l.flare) * l.size));
            if (here->ground && gSettings.dropGlow)                   // (items waiting to be picked up: game/DropKinds.h)
                for (const auto& d : here->ground->all()) {
                    const drops::Kind& k = drops::gDropKinds.at(d.kind);
                    const int rk = drops::rarityOf(d.item);                   // (game/Rarity.h: its colour, and a rare ground one's own light)
                    const drops::Rarity& R = drops::gDropKinds.rarity(rk);
                    const float light = std::max(k.light, R.light);
                    const glm::vec3 col = rk > 0 ? R.color : k.color;
                    if (light > 0.0f && glm::length(d.pos - camera.position) < 180.0f) fl.pools.add(camera.position, d.pos, light, col * 0.7f);
                }
            // Use the last rendered wrist for lighting before the terrain pass.
            auto heldLight = [&](const Human& owner, const Character* body, glm::vec3 pos) {
                if (!body || owner.dead() || !body->posed() || glm::length(pos-camera.position) > 180.f) return;
                const auto* profile = weaponFx.find(body->heldModelId());
                if (!profile) return;
                const auto* e = elements.find(profile->element);
                const auto* model = gHeldModels.find(body->heldModelId());
                if (!e || !model || e->glow <= 0) return;
                BoneMats bones;
                if (body->hasWorldPose()) bones = body->worldPose();
                else worldBoneMatrices(body->getModel(), body->pose(), pos, bones);
                auto anchor = model->toWrist(body->getModel(), (profile->start + profile->end)*0.5f);
                glm::vec3 at(bones[B_WRIST_R] * body->heldTurn() * glm::vec4(anchor, 1.f));
                float gain = owner.attack.active() ? 1.25f + owner.attack.charge()*0.35f : 1.f;
                fl.pools.add(camera.position, at, e->radius * 0.87f, e->color * (gain * e->glow));
            };
            if (player.rules().hasBody) heldLight(player, playerBody.get(), controller.renderPosition);
            for (const auto& npc : here->sim.npcs().all()) {
                auto it = npcBodies.find(npc->uuid);
                if (it != npcBodies.end()) heldLight(*npc, it->second.get(), npc->position);
            }
            fl.coastal=gSettings.coastalAtmosphere && dynamic_cast<const CaribbeanGenerator*>(here->gen.get());
            const auto eyeCell=glm::ivec3(glm::floor(camera.position));
            const bool eyeUnder=here->world->typeAtVoxel(eyeCell.x,eyeCell.y,eyeCell.z)==BLOCK_WATER;
            eyeUnderNow=eyeUnder;
            fl.underwater=false;
            if (eyeUnder && gSettings.underwater == 1) {      // (render/Underwater.h, drawn at the scene's end)
                int top = eyeCell.y;
                while (top < eyeCell.y + 160 && here->world->typeAtVoxel(eyeCell.x, top + 1, eyeCell.z) == BLOCK_WATER) top++;
                fl.waterOver = (float)(top + 1);
                fl.waterSky = streamer ? std::max(0.12f, light::skyOf(streamer->lightAt(camera.position.x, fl.waterOver + 0.5f, camera.position.z)) / 15.0f) : 1.0f;
                fl.underwater = true;
            }
            fl.submerged=eyeUnder && (fl.coastal || fl.underwater);
            fl.outdoorLights=here->sim.day.outdoorLights();
            fl.sky = SkyState::at(here->sim.day.time);
            skyRenderer.style = gSettings.skyStyle;          // Settings > Sky (render/SkyBox.h)
            skyRenderer.tint(fl.sky);
            // clear air: only a thin haze, a little more where
            // the voxel chunks hand over to the distant terrain
            float edge = MESH_DISTANCE * (float)VOXEL_DIM;
            float farVox = gSettings.renderAll() ? 0.0f : gSettings.renderDistance * VOXEL_DIM;
            fl.fogDensity = farVox > 0.0f ? std::max(3.0e-5f, 2.6f / farVox) : 3.0e-5f;
            fl.seamStart = std::max(edge * 0.6f, edge - 300.0f);
            fl.seamEnd   = edge - 16.0f;
            fl.seamHaze  = 0.45f;
            // the land's sun and shade (render/TerrainLight.h): this world's, kept turning with the light
            fl.terrain = nullptr;
            // the corruption (world/Corruption.h; shaders/fog.glsl): the red ground, the veil, a red sky and light
            const corruption::State& cs = here->corruption;
            // The sky turns red the moment the pole is touched, all over the world (Eddie: "an abrupt transition
            // of the sky globally turning red ... is more striking"); the ground goes red as it's copied, out from
            // the pole; a ring glows on the ground at the circle, growing; when the circle is complete the mist
            // rises from it into a wall (Eddie: "slowly grow then dramatically rise and transport you"), and every
            // crossing happens behind it, the wall sinking back into the ground on the other side
            fl.corruptA = glm::vec4(0.0f); fl.corruptB = glm::vec4(0.0f);
            float red = cs.skyAmount();
            // the wall's top: a low band on the ring (growing as it spreads), risen high over the pole; sinking
            // (in the pocket, home again) back down into the ground
            const float ringLow = cs.ringGround() + 6.0f, ringHigh = cs.ringGround() + 34.0f, wallHigh = std::max(cs.centre.y, cs.ringGround()) + 260.0f;
            auto wallAt = [&](float up) { const float e = up * up * (3.0f - 2.0f * up); return glm::mix(ringHigh, wallHigh, e); };
            auto sinkAt = [&](float up) { const float e = up * up * (3.0f - 2.0f * up); return glm::mix(cs.ringGround() - 80.0f, wallHigh, e); };
            float redR = 0.0f, glow = 0.0f, top = ringLow, amt = 0.0f, mode = 0.0f;
            if (cs.pocket) {
                mode = 3.0f;
                float closing = 0.0f;                                  // (the trip home: rising over the instance's last 2 s)
                if (const realm::Instance* in = portals.realm.find(portals.realm.here); in && (in->cleared || in->closing))
                    closing = std::clamp(1.0f - in->left / 2.0f, 0.0f, 1.0f);
                const float up = std::max(corruptWall, closing);
                if (up > 0.0f) { top = sinkAt(up); amt = 1.0f; glow = 1.0f; }
            } else if (cs.phase == corruption::Phase::Spreading) {
                mode = 1.0f;
                const float f = std::clamp(cs.t / std::max(0.1f, cs.spreadSeconds), 0.0f, 1.0f);
                redR = glm::mix(8.0f, cs.radius, f);
                glow = 0.15f + 0.85f * f;
                top = glm::mix(ringLow, ringHigh, f); amt = 0.25f + 0.75f * f;      // (the ring's mist, slowly growing)
            } else if (cs.phase == corruption::Phase::Open) {
                mode = 1.0f; redR = cs.radius; glow = 1.0f;
                top = wallAt(corruptRise); amt = 1.0f;                    // (rising when it's just complete; else standing)
            } else if (cs.phase == corruption::Phase::Done && (corruptWall > 0.0f || corruptRed > 0.0f)) {   // (home from the pocket: the wall sinks, the red fades after it)
                mode = 1.0f; redR = cs.radius; glow = corruptWall; top = sinkAt(corruptWall); amt = corruptWall > 0.0f ? 1.0f : 0.0f; red = 1.0f;
            }
            if (mode > 0.0f) {
                fl.corruptA = glm::vec4(cs.centre.x, cs.centre.z, redR, mode);
                fl.corruptB = glm::vec4(cs.radius, top, glow, amt);
            }
            {   // its colours, by the pocket's kind (portals.toml)
                const realm::DungeonKind& pk = realm::gDungeonKinds.pocket(cs.kind);
                fl.corruptRing = pk.ring;
                fl.lawn = glm::vec4(0.0f);
                if (pk.lawn && mode > 0.0f) {                         // (home again: fading as the wall sinks)
                    fl.lawn = glm::vec4(cs.centre.x, cs.centre.z, cs.pocket ? 1.0e6f : redR, cs.phase == corruption::Phase::Done && !cs.pocket ? corruptRed : 1.0f);
                    fl.lawnPal[0] = pk.lawnBase; fl.lawnPal[1] = pk.lawnTip;
                }
            }
            // the lake turned to light (world/Corruption.h glow*): its ring now, the lake it's over, its colours; and at night
            // some of that light on the shore and on whoever's near it
            fl.glowLake = fl.glowPool = glm::vec4(0.0f); fl.eyeGlow = 0.0f;
            if (cs.glows())
                if (const auto* sg = dynamic_cast<const SliceGenerator*>(here->gen.get()); sg && sg->lakeCircle(cs.glowLake, fl.glowPool)) {
                    const realm::DungeonKind& gk = realm::gDungeonKinds.pocket(cs.glowKind);
                    fl.glowLake = glm::vec4(cs.glowFrom.x, cs.glowFrom.z, cs.glowRing(), 1.0f);
                    fl.glowPal[0] = gk.lakeDeep; fl.glowPal[1] = gk.lakeBright;
                    if (gSettings.glowWater == 1 && std::fabs(camera.position.y - fl.glowPool.w) < 90.0f) {
                        if (fl.submerged && camera.position.y < fl.glowPool.w + 1.0f && cs.glowsAt(camera.position) && sg->lakeWaterAt(cs.glowLake, camera.position.x, camera.position.z)) fl.eyeGlow = 1.0f;
                        const float bright = 0.12f + 0.75f * fl.sky.night;
                        for (int i = 0; i < 10; i++) {
                            const float a = 0.6283185f * (float)i, r = i % 2 ? 20.0f : 52.0f;
                            const glm::vec3 q(player.position.x + std::cos(a) * r, fl.glowPool.w + 3.0f, player.position.z + std::sin(a) * r);
                            if (cs.glowsAt(q) && sg->lakeWaterAt(cs.glowLake, q.x, q.z)) fl.pools.add(camera.position, q, 46.0f, fl.glowPal[1] * (0.45f * bright));
                        }
                    }
                }
            const auto look = [&]() {
                using namespace encounterSky;
                if (const pocket::Course* k = here->course()) {     // (a sky room or the duel's: its own, portals.toml arena / duel)
                    const realm::DungeonKind& pk = realm::gDungeonKinds.pocket(cs.kind);
                    for (int s = 0; s < 2; s++) {
                        const pocket::Arena& set = s ? k->duel : k->arena;
                        const auto& rooms = s ? pk.duel : pk.arena;
                        const int ri = set.roomAt(player.position);
                        if (ri >= 0 && ri < (int)rooms.size()) return Registry::named(rooms[(size_t)ri].sky);
                    }
                }
                if (red > 0.0f) {                                // (a pocket's own sky by its id, else every pole's)
                    auto it = rules.triggers.find(cs.kind);
                    return it != rules.triggers.end() ? it->second : Registry::lookup(rules.triggers, "golden_pole");
                }
                if (!rules.npcs.empty()) {
                    for (const auto& fight : here->sim.encounters().all()) {
                        if (fight.ended >= 0.0f || !fight.has(fight.players, player.uuid)) continue;
                        for (auto id : fight.active) {
                            const auto* npc = here->sim.npcs().find(id);
                            if (!npc || npc->dead()) continue;
                            auto it = rules.npcs.find(npc->typeId);
                            if (it != rules.npcs.end()) return it->second;
                        }
                    }
                }
                if (const auto* instance = portals.realm.find(portals.realm.here))
                    return Registry::lookup(rules.instances, instance->kind);
                return Look::World;
            }();
            // (fading: the sky it goes back to, kept to draw under it)
            const SkyState plainSky = fl.sky;
            const bool fading = cs.phase == corruption::Phase::Done && !cs.pocket && red > 0.0f && corruptRed < 1.0f;
            const float left = fading ? corruptRed * corruptRed * (3.0f - 2.0f * corruptRed) : 1.0f;
            if (look == encounterSky::Look::RedMoon) encounterSky::redMoon(fl.sky);
            if (look == encounterSky::Look::PurpleMoon) encounterSky::purpleMoon(fl.sky);
            if (look == encounterSky::Look::Day || look == encounterSky::Look::Night) {
                fl.sky = SkyState::at(look == encounterSky::Look::Day ? 0.5f : 0.0f);
                skyRenderer.tint(fl.sky);
            }
            {   // (after the sky's chosen: under a red or purple moon it's night, whatever the clock says)
                const realm::DungeonKind& pk = realm::gDungeonKinds.pocket(cs.kind);
                fl.corruptMist = glm::vec4(glm::mix(pk.mist, pk.mistNight, fl.sky.night), pk.blood * left);
            }
            skyFade = 1.0f;
            if (fading) { skyUnder = plainSky; skyOver = fl.sky; skyFade = left; fl.sky = SkyState::mix(plainSky, fl.sky, left); }
            if (farView) { farView->lightMap().update(fl.sky.lightDir()); fl.terrain = &farView->lightMap(); }
            skyRenderer.red = look == encounterSky::Look::RedMoon || look == encounterSky::Look::PurpleMoon ? 1.0f : 0.0f;
            fl.fantasyNight = skyRenderer.red > 0 ? fl.sky.night * (1.0f - left) : fl.sky.night;
            skyRenderer.moon = encounterSky::moonPaint(look);
            skyRenderer.camPos = camera.position;
            skyRenderer.corruptA = fl.corruptA; skyRenderer.corruptB = fl.corruptB; skyRenderer.corruptMist = glm::vec3(fl.corruptMist);
        }
        // the sky dome behind everything
        {
            glm::mat4 skyProj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, 0.5f, 10.0f);
            glm::mat4 v = glr->getViewMatrix();
            v[3] = glm::vec4(0, 0, 0, 1);
            if (skyFade < 1.0f) skyRenderer.drawFading(skyProj * v, skyUnder, skyOver, skyFade);
            else skyRenderer.draw(skyProj * v, gFrameLight.sky);
            // the sky walls show it (shaders/chunk.frag): only in a world with sky rooms, so no copy anywhere else
            const pocket::Course* rooms = here->course();
            glr->copySky(gSettings.skyWalls == 1 && rooms && (rooms->arena.on || rooms->duel.on));
        }
        // remembered ground and lights from the chunks baked
        // since last frame
        if (streamer->columnInfoVersion() != memorySeen) {
            memorySeen = streamer->columnInfoVersion();
            std::vector<int> changed;
            for (const auto& [idx, ci] : streamer->columnInfo()) {
                // the streamer keys by ChunkManager index (cx * Z + cz); memory by cz * X + cx
                int cx = idx / here->world->sizeZ(), cz = idx % here->world->sizeZ(), key = cz * here->world->sizeX() + cx;
                auto it = memory.columns.find(key);
                if (it != memory.columns.end() && it->second.summary == ci.summary) continue;
                // the sky world's far view: this chunk's real voxels, shrunk
                if (skyFar) if (Chunk* ch = here->world->getChunk(cx, cz)) skyFar->chunkChanged(cx, cz, *ch);
                if (memory.remember(key, ci.summary, ci.emitters)) changed.push_back(key);
            }
            if (farView && !changed.empty()) {
                auto sums = std::make_shared<FarTerrain::Summaries>();
                for (const auto& [k, c] : memory.columns) if (c.summary) (*sums)[k] = c.summary;
                farView->setSummaries(sums, changed);
            }
        }

        // The sun's shadow maps (render/Shadows.h; Settings > Shadows): the
        // sections round the camera as the sun sees them, depth only
        if (glr->beginShadows()) {
            // the sections with anything to cast, gathered once for both maps
            // (drawShadow then culls each against the map's own box of light)
            struct ShadowSec { const ChunkMesh* mesh; glm::vec3 origin; };
            static std::vector<ShadowSec> shadowSecs;
            shadowSecs.clear();
            const int reach = MESH_DISTANCE;
            for (int cx = pc.x - reach; cx <= pc.x + reach; cx++)
            for (int cz = pc.y - reach; cz <= pc.y + reach; cz++) {
                if (!streamer->hasMesh(cx, cz)) continue;
                for (int sy = 0; sy < SECTIONS; sy++) {
                    const ChunkMesh* mesh = streamer->getMesh(cx, sy, cz);
                    if (!mesh || mesh->isEmpty()) continue;
                    shadowSecs.push_back({ mesh, here->world->chunkOrigin(cx, cz) + glm::vec3(0.0f, (float)(sy * VOXEL_DIM), 0.0f) });
                }
            }
            for (int c = 0; c < gShadows.cascades; c++) {
                if (!glr->shadowLayerNeeded(c)) { glr->stats.shadowKept[c] = true; continue; }   // (the far map kept from a frame or two ago)
                glr->beginShadowLayer(c);
                static std::vector<const ShadowSec*> seen;
                seen.clear();
                for (const ShadowSec& q : shadowSecs) if (glr->shadowSectionVisible(q.origin)) seen.push_back(&q);
                for (int part = 0; part < OpenGLRenderer::SH_PARTS; part++) {
                    glr->beginShadowPart(part);
                    for (const ShadowSec* q : seen) glr->drawShadow(*q->mesh, q->origin);
                }
                gpuTimers.mark(c == 0 ? "shadow near" : "shadow far");
            }
            glr->endShadows();
        }
        gpuTimers.mark("shadows");

        // Distant terrain first, with its own clip planes,
        // stepping aside wherever voxel chunks are drawn.
        // Then the depth buffer is cleared, so the voxels
        // always draw over it.
        if (skyFar && !farView) {
            static std::vector<uint8_t> nearMask;
            nearMask.assign((size_t)here->world->sizeX() * here->world->sizeZ(), 0);
            for (int cx = pc.x - MESH_DISTANCE; cx <= pc.x + MESH_DISTANCE; cx++)
            for (int cz = pc.y - MESH_DISTANCE; cz <= pc.y + MESH_DISTANCE; cz++)
                if (streamer->hasMesh(cx, cz) && cx >= 0 && cz >= 0 && cx < here->world->sizeX() && cz < here->world->sizeZ())
                    nearMask[(size_t)cz * here->world->sizeX() + cx] = 1;
            skyFar->setNearMask(nearMask);
            skyFar->draw(glr->getViewMatrix(), Camera::FOV_DEG, aspect, camera.position);
            glm::mat4 farProj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                                 SkyFarView::NEAR_PLANE, SkyFarView::FAR_PLANE);
            distantLights.draw(memory, farProj * glr->getViewMatrix(), camera.position,
                               (MESH_DISTANCE - 0.5f) * VOXEL_DIM, gFrameLight.sky.night);
            glClear(GL_DEPTH_BUFFER_BIT);
        }
        if (farView) {
            static std::vector<uint8_t> nearMask;
            nearMask.assign((size_t)here->world->sizeX() * here->world->sizeZ(), 0);
            for (int cx = pc.x - MESH_DISTANCE; cx <= pc.x + MESH_DISTANCE; cx++)
            for (int cz = pc.y - MESH_DISTANCE; cz <= pc.y + MESH_DISTANCE; cz++)
                if (streamer->hasMesh(cx, cz))
                    nearMask[(size_t)cz * here->world->sizeX() + cx] = 1;
            farView->setNearMask(nearMask);
            farView->draw(glr->getViewMatrix(), Camera::FOV_DEG, aspect, camera.position,
                          OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity);
            // lights out beyond the voxel chunks, against the far terrain's depth
            glm::mat4 farProj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                                 FarTerrain::NEAR_PLANE, FarTerrain::FAR_PLANE);
            // the distant grass past the voxel chunks, in the far view's depth (its trees and hills in
            // front of it; the half over the chunks is drawn with the world)
            if (gSettings.grassDistant == 1 && gSettings.grassStyle > 0 && blockTable) {
                static const uint16_t farGrassId = gRegistry.getIDByName("grass");
                const BlockRenderInfo& gi = blockTable->get(farGrassId);
                const glm::u8vec3 gcol = glr->tileAverage(gi.tileX[FACE_TOP], gi.tileY[FACE_TOP]);   // (the textured look's tint)
                glr->drawGrassDistant(gSettings.grassStyle, glm::vec3(gcol) / 255.0f, 2, &farProj, farView->nearMaskTexture(), farView->worldChunks());
            }
            distantLights.draw(memory, farProj * glr->getViewMatrix(), camera.position,
                               (MESH_DISTANCE - 0.5f) * VOXEL_DIM, gFrameLight.sky.night);
            glClear(GL_DEPTH_BUFFER_BIT);
        }

        gpuTimers.mark("far land");
        // World pass: depth test + back-face culling ON
        glr->beginWorldDraw();
        glr->waterInline = false;                      // (the water's top comes after everything solid, below)

        // near to far: what's nearest fills the depth first, so the
        // pixels of what's behind it are thrown away before shading
        {
            struct Sec { float d; int cx, sy, cz; };
            static std::vector<Sec> secs;
            secs.clear();
            for (int cx = pc.x - MESH_DISTANCE; cx <= pc.x + MESH_DISTANCE; cx++)
            for (int cz = pc.y - MESH_DISTANCE; cz <= pc.y + MESH_DISTANCE; cz++) {
                // Not built yet (or outside the world) → skip
                if (!streamer->hasMesh(cx, cz)) continue;
                for (int sy = 0; sy < SECTIONS; sy++) {
                    const ChunkMesh* mesh = streamer->getMesh(cx, sy, cz);
                    if (!mesh || mesh->isEmpty()) continue;
                    glm::vec3 c = here->world->chunkOrigin(cx, cz) + glm::vec3(VOXEL_DIM * 0.5f, (sy + 0.5f) * VOXEL_DIM, VOXEL_DIM * 0.5f);
                    glm::vec3 dv = c - camera.position;
                    secs.push_back({ glm::dot(dv, dv), cx, sy, cz });
                }
            }
            std::sort(secs.begin(), secs.end(), [](const Sec& a, const Sec& b) { return a.d < b.d; });
            const bool occl = gSettings.occlusion != 0;
            if (occl) glr->occlusionFrom(camera.position);
            const bool byKind = gSettings.drawOrder == 1;     // (Settings > Speed > Draw order)
            static std::vector<OpenGLRenderer::WorldSec> worldSecs;
            worldSecs.clear();
            for (const Sec& q : secs) {
                const glm::vec3 origin = here->world->chunkOrigin(q.cx, q.cz) + glm::vec3(0.0f, (float)(q.sy * VOXEL_DIM), 0.0f);
                if (occl && glr->sectionInView(origin)) {
                    const uint64_t key = OpenGLRenderer::sectionKey(q.cx, q.sy, q.cz);
                    glr->queueOcclusion(key, origin);
                    if (glr->occludedSection(key, origin)) continue;     // (hidden behind others last time it was asked)
                }
                if (byKind) {
                    worldSecs.push_back({ streamer->getMesh(q.cx, q.sy, q.cz), origin,
                                          streamer->getLightTexture(q.cx, q.sy, q.cz), streamer->getCanopyTexture(q.cx, q.cz),
                                          streamer->getFlowTexture(q.cx, q.cz), streamer->getTintTexture(q.cx, q.sy, q.cz) });
                    continue;
                }
                glr->drawMesh(*streamer->getMesh(q.cx, q.sy, q.cz), origin,
                              streamer->getLightTexture(q.cx, q.sy, q.cz), streamer->getCanopyTexture(q.cx, q.cz),
                              streamer->getFlowTexture(q.cx, q.cz), streamer->getTintTexture(q.cx, q.sy, q.cz));
            }
            if (byKind) glr->drawWorldByKind(worldSecs);
            if (occl) {
                glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE);
                glr->runOcclusion(proj * glr->getViewMatrix());
            }
        }

        // Culling OFF again so the UI draws normally
        glr->endWorldDraw();
        glr->waterInline = true;
        gpuTimers.mark("world");

        // The player's body, posed from what it is doing this
        // frame. Animated whenever there is a body (the ragdoll
        // follows the animation even in first person); drawn
        // in third person.
        const GameModeRules rules = player.rules();
        // What any human is doing, for its animation (shared with
        // the simulation's poses: character/HumanAnim.h)
        auto animFor = [](const Human& h, bool combat, float pitch) { return animInputFor(h, combat, pitch); };
        // the drawn ground under a point (Settings > Ground: Smooth): where
        // feet go (render/SmoothMesher.h groundHeight; false: the voxels are it)
        const ChunkManager* groundWorld = here->world.get();
        // (the skin's quads kept between frames and between bodies: world/GroundCache.h;
        // started again for another world or another render table)
        static const void* feetWorld = nullptr; static const void* feetTable = nullptr;
        if (groundWorld != feetWorld || blockTable.get() != feetTable) { feetGround.kept.clear(); feetWorld = groundWorld; feetTable = blockTable.get(); }
        auto drawnGround = [&](float x, float y, float z, float& h) -> bool {
            if (gSettings.groundStyle != 1 || !groundWorld || !blockTable) return false;
            const BlockRenderTable& T = *blockTable;
            return feetGround.height(*groundWorld,
                [&](uint16_t id) { return T.get(id).opaque; }, [&](uint16_t id) { return T.get(id).smooth; },
                [](uint16_t id) { return id == BLOCK_WATER; },   // (the shore dips: SmoothMesher onShore)
                x, y, z, h, nullptr, 3);
        };
        // feet planted when standing or walking on the ground (not flying, rolling, lying, riding)
        auto plantable = [](const AnimInput& in) {
            return in.grounded && !in.flying && !in.lying && in.move == AnimInput::Move::None && in.down < 0.0f && !in.dead && in.getUp < 0.0f;
        };
        const double airTime=glfwGetTime();
        const auto airWind=wind::at(airTime);
        auto avatarAir=[&](Character& model,const Human& h) {
            model.breeze=glm::vec3(0);
            if (!model.isAvatar() || !streamer) return;
            auto e=h.position+glm::vec3(0,h.eyeHeight,0);
            float sky=light::skyOf(streamer->lightAt(e.x,e.y,e.z))/15.f;
            if (sky<=0) return;
            float canopy=streamer->canopyAt(e.x,e.y,e.z);
            float t=float(airTime)+.025f*glm::dot(airWind.dir,glm::vec2(e.x,e.z));
            float gust=1.f+.4f*std::sin(2.7f*t)+.2f*std::sin(5.1f*t);
            model.breeze=glm::vec3(airWind.dir.x,0,airWind.dir.y)*
                (6.f*gust*airWind.strength*sky*sky*(1.f-.7f*canopy));
        };
        if (rules.hasBody) {
            // (the start menu's scene: the one being made, or the one the cursor's on)
            const auto over = title.on && !title.edit ? title.looks.find(title.over) : title.looks.end();
            if (title.on && title.edit) playerBody->setAppearance(characterScreen.look(), hairMesh(), false, characterScreen.previewGear);
            else if (over != title.looks.end()) playerBody->setAppearance(over->second.look, hairMesh(), false, over->second.gear);
            else playerBody->setAppearance(player.appearance, hairMesh(), false, gearLooksOf(player.activeInventory()));
            const ItemDef* wielded = player.wielded();
            AnimInput in = animFor(player, player.combatStance || wielded, camera.pitch);
            if (title.on && title.edit) { const float yaw = in.facingYawDeg; in = title.editIn; in.facingYawDeg = yaw; }
            // the axe swing (game/AxeSwing.h): stops if the axe is
            // put away or the body is knocked down
            if (player.swing.active() &&
                (!player.holdingAxe() || player.ragdoll.controlsLocked() || !rules.worldInteraction))
                player.swing.cancel();
            in.swing = player.swing.t;
            in.carryAxe = player.holdingAxe() && !player.combatStance;
            if (player.riding) {                                    // on an ATV (sim/Atv.h): driving, a trick, an emote
                static const int driveClip = gAnims.find("Driving_Loop"), sitClip = gAnims.find("Sitting_Idle_Loop"),
                                 emoteClip = gAnims.find("Celebration");
                in.velocity = glm::vec3(0.0f); in.grounded = true; in.crouching = false; in.sprinting = false;
                int clip = driveClip >= 0 ? driveClip : sitClip;
                float at = (float)glfwGetTime();
                if (const Atv* ra = here->sim.atvById(player.riding)) {
                    int n = 0; const AtvTrick* T = atvTricks(n);
                    if (ra->trick >= 0) { const int c = gAnims.find(T[ra->trick % n].clip); if (c >= 0) { clip = c; at = ra->trickT; } }
                    else if (ra->emoteT > 0.0f && emoteClip >= 0) { clip = emoteClip; at = Atv::EMOTE_TIME - ra->emoteT; }
                }
                if (!player.attack.active() && clip >= 0) { in.activityClip = clip; in.activityTime = at; }
            }
            // what the right hand shows (items.toml held_model)
            {
                // what the simulation says is in hand (a spellbook while it casts)
                std::string held; bool fighting = false;
                Simulation::handsOf(player, held, fighting);
                playerBody->setHeldModel(held);
                playerBody->heldGrow = player.attack.grow(true);
            }
            // the left hand: the active off-hand slot
            // (in combat: the loadout's off hand, a shield …)
            playerBody->setOffhandModel(Simulation::offHandOf(player));
            if (title.on) { playerBody->setHeldModel(title.edit ? title.editHeld : std::string()); playerBody->setOffhandModel(""); if (title.edit) playerBody->setTalk(title.mouth, title.pose); }
            bool spotted=false;
            if (!player.dead() && playerBody->isAvatar()) {
                for (const auto& n:here->sim.npcs().all())
                    if (n->target==player.uuid && n->seesTarget && !n->dead()) {
                        spotted=true;
                        break;
                    }
            }
            playerBody->effects.observe(spotted,frameDt);
            avatarAir(*playerBody,player);
            reactToWorld(*playerBody,player,frameDt);
            auto* partner=talkingTo && playerBody->isAvatar() ? here->sim.npcs().find(talkingTo) : nullptr;
            float gaze=partner?conversationGaze(in,player,*partner):in.facingYawDeg-camera.yaw;
            playerBody->animate(in,frameDt,gaze,partner!=nullptr);
            if (plantable(in) && !player.riding) playerBody->plantFeet(controller.renderPosition, drawnGround, frameDt);

            // Ragdoll: follows this pose (at the physics position);
            // while it is visible (hit, limp, getting up) it is
            // drawn instead, blended between the last two ticks
            {
                const CharacterModel& model = playerBody->getModel();
                BoneMats target, drawn, out;
                worldBoneMatrices(model, playerBody->pose(), player.position, target);
                player.ragdoll.setModel(model);
                player.ragdoll.setTarget(target);
                worldBoneMatrices(model, playerBody->pose(), controller.renderPosition, drawn);
                if (player.ragdoll.renderBones(physicsTime / PHYSICS_STEP, drawn, out))
                    playerBody->setWorldPose(out);
                else
                    playerBody->clearWorldPose();

                // Axe: trace the blade's edge from last frame to this
                // one; the first solid voxel it passes is the hit
                AxeSwing& sw = player.swing;
                if (sw.active() && here->editor && here->structs) {    // (on a server, what it hits is a request: hands.axeHit)
                    const ItemDef& tool = player.activeInventory().heldDef();
                    const HeldModelDef* hm = gHeldModels.find(tool.heldModel);
                    std::vector<glm::vec3> bp = hm ? hm->edgePoints(model) : std::vector<glm::vec3>();
                    while (bp.size() < 3) bp.push_back(bp.empty() ? heldGrip(model) : bp.back());
                    std::array<glm::vec3, 3> now;
                    for (int k = 0; k < 3; k++) now[k] = glm::vec3(target[B_WRIST_R] * glm::vec4(bp[k], 1.0f));
                    if (sw.striking() && sw.traceValid && sw.lastStep > 0.0f) {
                        axeswing::BladeHit h = axeswing::trace(sw.lastBlade, now, sw.lastStep,
                            [&](glm::ivec3 v) { return here->physics->solidAt(v.x, v.y, v.z); });   // world and logs
                        // bodies: the first edge point inside someone
                        EntityId who = 0; float whoS = 2.0f; glm::vec3 whoAt(0), whoDir(0);
                        for (int k = 0; k < 3; k++) {
                            glm::vec3 d = now[k] - sw.lastBlade[k];
                            int steps = std::max(1, (int)std::ceil(glm::length(d) / 0.25f));
                            for (int i = 0; i <= steps; i++) {
                                float s = (float)i / steps;
                                if (s >= whoS) break;
                                glm::vec3 p = sw.lastBlade[k] + d * s;
                                if (EntityId id = here->sim.bodyAt(p, player.uuid)) { who = id; whoS = s; whoAt = p; whoDir = d; break; }
                            }
                        }
                        if (who && (!h.hit || whoS < h.s)) {
                            float speed = glm::length(now[1] - sw.lastBlade[1]) / std::max(sw.lastStep, 1e-4f);
                            float dmg = AxeSwing::damageFor(tool.toolPower, speed);
                            here->sim.toolHit(player.uuid, who, dmg, tool.poiseDamage * dmg / std::max(tool.toolPower, 1e-3f), whoAt, whoDir);
                            sw.hitDone = true;
                            sw.stop = AxeSwing::HITSTOP;
                        } else if (h.hit) {
                            sw.hitDone = true;
                            sw.stop = AxeSwing::HITSTOP;
                            hands.axeHit(player, *here->structs, *here->editor, h,
                                         player.activeInventory().heldDef().toolPower);
                        }
                    }
                    sw.lastBlade = now;
                    sw.traceValid = true;
                }
                sw.advance(frameDt);
            }
        }

        // Enemies: posed the same way, with their ragdolls
        {
            float alpha = std::clamp(physicsTime / PHYSICS_STEP, 0.0f, 1.0f);
            std::unordered_map<uint64_t, bool> alive;
            // this world's, and those near a portal's far end in another
            std::vector<Npc*> toPose;
            for (auto& np : here->sim.npcs().all()) toPose.push_back(np.get());
            for (const PortalLink& l : here->portals.links)
                if (!l.b.world.empty())
                    if (GameSession* fw = worlds.get(l.b.world))
                        for (auto& np : fw->sim.npcs().all())
                            if (glm::length(np->position - l.b.centre) < 140.0f) toPose.push_back(np.get());
            const auto tPose0 = std::chrono::steady_clock::now();
            tFeetMs = 0.0; tPosed = 0;
            for (Npc* npp : toPose) {
                Npc& n = *npp;
                if (n.type && !n.type->person()) continue;         // a slime: no skeleton (drawn below)
                tPosed++;
                alive[n.uuid] = true;
                auto& ch = npcBodies[n.uuid];
                if (!ch) ch = std::make_unique<Character>();
                {
                    std::vector<GearLook> gear;
                    for (const std::string& w : n.type ? n.type->wear : n.wearing)
                        if (uint16_t id = gItems.find(w); id && !gItems.get(id).gear.shape.empty()) gear.push_back(gItems.get(id).gear);
                    ch->setAppearance(n.appearance, hairMesh(), false, gear);
                }
                {
                    uint16_t wid = gItems.find(n.weaponItem);
                    ch->setHeldModel(wid ? gItems.get(wid).heldModel : std::string());
                    ch->heldGrow = n.attack.grow();
                    ch->setOffhandModel(Simulation::offHandOf(n));
                }
                avatarAir(*ch,n);
                reactToWorld(*ch,n,frameDt);
                // far off or out of view, its animation steps less often (the
                // time saved up, so it keeps pace); near and in view, every frame
                {
                    glm::vec3 d = n.position - camera.position;
                    const float dist = glm::length(d);
                    const bool behind = dist > 24.0f && glm::dot(d, camera.front) < 0.0f;
                    const int every = (dist>360.f || (behind && dist>100.f)) ? 8 : (behind || dist > 220.0f) ? 4 : dist > 100.0f ? 2 : 1;
                    float& owed = animOwed[n.uuid];
                    owed += frameDt;
                    const bool hurt = n.ragdoll.isLimp() || n.attack.active();
                    if (every == 1 || hurt || ((animFrame + (uint32_t)n.uuid) % (uint32_t)every) == 0 || !ch->posed()) {
                        AnimInput nin = animFor(n, true, 0.0f);
                        // another player on an ATV (a server's: Msg::Atvs): seated, as you are (the player's own above)
                        for (const auto& ra : here->sim.atvs()) {
                            if (ra->rider != n.uuid || n.attack.active()) continue;
                            static const int drive = gAnims.find("Driving_Loop"), sit = gAnims.find("Sitting_Idle_Loop");
                            int clip = drive >= 0 ? drive : sit; float at = (float)glfwGetTime();
                            int tn = 0; const AtvTrick* T = atvTricks(tn);
                            if (ra->trick >= 0 && tn) { const int c = gAnims.find(T[ra->trick % tn].clip); if (c >= 0) { clip = c; at = ra->trickT; } }
                            nin.velocity = glm::vec3(0.0f); nin.grounded = true; nin.crouching = false; nin.sprinting = false;
                            if (clip >= 0) { nin.activityClip = clip; nin.activityTime = at; }
                        }
                        const float stepDt = owed;
                        float glance=0;
                        bool listening=ch->isAvatar() && talkingTo && n.uuid==talkingTo;
                        // Presentation only. Never replace movement, combat, sleep or a conversation.
                        if (!listening && n.stateName=="routine" && !n.lying && nin.grounded &&
                            nin.activityClip<0 && !n.attack.active() && glm::length(n.velocity)<1.f) {
                            if(auto profile=shifts::find(n.typeId)) {
                                float hour=here->sim.day.time*24.f;
                                bool work=profile->working(hour) && glm::distance(n.position,n.home)<5.f;
                                const char* clip=work?profile->activity.c_str():nullptr;
                                if(!work && !profile->working(hour) && !profile->sleeping(hour)) {
                                    for(auto* other:toPose) if(other!=&n && other->stateName=="routine" &&
                                        !other->lying && glm::distance(other->position,n.position)<16.f &&
                                        glm::dot(n.facing,other->position-n.position)>0.f) {
                                        clip="Idle_Talking_Loop";
                                        break;
                                    }
                                }
                                if(clip) {
                                    int c=gAnims.find(clip);
                                    float t=std::fmod(float(glfwGetTime())+float(n.uuid%13),9.f);
                                    if(c>=0 && t<gAnims.info(c).duration) {
                                        nin.activityClip=c;
                                        nin.activityTime=t;
                                    }
                                }
                            }
                        }
                        if (listening) glance=conversationGaze(nin,n,player);
                        else if (ch->isAvatar() && ch->expression.speech>.04f) {
                            auto delta=player.position-n.position;
                            if (glm::dot(delta,delta)<64.f && delta.x*delta.x+delta.z*delta.z>.01f)
                                glance=nin.facingYawDeg-glm::degrees(std::atan2(delta.z,delta.x));
                        }
                        if (n.stormAge>=0) {
                            // Hold a planted combat stance instead of freezing a mid-swing pose.
                            nin=AnimInput{};
                            nin.facingYawDeg=glm::degrees(std::atan2(n.facing.z,n.facing.x));
                            nin.combat=true;
                            nin.stopped=n.stormAge>.35f;
                            ch->setTalk(0,faceCue::Focus);
                        }
                        if (n.roarLeft>0 && n.type && n.type->openingRoar>0 && !n.dead() && !n.stunned()) {
                            nin.roar=1.f-n.roarLeft/n.type->openingRoar;
                            ch->setTalk(nin.roar>.18f && nin.roar<.8f ? 1.f:0.f,faceCue::Angry);
                        }
                        ch->animate(nin,owed,glance,listening);
                        owed = 0.0f;
                        if (plantable(nin) && dist < 100.0f) {
                            const auto tf = std::chrono::steady_clock::now();
                            ch->plantFeet(glm::mix(n.prevPosition, n.position, alpha), drawnGround, stepDt);
                            tFeetMs += msSince(tf);
                        }
                    }
                }
                const CharacterModel& model = ch->getModel();
                BoneMats target, drawn, out;
                glm::vec3 at = glm::mix(n.prevPosition, n.position, alpha);
                worldBoneMatrices(model, ch->pose(), n.position, target);
                n.ragdoll.setModel(model);
                n.ragdoll.setTarget(target);
                worldBoneMatrices(model, ch->pose(), at, drawn);
                if (n.ragdoll.renderBones(alpha, drawn, out)) ch->setWorldPose(out);
                else ch->clearWorldPose();
            }
            for (auto it = npcBodies.begin(); it != npcBodies.end();)
                if (!alive.count(it->first)) { animOwed.erase(it->first); it = npcBodies.erase(it); } else ++it;
            tPoseMs = msSince(tPose0);
            animFrame++;
        }

        // Characters and loose objects are lit by the baked light
        // where they stand
        auto lightCharacters = [&](glm::vec3 feet, WorldStreamer* from = nullptr) {
            WorldStreamer* ls = from ? from : streamer.get();
            glm::vec3 at = feet + glm::vec3(0.0f, 9.0f, 0.0f);
            uint16_t L = ls->lightAt(at.x, at.y, at.z);
            float sky = light::skyOf(L) / 15.0f;
            const SkyState& ss = gFrameLight.sky;
            charRenderer.lightDir  = ss.lightDir();
            float shade = ls->canopyAt(at.x, at.y, at.z);
            glm::vec3 leafTint = glm::mix(glm::vec3(1.0f), glm::vec3(0.30f, 0.50f, 0.24f), shade);
            // behind a hill from the sun (Settings: Terrain shadows): the sky's part dimmer
            float sunVis = (gSettings.terrainShadows && gFrameLight.terrain && ls == streamer.get()) ? gFrameLight.terrain->sunAt(at) : 1.0f;
            charRenderer.skyTint   = ss.skyLight * leafTint * (sky * sky) * (0.75f + 0.25f * sunVis) + ss.ambient * 4.0f;
            glm::vec3 b(light::rOf(L) / 15.0f, light::gOf(L) / 15.0f, light::bOf(L) / 15.0f);
            // the same fade as the world's (Settings > Graphics > Light fade)
            charRenderer.blockTint = gSettings.lightCurve == 0 ? b * b * 1.3f : glm::pow(b, glm::vec3(1.1f)) * 1.1f;
            charRenderer.blockTint += gFrameLight.pools.sample(at) * 0.52f;
        };

        // ── Bodies at portals (world/PortalLinks.h) ───────
        // A body part way through an opening is in two places: what's
        // gone in is cut off on this side (bodyCut: a clip plane), and
        // drawn coming out of the far face (portalCopies: a copy moved by
        // the way through, cut to what's come out). The same for the half
        // still going in once its middle has crossed (Human::lastExit…).
        auto bodyCut = [&](GameSession* w, const Human& h, glm::vec3 at) -> glm::vec4 {
            glm::vec3 mid = at + glm::vec3(0.0f, h.height * 0.5f, 0.0f);
            PortalLink::Face f[2];
            for (const PortalLink& l : w->portals.links)
                for (int e = 0; e < 2; e++) {
                    if (!l.end(e).world.empty()) continue;
                    for (int i = 0, n = l.faces(e, f); i < n; i++) {
                        glm::vec3 q = f[i].in.local(mid);
                        if (q.z > 0.0f && q.z < PortalLinks::BODY_BAND && f[i].in.inside(q, 2.0f)) return f[i].in.plane();
                    }
                }
            if (glm::length(h.lastExitNormal) > 0.5f) {
                float q = glm::dot(mid - h.lastExitCentre, h.lastExitNormal);
                if (q > 0.0f && q < PortalLinks::BODY_BAND)
                    return glm::vec4(h.lastExitNormal, -glm::dot(h.lastExitNormal, h.lastExitCentre));
            }
            return glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        };
        struct BodyCopy { const Character* ch; glm::vec3 at; GameSession* into; glm::mat4 xf; glm::vec4 clip; glm::vec4 glow; };
        std::vector<BodyCopy> portalCopies;
        auto addCopies = [&](GameSession* w, const Human& h, const Character* ch, glm::vec3 at, glm::vec4 glow) {
            glm::vec3 mid = at + glm::vec3(0.0f, h.height * 0.5f, 0.0f);
            PortalLink::Face f[2];
            for (const PortalLink& l : w->portals.links)
                for (int e = 0; e < 2; e++) {
                    if (!l.end(e).world.empty()) continue;
                    for (int i = 0, n = l.faces(e, f); i < n; i++) {
                        glm::vec3 q = f[i].in.local(mid);
                        if (!(q.z > 0.0f && q.z < PortalLinks::BODY_BAND && f[i].in.inside(q, 2.0f))) continue;
                        GameSession* to = f[i].out.world.empty() ? w : worlds.get(f[i].out.world);
                        if (!to) return;
                        portalCopies.push_back({ ch, at, to, PortalLink::through(f[i].in, f[i].out), f[i].out.plane(), glow });
                        return;
                    }
                }
            if (glm::length(h.lastExitNormal) > 0.5f) {                   // just out of one: the half still going in
                float q = glm::dot(mid - h.lastExitCentre, h.lastExitNormal);
                if (!(q > 0.0f && q < PortalLinks::BODY_BAND)) return;
                GameSession* from = h.lastPortalFrom.empty() ? w : worlds.get(h.lastPortalFrom);
                if (!from) return;
                glm::mat4 xf = glm::inverse(h.lastPortal);
                glm::vec3 c = glm::vec3(xf * glm::vec4(h.lastExitCentre, 1.0f));
                glm::vec3 n = glm::mat3(xf) * -h.lastExitNormal;
                portalCopies.push_back({ ch, at, from, xf, glm::vec4(n, -glm::dot(n, c)), glow });
            }
        };
        {
            const float a2 = std::clamp(physicsTime / PHYSICS_STEP, 0.0f, 1.0f);
            auto npcsOf = [&](GameSession* w) {
                if (w->portals.empty() && worlds.all().size() < 2) return;
                for (auto& np : w->sim.npcs().all()) {
                    auto it = npcBodies.find(np->uuid);
                    if (it == npcBodies.end()) continue;
                    addCopies(w, *np, it->second.get(), glm::mix(np->prevPosition, np->position, a2), gOutlineFx.glowFor(*np));
                }
            };
            // you: only when your body's drawn (in first person the copy's
            // head would be round the camera over there)
            if (rules.hasBody && controller.usingThirdPerson(rules) && controller.bodyVisible())
                addCopies(here, player, playerBody.get(), controller.renderPosition, gOutlineFx.glowFor(player));
            npcsOf(here);
            for (auto& fsEntry : farStreamers) if (GameSession* w = worlds.get(fsEntry.first)) npcsOf(w);
        }
        // the copies come out in world 'w', seen through 'vp' from 'eye'
        auto drawCopies = [&](GameSession* w, const glm::mat4& vp, glm::vec3 eye, WorldStreamer* ls) {
            for (const BodyCopy& c : portalCopies) {
                if (c.into != w || !c.ch) continue;
                lightCharacters(glm::vec3(c.xf * glm::vec4(c.at, 1.0f)), ls);
                charRenderer.xform = c.xf; charRenderer.clip = c.clip;
                charRenderer.draw(*c.ch, vp, c.at, eye, OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity);
            }
            charRenderer.resetPortal();
        };

        // A body with no skeleton (npcs.toml body: a slime): three
        // stacked boxes for a rounded blob, two eyes on the side it
        // faces. Squashed on the ground (harder just after landing
        // and just before a hop), stretched in the air, flat when
        // dead; lit by the baked light where it is
        // A will-o'-wisp: a small bright core, two crossed boxes turning, bigger as it flares (render/WispView.h)
        auto drawWisp = [&](const Npc& n, glm::vec3 at, const glm::mat4& vp) {
            auto it = wisps.looks.find(n.uuid);
            if (n.dead() || it == wisps.looks.end() || it->second.lit < 0.04f) return;
            const WispView::Look& l = it->second;
            const float s = l.size * l.lit * (1.0f + 0.7f * l.flare) * (1.0f + 0.08f * std::sin((float)glfwGetTime() * 9.0f + (float)(n.uuid % 31)));
            const float turn = std::fmod((float)glfwGetTime() * (70.0f + 260.0f * l.flare), 360.0f);
            const glm::vec3 mid = at + glm::vec3(0.0f, n.standHeight * 0.5f, 0.0f), core = glm::mix(l.color, glm::vec3(1.0f), 0.45f) * 1.7f;
            blobs.draw(vp, mid - glm::vec3(0, 1.25f * s, 0), glm::vec3(1.3f, 2.5f, 1.3f) * s, turn, core);
            blobs.draw(vp, mid - glm::vec3(0, 0.8f * s, 0), glm::vec3(2.0f, 1.6f, 2.0f) * s, turn + 45.0f, l.color * 1.35f);
        };
        auto drawBlob = [&](const Npc& n, glm::vec3 at, const glm::mat4& vp) {
            if (n.type->wisp.on) { drawWisp(n, at, vp); return; }
            const NpcType& t = *n.type;
            float w = t.bodyWidth > 0.0f ? t.bodyWidth : n.hitRadius * 2.0f, h = n.standHeight;
            float sy = 1.0f;
            if (n.dead()) sy = 0.35f;
            else if (!n.grounded) sy = 1.0f + std::clamp(std::fabs(n.velocity.y) / 45.0f, 0.0f, 0.35f);
            else if (n.hop.on && n.hop.every > 0.0f && !n.puppet) {     // (a server's slime: its hop timer isn't sent)
                float f = std::clamp(n.hop.wait / n.hop.every, 0.0f, 1.0f);    // 1 just landed .. 0 about to hop
                sy = 1.0f - 0.24f * f * f * f * f - 0.18f * (1.0f - f) * (1.0f - f) * (1.0f - f) * (1.0f - f);
            }
            float sx = 1.0f / std::sqrt(sy);                                  // the same volume
            uint16_t L = streamer ? streamer->lightAt(at.x, at.y + h * 0.5f, at.z) : (uint16_t)0xFFFF;
            float sky = light::skyOf(L) / 15.0f, blk = std::max({ light::rOf(L), light::gOf(L), light::bOf(L) }) / 15.0f;
            float lit = std::clamp(std::max(sky * gFrameLight.sky.skyLight.y * 1.1f + 0.12f, blk), 0.12f, 1.0f);
            glm::vec3 col = t.color * lit * (n.dead() ? 0.55f : 1.0f);
            if (n.sinceHurt < 0.15f && !n.dead()) col = glm::mix(col, glm::vec3(1.0f), 0.6f);   // a flash when hit
            glm::vec3 f(n.facing.x, 0.0f, n.facing.z);
            f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(1, 0, 0);
            float yaw = glm::degrees(std::atan2(f.z, f.x));
            float H = h * sy, W = w * sx;
            // the outline first (the toon edge lines, like the characters')
            const glm::vec3 LINE(0.03f, 0.04f, 0.03f);
            const float T = 0.28f;
            blobs.drawOutline(vp, at, { W, H * 0.55f, W }, yaw, LINE, T);
            blobs.drawOutline(vp, at + glm::vec3(0, H * 0.55f, 0), { W * 0.78f, H * 0.3f, W * 0.78f }, yaw, LINE, T);
            blobs.drawOutline(vp, at + glm::vec3(0, H * 0.85f, 0), { W * 0.45f, H * 0.15f, W * 0.45f }, yaw, LINE, T);
            blobs.draw(vp, at, { W, H * 0.55f, W }, yaw, col);
            blobs.draw(vp, at + glm::vec3(0, H * 0.55f, 0), { W * 0.78f, H * 0.3f, W * 0.78f }, yaw, col * 1.06f);
            blobs.draw(vp, at + glm::vec3(0, H * 0.85f, 0), { W * 0.45f, H * 0.15f, W * 0.45f }, yaw, col * 1.12f);
            if (n.dead()) return;
            glm::vec3 right(-f.z, 0.0f, f.x);
            for (float side : { -1.0f, 1.0f })
                blobs.draw(vp, at + f * (W * 0.5f) + right * (side * W * 0.2f) + glm::vec3(0, H * 0.42f, 0),
                           { 0.5f, std::max(0.6f, H * 0.2f), 0.6f }, yaw, glm::vec3(0.05f, 0.07f, 0.05f));
        };

        // ── Roofs: one sloped surface over each roof piece's
        //    steps, eaves overhanging (render/RoofRenderer.h) ─
        if (gSettings.roofStyle == 1 && here->structs && streamer && glr->hasAtlas()) {
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                              Camera::NEAR_PLANE, Camera::FAR_PLANE);
            PropLightFn lightAt = [&](glm::vec3 p) {
                uint16_t L = streamer->lightAt(p.x, p.y, p.z);
                PropLightSample s;
                s.r = (uint8_t)light::rOf(L); s.g = (uint8_t)light::gOf(L); s.b = (uint8_t)light::bOf(L);
                s.sky = (uint8_t)light::skyOf(L);
                s.shade = std::clamp(streamer->canopyAt(p.x, p.y, p.z), 0.0f, 1.0f);
                return s;
            };
            roofs.draw(*here->structs, here->plans.get(), glr->getViewMatrix(), proj, camera.position, glr->getAtlas(), lightAt);
        }

        // ── The hammer's piece, as it will be: a ghost of its voxels,
        //    so the outside (timber, inlay) and the inside (paint,
        //    panels) can be told apart before it's placed ─
        if (hands.hammerActive && hands.previewHas && rules.worldInteraction && build.mode == HammerMode::Piece &&
            streamer && glr->hasAtlas()) {
            if (const StructureType* t = build.type()) {
                std::string key = std::to_string(t->id) + "|" + build.shownSpec + "|" + std::to_string(build.shownRot);
                const VoxelVolume& v = gStructures.shape(t->id, build.shownSpec, 0, build.shownRot);
                if (key != ghostKey) {
                    std::vector<VoxelPiece> pieces;
                    for (int y = 0; y < v.size.y; y++) for (int z = 0; z < v.size.z; z++) for (int x = 0; x < v.size.x; x++)
                        if (uint16_t b = v.at(x, y, z)) pieces.push_back({ { x, y, z }, b });
                    props.buildVoxels(ghost, pieces);
                    ghostKey = key;
                    ghostLitAt = glm::ivec3(1 << 30);
                }
                glm::ivec3 lo = hands.previewSpot - v.anchor;
                glm::mat4 M = glm::translate(glm::mat4(1.0f), glm::vec3(lo));
                glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                                  Camera::NEAR_PLANE, Camera::FAR_PLANE);
                props.begin(glr->getViewMatrix(), proj, camera.position, glr->getAtlas());
                if (lo != ghostLitAt) {
                    PropLightFn lightAt = [&](glm::vec3 p) {
                        uint16_t L = streamer->lightAt(p.x, p.y, p.z);
                        PropLightSample s;
                        s.r = (uint8_t)light::rOf(L); s.g = (uint8_t)light::gOf(L); s.b = (uint8_t)light::bOf(L);
                        s.sky = (uint8_t)std::max(8, (int)light::skyOf(L));   // (inside the ghost the world is solid)
                        s.shade = 0.0f;
                        return s;
                    };
                    props.relight(ghost, M, lightAt);
                    ghostLitAt = lo;
                }
                props.drawGhost(ghost, M, hands.previewWhy.empty() ? 0.72f : 0.4f);
                props.end();
            }
        }

        // ── Woodcutting: logs, wood on the ground, leaves and
        //    chips (world/Woodcutting.h), drawn like the world ─
        if (here->wood && glr->hasAtlas()) {
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                              Camera::NEAR_PLANE, Camera::FAR_PLANE);
            glm::mat4 view = glr->getViewMatrix();
            float alpha = physicsTime / PHYSICS_STEP;
            // the baked light at a point, as the chunk shader reads it
            PropLightFn lightAt = [&](glm::vec3 p) {
                uint16_t L = streamer->lightAt(p.x, p.y, p.z);
                PropLightSample s;
                s.r = (uint8_t)light::rOf(L); s.g = (uint8_t)light::gOf(L); s.b = (uint8_t)light::bOf(L);
                s.sky = (uint8_t)light::skyOf(L);
                s.shade = std::clamp(streamer->canopyAt(p.x, p.y, p.z), 0.0f, 1.0f);
                return s;
            };
            props.begin(view, proj, camera.position, glr->getAtlas());
            std::unordered_map<uint32_t, bool> alive;
            for (const auto& lg : here->wood->allLogs()) {
                alive[lg->id] = true;
                PropRenderer::Mesh& m = logMeshes[lg->id];
                if (!m.count) props.buildVoxels(m, lg->body.voxels());
                glm::mat4 M = lg->body.transform(lg->body.settled() ? 1.0f : alpha);
                if (m.litFor != lg->moved) { props.relight(m, lg->body.transform(), lightAt); m.litFor = lg->moved; }
                props.draw(m, M);
            }
            for (auto it = logMeshes.begin(); it != logMeshes.end();)
                if (!alive.count(it->first)) { it->second.release(); it = logMeshes.erase(it); }
                else ++it;
            // ATVs (sim/Atv.h): the body, and its four wheels steered, spun and on their springs
            if (!here->sim.atvs().empty()) {
                if (!atvBodyMesh.count) props.buildVoxels(atvBodyMesh, atvmodel::body());
                if (!atvWheelMesh.count) props.buildVoxels(atvWheelMesh, atvmodel::wheel());
                for (const auto& a : here->sim.atvs()) {
                    const glm::mat4 M = a->modelAt(alpha);
                    props.relight(atvBodyMesh, M, lightAt);
                    props.draw(atvBodyMesh, M);
                    const float ax[4] = { Atv::AXLE_X, Atv::AXLE_X, -Atv::AXLE_X, -Atv::AXLE_X }, az[4] = { -Atv::AXLE_Z, Atv::AXLE_Z, -Atv::AXLE_Z, Atv::AXLE_Z };
                    for (int i = 0; i < 4; i++) {
                        glm::mat4 W = glm::translate(M, glm::vec3(ax[i], -a->wheelExt[i], az[i]));
                        if (i < 2) W = glm::rotate(W, -a->steerAngle, glm::vec3(0, 1, 0));
                        W = glm::rotate(W, -a->wheelSpin, glm::vec3(0, 0, 1));
                        W = glm::translate(W, glm::vec3(0.0f, 0.0f, -0.5f));
                        props.relight(atvWheelMesh, W, lightAt);
                        props.draw(atvWheelMesh, W);
                    }
                }
            }
            // Dropped items (game/DropKinds.h): blocks as little blocks (wood: short lengths of log), the rest
            // after, as models
            auto dropPose = [&](const GroundItems::Item& d, const drops::Kind& k) {
                const float t = (float)glfwGetTime() + (float)(d.id % 97) * 0.7f;
                glm::mat4 M = glm::translate(glm::mat4(1.0f), d.pos + glm::vec3(0.0f, k.falls ? 0.0f : k.bob * std::sin(t * 1.7f), 0.0f));
                const float turn = !k.falls ? t * k.spin : d.resting || here->ground->mirrored ? (float)((d.item * 37 + (int)(d.pos.x * 7)) % 360) : d.age * 160.0f;
                return glm::scale(glm::rotate(M, glm::radians(turn), glm::vec3(0, 1, 0)), glm::vec3(k.size));
            };
            for (const auto& d : here->ground->all()) {
                uint16_t blk = gItems.get(d.item).blockID;
                if (!blk || glm::length(d.pos - camera.position) > DROP_DRAW) continue;
                const drops::Kind& k = drops::gDropKinds.at(d.kind);
                glm::mat4 M = glm::scale(dropPose(d, k), k.falls ? glm::vec3(1.8f, 1.2f, 1.2f) : glm::vec3(1.8f));
                props.drawBlock(blk, M, lightAt(d.pos + glm::vec3(0, 0.8f, 0)));
            }
            for (const auto& pt : here->wood->allParticles()) {     // leaves are flat, chips chunky
                float fade = std::min(1.0f, pt.life / (0.3f * pt.maxLife));
                glm::mat4 M = glm::translate(glm::mat4(1.0f), pt.p);
                M = glm::rotate(M, pt.spin * pt.life, glm::normalize(glm::vec3(0.3f, 1.0f, 0.5f)));
                glm::vec3 sc = pt.drag > 0.0f ? glm::vec3(1.0f, 0.18f, 1.0f) : glm::vec3(1.0f);
                M = glm::scale(M, sc * pt.size * fade);
                props.drawBlock(pt.block, M, lightAt(pt.p));
            }
            props.end();
            bool dropsBegun = false;
            for (const auto& d : here->ground->all()) {
                const ItemDef& def = gItems.get(d.item);
                const float away = glm::length(d.pos - camera.position);
                if (away > DROP_DRAW) continue;
                const drops::Kind& k = drops::gDropKinds.at(d.kind);
                const int rk = drops::rarityOf(d.item);                         // a glow colour by how rare it is (drops.toml [[rarity]])
                const drops::Rarity& R = drops::gDropKinds.rarity(rk);
                const float glowBy = std::max(k.glow, R.glow);
                const glm::vec3 glowCol = rk > 0 ? R.color : k.color;
                const bool glows = glowBy > 0.0f && gSettings.dropGlow;
                if (!def.blockID) {
                    if (!dropsBegun) { dropRenderer.begin(view, proj, camera.position); dropsBegun = true; }
                    glm::mat4 M = dropPose(d, k);
                    if (k.falls) M = glm::rotate(glm::translate(M, glm::vec3(0.0f, 0.9f, 0.0f)), glm::radians(68.0f), glm::vec3(1, 0, 0));   // (lying, propped on the grass)
                    else if (!def.heldModel.empty()) M = glm::rotate(M, glm::radians(18.0f), glm::vec3(0, 0, 1));                    // (hanging a little askew)
                    const float pulse = 0.85f + 0.15f * std::sin((float)glfwGetTime() * 2.4f);
                    dropRenderer.draw(def, M, lightAt(d.pos + glm::vec3(0, 0.8f, 0)), glows ? glowCol * (glowBy * pulse) : glm::vec3(0.0f));
                }
                if (glows && k.glow > 0.0f && !k.particles.empty() && gSettings.particles > 0 && away < 160.0f) {
                    static std::mt19937 dropRng(77u);
                    if (std::uniform_real_distribution<float>(0.0f, 1.0f)(dropRng) < k.rate * frameDt)
                        gParticles.burst(k.particles, d.pos - glm::vec3(0.0f, 1.5f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                }
            }
            if (dropsBegun) dropRenderer.end();
            // "+3 Log" when wood is picked up
        }
        auto drawWeaponFx = [&](const Human& h, const Character& ch, glm::vec3 at, const glm::mat4& vp) {
            if (gSettings.particles <= 0 || h.dead() || !ch.posed() || glm::length(at - camera.position) > 160.f) return;
            const auto* look = weaponFx.find(ch.heldModelId());
            if (!look) return;
            const auto* held = gHeldModels.find(ch.heldModelId());
            if (!held) return;
            BoneMats bones;
            if (ch.hasWorldPose()) bones = ch.worldPose();
            else worldBoneMatrices(ch.getModel(), ch.pose(), at, bones);
            const glm::mat4 wrist = bones[B_WRIST_R] * ch.heldTurn();
            const auto& a = h.attack;
            const bool swinging = a.active() && a.def().blade && a.t >= a.def().activeStart - 0.06f && a.t < a.def().activeEnd + 0.06f;
            weaponFx.draw(*look, h.uuid, std::max(h.focus / 3.f, a.active() ? a.charge() : 0.f), swinging, gParticles,
                [&](glm::vec3 p) { return glm::vec3(wrist * glm::vec4(held->toWrist(ch.getModel(), p), 1.f)); },
                [&](glm::vec3 p, glm::vec3 q, float width, glm::vec3 color) { blobs.beam(vp, p, q, width, color); });
        };
        if (rules.hasBody &&
            controller.usingThirdPerson(rules) &&
            controller.bodyVisible()) {
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                              Camera::NEAR_PLANE, Camera::FAR_PLANE);
            glm::mat4 view = glr->getViewMatrix();
            lightCharacters(controller.renderPosition);   // from the baked layer where the body stands
            const glm::vec4 cut = bodyCut(here, player, controller.renderPosition);
            charRenderer.clip = cut;
            charRenderer.draw(*playerBody, proj * view, controller.renderPosition, camera.position,
                              OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity);
            charRenderer.resetPortal();
            drawWeaponFx(player, *playerBody, controller.renderPosition, proj * view);
            // toon edge lines (hidden behind anything in front)
            int fw = glr->sceneW(), fh = glr->sceneH(), tw = glr->targetW(), th = glr->targetH();
            CharacterRenderer::Placed me{ playerBody.get(), controller.renderPosition, gOutlineFx.glowFor(player) };
            me.clip = cut;
            charRenderer.drawEdges({ me }, view, proj, 0, 0, fw, fh, tw, th, edgeStyle());
        }

        // Enemies
        hud.enemyBars.clear();
        hud.lockMarker.on = false;
        bool bossShown = false;
        if (!here->sim.npcs().all().empty()) {
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                              Camera::NEAR_PLANE, Camera::FAR_PLANE);
            glm::mat4 view = glr->getViewMatrix();
            float alpha = std::clamp(physicsTime / PHYSICS_STEP, 0.0f, 1.0f);
            std::vector<CharacterRenderer::Placed> placed;
            for (auto& np : here->sim.npcs().all()) {
                const bool blob = np->type && !np->type->person();
                auto it = npcBodies.find(np->uuid);
                if (it == npcBodies.end() && !blob) continue;
                glm::vec3 at = glm::mix(np->prevPosition, np->position, alpha);
                if (glm::length(at - camera.position) > (np->serpent ? 600.0f : 220.0f)) continue;
                const MonsterModel* mm = blob && !np->type->model.empty() ? gMonsters.find(np->type->model) : nullptr;
                if (mm && np->chain) {
                    // a line of bones (entity/ChainBody.h): the model skinned to them
                    const ChainBody& ch = *np->chain;
                    std::vector<glm::mat4>& skin = monSkins[np->uuid];
                    chainSkin(ch, *mm, alpha, np->dead() ? 0.0f : (float)glfwGetTime(), skin);
                    // (in the light over the water: its head under, it isn't all in the dark)
                    lightCharacters(np->serpent && np->serpent->found && !np->serpent->ashore ? glm::vec3(at.x, std::max(at.y, np->serpent->middle.y - 2.0f), at.z) : at);
                    charRenderer.clip = bodyCut(here, *np, at);
                    // the moon serpent's own light, as night falls (npcs.toml body.lights; Settings > Rune glow)
                    CharacterRenderer::MonsterRune lights;
                    lights.color = np->type->lights; lights.eyes = np->dead() ? 0.0f : std::clamp(gFrameLight.sky.night, 0.0f, 1.0f);
                    const bool lit = lights.color != glm::vec3(0.0f) && lights.eyes > 0.0f;
                    charRenderer.runeGlow = gSettings.runeGlow;
                    const bool hurt = ch.hitAge < 0.13f && !np->dead();        // (brighter for its head: the critical spot)
                    charRenderer.drawMonster(*mm, skin, proj * view, camera.position, OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity,
                                             hurt ? (ch.critical(ch.lastHit) ? glm::vec4(1.0f, 0.86f, 0.45f, 0.6f) : glm::vec4(1.0f, 1.0f, 1.0f, 0.22f)) : glm::vec4(0.0f), lit ? &lights : nullptr);
                    const glm::vec4 cut = charRenderer.clip;
                    charRenderer.resetPortal();
                    float close = 1e9f;
                    for (const glm::vec3& j : ch.at) close = std::min(close, glm::length(j - camera.position));
                    const glm::vec4 glow = gOutlineFx.glowFor(*np);
                    if (close < EDGE_RANGE || glow.a > 0.0f) {
                        placed.push_back({ nullptr, at, glow });
                        placed.back().clip = cut; placed.back().mon = mm; placed.back().skin = &skin;
                    }
                    // splashes where it breaks the surface, in or out
                    if (np->serpent && np->serpent->found) {
                        std::vector<uint8_t>& over = chainOver[np->uuid];
                        const bool fresh = over.size() != ch.at.size();
                        if (fresh) over.assign(ch.at.size(), 0);
                        const float top = np->serpent->middle.y;
                        for (size_t j = 0; j < ch.at.size(); j++) {
                            const uint8_t up = ch.at[j].y > top;
                            const float v = (ch.at[j].y - ch.was[j].y) / PHYSICS_STEP;
                            if (!fresh && up != over[j] && std::fabs(v) > 9.0f)
                                gParticles.burst("water_splash", glm::vec3(ch.at[j].x, top, ch.at[j].z), glm::vec3(0, 1, 0), 1.0f, 1.0f, std::clamp(std::fabs(v) / 22.0f, 0.5f, 2.6f));
                            over[j] = up;
                        }
                    }
                } else if (mm) {
                    // a monster model: its own clips, the characters' toon light and lines
                    const Npc& n = *np;
                    MonsterAnimInput mi;
                    mi.dead = n.dead(); mi.seed = (uint32_t)n.uuid;
                    mi.sinceHurt = n.sinceHurt;
                    mi.attacking = n.hop.lunging || n.attack.active() || n.swing >= 0;
                    if (n.swing >= 0 && n.swing < (int)n.type->swings.size()) {
                        mi.attackClip = &n.type->swings[n.swing].clip;
                        mi.attackRate = n.type->swings[n.swing].speed;
                        if (!n.type->swings[n.swing].poses.empty()) mi.keys = &n.type->swings[n.swing].poses;
                        mi.attackTime = n.swingT;
                    } else if (n.attack.active() && n.attack.kind == AttackKind::Cast && !n.type->clips.cast.empty()) {
                        mi.attackClip = &n.type->clips.cast;              // a spell (npcs.toml casts): its cast clip
                        mi.attackRate = std::max(0.3f, mm->seconds(mm->clip(n.type->clips.cast)) / std::max(n.attack.def().duration, 0.1f));
                    }
                    mi.airborne = !n.grounded && !n.dead();
                    mi.speed = glm::length(glm::vec2(n.velocity.x, n.velocity.z));
                    float sc = std::max(n.standHeight, 1.0f) / std::max(mm->height(), 0.01f);
                    // its weight (character/MonsterMotion.h), if it has any: Settings > Characters > Monster motion
                    const MonsterMotionDef& md = n.type->clips.motion;
                    MonsterMotion* mo = md.on && gSettings.monsterMotion == 1 ? &monMotions[n.uuid] : nullptr;
                    if (mo) {
                        MonsterMotionInput mv;
                        mv.pos = at; mv.vel = n.velocity; mv.facing = n.facing; mv.airborne = mi.airborne;
                        mv.attacking = mi.attacking; mv.dead = mi.dead; mv.sinceHurt = n.sinceHurt; mv.scale = sc;
                        mi.fighting = n.stateName == "combat" || (n.puppet && n.shownFight);
                        if (md.four && !mv.airborne) {                   // the slope under its paws
                            const float a = mo->angle(), L = std::max(2.0f, n.hitRadius * 1.2f), W = L * 0.6f;
                            const glm::vec2 f2(std::sin(a), std::cos(a)), r2(f2.y, -f2.x);
                            float f1h, b1h, r1h, l1h;
                            if (drawnGround(at.x + f2.x * L, at.y, at.z + f2.y * L, f1h) && drawnGround(at.x - f2.x * L, at.y, at.z - f2.y * L, b1h)) mv.slope.x = (f1h - b1h) / (2.0f * L);
                            if (drawnGround(at.x + r2.x * W, at.y, at.z + r2.y * W, r1h) && drawnGround(at.x - r2.x * W, at.y, at.z - r2.y * W, l1h)) mv.slope.y = (r1h - l1h) / (2.0f * W);
                        }
                        mo->update(md, mv, frameDt);
                        mi.motion = true; mi.backwards = mo->backwards();
                        mi.speed = std::max(mi.speed, mo->shuffle());
                    }
                    MonsterAnimator& an = monAnims[n.uuid];
                    an.update(*mm, n.type->clips, mi, frameDt);
                    MonsterPose mp;
                    an.pose(mp);
                    if (mo) mo->apply(*mm, md, mp);
                    std::vector<glm::mat4>& skin = monSkins[n.uuid];
                    mm->skin(mp, skin);
                    glm::vec3 f(n.facing.x, 0.0f, n.facing.z);
                    f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(1, 0, 0);
                    float yaw = glm::degrees(std::atan2(f.z, f.x));
                    glm::mat4 root = mo ? mo->root(at, sc) : glm::translate(glm::mat4(1.0f), at) * glm::rotate(glm::mat4(1.0f), glm::radians(90.0f - yaw), glm::vec3(0, 1, 0))
                                   * glm::scale(glm::mat4(1.0f), glm::vec3(sc));
                    for (glm::mat4& m : skin) m = root * m;
                    lightCharacters(at);
                    const glm::vec4 cut = bodyCut(here, n, at);
                    charRenderer.clip = cut;
                    glm::vec4 flash = n.sinceHurt < 0.15f && !n.dead() ? glm::vec4(1.0f, 1.0f, 1.0f, 0.55f) : glm::vec4(0.0f);
                    // a rune caster: its eyes light in the rune's colour as it
                    // casts (a cast's wind-up, or a swing that casts), then fade
                    const bool casting = !n.dead() && ((n.attack.active() && n.attack.kind == AttackKind::Cast) ||
                        (n.swing >= 0 && n.swing < (int)n.type->swings.size() && !n.type->swings[n.swing].spell.empty()));
                    float& eye = np->eyeGlow;                        // (drawn state, kept on the body)
                    eye = casting ? std::min(1.0f, eye + frameDt * 5.0f) : std::max(0.0f, eye - frameDt * 1.2f);
                    charRenderer.runeGlow = gSettings.runeGlow;
                    CharacterRenderer::MonsterRune rune;
                    if (n.type->rune >= 0) {
                        rune.rows = RUNE_GLYPHS[n.type->rune];
                        rune.color = n.type->runeColor; rune.eyes = eye;
                        rune.at = n.type->runeAt; rune.right = n.type->runeRight; rune.up = n.type->runeUp; rune.cell = n.type->runeCell;
                    }
                    charRenderer.drawMonster(*mm, skin, proj * view, camera.position, OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity, flash,
                                             n.type->rune >= 0 ? &rune : nullptr);
                    charRenderer.resetPortal();
                    const glm::vec4 glow = gOutlineFx.glowFor(n);
                    if (glm::length(at - camera.position) < EDGE_RANGE || glow.a > 0.0f) {
                        placed.push_back({ nullptr, at, glow });
                        placed.back().clip = cut;
                        placed.back().mon = mm;
                        placed.back().skin = &skin;
                    }
                } else if (blob) drawBlob(*np, at, proj * view);
                else {
                    lightCharacters(at);
                    const glm::vec4 cut = bodyCut(here, *np, at);
                    charRenderer.clip = cut;
                    charRenderer.draw(*it->second, proj * view, at, camera.position,
                                      OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity);
                    charRenderer.resetPortal();
                    drawWeaponFx(*np, *it->second, at, proj * view);
                    // (outlines: only near enough to see them; far bodies skip the second pass)
                    const glm::vec4 glow = gOutlineFx.glowFor(*np);
                    if (glm::length(at - camera.position) < EDGE_RANGE || glow.a > 0.0f) {
                        placed.push_back({ it->second.get(), at, glow });
                        placed.back().clip = cut;
                    }
                }
                const float top = blob ? np->height : np->standHeight;          // for the bar and the marker
                const glm::vec3 head = blob ? glm::vec3(0.0f) : np->ragdoll.headOffset(alpha);
                // a health bar over the head, once hurt (or always, close);
                // a boss's across the top of the screen while it fights
                float dist = glm::length(at - camera.position);
                const bool isBoss = np->type && np->type->boss;
                if (isBoss && !np->dead() && dist < (np->chain ? 340.0f : 200.0f) && (np->stateName == "combat" || (np->chain && np->stateName == "search") || np->sinceHurt < 10.0f)) {
                    float f = np->health / std::max(np->maxHealth, 1.0f);
                    if (!hud.boss.on || hud.boss.name != np->name) hud.boss.lag = f;
                    hud.boss.on = bossShown = true;
                    hud.boss.name = np->name;
                    hud.boss.fill = f;
                    hud.boss.poise = np->poise / std::max(1.0f, np->maxPoise);
                    hud.boss.lag = std::max(f, hud.boss.lag - frameDt * 0.25f);
                    hud.boss.third=np->type->phaseThree;
                    hud.boss.phase = np->phaseTwo && !hud.boss.third ? 0.0f : np->type->phase;
                }
                // (a ball of snakes has one bar, over it: how many are left)
                const ViperBall* ball = np->chain && np->chain->clump ? here->sim.ballOf(np->uuid) : nullptr;
                if (!isBoss && !np->dead() && !(np->wisp && np->crouching) && !(np->chain && np->chain->def.ball && !ball && (np->ball || np->chain->clump)) && !(np->swarm && np->swarm != np->uuid) && (np->sinceHurt < 8.0f || dist < (ball ? 90.0f : 40.0f)) && dist < 120.0f) {
                    const ViperSwarm* swarm = np->swarm == np->uuid && np->swarm ? here->sim.swarmOf(np->uuid) : nullptr;      // (a swarm's, over its head)
                    glm::vec4 c = proj * view * glm::vec4(ball ? ball->centre + glm::vec3(0.0f, ball->radius + 6.0f, 0.0f) : at + head + glm::vec3(0.0f, top + 2.5f, 0.0f), 1.0f);
                    if (c.w > 0.1f) {
                        float sx = (c.x / c.w * 0.5f + 0.5f) * gRenderer->getScreenWidth();
                        float sy = (1.0f - (c.y / c.w * 0.5f + 0.5f)) * gRenderer->getScreenHeight();
                        float a = std::clamp(1.0f - (dist - 80.0f) / 40.0f, 0.0f, 1.0f);
                        hud.enemyBars.push_back({ sx, sy, ball ? (float)ball->count / (float)std::max(1, ball->peak) : swarm ? (float)swarm->size() / (float)std::max(1, swarm->peak) : np->health / np->maxHealth, a, np->sinceHurt < 0.3f, np->poise / std::max(1.0f, np->maxPoise) });
                    }
                }
                if (np->uuid == lockOn.target && !np->dead()) {     // the lock-on marker, on its chest
                    glm::vec4 c = proj * view * glm::vec4(at + head + glm::vec3(0.0f, top * 0.6f, 0.0f), 1.0f);
                    if (c.w > 0.1f)
                        hud.lockMarker = { true, (c.x / c.w * 0.5f + 0.5f) * gRenderer->getScreenWidth(),
                                           (1.0f - (c.y / c.w * 0.5f + 0.5f)) * gRenderer->getScreenHeight() };
                }
            }
            int fw = glr->sceneW(), fh = glr->sceneH(), tw = glr->targetW(), th = glr->targetH();
            if (!placed.empty())
                charRenderer.drawEdges(placed, view, proj, 0, 0, fw, fh, tw, th, edgeStyle());
            // monsters gone from this world: forget their clips
            if (animFrame % 120 == 0)
                for (auto mi = monAnims.begin(); mi != monAnims.end();)
                    if (!here->sim.find(mi->first)) { monSkins.erase(mi->first); monMotions.erase(mi->first); mi = monAnims.erase(mi); } else ++mi;
        }
        if (!bossShown) hud.boss.on = false;
        // bodies coming out of an opening here (copies of those going in
        // at the other end, or the half of one still going in)
        if (!portalCopies.empty()) {
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE);
            glm::mat4 view = glr->getViewMatrix();
            drawCopies(here, proj * view, camera.position, nullptr);
            std::vector<CharacterRenderer::Placed> placed;
            for (const BodyCopy& c : portalCopies)
                if (c.into == here && c.ch) { placed.push_back({ c.ch, c.at, c.glow }); placed.back().xform = c.xf; placed.back().clip = c.clip; }
            int fw = glr->sceneW(), fh = glr->sceneH(), tw = glr->targetW(), th = glr->targetH();
            if (!placed.empty()) charRenderer.drawEdges(placed, view, proj, 0, 0, fw, fh, tw, th, edgeStyle());
        }

        gpuTimers.mark("bodies");
        // ── Where bodies meet the water: their waterline traced from above, for the water's foam ──
        // (render/WaterMask.h; Settings > World > Water foam)
        glr->bodyFoamRect = glm::vec4(0.0f);
        if (gSettings.bodyFoam && here->world) {
            const float near = WaterMask::SPAN * 0.5f - 2.0f;
            auto wet = [&](const Human& h, glm::vec3 at) {
                if (h.chain && !h.chain->def.land) {                 // (long: any of it, in the wide mask's reach)
                    for (const glm::vec3& j : h.chain->at)
                        if (std::fabs(j.x - camera.position.x) < near * WaterMask::WIDE && std::fabs(j.z - camera.position.z) < near * WaterMask::WIDE) return true;
                    return false;
                }
                return !h.dead() && h.waterDepth > 0.3f && h.waterDepth < h.standHeight + WaterMask::BAND &&
                       std::fabs(at.x - camera.position.x) < near && std::fabs(at.z - camera.position.z) < near;
            };
            const float alphaM = std::clamp(physicsTime / PHYSICS_STEP, 0.0f, 1.0f);
            const bool me = rules.hasBody && playerBody && wet(player, controller.renderPosition);
            std::vector<Npc*> wetNpcs;
            for (auto& np : here->sim.npcs().all())
                if (wet(*np, glm::mix(np->prevPosition, np->position, alphaM))) wetNpcs.push_back(np.get());
            if (me || !wetNpcs.empty()) {
                waterMask.begin(camera.position, std::any_of(wetNpcs.begin(), wetNpcs.end(), [](const Npc* n) { return n->serpent != nullptr; }));
                charRenderer.maskPass = true;
                charRenderer.resetPortal();
                if (me)
                    waterMask.body(player.waterTop, [&](const glm::mat4& vp) {
                        charRenderer.draw(*playerBody, vp, controller.renderPosition, camera.position, glm::vec3(0.0f), 0.0f);
                    });
                for (Npc* np : wetNpcs) {
                    const glm::vec3 at = glm::mix(np->prevPosition, np->position, alphaM);
                    auto ch = npcBodies.find(np->uuid);
                    auto sk = monSkins.find(np->uuid);
                    const MonsterModel* mm = np->type && !np->type->person() && !np->type->model.empty() ? gMonsters.find(np->type->model) : nullptr;
                    if (ch != npcBodies.end() && ch->second && (!np->type || np->type->person()))
                        waterMask.body(np->waterTop, [&](const glm::mat4& vp) {
                            charRenderer.draw(*ch->second, vp, at, camera.position, glm::vec3(0.0f), 0.0f);
                        });
                    else if (mm && sk != monSkins.end() && !sk->second.empty())
                        waterMask.body(np->serpent ? np->serpent->middle.y : np->waterTop, [&](const glm::mat4& vp) {
                            charRenderer.drawMonster(*mm, sk->second, vp, camera.position, glm::vec3(0.0f), 0.0f);
                        }, np->serpent ? 1.6f : 0.0f);
                }
                charRenderer.maskPass = false;
                waterMask.end();
                glr->bodyFoamTex = waterMask.texture();
                glr->bodyFoamRect = waterMask.rect();
            }
        }
        // The grass round a point of a world: its maps read there, then the blades and, past them, the cards
        // (render/GrassField.h). For the world round you, and for what's through each portal, round where your eye
        // would be over there: so it thins with the distance through the opening, as it does on this side (Eddie,
        // 2026-12-20). shown: the chunks drawn (a portal's: only some are). The colour back: the textured grass's
        auto grassRound = [&](const ChunkManager* gw, GrassField& nearF, GrassField& midF, GrassField& farF, glm::vec3 grassAt,
                              const std::function<bool(int, int)>& shown) -> glm::vec3 {
            int lastX = INT32_MIN, lastZ = 0; bool lastShown = false;
            static const uint16_t grassId = gRegistry.getIDByName("grass");
            static const uint16_t mossId = [] { const uint16_t i = gRegistry.getIDByName("moss"); return i ? i : (uint16_t)0xFFFF; }();
            static const uint16_t litterId = [] { const uint16_t i = gRegistry.getIDByName("leaf_litter"); return i ? i : (uint16_t)0xFFFF; }();
            // plant blocks that are grass themselves (tall grass, tufts): no blades
            // under them; flowers and the rest: blades round them as anywhere
            // what each plant block is to the grass field (render/GrassField.h kindAt):
            // grass (4 short, 6 tall), a flower (8 + its colour: shaders/grass.vert FLOWER), else 0
            static const std::vector<int> plantCode = [] {
                std::vector<int> v(gRegistry.size(), 0);
                static const char* FLOWERS[8] = { "poppy", "buttercup", "daisy", "cornflower", "bellflower", "campion", "marigold", "flower" };
                for (size_t i = 0; i < v.size(); i++) {
                    const std::string& n = gRegistry.get((uint16_t)i).name;
                    if (n.find("grass") != std::string::npos) { v[i] = n.find("tall") != std::string::npos ? 6 : 4; continue; }
                    for (int c = 0; c < 8; c++) if (n.find(FLOWERS[c]) != std::string::npos) { v[i] = 8 + c; break; }
                }
                return v;
            }();
            const BlockRenderTable& T = *blockTable;
            auto kindAt = [&](int x, int y, int z) -> int {
                if (shown) {                               // (a portal's far side: only where its ground is drawn)
                    const int cx = x >> 7, cz = z >> 7;
                    if (cx != lastX || cz != lastZ) { lastX = cx; lastZ = cz; lastShown = shown(cx, cz); }
                    if (!lastShown) return 0;
                }
                const uint16_t id = gw->typeAtVoxel(x, y, z);
                if (id == BLOCK_AIR) return 0;
                if (id == BLOCK_WATER) return 3;
                const BlockRenderInfo& b = T.get(id);
                if (b.card >= 0) return 5;                 // leaves (with cards): shade under them
                if (b.sprite) {                            // placed plants (Settings > Plants up close: the grass shader draws them)
                    if (id < plantCode.size()) return plantCode[id];
                    return 0;
                }
                if (!b.opaque && !b.tube) return 0;        // (a round trunk: still in the way)
                // moss is painted as grass (shaders/paint.glsl): blades over it as over grass; leaf
                // litter a sparse few poking through (Eddie: "in the maple forest, I am not seeing
                // any grass being drawn": the forest's ground patches, decorations.toml [[ground]])
                return id == grassId || id == mossId ? 1 : id == litterId ? 7 : 2;
            };
            nearF.update(grassAt, kindAt);
            midF.update(grassAt, kindAt);
            const BlockRenderInfo& gi = T.get(grassId);
            const glm::vec3 gc = glm::vec3(glr->tileAverage(gi.tileX[FACE_TOP], gi.tileY[FACE_TOP])) / 255.0f;
            glr->drawGrass(nearF, midF, gSettings.grassStyle, gc);
            // the ring of grass cards past the blades (Settings > Grass far), from a coarser map
            if (gSettings.grassCards == 1) {
                farF.update(grassAt, kindAt);
                glr->drawGrassCards(farF, gSettings.grassStyle, gc);
            }
            return gc;
        };

        // ── Portals (world/PortalLinks.h): each opening facing you
        //    shows the room in front of its other end, drawn from a
        //    second camera that's where yours would be on that side,
        //    cut to the opening by the stencil and to the far side of
        //    the other end by its near plane (render/PortalView.h) ─
        {
            std::vector<glm::ivec2> extras;
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE);
            glm::mat4 view = glr->getViewMatrix();
            const glm::vec3 BLUE(0.25f, 0.55f, 1.0f), ORANGE(1.0f, 0.55f, 0.15f);
            auto rim = [&](const PortalEnd& E, glm::vec3 col) {
                portalview::drawRim(blobs, proj * view, E, col);
            };
            for (const PortalLink& l : here->portals.links)
                for (int e = 0; e < 2; e++) {
                    if (!l.end(e).world.empty()) continue;                   // (an end in another world: seen from there)
                    const PortalEnd& farEnd = l.other(e);
                    // the far side: this world, or another one open (server/Worlds.h)
                    GameSession* fw = here;
                    WorldStreamer* fs = streamer.get();
                    if (!farEnd.world.empty()) {
                        fw = worlds.get(farEnd.world);
                        auto fit = farStreamers.find(farEnd.world);
                        if (!fw || !fw->world || fit == farStreamers.end()) continue;
                        fs = fit->second.get();
                    } else extras.push_back(here->world->worldToChunk(farEnd.centre));
                    // the face of this end turned to you (its front; its back
                    // when that goes somewhere: PortalEnd::back), and the face
                    // it comes out of
                    PortalLink::Face faces[2];
                    const int nf = l.faces(e, faces);                        // (none: one way, this side is a wall)
                    int fi = 0;
                    // The camera and your body on either side of an opening:
                    //   going in, the camera ahead (past it, the body not yet):
                    //     still the view through it, filling the space past it
                    //   coming out, the camera behind (the drawn position lags
                    //     the body a tick): nothing through it at all, so its
                    //     back doesn't show the world you've just left
                    bool tunnel = false, justOut = false;
                    {
                        const glm::vec3 mid = player.position + glm::vec3(0.0f, player.height * 0.5f, 0.0f);
                        for (int k = 0; k < nf && !tunnel && !justOut; k++) {
                            const PortalEnd& F = faces[k].in;
                            glm::vec3 q = F.local(camera.position), m = F.local(mid);
                            if (q.z <= 0.0f && q.z > -portalview::TUNNEL && F.inside(q, 0.5f) &&
                                m.z > 0.0f && m.z < PortalLinks::BODY_BAND + 2.0f && F.inside(m, 2.0f)) {
                                if (glm::dot(player.velocity, F.normal) > 0.5f) justOut = true;
                                else { fi = k; tunnel = true; }
                            }
                        }
                    }
                    if (justOut) continue;
                    if (!tunnel) while (fi < nf && !portalview::facing(faces[fi].in, camera.position, 400.0f)) fi++;
                    if (fi == nf) continue;
                    const PortalEnd& E = faces[fi].in;
                    const PortalEnd& O = faces[fi].out;
                    const glm::mat4 M = PortalLink::through(E, O);
                    Camera vc = portalview::cameraThrough(camera, M);
                    portalview::begin(blobs, proj * view, E, camera.position, tunnel ? portalview::TUNNEL + 0.5f : -1.0f);
                    // the far side
                    glr->setCamera(vc, aspect);
                    glm::mat4 vView = glr->getViewMatrix();
                    glm::mat4 P = portalview::oblique(proj, vView, O.plane() + glm::vec4(0.0f, 0.0f, 0.0f, 0.02f));
                    // the far side in its own world's light: its time of day (sky,
                    // sun, haze) and its land's sun and shade (its distant
                    // terrain's map, kept while you're elsewhere: farKept)
                    const FrameLight ownLight = gFrameLight;
                    const auto portalEye=glm::ivec3(glm::floor(vc.position));
                    gFrameLight.underwater=false;             // (the passes are this side's; the far side fogs itself)
                    gFrameLight.submerged=gSettings.coastalAtmosphere && dynamic_cast<const CaribbeanGenerator*>(fw->gen.get()) &&
                        fw->world->typeAtVoxel(portalEye.x,portalEye.y,portalEye.z)==BLOCK_WATER;
                    if (fw != here) {
                        gFrameLight.pools.count = 0;
                        gFrameLight.coastal=gSettings.coastalAtmosphere && dynamic_cast<const CaribbeanGenerator*>(fw->gen.get());
                        gFrameLight.outdoorLights=fw->sim.day.outdoorLights();
                        gFrameLight.sky = SkyState::at(fw->sim.day.time);
                        gFrameLight.fantasyNight = gFrameLight.sky.night;
                        gFrameLight.corruptA = gFrameLight.corruptB = gFrameLight.lawn = gFrameLight.glowLake = glm::vec4(0.0f);   // (that world's own: not this one's corruption)
                        skyRenderer.tint(gFrameLight.sky);
                        auto fk = farKept.find(fw->name());
                        gFrameLight.terrain = fk != farKept.end() && fk->second.view ? &fk->second.view->lightMap() : nullptr;
                        if (fk != farKept.end() && fk->second.view) fk->second.view->lightMap().update(gFrameLight.sky.lightDir());
                    }
                    {
                        glm::mat4 skyProj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, 0.5f, 10.0f);
                        glm::mat4 v = vView; v[3] = glm::vec4(0, 0, 0, 1);
                        skyRenderer.draw(skyProj * v, gFrameLight.sky, fw == here);
                    }
                    const int shadowsKept = gShadows.cascades;
                    gShadows.cascades = 0;                 // (the sun's shadow maps are of round the camera here: none through a portal)
                    // the far islands behind it all, for a portal within this world (a pocket's door looks out on them)
                    if (fw == here && skyFar && !farView) {
                        static std::vector<uint8_t> mask;
                        const int sx = here->world->sizeX(), sz = here->world->sizeZ();
                        mask.assign((size_t)sx * sz, 0);
                        const glm::ivec2 at = here->world->worldToChunk(vc.position);
                        const int close = WorldStreamer::EXTRA_RADIUS + 1;      // (drawn from voxels below)
                        for (int cx = std::max(0, at.x - close); cx <= std::min(sx - 1, at.x + close); cx++)
                            for (int cz = std::max(0, at.y - close); cz <= std::min(sz - 1, at.y + close); cz++)
                                if (fs->hasMesh(cx, cz)) mask[(size_t)cz * sx + cx] = 1;
                        skyFar->setNearMask(mask);
                        skyFar->draw(vView, Camera::FOV_DEG, aspect, vc.position);
                        portalview::clearDepth(blobs, proj * view, E, tunnel ? portalview::TUNNEL + 0.5f : 0.0f);
                    }
                    glr->beginWorldDraw();
                    glr->overrideProjection(P);
                    if (!tunnel) {                       // (in the tunnel the far camera's past the far face: the whole view)
                        glm::vec4 op[5];
                        int n = portalview::openingPlanes(O, vc.position, op);
                        glr->narrowFrustum(op, n);
                    }
                    const int callsBefore = glr->getDrawCalls();
                    glm::ivec2 vpc = fw->world->worldToChunk(vc.position);
                    const int R = WorldStreamer::EXTRA_RADIUS + 1;
                    // near to far, as in the main pass (what's nearest fills the depth first)
                    struct PSec { float d; int cx, sy, cz; };
                    static std::vector<PSec> psecs;
                    psecs.clear();
                    for (int cx = vpc.x - R; cx <= vpc.x + R; cx++)
                    for (int cz = vpc.y - R; cz <= vpc.y + R; cz++) {
                        if (!fs->hasMesh(cx, cz)) continue;
                        glm::vec3 origin = fw->world->chunkOrigin(cx, cz);
                        for (int sy = 0; sy < SECTIONS; sy++) {
                            const ChunkMesh* mesh = fs->getMesh(cx, sy, cz);
                            if (!mesh || mesh->isEmpty()) continue;
                            glm::vec3 c = origin + glm::vec3(VOXEL_DIM * 0.5f, (sy + 0.5f) * VOXEL_DIM, VOXEL_DIM * 0.5f);
                            psecs.push_back({ glm::dot(c - vc.position, c - vc.position), cx, sy, cz });
                        }
                    }
                    std::sort(psecs.begin(), psecs.end(), [](const PSec& a, const PSec& b) { return a.d < b.d; });
                    for (const PSec& q : psecs)
                        glr->drawMesh(*fs->getMesh(q.cx, q.sy, q.cz),
                                      fw->world->chunkOrigin(q.cx, q.cz) + glm::vec3(0.0f, (float)(q.sy * VOXEL_DIM), 0.0f),
                                      fs->getLightTexture(q.cx, q.sy, q.cz), fs->getCanopyTexture(q.cx, q.cz),
                                      fs->getFlowTexture(q.cx, q.cz), fs->getTintTexture(q.cx, q.sy, q.cz));
                    glr->endWorldDraw();
                    portalSectionDraws += glr->getDrawCalls() - callsBefore;
                    if (gSettings.grassStyle > 0 && blockTable) {
                        std::unique_ptr<PortalGrass>& pg = portalGrass[(uint64_t)l.id * 2 + e];
                        if (!pg) pg = std::make_unique<PortalGrass>();
                        if (pg->world != fw->world.get()) { pg->blades.reset(); pg->mid.reset(); pg->cards.reset(); pg->world = fw->world.get(); }
                        pg->used = animFrame;
                        // (read from the body's height over there, as on this side)
                        const float feet = glm::vec3(M * glm::vec4(player.position, 1.0f)).y + 6.0f;
                        glr->grassProjection = &P;
                        grassRound(fw->world.get(), pg->blades, pg->mid, pg->cards, glm::vec3(vc.position.x, std::min(vc.position.y, feet), vc.position.z),
                                   [&](int cx, int cz) { return std::abs(cx - vpc.x) <= R && std::abs(cz - vpc.y) <= R && fs->hasMesh(cx, cz); });
                        glr->grassProjection = nullptr;
                    }
                    // bodies over there (you too, when it's this world: seen from the far side)
                    if (rules.hasBody && fw == here) {
                        lightCharacters(controller.renderPosition);
                        charRenderer.clip = bodyCut(here, player, controller.renderPosition);
                        charRenderer.draw(*playerBody, P * vView, controller.renderPosition, vc.position,
                                          OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity);
                        charRenderer.resetPortal();
                    }
                    {
                        float a2 = std::clamp(physicsTime / PHYSICS_STEP, 0.0f, 1.0f);
                        for (auto& np : fw->sim.npcs().all()) {
                            auto it = npcBodies.find(np->uuid);
                            if (it == npcBodies.end()) continue;
                            glm::vec3 at = glm::mix(np->prevPosition, np->position, a2);
                            if (glm::length(at - vc.position) > 160.0f) continue;
                            lightCharacters(at, fs);
                            charRenderer.clip = bodyCut(fw, *np, at);
                            charRenderer.draw(*it->second, P * vView, at, vc.position, OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity);
                            charRenderer.resetPortal();
                        }
                    }
                    drawCopies(fw, P * vView, vc.position, fs);
                    gFrameLight = ownLight;                  // (back to this world's light)
                    gShadows.cascades = shadowsKept;
                    glr->setCamera(gCamShake.apply(camera), aspect);
                    portalview::end(blobs, proj * view, E);
                    if (l.kind == "gun") rim(E, e == 0 ? BLUE : ORANGE);     // (a gate has its arch)
                }
            // the gun's ends not joined yet: just their rims
            for (int e = 0; e < 2; e++)
                if (portalGun.have[e] && !portalGun.linkId) rim(portalGun.ends[e], e == 0 ? BLUE : ORANGE);
            if (streamer) streamer->setExtraCentres(extras);
            for (auto it = portalGrass.begin(); it != portalGrass.end();)         // (not looked through for a while: let go)
                if (animFrame - it->second->used > 600u) it = portalGrass.erase(it); else ++it;
        }

        gpuTimers.mark("portals");
        // Spells in flight (Simulation::projectiles): an ice spike is
        // a pale shard along its way, a thinner point ahead
        // Arrows: a thin shaft drawn as a few beads along its way (so
        // it tilts with its flight), a pale fletching at the back; the
        // ones stuck in walls the same, still
        auto drawArrow = [&](const glm::mat4& vp, glm::vec3 tip, glm::vec3 dir) {
            dir = glm::length(dir) > 1e-3f ? glm::normalize(dir) : glm::vec3(1, 0, 0);
            float yaw = glm::degrees(std::atan2(dir.z, dir.x));
            const glm::vec3 SHAFT(0.45f, 0.33f, 0.22f), HEAD(0.55f, 0.55f, 0.58f), FLETCH(0.85f, 0.82f, 0.74f);
            for (int k = 0; k < 6; k++)
                blobs.draw(vp, tip - dir * (0.4f + k * 0.9f) - glm::vec3(0.0f, 0.15f, 0.0f), { 1.0f, 0.3f, 0.3f }, yaw, k == 0 ? HEAD : k == 5 ? FLETCH : SHAFT);
        };
        // Ground effects (game/GroundEffects.h): a ring's particles thrown up along its front as it
        // runs; a circle's mark through its telegraph (its edge, and a ring closing in as the time runs
        // out, flashing faster); a bolt from the sky where one went off
        if (gState == GameState::Playing) {
            glm::mat4 gvp = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE) * glr->getViewMatrix();
            static std::mt19937 groundRng(4321u);
            auto circleAt = [&](glm::vec3 c, float r, float thick, glm::vec3 col) {
                const int n = std::clamp((int)(r * 2.5f), 12, 64);
                for (int k = 0; k < n; k++) {
                    float a0 = 6.2831853f * k / n, a1 = 6.2831853f * (k + 1) / n;
                    blobs.beam(gvp, c + glm::vec3(std::cos(a0), 0.0f, std::sin(a0)) * r, c + glm::vec3(std::cos(a1), 0.0f, std::sin(a1)) * r, thick, col);
                }
            };
            for (const Simulation::GroundEffect& w : here->sim.groundEffects()) {
                const ground::Def* gd = gGroundEffects.at(w.def);
                if (!gd || !gd->mark || gd->shape != ground::Shape::Circle || gd->telegraph <= 0.0f || here->sim.groundAge(w) < 0.0f) continue;
                if (glm::length(w.origin - camera.position) > 220.0f) continue;
                const float t = std::clamp(here->sim.groundAge(w) / gd->telegraph, 0.0f, 1.0f);
                const float flash = 0.5f + 0.5f * std::sin(here->sim.now() * (6.0f + 30.0f * t * t));
                const glm::vec3 c = w.origin + glm::vec3(0.0f, 0.9f, 0.0f);           // (over the grass blades)
                const glm::vec3 col = gd->color * (0.7f + 0.6f * flash + 0.8f * t);
                circleAt(c, gd->radius, 0.8f, col);                                     // its edge
                circleAt(c, std::max(gd->radius * (1.0f - t), 0.4f), 1.1f, col * 1.4f); // closing in: the time left
                for (int k = 0; k < 3; k++) {                                            // a glyph: three crossing strokes
                    float a = 1.0471976f * k + here->sim.groundAge(w) * 0.4f;
                    glm::vec3 d(std::cos(a), 0.0f, std::sin(a));
                    blobs.beam(gvp, c - d * gd->radius * 0.85f, c + d * gd->radius * 0.85f, 0.4f, gd->color * (0.5f + 0.6f * t));
                }
                if (!gd->particles.empty() && std::uniform_real_distribution<float>(0.0f, 1.0f)(groundRng) < 0.25f + 0.6f * t) {
                    float a = std::uniform_real_distribution<float>(0.0f, 6.2831853f)(groundRng);
                    gParticles.burst(gd->particles, c + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * gd->radius, glm::vec3(0, 1, 0), 1.0f, 0.5f, 1.0f);
                }
            }
            for (size_t i = 0; i < groundBolts.size();) {
                GroundBolt& b = groundBolts[i];
                b.age += frameDt;
                if (b.pillar) {
                    // a pillar of fire: flames thrown up through the circle for a moment, tongues flickering in it,
                    // and a ring running out over the ground (Eddie, 2026-12-19: the fire sword's "similar abilities")
                    if (b.age > 0.7f) { groundBolts.erase(groundBolts.begin() + i); continue; }
                    std::mt19937 r(b.seed + (uint32_t)(b.age * 24.0f) * 7919u);
                    std::uniform_real_distribution<float> j(0.0f, 1.0f);
                    const float up = std::min(1.0f, b.age / 0.12f), fade = 1.0f - b.age / 0.7f;
                    const int tongues = std::clamp((int)(b.radius * 0.6f), 4, 16);
                    for (int k = 0; k < tongues; k++) {
                        const float a = 6.2831853f * j(r), d = b.radius * 0.75f * std::sqrt(j(r));
                        const glm::vec3 foot = b.at + glm::vec3(std::cos(a) * d, 0.0f, std::sin(a) * d);
                        const float h = (12.0f + 0.9f * std::min(b.radius, 18.0f)) * up * fade * (1.15f - d / std::max(b.radius, 1.0f)) * (0.6f + 0.6f * j(r));
                        if (glm::length(foot - camera.position) < 6.0f) continue;       // (not one in your face)
                        glm::vec3 lo = foot;                                        // (a lick of flame: bending, thinner as it climbs)
                        for (int s = 1; s <= 4; s++) {
                            const glm::vec3 hi = foot + glm::vec3((j(r) - 0.5f) * 1.3f * s, h * 0.25f * s, (j(r) - 0.5f) * 1.3f * s);
                            blobs.beam(gvp, lo, hi, (1.9f - 0.42f * s) * (0.4f + 0.6f * fade), b.color * (0.8f + 0.2f * s + 0.6f * fade));
                            lo = hi;
                        }
                        blobs.beam(gvp, foot, foot + glm::vec3(0.0f, h * 0.35f, 0.0f), 0.6f, glm::vec3(2.4f, 1.8f, 0.8f) * fade + b.color * 0.4f);
                        if (b.age < 0.4f) gParticles.burst("fire_pillar", foot, glm::vec3(0, 1, 0));
                    }
                    if (b.age < 0.22f) circleAt(b.at + glm::vec3(0, 0.9f, 0), b.radius * (0.4f + b.age * 3.6f), 1.4f, glm::vec3(2.4f, 1.3f, 0.45f));
                    i++;
                    continue;
                }
                if (b.age > 0.45f) { groundBolts.erase(groundBolts.begin() + i); continue; }
                // a jagged line from high above down to the spot, redrawn every 1/20 s (it flickers)
                std::mt19937 r(b.seed + (uint32_t)(b.age * 20.0f) * 7919u);
                std::uniform_real_distribution<float> j(-1.0f, 1.0f);
                const float fade = 1.0f - b.age / 0.45f;
                const int SEG = 12;
                glm::vec3 prev = b.at + glm::vec3(j(r) * 6.0f, 110.0f, j(r) * 6.0f);
                for (int k = 1; k <= SEG; k++) {
                    float f = (float)k / SEG;
                    glm::vec3 next = k == SEG ? b.at : b.at + glm::vec3(j(r) * 4.0f * (1.0f - f * 0.6f), 110.0f * (1.0f - f), j(r) * 4.0f * (1.0f - f * 0.6f));
                    // (not the pieces right by the camera: a bolt falling behind you would fill the screen)
                    const glm::vec3 mid = (prev + next) * 0.5f;
                    if (glm::length(mid - camera.position) < 10.0f) { prev = next; continue; }
                    blobs.beam(gvp, prev, next, 2.0f * fade + 0.5f, b.color * (1.2f + 1.0f * fade));     // its glow
                    blobs.beam(gvp, prev, next, 0.8f, glm::vec3(2.4f, 2.5f, 2.8f) * fade + b.color * 0.6f);   // its core
                    if (k % 4 == 2) {                                                                     // a fork
                        glm::vec3 fork = next + glm::vec3(j(r) * 10.0f, -8.0f - 6.0f * std::fabs(j(r)), j(r) * 10.0f);
                        blobs.beam(gvp, next, fork, 0.7f, b.color * (0.6f + 1.4f * fade));
                    }
                    prev = next;
                }
                if (b.age < 0.15f) circleAt(b.at + glm::vec3(0, 0.9f, 0), b.radius * (0.3f + b.age * 6.0f), 1.6f, glm::vec3(2.2f, 2.3f, 2.6f));   // the flash on the ground
                i++;
            }
            // on the water (`water = true`): a wave rolling out, a curling crest with foam along its top, up over whatever
            // it comes to; a whirlpool, arms of foam winding in and down. In the water's own flat colours
            for (const Simulation::GroundEffect& w : here->sim.groundEffects()) {
                const ground::Def* gd = gGroundEffects.at(w.def);
                const float age = here->sim.groundAge(w);
                if (!gd || !gd->water || age < 0.0f || glm::length(w.origin - camera.position) > 400.0f) continue;
                lightCharacters(w.origin);
                const glm::vec3 tint = glm::min(charRenderer.skyTint + charRenderer.blockTint, glm::vec3(1.15f));
                const glm::vec3 foam = glm::vec3(0.95f, 0.98f, 1.0f) * tint, mid = gd->color * tint, low = gd->color * glm::vec3(0.55f, 0.72f, 0.86f) * tint;
                if (gd->shape == ground::Shape::Ring) {
                    const float r = gd->growFrom + gd->growSpeed * age;       // (between ticks too)
                    const float base = std::atan2(w.dir.z, w.dir.x), half = glm::radians(std::clamp(gd->arc, 0.0f, 180.0f));
                    const float rise = std::clamp((r - gd->growFrom) / 14.0f, 0.0f, 1.0f) * std::clamp((gd->growTo - r) / 26.0f, 0.0f, 1.0f);
                    const int n = std::clamp((int)(r * half / 2.6f), 8, 56);
                    glm::vec3 p0(0.0f), o0(0.0f); float h0 = 0.0f;
                    for (int k = 0; k <= n; k++) {
                        const float u = 2.0f * k / n - 1.0f, a = base + half * u;
                        const glm::vec3 o(std::cos(a), 0.0f, std::sin(a));
                        glm::vec3 p = w.origin + o * r;
                        for (int y = 9; y >= 0; y--) if (here->physics->solidAt((int)std::floor(p.x), (int)std::floor(w.origin.y) + y, (int)std::floor(p.z))) { p.y += (float)y + 1.0f; break; }
                        const float h = rise * std::pow(std::max(0.0f, 1.0f - u * u), 0.4f) * (1.0f + 0.10f * std::sin(a * 23.0f + age * 7.0f));
                        if (k > 0 && h + h0 > 0.05f) {
                            const float m = 0.5f * (h + h0);
                            auto bar = [&](float out, float up, float thick, glm::vec3 col) { blobs.beam(gvp, p0 + o0 * out + glm::vec3(0, up * h0, 0), p + o * out + glm::vec3(0, up * h, 0), thick * m, col); };
                            bar(-5.5f, 0.6f, 3.6f, low); bar(-3.2f, 2.4f, 4.4f, low); bar(-1.2f, 4.8f, 4.2f, mid); bar(0.2f, 2.2f, 4.2f, mid); bar(0.7f, 5.0f, 3.2f, mid); bar(0.4f, 7.0f, 2.6f, mid); bar(1.7f, 8.0f, 1.9f, foam); bar(2.2f, 0.5f, 1.7f, foam);
                        }
                        if (gSettings.particles > 0 && h > 0.35f && !gd->particles.empty() && std::uniform_real_distribution<float>(0.0f, 1.0f)(groundRng) < frameDt * 9.0f)
                            gParticles.burst(gd->particles, p + o * 1.8f + glm::vec3(0, 8.0f * h, 0), glm::normalize(o * 0.6f + glm::vec3(0, 1, 0)), 1.0f, 0.5f, 1.0f);
                        p0 = p; o0 = o; h0 = h;
                    }
                } else if (gd->pull > 0.0f) {
                    const float in = std::clamp(age / 0.8f, 0.0f, 1.0f) * std::clamp((gd->endsSeconds - age) / 0.7f, 0.0f, 1.0f), R = gd->radius * in;
                    for (int arm = 0; arm < 6; arm++) {
                        glm::vec3 last(0.0f);
                        for (int s = 0; s <= 12; s++) {
                            const float u = (float)s / 12.0f, a = 1.0472f * arm + age * (2.6f + 1.2f * (arm & 1)) + 2.7f * u, r = R * (1.0f - 0.93f * u);
                            const glm::vec3 p = w.origin + glm::vec3(std::cos(a) * r, 0.25f + 1.1f * in * (1.0f - u), std::sin(a) * r);
                            if (s > 0) blobs.beam(gvp, last, p, (arm & 1 ? 0.9f : 1.7f) * (0.5f + 0.8f * std::sin(3.1416f * u)), arm & 1 ? foam : arm % 4 ? mid : low);
                            last = p;
                        }
                    }
                    if (gSettings.particles > 0 && !gd->particles.empty() && std::uniform_real_distribution<float>(0.0f, 1.0f)(groundRng) < frameDt * 22.0f) {
                        const float a = std::uniform_real_distribution<float>(0.0f, 6.2832f)(groundRng);
                        gParticles.burst(gd->particles, w.origin + glm::vec3(std::cos(a), 0.05f, std::sin(a)) * (R * 0.8f), glm::vec3(-std::sin(a), 0.7f, std::cos(a)), 1.0f, 0.5f, 1.0f);
                    }
                }
            }
            for (const Simulation::GroundEffect& w : here->sim.groundEffects()) {
                const ground::Def* gd = gGroundEffects.at(w.def);
                if (!gd || gd->water || gd->particles.empty() || gd->shape != ground::Shape::Ring || here->sim.groundAge(w) < 0.0f) continue;
                float base = std::atan2(w.dir.z, w.dir.x), half = glm::radians(std::clamp(gd->arc, 0.0f, 180.0f));
                int n = std::max(3, (int)(w.radius * half * 0.25f));
                for (int k = 0; k < n; k++) {
                    float a = base - half + 2.0f * half * (k + 0.5f) / n;
                    glm::vec3 at = w.origin + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * w.radius + glm::vec3(0, 0.5f, 0);
                    gParticles.burst(gd->particles, at, glm::vec3(0, 1, 0), 1.0f, 0.5f, 1.0f);
                }
            }
        }
        if (!here->sim.stuckArrows().empty()) {
            glm::mat4 vp = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE) * glr->getViewMatrix();
            for (const Simulation::StuckArrow& a : here->sim.stuckArrows())
                if (glm::length(a.pos - camera.position) < 160.0f) drawArrow(vp, a.pos + a.dir * 0.8f, a.dir);
        }
        if (!here->sim.projectiles().empty()) {
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                              Camera::NEAR_PLANE, Camera::FAR_PLANE);
            glm::mat4 vp = proj * glr->getViewMatrix();
            float alpha = std::clamp(physicsTime / PHYSICS_STEP, 0.0f, 1.0f);
            for (const Simulation::Projectile& p : here->sim.projectiles()) {
                glm::vec3 at = p.pos + p.vel * (alpha * PHYSICS_STEP);
                if (p.arrow) { drawArrow(vp, at, p.vel); continue; }
                if (p.drop) {                                          // a thrown can (game/Drinks.h): small, its colour, tumbling
                    const ItemDef& cd = gItems.get(p.drop);
                    const float spin = (float)glfwGetTime() * 720.0f + (float)(p.id * 37u % 360u);
                    blobs.draw(vp, at, { 0.9f, 1.4f, 0.9f }, spin, glm::vec3(cd.color[0], cd.color[1], cd.color[2]));
                    continue;
                }
                glm::vec3 f(p.vel.x, 0.0f, p.vel.z);
                f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(1, 0, 0);
                float yaw = glm::degrees(std::atan2(f.z, f.x));
                glm::vec3 col = p.kind == "ice_spike" ? glm::vec3(0.72f, 0.90f, 1.0f) : glm::vec3(1.0f);
                blobs.draw(vp, at - glm::vec3(0.0f, 0.5f, 0.0f), { 3.0f, 1.0f, 1.0f }, yaw, col);
                blobs.draw(vp, at + f * 2.0f - glm::vec3(0.0f, 0.25f, 0.0f), { 1.2f, 0.5f, 0.5f }, yaw, col * 1.1f);
            }
        }

        // Spells (sim/SpellSystem.h): bolts in their colour with a trail,
        // beams, runes and areas as rings on the ground, auras round
        // their bodies
        if (gState == GameState::Playing) {
            glm::mat4 vp = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE) * glr->getViewMatrix();
            const SpellSystem& ss = here->sim.spells();
            float alpha = std::clamp(physicsTime / PHYSICS_STEP, 0.0f, 1.0f);
            float now = (float)glfwGetTime();
            for (const SpellSystem::Bolt& b : ss.bolts()) {
                glm::vec3 at = b.pos + b.vel * (alpha * PHYSICS_STEP);
                glm::vec3 d = glm::length(b.vel) > 1e-3f ? glm::normalize(b.vel) : glm::vec3(1, 0, 0);
                glm::vec3 c = b.d->look.color;
                if (b.d->school == "water") {              // a stream, each drop reaching back to the next, in the light there is
                    lightCharacters(at);
                    const glm::vec3 lit = glm::min(charRenderer.skyTint + charRenderer.blockTint, glm::vec3(1.1f));
                    const float back = std::min(b.travelled, 7.6f);
                    blobs.beam(vp, at - d * back, at, 1.7f, c * glm::vec3(0.72f, 0.9f, 1.0f) * lit);
                    blobs.beam(vp, at - d * back * 0.9f + glm::vec3(0, 0.75f, 0), at + glm::vec3(0, 0.75f, 0), 0.7f, glm::vec3(0.97f) * lit);
                    gParticles.burst(b.d->look.trail, at - d * 1.0f, -d, 0.6f, 0.6f);
                    continue;
                }
                blobs.beam(vp, at - d * 2.2f, at, 0.45f, c * 0.8f);
                blobs.beam(vp, at - d * 0.8f, at + d * 0.4f, 0.9f, c * 1.1f);
                gParticles.burst(b.d->look.trail, at - d * 1.0f, -d, 0.6f, 0.6f);
            }
            for (const SpellSystem::Beam& b : ss.beams()) {
                float k = 1.0f - b.age / SpellSystem::BEAM_SHOW;
                blobs.beam(vp, b.a, b.b, 0.25f + 0.35f * k, b.d->look.color * (0.8f + 0.4f * k));
            }
            auto ring = [&](glm::vec3 c, float r, glm::vec3 col, float lift, int n, float spin) {
                for (int i = 0; i < n; i++) {
                    float a0 = spin + 6.2831853f * i / n, a1 = spin + 6.2831853f * (i + 0.55f) / n;
                    blobs.beam(vp, c + glm::vec3(std::cos(a0) * r, lift, std::sin(a0) * r), c + glm::vec3(std::cos(a1) * r, lift, std::sin(a1) * r), 0.25f, col);
                }
            };
            // spells' zones (ground effects `spell:<id>`, game/GroundEffects.h): a rune's two turning rings, a wall's
            // strip, an area's ring
            for (const Simulation::GroundEffect& w : here->sim.groundEffects()) {
                const ground::Def* gd = gGroundEffects.at(w.def);
                if (!gd || gd->spell.empty() || here->sim.groundAge(w) < 0.0f) continue;
                const glm::vec3 col = gd->color;
                if (gd->trigger == ground::Trigger::Enter) {
                    float pulse = here->sim.groundAge(w) < gd->telegraph ? 0.5f : 0.75f + 0.25f * std::sin(now * 4.0f);
                    ring(w.origin, gd->radius, col * pulse * 1.4f, 0.15f, 12, now * 0.6f);
                    ring(w.origin, gd->radius * 0.5f, col * pulse * 1.4f, 0.15f, 6, -now * 0.9f);
                } else if (gd->shape == ground::Shape::Strip) {
                    const glm::vec3 side(-w.dir.z, 0.0f, w.dir.x);
                    blobs.beam(vp, w.origin - side * (gd->width * 0.5f) + glm::vec3(0, 0.2f, 0), w.origin + side * (gd->width * 0.5f) + glm::vec3(0, 0.2f, 0), 0.4f, col);
                } else if (gd->trigger == ground::Trigger::Every) {
                    ring(w.origin, gd->radius, col * 1.2f, 0.2f, 16, now * 0.3f);
                }
            }
            for (Human* h : here->sim.bodies())
                if (h->aura) ring(h->position, h->aura->radius, h->aura->look.color * (1.1f + 0.3f * std::sin(now * 5.0f)), 0.3f, 14, now);
        }

        // The Build tab (game/BuildPlan.h): the grid round the cursor, what
        // it's snapped to, and what a drag would make (a foundation's
        // outline, walls)
        if (gState == GameState::Playing && hands.hammerActive && build.mode == HammerMode::Plan && build.planHasCursor) {
            glm::mat4 vp = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE) * glr->getViewMatrix();
            const glm::vec3 GRIDC(0.55f, 0.6f, 0.7f), DRAG(1.0f, 0.85f, 0.35f), PART(0.35f, 0.95f, 1.0f), FREE(1.0f, 1.0f, 1.0f);
            const float G = (float)plan::GRID;
            const bool cells = build.planTool == PlanTool::Foundation || build.planTool == PlanTool::Farm;
            float y = (build.planDrag ? (float)build.planY : build.planHoverY) + 0.15f;
            glm::ivec2 c = build.planCursor;
            if (build.planTool != PlanTool::Frame) {
                // grid lines: cell edges (foundations) or the lines walls run on
                glm::vec2 o = cells ? glm::vec2(c) * G : glm::vec2(glm::ivec2(PlanManager::gridOf(c.x), PlanManager::gridOf(c.y)) * plan::GRID) + glm::vec2(0.5f);
                for (int i = -4; i <= 5; i++) {
                    blobs.beam(vp, glm::vec3(o.x + i * G, y, o.y - 4 * G), glm::vec3(o.x + i * G, y, o.y + 5 * G), 0.12f, GRIDC);
                    blobs.beam(vp, glm::vec3(o.x - 4 * G, y, o.y + i * G), glm::vec3(o.x + 5 * G, y, o.y + i * G), 0.12f, GRIDC);
                }
            }
            auto post = [&](glm::vec2 at, float h, glm::vec3 col) { blobs.beam(vp, glm::vec3(at.x, y, at.y), glm::vec3(at.x, y + h, at.y), 0.5f, col); };
            auto line = [&](glm::vec2 a, glm::vec2 b, float yy, glm::vec3 col) { blobs.beam(vp, glm::vec3(a.x, yy, a.y), glm::vec3(b.x, yy, b.y), 0.4f, col); };
            const glm::vec3 snapCol = build.planSnap == 1 ? PART : build.planSnap == 2 ? FREE : DRAG;
            if (build.planTool == PlanTool::Frame || build.planTool == PlanTool::Stair) {
                if (build.planFrameShow)
                    for (int i = 0; i < 4; i++) blobs.beam(vp, build.planFrame[i], build.planFrame[(i + 1) % 4], 0.35f, DRAG);
            } else if (!build.planDrag) {
                if (cells) { glm::vec2 lo = glm::vec2(c) * G, hi = lo + glm::vec2(G); line(lo, { hi.x, lo.y }, y, DRAG); line({ hi.x, lo.y }, hi, y, DRAG); line(hi, { lo.x, hi.y }, y, DRAG); line({ lo.x, hi.y }, lo, y, DRAG); }
                else if (build.planTool == PlanTool::Pillar) {
                    float r = build.planPillar * 0.5f; glm::vec2 m = glm::vec2(c) + glm::vec2(0.5f);
                    line(m + glm::vec2(-r, -r), m + glm::vec2(r, -r), y, snapCol); line(m + glm::vec2(r, -r), m + glm::vec2(r, r), y, snapCol);
                    line(m + glm::vec2(r, r), m + glm::vec2(-r, r), y, snapCol); line(m + glm::vec2(-r, r), m + glm::vec2(-r, -r), y, snapCol);
                    post(m, (float)build.planWallH, snapCol);
                }
                else post(glm::vec2(c) + glm::vec2(0.5f), 6.0f, snapCol);
            } else if (cells) {
                glm::ivec2 lo = glm::min(build.planA, build.planB), hi = glm::max(build.planA, build.planB);
                glm::vec2 a = glm::vec2(lo) * G - glm::vec2(1.0f), b = glm::vec2(hi + glm::ivec2(1)) * G + glm::vec2(1.0f);
                float top = (float)(build.planY + build.planFloor) + 0.1f;
                for (float yy : { y, top }) { line(a, { b.x, a.y }, yy, DRAG); line({ b.x, a.y }, b, yy, DRAG); line(b, { a.x, b.y }, yy, DRAG); line({ a.x, b.y }, a, yy, DRAG); }
            } else {
                float h = build.planTool == PlanTool::Roof ? (float)build.planPeak : build.planTool == PlanTool::Fence ? (float)build.planFenceH : (float)build.planWallH;
                auto wall = [&](glm::ivec2 a, glm::ivec2 b) {
                    glm::vec2 A = glm::vec2(a) + glm::vec2(0.5f), B = glm::vec2(b) + glm::vec2(0.5f);
                    line(A, B, y, DRAG); line(A, B, y + h, DRAG);
                    post(A, h, DRAG); post(B, h, snapCol);
                };
                if (build.planTool == PlanTool::Room || build.planTool == PlanTool::Roof) {
                    glm::ivec2 lo = glm::min(build.planA, build.planB), hi = glm::max(build.planA, build.planB);
                    wall(lo, { hi.x, lo.y }); wall({ hi.x, lo.y }, hi); wall(hi, { lo.x, hi.y }); wall({ lo.x, hi.y }, lo);
                } else wall(build.planA, build.planB);
            }
        }

        // The fishing line and bobber (game/Fishing.h): from the rod's
        // tip, sagging while it waits, drawn taut while it's reeled
        if (gState == GameState::Playing && rod.active() && rod.phase != fishing::Rod::Phase::Winding) {
            glm::mat4 vp = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE) * glr->getViewMatrix();
            const glm::vec3 a = rodTip, b = rod.bobber;
            const float dist = glm::length(b - a);
            const float sag = dist * (rod.reeling() || rod.phase == fishing::Rod::Phase::Bite ? 0.02f : 0.10f);
            glm::vec3 prev = a;
            for (int i = 1; i <= 12; i++) {
                float u = i / 12.0f;
                glm::vec3 p = glm::mix(a, b, u) - glm::vec3(0.0f, sag * 4.0f * u * (1.0f - u), 0.0f);
                blobs.beam(vp, prev, p, 0.06f, glm::vec3(0.86f, 0.86f, 0.82f));
                prev = p;
            }
            if (rod.phase != fishing::Rod::Phase::Done) {
                glm::vec3 c = b - glm::vec3(0.0f, rod.dip * 0.4f, 0.0f);
                blobs.draw(vp, c - glm::vec3(0.3f, 0.0f, 0.3f), glm::vec3(0.6f, 0.35f, 0.6f), 0.0f, glm::vec3(0.92f, 0.92f, 0.90f));
                blobs.draw(vp, c - glm::vec3(0.3f, 0.35f, 0.3f), glm::vec3(0.6f, 0.35f, 0.6f), 0.0f, glm::vec3(0.86f, 0.18f, 0.16f));
            }
        }

        // The grapple (game/Grapple.h): each rope out, from the body's
        // hand to the hook (flying out while it's thrown); and where
        // yours would catch, outlined
        if (gState == GameState::Playing) {
            glm::mat4 vp = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE) * glr->getViewMatrix();
            const glm::vec3 ROPE(0.72f, 0.58f, 0.36f), HOOK(0.62f, 0.64f, 0.70f);
            float alpha = std::clamp(physicsTime / PHYSICS_STEP, 0.0f, 1.0f);
            auto rope = [&](const Human& h, glm::vec3 drawnAt) {
                const GrappleState& g = h.grapple;
                if (!g.active()) return;
                glm::vec3 side(-h.facing.z, 0.0f, h.facing.x);
                glm::vec3 from = drawnAt + glm::vec3(0.0f, h.height * grapple::HAND_UP, 0.0f) + h.facing * 1.2f + side * 1.0f;
                glm::vec3 tip = g.tip(glm::length(g.anchor - g.from) / grapple::THROW_SPEED);
                if (g.phase == GrappleState::Phase::Throw) tip = glm::mix(tip, g.anchor, std::min(1.0f, alpha * PHYSICS_STEP * grapple::THROW_SPEED / std::max(1.0f, glm::length(g.anchor - g.from))));
                blobs.beam(vp, from, tip, 0.35f, ROPE);
                glm::vec3 d = glm::length(tip - from) > 1e-3f ? glm::normalize(tip - from) : glm::vec3(0, 1, 0);
                blobs.beam(vp, tip - d * 1.4f, tip, 0.8f, HOOK);                  // the hook
            };
            rope(player, controller.renderPosition);
            for (const auto& p : here->sim.players()) if (p.get() != &player && p->uuid != player.uuid) rope(*p, p->position);
            hud.grappleMark = false;
            if (grappleAim.ok && !player.grapple.active()) {            // framed on the HUD too (Hud::drawGrappleMark)
                glm::vec4 c = vp * glm::vec4(grappleAim.at, 1.0f);
                if (c.w > 0.1f) {
                    UIRenderer* uiR = gRenderer->getUIRenderer();
                    hud.grappleMark = true; hud.grappleMarkBody = grappleAim.on != 0;
                    hud.grappleMarkX = (c.x / c.w * 0.5f + 0.5f) * (float)uiR->getWidth();
                    hud.grappleMarkY = (0.5f - c.y / c.w * 0.5f) * (float)uiR->getHeight();
                }
            }
            if (grappleAim.ok && !player.grapple.active()) {
                float pulse = 0.5f + 0.5f * std::sin((float)glfwGetTime() * 6.0f);
                glm::vec3 c = grappleAim.on ? glm::vec3(1.0f, 0.45f, 0.35f) : glm::vec3(1.0f, 0.92f, 0.55f);
                float r = grappleAim.on ? 1.2f : 0.75f + 0.1f * pulse;
                blobs.drawOutline(vp, grappleAim.at - glm::vec3(0.0f, r, 0.0f), glm::vec3(r * 2.0f), 45.0f, c * (0.8f + 0.2f * pulse), 0.25f);
            }
        }

        weaponFx.finishFrame();
        // Slash trails, then particles: over the world and the bodies
        if (trails.count()) {
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                              Camera::NEAR_PLANE, Camera::FAR_PLANE);
            trails.draw(proj * glr->getViewMatrix());
        }
        hud.popups.clear();
        if (!popups.empty()) {
            glm::mat4 vp = glm::perspective(glm::radians(Camera::FOV_DEG), aspect, Camera::NEAR_PLANE, Camera::FAR_PLANE) * glr->getViewMatrix();
            for (const WorldPopup& p : popups) {
                glm::vec4 c = vp * glm::vec4(p.at, 1.0f);
                if (c.w < 0.1f) continue;
                float u = p.age / p.life;
                Hud::Popup hp{ (c.x / c.w * 0.5f + 0.5f) * gRenderer->getScreenWidth(),
                               (1.0f - (c.y / c.w * 0.5f + 0.5f)) * gRenderer->getScreenHeight(),
                               p.text, u < 0.6f ? 1.0f : 1.0f - (u - 0.6f) / 0.4f, p.scale + (p.age < 0.08f ? 1 : 0), { p.rgb[0], p.rgb[1], p.rgb[2] } };
                hud.popups.push_back(hp);
            }
        }
        if (shotToastT > 0.0f) {
            Hud::Popup hp{ gRenderer->getScreenWidth() * 0.5f, 70.0f, shotToast, std::min(1.0f, shotToastT / 0.5f), 2, { 1.0f, 1.0f, 1.0f } };
            hud.popups.push_back(hp);
        }
        // Particles (render/Particles.h): over the world and the bodies
        auto* coastView=dynamic_cast<const CaribbeanGenerator*>(here->gen.get());
        bool wildlife=gSettings.coastalAtmosphere && gSettings.particles>0 && coastView && coastView->isResort() &&
                      gFrameLight.sky.night<0.85f;
        if (gParticles.count() || wildlife) {
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                              Camera::NEAR_PLANE, Camera::FAR_PLANE);
            particleRenderer.draw(gParticles, proj * glr->getViewMatrix(), camera.position,
                                  OpenGLRenderer::FOG_COLOR, OpenGLRenderer::fogDensity, wildlife,
                                  float(std::fmod(glfwGetTime(),36000.0)),1.f-glm::smoothstep(0.18f,0.85f,gFrameLight.sky.night),
                                  [&](glm::vec3 p){return here->world->typeAtVoxel(int(p.x),int(p.y),int(p.z))==BLOCK_WATER;});
        }

        // Debug overlay (F3): lines now, labels to the HUD
        hud.debugLabels.clear();
        if (gDebug.on) {
            if (player.swing.active()) {
                if (!wasSwinging) axeTrail.clear();
                if (player.swing.traceValid && axeTrail.size() < 120) axeTrail.push_back(player.swing.lastBlade);
            }
            wasSwinging = player.swing.active();
            glm::mat4 proj = glm::perspective(glm::radians(Camera::FOV_DEG), aspect,
                                              Camera::NEAR_PLANE, Camera::FAR_PLANE);
            glm::mat4 vp = proj * glr->getViewMatrix();
            gDungeonWorld = dynamic_cast<const DungeonGenerator*>(here->gen.get());
            debugview::build(debugDraw, here->sim, here->wood.get(), player, axeTrail);
            debugDraw.flush(vp);
            float sw = (float)gRenderer->getScreenWidth(), shh = (float)gRenderer->getScreenHeight();
            for (auto& l : debugDraw.takeLabels()) {
                glm::vec4 c = vp * glm::vec4(l.at, 1.0f);
                if (c.w < 0.1f || glm::length(l.at - camera.position) > 160.0f) continue;
                float x = (c.x / c.w * 0.5f + 0.5f) * sw, y = (1.0f - (c.y / c.w * 0.5f + 0.5f)) * shh;
                if (x < -200 || x > sw + 200 || y < -50 || y > shh + 50) continue;
                hud.debugLabels.push_back({ x, y, l.text, l.color });
            }
        } else debugDraw.clear();

        // ── Outlines: target block, selection, paste ──────
        // Twelve thin boxes along the edges of [lo, hi).
        // Thickness grows with distance so far edges stay
        // visible.
        auto wire = [&](glm::vec3 lo, glm::vec3 hi, glm::vec3 col) {
            glm::vec3 mid = (lo + hi) * 0.5f;
            float t = std::max(0.06f,
                glm::length(mid - camera.position) * 0.004f);
            glm::vec3 s = hi - lo;
            for (int a = 0; a < 3; a++) {          // edge direction
                int b = (a + 1) % 3, c = (a + 2) % 3;
                for (int i = 0; i < 4; i++) {
                    glm::vec3 base = lo;
                    base[b] += (i & 1) ? s[b] : 0.0f;
                    base[c] += (i & 2) ? s[c] : 0.0f;
                    glm::vec3 size(t);
                    size[a] = s[a] + t;
                    // drawBox places boxes by the centre of
                    // their bottom face
                    glm::vec3 centre = base;
                    centre[a] += s[a] * 0.5f;
                    glm::vec3 bottom = centre - glm::vec3(0.0f, size.y * 0.5f, 0.0f);
                    glr->drawBox(bottom, size, 0.0f, col);
                }
            }
        };

        // Builder's Hammer: outline of the chosen structure
        // where it would go — green if it can be placed, red
        // if not — plus its anchor voxel
        gpuTimers.mark("effects");
        // The painted ground's materials (shaders/paint.glsl): each atlas tile a
        // class, from the smooth ground blocks' names (a grass block's top is
        // grass, its under tile earth); when the blocks or the pack change
        if (blockTable) {
            static const BlockRenderTable* paintedFor = nullptr;
            if (paintedFor != blockTable.get()) {
                paintedFor = blockTable.get();
                auto classOf = [](const std::string& n) -> int {
                    auto has = [&](const char* s) { return n.find(s) != std::string::npos; };
                    if (has("snow") || has("ice")) return 5;
                    if (has("sandstone")) return 4;
                    if (has("sand")) return 3;
                    if (has("grass") || has("moss") || has("meadow") || has("lawn")) return 1;
                    if (has("dirt") || has("path") || has("mud") || has("soil") || has("farm") || has("clay") || has("podzol")) return 2;
                    if (has("stone") || has("rock") || has("granite") || has("basalt") || has("slate") || has("cobble") ||
                        has("gravel") || has("andesite") || has("diorite") || has("cliff")) return 4;
                    return 0;
                };
                const int cols = std::max(1, glr->atlasColumns());
                std::vector<int> cls(256, -1);
                const BlockRenderTable& T = *blockTable;
                auto mark = [&](int tx, int ty, int c) { const int i = ty * cols + tx; if (i >= 0 && i < 256 && cls[(size_t)i] < 0) cls[(size_t)i] = c; };
                for (size_t id = 1; id < gRegistry.size() && id < T.blocks.size(); id++) {     // tops first
                    const BlockRenderInfo& b = T.get((uint16_t)id);
                    if (!b.smooth) continue;
                    mark(b.tileX[FACE_TOP], b.tileY[FACE_TOP], classOf(gRegistry.get((uint16_t)id).name));
                }
                for (size_t id = 1; id < gRegistry.size() && id < T.blocks.size(); id++) {     // then the under tiles
                    const BlockRenderInfo& b = T.get((uint16_t)id);
                    if (!b.smooth) continue;
                    int c = classOf(gRegistry.get((uint16_t)id).name);
                    if (c == 1) c = 2;                         // (under the grass: its earth)
                    mark(b.tileX[FACE_BOTTOM], b.tileY[FACE_BOTTOM], c);
                }
                // the placed plants the grass shader draws near (shaders/chunk.frag hides their sprites there,
                // and past it draws them in the same look): 6 grass, 8 + c a flower of colour c (paint.glsl
                // PAINT_FLOWER; the same names as the grass field's plantCode below)
                for (size_t id = 1; id < gRegistry.size() && id < T.blocks.size(); id++) {
                    const BlockRenderInfo& b = T.get((uint16_t)id);
                    if (!b.sprite) continue;
                    const std::string& n = gRegistry.get((uint16_t)id).name;
                    static const char* FLOWERS[8] = { "poppy", "buttercup", "daisy", "cornflower", "bellflower", "campion", "marigold", "flower" };
                    int pc = n.find("grass") != std::string::npos ? 6 : 0;
                    for (int c = 0; c < 8 && pc == 0; c++) if (n.find(FLOWERS[c]) != std::string::npos) pc = 8 + c;
                    if (pc == 0) continue;
                    for (int f = 0; f < 6; f++) mark(b.tileX[f], b.tileY[f], pc);
                }
                for (int& c : cls) if (c < 0) c = 0;
                // the tiles the shaders colour (Settings > Block colours; chunk.frag), in bits 8+: 1 a grass
                // top, 2 a grass block's side (its turf), 3 leaves, 4 water
                {
                    std::vector<int> tint(256, 0);
                    auto tintTile = [&](int tx, int ty, int c) { const int i = ty * cols + tx; if (i >= 0 && i < 256 && tint[(size_t)i] == 0) tint[(size_t)i] = c; };
                    for (size_t id = 1; id < gRegistry.size() && id < T.blocks.size(); id++) {
                        const BlockRenderInfo& b = T.get((uint16_t)id);
                        if (b.sprite) continue;
                        const VoxelTypeDef& d = gRegistry.get((uint16_t)id);
                        const std::string& n = d.name;
                        if (n == "water" || (d.isFluid() && n.find("water") != std::string::npos)) { for (int f = 0; f < 6; f++) tintTile(b.tileX[f], b.tileY[f], 4); }
                        else if (n.find("leaves") != std::string::npos) { for (int f = 0; f < 6; f++) tintTile(b.tileX[f], b.tileY[f], 3); }
                        else if (n == "grass" || n.find("grass_block") != std::string::npos || n == "meadow" || n == "lawn") {
                            tintTile(b.tileX[FACE_TOP], b.tileY[FACE_TOP], 1);
                            for (int f = 0; f < 6; f++) if (f != FACE_TOP && f != FACE_BOTTOM) tintTile(b.tileX[f], b.tileY[f], 2);
                        }
                    }
                    for (int i = 0; i < 256; i++) cls[(size_t)i] |= tint[(size_t)i] << 8;
                    // each tile's depth (Settings > Surface depth; chunk.frag reliefH), bits 12-15: 0 flat ..
                    // 15 the deepest. Built things deepest (mortar, boards, set stones), rock next, loose
                    // ground a little; never glass, light, fluids, plants or what the shaders colour
                    std::vector<int> depth(256, -1);
                    for (size_t id = 1; id < gRegistry.size() && id < T.blocks.size(); id++) {
                        const BlockRenderInfo& b = T.get((uint16_t)id);
                        const VoxelTypeDef& d = gRegistry.get((uint16_t)id);
                        const std::string& n = d.name;
                        auto has = [&](const char* w) { return n.find(w) != std::string::npos; };
                        int k = 0;
                        if (b.sprite || d.pane || d.isFluid() || d.isPlant() || d.emitsLight() || d.filters() || !d.isSolid() ||
                            has("glass") || has("leaves") || has("marker") || has("portal") || has("wool") || has("rug") || has("ice"))
                            k = 0;
                        else if (has("brick") || has("cobble") || has("plank") || has("slate") || has("roof_tiles") || has("fieldstone") ||
                                 has("timber") || has("wainscot") || has("bookshelf") || has("chest") || has("log") || has("thatch"))
                            k = 15;
                        else if (has("stone") || has("rock") || has("sandstone") || has("limestone") || has("obsidian") || has("pumice") ||
                                 has("plaster") || has("whitewash") || has("driftwood") || has("workbench"))
                            k = 10;
                        else if (has("dirt") || has("gravel") || has("mud") || has("sand") || has("farmland") || has("cinder") || has("ash") ||
                                 has("rubble") || has("mycelium") || has("path"))
                            k = 5;
                        for (int f = 0; f < 6; f++) {
                            const int i = b.tileY[f] * cols + b.tileX[f];
                            if (i < 0 || i >= 256) continue;
                            if (tint[(size_t)i] != 0) k = 0;              // (the shaders' own colours: flat)
                            depth[(size_t)i] = depth[(size_t)i] < 0 ? k : std::min(depth[(size_t)i], k);   // (a tile two blocks share: the flatter)
                        }
                    }
                    for (int i = 0; i < 256; i++) if (depth[(size_t)i] <= 0 && glr->getAtlas().hasHeight(i % cols, i / cols)) depth[(size_t)i] = 12;   // (drawn heights: deep, whatever the block)
                    for (int i = 0; i < 256; i++) if (depth[(size_t)i] > 0) {
                        cls[(size_t)i] |= depth[(size_t)i] << 12;
                        if (glr->getAtlas().lightGrooves(i % cols, i / cols)) cls[(size_t)i] |= 1 << 16;   // (its grooves are the light pixels)
                        if (glr->getAtlas().hasHeight(i % cols, i / cols)) cls[(size_t)i] |= 1 << 17;     // (its heights drawn: heights.png)
                    }
                }
                glr->setGroundPaint(cls);
                // the ground's patterns (blocks.toml `ground`): each smooth block's top tile, its pattern
                // and tint (shaders/smooth.frag groundPattern; Settings > Ground detail)
                {
                    std::vector<int> look(256, 0);
                    std::vector<glm::vec4> looks;
                    for (size_t id = 1; id < gRegistry.size() && id < T.blocks.size(); id++) {
                        const BlockRenderInfo& b = T.get((uint16_t)id);
                        const VoxelTypeDef& d = gRegistry.get((uint16_t)id);
                        if (!b.smooth || d.ground < 0 || (int)looks.size() >= OpenGLRenderer::MAX_GROUND_LOOKS) continue;
                        const int i = b.tileY[FACE_TOP] * cols + b.tileX[FACE_TOP];
                        if (i < 0 || i >= 256 || look[(size_t)i]) continue;
                        looks.push_back(glm::vec4(d.color[0], d.color[1], d.color[2], (float)d.ground));
                        look[(size_t)i] = (int)looks.size();
                    }
                    glr->setGroundLooks(look, looks);
                }
                // the far land's colours that are a painted material's (render/FarTerrain.h paintKeys:
                // the far view is built from each block's top tile average)
                FarTerrain::paintKeys.clear();
                for (size_t id = 1; id < gRegistry.size() && id < T.blocks.size(); id++) {
                    const BlockRenderInfo& b = T.get((uint16_t)id);
                    if (!b.smooth) continue;
                    const int c = classOf(gRegistry.get((uint16_t)id).name);
                    if (c <= 0) continue;
                    const glm::vec3 rgb = glm::vec3(glr->tileAverage(b.tileX[FACE_TOP], b.tileY[FACE_TOP])) / 255.0f;
                    bool seen = false;
                    for (const auto& k : FarTerrain::paintKeys) if (glm::length(k.rgb - rgb) < 0.01f) seen = true;
                    if (!seen && FarTerrain::paintKeys.size() < (size_t)FarTerrain::MAX_PAINT_KEYS) FarTerrain::paintKeys.push_back({ rgb, c });
                }
            }
        }
        // Grass blades round the camera, over grass blocks (render/GrassField.h;
        // Settings > Grass): the field's map follows the camera a column at a time
        {   // the eye over the ground under it (the near grass map's column there; else the mid map's; else the
            // world's height map): the grass's and the trees' distances count it (OpenGLRenderer grassLift, treeLift)
            const glm::vec3 eye = glr->viewPosition();
            const bool maps = gSettings.grassStyle > 0;
            const int ex = (int)std::floor(eye.x), ez = (int)std::floor(eye.z);
            const GrassField::Col& c1 = gGrass.at(ex, ez);
            const GrassField::Col& c2 = gGrassMid.at(ex >> 1, ez >> 1);
            float ground = -1.0f;
            if (maps && c1.wx == (float)ex && c1.wz == (float)ez && c1.top > 0.0f) ground = c1.top;
            else if (maps && c2.wx == (float)(ex >> 1) && c2.wz == (float)(ez >> 1) && c2.top > 0.0f) ground = c2.top;
            else if (gFrameLight.terrain && gFrameLight.terrain->ready()) ground = gFrameLight.terrain->groundAt(eye.x, eye.z);
            glr->setGrassEye(ground >= 0.0f ? eye.y - ground : 0.0f);
        }
        const double grassT0 = glfwGetTime();
        if (gSettings.grassStyle > 0 && blockTable && here->world) {
            static const ChunkManager* grassWorld = nullptr;
            if (grassWorld != here->world.get()) { gGrass.reset(); gGrassMid.reset(); gGrassFar.reset(); grassWorld = here->world.get(); }
            // round the eye the frame is drawn from, but read the columns from the body's height:
            // a third-person camera high over the player looking down is past the scan's reach
            // below it (Eddie: "grass does not render looking straight down in third person")
            const glm::vec3 eye = glr->viewPosition();
            const glm::vec3 grassAt(eye.x, std::min(eye.y, player.position.y + 6.0f), eye.z);   // (player.position: the feet)
            const glm::vec3 gc = grassRound(here->world.get(), gGrass, gGrassMid, gGrassFar, grassAt, nullptr);
            // and past them, out over the land: low cards from the world's height map (Settings > Grass distant)
            if (gSettings.grassDistant == 1) {
                if (farView) glr->drawGrassDistant(gSettings.grassStyle, gc, 1, nullptr, farView->nearMaskTexture(), farView->worldChunks());
                else glr->drawGrassDistant(gSettings.grassStyle, gc);
            }
        }
        const float grassMs = (float)((glfwGetTime() - grassT0) * 1000.0);
        scriptGrassSum += grassMs; scriptGrassWorst = std::max(scriptGrassWorst, grassMs);
        gpuTimers.mark("grass");
        // The water's top with waves, after everything solid, far sections first
        // (Settings > Water: Waves; Mesher.h emitWaterTop, OpenGLRenderer::beginWater)
        {
            struct WSec { float d; int cx, sy, cz; };
            static std::vector<WSec> wsecs;
            wsecs.clear();
            for (int cx = pc.x - MESH_DISTANCE; cx <= pc.x + MESH_DISTANCE; cx++)
            for (int cz = pc.y - MESH_DISTANCE; cz <= pc.y + MESH_DISTANCE; cz++) {
                if (!streamer->hasMesh(cx, cz)) continue;
                for (int sy = 0; sy < SECTIONS; sy++) {
                    const ChunkMesh* mesh = streamer->getMesh(cx, sy, cz);
                    if (!mesh || !mesh->hasWater()) continue;
                    glm::vec3 c = here->world->chunkOrigin(cx, cz) + glm::vec3(VOXEL_DIM * 0.5f, (sy + 0.5f) * VOXEL_DIM, VOXEL_DIM * 0.5f);
                    wsecs.push_back({ glm::length(c - camera.position), cx, sy, cz });
                }
            }
            // spray where the waterfalls land (Settings > Waterfalls: Falling, with the toon
            // look; Mesher findFalls): a few drops a second at each foot near, more for a
            // longer drop (Claude, 2026-12-03)
            if (gSettings.waterFalls == 1 && gSettings.waterLook >= 1 && gSettings.waterStyle == 2 && gSettings.particles > 0 && gState == GameState::Playing) {
                static std::mt19937 sprayRng(1234u);
                std::uniform_real_distribution<float> u01(0.0f, 1.0f);
                for (const WSec& w : wsecs) {
                    if (w.d > 110.0f) continue;
                    const ChunkMesh* mesh = streamer->getMesh(w.cx, w.sy, w.cz);
                    const glm::vec3 o = here->world->chunkOrigin(w.cx, w.cz) + glm::vec3(0.0f, (float)(w.sy * VOXEL_DIM), 0.0f);
                    for (const glm::vec4& f : mesh->falls) {
                        const glm::vec3 at = o + glm::vec3(f);
                        const float dist = glm::length(at - camera.position);
                        if (dist > 70.0f) continue;
                        const float rate = 2.5f + std::min(f.w, 12.0f) * 0.5f;          // bursts a second
                        if (u01(sprayRng) < rate * frameDt)
                            gParticles.burst("fall_spray", at + glm::vec3(0.0f, 0.3f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 1.0f, 1.0f, 0.8f + std::min(f.w, 10.0f) * 0.05f);
                    }
                }
            }
            if (!wsecs.empty()) {
                std::sort(wsecs.begin(), wsecs.end(), [](const WSec& a, const WSec& b) { return a.d > b.d; });
                glr->beginWater();
                for (const WSec& w : wsecs)
                    glr->drawWater(*streamer->getMesh(w.cx, w.sy, w.cz),
                                   here->world->chunkOrigin(w.cx, w.cz) + glm::vec3(0.0f, (float)(w.sy * VOXEL_DIM), 0.0f),
                                   streamer->getLightTexture(w.cx, w.sy, w.cz), streamer->getCanopyTexture(w.cx, w.cz),
                                   streamer->getFlowTexture(w.cx, w.cz), streamer->getTintTexture(w.cx, w.sy, w.cz));
                glr->endWater();
                gpuTimers.mark("water");
            }
        }
        // Window glass, after everything solid (chunks, roofs, bodies, props), far sections first
        // (Mesher.h panes, OpenGLRenderer::beginPanes)
        {
            struct PaneSec { float d; int cx, sy, cz; };
            std::vector<PaneSec> paneSecs;
            for (int cx = pc.x - MESH_DISTANCE; cx <= pc.x + MESH_DISTANCE; cx++)
            for (int cz = pc.y - MESH_DISTANCE; cz <= pc.y + MESH_DISTANCE; cz++) {
                if (!streamer->hasMesh(cx, cz)) continue;
                for (int sy = 0; sy < SECTIONS; sy++) {
                    const ChunkMesh* mesh = streamer->getMesh(cx, sy, cz);
                    if (!mesh || !mesh->hasPanes()) continue;
                    glm::vec3 c = here->world->chunkOrigin(cx, cz) + glm::vec3(VOXEL_DIM * 0.5f, (sy + 0.5f) * VOXEL_DIM, VOXEL_DIM * 0.5f);
                    paneSecs.push_back({ glm::length(c - camera.position), cx, sy, cz });
                }
            }
            if (!paneSecs.empty()) {
                std::sort(paneSecs.begin(), paneSecs.end(), [](const PaneSec& a, const PaneSec& b) { return a.d > b.d; });
                glr->beginPanes();
                for (const PaneSec& p : paneSecs)
                    glr->drawPanes(*streamer->getMesh(p.cx, p.sy, p.cz),
                                   here->world->chunkOrigin(p.cx, p.cz) + glm::vec3(0.0f, (float)(p.sy * VOXEL_DIM), 0.0f),
                                   streamer->getLightTexture(p.cx, p.sy, p.cz), streamer->getCanopyTexture(p.cx, p.cz),
                                   streamer->getFlowTexture(p.cx, p.cz), streamer->getTintTexture(p.cx, p.sy, p.cz));
                glr->endPanes();
                gpuTimers.mark("glass");
            }
        }
        if (gFrameLight.underwater) { glr->drawUnderwater(); gpuTimers.mark("under water"); }
        if (hands.hammerActive && !hands.previewBoxes.empty() && rules.worldInteraction) {
            // a blueprint or a building to copy: every piece, and the whole
            glm::vec3 col = build.mode == HammerMode::Copy ? glm::vec3(1.0f, 0.85f, 0.3f)
                          : hands.previewWhy.empty() ? glm::vec3(0.3f, 0.95f, 0.4f) : glm::vec3(1.0f, 0.3f, 0.25f);
            glm::ivec3 lo(1 << 30), hi(-(1 << 30));
            for (auto& [a, b] : hands.previewBoxes) {
                wire(glm::vec3(a), glm::vec3(b) + 1.0f, col * 0.7f);
                lo = glm::min(lo, a); hi = glm::max(hi, b);
            }
            wire(glm::vec3(lo) - 0.05f, glm::vec3(hi) + 1.05f, col);
        } else if (hands.hammerActive && hands.previewHas && rules.worldInteraction && build.mode == HammerMode::Piece) {
            if (const StructureType* t = build.type()) {
                const VoxelVolume& v = gStructures.shape(t->id, build.shownSpec, 0, build.shownRot);
                glm::vec3 lo(hands.previewSpot - v.anchor);
                wire(lo, lo + glm::vec3(v.size),
                     hands.previewWhy.empty() ? glm::vec3(0.3f, 0.95f, 0.4f)
                                              : glm::vec3(1.0f, 0.3f, 0.25f));
                // a wall with an outside: an arrow out of its outside face
                // (the ghost below shows the faces themselves)
                if (gStructures.faced(*t, build.shownSpec)) {
                    glm::ivec2 o = StructureManager::outsideDir(build.shownRot);
                    glm::vec3 c = lo + glm::vec3(v.size) * 0.5f;
                    glm::vec3 out(o.x, 0, o.y);
                    glm::vec3 face = c + out * (glm::dot(glm::abs(out), glm::vec3(v.size)) * 0.5f);
                    glm::vec3 side(-out.z, 0, out.x);
                    glm::vec3 arrowCol(1.0f, 0.85f, 0.25f);
                    for (int k = 0; k < 6; k++)                    // the shaft: a run of small boxes
                        wire(face + out * (k + 0.25f) - 0.25f, face + out * (k + 0.25f) + 0.25f, arrowCol);
                    for (int k = 1; k <= 3; k++)                   // the head
                        for (float sd : { -1.0f, 1.0f }) {
                            glm::vec3 q = face + out * (6.0f - k) + side * (sd * k);
                            wire(q - 0.25f, q + 0.25f, arrowCol);
                        }
                }
                wire(glm::vec3(hands.previewSpot), glm::vec3(hands.previewSpot) + 1.0f,
                     glm::vec3(1.0f));
            }
        }

        if (rules.worldInteraction && hands.target.hit &&
            gState != GameState::DevMenu) {
            glm::vec3 b(hands.target.blockPos);
            wire(b - 0.01f, b + 1.01f, glm::vec3(0.05f));
        }
        // Cube tools: what will break (orange) and what the
        // Cube Tool would fill (green)
        if (rules.worldInteraction && gState != GameState::DevMenu) {
            if (hands.cubeBreakShown)
                wire(glm::vec3(hands.cubeBreak.lo) - 0.03f, glm::vec3(hands.cubeBreak.hi) + 1.03f,
                     glm::vec3(1.0f, 0.55f, 0.15f));
            if (hands.cubePlaceShown)
                wire(glm::vec3(hands.cubePlace.lo) - 0.12f, glm::vec3(hands.cubePlace.hi) + 1.12f,
                     glm::vec3(0.3f, 0.95f, 0.4f));
        }
        if (player.mode == GameMode::Dev) {
            if (dev.hasSelection())
                wire(glm::vec3(dev.selMin()) - 0.02f,
                     glm::vec3(dev.selMax()) + 1.02f,
                     glm::vec3(0.95f, 0.80f, 0.20f));
            else if (dev.hasPos1 || dev.hasPos2) {
                glm::vec3 p(dev.hasPos1 ? dev.pos1 : dev.pos2);
                wire(p, p + 1.0f, glm::vec3(0.95f, 0.80f, 0.20f));
            }

            // Where the paste tool would put the clipboard:
            // following the crosshair, or locked (brighter)
            const ItemDef& held = player.devInventory.heldDef();
            if (held.devTool == DevToolKind::Paste && dev.clipboard &&
                dev.pasteHasTarget(hands.target)) {
                glm::ivec3 at = dev.pasteTarget(hands.target);
                glm::vec3 lo(at - dev.clipboard->anchor);
                wire(lo, lo + glm::vec3(dev.clipboard->size),
                     dev.pasteLocked ? glm::vec3(1.0f, 0.4f, 1.0f)
                                     : glm::vec3(0.75f, 0.5f, 0.75f));
                // The anchor voxel itself
                wire(glm::vec3(at), glm::vec3(at) + 1.0f,
                     glm::vec3(1.0f, 1.0f, 1.0f));
            }

            // Brush and explosion: three rings showing the
            // size of the sphere they will make
            if ((held.devTool == DevToolKind::Explode ||
                 held.devTool == DevToolKind::Brush) && hands.target.hit) {
                bool blast = held.devTool == DevToolKind::Explode;
                glm::vec3 c = glm::vec3(blast ? hands.target.blockPos
                    : hands.target.blockPos + glm::ivec3(hands.target.normal)) + 0.5f;
                float r = dev.brushRadius;
                glm::vec3 col = blast ? glm::vec3(1.0f, 0.3f, 0.15f)
                                      : glm::vec3(0.3f, 0.9f, 0.45f);
                float t = std::max(0.08f,
                    glm::length(c - camera.position) * 0.004f);
                // Enough small cubes along each ring that they
                // touch and read as a solid line
                const int seg = std::max(48, std::min(720,
                    (int)(6.2831853f * r / (t * 1.6f))));
                for (int ring = 0; ring < 3; ring++)
                for (int i = 0; i < seg; i++) {
                    float ang = 6.2831853f * i / seg;
                    glm::vec3 p;
                    if (ring == 0)      p = { std::cos(ang), 0, std::sin(ang) };
                    else if (ring == 1) p = { std::cos(ang), std::sin(ang), 0 };
                    else                p = { 0, std::sin(ang), std::cos(ang) };
                    glm::vec3 at = c + p * r;
                    glr->drawBox(at - glm::vec3(0, t, 0), glm::vec3(t * 2.0f),
                                 0.0f, col);
                }
            }
        }
    };
    // The scene at the settings' render scale (OpenGLRenderer::beginScene);
    // the HUD after it is drawn at full size
    auto drawWorld = [&]() {
        auto* g = dynamic_cast<OpenGLRenderer*>(gRenderer.get());
        if (!g) { drawWorldScene(); gFrameLight.terrain = nullptr; return; }
        g->postOn = gSettings.glowStyle == 1;                // Settings > Glow (render/PostFx.h)
        g->beginScene(g->scaleFor(gSettings.renderScale), gSettings.renderScale == 1 || gDebug.on);
        drawWorldScene();
        g->endScene();
        gFrameLight.terrain = nullptr;     // (set again by the next scene: never left pointing at a world that's gone)
    };

    gState = GameState::MainMenu;
    glfwSetInputMode(window, GLFW_CURSOR,
                     GLFW_CURSOR_NORMAL);

    float lastFrame = (float)glfwGetTime();

    // Frame-rate readout in the window title
    float titleTimer  = 0.0f;
    int   titleFrames = 0;
    float worstFrame  = 0.0f;

    // ── The pause menu's buttons, from either place ─────────
    // Esc's pause menu and the inventory's left panel (the pad's
    // way there: Select + Start) offer the same buttons
    // (ui/PauseMenuScreen.h pauseButtons). Controls, Settings,
    // Character and the Dev Menu go back to where they came from.
    // Dropping and eating from the inventory: requests like any other (done here, or by the server)
    inventoryScreen.onDrop = [&](uint16_t item, int count, int slot) {
        if (!here || !here->editor || !here->structs) return;
        WorldRequest q; q.op = WorldRequest::Op::Drop; q.item = item;
        q.pos = glm::ivec3(count, slot, 0); q.dir = camera.front;
        hands.submit(q, player, *here->editor, *here->structs);
        if (hands.noticeAge < 0.1f) inventoryScreen.notice(hands.notice);
    };
    inventoryScreen.onEat = [&](uint16_t item) {
        if (!here || !here->editor || !here->structs) return;
        WorldRequest q; q.op = WorldRequest::Op::Eat; q.item = item;
        hands.submit(q, player, *here->editor, *here->structs);
        if (hands.noticeAge < 0.1f) inventoryScreen.notice(hands.notice);
    };
    GameState menuReturn = GameState::Paused;
    auto backToMenu = [&]() {
        if (menuReturn == GameState::Inventory) {
            inventoryScreen.setContext(&player);
            inventoryScreen.onEnter();
            inventoryOpenedFrame = true;
            gState = GameState::Inventory;
        } else {
            gState = GameState::Paused;
            pauseMenu.onEnter();
        }
        menuReturn = GameState::Paused;
    };
    // ── The map (ui/MapScreen.h): M, or the Map button ─────
    // Made from the world's generator the first time it's opened in a
    // world (ui/WorldMap.h); you, and the waters for its Fish tab (the
    // Vertical Slice: its lakes; else the kinds of water), each time
    GameState mapReturn = GameState::Playing;
    bool mapOpenedFrame = false;                      // the same M press must not close it (opened earlier this frame)
    auto openMap = [&](GameState from) {
        if (!here || !here->gen || !here->world) return;
        const std::string key = here->folder() + "#" + here->name();
        if (!mapScreen.hasMap(key)) {
            const float vox = (float)here->world->sizeX() * (float)VOXEL_DIM;
            const auto t0 = std::chrono::steady_clock::now();
            mapScreen.setMap(key, worldmap::forWorld(*here->gen, vox, here->name().empty() ? std::string("Map") : here->name()));
            std::cout << "map: made in " << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count() << " ms\n";
        }
        std::vector<MapScreen::Water> waters;
        int nearest = 0;
        const glm::vec2 me(player.position.x, player.position.z);
        fishing::Spot spot;                           // (your biome and climb: their own fish show too)
        {
            const uint8_t eco = here->gen->column((int)std::floor(me.x), (int)std::floor(me.y)).eco;
            if (eco != decor::ECO_NONE) {
                const auto& bi = island::biomeInfo(eco);
                spot.biome = fishing::biomeKey(bi.name); spot.group = fishing::biomeKey(bi.group);
            }
            spot.tier = here->gen->climbTier((int)std::floor(me.x), (int)std::floor(me.y));
        }
        if (const auto* sg = dynamic_cast<const SliceGenerator*>(here->gen.get())) {
            float best = 1e30f;
            for (const slice::Lake& L : sg->map().lakes) {
                const float d = glm::length(slice::Chart::world(glm::vec2(L.cx, L.cy)) - me);
                if (d < best) { best = d; nearest = (int)waters.size(); }
                waters.push_back({ L.name, "lake", L.key, spot.biome, spot.group, spot.tier });
            }
        } else if (const auto* cg = dynamic_cast<const CaribbeanGenerator*>(here->gen.get())) {   // (its own two: the sea, the stream)
            nearest = cg->fishKeyAt(me.x, me.y) == "caribbean_stream" ? 1 : 0;
            waters.push_back({ "The sea", "sea", "caribbean_sea", spot.biome, spot.group, spot.tier });
            waters.push_back({ "The stream", "river", "caribbean_stream", spot.biome, spot.group, spot.tier });
        } else {
            const std::string here_ = fishWaterKind(player.position);
            for (const char* k : { "lake", "river", "sea", "swamp", "spring", "pool" }) {
                bool any = false;                     // (a kind with fish of its own: not just "any water")
                for (const fishing::Catch& c : fishing::gFish.all)
                    for (const std::string& w : c.water) any = any || w == k;
                if (!any) continue;
                if (here_ == k) nearest = (int)waters.size();
                std::string name = k; name[0] = (char)std::toupper((unsigned char)name[0]);
                waters.push_back({ name, k, "", spot.biome, spot.group, spot.tier });
            }
        }
        mapScreen.open(me, std::atan2(camera.front.z, camera.front.x), &player.journal, std::move(waters), nearest);
        mapScreen.onEnter();
        mapReturn = from;
        mapOpenedFrame = true;
        gState = GameState::Map;
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    };
    // True if it was one of them (and it's been done)
    auto pauseButton = [&](ScreenResult r, GameState from) -> bool {
        menuReturn = from;
        if (r == ScreenResult::OpenDevMenu) {
            devMenu.setContext(&player, &dev, &build);
            devMenu.onEnter();
            gState = GameState::DevMenu;
        } else if (r == ScreenResult::OpenControls) {
            controlsScreen.onEnter();
            gState = GameState::Controls;
        } else if (r == ScreenResult::OpenSettings) {
            settingsScreen.onEnter();
            gState = GameState::Settings;
        } else if (r == ScreenResult::OpenMap) {
            openMap(from);
        } else if (r == ScreenResult::OpenJournal) {
            journalScreen.open(&player.journal);
            journalScreen.onEnter();
            gState = GameState::Journal;
        } else if (r == ScreenResult::OpenCharacter) {
            characterScreen.begin(player.appearance);
            previewBody->resetAnimation();
            gState = GameState::Character;
        } else if (r == ScreenResult::ResumeGame) {
            gState = GameState::Playing;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            camera.firstMouse = true;
            gInput.resetMouseDelta(window);
        } else if (r == ScreenResult::SaveGame) {
            saveWorld();
            if (from == GameState::Inventory) inventoryScreen.notice("world saved");
            else pauseMenu.notice("world saved");
        } else if (r == ScreenResult::OpenLan) {
            openLan();
        } else if (r == ScreenResult::CloseLan) {
            const std::string world = lan.world(); const bool dev = lan.isDev();
            leaveWorld(true);
            backAlone(world, dev, "LAN closed: playing alone again");
        } else if (r == ScreenResult::SaveAndQuit || r == ScreenResult::QuitNoSave) {
            loadScreen(r == ScreenResult::SaveAndQuit ? "Saving" : "Leaving", "", -1.0f);
            leaveWorld(r == ScreenResult::SaveAndQuit);
            gState = GameState::MainMenu;
            title.want = true;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            glfwSetWindowTitle(window, "VoxelRPG");
            mainMenu.onEnter();
        } else {
            menuReturn = GameState::Paused;
            return false;
        }
        if (gState != GameState::Controls && gState != GameState::Settings &&
            gState != GameState::Character && gState != GameState::DevMenu && gState != GameState::Journal && gState != GameState::Map) menuReturn = GameState::Paused;
        return true;
    };

    GameState navState = gState;          // the screen PadNav last saw
    auto menuBack = [&]() { return gInput.isPressed(InputAction::Pause) || gNav.back(); };   // Esc, or the pad's B
    std::cout << "Entering main loop\n";
    std::cout.flush();

    // ══════════════════════════════════════════════════════
    // MAIN LOOP
    // ══════════════════════════════════════════════════════
    // Run one console line (the console; a test script: VOXELRPG_SCRIPT)
    auto runCommand = [&](const std::string& line) {
        if (remote) {
            // on a server only what's yours to change runs here
            std::string w = line.substr(0, line.find(' '));
            if (w == "ping") { char b[64]; std::snprintf(b, sizeof(b), "ping %.0f ms", remote->pingMs()); say(b); return; }
            if (line == "portal home") {               // (ours: back through to our own world, as the server gate's Home)
                if (serverHome.empty()) say("you didn't come here through a gate"); else goHomeFromServer();
                return;
            }
            if (line.rfind("portal home ", 0) == 0) {  // portal home <n>: the gate here opens onto our home world n (seamless); list: them
                const auto hw = homeWorlds();
                const std::string arg = line.substr(12);
                if (arg == "list" || arg.empty()) { for (size_t i = 0; i < hw.size(); i++) say(std::to_string(i + 1) + ": " + hw[i].second); if (hw.empty()) say("no home worlds with a gate"); }
                else if (const int n = std::atoi(arg.c_str()); n >= 1 && n <= (int)hw.size()) startHomeWalk(hw[(size_t)n - 1].first);
                else say("portal home 1 to " + std::to_string(hw.size()));
                return;
            }
            if (w != "debug" && w != "where" && w != "outline" && w != "particle" && w != "rumble") {   // the rest: the server's (an admin's: ServerHost::command)
                remote->command(line);
                return;
            }
        }
        CommandContext ctx {
            player, dev, hands.target, here->structs.get(),
            [&](GameMode m) { changeMode(m); },
            [&]() { saveWorld(); },
            say, &here->sim.npcs(), &here->sim, &here->chests };
        ctx.gen = here->gen.get();
        ctx.info = here->world ? &here->info : nullptr;
        ctx.plans = remote ? nullptr : here->plans.get();
        ctx.farms = remote ? nullptr : here->farms.get();
        ctx.economy = remote ? nullptr : &here->economy;
        ctx.portalGun = [&](const std::vector<std::string>& a) {
            if (remote || !here->world) { say("needs your own world"); return; }
            if (!a.empty() && a[0] == "clear") { portalGun.clear(here->portals); say("portal gone"); return; }
            if (!a.empty() && (a[0] == "oneway" || a[0] == "twoway")) portalGun.setTwoWay(a[0] == "twoway", here->portals);
            say(std::string("portal gun: blue ") + (portalGun.have[0] ? "up" : "not placed") + ", orange " +
                (portalGun.have[1] ? "up" : "not placed") + ", " + (portalGun.twoWay ? "two way" : "one way (only blue opens)") +
                "; " + std::to_string(here->portals.links.size()) + " portal(s) in this world");
        };
        // character [<name> | world | list]: who plays this world (dev; Eddie: "The other worlds should use
        // the world specific character unless we use a dev tool to select a different character"). The world is
        // saved and opened again with them, at that character's place in it (new: its spawn)
        ctx.character = [&](const std::vector<std::string>& a) {
            if (remote) { say("not on a server (go through a gate as a character instead)"); return; }
            if (a.empty()) { say("playing as " + (playingAs.empty() ? std::string("this world's own player") : playingAs) + " (character <name> | world | list)"); return; }
            if (a[0] == "list") {
                std::string s;
                for (const std::string& n : characters::list()) s += (s.empty() ? "" : ", ") + n;
                say(s.empty() ? "no characters yet (Choose Character, New Character)" : "characters: " + s);
                return;
            }
            std::string to;
            if (a[0] != "world") { for (const std::string& w : a) to += (to.empty() ? "" : " ") + w; to = characters::clean(to); }
            if (!to.empty() && !characters::exists(to)) { say("no character " + to + " (character list)"); return; }
            if (to == playingAs) { say("already playing as " + (to.empty() ? std::string("this world's own player") : to)); return; }
            if (!here->world || !portals.realm.loaded()) { say("no world open"); return; }
            const std::string world = portals.realm.main; const bool dev = portals.realm.dev;
            leaveWorld(true);                          // (this world and whoever played it saved)
            playingAs = to;
            enterWorld(false, world, 0, GameMode::Survival, WorldType::Classic, 0, -1, TerrainStyle::GuidedRivers, WorldGenParams(), FlatOptions(), dev);
            say("world saved; now playing as " + (to.empty() ? std::string("this world's own player") : to));
        };
        ctx.portal = [&](const std::vector<std::string>& a) {
            if (remote && !a.empty() && a[0] == "home") {   // back from a server we came to through our own gate
                if (serverHome.empty()) say("you didn't come here through a gate"); else goHomeFromServer();
                return;
            }
            if (remote) { say("on a server its console runs the portals (portal open crypt …); at a gate, {interact}"); return; }
            if (!portals.realm.loaded()) { say("no world open"); return; }
            auto& R = portals.realm;
            if (a.empty()) {
                std::string s = std::string("in ") + (R.here.empty() ? "the main world" : R.here) + "; gate " +
                                (R.hasGate ? std::to_string(R.gate.x) + " " + std::to_string(R.gate.y) + " " + std::to_string(R.gate.z) : std::string("not placed")) + "; ";
                if (R.instances.empty()) s += "no instances open";
                if (!R.mainLink.empty()) s += "gate onto " + R.mainLink + "; ";
                for (auto& i : R.instances) s += i.id + " " + R.leftText(i) + (i.link.empty() ? "" : " onto " + (i.link == realm::Realm::MAIN ? std::string("home") : i.link)) + (i.cleared ? " cleared" : "") + (i.closing ? " closing" : "") + "  ";
                say(s);
            } else if (a[0] == "corrupt") {
                // portal corrupt: touch the golden pole here (world/Corruption.h); corrupt tp: stand by it first;
                // corrupt state: where it's at; corrupt door / far / end: in the fountain's pocket, to its door, the far
                // island, the course's end; corrupt rooms / room n / won: the sky rooms' door, into one, the one fought won;
                // corrupt duel [in] / won duel: the third door's duel, the same; corrupt open [rooms|duel]: a door opened or shut. A 2 at the end: the second pole (Slice 2's rare landmark), 1 the big lake's, 3 the fountain (landmark 3), 4 (tp only) the Mushroom King's clearing;
                // without one, tp and an unbuilt pole mean the first, touching the nearest that stands
                glm::ivec3 pole(0); bool found = false;
                const int which = a.size() > 1 && (a.back() == "1" || a.back() == "2" || a.back() == "3" || a.back() == "4") ? a.back()[0] - '0' : 0;
                const bool tp = a.size() > 1 && a[1] == "tp";
                float nearest = 1e9f;
                here->structs->forEachInstance([&](const StructureInstance& si) {
                    const StructureType* t = gStructures.get(si.type);
                    if (!t || t->station != "pole") return;
                    const int num = t->pocket.empty() ? 1 : t->pocket == "fountain_pocket" ? 3 : 2;
                    if (which ? num != which : (tp && num != 1)) return;
                    const float d = glm::length(glm::vec3(si.origin) - player.position);
                    if (d < nearest) { nearest = d; pole = si.origin; found = true; }
                });
                const corruption::State& c = here->corruption;
                if (a.size() > 1 && a[1] == "state") {
                    static const char* P[] = { "none", "spreading", "open", "done" };
                    say(std::string(c.pocket ? "a pocket world from " + c.world : "corruption ") + P[(int)c.phase] + " at " +
                        std::to_string((int)c.centre.x) + " " + std::to_string((int)c.centre.z) + ", t " + std::to_string(c.t) +
                        (c.pocket ? std::string(", boss ") + (c.bossSpawned ? "up" : "not yet") : std::string()) +
                        (found ? "; the pole at " + std::to_string(pole.x) + " " + std::to_string(pole.y) + " " + std::to_string(pole.z) : "; no pole here"));
                    return;
                }
                if (a.size() > 1 && a[1] == "lake") {                     // (testing: the big lake turned to light now, from its pole; again: back to water)
                    corruption::State& w = here->corruption;
                    if (w.glows()) { w.glowLake.clear(); w.glowAge = -1.0f; say("the lake's water again"); }
                    else { w.turnLake("big", "corrupted_pocket", found ? glm::vec3(pole) : player.position); say("the big lake turns"); }
                    w.save(here->info.getWorldPath());
                    return;
                }
                if (a.size() > 1 && a[1] == "win") {                      // (testing: the pocket's boss falls)
                    if (!c.pocket) { say("not in a pocket world"); return; }
                    if (c.boss.empty()) {                                // (the fountain's: won, so it's spent)
                        here->corruption.phase = corruption::Phase::Done;
                        here->corruption.save(here->info.getWorldPath());
                        here->finishInstance(realm::gDungeonKinds.pocket(c.kind).sayEnd);
                        return;
                    }
                    int n = 0;
                    for (auto& m : here->sim.npcs().all()) if (m->typeId == c.boss && !m->dead()) { m->health = 0.0f; n++; }
                    say(n ? "the " + c.boss + " falls" : "no " + c.boss + " standing here");
                    return;
                }
                if (a.size() > 1 && a[1] == "open") {                     // (the fountain's pocket: its door opened or shut, from anywhere)
                    const pocket::Course* k = here->course();
                    if (!k) { say("no door here (the fountain's pocket has one)"); return; }
                    const bool second = a.size() > 2 && a[2] == "rooms", third = a.size() > 2 && a[2] == "duel";   // (`open rooms` / `open duel`: those doors)
                    if (second && !k->arena.on) { say("no sky rooms here"); return; }
                    if (third && !k->duel.on) { say("no duel here"); return; }
                    const glm::vec3 want(second ? k->arena.door : third ? k->duel.door : k->door);
                    uint32_t id = 0;
                    float best = 1e9f;
                    here->structs->forEachInstance([&](const StructureInstance& si) {
                        const StructureType* t = gStructures.get(si.type);
                        const float l = glm::length(glm::vec3(si.origin) - want);
                        if (t && t->name == "dark_framed_door" && l < best) { best = l; id = si.id; } });
                    StructureInstance* d = here->structs->get(id);
                    const std::string why = d ? here->structs->toggleDoor(*d, EditSource::Command, nullptr) : "its door isn't there yet";
                    say(why.empty() ? (d->state ? "the door opens" : "the door shuts") : why);
                    return;
                }
                if (a.size() > 1 && (a[1] == "rooms" || a[1] == "room" || a[1] == "won" || a[1] == "duel")) {   // the sky rooms / the duel: to the door, into a room, the one fought won
                    const pocket::Course* k = here->course();
                    const bool isDuel = a[1] == "duel" || (a.size() > 2 && a[2] == "duel");
                    if (!k || !(isDuel ? k->duel.on : k->arena.on)) { say(isDuel ? "no duel here (the fountain's pocket has one)" : "no sky rooms here (the fountain's pocket has them)"); return; }
                    const pocket::Arena& ar = isDuel ? k->duel : k->arena;
                    int& won = isDuel ? here->corruption.duel : here->corruption.arena;
                    auto& runs = isDuel ? here->duelRuns : here->arenaRuns;
                    const glm::vec3 f((float)ar.dir.x, 0.0f, (float)ar.dir.y);
                    if (a[1] == "won") {
                        won = std::min(ar.rooms, won + 1);
                        here->sim.npcs().removeIf([&](const Npc& n) { return ar.roomAt(n.position) >= 0; });
                        if (won - 1 < (int)runs.size()) runs[(size_t)won - 1] = GameSession::ArenaRun();
                        here->corruption.save(here->info.getWorldPath());
                        say((isDuel ? "the duel: " : "sky room ") + std::to_string(won) + " of " + std::to_string(ar.rooms) + " won");
                        return;
                    }
                    const int n = a[1] == "room" ? std::clamp(a.size() > 2 ? std::atoi(a[2].c_str()) - 1 : 0, 0, ar.rooms - 1)
                                : isDuel && a.size() > 2 && a[2] == "in" ? 0 : -1;
                    player.position = n < 0 ? glm::vec3(ar.door) - f * 14.0f + glm::vec3(0.5f, 1.0f, 0.5f)
                                            : glm::vec3(ar.entry(n)) + f * 4.0f + glm::vec3(0.5f, 1.0f, 0.5f);
                    player.velocity = glm::vec3(0.0f);
                    player.facing = f;
                    say((n < 0 ? std::string(isDuel ? "the duel's door" : "the sky rooms' door") : (isDuel ? "the duel's room" : "sky room " + std::to_string(n + 1))) + ": " +
                        std::to_string((int)player.position.x) + " " + std::to_string((int)player.position.y) + " " + std::to_string((int)player.position.z) + ", " +
                        std::to_string(won) + " of " + std::to_string(ar.rooms) + " won");
                    return;
                }
                if (a.size() > 1 && (a[1] == "door" || a[1] == "far" || a[1] == "end")) {
                    const pocket::Course* k = here->course();
                    if (!k) { say("no far island here (the fountain's pocket has one)"); return; }
                    const glm::vec3 f((float)k->dir.x, 0.0f, (float)k->dir.y);
                    player.position = a[1] == "door" ? glm::vec3(k->door) - f * 14.0f + glm::vec3(0.0f, 1.0f, 0.0f)
                                    : a[1] == "far" ? k->list[0].at + glm::vec3(0.0f, 1.0f, 0.0f) : k->list.back().at - f * 12.0f + glm::vec3(0.0f, 1.0f, 0.0f);
                    player.velocity = glm::vec3(0.0f);
                    player.facing = f;
                    say(a[1] + ": " + std::to_string((int)player.position.x) + " " + std::to_string((int)player.position.y) + " " + std::to_string((int)player.position.z) +
                        ", the way out " + std::to_string(k->dir.x) + " " + std::to_string(k->dir.y));
                    return;
                }
                if (!found)                                              // (not built yet, tp or not: to its site, where it rises as you come)
                    if (const auto* sg = dynamic_cast<const SliceGenerator*>(here->gen.get()))
                        for (const SliceGenerator::Site& st : sg->placeSites())
                            if (which == 4 && SliceGenerator::isKing(st)) {           // (the Mushroom King's clearing: to the way in, looking at him)
                                const glm::vec2 g = sg->kingGate(st), p = glm::vec2((float)st.at.x, (float)st.at.z) + g * (float)(st.r + 10);
                                player.position = glm::vec3(p.x, here->gen->getSurfaceY((int)p.x, (int)p.y) + 2.0f, p.y);
                                player.velocity = glm::vec3(0.0f);
                                player.facing = glm::vec3(-g.x, 0.0f, -g.y);
                                say("to the Mushroom King's clearing, " + std::to_string(st.at.x) + " " + std::to_string(st.at.y) + " " + std::to_string(st.at.z));
                                return;
                            } else if (which == 3 ? SliceGenerator::isFountain(st) : which == 2 ? SliceGenerator::isPole2(st) : SliceGenerator::isPole(st)) {
                                player.position = glm::vec3(st.at.x + 0.5f, here->gen->getSurfaceY(st.at.x, st.at.z - 20) + 2.0f, st.at.z - 19.5f);
                                player.velocity = glm::vec3(0.0f);
                                player.facing = glm::vec3(0.0f, 0.0f, 1.0f);
                                say(which == 3 ? "to the fountain's site (it rises as you come)" : a.size() > 1 && a[1] == "tp" ? "to the golden pole's site (it rises as you come)"
                                                                 : "to the golden pole's site (it rises as you come; portal corrupt again to touch it)");
                                return;
                            }
                if (!found) { say(which == 4 ? "no Mushroom King's clearing in this world (the Vertical Slices', on landmark 4)" : which == 3 ? "no fountain in this world (the Vertical Slices', on landmark 3)" : which == 2 ? "no second golden pole in this world (only on Slice 2 maps with the extra trail)" : "no golden pole in this world (the Vertical Slice's, by the big lake)"); return; }
                if (a.size() > 1 && a[1] == "tp") {
                    player.position = glm::vec3(pole) + glm::vec3(0.5f, 2.0f, which == 3 ? -20.0f : -14.0f);
                    player.velocity = glm::vec3(0.0f);
                    player.facing = glm::vec3(0.0f, 0.0f, 1.0f);
                    say(which == 3 ? "by the fountain" : "by the golden pole");
                    return;
                }
                touchPole(pole);
            } else if (a[0] == "open") {
                portals.options = { { "", "open:" + (a.size() > 1 ? a[1] : std::string("crypt")) } };   // (onto the gate of the world you're in)
                say(portals.choose(0));
            } else if (a[0] == "reset") {
                if (a.size() < 2) { say("portal reset <id>: a kept world (portals.toml persistent = true) wiped, grown again next trip"); return; }
                say(portals.resetKept(a[1]));
            } else if (a[0] == "close") {
                portals.options = { { "", "close" } };
                std::string r = portals.choose(0);
                say(r.empty() ? "nothing to close" : r);
            } else if (a[0] == "go") {
                const std::string to = R.linkOf(realm::Realm::keyOf(R.here));
                if (!to.empty()) portals.travelTo(to);
                else if (portals.inInstance()) portals.goHome("");
                else say("the gate is dark (portal open <id>, portal connect <id>)");
            } else if (a[0] == "server" && a.size() > 1) {
                // server <address>: its worlds asked for, listed on the gate's menu (as the menu's "Connect: a server")
                if (!realm::Realm::validAddress(a[1])) say("the gate can't open onto " + a[1]);
                else askServerWorlds(a[1]);
            } else if (a[0] == "walk") {
                // walk <n>: the gate opens onto the server's world n of the list (busiest first); walk close: shut again
                if (a.size() > 1 && a[1] == "close") { if (walk.watch) endWalk("The way to " + walk.label + " closes."); else say("no way is open"); }
                else {
                    const int n = a.size() > 1 ? std::atoi(a[1].c_str()) : 0;
                    if (n < 1 || n > (int)walk.listed.size()) say(walk.listed.empty() ? "no list yet: portal server <address>" : "walk 1 to " + std::to_string(walk.listed.size()));
                    else { portals.menuOpen = false; startWalk(walk.listed[(size_t)n - 1].first, walk.listed[(size_t)n - 1].second); }
                }
            } else if (a[0] == "connect" || a[0] == "disconnect") {
                // connect <instance id | home>: this world's gate paired with it; disconnect: dark
                portals.options = { { "", a[0] == "disconnect" ? std::string("disconnect")
                                         : "connect:" + (a.size() < 2 || a[1] == "home" ? std::string(realm::Realm::MAIN) : a[1]) } };
                const std::string r = portals.choose(0);
                say(r.empty() ? "nothing to do" : r);
            } else if (a[0] == "time" && a.size() > 1) {
                if (auto* i = portals.inInstance() ? R.current() : R.gateInstance()) {
                    i->left = std::max(1.0f, (float)std::atof(a[1].c_str()) * 60.0f);
                    i->warned10 = i->left <= 600.0f; i->warned1 = i->left <= 60.0f;
                    say(i->id + ": " + realm::Realm::clock(i->left) + " left");
                }
            } else if (a[0] == "tp") {
                // tp: in front of the gate here; tp in: into its veil (walking through, testing)
                // tp look: further out, turned to look at it
                const bool lookBack = a.size() > 1 && a[1] == "look";
                const float out = a.size() > 1 && a[1] == "in" ? 0.3f : lookBack ? 26.0f : 7.0f;
                Gate tg;
                if (portals.inInstance()) {
                    if (auto* r = here->dungeon(); r && r->hasEntryGate()) player.position = r->entryGate().arrival(out);
                    else if (portals.tripGate(*here, tg)) player.position = tg.arrival(out);
                }
                else if (R.hasGate) player.position = portals.mainGate().arrival(out);
                if (lookBack) {
                    Gate lg = portals.mainGate();
                    if (portals.inInstance()) portals.tripGate(*here, lg);
                    const glm::vec3 d = lg.centre() - player.position;
                    camera.setLook(glm::degrees(std::atan2(d.z, d.x)), -5.0f);
                }
                player.velocity = glm::vec3(0.0f);
            } else say("portal [open <dungeon>|close|go|time <minutes>|tp [in]]");
        };
        commands.run(line, ctx);
    };

    // ── A test script (VOXELRPG_SCRIPT=<file>): one line a frame ─
    //   world <name>        open a saved world, or make a flat one (Test Play)
    //   pos x y z           put the player (feet) there
    //   atportal dx dy dz   put the player relative to the foot of the first portal here
    //   join <address> <name>  join a server
    //   look <yaw> <pitch>  turn the camera
    //   third 0|1           third-person camera on or off
    //   newsky <name> <seed>  a new Mushroom Islands world
    //   wait <frames>
    //   walk <frames>       walk the way the camera looks
    //   float 0|1           hold jump (in deep water: afloat) until float 0
    //   lookat x y z        turn the camera to look at a point
    //   grapple <frames>    throw the grapple where the camera looks, held that long (0: a tap)
    //   hold <item>         that item in hand
    //   buildtool <tool>    the hammer's Build tab tool (foundation, room, wall, paint, height, remove)
    //   buildcam x z dist   the build camera on over x z
    //   gun 0|1             fire the portal gun's blue / orange end where the camera looks
    //   shot <file.ppm>     save the screen
    //   dbg                 print where the player is, which world, portal trips
    //   /<console line>     run a console command
    //   frames <label>      print the frame times since the last one
    //   quit
    // (for checking what's drawn without anyone at the keys: tools)
    std::vector<std::string> scriptLines;
    size_t scriptAt = 0;
    int scriptWait = 0;
    std::string pendingShot;
    std::string scriptWatch;                  // watch <npc type>|off: the camera kept on the nearest of those
    int scriptAttack = 0;                     // attack light|heavy: one press next frame (1 light, 2 heavy)
    int scriptDodge = 0;                  // dodge 1 forward, -1 back, 2 right, -2 left
    int scriptWalk = 0;                       // frames left walking (walk <frames>: the way the camera faces)
    uint16_t scriptBook = 0; int scriptBookHold = 0;   // usebook: a spellbook pressed, its button held
    bool scriptFloat = false;                 // float 1: jump held (swimming: afloat)
    bool scriptGrapple = false;               // grapple <frames>: throw it, held that many frames
    int scriptGrappleHold = 0;
    if (const char* sp = std::getenv("VOXELRPG_SCRIPT")) {
        std::ifstream sf(sp);
        for (std::string l; std::getline(sf, l);) if (!l.empty() && l[0] != '#') scriptLines.push_back(l);
        std::cout << "script: " << scriptLines.size() << " lines from " << sp << "\n";
    }
    auto runScript = [&]() {
        if (scriptAt >= scriptLines.size()) return;
        if (scriptWait > 0) { scriptWait--; return; }
        const std::string line = scriptLines[scriptAt++];
        std::istringstream ls(line);
        std::string w; ls >> w;
        std::cout << "script> " << line << "\n";
        if (w == "world") {
            std::string name; ls >> name;
            if (std::filesystem::exists(std::string("saves/") + name + "/world.vxrp")) enterWorld(false, name, 0, GameMode::Dev, WorldType::Classic, 0);
            else {
                FlatOptions fo; fo.plants = false;
                enterWorld(true, name, 1, GameMode::Dev, WorldType::Flat, 32, -1, TerrainStyle::NoErosion, WorldGenParams(), fo, false);
            }
            changeMode(GameMode::Dev);
        } else if (w == "newworld") {              // newworld <name> <seed> [island|starter|valley|slice|slice2|slice2glimmer|slice3 [size] [trails]] [bare]: a new world (survival): classic, an island, the starter island, a valley, the vertical slice, slice 2 (at its beach, or by its Glimmer portal)
            std::string name, kind, bare; uint64_t seed = 1; ls >> name >> seed >> kind >> bare;
            playingAs.clear();                     // (as World Generator: the world type's default character)
            newLandPlants = bare != "bare";        // (... bare: no plants on dry land)
            if (kind == "island") enterWorld(true, name, seed, GameMode::Survival, WorldType::Island, worldSizeFor(WorldType::Island, 0));
            else if (kind == "starter") enterWorld(true, name, seed, GameMode::Survival, WorldType::Starter, worldSizeFor(WorldType::Starter, 0));
            else if (kind == "valley") enterWorld(true, name, seed, GameMode::Survival, WorldType::Valley, worldSizeFor(WorldType::Valley, 0));
            else if (kind == "caribbean") enterWorld(true, name, seed, GameMode::Survival, WorldType::Caribbean, worldSizeFor(WorldType::Caribbean, 0));
            else if (kind == "slice") enterWorld(true, name, seed, GameMode::Survival, WorldType::Slice, worldSizeFor(WorldType::Slice, 0));
            else if (kind == "slice2") enterWorld(true, name, seed, GameMode::Survival, WorldType::Slice2, worldSizeFor(WorldType::Slice2, 0));
            else if (kind == "slice3") {           // slice3 [small|medium|large] [straight|gentle|winding|twisty]
                std::string wind; ls >> wind;
                WorldGenParams gp; gp.sliceSize = slice2::sizeFromKey3(bare); gp.sliceTrails = slice2::windFromKey3(wind);
                enterWorld(true, name, seed, GameMode::Survival, WorldType::Slice3, worldSizeFor(WorldType::Slice3, 0), -1, TerrainStyle::NoErosion, gp);
            }
            else if (kind == "slice2glimmer") enterWorld(true, name, seed, GameMode::Survival, WorldType::Slice2Glimmer, worldSizeFor(WorldType::Slice2Glimmer, 0));
            else enterWorld(true, name, seed, GameMode::Survival, WorldType::Classic, 32);
        } else if (w == "play") {                  // play <character> [new]: Choose Character's Play (made first with "new")
            std::string name, made; ls >> name >> made;
            playCharacter(name, made == "new");
        } else if (w == "lan") {                   // lan open | close: the pause menu's buttons (testing)
            std::string what; ls >> what;
            pauseButton(what == "close" ? ScreenResult::CloseLan : ScreenResult::OpenLan, GameState::Paused);
        } else if (w == "pause") {                 // pause: the pause menu open (testing)
            pauseMenu.onEnter(); gState = GameState::Paused;
        } else if (w == "tomenu") {                // tomenu: Save and Quit to the main menu (testing)
            leaveWorld(true);
            gState = GameState::MainMenu;
            title.want = true;
            mainMenu.onEnter();
        } else if (w == "charjoin") {              // charjoin <character> [address]: the character's Join page, a server's worlds asked for (testing)
            std::string n, a; ls >> n >> a;
            mainMenu.openCharJoin(n);
            if (!a.empty()) mainMenu.askWorldsOf(a);
        } else if (w == "charjoinpick") {          // charjoinpick world|home <n>: that row, as a click (testing)
            std::string k; int n = 0; ls >> k >> n;
            if (!mainMenu.scriptPick(k, n)) say("no row " + std::to_string(n));
        } else if (w == "menutab") {               // menutab 0..4: the start menu's page: Choose Character, World Generator, the start, Load World, Join Server (testing)
            int t = 0; ls >> t;
            mainMenu.setTab(t);
        } else if (w == "newpage") {               // newpage <type> [size] [trails]: the New World page on that type (testing)
            std::string t, a, b; ls >> t >> a >> b;
            mainMenu.showNew(worldTypeFromKey(t), slice2::sizeFromKey3(a), slice2::windFromKey3(b));
        } else if (w == "newchar") {               // newchar: Choose Character's New Character, as a click (testing)
            openCreator();
        } else if (w == "scene") {                 // scene: the start menu's scene, waited for (its state printed); scene play: Choose Character on the one in it; scene over <name>: the cursor on that one (testing)
            std::string what; ls >> what;
            if (what == "play") { if (title.on) titlePlay(); }
            else if (what == "pick") { std::getline(ls >> std::ws, what); playAsIs(what); }
            else if (what == "over") { scriptOver.clear(); std::getline(ls >> std::ws, scriptOver); }
            else if (title.want || (title.on && (!title.ready || title.shade > 0.01f))) { scriptAt--; scriptWait = 1; }
            else std::cout << "scene: " << (title.on ? (title.fresh ? std::string("nobody yet") : title.who) + " in " + here->name() : std::string("none")) << (title.edit ? " (creator)" : "") << "\n";
        } else if (w == "newcharname") {           // newcharname <name>: typed into its Name tab; newcharmake: Create pressed (testing)
            std::string n; std::getline(ls >> std::ws, n); characterScreen.setName(n);
        } else if (w == "newcharmake") {
            characterScreen.pressCreate();
        } else if (w == "playas") {                // playas [character]: World Generator's "Play as" (none: the world's own) (testing)
            std::string n; std::getline(ls >> std::ws, n); mainMenu.setPlayAs(n);
        } else if (w == "charclose") {             // charclose: the creator closed as it is (testing)
            if (gState == GameState::Character) gState = GameState::Playing;
        } else if (w == "newvalley") {             // newvalley <name> <seed>: a new Headwater Valley world (survival)
            std::string name; uint64_t seed = 1; ls >> name >> seed;
            enterWorld(true, name, seed, GameMode::Survival, WorldType::Valley, worldSizeFor(WorldType::Valley, 0));
        } else if (w == "newsky") {                // newsky <name> <seed>: a new Mushroom Islands world (survival)
            std::string name; uint64_t seed = 1; ls >> name >> seed;
            enterWorld(true, name, seed, GameMode::Survival, WorldType::Sky, worldSizeFor(WorldType::Sky, 0));
        } else if (w == "join") {                  // join <address> <name>: a server
            std::string a, n; ls >> a >> n;
            std::string why = joinServer(a, n);
            std::cout << "script: join " << (why.empty() ? std::string("ok") : why) << "\n";
        } else if (w == "pos" || w == "atportal") {
            glm::vec3 p; ls >> p.x >> p.y >> p.z;
            if (w == "atportal") {                 // relative to the first portal here: its foot, in world axes
                if (here->portals.empty()) return;
                const PortalEnd& E = here->portals.links[0].a;
                p += E.centre - E.up * E.half.y;
            }
            player.position = p; player.velocity = glm::vec3(0.0f);
            controller.reset(player);
            camera.position = p + glm::vec3(0.0f, player.eyeHeight, 0.0f);
        } else if (w == "wound") {                 // wound <npc type> <0..1> [me]: every one of those at that share of its health (testing); me: by you
            std::string k, by; float f = 0.4f; ls >> k >> f >> by;
            for (auto& n : here->sim.npcs().all()) if (n->typeId == k) { n->health = n->maxHealth * f; if (by == "me") { n->lastHitBy = player.uuid; n->sinceHurt = 0.0f; } }
        } else if (w == "lake") {                  // lake <key> [voxels off its edge] [degrees]: to a slice's lake (starter, big, mystery, lake1 ..)
            std::string k = "mystery"; float off = 8.0f, a = 0.0f; ls >> k >> off >> a; glm::vec4 c;
            if (const auto* sg = dynamic_cast<const SliceGenerator*>(here->gen.get()); sg && sg->lakeCircle(k, c)) {
                const float t = glm::radians(a); glm::vec2 q(c.x, c.y);
                for (float r = 0; r < 900.0f && sg->lakeWaterAt(k, c.x + std::cos(t) * r, c.y + std::sin(t) * r); r += 1.0f) q = { c.x + std::cos(t) * r, c.y + std::sin(t) * r };
                q += glm::vec2(std::cos(t), std::sin(t)) * off;
                player.position = glm::vec3(q.x, (float)std::max(sg->getSurfaceY((int)q.x, (int)q.y), (int)c.w) + 2.0f, q.y); player.velocity = glm::vec3(0.0f); controller.reset(player);
                std::cout << "script: the " << k << " lake, middle " << c.x << " " << c.y << ", " << c.z << " across from it; you at " << q.x << " " << q.y << "\n";
            }
        } else if (w == "watch") {                 // watch <npc type>|off: the camera kept on it (testing)
            ls >> scriptWatch; if (scriptWatch == "off") scriptWatch.clear();
        } else if (w == "look") {
            float y = 0, pt = 0; ls >> y >> pt;
            camera.setLook(y, pt);
        } else if (w == "detailblocks") {          // detailblocks 0|1: Settings > Building textures (plain tiles, detailed pictures)
            int t = 1; ls >> t; gSettings.detailBlocks = std::clamp(t, 0, 1);
        } else if (w == "relief") {                // relief 0|1|2: Settings > Surface depth (flat, on, high), for comparing shots
            int t = 1; ls >> t; gSettings.relief = std::clamp(t, 0, 2);
        } else if (w == "blocktint") {             // blocktint 0|1: Settings > Block colours (the tiles', the shaders'), for comparing shots
            int t = 1; ls >> t; gSettings.blockTint = std::clamp(t, 0, 1);
        } else if (w == "ground") {                // ground 0|1: Settings > Ground (blocky / smooth), for comparing shots
            int g = 1; ls >> g; gSettings.groundStyle = std::clamp(g, 0, 1);
        } else if (w == "shadows") {               // shadows 0|1|2: Settings > Shadows, for comparing shots
            int g = 2; ls >> g; gSettings.shadowStyle = std::clamp(g, 0, 2);
        } else if (w == "speed") {                 // speed 0|1: the speed settings all old (0) or all new (1: the defaults), for comparing (F3 / dbg)
            int g = 1; ls >> g; g = std::clamp(g, 0, 1);
            gSettings.shadowFar = g; gSettings.shadowTrees = g; gSettings.nearLeafCubes = g; gSettings.cardDensity = g;
            gSettings.cardReach = 3; gSettings.farTrees = 1; gSettings.crownDetail = g; gSettings.drawOrder = g;
        } else if (w == "vegshader") {          // 0 Classic, 1 Anime (trees and grass)
            int g = 0; ls >> g; gSettings.vegetationShader = std::clamp(g, 0, 1);
        } else if (w == "waterlook") {             // waterlook 0|1|2: Settings > Water look (plain, toon, toon with the older blots)
            int g = 1; ls >> g; gSettings.waterLook = std::clamp(g, 0, 2);
        } else if (w == "inventory") {             // inventory: open it; inventory pin|drop|eat <slot> [n]: as a click on its card's buttons
            std::string what; int s = -1, n = 1; ls >> what >> s >> n;
            if (what.empty()) {
                inventoryScreen.setContext(&player); inventoryScreen.onEnter();
                inventoryOpenedFrame = true; gState = GameState::Inventory;
            } else if (what == "close") gState = GameState::Playing;
            else if (Inventory::valid(s) && !player.activeInventory().slots[s].empty()) {
                const uint16_t it = player.activeInventory().slots[s].itemID;
                std::cout << "script: inventory " << what << " slot " << s << ": " << gItems.get(it).name << " x" << player.activeInventory().slots[s].count << "\n";
                if (what == "pin") inventoryScreen.pin(s);
                else if (what == "drop" && inventoryScreen.onDrop) inventoryScreen.onDrop(it, n, s);
                else if (what == "eat" && inventoryScreen.onEat) inventoryScreen.onEat(it);
            }
        } else if (w == "mouse") {                 // mouse <x> <y>: the pointer there (a menu's hover: the item card, ui/ItemCard.h)
            double x = 0, y = 0; ls >> x >> y;
            glfwSetCursorPos(window, x, y);
        } else if (w == "soundlog") {              // soundlog 0|1: print each sound effect as it's played
            int g = 1; ls >> g; sound::gSfx.log = g != 0;
        } else if (w == "waterplants") {           // waterplants 0|1: Settings > Water plants (still, floating)
            int g = 1; ls >> g; gSettings.waterPlants = std::clamp(g, 0, 1);
        } else if (w == "waterfalls") {            // waterfalls 0|1: Settings > Waterfalls (plain, falling)
            int g = 1; ls >> g; gSettings.waterFalls = std::clamp(g, 0, 1);
        } else if (w == "draworder") {             // draworder 0|1: Settings > Speed > Draw order (section by section, or by kind)
            int g = 1; ls >> g; gSettings.drawOrder = std::clamp(g, 0, 1);
        } else if (w == "fartrees") {              // fartrees 0|1: Settings > Far trees
            int g = 0; ls >> g; gSettings.farTrees = std::clamp(g, 0, 1);
        } else if (w == "cardreach") {             // cardreach 0|1|2: Settings > Card reach
            int g = 3; ls >> g; gSettings.cardReach = std::clamp(g, 0, 3);
        } else if (w == "plantfacing") {          // plantfacing 0|1: Settings > Plant pictures (crossed, facing), for comparing shots
            int g = 1; ls >> g; gSettings.plantFacing = std::clamp(g, 0, 1);
        } else if (w == "plantpaint") {           // plantpaint 0|1: Settings > Plants up close (sprites, painted)
            int g = 1; ls >> g; gSettings.plantPaint = std::clamp(g, 0, 1);
        } else if (w == "grassdistant") {         // grassdistant 0|1: Settings > Grass distant, for comparing shots
            int g = 1; ls >> g; gSettings.grassDistant = std::clamp(g, 0, 1);
        } else if (w == "grasscards") {           // grasscards 0|1: Settings > Grass far (off, cards), for comparing shots
            int g = 1; ls >> g; gSettings.grassCards = std::clamp(g, 0, 1);
        } else if (w == "grounddetail") {         // grounddetail 0|1: Settings > Ground detail (plain, patterns), for comparing shots
            int g = 1; ls >> g; gSettings.groundDetail = std::clamp(g, 0, 1);
        } else if (w == "grassbiomes") {          // grassbiomes 0|1: Settings > Grass colours (one palette, biomes), for comparing shots
            int g = 1; ls >> g; gSettings.grassBiomes = std::clamp(g, 0, 1);
        } else if (w == "plants") {                // plants 0|1: Settings > Plants up close (sprites, painted), for comparing shots
            int g = 1; ls >> g; gSettings.plantPaint = std::clamp(g, 0, 1);
        } else if (w == "groundlook") {            // groundlook 0|1: Settings > Ground look (textured, painted), for comparing shots
            int g = 1; ls >> g; gSettings.groundPaint = std::clamp(g, 0, 1);
        } else if (w == "grass") {                 // grass 0|1|2: Settings > Grass (off, short, full), for comparing shots
            int g = 1; ls >> g; gSettings.grassStyle = std::clamp(g, 0, 2);
        } else if (w == "graphics") {              // graphics 0|1|2: the preset (CPU (low), Recommended, Real-time light)
            int g = 1; ls >> g; gSettings.applyGraphics(std::clamp(g, 0, 2));
        } else if (w == "water") {                 // water 0|1|2: Settings > Water (plain, moving, waves), for comparing shots
            int g = 2; ls >> g; gSettings.waterStyle = std::clamp(g, 0, 2);
        } else if (w == "plantslope") {            // plantslope 0|1: Settings > Plants on slopes, for comparing shots
            int g = 1; ls >> g; gSettings.plantSlope = std::clamp(g, 0, 1);
        } else if (w == "third") {                 // third 0|1: the camera behind the body, or first person
            int on = 1; ls >> on;
            controller.thirdPersonWanted = on != 0;
        } else if (w == "wait") {
            ls >> scriptWait;
        } else if (w == "gun") {
            int which = 0; ls >> which;
            PortalEnd e; std::string why;
            if (here->world && PortalGun::aim(*here->world, camera.position, camera.front, e, why)) portalGun.place(which & 1, e, here->portals);
            else std::cout << "script: gun: " << why << "\n";
        } else if (w == "attack") {               // attack light|heavy: one attack press, as a click would
            std::string k; ls >> k;
            scriptAttack = k == "heavy" ? 2 : 1;
        } else if (w == "dodge") {
            ls >> scriptDodge;
        } else if (w == "float") {                 // float 0|1: jump held (in deep water: afloat), or let go
            int on = 0; ls >> on; scriptFloat = on != 0;
        } else if (w == "walk") {
            ls >> scriptWalk;
            scriptWait = scriptWalk;
        } else if (w == "facegate") {              // facegate: turn to the nearest gate (this world's, or a server's), to walk into it
            glm::vec3 at(0.0f); bool found = false;
            if (remote) for (const Gate& g : portals.remoteGates)
                if (!found || glm::length(g.centre() - player.position) < glm::length(at - player.position)) { at = g.centre(); found = true; }
            if (Gate g; !remote && gateOfHere(g)) { at = g.centre(); found = true; }
            if (found) { const glm::vec3 d = at - player.position; camera.setLook(glm::degrees(std::atan2(d.z, d.x)), 0.0f); }
        } else if (w == "gatemenu") {              // gatemenu: the menu of the gate you're by, as Interact opens it
            portals.interact(*here, player, camera.front);
        } else if (w == "lookat") {                // lookat x y z: turn the camera to look at a point
            glm::vec3 at; ls >> at.x >> at.y >> at.z;
            float raise = controller.usingThirdPerson(player.rules()) ? PlayerController::THIRD_PERSON_RAISE : 0.0f;
            glm::vec3 d = at - (player.position + glm::vec3(0.0f, player.eyeHeight + raise, 0.0f));   // (from the eyes: a camera behind turns round them)
            if (glm::length(d) > 1e-3f)
                camera.setLook(glm::degrees(std::atan2(d.z, d.x)), glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z)))));
        } else if (w == "fishreel") {              // fishreel <fish>|chest: that fish (or the first chest) on the line, the reel window open (testing the window)
            std::string name; ls >> name;
            const fishing::Catch* c = nullptr;
            for (const auto& f : fishing::gFish.all) if (!c && (f.item == name || (!f.npc.empty() && f.npc == name) || (name == "chest" && f.chest))) c = &f;
            if (c) {
                rod.cancel();
                rod.phase = fishing::Rod::Phase::Waiting; rod.t = 0.0f;
                rod.bobber = player.position + glm::vec3(camera.front.x, 0.0f, camera.front.z) * (c->monster() ? 60.0f : 12.0f);
                rod.surface = rod.bobber.y; rod.kind = "lake";
                rod.hooked = c; rod.phase = fishing::Rod::Phase::Bite;
                rod.biteAt = 0.0f;
            }
            std::printf("script: fishreel %s %s\n", name.c_str(), c ? "on" : "(no such fish)");
        } else if (w == "atv") {                   // atv summon | mount | off | drive <frames> <gas 0|1> <steer> <lean> <hop 0|1> | stat (testing the ATV)
            std::string a; ls >> a;
            if (a == "summon") here->sim.summonAtv(player.uuid, player.position, player.facing);
            else if (a == "mount") { for (const auto& v : here->sim.atvs()) if (v->owner == player.uuid) { player.position = v->seat() - glm::vec3(0, 7, 0); if (here->sim.mountAtv(player, v->id)) { rideWasThird = controller.thirdPersonWanted; controller.thirdPersonWanted = true; camera.setLook(glm::degrees(v->heading), -14.0f); } } }
            else if (a == "off") { here->sim.dismountAtv(player); controller.thirdPersonWanted = rideWasThird; }
            else if (a == "drive") { int g = 0, hp = 0; ls >> scriptRideFrames >> g >> scriptRide.rideSteer >> scriptRide.rideLean >> hp; scriptRide.rideGas = g != 0; scriptRide.rideHop = hp != 0; }
            else if (a == "stat") {
                for (const auto& v : here->sim.atvs())
                    std::printf("script: atv %u owner %s rider %s at %.1f %.1f %.1f speed %.1f heading %.2f pitch %.2f roll %.2f health %.0f %s\n", v->id, v->owner == player.uuid ? "me" : "other",
                                v->rider == player.uuid ? "me" : v->rider ? "other" : "none", v->pos.x, v->pos.y, v->pos.z, v->speed(), v->heading, v->pitch, v->roll, v->health, v->grounded ? "grounded" : "airborne");
                std::printf("script: atv riding %u, player at %.1f %.1f %.1f\n", player.riding, player.position.x, player.position.y, player.position.z);
            }
        } else if (w == "die") {                   // die: drop dead where you stand (testing respawns)
            player.health = 0.0f; player.sinceHurt = 0.0f;
        } else if (w == "respawn") {               // respawn [portal|bonfire|bed]: the death menu's choices (printed), or one picked (testing)
            std::string k; ls >> k;
            if (k.empty()) {
                for (const respawn::Option& o : deathOptions())
                    std::printf("script: respawn %s: %s at %.1f %.1f %.1f in %s\n", respawn::key(o.where), o.label.c_str(), o.spot.pos.x, o.spot.pos.y, o.spot.pos.z, o.spot.world.c_str());
                std::printf("script: dead %d, down %.1f s\n", player.dead() ? 1 : 0, player.deadFor);
            } else if (remote) remote->respawn(k == "bonfire" ? respawn::Where::Bonfire : k == "bed" ? respawn::Where::Bed : respawn::Where::Portal);
            else for (const respawn::Option& o : deathOptions()) if (k == respawn::key(o.where) && player.dead()) { respawnPick(o); break; }
        } else if (w == "restpick") {              // restpick roast|craft|getup: a row of the Rest menu, as a click would
            std::string k; ls >> k;
            restScreen.choose(k == "roast" ? RestScreen::Choice::Roast : k == "craft" ? RestScreen::Choice::Craft : RestScreen::Choice::GetUp);
        } else if (w == "rest") {                  // rest: E on the nearest bonfire or bed within 16 voxels (testing: as if aimed at)
            uint32_t best = 0; float bd = 16.0f;
            here->structs->forEachInstance([&](const StructureInstance& si) {
                const StructureType* t = gStructures.get(si.type);
                const float d = glm::length(glm::vec3(si.origin) - player.position);
                if (t && (t->hasTag("rest") || t->hasTag("bed")) && d < bd) { bd = d; best = si.id; }
            });
            hands.restAt = best;
            std::printf("script: rest %s\n", best ? "at a fire" : "(nothing near)");
        } else if (w == "map") {                   // map [0|1] [layer]: open the map on a tab (0 map, 1 fish) and layer (0 places, 1 altitude, 2 biomes, 3 forest, 4 water; testing)
            int tab = 0, layer = 0; ls >> tab >> layer;
            openMap(GameState::Playing);
            mapScreen.setTab(tab);
            mapScreen.setLayer(layer);
        } else if (w == "journal") {               // journal [0|1]: open the fish journal on a tab (testing)
            int tab = 0; ls >> tab;
            journalScreen.open(&player.journal);
            journalScreen.setTab(tab);
            journalScreen.onEnter();
            menuReturn = GameState::Playing;
            gState = GameState::Journal;
        } else if (w == "journallog") {            // journallog <item> <inches> <water>: log a catch as if landed (testing)
            std::string item, water = "lake"; float in = 0.0f; ls >> item >> in >> water;
            for (const fishing::Catch& c : fishing::gFish.all) if (c.item == item) { player.journal.log(c, in, water); break; }
        } else if (w == "set") {                  // set <far_forest|grass_far_look|trunks|leaves|grass_cards|grass_distant|plant_paint> <n>: a look setting (before / after shots)
            std::string k; int v = 0; ls >> k >> v;
            if (k == "far_forest") gSettings.farForest = v;
            else if (k == "grass_far_look") gSettings.grassFarLook = v;
            else if (k == "trunks") gSettings.trunkStyle = v;
            else if (k == "monstermotion") gSettings.monsterMotion = v;
            else if (k == "leaves") gSettings.leafStyle = v;
            else if (k == "grass_cards") gSettings.grassCards = v;
            else if (k == "grass_distant") gSettings.grassDistant = v;
            else if (k == "plant_paint") gSettings.plantPaint = v;
            else std::cout << "script: set what? " << k << "\n";
            gSettings.clamp();
        } else if (w == "settings") {             // settings <page> [scroll]: the Settings screen open on a tab (looking at it)
            int pg = 0; float sc = 0.0f; ls >> pg >> sc;
            settingsScreen.onEnter();
            settingsScreen.showPage(pg, sc);
            gState = GameState::Settings;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        } else if (w == "controls") {             // controls <0 keys | 1 controller> [scroll]: the Controls screen open on a tab (looking at it)
            int pg = 0; float sc = 0.0f; ls >> pg >> sc;
            controlsScreen.onEnter();
            controlsScreen.showTab(pg == 1, sc);
            gState = GameState::Controls;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        } else if (w == "charanim") {             // charanim <category> <entry>: the creator's Moves tab plays that (testing)
            int c = 0, e = 0; ls >> c >> e; characterScreen.setAnim(c, e);
        } else if (w == "chargear") {
            characterScreen.previewGear.clear();
            std::string item;
            while (ls>>item) {
                auto id=gItems.find(item);
                if (id && !gItems.get(id).gear.shape.empty()) characterScreen.previewGear.push_back(gItems.get(id).gear);
            }
        } else if (w == "charhair") {
            int page=0,channel=0; ls>>page>>channel;
            characterScreen.hairPage=std::clamp(page,0,2);
            characterScreen.hairChannel=std::clamp(channel,0,3);
        } else if (w == "charfit") {
            int mode=0; ls>>mode; characterScreen.previewFit=std::clamp(mode,0,2);
        } else if (w == "charwind") {
            int level=0; ls >> level; characterScreen.previewWind=std::clamp(level,0,2);
        } else if (w == "charlisten") {
            int enable=0; ls>>enable; characterScreen.listenDemo=enable!=0;
        } else if (w == "charface") {
            int page=0,pose=0; ls >> page >> pose; characterScreen.setFacePage(page); characterScreen.setReaction(pose);
            int action=0;
            if (ls >> action) characterScreen.testReaction(action);
        } else if (w == "charturn") {             // charturn <degrees>: hold the creator preview at this angle on any tab
            float t = 0; ls >> t; characterScreen.setTurn(t);
        } else if (w == "appearance") {           // appearance <look_key>=<value>: one line of the player's look, as a save has it (testing: look_avatar=…)
            std::string kv; std::getline(ls >> std::ws, kv);
            size_t eq = kv.find('=');
            if (eq != std::string::npos) {
                player.appearance.read(kv.substr(0, eq), kv.substr(eq + 1));
                if (gState == GameState::Character) characterScreen.editing().read(kv.substr(0, eq), kv.substr(eq + 1));
            }
        } else if (w == "console") {              // console [tabs] [text…]: the console open with that typed, Tab pressed 'tabs' times (testing)
            int tabs = 0; ls >> tabs;
            std::string text; std::getline(ls, text);
            if (!text.empty() && text[0] == ' ') text.erase(0, 1);
            if (!console.open) console.toggle();
            gState = GameState::Console;
            gConsoleLines.clear();
            console.setTyped(text);
            for (int i = 0; i < tabs; i++) console.tab(false);
        } else if (w == "devmenu") {              // devmenu [page]: the dev menu, on that page (testing)
            int pg = 0; ls >> pg;
            menuReturn = GameState::Playing;
            devMenu.setContext(&player, &dev, &build);
            devMenu.onEnter();
            devMenu.setPage(pg);
            gState = GameState::DevMenu;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        } else if (w == "charscreen") {           // charscreen <tab> [eyeStyle] [eye r g b] [makeup r g b | off]: the creator (testing)
            int tab = 0, st = -1; ls >> tab >> st;
            characterScreen.begin(player.appearance);
            previewBody->resetAnimation();
            characterScreen.setTab(tab);
            if (tab == 7 && st >= 0) {
                characterScreen.setStylePage(st);
                st = -1;
            }
            Appearance& e = characterScreen.editing();
            if (st >= 0) e.eyeStyle = std::min(st, look::count(look::EYES) - 1);
            int r, g, b;
            if (ls >> r >> g >> b) e.eyes = glm::u8vec3(r, g, b);
            std::string mk;
            if (ls >> mk) { if (mk == "off") e.makeupOn = false; else { int g2, b2; ls >> g2 >> b2; e.makeup = glm::u8vec3(std::atoi(mk.c_str()), g2, b2); e.makeupOn = true; } }
            gState = GameState::Character;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        } else if (w == "mp3") {                   // mp3 open | up | down | left | right | url <link> | addbook <feed> | book <n> [chapter] | stat | look (testing the MP3 player)
            std::string a; ls >> a;
            if (a == "open") { mp3View.show(music::gMusic); mp3View.input(music::gMusic, 0.0f, false, false, false, false); }
            else if (a == "up" || a == "down" || a == "left" || a == "right") {
                mp3View.input(music::gMusic, 0.0f, a == "up", a == "down", a == "left", a == "right");
                mp3View.input(music::gMusic, 0.0f, false, false, false, false);
            } else if (a == "url") {
                std::string u; ls >> u;
                music::gMusic.stations.push_back({ "Test Station", u, "local" });
                music::gMusic.playStation((int)music::gMusic.stations.size() - 1);
            } else if (a == "addbook") {            // mp3 addbook <feed>: a test book at the end of the first shelf
                std::string u; ls >> u;
                if (!music::gMusic.shelves.empty()) music::gMusic.books.push_back({ music::gMusic.shelves[0].id, "A Test Book", "The Testers", "", u });
            } else if (a == "book") {               // mp3 book <n> [chapter]: open book n (audiobooks.toml order); with a chapter, play it once fetched
                int n = 0, c = -1; ls >> n >> c;
                music::gMusic.openBookAt(n);
                if (c >= 0) mp3BookChapter = c;
            } else if (a == "look") {               // mp3 look: stand off from the paired radio, looking at it
                if (music::gMusic.radio) {
                    player.position = music::gMusic.radioPos + glm::vec3(14.0f, 4.0f, 18.0f);
                    const glm::vec3 d = music::gMusic.radioPos - (player.position + glm::vec3(0, player.eyeHeight, 0));
                    camera.setLook(glm::degrees(std::atan2(d.z, d.x)), glm::degrees(std::asin(d.y / glm::length(d))));
                }
            } else if (a == "stat") {
                std::printf("script: mp3 book %d %s (%d chapters) at %.1f s\n", music::gMusic.openBook, music::gMusic.load == music::Player::Load::Ready ? "ready" :
                            music::gMusic.load == music::Player::Load::Loading ? "loading" : music::gMusic.loadError.c_str(), (int)music::gMusic.chapters.items.size(), music::gMusic.position());
                std::printf("script: mp3 %s | %s | %s | out %s | view %s, held tool %d\n", music::gMusic.sourceName().c_str(), music::gMusic.title().c_str(),
                            music::gMusic.status().c_str(), music::gMusic.radio ? music::gMusic.radioName.c_str() : "ears",
                            mp3View.open ? "open" : "shut", (int)player.activeInventory().heldDef().tool);
            }
        } else if (w == "tradetab") {              // tradetab 0|1: the trade menu's Buy / Sell tab (testing)
            int t = 0; ls >> t; tradeScreen.setTab(t);
        } else if (w == "station") {               // station <name>: E on the nearest station of that kind (market, bank, campfire …) within 200 voxels (testing)
            std::string want; ls >> want;
            uint32_t best = 0; float bd = 200.0f;
            here->structs->forEachInstance([&](const StructureInstance& si) {
                const StructureType* t = gStructures.get(si.type);
                const float d = glm::length(glm::vec3(si.origin) - player.position);
                if (t && t->kind == StructureKind::Station && t->station == want && d < bd) { bd = d; best = si.id; }
            });
            hands.openStation = best;
            std::printf("script: station %s %s\n", want.c_str(), best ? "open" : "(none near)");
        } else if (w == "fishbar") {               // fishbar <0..1>: the reel's catch bar there (1: landed, 0: it gets away) (testing)
            float b = 1.0f; ls >> b; if (rod.reeling()) rod.reel.result = b >= 1.0f ? 1 : b <= 0.0f ? -1 : 0, rod.reel.bar = std::clamp(b, 0.0f, 1.0f);
        } else if (w == "usebook") {               // usebook <item> [frames]: a spellbook carried, cast as from its button, held that long
            std::string n; ls >> n >> scriptBookHold; scriptBook = gItems.find(n);
        } else if (w == "usehold") {               // usehold <frames>: use pressed and held that long with the rod out (cast, hook, reel)
            ls >> scriptUse; scriptUsePress = true;
        } else if (w == "fishnow") {               // fishnow: whatever's on the line bites now (testing)
            if (rod.phase == fishing::Rod::Phase::Waiting) { rod.biteAt = rod.t + 0.05f; rod.nibblesLeft = 0; }
        } else if (w == "fishspot") {              // fishspot: stand on the shore nearest the world's middle going east, facing the water
            // the nearest water to where you stand, in rings outward; then 10 voxels back toward you
            const glm::ivec2 me(glm::floor(player.position.x), glm::floor(player.position.z));
            glm::ivec2 found(-1);
            for (int r = 4; r < 900 && found.x < 0; r += 4)
                for (int k = 0; k < 64 && found.x < 0; k++) {
                    float a = k / 64.0f * 6.2831853f;
                    glm::ivec2 p = me + glm::ivec2(glm::round(glm::vec2(std::cos(a), std::sin(a)) * (float)r));
                    TerrainColumn c = here->gen->column(p.x, p.y);
                    if (c.waterLevel > c.ground + 1) found = p;
                }
            int gy = 0;
            if (found.x >= 0) {
                glm::vec2 d = glm::normalize(glm::vec2(found - me));
                glm::ivec2 at = found - glm::ivec2(glm::round(d * 6.0f));
                gy = std::max(here->gen->column(at.x, at.y).ground, here->gen->column(at.x, at.y).waterLevel);
                player.position = glm::vec3(at.x + 0.5f, gy + 2.0f, at.y + 0.5f); player.resetMotion();
                camera.position = player.position + glm::vec3(0, player.eyeHeight, 0);
                camera.setLook(glm::degrees(std::atan2(d.y, d.x)), -12.0f);
                controller.renderPosition = player.position;
            }
            std::printf("script: fishspot water at %d %d, standing %d\n", found.x, found.y, gy);
        } else if (w == "equip") {                 // equip <item>: into its equipment slot (a weapon: loadout 1's)
            std::string name; ls >> name;
            uint16_t id = gItems.find(name);
            const int slot = id && gItems.get(id).canFight() ? (int)EquipSlot::Weapon1 : -1;   // (-1: wherever it goes)
            const bool ok = id && player.inventory.equipItem(id, slot);
            std::printf("equip %s: %s\n", name.c_str(), ok ? "ok" : "no");
        } else if (w == "hold") {                  // hold <item>: the item in hand (the hotbar slot it's in)
            std::string name; ls >> name;
            Inventory& inv = player.activeInventory();
            int slot = inv.find(gItems.find(name));
            if (slot >= Inventory::HOTBAR) { std::swap(inv.slots[slot], inv.slots[inv.selected]); slot = inv.selected; }   // (from the bag into the hand)
            if (slot >= 0) inv.select(slot);
            std::printf("script: hold %s %s\n", name.c_str(), slot >= 0 ? "ok" : "(not carried)");
        } else if (w == "buildtool") {             // buildtool <foundation|room|wall|pillar|frame|roof|stair|fence|paint|height|remove> [open|door|window|<roof style>|<fence style>|<stair shape>|left|right]: the hammer's Build tab tool
            std::string t, f; ls >> t >> f;
            build.mode = HammerMode::Plan;
            if (f == "open") build.planFill = 0;
            if (f == "door") { build.planFill = 1; build.planOpenW = 10; build.planOpenH = 24; build.planSill = 0; }
            if (f == "window") { build.planFill = 2; build.planOpenW = 9; build.planOpenH = 12; build.planSill = 9; }
            for (int i = 0; i < (int)plan::RoofStyle::COUNT; i++) if (f == plan::roofStyleName((plan::RoofStyle)i)) build.planRoofStyle = i;
            for (int i = 0; i < (int)plan::FenceStyle::COUNT; i++) if (f == plan::fenceStyleName((plan::FenceStyle)i)) build.planFenceStyle = i;
            for (int i = 0; i < (int)plan::StairShape::COUNT; i++) if (f == plan::stairShapeName((plan::StairShape)i)) build.planStairShape = i;
            if (f == "left") build.planStairTurn = -1;
            if (f == "right") build.planStairTurn = 1;
            for (int i = 0; i < (int)PlanTool::COUNT; i++) {
                std::string n = planToolName((PlanTool)i);
                for (char& ch : n) ch = (char)std::tolower(ch);
                if (n == t) build.planTool = (PlanTool)i;
            }
        } else if (w == "buildlevel") {            // buildlevel <n>: the storey the Build tab's tools build on
            int n = 0; ls >> n; build.planLevel = std::clamp(n, 0, plan::MAX_LEVELS - 1);
        } else if (w == "buildview") {             // buildview <0|1|2>: the build camera shows everything / walls up / walls down
            int n = 0; ls >> n; build.planView = std::clamp(n, 0, 2);
        } else if (w == "buildrails") {            // buildrails <0|1>: the plans' own railings off / on
            int n = 1; ls >> n; build.planRails = n != 0; build.planRailsChanged = true;
        } else if (w == "planrefresh") {           // planrefresh: every plan written out whole again (an old save)
            if (here->plans && !remote) here->plans->refreshAll();   // (a server's: the server's to make)
        } else if (w == "buildmenu") {             // buildmenu: open the hammer's menu (as a right click would)
            hands.wantBuildMenu = true;
            std::string page;
            if(ls>>page && page=="signs") {
                build.sizes["coast_sign"]=PieceSpec::parse("out=sea_view;in=neon_cyan");
                buildMenu.openSigns();
            }
        } else if (w == "buildgroup") {            // buildgroup <group>: the build menu's piece filter (wall, floor, roof …; screenshots)
            std::string g; ls >> g; build.group = g;
        } else if (w == "camat") {                 // camat <x> <y> <z> | camat off: the camera held there (screenshots)
            std::string a; ls >> a;
            if (a == "off") scriptCamOn = false;
            else { float y = 0, z = 0; ls >> y >> z; scriptCam = glm::vec3(std::stof(a), y, z); scriptCamOn = true; }
        } else if (w == "buildcam") {              // buildcam <x> <z> <dist>: the build camera on, over there
            float x, z, d = 70.0f; ls >> x >> z >> d;
            buildCam.on = true; buildCam.focus = glm::vec3(x, player.position.y, z); buildCam.dist = d;
        } else if (w == "grapple") {               // grapple <frames>: throw it where the camera looks, held that long
            scriptGrapple = true;
            scriptGrappleHold = 0;
            ls >> scriptGrappleHold;
        } else if (w == "shot") {
            ls >> pendingShot;
        } else if (w == "pad") {                   // pad <buttons…>: what the pretend controller holds (VOXELRPG_FAKE_PAD)
            std::string rest; std::getline(ls, rest);
            if (const char* fp = std::getenv("VOXELRPG_FAKE_PAD")) { std::ofstream pf(fp); pf << rest << "\n"; }
        } else if (w == "cmd") {                   // cmd <console command>: as typed at the console
            std::string rest; std::getline(ls, rest);
            runCommand(rest.substr(rest.find_first_not_of(' ') == std::string::npos ? 0 : rest.find_first_not_of(' ')));
        } else if (w == "dbg") {
            std::printf("dbg: people posed %d: posing %.2f ms (feet %.2f) last frame; simulation %.2f ms since the last dbg; ground kept %d, worked out %d\n",
                        tPosed, tPoseMs, tFeetMs, tSimMs, feetGround.hits, feetGround.misses);
            tSimMs = 0.0;
            std::printf("dbg: attack %s t %.2f chain %d  combo '%s' hits %d launched %d idle %.2f\n",
                        player.attack.active() && player.attack.d ? player.attack.d->id.c_str() : "-", player.attack.t, player.attack.chain,
                        player.comboInputs.c_str(), player.comboHits, (int)player.comboLaunched, player.comboIdle);
            std::printf("dbg: at %.1f %.1f %.1f  grapple phase %d anchor %.1f %.1f %.1f  aim %d (%.1f %.1f %.1f) reach %.0f\n", player.position.x, player.position.y, player.position.z,
                        (int)player.grapple.phase, player.grapple.anchor.x, player.grapple.anchor.y, player.grapple.anchor.z, (int)grappleAim.ok, grappleAim.at.x, grappleAim.at.y, grappleAim.at.z, player.grappleReach);
            std::printf("dbg: draws %d (portal views %d)  vertices %d, skipped facing away %d, hidden sections %d\n", lastFrameDraws, portalSectionDrawsShown,
                        lastFrameVerts, lastFrameSkipped, lastFrameHidden);
            {
                const OpenGLRenderer::DrawStats& ds = glr->lastStats;
                std::printf("dbg: drawn cubes %d  leaves %d  leaf cubes under cards %d  cards %d  crowns %d  ground %d  water %d\n",
                            ds.cubes, ds.cutout, ds.cardLeaves, ds.cards, ds.crowns, ds.smooth, ds.water);
                std::printf("dbg: shadow near %d (%d sections)  far %d (%d sections)%s, last drawn %d  gl draws %d\n", ds.shadow[0], ds.shadowSecs[0],
                            ds.shadow[1], ds.shadowSecs[1], ds.shadowKept[1] ? " kept" : "", glr->farShadowLast, ds.calls);
            }
            if (streamer && here->world) {
                glm::ivec2 pc = here->world->worldToChunk(player.position);
                std::string miss;
                for (int dx = -2; dx <= 2; dx++) for (int dz = -2; dz <= 2; dz++) {
                    int cx = pc.x + dx, cz = pc.y + dz;
                    if (!here->world->inWorld(cx, cz)) continue;
                    if (!streamer->hasMesh(cx, cz)) miss += " " + std::to_string(cx) + "," + std::to_string(cz) + (here->world->isLoaded(cx, cz) ? "(loaded)" : "(no data)");
                }
                std::printf("dbg: chunk %d %d, unmeshed near:%s\n", pc.x, pc.y, miss.empty() ? " none" : miss.c_str());
            }
            for (auto& [n, fs] : farStreamers) std::printf("dbg: far streamer %s: %d meshed%s\n", n.c_str(), fs->meshCount(), fs->isIdle() ? "" : " (busy)");
            for (const PortalLink& l : here->portals.links)
                std::printf("dbg: link %s a %.1f %.1f %.1f n %.2f %.2f %.2f back %d  b %.1f %.1f %.1f n %.2f %.2f %.2f back %d %s\n", l.kind.c_str(),
                            l.a.centre.x, l.a.centre.y, l.a.centre.z, l.a.normal.x, l.a.normal.y, l.a.normal.z, (int)l.a.back,
                            l.b.centre.x, l.b.centre.y, l.b.centre.z, l.b.normal.x, l.b.normal.y, l.b.normal.z, (int)l.b.back, l.b.world.c_str());
            std::printf("dbg: world %s  cam %.1f %.1f %.1f yaw %.1f pitch %.1f  feet %.1f %.1f %.1f  render %.1f %.1f %.1f  state %d mode %d\n",
                        here->name().c_str(), camera.position.x, camera.position.y, camera.position.z, camera.yaw, camera.pitch,
                        player.position.x, player.position.y, player.position.z,
                        controller.renderPosition.x, controller.renderPosition.y, controller.renderPosition.z, (int)gState, (int)player.mode);
            std::printf("dbg: fishing phase %d  bobber %.1f %.1f %.1f  water %s  bar %.2f  arc %.2f  fish %.2f  activity clip %d\n", (int)rod.phase,
                        rod.bobber.x, rod.bobber.y, rod.bobber.z, rod.kind.c_str(), rod.reel.bar, rod.reel.arcA, rod.reel.fishAngle(), player.activityClip);
            std::printf("dbg: combat %d  gate in reach %d  gate menu %d  aim '%s'  grapple '%s'\n", (int)player.combatStance,
                        (int)portals.gateInReach(*here, player, camera.front), (int)portals.menuOpen, hands.aimLabel.c_str(), hud.grappleLabel.c_str());
        } else if (w == "frames") {                // frames <label>: the frame times since the last one (a hang: the worst, and how many over 25 and 50 ms)
            std::string label; std::getline(ls, label);
            std::vector<float> f = scriptFrames; scriptFrames.clear();
            if (!f.empty()) {
                std::sort(f.begin(), f.end());
                float sum = 0.0f; int o25 = 0, o50 = 0;
                for (float v : f) { sum += v; o25 += v > 25.0f; o50 += v > 50.0f; }
                auto at = [&](float q) { return f[std::min(f.size() - 1, (size_t)(q * (float)f.size()))]; };
                std::printf("frames%s: %d, average %.1f ms, median %.1f, 95%% %.1f, 99%% %.1f, worst %.1f; %d over 25 ms, %d over 50; grass cpu average %.2f ms, worst %.1f\n", label.c_str(),
                            (int)f.size(), sum / (float)f.size(), at(0.5f), at(0.95f), at(0.99f), f.back(), o25, o50, scriptGrassSum / (float)f.size(), scriptGrassWorst);
                for (const std::string& gl : gpuTimers.lines()) std::printf("frames%s: %s\n", label.c_str(), gl.c_str());
            }
            scriptGrassSum = scriptGrassWorst = 0.0f;
        } else if (w == "quit") {
            glfwSetWindowShouldClose(window, true);
        } else if (!w.empty() && w[0] == '/') {
            runCommand(line.substr(1));
        }
    };

    while (!glfwWindowShouldClose(window)) {
        float currentFrame = (float)glfwGetTime();
        float frameTime    = currentFrame - lastFrame;
        lastFrame          = currentFrame;

        // Movement uses a capped delta so one slow frame
        // cannot fling the camera across the map
        float dt = std::min(frameTime, 0.1f);
        // a test script's fixed step (VOXELRPG_FIXED_DT=<s>): the same
        // game time a frame however slowly it draws (software GL)
        static const float fixedDt = std::getenv("VOXELRPG_FIXED_DT") ? (float)std::atof(std::getenv("VOXELRPG_FIXED_DT")) : 0.0f;
        if (fixedDt > 0.0f) dt = fixedDt;
        padglyph::choose(gSettings.padGlyphs, gInput.padName());   // the button pictures' style (Settings > Button pictures)
        combat::gChaseJump = gSettings.chaseJump != 0;              // Settings > Chase jump
        Ragdoll::hitPhysics = (Ragdoll::HitPhysics)gSettings.hitPhysics;   // Settings > Hit physics
        gDetailOn = gSettings.detailBlocks == 1;                    // (the detailed blocks' icons follow Settings > Building textures)
        if (here) restFrame(dt);                                    // (sat resting by a fire: its clip, in any state)
        // Settings → Glass changed: glass is meshed differently (panes or cubes)
        {
            static int glassWas = gSettings.glassStyle, groundWas = gSettings.groundStyle, wavesWas = gSettings.waterStyle == 2, cardsWas = gSettings.leafStyle == 2, crownWas = gSettings.crownDetail, trunkWas = gSettings.trunkStyle;
            static bool dropWas = dropCardLeaves();
            static int detailWas = gSettings.detailBlocks;      // (Settings > Building textures: the detailed blocks' pictures or their 'like' tiles)
            static int threadsWas = gSettings.loadThreads;     // (Settings > Loading threads: the streamer's workers, at once)
            if (gSettings.loadThreads != threadsWas) { threadsWas = gSettings.loadThreads; if (streamer) streamer->setWorkers(gSettings.loadThreadCount()); }
            if (gSettings.glassStyle != glassWas || gSettings.groundStyle != groundWas || (gSettings.waterStyle == 2) != wavesWas || (gSettings.leafStyle == 2) != cardsWas
                || gSettings.crownDetail != crownWas || gSettings.trunkStyle != trunkWas || dropCardLeaves() != dropWas || gSettings.detailBlocks != detailWas) {    // (and Ground, Water: Waves, Leaves: Cards, Crown blobs, Trunks, the leaf cubes' settings)
                glassWas = gSettings.glassStyle; groundWas = gSettings.groundStyle; wavesWas = gSettings.waterStyle == 2; cardsWas = gSettings.leafStyle == 2; crownWas = gSettings.crownDetail; trunkWas = gSettings.trunkStyle; dropWas = dropCardLeaves(); detailWas = gSettings.detailBlocks;
                blockTable = BlockRenderTable::build(gRegistry, gResourcePacks, gSettings.glassStyle == 1, gSettings.groundStyle == 1, gSettings.waterStyle == 2, gSettings.leafStyle == 2, gSettings.crownDetail == 1 ? 2 : 1, gSettings.trunkStyle == 1, dropCardLeaves(), gSettings.detailBlocks == 1);
                if (streamer) streamer->setRenderTable(blockTable);
                props.setBlocks(blockTable); roofs.setBlocks(blockTable);
                dropWoodMeshes();
            }
        }
        // ragdolls lie on the drawn ground (Settings > Ground: Smooth): the
        // physics gets the question (render/SmoothMesher.h groundHeight)
        if (here && here->physics) {
            static const void* forPhysics = nullptr; static const void* forTable = nullptr; static int forStyle = -1;
            if (here->physics.get() != forPhysics || blockTable.get() != forTable || gSettings.groundStyle != forStyle) {
                forPhysics = here->physics.get(); forTable = blockTable.get(); forStyle = gSettings.groundStyle;
                if (auto* vp = dynamic_cast<VoxelPhysics*>(here->physics.get())) {
                    if (gSettings.groundStyle == 1 && here->world && blockTable) {
                        const ChunkManager* gw = here->world.get();
                        std::shared_ptr<const BlockRenderTable> T = blockTable;
                        auto cache = std::make_shared<GroundCache>();    // (its own kept quads: world/GroundCache.h)
                        cache->limit = 4000;                              // (one body's: the ground round where it lies)
                        vp->drawnGround = [gw, T, cache](float x, float y, float z, float& h, glm::vec3& n) {
                            return cache->height(*gw,
                                [&](uint16_t id) { return T->get(id).opaque; }, [&](uint16_t id) { return T->get(id).smooth; },
                                [](uint16_t id) { return id == BLOCK_WATER; }, x, y, z, h, &n, 3);
                        };
                    } else vp->drawnGround = nullptr;
                }
            }
        }
        frameDt = dt;
        // the pad's motors: only while playing (a pause stops them)
        rumble::gRumble.update(dt, gInput.padLastUsed() && gState == GameState::Playing);
        if ((gState == GameState::Playing || gState == GameState::Console) && !remote) here->sim.day.update(dt);

        // Menus draw block icons from the world atlas (ui/ItemIcon.h)
        {
            const AtlasTexture& at = glr->getAtlas();
            gIconAtlas = { at.id, at.tileU(), at.tileV() };
        }

        // Events first, then input — poll() must run before
        // any isPressed / isHeld check this frame
        glfwPollEvents();
        gInput.setCombatLayer(player.combatStance);   // the pad's combat buttons (input/PadLayout.h)
        const bool menuUp = gState != GameState::Playing && gState != GameState::Console;
        // talking (game/Dialogue.h): the pad drives the talk box, not
        // the body (no swing or jump by mistake)
        gInput.setMenuMode(menuUp || talkingTo != 0 || portals.menuOpen);
        gInput.setToolLayer(!player.combatStance && rulesFor(player.mode, false).hasBody && PlayerInteraction::takesPad(player));
        // nothing in the left hand, out of combat: the left button interacts, as E does
        // (game/Hands.h; with a weapon or the rod in the right hand, only LT: the mouse's
        // left click swings it). The rod's line out: the rod has its buttons
        controller.rodOut = rod.active();
        {
            const Inventory& hin = player.activeInventory();
            const hands::Buttons hb = hands::resolve(hin.heldDef(), gItems.get(hin.offhandItem().itemID), rod.active());
            gInput.leftInteract = (gState == GameState::Playing && !player.combatStance && rulesFor(player.mode, false).hasBody &&
                                   !player.riding && !mp3View.open && hb.left == hands::Act::Interact) ? (hb.mouseLeftSwings ? 2 : 1) : 0;
        }
        gInput.poll(window);
        // the controller in menus (ui/PadNav.h): a new screen starts its focus afresh
        if (gState != navState) { gNav.reset(); navState = gState; }
        gNav.frame(menuUp);

        // ── On a server: what it sent, every frame ────────
        if (remote && gState != GameState::MainMenu) {
            remote->receive();
            std::string lastNotice;
            for (const std::string& n : remote->notices) {
                say(n); lastNotice = n;
                if (gState == GameState::Cook) cookScreen.setNote(n);      // (the server's answer to a Craft request)
                if (gState == GameState::Roast) roastScreen.setNote(n);
                if (gState == GameState::Market) marketScreen.setNote(n);
                if (gState == GameState::Bank) bankScreen.setNote(n);
                if (gState == GameState::Trade) tradeScreen.setNote(n);
            }
            remote->notices.clear();
            // the server's plans (Msg::Plans): the cursor, the snapping and the roofs see them;
            // never built from here (the server's edits come as voxels)
            if (remote->plansChanged && here->plans) {
                remote->plansChanged = false;
                std::istringstream in(remote->plansText);
                here->plans->read(in);
                here->plans->mapBlocks([&](uint16_t b) { return b ? remote->ids.block(b) : (uint16_t)0; });
            }
            // the server's ATVs (Msg::Atvs): drawn from its word; the one you ride is
            // stepped here too (a prediction, put right with your body: onCorrection)
            here->sim.atvMirror = true;
            here->sim.mirror = true;        // (and its ground effects and summons: the server's, Msg::Ground and its NPCs)
            remote->onCorrection = [&](glm::vec3 err, glm::vec3 verr) {
                if (Atv* a = player.riding ? here->sim.atvById(player.riding) : nullptr) { a->pos += err; a->prevPos += err; a->vel += verr; }
            };
            if (here->ground) {                                     // (and what lies on the ground: Msg::Drops)
                here->ground->mirrored = true;
                if (remote->dropsChanged) { remote->dropsChanged = false; here->ground->mirror(remote->dropped); }
            }
            if (remote->atvsChanged) {
                remote->atvsChanged = false;
                std::set<uint32_t> listed;
                for (const proto::AtvState& s : remote->atvs) {
                    listed.insert(s.id);
                    const bool fresh = !here->sim.atvById(s.id);
                    Atv& a = here->sim.mirrorAtv(s.id);
                    a.owner = s.owner; a.rider = s.rider; a.health = s.health;
                    const bool predicted = s.rider == player.uuid && player.riding == s.id && glm::length(a.pos - s.pos) < 40.0f;
                    if (predicted) continue;                     // (ours, ridden: this side steps it)
                    a.pos = s.pos; a.vel = s.vel;
                    a.heading = s.heading; a.pitch = s.pitch; a.roll = s.roll;
                    a.yawRate = s.yawRate; a.pitchVel = s.pitchVel; a.rollVel = s.rollVel;
                    a.steerAngle = s.steerAngle; a.trick = s.trick; a.trickT = s.trickT; a.emoteT = s.emoteT;
                    for (int i = 0; i < 4; i++) a.wheelExt[i] = s.wheelExt[i];
                    a.grounded = s.grounded;
                    if (fresh) { a.prevPos = a.pos; a.prevHeading = a.heading; a.prevPitch = a.pitch; a.prevRoll = a.roll; }
                }
                std::vector<uint32_t> gone;
                for (const auto& a : here->sim.atvs()) if (!listed.count(a->id)) gone.push_back(a->id);
                for (uint32_t id : gone) here->sim.removeAtv(id, false);
                // on or off as the server says (E asks it: Op::Ride)
                const Atv* mine = player.riding ? here->sim.atvById(player.riding) : nullptr;
                if (player.riding && (!mine || mine->rider != player.uuid)) {
                    player.riding = 0; player.rideSpeed = 0.0f; player.rideSide = 0;
                    controller.thirdPersonWanted = rideWasThird;
                    controller.snap(player);
                }
                for (const auto& a : here->sim.atvs())
                    if (a->rider == player.uuid && player.riding != a->id) {
                        player.riding = a->id;
                        player.velocity = glm::vec3(0.0f);
                        rideWasThird = controller.thirdPersonWanted;
                        controller.thirdPersonWanted = true;
                        camera.setLook(glm::degrees(a->heading), -14.0f);
                    }
            }
            // a chest on the server: its items as it has them; the way
            // they're arranged here, sent when it changes; closed with the screen
            auto boxKey = [&](Container& cc) {
                std::ostringstream o;
                cc.read().write(o, "c");
                o << "--\n";
                player.inventory.write(o, "inv");
                return o.str();
            };
            auto boxHere = [&](const std::string& key) -> Container* {
                if (key.size() > 1 && key[0] == 'b') {              // a body's pack (its copy here: the server's goes in)
                    Npc* n = here->sim.npcs().find((EntityId)std::strtoull(key.c_str() + 1, nullptr, 10));
                    return n ? &n->pack : nullptr;
                }
                const uint32_t id = (uint32_t)std::strtoul(key.c_str(), nullptr, 10);
                const StructureInstance* ci = nullptr;
                if (here->structs) here->structs->forEachInstance([&](const StructureInstance& si) { if (si.id == id) ci = &si; });
                const StructureType* ct = ci ? gStructures.get(ci->type) : nullptr;
                return ct && ct->slots > 0 ? &here->chests.get(id, *ct) : nullptr;
            };
            if (remote->boxChanged) {
                remote->boxChanged = false;
                std::istringstream in(remote->boxText);
                std::string id; in >> id;
                Container* cc = !id.empty() && id == remoteBox ? boxHere(id) : nullptr;
                if (cc) {
                    Container got;
                    std::string line; std::getline(in, line);
                    while (std::getline(in, line))
                        if (size_t eq = line.find('='); eq != std::string::npos) got.readLine(line.substr(0, eq), line.substr(eq + 1), "c");
                    got.finishLoad();
                    cc->label = got.label;
                    cc->setShowcase(got.showcase);
                    Inventory& inv = cc->read();
                    inv.capacity = got.read().capacity;
                    for (int i = 0; i < Inventory::SLOTS; i++) inv.slots[i] = got.read().slots[i];
                    remoteBoxSent = boxKey(*cc);
                    if (!remoteBoxOpen) {
                        remoteBoxOpen = true;
                        std::string title = cc->label;
                        if (id[0] == 'b') { if (Npc* n = here->sim.npcs().find((EntityId)std::strtoull(id.c_str() + 1, nullptr, 10))) title = n->name + " - pack"; }
                        else if (title.empty()) {
                            const uint32_t sid = (uint32_t)std::strtoul(id.c_str(), nullptr, 10);
                            const StructureInstance* ci = nullptr;
                            here->structs->forEachInstance([&](const StructureInstance& si) { if (si.id == sid) ci = &si; });
                            if (const StructureType* ct = ci ? gStructures.get(ci->type) : nullptr) title = ct->displayName;
                        }
                        inventoryScreen.setContext(&player, &inv, title);
                        inventoryScreen.onEnter();
                        inventoryOpenedFrame = true;
                        gState = GameState::Inventory;
                        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    }
                }
            }
            if (!remoteBox.empty() && remoteBoxOpen) {
                if (gState != GameState::Inventory) {
                    remote->container("close");
                    remoteBox.clear(); remoteBoxOpen = false;
                } else if (Container* cc = boxHere(remoteBox)) {
                    std::string k = boxKey(*cc);
                    if (k != remoteBoxSent) { remote->container("set " + remoteBox + "\n" + k); remoteBoxSent = k; }
                }
            }
            auto applyRealm = [&]() {
                if (!remote->realmChanged) return;
                portals.readRemote(remote->realmText);
                readRemoteCorruption(remote->realmText);
                remote->realmChanged = false;
                if (!portals.remoteWorld.empty() && here->name() != "srv:" + portals.remoteWorld) here->nameRemote("srv:" + portals.remoteWorld);
                // its seamless links, to draw (the far world: our copy of it)
                here->portals.links.clear();
                for (PortalLink l : portals.remoteLinks) {
                    if (!l.b.world.empty()) l.b.world = "srv:" + l.b.world;           // (gone through here too: remoteTick; the server's word follows)
                    here->portals.links.push_back(l);
                }
                if (homeWalk.active() && here->name() == homeWalk.from) here->portals.links.push_back(homeWalk.link);   // (ours: the way home)
            };
            applyRealm();
            // a Swap on a watch connection: the server's word on a crossing
            // the game made already (crossIntoWatched): confirmed
            for (auto& [wn, wp] : watches)
                if (wp->cw && wp->cw->swapped) { wp->cw->swapped = false; if (pendingCross.active && "srv:" + wp->cw->swapTo == here->name()) pendingCross.active = false; }
            if (pendingCross.active && (pendingCross.waited += frameTime) > 3.0f) {
                pendingCross.active = false;
                travelRejoin = true;                       // (the server never moved you: join again, where it has you)
            }
            if (remote->swapped) {
                // the server moved you through before the game did: the same swap, from its word
                remote->swapped = false;
                Simulation::Transfer t; t.id = player.uuid; t.through = remote->swapThrough;
                if (crossIntoWatched(remote->swapTo, t, true)) applyRealm();
                else travelRejoin = true;                  // (the far side not ready: join again there)
            } else if (remote->travel) {
                travelRejoin = true;                   // (through a portal into another of the server's worlds: joined again below)
            } else if (remote->state != ClientWorld::State::Joined) {
                const std::string why = remote->state == ClientWorld::State::Refused && !remote->refusedWhy.empty() ? remote->refusedWhy
                                      : lastNotice.empty() ? "the connection to the server was lost" : lastNotice;
                if (carrying && !serverHome.empty()) { goHomeFromServer(); say("Back home: " + why); }   // (came by our own gate: home through it)
                else dropToMenu(why);
            } else {
                here->sim.day.time = remote->clockTime;
                syncPuppets(dt);
                // a menu is open: the world goes on, you stand still
                if (gState != GameState::Playing) {
                    remoteTime = std::min(remoteTime + dt, 0.25f);
                    while (remoteTime >= PHYSICS_STEP) { remoteTick(HumanIntent()); remoteTime -= PHYSICS_STEP; }
                    remote->events.clear();
                    takeServerGrounds(nullptr);
                    takeServerSpells(nullptr);
                    here->sim.takeEvents();
                }
            }
        }

        // ── ESC ───────────────────────────────────────────
        if (gInput.isPressed(InputAction::Pause)) {
            if (gState == GameState::Playing) {
                gState = GameState::Paused;
                glfwSetInputMode(window, GLFW_CURSOR,
                                 GLFW_CURSOR_NORMAL);
                pauseMenu.onEnter();
            }                                            // (the start menu's own: its page back, below)
        }

        if(streamer && here) streamer->updateLightMode(gSettings.architecturalLight!=0,here->sim.day.outdoorLights());
        for(auto& entry:farStreamers) if(entry.second) if(auto* w=worlds.get(entry.first))
            entry.second->updateLightMode(gSettings.architecturalLight!=0,w->sim.day.outdoorLights());
        charRenderer.paintedAvatars = gSettings.avatarLight != 0;
        if (!scriptLines.empty()) runScript();

        // ── Shortcuts while playing ───────────────────────
        if (gState == GameState::Playing) {
            // F4 — next game mode:
            // Spectator → Test Play → Survival → Spectator.
            // (Combat is not in the cycle: it is a stance
            // inside Survival, toggled with R.)
            if (gInput.isPressed(InputAction::GamemodeCycle) && !remote)     // the server sets your mode
                changeMode(nextGameMode(player.mode));

            // F3 — the debug overlay
            if (gInput.isPressed(InputAction::ToggleDebug)) {
                gDebug.on = !gDebug.on;
                say(gDebug.on ? "debug overlay on (console: debug)" : "debug overlay off");
            }

            // I — the inventory; X — swap weapon 1 / 2
            if (rulesFor(player.mode, false).hasBody) {
                // The pad has no inventory button in combat (Select out
                // of it first: input/PadLayout.h); the keyboard's I
                // still opens it there
                if (gInput.isPressed(InputAction::Map)) openMap(GameState::Playing);   // M: the map
                if (gInput.isPressed(InputAction::Inventory)) {
                    inventoryScreen.setContext(&player);
                    inventoryScreen.onEnter();
                    inventoryOpenedFrame = true;     // the same I press must not close it
                    gState = GameState::Inventory;
                    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                }
                if (gInput.isPressed(InputAction::SwapWeapon) && player.combatStance) {
                    // combat: the other loadout (game/CombatKit.h)
                    player.inventory.swapWeapons();
                    player.kit.tidy(player.inventory);
                    const ItemStack& w = player.inventory.weapon();
                    say("loadout " + std::to_string(player.kit.setAt + 1) + ": " +
                        (w.empty() ? "empty" : gItems.get(w.itemID).displayName));
                } else if (gInput.isPressed(InputAction::SwapWeapon)) {
                    Inventory& inv = player.activeInventory();
                    inv.swapWeapons();
                    const ItemStack& w = inv.weapon();
                    say(std::string(inv.activeWeapon ? "weapon 2: " : "weapon 1: ") +
                        (w.empty() ? "empty" : gItems.get(w.itemID).displayName));
                }
            }

            // ` — open the console
            if (gInput.isPressed(InputAction::ToggleConsole)) {
                console.toggle();
                gState = GameState::Console;
                gConsoleLines.clear();
            }

            // Test Play building keys
            if (player.mode == GameMode::Dev) {
                if (gInput.isPressed(InputAction::Undo) && !(hands.hammerActive && build.mode == HammerMode::Plan)) dev.undo();   // (the Build tab has its own)
                if (gInput.isPressed(InputAction::Redo)) dev.redo();
                if (gInput.isPressed(InputAction::BrushBigger))
                    dev.setBrush(dev.brushRadius + 1.0f);
                if (gInput.isPressed(InputAction::BrushSmaller))
                    dev.setBrush(dev.brushRadius - 1.0f);
            }

            // F6 — hot reload blocks.toml and items.toml
            if (gInput.isPressed(InputAction::ReloadRegistry)) {
                gRegistry.load("data/registry/blocks.toml");
                sound::gMaterials.load("data/audio/materials.toml");
                sound::gMaterials.bind();
                gItems.load(gRegistry, "data/registry/items.toml");
                gClothing.load();
                gHairProfiles.load();
                gCrops.load();
                economy::gRules.load();
                gMovesets.load("data/registry/movesets.toml");
                gSpells.load();
                gGroundEffects.load();
    drops::gDropKinds.load();
                fishing::gFish.load();
                trade::gTraders.load();
                cooking::gRecipes.load();
                music::gMusic.loadStations();
                music::gMusic.loadBooks();
                gHeldModels.loadDir("data/models/held");
                gHeldModels.bump();
                gFactions.load("data/registry/factions.toml");
                gLoot.load("data/registry/loot.toml");
                gKits.load("data/registry/kits.toml");
                gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml"); gVillagers.load(); shifts::load(); dialogue::gDialogue.load(); gRoaming.load(); trails::gTable.load();
                realm::gDungeonKinds.load();
                encounterSky::rules.load();
                gAnims.load("data/animations", "data/animations/retarget.toml");
                gAnimMap.load("data/animations/anim_map.toml"); gAnimSets.load("data/animations/anim_map.toml", gAnimMap);
                gOutlineFx.load("data/registry/outline.toml");
                gParticles.load("data/registry/particles.toml");
                weaponFx.load(gParticles);
                elements.load(gParticles);
                decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
                biomecolors::table().load("data/registry/biomes.toml");   // the biomes' grass colours (render/BiomeColors.h; terrainlight::Map colours the world from them)
                gItems.addDecor(*decor::current());
                gStructures.load("data/registry/structures.toml"); gStructures.addDecorTrees(*decor::current()); gBlueprints.load(); gBuildPalettes.load();
                dropRenderer.clear();
                buildItemIcons();   // tools, weapons and gear drawn from their models (ui/ItemIcon.h)
                blockTable = BlockRenderTable::build(
                    gRegistry, gResourcePacks, gSettings.glassStyle == 1, gSettings.groundStyle == 1, gSettings.waterStyle == 2, gSettings.leafStyle == 2, gSettings.crownDetail == 1 ? 2 : 1, gSettings.trunkStyle == 1, dropCardLeaves(), gSettings.detailBlocks == 1);
                if (streamer)
                    streamer->setRenderTable(blockTable);
                props.setBlocks(blockTable); roofs.setBlocks(blockTable);
                dropWoodMeshes();
                if (streamer) streamer->setLightTable(lightTable(here));
                if (here->physics && here->world) here->physics->init(*here->world);
                say("blocks and items reloaded");
            }
            // F7 — hot reload the resource pack
            if (gInput.isPressed(InputAction::ReloadPack)) {
                gResourcePacks.load("data/resourcepacks");
                gDetailed.read = false;                       // (the building materials' patterns and colours too: detailed.toml)
                gRenderer->loadAtlas(
                    gResourcePacks.getAtlasPath().string(),
                    gResourcePacks.getTileSize(),
                    gResourcePacks.getAtlasCols());
                // Blocks may use different tiles now —
                // rebuild every mesh in the background
                blockTable = BlockRenderTable::build(
                    gRegistry, gResourcePacks, gSettings.glassStyle == 1, gSettings.groundStyle == 1, gSettings.waterStyle == 2, gSettings.leafStyle == 2, gSettings.crownDetail == 1 ? 2 : 1, gSettings.trunkStyle == 1, dropCardLeaves(), gSettings.detailBlocks == 1);
                if (streamer)
                    streamer->setRenderTable(blockTable);
                props.setBlocks(blockTable); roofs.setBlocks(blockTable);
                dropWoodMeshes();
                // Faces and swatches may have changed too
                loadCharacterArt();
                playerBody->setAppearance(player.appearance, hairMesh(), true, gearLooksOf(player.activeInventory()));
                std::cout << "Pack reloaded\n";
            }
        }

        // ── Keep the world streaming in ───────────────────
        // Runs while paused too, so chunks keep arriving
        // behind the pause menu. Costs well under a
        // millisecond: the heavy lifting is on other threads.
        if (here->world && streamer &&
            (gState != GameState::MainMenu || title.on)) {
            glm::ivec2 pc =
                here->world->worldToChunk(camera.position);
            {   // where you're heading (on foot, riding, the ATV): the chunks ahead load first
                // (world/StreamOrder.h); a jump of more than 64 voxels in a frame is a teleport
                static glm::vec2 lastPos(camera.position.x, camera.position.z), vel(0.0f);
                const glm::vec2 p(camera.position.x, camera.position.z);
                const float fdt = std::max(frameTime, 1e-3f);
                if (glm::length(p - lastPos) > 64.0f) vel = glm::vec2(0.0f);
                else vel = glm::mix(vel, (p - lastPos) / fdt, std::min(1.0f, fdt * 4.0f));
                lastPos = p;
                streamer->setMotion(p, vel);
                gStreamVel = vel;
            }
            streamer->update(pc.x, pc.y);
            {   // how the streaming keeps up, moving quickly: a line in the log every 5 seconds (the
                // window title has it all the time). Eddie, 2026-12-07: "things pop in as i approach"
                static float logT = 0.0f, worstGap = 1e9f;
                const float speed = glm::length(gStreamVel);
                if (speed > 30.0f) {
                    const WorldStreamer::Stats st = streamer->stats(glm::vec2(camera.position.x, camera.position.z), gStreamVel);
                    worstGap = std::min(worstGap, st.gapAhead);
                    logT += frameTime;
                    if (logT >= 5.0f) {
                        char line[256];      // (through std::cout: that's what logs/game.txt copies, app/Log.h)
                        std::snprintf(line, sizeof(line), "stream: %.0f vox/s, %d workers, a column's mesh %.0f ms, %d waiting, %d to upload, nearest unmeshed ahead %.1f chunks (worst %.1f; chunk distance %d)",
                                      speed, streamer->workerCount(), st.meshMs, st.waiting, st.uploads, st.gapAhead, worstGap, MESH_DISTANCE);
                        std::cout << line << std::endl;
                        logT = 0.0f; worstGap = 1e9f;
                    }
                } else { logT = 0.0f; worstGap = 1e9f; }
            }
            // the far sides of portals into other worlds, a little round
            // each far end (server/Worlds.h has those worlds running)
            if (!remote) {
                std::map<std::string, glm::vec3> want;
                for (const PortalLink& l : here->portals.links)
                    if (!l.b.world.empty() && l.b.world.rfind("srv:", 0) != 0 && glm::length(l.a.centre - player.position) < 260.0f) want[l.b.world] = l.b.centre;
                // the corruption's other side, round you (world/Corruption.h): the pocket from near its veil, the world it came from from in it
                if (const corruption::State& cs = here->corruption; (cs.pocket || cs.phase == corruption::Phase::Open) && !cs.world.empty()
                        && (cs.pocket || glm::length(glm::vec2(player.position.x - cs.centre.x, player.position.z - cs.centre.z)) < cs.radius + 200.0f))
                    want[cs.world] = cs.centre;                       // (the whole disc, round the pole: no pop-in as you cross)
                for (auto it = farStreamers.begin(); it != farStreamers.end();) {
                    GameSession* w = worlds.get(it->first);
                    if (it->first.rfind("srv:", 0) == 0) { ++it; continue; }       // (another game's server, watched: tickWalk's)
                    if (!want.count(it->first) || !w || !w->world) { if (w) worlds.setStreamed(w, false); it = farStreamers.erase(it); }
                    else ++it;
                }
                for (auto& [name, at] : want) {
                    GameSession* w = worlds.get(name);
                    if (!w || !w->world || w == here) continue;
                    auto& fs = farStreamers[name];
                    if (!fs) {
                        fs = std::make_unique<WorldStreamer>(*w->world, w->chunkSource(), blockTable, lightTable(w), 2);
                        fs->meshRadius = FAR_MESH_RADIUS;
                        const TerrainGenerator* g = w->gen.get();
                        fs->flowAt = [g](int x, int z) { return g->flowAt(x, z); };
                        fs->treesAt = [g](int cx, int cz) { auto t = std::make_shared<trees::Places>(); g->treesNear(cx * VOXEL_DIM - 2, cz * VOXEL_DIM - 2, cx * VOXEL_DIM + VOXEL_DIM + 1, cz * VOXEL_DIM + VOXEL_DIM + 1, *t); return std::shared_ptr<const trees::Places>(t); };
                        worlds.setStreamed(w, true);
                    }
                    fs->meshRadius = name == here->corruption.world
                        ? (int)std::ceil((here->corruption.radius + here->corruption.rim) / (float)VOXEL_DIM) + 1 : FAR_MESH_RADIUS;
                    glm::ivec2 c = w->world->worldToChunk(at);
                    fs->update(c.x, c.y);
                }
                tickWalk(frameTime);                 // (a way onto another game's server: game/Portals.h's menu)
            } else {
                tickHomeWalk(frameTime);             // (a way home from this server's gate)
                // on a server: the far sides of its portals, watched
                std::map<std::string, glm::vec3> want;           // the server's world name → the far end
                for (const PortalLink& l : here->portals.links)
                    if (l.b.world.rfind("srv:", 0) == 0 && glm::length(l.a.centre - player.position) < 260.0f) want[l.b.world.substr(4)] = l.b.centre;
                // the corruption's other side (its pocket near the veil; in it, the world it came from): watched, so the
                // server's crossing swaps the two connections and nothing loads (RealmServer::moved)
                if (const corruption::State& cs = here->corruption; (cs.pocket || cs.phase == corruption::Phase::Open) && !cs.world.empty()
                        && (cs.pocket || glm::length(glm::vec2(player.position.x - cs.centre.x, player.position.z - cs.centre.z)) < cs.radius + 200.0f))
                    want[cs.world] = cs.centre;
                for (auto it = watches.begin(); it != watches.end();) {
                    if (!want.count(it->first) || (it->second->cw && it->second->cw->state != ClientWorld::State::Connecting &&
                                                   it->second->cw->state != ClientWorld::State::Joined)) {
                        std::string n = it->first; ++it; dropWatch(n);
                    } else ++it;
                }
                const float ticks = frameTime / PHYSICS_STEP;
                for (auto& [world, at] : want) {
                    auto& wp = watches[world];
                    if (!wp) {
                        std::string h; int port;
                        net::splitAddress(joinedAddress, h, port);
                        auto conn = net::enetConnect(h, port);
                        if (!conn) continue;
                        wp = std::make_unique<Watch>();
                        wp->s = worlds.addRemote("srv:" + world);
                        wp->cw = std::make_unique<ClientWorld>(conn, "servercache", &player, wp->s);   // (yours if you go through: Swap)
                        wp->cw->watch(joinedName, world, at);
                    }
                    Watch& W = *wp;
                    if (W.building) { W.cw->keepAlive(); continue; }
                    if (W.worker.joinable()) W.worker.join();
                    W.cw->receive();
                    if (W.cw->needsGenerator()) {
                        W.building = true;
                        ClientWorld* cw = W.cw.get();
                        std::atomic<bool>* b = &W.building;
                        W.worker = std::thread([cw, b] { cw->buildGenerator(); *b = false; });
                        continue;
                    }
                    if (!W.s->world) continue;
                    W.cw->advance(ticks);
                    W.s->sim.day.time = W.cw->clockTime;       // (its sky, seen through the portal)
                    const std::string local = "srv:" + world;
                    auto& fs = farStreamers[local];
                    if (!fs) {
                        // the whole world round the far end, as if you were there (it
                        // becomes your streamer when you walk through: nothing to pop in)
                        fs = std::make_unique<WorldStreamer>(*W.s->world, W.cw->chunkSource(), blockTable, lightTable(W.s));
                        serversColumns(*fs, W.cw.get());
                        const TerrainGenerator* g = W.s->gen.get();
                        fs->flowAt = [g](int x, int z) { return g->flowAt(x, z); };
                        fs->treesAt = [g](int cx, int cz) { auto t = std::make_shared<trees::Places>(); g->treesNear(cx * VOXEL_DIM - 2, cz * VOXEL_DIM - 2, cx * VOXEL_DIM + VOXEL_DIM + 1, cz * VOXEL_DIM + VOXEL_DIM + 1, *t); return std::shared_ptr<const trees::Places>(t); };
                    }
                    if (world == here->corruption.world)            // (the whole disc: no pop-in as you cross)
                        fs->meshRadius = (int)std::ceil((here->corruption.radius + here->corruption.rim) / (float)VOXEL_DIM) + 1;
                    glm::ivec2 c = W.s->world->worldToChunk(at);
                    fs->update(c.x, c.y);
                    syncPuppetsOf(*W.cw, *W.s, frameTime);
                }
            }
            // View distances from the settings (they can change
            // while the game runs: the streamer and the far view
            // simply adjust)
            MESH_DISTANCE = gSettings.chunkDistanceInt();
            // the first-person eyes follow the character's height
            Human::eyeStand = player.appearance.heightVoxels - 1.0f;
            {
                float farVox = gSettings.renderAll() ? 0.0f : gSettings.renderDistance * VOXEL_DIM;
                if (farView) farView->setMaxDistance(farVox);
                if (skyFar) skyFar->setMaxDistance(farVox);
                // a short render distance thickens the fog so
                // the land fades out instead of ending in a line
                OpenGLRenderer::fogDensity = farVox > 0.0f
                    ? std::max(OpenGLRenderer::FOG_DENSITY, 2.6f / farVox)
                    : OpenGLRenderer::FOG_DENSITY;
            }
            if (farView) farView->update(camera.position);
            if (skyFar) { skyFar->setMode(gSettings.skyFarView); skyFar->setSmooth(gSettings.skyFarShape == 1); skyFar->update(camera.position); }

            // Big edits are spread over frames: a few
            // milliseconds of them per frame
            here->updateEdits(4.0f);
            // spells' ice set down, and melted when its time is up
            // (a server does this for its own world)
            if (!remote) here->tickWorld(dt);
            else here->sim.takeLandings();

            // Autosave every few minutes (Settings → Auto save);
            // dev worlds only save when asked
            if (!title.on) autosaveTimer += frameTime;
            if (autosaveTimer >= AUTOSAVE_SECONDS) {
                if (gSettings.autosave && !here->info.isDevWorld() && !remote) saveWorld();
                else autosaveTimer = 0.0f;
            }
        }

        lastFrameDraws = gRenderer->getDrawCalls();
        lastFrameVerts = gRenderer->getVertexCount();
        if (auto* gl = dynamic_cast<OpenGLRenderer*>(gRenderer.get())) { lastFrameSkipped = gl->getFacesSkipped(); lastFrameHidden = gl->occludedLastFrame(); }
        portalSectionDrawsShown = portalSectionDraws;
        portalSectionDraws = 0;
        gRenderer->beginFrame();
        gpuTimers.beginFrame(gDebug.on);

        // ══════════════════════════════════════════════════
        // STATE MACHINE
        // ══════════════════════════════════════════════════
        if (gState == GameState::MainMenu) {

            UIRenderer* ui = gRenderer->getUIRenderer();
            if (title.want) { title.want = false; openLast(); }
            mainMenu.setScene(title.on);
            if (title.on) {
                titleOver(!scriptOver.empty() ? scriptOver : mainMenu.choosing() ? mainMenu.hoveredCharacter() : std::string());
                titleFrame(dt);
                drawWorld();
                titleShade();
            }
            if (title.on && title.play) { if (title.ready) titlePlay(); }     // (one that wasn't here: only the wait, no menu)
            else {
            ScreenResult r = mainMenu.update(*ui, dt);
            // off somewhere else: the scene's world closed first
            if (r == ScreenResult::NewWorld || r == ScreenResult::LoadWorld || r == ScreenResult::PlayCharacterAt || r == ScreenResult::JoinCharacter || r == ScreenResult::JoinServer) closeTitle();
            // the character's Join page: a server's worlds asked for (Msg::WorldList), its answer listed
            if (std::string a = mainMenu.takeListRequest(); !a.empty()) {
                std::string h; int port;
                net::splitAddress(a, h, port);
                menuLister.reset();
                if (auto conn = net::enetConnect(h, port)) {
                    menuLister = std::make_unique<ClientWorld>(conn);
                    std::string n = mainMenu.getCharacter(); for (char& ch : n) if (ch == ' ') ch = '_';
                    menuLister->askWorlds(n.empty() ? std::string("someone") : n);
                    menuListAddr = a; menuListWait = 0.0f;
                } else mainMenu.setServerWorlds(a, {}, "couldn't find " + a);
            }
            if (menuLister) {
                menuLister->receive();
                menuListWait += dt;
                if (menuLister->listed) { mainMenu.setServerWorlds(menuListAddr, serverworlds::parse(menuLister->worldList), ""); serverworlds::remember(menuListAddr); menuLister.reset(); }
                else if (menuLister->state == ClientWorld::State::Refused || menuLister->state == ClientWorld::State::Closed || menuListWait > 8.0f) {
                    const std::string why = menuLister->state == ClientWorld::State::Refused ? menuLister->refusedWhy : "no answer";
                    mainMenu.setServerWorlds(menuListAddr, {}, "couldn't reach " + menuListAddr + ": " + why);
                    menuLister.reset();
                }
            }

            if (menuBack() && !mainMenu.goBack() && gInput.isPressed(InputAction::Pause)) glfwSetWindowShouldClose(window, true);   // (Esc: a page back; on the start menu, out)
            if (r == ScreenResult::NewWorld || r == ScreenResult::LoadWorld) {
                playingAs = mainMenu.getPlayAs();                     // (World Generator's "Play as": one of yours, or the world's own)
                if (!playingAs.empty()) characters::remember(playingAs);
            }
            if (r == ScreenResult::NewCharacter) openCreator();
            if (r == ScreenResult::PlayCharacter) {
                playAsIs(mainMenu.getCharacter());
            } else if (r == ScreenResult::PlayCharacterAt) {
                // one of its home worlds: its island, then through the gate's trip to the instance (a loading fade)
                playCharacter(mainMenu.getCharacter(), false);
                const std::string key = mainMenu.getHomeKey();
                if (key != realm::Realm::MAIN && portals.realm.find(key)) portals.travelTo(key);
            } else if (r == ScreenResult::JoinCharacter) {
                // a server's world, as the character (taken as it comes there), out of that world's gate
                menuLister.reset();
                playingAs = mainMenu.getCharacter();
                characters::remember(playingAs);
                std::string name = playingAs;
                for (char& ch : name) if (ch == ' ') ch = '_';
                const std::string home = characters::homeWorld(playingAs);
                const bool hasHome = std::filesystem::exists(std::string(WorldSaveManager::rootFor(false)) + "/" + home + "/world.vxrp");
                carrying = true;
                serverHome = hasHome ? home : std::string(); serverHomeDev = false;
                const std::string why = joinServer(mainMenu.getJoinWorldAddress(), name, characters::load(playingAs), mainMenu.getJoinWorld());
                if (!why.empty()) { carrying = false; serverHome.clear(); playingAs.clear(); title.want = true; mainMenu.showCharJoinError(why); }
                else if (hasHome) homeRealm.load(home, false);
            } else if (r == ScreenResult::NewWorld && !mainMenu.getNewWorldCopyOf().empty()) {
                // a copy of a dev world, under the new name (in the
                // folder chosen), opened like a saved world
                bool dev = mainMenu.getNewWorldDev();
                std::string name = WorldSaveManager::uniqueName(dev, mainMenu.getNewWorldName());
                std::string why;
                if (WorldSaveManager::copyWorld(true, mainMenu.getNewWorldCopyOf(), dev, name, why))
                    enterWorld(false, name, 0, GameMode::Survival, WorldType::Classic, 0,
                               -1, TerrainStyle::GuidedRivers, WorldGenParams(), FlatOptions(), dev);
                else
                    std::cerr << "Copying dev world failed: " << why << "\n";
            } else if (r == ScreenResult::NewWorld) {
                newLandPlants = mainMenu.getNewWorldLandPlants();            // the Extras row's Plants
                enterWorld(true,
                           mainMenu.getNewWorldName(),
                           mainMenu.getNewWorldSeed(),
                           mainMenu.getNewWorldMode(),
                           mainMenu.getNewWorldType(),
                           mainMenu.getNewWorldSize(),
                           mainMenu.getNewWorldBiome(),
                           mainMenu.getNewWorldTerrain(),
                           mainMenu.getNewWorldParams(),
                           mainMenu.getNewWorldFlat(),
                           mainMenu.getNewWorldDev());
                pendingKit = mainMenu.getNewWorldKit();   // laid out once the ground under you is there
                pendingVillage = mainMenu.getNewWorldVillage();
                // the Enemies row: roaming spawns on or off for this world
                here->info.setRoamingSpawns(mainMenu.getNewWorldRoaming());
                here->info.setSpawnPortal(mainMenu.getNewWorldPortal());     // the Portal row
                here->sim.roaming.enabled = mainMenu.getNewWorldRoaming();
            } else if (r == ScreenResult::LoadWorld) {
                // Seed and mode come from the save file
                enterWorld(false,
                           mainMenu.getLoadWorldName(), 0,
                           GameMode::Survival,
                           WorldType::Classic, 0,
                           -1, TerrainStyle::GuidedRivers, WorldGenParams(), FlatOptions(),
                           mainMenu.getLoadWorldDev());
            } else if (r == ScreenResult::JoinServer) {
                // World Generator's Join Server: the server's own player of that name (a character goes
                // to a server through its island's gate)
                playingAs.clear();
                carrying = false;
                std::string why = joinServer(mainMenu.getJoinAddress(), mainMenu.getJoinName());
                if (!why.empty()) { title.want = true; mainMenu.showJoinError(why); }
            } else if (r == ScreenResult::Quit) {
                glfwSetWindowShouldClose(window, true);
            }
            }

        } else if (gState == GameState::Playing && travelRejoin) {
            // ── Through a portal into another of the server's worlds:
            //    join again there (ClientWorld::travel) ──────────
            travelRejoin = false;
            std::string why = joinServer(joinedAddress, joinedName);
            if (!why.empty()) dropToMenu(why);
        } else if (gState == GameState::Playing) {

            // ── A trip through a gate (game/Portals.h): dark, the far
            //    world opened with the same player, light again once the
            //    ground there is in
            if (!remote && !portals.serverTrip.empty() && fadePhase == 0) serverTripGo();   // (a gate onto a server)
            if (!remote && portals.travel.pending && fadePhase == 0) { fadePhase = 1; portals.menuOpen = false; }
            if (fadePhase == 1) {
                fade = std::min(1.0f, fade + dt / 0.35f);
                if (fade >= 1.0f) {
                    tripNow();
                    fadePhase = 2; fadeHold = 0.0f;
                }
            } else if (fadePhase == 2) {
                fadeHold += dt;
                bool ready = here->world && here->world->isColumnLoaded((int)std::floor(player.position.x), (int)std::floor(player.position.z));
                if (ready || fadeHold > 8.0f) fade = std::max(0.0f, fade - dt / 0.5f);
                if (fade <= 0.0f) fadePhase = 0;
            }
            hud.travelFade = fade;

            camera.sensitivity = gSettings.mouseSensitivity;
            glm::vec2 mouseDelta = gInput.getMouseDelta();
            // the controller's right stick turns the camera the same way
            // (and flicks to the next target while locked on)
            mouseDelta += gInput.padLook(dt) / std::max(0.01f, camera.sensitivity);     // degrees → mouse pixels

            // What this player's mode allows. Every mode
            // with a body shares the same physics path;
            // only the free camera is different.
            GameModeRules rules = player.rules();
            // on a server the world is changed by asking the server:
            // hands.remote sends each change as a request (game/WorldActions.h)

            if (!rules.hasBody) {
                // Free fly camera — no physics, no collision
                camera.processMouse(
                    mouseDelta.x, mouseDelta.y);

                float speed = 30.0f;
                if (gInput.isHeld(InputAction::Sprint))
                    speed = 80.0f;

                glm::vec3 right = glm::normalize(
                    glm::cross(camera.front, camera.up));

                if (gInput.isHeld(InputAction::MoveForward))
                    camera.position +=
                        camera.front * speed * dt;
                if (gInput.isHeld(InputAction::MoveBackward))
                    camera.position -=
                        camera.front * speed * dt;
                if (gInput.isHeld(InputAction::StrafeLeft))
                    camera.position -= right * speed * dt;
                if (gInput.isHeld(InputAction::StrafeRight))
                    camera.position += right * speed * dt;
                if (gInput.isHeld(InputAction::Jump))
                    camera.position +=
                        camera.up * speed * dt;
                if (gInput.isHeld(InputAction::Crouch))
                    camera.position -=
                        camera.up * speed * dt;

                // Keep the body under the camera, so
                // switching to test play starts from here
                player.position = camera.position -
                    glm::vec3(0.0f, Human::eyeStand, 0.0f);

            } else {
                // ── A body in the world (Test Play,
                //    Survival, and Survival's combat stance) ─
                // TAB: lock onto the enemy nearest the middle of
                // the view, or let go (game/LockOn.h)
                auto hostileToMe = [&](const Npc& n) { return here->sim.hostile(n, player); };
                if (gInput.isPressed(InputAction::LockOn)) {
                    if (lockOn) { lockOn.clear(); }
                    else if (Npc* t = LockOn::pick(here->sim.npcs().all(), camera.position, camera.front, hostileToMe)) {
                        lockOn.target = t->uuid;
                        lockOn.lostFor = 0.0f;
                    }
                }
                Npc* locked = lockOn ? here->sim.npcs().find(lockOn.target) : nullptr;
                if (lockOn && (!locked || locked->dead() || player.dead() ||
                               glm::length(locked->position - player.position) > LockOn::BREAK_RANGE)) {
                    lockOn.clear(); locked = nullptr;
                }
                if (locked) {
                    // out of sight too long: let go
                    glm::vec3 aim = LockOn::aimPoint(*locked);
                    bool seen = here->sim.clearLine(player.position + glm::vec3(0.0f, player.eyeHeight, 0.0f), aim);
                    lockOn.lostFor = seen ? 0.0f : lockOn.lostFor + dt;
                    if (lockOn.lostFor > LockOn::LOST_TIME) { lockOn.clear(); locked = nullptr; }
                }
                if (locked) {
                    // sideways mouse switches targets; the camera turns onto it
                    int side = lockOn.flicked(mouseDelta.x, dt);
                    if (side) {
                        if (Npc* n = LockOn::pick(here->sim.npcs().all(), camera.position, camera.front, hostileToMe,
                                                  locked->uuid, side, locked->position)) { lockOn.target = n->uuid; locked = n; }
                    }
                    camera.processMouse(0.0f, mouseDelta.y);
                    float want = LockOn::yawTo(player.position, locked->position);
                    camera.setLook(LockOn::turnToward(camera.yaw, want, dt), camera.pitch);
                } else if (rod.reeling()) {
                    // the reel window takes the mouse: it steers the arc
                    reelMouse += gInput.getMouseDelta() * 0.04f;
                    if (glm::length(reelMouse) > 1.0f) reelMouse = glm::normalize(reelMouse);
                } else {
                    camera.processMouse(
                        mouseDelta.x, mouseDelta.y);
                }

                // 1. Keyboard → what the player wants to do.
                //    Which buttons do what depends on the
                //    mode and stance (see PlayerController).
                controller.slotKeysBlocked =
                    PlayerInteraction::blocksToolbarKeys(dev) || talkingTo != 0 || portals.menuOpen;   // (talking: the hotbar stays put)
                controller.wheelBlocked = buildCam.on;
                controller.readInput(player, camera, dt);
                if (scriptRideFrames > 0 && player.riding) {
                    scriptRideFrames--;
                    controller.intent.rideGas = scriptRide.rideGas; controller.intent.rideSteer = scriptRide.rideSteer;
                    controller.intent.rideLean = scriptRide.rideLean; controller.intent.rideHop = scriptRide.rideHop;
                }
                // riding: the camera swings round behind the ATV (look about freely; it drifts back)
                if (player.riding)
                    if (Atv* ra = here->sim.atvById(player.riding)) {
                        float want = glm::degrees(ra->heading), d = std::fmod(want - camera.yaw + 540.0f, 360.0f) - 180.0f;
                        if (std::fabs(ra->speed()) > 8.0f) camera.setLook(camera.yaw + d * (1.0f - std::exp(-2.2f * dt)), camera.pitch);
                    }
                // the build camera: on / off (B, the hammer in the Build tab);
                // while on, the keys move it and the body stands still
                {
                    const bool planHammer = hands.hammerActive && build.mode == HammerMode::Plan;
                    if (planHammer && gInput.isPressed(InputAction::BuildCamera)) {
                        buildCam.on = !buildCam.on;
                        if (buildCam.on) { buildCam.focus = player.position; camera.setLook(camera.yaw, -50.0f); }
                        say(buildCam.on ? "build camera: WASD moves, the wheel zooms, B back" : "build camera off");
                    }
                    if (!planHammer || !rules.hasBody) buildCam.on = false;
                    if (buildCam.on) {
                        float yaw = glm::radians(camera.yaw);
                        glm::vec3 fwd(std::cos(yaw), 0.0f, std::sin(yaw)), right(-fwd.z, 0.0f, fwd.x);
                        glm::vec3 mv(0.0f);
                        if (gInput.isHeld(InputAction::MoveForward)) mv += fwd;
                        if (gInput.isHeld(InputAction::MoveBackward)) mv -= fwd;
                        if (gInput.isHeld(InputAction::StrafeRight)) mv += right;
                        if (gInput.isHeld(InputAction::StrafeLeft)) mv -= right;
                        if (glm::length(mv) > 0.0f) buildCam.focus += glm::normalize(mv) * (buildCam.dist * 0.9f + 20.0f) * dt;
                        float wheel = gInput.getScrollDelta();
                        buildCam.dist = std::clamp(buildCam.dist * (1.0f - 0.12f * wheel), 20.0f, 260.0f);
                        if (here->world) {
                            int gy = terrain::groundLevel(*here->world, (int)std::floor(buildCam.focus.x), (int)std::floor(buildCam.focus.z),
                                                          (int)buildCam.focus.y + 60, 160);
                            if (gy > 0) buildCam.focus.y += ((float)gy - buildCam.focus.y) * std::min(1.0f, dt * 6.0f);
                        }
                        bool fly = controller.intent.fly;
                        controller.intent = HumanIntent();
                        controller.intent.fly = fly;
                        if (gInput.isPressed(InputAction::BuildView)) {
                            build.planView = (build.planView + 1) % 3;
                            static const char* VW[] = { "build camera: everything", "build camera: walls up (the levels over hidden)", "build camera: walls down" };
                            say(VW[build.planView]);
                        }
                    }
                    // the cutaway: each building near the camera cut off over the
                    // level you build on (walls down: just over its floor), so
                    // you see into it. The chunks are meshed with those boxes as air
                    std::vector<MeshCut> cuts;
                    std::unordered_map<uint32_t, int> roofCut;
                    if (buildCam.on && build.planView > 0 && here->plans) {
                        const int lv = build.planLevel;
                        for (const plan::Plan& p : here->plans->all()) {
                            glm::ivec2 lo, hi;
                            p.bounds(lo, hi, 2);
                            glm::vec2 c = glm::vec2(p.origin.x + (lo.x + hi.x) * 0.5f, p.origin.z + (lo.y + hi.y) * 0.5f);
                            if (glm::distance(c, glm::vec2(buildCam.focus.x, buildCam.focus.z)) > 300.0f) continue;
                            // (walls up: 2 under their tops, where a roof's slab sits on them)
                            const int cutY = p.levelY(lv) + (build.planView == 2 ? 3 : p.levelHeight(lv) - 2);
                            const int top = std::max(p.topY(), p.levelY(p.levelCount())) + 12;
                            if (cutY > top) continue;
                            MeshCut m;
                            m.lo = glm::ivec3(p.origin.x + lo.x, cutY, p.origin.z + lo.y);
                            m.hi = glm::ivec3(p.origin.x + hi.x, top, p.origin.z + hi.y);
                            cuts.push_back(m);
                            roofCut[p.id] = cutY;
                            // walls up: the eaves of its roofs hang down past the walls' tops (outside them)
                            if (build.planView == 1)
                                for (const plan::Roof& rf : p.roofs) {
                                    if (rf.level != lv) continue;
                                    const glm::ivec2 rl = rf.lo(), rh = rf.hi();
                                    // (down to the lowest of the eaves' slab, at its corners)
                                    const std::vector<glm::vec3> F = rf.facets();
                                    float tmin = 0.0f;
                                    for (glm::ivec2 c : { rl, rh, glm::ivec2(rl.x, rh.y), glm::ivec2(rh.x, rl.y) }) {
                                        glm::vec2 q = glm::vec2(c) + glm::vec2(c.x <= rl.x ? -rf.overhang : rf.overhang, c.y <= rl.y ? -rf.overhang : rf.overhang);
                                        tmin = std::min(tmin, plan::Roof::at(F, q));
                                    }
                                    const int ov = rf.overhang + 1, y1 = cutY - 1;
                                    const int y0 = p.levelY(lv) + p.roofBase(rf) + (int)std::floor(tmin) - rf.thick - 1;
                                    const glm::ivec3 o(p.origin.x, 0, p.origin.z);
                                    auto strip = [&](int x0, int z0, int x1, int z1) {
                                        if (x0 > x1 || z0 > z1) return;
                                        MeshCut sc; sc.lo = o + glm::ivec3(x0, y0, z0); sc.hi = o + glm::ivec3(x1, y1, z1);
                                        cuts.push_back(sc);
                                    };
                                    strip(rl.x - ov, rl.y - ov, rl.x - 1, rh.y + ov);
                                    strip(rh.x + 1, rl.y - ov, rh.x + ov, rh.y + ov);
                                    strip(rl.x, rl.y - ov, rh.x, rl.y - 1);
                                    strip(rl.x, rh.y + 1, rh.x, rh.y + ov);
                                }
                        }
                    }
                    if (streamer) streamer->setCuts(cuts);
                    build.planCutActive = buildCam.on && build.planView > 0;
                    roofs.cuts = roofCut;
                }
                // talking: standing still, hands down (keys and mouse too)
                if (talkingTo || portals.menuOpen || fadePhase != 0 || rod.reeling()) { bool fly = controller.intent.fly; controller.intent = HumanIntent(); controller.intent.fly = fly; }
                // the grapple (game/Grapple.h): equipped like a spellbook (an
                // ability slot, a quick option, the off hand: CombatKit);
                // while one's ready, the aim assist marks what it would
                // catch near where you look, and its button throws it
                // there. The simulation checks the throw (Simulation::grappleOk)
                if (scriptGrapple) { controller.grappleWanted = true; scriptGrapple = false; }
                if (scriptGrappleHold > 0) { controller.intent.grappleHeld = true; scriptGrappleHold--; }
                player.refreshGrapple();
                {
                    grapple::Target was = grappleAim;
                    grappleAim = grapple::Target();
                    grappleButton.clear();
                    bool ready = controller.grappleWanted || controller.intent.grappleHeld;
                    if (!player.combatStance && player.activeInventory().heldDef().grappleRange > 0.0f) {
                        ready = true; grappleButton = "{use_left}";        // held from the hotbar, out of combat
                    } else if (player.mode == GameMode::Survival) {
                        int b = -1;
                        if (player.kit.grappleReady(player.combatStance, &b)) {
                            ready = true;
                            static const char* XYB[3] = { "{use_slot_x}", "{use_slot_y}", "{use_slot_b}" };
                            std::string quick = "{toolbar_slot_" + std::to_string(b - 3) + "}";   // (the pad's shows the Start combo itself)
                            grappleButton = b < 3 ? XYB[b] : b == 3 ? "{block}" : gInput.padLastUsed() ? quick : "{quick_layer}+" + quick;
                        }
                    }
                    if (here->world.get() != grapplePointsIn) { grapplePoints.clear(); grapplePointsIn = here->world.get(); }
                    if (ready && player.rules().hasBody && player.grappleReach > 0.0f && here->world && !player.dead()) {
                        std::vector<grapple::Candidate> bodies;
                        for (auto& n : here->sim.npcs().all()) {
                            if (n->dead() || n->uuid == player.uuid || !here->sim.hostile(*n, player)) continue;
                            if (glm::length(n->position - player.position) > player.grappleReach + 30.0f) continue;
                            grapple::Candidate c;
                            c.id = n->uuid; c.point = grappleAnchor(*n);
                            c.radius = std::max(n->hitRadius, 2.0f);
                            c.swingable = n->type && n->type->grapplePoint;
                            bodies.push_back(c);
                        }
                        glm::vec3 hand = grapple::hand(player);
                        grapplePoints.update(*here->world, hand, player.grappleReach, frameDt);
                        grapple::Aim a;
                        a.eye = camera.position; a.dir = glm::normalize(camera.front);
                        a.hand = hand; a.reach = player.grappleReach; a.prev = &was;
                        grappleAim = grapple::aim(*here->world, a, grapplePoints.points, bodies);
                    }
                }
                if (controller.grappleWanted) {
                    controller.grappleWanted = false;
                    if (grappleAim.ok && !talkingTo && fadePhase == 0) {
                        controller.intent.grapple = true;
                        controller.intent.grappleAt = grappleAim.at;
                        controller.intent.grappleOn = grappleAim.on;
                        controller.intent.grappleSwing = grappleAim.swingable;
                    }
                }
                if (!scriptWatch.empty()) {
                    const Npc* see = nullptr; float d = 1e9f;
                    for (auto& n : here->sim.npcs().all()) if (n->typeId == scriptWatch) { const float e = glm::length(n->position - camera.position); if (e < d) { d = e; see = n.get(); } }
                    if (see) { const glm::vec3 to = see->position + glm::vec3(0, 4, 0) - camera.position; camera.setLook(glm::degrees(std::atan2(to.z, to.x)), glm::degrees(std::atan2(to.y, glm::length(glm::vec2(to.x, to.z))))); }
                }
                if (scriptAttack) {                    // a test script's attack press (VOXELRPG_SCRIPT attack)
                    if (scriptAttack == 2) controller.intent.attackHeavy = true; else controller.intent.attackLight = true;
                    scriptAttack = 0;
                }
                if (scriptDodge) {
                    glm::vec2 f(camera.front.x, camera.front.z);
                    if (glm::length(f) > 1e-3f) {
                        f = glm::normalize(f);
                        if (std::abs(scriptDodge) == 2) f = glm::vec2(-f.y, f.x);
                        controller.intent.move = scriptDodge < 0 ? -f : f;
                        controller.intent.dodge = true;
                    }
                    scriptDodge = 0;
                } else if (scriptWalk > 0) {                  // a test script walking (VOXELRPG_SCRIPT walk)
                    scriptWalk--;
                    glm::vec2 f(camera.front.x, camera.front.z);
                    if (glm::length(f) > 1e-3f) controller.intent.move = glm::normalize(f);
                }
                if (scriptFloat) controller.intent.jumpHeld = true;
                if (scriptBook) { controller.intent.useItem = scriptBook; scriptBook = 0; }
                if (scriptBookHold > 0) { controller.intent.castHeld = true; scriptBookHold--; }

                // 2. The simulation, in fixed 1/60 s ticks. A
                //    fast frame may run none, a slow one several.
                //    This player's intent goes in like any other
                //    player's would over the network.
                physicsTime = std::min(physicsTime + dt, 0.25f);
                // the spawner structures placed in the world, for the
                // simulation to run (sim/Spawners.h)
                if (!remote) here->syncSpawners();
                // portals (game/Portals.h): the gates, the instances' clocks
                if (!remote) portals.syncGates([&](const std::string& n) { return worlds.get(n); });   // gates: seamless when both worlds are up
                if (!remote && fadePhase == 0 && portals.realm.loaded()) tickCorruptionHere(dt);   // (world/Corruption.h)
                else if (remote) tickCorruptionRemote(dt);
                if (!remote && fadePhase == 0) portals.tick(dt, *here, player, here->info.getSpawnPortal(), say);
                // the far side of a gate you're near: open and loading
                // before you step through (server/Worlds.h)
                if (!remote && fadePhase == 0)
                    for (const auto& w : portals.wanted(*here, player.position))
                        if (GameSession* s = worlds.open(w.world, portals.realm.dev)) {
                            glm::vec3 at = w.point;
                            if (w.entry) {
                                if (const dungeon::Run* r = s->dungeon(); r && r->hasEntryGate()) at = r->entryGate().arrival();
                                else if (Gate tg; portals.tripGate(*s, tg)) at = tg.arrival();        // (a trip world: its gate home)
                            }
                            worlds.watch(s->name(), at);
                        }
                // the world's village sites, built when a player first comes near
                if (!remote) here->tickVillages({ player.position }, [&](const std::string& s) { say("a village: " + s); });
                if (!remote) here->tickFarms(dt);                           // farms: a new day's growth, crops drawn
                if (!remote) here->tickSky({ player.position }, [&](const std::string& s) { say(s); });
                if (!remote) here->tickStarter();
                if (!remote) here->tickValley({ player.position });         // the River Valley's bonfires and camps
                if (!remote)
                    for (const auto& fx : here->tickDungeon({ &player }, dt)) {      // a Dungeon world's markers coming alive
                        if (!fx.particle.empty()) gParticles.burst(fx.particle, fx.at, glm::vec3(0, 1, 0), 1.0f, fx.size, fx.size);
                        if (!fx.line.empty()) say(fx.line);
                    }
                int stepsRun = 0;
                while (physicsTime >= PHYSICS_STEP) {
                    controller.beforeTick(player);
                    if (remote) remoteTick(controller.intent);
                    else {
                        player.aimPitch = aimPitchOf(player, camera);
                        here->sim.setIntent(player.uuid, controller.intent);
                        { const auto t0 = std::chrono::steady_clock::now(); here->sim.step(PHYSICS_STEP); tSimMs += msSince(t0); }
                        // through a portal into another world: you (the
                        // focus follows) or an NPC after you
                        for (const Simulation::Transfer& t : here->sim.takeTransfers()) {
                            if (t.world.rfind("srv:", 0) == 0) {     // (our gate onto another game's server: only we go through)
                                if (t.id == player.uuid) crossIntoServer(t);
                                continue;
                            }
                            GameSession* to = worlds.get(t.world);
                            if (!to || !to->world) continue;
                            if (t.id == player.uuid) { if (Worlds::transfer(*here, *to, t)) switchFocus(to); }
                            else Worlds::transfer(*here, *to, t);
                        }
                    }
                    controller.afterTick(player);
                    physicsTime -= PHYSICS_STEP;
                    stepsRun++;
                }
                // through a portal: the view turns with you
                if (controller.portalTurnDeg != 0.0f) {
                    camera.setLook(camera.yaw + controller.portalTurnDeg, camera.pitch);
                    controller.portalTurnDeg = 0.0f;
                }
                // every other world open runs too (server/Worlds.h): the
                // one you came from, the one past a gate you're near
                if (!playingAs.empty()) for (GameSession* s : worlds.all()) s->keepPeace(portals.realm.main.rfind("home-", 0) == 0);    // no enemies on a character's safe islands (in a World Generator world, its Enemies row's say goes)
                if (!remote || homeWalk.active()) worlds.tick(dt, stepsRun, PHYSICS_STEP);   // (on a server: only our own world behind its gate)

                // 3. What happened, as it concerns this player
                //    (on a server: what the server says happened)
                gOutlineFx.update(frameDt);
                // particles: dust from bodies moving, then everything moves on
                if (streamer) gParticles.lightAt = [&](glm::vec3 p) {
                    uint16_t L = streamer->lightAt(p.x, p.y, p.z);
                    int lit = std::max({ light::skyOf(L), light::rOf(L), light::gOf(L), light::bOf(L) });
                    return std::clamp(lit / 15.0f, 0.0f, 1.0f);
                };
                gParticles.watch(here->sim.bodies(), frameDt);
                if (gSettings.particles > 0 && here->structs) {    // structures that spray (a fountain's jet: structures.toml spray)
                    static float sprayClock = 0.0f;
                    static uint64_t sprayRev = ~0ull;
                    static const void* sprayOf = nullptr;
                    static std::vector<std::pair<glm::vec3, std::string>> sprays;
                    if (sprayOf != here->structs.get() || sprayRev != here->structs->revision()) {
                        sprayOf = here->structs.get(); sprayRev = here->structs->revision();
                        sprays.clear();
                        here->structs->forEachInstance([&](const StructureInstance& si) {
                            if (const StructureType* t = gStructures.get(si.type); t && !t->spray.empty())
                                sprays.push_back({ glm::vec3(si.origin) + glm::vec3(0.5f) + t->sprayAt, t->spray });
                        });
                    }
                    sprayClock += frameDt;
                    if (sprayClock >= 0.05f) {
                        sprayClock = std::fmod(sprayClock, 0.05f);
                        for (const auto& [at, what] : sprays)
                            if (glm::length(at - camera.position) < 200.0f) gParticles.burst(what, at, { 0, 1, 0 });
                    }
                }
                skyRenderer.seconds += frameDt;
                weaponFx.advance(frameDt);
                elements.advance(frameDt);
                // A few drifting lights above open grass. Avoid spawning in caves or water.
                if (gFrameLight.fantasyNight > 0.55f && streamer && gSettings.particles > 0) {
                    static float fireflyTimer = 0;
                    fireflyTimer -= frameDt;
                    if (fireflyTimer <= 0.f) {
                        fireflyTimer = 0.07f;
                        static std::mt19937 flies(188u);
                        std::uniform_int_distribution<int> offset(-42,42);
                        const int x = int(player.position.x)+offset(flies), z = int(player.position.z)+offset(flies);
                        static const auto grass = gRegistry.getIDByName("grass");
                        for (int y = int(player.position.y)+8; y >= int(player.position.y)-10; --y) {
                            const auto floor=here->world->typeAtVoxel(x,y,z);
                            if (floor!=grass && !(floor==BLOCK_SAND && gFrameLight.coastal && y>=160)) continue;
                            if (here->world->typeAtVoxel(x,y+2,z) == BLOCK_AIR && light::skyOf(streamer->lightAt(x,y+2,z)) >= 10)
                                gParticles.burst("firefly", glm::vec3(x,y+2+int(flies()%5),z), {0,1,0});
                            break;
                        }
                    }
                }
                {   // a burning weapon's flames on both fists (items.toml burn: the Flaming Fist), 30 times a second
                    static float flameClock = 0.0f;
                    flameClock += frameDt;
                    if (flameClock >= 1.0f / 30.0f) {
                        flameClock = std::fmod(flameClock, 1.0f / 30.0f);
                        for (Human* h : here->sim.bodies()) {
                            if (h->weaponBurn <= 0.0f || h->dead()) continue;
                            // a blade burns along its length (one that's only drawn, the fist's wrap, isn't one)
                            hitshape::Posed pp;
                            if (here->sim.bodyPoses().posed(h->uuid, pp) && pp.now && pp.held && pp.model) {
                                if (glm::length(h->position - camera.position) > 160.0f) continue;
                                if (weaponFx.find(pp.held->id)) continue; // emitted from the rendered pose
                                // (where it's drawn, not the hits' pose: a roar or a planted stance is only the drawing's)
                                const Character* ch = h == &player ? playerBody.get() : nullptr;
                                if (auto b = npcBodies.find(h->uuid); !ch && b != npcBodies.end()) ch = b->second.get();
                                if (!ch || !ch->posed()) continue;
                                BoneMats bones;
                                if (ch->hasWorldPose()) bones = ch->worldPose();
                                else worldBoneMatrices(ch->getModel(), ch->pose(), h == &player ? controller.renderPosition : h->position, bones);
                                const glm::mat4 W = bones[B_WRIST_R] * ch->heldTurn();
                                std::vector<hitshape::OBB> wb;
                                hitshape::weaponBoxes(*pp.held, ch->getModel(), W, wb);
                                const glm::vec3 wrist(W[3]);
                                glm::vec3 tip = wrist; float far = 0.0f;
                                for (auto& o : wb) { glm::vec3 c8[8]; hitshape::corners(o, c8); for (auto& x : c8) { float dd = glm::length(x - wrist); if (dd > far) { far = dd; tip = x; } } }
                                static std::mt19937 bladeRng(97u);
                                std::uniform_real_distribution<float> along(0.25f, 1.0f);
                                const int n = std::clamp((int)(far / 5.0f), 1, 6);
                                for (int k = 0; k < n; k++) gParticles.burst("blade_flame", glm::mix(wrist, tip, along(bladeRng)), glm::vec3(0, 1, 0));
                                continue;
                            }
                            glm::vec3 l, r;
                            if (!here->sim.fists(h->uuid, l, r)) continue;
                            gParticles.burst("fist_flame", l, glm::vec3(0, 1, 0));
                            gParticles.burst("fist_flame", r, glm::vec3(0, 1, 0));
                        }
                    }
                }
                gCamShake.update(frameDt);
                // slash trails: each blade in (or just around) its hit window
                trails.update(frameDt);
                for (Human* h : here->sim.bodies()) {
                    const AttackState& a = h->attack;
                    if (!a.active() || h->dead() || (!a.def().bladeOnly() && !a.def().blade)) continue;
                    const AttackDef& d = a.def();
                    if (a.t < d.activeStart - 0.04f || a.t > d.activeEnd + 0.05f) continue;
                    if (glm::length(h->position - camera.position) > 160.0f) continue;
                    hitshape::Posed pp;
                    if (!here->sim.bodyPoses().posed(h->uuid, pp) || !pp.now || !pp.held || !pp.model) continue;
                    const auto* look = weaponFx.find(pp.held->id);
                    if (!look && !d.bladeOnly()) continue;
                    glm::mat4 W = (*pp.now)[B_WRIST_R] * pp.held->turn(*pp.model, pp.turnNow);
                    std::vector<hitshape::OBB> wb;
                    hitshape::weaponBoxes(*pp.held, *pp.model, W, wb, pp.growNow);
                    glm::vec3 wrist(W[3]), tip = wrist; float far = 0.0f;
                    for (auto& o : wb) { glm::vec3 c8[8]; hitshape::corners(o, c8); for (auto& x : c8) { float dd = glm::length(x - wrist); if (dd > far) { far = dd; tip = x; } } }
                    if (far < 2.0f) continue;                              // a fist or a stub: no ribbon
                    bool heavy = a.kind == AttackKind::Heavy || a.kind == AttackKind::AirHeavy;
                    glm::vec3 col = h->isPlayer() ? glm::vec3(1.0f, 0.95f, 0.85f) : glm::vec3(1.0f, 0.75f, 0.6f);
                    if (look) col = look->tint;
                    trails.sample(h->uuid, glm::mix(wrist, tip, 0.35f), tip, col, (heavy ? 1.0f : 0.7f) * (0.6f + 0.4f * a.charge()));
                }
                for (WorldPopup& p : popups) { p.age += frameDt; p.at += p.vel * frameDt; p.vel *= std::exp(-frameDt * 3.0f); }
                popups.erase(std::remove_if(popups.begin(), popups.end(), [](const WorldPopup& p) { return p.age > p.life; }), popups.end());
                gParticles.update(frameDt, [&](glm::vec3 p) {
                    if (!here->world) return false;
                    uint16_t t = here->world->typeAtVoxel((int)std::floor(p.x), (int)std::floor(p.y), (int)std::floor(p.z));
                    return t != 0 && gRegistry.get(t).isSolid() && !gRegistry.get(t).sprite;
                });
                std::vector<SimEvent> happened = here->sim.takeEvents();
                if (remote) {
                    happened.clear();
                    for (const proto::EventMsg& m : remote->events) {
                        SimEvent e;
                        e.kind = (SimEvent::Kind)m.kind; e.a = m.a; e.b = m.b; e.attack = (AttackKind)m.attack; e.amount = m.amount;
                        e.blocked = m.flags & 1; e.guardBroken = m.flags & 2; e.poiseBroken = m.flags & 4; e.knockedDown = m.flags & 8;
                        e.parried = m.flags & 16; e.riposte = m.flags & 32;
                        e.at = m.at;
                        if (e.kind <= SimEvent::Kind::Respawned || e.kind == SimEvent::Kind::Revived ||
                            e.kind == SimEvent::Kind::MenuClosed ||                               // (an NPC we talk to stopped)
                            (e.kind >= SimEvent::Kind::AtvSummoned && e.kind <= SimEvent::Kind::AtvLanded)) happened.push_back(e);   // (ATV sounds, tricks)
                    }
                    remote->events.clear();
                    takeServerGrounds(&happened);
                    takeServerSpells(&happened);
                    // the bodies hit react here too, for looks (the server
                    // decided the hit; it doesn't send the reaction, so a
                    // broken poise or guard shows as a stumble)
                    auto bodyOf = [&](uint64_t id) -> Human* {
                        if (id == player.uuid) return &player;
                        Npc* n = here->sim.npcs().find(id);
                        return n && n->puppet ? n : nullptr;
                    };
                    for (const SimEvent& e : happened) {
                        if (e.kind != SimEvent::Kind::Hit) continue;
                        Human* a = bodyOf(e.a); Human* b = bodyOf(e.b);
                        glm::vec3 push = a && b ? b->position - a->position : (b ? -b->facing : glm::vec3(0.0f));
                        push.y = 0.0f;
                        if (glm::length(push) > 1e-3f) push = glm::normalize(push);
                        if (e.parried) {
                            if (a) a->hurt(a->bodyPoint(0.8f), -push, combat::HURT_PARRIED);
                            if (a && a != &player) a->exposed = combat::EXPOSED_TIME;
                            continue;
                        }
                        if (!b || e.knockedDown) continue;
                        bool reel = e.poiseBroken || e.guardBroken;
                        b->hurt(e.at, push, e.blocked && !e.guardBroken ? combat::HURT_BLOCKED : combat::HURT_SIZE[reel ? (int)React::Stumble : (int)React::Flinch]);
                        if (reel && b != &player) {
                            b->react = React::Stumble; b->reactAge = 0.0f; b->reactDir = push;
                            b->hitstun = combat::REACT_STUN[(int)React::Stumble]; b->guardBroke = e.guardBroken; b->reactBone = -1;
                        }
                    }
                }
                {
                    // the world's sounds: steps, swings, hits, barks, the wind (audio/SoundDirector.h)
                    float exposure = 0.0f;
                    if (streamer) {
                        glm::vec3 e = camera.position;
                        float sky = light::skyOf(streamer->lightAt(e.x, e.y, e.z)) / 15.0f;
                        float shade = streamer->canopyAt(e.x, e.y, e.z);
                        float high = std::clamp((e.y - 160.0f) / 400.0f, 0.0f, 1.0f);   // above the sea (IslandGenerator::SEA_LEVEL)
                        exposure = sky * sky * (1.0f - shade * 0.7f) * (0.6f + 0.4f * high);
                    }
                    static glm::vec4 sampled(0);
                    static double nextSoundSample=0;
                    glm::vec4 coast(0);
                    if(gSettings.coastalAtmosphere)
                        if(auto* island=dynamic_cast<const CaribbeanGenerator*>(here->gen.get()))
                        {
                            if(glfwGetTime()>=nextSoundSample){
                                sampled=island->atmosphere(player.position,here->sim.day.outdoorLights());
                                nextSoundSample=glfwGetTime()+0.25;
                            }
                            coast=sampled;
                        }
                    sound::gSounds.frame(dt, here->sim, here->sim.npcs(), player, happened,
                                         [&](int x, int y, int z) -> uint16_t { return here->world ? here->world->typeAtVoxel(x, y, z) : 0; },
                                         exposure, glfwGetTime(), coast, eyeUnderNow);
                }
                for (const SimEvent& e : happened) {
                    // Use the resolved combat result, including zero-damage defenses.
                    if (e.kind==SimEvent::Kind::Hit || e.kind==SimEvent::Kind::PerfectDodge) {
                        using faceCue::Beat;
                        Beat beat=e.kind==SimEvent::Kind::PerfectDodge ? Beat::Dodge :
                            e.parried ? Beat::Parry : e.guardBroken ? Beat::Broken :
                            e.blocked ? Beat::Block : Beat::None;
                        if (beat!=Beat::None && e.b) {
                            auto found=npcBodies.find(e.b);
                            Character* target=e.b==player.uuid ? playerBody.get() :
                                found==npcBodies.end() ? nullptr : found->second.get();
                            if (target) target->effects.response.begin(beat);
                        }
                    }
                    gOutlineFx.onEvent(e);       // flashing outlines (hurt, blocked …)
                    gParticles.onEvent(e, here->sim);  // sparks, puffs, splats at the contact
                    // A spell can also send a damage event. Only melee contacts
                    // use the wielded weapon, so casts never double-flash.
                    if (e.kind == SimEvent::Kind::Hit && e.amount > 0 && !e.parried && !e.blocked &&
                        (e.attack == AttackKind::Light || e.attack == AttackKind::Heavy ||
                         e.attack == AttackKind::AirLight || e.attack == AttackKind::AirHeavy)) {
                        if (const auto* source = here->sim.find(e.a)) {
                            const ItemDef* item = source->isPlayer() ? static_cast<const Player&>(*source).wielded()
                                : &gItems.get(gItems.find(static_cast<const Npc&>(*source).weaponItem));
                            if (const auto* look = item ? weaponFx.find(item->heldModel) : nullptr)
                                if (const auto* el = elements.find(look->element))
                                    elements.impact(*el, e.at, e.dir, gParticles, true);
                        }
                    }
                    // spells (sim/SpellSystem.h): their particles by stage (spells.toml look)
                    if (e.kind == SimEvent::Kind::Spell)
                        if (const spell::Def* sd = gSpells.at(e.spell)) {
                            // An area delivers one Tick at its centre, even on a miss.
                            if (e.stage == SpellSystem::Hit ||
                                (e.stage == SpellSystem::Tick && sd->delivery == spell::Delivery::Area))
                                if (const auto* el = elements.find(sd->school))
                                    elements.impact(*el, e.at, e.dir, gParticles, false);
                            switch (e.stage) {
                            case SpellSystem::Cast:   gParticles.burst(sd->look.cast, e.at, e.dir); break;
                            case SpellSystem::Hit:    gParticles.burst(sd->look.hit, e.at, e.dir, 1.0f, 1.2f); break;
                            case SpellSystem::Expire: gParticles.burst(sd->look.hit, e.at, e.dir, 0.6f, 0.8f); break;
                            case SpellSystem::Light:  gParticles.burst(sd->look.tick, e.at, glm::vec3(0, 1, 0), 2.0f, 2.0f, 1.5f); break;
                            case SpellSystem::AuraOn: case SpellSystem::AuraOff: gParticles.burst(sd->look.cast, e.at + glm::vec3(0, 8, 0), glm::vec3(0, 1, 0), 1.0f, 1.5f); break;
                            default: {
                                // a pulse: puffs round its circle (an area, an aura)
                                float r = std::max(2.0f, sd->radius);
                                int k = std::clamp((int)(r / 2.5f), 2, 10);
                                for (int i = 0; i < k; i++) {
                                    float a = 6.2831853f * (i + 0.5f * (float)(e.a % 7)) / k;
                                    gParticles.burst(sd->look.tick, e.at + glm::vec3(std::cos(a) * r * 0.7f, 0.5f, std::sin(a) * r * 0.7f), glm::vec3(0, 1, 0));
                                }
                            }
                            }
                        }
                    // the camera: your hits and hits on you shake it, by how big
                    if (e.kind == SimEvent::Kind::Hit && (e.a == player.uuid || e.b == player.uuid)) {
                        float k = e.parried ? 0.35f : e.blocked ? 0.15f
                                : e.react == React::Launch || e.react == React::Slam ? 0.38f
                                : e.react == React::Knockdown || e.knockedDown ? 0.45f
                                : e.react == React::Stumble ? 0.24f : 0.13f;
                        if (e.b == player.uuid && !e.blocked) k += 0.15f;
                        if (!e.parried && !e.blocked) {
                            if (const Human* source = here->sim.find(e.a))
                                k *= combat::impactScale(e.attack, source->weaponWeight);
                        }
                        gCamShake.add(k + 0.15f * e.charge);
                    }
                    if (e.kind == SimEvent::Kind::WallHit && glm::length(e.at - player.position) < 60.0f) gCamShake.add(0.25f);
                    if (e.kind == SimEvent::Kind::Quake)        // a ground effect left: a ring shakes as it starts
                        if (const ground::Def* gd = gGroundEffects.at(e.ground))
                            if (gd->shape == ground::Shape::Ring && gd->shake > 0.0f && glm::length(e.at - player.position) < gd->shakeReach) gCamShake.add(gd->shake);
                    if (e.kind == SimEvent::Kind::GroundActed)  // one went off: a circle shakes as it acts; its bolt, its particles
                        if (const ground::Def* gd = gGroundEffects.at(e.ground)) {
                            if (const auto* el = elements.byEmitter(gd->actParticles))
                                elements.impact(*el, e.at, {0,1,0}, gParticles, false);
                            if (gd->shake > 0.0f && glm::length(e.at - player.position) < gd->shakeReach) gCamShake.add(gd->shake);
                            if (gd->bolt || gd->pillar) { GroundBolt b; b.pillar = gd->pillar; b.at = e.at; b.color = gd->color; b.radius = e.amount; b.seed = (uint32_t)(e.at.x * 131.0f + e.at.z * 977.0f) | 1u; groundBolts.push_back(b); }
                            if (!gd->actParticles.empty())
                                for (int k = 0; k < 10; k++) {
                                    float a = 6.2831853f * k / 10.0f;
                                    gParticles.burst(gd->actParticles, e.at + glm::vec3(std::cos(a), 0.3f, std::sin(a)) * (e.amount * 0.5f), glm::vec3(0, 1, 0), 1.0f, 1.0f, 1.0f);
                                }
                        }
                    if (e.kind == SimEvent::Kind::PerfectDodge && e.b == player.uuid) {
                        gOutlineFx.start(player.uuid, "perfect");
                        rumble::gRumble.kick(0.1f, 0.5f, 0.15f);
                        gOutlineFx.start(e.a, "slowed");
                        gCamShake.add(0.1f);
                        say("perfect dodge");
                    }
                    // damage numbers: hits you landed and hits on you
                    if (gSettings.damageNumbers && e.kind == SimEvent::Kind::Hit && !e.parried && e.amount > 0.0f &&
                        (e.a == player.uuid || e.b == player.uuid)) {
                        WorldPopup p;
                        p.at = e.at != glm::vec3(0.0f) ? e.at : player.position + glm::vec3(0, 10, 0);
                        unsigned hsh = (unsigned)(e.b * 2654435761u + (unsigned)popups.size() * 40503u);
                        p.vel = glm::vec3(((hsh & 255) / 255.0f - 0.5f) * 8.0f, 14.0f, (((hsh >> 8) & 255) / 255.0f - 0.5f) * 8.0f);
                        p.text = std::to_string((int)std::lround(e.amount));
                        bool big = e.riposte || e.crit || e.charge >= 0.99f || e.react == React::Launch || e.react == React::Knockdown;
                        if (e.combo > 1 && e.a == player.uuid) p.text += " x" + std::to_string(e.combo);
                        p.scale = big ? 3 : 2;
                        float onYou[3] = {255, 90, 80}, yours[3] = {255, 235, 200}, blockedC[3] = {170, 170, 190}, crit[3] = {255, 200, 60};
                        const float* c = e.b == player.uuid ? onYou : e.blocked ? blockedC : big ? crit : yours;
                        p.rgb[0] = c[0]; p.rgb[1] = c[1]; p.rgb[2] = c[2];
                        popups.push_back(p);
                        if (popups.size() > 40) popups.erase(popups.begin());
                    }
                    if (e.kind == SimEvent::Kind::Hit && (e.a == player.uuid || e.b == player.uuid)) {
                        // the pad shakes: a thud when you're hit, a buzz when you land one
                        bool heavy = e.attack == AttackKind::Heavy || e.attack == AttackKind::AirHeavy;
                        if (e.parried)              rumble::gRumble.kick(0.3f, 0.8f, 0.18f);
                        else if (e.b == player.uuid) {
                            if (e.blocked)          rumble::gRumble.kick(0.35f, 0.3f, 0.12f);
                            else if (e.amount > 0)  rumble::gRumble.kick(heavy ? 0.9f : 0.6f, 0.35f, heavy ? 0.32f : 0.2f);
                        } else if (!e.blocked && e.amount > 0) rumble::gRumble.kick(heavy ? 0.5f : 0.2f, heavy ? 0.6f : 0.45f, heavy ? 0.16f : 0.09f);
                        else if (e.blocked)         rumble::gRumble.kick(0.15f, 0.35f, 0.08f);
                    }
                    if (e.kind == SimEvent::Kind::Hit && e.parried && e.b == player.uuid) say("parried - strike now for a riposte");
                    if (e.kind == SimEvent::Kind::Hit && e.parried && e.a == player.uuid) say("you were parried");
                    if (e.kind == SimEvent::Kind::Hit && e.riposte && e.a == player.uuid) say("riposte");
                    char b[96];
                    switch (e.kind) {
                    case SimEvent::Kind::Killed:
                        if (e.b == player.uuid) say("You died");
                        else if (e.a == player.uuid) say("enemy killed");
                        break;
                    case SimEvent::Kind::Hit:
                        if (e.a == player.uuid) {
                            std::snprintf(b, sizeof(b), e.blocked ? "%s blocked (%.0f)" : "%s hit %.0f",
                                          e.attack == AttackKind::None ? "tool" : combat::kindName(e.attack), e.amount);
                            hands.notice = b; hands.noticeAge = 0.0f;
                        }
                        break;
                    case SimEvent::Kind::Respawned:
                        if (e.b == player.uuid) controller.snap(player);
                        break;
                    case SimEvent::Kind::Revived:                           // healed back up where you lay (game/Respawn.h)
                        if (e.b == player.uuid) say("You're back on your feet.");
                        break;
                    case SimEvent::Kind::AtvSummoned:                       // the Spectral ATV: out of a burst of ghost light
                        sound::gMoments.light(e.at, 0.8f, 1.3f);
                        gParticles.burst("spell_arcane_hit", e.at, glm::vec3(0, 1, 0), 1.0f, 2.5f, 1.0f);
                        gParticles.burst("spell_arcane_cast", e.at + glm::vec3(0, 4, 0), glm::vec3(0, 1, 0), 1.0f, 2.0f, 1.0f);
                        break;
                    case SimEvent::Kind::AtvWrecked:
                        sound::gMoments.wreck(e.at);
                        gParticles.burst("impact_flash", e.at, glm::vec3(0, 1, 0), 1.0f, 2.0f, 1.0f);
                        gParticles.burst("death_dust", e.at, glm::vec3(0, 1, 0), 1.0f, 3.0f, 1.0f);
                        if (e.a == player.uuid) say("Your ATV is wrecked. Cast Spectral ATV for a new one.");
                        break;
                    case SimEvent::Kind::AtvTrick:
                        if (e.b == player.uuid) { int n = 0; const AtvTrick* T = atvTricks(n); hands.notice = std::string(T[e.count % n].name) + "!"; hands.noticeAge = 0.0f; }
                        break;
                    case SimEvent::Kind::AtvLanded:
                        if (e.b == player.uuid) {
                            if (e.count < 0) say("Bailed! The tricks are lost.");
                            else {
                                char tb[96];
                                std::snprintf(tb, sizeof(tb), "Landed %d trick%s:  +%d", e.count, e.count == 1 ? "" : "s", (int)e.amount);
                                hands.notice = tb; hands.noticeAge = 0.0f;
                                trickTotal += (int)e.amount;
                            }
                            gParticles.burst("land_dust", e.at, glm::vec3(0, 1, 0), 1.0f, 1.2f, 1.0f);
                        }
                        break;
                    case SimEvent::Kind::AtvThrown:
                        if (e.b == player.uuid) { controller.thirdPersonWanted = rideWasThird; controller.snap(player); say("Thrown off!"); }
                        gParticles.burst("land_dust", e.at, glm::vec3(0, 1, 0), 1.0f, 1.5f, 1.0f);
                        break;
                    case SimEvent::Kind::EncounterStarted:
                    case SimEvent::Kind::EncounterMerged:
                        if (auto* en = here->sim.encounters().byId(e.encounter); en && en->has(en->players, player.uuid)) {
                            // the opening bookend: who you're up against
                            std::unordered_map<std::string, int> count;
                            for (auto& n : en->enemyNames) count[n]++;
                            std::string who;
                            for (auto& [n, c] : count) who += (who.empty() ? "" : ", ") + n + (c > 1 ? " x" + std::to_string(c) : "");
                            hud.encounterBanner = (e.kind == SimEvent::Kind::EncounterMerged ? "The fight grows: " : "Encounter: ") + who;
                            hud.encounterBannerAge = 0.0f;
                        }
                        break;
                    case SimEvent::Kind::EncounterEnded:
                        if (auto* en = here->sim.encounters().byId(e.encounter); en && en->has(en->players, player.uuid)) {
                            // the closing bookend: a review of the fight
                            const encounter::PlayerTally& t = en->tally[player.uuid];
                            hud.review.clear();
                            hud.review.push_back(t.died ? "Defeated" : t.escaped ? "You got away" : "Victory");
                            char b2[96];
                            std::snprintf(b2, sizeof(b2), "%.0f s   enemies %zu   killed %d (yours %d)   fled %d",
                                          en->ended - en->started, en->npcs.size(), en->killed, t.kills, en->fled);
                            hud.review.push_back(b2);
                            std::snprintf(b2, sizeof(b2), "damage dealt %.0f   taken %.0f", t.dealt, t.taken);
                            hud.review.push_back(b2);
                            std::snprintf(b2, sizeof(b2), "XP +%.0f%s", t.xp, en->players.size() > 1 ? "  (shared)" : "");
                            hud.review.push_back(b2);
                            hud.review.push_back("loot: {interact} on a body searches it");
                            hud.reviewAge = 0.0f;
                        }
                        break;
                    case SimEvent::Kind::MenuClosed:
                        if (e.a == talkingTo) {
                            if (talkCloseIn < 0.0f) if (Npc* n = here->sim.npcs().find(e.a)) say(n->name + " stopped talking");
                            talkingTo = 0;
                            talkCloseIn = -1.0f;
                        }
                        break;
                    case SimEvent::Kind::Pickup:
                        if (e.b == player.uuid) {
                            sound::gMoments.pickup(drops::rarityOf(e.item));
                            std::snprintf(b, sizeof(b), "+%d %s", e.count, gItems.get(e.item).displayName.c_str());
                            hands.notice = b; hands.noticeAge = 0.0f;
                        }
                        break;
                    }
                }

                hud.frameDt = dt;
                hud.padDebug = gDebug.on && gDebug.pad;

                // Debug overlay text (F3)
                hud.debugText.clear();
                if (gDebug.on) {
                    char b[160];
                    auto line = [&](const char* fmt, auto... v) { std::snprintf(b, sizeof(b), fmt, v...); hud.debugText.push_back(b); };
                    line("frame %.1f ms  (%.0f fps)  tick %.0f Hz", frameTime * 1000.0f, 1.0f / std::max(frameTime, 1e-4f), 1.0f / PHYSICS_STEP);
                    for (const std::string& gl : gpuTimers.lines()) hud.debugText.push_back(gl);
                    line("sections %d (+%d hidden, skipped)  vertices %dk  (%dk facing away, skipped)  portal views %d", lastFrameDraws, lastFrameHidden,
                         lastFrameVerts / 1000, lastFrameSkipped / 1000, portalSectionDrawsShown);
                    {   // what was drawn, by kind (k vertices; the smooth ground and the crowns: k indices)
                        const OpenGLRenderer::DrawStats& ds = glr->lastStats;
                        line("drawn k: cubes %d  leaves %d  leaf cubes under cards %d  cards %d  crowns %d  ground %d  water %d",
                             ds.cubes / 1000, ds.cutout / 1000, ds.cardLeaves / 1000, ds.cards / 1000, ds.crowns / 1000, ds.smooth / 1000, ds.water / 1000);
                        line("shadow maps k: near %d (%d sections)  far %d (%d sections)%s   gl draws %d", ds.shadow[0] / 1000, ds.shadowSecs[0],
                             ds.shadow[1] / 1000, ds.shadowSecs[1], ds.shadowKept[1] ? " kept" : "", ds.calls);
                    }
                    line("pos %.1f %.1f %.1f   chunk %d %d", player.position.x, player.position.y, player.position.z,
                         (int)std::floor(player.position.x / VOXEL_DIM), (int)std::floor(player.position.z / VOXEL_DIM));
                    line("vel %.1f %.1f %.1f  %s  facing %.0f deg", player.velocity.x, player.velocity.y, player.velocity.z,
                         player.grounded ? "grounded" : "air", glm::degrees(std::atan2(player.facing.x, -player.facing.z)));
                    line("hp %.0f/%.0f  stamina %.0f/%.0f  mass %.0f kg  weapon %.0f", player.health, player.maxHealth,
                         player.stamina, player.maxStamina, player.mass, player.weaponDamage);
                    line("bodies %zu (npcs %zu)  logs %zu  drops %zu", here->sim.bodies().size(), here->sim.npcs().all().size(),
                         here->wood ? here->wood->allLogs().size() : (size_t)0, here->wood ? here->ground->all().size() : (size_t)0);
                    glm::vec3 eye = camera.position;
                    RaycastResult r = here->physics->raycast(eye, camera.front, 60.0f);
                    if (r.hit) {
                        glm::vec3 lp = glm::vec3(r.blockPos) + 0.5f + r.normal;
                        uint16_t L = streamer ? streamer->lightAt(lp.x, lp.y, lp.z) : 0;
                        line("aim %d %d %d  %s  light sky %d rgb %d %d %d  canopy %.2f", r.blockPos.x, r.blockPos.y, r.blockPos.z,
                             gRegistry.get((uint16_t)r.blockID).name.c_str(), light::skyOf(L), light::rOf(L), (L >> 8) & 15, (L >> 4) & 15,
                             streamer ? streamer->canopyAt(lp.x, lp.y, lp.z) : 0.0f);
                    }
                    line("feel: shake %.2f  trails %zu  damage numbers %zu  particles %zu  you: %s %.2fs combo %d%s",
                         gCamShake.now(), trails.count(), popups.size(), gParticles.count(),
                         player.stunned() ? reactName(player.react) : "free", player.hitstun, player.combo,
                         player.getUpGrace > 0.0f ? "  (getting up)" : "");
                    line("layers: %s", gDebug.list().c_str());
                }

                // 4. Camera to the player's eyes — or behind
                //    them in third person — blended between
                //    the last two ticks
                controller.updateCamera(player, camera,
                    physicsTime / PHYSICS_STEP, dt,
                    here->physics.get());
                if (buildCam.on) {
                    camera.setLook(camera.yaw, std::clamp(camera.pitch, -88.0f, -15.0f));
                    camera.position = buildCam.focus + glm::vec3(0.0f, 2.0f, 0.0f) - camera.front * buildCam.dist;
                }
                if (scriptCamOn) camera.position = scriptCam;       // script "camat": a look from anywhere

                // A new dev world's showcase chests, once you stand on
                // its ground (the chunks have to be there first)
                if (pendingVillage && player.grounded && here->structs) {
                    // its square 30 ft ahead, so you don't start inside a house
                    // (chosen once: where you look when you land)
                    if (!villageAtSet) {
                        glm::vec3 f(player.facing.x, 0.0f, player.facing.z);
                        f = glm::length(f) > 0.01f ? glm::normalize(f) : glm::vec3(0, 0, 1);
                        villageAt = glm::ivec3(glm::floor(player.position + f * 90.0f));
                        villageAtSet = true;
                    }
                    // wait until the ground it will stand on has loaded: a lot
                    // over unloaded ground is skipped
                    glm::ivec3 at = villageAt;
                    auto loaded = [&](int dx, int dz) { return terrain::groundLevel(*here->world, at.x + dx, at.z + dz, at.y + 96, 192) >= 0; };
                    const int R = 200;
                    if (!(loaded(R, 0) && loaded(-R, 0) && loaded(0, R) && loaded(0, -R) &&
                          loaded(R, R) && loaded(-R, -R) && loaded(R, -R) && loaded(-R, R)) && ++villageWait < 60 * 30) {
                        // (a minute at most, then build with what's there)
                    } else {
                    pendingVillage = false;
                    villageAtSet = false;
                    villageWait = 0;
                    village::Options vo;
                    vo.seed = (uint32_t)here->info.getSeed() + 1;
                    vo.keepClear = { (int)player.position.x, (int)player.position.z };   // not on top of you
                    vo.clearRadius = 15;
                    village::pickPalette(vo);
                    village::Plan vp = village::plan(*here->world, gBlueprints, at, vo);
                    village::Built vb = village::build(vp, *here->structs, *here->editor, &here->chests, vo, EditSource::Command);
                    villagers::Populated vpop = villagers::populate(vp, vb, *here->structs, *here->world, here->sim.npcs(), vo.seed);
                    say("a village ahead: " + std::to_string(vb.buildings) + " buildings, " + std::to_string(vpop.villagers) + " villagers");
                    }
                }
                if (pendingKit && player.grounded && here->structs) {
                    pendingKit = false;
                    int n = devkit::placeKit(*here->structs, here->chests, player.position, player.facing, say);
                    if (n) say("showcase chests: take a copy of anything ({interact} opens; chest kit makes more)");
                }

                // A body in front of you that may be searched (its pack:
                // game/Container.h): the nearest within reach
                auto bodyInView = [&]() -> Npc* {
                    Npc* best = nullptr; float bestD = 24.0f;   // 8 ft
                    for (auto& n : here->sim.npcs().all()) {
                        if (!n->dead() || !n->pack.exists()) continue;
                        glm::vec3 mid = n->ragdoll.simulating() ? n->ragdoll.point(RP_PELVIS) : n->position + glm::vec3(0, 3, 0);
                        glm::vec3 d = mid - camera.position;
                        float dist = glm::length(d);
                        if (dist > 40.0f || glm::dot(d / std::max(dist, 1e-3f), camera.front) < 0.85f) continue;
                        float flat = glm::length(glm::vec2(mid.x - player.position.x, mid.z - player.position.z));
                        if (flat < bestD) { bestD = flat; best = n.get(); }
                    }
                    return best;
                };

                // An ATV you could get on (sim/Atv.h): nobody on it, its seat in reach
                auto atvInReach = [&]() -> Atv* {
                    Atv* best = nullptr; float bestD = Simulation::MOUNT_REACH;
                    for (const auto& a : here->sim.atvs()) {
                        if (a->rider) continue;
                        const float d = glm::length(a->seat() - player.position);
                        if (d < bestD) { bestD = d; best = a.get(); }
                    }
                    return best;
                };

                // E: search the body in front of you, or talk to the
                // NPC in front of you (it waits in its 'unavailable'
                // state until you leave)
                // (on a server: the gate's menu; searching and talking stay off line for now)
                if (gInput.isPressed(InputAction::Interact) && !player.dead()) {   // (dead: E picks on the death menu)
                    if (talkingTo) { if (remote) remote->talk("bye"); else here->sim.closeMenu(talkingTo); }
                    else if (portals.menuOpen) { portals.menuOpen = false; }
                    else if (remote && player.riding) {                  // off the ATV, on a server: it says (Msg::Atvs)
                        WorldRequest q; q.op = WorldRequest::Op::Ride; q.mode = 0; remote->request(q);
                    }
                    else if (player.riding) {                            // off the ATV
                        here->sim.dismountAtv(player);
                        controller.thirdPersonWanted = rideWasThird;
                        controller.snap(player);
                    }
                    else if (Atv* atv = atvInReach(); atv && rules.hasBody && !player.dead() && remote) {   // on it, on a server: asked
                        WorldRequest q; q.op = WorldRequest::Op::Ride; q.mode = 1; q.name = std::to_string(atv->id); remote->request(q);
                    }
                    else if (Atv* atv = atvInReach(); atv && rules.hasBody && !player.dead()) {   // on it
                        if (here->sim.mountAtv(player, atv->id)) {
                            rideWasThird = controller.thirdPersonWanted;
                            controller.thirdPersonWanted = true;
                            camera.setLook(glm::degrees(atv->heading), -14.0f);
                        }
                    }
                    else if (fadePhase == 0 && portals.interact(*here, player, camera.front)) {
                        talkSel = 0;
                        talkPadPrev = gInput.padNow();
                        // a portal is a spawn point too (Eddie, 2026-11-22)
                        if (!player.spawnChosen || glm::distance(player.spawnPoint, player.position) > 16.0f) {
                            player.chooseSpawn(player.position);
                            player.respawnAt.portal = { here->name(), player.position, "", false };   // (game/Respawn.h)
                            say("You'll come back by this portal.");
                        }
                    }
                    else if (Npc* body = (hands.target.hit && here->structs->instanceAt(hands.target.blockPos)) ? nullptr : bodyInView(); body && remote) {
                        remoteBox = "b" + std::to_string(body->uuid);    // (on a server: asked for, opened when its items come)
                        remoteBoxOpen = false;
                        remote->container("open " + remoteBox);
                    }
                    else if (Npc* body = (hands.target.hit && here->structs->instanceAt(hands.target.blockPos)) ? nullptr : bodyInView()) {
                        inventoryScreen.setContext(&player, &body->pack.read(), body->name + " - pack");
                        inventoryScreen.onEnter();
                        inventoryOpenedFrame = true;
                        gState = GameState::Inventory;
                        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    } else {
                        Npc* best = nullptr; float bestD = 10.0f;
                        for (auto& n : here->sim.npcs().all()) {
                            if (n->dead()) continue;
                            glm::vec3 d = n->position + glm::vec3(0, 9, 0) - camera.position;
                            float dist = glm::length(d);
                            if (dist > 40.0f || glm::dot(d / std::max(dist, 1e-3f), camera.front) < 0.9f) continue;
                            float flat = glm::length(glm::vec2(n->position.x - player.position.x, n->position.z - player.position.z));
                            if (flat < bestD) { bestD = flat; best = n.get(); }
                        }
                        const NpcType* bestType = best ? gNpcTypes.find(best->typeId) : nullptr;
                        if (best && remote) remote->talk("open " + std::to_string(best->uuid));   // (on a server: it answers, below)
                        else if (best && bestType && !bestType->trader.empty()) {
                            // a shopkeeper (npcs.toml `trader`: the fisherman): its trade menu, not talk;
                            // it stays put while you shop (the menu lock), and greets you
                            const trade::Trader* tr = trade::gTraders.find(bestType->trader);
                            if (!tr) say("no trader '" + bestType->trader + "' (traders.toml)");
                            else if (here->sim.openMenu(best->uuid, player.uuid)) {
                                tradeNpc = best->uuid;
                                sound::gSounds.bark(*best, "greet");
                                tradeScreen.open(&player.activeInventory(), tr, best->name + ": " + tr->name);
                                tradeScreen.onEnter();
                                gState = GameState::Trade;
                                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                            }
                            else say(best->name + " won't trade now");
                        } else if (best) {
                            if (here->sim.openMenu(best->uuid, player.uuid)) {
                                talkingTo = best->uuid;
                                talkCloseIn = -1.0f;
                                talkSel = 0;
                                talkPadPrev = gInput.padNow();
                                // villagers and guards talk (game/Dialogue.h); others just greet
                                if (best->life.on || best->typeId == "guard") {
                                    talkLine = dialogue::say(*best, dialogue::Topic::Greet, here->sim.day.time * 24.0f, here->sim.npcs(), talkRng);
                                    sound::gSounds.say(best->uuid, sound::gSounds.voiceOf(*best), talkLine, sound::SoundDirector::mouthOf(*best));
                                } else {
                                    talkLine.clear();
                                    sound::gSounds.bark(*best, "greet");
                                }
                            }
                            else say(best->name + " won't talk now");
                        }
                    }
                }
                // on a server: what the server says to our talking (Msg::Talk; ServerHost::talk)
                if (remote) {
                    for (const std::string& m : remote->talks) {
                        std::istringstream in(m);
                        std::string op; EntityId id = 0; in >> op >> id;
                        std::string rest; std::getline(in, rest);
                        if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
                        Npc* n = here->sim.npcs().find(id);
                        if (op == "busy") { say(rest); continue; }
                        if (!n || player.dead()) { remote->talk("bye"); continue; }
                        if (op == "trade") {
                            const trade::Trader* tr = trade::gTraders.find(rest);
                            if (!tr || gState != GameState::Playing) { remote->talk("bye"); continue; }
                            tradeNpc = id;
                            sound::gSounds.bark(*n, "greet");
                            tradeScreen.open(&player.activeInventory(), tr, n->name + ": " + tr->name);
                            tradeScreen.onEnter();
                            gState = GameState::Trade;
                            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        } else if (op == "line") {
                            if (talkingTo != id) {
                                talkingTo = id;
                                talkCloseIn = -1.0f;
                                talkSel = 0;
                                talkPadPrev = gInput.padNow();
                            }
                            talkLine = rest;
                            if (rest.empty()) sound::gSounds.bark(*n, "greet");
                            else sound::gSounds.say(n->uuid, sound::gSounds.voiceOf(*n), talkLine, sound::SoundDirector::mouthOf(*n));
                        }
                    }
                    remote->talks.clear();
                }
                // talking: 1-4 ask (game/Dialogue.h); after goodbye it closes
                if (talkingTo) {
                    Npc* tn = here->sim.npcs().find(talkingTo);
                    const auto& qs = dialogue::questions();
                    // the controller: D-pad up / down picks, A asks, B leaves;
                    // keys the same way: the arrow keys pick, Enter asks (not
                    // the number keys: in a fight they use what's in a slot)
                    const pad::State& ps = gInput.padNow();
                    auto padHit = [&](int b) { return ps.down[(size_t)b] && !talkPadPrev.down[(size_t)b]; };
                    int ask = -1;
                    bool leave = padHit(pad::B);
                    if (tn && !talkLine.empty() && talkCloseIn < 0.0f) {
                        const int n = (int)qs.size();
                        if (padHit(pad::Up) || glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS && !talkUpHeld) talkSel = (talkSel + n - 1) % n;
                        if (padHit(pad::Down) || glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS && !talkDownHeld) talkSel = (talkSel + 1) % n;
                        if (padHit(pad::A) || glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS && !talkEnterHeld) ask = talkSel;
                    }
                    talkUpHeld = glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS;
                    talkDownHeld = glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS;
                    talkEnterHeld = glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS;
                    talkPadPrev = ps;
                    if (ask >= 0 && remote) {           // (the server says it: back as a "line")
                        remote->talk("ask " + std::to_string(ask));
                        if (qs[(size_t)ask].first == dialogue::Topic::Bye) talkCloseIn = 1.8f;
                    } else if (ask >= 0) {
                        talkLine = dialogue::say(*tn, qs[(size_t)ask].first, here->sim.day.time * 24.0f, here->sim.npcs(), talkRng);
                        sound::gSounds.say(tn->uuid, sound::gSounds.voiceOf(*tn), talkLine, sound::SoundDirector::mouthOf(*tn));
                        if (qs[(size_t)ask].first == dialogue::Topic::Bye) talkCloseIn = 1.8f;
                    }
                    auto endTalk = [&]() { if (remote) { remote->talk("bye"); talkingTo = 0; talkCloseIn = -1.0f; } else here->sim.closeMenu(talkingTo); };
                    if (leave && talkCloseIn < 0.0f) endTalk();
                    if (talkCloseIn >= 0.0f && (talkCloseIn -= dt) < 0.0f) endTalk();
                }
                // a gate's menu (game/Portals.h): the talk box's keys
                if (portals.menuOpen) {
                    const pad::State& ps = gInput.padNow();
                    auto padHit = [&](int b) { return ps.down[(size_t)b] && !talkPadPrev.down[(size_t)b]; };
                    const int n = (int)portals.options.size();
                    int pick = -1;
                    if (padHit(pad::Up) || (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS && !talkUpHeld)) portals.sel = (portals.sel + n - 1) % n;
                    if (padHit(pad::Down) || (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS && !talkDownHeld)) portals.sel = (portals.sel + 1) % n;
                    if (padHit(pad::A) || (glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS && !talkEnterHeld)) pick = portals.sel;
                    if (padHit(pad::B)) portals.menuOpen = false;
                    if (gGateTyping) {                 // typing a server's address: Backspace takes one off
                        const bool bk = glfwGetKey(window, GLFW_KEY_BACKSPACE) == GLFW_PRESS;
                        if (bk && !gateBackHeld && !gateAddress.empty()) gateAddress.pop_back();
                        gateBackHeld = bk;
                        if (glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS && !talkEnterHeld) pick = 0;
                    }
                    talkUpHeld = glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS;
                    talkDownHeld = glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS;
                    talkEnterHeld = glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS;
                    talkPadPrev = ps;
                    if (pick >= 0) {
                        if (gGateTyping) {
                            // the address typed: the gate opens onto that server (walk through to join it)
                            const std::string a = portals.options[(size_t)pick].action;
                            gGateTyping = nullptr;
                            portals.menuOpen = false;
                            if (a == "server_go") {
                                // the server's worlds asked for: the menu lists them (tickWalk), one picked opens the way
                                if (realm::Realm::validAddress(gateAddress)) {
                                    askServerWorlds(gateAddress);
                                    std::filesystem::create_directories("saves");
                                    std::string lastName; { std::ifstream lf("saves/last_server.txt"); std::string l; std::getline(lf, l); std::getline(lf, lastName); }
                                    std::ofstream f("saves/last_server.txt"); f << gateAddress << "\n" << lastName << "\n";
                                } else say("That isn't an address the gate can open onto (letters, digits, '.', ':' and '-').");
                            }
                        } else if (remote) {           // on a server: the server does it (server/RealmServer.h)
                            const std::string a = portals.options[(size_t)pick].action;
                            portals.menuOpen = false;
                            if (a == "@home") goHomeFromServer();
                            else if (a.rfind("@home:", 0) == 0) startHomeWalk(a.substr(6));
                            else if (a == "@home_end") endHomeWalk("The way to your world closes.");
                            else if (a != "leave") remote->gate(a);
                        } else if (const std::string a = portals.options[(size_t)pick].action; a.rfind("walk:", 0) == 0) {
                            // a world of another game's server, picked: the way opens (startWalk)
                            portals.menuOpen = false;
                            const size_t tab = a.find('\t');
                            startWalk(a.substr(5, tab == std::string::npos ? std::string::npos : tab - 5), tab == std::string::npos ? a.substr(5) : a.substr(tab + 1));
                        } else if (a == "walk_end") {
                            portals.menuOpen = false;
                            endWalk("The way to " + walk.label + " closes.");
                        } else {
                            std::string said = portals.choose(pick);
                            if (!said.empty()) say(said);
                            if (!portals.askServerAt.empty()) { const std::string at = portals.askServerAt; portals.askServerAt.clear(); askServerWorlds(at); }
                            if (portals.askServer) {
                                // "Connect: a server": the menu stays up as a box to type the address in
                                portals.askServer = false;
                                if (gateAddress.empty()) { std::ifstream lf("saves/last_server.txt"); std::getline(lf, gateAddress); }
                                gGateTyping = &gateAddress;
                                portals.menuOpen = true; portals.sel = 0;
                                portals.menuTitle = "Portal: a server";
                                portals.options = { { "Connect", "server_go" }, { "Cancel", "leave" } };
                            }
                        }
                    }
                }
                if (!portals.menuOpen) gGateTyping = nullptr;
                if (gGateTyping) portals.menuLine = "Its address (address or address:port): " + gateAddress + "_";
                // on a server we came to through our own gate: its gate takes us home too
                // (and our home save's worlds: walk into one, nothing loading; with no gate home, the old way)
                if (portals.menuOpen && remote && carrying && !serverHome.empty() &&
                    std::none_of(portals.options.begin(), portals.options.end(), [](const auto& o) { return o.action.rfind("@home", 0) == 0; })) {
                    const auto hw = homeWorlds();
                    if (homeWalk.active())
                        portals.options.push_back({ "Close the way to " + homeWalk.label + " (" + std::to_string((int)std::ceil(std::max(0.0f, homeWalk.left))) + " s left)", "@home_end" });
                    for (const auto& [key, label] : hw) portals.options.push_back({ "Home: " + label, "@home:" + key });
                    if (hw.empty()) portals.options.push_back({ "Home: back through to your own world", "@home" });
                }
                // a way open onto another game's server (tickWalk): it can be closed early
                if (portals.menuOpen && !remote && walk.watch && !gGateTyping &&
                    std::none_of(portals.options.begin(), portals.options.end(), [](const auto& o) { return o.action == "walk_end"; }))
                    portals.options.insert(portals.options.begin(), { "Close the way to " + walk.label + " (" + std::to_string((int)std::ceil(std::max(0.0f, walk.left))) + " s left)", "walk_end" });
                // dead (game/Respawn.h): the death menu, in the talk box: where to come back; nothing else is open
                std::vector<std::pair<respawn::Where, std::string>> deathMenu;
                if (player.dead() && rules.tracksHealth && fadePhase == 0) {
                    if (remote) {
                        if (remote->respawnInfoNew) { remote->respawnInfoNew = false; deathClock = remote->respawnInfo.deadFor; deathSel = 0; }
                        deathClock += dt;
                        deathMenu = remote->respawnInfo.options;
                    } else {
                        deathClock = player.deadFor;
                        for (const respawn::Option& o : deathOptions()) deathMenu.push_back({ o.where, o.label });
                    }
                    portals.menuOpen = false;
                    if (talkingTo) { if (remote) remote->talk("bye"); else here->sim.closeMenu(talkingTo); talkingTo = 0; }
                    const int n = (int)deathMenu.size();
                    deathSel = n ? std::clamp(deathSel, 0, n - 1) : 0;
                    const pad::State& ps = gInput.padNow();
                    auto padHit = [&](int b) { return ps.down[(size_t)b] && !talkPadPrev.down[(size_t)b]; };
                    int pick = -1;
                    if (n) {
                        if (padHit(pad::Up) || (glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS && !talkUpHeld)) deathSel = (deathSel + n - 1) % n;
                        if (padHit(pad::Down) || (glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS && !talkDownHeld)) deathSel = (deathSel + 1) % n;
                        if (padHit(pad::A) || (glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS && !talkEnterHeld) || gInput.isPressed(InputAction::Interact)) pick = deathSel;
                    }
                    talkUpHeld = glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS;
                    talkDownHeld = glfwGetKey(window, GLFW_KEY_DOWN) == GLFW_PRESS;
                    talkEnterHeld = glfwGetKey(window, GLFW_KEY_ENTER) == GLFW_PRESS;
                    talkPadPrev = ps;
                    if (pick >= 0) {
                        const respawn::Where w = deathMenu[(size_t)pick].first;
                        if (remote) remote->respawn(w);
                        else for (const respawn::Option& o : deathOptions()) if (o.where == w) { respawnPick(o); break; }
                        deathSel = 0;
                    }
                } else if (!player.dead()) deathClock = 0.0f;
                hud.talkingTo.clear();
                hud.talkLine.clear();
                hud.talkOptions.clear();
                hud.talkPickOnly = false;
                hud.instanceClock = portals.timerText();
                if (portals.menuOpen) {
                    hud.talkingTo = portals.menuTitle;
                    hud.talkLine = portals.menuLine;
                    for (auto& o : portals.options) hud.talkOptions.push_back(o.label);
                    hud.talkSel = portals.sel;
                    hud.talkPad = gInput.padLastUsed();
                }
                if (talkingTo) {
                    if (Npc* n = here->sim.npcs().find(talkingTo)) {
                        hud.talkingTo = n->name;
                        hud.talkLine = talkLine;
                        if (!talkLine.empty() && talkCloseIn < 0.0f)
                            for (auto& q : dialogue::questions()) hud.talkOptions.push_back(q.second);
                        hud.talkSel = talkSel;
                        hud.talkPad = gInput.padLastUsed();
                    } else talkingTo = 0;
                }
                if (!deathMenu.empty()) {
                    hud.talkingTo = "Respawn";                   // (YOU DIED is over it: HudScreen)
                    hud.talkPickOnly = true;
                    hud.talkLine = respawn::reviveLine(deathClock);
                    for (auto& o : deathMenu) hud.talkOptions.push_back(o.second);
                    hud.talkSel = deathSel;
                    hud.talkPad = gInput.padLastUsed();
                }

                // 5. Hands: what is under the crosshair, and
                //    break / place / use the held tool
                glm::vec3 eyes = controller.renderPosition +
                    glm::vec3(0.0f, player.eyeHeight, 0.0f);
                // (in a fight, only E: doors, chests, gates, bodies)
                if (rules.worldInteraction || (rules.hasBody && player.mode != GameMode::Spectator)) {
                    hands.aim(camera, eyes, *here->physics,
                              player.mode == GameMode::Dev);
                    hands.plans = here->plans.get();               // (on a server: its copy, Msg::Plans; edits go as requests)
                    hands.frameScale = dt * 60.0f;               // (holding E to rest counts in real time)
                    if (rest.phase) { hands.aimLabel.clear(); }      // (sat resting: the hands are still)
                    else if (rules.worldInteraction) hands.update(player, *here->editor, dev, *here->structs, build, dt);
                    else hands.interactOnly(player, *here->editor, *here->structs);
                    // ── Fishing (game/Fishing.h): the rod in hand ──
                    {
                        const ItemDef& inHand = player.activeInventory().heldDef();
                        const bool rodHeld = inHand.tool == ToolKind::FishingRod && rules.worldInteraction && !player.dead();
                        if (!rodHeld) {
                            if (rod.active()) rod.cancel();
                        } else {
                            fishingFrame(dt);
                        }
                        if (!rod.active()) { if (!rest.phase) player.activityClip = -1; reelMouse = glm::vec2(0.0f); }
                    }
                    // ── The MP3 player in hand: use brings up its menu ──
                    {
                        // (right hand: right click / RT; left hand: left click / LT, game/Hands.h)
                        const bool mp3Right = player.activeInventory().heldDef().tool == ToolKind::MusicPlayer;
                        const bool mp3Left = gItems.get(player.activeInventory().offhandItem().itemID).tool == ToolKind::MusicPlayer &&
                                             hands::resolve(player.activeInventory().heldDef(), gItems.get(player.activeInventory().offhandItem().itemID)).leftWithLeftHand;
                        const bool mp3Held = (mp3Right || mp3Left) && !player.dead();
                        if (mp3Held && !talkingTo && !portals.menuOpen && !player.combatStance &&
                            ((mp3Right && gInput.isPressed(InputAction::UseRight)) || (mp3Left && gInput.isPressed(InputAction::UseLeft)))) {
                            if (mp3View.open) mp3View.hide(); else mp3View.show(music::gMusic);
                        }
                        // riding an ATV: hold D-pad up (or the up arrow) for its menu, no need to hold it
                        // (Eddie: "holding up on d pad to bring up the mp3 player menu, then ... the full d pad")
                        static const uint16_t mp3Item = gItems.find("mp3_player");
                        const bool mp3Carried = mp3Item && (player.inventory.count(mp3Item) > 0 || player.devInventory.count(mp3Item) > 0);
                        if (player.riding && mp3Carried && !mp3View.open) {
                            const bool up = gInput.padNow().down[pad::Up] || glfwGetKey(window, GLFW_KEY_UP) == GLFW_PRESS;
                            rideUpHeld = up ? rideUpHeld + dt : 0.0f;
                            if (rideUpHeld > 0.4f) { mp3View.show(music::gMusic); rideUpHeld = -10.0f; }
                        } else if (!mp3View.open) rideUpHeld = 0.0f;
                        if (!mp3Held && !(player.riding && mp3Carried)) mp3View.hide();
                    }
                    // the portal gun (game/PortalGun.h): ends on walls or standing on the ground
                    if (!remote && player.mode != GameMode::Survival && player.activeInventory().heldDef().devTool == DevToolKind::Portal) {
                        for (int which : { 0, 1 }) {
                            if (!gInput.isPressed(which == 0 ? InputAction::UseLeft : InputAction::UseRight)) continue;
                            PortalEnd e; std::string why;
                            if (PortalGun::aim(*here->world, camera.position, camera.front, e, why)) {
                                portalGun.place(which, e, here->portals);
                                say(std::string(which == 0 ? "blue" : "orange") + " end placed" +
                                    (portalGun.linkId ? (portalGun.twoWay ? ": the portal is open" : ": open one way (blue)") : ""));
                            } else say("the portal won't go there: " + why);
                        }
                        if (gInput.isPressed(InputAction::PickBlock)) { portalGun.clear(here->portals); say("portal gone"); }
                    }
                    if (hands.aimLabel.empty() && !talkingTo)
                        if (Npc* body = bodyInView()) hands.aimLabel = body->name + (remote || body->pack.mayHoldItems() ? "   {interact}: search" : "   searched - empty");
                    if (hands.aimLabel.empty() && !talkingTo && !portals.menuOpen && portals.gateInReach(*here, player, camera.front))
                        hands.aimLabel = "Portal   {interact}: use";
                    if (hands.aimLabel.empty() && !talkingTo && !player.riding && atvInReach())
                        hands.aimLabel = "ATV   {interact}: ride";
                    if (player.dead()) hands.aimLabel.clear();     // (dead: only the death menu; E picks on it)
                    // the grapple's prompt goes under its frame on the target (Hud::drawGrappleMark)
                    hud.grappleLabel = grappleButton.empty() || talkingTo || !grappleAim.ok || player.grapple.active() ? std::string()
                                     : grappleAim.on ? grappleButton + ": grapple (lunge)" : grappleButton + ": grapple   hold: swing";

                    // E on a chest → the inventory, the chest beside it (on a
                    // server: asked for, opened when its items come)
                    if (hands.openChest && remote) {
                        remoteBox = std::to_string(hands.openChest);
                        hands.openChest = 0;
                        remoteBoxOpen = false;
                        remote->container("open " + remoteBox);
                    }
                    if (hands.openChest) {
                        uint32_t cid = hands.openChest;
                        hands.openChest = 0;
                        StructureInstance* ci = nullptr;
                        here->structs->forEachInstance([&](const StructureInstance& si) { if (si.id == cid) ci = const_cast<StructureInstance*>(&si); });
                        const StructureType* ct = ci ? gStructures.get(ci->type) : nullptr;
                        if (ct && here->burstChest(cid)) hands.say("its finds float out");   // a world's loot chest, first opened: treasure
                        else if (ct) {
                            Container& cc = here->chests.get(cid, *ct);
                            inventoryScreen.setContext(&player, &cc.read(), cc.label.empty() ? ct->displayName : cc.label);
                            inventoryScreen.onEnter();
                            inventoryOpenedFrame = true;
                            gState = GameState::Inventory;
                            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        }
                    }

                    // E on a bonfire or a bed: rest there. Healed, and it's
                    // where you come back after dying (saved with you)
                    if (hands.restAt) {
                        uint32_t rid = hands.restAt;
                        hands.restAt = 0;
                        const StructureInstance* rs = nullptr;
                        here->structs->forEachInstance([&](const StructureInstance& si) { if (si.id == rid) rs = &si; });
                        if (rs && !player.dead()) {
                            player.health = player.maxHealth;
                            player.stamina = player.maxStamina;
                            player.chooseSpawn(player.position);
                            restSpots[here->name()] = player.position;
                            const StructureType* rt = gStructures.get(rs->type);
                            // your respawn spot, in any world (game/Respawn.h); a server keeps its own (the Rest request)
                            const bool bed = rt && rt->hasTag("bed");      // a bed is its own spot (game/Respawn.h)
                            const respawn::Spot spot{ here->name(), player.position, rt ? rt->displayName : std::string(bed ? "Bed" : "Bonfire"), false };
                            if (bed) player.respawnAt.bed = spot; else player.respawnAt.restedAt(spot);
                            if (remote) { WorldRequest q; q.op = WorldRequest::Op::Rest; q.name = std::to_string(rid); remote->request(q); }
                            say(std::string("You rest by the ") + (rt ? rt->displayName : std::string("fire")) + ". You'll come back here.");
                            // sit down by it (restFrame: then the Rest menu: roast fish, get up)
                            if (rod.active()) rod.cancel();
                            sitDown(glm::vec3(rs->origin) + glm::vec3(0.5f), rt ? rt->displayName : std::string("fire"), rt && rt->hasTag("light"));
                        }
                    }
                    // E on a station → its menu
                    if (hands.openStation) {
                        uint32_t sid = hands.openStation;
                        hands.openStation = 0;
                        const StructureType* st = nullptr;
                        glm::ivec3 stAt(0);
                        here->structs->forEachInstance([&](const StructureInstance& si) { if (si.id == sid) { st = gStructures.get(si.type); stAt = si.origin; } });
                        if (st && st->station == "market") {                // a fish market: selling (on a server: game/ShopRequest.h)
                            marketScreen.open(&player.activeInventory(), st->title);
                            marketScreen.onEnter();
                            gState = GameState::Market;
                            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        } else if (st && st->station == "bank") {             // a bank chest: your bank
                            bankScreen.open(&player.activeInventory(), &player.bank);
                            bankScreen.onEnter();
                            gState = GameState::Bank;
                            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        } else if (st && st->station == "radio") {                 // a radio: pair the MP3 player with it
                            const uint16_t mp3 = gItems.find("mp3_player");
                            if (!mp3 || (player.inventory.count(mp3) <= 0 && player.devInventory.count(mp3) <= 0)) say("Pair an MP3 player with it. You don't have one.");
                            else if (music::gMusic.radio == sid) { music::gMusic.unpair(); say("MP3 player unpaired: back in your ears"); }
                            else {
                                glm::vec3 at = player.position;
                                here->structs->forEachInstance([&](const StructureInstance& si) {
                                    if (si.id != sid) return;
                                    glm::ivec3 lo, hi; here->structs->bounds(si, lo, hi);
                                    at = (glm::vec3(lo) + glm::vec3(hi) + glm::vec3(1.0f)) * 0.5f;
                                });
                                music::gMusic.pair(sid, at, st->displayName);
                                if (!music::gMusic.playing() && !music::gMusic.stations.empty()) {
                                    music::gMusic.playStation(music::gMusic.source == music::Player::Source::Station ? std::max(0, music::gMusic.index) : 0);
                                    say("MP3 player paired with the " + st->displayName + ": playing " + music::gMusic.sourceName());
                                } else say("MP3 player paired with the " + st->displayName);
                            }
                        } else if (st && st->station == "trade") {            // a trade chest: buy and sell
                            const trade::Trader* tr = trade::gTraders.find(st->trader.empty() ? std::string("fishing") : st->trader);
                            if (!tr) say("no trader '" + st->trader + "' (traders.toml)");
                            else {
                                tradeScreen.open(&player.activeInventory(), tr, tr->name);
                                tradeScreen.onEnter();
                                gState = GameState::Trade;
                                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                            }
                        } else if (st && st->station == "pole") {                  // the golden pole: the corruption (world/Corruption.h)
                            touchPole(stAt);
                        } else if (st && st->station == "pot") {                   // a cooking pot: its recipes
                            cookScreen.open(&player.activeInventory(), st->title.empty() ? st->displayName : st->title, "pot");
                            cookScreen.onEnter();
                            gState = GameState::Cook;
                            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        } else if (st && st->station == "campfire") {              // a campfire: roasting
                            roastScreen.open(&player.activeInventory(), st->displayName);
                            roastScreen.onEnter();
                            gState = GameState::Roast;
                            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        } else if (st) {
                            stationScreen.setStation(st);
                            stationScreen.onEnter();
                            gState = GameState::Station;
                            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        }
                    }

                    // Hammer right click → build menu
                    if (hands.wantBuildMenu) {
                        hands.wantBuildMenu = false;
                        buildMenu.setContext(&player, &build);
                        buildMenu.onEnter();
                        gState = GameState::BuildMenu;
                        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                    }
                } else {
                    hands.clearTarget();
                }
            }
            if (!rules.hasBody) hands.clearTarget();

            const bool gliding = titleGlide(dt);          // (just out of the start menu: the camera on its way round)
            const Camera mine = camera;
            if (gliding) { camera.position = title.camAt; camera.setLook(glm::degrees(std::atan2(title.camAim.z, title.camAim.x)), glm::degrees(std::asin(std::clamp(title.camAim.y, -1.0f, 1.0f)))); }
            drawWorld();
            if (gliding) camera = mine;
            hud.draw(*gRenderer->getUIRenderer(),
                     player, controller, hands, dev);
            fishView.draw(*gRenderer->getUIRenderer(), rod, gInput.padLastUsed());
            if (mp3View.open) {
                // the D-pad (or the arrows) works the player (InputManager::setDpadTaken)
                const pad::State& ps = gInput.padNow();
                auto key = [&](int k) { return glfwGetKey(window, k) == GLFW_PRESS; };
                mp3View.input(music::gMusic, dt, ps.down[pad::Up] || key(GLFW_KEY_UP), ps.down[pad::Down] || key(GLFW_KEY_DOWN),
                              ps.down[pad::Left] || key(GLFW_KEY_LEFT), ps.down[pad::Right] || key(GLFW_KEY_RIGHT));
                if (!mp3View.open) gSettings.save();      // (put away: its volume kept)
            }
            mp3View.draw(*gRenderer->getUIRenderer(), music::gMusic, dt);
            comboView.tick(dt);
            if (rules.hasBody && !player.dead()) comboView.draw(*gRenderer->getUIRenderer(), player, gSettings.comboDisplay);
            hud.drawFade(*gRenderer->getUIRenderer());
            console.update(dt);
            console.draw(*gRenderer->getUIRenderer());

        } else if (gState == GameState::Console) {

            // The world keeps drawing; the player stands still
            // while you type
            drawWorld();
            hud.draw(*gRenderer->getUIRenderer(),
                     player, controller, hands, dev);

            // Run whatever was typed this frame
            for (const std::string& line : gConsoleLines) runCommand(line);
            gConsoleLines.clear();

            console.update(dt);
            console.draw(*gRenderer->getUIRenderer());

            // Closed with ` or Esc → back to the game
            if (!console.open) {
                gState = GameState::Playing;
                camera.firstMouse = true;
                gInput.resetMouseDelta(window);
            }

        } else if (gState == GameState::Station) {

            drawWorld();
            ScreenResult r = stationScreen.update(*gRenderer->getUIRenderer(), dt);
            if (r == ScreenResult::CloseMenu || menuBack() ||
                gInput.isPressed(InputAction::Interact)) {
                gState = GameState::Playing;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                camera.firstMouse = true;
                gInput.resetMouseDelta(window);
            }

        } else if (gState == GameState::Market || gState == GameState::Bank || gState == GameState::Trade) {

            drawWorld();
            ScreenResult r = gState == GameState::Market ? marketScreen.update(*gRenderer->getUIRenderer(), dt)
                           : gState == GameState::Bank   ? bankScreen.update(*gRenderer->getUIRenderer(), dt)
                                                         : tradeScreen.update(*gRenderer->getUIRenderer(), dt);
            if (r == ScreenResult::CloseMenu || menuBack() || gInput.isPressed(InputAction::Interact)) {
                if (tradeNpc) { if (remote) remote->talk("bye"); else here->sim.closeMenu(tradeNpc); tradeNpc = 0; }   // (a shopkeeper's: free to go)
                gState = GameState::Playing;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                camera.firstMouse = true;
                gInput.resetMouseDelta(window);
            }

        } else if (gState == GameState::Rest) {

            // sat by a fire (restFrame): roast fish, or get up
            drawWorld();
            restScreen.update(*gRenderer->getUIRenderer(), dt);
            const RestScreen::Choice c = restScreen.taken();
            if (c == RestScreen::Choice::Roast) {
                roastScreen.open(&player.activeInventory(), rest.where);
                roastScreen.onEnter();
                gState = GameState::Roast;                       // (closing it comes back here)
            } else if (c == RestScreen::Choice::Craft) {
                // field crafting (Eddie, 2026-12-12: "I want another menu in the bonfire. Field crafting"):
                // recipes.toml station "field", in the cook screen
                cookScreen.open(&player.activeInventory(), "Field crafting", "field", "Make");
                cookScreen.onEnter();
                gState = GameState::Cook;                        // (closing it comes back here)
            } else if (c == RestScreen::Choice::GetUp || menuBack() || gInput.isPressed(InputAction::Jump)) {
                standUp();
                gState = GameState::Playing;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                camera.firstMouse = true;
                gInput.resetMouseDelta(window);
            }

        } else if (gState == GameState::Roast || gState == GameState::Cook) {

            drawWorld();
            ScreenResult r = gState == GameState::Cook ? cookScreen.update(*gRenderer->getUIRenderer(), dt)
                                                       : roastScreen.update(*gRenderer->getUIRenderer(), dt);
            if ((r == ScreenResult::CloseMenu || menuBack() || gInput.isPressed(InputAction::Interact)) && rest.phase == 2) {
                restScreen.onEnter();                            // (roasting or crafting while sat: back to the Rest menu)
                gState = GameState::Rest;
            } else if (r == ScreenResult::CloseMenu || menuBack() || gInput.isPressed(InputAction::Interact)) {
                gState = GameState::Playing;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                camera.firstMouse = true;
                gInput.resetMouseDelta(window);
            }

        } else if (gState == GameState::BuildMenu) {

            drawWorld();
            hud.draw(*gRenderer->getUIRenderer(),
                     player, controller, hands, dev);
            ScreenResult r = buildMenu.update(*gRenderer->getUIRenderer(), dt);
            if (r == ScreenResult::CloseMenu ||
                menuBack()) {
                gState = GameState::Playing;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                camera.firstMouse = true;
                gInput.resetMouseDelta(window);
            }

        } else if (gState == GameState::Inventory) {

            drawWorld();
            hud.draw(*gRenderer->getUIRenderer(),
                     player, controller, hands, dev);
            if (gInput.isPressed(InputAction::SwapWeapon)) player.activeInventory().swapWeapons();
            inventoryScreen.setPauseContext(pauseMenu.isRemote(), player.mode != GameMode::Survival,
                                            here->info.isDevWorld(), lanLine());
            ScreenResult r = inventoryScreen.update(*gRenderer->getUIRenderer(), dt);
            bool justOpened = inventoryOpenedFrame;
            inventoryOpenedFrame = false;
            if (r != ScreenResult::CloseMenu && pauseButton(r, GameState::Inventory)) {
                // a pause button (left panel): done, or another screen opened
            } else if (!justOpened && (r == ScreenResult::CloseMenu ||
                gInput.isPressed(InputAction::Inventory) ||
                gInput.isPressed(InputAction::Interact) ||        // E closes a chest it opened
                menuBack())) {
                gState = GameState::Playing;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                camera.firstMouse = true;
                gInput.resetMouseDelta(window);
            }

        } else if (gState == GameState::Journal) {

            drawWorld();
            ScreenResult r = journalScreen.update(*gRenderer->getUIRenderer(), dt);
            if (r == ScreenResult::CloseMenu || menuBack()) backToMenu();

        } else if (gState == GameState::Map) {

            drawWorld();
            ScreenResult r = mapScreen.update(*gRenderer->getUIRenderer(), dt);
            const bool justOpened = mapOpenedFrame;   // (Eddie, 2026-12-09: "m key ... to open the map is buggy": the
            mapOpenedFrame = false;                   //  press that opened it closed it again in the same frame)
            if (!justOpened && (r == ScreenResult::CloseMenu || menuBack() || gInput.isPressed(InputAction::Map))) {
                if (mapReturn == GameState::Playing) {        // (opened with M: straight back to the game)
                    gState = GameState::Playing;
                    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
                    camera.firstMouse = true;
                    gInput.resetMouseDelta(window);
                } else backToMenu();
            }

        } else if (gState == GameState::Controls) {

            drawWorld();
            ScreenResult r = controlsScreen.update(
                *gRenderer->getUIRenderer(), dt);
            if (r == ScreenResult::CloseMenu) {   // Back or Esc
                backToMenu();
            }

        } else if (gState == GameState::Settings) {

            // The HUD stays visible so toolbar changes show
            // as you drag the sliders
            drawWorld();
            hud.draw(*gRenderer->getUIRenderer(),
                     player, controller, hands, dev);
            ScreenResult r = settingsScreen.update(
                *gRenderer->getUIRenderer(), dt);
            if (r == ScreenResult::CloseMenu ||
                menuBack()) {
                gSettings.save();
                backToMenu();
            }

        } else if (gState == GameState::Character) {

            characterScreen.setInScene(title.on);
            if (title.on) { titleCreator(); titleFrame(dt); }
            if (title.on || !creating) drawWorld();      // (from a plain start menu there's no world to draw)
            UIRenderer* ui = gRenderer->getUIRenderer();
            // Esc while typing a favorite's name only leaves the box
            bool typing = characterScreen.escLeftTyping();
            ScreenResult r = characterScreen.update(*ui, dt);
            bool esc = menuBack() && !typing;
            if (esc) characterScreen.cancel();

            // The turning preview, drawn into the screen's
            // empty right-hand panel
            CharacterScreen::Rect pr = characterScreen.previewRect();
            if (pr.w > 0 && !title.on) {
                bool fitChanged=previewBody->fitView!=characterScreen.previewFit;
                previewBody->fitView=characterScreen.previewFit;
                previewBody->setAppearance(characterScreen.look(),hairMesh(),fitChanged,characterScreen.previewGear);
                AnimInput idle;
                idle.facingYawDeg = 90.0f;     // model faces +Z, toward the preview camera
                // the Animations tab: a game state or a clip
                CharacterScreen::AnimView av = characterScreen.animPreview();
                if (av.active && av.state >= 0) idle = animpreview::stateInput(av.state, av.time);
                if (av.active && av.clip >= 0) { idle.previewClip = av.clip; idle.previewTime = av.time; }
                // what the body holds for it: the sword for combat, the axe for the swing
                std::string held;
                if (av.active && (idle.combat || idle.attack)) held = "sword";
                if (av.active && idle.swing >= 0.0f) held = "axe";
                if (av.active && av.clip >= 0) {
                    const std::string& n = gAnims.info(av.clip).name;
                    if (n.find("Sword") != std::string::npos) held = "sword";
                    if (n.find("TreeChopping") != std::string::npos) held = "axe";
                }
                previewBody->setHeldModel(held);
                auto sample=sound::gAudio.faceOf(sound::SoundDirector::PREVIEW);
                int heldPose=characterScreen.previewReaction();
                previewBody->effects.age=characterScreen.previewHitAge;
                if (int response=characterScreen.previewResponse.pose()) heldPose=response;
                if (characterScreen.previewHitAge<.19f) heldPose=faceCue::Flinch;
                previewBody->setTalk(sample.mouth,heldPose?heldPose:sample.pose);   // the Voice tab's test line
                float gust=float(glfwGetTime());
                float strength=characterScreen.previewWind==2 ? 12.f+6.f*std::sin(4.f*gust) :
                               characterScreen.previewWind==1 ? 4.f+1.5f*std::sin(2.f*gust) : 0.f;
                previewBody->breeze=glm::vec3(strength,0,.2f*strength);
                bool demo=characterScreen.listening();
                float lookAt=characterScreen.previewTurn();
                if (demo) {
                    float t=previewBody->expression.clock;
                    lookAt=32.f*std::sin(t*1.3f);
                    idle.lookPitchDeg=10.f*std::sin(t*1.9f);
                }
                bool speaking=sample.mouth>.04f || previewBody->expression.speech>.04f;
                previewBody->animate(idle,dt,lookAt,!av.active && (demo || speaking));
                charRenderer.drawPreview(*previewBody, pr.x, pr.y, pr.w, pr.h,
                                         gRenderer->getScreenWidth(), gRenderer->getScreenHeight(),
                                         characterScreen.previewTurn(), edgeStyle(),
                                         characterScreen.previewFocus(), characterScreen.previewLight);
            }

            if (r == ScreenResult::CloseMenu || esc) {
                if (creating) {
                    creating = false;
                    closeCreator(characterScreen.wasAccepted());
                } else {
                if (characterScreen.wasAccepted()) {
                    player.appearance = characterScreen.look();
                    saveDefaultCharacter(player.appearance);
                    if (remote) remote->setLook(player.appearance);       // (others on the server see it: Msg::Look)
                    else saveCharacter(portals.inInstance());              // (the character's own file: game/Characters.h)
                    say("character saved");
                }
                backToMenu();
                }
            }

        } else if (gState == GameState::DevMenu) {

            drawWorld();
            UIRenderer* ui = gRenderer->getUIRenderer();
            ScreenResult r = devMenu.update(*ui, dt);
            if (r == ScreenResult::CloseMenu ||
                menuBack()) {
                backToMenu();
            }

        } else if (gState == GameState::Paused) {

            // World stays visible behind the menu
            drawWorld();

            UIRenderer* ui = gRenderer->getUIRenderer();
            pauseMenu.setDevMenuAllowed(player.mode != GameMode::Survival);
            pauseMenu.setDevWorld(here->info.isDevWorld());
            pauseMenu.setLan(lanLine());
            ScreenResult r = pauseMenu.update(*ui, dt);
            pauseButton(r, GameState::Paused);
        }

        gNav.drawFocus(*gRenderer->getUIRenderer());   // the controller's focus, over the menu

        // ── Sound: the ears at the camera; the settings' volumes ─
        sound::gAudio.setMaster(gSettings.masterVolume);
        sound::gAudio.setBus(sound::Bus::Effects, gSettings.effectsVolume);
        sound::gAudio.setBus(sound::Bus::Interface, gSettings.menuVolume);
        sound::gAudio.setBus(sound::Bus::Voices, gSettings.voiceVolume);
        sound::gAudio.setBus(sound::Bus::Music, gSettings.musicVolume);
        // ── The MP3 player (game/MusicPlayer.h): only while you carry one;
        //    a paired radio that's gone (broken, another world) unpairs
        {
            static const uint16_t mp3Id = gItems.find("mp3_player");
            const bool inWorld = gState != GameState::MainMenu && here && here->world;
            const bool carried = inWorld && mp3Id && (player.inventory.count(mp3Id) > 0 || player.devInventory.count(mp3Id) > 0);
            // the ATV you're on is a speaker you can choose (the Output menu); paired, the sound comes from it
            music::gMusic.offerId = 0;
            if (inWorld && player.riding)
                if (const Atv* ra = here->sim.atvById(player.riding)) {
                    music::gMusic.offerId = music::Player::ATV_BIT | ra->id;
                    music::gMusic.offerPos = ra->pos;
                    music::gMusic.offerName = "ATV speakers";
                }
            if (music::gMusic.pairedToAtv()) {
                const Atv* pa = inWorld ? here->sim.atvById(music::gMusic.radio & ~music::Player::ATV_BIT) : nullptr;
                if (pa) music::gMusic.radioPos = pa->pos + glm::vec3(0.0f, 4.0f, 0.0f);
                else music::gMusic.unpair();                                   // (wrecked, called again, another world)
            }
            radioCheckT -= frameTime;
            if (music::gMusic.radio && !music::gMusic.pairedToAtv() && inWorld && radioCheckT <= 0.0f) {
                radioCheckT = 0.5f;
                bool there = false;
                here->structs->forEachInstance([&](const StructureInstance& si) {
                    const StructureType* t = gStructures.get(si.type);
                    if (si.id == music::gMusic.radio && t && t->station == "radio") there = true;
                });
                if (!there) { music::gMusic.unpair(); }
            }
            music::gMusic.update(carried, gSettings.playerVolume);
            if (mp3BookChapter >= 0 && music::gMusic.load != music::Player::Load::Loading) {
                if (music::gMusic.load == music::Player::Load::Ready) music::gMusic.playChapter(mp3BookChapter);
                mp3BookChapter = -1;
            }
            gInput.setDpadTaken(gState == GameState::Playing && (mp3View.open || player.riding));   // (riding: the D-pad's the music's)
        }
        sound::gAudio.setBus(sound::Bus::Ambience, gState == GameState::MainMenu && !title.on ? 0.0f : gSettings.ambienceVolume);
        sound::gAudio.setMuffling(gSettings.soundWalls != 0);
        reelTurns(dt);
        {   // the menus, the ATVs, the golden pole (audio/Moments.h)
            const bool menu = gState != GameState::Playing && gState != GameState::Console && gState != GameState::MainMenu;
            std::string on; const NavCue did = gNav.takeCue(&on);
            sound::gMoments.menus(dt, did, on, menu, gState == GameState::Inventory && inventoryScreen.hasBox());
            const bool shop = gState == GameState::Trade || gState == GameState::Market || gState == GameState::Bank;
            sound::gMoments.coins(shop ? player.activeInventory().count(market::coinId()) : -1);
            if ((gState == GameState::MainMenu && !title.on) || !here->world) sound::gMoments.stopLoops();
            else {
                sound::gMoments.atvs(dt, here->sim.atvs(), camera.position);
                sound::Moments::Pole pl;
                pl.world = here->name(); pl.state = &here->corruption; pl.fading = corruptRed; pl.you = player.position;
                pl.blood = realm::gDungeonKinds.pocket(here->corruption.kind).blood;
                if (here->corruption.glows()) if (const auto* sg = dynamic_cast<const SliceGenerator*>(here->gen.get())) sg->lakeCircle(here->corruption.glowLake, pl.lake);
                sound::gMoments.pole(dt, pl);
            }
        }
        sound::gAudio.setUnderWater(eyeUnderNow);
        sound::gAudio.setListener(camera.position, camera.front, camera.up);
        sound::gAudio.update(dt,
            [&](uint64_t who, glm::vec3& at) { return sound::gSounds.where(who, at, here->sim); },
            [&](int x, int y, int z) -> uint16_t { 
                if (!here->world || (gState == GameState::MainMenu && !title.on)) return 0;
                const uint16_t id = here->world->typeAtVoxel(x, y, z);
                return eyeUnderNow && id == BLOCK_WATER ? (uint16_t)0 : id;      // (under it too: water's what the sound comes through)
            });

        gRenderer->endFrame();
        // F2: the frame as it looks, HUD and all (app/Screenshot.h)
        if (gInput.isPressed(InputAction::Screenshot) && pendingShot.empty()) pendingShot = screenshot::nextPath();
        if (!pendingShot.empty()) {
            // the frame as drawn (bottom row first in GL: flipped here)
            int fw = gRenderer->getScreenWidth(), fh = gRenderer->getScreenHeight();
            std::vector<unsigned char> px((size_t)fw * fh * 3);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadBuffer(GL_BACK);
            glReadPixels(0, 0, fw, fh, GL_RGB, GL_UNSIGNED_BYTE, px.data());
            const bool png = pendingShot.size() > 4 && pendingShot.compare(pendingShot.size() - 4, 4, ".png") == 0;
            if (png) {
                std::vector<uint8_t> top((size_t)fw * fh * 3);
                for (int y = 0; y < fh; y++)
                    std::copy_n(&px[(size_t)(fh - 1 - y) * fw * 3], (size_t)fw * 3, &top[(size_t)y * fw * 3]);
                bool ok = screenshot::writePng(pendingShot, fw, fh, top);
                shotToast = ok ? "Screenshot saved: " + pendingShot : "Couldn't save the screenshot";
                shotToastT = 2.5f;
            } else {                   // the test scripts' shot: a PPM
                std::ofstream out(pendingShot, std::ios::binary);
                out << "P6\n" << fw << " " << fh << "\n255\n";
                for (int y = fh - 1; y >= 0; y--) out.write((const char*)&px[(size_t)y * fw * 3], (std::streamsize)fw * 3);
            }
            std::cout << "shot: " << pendingShot << "\n";
            pendingShot.clear();
        }
        shotToastT = std::max(0.0f, shotToastT - frameTime);
        gpuTimers.mark("hud, menus");
        gpuTimers.endFrame();
        glfwSwapBuffers(window);

        // ── Window title: fps and streaming progress ──────
        titleFrames++;
        titleTimer += frameTime;
        worstFrame  = std::max(worstFrame, frameTime);
        if (!scriptLines.empty()) scriptFrames.push_back(frameTime * 1000.0f);   // (a test script's `frames`)
        if (titleTimer >= 0.5f) {
            if (streamer && gState != GameState::MainMenu) {
                const WorldStreamer::Stats sst = streamer->stats(glm::vec2(camera.position.x, camera.position.z), gStreamVel);
                char title[320];
                int n = std::snprintf(title, sizeof(title),
                    "VoxelRPG  |  %.0f fps  (slowest frame %.0f ms)"
                    "  |  %d chunks drawn%s  |  mesh %.0f ms, gap ahead %.1f",
                    (float)titleFrames / titleTimer,
                    worstFrame * 1000.0f,
                    streamer->meshCount(),
                    streamer->isIdle() ? "" : "  |  loading...",
                    sst.meshMs, sst.gapAhead);

                // A body: live readout for tuning movement
                const GameModeRules rules = player.rules();
                if (rules.hasBody && n > 0 &&
                    n < (int)sizeof(title)) {
                    const char* doing =
                        player.waitingForWorld ? "waiting for chunks"
                      : player.flying          ? "flying"
                      : player.freeze != Human::Freeze::None ? "FREEZE"
                      : player.move == Human::Move::Roll     ? "roll"
                      : player.move == Human::Move::Backstep ? "backstep"
                      : player.move == Human::Move::AirDodge ? "air dodge"
                      : !player.grounded       ? "air"
                      : player.crouching       ? "crouch"
                      : player.sprinting       ? "sprint"
                      :                          "ground";
                    float flat = glm::length(glm::vec2(
                        player.velocity.x, player.velocity.z));
                    std::snprintf(title + n, sizeof(title) - n,
                        "  |  %s  pos %.0f %.1f %.0f"
                        "  speed %.1f  vy %.1f  %s",
                        rules.name,
                        player.position.x, player.position.y,
                        player.position.z, flat,
                        player.velocity.y, doing);
                }
                glfwSetWindowTitle(window, title);
            }
            titleTimer  = 0.0f;
            titleFrames = 0;
            worstFrame  = 0.0f;
        }
    }

    // ── Shutdown ──────────────────────────────────────────
    // Closing the window while in a world still saves it
    // (a dev world only saves when asked, so not that)
    if (title.on) closeTitle();
    else if (gState != GameState::MainMenu && here->world)
        leaveWorld(!here->info.isDevWorld() && !remote);
    music::gMusic.shutdown();                       // (an audiobook's place is saved)
    // the sound device stops here, before the program's globals go: its thread
    // reads the sound bank's recordings (sound::gSfx), and globals are freed
    // in reverse order, the bank before the engine (Eddie's crash 2026-12-02 on
    // quitting: AudioEngine::mix reading address 0x4)
    sound::gAudio.shutdown();

    // Everything that owns OpenGL objects goes before
    // glfwTerminate() destroys the context
    streamer.reset();
    farView.reset();
    playerBody.reset();
    previewBody.reset();
    charRenderer.cleanup();
    dropWoodMeshes();
    props.cleanup();
    dropRenderer.clear();
    portalGrass.clear();
    roofs.cleanup();
    ghost.release();
    trails.release();
    particleRenderer.release();
    skyRenderer.cleanup();
    distantLights.cleanup();
    here->close();
    gRenderer->shutdown();
    gRenderer.reset();
    glfwTerminate();
    return 0;
}
