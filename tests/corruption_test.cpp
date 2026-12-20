// corruption_test: the golden pole's corruption (world/Corruption.h), without a window.
//   the spiral: every chunk in reach, nearest ring first, each once
//   the cut: past the disc's edge nothing, under it a tapered underside, the surface untouched
//   corruption.dat: saved and read back
//   the copying: a chunk copied on a worker, cut, saved, and read back from the pocket's folder
//   the pocket world type: no ground of its own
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
            int poles = 0, poles2 = 0;
            glm::vec2 at(0.0f), at2(0.0f);
            for (const SliceGenerator::Site& st : g.placeSites())
                if (SliceGenerator::isPole2(st)) { poles2++; at2 = glm::vec2(st.at.x, st.at.z); CHECK(std::string(SliceGenerator::siteStructure(st)) == "golden_pole_ember", "the second pole's site builds it"); }
                else if (SliceGenerator::isPole(st)) { poles++; at = glm::vec2(st.at.x, st.at.z); CHECK(std::string(SliceGenerator::siteStructure(st)) == "golden_pole", "the pole's site builds a golden pole"); }
            CHECK(poles == 1, "slice %d seed %llu: %d golden pole sites (want 1)", version, (unsigned long long)seed, poles);
            std::printf("slice %d seed %llu: second pole sites %d, %.0f voxels from the first\n", version, (unsigned long long)seed, poles2, poles2 ? glm::length(at - at2) : 0.0f);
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
