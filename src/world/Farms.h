#pragma once
// Farms: what grows in the plots of the farms laid with the build
// hammer (plan::Farm in game/BuildPlan.h, PlanManager::addFarm /
// plotAt). Eddie, 2026-11-28: "The build hammer will designate a fenced
// area with interactive farm plots. Interact to plant seeds in a plot.
// This should not be done per voxel ... plots should need to be
// watered every day for plants to be able to progress in growth.
// Farmers should be able to water underwatered plots and harvest
// finished products and restart the next plant."
//
//   a plot      one grid cell of a farm (3 ft square): 7 x 7 soil with a
//               path voxel round it. Kept here by its soil's first corner
//               (a world voxel): its crop, the watered days it has grown,
//               the day it was last watered, the crop before (to replant)
//   interact    with seeds in hand on an empty plot: plant it; with the
//               watering can on a planted plot not watered today: water
//               it (at water or a well: fill the can); on a ripe plot:
//               harvest (the produce and some seeds back), the plot left
//               empty; otherwise it says how the plot is doing
//   days        each day (DayClock::day, at midnight) a planted plot that
//               was watered the day before grows one day; a dry day it
//               waits. Ripe after the crop's days (crops.toml)
//   drawn       the soil dark while it's wet (watered today); the crop's
//               stage block in stacks on a grid in the soil (crops.toml
//               spacing, heights). Drawn when its chunk is loaded and
//               whenever that changes (edits labelled "crop": not hand
//               edits to the plan). A plot whose farm is gone has its
//               crop cleared and is forgotten
//   saved       farms.dat (a line a plot), with the day last counted
//
// No graphics: the server runs it. Players act on it through
// WorldActions (WorldRequest::Op::Farm); farmers will too.
#include "../game/Crops.h"
#include "../game/Inventory.h"
#include "../entity/Human.h"
#include "../chunk/ChunkManager.h"
#include "PlanManager.h"
#include "WorldEditor.h"
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

// Eating (items.toml food = { heal, time, buff, amount, buff_time }):
// the health comes back over `time` s (a regen status), and the buff
// for its time. One status of a kind: the longer and stronger stays
void addStatusOn(Human& h, spell::Status s, float time, float amount);
bool foodEffects(Human& h, const ItemDef& d, uint16_t id = 0, std::string* why = nullptr);

struct PlotState {
    std::string crop;          // what's growing ("" empty)
    std::string last;          // what grew before (a farmer replants it)
    int grown = 0;             // watered days since planting
    int watered = -1;          // the day it was last watered
    // what its voxels show now
    bool drawn = false;
    std::string shownCrop;
    int shownStage = -1;
    bool shownWet = false;
};

class FarmStore {
public:
    static constexpr int SOIL = plan::GRID - 2;    // 7: a plot's soil, each way
    FarmStore(PlanManager& plans, WorldEditor& editor) : plans(plans), editor(editor) {}

    static int64_t key(glm::ivec3 c) { return ((int64_t)(c.x & 0x3ffffff) << 38) | ((int64_t)(c.z & 0x3ffffff) << 12) | (int64_t)(c.y & 0xfff); }
    PlotState& state(glm::ivec3 corner) { return plots[key(corner)]; }
    const PlotState* find(glm::ivec3 corner) const { auto it = plots.find(key(corner)); return it == plots.end() ? nullptr : &it->second; }
    int today = 0;             // the day it has counted up to

    // ── Days ──────────────────────────────────────────────
    // A plot watered on a day grows one day when the next comes (however
    // many days later that is: one watering, one day's growth)
    int advanceTo(int day);

    // ── What a plot does when used ────────────────────────
    enum class Did { Nothing, Planted, Watered, Harvested, Told };
    struct Result { Did did = Did::Nothing; std::string say; };
    // `held`: the item in hand; `water`: the can's water (plots left)
    Result use(glm::ivec3 aimed, Inventory& inv, uint16_t held, int& water);
    // A farmer's (or any helper's) hands, without an inventory: plant a
    // crop, water, harvest into a count
    bool plant(glm::ivec3 corner, const std::string& crop) { PlotState& s = state(corner); if (!s.crop.empty() || !gCrops.find(crop)) return false; s.crop = crop; s.grown = 0; return true; }
    bool water(glm::ivec3 corner) { PlotState& s = state(corner); if (s.crop.empty() || s.watered == today) return false; s.watered = today; return true; }
    int harvest(glm::ivec3 corner) {
        PlotState& s = state(corner); const CropDef* c = gCrops.find(s.crop);
        if (!c || !c->ripe(s.grown)) return 0;
        s.last = s.crop; s.crop.clear(); s.grown = 0;
        return c->yield;
    }

    static std::string status(const PlotState& s, const CropDef& c) {
        if (c.ripe(s.grown)) return c.name + ": ripe";
        return c.name + ": " + std::to_string(s.grown) + " of " + std::to_string(c.days) + " days";
    }
    // The aim text over a plot (`interact` is the key's token)
    std::string describe(glm::ivec3 aimed, uint16_t held, int water) const;

    // ── Drawing ───────────────────────────────────────────
    // Bring loaded plots' voxels in line with their state; forget plots
    // whose farm is gone (clearing what grew). Returns voxels changed.
    int sync();

    // ── Saving (farms.dat) ────────────────────────────────
    void save(const std::string& path) const;
    void load(const std::string& path);
    size_t size() const { return plots.size(); }

private:
    PlanManager& plans;
    WorldEditor& editor;
    std::map<int64_t, PlotState> plots;

    static glm::ivec3 unkey(int64_t k) {
        auto sx = [](int64_t v, int bits) { int64_t m = (int64_t)1 << (bits - 1); return (int)((v ^ m) - m); };
        return { sx((k >> 38) & 0x3ffffff, 26), sx(k & 0xfff, 12), sx((k >> 12) & 0x3ffffff, 26) };
    }
    void clearCrop(const ChunkManager& w, EditBatch& b, glm::ivec3 corner);
    void draw(const ChunkManager& w, EditBatch& b, glm::ivec3 corner, const CropDef* c, int stage, bool wet, uint16_t dry, uint16_t wetB);
};
