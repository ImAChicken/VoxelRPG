#pragma once
#include "WorldEditor.h"
#include "../chunk/TerrainGenerator.h"
#include "../game/StructureRegistry.h"
#include "../physics/RigidVoxelBody.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// ══════════════════════════════════════════════════════════
// StructureManager — multi-block structures as single objects
// ══════════════════════════════════════════════════════════
// A structure instance is one placed copy of a structure type
// (game/StructureRegistry.h): a foundation, a wall, a door, a
// tree. Its voxels are ordinary blocks in the chunks; the
// instance records type, position, rotation and state, so it
// can tell which voxels are its own.
//
// What instances make possible:
//   - a door opens and closes as one piece (E)
//   - a tree is chopped as one thing: chops take health away
//     (health comes from the registry) and at 0 the whole
//     tree comes down
//   - building pieces stand on foundations: each piece knows
//     what holds it up, so removing a foundation brings down
//     everything resting on it
//
// Natural trees are not stored: the generator can find them
// from the seed. The first chop turns one into a real
// instance so its health is remembered.
//
// Every voxel change goes through WorldEditor, tagged with
// its source like any other edit.
//
// Saved per world in saves/<world>/structures.dat.
//
// Not handled yet: edits made with dev tools (fill, brush,
// explosions) do not update instances they cut through.
struct StructureInstance {
    uint32_t   id      = 0;
    uint16_t   type    = 0;
    glm::ivec3 origin  = {0, 0, 0};   // world position of the shape's anchor
    int        rot     = 0;           // quarter turns
    int        state   = 0;           // doors: 0 closed, 1 open
    float      health  = 0.0f;        // trees
    uint32_t   support = 0;           // instance holding this one up (0 = ground)
    bool       natural = false;       // a generated tree
    float      age     = 0.0f;        // s since it was placed (types with a lifetime: StructureManager::tick)
    int        cellX = 0, cellZ = 0;  // natural trees: grid cell
    std::string spec;                 // a made piece's own sizes and blocks (game/PieceSpec.h;
                                      // normalized: "" is the type as it is)
};

class StructureManager {
public:
    StructureManager(ChunkManager& w, WorldEditor& ed, const TerrainGenerator& g)
        : world(w), editor(ed), gen(g) {}

    std::function<void(const std::string&)> log = [](const std::string&) {};

    // ── Looking things up ─────────────────────────────────
    const StructureInstance* get(uint32_t id) const {
        auto it = instances.find(id);
        return it == instances.end() ? nullptr : &it->second;
    }
    StructureInstance* get(uint32_t id) {
        auto it = instances.find(id);
        return it == instances.end() ? nullptr : &it->second;
    }
    const StructureType* typeOf(const StructureInstance& s) const {
        return gStructures.get(s.type);
    }
    // Its shape in a state (its own, for a piece with its own spec)
    static const VoxelVolume& shapeOf(const StructureInstance& s, int state) {
        return gStructures.shape(s.type, s.spec, state, s.rot);
    }

    // The voxel box an instance covers, [lo, hi]
    void bounds(const StructureInstance& s, glm::ivec3& lo, glm::ivec3& hi) const;

    // Does this instance own world voxel p in its current state?
    bool owns(const StructureInstance& s, glm::ivec3 p) const;

    // The instance that world voxel p belongs to, or nullptr.
    // Also finds natural trees (without creating them).
    StructureInstance* instanceAt(glm::ivec3 p) {
        return const_cast<StructureInstance*>(
            static_cast<const StructureManager*>(this)->instanceAt(p));
    }
    const StructureInstance* instanceAt(glm::ivec3 p) const;

    // Can a foundation sink into this voxel? Ground (earth,
    // stone, sand, snow, water, leaves) yes; wood and other
    // structures no.
    bool foundationCanReplace(glm::ivec3 p, uint16_t here) const;

    // Same, but a generated tree that has never been touched
    // is turned into an instance (so its health can drop)
    StructureInstance* instanceOrNaturalTree(glm::ivec3 p);

    // ── Clearing generated trees from an area ─────────────
    // Generated trees live only in the seed until someone chops one,
    // so a tool that clears ground can't find them among the
    // instances. This asks the generator for every tree whose trunk
    // stands in [lo, hi] (x, z), and for each one `want` says yes to
    // takes it out: its voxels only where the world still holds them
    // (a player's build in its place stays), nothing below its base
    // (roots stay buried), and its cell marked so it never comes back.
    // Trees already made instances (chopped at) go the same way.
    // Returns how many went.
    template <class Want>
    int clearTrees(glm::ivec2 lo, glm::ivec2 hi, Want want, EditSource src, const std::string& label = "clear trees",
                   std::vector<glm::ivec3>* kept = nullptr) {
        const int C = TerrainGenerator::treeCell();
        auto floorDiv = [](int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); };
        EditBatch b; b.source = src; b.label = label; b.undoable = src == EditSource::Dev;
        int n = 0;
        // (counted only if it was really there: the world may have been
        // edited, or never had the generator's trees)
        auto present = [&](glm::ivec3 b) {
            for (int y = b.y; y <= b.y + 2; y++) if (gRegistry.get(world.typeAtVoxel(b.x, y, b.z)).material == "wood") return true;
            return false;
        };
        static const uint16_t GRASS = gRegistry.getIDByName("grass"), DIRT = gRegistry.getIDByName("dirt");
        auto erase = [&](const StructureInstance& s) {
            const StructureType* t = typeOf(s);
            if (!t) return;
            const VoxelVolume& v = shapeOf(s, s.state);
            glm::ivec3 o = s.origin - v.anchor;
            for (int y = 0; y < v.size.y; y++)
            for (int z = 0; z < v.size.z; z++)
            for (int x = 0; x < v.size.x; x++) {
                uint16_t id = v.at(x, y, z);
                if (id == BLOCK_AIR) continue;
                glm::ivec3 p = o + glm::ivec3(x, y, z);
                if (world.typeAtVoxel(p.x, p.y, p.z) != id) continue;
                // the roots stay buried; the top of their flare, at the ground, back to soil
                if (p.y < s.origin.y) { if (p.y >= s.origin.y - 2) b.set(p.x, p.y, p.z, p.y == s.origin.y - 1 ? (GRASS ? GRASS : DIRT) : DIRT); continue; }
                b.set(p.x, p.y, p.z, BLOCK_AIR);
            }
        };
        // instances first (trees someone has already started on)
        std::vector<uint32_t> made;
        std::unordered_set<int64_t> live;
        for (auto& [id, s] : instances) if (s.natural) live.insert(cellKey(s.cellX, s.cellZ));
        for (auto& [id, s] : instances)
            if (s.natural && s.origin.x >= lo.x && s.origin.x <= hi.x && s.origin.z >= lo.y && s.origin.z <= hi.y) {
                if (want(s.origin)) made.push_back(id);
                else if (kept) kept->push_back(s.origin);
            }
        for (uint32_t id : made) {
            StructureInstance s = instances[id];
            erase(s);
            feltNatural.insert(cellKey(s.cellX, s.cellZ));
            unindex(s); instances.erase(id);
            n++;
        }
        for (int cz = floorDiv(lo.y, C); cz <= floorDiv(hi.y, C); cz++)
        for (int cx = floorDiv(lo.x, C); cx <= floorDiv(hi.x, C); cx++) {
            if (feltNatural.count(cellKey(cx, cz)) || live.count(cellKey(cx, cz))) continue;
            TerrainGenerator::NaturalTree nt;
            if (!gen.naturalTreeInCell(cx, cz, nt)) continue;
            if (nt.base.x < lo.x || nt.base.x > hi.x || nt.base.z < lo.y || nt.base.z > hi.y) continue;
            if (!present(nt.base)) continue;
            if (!want(nt.base)) { if (kept) kept->push_back(nt.base); continue; }
            uint16_t type = gStructures.find(nt.typeName);
            if (!gStructures.get(type)) continue;
            StructureInstance s; s.type = type; s.origin = nt.base; s.natural = true; s.cellX = cx; s.cellZ = cz;
            erase(s);
            feltNatural.insert(cellKey(cx, cz));
            n++;
        }
        // the bushes, fallen logs and stones stamped in (large decor): their
        // voxels where the world still holds them
        lastDecorCleared = 0;
        const int DC = decor::LARGE_CELL;
        for (int cz = floorDiv(lo.y, DC); cz <= floorDiv(hi.y, DC); cz++)
        for (int cx = floorDiv(lo.x, DC); cx <= floorDiv(hi.x, DC); cx++) {
            const decor::Shape* shape = nullptr; glm::ivec3 at;
            if (!gen.largeDecorInCell(cx, cz, shape, at)) continue;
            if (at.x < lo.x || at.x > hi.x || at.z < lo.y || at.z > hi.y) continue;
            if (!want(at)) continue;
            int gone = 0;
            for (const decor::Vox& v : shape->v) {
                if (v.replace) continue;
                const glm::ivec3 p = at + glm::ivec3(v.dx, v.dy, v.dz);
                if (p.y < at.y || world.typeAtVoxel(p.x, p.y, p.z) != v.id) continue;
                b.set(p.x, p.y, p.z, BLOCK_AIR); gone++;
            }
            if (gone) lastDecorCleared++;
        }
        if (n || lastDecorCleared) { editor.submit(std::move(b)); ++rev; }
        return n;
    }
    int lastDecorCleared = 0;    // bushes, logs and stones the last clearTrees took out

    // The type of an untouched natural tree at p (no instance
    // is created), or nullptr
    const StructureType* naturalTreeTypeAt(glm::ivec3 p) const {
        TerrainGenerator::NaturalTree nt;
        if (!gen.naturalTreeAt(p, nt)) return nullptr;
        if (feltNatural.count(cellKey(nt.cellX, nt.cellZ))) return nullptr;
        return gStructures.get(gStructures.find(nt.typeName));
    }

    size_t count() const { return instances.size(); }

    // Follow supports down to the foundation (0 if none)
    uint32_t rootOf(const StructureInstance& s) const;

    // ── Foundations line up ───────────────────────────────
    // A foundation may go anywhere on its own, but one within
    // FOUNDATION_NEAR (4 ft) of another must sit on that one's
    // grid: side by side or stacked, edges flush, its own size
    // apart. The hammer snaps to the grid of the nearest
    // foundation within FOUNDATION_SNAP (8 ft), so following the
    // crosshair lines them up by itself.
    static constexpr int FOUNDATION_NEAR = 12;
    static constexpr int FOUNDATION_SNAP = 24;
    static constexpr int MODULE = 3;           // the 1 ft building grid (foundations come in any whole feet)

    // Empty voxels between two boxes along their farthest-apart
    // axis (-1 or less: they overlap on every axis)
    static int gapBetween(glm::ivec3 alo, glm::ivec3 ahi, glm::ivec3 blo, glm::ivec3 bhi) {
        int g = -1 << 30;
        for (int a = 0; a < 3; a++) g = std::max(g, std::max(blo[a] - ahi[a], alo[a] - bhi[a]) - 1);
        return g;
    }
    // The foundations within 'range' of the box [lo, hi]
    std::vector<const StructureInstance*> foundationsNear(glm::ivec3 lo, glm::ivec3 hi, int range) const;
    // "" if a foundation of shape v at corner o lines up with every
    // foundation near it
    std::string foundationFit(const VoxelVolume& v, glm::ivec3 o) const;
    // Where a foundation should go for a crosshair spot (the
    // origin it would be placed at): onto the grid of the nearest
    // foundation within FOUNDATION_SNAP. Aiming at a foundation's
    // face picks the slot on that side (the top: stacked).
    // Returns false (spot unchanged) with none in range.
    bool alignFoundation(uint16_t type, int rot, glm::ivec3 aimed, glm::ivec3 normal, glm::ivec3& spot,
                         const std::string& spec = "") const;

    // ── Snapping (the Builder's Hammer, blueprints, villages) ──
    // Where a piece should go when the crosshair is on voxel
    // 'aimed' (face 'normal') of an existing piece. Fills spot
    // (the origin to place at) and rot. False: nothing to snap to
    // (aimed at the ground), leave it to the caller.
    //   lookDir  which way the player looks (a roof rises away
    //            from them; T flips it)
    //   rotPick  the hammer's own rotation (T): used where the
    //            snap leaves a choice
    // Which way a faced wall's outside points after q quarter turns
    // (unturned: -z): found by turning a two-voxel marker the same way
    // the shapes are turned, so it always agrees with VoxelVolume
    static glm::ivec2 outsideDir(int q);

    //   spec     the piece's own sizes (in); a door going into a
    //            doorway comes back sized to fit its hole (out)
    bool snapTo(uint16_t type, int rotPick, glm::ivec3 aimed, glm::ivec3 normal,
                glm::vec3 lookDir, glm::ivec3& spot, int& rot, std::string* spec = nullptr) const;

    // Steps of 'size' from 'from' toward p, kept inside [from, to]
    // where the piece fits (a bigger piece starts at 'from')
    static int tile(int p, int from, int to, int size) {
        int k = (p - from) >= 0 ? (p - from) / size : -((from - p + size - 1) / size);
        int lo = from + k * size;
        if (to - from + 1 >= size) lo = std::clamp(lo, from, to - size + 1);
        return lo;
    }
    // Does this roof (rotation r) rise toward +x?
    static bool shapeRisesPlusX(const StructureType& t, int r);
    // The empty box in a doorway's shape (its hole), in world voxels
    bool holeOf(const StructureInstance& s, glm::ivec3& lo, glm::ivec3& hi) const;

    // ── Placing ───────────────────────────────────────────
    // Why a placement would fail, or "" if it is fine.
    //   strictSupport — Survival: pieces that need support
    //                   must touch a foundation structure
    std::string checkPlace(uint16_t type, glm::ivec3 origin, int rot,
                           bool strictSupport, uint32_t* supportOut = nullptr,
                           const std::string& spec = "") const;

    // Place an instance. Assumes checkPlace() passed.
    //   spec  a made piece's own sizes and blocks (normalized here)
    StructureInstance* place(uint16_t type, glm::ivec3 origin, int rot,
                             EditSource src, uint32_t support, const std::string& spec = "");

    // Make the record for a structure whose voxels are already in the world
    // (a planned valley site, stamped when its chunks were made: worldgen/
    // ValleyGenerator.h), without writing anything. Only if it still stands:
    // at least `share` of its shape's voxels are still its own blocks (one
    // broken up or dug out is left as it is, never put back). The caller
    // makes sure its chunks are loaded. (Claude, 2026-12-02)
    StructureInstance* adopt(uint16_t type, glm::ivec3 origin, int rot, float share = 0.6f, EditSource src = EditSource::Script);

    // ── Lifetimes ─────────────────────────────────────────
    // Every frame (GameSession::tickWorld): types with a lifetime
    // (structures.toml lifetime = 15: a spell's ice) grow older and
    // are taken away when it's up. Returns how many went.
    int tick(float dt, EditSource src = EditSource::Command);

    // ── Removing ──────────────────────────────────────────
    // Takes the instance's voxels out of the world (only the
    // ones still matching its shape) and brings down anything
    // that was resting on it. Returns the removed instances
    // (the first is the one asked for) so the caller can
    // refund costs.
    std::vector<StructureInstance> remove(uint32_t id, EditSource src) {
        std::vector<StructureInstance> gone;
        removeRec(id, src, gone);
        return gone;
    }

    // ── Doors ─────────────────────────────────────────────
    // Swap between closed and open. Fails if the swing path
    // is blocked (or 'bodyBlocks' says a body is in the way).
    std::string toggleDoor(StructureInstance& s, EditSource src,
                           const std::function<bool(glm::ivec3)>& bodyBlocks);

    // ── Trees ─────────────────────────────────────────────
    // Take health off a tree. Returns true when it falls.
    bool chop(StructureInstance& s, float damage, EditSource src);

    // Take a tree out of the world to fall over
    // (world/Woodcutting.h). Its voxels come from its shape
    // (the structure data), only where the world still holds
    // them:
    //   wood     wood voxels from stumpTop up: the falling log
    //   foliage  everything else (leaves): breaks off
    // Wood below stumpTop stays standing as the stump (plain
    // blocks from now on). The instance is gone afterwards; a
    // natural tree's cell is marked so it never regrows.
    void fell(StructureInstance& s, int stumpTop, EditSource src,
              std::vector<VoxelPiece>& wood, std::vector<VoxelPiece>& foliage);

    // Called for every instance that goes (removed, broken,
    // collapsed), after its voxels are cleared: main.cpp spills
    // a chest's contents here
    std::function<void(const StructureInstance&)> onRemoved;
    // Called for every instance placed, with who placed it:
    // main.cpp makes a chest built by a player start empty
    std::function<void(const StructureInstance&, EditSource)> onPlaced;

    // Every placed instance (spawners: main.cpp keeps the
    // simulation's list in step with these)
    template <class F> void forEachInstance(F f) const { for (const auto& [id, s] : instances) f(s); }
    // Goes up whenever an instance comes or goes (render/RoofRenderer.h rebuilds then)
    uint64_t revision() const { return rev; }

    // ── Save / load ───────────────────────────────────────
    bool save(const std::string& worldFolder) const {
        std::ofstream f(worldFolder + "/structures.dat");
        if (!f) return false;
        write(f);
        return (bool)f;
    }
    // The same text as structures.dat (the server sends it to clients,
    // without the ages: they'd make the text new every tick)
    void write(std::ostream& f, bool ages = true) const {
        f << "structures 1\n";
        for (auto& [id, s] : instances) {
            const StructureType* t = typeOf(s);
            if (!t) continue;
            // Untouched natural trees come back from the seed
            if (s.natural && s.health >= t->health) continue;
            f << "inst " << s.id << " " << t->name << " " << s.origin.x << " "
              << s.origin.y << " " << s.origin.z << " " << s.rot << " " << s.state
              << " " << s.health << " " << s.support << " " << (s.natural ? 1 : 0)
              << " " << s.cellX << " " << s.cellZ;
            if (ages && t->lifetime > 0.0f) f << " " << s.age;
            if (!s.spec.empty()) f << " spec=" << s.spec;
            f << "\n";
        }
        for (int64_t k : feltNatural)
            f << "felled " << (int)(k >> 32) << " " << (int)(uint32_t)k << "\n";
    }

    void load(const std::string& worldFolder) {
        std::ifstream f(worldFolder + "/structures.dat");
        read(f);
    }
    // Replace every instance with those in the text (a client's
    // copy, from the server). Voxels aren't touched: they come with
    // the chunks.
    void read(std::istream& f) {
        instances.clear(); byChunk.clear(); feltNatural.clear(); nextId = 1; ++rev;
        std::string line;
        while (std::getline(f, line)) {
            std::istringstream in(line);
            std::string tag;
            in >> tag;
            if (tag == "inst") {
                StructureInstance s;
                std::string name;
                int nat = 0;
                in >> s.id >> name >> s.origin.x >> s.origin.y >> s.origin.z >> s.rot
                   >> s.state >> s.health >> s.support >> nat >> s.cellX >> s.cellZ;
                s.type = gStructures.find(name);
                s.natural = nat != 0;
                if (!s.type || !in) continue;          // type removed from the registry
                std::string more;                      // an age (types with a lifetime), a spec
                while (in >> more) {
                    if (more.rfind("spec=", 0) == 0) {
                        const StructureType* t = gStructures.get(s.type);
                        s.spec = gStructures.normalize(*t, PieceSpec::parse(more.substr(5)));
                    } else s.age = (float)std::atof(more.c_str());
                }
                nextId = std::max(nextId, s.id + 1);
                index(s);
                instances[s.id] = s;
            } else if (tag == "felled") {
                int cx = 0, cz = 0;
                in >> cx >> cz;
                feltNatural.insert(cellKey(cx, cz));
            }
        }
    }

private:
    ChunkManager&           world;
    WorldEditor&            editor;
    const TerrainGenerator& gen;

    std::unordered_map<uint32_t, StructureInstance> instances;
    uint64_t rev = 0;
    std::unordered_map<int64_t, std::vector<uint32_t>> byChunk;   // chunk → ids
    std::unordered_set<int64_t> feltNatural;                      // cells already cut
    uint32_t nextId = 1;

    static int64_t key(int cx, int cz) { return ((int64_t)cx << 32) ^ (uint32_t)cz; }
    static int64_t cellKey(int cx, int cz) { return key(cx, cz); }

    StructureInstance& add(StructureInstance s) {
        s.id = nextId++;
        index(s);
        return instances[s.id] = s;
    }

    // List the instance under every chunk its box touches
    void index(const StructureInstance& s);
    void unindex(const StructureInstance& s);

    // Batch that writes an instance's shape (state st)
    EditBatch writeShape(const StructureInstance& s, int st, EditSource src,
                         const std::string& label) const;

    // Batch that turns an instance's voxels back into air —
    // only where they still hold the instance's own block
    EditBatch clearShape(const StructureInstance& s, EditSource src,
                         const std::string& label) const;

    // Another instance (not 'skip') whose shape covers voxel p
    const StructureInstance* ownerOtherThan(glm::ivec3 p, uint32_t skip) const;
    // The block an instance's shape puts at world voxel p
    uint16_t voxelOf(const StructureInstance& s, glm::ivec3 p) const;
    // Walls, gables and posts may share their corner voxels:
    // two walls meeting on a foundation's corner overlap there
    static bool sharesCorners(const StructureType* t) {
        return t && (t->group == "wall" || t->group == "gable" || t->group == "pillar" ||
                     t->group == "post");
    }

    // An instance with a voxel right under or beside the
    // shape (placed at corner o), other than 'skip'.
    //   rooted — only accept pieces that trace back to a
    //            foundation (so pieces can't hold each other
    //            up in mid-air)
    uint32_t findSupport(const VoxelVolume& v, glm::ivec3 o, uint32_t skip,
                         bool rooted) const;

    void removeRec(uint32_t id, EditSource src, std::vector<StructureInstance>& gone);
};
