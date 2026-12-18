#pragma once
#include "ItemRegistry.h"
#include <string>

// ══════════════════════════════════════════════════════════
// What the buttons do with what's in hand, out of combat stance
// ══════════════════════════════════════════════════════════
// (Eddie, 2026-12-03/04) By the item's type, the same table for both
// hands:
//   the right hand   RT / right click uses it; a melee weapon (and the
//                    fishing rod) also swings its light chain on RB, the
//                    right shoulder (the mouse: left click, while the
//                    left hand is empty), as in combat
//   the left hand    LT / left click uses it
//   nothing in the left hand: LT / left click interacts (as E does,
//                    and Start + LB; E stays)
// When both hands want one button, the left hand's item has it, except
// where the right hand's item takes over the controls: the Builder's
// Hammer, the dev tools, the hoe, the axe and digging tools, a block or
// a decoration (blocks keep left click to place, right click to break),
// and the fishing rod while its line is out. Combat stance has its own
// layout (game/CombatKit.h) and isn't this.
// GL-free: PlayerController, PlayerInteraction, main.cpp and the HUD
// read it, and controls_test checks it.
namespace hands {

enum class Kind : uint8_t {
    Nothing,
    Melee,        // a one-handed weapon: swings (RB light, RT heavy); in the left hand, guards
    TwoHanded,    // a greatsword, a bow: swings; the left hand should be empty
    Shield,       // left hand: guards (a timed press parries)
    Spellbook,    // casts
    Grapple,      // thrown; held, swings
    Drink,        // drunk (game/Drinks.h)
    Can,          // thrown (an Empty Can)
    Food,         // eaten
    Music,        // the MP3 player: its menu
    Rod,          // the fishing rod: casts and reels (RT); RB swings
    OwnControls,  // the hammer, dev tools, hoe, axe, digging tools, watering can, blast wand: their own buttons
    Placeable,    // a block or a decoration: left click places, right click breaks (as before)
    Other,        // anything else: nothing on its own (right click breaks, as before)
};

inline Kind kindOf(const ItemDef& d) {
    if (!d.valid()) return Kind::Nothing;
    if (d.is(IC_DEV)) return Kind::OwnControls;
    if (d.tool == ToolKind::FishingRod) return Kind::Rod;
    if (d.tool == ToolKind::MusicPlayer) return Kind::Music;
    if (d.tool == ToolKind::Hammer || d.tool == ToolKind::Hoe || d.tool == ToolKind::Axe || d.tool == ToolKind::Pickaxe ||
        d.tool == ToolKind::Shovel || d.tool == ToolKind::Blast || d.waterCan > 0) return Kind::OwnControls;
    if (d.shield) return Kind::Shield;
    if (d.grappleRange > 0.0f) return Kind::Grapple;
    if (d.is(IC_SPELLBOOK)) return Kind::Spellbook;
    if (d.drink()) return Kind::Drink;
    if (d.cast == "throw_can") return Kind::Can;
    if (d.is(IC_WEAPON)) return (d.twoHanded || d.moveset == "greatsword" || d.moveset == "bow") ? Kind::TwoHanded : Kind::Melee;
    if (d.food()) return Kind::Food;
    if (d.is(IC_BLOCK) || d.is(IC_DECOR)) return Kind::Placeable;
    return Kind::Other;
}

// What a press does
enum class Act : uint8_t {
    None,
    Interact,     // as E
    Light,        // a light attack (the weapon's light chain)
    Heavy,        // a heavy attack (held: charges)
    Guard,        // held: guard (a timed press: parry)
    Use,          // the item's own use: cast, throw, drink, eat, its menu (by kind)
    Fish,         // the rod: cast / reel (game/Fishing.h, main.cpp)
    Tool,         // the right hand's item's own controls (the hammer, a block's place / break …)
};

// The three buttons out of combat, and which hand's item each acts with
struct Buttons {
    Act left = Act::None, right = Act::None, shoulder = Act::None;
    bool leftWithLeftHand = false;    // the left button acts with the left hand's item (else the right's, or none)
    bool takenOver = false;           // the right hand's item has the buttons (its own controls)
    bool mouseLeftSwings = false;     // with the mouse, left click is the light attack (RB's), not interact
};

// rodOut: the fishing rod's line is in the water (its buttons are the rod's)
inline Buttons resolve(const ItemDef& right, const ItemDef& left, bool rodOut = false) {
    Buttons b;
    const Kind r = kindOf(right), l = kindOf(left);
    // the right hand's item, on its buttons
    switch (r) {
    case Kind::Melee: case Kind::TwoHanded: b.right = Act::Heavy; b.shoulder = Act::Light; break;
    case Kind::Rod:   b.right = Act::Fish; b.shoulder = rodOut ? Act::None : Act::Light; break;
    case Kind::Spellbook: case Kind::Grapple: case Kind::Drink: case Kind::Can: case Kind::Food: case Kind::Music:
        b.right = Act::Use; break;
    case Kind::OwnControls: case Kind::Placeable: b.right = Act::Tool; break;
    default: break;
    }
    // taken over: the right hand's item has the left button too
    if (r == Kind::OwnControls || r == Kind::Placeable || (r == Kind::Rod && rodOut)) {
        b.takenOver = true;
        b.left = r == Kind::Rod ? Act::Fish : Act::Tool;
        return b;
    }
    // the left hand's item has the left button (first, when both want it)
    switch (l) {
    case Kind::Nothing:
        b.left = Act::Interact;
        b.mouseLeftSwings = b.shoulder == Act::Light;      // (no shoulder on a mouse: left click swings)
        return b;
    case Kind::Melee: case Kind::Shield: b.left = Act::Guard; break;
    case Kind::Spellbook: case Kind::Grapple: case Kind::Drink: case Kind::Can: case Kind::Food: case Kind::Music:
        b.left = Act::Use; break;
    default: b.left = Act::None; break;                    // (a block, a tool, a rod in the left hand: nothing)
    }
    b.leftWithLeftHand = b.left != Act::None;
    return b;
}

// A short word for an act with an item (the HUD's button hints)
inline std::string word(Act a, const ItemDef& d) {
    switch (a) {
    case Act::Interact: return "interact";
    case Act::Light: return "swing";
    case Act::Heavy: return "heavy";
    case Act::Guard: return d.shield ? "guard / parry" : "guard";
    case Act::Fish: return "cast / reel";
    case Act::Use:
        switch (kindOf(d)) {
        case Kind::Spellbook: return "cast";
        case Kind::Grapple: return "grapple";
        case Kind::Drink: return "drink";
        case Kind::Can: return "throw";
        case Kind::Food: return "eat";
        case Kind::Music: return "music";
        default: return "use";
        }
    default: return std::string();
    }
}

} // namespace hands
