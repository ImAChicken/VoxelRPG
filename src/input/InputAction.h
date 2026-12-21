#pragma once

// Master list of all player actions
// Never use GLFW key codes directly in gameplay code
// Always go through InputManager::isHeld / isPressed
// Rebind any action by editing data/controls/keyboard.toml

enum class InputAction {

    // ── Movement ─────────────────────────────────────────
    MoveForward,
    MoveBackward,
    StrafeLeft,
    StrafeRight,
    Jump,
    Crouch,
    Sprint,
    Roll,           // ground dodge / aerial dodge

    // ── Combat actions ───────────────────────────────────
    UseLeft,        // primary attack / place block
    UseRight,       // secondary attack / remove block
    Block,          // hold = guard, tap = timed block
    DrawWeapon,     // toggle draw/sheathe
                    // switches survival ↔ combat mode

    // ── Interaction ──────────────────────────────────────
    Interact,       // use/open/talk
    DropItem,       // in the inventory: drop what's under the pointer (one; Ctrl: the stack)
    LedgeGrab,      // burst to face, hang, second press = lift
    BuildCamera,    // the hammer's Build tab: the build camera over the ground on / off
    BuildView,      // … in it: everything / walls up / walls down (the cutaway)

    // ── Toolbar ──────────────────────────────────────────
    Inventory,      // open full inventory
    Map,            // the map (ui/MapScreen.h): M
    ToolbarNext,    // scroll down / next slot
    ToolbarPrev,    // scroll up / prev slot
    ToolbarSlot1,
    ToolbarSlot2,
    ToolbarSlot3,
    ToolbarSlot4,
    ToolbarSlot5,
    ToolbarSlot6,
    ToolbarSlot7,
    ToolbarSlot8,
    ToolbarSlot9,
    ToolbarSlot10,
    CycleOffhand,   // the left hand: off-hand 1, off-hand 2, empty (the pad's D-pad up)
    SwapWeapon,     // combat: the next weapon set (game/CombatKit.h)
    LockOn,         // hold the camera on an enemy (game/LockOn.h)

    // ── Combat layout (game/CombatKit.h) ─────────────────
    UseSlotX,       // use the item in the X / Y / B slot
    UseSlotY,
    UseSlotB,
    CycleSlotX,     // the next item in that slot
    CycleSlotY,
    CycleSlotB,
    QuickLayer,     // held: the slot keys pick one of the 8 quick options instead
    LightAttack,    // out of combat: the right hand's weapon (or rod) swings its light chain (the pad's RB; game/Hands.h)

    // ── Camera ───────────────────────────────────────────
    CameraToggle,   // first/third person toggle F5

    // ── Dev mode ─────────────────────────────────────────
    ToggleFly,      // V — fly on/off in dev mode
    ToggleDebug,    // F3 — debug overlay
    ToggleConsole,  // ` — dev console
    GamemodeCycle,  // F4 — cycle gamemodes
    ReloadRegistry, // F6 — hot reload blocks.toml
    ReloadPack,     // F7 — hot reload resource pack
    PickBlock,      // middle click — copy the block you look at
    Undo,           // Z — undo the last dev edit
    Redo,           // Y — redo
    BrushBigger,    // = — dev brush / explosion radius up
    BrushSmaller,   // - — dev brush / explosion radius down
    NudgeForward,   // ↑ — move the paste away / tool size up
    NudgeBack,      // ↓ — move the paste closer / tool size down
    NudgeLeft,      // ← — move the paste left
    NudgeRight,     // → — move the paste right
    NudgeUp,        // Page Up — move the paste up
    NudgeDown,      // Page Down — move the paste down
    ToolCancel,     // Backspace — release a locked paste / cancel a prompt
    RotatePiece,    // T — turn the hammer's structure a quarter turn
    ToolAlt,        // held: the nudge keys go up / down instead (the pad's Y with a tool)

    // ── System ───────────────────────────────────────────
    Pause,
    Screenshot,

    // Always last — used for array sizing
    COUNT
};
