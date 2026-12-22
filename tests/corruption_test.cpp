// corruption_test: the golden pole's corruption (world/Corruption.h), without a window.
//   the spiral: every chunk in reach, nearest ring first, each once
//   the cut: past the disc's edge nothing, under it a tapered underside, the surface untouched
//   corruption.dat: saved and read back
//   the copying: a chunk copied on a worker, cut, saved, and read back from the pocket's folder
//   the pocket world type: no ground of its own
//   the fountain: its pocket's look and words, left is not won, the clearing round it
//   portals.toml: the corrupted_pocket kind and its numbers
// Run from the repo root (it reads data/).
#include "../src/world/Corruption.h"
#include "../src/world/Realm.h"
#include "../src/render/EncounterSky.h"
#include "../src/world/WorldSaveManager.h"
#include "../src/chunk/ChunkLoader.h"
#include "../src/worldgen/WorldType.h"
#include "../src/worldgen/SliceGenerator.h"
#include "../src/worldgen/SliceChart2.h"
#include "../src/game/StructureRegistry.h"
#include "../src/world/Decorations.h"
#include "../src/game/ItemRegistry.h"
#include "../src/npc/NpcTypes.h"
#include "../src/worldgen/PocketGenerator.h"
#include <cstdio>
#include <filesystem>
#include <set>
#include <thread>
#include <chrono>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); fails++; } } while (0)

// a test chunk: stone up to y 200, grass on top
static ChunkPtr hill() {
    ChunkPtr c = makeChunk();
    for (int x = 0; x < VOXEL_DIM; x++) for (int z = 0; z < VOXEL_DIM; z++) {
        for (int y = 0; y < 200; y++) c->setBlock(x, y, z, 1);
        c->setBlock(x, 200, z, 2);
    }
    c->compress();
    return c;
}
static int topOf(const Chunk& c, int x, int z) { for (int y = WORLD_HEIGHT - 1; y >= 0; y--) if (c.typeAt(x, y, z) != BLOCK_AIR) return y; return -1; }
static int bottomOf(const Chunk& c, int x, int z) { for (int y = 0; y < WORLD_HEIGHT; y++) if (c.typeAt(x, y, z) != BLOCK_AIR) return y; return -1; }

int main() {
    corruption::State s;
    s.centre = glm::vec3(5 * VOXEL_DIM + 40.5f, 201.0f, 7 * VOXEL_DIM + 90.5f);
    s.radius = 320.0f; s.rim = 96.0f; s.underside = 150.0f;

    // ── the spiral ───────────────────────────────────────
    {
        const float reach = s.radius + s.rim + 16.0f;
        auto order = corruption::spiral(s.centre, reach);
        std::set<std::pair<int, int>> seen;
        for (auto c : order) seen.insert({ c.x, c.y });
        CHECK(seen.size() == order.size(), "the spiral has a chunk twice");
        CHECK(!order.empty() && order[0] == glm::ivec2(5, 7), "the spiral starts at the pole's chunk (got %d %d)", order.empty() ? -1 : order[0].x, order.empty() ? -1 : order[0].y);
        const glm::ivec2 c0(5, 7);
        bool rising = true;
        for (size_t i = 1; i < order.size(); i++)
            if (corruption::spiralKey(order[i], c0) < corruption::spiralKey(order[i - 1], c0)) rising = false;
        CHECK(rising, "the spiral goes out ring by ring");
        // every chunk the disc touches is in it
        for (int cx = 0; cx < 12; cx++) for (int cz = 0; cz < 14; cz++) {
            const float nx = std::clamp(s.centre.x, (float)(cx * VOXEL_DIM), (float)(cx * VOXEL_DIM + VOXEL_DIM));
            const float nz = std::clamp(s.centre.z, (float)(cz * VOXEL_DIM), (float)(cz * VOXEL_DIM + VOXEL_DIM));
            if (glm::length(glm::vec2(nx - s.centre.x, nz - s.centre.z)) < s.radius + s.rim)
                CHECK(seen.count({ cx, cz }), "chunk %d %d touches the disc but isn't copied", cx, cz);
        }
        std::printf("spiral: %zu chunks\n", order.size());
    }

    // ── the cut ──────────────────────────────────────────
    auto ground = [](int, int) { return 200; };
    {
        // the pole's own chunk: the surface kept, the bottom cut away deep under the middle
        ChunkPtr c = hill();
        corruption::cut(*c, 5, 7, s, ground);
        const int lx = 40, lz = 90;
        CHECK(topOf(*c, lx, lz) == 200, "the surface under the pole stays (top %d)", topOf(*c, lx, lz));
        const int b = bottomOf(*c, lx, lz);
        CHECK(b > 0 && 200 - b >= 100, "under the middle the disc is deep but floating (bottom %d)", b);
        // a chunk far outside: all gone
        ChunkPtr far = hill();
        corruption::cut(*far, 0, 0, s, ground);
        CHECK(topOf(*far, 0, 0) == -1 && topOf(*far, 64, 64) == -1, "past the disc's edge nothing is left");
        // near the edge: thin
        ChunkPtr edge = hill();
        const int ex = (int)(s.centre.x + s.radius + s.rim - 40.0f);
        const int ecx = ex / VOXEL_DIM;
        corruption::cut(*edge, ecx, 7, s, ground);
        const int eb = bottomOf(*edge, ex - ecx * VOXEL_DIM, lz);
        CHECK(eb > 0 && 200 - eb < 90, "the rim is thinner than the middle (depth %d)", eb < 0 ? -1 : 200 - eb);
        CHECK(topOf(*edge, ex - ecx * VOXEL_DIM, lz) == 200, "the rim's surface stays");
    }

    // ── corruption.dat ───────────────────────────────────
    const std::string folder = "build/corruption_test_world";
    std::error_code ec;
    std::filesystem::remove_all(folder, ec);
    std::filesystem::create_directories(folder, ec);
    {
        corruption::State w = s;
        w.spent = { glm::vec3(10.5f, 200.0f, 20.5f) };
        w.phase = corruption::Phase::Open; w.pocket = true; w.t = 4.5f;
        w.instance = "vertical_slice"; w.world = "Main/instances/vertical_slice"; w.boss = "crypt_lord"; w.bossSpawned = true;
        CHECK(w.save(folder), "corruption.dat saves");
        corruption::State r;
        CHECK(r.load(folder), "corruption.dat loads");
        CHECK(r.phase == corruption::Phase::Open && r.pocket && r.bossSpawned && r.boss == "crypt_lord" && r.world == w.world &&
              r.instance == w.instance && std::abs(r.centre.x - w.centre.x) < 0.01f && std::abs(r.radius - 320.0f) < 0.01f &&
              std::abs(r.t - 4.5f) < 0.01f, "corruption.dat reads back what it wrote");
        CHECK(r.spent.size() == 1 && r.isSpent(glm::vec3(10.5f, 200.0f, 20.5f)) && !r.isSpent(w.centre), "a pole beaten before stays spent, this one isn't yet");
        r.phase = corruption::Phase::Done;
        CHECK(r.isSpent(w.centre) && !r.isSpent(glm::vec3(5000.5f, 200.0f, 20.5f)), "done: this pole's spent, another one isn't");
        corruption::State e;
        e.instance = ""; e.world = "";
        e.save(folder);
        corruption::State re; re.load(folder);
        CHECK(re.instance.empty() && re.world.empty() && re.phase == corruption::Phase::None, "empty names read back empty");
    }

    // ── the copying ──────────────────────────────────────
    {
        corruption::Spread sp;
        corruption::Spread::Job job; job.cx = 5; job.cz = 7;         // (not loaded: from the source)
        sp.start(job, s, folder, [](int, int) { return hill(); }, ground);
        ChunkPtr loaded = hill();
        corruption::Spread::Job job2; job2.cx = 6; job2.cz = 7;      // (loaded: its sections as they are)
        for (int si = 0; si < SECTIONS; si++) job2.sections.push_back(loaded->snapshot(si));
        sp.start(std::move(job2), s, folder, nullptr, ground);
        for (int i = 0; i < 2000 && !sp.poll(); i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        CHECK(sp.done == 2 && sp.failed == 0, "two chunks copied (done %zu, failed %zu)", sp.done, sp.failed);
        Chunk back;
        CHECK(ChunkLoader::load(WorldSaveManager::chunkPath(folder, 5, 7), back), "the copy is in the pocket's chunks/");
        CHECK(topOf(back, 40, 90) == 200 && bottomOf(back, 40, 90) > 0, "the copy is cut (bottom %d)", bottomOf(back, 40, 90));
        CHECK(topOf(*loaded, 0, 0) == 200 && bottomOf(*loaded, 0, 0) == 0, "the world's own chunk is left alone");
    }
    std::filesystem::remove_all(folder, ec);

    // ── the pocket world type ────────────────────────────
    {
        CHECK(worldTypeFromKey("pocket") == WorldType::Pocket, "\"pocket\" is the pocket world type");
        auto g = makeGenerator(WorldType::Pocket, 7, worldSizeFor(WorldType::Pocket, 0));
        TerrainColumn col = g->column(1000, 1000);
        CHECK(col.floor >= col.ground, "a pocket world has no ground of its own");
        CHECK(worldSizeFor(WorldType::Pocket, 0) >= 1, "a pocket world has a size");
    }

    // ── portals.toml ─────────────────────────────────────
    {
        realm::gDungeonKinds.load();
        const realm::DungeonKind* k = realm::gDungeonKinds.find("corrupted_pocket");
        CHECK(k != nullptr, "portals.toml has corrupted_pocket");
        if (k) {
            CHECK(k->type == WorldType::Pocket, "corrupted_pocket is a pocket world");
            CHECK(!k->menu, "it isn't on a gate's menu");
            CHECK(!k->respawnPortal, "crossing into it doesn't set your portal respawn (respawn_portal = false)");
            CHECK(k->radius > 100.0f && k->rim > 0.0f && k->spreadSeconds >= 1.0f && k->boss=="storm_summoner", "new pockets select the storm summoner");
            std::printf("corrupted_pocket: radius %.0f, rim %.0f, %.0f s, boss %s\n", k->radius, k->rim, k->spreadSeconds, k->boss.c_str());
        }
    }

    // ── the second pole's pocket and its sky ─────────────
    {
        const realm::DungeonKind* k = realm::gDungeonKinds.find("ember_pocket");
        CHECK(k && k->type == WorldType::Pocket && !k->menu && !k->respawnPortal && k->boss == "flame_tyrant", "the second pole's pocket has the Flame Tyrant");
        using namespace encounterSky;
        rules.load();
        CHECK(Registry::lookup(rules.triggers, "golden_pole") == Look::RedMoon, "the golden pole's sky is red");
        CHECK(Registry::lookup(rules.triggers, "ember_pocket") == Look::PurpleMoon, "the second pole's is purple");
        SkyState sky; purpleMoon(sky);
        CHECK(sky.horizon.b > sky.horizon.r && sky.horizon.r > sky.horizon.g, "  (purple: more blue than red, least green)");
    }

    // ── the fountain's pocket: its own colours and words, no boss, left is not won ──
    {
        const realm::DungeonKind* f = realm::gDungeonKinds.find("fountain_pocket");
        CHECK(f && f->type == WorldType::Pocket && !f->menu && f->boss.empty(), "portals.toml has the fountain's pocket, with no boss");
        if (f) {
            CHECK(f->lawn && f->blood == 0.0f && f->lawnTip.g > 0.8f && f->lawnTip.g > f->lawnTip.r && f->lawnTip.g > f->lawnTip.b, "  bright green grass, no red");
            CHECK(f->mist.r > 0.8f && f->mist.g > 0.8f && f->mist.b > 0.8f, "  white mist");
            CHECK(f->sayTouch.find("pole") == std::string::npos && f->sayFall.find("red") == std::string::npos, "  its own words");
        }
        const realm::DungeonKind& p = realm::gDungeonKinds.pocket("corrupted_pocket");
        CHECK(!p.lawn && p.blood == 1.0f && std::fabs(p.mist.r - 0.5f) < 1e-4f && p.sayCold == "The pole is cold. Its power is spent.", "the pole's are as they were");
        encounterSky::Registry rules; rules.load();
        CHECK(rules.triggers.count("fountain_pocket") && rules.triggers["fountain_pocket"] == encounterSky::Look::World, "the fountain leaves the sky alone");

        corruption::State in; in.pocket = true; in.phase = corruption::Phase::Open;
        corruption::State out; out.centre = glm::vec3(100.5f, 50.0f, 100.5f); out.phase = corruption::Phase::Open;
        out.finish(in);
        CHECK(out.phase == corruption::Phase::Done && !out.isSpent(out.centre), "left without winning: it can be used again");
        corruption::State back; back.read(out.text());
        CHECK(back.again && !back.isSpent(out.centre), "  after loading too");
        in.phase = corruption::Phase::Done; out.finish(in);
        CHECK(out.isSpent(out.centre), "won: spent");
        in.phase = corruption::Phase::Open; in.boss = "storm_summoner"; out.finish(in);
        CHECK(out.isSpent(out.centre), "a boss's pocket closing: spent, as before");
    }

    // ── the big lake turned to light once the pole's boss has fallen (State glow*; Eddie, 2026-12-21) ──
    {
        const realm::DungeonKind& pole = realm::gDungeonKinds.pocket("corrupted_pocket");
        CHECK(pole.lake == "big" && pole.lakeBright.b > 0.8f && realm::gDungeonKinds.pocket("ember_pocket").lake.empty(), "the golden pole's turns the big lake; the second pole's nothing");
        corruption::State in; in.pocket = true; in.phase = corruption::Phase::Open; in.boss = "storm_summoner";
        corruption::State out; out.centre = glm::vec3(100.0f, 50.0f, 100.0f); out.phase = corruption::Phase::Open; out.lake = "big";
        corruption::State lost = out; lost.finish(in);
        CHECK(!lost.glows(), "the pocket closing with its boss still up: the lake's as it was");
        in.phase = corruption::Phase::Done; out.finish(in);
        CHECK(out.glows() && out.glowRing() == 0.0f && !out.glowsAt(out.centre), "its boss beaten: it's begun, from the pole");
        for (int i = 0; i < 510; i++) out.glowTick(1.0f / 60.0f);
        const float r = out.glowRing();
        CHECK(r > 150.0f && r < 260.0f && out.glowsAt(out.centre + glm::vec3(100, 0, 0)) && !out.glowsAt(out.centre + glm::vec3(400, 0, 0)), "  a ring running out over it");
        corruption::State back; back.read(out.text());
        CHECK(back.glows() && back.glowLake == "big" && back.glowKind == out.kind && std::fabs(back.glowRing() - r) < 1.0f, "  saved as it goes");
        for (int i = 0; i < 60 * 40; i++) out.glowTick(1.0f / 60.0f);
        CHECK(out.glowsAt(out.centre + glm::vec3(5000, 0, 0)), "  and in the end all of it, for good");
        const slice2::Params P = slice2::params3(5, 1, 2);
        const SliceGenerator g(5, slice::MAP_CHUNKS, 2, false, &P);
        glm::vec4 c(0.0f);
        CHECK(g.lakeCircle("big", c) && c.z > 200.0f && g.lakeWaterAt("big", c.x, c.y) && !g.lakeWaterAt("lake1", c.x, c.y) && g.column((int)c.x, (int)c.y).waterLevel == (int)c.w, "the big lake's circle: its middle in its water, its top the water's");
        glm::vec3 far = out.centre; for (const auto& s : g.placeSites()) if (SliceGenerator::isPole(s)) far = glm::vec3(s.at);
        CHECK((glm::length(glm::vec2(far.x - c.x, far.z - c.y)) + c.z) / corruption::State::GLOW_SPEED + corruption::State::GLOW_WAIT < corruption::State::GLOW_FULL, "  the ring's over all of it in time");
    }

    // ── the fountain's clearing: no tree left round it, the edge's trees whole, the ground untouched ──
    {
        const float reach = realm::gDungeonKinds.pocket("fountain_pocket").clearing;
        CHECK(reach >= 200.0f && reach < 360.0f, "a big clearing, with the island's edge (416) left wooded (%.0f)", reach);
        CHECK(gRegistry.load("data/registry/blocks.toml"), "blocks.toml loads");
        if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
        gStructures.load("data/registry/structures.toml");
        SliceGenerator g(4, SliceGenerator::SIZE_CHUNKS, 2);
        corruption::State st;
        for (const SliceGenerator::Site& site : g.placeSites()) if (SliceGenerator::isFountain(site)) st.centre = glm::vec3(site.at) + glm::vec3(0.5f, 0.0f, 0.5f);
        auto gone = [&](int x, int z) { return corruption::inClearing(st, reach, x, z); };
        const int C = TerrainGenerator::treeCell();
        int cleared = 0, kept = 0, left = 0, hurt = 0, dug = 0;
        const int mx = (int)st.centre.x / VOXEL_DIM, mz = (int)st.centre.z / VOXEL_DIM;
        for (int k = -1; k <= 3; k++) {                              // a row of chunks from the middle out past the edge
            const int cx = mx + k, cz = mz;
            ChunkPtr c = g.generateChunk(cx, cz), was = g.generateChunk(cx, cz);
            g.clearTrees(*c, cx, cz, gone);
            auto wood = [&](const Chunk& ch, glm::ivec3 p) { int n = 0; for (int y = p.y; y < p.y + 12; y++) n += gRegistry.get(ch.typeAt(p.x - cx * VOXEL_DIM, y, p.z - cz * VOXEL_DIM)).material == "wood"; return n; };
            for (int tx = cx * VOXEL_DIM / C; tx <= (cx + 1) * VOXEL_DIM / C; tx++) for (int tz = cz * VOXEL_DIM / C; tz <= (cz + 1) * VOXEL_DIM / C; tz++) {
                TerrainGenerator::NaturalTree t;
                if (!g.naturalTreeInCell(tx, tz, t) || t.base.x / VOXEL_DIM != cx || t.base.z / VOXEL_DIM != cz || !wood(*was, t.base)) continue;
                if (gone(t.base.x, t.base.z)) { cleared++; left += wood(*c, t.base) > 0; }
                else { kept++; hurt += wood(*c, t.base) != wood(*was, t.base); }
            }
            for (int x = 0; x < VOXEL_DIM; x += 5) for (int z = 0; z < VOXEL_DIM; z += 5) {
                const int gy = g.getSurfaceY(cx * VOXEL_DIM + x, cz * VOXEL_DIM + z);
                for (int y = gy - 4; y < gy; y++) dug += c->typeAt(x, y, z) != was->typeAt(x, y, z);
            }
        }
        std::printf("clearing: %d trees gone, %d kept\n", cleared, kept);
        CHECK(cleared > 0 && left == 0, "trees round the fountain are gone (%d of %d left)", left, cleared);
        CHECK(kept > 0 && hurt == 0, "the edge's stay whole (%d of %d cut)", hurt, kept);
        CHECK(dug == 0, "the ground's as it was (%d voxels changed)", dug);
    }

    // ── the fountain's far island (worldgen/PocketCourse.h): on every slice map, every jump one a player can make ──
    {
        const realm::DungeonKind& kind = realm::gDungeonKinds.pocket("fountain_pocket");
        CHECK(kind.courseDistance > 0, "the fountain's pocket has a course");
        for (int version = 1; version <= 2; version++) for (uint64_t seed : { 1ull, 4ull, 7ull, 42ull }) {
            SliceGenerator g(seed, SliceGenerator::SIZE_CHUNKS, version);
            glm::vec3 centre(0.0f);
            for (const SliceGenerator::Site& site : g.placeSites()) if (SliceGenerator::isFountain(site)) centre = glm::vec3(site.at) + glm::vec3(0.5f, 0.0f, 0.5f);
            const float reach = kind.radius + kind.rim;
            const pocket::Course k = pocket::Course::choose(g, centre, reach, SliceGenerator::SIZE_CHUNKS * VOXEL_DIM, kind.courseDistance, kind.courseRise, 5);
            CHECK(k.on, "slice %d seed %d: room for the far island", version, (int)seed);
            if (!k.on) continue;
            float worst = 0.0f, steep = 0.0f;
            for (size_t i = 0; i + 1 < k.list.size(); i++) {
                const float up = k.list[i + 1].at.y - k.list[i].at.y, gap = k.gapAfter(i);
                steep = std::max(steep, up);
                worst = std::max(worst, gap / pocket::Course::jumpReach(up, 60.0f));
            }
            const glm::vec3 far(k.list[0].at), end = k.list.back().at;
            std::printf("course: slice %d seed %d: way out %d %d, lane's end %d, %d stones, the end %.0f up, hardest jump %.0f%% of a sprint's\n", version, (int)seed, k.dir.x, k.dir.y,
                        k.door.y - (int)centre.y, (int)k.list.size() - 2, end.y - centre.y, worst * 100.0f);
            CHECK(worst < 0.8f && steep <= 12.0f, "  every jump can be made in one (%.2f, up %.0f)", worst, steep);
            CHECK(glm::length(glm::vec2(end.x - centre.x, end.z - centre.z)) < 4.0f, "  and straight over the fountain (%.0f %.0f off)", end.x - centre.x, end.z - centre.z);
            const glm::vec2 line(far.x - centre.x, far.z - centre.z);
            CHECK(std::fabs(line.x * k.dir.y - line.y * k.dir.x) < 4.0f && line.x * k.dir.x + line.y * k.dir.y > (float)kind.courseDistance, "  the far island's in line with the door");
            float crowd = 1e9f;                                   // (no two that aren't neighbours near enough to skip to, or over one another)
            for (size_t i = 0; i < k.list.size(); i++) for (size_t j = i + 2; j < k.list.size(); j++)
                crowd = std::min(crowd, glm::length(glm::vec2(k.list[i].at.x - k.list[j].at.x, k.list[i].at.z - k.list[j].at.z)) - k.list[i].r - k.list[j].r);
            CHECK(crowd > 8.0f, "  its stones keep apart (%.0f)", crowd);
            CHECK(end.y - centre.y > 200.0f, "  its end is high above the fountain's island (%.0f)", end.y - centre.y);
            CHECK(glm::length(far - centre) > reach * 2.0f, "  the far island's well clear of this one");
            pocket::Course again; again.read(k.text());
            CHECK(again.on && again.list.size() == k.list.size() && glm::length(again.list.back().at - end) < 0.01f && again.arrive == k.arrive, "  the same from its text");
            CHECK(k.stoneNear(k.list[9].at) == 9 && glm::length(k.restFor(9) - k.list[7].at) < 0.01f && k.stoneNear(centre) == -1, "  falling from stone 9: back to stone 7");
            if (seed != 4) continue;
            // the far island as the pocket makes it: ground under its arch, the opening clear
            PocketGenerator pg(1, SliceGenerator::SIZE_CHUNKS);
            pg.setCourse(k.text());
            ChunkPtr c = pg.generateChunk(k.arrive.x / VOXEL_DIM, k.arrive.z / VOXEL_DIM);
            const int ax = k.arrive.x % VOXEL_DIM, az = k.arrive.z % VOXEL_DIM;
            bool clear = true;
            for (int y = 0; y < pocket::Course::OPEN_H; y++) clear = clear && c->typeAt(ax, k.arrive.y + y, az) == BLOCK_AIR;
            CHECK(clear && c->typeAt(ax, k.arrive.y - 1, az) != BLOCK_AIR && c->typeAt(ax, k.arrive.y + pocket::Course::OPEN_H, az) != BLOCK_AIR, "  an arch to come out of");
            // the door's side: a level platform, its arch, and the lane cleared
            ChunkPtr d = g.generateChunk(k.door.x / VOXEL_DIM, k.door.z / VOXEL_DIM);
            k.stampDoor(*d, k.door.x / VOXEL_DIM, k.door.z / VOXEL_DIM, g);
            const int dx = k.door.x % VOXEL_DIM, dz = k.door.z % VOXEL_DIM;
            CHECK(d->typeAt(dx, k.door.y - 1, dz) != BLOCK_AIR && d->typeAt(dx, k.door.y + 3, dz) == BLOCK_AIR && d->typeAt(dx, k.door.y + pocket::Course::OPEN_H, dz) != BLOCK_AIR, "  the door's arch on its platform");
            // the end, over the island itself: in the copied chunk
            const glm::ivec3 e(glm::floor(end));
            ChunkPtr o = g.generateChunk(e.x / VOXEL_DIM, e.z / VOXEL_DIM);
            k.stampStones(*o, e.x / VOXEL_DIM, e.z / VOXEL_DIM);
            CHECK(o->typeAt(e.x % VOXEL_DIM, e.y, e.z % VOXEL_DIM) != BLOCK_AIR && o->typeAt(e.x % VOXEL_DIM, e.y + 4, e.z % VOXEL_DIM) == BLOCK_AIR &&
                  o->typeAt(e.x % VOXEL_DIM, (int)centre.y + 120, e.z % VOXEL_DIM) == BLOCK_AIR, "  the end hangs in the sky over the fountain");
            CHECK(k.inLane(centre, k.door.x, k.door.z) && !k.inLane(centre, (int)centre.x - k.dir.x * 60, (int)centre.z - k.dir.y * 60), "  the lane goes the door's way only");
        }
    }

    // ── the fountain's second door: its sky rooms (worldgen/PocketArena.h) on every slice map ──
    {
        const realm::DungeonKind& kind = realm::gDungeonKinds.pocket("fountain_pocket");
        CHECK(kind.arenaDistance > 0 && kind.arena.size() == 3, "the fountain's pocket has sky rooms (%d)", (int)kind.arena.size());
        CHECK(kind.duelDistance > 0 && kind.duel.size() == 1 && kind.duel[0].waves.size() == 1 && kind.duel[0].waves[0].size() == 1, "and a duel: one room, one champion");
        gItems.load(gRegistry, "data/registry/items.toml");
        gNpcTypes.load("data/registry/npcs.toml", "data/characters/presets.toml");
        for (const auto& room : kind.arena) for (const auto& wave : room.waves) for (const std::string& id : wave)
            CHECK(gNpcTypes.find(id) != nullptr, "  its fights are npcs.toml's ('%s')", id.c_str());
        for (const std::string& p : kind.arenaPrizes) CHECK(gItems.find(p) != 0, "  its prizes are items ('%s')", p.c_str());
        for (const auto& room : kind.duel) for (const auto& wave : room.waves) for (const std::string& id : wave)
            CHECK(gNpcTypes.find(id) != nullptr && gNpcTypes.find(id)->boss, "  the duel's champion is a boss ('%s')", id.c_str());
        for (const std::string& p : kind.duelPrizes) CHECK(gItems.find(p) != 0, "  the duel's prizes are items ('%s')", p.c_str());
        const uint16_t SKY = gRegistry.getIDByName("sky_wall");
        CHECK(SKY != 0 && !(gRegistry.get(SKY).flags & VF_DESTRUCTIBLE), "a sky wall block, one that can't be broken");
        for (int version = 1; version <= 2; version++) for (uint64_t seed : { 1ull, 4ull, 7ull, 42ull }) {
            SliceGenerator g(seed, SliceGenerator::SIZE_CHUNKS, version);
            glm::vec3 centre(0.0f);
            for (const SliceGenerator::Site& site : g.placeSites()) if (SliceGenerator::isFountain(site)) centre = glm::vec3(site.at) + glm::vec3(0.5f, 0.0f, 0.5f);
            const float reach = kind.radius + kind.rim;
            pocket::Course k = pocket::Course::choose(g, centre, reach, SliceGenerator::SIZE_CHUNKS * VOXEL_DIM, kind.courseDistance, kind.courseRise, 5);
            k.arena = pocket::Arena::choose(g, centre, reach, SliceGenerator::SIZE_CHUNKS * VOXEL_DIM, kind.arenaDistance, (int)kind.arena.size(), 9, k.dir);
            k.duel = pocket::Arena::choose(g, centre, reach, SliceGenerator::SIZE_CHUNKS * VOXEL_DIM, kind.duelDistance, (int)kind.duel.size(), 11, k.dir,
                                           k.arena.dir, 'D');
            CHECK(k.duel.on && k.duel.rooms == 1 && k.duel.dir != k.dir && k.duel.dir != k.arena.dir,
                  "slice %d seed %d: the duel, a third way out (%d %d)", version, (int)seed, k.duel.dir.x, k.duel.dir.y);
            {
                pocket::Course both; both.read(k.text());
                CHECK(both.duel.on && both.duel.tag == 'D' && both.duel.door == k.duel.door && both.arena.on && both.arena.tag == 'A', "  both room sets from its text");
                float clear = 1e9f;
                for (int i = 0; i < k.arena.rooms; i++) clear = std::min(clear, glm::length(glm::vec2((float)(k.arena.room(i).x - k.duel.room(0).x), (float)(k.arena.room(i).z - k.duel.room(0).z))));
                CHECK(clear > 300.0f, "  the duel's room well apart from the sky rooms (%.0f)", clear);
            }
            const pocket::Arena& a = k.arena;
            CHECK(a.on && a.dir != k.dir && a.rooms == 3, "slice %d seed %d: room for the sky rooms, another way out (%d %d, the far island's %d %d)",
                  version, (int)seed, a.dir.x, a.dir.y, k.dir.x, k.dir.y);
            if (!a.on) continue;
            pocket::Course again; again.read(k.text());
            CHECK(again.arena.on && again.arena.door == a.door && again.arena.rooms == a.rooms && again.arena.room(2) == a.room(2), "  the same from its text");
            float apart = 1e9f;                                   // (well clear of the island, the far island and its stones)
            for (int i = 0; i < a.rooms; i++) {
                apart = std::min(apart, glm::length(glm::vec2(a.room(i).x - centre.x, a.room(i).z - centre.z)) - reach);
                for (const pocket::Stone& s : k.list) apart = std::min(apart, glm::length(glm::vec2(a.room(i).x - s.at.x, a.room(i).z - s.at.z)) - s.r - 50.0f);
            }
            CHECK(apart > 100.0f, "  the rooms keep clear of everything else (%.0f)", apart);
            CHECK(a.roomAt(glm::vec3(a.room(1)) + glm::vec3(0.5f, 1.0f, 0.5f)) == 1 && a.roomAt(glm::vec3(a.door)) == -1 && a.roomAt(centre) == -1, "  which room you're in");
            if (seed != 4) continue;
            // a room as the pocket makes it: a floor, sky walls all round, an arch at each end, open over it
            PocketGenerator pg(1, SliceGenerator::SIZE_CHUNKS);
            pg.setCourse(k.text());
            int floors = 0, walls = 0, gaps = 0, arches = 0;
            for (int i = 0; i < a.rooms; i++) {
                const glm::ivec3 m = a.room(i);
                auto at = [&](glm::ivec3 p) {
                    ChunkPtr c = pg.generateChunk(p.x / VOXEL_DIM, p.z / VOXEL_DIM);
                    return c->typeAt(((p.x % VOXEL_DIM) + VOXEL_DIM) % VOXEL_DIM, p.y, ((p.z % VOXEL_DIM) + VOXEL_DIM) % VOXEL_DIM);
                };
                floors += at(m - glm::ivec3(0, 1, 0)) != BLOCK_AIR && at(m + glm::ivec3(6, 0, 0)) == BLOCK_AIR && at(m + glm::ivec3(6, pocket::Arena::WALL_H + 2, 0)) == BLOCK_AIR;
                for (int s = 0; s < 4; s++) {                     // the walls: every side, the whole way up, sky wall all through
                    const glm::ivec3 side = s == 0 ? glm::ivec3(pocket::Arena::HALF, 0, 5) : s == 1 ? glm::ivec3(-pocket::Arena::HALF - 1, 0, -9)
                                          : s == 2 ? glm::ivec3(12, 0, pocket::Arena::HALF + 1) : glm::ivec3(-3, 0, -pocket::Arena::HALF - 2);
                    for (int y = 0; y < pocket::Arena::WALL_H; y += 5) (at(m + side + glm::ivec3(0, y, 0)) == SKY ? walls : gaps)++;
                }
                for (glm::ivec3 e : { a.entry(i), a.exit(i) })
                    arches += at(e + glm::ivec3(0, pocket::Course::OPEN_H, 0)) != BLOCK_AIR && at(e + glm::ivec3(0, 3, 0)) == BLOCK_AIR;
            }
            CHECK(floors == a.rooms, "  every room has a floor and is open to the sky (%d of %d)", floors, a.rooms);
            CHECK(walls > 0 && gaps == 0, "  walled round in sky walls (%d gaps)", gaps);
            CHECK(arches == 2 * a.rooms, "  with an arch at each end (%d of %d)", arches, 2 * a.rooms);
            ChunkPtr d = g.generateChunk(a.door.x / VOXEL_DIM, a.door.z / VOXEL_DIM);
            k.stampDoor(*d, a.door.x / VOXEL_DIM, a.door.z / VOXEL_DIM, g);
            const int dx = a.door.x % VOXEL_DIM, dz = a.door.z % VOXEL_DIM;
            CHECK(d->typeAt(dx, a.door.y - 1, dz) != BLOCK_AIR && d->typeAt(dx, a.door.y + 3, dz) == BLOCK_AIR && d->typeAt(dx, a.door.y + pocket::Course::OPEN_H, dz) != BLOCK_AIR,
                  "  the second door's arch on its platform");
            CHECK(k.inLane(centre, a.door.x, a.door.z), "  its lane cleared too");
        }
    }

    // ── a pocket closes with the instance it was opened from (Eddie: the slice closed, he was trapped in it) ──
    {
        realm::Realm R;
        realm::Instance a; a.id = "vertical_slice-000001"; a.kind = "vertical_slice"; a.left = 1.0f;
        realm::Instance b; b.id = "corrupted_pocket-000001"; b.kind = "corrupted_pocket"; b.left = 900.0f; b.parent = a.id;
        realm::Instance c; c.id = "crypt-000001"; c.kind = "crypt"; c.left = 900.0f;      // (opened from the main world: stays)
        R.instances = { a, b, c };
        auto ev = R.tick(2.0f);
        bool aClosed = false, bWith = false, cClosed = false;
        for (auto& e : ev) if (e.kind == realm::Realm::Event::Kind::Closed) {
            if (e.id == a.id) aClosed = true;
            if (e.id == b.id) bWith = e.withParent;
            if (e.id == c.id) cClosed = true;
        }
        CHECK(aClosed, "the slice's clock ran out: it closes");
        CHECK(bWith, "its pocket closes with it (withParent: home, not back into the slice)");
        CHECK(!cClosed, "an instance from the main world stays open");
    }

    // ── the pole's site: one on every Vertical Slice map, at the big lake's landmark ──
    // (it was "landmark 5", which maps with fewer roads between lakes don't have: no pole was built)
    int withRare = 0;
    for (int version = 1; version <= 2; version++)
        for (uint64_t seed : { 7ull, 42ull, 1ull, 2ull, 3ull, 4ull, 5ull, 6ull, 8ull, 9ull, 10ull, 11ull }) {
            SliceGenerator g(seed, SliceGenerator::SIZE_CHUNKS, version);
            int poles = 0, poles2 = 0, fountains = 0;
            glm::vec2 at(0.0f), at2(0.0f), atF(0.0f);
            for (const SliceGenerator::Site& st : g.placeSites())
                if (SliceGenerator::isFountain(st)) { fountains++; atF = glm::vec2(st.at.x, st.at.z); CHECK(std::string(SliceGenerator::siteStructure(st)) == "shrine_fountain", "landmark 3 builds the fountain"); }
                else if (SliceGenerator::isPole2(st)) { poles2++; at2 = glm::vec2(st.at.x, st.at.z); CHECK(std::string(SliceGenerator::siteStructure(st)) == "golden_pole_ember", "the second pole's site builds it"); }
                else if (SliceGenerator::isPole(st)) { poles++; at = glm::vec2(st.at.x, st.at.z); CHECK(std::string(SliceGenerator::siteStructure(st)) == "golden_pole", "the pole's site builds a golden pole"); }
            CHECK(poles == 1, "slice %d seed %llu: %d golden pole sites (want 1)", version, (unsigned long long)seed, poles);
            std::printf("slice %d seed %llu: second pole sites %d, %.0f voxels from the first\n", version, (unsigned long long)seed, poles2, poles2 ? glm::length(at - at2) : 0.0f);
            CHECK(fountains == 1, "slice %d seed %llu: %d fountains (want 1)", version, (unsigned long long)seed, fountains);
            std::printf("    the fountain: %.0f voxels from the pole, %.0f from the second\n", glm::length(atF - at), poles2 ? glm::length(atF - at2) : 0.0f);
            const int want = version == 2 && g.map().rare >= 0 ? 1 : 0;      // (the rare landmark: only Slice 2 maps with a trail)
            withRare += want;
            CHECK(poles2 == want, "slice %d seed %llu: %d second pole sites (want %d)", version, (unsigned long long)seed, poles2, want);
            CHECK(!poles2 || glm::length(at - at2) > 832.0f, "slice %d seed %llu: the poles' circles overlap", version, (unsigned long long)seed);
        }

    CHECK(withRare > 0, "none of these Slice 2 seeds has the rare landmark");
    std::printf("Slice 2: %d of 12 seeds have the second pole\n", withRare);
    {   // the trip portal's own map has it too (portals.toml vertical_slice_2)
        const realm::DungeonKind* k = realm::gDungeonKinds.find("vertical_slice_2");
        CHECK(k, "portals.toml has vertical_slice_2");
        if (k) CHECK(SliceGenerator((uint64_t)k->seed, SliceGenerator::SIZE_CHUNKS, 2).map().rare >= 0, "the Slice 2 trip portal's seed has the second pole");
    }
    {   // opened at the Glimmer portal: always one, and how far from the gate home
        SliceGenerator g((uint64_t)slice2::glimmerSeed(1), SliceGenerator::SIZE_CHUNKS, 2, true);
        const SliceGenerator::Site* p2 = nullptr;
        for (const SliceGenerator::Site& st : g.placeSites()) if (SliceGenerator::isPole2(st)) p2 = &st;
        CHECK(p2, "a world opened at the Glimmer portal has the second pole");
        if (p2) std::printf("Glimmer portal: the second pole %.0f voxels from the gate\n", glm::length(glm::vec2(p2->at.x, p2->at.z) - slice::Chart::world(g.map().glimmer)));
    }
    if (fails) { std::printf("%d failed\n", fails); return 1; }
    std::printf("corruption_test: all passed\n");
    return 0;
}
