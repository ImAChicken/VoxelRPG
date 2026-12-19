// Console Tab completion (game/Completion.h): commands, and what each takes next, read from its usage line.
// The usage lines here are copies of real ones in game/Commands.h.
#include "game/Completion.h"
#include <cstdio>
#include <map>

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failures++;
}

static const std::map<std::string, std::string> USAGE = {
    { "give",      "give <item> [count] [player|dev]" },
    { "fill",      "fill <x y z> <x y z> <block>" },
    { "help",      "help [command]" },
    { "time",      "time [day|noon|dusk|night|midnight|0-24|freeze|run|length <min>]" },
    { "blueprint", "blueprint [list | place <name> [turns] [palette] | save <name> | reload]" },
    { "wear",      "wear <item> | wear off <slot|all>" },
    { "kit",       "kit [weapons | show | off <1|2> <item> | slot <1|2> <x|y|b> <1-3> <item> | charm <1|2> <1-2>]" },
    { "smooth",    "smooth [radius 8-256] [most change 1-16] [blur 2-32]" },
    { "paste",     "paste [x y z] [air]" },
    { "replace",   "replace <from> <to>" },
    { "cast",      "cast <spell> [power]" },
    { "flip",      "flip <x|z>" },
    { "dungeon",   "dungeon [tp <n>|portal|boss|stair] | map" },
    { "crashtest", "crashtest now" },
    { "mode",      "mode <spectator|dev|survival>" },
    { "chest",     "chest [kit | fill <kind|item>... | clear]" },
};

static completion::Result run(const std::string& line) {
    std::vector<std::string> names;
    for (auto& [n, u] : USAGE) names.push_back(n);
    completion::Lists lists;
    lists["item"]    = [] { return std::vector<std::string>{ "bread", "berry_pie", "stone", "wooden_sword", "wolf_pelt" }; };
    lists["block"]   = [] { return std::vector<std::string>{ "stone", "dirt", "air" }; };
    lists["from"]    = lists["block"];
    lists["to"]      = lists["block"];
    lists["spell"]   = [] { return std::vector<std::string>{ "firebolt", "frost_nova", "heal" }; };
    lists["command"] = [names] { return names; };
    return completion::complete(line, names,
        [](const std::string& n) -> const std::string* { auto it = USAGE.find(n); return it == USAGE.end() ? nullptr : &it->second; },
        lists);
}
static std::string join(const std::vector<std::string>& v) {
    std::string s;
    for (auto& x : v) s += (s.empty() ? "" : ",") + x;
    return s;
}
static void expect(const std::string& line, const std::string& want) {
    std::string got = join(run(line).options);
    check(got == want, "\"" + line + "\" -> " + got + (got == want ? "" : "   (want " + want + ")"));
}

int main() {
    std::printf("Commands\n");
    expect("gi", "give");
    expect("/gi", "give");
    expect("b", "blueprint");
    expect("c", "cast,chest,crashtest");
    expect("zz", "");
    check(run("/gi").start == 1, "a leading / is kept");

    std::printf("What a command takes\n");
    expect("give b", "berry_pie,bread");
    expect("give ", "berry_pie,bread,stone,wolf_pelt,wooden_sword");
    expect("give bread 5 ", "dev,player");
    expect("give bread 5 p", "player");
    expect("give bread 5 player ", "");
    expect("fill 1 2 3 4 5 6 ", "air,dirt,stone");
    expect("fill 1 2 3 ", "");                      // still coordinates
    expect("help gi", "give");
    expect("time ", "day,dusk,freeze,length,midnight,night,noon,run");
    expect("time length ", "");                      // minutes: typed
    expect("blueprint ", "list,place,reload,save");
    expect("blueprint place ", "");                  // a name: typed
    expect("wear ", "berry_pie,bread,off,stone,wolf_pelt,wooden_sword");
    expect("wear off ", "all");
    expect("kit ", "charm,off,show,slot,weapons");
    expect("kit off ", "1,2");
    expect("kit off 1 w", "wolf_pelt,wooden_sword");
    expect("kit slot 2 ", "b,x,y");
    expect("kit slot 2 x 3 br", "bread");
    expect("smooth ", "");
    expect("paste 1 2 3 ", "");                      // [air] reads like [radius]: a value
    expect("replace st", "stone");
    expect("replace stone d", "dirt");
    expect("cast f", "firebolt,frost_nova");
    expect("flip ", "x,z");
    expect("dungeon ", "boss,map,portal,stair,tp");
    expect("crashtest ", "now");
    expect("mode s", "spectator,survival");
    expect("chest fill w", "wolf_pelt,wooden_sword");
    expect("chest fill bread st", "stone");          // <item>... : more than one
    expect("GIVE BR", "bread");                      // any case
    expect("nosuch ", "");
    check(run("give bread ").usage == USAGE.at("give"), "the usage line comes back for the hint");

    std::printf("What Tab fills in at once\n");
    check(completion::commonPrefix({ "spectator", "survival" }) == "s", "spectator, survival -> s");
    check(completion::commonPrefix({ "wooden_sword", "wooden_shield" }) == "wooden_s", "wooden_sword, wooden_shield -> wooden_s");

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
