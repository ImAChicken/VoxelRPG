// Headless checks for fishing (game/Fishing.h, data/registry/fish.toml):
// the table loads and every catch is a real item; bites pick fish that
// live in that water at that time; the reel window catches a fish you
// keep the arc on, loses one you reel off it, and loses one you leave;
// the relaxed and eighths settings do what they say; a whole cast goes
// wind-up, flight, landing, nibbles, bite, hook, reel, catch; junk
// comes straight up; a cast onto ground comes back. Run from the repo
// root.
#include "TestWorld.h"
#include "game/Fishing.h"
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
        for (const Catch& c : gFish.all) {
            (c.junk ? junk : fish)++;
            if (!gItems.find(c.item)) { items = false; std::printf("    no item %s\n", c.item.c_str()); }
            for (const std::string& w : c.water) if (!kinds.count(w)) waters = false;
        }
        check(fish >= 12 && junk >= 2, "a dozen fish or more and some junk (" + std::to_string(fish) + ", " + std::to_string(junk) + ")");
        check(items, "every catch is an item in items.toml");
        check(waters, "every catch lives in a water that exists");
        check(gItems.get(gItems.find("fishing_rod")).tool == ToolKind::FishingRod, "the fishing rod is a rod");
        check(gItems.get(gItems.find("trout")).food(), "a trout is food");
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

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
