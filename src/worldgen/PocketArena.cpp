// PocketArena.h's function bodies
#include "PocketArena.h"
#include "PocketCourse.h"
#include "../chunk/Chunk.h"
#include "../chunk/TerrainGenerator.h"
#include "../voxel/VoxelRegistry.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace pocket {
namespace {
float hash01(uint32_t s, uint32_t k) {
    uint32_t h = s ^ (k * 0x9E3779B1u);
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return (float)(h & 0xFFFFFF) / (float)0x1000000;
}
uint16_t idOr(const char* name, uint16_t other) { const uint16_t id = gRegistry.getIDByName(name); return id ? id : other; }
constexpr int LEDGE = 4;                  // floor past the walls (the rock's rim, seen from outside)
constexpr int EXTENT = Arena::HALF + Arena::WALL + LEDGE;
constexpr int PLINTH = 3;
}

glm::ivec3 Arena::room(int i) const {
    const glm::ivec3 f(dir.x, 0, dir.y);
    glm::ivec3 c = door + f * (distance + i * SPACING);
    c.y = std::min(door.y + 24 + 20 * i, WORLD_HEIGHT - WALL_H - 48);
    return c;
}

glm::vec3 Arena::prize() const {
    return glm::vec3(room(rooms - 1)) + glm::vec3(0.5f, (float)PLINTH, 0.5f);
}

int Arena::roomAt(glm::vec3 p) const {
    if (!on) return -1;
    for (int i = 0; i < rooms; i++) {
        const glm::ivec3 c = room(i);
        if (std::fabs(p.x - ((float)c.x + 0.5f)) < (float)HALF && std::fabs(p.z - ((float)c.z + 0.5f)) < (float)HALF &&
            p.y > (float)c.y - 6.0f && p.y < (float)(c.y + WALL_H)) return i;
    }
    return -1;
}

glm::vec3 Arena::spawnAt(int i, int k, int n) const {
    const glm::vec3 f((float)dir.x, 0.0f, (float)dir.y), r(-(float)dir.y, 0.0f, (float)dir.x);
    const float across = -20.0f + 40.0f * ((float)k + 0.5f) / (float)std::max(1, n);
    const float along = 6.0f + 10.0f * hash01(seed + (uint32_t)i * 977u, (uint32_t)k);
    return glm::vec3(room(i)) + glm::vec3(0.5f, 0.5f, 0.5f) + f * along + r * across;
}

std::string Arena::text() const {
    if (!on) return "";
    std::ostringstream o;
    o << tag << " " << dir.x << " " << dir.y << " " << door.x << " " << door.y << " " << door.z << " " << distance << " " << rooms << " " << seed;
    return o.str();
}

bool Arena::read(const std::string& t) {
    *this = Arena();
    std::istringstream in(t);
    std::string tag;
    const bool ok = (bool)(in >> tag >> dir.x >> dir.y >> door.x >> door.y >> door.z >> distance >> rooms >> seed);
    if (!ok || (tag != "A" && tag != "D") || std::abs(dir.x) + std::abs(dir.y) != 1 || distance < 200 || distance > 6000 || rooms < 1 || rooms > MAX_ROOMS) {
        *this = Arena();
        return false;
    }
    on = true;
    this->tag = tag[0];
    return true;
}

Arena Arena::choose(const TerrainGenerator& land, glm::vec3 centre, float reach, int size, int distance, int rooms, uint32_t seed,
                    glm::ivec2 notDir, glm::ivec2 notDir2, char tag) {
    Arena best;
    float bestScore = 1e9f;
    const glm::ivec2 D[4] = { { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 0 } };
    rooms = std::clamp(rooms, 1, MAX_ROOMS);
    for (const glm::ivec2 d : D) {
        if (d == notDir || d == notDir2) continue;
        Arena a;
        a.tag = tag;
        a.dir = d; a.distance = distance; a.rooms = rooms; a.seed = seed; a.on = true;
        const int back = (int)(reach - Course::DOOR_IN);
        a.door = glm::ivec3(glm::floor(centre)) + glm::ivec3(d.x, 0, d.y) * back;
        if (a.door.x < 64 || a.door.z < 64 || a.door.x >= size - 64 || a.door.z >= size - 64) continue;
        const TerrainColumn at = land.column(a.door.x, a.door.z);
        a.door.y = at.ground;
        bool fits = true;
        for (int i = 0; i < rooms && fits; i++) {
            const glm::ivec3 c = a.room(i);
            fits = c.x - EXTENT >= 64 && c.z - EXTENT >= 64 && c.x + EXTENT < size - 64 && c.z + EXTENT < size - 64;
        }
        if (!fits) continue;
        float high = 0.0f;
        for (float t = 40.0f; t < reach; t += 12.0f) for (int side = -30; side <= 30; side += 30) {
            const int x = (int)(centre.x + (float)d.x * t - (float)(d.y * side)), z = (int)(centre.z + (float)d.y * t + (float)(d.x * side));
            high = std::max(high, (float)land.getSurfaceY(x, z) - centre.y);
        }
        const float score = high + (at.waterLevel > at.ground ? 500.0f : 0.0f) + std::fabs((float)a.door.y - centre.y) * 0.3f;
        if (score < bestScore) { bestScore = score; best = a; }
    }
    return best;
}

void Arena::column(int wx, int wz, TerrainColumn& c) const {
    if (!on) return;
    for (int i = 0; i < rooms; i++) {
        const glm::ivec3 m = room(i);
        const int dx = wx - m.x, dz = wz - m.z;
        const float ax = std::fabs((float)dx + 0.5f), az = std::fabs((float)dz + 0.5f), e = (float)EXTENT;
        if (ax > e || az > e || ax + az > e * 1.75f) continue;           // (its corners cut off)
        static const uint16_t PAVE = idOr("limestone", BLOCK_STONE), DARK = idOr("limestone_dark", BLOCK_STONE),
                              BRICK = idOr("stone_bricks", BLOCK_STONE);
        const float rr = std::max(ax, az) / e;
        const float rough = 0.7f + 0.6f * hash01(seed + (uint32_t)i * 31u, (uint32_t)((wx >> 2) * 73856093) ^ (uint32_t)((wz >> 2) * 19349663));
        const int hang = 5 + (int)(38.0f * std::pow(std::max(0.0f, 1.0f - rr * rr), 0.8f) * rough);
        c.ground = m.y;
        c.floor = std::max(1, m.y - hang);
        // the floor: limestone, a dark border inside the walls, a brick runner along the way through
        const int across = std::abs(dir.x != 0 ? dz : dx);
        const float inner = std::max(ax, az);
        c.top = inner > (float)HALF ? BRICK : inner > (float)(HALF - 3) ? DARK : across < 4 ? BRICK : PAVE;
        c.sub = BRICK; c.deep = BLOCK_STONE; c.subDepth = 2;
        c.under = DARK; c.underDepth = std::min(3, c.ground - c.floor - 1);
        return;
    }
}

bool Arena::partsIn(int cx, int cz) const {
    if (!on) return false;
    const int D = VOXEL_DIM;
    for (int i = 0; i < rooms; i++) {
        const glm::ivec3 m = room(i);
        if (m.x + EXTENT >= cx * D && m.x - EXTENT < (cx + 1) * D && m.z + EXTENT >= cz * D && m.z - EXTENT < (cz + 1) * D) return true;
    }
    return false;
}

int Arena::partsTop() const {
    int top = 0;
    for (int i = 0; i < rooms; i++) top = std::max(top, room(i).y + WALL_H + 2);
    return top;
}

void Arena::parts(uint16_t* vox, int x0, int z0, int y0) const {
    if (!on) return;
    const int D = VOXEL_DIM;
    static const uint16_t SKY = idOr("sky_wall", BLOCK_STONE), DARK = idOr("limestone_dark", BLOCK_STONE),
                          PAVE = idOr("limestone", BLOCK_STONE), LAMP = idOr("lamp_white", BLOCK_STONE);
    auto put = [&](glm::ivec3 p, uint16_t id) {
        if (p.x >= x0 && p.x < x0 + D && p.z >= z0 && p.z < z0 + D && p.y >= y0 && p.y < y0 + D)
            vox[(size_t)Chunk::index(p.x - x0, p.y - y0, p.z - z0)] = id;
    };
    for (int i = 0; i < rooms; i++) {
        const glm::ivec3 m = room(i);
        if (m.x + EXTENT < x0 || m.x - EXTENT >= x0 + D || m.z + EXTENT < z0 || m.z - EXTENT >= z0 + D) continue;
        if (m.y + WALL_H < y0 || m.y >= y0 + D) continue;
        // the sky walls, all round
        for (int x = std::max(x0, m.x - HALF - WALL); x < std::min(x0 + D, m.x + HALF + WALL); x++)
            for (int z = std::max(z0, m.z - HALF - WALL); z < std::min(z0 + D, m.z + HALF + WALL); z++) {
                const int dx = x - m.x, dz = z - m.z;
                if (dx >= -HALF && dx < HALF && dz >= -HALF && dz < HALF) continue;
                for (int y = std::max(y0, m.y); y < std::min(y0 + D, m.y + WALL_H); y++) vox[(size_t)Chunk::index(x - x0, y - y0, z - z0)] = SKY;
            }
        // four lamp pillars
        for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2)
            for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++)
                for (int y = 0; y < PILLAR_H + 2; y++)
                    put(m + glm::ivec3(sx * PILLAR + a, y, sz * PILLAR + b), y >= PILLAR_H ? LAMP : y < 2 || y == PILLAR_H - 1 ? DARK : PAVE);
        Course::archAt(dir, entry(i), put);
        Course::archAt(dir, exit(i), put);
        if (i + 1 == rooms)                                          // the prize's plinth, in the last
            for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++)
                for (int y = 0; y < PLINTH; y++) put(m + glm::ivec3(a, y, b), y == PLINTH - 1 ? PAVE : DARK);
    }
}

void Arena::stampDoor(Chunk& chunk, int cx, int cz, const TerrainGenerator& land) const {
    if (on) Course::stampDoorAt(dir, door, chunk, cx, cz, land);
}

bool Arena::inLane(glm::vec3 centre, int x, int z) const {
    return on && Course::laneHas(dir, centre, x, z);
}

} // namespace pocket
