#pragma once
// ══════════════════════════════════════════════════════════
// The starter tiles: a plain but complete set, made in code
// ══════════════════════════════════════════════════════════
// So the generator has something to grow a dungeon from before
// anyone has built tiles by hand (docs/world/dungeons.md: "a generated
// starter set … hand-built tiles replace them over time").
// Console: tile starter [theme]  writes them to
// data/dungeons/<theme>/tiles/, leaving alone any tile already
// there with the same name unless told to (tile starter crypt over).
//
// Every tile here follows the same rules, which hand-built ones
// should too: walls WALL thick on the tile's own edges, a floor
// FLOOR thick, a ceiling WALL thick, doorways DOOR_W × DOOR_H
// centred on their half cell and standing on the floor.

#include "Tile.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace dungeon {

class TileBuilder {
public:
    Tile t;

    TileBuilder(const std::string& name, const std::string& theme, const std::string& kind, glm::ivec3 cells);

    // the room inside its walls, floor to ceiling
    TileBuilder& hollow();
    // air in [lo, hi)
    TileBuilder& carve(glm::ivec3 lo, glm::ivec3 hi) {
        for (int y = lo.y; y < hi.y; y++) for (int z = lo.z; z < hi.z; z++) for (int x = lo.x; x < hi.x; x++) set(x, y, z, BLOCK_AIR);
        return *this;
    }
    TileBuilder& fill(glm::ivec3 lo, glm::ivec3 hi, uint16_t b = 0) {
        for (int y = lo.y; y < hi.y; y++) for (int z = lo.z; z < hi.z; z++) for (int x = lo.x; x < hi.x; x++)
            set(x, y, z, b ? b : wallAt(x, y, z));
        return *this;
    }

    // A doorway in the face 'face' of half cell 'cell' (cut through
    // the wall, from the tile's edge into the room)
    TileBuilder& door(glm::ivec3 cell, int face, const std::string& type = "door");
    // A doorway filled with a secret wall (it still joins: break it to get through)
    TileBuilder& secretDoor(glm::ivec3 cell, int face);
    TileBuilder& torch(int x, int y, int z) { set(x, y, z, torchB); return *this; }
    // torches on the inside of the walls, every 'every' voxels, at 'h' up
    TileBuilder& torchesAround(int every, int h = 14) {
        glm::ivec3 s = t.vol.size;
        for (int x = WALL + every / 2; x < s.x - WALL; x += every) { torchIfWall(x, FLOOR + h, WALL, 0, -1); torchIfWall(x, FLOOR + h, s.z - WALL - 1, 0, 1); }
        for (int z = WALL + every / 2; z < s.z - WALL; z += every) { torchIfWall(WALL, FLOOR + h, z, -1, 0); torchIfWall(s.x - WALL - 1, FLOOR + h, z, 1, 0); }
        return *this;
    }
    // Light for the middle of a big room, out of the torches' reach:
    // a cluster of lanterns hanging from the ceiling on a stone rod
    TileBuilder& chandelier(int x, int z, int drop = 7);
    // A fire in a stone bowl on the floor
    TileBuilder& brazier(int x, int z) {
        fill({ x - 1, FLOOR, z - 1 }, { x + 2, FLOOR + 3, z + 2 }, wall);
        uint16_t f = id("fire");
        set(x, FLOOR + 3, z, f ? f : torchB);
        return *this;
    }
    TileBuilder& pillar(int x, int z, int w) {
        return fill({ x, FLOOR, z }, { x + w, t.vol.size.y - WALL, z + w }, wall);
    }
    TileBuilder& marker(const std::string& kind, glm::ivec3 at, std::map<std::string, std::string> props = {}) {
        set(at.x, at.y, at.z, markerBlock(kind));
        Marker m; m.at = at; m.kind = kind; m.props = std::move(props);
        t.info.markers.push_back(m);
        return *this;
    }
    TileBuilder& spawner(glm::ivec3 at, const std::string& what, int lo, int hi, const std::string& rule = "enter") {
        return marker("spawner", at, { { "spawn", what }, { "count", std::to_string(lo) + " " + std::to_string(hi) }, { "rule", rule } });
    }
    TileBuilder& weight(float w) { t.info.weight = w; return *this; }
    TileBuilder& counts(int lo, int hi) { t.info.minCount = lo; t.info.maxCount = hi; return *this; }
    TileBuilder& noTurn() { t.info.rotate = false; return *this; }

    glm::ivec3 size() const { return t.vol.size; }
    void set(int x, int y, int z, uint16_t b) { t.vol.set(x, y, z, b); }
    uint16_t at(int x, int y, int z) const { return t.vol.at(x, y, z); }

private:
    uint16_t wall = 0, wall2 = 0, wall3 = 0, floorB = 0, ceil = 0, torchB = 0, rod = 0;
    static uint16_t id(const char* n) { uint16_t i = gRegistry.getIDByName(n); return i ? i : BLOCK_STONE; }
    // the wall's stones: mostly bricks, some mossy or cracked (the same
    // pattern wherever the tile goes: by position in the tile)
    uint16_t wallAt(int x, int y, int z) const;
    void torchIfWall(int x, int y, int z, int dx, int dz) {
        (void)dx; (void)dz;
        if (at(x, y, z) == BLOCK_AIR && at(x + dx, y, z + dz) != BLOCK_AIR && at(x, y - 1, z) == BLOCK_AIR) torch(x, y, z);
    }
};

// The crypt's starter tiles
std::vector<Tile> starterCrypt();

inline std::vector<Tile> starterTiles(const std::string& theme) {
    if (theme == "crypt") return starterCrypt();
    return {};
}

// Writes them out; 'over': replace ones already there. Returns how many written
int writeStarterTiles(const std::string& theme, bool over, std::string& report);

} // namespace dungeon
