#pragma once
#include "ItemRegistry.h"
#include "Blueprint.h"
#include "AxeSwing.h"
#include "CubeTool.h"
#include "../entity/Player.h"
#include "../physics/IPhysics.h"
#include "../world/WorldEditor.h"
#include "../world/StructureManager.h"
#include "../world/Woodcutting.h"
#include "../world/Chests.h"
#include "../world/Farms.h"
#include "../world/TerrainOps.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

// ══════════════════════════════════════════════════════════
// WorldActions — what a player's hands do to the world
// ══════════════════════════════════════════════════════════
// The changes themselves, with no keys or mouse: break, dig a
// cube, place a block or plant, open a door, build a piece or a
// blueprint, shape the ground with the hoe, blast, hit with the
// axe. PlayerInteraction (the keys) asks for one as a
// WorldRequest:
//
//   own world   done at once:  act()
//   a server    sent there (net/Protocol.h Request); the server
//               checks it (server/ServerHost.h: the item is
//               carried, the spot in reach, not too many a second)
//               and does the very same act() for that player. The
//               voxels, structures and inventory come back the
//               usual way (Edits, Structures, PlayerState).
//
// Nothing here needs a window, so the dedicated server has it.
// Survival or Test Play is the player's own mode (on a server,
// the server's idea of it), never the request's.
struct WorldRequest {
    enum class Op : uint8_t {
        Break = 1,      // what's aimed at: a voxel, a plant, a piece, a chop
        BreakCube,      // the pickaxe's cube (lo .. hi)
        Place,          // the item used: a block, or a plant / decoration
        Door,           // open / close the door aimed at
        Piece,          // a build piece: name, at lo, turned rot
        Blueprint,      // a whole building: name is its text, at lo, turned rot, style
        Hoe,            // mode (HoeMode) round pos
        Blast,          // an explosion at pos; mode 1: the big one
        AxeHit,         // the blade met voxel pos at point, going dir, speed
        Farm,           // a farm plot at pos: plant, water, harvest (world/Farms.h); the can filled at water or a well
        Eat,            // eat one of the item in hand (its food)
        Rest,           // rest at the bonfire or bed whose structure id is 'name' (on a server: your respawn spot, game/Respawn.h)
        Craft,          // cook, field-craft or roast from what's carried (game/CraftRequest.h: name, item, mode)
        Shop,           // sell, bank, trade at a station (game/ShopRequest.h: all in name)
        Fish,           // a catch landed, a bite, a lure fitted, bait on the hook (game/FishRequest.h: mode)
        Ride,           // an ATV (sim/Atv.h): mode 1 get on (name: its id), 0 get off (ServerHost::ride)
        Plan,           // a Build tab edit (game/PlanRequest.h: the line in name; ServerHost::plan)
        Drop,           // drop pos.x of the item from pack slot pos.y (-1: any), tossed along dir (world/GroundItems.h)
        COUNT
    };
    Op          op = Op::Break;
    uint16_t    item = 0;              // the item used (0: hands)
    glm::ivec3  pos{ 0 }, normal{ 0 };  // the voxel aimed at, the face
    glm::ivec3  lo{ 0 }, hi{ 0 };
    int         rot = 0, mode = 0;
    std::string name;
    std::string spec;                  // Piece: its own sizes and blocks (game/PieceSpec.h)
    BlueprintStyle style;
    glm::vec3   point{ 0.0f }, dir{ 0.0f };
    float       speed = 0.0f;

    static const char* opName(Op o) {
        static const char* N[] = { "?", "break", "cube", "place", "door", "piece", "blueprint", "hoe", "blast", "axe", "farm", "eat", "rest", "craft", "shop", "fish", "ride", "plan", "drop" };
        return (int)o < (int)Op::COUNT ? N[(int)o] : "?";
    }
};

class WorldActions {
public:
    // How far the hands reach, in voxels (25 ≈ 8 ft).
    // Test Play reaches much further for building.
    static constexpr float SURVIVAL_REACH = 25.0f;
    static constexpr float DEV_REACH      = 160.0f;
    // Hoe: raise up to this above your feet, lower to this below
    // (a mound or a ditch, not a tower or a well)
    static constexpr int RAISE_MAX = 6, LOWER_MAX = 6;
    enum class HoeMode : int { Level, Raise, Lower, Path, COUNT };
    // Seconds between hoe strokes and blasts (a server allows no faster)
    static constexpr float HOE_EVERY = 0.25f, BLAST_COOLDOWN = 0.35f;

    RaycastResult target;            // block under the crosshair (act: the request's)
    std::string notice;              // short message ("inventory full")
    float noticeAge = 99.0f;
    // Last tree hit, for the health bar
    std::string treeName;
    float treeHealth = 0.0f, treeMax = 0.0f, treeAge = 99.0f;

    // Felled trees, logs and drops (set by the main loop when a
    // world is open; a server leaves it unset)
    Woodcutting* wood = nullptr;
    GroundItems* ground = nullptr;     // the world's items lying about: what's dropped goes here
    ChestStore*  chests = nullptr;     // a chest's label in the aim text; blueprints keep chest contents
    FarmStore*   farms = nullptr;      // farm plots (world/Farms.h)
    // Each say() also goes here (a server sends it to the player)
    std::function<void(const std::string&)> onSay;

    void say(const std::string& s) { notice = s; noticeAge = 0.0f; if (onSay) onSay(s); }

    // ── Do it ─────────────────────────────────────────────
    // The one way every change happens, here or on a server.
    // 'target' is the request's for the length of it.
    void act(const WorldRequest& r, Player& player, WorldEditor& editor, StructureManager& structs);

    // ── Doors ─────────────────────────────────────────────
    // ── Farms and food ────────────────────────────────────
    // Is this where a watering can is filled: water, or a well
    static bool fillsCan(const WorldEditor& editor, const StructureManager& structs, glm::ivec3 at, glm::vec3 feet = glm::vec3(-1e9f));
    void farmUse(Player& player, WorldEditor& editor, StructureManager& structs, uint16_t item);
    void eat(Player& player, uint16_t item);
    // Out of the pack onto the ground in front of you (Op::Drop)
    void dropItem(Player& player, const WorldRequest& r);

    void toggleDoor(Player& player, StructureManager& structs, EditSource src);

    // ── Builder's Hammer: one piece ───────────────────────
    // r.name the structure type, r.lo where (its anchor), r.rot
    void placePiece(Player& player, StructureManager& structs, const WorldRequest& r, bool survival, EditSource src);

    // ── Builder's Hammer: a blueprint ─────────────────────
    // r.name the blueprint's text (a player's own copies live only
    // on their computer), r.lo its low corner, r.rot, r.style
    void pasteBlueprint(Player& player, WorldEditor& editor, StructureManager& structs, const WorldRequest& r,
                        bool survival, EditSource src);
    static constexpr size_t MAX_BLUEPRINT_PARTS = 2000;

    // ── Hoe ───────────────────────────────────────────────
    // Every shape comes from world/TerrainOps.h, the same
    // functions the console's flatten and the village roads use.
    // Buildings are kept. 'level' is where the player stands.
    void hoe(Player& player, WorldEditor& editor, StructureManager& structs, const ItemDef& held, HoeMode mode);

    // ── Blast wand ────────────────────────────────────────
    // A crater, and a push on the player if close (game/DevTools.h
    // explode does the same for the dev tool)
    static constexpr float EXPLOSION_PUSH = 60.0f;
    void blast(WorldEditor& editor, glm::vec3 centre, float radius, Player* player);

    // ── Axe hits ──────────────────────────────────────────
    // The blade went into a voxel (game/AxeSwing.h). Damage from
    // the edge's speed:
    //   a tree's wood   health down; at 0 it falls
    //   a fallen log    health down, wood dropped on the ground
    //   anything else   a thunk and some chips, no damage
    // Test Play fells and breaks up in one go.
    void hitWithAxe(Player& player, StructureManager& structs, WorldEditor& editor,
                    const axeswing::BladeHit& hit, float toolPower);

    // A chest takes a hit like a tree: at 0 it breaks, its
    // contents spill (StructureManager::onRemoved, main.cpp) and
    // it drops what its entry says
    void hitChest(StructureManager& structs, StructureInstance& s, const StructureType& t, float dmg,
                  glm::vec3 point, glm::vec3 away, uint16_t block, EditSource src);

    // Take a dead tree out of the world and let it fall (away
    // along 'away'), or, with no woodcutting set up, just remove it
    //   who   with no woodcutting (a server: its clients don't see
    //         logs yet), the tree's wood goes straight to them
    void fellTree(StructureManager& structs, StructureInstance& s, glm::vec3 away, EditSource src, Player* who = nullptr);

    // Wood that is part of a natural tree (chopped, not mined)
    static bool isTreeWood(const StructureManager& structs, glm::ivec3 p, uint16_t id) {
        if (id == BLOCK_AIR || id == BLOCK_LEAVES) return false;
        if (gRegistry.get(id).material != "wood") return false;
        return structs.naturalTreeTypeAt(p) != nullptr;
    }

    void devBreak(WorldEditor& editor) {
        if (!target.hit) return;
        editor.apply(WorldEditor::box(target.blockPos, target.blockPos,
                                      BLOCK_AIR, EditSource::Dev, "break"));
    }

    // Break every voxel in the cube, except indestructible
    // ones and anything belonging to a door, building piece or
    // tree. Survival: the voxels go into the inventory.
    void breakCube(Player& player, WorldEditor& editor, StructureManager& structs,
                   const CubeBox& c, bool survival);

    // Break whatever is under the crosshair.
    //   survival — chops do damage, pieces refund their cost,
    //              blocks go into the inventory
    void breakTarget(Player& player, WorldEditor& editor, StructureManager& structs,
                     const ItemDef& held, bool survival);

    // ── Plants (world/Decorations.h) ──────────────────────
    // A plant lives inside its own 4 × 4 square of the world, so
    // its voxels are the plant blocks joined to the one hit,
    // within that square.
    std::vector<glm::ivec3> plantVoxels(WorldEditor& editor, glm::ivec3 p, std::vector<uint16_t>& ids);

    // Break the plant at p. It goes into the inventory: the player
    // inventory in Survival, the dev toolbar in Test Play.
    void breakPlant(Player& player, WorldEditor& editor, glm::ivec3 p, bool survival, bool collect);

    // Ground dug out from under plants: they come up too
    void popPlantsAbove(Player& player, WorldEditor& editor, const EditResult& r, bool survival);

    // Left click with a decoration: plants snap into their 4 × 4
    // square on top of the ground (lily pads on water, reeds into
    // shallow water); bushes and landmarks stand where you click.
    int placeCount = 0;
    void placeDecor(Player& player, WorldEditor& editor, const ItemDef& held, bool survival);

    static int floorDiv(int a, int b) {
        return (a >= 0) ? a / b : -((-a + b - 1) / b);
    }

    void place(Player& player, WorldEditor& editor, uint16_t blockID,
               EditSource src);

    // Does voxel p overlap the player's body cylinder?
    static bool overlapsBody(const Player& pl, glm::ivec3 p);

    // An item used up: the one in hand if it's that, else one
    // from anywhere (a server's idea of the hand can lag a click)
    static void useUp(Player& player, uint16_t item) {
        Inventory& inv = player.activeInventory();
        if (!item) return;
        if (inv.heldDef().id == item) inv.consumeHeld();
        else inv.take(item, 1);
    }
};
