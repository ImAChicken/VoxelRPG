// PocketCourse.h's function bodies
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
constexpr float WALK = 30.0f;                     // Human::WALK_SPEED
constexpr float ISLAND_R = 64.0f, END_R = 42.0f;
constexpr int   OBELISK = 44, OBELISK_AT = 24;    // its height, how far past the end's middle
constexpr int   PLINTH = 3;                       // what the prize waits over
}

float Course::jumpReach(float up, float speed) {
    const float g = 40.0f, h = 15.0f, v = std::sqrt(2.0f * g * h), d = v * v - 2.0f * g * up;
    return d < 0.0f ? 0.0f : speed * (v + std::sqrt(d)) / g;
}

// Round, wandering a little (the small ones hardly, so the gaps hold)
float Course::edge(const Stone& s, float a) const {
    const float w = s.r > 30.0f ? 0.10f : 0.035f, p = hash01(s.salt, 1) * 6.2831853f, q = hash01(s.salt, 2) * 6.2831853f;
    return s.r * (1.0f + w * (std::sin(a * 3.0f + p) + 0.6f * std::sin(a * 5.0f + q)));
}

float Course::gapAfter(size_t i) const {
    if (i + 1 >= list.size()) return 0.0f;
    const glm::vec2 a(list[i].at.x, list[i].at.z), b(list[i + 1].at.x, list[i + 1].at.z), d = b - a;
    const float ang = std::atan2(d.y, d.x);
    return glm::length(d) - edge(list[i], ang) - edge(list[i + 1], ang + 3.14159265f);
}

// The stones' way is laid out from nothing, then turned and moved so that it starts on the line out from the door
// and ends over the fountain: the number of stones is what it takes to come that far.
void Course::build() {
    const uint32_t s0 = seed * 2654435761u + 77u;
    const glm::vec2 out(dir);
    const float home = std::atan2(-out.y, -out.x);                   // the heading back to the island
    const float side = hash01(s0, 5) < 0.5f ? -1.0f : 1.0f, phase = hash01(s0, 3) * 6.2831853f;
    auto lay = [&](int n, float turn) {
        list.clear();
        Stone island;
        island.r = ISLAND_R; island.depth = 70.0f; island.rest = true; island.salt = s0;
        list.push_back(island);
        const float each = (float)rise / (float)(n + 1);
        for (int i = 1; i <= n + 1; i++) {
            const uint32_t k = s0 + (uint32_t)i * 131u;
            const float along = (float)i / (float)(n + 1);
            const bool last = i == n + 1;
            Stone s;
            s.salt = k;
            s.rest = last || i % REST_EVERY == 0;
            s.r = last ? END_R : s.rest ? 14.0f : 9.5f - 3.0f * along + 2.0f * hash01(k, 1);
            s.depth = s.r * (last ? 1.4f : 1.6f);
            // up a little at a time, never more than one jump takes
            const float up = std::floor(std::clamp(each + (hash01(k, 2) - 0.5f) * 4.0f, 2.0f, 12.0f));
            // how far: walking jumps at first, running ones later (a sprint goes twice as far)
            const float ask = 0.62f + 0.55f * along + (hash01(k, 3) - 0.5f) * 0.14f;
            const float gap = jumpReach(up, WALK) * ask;
            // you come out facing away from home: the first stones go off to that side ahead of you, then come
            // round over nine of them, and on home, weaving
            float t = std::min(1.0f, (float)(i - 1) / 9.0f);
            t = t * t * (3.0f - 2.0f * t);
            const float a = home + turn + side * 2.2f * (1.0f - t) + t * 0.5f * std::sin(phase + (float)i * 0.5f) + (hash01(k, 4) - 0.5f) * 0.25f;
            const Stone was = list.back();
            const float step = edge(was, a) + gap + edge(s, a + 3.14159265f);
            s.at = was.at + glm::vec3(std::cos(a) * step, up, std::sin(a) * step);
            list.push_back(s);
        }
        return glm::vec2(list.back().at.x, list.back().at.z);
    };
    glm::vec2 v(0.0f);
    float turn = 0.0f;
    for (int n = 10; n <= 200; n++) {
        turn = 0.0f;
        for (int pass = 0; pass < 6; pass++) {                       // (its outlines turn a little with it: a few passes)
            v = lay(n, turn);
            turn += std::remainder(home - std::atan2(v.y, v.x), 6.2831853f);
        }
        v = lay(n, turn);
        if (glm::length(v) >= (float)(distance + back)) break;
    }
    const glm::vec3 over = glm::vec3(door) + glm::vec3(0.5f - out.x * (float)back, 24.0f, 0.5f - out.y * (float)back);
    for (Stone& s : list) {
        s.at += glm::vec3(over.x - v.x, over.y, over.z - v.y);
        s.at.x = std::floor(s.at.x) + 0.5f; s.at.z = std::floor(s.at.z) + 0.5f;
    }
    arrive = glm::ivec3(glm::floor(list[0].at)) - glm::ivec3(dir.x, 0, dir.y) * 28;
    prize = list.back().at + glm::vec3(0.0f, (float)PLINTH, 0.0f);
    box = glm::vec4(1e9f, 1e9f, -1e9f, -1e9f);
    for (const Stone& s : list) {
        const float r = s.r * 1.2f + 2.0f;
        box = glm::vec4(std::min(box.x, s.at.x - r), std::min(box.y, s.at.z - r), std::max(box.z, s.at.x + r), std::max(box.w, s.at.z + r));
    }
    on = true;
}

std::string Course::text() const {
    if (!on) return "";
    std::ostringstream o;
    o << "2 " << dir.x << " " << dir.y << " " << door.x << " " << door.y << " " << door.z << " " << distance << " " << back << " " << rise << " " << seed;
    if (arena.on) o << " " << arena.text();
    if (duel.on) o << " " << duel.text();
    return o.str();
}

bool Course::read(const std::string& t) {
    *this = Course();
    std::istringstream in(t);
    int v = 0;
    const bool ok = (bool)(in >> v >> dir.x >> dir.y >> door.x >> door.y >> door.z >> distance >> back >> rise >> seed);
    if (!ok || v != 2 || std::abs(dir.x) + std::abs(dir.y) != 1 || distance < 100 || distance > 6000 || back < 0 || back > 2000 || rise < 0) { *this = Course(); return false; }
    build();
    // then the room sets, each a tag and its numbers: "A ..." the sky rooms, "D ..." the duel
    std::string word, part;
    auto take = [&]() {
        Arena r;
        if (!part.empty() && r.read(part)) (r.tag == 'D' ? duel : arena) = r;
        part.clear();
    };
    while (in >> word) {
        if (word == "A" || word == "D") take();
        part += (part.empty() ? "" : " ") + word;
    }
    take();
    return true;
}

Course Course::choose(const TerrainGenerator& land, glm::vec3 centre, float reach, int size, int distance, int rise, uint32_t seed) {
    Course best;
    float bestScore = 1e9f;
    const glm::ivec2 D[4] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
    for (const glm::ivec2 d : D) {
        Course c;
        c.dir = d; c.distance = distance; c.back = (int)(reach - DOOR_IN); c.seed = seed;
        c.door = glm::ivec3(glm::floor(centre)) + glm::ivec3(d.x, 0, d.y) * c.back;
        if (c.door.x < 64 || c.door.z < 64 || c.door.x >= size - 64 || c.door.z >= size - 64) continue;
        const TerrainColumn at = land.column(c.door.x, c.door.z);
        c.door.y = at.ground;
        c.rise = std::min(rise, WORLD_HEIGHT - 160 - c.door.y);      // (the end's obelisk under the sky's top)
        if (c.rise < 60) continue;
        c.build();
        if (c.box.x < 64.0f || c.box.y < 64.0f || c.box.z > (float)size - 64.0f || c.box.w > (float)size - 64.0f) continue;
        // what stands in the way: the highest ground down the lane, over the fountain's own
        float high = 0.0f;
        for (float t = 40.0f; t < reach; t += 12.0f) for (int side = -30; side <= 30; side += 30) {
            const int x = (int)(centre.x + (float)d.x * t - (float)(d.y * side)), z = (int)(centre.z + (float)d.y * t + (float)(d.x * side));
            high = std::max(high, (float)land.getSurfaceY(x, z) - centre.y);
        }
        const float score = high + (at.waterLevel > at.ground ? 500.0f : 0.0f) + std::fabs((float)c.door.y - centre.y) * 0.3f;
        if (score < bestScore) { bestScore = score; best = c; }
    }
    return best;
}

void Course::column(int wx, int wz, TerrainColumn& c) const {
    const float x = (float)wx + 0.5f, z = (float)wz + 0.5f;
    if (!on || x < box.x || z < box.y || x > box.z || z > box.w) return;
    for (size_t i = 0; i < list.size(); i++) {
        const Stone& s = list[i];
        const glm::vec2 d(x - s.at.x, z - s.at.z);
        const float l = glm::length(d);
        if (l > s.r * 1.2f) continue;
        const float e = edge(s, std::atan2(d.y, d.x));
        if (l >= e) continue;
        const float in = 1.0f - l / e;                               // 0 at its rim
        const int top = (int)std::floor(s.at.y);
        const float rough = 0.75f + 0.5f * hash01(s.salt, (uint32_t)((wx >> 2) * 73856093) ^ (uint32_t)((wz >> 2) * 19349663));
        static const uint16_t PAVE = idOr("limestone", BLOCK_STONE), DARK = idOr("limestone_dark", BLOCK_STONE), GLOW = idOr("lamp_white", BLOCK_STONE);
        c.ground = top;
        c.floor = std::max(1, top - 3 - (int)(s.depth * std::pow(in, 0.6f) * rough));
        c.top = BLOCK_GRASS; c.sub = BLOCK_DIRT; c.deep = BLOCK_STONE; c.subDepth = 2;
        c.under = DARK; c.underDepth = std::min(3, c.ground - c.floor - 1);
        if (s.rest && e - l < (s.r > 30.0f ? 2.0f : 3.0f)) { c.top = PAVE; c.sub = PAVE; }       // a paved rim: a place to rest
        if (i + 1 == list.size()) {                                  // the goal: an obelisk, glowing at its top
            const int ox = (int)std::floor(s.at.x) + dir.x * OBELISK_AT, oz = (int)std::floor(s.at.z) + dir.y * OBELISK_AT;
            if (std::abs(wx - ox) <= 2 && std::abs(wz - oz) <= 2) { c.ground = top + OBELISK; c.top = c.sub = GLOW; c.subDepth = 9; c.deep = PAVE; }
            if (std::abs(wx - (int)std::floor(s.at.x)) <= 1 && std::abs(wz - (int)std::floor(s.at.z)) <= 1) { c.ground = top + PLINTH; c.top = c.sub = PAVE; }
        }
        return;
    }
}

void Course::archAt(glm::ivec2 dir, glm::ivec3 at, const std::function<void(glm::ivec3, uint16_t)>& put) {
    static const uint16_t L = idOr("limestone", BLOCK_STONE), D = idOr("limestone_dark", BLOCK_STONE), G = idOr("lamp_white", BLOCK_STONE);
    const glm::ivec3 f(dir.x, 0, dir.y), r(-dir.y, 0, dir.x);        // the way out, and across
    for (int a = -OPEN_W / 2 - POST; a < OPEN_W / 2 + POST; a++)
        for (int s = -1; s <= 1; s++)
            for (int y = 0; y < OPEN_H + 4; y++) {
                const bool post = a < -OPEN_W / 2 || a >= OPEN_W / 2;
                if (!post && y < OPEN_H) continue;
                const bool lamp = post && y == OPEN_H - 6 && (a == -OPEN_W / 2 - 2 || a == OPEN_W / 2 + 1);
                put(at + f * s + r * a + glm::ivec3(0, y, 0), lamp ? G : y < 2 || y >= OPEN_H + 3 ? D : L);
            }
}

void Course::stampDoor(Chunk& chunk, int cx, int cz, const TerrainGenerator& land) const {
    if (on) stampDoorAt(dir, door, chunk, cx, cz, land);
    arena.stampDoor(chunk, cx, cz, land);
    duel.stampDoor(chunk, cx, cz, land);
}

void Course::stampDoorAt(glm::ivec2 dir, glm::ivec3 door, Chunk& chunk, int cx, int cz, const TerrainGenerator& land) {
    const int D = VOXEL_DIM, x0 = cx * D, z0 = cz * D;
    if (door.x + BLEND < x0 || door.x - BLEND >= x0 + D || door.z + BLEND < z0 || door.z - BLEND >= z0 + D) return;
    static const uint16_t PAVE = idOr("limestone", BLOCK_STONE), EDGE = idOr("stone_bricks", BLOCK_STONE);
    for (int x = std::max(x0, door.x - BLEND); x <= std::min(x0 + D - 1, door.x + BLEND); x++)
        for (int z = std::max(z0, door.z - BLEND); z <= std::min(z0 + D - 1, door.z + BLEND); z++) {
            const float l = glm::length(glm::vec2((float)(x - door.x), (float)(z - door.z)));
            if (l > (float)BLEND) continue;
            const bool paved = l <= (float)PLATFORM;
            const TerrainColumn was = land.column(x, z);
            float t = paved ? 0.0f : (l - (float)PLATFORM) / (float)(BLEND - PLATFORM);
            t = t * t * (3.0f - 2.0f * t);
            const int top = (int)std::lround((float)door.y + (float)(was.ground - door.y) * t);
            for (int y = std::min(top, was.ground) - 3; y < top; y++)
                chunk.setBlock(x - x0, y, z - z0, y < top - 2 ? was.sub : paved ? (l > (float)PLATFORM - 1.5f ? EDGE : PAVE) : y == top - 1 ? was.top : was.sub);
            // open air over it (what grew or stood there, and any bank cut back)
            for (int y = top; y < std::max(top, was.ground) + (paved ? OPEN_H + 24 : 3); y++)
                if (chunk.typeAt(x - x0, y, z - z0) != BLOCK_AIR) chunk.setBlock(x - x0, y, z - z0, BLOCK_AIR);
        }
    archAt(dir, door, [&](glm::ivec3 p, uint16_t id) {
        if (p.x >= x0 && p.x < x0 + D && p.z >= z0 && p.z < z0 + D) chunk.setBlock(p.x - x0, p.y, p.z - z0, id);
    });
    chunk.compress();
}

void Course::stampStones(Chunk& chunk, int cx, int cz) const {
    const int D = VOXEL_DIM, x0 = cx * D, z0 = cz * D;
    if (!on || (float)(x0 + D) < box.x || (float)(z0 + D) < box.y || (float)x0 > box.z || (float)z0 > box.w) return;
    std::vector<TerrainColumn> cols((size_t)D * D);
    int lo = WORLD_HEIGHT, hi = 0;
    for (int x = 0; x < D; x++) for (int z = 0; z < D; z++) {
        TerrainColumn& c = cols[(size_t)x * D + z];
        c.ground = c.floor = 0;
        column(x0 + x, z0 + z, c);
        if (c.ground > c.floor) { lo = std::min(lo, c.floor); hi = std::max(hi, c.ground); }
    }
    if (hi <= lo) return;
    std::vector<uint16_t> vox((size_t)D * D * D);
    for (int si = lo / D; si <= (hi - 1) / D && si < SECTIONS; si++) {
        ChunkSection& sec = chunk.section(si);
        sec.snapshot()->expand(vox.data());
        for (int x = 0; x < D; x++) for (int z = 0; z < D; z++) {
            const TerrainColumn& c = cols[(size_t)x * D + z];
            for (int y = std::max(c.floor, si * D); y < std::min(c.ground, (si + 1) * D); y++)
                vox[(size_t)Chunk::index(x, y - si * D, z)] = y == c.ground - 1 ? c.top : y >= c.ground - 1 - c.subDepth ? c.sub
                                                            : y < c.floor + c.underDepth ? c.under : c.deep;
        }
        sec.setRle(RleData::build(vox.data()));
    }
}

bool Course::inLane(glm::vec3 centre, int x, int z) const {
    return (on && laneHas(dir, centre, x, z)) || arena.inLane(centre, x, z) || duel.inLane(centre, x, z);
}

bool Course::laneHas(glm::ivec2 dir, glm::vec3 centre, int x, int z) {
    const glm::vec2 d((float)x + 0.5f - centre.x, (float)z + 0.5f - centre.z);
    const float along = d.x * (float)dir.x + d.y * (float)dir.y, across = std::fabs(d.x * (float)dir.y - d.y * (float)dir.x);
    return along > 0.0f && across < LANE + LANE_WIDENS * along;
}

int Course::stoneNear(glm::vec3 p) const {
    if (!on || p.x < box.x || p.z < box.y || p.x > box.z || p.z > box.w) return -1;
    int best = -1;
    float nearest = 1e9f;
    for (size_t i = 0; i < list.size(); i++) {
        const glm::vec3 d = p - list[i].at;
        const float l = glm::length(glm::vec2(d.x, d.z)) - list[i].r + std::fabs(d.y);
        if (l < nearest) { nearest = l; best = (int)i; }
    }
    return nearest < 30.0f ? best : -1;        // (under them all, on the pocket's own island: not on the course)
}

glm::vec3 Course::restFor(int stone) const {
    for (int i = std::min(stone, (int)list.size() - 2); i > 0; i--)
        if (list[(size_t)i].rest) return list[(size_t)i].at;
    return list[0].at;
}

} // namespace pocket
