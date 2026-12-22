// Headless checks for farms (game/Crops.h, world/Farms.h, plan::Farm):
// a farm laid by the build hammer's plan tool is fenced with a gate and
// its cells are plots; seeds planted by interacting grow one day for
// each day watered (and wait when dry); a ripe plot harvests its
// produce and some seeds; the crop and wet soil are drawn and redrawn;
// it all saves and loads; removing the farm clears what grew. Food
// heals and buffs. Run from the repo root.
#include "TestWorld.h"
#include "world/Farms.h"
#include "sim/SpellSystem.h"
#include "game/Cooking.h"
#include "game/Drinks.h"
#include "game/CombatKit.h"
#include "game/Kits.h"
#include <cstdio>

using namespace testworld;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (!gCrops.load()) { std::printf("crops.toml didn't load\n"); return 1; }

    std::printf("crops\n");
    {
        const CropDef* w = gCrops.find("wheat");
        check(gCrops.crops.size() == 5 && w, "five crops, wheat among them (" + std::to_string(gCrops.crops.size()) + ")");
        check(w && w->seed == gItems.find("wheat_seeds") && w->produce == gItems.find("wheat") && w->stages.size() == 4 && w->stages[0],
              "wheat's seeds, produce and stage blocks are found");
        check(w && w->stageAt(0) == 0 && w->stageAt(w->days) == 3 && w->stageAt(w->days - 1) < 3, "stages go sprout to ripe with the days");
        bool blocks = true;
        for (const CropDef& c : gCrops.crops) for (uint16_t b : c.stages) blocks = blocks && b && gRegistry.get(b).sprite && !gRegistry.get(b).isSolid();
        check(blocks, "every stage is a sprite block you walk through");
        check(gRegistry.getIDByName("farmland_wet") != 0, "wet farmland exists");
        check(gItems.get(gItems.find("watering_can")).waterCan > 0, "the watering can holds water");
        check(gItems.get(gItems.find("bread")).meal() && gItems.get(gItems.find("berry_pie")).meal() && gItems.get(gItems.find("carrot_soup")).meal() &&
              gItems.get(gItems.find("bread")).foodHealth < gItems.get(gItems.find("roasted_sardine")).foodHealth,
              "bread, pie and the village soups are weak meals (Eddie, 2026-12-04: less than a roasted sardine)");
    }

    std::printf("a farm\n");
    World w;
    WorldEditor editor(w.chunks);
    PlanManager plans(w.chunks, editor, nullptr);
    editor.onEdit = [&](glm::ivec3 p, uint16_t id, const std::string& label) { plans.noteEdit(p, id, label); };
    FarmStore farms(plans, editor);
    const uint16_t farmland = gRegistry.getIDByName("farmland"), wet = gRegistry.getIDByName("farmland_wet");
    // 3 x 2 cells at cell (10, 10), on the ground, gate south
    uint32_t id = plans.addFarm({ 10, 10 }, { 12, 11 }, GROUND, 2);
    editor.flush();
    const plan::Plan* p = plans.get(id);
    check(id && p && p->farms.size() == 1, "a farm is a plan");
    int plots = 0; plans.forEachPlot([&](glm::ivec3, const plan::Plan&, int) { plots++; });
    check(plots == 6, "3 x 2 cells are 6 plots (" + std::to_string(plots) + ")");
    const int x0 = 10 * plan::GRID, z0 = 10 * plan::GRID;
    check(w.chunks.typeAtVoxel(x0 + 4, GROUND - 1, z0 + 4) == farmland, "a plot's soil is farmland");
    check(w.chunks.typeAtVoxel(x0, GROUND - 1, z0 + 4) == gRegistry.getIDByName("dirt"), "a path voxel round it");
    check(w.chunks.typeAtVoxel(x0, GROUND, z0) != BLOCK_AIR, "a fence post at the corner");
    {   // the gate: open in the middle of the south side
        const int zs = z0 + 2 * plan::GRID - 1, mid = x0 + (3 * plan::GRID) / 2;
        check(w.chunks.typeAtVoxel(mid, GROUND + 2, zs) == BLOCK_AIR && w.chunks.typeAtVoxel(x0 + 2, GROUND + 2, zs) != BLOCK_AIR,
              "a gate gap in the south side, fence beside it");
        check(w.chunks.typeAtVoxel(mid, GROUND + 2, z0) != BLOCK_AIR, "no gap on the north side");
    }
    const glm::ivec3 aim(x0 + 13, GROUND - 1, z0 + 4);   // the second plot's soil
    PlanManager::PlotHit h = plans.plotAt(aim);
    check(h.plan && h.cell == glm::ivec2(1, 0), "aiming at soil finds its plot");
    check(!plans.plotAt({ x0 - 20, GROUND - 1, z0 }).plan, "outside the farm: no plot");

    std::printf("planting and growing\n");
    Inventory inv;
    const uint16_t seeds = gItems.find("wheat_seeds"), can = gItems.find("watering_can"), wheat = gItems.find("wheat");
    inv.add(seeds, 5); inv.add(can, 1);
    int water = 0;
    FarmStore::Result r = farms.use(aim, inv, 0, water);
    check(r.did == FarmStore::Did::Told, "empty hands on an empty plot: told to plant");
    r = farms.use(aim, inv, seeds, water);
    check(r.did == FarmStore::Did::Planted && inv.count(seeds) == 4, "seeds in hand: planted, one seed used");
    r = farms.use(aim, inv, seeds, water);
    check(r.did != FarmStore::Did::Planted && inv.count(seeds) == 4, "a planted plot isn't planted again");
    farms.sync(); editor.flush();
    const glm::ivec3 c = h.corner;
    const CropDef& wd = *gCrops.find("wheat");
    auto plantAt = [&](int k) { return w.chunks.typeAtVoxel(c.x + 0, c.y + 1, c.z + 0) == wd.stages[(size_t)k]; };
    check(plantAt(0), "the sprout is drawn in the soil");
    r = farms.use(aim, inv, can, water);
    check(r.did == FarmStore::Did::Told && r.say.find("empty") != std::string::npos, "an empty can won't water");
    water = 8;
    r = farms.use(aim, inv, can, water);
    check(r.did == FarmStore::Did::Watered && water == 7, "a full can waters it, one plot's water used");
    r = farms.use(aim, inv, can, water);
    check(r.did == FarmStore::Did::Told && water == 7, "once a day is enough");
    farms.sync(); editor.flush();
    check(w.chunks.typeAtVoxel(c.x + 3, c.y, c.z + 3) == wet, "watered soil is dark");
    // days: watered → grows; dry → waits
    farms.advanceTo(1);
    check(farms.find(c)->grown == 1, "the next day it has grown a day");
    farms.sync(); editor.flush();
    check(w.chunks.typeAtVoxel(c.x + 3, c.y, c.z + 3) == farmland, "a new day: the soil has dried");
    farms.advanceTo(2);
    check(farms.find(c)->grown == 1, "a dry day: it waits");
    farms.advanceTo(5);
    check(farms.find(c)->grown == 1, "dry days in a row: still waiting");
    for (int d = 5; d < 30 && !wd.ripe(farms.find(c)->grown); d++) { farms.use(aim, inv, can, water = 8); farms.advanceTo(d + 1); }
    check(wd.ripe(farms.find(c)->grown), "watered every day it ripens (" + std::to_string(farms.find(c)->grown) + " days)");
    farms.sync(); editor.flush();
    check(plantAt(3) && w.chunks.typeAtVoxel(c.x, c.y + wd.heights[3], c.z) == wd.stages[3], "ripe wheat is drawn, as tall as its stage");
    r = farms.use(aim, inv, 0, water);
    check(r.did == FarmStore::Did::Harvested && inv.count(wheat) == wd.yield && inv.count(seeds) == 4 + wd.seedsBack,
          "harvested: the wheat and seeds back (" + std::to_string(inv.count(wheat)) + " wheat)");
    check(farms.find(c)->crop.empty() && farms.find(c)->last == "wheat", "the plot is empty, it remembers the wheat");
    farms.sync(); editor.flush();
    check(w.chunks.typeAtVoxel(c.x, c.y + 1, c.z) == BLOCK_AIR, "what grew is gone");
    check(farms.plant(c, "carrot") && farms.water(c) && !farms.water(c), "a farmer's hands: plant and water (once a day)");

    std::printf("saving\n");
    {
        farms.save("/tmp/farm_test_farms.dat");
        FarmStore again(plans, editor);
        again.load("/tmp/farm_test_farms.dat");
        check(again.today == farms.today && again.find(c) && again.find(c)->crop == "carrot" && again.find(c)->last == "wheat",
              "a farm's plots save and load");
    }

    std::printf("the farm in the plan\n");
    {
        check(plans.overrideCount(id) == 0, "what grows isn't counted as hand edits to the plan");
        farms.sync(); editor.flush();
        check(w.chunks.typeAtVoxel(c.x, c.y + 1, c.z) != BLOCK_AIR, "carrots drawn");
        plans.removeAt(glm::vec3(aim) + glm::vec3(0.5f, 1.5f, 0.5f));
        editor.flush();
        farms.sync(); editor.flush();
        int plotsLeft = 0; plans.forEachPlot([&](glm::ivec3, const plan::Plan&, int) { plotsLeft++; });
        check(plotsLeft == 0 && farms.size() == 0, "the Remove tool takes the farm away and its plots are forgotten");
        check(w.chunks.typeAtVoxel(c.x, c.y + 1, c.z) == BLOCK_AIR && w.chunks.typeAtVoxel(x0, GROUND, z0) == BLOCK_AIR,
              "its crops and fence are gone");
    }

    std::printf("food\n");
    {
        Human hm; hm.health = 40;
        const ItemDef& carrot = gItems.get(gItems.find("carrot"));
        foodEffects(hm, carrot);
        check(hm.has(spell::Status::Regen), "a raw carrot heals over time (a snack)");
        for (int i = 0; i < 60; i++) {
            for (Human::StatusOn& x : hm.statuses) { x.left -= 0.1f; if (x.kind == spell::Status::Regen) hm.health = std::min(Human::MAX_HEALTH, hm.health + x.amount * 0.1f); }
        }
        check(hm.health >= 40 + carrot.foodHeal - 1, "and the health comes back (" + std::to_string((int)hm.health) + ")");
        Human h2;
        const ItemDef& pie = gItems.get(gItems.find("berry_pie"));
        foodEffects(h2, pie);
        check(h2.maxHealth > Human::MAX_HEALTH, "a berry pie takes a food slot: more max health while it lasts");
    }

    std::printf("the cooking pot (game/Cooking.h, recipes.toml)\n");
    {
        check(cooking::gRecipes.load() && cooking::gRecipes.at("pot").size() == 5, "five pot recipes: broth, simple fish stew, fish & vegetable stew, hearty stew, serpent stew");
        const cooking::Recipe* broth = cooking::gRecipes.find("broth");
        const cooking::Recipe* simple = cooking::gRecipes.find("simple_fish_stew");
        const cooking::Recipe* veg = cooking::gRecipes.find("fish_vegetable_stew");
        const cooking::Recipe* hearty = cooking::gRecipes.find("hearty_stew");
        const uint16_t SARDINE = gItems.find("sardine"), TUNA = gItems.find("tuna"), SEAWEED = gItems.find("seaweed"), CARROT = gItems.find("carrot"),
                       BROTH = gItems.find("broth"), BEER = gItems.find("beer"), CAN = gItems.find("empty_can");
        check(broth && simple && veg && hearty && BROTH && BEER && CAN, "their items are there");
        check(gItems.get(SARDINE).cookAs == "fish" && gItems.get(CARROT).cookAs == "vegetable" && gItems.get(SEAWEED).cookAs == "seaweed",
              "fish, vegetables and seaweed say what they cook as");
        int raw = 0, tagged = 0;
        for (const ItemDef& d : gItems.all())    // (the raw fish: not wolf meat, which roasts too)
            if (d.id && !d.roastsTo.empty() && d.roastsTo.find("wolf") == std::string::npos) { raw++; tagged += d.cookAs == "fish"; }
        check(raw > 10 && tagged == raw, "every raw fish cooks as a fish (" + std::to_string(tagged) + " of " + std::to_string(raw) + ")");
        // broth is better than most roasted fish, and the stews better than broth
        const ItemDef& b = gItems.get(BROTH);
        int beaten = 0, roasted = 0;
        for (const ItemDef& d : gItems.all()) if (d.meal() && d.name.rfind("roasted_", 0) == 0) { roasted++; beaten += b.foodHealth > d.foodHealth; }
        check(b.meal() && beaten * 2 > roasted, "broth beats most roasted fish (" + std::to_string(beaten) + " of " + std::to_string(roasted) + ")");
        check(gItems.get(gItems.find("hearty_stew")).foodHealth > gItems.get(gItems.find("simple_fish_stew")).foodHealth &&
              gItems.get(gItems.find("simple_fish_stew")).foodHealth > b.foodHealth, "the stews beat broth, hearty stew the best");

        {   // the sea serpent's stew (Eddie, 2026-12-21: "a stamina increase and a passive stamina regen")
            const uint16_t MEAT = gItems.find("serpent_meat"), HEAD = gItems.find("serpent_head"), STEW = gItems.find("serpent_stew");
            const cooking::Recipe* r = cooking::gRecipes.find("serpent_stew");
            const ItemDef& d = gItems.get(STEW);
            check(MEAT && HEAD && STEW && r && gItems.get(MEAT).rarity == "legendary" && gItems.get(HEAD).rarity == "legendary", "serpent meat and head are legendary, and there's a stew of them");
            Inventory pot; pot.add(MEAT, 20);
            check(r && cooking::howMany(pot, *r) == 0, "  the meat alone won't do");
            pot.add(HEAD, 1);
            check(r && cooking::cook(pot, *r, 1) == 1 && pot.count(MEAT) == 0 && pot.count(HEAD) == 0 && pot.count(STEW) == 10, "  one serpent's 20 meat and head: ten bowls");
            Human h; std::string why;
            const bool ate = foodEffects(h, d, STEW, &why);
            check(ate && h.maxStamina == combat::MAX_STAMINA + d.foodStamina, "  a bowl: " + std::to_string((int)h.maxStamina) + " stamina");
            h.stamina = 20.0f; h.staminaWait = 5.0f;                     // (just swung: nothing comes back on its own)
            for (int i = 0; i < 120; i++) { combat::regainStamina(h, 1.0f / 60.0f); h.tickFood(1.0f / 60.0f); }
            check(std::fabs(h.stamina - (20.0f + 2.0f * d.foodStaminaRegen)) < 0.2f, "  and stamina back all the while, even right after a swing (" + std::to_string(h.stamina) + " after 2 s)");
        }

        Inventory inv;
        std::string note;
        check(cooking::howMany(inv, *broth) == 0 && !cooking::cook(inv, *broth, 1, &note) && note.find("needs any fish") != std::string::npos,
              "nothing carried: no broth, and it says what it needs (" + note + ")");
        inv.add(SEAWEED, 2);
        check(cooking::cook(inv, *broth, 5, &note) == 2 && inv.count(BROTH) == 2 && inv.count(SEAWEED) == 0, "broth from seaweed alone (2 seaweed: 2 broth)");
        inv.add(TUNA, 1); inv.add(SARDINE, 3);
        std::vector<std::pair<uint16_t, int>> take;
        cooking::plan(inv, *simple, take);
        bool cheap = take.size() == 2;
        for (auto& [id, n] : take) cheap = cheap && (id == BROTH ? n == 1 : id == SARDINE && n == 2);
        check(cheap, "a simple fish stew takes a broth and the two cheapest fish (sardines, not the tuna)");
        check(cooking::cook(inv, *simple, 1) == 1 && inv.count(gItems.find("simple_fish_stew")) == 1 && inv.count(TUNA) == 1 && inv.count(SARDINE) == 1,
              "  and makes one");
        check(cooking::howMany(inv, *veg) == 0, "fish & vegetable stew needs a vegetable");
        inv.add(CARROT, 1);
        check(cooking::cook(inv, *veg, 1) == 1 && inv.count(CARROT) == 0 && inv.count(BROTH) == 0, "  with a carrot it's made (broth, a fish, the carrot)");
        inv.add(BROTH, 1); inv.add(BEER, 1); inv.add(SARDINE, 2);
        check(cooking::cook(inv, *hearty, 1) == 1 && inv.count(BEER) == 0 && inv.count(CAN) == 1 && inv.count(gItems.find("hearty_stew")) == 1,
              "hearty stew: beer, broth and two fish; the beer's can comes back");
        gStructures.load("data/registry/structures.toml");
        bool atPot = false;
        if (uint16_t t = gStructures.find("cooking_pot")) if (const StructureType* st = gStructures.get(t)) atPot = st->station == "pot" && st->hasTag("light");
        check(atPot, "the cooking pot is a station (pot) with its own fire");
    }

    std::printf("drinks (game/Drinks.h)\n");
    {
        const uint16_t BEER = gItems.find("beer"), SODA = gItems.find("soda"), ENERGY = gItems.find("energy_drink"), CAN = gItems.find("empty_can");
        check(gItems.get(BEER).maxStack == 6 && gItems.get(SODA).maxStack == 6 && gItems.get(ENERGY).maxStack == 6, "six to a slot (a six-pack)");
        check(gItems.get(BEER).drinkStamina == 1.0f && gItems.get(SODA).drinkHealth == 0.5f && gItems.get(ENERGY).drinkHealth == 0.5f &&
              gItems.get(ENERGY).drinkStamina == 0.5f && !gItems.get(BEER).meal(), "beer all stamina, soda half health, an energy drink half of each; not meals");
        check(CombatKit::fitsAbility(BEER) && CombatKit::fitsAbility(CAN), "drinks and cans go in the ability slots");
        Human hm; hm.health = 10; hm.stamina = 0;
        Inventory inv; inv.add(SODA, 1);
        check(drinks::gulp(hm, inv, SODA) && std::fabs(hm.health - (10 + 0.5f * hm.maxHealth)) < 0.01f && hm.stamina == 0 && inv.count(SODA) == 0 && inv.count(CAN) == 1,
              "a soda: half your health back, and its can in the pack");
        {
            Human he; he.health = 10; he.stamina = 0; he.mana = 0;
            Inventory ie; ie.add(ENERGY, 1);
            check(drinks::gulp(he, ie, ENERGY) && std::fabs(he.mana - 0.5f * he.maxMana) < 0.01f && std::fabs(he.stamina - 0.5f * he.maxStamina) < 0.01f,
                  "an energy drink: half your health, stamina and mana back");
        }
        // a new starter player: the six-packs in X
        Kits kits; kits.load("data/registry/kits.toml");
        Inventory start; Kits::give(start, kits.playerFor(true), true);
        CombatKit k; k.tidy(start);
        check(start.count(BEER) == 6 && start.count(SODA) == 6 && start.count(ENERGY) == 6, "the Starter Island kit has a six-pack of each");
        check(k.sets[0].slots[0][0] == BEER && k.sets[0].slots[0][1] == SODA && k.sets[0].slots[0][2] == ENERGY && k.sets[1].slots[0][0] == BEER,
              "  in the X slots of both loadouts");
        check(gItems.get(k.sets[0].slots[1][0]).is(IC_SPELL), "  the spells move to Y");
    }

    std::printf("drinking in a fight, and throwing the can\n");
    {
        World w2;
        Woodcutting wood; GroundItems ground; wood.ground = &ground;
        w2.sim.attachWorld(&w2.physics, &wood, &ground);
        Player& p = w2.player(glm::vec3(100.5f, (float)GROUND, 100.5f));
        const uint16_t BEER = gItems.find("beer"), CAN = gItems.find("empty_can");
        p.inventory.add(BEER, 6);
        w2.run(0.5f);
        p.stamina = 5.0f;
        HumanIntent in; in.useItem = BEER;
        w2.sim.setIntent(p.uuid, in);
        w2.run(0.2f);
        check(p.attack.active() && p.inventory.count(BEER) == 6, "a beer drunk: the gulp hasn't come yet, none used");
        w2.run(1.0f);
        check(p.inventory.count(BEER) == 5 && p.inventory.count(CAN) == 1 && p.stamina > p.maxStamina - 2.0f,
              "  at the gulp: stamina full, one used, an Empty Can in the pack (" + std::to_string((int)p.stamina) + ")");
        p.stamina = 5.0f;
        w2.sim.setIntent(p.uuid, in);
        w2.run(0.2f);
        p.attack = AttackState();                                  // hit out of it
        w2.run(1.0f);
        check(p.inventory.count(BEER) == 5 && p.stamina < p.maxStamina - 2.0f, "hit before the gulp: no stamina back, the beer kept");
        // the can, thrown: it leaves the pack, flies, and lands as a pickup
        p.facing = glm::vec3(1, 0, 0);
        HumanIntent th; th.useItem = CAN;
        w2.sim.setIntent(p.uuid, th);
        bool flew = false;
        for (int i = 0; i < 60; i++) { w2.run(1.0f / 60.0f); for (auto& s : w2.sim.projectiles()) flew = flew || s.drop == CAN; }
        check(flew && p.inventory.count(CAN) == 0, "a thrown can leaves the pack and flies");
        w2.run(1.5f);
        bool landed = false; glm::vec3 at(0);
        for (const auto& d : ground.all()) if (d.item == CAN) { landed = true; at = d.pos; }
        check(landed && glm::length(glm::vec2(at.x - p.position.x, at.z - p.position.z)) > 10.0f,
              "  and lands on the ground away off (" + std::to_string((int)glm::length(glm::vec2(at.x - p.position.x, at.z - p.position.z))) + " voxels)");
        p.position = glm::vec3(at.x, (float)GROUND, at.z);
        w2.run(1.5f);
        check(p.inventory.count(CAN) == 1, "  walk over it: picked back up");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
