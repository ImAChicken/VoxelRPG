#pragma once
#include "Hands.h"
#include "DevTools.h"
#include "ItemRegistry.h"
#include "../entity/Player.h"
#include "../input/InputManager.h"
#include "../physics/IPhysics.h"
#include "../render/Camera.h"
#include "../world/WorldEditor.h"
#include "../world/StructureManager.h"
#include "../world/Woodcutting.h"
#include "../world/Chests.h"
#include "../world/TerrainOps.h"
#include "../world/PlanManager.h"
#include "AxeSwing.h"
#include "BuildTool.h"
#include "WorldActions.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>
#include <functional>
#include <string>

// ══════════════════════════════════════════════════════════
// PlayerInteraction — what the player's hands do to the world
// ══════════════════════════════════════════════════════════
// Runs each frame while the player has a body and the mode
// allows world interaction (Survival stance, Test Play).
// Combat stance only gets interactOnly (E: doors, chests): weapons stay in combat.
//
// Buttons (from keyboard.toml):
//   right click   break (use_right "remove")
//   left click    place the held block, or use the held tool
//   middle click  pick: copy the block you look at
//
// The axe is different: it is swung, Valheim style (left click,
// hold to keep swinging), and what it hits is found by tracing
// its blade through the world (game/AxeSwing.h; the main loop
// calls axeHit()). Trees fall over and become logs
// (world/Woodcutting.h).
//
// Pickaxes break a whole cube (the item's "cube" size, see
// game/CubeTool.h): on a grid of that size, or off the grid
// while Shift is held. Doors, building pieces and trees are
// still taken down whole, as with any other tool.
//
// Survival
//   Breaking takes time: block hardness, sped up by the
//   right tool (pickaxe on stone, shovel on dirt, axe on
//   wood). The block goes into the player inventory.
//   Placing uses one block up.
// Test Play
//   Breaking is instant and drops nothing; placing never
//   runs out. Holding a button repeats. Dev tools do their
//   own thing (game/DevTools.h).
//
// Every change goes through WorldEditor with source Player
// (Survival) or Dev (Test Play).
class PlayerInteraction : public WorldActions {
public:
    // Does the tool in hand take more of the pad (its tool layer:
    // B lets go, the D-pad moves, Y up / down — input/PadLayout.h)
    static bool takesPad(const Player& p);

    // How far the hands reach, in voxels (25 ≈ 8 ft).
    // Test Play reaches much further for building.
    // Held button repeat in Test Play, seconds
    static constexpr float DEV_REPEAT     = 0.18f;

    // ── Results the HUD reads ─────────────────────────────
    // (target, notice, the tree bar: WorldActions)
    float breakProgress = 0.0f;      // 0..1 while digging

    // What the crosshair is on, if it is part of a structure:
    // "Wooden Door  (E: open)"
    std::string aimLabel;

    // Builder's Hammer preview (drawn by the main loop)
    bool        hammerActive = false;   // hammer held this frame
    PlanManager* plans = nullptr;       // the world's building plans (the hammer's Build tab; on a server's client its copy: Msg::Plans)
    // Blueprint and Copy modes: the boxes of every piece, to outline
    std::vector<std::pair<glm::ivec3, glm::ivec3>> previewBoxes;
    bool        previewHas   = false;   // there is a spot to show
    glm::ivec3  previewSpot  = {0, 0, 0};
    std::string previewWhy;             // "" = can place, else why not

    // Set when the hammer's right click asks for the build menu
    bool wantBuildMenu = false;
    // The hammer taking a piece down (held right button): s held so far
    // (< 0: not held), the piece, and whether it's done this hold
    static constexpr float DISMANTLE_HOLD = 0.6f;
    float    dismantleHeld = -1.0f;
    uint32_t dismantleId = 0;
    bool     dismantleDone = false;
    float dismantleProgress() const { return dismantleId && !dismantleDone && dismantleHeld >= 0.0f ? std::min(1.0f, dismantleHeld / DISMANTLE_HOLD) : -1.0f; }

    // Cube tools (pickaxe, dev Cube Tool): outlines to draw
    bool    cubeBreakShown = false, cubePlaceShown = false;
    CubeBox cubeBreak, cubePlace;

    std::function<void(const std::string&)> log =
        [](const std::string&) {};

    // On a server's client: every change is sent there as a
    // request (WorldRequest) and done by the server, with the same
    // WorldActions::act. Unset: done here.
    std::function<void(const WorldRequest&)> remote;
    // A chest E was pressed on (structure instance id; main.cpp
    // opens it in the inventory screen and sets this back to 0)
    uint32_t openChest = 0;
    // A station E was pressed on (workbench, forge …; main.cpp
    // opens its menu and sets this back to 0)
    uint32_t openStation = 0;
    // A bonfire or bed E was pressed on (tag "rest" or "bed"):
    // main.cpp heals the player and makes it their spawn point
    uint32_t restAt = 0;
    // Resting is held, not pressed (Eddie, 2026-12-12: "players hold interact to rest at a
    // bonfire"): how long E has been held on the same fire or bed, and which
    static constexpr float REST_HOLD = 0.5f;
    float restHold = 0.0f;
    uint32_t restHoldOn = 0;
    float frameScale = 1.0f;         // this frame's length in 60ths of a second (main.cpp sets it: the hold counts in real time)
    // the hold's progress, after the label: "  [####----]"
    std::string holdBar() const {
        if (restHold <= 0.0f) return "";
        const int n = std::clamp((int)(restHold / REST_HOLD * 8.0f), 0, 8);
        return "  [" + std::string((size_t)n, '#') + std::string((size_t)(8 - n), '-') + "]";
    }

    // Look for the block under the crosshair. Call every
    // frame a body exists, before update().
    //   eyes — where the reach is measured from
    void aim(const Camera& camera, glm::vec3 eyes,
             const IPhysics& physics, bool devReach);

    void clearTarget() {
        target = RaycastResult();
        breakProgress = 0.0f;
    }

    // ── Farms: interact on a plot plants, waters, harvests ─
    // (on a server's client there are no plans here: anything that looks
    // like a plot is sent, the server knows). True when it's a plot or the
    // can can be filled here
    bool farmKeys(Player& player, WorldEditor& editor, StructureManager& structs, const ItemDef& held, const StructureInstance* aimed);

    // ── E: doors, chests, stations ────────────────────────
    // (also in a fight: interactOnly, the hands' other uses off)
    void interactAimed(Player& player, WorldEditor& editor, StructureManager& structs, StructureInstance* aimed);
    // In a fight (combat stance, a weapon drawn): only what E does, and the
    // label of what it would do, so doors, chests and gates still work
    void interactOnly(Player& player, WorldEditor& editor, StructureManager& structs);

    void update(Player& player, WorldEditor& editor, DevTools& dev,
                StructureManager& structs, BuildTool& build, float dt);


    // ── Axe hits ──────────────────────────────────────────
    // The main loop traces the blade (game/AxeSwing.h); what it
    // met is done here, or asked of the server
    void axeHit(Player& player, StructureManager& structs, WorldEditor& editor,
                const axeswing::BladeHit& hit, float toolPower);

    // A request about what's aimed at
    WorldRequest request(WorldRequest::Op op, uint16_t item) const;
    // Done here, or sent to the server
    void submit(const WorldRequest& q, Player& player, WorldEditor& editor, StructureManager& structs);
    // Each request made, after (the game plays its sound: audio/SoundDirector.h).
    // before: the block that was at q.pos; placed: the block put down, if any
    std::function<void(const WorldRequest&, uint16_t before, uint16_t placed)> onRequest;

    // While the copy prompt is up, 1 and 2 answer it instead
    // of picking toolbar slots
    static bool blocksToolbarKeys(const DevTools& dev) { return dev.copyPending; }

private:
    float breakTimer = 0.0f, placeTimer = 0.0f;
    glm::vec3 lookDir = {0, 0, -1};
    glm::vec3 lookFrom{ 0.0f };     // where the aim's ray starts (the camera)
    // Hold-to-repeat timers for the nudge keys
    float nudgeTimers[7] = {};

    // Pressed: true now. Held: true again after a pause,
    // then every 'every' seconds.
    bool repeatKey(InputAction a, float& timer, float dt, float every = 0.07f);

    // Arrow / Page keys and the copy prompt, per dev tool
    // Tool alt held (the pad's Y, Right Alt): forward / back go up / down
    static glm::ivec3 altFwd(glm::ivec3 fwd) { return gInput.isHeld(InputAction::ToolAlt) ? glm::ivec3(0, 1, 0) : fwd; }

    void devToolKeys(DevTools& dev, DevToolKind tool, const Player& player,
                     float dt);
    glm::ivec3 digging = {0, -1, 0};   // block being dug


    // Pressed: act now. Held: act again every DEV_REPEAT.
    template <typename Fn>
    void devRepeat(InputAction button, float& timer, float dt, Fn&& act) {
        if (gInput.isPressed(button)) { act(); timer = DEV_REPEAT * 1.8f; return; }
        if (!gInput.isHeld(button)) return;
        timer -= dt;
        if (timer <= 0.0f) { act(); timer = DEV_REPEAT; }
    }


    // ── Cube digging ──────────────────────────────────────
    glm::ivec3 cubeDigging = {0, -1, 0};   // lo corner of the cube being dug
    int   cubeDiggingSize = 0;
    float cubeNeed = 0.0f;                 // seconds for that cube


    // Survival: hold the button on a cube until its time has
    // run — as long as its hardest voxel would take alone, so
    // a cube of stone digs as fast as one stone voxel used to.
    bool cubeDigTimer(WorldEditor& editor, const ItemDef& held, float dt);


    // Survival digging: hold the button on one block until
    // its time (hardness, sped up by the right tool) has run.
    // True on the frame it finishes.
    bool digTimer(const ItemDef& held, float dt);



    // "Wooden Door (E: open)" etc. for the HUD
    void describeAim(StructureManager& structs, StructureInstance* s);

    // ── Builder's Hammer ──────────────────────────────────
    void hammerKeys(Player& player, WorldEditor& editor, StructureManager& structs, BuildTool& build,
                    bool survival, EditSource src, float dt);

    // ── Hoe ───────────────────────────────────────────────
    // Valheim style: T picks what it does, left click (held:
    // repeated) does it round where you aim. Every shape comes
    // from world/TerrainOps.h, the same functions the console's
    // flatten and the village roads use. Buildings are kept.
    HoeMode hoeMode = HoeMode::Level;           // (WorldActions: the modes, RAISE_MAX / LOWER_MAX)
    float   hoeTimer = 0.0f, blastCooldown = 0.0f;
    static const char* hoeName(HoeMode m);

    void hoeKeys(Player& player, WorldEditor& editor, StructureManager& structs, const ItemDef& held, float dt);

    // ── Hammer, Copy tab: click a building to save it ─────
    uint32_t  copyFor = 0;          // the piece the outline was worked out for
    Blueprint copyShown;
    glm::ivec3 copyLo{ 0 };

    std::string mergeAsk;          // a just-copied blueprint whose palettes could merge (asking)

    // ── The Build tab: buildings as plans (world/PlanManager.h) ──
    void planKeys(BuildTool& build, StructureManager& structs);
    void planDo(const std::string& line);     // a Build tab edit (game/PlanRequest.h): here, or asked of the server
    int  railsSent = -1;                      // (on a server: the railings default it was last told)

    void copyKeys(StructureManager& structs, BuildTool& build);

    // ── Hammer, Blueprints tab: place a whole building ────
    void blueprintKeys(Player& player, WorldEditor& editor, StructureManager& structs, BuildTool& build,
                       bool survival, EditSource src, float dt);


    // Middle click. Test Play: the block goes into the held
    // slot (or the first empty one) and becomes the dev
    // tools' material. Survival: select it if you have it.
    void pickBlock(Player& player, DevTools& dev, uint16_t blockID,
                   bool survival);
};
