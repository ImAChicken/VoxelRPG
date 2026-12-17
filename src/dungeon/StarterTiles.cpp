// StarterTiles.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "StarterTiles.h"

dungeon::TileBuilder::TileBuilder(const std::string& name, const std::string& theme, const std::string& kind, glm::ivec3 cells) {
        t.name = name;
        t.info.theme = theme;
        t.info.kind = kind;
        t.info.cells = cells;
        t.vol.resize(cells * HALF);
        t.vol.anchor = { 0, 0, 0 };
        wall = id("stone_bricks"); wall2 = id("moss_stone"); wall3 = id("cracked_stone");
        floorB = id("cobblestone"); ceil = id("stone"); torchB = id("torch"); rod = id("cobblestone");
        // solid all through, then carve
        glm::ivec3 s = t.vol.size;
        for (int y = 0; y < s.y; y++) for (int z = 0; z < s.z; z++) for (int x = 0; x < s.x; x++) set(x, y, z, wallAt(x, y, z));
    }

auto dungeon::TileBuilder::hollow() -> TileBuilder& {
        glm::ivec3 s = t.vol.size;
        carve({ WALL, FLOOR, WALL }, { s.x - WALL, s.y - WALL, s.z - WALL });
        for (int z = 0; z < s.z; z++) for (int x = 0; x < s.x; x++)
            for (int y = 0; y < FLOOR; y++) set(x, y, z, floorB);
        return *this;
    }

auto dungeon::TileBuilder::door(glm::ivec3 cell, int face, const std::string& type) -> TileBuilder& {
        t.info.setSocket(cell, face, type);
        glm::ivec3 o = cell * HALF;
        int y0 = o.y + FLOOR, y1 = y0 + DOOR_H;
        int a0 = (HALF - DOOR_W) / 2, a1 = a0 + DOOR_W;
        glm::ivec3 s = t.vol.size;
        int depth = WALL + 1;
        switch (face) {
        case North: carve({ o.x + a0, y0, 0 },            { o.x + a1, y1, depth }); break;
        case South: carve({ o.x + a0, y0, s.z - depth },  { o.x + a1, y1, s.z }); break;
        case West:  carve({ 0, y0, o.z + a0 },            { depth, y1, o.z + a1 }); break;
        case East:  carve({ s.x - depth, y0, o.z + a0 },  { s.x, y1, o.z + a1 }); break;
        default: break;
        }
        return *this;
    }

auto dungeon::TileBuilder::secretDoor(glm::ivec3 cell, int face) -> TileBuilder& {
        door(cell, face, "door");
        glm::ivec3 o = cell * HALF;
        int y0 = o.y + FLOOR, y1 = y0 + DOOR_H, a0 = (HALF - DOOR_W) / 2, a1 = a0 + DOOR_W;
        glm::ivec3 s = t.vol.size;
        uint16_t sec = markerBlock("secret");
        auto put = [&](glm::ivec3 lo, glm::ivec3 hi) { fill(lo, hi, sec); };
        switch (face) {
        case North: put({ o.x + a0, y0, WALL - 1 }, { o.x + a1, y1, WALL }); break;
        case South: put({ o.x + a0, y0, s.z - WALL }, { o.x + a1, y1, s.z - WALL + 1 }); break;
        case West:  put({ WALL - 1, y0, o.z + a0 }, { WALL, y1, o.z + a1 }); break;
        case East:  put({ s.x - WALL, y0, o.z + a0 }, { s.x - WALL + 1, y1, o.z + a1 }); break;
        default: break;
        }
        return *this;
    }

auto dungeon::TileBuilder::chandelier(int x, int z, int drop) -> TileBuilder& {
        int top = t.vol.size.y - WALL;                 // the ceiling's underside
        int y = top - drop;
        for (int k = y + 1; k < top; k++) set(x, k, z, rod);
        uint16_t l = id("lantern");
        set(x, y, z, l); set(x + 1, y, z, l); set(x - 1, y, z, l); set(x, y, z + 1, l); set(x, y, z - 1, l);
        return *this;
    }

auto dungeon::TileBuilder::wallAt(int x, int y, int z) const -> uint16_t {
        uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;   // (unsigned: an int's overflow is undefined)
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        int r = (int)(h % 100);
        if (y >= t.vol.size.y - WALL) return r < 85 ? ceil : wall3;
        return r < 8 ? wall2 : r < 14 ? wall3 : wall;
    }

auto dungeon::starterCrypt() -> std::vector<Tile> {
    const std::string th = "crypt";
    std::vector<Tile> out;
    auto keep = [&](TileBuilder& b) { out.push_back(b.t); };
    auto mid = [](TileBuilder& b) { glm::ivec3 s = b.size(); return glm::ivec3(s.x / 2, FLOOR, s.z / 2); };

    // ── corridors: 1 half cell wide (12 inside), 2 tall ──
    { TileBuilder b("corridor_straight", th, "corridor", { 1, 2, 2 });
      b.hollow().door({ 0, 0, 0 }, North).door({ 0, 0, 1 }, South).torch(WALL, FLOOR + 14, 16).weight(3.0f); keep(b); }
    { TileBuilder b("corridor_long", th, "corridor", { 1, 2, 4 });
      b.hollow().door({ 0, 0, 0 }, North).door({ 0, 0, 3 }, South).torch(WALL, FLOOR + 14, 20).torch(16 - WALL - 1, FLOOR + 14, 44).weight(1.5f); keep(b); }
    { TileBuilder b("corridor_corner", th, "corridor", { 1, 2, 1 });
      b.hollow().door({ 0, 0, 0 }, North).door({ 0, 0, 0 }, East).weight(2.0f); keep(b); }
    { TileBuilder b("corridor_t", th, "corridor", { 1, 2, 1 });
      b.hollow().door({ 0, 0, 0 }, North).door({ 0, 0, 0 }, East).door({ 0, 0, 0 }, West).weight(1.0f); keep(b); }
    { TileBuilder b("corridor_cross", th, "corridor", { 1, 2, 1 });
      b.hollow().door({ 0, 0, 0 }, North).door({ 0, 0, 0 }, East).door({ 0, 0, 0 }, South).door({ 0, 0, 0 }, West).weight(0.5f); keep(b); }
    { TileBuilder b("corridor_end", th, "corridor", { 1, 2, 2 });
      // a dead end with a coffin in the wall: someone's still in it
      b.hollow().door({ 0, 0, 1 }, South).marker("coffin", { 8, FLOOR, WALL }, { { "spawn", "undead" }, { "rule", "enter" } }).weight(0.4f); keep(b); }

    // ── rooms on the main path ───────────────────────────
    // (sizes in half cells; a body is about 17 voxels tall, and a fight
    // with steps and rolls wants room: the main rooms are 64-96 across)
    { TileBuilder b("room_chamber", th, "room", { 4, 2, 4 });
      b.hollow().door({ 1, 0, 0 }, North).door({ 2, 0, 3 }, South).torchesAround(14).chandelier(32, 32)
       .spawner(mid(b), "undead", 2, 4).weight(1.5f); keep(b); }
    { TileBuilder b("room_hall", th, "room", { 6, 3, 6 });
      b.hollow().door({ 2, 0, 0 }, North).door({ 3, 0, 5 }, South).door({ 5, 0, 2 }, East).door({ 0, 0, 3 }, West)
       .pillar(28, 28, 6).pillar(62, 28, 6).pillar(28, 62, 6).pillar(62, 62, 6).torchesAround(16, 18).chandelier(48, 48, 10)
       .spawner(mid(b), "undead", 3, 5).spawner({ 78, FLOOR, 78 }, "skeleton_archer", 1, 2).weight(1.0f); keep(b); }
    { TileBuilder b("room_pillars", th, "room", { 6, 3, 6 });
      b.hollow().door({ 2, 0, 0 }, North).door({ 3, 0, 5 }, South);
      for (int x = 16; x < 82; x += 22) for (int z = 16; z < 82; z += 22) b.pillar(x, z, 4);
      b.torchesAround(14, 18).chandelier(38, 38, 10).chandelier(60, 60, 10).spawner(mid(b), "undead", 3, 5)
       .spawner({ 80, FLOOR, 80 }, "skeleton_archer", 1, 2).weight(0.8f); keep(b); }
    { TileBuilder b("room_gallery", th, "room", { 3, 2, 8 });
      // a long burial gallery: coffins in niches down both walls
      b.hollow().door({ 1, 0, 0 }, North).door({ 1, 0, 7 }, South);
      const int W = 48;
      for (int z = 16; z < 112; z += 16) {
          b.carve({ 0, FLOOR, z }, { WALL, FLOOR + 8, z + 6 }).carve({ W - WALL, FLOOR, z }, { W, FLOOR + 8, z + 6 });
          b.fill({ 0, FLOOR, z }, { 1, FLOOR + 8, z + 6 }).fill({ W - 1, FLOOR, z }, { W, FLOOR + 8, z + 6 });
          b.marker("coffin", { 1, FLOOR, z + 3 }, { { "spawn", "undead" }, { "rule", "enter" } });
          b.marker("coffin", { W - 2, FLOOR, z + 3 }, { { "spawn", "undead" }, { "rule", "enter" } });
      }
      b.torchesAround(24).chandelier(24, 28).chandelier(24, 64).chandelier(24, 100).weight(0.8f); keep(b); }
    { TileBuilder b("room_junction", th, "room", { 4, 2, 4 });
      b.hollow().door({ 1, 0, 0 }, North).door({ 3, 0, 2 }, East).door({ 2, 0, 3 }, South).door({ 0, 0, 1 }, West)
       .pillar(30, 30, 4).torchesAround(14).chandelier(20, 20).chandelier(44, 44).spawner({ 20, FLOOR, 44 }, "undead", 2, 3).weight(1.0f); keep(b); }

    // ── side rooms: one way in ────────────────────────────
    { TileBuilder b("side_treasure", th, "side", { 4, 2, 4 });
      b.hollow().door({ 2, 0, 3 }, South).torchesAround(14).chandelier(32, 28)
       .marker("chest", { 32, FLOOR, WALL + 2 }).spawner({ 32, FLOOR, 36 }, "undead", 3, 5).weight(1.0f); keep(b); }
    { TileBuilder b("side_ossuary", th, "side", { 3, 2, 5 });
      b.hollow().door({ 1, 0, 4 }, South).torchesAround(16).chandelier(24, 40);
      for (int z = 10; z < 64; z += 12) {
          b.marker("coffin", { WALL, FLOOR, z }, { { "spawn", "undead" }, { "rule", "enter" } });
          b.marker("coffin", { 48 - WALL - 1, FLOOR, z + 6 }, { { "spawn", "undead" }, { "rule", "enter" } });
      }
      b.weight(0.8f); keep(b); }
    { TileBuilder b("side_secret", th, "side", { 3, 2, 3 });
      // behind a wall that breaks: a chest, nobody home
      b.hollow().secretDoor({ 1, 0, 2 }, South).torch(WALL, FLOOR + 14, 24).chandelier(24, 24, 6)
       .marker("chest", { 24, FLOOR, WALL + 2 }).weight(0.5f).counts(0, 2); keep(b); }

    // ── the stair down: in at the bottom (south), out at the top (north) ──
    { TileBuilder b("stair_down", th, "stair", { 1, 4, 4 });
      glm::ivec3 s = b.size();
      for (int z = WALL; z < s.z - WALL; z++) {
          // flat landings at both ends, steps of 2 up every 3 between
          int up = std::clamp((s.z - WALL - 8 - z) / 3, 0, 16) * 2;     // 0 at the south end .. 32 at the north
          int fy = FLOOR + up;
          for (int x = 0; x < s.x; x++) for (int y = 0; y < fy; y++) if (x >= WALL && x < s.x - WALL) b.set(x, y, z, gRegistry.getIDByName("cobblestone"));
          b.carve({ WALL, fy, z }, { s.x - WALL, std::min(fy + 28, s.y - WALL), z + 1 });
      }
      b.door({ 0, 0, 3 }, South).door({ 0, 2, 0 }, North).torch(WALL, FLOOR + 30, 32).counts(0, 3).weight(1.0f); keep(b); }

    // ── the portal room: you arrive here, and leave ──────
    { TileBuilder b("portal_room", th, "portal_room", { 6, 2, 6 });
      b.hollow().door({ 2, 0, 5 }, South).pillar(14, 14, 6).pillar(76, 14, 6).pillar(14, 76, 6).pillar(76, 76, 6)
       .torchesAround(14).chandelier(48, 56).brazier(34, 34).brazier(62, 34)
       .marker("portal", { 48, FLOOR, 30 }).counts(1, 1).weight(1.0f); keep(b); }

    // ── the boss's arena ──────────────────────────────────
    { TileBuilder b("boss_arena", th, "boss", { 8, 4, 8 });
      b.hollow().door({ 3, 0, 7 }, South);
      for (int i = 0; i < 8; i++) {
          float a = i * 0.785398f;
          int x = 64 + (int)std::round(std::cos(a) * 42.0f) - 3, z = 64 + (int)std::round(std::sin(a) * 42.0f) - 3;
          b.pillar(x, z, 6);
      }
      // two coffins open with the boss, four more in its second phase
      for (int x : { 12, 114 }) for (int z : { 24, 64, 104 })
          b.marker("coffin", { x, FLOOR, z }, { { "spawn", "undead" }, { "rule", z == 64 ? "boss" : "phase" } });
      b.torchesAround(12, 24).chandelier(64, 64, 14).brazier(40, 40).brazier(88, 40).brazier(40, 88).brazier(88, 88)
       .marker("boss", { 64, FLOOR, 52 }, { { "spawn", "crypt_lord" } })
       .marker("exit", { 64, FLOOR, 16 }).counts(1, 1).weight(1.0f); keep(b); }
    return out;
}

auto dungeon::writeStarterTiles(const std::string& theme, bool over, std::string& report) -> int {
    std::vector<Tile> ts = starterTiles(theme);
    if (ts.empty()) { report = "no starter tiles for " + theme; return 0; }
    std::string dir = TileSet::dirFor(theme);
    int n = 0, skipped = 0;
    for (const Tile& t : ts) {
        std::error_code ec;
        if (!over && std::filesystem::exists(std::filesystem::path(dir) / (t.name + ".toml"), ec)) { skipped++; continue; }
        std::string why;
        if (TileSet::saveTile(t, dir, why)) n++;
        else report += t.name + ": " + why + "\n";
    }
    report += std::to_string(n) + " written to " + dir + (skipped ? ", " + std::to_string(skipped) + " already there (tile starter " + theme + " over replaces them)" : "");
    return n;
}
