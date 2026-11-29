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
        check(gItems.get(gItems.find("bread")).food() && gItems.get(gItems.find("berry_pie")).foodBuff == "vigor", "bread is food; berry pie gives vigor");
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
        const ItemDef& pie = gItems.get(gItems.find("berry_pie"));
        foodEffects(hm, pie);
        check(hm.has(spell::Status::Regen) && hm.has(spell::Status::Vigor), "a berry pie heals over time and gives vigor");
        for (int i = 0; i < 60; i++) {
            for (Human::StatusOn& x : hm.statuses) { x.left -= 0.1f; if (x.kind == spell::Status::Regen) hm.health = std::min(Human::MAX_HEALTH, hm.health + x.amount * 0.1f); }
        }
        check(hm.health >= 40 + pie.foodHeal - 1, "and the health comes back (" + std::to_string((int)hm.health) + ")");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
