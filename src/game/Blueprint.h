#pragma once
#include "StructureRegistry.h"
#include "ItemRegistry.h"
#include "../world/StructureManager.h"
#include "../world/Chests.h"
#include "../world/TerrainOps.h"
#include "../dungeon/Tile.h"
#include <glm/glm.hpp>
#include <toml++/toml.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// Blueprints — whole buildings, saved and placed as one
// ══════════════════════════════════════════════════════════
// A blueprint is a list of build pieces (structure types from
// structures.toml) with where each sits, not a box of voxels:
// so a pasted house is made of real pieces again (doors open,
// chests hold things, pieces can be swapped or taken down),
// and its materials can be restyled when it goes down
// ("stone walls, tile roof") to suit a village.
//
//   capture   click any piece of a building with the hammer's
//             Copy tab: every piece touching it, and touching
//             those, is saved (Blueprint::capture)
//   paste     the Blueprints tab: aim, T to turn, click. The
//             ground under it is levelled first (TerrainOps)
//   generate  the village generator places the same files
//
// Files: data/blueprints/<name>.toml (see the header written by
// save()). Each part keeps its type name, the low corner of its
// box from the blueprint's low corner, its turn, and for chests
// the items in them, or a loot table to roll instead.
//
// Positions: a part's 'at' is the low corner of its closed
// shape's box (shape(0, rot)), the same box the hammer places.

struct BlueprintPart {
    std::string type;                 // structure type name
    glm::ivec3  at  = { 0, 0, 0 };    // low corner, from the blueprint's low corner
    int         rot = 0;
    std::string spec;                 // a made piece's own sizes (and blocks, in older files) (game/PieceSpec.h)
    int         palette = -1;         // which of the blueprint's palettes it's in (-1: none)
    // chests (structure types with slots)
    std::vector<std::pair<std::string, int>> items;   // item name, count
    std::string loot;                 // a loot table to roll when placed
    std::string label;                // the chest's name, if it had one
};

// How to dress a blueprint when placing it: a material per
// part group ("wall" → "stone", "roof" → "tile"). A group not
// listed, or a material a piece doesn't come in, keeps the
// piece as saved.
struct BlueprintStyle {
    std::map<std::string, std::string> materials;
    bool rollLoot = false;            // chests: roll their loot table (if any) instead of the saved items
    bool sitePrep = true;             // level the ground under it first
    int  sink = 0;                    // voxels its foundations sit below the ground (3 = 1 ft)
    // A palette: a block per role, and a wall finish (outside / inside),
    // laid over every made piece (walls, posts, doors) as it goes down,
    // so one village is whitewash and dark timber, the next fieldstone
    // (data/registry/palettes.toml). Empty: as saved
    PieceSpec palette;
    std::string paletteName;          // its name, for the menu (game/Palettes.h)

    std::string materialFor(const std::string& group) const {
        auto it = materials.find(group);
        return it == materials.end() ? std::string() : it->second;
    }
};

struct BlueprintPlacement {
    uint16_t   type = 0;
    glm::ivec3 origin = { 0, 0, 0 };  // what StructureManager::place takes
    int        rot = 0;
    glm::ivec3 lo = { 0, 0, 0 }, hi = { 0, 0, 0 };   // its box in the world
    size_t     part = 0;              // index into Blueprint::parts
    std::string spec;                 // its own sizes and blocks, the style's palette laid over
};

struct Blueprint {
    std::string name;                 // file name, no extension
    std::string display;
    std::vector<std::string> tags;    // "house", "small", "village", "farm" …
    glm::ivec3  size = { 0, 0, 0 };
    int         front = 2;            // the side its door faces: 0 north (-z), 1 east, 2 south, 3 west
    std::vector<BlueprintPart> parts;
    // The palettes its pieces are made in (blocks and wall finish,
    // game/Palettes.h): the Copy tool keeps one per different look.
    // Ones that never disagree (say the walls' palette and the doors')
    // can be merged into one when the player says so (mergePalettes)
    std::vector<PieceSpec> palettes;
    // A voxel layer (world/VoxelVolume.h, a .vxvol beside the file):
    // raw voxels as well as (or instead of) pieces. Dungeon tiles are
    // made of it
    std::string voxels;
    // A dungeon tile: its [tile] table (dungeon/Tile.h)
    bool isTile = false;
    dungeon::TileInfo tile;

    bool hasTag(const std::string& t) const { return std::find(tags.begin(), tags.end(), t) != tags.end(); }

    // Size once turned q quarter turns
    glm::ivec3 sizeTurned(int q) const { return (q & 1) ? glm::ivec3(size.z, size.y, size.x) : size; }
    // Which way the front faces once turned
    int frontTurned(int q) const { return (front + q) & 3; }

    // What placing it would cost: the parts' costs added up
    // (for the day players may place a whole hut or tent)
    std::map<uint16_t, int> cost(const BlueprintStyle* style = nullptr) const;

    // A part's spec under a style: its own, the palette's blocks (the
    // roles its kind of piece has) and wall finish laid over
    std::string specFor(const BlueprintPart& p, const StructureType& t, const BlueprintStyle* style) const;

    // ── Palettes ──────────────────────────────────────────
    // Two palettes that never set one role (or finish) two ways
    static bool agree(const PieceSpec& a, const PieceSpec& b);
    // Which palettes would go if the ones that agree were merged, as
    // a map old index → new (fewer when some can merge). Greedy: each
    // joins the first earlier group it agrees with all of
    std::vector<int> mergePlan(std::vector<PieceSpec>* merged = nullptr) const;
    // How many palettes merging would save (0: nothing to merge)
    int mergeable() const {
        std::vector<PieceSpec> g;
        mergePlan(&g);
        return (int)palettes.size() - (int)g.size();
    }
    // Merge the palettes that agree. The pieces look the same as
    // before (no two of them disagreed), only grouped; asked for by the
    // player, never done on its own
    int mergePalettes();

    // The type a part becomes under a style
    static uint16_t styled(const BlueprintPart& p, const BlueprintStyle* style);

    // ── Placing ───────────────────────────────────────────
    // Where every part goes with the blueprint's low corner at
    // world voxel 'at', turned q quarter turns (clockwise from
    // above, like VoxelVolume::rotatedY). Parts whose type no
    // longer exists are skipped and named in 'missing'.
    std::vector<BlueprintPlacement> plan(glm::ivec3 at, int q, const BlueprintStyle* style = nullptr,
                                         std::vector<std::string>* missing = nullptr) const;

    // Can it go there? "" if so. With site prep on, the ground
    // will be levelled first, so only other buildings are in
    // the way; without, every piece must fit as it stands.
    static std::string check(const StructureManager& sm, const std::vector<BlueprintPlacement>& plan,
                             bool sitePrep);

    // The box the plan covers (x/z) and its lowest y
    static void extent(const std::vector<BlueprintPlacement>& plan, glm::ivec3& lo, glm::ivec3& hi) {
        lo = glm::ivec3(1 << 30); hi = glm::ivec3(-(1 << 30));
        for (const BlueprintPlacement& p : plan) { lo = glm::min(lo, p.lo); hi = glm::max(hi, p.hi); }
    }

    // Level the ground under it (TerrainOps). Separate so the
    // village generator can prepare a site its own way.
    // The ground isn't levelled flat: it's cut to the floor (the
    // foundations' top) where it's higher, filled to their underside
    // where it's lower, and left between, so the foundations sink into
    // a slope (terrain::seat). Without foundations: levelled to 'sink'
    // above the bottom, as before.
    static EditBatch sitePrep(const StructureManager& sm, const ChunkManager& world,
                              const std::vector<BlueprintPlacement>& plan, EditSource src, int feather = 4,
                              int sink = 0);
    // The floor level of a plan: the top of its lowest foundations
    // (their underside is the plan's bottom); the bottom if it has none
    static int floorOf(const std::vector<BlueprintPlacement>& plan);
    // How tall its foundations are (voxels; 0: none): what a slope can sink into
    int foundationHeight() const;

    // Put it in the world. Returns the instances made (parallel
    // to how many parts went down). Chests get their saved
    // items, or their loot table rolled if style->rollLoot.
    std::vector<uint32_t> paste(StructureManager& sm, WorldEditor& editor, ChestStore* chests,
                                const std::vector<BlueprintPlacement>& plan, EditSource src,
                                const BlueprintStyle* style = nullptr, std::string* why = nullptr) const;

    // ── Capturing ─────────────────────────────────────────
    // Every built piece connected to 'seed' (touching, side or
    // top), up to 'limit' pieces. Trees and other natural things
    // are left out. False (and why) if there is nothing to save.
    static bool capture(const StructureManager& sm, uint32_t seed, const ChestStore* chests,
                        Blueprint& out, std::string& why, size_t limit = 600,
                        glm::ivec3* worldLo = nullptr);

    // Build order: foundations, then upward; doors after the
    // doorways they hang in
    static void sortParts(Blueprint& bp);

    // The side with a door (or doorway) nearest it
    static int guessFront(const Blueprint& bp);

    // ── Files ─────────────────────────────────────────────
    bool save(const std::string& path) const;
    // As text (the file's contents: a server is sent this)
    std::string text() const { std::ostringstream s; write(s); return s.str(); }
    bool fromText(const std::string& t, std::string& why) {
        try { readTable(toml::parse(t), "", why); return true; }
        catch (const toml::parse_error& e) { why = std::string(e.description()); return false; }
    }
    void write(std::ostream& f) const;

    bool load(const std::string& path, std::string& why);
    void readTable(const toml::table& tbl, const std::string& stem, std::string& why);
};

// ══════════════════════════════════════════════════════════
// The blueprints on disk (data/blueprints), reloaded with F6
// ══════════════════════════════════════════════════════════
class BlueprintLibrary {
public:
    static constexpr const char* DIR = "data/blueprints";

    int load(const std::string& dir = DIR);

    const std::vector<Blueprint>& list() const { return all; }
    const Blueprint* find(const std::string& name) const {
        for (const Blueprint& b : all) if (b.name == name) return &b;
        return nullptr;
    }
    std::vector<const Blueprint*> withTag(const std::string& tag) const {
        std::vector<const Blueprint*> out;
        for (const Blueprint& b : all) if (b.hasTag(tag)) out.push_back(&b);
        return out;
    }

    // Save (or replace) one and keep it in the list
    bool save(Blueprint bp, const std::string& dir = DIR) {
        if (!bp.save(dir + "/" + bp.name + ".toml")) return false;
        for (Blueprint& b : all) if (b.name == bp.name) { b = std::move(bp); return true; }
        all.push_back(std::move(bp));
        return true;
    }

    // A free name: base, base_2, base_3 …
    std::string freeName(const std::string& base) const {
        if (!find(base)) return base;
        for (int i = 2;; i++) if (!find(base + "_" + std::to_string(i))) return base + "_" + std::to_string(i);
    }

private:
    std::vector<Blueprint> all;
};

inline BlueprintLibrary gBlueprints;
