// Characters kept apart from worlds (game/Characters.h), the named kits by world type
// (game/Kits.h, kits.toml [world]) and gates onto another game's server (world/Realm.h servers).
// (Claude, 2026-12-20, for Eddie: "I want this to be a bit like terraria. Where the character is
// saved independent of world"; "We need a starter kit"; "move server joining into the portals")
// The server's side (Hello's character, taken as it comes) is in net_test.
#include "TestWorld.h"
#include "game/Characters.h"
#include "game/Kits.h"
#include "game/Portals.h"
#include "world/Realm.h"
#include "net/Protocol.h"
#include "game/ServerWorlds.h"
#include <cstdio>
#include <set>
#include <filesystem>
#include <algorithm>
#include <fstream>
#include <sstream>

using namespace testworld;
namespace fs = std::filesystem;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    realm::gDungeonKinds.load();
    gKits.load("data/registry/kits.toml");
    std::error_code ec;

    std::printf("names and defaults\n");
    check(characters::clean("  Ann/../Lee!  ") == "Ann..Lee" || characters::clean("  Ann/../Lee!  ") == "AnnLee", "a name keeps only letters, digits, spaces, - and _");
    check(characters::clean("  Ann Lee  ") == "Ann Lee", "  spaces inside kept, round it trimmed");
    check(characters::clean(std::string(40, 'a')).size() == 24, "  24 letters at most");
    check(characters::homeWorld("Ann Lee") == "home-Ann_Lee", "a character's home island: home-<name>");

    std::printf("a player's lines, split\n");
    {
        const std::string lines = "pos=1 2 3\nfacing=0 0 1\nmode=survival\nhealth=80\ninv.i2=iron_sword 1\nbank=coin 5\n"
                                  "respawn_bonfire=w 1 2 3\nlook=90 0\nlook_hair=3 1\nkit.set=0\naway=1\nspawn=4 5 6\n";
        std::string mine, place;
        characters::split(lines, mine, place);
        check(place.find("pos=") != std::string::npos && place.find("facing=") != std::string::npos && place.find("mode=") != std::string::npos &&
              place.find("respawn_bonfire=") != std::string::npos && place.find("look=90") != std::string::npos &&
              place.find("away=") != std::string::npos && place.find("spawn=") != std::string::npos,
              "where it stands goes with the world (pos, facing, mode, spawn, respawns, camera, away)");
        check(mine.find("inv.i2=") != std::string::npos && mine.find("bank=") != std::string::npos && mine.find("look_hair=") != std::string::npos &&
              mine.find("health=") != std::string::npos && mine.find("kit.set=") != std::string::npos && mine.find("pos=") == std::string::npos,
              "what it carries is the character's (pack, bank, its look, loadouts)");
    }

    std::printf("the files\n");
    {
        const std::string N = "_char_test";
        characters::remove(N);
        check(!characters::exists(N) && characters::create(N, "look_hair=3 1\n", "starter") && characters::exists(N), "made, with its look and the kit it's still to be given");
        check(!characters::create(N, "", "starter"), "  never made twice");
        check(characters::load(N).find("kit_pending=starter") != std::string::npos, "  kit_pending=starter, until its first arrival");
        const auto all = characters::list();
        check(std::find(all.begin(), all.end(), N) != all.end(), "  listed");
        check(characters::save(N, "inv.i2=iron_axe 1\n") && characters::load(N) == "inv.i2=iron_axe 1\n", "saved whole (written new, then moved over)");
        int seen = 0;
        characters::readLines("a=1\r\nb = 2\nnothing\n", [&](const std::string& k, const std::string& v) { seen += (k == "a" && v == "1") + (k == "b " && v == " 2"); });
        check(seen == 2, "  read line by line (key=value; CR dropped)");
        check(characters::remove(N) && !characters::exists(N), "deleted");
    }

    std::printf("kits by world type (kits.toml)\n");
    {
        check(gKits.named.count("starter") && gKits.named.count("player") && gKits.named.count("dev"), "every table is a kit by its name");
        check(gKits.nameFor("valley") == "starter" && gKits.nameFor("slice") == "starter" && gKits.nameFor("starter") == "starter",
              "every world type gets the starter kit (Eddie: \"All world types should use a starter kit\")");
        check(gKits.nameFor("flat") == "player" && !gKits.forWorld("flat").empty(), "  but flat worlds keep the building tools ([world] flat)");
        check(&gKits.forWorld("island") != nullptr && !gKits.forWorld("island").empty(), "  a kit for any type");
        const auto weapons = Kits::packOf("weapons"), food = Kits::packOf("food"), drinks = Kits::packOf("drinks"), combat = Kits::packOf("combat");
        check(!weapons.empty() && !drinks.empty() && food.size() <= 4 && combat.size() == food.size() + drinks.size(), "the kit command's lists (packOf), shared with kits.toml's include");
        Kits k;
        const std::string tmp = "saves/_kit_test.toml";
        { std::ofstream f(tmp); f << "[a]\nitems = [\"iron_sword\"]\ninclude = [\"drinks\"]\ninclude_count = 2\n[world]\ndefault = \"a\"\nvalley = \"nope\"\n"; }
        check(k.load(tmp.c_str()) && k.nameFor("island") == "a" && k.kit("a").size() == 1 + drinks.size() && k.kit("a").back().count == 2,
              "a kit with include: its items, then the list's (include_count of each)");
        check(k.kit("nope").empty() && k.forWorld("valley").empty(), "  a [world] row naming no kit gives nothing (and says so)");
        fs::remove(tmp, ec);
        // the starter kit's places (Eddie, 2026-12-21: "Mp3 should be in item slot 1. Fishing rod in 3, the rest in the
        // inventory not hotbar", the ATV spell on D-pad down, the staff and warhammer too)
        {
            Inventory inv; CombatKit ck;
            Kits::give(inv, gKits.kit("starter"), true, &ck);
            ck.tidy(inv);
            const uint16_t mp3 = gItems.find("mp3_player"), rod = gItems.find("fishing_rod"), atv = gItems.find("book_spectral_atv");
            bool hotbarElse = false;
            for (int i = 0; i < Inventory::HOTBAR; i++) if (i != 0 && i != 2 && !inv.slots[i].empty()) hotbarElse = true;
            check(inv.slots[0].itemID == mp3 && inv.slots[2].itemID == rod && !hotbarElse, "starter: the MP3 player in slot 1, the rod in 3, nothing else in the hotbar");
            check(inv.count(gItems.find("quarterstaff")) == 1 && inv.count(gItems.find("iron_warhammer")) == 1, "  with the staff and the warhammer");
            check(ck.quick[3] == atv && atv, "  the ATV spell on the quick option D-pad down");
            check(inv.equipped(EquipSlot::Weapon1).itemID == gItems.find("iron_sword") && inv.equipped(EquipSlot::Weapon2).itemID == gItems.find("flaming_fist"),
                  "  the sword and the fist equipped, as before");
            // kit give: over what's equipped and bound, after banking everything
            market::Bank bank;
            const int64_t beer = inv.count(gItems.find("beer"));
            const std::string moved = Kits::bankAll(inv, bank, &ck);
            bool empty = true;
            for (const ItemStack& s : inv.slots) empty = empty && s.empty();
            check(empty && bank.count(gItems.find("beer")) == beer && bank.count(mp3) == 1 && !moved.empty() && !ck.quick[3],
                  "bank: everything carried into the bank, equipped or not, the quick options cleared");
            Inventory mine; CombatKit mk;
            mine.add(gItems.find("spear"), 1); mine.equipFrom(mine.find(gItems.find("spear")), EquipSlot::Weapon1);
            mk.quick[3] = gItems.find("spear");
            Kits::give(mine, gKits.kit("starter"), true, &mk, false);
            check(mine.equipped(EquipSlot::Weapon1).itemID == gItems.find("spear") && mk.quick[3] == gItems.find("spear"), "without equip: what you have stays equipped and bound");
            Inventory mine2; CombatKit mk2;
            mine2.add(gItems.find("spear"), 1); mine2.equipFrom(mine2.find(gItems.find("spear")), EquipSlot::Weapon1);
            mk2.quick[3] = gItems.find("spear");
            Kits::give(mine2, gKits.kit("starter"), true, &mk2, true);
            check(mine2.equipped(EquipSlot::Weapon1).itemID == gItems.find("iron_sword") && mk2.quick[3] == atv, "with equip: the kit's in their place");
            // a kit's slot already taken (Eddie: "items should just go other places in the inventory")
            const uint16_t torch = gItems.find("torch");
            Inventory t1; t1.slots[2] = { torch, 5 };
            Kits::give(t1, gKits.kit("starter"), true, nullptr, false);
            int rodAt = -1;
            for (int i = 0; i < Inventory::SLOTS; i++) if (t1.slots[i].itemID == rod) rodAt = i;
            check(t1.slots[2].itemID == torch && rodAt >= Inventory::HOTBAR, "  slot 3 taken, without equip: the torches stay, the rod goes in the pack");
            Inventory t2; t2.slots[2] = { torch, 5 };
            Kits::give(t2, gKits.kit("starter"), true, nullptr, true);
            check(t2.slots[2].itemID == rod && t2.count(torch) == 5 && t2.find(torch) >= Inventory::HOTBAR, "  with equip: the rod takes slot 3, the torches move to the pack");
        }
    }

    std::printf("a gate onto another game's server (Realm servers)\n");
    {
        const std::string MAIN = "_char_realm";
        fs::remove_all("saves/" + MAIN, ec);
        fs::create_directories("saves/" + MAIN, ec);
        realm::Realm R;
        R.load(MAIN, false);
        check(R.connectServer(realm::Realm::MAIN, "192.168.1.20:27015") && R.serverOf(realm::Realm::MAIN) == "192.168.1.20:27015",
              "the main gate opens onto an address");
        check(!R.connectServer(realm::Realm::MAIN, "bad address!") && !R.connectServer("nowhere", "1.2.3.4"), "  not onto something that isn't an address, nor from a world that isn't");
        realm::Realm R2;
        R2.load(MAIN, false);
        check(R2.serverOf(realm::Realm::MAIN) == "192.168.1.20:27015", "  kept in realm.dat (server <world> <address>)");
        realm::Instance* i = R2.create("caribbean", 7);
        check(i && R2.connect(realm::Realm::MAIN, "caribbean") && R2.serverOf(realm::Realm::MAIN).empty() && R2.linkOf(realm::Realm::MAIN) == "caribbean",
              "connecting the gate to a world here takes it off the server");
        check(R2.connectServer(realm::Realm::MAIN, "10.0.0.5") && R2.linkOf(realm::Realm::MAIN).empty() && R2.linkOf("caribbean").empty(),
              "  and onto a server takes it off the world (whose gate goes dark too)");
        R2.disconnect(realm::Realm::MAIN);
        check(R2.serverOf(realm::Realm::MAIN).empty(), "disconnect: dark");

        PortalDirector P;
        P.realm.load(MAIN, false);
        P.serversAllowed = true;
        P.openMenu();
        int at = -1;
        for (int k = 0; k < (int)P.options.size(); k++) if (P.options[(size_t)k].action == "server") at = k;
        check(at >= 0, "the gate's menu: Connect: a server (where the game can join one)");
        P.choose(at);
        check(P.askServer, "  choosing it asks for the address (main.cpp)");
        // a character's gates: home, the Caribbean, Slice 3 and servers (Eddie, 2026-12-23); a World Generator world's, everything
        auto opens = [](PortalDirector& p) { std::string s; for (auto& o : p.options) if (o.action.rfind("open:", 0) == 0) s += o.action.substr(5) + " "; return s; };
        {
            check(opens(P).find("crypt") != std::string::npos && opens(P).find("river_valley") != std::string::npos, "a World Generator world's gate opens every place");
            PortalDirector H;
            H.realm.main = "home-Ann"; H.realm.hasGate = H.realm.gateBuilt = true; H.serversAllowed = true;
            H.openMenu();
            check(opens(H) == "caribbean vertical_slice_3 ", "a character's opens the Caribbean and Slice 3: " + opens(H));
            check(H.options[H.options.size() - 2].action == "server" && H.options.back().action == "leave", "  and servers");
            for (const char* id : { "vertical_slice_3-000005", "crypt-000001" }) { realm::Instance i; i.id = id; i.kind = std::string(id).substr(0, std::string(id).rfind('-')); H.realm.instances.push_back(i); }
            H.realm.here = "vertical_slice_3-000005";
            H.openMenu();
            bool home = false, left = false; for (auto& o : H.options) { home |= o.action == std::string("connect:") + realm::Realm::MAIN; left |= o.action == "connect:crypt-000001"; }
            check(home && opens(H) == "caribbean vertical_slice_3 ", "  from inside Slice 3: home too");
            check(left, "  a place already open from before can still be gone back to");
            H.readRemote("here -\nworld home-Ann\n");
            H.openMenu();
            check(opens(H) == "caribbean vertical_slice_3 ", "  the same for whoever joins them over LAN");
            H.readRemote("here -\nworld island\n");
            H.openMenu();
            check(opens(H).find("crypt") != std::string::npos, "  and everything on a World Generator world's server");
        }
        PortalDirector Q;
        Q.realm.load(MAIN, false);
        Q.openMenu();
        bool offered = false;
        for (auto& o : Q.options) offered |= o.action == "server";
        check(!offered, "  not on a server's own gates (serversAllowed off)");
        // servers been to (saves/servers.txt; the real file kept and put back)
        std::string kept; bool hadFile = false;
        { std::ifstream kf(serverworlds::KNOWN_FILE); if (kf) { hadFile = true; std::stringstream ss; ss << kf.rdbuf(); kept = ss.str(); } }
        fs::remove(serverworlds::KNOWN_FILE, ec);
        serverworlds::remember("10.0.0.7"); serverworlds::remember("10.0.0.8"); serverworlds::remember("10.0.0.7");
        const auto known = serverworlds::known();
        check(known.size() == 2 && known[0] == "10.0.0.7" && known[1] == "10.0.0.8", "  servers been to: the last used first, once each");
        P.openMenu();
        std::string offeredAt;
        for (size_t i = 0; i < P.options.size(); i++) if (P.options[i].action == "serverat:10.0.0.8") offeredAt = P.options[i].action;
        check(!offeredAt.empty(), "  the gate's menu offers them");
        P.options = { { "", "serverat:10.0.0.8" } };
        P.choose(0);
        check(P.askServerAt == "10.0.0.8", "  picking one asks for its worlds (main.cpp)");
        fs::remove(serverworlds::KNOWN_FILE, ec);
        if (hadFile) { std::ofstream kf(serverworlds::KNOWN_FILE); kf << kept; }
        check(realm::Realm::validAddress("host-1.example:27561") && !realm::Realm::validAddress("a b") && !realm::Realm::validAddress(""), "  addresses checked");
        P.realm.connectServer(realm::Realm::MAIN, "10.0.0.5");
        P.openMenu();
        check(P.menuLine.find("10.0.0.5") != std::string::npos, "  the menu says where it leads");
        fs::remove_all("saves/" + MAIN, ec);
    }

    std::printf("the start menu's list (Choose Character)\n");
    {
        const char *root = characters::ROOT, *last = characters::LAST;
        characters::ROOT = "saves/_character_test_list"; characters::LAST = "saves/_character_test_last.txt";    // (never the real ones)
        std::filesystem::remove_all(characters::ROOT, ec);
        const auto now = std::filesystem::file_time_type::clock::now();
        int h = 0;
        for (const char* n : { "Ann", "Bo Reed", "Cy", "Dee" }) { characters::create(n, "", "starter"); std::filesystem::last_write_time(characters::file(n), now - std::chrono::hours(30 * h++ + 1), ec); }
        auto l = characters::byRecent();
        check(l == std::vector<std::string>({ "Ann", "Bo Reed", "Cy", "Dee" }), "the one saved last first");
        characters::remember("Cy"); l = characters::byRecent();
        check(l == std::vector<std::string>({ "Cy", "Ann", "Bo Reed", "Dee" }), "  the one last played before them all");
        characters::remove("Cy"); l = characters::byRecent();
        check(l == std::vector<std::string>({ "Ann", "Bo Reed", "Dee" }), "  deleted, the next one is");
        check(characters::daysAgo("Ann") == 0 && characters::daysAgo("Bo Reed") == 1 && characters::daysAgo("Dee") == 3 && characters::daysAgo("Cy") == -1, "  how many days ago");
        check(!characters::nameTrouble("  ").empty() && !characters::nameTrouble("ann").empty() && !characters::nameTrouble("Bo_Reed").empty() && characters::nameTrouble("Eve").empty(),
              "a new one wants a name nobody has, nor one that would share their island");
        std::set<std::string> names; for (uint32_t i = 0; i < 60; i++) { const std::string n = characters::suggestName(i * 7919u); if (characters::nameTrouble(n).empty()) names.insert(n); }
        check(names.size() > 15, "  Suggest has " + std::to_string(names.size()) + " to give");
        std::filesystem::remove_all(characters::ROOT, ec); std::filesystem::remove(characters::LAST, ec);
        characters::ROOT = root; characters::LAST = last;
    }

    std::printf("Hello carries the character (protocol %u)\n", proto::VERSION);
    {
        proto::Hello h; h.name = "Ann"; h.look = "look_hair=1 1\n"; h.character = "inv.i2=iron_axe 1\nbank=coin 9\n";
        const auto buf = proto::hello(h);
        wire::Reader r(buf.data(), buf.size());
        r.u8();
        const proto::Hello back = proto::readHello(r);
        check(r.ok() && back.name == "Ann" && back.character == h.character && back.watch.empty(), "its lines, as they were");
    }

    std::printf("a server's worlds (Msg::WorldList), the busiest first\n");
    {
        const auto rows = serverworlds::parse("world w/instances/crypt-1 1 0 1 Undead Crypt\nworld w/instances/caribbean 3 1 1 Caribbean Island\n"
                                              "junk\nworld w/instances/vertical_slice 0 1 0 The Vertical Slice\n");
        check(rows.size() == 3 && rows[0].label == "Caribbean Island" && rows[0].players == 3 && rows[1].label == "Undead Crypt" && rows[2].players == 0,
              "  three worlds, sorted by players");
        check(rows.size() == 3 && rows[0].kept && !rows[1].kept && !rows[2].open && serverworlds::rowText(rows[2]).find("not open yet") != std::string::npos,
              "  kept and open as said");
        proto::ArriveMsg a; a.character = "inv.i0=bread 2\n"; a.look = "look_hair=3 1\n"; a.at = glm::vec3(1, 2, 3); a.facing = glm::vec3(0, 0, -1);
        const auto buf = proto::arrive(a);
        wire::Reader r(buf.data(), buf.size());
        check((proto::Msg)r.u8() == proto::Msg::Arrive, "  Arrive: its kind");
        const proto::ArriveMsg b = proto::readArrive(r);
        check(r.ok() && b.character == a.character && b.look == a.look && b.at == a.at && b.facing == a.facing, "  and its character, look and place, as they were");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
