// Vertical Slice 3 (worldgen/SliceChart2.h params3): Slice 2's rules on a smaller island, its size and its trails'
// windiness chosen, little beach (Eddie, 2026-12-21).
//   every size and windiness over several seeds: the start, gate, shack, five lakes, the big lake's pole, the landmarks
//   and the ATV park all there, a road to every lake; the island its size; far less sand than Slice 2
//   the windier the choice, the longer the roads for the same ground
//   every river joined to the lake it leaves and the one it enters, never uphill, never over its banks
//   the choices kept in world.vxrp, and the world the same when it's opened again
// SLICE3_MAP=<dir> writes each map as a picture (ppm). SLICE3_SEEDS=n tries more seeds. SLICE3_RIVERS=n: the rivers only, on n seeds. (Claude, 2026-12-21)
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "game/Palettes.h"
#include "game/Trade.h"
#include "world/Realm.h"
#include "worldgen/SliceChart2.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
using namespace testworld;
namespace fs = std::filesystem;

namespace {
const int G = slice::G;
struct Sum { int land = 0, sand = 0; double roads = 0, wind = 0; int links = 0; };
Sum measure(const slice::Chart& C) {
    Sum s;
    for (int k = 0; k < G * G; k++) if (!C.sea[(size_t)k]) { s.land++; const int b = C.biome[(size_t)C.cellOf[(size_t)k]]; s.sand += b == island::Beach || b == island::Ocean; }
    for (const slice::Road& r : C.roads) {
        if (r.ring || r.spur || r.pts.size() < 2) continue;
        s.roads += r.length(); s.links++;
        s.wind += r.length() / std::max(1.0f, glm::length(r.pts.back() - r.pts.front()) * slice::SAMPLE);
    }
    s.wind /= std::max(1, s.links);
    return s;
}
std::string missing(const slice::Chart& C) {
    std::string m;
    if (C.start < 0) m += " start"; if (C.portal < 0) m += " gate"; if (C.shack < 0) m += " shack";
    if (C.lakes.size() != 5) m += " lakes"; for (const auto& L : C.lakes) if (L.area < 12) m += " " + L.name;
    int ring = 0; for (const auto& L : C.landmarks) ring += L.ring;
    if (!ring) m += " pole"; if (C.landmarks.size() < 5) m += " landmarks(" + std::to_string(C.landmarks.size()) + ")";
    if (!C.park.on) m += " park";
    for (const auto& r : C.roads) if (r.pts.empty()) m += " road";
    for (size_t i = 0; i < C.lakes.size(); i++) if (!(C.lakes[i].roadDist < 1e9f)) m += " road-to-" + C.lakes[i].key;
    if (C.rivers.empty()) m += " rivers";
    return m;
}
void picture(const slice::Chart& C, const std::string& file) {
    std::ofstream o(file, std::ios::binary); o << "P6\n" << G << " " << G << "\n255\n";
    std::vector<uint32_t> px((size_t)G * G);
    for (int k = 0; k < G * G; k++) px[(size_t)k] = C.sea[(size_t)k] ? 0x23588f : C.water[(size_t)k] ? 0x3c8cd0 : C.road[(size_t)k] ? 0xf2deaa : C.trail[(size_t)k] ? 0xd6aa78 : C.cliff[(size_t)k] ? 0x2a2a2a
                                                  : island::biomeInfo(C.biome[(size_t)C.cellOf[(size_t)k]]).color;
    for (const auto& r : C.rivers) for (const glm::vec2& p : r.pts) px[(size_t)((int)p.y * G + (int)p.x)] = 0x60beff;
    auto dot = [&](int k, uint32_t c) { if (k < 0) return; for (int b = -2; b <= 2; b++) for (int a = -2; a <= 2; a++) { const int m = k + b * G + a; if (m >= 0 && m < G * G) px[(size_t)m] = c; } };
    if (C.park.on) for (int y = (int)C.park.lo().y / 32; y < (int)C.park.hi().y / 32; y++) for (int x = (int)C.park.lo().x / 32; x < (int)C.park.hi().x / 32; x++) px[(size_t)(y * G + x)] = 0xb07030;
    for (int f : C.fires) dot(f, 0xff9a1f); for (const auto& L : C.landmarks) dot(L.k, 0xffff00); dot(C.rare, 0xff5cf0); dot(C.shack, 0xffffff); dot(C.portal, 0x00ffff); dot(C.start, 0xff2060);
    for (uint32_t c : px) { const char b[3] = { (char)(c >> 16), (char)(c >> 8), (char)c }; o.write(b, 3); }
}
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    gStructures.load("data/registry/structures.toml");
    gStructures.addDecorTrees(*decor::current());
    gBlueprints.load(); gBuildPalettes.load();
    trade::gTraders.load();
    const char* out = std::getenv("SLICE3_MAP");
    const char* sn = std::getenv("SLICE3_SEEDS");
    const int seeds = sn ? std::atoi(sn) : 4;
    slice2::Params P2; P2.seed = 7;
    const Sum two = measure(slice2::build(P2));
    std::printf("Slice 2, seed 7: %d chunks2 of land, %.0f%% sand, %.0f voxels of road\n", two.land / 16, 100.0 * two.sand / two.land, two.roads);
    double lastLand = 0;
    for (int size = 0; size < slice2::SIZES3; size++) {
        double winds[slice2::WINDS3] = {}, land = 0, sand = 0, roads = 0; int whole = 0, all = 0;
        for (int seed = 1; seed <= seeds; seed++) for (int w = 0; w < slice2::WINDS3; w++) {
            const slice::Chart C = slice2::build(slice2::params3(seed, size, w));
            const Sum s = measure(C);
            winds[w] += s.wind / seeds; land += s.land; sand += s.sand; roads += w == 2 ? s.roads / seeds : 0; all++;
            const std::string m = missing(C);
            whole += m.empty();
            if (!m.empty()) std::printf("    seed %d %s %s:%s missing\n", seed, slice2::size3(size).key, slice2::wind3(w).key, m.c_str());
            if (out) picture(C, std::string(out) + "/s3_" + slice2::size3(size).key + "_" + slice2::wind3(w).key + "_" + std::to_string(seed) + ".ppm");
        }
        const std::string n = slice2::size3(size).name;
        check(whole == all, n + ": every place there, on every map (" + std::to_string(whole) + " of " + std::to_string(all) + ")");
        check(land / all > lastLand && land / all < two.land * 0.7, "  " + std::to_string((int)(100 * land / all / two.land)) + "% of Slice 2's land, " + std::to_string((int)roads) + " voxels of road");
        check(sand / land < 0.12, "  sand on " + std::to_string((int)std::lround(100 * sand / land)) + "% of it");
        bool longer = true; for (int w = 1; w < slice2::WINDS3; w++) longer = longer && winds[w] > winds[w - 1];
        char b[120]; std::snprintf(b, sizeof b, "  roads this many times as long as straight lines: %.2f, %.2f, %.2f, %.2f", winds[0], winds[1], winds[2], winds[3]);
        check(longer, b);
        lastLand = land / all;
    }

    std::printf("the world\n");
    {
        const char* NAME = "_slice3_test"; std::error_code ec;
        fs::remove_all(std::string("saves/") + NAME, ec);
        WorldGenParams gp; gp.sliceSize = 0; gp.sliceTrails = 3;
        std::vector<int> pts;
        for (int pass = 0; pass < 2; pass++) {
            Simulation sim; GameSession s(sim);
            check(pass ? s.begin(NAME, false) : s.beginNew(NAME, 7, GameMode::Survival, WorldType::Slice3, 0, -1, TerrainStyle::NoErosion, gp, FlatOptions(), false), pass ? "opened again" : "a new Slice 3 world, small and twisty");
            check(s.info.getWorldType() == WorldType::Slice3 && s.info.getGenParams().sliceSize == 0 && s.info.getGenParams().sliceTrails == 3, "  its choices kept");
            s.buildGenerator();
            const auto* g = dynamic_cast<const SliceGenerator*>(s.gen.get());
            check(g && g->third() && g->map().extent == 56, "  its generator, a small island");
            if (!g) return 1;
            if (!pass) {                                     // the lakes: waded into, then deep (Eddie: "Maybe we can make the lakes deeper")
                std::string say, steepAt, shores; bool walk = true; bool deep = true, soft = true;
                for (const auto& L : g->map().lakes) {
                    glm::vec4 c(0.0f); g->lakeCircle(L.key, c);
                    int most = 0, standing = 0, wet = 0, worst = 0, edges = 0, steep = 0;
                    for (int z = (int)(c.y - c.z); z < (int)(c.y + c.z); z += 8) for (int x = (int)(c.x - c.z); x < (int)(c.x + c.z); x += 8) {
                        if (!g->lakeWaterAt(L.key, (float)x, (float)z)) continue;
                        const TerrainColumn a = g->column(x, z), b = g->column(x + 8, z), d = g->column(x, z + 8);
                        const int dp = a.waterLevel - a.ground; if (dp <= 0) continue; wet++; most = std::max(most, dp); standing += dp <= 16;
                        for (const TerrainColumn* o : { &b, &d }) if (o->waterLevel > o->ground && std::abs(o->ground - a.ground) > worst) { worst = std::abs(o->ground - a.ground); steepAt = L.key + " " + std::to_string(x) + " " + std::to_string(z) + ": " + std::to_string(a.ground) + " to " + std::to_string(o->ground) + ", water " + std::to_string(a.waterLevel) + " / " + std::to_string(o->waterLevel); }
                    }
                    // walking out: where water meets land, how far down it is a stride in
                    for (int z = (int)(c.y - c.z); z < (int)(c.y + c.z); z += 6) for (int x = (int)(c.x - c.z); x < (int)(c.x + c.z); x++) {
                        const TerrainColumn a = g->column(x, z), b = g->column(x + 1, z);
                        const bool wa = a.waterLevel > a.ground && a.waterLevel == L.level, wb = b.waterLevel > b.ground && b.waterLevel == L.level;
                        if (wa == wb || (wa ? b : a).ground < (int)L.level) continue;      // (a river's mouth isn't a shore)
                        edges++; steep += std::abs(a.ground - b.ground) > (int)Human::STEP_UP;
                    }
                    shores += " " + L.key + " " + std::to_string(steep) + " of " + std::to_string(edges); walk = walk && edges > 20 && steep * 8 <= edges;      // (a low bluff here and there is the land's own)
                    say += " " + L.key + " " + std::to_string(most) + " (" + std::to_string(100 * standing / std::max(1, wet)) + "% to stand in)";
                    deep = deep && most >= 24; soft = soft && worst <= 12;
                    if (L.key == "big") deep = deep && most >= 45;
                }
                check(deep, "  its lakes, voxels deep:" + say);
                check(walk, "  you can walk out of them: edges too high to step up," + shores);
                check(soft, "  no cliffs under the water (the steepest " + steepAt + ")");
            }
            std::vector<int> now; for (const auto& r : g->map().roads) now.push_back((int)r.pts.size()); now.push_back(g->map().start); now.push_back(g->map().shack);
            if (pass) check(now == pts, "  the same map");
            pts = now;
            const glm::ivec3 sp = g->spawnPoint(0, 0); const TerrainColumn c = g->column(sp.x, sp.z);
            check(c.waterLevel <= c.ground && c.ground > slice2::SEA, "  the start dry, above the sea");
            // walk in from the sea all round: how wide the sand is at the shore
            int shores = 0, wide = 0; double sum = 0;
            for (int a = 0; a < 72; a++) {
                const float th = a * 6.2831853f / 72; const glm::vec2 d(std::cos(th), std::sin(th));
                int sandW = 0; bool ashore = false, spawnB = false;
                for (float r = 5200; r > 0; r -= 4) {
                    const glm::ivec2 p(glm::vec2(8192.0f) + d * r); const TerrainColumn q = g->column(p.x, p.y);
                    if (q.waterLevel > q.ground) { if (ashore) break; continue; }
                    ashore = true; spawnB = spawnB || g->map().spawnBeach[(size_t)g->map().cellOf[(size_t)g->map().sampleOf(p.x, p.y)]];
                    if (q.top != BLOCK_SAND) break; sandW += 4;
                }
                if (spawnB) continue; shores++; sum += sandW; wide += sandW > 200;
            }
            if (!pass) check(shores > 40 && sum / shores < 90, "  away from the spawn the sand is " + std::to_string((int)(sum / shores)) + " voxels wide on average (over 200 at " + std::to_string(wide) + " of " + std::to_string(shores) + ")");
            s.close();
        }
        fs::remove_all(std::string("saves/") + NAME, ec);
    }
    // every river from its lake's water to where it ends without a break, never uphill, never over its own banks (Eddie,
    // 2026-12-23: "Noticed an issue with the river continuity": one stopped at a sand bank, 10 under the lake behind it)
    std::printf("the rivers run from their lakes\n");
    {
        const char* rs = std::getenv("SLICE3_RIVERS");          // (SLICE3_RIVERS=n: more seeds; each fault printed)
        const int seeds = rs ? std::max(1, std::atoi(rs)) : 2;
        for (int which = 0; which < 2; which++) {
            int rivers = 0, dry = 0, up = 0, cutOff = 0, low = 0, noEnd = 0, spill = 0, lakes = 0; std::string at;
            auto fault = [&](const char* what, int seed, glm::vec2 q) {
                const std::string t = std::string(what) + " at " + std::to_string((int)q.x) + " " + std::to_string((int)q.y) + ", seed " + std::to_string(seed);
                if (rs) std::printf("    %s\n", t.c_str()); if (at.empty()) at = t; };
            for (int i = 0; i < seeds; i++) {
                const int seed = i == 0 ? (which ? 4 : 5) : i == 1 ? 7 : 7 + i;
                const slice2::Params P = slice2::params3(seed, 1, 2);
                SliceGenerator g((uint64_t)seed, slice::MAP_CHUNKS, 2, false, which ? nullptr : &P);
                const slice::Chart& C = g.map();
                // from here over water, column to column: does it come to that lake's own water?
                auto meets = [&](glm::vec2 from, int lake) {
                    const int R = 700, N = 2 * R + 1, lv = (int)C.lakes[(size_t)lake].level;
                    std::vector<uint8_t> seen((size_t)N * N, 0); std::vector<glm::ivec2> q{ { R, R } }; seen[(size_t)(R * N + R)] = 1;
                    const glm::ivec2 o((int)std::floor(from.x) - R, (int)std::floor(from.y) - R);
                    for (size_t j = 0; j < q.size(); j++) {
                        const glm::ivec2 c = q[j], w = o + c; const TerrainColumn t = g.column(w.x, w.y);
                        if (t.waterLevel <= t.ground) continue;
                        float ry = 0;
                        if (t.waterLevel == lv && g.riverAt(w.x + 0.5f, w.y + 0.5f, ry) > SliceGenerator::RIVER_HALF + 2.0f) return true;
                        for (const glm::ivec2 d : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
                            const glm::ivec2 m = c + d; if (m.x < 0 || m.y < 0 || m.x >= N || m.y >= N || seen[(size_t)(m.y * N + m.x)]) continue;
                            seen[(size_t)(m.y * N + m.x)] = 1; q.push_back(m);
                        }
                    }
                    return false;
                };
                for (const auto& r : C.rivers) {
                    if (r.pts.size() < 2) continue;
                    rivers++;
                    std::vector<glm::vec2> p, s; for (const auto& q : r.pts) p.push_back(slice::Chart::world(q));
                    s.push_back(p.front()); for (size_t q = 0; q + 1 < p.size(); q++) { s.push_back(p[q] * .75f + p[q + 1] * .25f); s.push_back(p[q] * .25f + p[q + 1] * .75f); } s.push_back(p.back());
                    if (r.from >= 0) {
                        lakes++;
                        if (!meets((p[0] + p[1]) * 0.5f, r.from)) { cutOff++; fault("cut off from its lake", seed, p[0]); }
                        const TerrainColumn t = g.column((int)s[1].x, (int)s[1].y);      // (at its mouth: past it, it may fall down a hill)
                        if ((int)C.lakes[(size_t)r.from].level - t.waterLevel > 4) { low++; fault(("starts " + std::to_string((int)C.lakes[(size_t)r.from].level - t.waterLevel) + " under its lake").c_str(), seed, p[0]); }
                    }
                    if (r.to >= 0 && !meets((p[p.size() - 2] + p.back()) * 0.5f, r.to)) { noEnd++; fault("never reaches its lake", seed, p.back()); }
                    int was = 1 << 30, dryWas = 0, spillWas = 0;
                    for (size_t q = 1; q + 2 < s.size(); q++) for (int t = 0; t < 4; t++) {     // (its very ends are rounded off into the lakes)
                        const glm::vec2 m = s[q] + (s[q + 1] - s[q]) * (t / 4.0f); const int x = (int)std::floor(m.x), z = (int)std::floor(m.y);
                        const TerrainColumn c = g.column(x, z);
                        if (c.waterLevel <= c.ground) { dry++; if (!dryWas++) fault("dry", seed, m); continue; }
                        if (c.waterLevel > was) { up++; fault("runs uphill", seed, m); }
                        was = c.waterLevel;
                        // its banks here: dry ground against the water lower than the water's top
                        const glm::vec2 way = glm::normalize(s[q + 1] - s[q]), side(-way.y, way.x);
                        for (float e : { -1.0f, 1.0f }) {
                            TerrainColumn in = c;
                            for (float d = 1.0f; d < 16.0f; d += 1.0f) {
                                const TerrainColumn b = g.column((int)std::floor(m.x + side.x * d * e), (int)std::floor(m.y + side.y * d * e));
                                if (b.waterLevel <= b.ground) { if (b.ground < in.waterLevel) { spill++; if (!spillWas++) fault(("spills " + std::to_string(in.waterLevel - b.ground)).c_str(), seed, m + side * (d * e)); } break; }
                                in = b;
                            }
                        }
                    }
                }
            }
            const std::string n = which ? "Slice 2: " : "Slice 3: ", first = at.empty() ? "" : ", first " + at;
            check(rivers > 0 && cutOff == 0 && low == 0, n + std::to_string(lakes) + " rivers joined to the lakes they leave (" + std::to_string(cutOff) + " cut off, " + std::to_string(low) + " under them)" + first);
            check(noEnd == 0 && dry == 0, "  and to where they end (" + std::to_string(noEnd) + " short of a lake, " + std::to_string(dry) + " dry places)");
            check(up == 0 && spill == 0, "  never uphill, never over their banks (" + std::to_string(up) + ", " + std::to_string(spill) + ")");
        }
    }
    if (std::getenv("SLICE3_RIVERS")) return 0;
    std::printf("bridges where the roads cross the rivers\n");
    for (int which = 0; which < 2; which++) {
        const slice2::Params P = slice2::params3(5, 1, 2);
        SliceGenerator g(which ? 4 : 5, slice::MAP_CHUNKS, 2, false, which ? nullptr : &P);
        const std::string n = which ? "Slice 2, seed 4: " : "Slice 3's map: ";
        // every road and trail walked end to end: always something under the feet, never the water, no step over 1 in 4
        int wades = 0, drops = 0, pts = 0; float least = 1e9f; std::string at;
        for (const slice::Road& r : g.map().roads) {
            float was = 0; bool first = true;
            std::vector<glm::vec2> p; for (const auto& q : r.pts) p.push_back(slice::Chart::world(q));
            for (int it = 0; it < 2; it++) { std::vector<glm::vec2> s{ p.front() }; for (size_t i = 0; i + 1 < p.size(); i++) { s.push_back(p[i] * .75f + p[i + 1] * .25f); s.push_back(p[i] * .25f + p[i + 1] * .75f); } s.push_back(p.back()); p.swap(s); }
            for (size_t i = 0; i + 1 < p.size(); i++) for (int t = 0; t < 4; t++) {
                const glm::vec2 q = p[i] + (p[i + 1] - p[i]) * (t / 4.0f);
                const TerrainColumn c = g.column((int)std::floor(q.x), (int)std::floor(q.y));
                const int top = std::max(c.ground, c.deckY + 1); pts++;
                if (c.waterLevel > top && std::getenv("SLICE3_BRIDGES") && wades % 12 == 0) { float ry = 0, y = 0; const float d = g.riverAt(q.x, q.y, ry), rd = g.roadAt(q.x, q.y, y);
                    std::printf("    wades %d %d: ground %d deck %d water %d, river %.0f off at %.0f, road %.0f off at %.0f, %s%s%s, biome %d\n", (int)q.x, (int)q.y, c.ground, c.deckY, c.waterLevel, d, ry, rd, y, r.ring ? "ring" : "", r.trail ? "trail" : "", r.spur ? "spur" : "", (int)c.eco); }
                if (c.waterLevel > top) { wades++; if (at.empty()) at = std::to_string((int)q.x) + " " + std::to_string((int)q.y); }
                if (c.deckY >= 0 && c.waterLevel > c.ground) least = std::min(least, (float)(c.deckY + 1 - c.waterLevel));
                if (!first && std::fabs(top - was) > 5) { drops++; if (at.empty()) at = std::to_string((int)q.x) + " " + std::to_string((int)q.y); }
                was = (float)top; first = false;
            }
        }
        check(!g.bridges().empty(), n + std::to_string(g.bridges().size()) + " bridges");
        check(wades == 0 && drops == 0, "  no road wades or drops (" + std::to_string(wades) + ", " + std::to_string(drops) + " of " + std::to_string(pts) + " points" + (at.empty() ? "" : ", first at " + at) + ")");
        check(least >= 4.0f, "  every deck clear of the water (at least " + std::to_string((int)least) + ")");
        if (std::getenv("SLICE3_BRIDGES")) for (const auto& b : g.bridges()) std::printf("    bridge %d %d %d half %.0f way %.2f %.2f\n", (int)b.at.x, (int)b.at.y, (int)b.at.z, b.half, b.way.x, b.way.y);
    }

    std::printf("the portal's map: its places built\n");
    {
        const char* NAME = "_slice3_places"; std::error_code ec;
        fs::remove_all(std::string("saves/") + NAME, ec);
        realm::gDungeonKinds.load();
        const auto* k = realm::gDungeonKinds.find("vertical_slice_3");
        check(k && k->type == WorldType::Slice3 && k->seed, "portals.toml has it");
        if (!k) return 1;
        WorldGenParams gp; gp.sliceSize = k->sliceSize; gp.sliceTrails = k->sliceTrails;
        Simulation sim; GameSession s(sim);
        s.beginNew(NAME, k->seed, GameMode::Survival, WorldType::Slice3, 0, -1, TerrainStyle::NoErosion, gp, FlatOptions(), false);
        s.buildGenerator(); s.attach(); sim.roaming.enabled = false;
        const auto* g = dynamic_cast<const SliceGenerator*>(s.gen.get());
        check(g && g->map().rare >= 0 && g->map().glimmer >= 0, "  with a Glimmer meadow and the rare landmark");
        if (!g) return 1;
        ChunkKeeper keeper(*s.world, s.chunkSource());
        for (const auto& site : g->placeSites()) {
            const glm::vec3 at(site.at);
            const bool shack = site.kind == SliceGenerator::Site::Shack;
            if (!shack && site.kind != SliceGenerator::Site::Landmark) continue;
            std::vector<glm::vec3> around;
            for (int dz = -2; dz <= 2; dz++) for (int dx = -2; dx <= 2; dx++) around.push_back(at + glm::vec3(dx * 100.0f, 0, dz * 100.0f));
            keeper.loadNow(around);
            const size_t was = s.structs->count();
            s.tickSlice({ at });
            const bool king = SliceGenerator::isKing(site);       // (his clearing is ground and plants, and him)
            int kings = 0; if (king) for (auto& n : sim.npcs().all()) kings += n->typeId == "mushroom_king";
            check(king ? kings == 1 : s.structs->count() > was, std::string("  ") + SliceGenerator::siteStructure(site) + " (" + std::to_string(s.structs->count() - was) + " pieces)");
            if (shack) { int f = 0; for (auto& n : sim.npcs().all()) f += n->typeId == "fisherman"; check(f == 1, "  the fisherman on his pier"); }
        }
        // over every bridge on foot and on an ATV, both ways
        Player& p = sim.addPlayer();
        int walked = 0, rode = 0, tries = 0; std::string bad;
        for (const auto& b : g->bridges()) {
            std::vector<glm::vec3> around;
            for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) around.push_back(b.at + glm::vec3(dx * 100.0f, 0, dz * 100.0f));
            keeper.loadNow(around);
            for (int dir : { 1, -1 }) for (bool atv : { false, true }) {
                tries += !atv;
                glm::vec3 way((float)dir * b.way.x, 0, (float)dir * b.way.y);
                const float run = atv ? 46.0f : 34.0f;
                glm::vec3 at = b.at - way * run;
                {   // (on the road's middle there, headed for the bridge's: a trail bends)
                    const glm::vec3 across(-way.z, 0, way.x); float best = 1e9f; glm::vec3 to = at;
                    for (float o = -24; o <= 24; o += 1) { const glm::vec3 q = at + across * o; float y = 0; const float d = g->roadAt(q.x, q.z, y); if (d < best) { best = d; to = q; } }
                    at = to; way = glm::normalize(glm::vec3(b.at.x - at.x, 0, b.at.z - at.z));
                }
                at.y = (float)g->getSurfaceY((int)std::floor(at.x), (int)std::floor(at.z)) + 1.0f;
                p.position = at; p.velocity = glm::vec3(0.0f); p.grounded = false;
                uint32_t ride = 0;
                if (atv) if (Atv* a = sim.summonAtv(p.uuid, at, way)) { ride = a->id; p.position = a->pos; if (!sim.mountAtv(p, a->id)) ride = 0; }
                bool wet = false, over = false;
                for (int i = 0; i < 60 * 8 && !over; i++) {
                    HumanIntent in; in.move = glm::vec2(way.x, way.z); in.rideGas = atv;
                    if (atv) if (const Atv* a = sim.atvOf(p.uuid)) {      // (steered at a point down the bridge's middle, 24 ahead)
                        const glm::vec3 line((float)dir * b.way.x, 0, (float)dir * b.way.y);
                        const glm::vec3 to = b.at + line * std::max(-10.0f, glm::dot(a->pos - b.at, line) + 24.0f) - a->pos;
                        in.rideSteer = std::clamp(glm::dot(glm::normalize(glm::vec3(to.x, 0, to.z)), a->right()) * 3.0f, -1.0f, 1.0f);
                    }
                    sim.setIntent(p.uuid, in); sim.step(DT);
                    const TerrainColumn c = g->column((int)std::floor(p.position.x), (int)std::floor(p.position.z));
                    wet = wet || p.swimming || (c.waterLevel > c.ground && p.position.y < (float)c.waterLevel - 0.5f);
                    over = glm::dot(p.position - b.at, way) > 26.0f;
                }
                if (atv && ride && p.riding != ride) over = false;
                (atv ? rode : walked) += over && !wet;
                if (!over || wet) bad += "\n      " + std::string(atv ? "ATV" : "walk") + " at " + std::to_string((int)b.at.x) + " " + std::to_string((int)b.at.z) + (wet ? " wet" : " stuck") + " (" + std::to_string((int)glm::dot(p.position - b.at, way)) + " along, " + std::to_string((int)glm::dot(p.position - b.at, glm::vec3(-way.z, 0, way.x))) + " off, y " + std::to_string((int)(p.position.y - b.at.y)) + (atv && p.riding != ride ? ", thrown" : "") + "; from " + std::to_string((int)glm::length(at - b.at)) + ", way " + std::to_string(glm::dot(way, glm::vec3((float)dir * b.way.x, 0, (float)dir * b.way.y))) + ")";
                if (p.riding) sim.dismountAtv(p);
            }
        }
        check(tries > 0 && walked == tries, "  every bridge walked over, both ways (" + std::to_string(walked) + " of " + std::to_string(tries) + ")" + bad);
        check(rode == tries, "  and ridden over on an ATV (" + std::to_string(rode) + " of " + std::to_string(tries) + ")");
        s.close();
        fs::remove_all(std::string("saves/") + NAME, ec);
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
