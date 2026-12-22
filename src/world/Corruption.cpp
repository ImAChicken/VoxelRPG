// The corruption (world/Corruption.h): its file, the spiral, the cut and the copying.
#include "Corruption.h"
#include "WorldSaveManager.h"
#include "../chunk/ChunkLoader.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace corruption {

// ── corruption.dat ────────────────────────────────────────
bool State::save(const std::string& folder) const {
    std::ofstream f(folder + "/corruption.dat");
    if (!f) return false;
    f << text();
    return (bool)f;
}

std::string State::text() const {
    std::ostringstream f;
    f << "# the corruption (world/Corruption.h): phase 0 none, 1 spreading, 2 open, 3 done\n"
      << "phase " << (int)phase << "\npocket " << (int)pocket << "\n"
      << "centre " << centre.x << " " << centre.y << " " << centre.z << "\n"
      << "sizes " << radius << " " << rim << " " << underside << " " << spreadSeconds << "\n"
      << "ring " << ringY << "\n"
      << "t " << t << "\nkind " << kind << "\n"
      << "instance " << (instance.empty() ? "-" : instance) << "\nworld " << (world.empty() ? "-" : world) << "\n"
      << "boss " << (boss.empty() ? "-" : boss) << " " << (int)bossSpawned << "\n";
    if (prize) f << "prize 1\n";
    if (arena) f << "arena " << arena << "\n";
    if (arenaPrize) f << "arena_prize 1\n";
    if (duel) f << "duel " << duel << "\n";
    if (chosen) f << "chosen " << chosen << "\n";
    if (duelPrize) f << "duel_prize 1\n";
    if (again) f << "again 1\n";
    if (!lake.empty()) f << "lake " << lake << "\n";
    if (glows()) f << "glow " << glowLake << " " << glowKind << " " << glowFrom.x << " " << glowFrom.y << " " << glowFrom.z << " " << glowAge << "\n";
    for (const glm::vec3& p : spent) f << "spent " << p.x << " " << p.y << " " << p.z << "\n";
    return f.str();
}

bool State::isSpent(glm::vec3 p) const {
    auto same = [&](glm::vec3 q) { return glm::length(q - p) < 2.0f; };
    if (phase == Phase::Done && !again && same(centre)) return true;
    return std::any_of(spent.begin(), spent.end(), same);
}

void State::finish(const State& p) {
    again = p.boss.empty() && p.phase != Phase::Done;
    phase = Phase::Done;
    if (p.phase == Phase::Done && !lake.empty() && !glows()) turnLake(lake, kind, centre);     // (won: its boss fell)
}

bool State::load(const std::string& folder) {
    std::ifstream in(folder + "/corruption.dat");
    if (!in) return false;
    std::ostringstream all;
    all << in.rdbuf();
    read(all.str());
    return true;
}

bool wayOut(const State& c, glm::vec3 from, const std::function<bool(int, int, int&)>& dry, glm::vec3& out) {
    const float a0 = std::atan2(from.z - c.centre.z, from.x - c.centre.x);
    for (float o = 90.0f; o <= 250.0f; o += 40.0f)       // (past the wall: shaders/corrupt.glsl CORRUPT_WALL, 48)
        for (int i = 0; i < 16; ++i) {                   // (your way first, then turning either side)
            const float a = a0 + (i % 2 ? 1.0f : -1.0f) * ((i + 1) / 2) * (6.2831853f / 16.0f);
            const int x = (int)std::floor(c.centre.x + std::cos(a) * (c.radius + o));
            const int z = (int)std::floor(c.centre.z + std::sin(a) * (c.radius + o));
            int ground = 0;
            if (!dry(x, z, ground)) continue;            // (in the lake)
            out = glm::vec3(x + 0.5f, (float)ground + 1.0f, z + 0.5f);
            return true;
        }
    return false;
}

void State::read(const std::string& text) {
    std::istringstream f(text);
    *this = State();
    std::string line;
    auto word = [](std::istringstream& ls) { std::string w; ls >> w; return w == "-" ? std::string() : w; };
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream ls(line);
        std::string k; ls >> k;
        if (k == "phase") { int p = 0; ls >> p; phase = (Phase)std::clamp(p, 0, 3); }
        else if (k == "pocket") { int p = 0; ls >> p; pocket = p != 0; }
        else if (k == "centre") ls >> centre.x >> centre.y >> centre.z;
        else if (k == "sizes") ls >> radius >> rim >> underside >> spreadSeconds;
        else if (k == "ring") ls >> ringY;
        else if (k == "t") ls >> t;
        else if (k == "kind") kind = word(ls);
        else if (k == "instance") instance = word(ls);
        else if (k == "world") world = word(ls);
        else if (k == "boss") { boss = word(ls); int b = 0; ls >> b; bossSpawned = b != 0; }
        else if (k == "prize") { int b = 0; ls >> b; prize = b != 0; }
        else if (k == "arena") ls >> arena;
        else if (k == "arena_prize") { int b = 0; ls >> b; arenaPrize = b != 0; }
        else if (k == "duel") ls >> duel;
        else if (k == "chosen") ls >> chosen;
        else if (k == "duel_prize") { int b = 0; ls >> b; duelPrize = b != 0; }
        else if (k == "again") { int b = 0; ls >> b; again = b != 0; }
        else if (k == "lake") lake = word(ls);
        else if (k == "glow") ls >> glowLake >> glowKind >> glowFrom.x >> glowFrom.y >> glowFrom.z >> glowAge;
        else if (k == "spent") { glm::vec3 p(0.0f); ls >> p.x >> p.y >> p.z; spent.push_back(p); }
    }
}

// ── The spiral ────────────────────────────────────────────
// ring: the chunk's distance in chunks, rounded; then round it by angle
// (0..1)
float spiralKey(glm::ivec2 c, glm::ivec2 c0) {
    const glm::vec2 d(c - c0);
    const float ring = std::floor(glm::length(d) + 0.5f);
    if (ring < 0.5f) return 0.5f;                       // (the middle: atan2 has no angle there)
    const float ang = (std::atan2(d.y, d.x) + 3.14159265f) / 6.2831853f;
    return ring + ang;
}

std::vector<glm::ivec2> spiral(glm::vec3 centre, float reach) {
    const glm::ivec2 c0((int)std::floor(centre.x / VOXEL_DIM), (int)std::floor(centre.z / VOXEL_DIM));
    const int n = (int)std::ceil(reach / VOXEL_DIM) + 1;
    std::vector<glm::ivec2> out;
    for (int dz = -n; dz <= n; dz++) for (int dx = -n; dx <= n; dx++) {
        const glm::ivec2 c = c0 + glm::ivec2(dx, dz);
        if (c.x < 0 || c.y < 0) continue;
        // the chunk's nearest point to the centre within reach
        const float nx = std::clamp(centre.x, (float)(c.x * VOXEL_DIM), (float)(c.x * VOXEL_DIM + VOXEL_DIM));
        const float nz = std::clamp(centre.z, (float)(c.y * VOXEL_DIM), (float)(c.y * VOXEL_DIM + VOXEL_DIM));
        if (glm::length(glm::vec2(nx - centre.x, nz - centre.z)) <= reach) out.push_back(c);
    }
    std::sort(out.begin(), out.end(), [&](glm::ivec2 a, glm::ivec2 b) { return spiralKey(a, c0) < spiralKey(b, c0); });
    return out;
}

// ── The cut ───────────────────────────────────────────────
namespace {
float hash2(int x, int z) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffff) / 16777215.0f;
}
// smooth value noise, 0..1, cells of 'size' voxels
float noise(float x, float z, float size) {
    x /= size; z /= size;
    const int ix = (int)std::floor(x), iz = (int)std::floor(z);
    float fx = x - ix, fz = z - iz;
    fx = fx * fx * (3.0f - 2.0f * fx); fz = fz * fz * (3.0f - 2.0f * fz);
    const float a = hash2(ix, iz), b = hash2(ix + 1, iz), c = hash2(ix, iz + 1), d = hash2(ix + 1, iz + 1);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fz;
}
}

bool strayed(const State& s, glm::vec3 p) {
    return glm::length(glm::vec2(p.x - s.centre.x, p.z - s.centre.z)) > s.radius + s.rim;
}

float killHeight(const State& s, float lastStood) {
    return std::min(lastStood, s.centre.y + 24.0f) - (8.0f + s.underside * 1.25f + 40.0f);
}

bool inClearing(const State& s, float reach, int x, int z) {
    const float d = glm::length(glm::vec2((float)x + 0.5f - s.centre.x, (float)z + 0.5f - s.centre.z));
    return reach > 0.0f && d < reach + (noise((float)x, (float)z, 48.0f) - 0.5f) * 40.0f;
}

void cut(Chunk& chunk, int cx, int cz, const State& s, const std::function<int(int, int)>& ground) {
    const int D = VOXEL_DIM;
    // each column: the lowest voxel kept (WORLD_HEIGHT: none)
    std::vector<int> keepFrom((size_t)D * D);
    int lowest = WORLD_HEIGHT, highest = 0;
    bool anyGone = false;
    for (int x = 0; x < D; x++) for (int z = 0; z < D; z++) {
        const int wx = cx * D + x, wz = cz * D + z;
        const float d = glm::length(glm::vec2((float)wx - s.centre.x, (float)wz - s.centre.z));
        // the edge, ragged: a few voxels either way
        const float edge = s.radius + s.rim + (noise((float)wx, (float)wz, 24.0f) - 0.5f) * 28.0f;
        int from = WORLD_HEIGHT;
        if (d < edge) {
            const float f = std::clamp(d / std::max(1.0f, edge), 0.0f, 1.0f);
            const float deep = 8.0f + s.underside * std::pow(1.0f - f * f, 0.6f) * (0.75f + 0.5f * noise((float)wx, (float)wz, 40.0f));
            from = std::max(0, ground(wx, wz) - (int)deep);
        }
        keepFrom[(size_t)x * D + z] = from;
        lowest = std::min(lowest, from);
        highest = std::max(highest, from);
        anyGone = anyGone || from > 0;
    }
    if (!anyGone) return;
    std::vector<uint16_t> vox((size_t)VOXEL_COUNT);
    for (int si = 0; si < SECTIONS; si++) {
        ChunkSection& sec = chunk.section(si);
        if (sec.isAir()) continue;
        const int y0 = si * D, y1 = y0 + D;
        if (y0 >= highest) continue;                                        // (above every cut: kept whole)
        if (y1 <= lowest) { sec.setRle(RleData::allAir()); continue; }      // (under every column's cut: gone)
        sec.snapshot()->expand(vox.data());
        for (int x = 0; x < D; x++) for (int z = 0; z < D; z++) {
            const int top = std::min(keepFrom[(size_t)x * D + z], y1);
            for (int y = y0; y < top; y++) vox[(size_t)((y - y0) * D + x) * D + z] = BLOCK_AIR;
        }
        sec.setRle(RleData::build(vox.data()));
    }
}

// ── The copying ───────────────────────────────────────────
void Spread::start(Job job, const State& s, const std::string& folder,
                   std::function<ChunkPtr(int, int)> source, std::function<int(int, int)> ground,
                   std::function<void(Chunk&, int, int)> clear, std::function<void(Chunk&, int, int)> over) {
    jobs.push_back(std::async(std::launch::async, [job = std::move(job), s, folder, source = std::move(source), ground = std::move(ground), clear = std::move(clear), over = std::move(over)]() {
        ChunkPtr c;
        if (!job.sections.empty()) {
            c = makeChunk();
            for (int si = 0; si < SECTIONS && si < (int)job.sections.size(); si++)
                c->section(si).setRle(job.sections[(size_t)si] ? job.sections[(size_t)si] : RleData::allAir());
        } else if (source) c = source(job.cx, job.cz);
        if (!c) return false;
        if (clear) clear(*c, job.cx, job.cz);
        cut(*c, job.cx, job.cz, s, ground);
        if (over) over(*c, job.cx, job.cz);
        const std::filesystem::path p = WorldSaveManager::chunkPath(folder, job.cx, job.cz);
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        return ChunkLoader::save(*c, p, job.cx, 0, job.cz);
    }));
}

bool Spread::poll() {
    for (auto it = jobs.begin(); it != jobs.end();) {
        if (it->wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            if (it->get()) done++; else failed++;
            it = jobs.erase(it);
        } else ++it;
    }
    return jobs.empty();
}

} // namespace corruption
