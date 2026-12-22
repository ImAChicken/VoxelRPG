// Headless checks for fishing (game/Fishing.h, data/registry/fish.toml):
// the table loads and every catch is a real item; bites pick fish that
// live in that water at that time; the reel window catches a fish you
// keep the arc on, loses one you reel off it, and loses one you leave;
// the relaxed and eighths settings do what they say; a whole cast goes
// wind-up, flight, landing, nibbles, bite, hook, reel, catch; junk
// comes straight up; a cast onto ground comes back. Run from the repo
// root.
#include <map>
#include <set>
#include "TestWorld.h"
#include "game/Fishing.h"
#include "worldgen/CaribbeanGenerator.h"
#include "game/Roasting.h"
#include "game/Market.h"
#include "game/Journal.h"
#include "game/Trade.h"
#include "game/Cooking.h"
#include "game/StructureRegistry.h"
#include <algorithm>
#include "entity/Player.h"
#include <sstream>
#include <cstdio>
#include <cstdlib>
#include <set>

using namespace testworld;
using namespace fishing;

// The stick pointing at the fish (perfect aim), or away from it
static glm::vec2 aimAt(const Reel& r, bool away = false) {
    float a = r.fishAngle() + (away ? 3.14159f : 0.0f);
    return glm::vec2(std::cos(a), std::sin(a));
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }

    std::printf("the table\n");
    check(gFish.load(), "fish.toml loads");
    {
        int fish = 0, junk = 0;
        bool items = true, waters = true;
        const std::set<std::string> kinds = { "sea", "lake", "river", "swamp", "spring", "pool", "any" };
        int chests = 0;
        for (const Catch& c : gFish.all) {
            if (c.monster()) continue;                      // (an NPC, not an item: checked with the lakes)
            if (c.chest) {
                chests++;
                if (!gLoot.get(c.loot)) { items = false; std::printf("    no loot table %s\n", c.loot.c_str()); }
                for (const std::string& w : c.water) if (!kinds.count(w)) waters = false;
                continue;
            }
            (c.junk ? junk : fish)++;
            if (!gItems.find(c.item)) { items = false; std::printf("    no item %s\n", c.item.c_str()); }
            for (const std::string& w : c.water) if (!kinds.count(w)) waters = false;
        }
        check(fish >= 12 && junk >= 2, "a dozen fish or more and some junk (" + std::to_string(fish) + ", " + std::to_string(junk) + ")");
        check(items, "every catch is an item in items.toml (a chest: a loot table in loot.toml)");
        check(chests >= 1, "chests on the table (" + std::to_string(chests) + ")");
        check(waters, "every catch lives in a water that exists");
        check(gItems.get(gItems.find("fishing_rod")).tool == ToolKind::FishingRod, "the fishing rod is a rod");
        check(!gItems.get(gItems.find("trout")).food() && gItems.get(gItems.find("roasted_trout")).meal(), "a raw trout isn't food; a roasted one is a meal");
        check(gFish.waitLo > 0.0f && gFish.waitHi >= gFish.waitLo && gFish.window > 0.3f, "bites come after a wait and stay a while");
    }

    // FISH_RATES=1: how often each fish is landed with the stick held
    // right at it the whole time (40 tries), for tuning fish.toml
    if (std::getenv("FISH_RATES")) {
        for (const Catch& c : gFish.all) {
            if (c.junk) continue;
            int win = 0; float tt = 0.0f;
            for (int s = 0; s < 40; s++) {
                std::mt19937 rng(s); Reel r; r.f = c.fight; r.dir = (float)s;
                float t = 0.0f;
                while (r.result == 0 && t < 60.0f) { r.update(1.0f / 60.0f, aimAt(r), true, rng); t += 1.0f / 60.0f; }
                if (r.result == 1) { win++; tt += t; }
            }
            std::printf("    %-12s landed %2d / 40   %.1f s\n", c.item.c_str(), win, win ? tt / win : 0.0f);
        }
    }

    std::printf("what bites\n");
    {
        std::mt19937 rng(7);
        bool seaOk = true, nightOk = true; int moon = 0, moonDay = 0;
        for (int i = 0; i < 4000; i++) {
            const Catch* c = gFish.pick("sea", false, rng);
            if (!c || !c->fits("sea", false)) seaOk = false;
            const Catch* n = gFish.pick("lake", true, rng);
            if (!n || !n->fits("lake", true)) nightOk = false;
            if (n && n->item == "moonfish") moon++;
            const Catch* d = gFish.pick("lake", false, rng);
            if (d && d->item == "moonfish") moonDay++;
        }
        check(seaOk, "the sea gives only what lives in the sea by day");
        check(nightOk && moon > 0 && moonDay == 0, "moonfish bite in lakes at night only (" + std::to_string(moon) + " at night)");
        // the River Valley's climb: better fish higher up (Spot::tier)
        int lowValley = 0, brook = 0, golden = 0, goldenRiver = 0, goldenLow = 0;
        for (int i = 0; i < 4000; i++) {
            Spot low; low.water = "river"; low.tier = 1;
            Spot woods; woods.water = "river"; woods.tier = 2;
            Spot head; head.water = "lake"; head.tier = 4;
            Spot headRiver; headRiver.water = "river"; headRiver.tier = 4;
            Spot lake2; lake2.water = "lake"; lake2.tier = 0;
            const Catch* a = gFish.pick(low, rng); if (a && !a->tiers.empty()) lowValley++;
            const Catch* b = gFish.pick(woods, rng); if (b && b->item == "brook_trout") brook++;
            const Catch* c = gFish.pick(head, rng); if (c && c->item == "golden_trout") golden++;
            const Catch* d = gFish.pick(headRiver, rng); if (d && d->item == "golden_trout") goldenRiver++;
            const Catch* e = gFish.pick(lake2, rng); if (e && e->item == "golden_trout") goldenLow++;
        }
        check(lowValley == 0 && brook > 0, "up the valley's river, brook trout; by the gate, none of the climb's fish (" + std::to_string(brook) + ")");
        check(golden > 0 && goldenRiver == 0 && goldenLow == 0, "the golden trout bites only in the headwaters lake (" + std::to_string(golden) + " of 4000)");
        // the Vertical Slice: each lake its own fish (Spot::lake; fish.toml lakes)
        {
            auto tally = [&](const std::string& lake, bool night) {
                std::map<std::string, int> n;
                Spot sp; sp.water = "lake"; sp.lake = lake; sp.night = night;
                for (int i = 0; i < 6000; i++) if (const Catch* c = gFish.pick(sp, rng)) n[c->chest ? "chest" : c->monster() ? "monster_" + c->npc : c->item]++;
                return n;
            };
            auto only = [&](const std::map<std::string, int>& n, std::set<std::string> ok) {
                for (const auto& [k, v] : n) if (!ok.count(k)) { std::printf("    unexpected %s (%d)\n", k.c_str(), v); return false; }
                return true;
            };
            const std::set<std::string> anywhere = { "old_boot", "driftwood", "chest", "monster_fishling", "monster_fishman" };
            auto with = [&](std::set<std::string> a) { a.insert(anywhere.begin(), anywhere.end()); return a; };
            const auto st = tally("starter", false);
            check(only(st, with({ "bluegill", "perch", "pumpkinseed" })) && st.count("pumpkinseed"),
                  "the starter lake: bluegill, perch and pumpkinseed (and junk, chests), nothing else");
            {   // the fish monsters (fish.toml [[monster]]): now and then, in any lake
                const int fl = st.count("monster_fishling") ? st.at("monster_fishling") : 0, fm = st.count("monster_fishman") ? st.at("monster_fishman") : 0;
                std::printf("    the starter lake: a fishling %d, a fishman %d of 6000 bites\n", fl, fm);
                check(fl > 6000 / 70 && fl < 6000 / 20 && fm > 6000 / 250 && fm < fl,
                      "a fish monster now and then: a fishling about 1 in " + std::to_string(fl ? 6000 / fl : 0) + ", a fishman 1 in " + std::to_string(fm ? 6000 / fm : 0));
                bool npcs = true;
                for (const Catch& c : gFish.all) if (c.monster()) npcs = npcs && gNpcTypes.find(c.npc) && (gNpcTypes.find(c.npc)->boss || gLoot.get(gNpcTypes.find(c.npc)->loot));   // (a boss's reward is its prize)
                check(npcs, "  each one an NPC type (npcs.toml), with a loot table");
            }
            const auto big = tally("big", false);
            check(only(big, with({ "perch", "walleye", "pike", "muskellunge", "sturgeon", "old_muskie" })) && big.count("walleye") && big.count("old_muskie"),
                  "the big lake: its own mix, Old Muskie among them (" + std::to_string(big.count("old_muskie") ? big.at("old_muskie") : 0) + " of 6000)");
            const auto l2 = tally("lake2", false), l2n = tally("lake2", true);
            check(!l2.count("catfish") && l2n.count("catfish") && only(l2n, with({ "carp", "bullhead", "catfish", "bowfin" })), "lake 2: catfish at night only");
            const auto md = tally("mystery", false), mn = tally("mystery", true);
            check(only(md, with({ "pale_gar" })) && only(mn, with({ "pale_gar", "eel", "moonfish", "lantern_eye" })) && mn.count("lantern_eye") && !md.count("lantern_eye"),
                  "the mystery lake: pale gar by day; eels, moonfish and the Lantern-Eye at night");
            const int chestsM = md.count("chest") ? md.at("chest") : 0, chestsS = st.count("chest") ? st.at("chest") : 0;
            check(chestsM > chestsS * 3, "the mystery lake's bottom has far more chests (" + std::to_string(chestsM) + " vs " + std::to_string(chestsS) + " of 6000)");
            // the Caribbean island (Eddie, 2026-12-21): the reef and the stream, each its own fish
            {
                auto tallyC = [&](const std::string& lake, const std::string& water, bool night) {
                    std::map<std::string, int> n;
                    Spot sp; sp.water = water; sp.lake = lake; sp.night = night;
                    for (int i = 0; i < 6000; i++) if (const Catch* c = gFish.pick(sp, rng)) n[c->chest ? "chest" : c->monster() ? "monster_" + c->npc : c->item]++;
                    return n;
                };
                const auto sd = tallyC("caribbean_sea", "sea", false), sn = tallyC("caribbean_sea", "sea", true);
                const auto rd = tallyC("caribbean_stream", "river", false), rn = tallyC("caribbean_stream", "river", true);
                const std::set<std::string> sea = { "seaweed", "sardine", "bonefish", "parrotfish", "red_snapper", "grouper", "barracuda", "mahi_mahi", "lionfish", "blue_marlin" };
                const std::set<std::string> stream = { "mountain_mullet", "river_goby", "bigmouth_sleeper", "snook" };
                check(only(sd, with(sea)) && only(sn, with(sea)) && sd.count("blue_marlin") && sd.count("chest") && sn.count("lionfish") && !sd.count("lionfish"),
                      "the Caribbean's sea: reef fish, the lionfish at night, the Blue Marlin by day (" + std::to_string(sd.count("blue_marlin") ? sd.at("blue_marlin") : 0) + " of 6000), a wreck's chest");
                check(only(rd, with(stream)) && only(rn, with(stream)) && rn.count("bigmouth_sleeper") && !rd.count("bigmouth_sleeper") && rd.count("snook"),
                      "its stream: mullet, gobies, snook; the bigmouth sleeper at night");
                bool goods = true;
                for (const std::string& f : sea) if (f != "seaweed") goods = goods && gItems.find(f) && gItems.find("roasted_" + f);
                for (const std::string& f : stream) goods = goods && gItems.find(f) && gItems.find("roasted_" + f);
                check(goods, "  each an item, with a roasted meal");
                CaribbeanGenerator cg(7, 32);
                const int mid = 32 * VOXEL_DIM / 2;
                const float sx = (float)mid - 68.0f + 11.0f * std::sin(-400.0f * 0.035f), sz = (float)mid - 400.0f;
                check(cg.fishKeyAt(sx, sz) == "caribbean_stream" && cg.fishKeyAt((float)mid + 40.0f, (float)mid + 200.0f) == "caribbean_sea" &&
                      cg.waterKindAt(sx, sz) == "river", "  the generator says which: a pool up the mountain is the stream, the bay the sea");
            }
            Spot plain; plain.water = "lake";
            int ownOutside = 0;
            for (int i = 0; i < 4000; i++) if (const Catch* c = gFish.pick(plain, rng); c && !c->lakes.empty()) ownOutside++;
            check(ownOutside == 0, "a lake anywhere else never gives the slice's lake-only entries");
            bool items = true;
            for (const char* f : { "pumpkinseed", "largemouth_bass", "bullhead", "bowfin", "whitefish", "lake_trout", "walleye", "muskellunge", "sturgeon", "pale_gar", "old_muskie", "lantern_eye" })
                items = items && gItems.find(f) && gItems.get(gItems.find(std::string("roasted_") + f)).meal();
            check(items, "the slice's new fish are items, each with a roasted meal");
        }
        check(gFish.pick("lava", false, rng) == nullptr || gFish.pick("lava", false, rng)->fits("lava", false), "a water nothing lives in gives only 'any' catches");
        check(waterKindFor("swamp", 170, 160, 0.9f) == "swamp" && waterKindFor("", 160, 160, 0.9f) == "sea" &&
              waterKindFor("", 175, 160, 0.2f) == "river" && waterKindFor("", 175, 160, 0.8f) == "lake",
              "the water is named by its biome, else by sea level and how much water is round it");
    }

    std::printf("the reel window\n");
    {
        Reel r; r.f = gFish.defaults;
        std::mt19937 rng(3);
        float t = 0.0f;
        while (r.result == 0 && t < 30.0f) { r.update(1.0f / 60.0f, aimAt(r), true, rng); t += 1.0f / 60.0f; }
        check(r.result == 1, "kept on the fish and reeled: caught (" + std::to_string(t) + " s)");
        check(t > 2.0f && t < 12.0f, "… in a few seconds, not at once and not forever");

        Reel a; a.f = gFish.defaults; t = 0.0f;
        while (a.result == 0 && t < 30.0f) { a.update(1.0f / 60.0f, aimAt(a, true), true, rng); t += 1.0f / 60.0f; }
        check(a.result == -1 && t < 5.0f, "reeled off the fish: it gets away, quickly");

        Reel idle; idle.f = gFish.defaults; t = 0.0f;
        while (idle.result == 0 && t < 40.0f) { idle.update(1.0f / 60.0f, glm::vec2(0.0f), false, rng); t += 1.0f / 60.0f; }
        check(idle.result == -1 && t > 10.0f, "left alone: it slips away slowly (" + std::to_string(t) + " s)");

        Reel rel; rel.f = gFish.defaults; rel.relaxed = true;
        for (int i = 0; i < 600; i++) rel.update(1.0f / 60.0f, glm::vec2(0.0f), false, rng);
        check(rel.result == 0 && std::fabs(rel.bar - Reel::START) < 1e-4f, "relaxed: letting go doesn't drain");
        check(rel.arcHalf() > Reel().arcHalf(), "relaxed: the arc is wider");

        // the arc follows with weight, not at once
        Reel w; w.f = gFish.defaults; w.arcA = 0.0f; w.target = 0.0f;
        w.update(1.0f / 60.0f, glm::vec2(0.0f, 1.0f), false, rng);
        const float after1 = w.arcA;
        for (int i = 0; i < 120; i++) w.update(1.0f / 60.0f, glm::vec2(0.0f, 1.0f), false, rng);
        check(after1 > 0.0f && after1 < 0.5f && std::fabs(w.arcA - 1.5708f) < 0.15f, "the arc swings over with weight and settles where the stick points");

        Reel e; e.f = gFish.defaults; e.eighths = true;
        e.update(1.0f / 60.0f, glm::vec2(std::cos(0.5f), std::sin(0.5f)), false, rng);
        check(std::fabs(e.arcA - 3.14159f / 4.0f) < 1e-3f, "eighths: the arc snaps to the nearest eighth");

        // a harder fish takes longer
        const Catch* tuna = nullptr;
        for (const Catch& c : gFish.all) if (c.item == "tuna") tuna = &c;
        Reel h; h.f = tuna ? tuna->fight : gFish.defaults; t = 0.0f;
        while (h.result == 0 && t < 60.0f) { h.update(1.0f / 60.0f, aimAt(h), true, rng); t += 1.0f / 60.0f; }
        check(tuna && h.result == 1 && t > 5.0f, "a tuna can be caught, but takes longer (" + std::to_string(t) + " s)");
    }

    std::printf("a cast\n");
    {
        // still water below y 100, ground of stone below y 90 at x < -10
        fishing::World w;
        w.water = [](glm::ivec3 c) { return c.y < 100 && c.y >= 90 && c.x >= -10; };
        w.solid = [](glm::ivec3 c) { return c.y < 90 || (c.x < -10 && c.y < 101); };
        w.kind  = [](glm::vec3) { return std::string("lake"); };
        Rod rod;
        const glm::vec3 from(0.0f, 110.0f, 0.0f), look(0.0f, -0.2f, 1.0f);
        const float dt = 1.0f / 60.0f;
        rod.update(dt, true, true, from, look, glm::vec2(0.0f), w, false, false);
        check(rod.phase == Rod::Phase::Winding, "pressing use winds up");
        for (int i = 0; i < 40; i++) rod.update(dt, false, true, from, look, glm::vec2(0.0f), w, false, false);
        Event ev = rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false);
        check(ev == Event::Cast && rod.phase == Rod::Phase::Flying && rod.wind > 0.5f, "letting go casts");
        int frames = 0;
        while (rod.phase == Rod::Phase::Flying && frames < 400) { ev = rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false); frames++; }
        check(ev == Event::Land && rod.phase == Rod::Phase::Waiting, "it lands in the water and waits");
        check(rod.bobber.z > 20.0f && std::fabs(rod.surface - 100.0f) < 1e-3f, "out in front, floating on the surface (z " + std::to_string(rod.bobber.z) + ")");
        // wait for the bite (nibbles first, maybe)
        int nibbles = 0; frames = 0;
        while (rod.phase == Rod::Phase::Waiting && frames < 60 * 30) {
            ev = rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false);
            if (ev == Event::Nibble) nibbles++;
            frames++;
        }
        check(ev == Event::Bite && rod.phase == Rod::Phase::Bite && rod.hooked, "something bites (after " + std::to_string(nibbles) + " nibbles)");
        check(nibbles <= gFish.nibbles, "no more nibbles than fish.toml allows");
        // nothing pressed: it gets off and the wait starts again
        frames = 0;
        while (rod.phase == Rod::Phase::Bite && frames < 200) { ev = rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false); frames++; }
        check(ev == Event::Missed && rod.phase == Rod::Phase::Waiting, "not hooked in time: it gets off, and you wait again");
        // bite again, hook it this time; keep going until a fish (not junk) is on
        bool fishOn = false, junkSeen = false;
        for (int tries = 0; tries < 60 && !fishOn; tries++) {
            frames = 0;
            while (rod.phase == Rod::Phase::Waiting && frames < 60 * 30) { rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false); frames++; }
            ev = rod.update(dt, true, true, from, look, glm::vec2(0.0f), w, false, false);
            if (ev == Event::Hooked) fishOn = true;
            else if (ev == Event::Junk) {
                junkSeen = rod.hooked && rod.hooked->junk && rod.caught;
                frames = 0;
                while (rod.phase == Rod::Phase::Done && frames < 200) { rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false); frames++; }
                rod.update(dt, true, true, from, look, glm::vec2(0.0f), w, false, false);       // cast again
                for (int i = 0; i < 30; i++) rod.update(dt, false, true, from, look, glm::vec2(0.0f), w, false, false);
                frames = 0;
                while (rod.phase != Rod::Phase::Waiting && frames < 400) { rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false); frames++; }
            }
        }
        check(fishOn && rod.phase == Rod::Phase::Reeling, "pressing use as it bites hooks it: the reel window opens");
        check(rod.size >= rod.hooked->sizeLo && rod.size <= rod.hooked->sizeHi, "it has a size in its range");
        frames = 0;
        while (rod.phase == Rod::Phase::Reeling && frames < 60 * 60) { ev = rod.update(dt, false, true, from, look, aimAt(rod.reel), w, false, false); frames++; }
        check(ev == Event::Caught && rod.caught, "reeled in on the fish: caught");
        frames = 0;
        while (rod.active() && frames < 400) { rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false); frames++; }
        check(!rod.active(), "and the rod is free again");
        std::printf("    (junk seen on the way: %s)\n", junkSeen ? "yes" : "no");

        // relaxed: it hooks itself
        Rod r2; r2.rng.seed(99);
        r2.update(dt, true, true, from, look, glm::vec2(0.0f), w, true, false);
        for (int i = 0; i < 30; i++) r2.update(dt, false, true, from, look, glm::vec2(0.0f), w, true, false);
        frames = 0;
        while (r2.phase != Rod::Phase::Reeling && r2.phase != Rod::Phase::Done && frames < 60 * 40) { r2.update(dt, false, false, from, look, glm::vec2(0.0f), w, true, false); frames++; }
        check(r2.phase == Rod::Phase::Reeling || (r2.phase == Rod::Phase::Done && r2.hooked && r2.hooked->junk), "relaxed: a bite hooks itself");

        // pressing while waiting reels in
        Rod r3;
        r3.update(dt, true, true, from, look, glm::vec2(0.0f), w, false, false);
        for (int i = 0; i < 30; i++) r3.update(dt, false, true, from, look, glm::vec2(0.0f), w, false, false);
        frames = 0;
        while (r3.phase != Rod::Phase::Waiting && frames < 400) { r3.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false); frames++; }
        ev = r3.update(dt, true, true, from, look, glm::vec2(0.0f), w, false, false);
        check(ev == Event::ReeledIn && !r3.active(), "use while nothing bites reels the line in");

        // cast at the ground: it comes back
        Rod r4;
        const glm::vec3 back(0.0f, -0.2f, -1.0f), atShore(-20.0f, 106.0f, 0.0f);
        r4.update(dt, true, true, atShore, glm::vec3(-1.0f, -0.3f, 0.0f), glm::vec2(0.0f), w, false, false);
        ev = r4.update(dt, false, false, atShore, glm::vec3(-1.0f, -0.3f, 0.0f), glm::vec2(0.0f), w, false, false);
        frames = 0;
        while (r4.phase == Rod::Phase::Flying && frames < 400) { ev = r4.update(dt, false, false, atShore, back, glm::vec2(0.0f), w, false, false); frames++; }
        check(ev == Event::Clunk, "cast onto ground: it clunks and comes back");
    }

    std::printf("spots: biomes and tagged blocks (Spot, Catch::fits, Table::fitting)\n");
    {
        Table T;
        auto add = [&](const char* item, std::vector<std::string> water, std::vector<std::string> biomes, std::vector<std::string> tags) {
            Catch c; c.item = item; c.water = water; c.biomes = biomes; c.tags = tags; c.weight = 1.0f; T.all.push_back(c);
        };
        add("lakefish", { "lake" }, {}, {});
        add("forestfish", { "lake" }, { "forest_lake" }, {});
        add("groupfish", { "lake" }, { "water" }, {});
        add("glowfish", { "any" }, {}, { "glow_pool" });
        auto names = [&](const Spot& s) { std::string o; for (const Catch* c : T.fitting(s)) o += c->item + " "; return o; };
        Spot plain; plain.water = "lake"; plain.biome = "plains"; plain.group = "plains";
        check(names(plain) == "lakefish ", "a plain lake: only what any lake has (" + names(plain) + ")");
        Spot forest = plain; forest.biome = "forest_lake"; forest.group = "water";
        check(names(forest) == "lakefish forestfish groupfish ", "a forest lake: its biome's and its group's too (" + names(forest) + ")");
        Spot glow = forest; glow.tags = { "glow_pool" };
        check(names(glow) == "glowfish ", "a tagged spot: its tag's entries take over (" + names(glow) + ")");
        Spot river; river.water = "river";
        check(names(river).empty(), "nothing here bites in a river");
    }

    std::printf("chests: on the bottom, pulled in with the arc (Reel::updateChest)\n");
    {
        const Catch* chest = nullptr;
        for (const Catch& c : gFish.all) if (c.chest) { chest = &c; break; }
        check(chest && !chest->loot.empty(), "a chest entry with a loot table");
        auto pull = [&](bool onIt, bool hold, float secs, glm::vec2& start, glm::vec2& end) {
            Reel r; r.f = chest ? chest->fight : Fight(); r.chest = true;
            r.chestFrom = glm::vec2(0.7f, 0.0f); r.fish = r.chestFrom; r.bar = Reel::CHEST_START;
            std::mt19937 rng(3);
            start = r.fish;
            for (float t = 0; t < secs && r.result == 0; t += 1.0f / 60.0f)
                r.update(1.0f / 60.0f, onIt ? aimAt(r) : aimAt(r, true), hold, rng);
            end = r.fish;
            return r.result;
        };
        glm::vec2 a, b;
        int got = pull(true, true, 30.0f, a, b);
        check(got == 1, "reeling with the arc on it: it comes in");
        int stuck = pull(false, true, 3.0f, a, b);
        check(stuck == 0 && glm::length(b - a) < 0.02f, "the arc off it: it doesn't move (" + std::to_string(glm::length(b - a)) + ")");
        int settled = pull(true, false, 30.0f, a, b);
        check(settled == -1, "let go long enough: it settles back and the line slips");
        // a chest never swims: whatever it is, it lies still until pulled
        Reel r; r.chest = true; r.chestFrom = r.fish = glm::vec2(0.0f, 0.6f); r.bar = Reel::CHEST_START;
        std::mt19937 rng(9);
        for (int i = 0; i < 120; i++) r.update(1.0f / 60.0f, glm::vec2(0.0f), true, rng);
        check(glm::length(r.fish - glm::vec2(0.0f, 0.6f)) < 0.05f, "it lies still (it doesn't swim)");
        // the table picks chests at all: over many bites in a lake
        std::mt19937 rng2(5);
        int chests = 0;
        for (int i = 0; i < 4000; i++) { const Catch* c = gFish.pick("lake", false, rng2); if (c && c->chest) chests++; }
        check(chests > 40 && chests < 400, "now and then a lake bite is a chest (" + std::to_string(chests) + " in 4000)");
        // what's in one
        auto items = gLoot.roll(chest ? chest->loot : "", 77);
        check(!items.empty(), "its loot table gives something (" + std::to_string(items.size()) + " kinds)");
    }

    std::printf("roasting and meals (game/Roasting.h, Human::eatFood; like Valheim)\n");
    {
        // every fish: raw isn't food, it roasts into a meal
        int bad = 0;
        for (const Catch& c : gFish.all) {
            if (c.junk || c.chest || c.monster()) continue;
            const ItemDef& raw = gItems.get(gItems.find(c.item));
            const uint16_t to = gItems.find(raw.roastsTo);
            if (raw.food() || !to || !gItems.get(to).meal() || to != raw.id + 100) { bad++; std::printf("    %s: food %d, roasts to '%s'\n", c.item.c_str(), (int)raw.food(), raw.roastsTo.c_str()); }
        }
        check(bad == 0, "raw fish isn't food; each roasts into a meal (its id + 100)");
        // the menu's roasting
        Inventory inv;
        const uint16_t perch = gItems.find("perch"), roasted = gItems.find("roasted_perch"), tuna = gItems.find("tuna");
        inv.add(perch, 5); inv.add(tuna, 1);
        check(roasting::roastable(inv).size() == 2, "what you carry that roasts is listed");
        roasting::roast(inv, perch, 2);
        check(inv.count(perch) == 3 && inv.count(roasted) == 2, "roast 2: 2 roasted, 3 raw left");
        roasting::roast(inv, perch, 99);
        check(inv.count(perch) == 0 && inv.count(roasted) == 5, "roast all");

        // eating: the food slots
        Player p;
        const float base = p.maxHealth, baseSt = p.maxStamina;
        const ItemDef& rp = gItems.get(roasted);
        check(p.eatFood(roasted, rp.foodHealth, rp.foodStamina, rp.foodRegen, rp.foodDuration).empty(), "a roasted perch goes down");
        check(p.maxHealth == base + rp.foodHealth && p.maxStamina == baseSt + rp.foodStamina, "more max health and stamina (" + std::to_string((int)p.maxHealth) + ")");
        check(!p.eatFood(roasted, 1, 1, 0, 10).empty(), "not the same food twice at once");
        int ate = 1;
        for (const char* n : { "roasted_bluegill", "roasted_carp", "roasted_pike", "roasted_trout" }) {
            const uint16_t id = gItems.find(n); const ItemDef& d = gItems.get(id);
            if (p.eatFood(id, d.foodHealth, d.foodStamina, d.foodRegen, d.foodDuration).empty()) ate++;
        }
        check(ate == Human::FOOD_SLOTS && (int)p.foods.size() == Human::FOOD_SLOTS, "4 slots: a fifth meal is refused while they're fresh");
        // health comes back while it's on
        p.health = 50.0f;
        p.tickFood(10.0f);
        check(p.health > 50.0f + 9.0f, "health comes back over time (" + std::to_string((int)p.health) + ")");
        // it keeps through a save
        std::ostringstream out; p.write(out);
        Player q;
        std::istringstream in(out.str());
        for (std::string line; std::getline(in, line);) { auto eq = line.find('='); if (eq != std::string::npos) q.read(line.substr(0, eq), line.substr(eq + 1)); }
        check(q.foods.size() == p.foods.size() && std::fabs(q.maxHealth - p.maxHealth) < 0.5f, "meals keep through a save (" + std::to_string(q.foods.size()) + ", max " + std::to_string((int)q.maxHealth) + ")");
        q.health = 10;
        float rate = 0;
        for (const auto& f : q.foods) rate += f.regen;
        q.tickFood(8);
        check(std::fabs(q.health - (10 + 5 * rate)) < 0.01f, "saved meals heal only for the remaining five seconds");
        q.health = 10;
        q.tickFood(1);
        check(q.health == 10 && q.maxHealth > base && q.maxStamina > baseSt, "healing ends before meal bonuses");
        Player staggered;
        staggered.eatFood(roasted, 10, 10, 1, 600);
        staggered.tickFood(10);
        staggered.eatFood(roasted + 1, 10, 10, 2, 600);
        staggered.health = 10;
        staggered.tickFood(20);
        check(staggered.health == 45, "each food heals in its own 15 second window");
        // near its end it fades; gone, the maxes come back
        Player r;
        r.eatFood(roasted, 20, 10, 0, 100);
        r.tickFood(90.0f);                         // 10 s of 100 left: fading
        check(r.maxHealth > base && r.maxHealth < base + 20.0f, "near its end it fades (" + std::to_string((int)r.maxHealth) + ")");
        r.health = r.maxHealth;
        r.tickFood(20.0f);
        check(r.foods.empty() && r.maxHealth == base && r.health <= base, "gone: back to the base, health no higher than it");
    }

    std::printf("prices, selling and the bank (game/Market.h)\n");
    {
        const uint16_t coin = market::coinId(), perch = gItems.find("perch"), tuna = gItems.find("tuna"), rtuna = gItems.find("roasted_tuna");
        const uint16_t boot = gItems.find("old_boot"), sword = gItems.find("iron_sword"), stone = gItems.find("stone");
        check(coin && gItems.get(coin).value == 0, "a coin item, not itself for sale");
        check(gItems.get(perch).value == 3 && gItems.get(tuna).value == 60 && gItems.get(rtuna).value == 90, "fish priced by rarity, roasted 1.5x (perch 3, tuna 60, roasted tuna 90)");
        check(gItems.get(stone).value == 0, "blocks aren't for sale (mining isn't money)");
        int unpriced = 0;
        for (const ItemDef& d : gItems.all()) if (d.id >= 1000 && d.id != coin && d.value <= 0) unpriced++;
        check(unpriced == 0, "every item has a price (the default where it doesn't set one): " + std::to_string(unpriced) + " without");
        Inventory inv;
        inv.add(perch, 4); inv.add(tuna, 1); inv.add(boot, 1); inv.add(sword, 1);
        inv.equipItem(sword, (int)EquipSlot::Weapon1);
        auto list = market::sellable(inv);
        check(std::find(list.begin(), list.end(), sword) == list.end(), "what's equipped isn't offered for sale");
        check(market::isCatch(perch) && market::isCatch(boot) && market::isCatch(rtuna) && !market::isCatch(sword), "the catch: fish, junk and roasted fish");
        market::sell(inv, perch, 4);
        market::sell(inv, tuna, 1);
        check(inv.count(perch) == 0 && inv.count(coin) == 4 * 3 + 60, "selling pays the price in coins (" + std::to_string(inv.count(coin)) + ")");
        // the bank: no limit, in and out, kept with the player
        Player pl;
        pl.inventory.add(coin, 500); pl.inventory.add(perch, 10);
        pl.bank.deposit(pl.inventory, coin, 500);
        pl.bank.deposit(pl.inventory, perch, 10);
        check(pl.inventory.count(coin) == 0 && pl.bank.count(coin) == 500 && pl.bank.count(perch) == 10, "into the bank");
        pl.bank.items[perch] += 5000000000LL;                       // far past any stack: no limit
        check(pl.bank.count(perch) > 5000000000LL, "no limit (counts past 32 bits)");
        std::ostringstream out; pl.write(out);
        Player q;
        std::istringstream in(out.str());
        for (std::string line; std::getline(in, line);) { auto eq = line.find('='); if (eq != std::string::npos) q.read(line.substr(0, eq), line.substr(eq + 1)); }
        check(q.bank.count(coin) == 500 && q.bank.count(perch) == pl.bank.count(perch), "the bank keeps through a save");
        const int64_t got = q.bank.withdraw(q.inventory, perch, 5000);
        check(got > 0 && got < 5000 && q.inventory.count(perch) == (int)got, "taking out: as much as fits in the pack (" + std::to_string(got) + ")");
    }

    std::printf("the fish journal (game/Journal.h)\n");
    {
        auto entry = [&](const std::string& item) -> const Catch* { for (const Catch& c : gFish.all) if (c.item == item) return &c; return nullptr; };
        const Catch* perch = entry("perch"); const Catch* boot = entry("old_boot");
        const Catch* chest = nullptr;
        for (const Catch& c : gFish.all) if (c.chest) { chest = &c; break; }
        check(perch && boot && chest, "perch, a boot and a chest on the table");
        journal::Journal j;
        const auto [g0, all] = j.progress(gFish, true);
        check(g0 == 0 && all >= 12, "a new journal: nothing found (of " + std::to_string(all) + " fish)");
        auto a = j.log(*perch, 7.0f, "lake");
        check(a.first && !a.record, "the first perch is new");
        auto b = j.log(*perch, 6.0f, "river");
        check(!b.first && !b.record, "a smaller one: not new, no record");
        auto c = j.log(*perch, 8.5f, "lake");
        check(c.record, "a bigger one: a record");
        const journal::Entry* e = j.find("perch");
        check(e && e->count == 3 && e->biggest > 8.4f && e->waters.size() == 2, "three perch, biggest 8.5, from the lake and the river");
        j.log(*boot, 0.0f, "lake"); j.log(*chest, 0.0f, "sea");
        check(j.has(*chest) && journal::keyOf(*chest).find(' ') == std::string::npos, "a chest is logged by its name (one word)");
        check(j.progress(gFish, true).first == 1 && j.progress(gFish, false).first == 3, "fish only: 1 found; everything: 3");
        Player pl; pl.journal = j;
        std::ostringstream out; pl.write(out);
        Player q;
        std::istringstream in(out.str());
        for (std::string line; std::getline(in, line);) { auto eq = line.find('='); if (eq != std::string::npos) q.read(line.substr(0, eq), line.substr(eq + 1)); }
        const journal::Entry* qe = q.journal.find("perch");
        check(qe && qe->count == 3 && qe->biggest > 8.4f && qe->waters.size() == 2 && q.journal.has(*chest) && q.journal.has(*boot), "the journal keeps through a save");
    }

    std::printf("trading (game/Trade.h, traders.toml)\n");
    {
        check(trade::gTraders.load(), "traders.toml loads");
        const trade::Trader* t = trade::gTraders.find("fishing");
        check(t && t->stock.size() >= 5, "the fishing trader has a stock");
        const uint16_t coin = market::coinId(), rod = gItems.find("fishing_rod"), perch = gItems.find("perch"), sword = gItems.find("iron_sword");
        int rodPrice = 0;
        if (t) for (const trade::Offer& o : t->stock) if (o.item == rod) rodPrice = o.price;
        check(rodPrice == (int)std::lround(gItems.get(rod).value * 1.5f), "its prices: value x markup (a rod for " + std::to_string(rodPrice) + ")");
        if (t) {
            Inventory inv;
            inv.add(coin, rodPrice + 5);
            trade::Offer o; for (const trade::Offer& x : t->stock) if (x.item == rod) o = x;
            std::string note;
            check(trade::buy(inv, o, 2, &note) == 1 && inv.count(rod) == 1 && inv.count(coin) == 5, "buying: as many as the coins cover (" + note + ")");
            check(trade::buy(inv, o, 1, &note) == 0 && note == "not enough coins" && inv.count(coin) == 5, "not enough coins: nothing changes hands");
            inv.add(perch, 3); inv.add(sword, 1); inv.add(rod, 0);
            inv.equipItem(sword, (int)EquipSlot::Weapon1);
            const auto offered = t->sellable(inv);
            const bool hasPerch = std::find(offered.begin(), offered.end(), perch) != offered.end();
            const bool hasSword = std::find(offered.begin(), offered.end(), sword) != offered.end();
            const bool hasRod = std::find(offered.begin(), offered.end(), rod) != offered.end();
            check(hasPerch && !hasSword && !hasRod, "it buys the catch, not what you have equipped or your tools");
            check(trade::sell(inv, *t, perch, 3) == 3 && inv.count(coin) == 5 + 3 * gItems.get(perch).value, "selling the catch pays its value");
        }
        check(gStructures.load("data/registry/structures.toml") , "structures.toml loads");
        const StructureType* tc = gStructures.get(gStructures.find("trade_chest"));
        check(tc && tc->kind == StructureKind::Station && tc->station == "trade" && trade::gTraders.find(tc->trader), "the trade chest opens the fishing trader");
    }

    std::printf("lures: field crafting, fitted to the rod, worn out (items.toml lure, Player::fitLure)\n");
    {
        const uint16_t lid = gItems.find("can_lure"), can = gItems.find("empty_can");
        check(lid && gItems.get(lid).lure() && gItems.get(lid).lureBites == 20 && std::fabs(gItems.get(lid).lureWait - 0.5f) < 1e-4f,
              "the Can Lure: 20 bites, bites twice as often");
        // made at a fire from an empty can
        check(cooking::gRecipes.load(), "recipes load");
        const cooking::Recipe* rc = nullptr;
        for (const cooking::Recipe* r : cooking::gRecipes.at("field")) if (r->makes == lid) rc = r;
        check(rc != nullptr, "field crafting makes it");
        Player p;
        p.inventory.add(can, 2);
        if (rc) check(cooking::cook(p.activeInventory(), *rc, 1) == 1 && p.activeInventory().count(lid) == 1 && p.activeInventory().count(can) == 1,
                      "one empty can in, one Can Lure out");
        // fitted: one taken from the pack, the wait halved
        check(p.lureWait() == 1.0f, "no lure: the usual wait");
        check(!p.fitLure(lid).empty() && p.lure == lid && p.lureBites == 20 && p.activeInventory().count(lid) == 0, "fitting takes it from the pack");
        check(std::fabs(p.lureWait() - 0.5f) < 1e-4f, "and halves the wait");
        // the wait, measured: casts into still water with and without it
        auto meanWait = [&](float scale) {
            fishing::World w;
            w.water = [](glm::ivec3 c) { return c.y < 100 && c.y >= 90; };
            w.solid = [](glm::ivec3 c) { return c.y < 90; };
            w.kind  = [](glm::vec3) { return std::string("lake"); };
            Rod rod; rod.waitScale = scale;
            const glm::vec3 from(0.0f, 110.0f, 0.0f), look(0.0f, -0.2f, 1.0f);
            const float dt = 1.0f / 60.0f;
            float total = 0.0f; int n = 0;
            for (int c = 0; c < 40; c++) {
                rod.phase = Rod::Phase::Idle;
                rod.update(dt, true, true, from, look, glm::vec2(0.0f), w, false, false);
                for (int i = 0; i < 30; i++) rod.update(dt, false, true, from, look, glm::vec2(0.0f), w, false, false);
                Event ev = Event::None; int f = 0;
                while (rod.phase != Rod::Phase::Waiting && f++ < 600) ev = rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false);
                float waited = 0.0f; f = 0;
                while (rod.phase == Rod::Phase::Waiting && f++ < 60 * 40) { ev = rod.update(dt, false, false, from, look, glm::vec2(0.0f), w, false, false); waited += dt; }
                if (ev == Event::Bite) { total += waited; n++; }
            }
            return n ? total / (float)n : 0.0f;
        };
        const float plain = meanWait(1.0f), lured = meanWait(p.lureWait());
        check(plain > 0.0f && lured > 0.0f && lured < plain * 0.65f && lured > plain * 0.35f,
              "with it, bites come about twice as fast (" + std::to_string(lured) + " s vs " + std::to_string(plain) + " s)");
        // saved and loaded
        {
            std::ostringstream out; p.lureBites = 7; p.write(out);
            Player q;
            std::istringstream in(out.str()); std::string line;
            while (std::getline(in, line)) { const size_t e = line.find('='); if (e != std::string::npos) q.read(line.substr(0, e), line.substr(e + 1)); }
            check(q.lure == lid && q.lureBites == 7, "the lure and its bites left are saved");
            p.lureBites = 20;
        }
        // worn out after 20 bites
        int said = 0, bites = 0;
        while (p.lure && bites < 30) { if (!p.lureBite().empty()) said++; bites++; }
        check(bites == 20 && said == 1 && p.lure == 0 && p.lureWait() == 1.0f, "worn out after 20 bites, and says so once");
        check(p.lureBite().empty(), "no lure: a bite wears nothing");
    }

    std::printf("bait: cut from small fish, rarer bites (items.toml bait, Player::bait)\n");
    {
        const uint16_t bid = gItems.find("cut_bait"), gill = gItems.find("bluegill"), pike = gItems.find("pike");
        check(bid && gItems.get(bid).isBait && gItems.get(bid).baitScale[0] == 1.0f && gItems.get(bid).baitScale[2] > 1.0f,
              "Cut Bait favours the rarer fish, not the common");
        check(gill && gItems.get(gill).hasTag("small_fish") && pike && !gItems.get(pike).hasTag("small_fish"), "a bluegill is a small fish, a pike isn't");
        const cooking::Recipe* rc = nullptr;
        for (const cooking::Recipe* r : cooking::gRecipes.at("field")) if (r->makes == bid) rc = r;
        check(rc && rc->count == 3, "field crafting cuts 3 at a time");
        Player p;
        p.inventory.add(pike, 1);
        if (rc) check(cooking::howMany(p.activeInventory(), *rc) == 0, "not from a pike");
        p.inventory.add(gill, 1);
        if (rc) check(cooking::cook(p.activeInventory(), *rc, 1) == 1 && p.activeInventory().count(bid) == 3 && p.activeInventory().count(gill) == 0
                      && p.activeInventory().count(pike) == 1, "a bluegill into 3 Cut Bait, the pike kept");
        float sc[4];
        p.baitScale(sc);
        check(sc[2] == 1.0f, "no bait on: no change");
        check(!p.baitHook(bid).empty() && p.bait == bid, "baiting the hook");
        p.baitScale(sc);
        check(sc[2] > 1.0f && sc[0] == 1.0f, "and now rarer fish are favoured");
        // the share of uncommon-and-up bites in the big lake (the slice's), measured
        fishing::Spot sp; sp.water = "lake"; sp.lake = "big";
        std::mt19937 rng(7);
        auto share = [&](const float* scale) {
            int rare = 0;
            for (int i = 0; i < 4000; i++) { const fishing::Catch* c = gFish.pick(sp, rng, scale); if (c && fishing::Table::rarityIndex(*c) >= 1) rare++; }
            return rare / 4000.0f;
        };
        const float plain = share(nullptr), baited = share(sc);
        check(baited > plain + 0.08f, "baited, more of the bites are uncommon or rarer (" + std::to_string(baited) + " vs " + std::to_string(plain) + ")");
        // one a bite; the last says so
        int said = 0;
        for (int i = 0; i < 3; i++) if (!p.baitBite().empty()) said++;
        check(p.activeInventory().count(bid) == 0 && p.bait == 0 && said == 1, "one used a bite, and the last says so");
        p.baitScale(sc);
        check(sc[2] == 1.0f, "none left: no change");
        // saved
        p.inventory.add(bid, 2); p.baitHook(bid);
        std::ostringstream out; p.write(out);
        Player q; std::istringstream in(out.str()); std::string line;
        while (std::getline(in, line)) { const size_t e = line.find('='); if (e != std::string::npos) q.read(line.substr(0, e), line.substr(e + 1)); }
        check(q.bait == bid, "the bait on the hook is saved");
    }

    std::printf("the big lake turned to light\n");
    {
        fishing::Spot sp; sp.water = "lake"; sp.lake = "big_glow";
        std::mt19937 rng(11);
        auto share = [&] { int up = 0, plain = 0; for (int i = 0; i < 4000; i++) { const fishing::Catch* c = gFish.pick(sp, rng); up += c && c->npc == "sea_serpent"; plain += c && c->lakes.empty(); } return std::pair<float, float>(up / 4000.0f, plain / 4000.0f); };
        const auto [serpent, other] = share();
        check(serpent > 0.55f && serpent < 0.8f, "most bites are the serpent (" + std::to_string((int)(serpent * 100)) + "%)");
        int own = 0; for (const fishing::Catch* c : gFish.fitting(sp)) own += !c->lakes.empty() && !c->monster();
        check(own >= 4, "  the rest its own fish (" + std::to_string(own) + " kinds), and the odd boot (" + std::to_string((int)(other * 100)) + "%)");
        sp.out = { "wolf", "sea_serpent" };
        check(share().first == 0.0f, "  never while there's one up");
        sp.out.clear(); sp.lake = "big";
        check(share().first == 0.0f, "  nor before the lake's turned");
        const fishing::Catch* k = nullptr; for (const auto& c : gFish.all) if (c.npc == "sea_serpent") k = &c;
        check(k && k->straight && k->one, "  no reel window: straight up");
        // through the rod: hooked, and it's landed
        fishing::Rod r; r.phase = fishing::Rod::Phase::Bite; r.hooked = k; r.bobber = glm::vec3(0, 10, 12); r.surface = 10; r.t = 0;
        fishing::World rw; rw.water = [](glm::ivec3) { return true; }; rw.solid = [](glm::ivec3) { return false; }; rw.kind = [](glm::vec3) { return std::string("lake"); };
        const fishing::Event e = r.update(0.016f, true, true, glm::vec3(0, 14, 0), glm::vec3(0, 0, 1), glm::vec2(0), rw, false, false);
        check(e == fishing::Event::Junk && r.hooked == k, "  a press at the bite and it's landed");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
