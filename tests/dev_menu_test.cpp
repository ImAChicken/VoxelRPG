// Headless check: every item is on a dev menu page (game/DevMenuPages.h, drawn by ui/DevMenuScreen.h), and the food, fishing, spellbook and
// "Other" pages have what they should. Run from the repo root (it reads data/registry).
#include "game/DevMenuPages.h"
#include "voxel/VoxelRegistry.h"
#include "world/Decorations.h"
#include <map>
#include <cstdio>
#include <set>

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failures++;
}

int main() {
    if (!gRegistry.load("data/registry/blocks.toml") || !gItems.load(gRegistry, "data/registry/items.toml")) {
        std::printf("run from the repo root (needs data/registry)\n"); return 1;
    }
    decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    gItems.addDecor(*decor::current());
    fishing::gFish.load();

    std::set<uint16_t> shown;
    std::map<std::string, std::set<std::string>> page;
    for (const devmenu::ItemPage& p : devmenu::itemPages()) {
        const std::string& title = p.title; std::vector<uint16_t> ids = devmenu::itemsOn(p);
        std::printf("%-18s %zu items\n", title.c_str(), ids.size());
        for (uint16_t id : ids) { shown.insert(id); page[title].insert(gItems.get(id).name); }
    }
    int total = 0, missing = 0;
    for (const ItemDef& d : gItems.all()) {
        if (!d.valid()) continue;
        total++;
        if (!shown.count(d.id)) { missing++; std::printf("    not on a page: %s\n", d.name.c_str()); }
    }
    check(missing == 0, "every item (" + std::to_string(total) + ") is on a page");
    auto has = [&](const std::string& p, const std::string& item) { check(page[p].count(item) > 0, p + " has " + item); };
    has("Food & Drink", "bread"); has("Food & Drink", "hearty_stew"); has("Food & Drink", "roasted_wolf_meat"); has("Food & Drink", "beer");
    has("Fishing", "carp"); has("Fishing", "old_boot"); has("Fishing", "cut_bait"); has("Fishing", "can_lure");
    has("Spellbooks", "book_firebolt"); has("Spellbooks", "book_spectral_atv");
    has("Shields & Charms", "wooden_shield");
    has("Other", "wheat_seeds"); has("Other", "coin"); has("Other", "wolf_pelt");
    check(!page["Other"].count("bread") && !page["Other"].count("stone"), "Other has only what no other page shows");
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
