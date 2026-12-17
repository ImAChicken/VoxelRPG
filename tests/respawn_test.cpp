// Dying and coming back (game/Respawn.h): the choices on the death menu, what's saved, the revive window (a heal
// brings a fallen player back up for 30 s, then nothing does), no respawn till one's picked, and the respawn.
// Run from the repo root (it reads data/registry).
#include "TestWorld.h"
#include "game/Respawn.h"
#include <cstdio>
#include <sstream>

using namespace testworld;

static void useBook(World& w, Player& p, const std::string& book) {
    uint16_t id = gItems.find(book);
    if (p.inventory.find(id) < 0) p.inventory.add(id, 1);
    HumanIntent in; in.useItem = id;
    w.sim.setIntent(p.uuid, in);
    w.sim.step(DT);
    w.sim.setIntent(p.uuid, HumanIntent());
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gStructures.load("data/registry/structures.toml");

    const std::string MAIN = "my world", CRYPT = "my world/instances/crypt-1a2b", GONE = "my world/instances/crypt-0000";
    auto alive = [&](const std::string& w) { return w == MAIN || w == CRYPT; };
    auto label = [&](const std::string& w) { return w == MAIN ? std::string("home") : w == CRYPT ? std::string("Undead Crypt") : std::string(); };
    const respawn::Spot spawn{ MAIN, glm::vec3(100, 0, 100), "", true };
    auto keys = [](const std::vector<respawn::Option>& o) {
        std::string s;
        for (auto& x : o) s += std::string(s.empty() ? "" : ",") + respawn::key(x.where);
        return s;
    };

    std::printf("the choices\n");
    {
        respawn::Points p;
        auto o = respawn::options(p, MAIN, spawn, alive, label);
        check(keys(o) == "portal" && o[0].spot.ground && o[0].spot.pos == spawn.pos, "never came through a portal, never rested: the world's spawn");
        p.portal = { CRYPT, glm::vec3(10, 50, 10), "", false };
        o = respawn::options(p, CRYPT, spawn, alive, label);
        check(keys(o) == "portal" && o[0].spot.world == CRYPT, "came through the crypt's portal, no bonfire: the portal only");
        check(o[0].label == "Respawn at the portal", "  \"" + o[0].label + "\"");
        p.bonfire = { MAIN, glm::vec3(120, 60, 90), "Bonfire", false };
        o = respawn::options(p, CRYPT, spawn, alive, label);
        check(keys(o) == "portal,bonfire", "rested at a bonfire at home: both, the bonfire in another world");
        check(o[1].label == "Respawn at the bonfire (home)", "  \"" + o[1].label + "\"");
        p.bonfire.world = GONE;
        o = respawn::options(p, CRYPT, spawn, alive, label);
        check(keys(o) == "portal", "a bonfire in an instance that's gone: the portal only");
        p.portal.world = GONE;
        o = respawn::options(p, MAIN, spawn, alive, label);
        check(keys(o) == "portal" && o[0].spot.world == MAIN && o[0].spot.ground, "the portal's world gone too: the world's spawn");
        p.bonfire = { MAIN, glm::vec3(1, 2, 3), "Bonfire", false };
        p.bed = { CRYPT, glm::vec3(4, 5, 6), "Double Bed", false };
        o = respawn::options(p, MAIN, spawn, alive, label);
        check(keys(o) == "portal,bonfire,bed", "a bed too: a third choice, the portal, the bonfire, the bed");
        check(o.size() == 3 && o[1].label == "Respawn at the bonfire" && o[2].label == "Respawn at the double bed (Undead Crypt)",
              "  \"" + (o.size() == 3 ? o[1].label + "\", \"" + o[2].label : std::string()) + "\"");
        p.bonfire = respawn::Spot();
        o = respawn::options(p, MAIN, spawn, alive, label);
        check(keys(o) == "portal,bed", "slept in a bed, never sat at a bonfire: the portal and the bed");
        p.bed.world = GONE;
        o = respawn::options(p, MAIN, spawn, alive, label);
        check(keys(o) == "portal", "a bed in an instance that's gone: not offered");
    }

    std::printf("saved and sent\n");
    {
        respawn::Points p, q;
        p.bonfire = { "fsh 7/instances/vertical_slice-000007", glm::vec3(2904, 200, 13482), "Bonfire", false };
        p.portal = { "fsh 7", glm::vec3(10.5f, 61, -3.25f), "", false };
        p.bed = { "fsh 7", glm::vec3(1, 2, 3), "Bed", false };
        std::ostringstream out;
        p.write(out);
        std::istringstream in(out.str());
        for (std::string line; std::getline(in, line);) {
            size_t eq = line.find('=');
            check(q.read(line.substr(0, eq), line.substr(eq + 1)), "  read back: " + line.substr(0, eq));
        }
        check(q.bonfire.world == p.bonfire.world && glm::length(q.bonfire.pos - p.bonfire.pos) < 0.01f && q.bonfire.what == "Bonfire",
              "the bonfire (a world name with spaces and slashes) comes back");
        check(q.portal.world == "fsh 7" && glm::length(q.portal.pos - p.portal.pos) < 0.01f, "the portal comes back");
        check(q.bed.world == "fsh 7" && q.bed.what == "Bed" && glm::length(q.bed.pos - p.bed.pos) < 0.01f, "the bed comes back");
        Player pl;
        pl.respawnAt = p;
        pl.health = 0.0f;
        std::ostringstream po;
        pl.write(po);
        Player back;
        std::istringstream pi(po.str());
        for (std::string line; std::getline(pi, line);) { size_t eq = line.find('='); if (eq != std::string::npos) back.read(line.substr(0, eq), line.substr(eq + 1)); }
        check(back.respawnAt.bonfire.world == p.bonfire.world && back.respawnAt.portal.world == p.portal.world, "with the player's file");
        check(back.dead() && !back.canRevive(), "saved dead: past reviving when loaded (the menu, not a heal)");

        auto opts = respawn::options(p, "fsh 7", spawn, [](const std::string&) { return true; }, [](const std::string&) { return std::string("the Slice"); });
        respawn::Remote r = respawn::readOptions(respawn::writeOptions(opts, 12.5f));
        check(r.options.size() == 3 && r.options[1].first == respawn::Where::Bonfire && r.options[1].second == opts[1].label &&
              r.options[2].first == respawn::Where::Bed,
              "the menu over the wire (Msg::Respawn): \"" + (r.options.size() > 1 ? r.options[1].second : std::string()) + "\" and the bed");
        check(std::fabs(r.deadFor - 12.5f) < 0.01f, "  and how long down");
        check(respawn::reviveLine(12.5f) == "A heal can still bring you back: 18 s" && respawn::reviveLine(31.0f).rfind("Too late", 0) == 0,
              "the line under YOU DIED: \"" + respawn::reviveLine(12.5f) + "\"");
    }

    std::printf("down, revived, respawned\n");
    {
        World w;
        Player& a = w.player(glm::vec3(256, GROUND, 256));
        Player& b = w.player(glm::vec3(262, GROUND, 256));
        b.mana = b.maxMana;
        w.run(0.3f);
        a.health = 0.0f;
        w.run(1.0f);
        check(a.dead() && a.canRevive(), "down: can be revived");
        w.run(40.0f);
        check(a.dead() && !a.canRevive(), "after 40 s: still down (nothing forces a respawn), past reviving");
        bool respawned = false;
        for (const SimEvent& e : w.sim.takeEvents()) respawned = respawned || (e.kind == SimEvent::Kind::Respawned && e.b == a.uuid);
        check(!respawned, "  no respawn event");
        // too late: a heal from a friend does nothing
        useBook(w, b, "book_rekindle");
        w.run(2.0f);
        check(a.dead(), "too late: Rekindle doesn't bring them back");

        // again, in time: a friend's Rekindle
        w.run(25.0f);                          // (Rekindle's cooldown)
        w.sim.respawn(a, glm::vec3(256, GROUND, 256));
        w.run(0.5f);
        check(!a.dead() && a.health == a.maxHealth && a.deadFor == 0.0f, "respawn(): whole again");
        a.health = 0.0f;
        w.run(5.0f);
        b.mana = b.maxMana;
        w.sim.takeEvents();
        useBook(w, b, "book_rekindle");
        bool revived = w.until(3.0f, [&] { return !a.dead(); });
        bool event = false;
        for (const SimEvent& e : w.sim.takeEvents()) event = event || (e.kind == SimEvent::Kind::Revived && e.b == a.uuid);
        check(revived && a.health > 1.0f, "in time: a friend's Rekindle brings them back (" + std::to_string((int)a.health) + " health)");
        check(event && a.deadFor == 0.0f && !a.ragdoll.stayDown, "  a Revived event, and the body gets up");
        // a heal for one's self doesn't reach anyone else, and nothing reaches an enemy's corpse
        a.health = 0.0f;
        w.run(1.0f);
        b.health = 50.0f;
        b.mana = b.maxMana;
        useBook(w, b, "book_mending");
        w.run(1.5f);
        check(a.dead() && b.health > 50.0f, "Mending Light heals its caster, not the one down beside them");

        // the respawn: where they stood when they rested (not the top of the column), and the world's spawn on the ground
        w.wall(290, 330, 290, 330, 40);   // (findStandingSpot takes the lowest of spots 8 apart: a plateau wider than that)
        w.sim.respawn(a, glm::vec3(350, GROUND, 350));
        w.run(0.3f);
        check(!a.dead() && glm::length(glm::vec2(a.position.x - 350, a.position.z - 350)) < 1.0f && std::fabs(a.position.y - GROUND) < 1.5f,
              "respawned where the spot is");
        a.health = 0.0f;
        w.run(0.2f);
        w.sim.respawn(a, glm::vec3(310, 0, 310), true);
        w.run(0.3f);
        check(a.position.y > GROUND + 35, "a world's spawn (x, z only): on top of the ground there (" + std::to_string((int)a.position.y) + ")");
    }

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
