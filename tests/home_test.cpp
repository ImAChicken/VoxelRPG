// Headless checks for generated villager homes (game/HomeGen.h,
// world/HomeBuild.h): every layout tiles its footprint with rooms no
// narrower than 2 squares, every room has a way in from the street,
// doors sit on shared walls 2 squares long, bedrooms get beds;
// turning keeps it whole; the plan it makes has its walls, doors,
// windows, floors, stair and roofs; built in a world, its doors and
// furniture are there; and where two roofs overlap the higher one shows
// (BuildPlan.h). Run from the repo root.
#include "TestWorld.h"
#include "world/HomeBuild.h"
#include "chunk/TerrainGenerator.h"
#include <cstdio>
#include <queue>

using namespace testworld;
using namespace homegen;

// every room reachable from the street (the landing upstairs) through the doors
static bool reachable(const Home& h, const Floor& fl, bool ground) {
    std::vector<bool> seen(fl.rooms.size(), false);
    std::queue<int> q;
    for (const Door& d : fl.doors) if (d.b < 0 && ground) { if (!seen[(size_t)d.a]) { seen[(size_t)d.a] = true; q.push(d.a); } }
    if (!ground) for (const RoomBox& r : fl.rooms) if (r.type == Room::Landing) { seen[(size_t)r.id] = true; q.push(r.id); }
    while (!q.empty()) {
        int a = q.front(); q.pop();
        for (const Door& d : fl.doors) {
            if (d.b < 0) continue;
            int o = d.a == a ? d.b : d.b == a ? d.a : -1;
            if (o >= 0 && !seen[(size_t)o]) { seen[(size_t)o] = true; q.push(o); }
        }
    }
    for (bool s : seen) if (!s) return false;
    (void)h;
    return true;
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (!gStructures.load("data/registry/structures.toml")) { std::printf("structures.toml didn't load\n"); return 1; }
    gBuildPalettes.load();

    std::printf("layouts\n");
    {
        int homes = 0, tiled = 0, narrow = 0, reach = 0, doorsOk = 0, beds = 0, bedrooms = 0, stairs = 0, towns = 0, none = 0, windowsOut = 0;
        for (int k = 0; k < (int)Kind::COUNT; k++)
            for (int lot = 0; lot <= 2; lot++)
                for (uint32_t seed = 1; seed <= 12; seed++) {
                    Options o; o.kind = (Kind)k; o.lot = lot; o.seed = seed; o.tries = 40;
                    Result r = generate(o);
                    if (r.homes.empty()) {
                        none++;
                        std::string why; for (auto& [w2, n2] : r.bad) why += " " + std::to_string(n2) + "x " + w2 + ";";
                        std::printf("    (none: %s lot %d seed %u:%s)\n", kindName((Kind)k), lot, seed, why.c_str());
                        continue;
                    }
                    const Home& h = r.homes[0];
                    homes++;
                    bool tile = true, wide = true, ok = true, dOk = true, wOut = true;
                    for (size_t f = 0; f < h.floors.size(); f++) {
                        const Floor& fl = h.floors[f];
                        for (int y = 0; y < h.H; y++) for (int x = 0; x < h.W; x++) {
                            int c = fl.cell[(size_t)(y * h.W + x)];
                            bool want = f == 0 ? h.fp(x, y) : h.parts[0].has(x, y);
                            if ((c >= 0) != want) tile = false;
                        }
                        for (const RoomBox& rb : fl.rooms) if (rb.w < 2 || rb.h < 2) wide = false;
                        if (!reachable(h, fl, f == 0)) ok = false;
                        for (const Door& d : fl.doors) {
                            if (d.run.size() < 2) dOk = false;
                            for (const Edge& e : d.run) {
                                if (fl.cell[(size_t)(e.y * h.W + e.x)] != d.a) dOk = false;
                                int nx = e.x + DX[e.d], ny = e.y + DY[e.d];
                                int other = nx < 0 || ny < 0 || nx >= h.W || ny >= h.H ? -1 : fl.cell[(size_t)(ny * h.W + nx)];
                                if (other != d.b) dOk = false;
                            }
                        }
                        for (const Window& w : fl.windows) {
                            int nx = w.e.x + DX[w.e.d], ny = w.e.y + DY[w.e.d];
                            if (nx >= 0 && ny >= 0 && nx < h.W && ny < h.H && fl.cell[(size_t)(ny * h.W + nx)] >= 0) wOut = false;
                        }
                        for (const RoomBox& rb : fl.rooms) if (rb.type == Room::Bed) { bedrooms++; if (rb.bed) beds++; }
                    }
                    tiled += tile; narrow += !wide; reach += ok; doorsOk += dOk; windowsOut += wOut;
                    if ((Kind)k == Kind::Town) { towns++; if (h.hasStair && h.floors.size() == 2) stairs++; }
                }
        check(none == 0, "every kind, lot and seed tried gives a home (" + std::to_string(homes) + " homes)");
        check(tiled == homes, "rooms fill each floor's footprint exactly");
        check(narrow == 0, "no room narrower than 2 squares (6 ft)");
        check(reach == homes, "every room has a way in from the street (upstairs: from the landing)");
        check(doorsOk == homes, "every door is 2 squares of wall shared by its two rooms (or the street)");
        check(windowsOut == homes, "every window is in an outside wall");
        check(beds * 10 >= bedrooms * 9, "at least 9 bedrooms in 10 have a bed (" + std::to_string(beds) + " of " + std::to_string(bedrooms) + ")");
        check(stairs == towns, "every townhouse has two floors and a stair");
        // the same seed, the same home
        Options o; o.kind = Kind::Family; o.seed = 21;
        Result a = generate(o), b = generate(o);
        check(!a.homes.empty() && a.homes[0].n == b.homes[0].n && a.homes[0].score.total == b.homes[0].score.total, "the same seed gives the same home");
        check(a.homes.size() >= 2 && a.homes[0].score.total <= a.homes[1].score.total, "the best scores lowest");
    }

    std::printf("turning\n");
    {
        Options o; o.kind = Kind::Smith; o.seed = 5;
        Home h = generate(o).homes[0];
        Home t = turned(h, 1);
        check(t.W == h.H && t.H == h.W && t.front == 3, "a quarter turn swaps its sides and the street goes west");
        Home back = turned(h, 4);
        bool same = back.W == h.W && back.H == h.H && back.floors[0].cell == h.floors[0].cell && back.front == h.front;
        for (size_t i = 0; i < h.floors[0].doors.size() && same; i++)
            for (size_t j = 0; j < h.floors[0].doors[i].run.size(); j++) {
                const Edge &x = h.floors[0].doors[i].run[j], &y = back.floors[0].doors[i].run[j];
                same = same && x.x == y.x && x.y == y.y && x.d == y.d;
            }
        check(same, "four turns bring it back as it was");
        // a turned home is still whole
        bool whole = true;
        for (const Door& d : t.floors[0].doors) for (const Edge& e : d.run) {
            int nx = e.x + DX[e.d], ny = e.y + DY[e.d];
            int other = nx < 0 || ny < 0 || nx >= t.W || ny >= t.H ? -1 : t.floors[0].cell[(size_t)(ny * t.W + nx)];
            if (t.floors[0].cell[(size_t)(e.y * t.W + e.x)] != d.a || other != d.b) whole = false;
        }
        check(whole, "turned, its doors still join the same rooms");
    }

    std::printf("as a plan\n");
    {
        Options o; o.kind = Kind::Town; o.seed = 3;
        Home h = generate(o).homes[0];
        plan::Plan p = toPlan(h, glm::ivec3(0, GROUND, 0), "");
        int doors = 0, windows = 0, pd = 0, pw = 0;
        for (const Floor& f : h.floors) { doors += (int)f.doors.size(); windows += (int)f.windows.size(); }
        for (const plan::Wall& w : p.walls) for (const plan::Opening& op : w.openings) { if (op.fill == plan::Fill::Door) pd++; else pw++; }
        check(p.foundations.size() == h.parts.size(), "a foundation for each part");
        check(pd == doors && pw == windows, "each door and window is an opening in a wall (" + std::to_string(pd) + " doors, " + std::to_string(pw) + " windows)");
        check(p.decks.size() == 1 && p.stairs.size() == 1 && p.levelCount() == 2, "the townhouse: an upper floor and a stair");
        check(p.roofs.size() == 1 && p.roofs[0].level == 1, "its roof on the upper storey");
        // the stair fits its square
        const plan::Stair& s = p.stairs[0];
        glm::ivec2 lo, hi; s.box(p.stairRise(0), lo, hi);
        const int G = plan::GRID;
        bool inside = lo.x >= h.stair.x * G + 2 && hi.x <= (h.stair.x + h.stair.w) * G - 2 && lo.y >= h.stair.y * G + 2 && hi.y <= (h.stair.y + h.stair.h) * G - 2;
        check(inside, "the stair stays inside its squares, clear of the walls");
        // openings fit their walls
        bool fit = true;
        for (const plan::Wall& w : p.walls) for (const plan::Opening& op : w.openings)
            if (op.lo() < 2 || op.lo() + op.width > (int)w.length() - 1) fit = false;
        check(fit, "every opening sits inside its wall, clear of its ends");
        // an L: the wing's roof runs on to the main ridge
        Options l; l.kind = Kind::Family; l.wings = true;
        bool found = false;
        for (uint32_t seed = 1; seed < 60 && !found; seed++) {
            l.seed = seed;
            Result r = generate(l);
            if (r.homes.empty() || r.homes[0].parts.size() < 2) continue;
            found = true;
            plan::Plan lp = toPlan(r.homes[0], glm::ivec3(0, GROUND, 0), "");
            const Part& m = r.homes[0].parts[0];
            bool ok = lp.roofs.size() == 2 && lp.roofs[0].axis == 0 && lp.roofs[1].axis == 1 && lp.roofs[1].hi().y == (m.y * 2 + m.h) * G / 2;
            check(ok, "an L: the main ridge along the wing's side, the wing's roof across it, on to the main ridge");
        }
        check(found, "an L or T layout turns up");
    }

    std::printf("built in a world\n");
    {
        World w;
        WorldEditor editor(w.chunks);
        TerrainGenerator gen(1);
        StructureManager sm(w.chunks, editor, gen);
        PlanManager plans(w.chunks, editor, &sm);
        editor.onEdit = [&](glm::ivec3 pp, uint16_t id, const std::string& label) { plans.noteEdit(pp, id, label); };
        Options o; o.kind = Kind::Family; o.seed = 21;
        Home h = generate(o).homes[0];
        int furn = 0;
        uint32_t id = build(h, glm::ivec3(90, GROUND, 90), "", plans, &sm, &furn);
        const plan::Plan* p = plans.get(id);
        check(id && p && plans.builtCount(id) > 500, "the plan is built (" + std::to_string(id ? plans.builtCount(id) : 0) + " voxels)");
        int bedsWanted = 0, furnWanted = 0;
        for (const Floor& f : h.floors) { furnWanted += (int)f.furn.size(); for (const Furn& q : f.furn) if (q.kind == "bed") bedsWanted++; }
        int beds = 0, doors = 0;
        sm.forEachInstance([&](const StructureInstance& s) {
            const StructureType* t = gStructures.get(s.type);
            if (!t) return;
            if (t->name == "bed") beds++;
            if (t->model == "door") doors++;
        });
        check(furn == furnWanted && beds == bedsWanted, "its furniture is placed (" + std::to_string(furn) + ", " + std::to_string(beds) + " beds)");
        int doorsWanted = 0; for (const Floor& f : h.floors) doorsWanted += (int)f.doors.size();
        check(doors == doorsWanted, "a door piece in every doorway (" + std::to_string(doors) + " of " + std::to_string(doorsWanted) + ")");
        // the bed stands on the floor, inside its room
        bool onFloor = false;
        sm.forEachInstance([&](const StructureInstance& s) {
            const StructureType* t = gStructures.get(s.type);
            if (t && t->name == "bed" && !onFloor) { glm::ivec3 lo, hi; sm.bounds(s, lo, hi); onFloor = lo.y == p->levelY(0) && w.chunks.typeAtVoxel(lo.x + 3, lo.y - 1, lo.z + 3) != BLOCK_AIR; }
        });
        check(onFloor, "a bed stands on the floor");
        // rebuilding the plan keeps the furniture (they're its hand edits)
        plans.setFloor(id, plan::FLOOR + 3);
        int bedVox = 0; bool counted = false;
        sm.forEachInstance([&](const StructureInstance& s) {
            const StructureType* t = gStructures.get(s.type);
            if (!t || t->name != "bed" || counted) return;
            counted = true;
            glm::ivec3 lo, hi; sm.bounds(s, lo, hi);
            for (int y = lo.y + 3; y <= hi.y + 3; y++) for (int z = lo.z; z <= hi.z; z++) for (int x = lo.x; x <= hi.x; x++) if (w.chunks.typeAtVoxel(x, y, z) != BLOCK_AIR) bedVox++;
        });
        check(bedVox > 20, "a rebuild (the floor raised) keeps the bed");
        check(plans.undoLast() && plans.undoLast() && !plans.get(id), "undo takes the home away again");
    }

    std::printf("roofs that overlap\n");
    {
        World w;
        WorldEditor editor(w.chunks);
        PlanManager plans(w.chunks, editor, nullptr);
        // a main part 8 x 6 squares (ridge along x), a wing 3 x 4 on its back, its roof on to the main ridge
        plan::Plan p;
        const int G = plan::GRID;
        p.origin = glm::ivec3(36, GROUND, 36);
        plan::Foundation f1; f1.a = { 0, 4 }; f1.b = { 7, 9 }; p.foundations.push_back(f1);
        plan::Foundation f2; f2.a = { 2, 0 }; f2.b = { 4, 3 }; p.foundations.push_back(f2);
        auto wall = [&](int ax, int az, int bx, int bz) { plan::Wall wl; wl.a = { ax * G, az * G }; wl.b = { bx * G, bz * G }; p.walls.push_back(wl); };
        wall(0, 4, 2, 4); wall(5, 4, 8, 4); wall(8, 4, 8, 10); wall(8, 10, 0, 10); wall(0, 10, 0, 4);
        wall(2, 4, 2, 0); wall(2, 0, 5, 0); wall(5, 0, 5, 4);
        plan::Roof m; m.a = { 0, 4 * G }; m.b = { 8 * G, 10 * G }; m.axis = 0; m.peak = 20; p.roofs.push_back(m);
        plan::Roof wr; wr.a = { 2 * G, 0 }; wr.b = { 5 * G, 7 * G }; wr.axis = 1; wr.peak = 10; p.roofs.push_back(wr);
        uint32_t id = plans.addPlan(p);
        const plan::Plan* q = plans.get(id);
        check(id && q, "the plan goes in");
        const int by = q->levelY(0) + q->roofBase(q->roofs[0]);
        // over the main part, on the wing's ridge line, just in from the main eave: the wing roof is higher there
        glm::ivec2 v(3 * G + 4, 4 * G + 4);
        int mainTop = q->roofs[0].top(v), wingTop = q->roofs[1].top(v);
        int wx = 36 + v.x, wz = 36 + v.y;
        check(wingTop > mainTop + 3, "(there the wing's roof is the higher: " + std::to_string(wingTop) + " over " + std::to_string(mainTop) + ")");
        check(w.chunks.typeAtVoxel(wx, by + mainTop, wz) == BLOCK_AIR, "the main roof isn't drawn under the wing's");
        check(w.chunks.typeAtVoxel(wx, by + wingTop, wz) != BLOCK_AIR, "the wing's roof is");
        // near the main ridge the main roof is higher: the wing's isn't drawn there
        glm::ivec2 u(3 * G + 4, 7 * G - 2);
        int mt = q->roofs[0].top(u), wt = q->roofs[1].top(u);
        check(mt > wt + 3 && w.chunks.typeAtVoxel(36 + u.x, by + wt, 36 + u.y) == BLOCK_AIR && w.chunks.typeAtVoxel(36 + u.x, by + mt, 36 + u.y) != BLOCK_AIR,
              "nearer the main ridge it's the other way round: only the main roof");
        // off the main part, the wing's roof is all there is
        glm::ivec2 t(3 * G + 13, 2 * G);
        check(w.chunks.typeAtVoxel(36 + t.x, by + q->roofs[1].top(t), 36 + t.y) != BLOCK_AIR, "over the wing itself, its roof");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
