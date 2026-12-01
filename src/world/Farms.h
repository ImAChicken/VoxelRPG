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
inline void addStatusOn(Human& h, spell::Status s, float time, float amount) {
    if (s == spell::Status::None || time <= 0.0f) return;
    for (Human::StatusOn& x : h.statuses)
        if (x.kind == s) { x.left = std::max(x.left, time); x.amount = std::max(x.amount, amount); return; }
    Human::StatusOn x; x.kind = s; x.left = time; x.amount = amount;
    h.statuses.push_back(x);
}
inline bool foodEffects(Human& h, const ItemDef& d, uint16_t id = 0, std::string* why = nullptr) {
    if (!d.food()) return false;
    if (d.meal()) {
        // a meal goes in a food slot (Human::eatFood)
        std::string no = h.eatFood(id, d.foodHealth, d.foodStamina, d.foodRegen, d.foodDuration);
        if (why) *why = no;
        if (!no.empty()) return false;
    }
    if (d.foodHeal > 0.0f) addStatusOn(h, spell::Status::Regen, d.foodTime, d.foodHeal / d.foodTime);
    if (!d.foodBuff.empty()) addStatusOn(h, spell::statusFrom(d.foodBuff), d.foodBuffTime, d.foodBuffAmount);
    return true;
}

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
    int advanceTo(int day) {
        if (day <= today) { today = std::max(today, day); return 0; }
        int grew = 0;
        for (auto& [k, s] : plots) {
            const CropDef* c = gCrops.find(s.crop);
            if (!c || c->ripe(s.grown)) continue;
            if (s.watered >= today && s.watered < day) { s.grown++; grew++; }
        }
        today = day;
        return grew;
    }

    // ── What a plot does when used ────────────────────────
    enum class Did { Nothing, Planted, Watered, Harvested, Told };
    struct Result { Did did = Did::Nothing; std::string say; };
    // `held`: the item in hand; `water`: the can's water (plots left)
    Result use(glm::ivec3 aimed, Inventory& inv, uint16_t held, int& water) {
        Result r;
        PlanManager::PlotHit h = plans.plotAt(aimed);
        if (!h.plan) return r;
        PlotState& s = state(h.corner);
        const CropDef* c = gCrops.find(s.crop);
        const ItemDef& hd = gItems.get(held);
        if (c && c->ripe(s.grown)) {
            // harvest: the produce, some seeds back
            int left = c->produce ? inv.add(c->produce, c->yield) : 0;
            if (c->seed && c->seedsBack > 0) left += inv.add(c->seed, c->seedsBack);
            s.last = s.crop; s.crop.clear(); s.grown = 0;
            r.did = Did::Harvested;
            r.say = "harvested " + std::to_string(c->yield) + " " + gItems.get(c->produce).displayName +
                    (left > 0 ? " (no room for some)" : "");
            return r;
        }
        if (!c) {
            if (const CropDef* sc = gCrops.bySeed(held)) {
                if (!inv.take(held, 1)) { r.did = Did::Told; r.say = "no " + hd.displayName + " left"; return r; }
                s.crop = sc->id; s.grown = 0;
                r.did = Did::Planted; r.say = "planted " + sc->name;
                return r;
            }
            r.did = Did::Told; r.say = "an empty plot: plant seeds in it";
            return r;
        }
        if (hd.waterCan > 0) {
            if (s.watered == today) { r.did = Did::Told; r.say = c->name + " is watered for today"; return r; }
            if (water <= 0) { r.did = Did::Told; r.say = "the can is empty: fill it at water or a well"; return r; }
            water--; s.watered = today;
            r.did = Did::Watered; r.say = "watered the " + c->name + " (" + std::to_string(water) + " left in the can)";
            return r;
        }
        r.did = Did::Told; r.say = status(s, *c);
        return r;
    }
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
    std::string describe(glm::ivec3 aimed, uint16_t held, int water) const {
        PlanManager::PlotHit h = plans.plotAt(aimed);
        if (!h.plan) return std::string();
        const PlotState* s = find(h.corner);
        const CropDef* c = s ? gCrops.find(s->crop) : nullptr;
        const ItemDef& hd = gItems.get(held);
        if (c && c->ripe(s->grown)) return c->name + ": ripe   {interact}: harvest";
        if (!c) {
            if (const CropDef* sc = gCrops.bySeed(held)) return "an empty plot   {interact}: plant " + sc->name;
            return "an empty plot (seeds in hand to plant)";
        }
        const bool wet = s->watered == today;
        std::string t = status(*s, *c) + (wet ? ", watered" : ", needs water");
        if (hd.waterCan > 0 && !wet) t += water > 0 ? "   {interact}: water" : "   (the can is empty)";
        return t;
    }

    // ── Drawing ───────────────────────────────────────────
    // Bring loaded plots' voxels in line with their state; forget plots
    // whose farm is gone (clearing what grew). Returns voxels changed.
    int sync() {
        const ChunkManager& w = editor.worldRef();
        const uint16_t dry = gRegistry.getIDByName("farmland"), wetB = gRegistry.getIDByName("farmland_wet");
        EditBatch b; b.source = EditSource::Command; b.label = "crop"; b.undoable = false;
        std::set<int64_t> live;
        plans.forEachPlot([&](glm::ivec3 corner, const plan::Plan&, int) {
            const int64_t k = key(corner);
            live.insert(k);
            if (!w.isLoaded(ChunkManager::chunkCoord(corner.x), ChunkManager::chunkCoord(corner.z))) { auto it = plots.find(k); if (it != plots.end()) it->second.drawn = false; return; }
            PlotState& s = plots[k];
            const CropDef* c = gCrops.find(s.crop);
            const int stage = c ? c->stageAt(s.grown) : -1;
            const bool wet = c && s.watered == today;
            if (s.drawn && s.shownCrop == s.crop && s.shownStage == stage && s.shownWet == wet) return;
            draw(w, b, corner, c, stage, wet, dry, wetB);
            s.drawn = true; s.shownCrop = s.crop; s.shownStage = stage; s.shownWet = wet;
        });
        for (auto it = plots.begin(); it != plots.end();) {
            if (live.count(it->first)) { ++it; continue; }
            const glm::ivec3 corner = unkey(it->first);
            if (w.isLoaded(ChunkManager::chunkCoord(corner.x), ChunkManager::chunkCoord(corner.z))) {
                clearCrop(w, b, corner);
                it = plots.erase(it);
            } else ++it;
        }
        const int n = (int)b.size();
        if (n) editor.submit(std::move(b));
        return n;
    }

    // ── Saving (farms.dat) ────────────────────────────────
    void save(const std::string& path) const {
        std::ofstream o(path);
        o << "day " << today << "\n";
        for (const auto& [k, s] : plots) {
            if (s.crop.empty() && s.last.empty() && s.watered < 0) continue;
            glm::ivec3 c = unkey(k);
            o << "plot " << c.x << " " << c.y << " " << c.z << " " << (s.crop.empty() ? "-" : s.crop) << " " << s.grown << " " << s.watered << " "
              << (s.last.empty() ? "-" : s.last) << "\n";
        }
    }
    void load(const std::string& path) {
        plots.clear(); today = 0;
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream l(line);
            std::string t; l >> t;
            if (t == "day") l >> today;
            else if (t == "plot") {
                glm::ivec3 c; PlotState s; std::string crop, last;
                if (!(l >> c.x >> c.y >> c.z >> crop >> s.grown >> s.watered >> last)) continue;
                s.crop = crop == "-" ? "" : crop; s.last = last == "-" ? "" : last;
                plots[key(c)] = s;
            }
        }
    }
    size_t size() const { return plots.size(); }

private:
    PlanManager& plans;
    WorldEditor& editor;
    std::map<int64_t, PlotState> plots;

    static glm::ivec3 unkey(int64_t k) {
        auto sx = [](int64_t v, int bits) { int64_t m = (int64_t)1 << (bits - 1); return (int)((v ^ m) - m); };
        return { sx((k >> 38) & 0x3ffffff, 26), sx(k & 0xfff, 12), sx((k >> 12) & 0x3ffffff, 26) };
    }
    void clearCrop(const ChunkManager& w, EditBatch& b, glm::ivec3 corner) {
        for (int z = 0; z < SOIL; z++) for (int x = 0; x < SOIL; x++)
            for (int y = corner.y + 1; y <= corner.y + 8; y++) {
                const glm::ivec3 p(corner.x + x, y, corner.z + z);
                if (gCrops.isCropBlock(w.typeAtVoxel(p.x, p.y, p.z))) b.set(p.x, p.y, p.z, BLOCK_AIR);
            }
    }
    void draw(const ChunkManager& w, EditBatch& b, glm::ivec3 corner, const CropDef* c, int stage, bool wet, uint16_t dry, uint16_t wetB) {
        // the soil: dark while it's wet (only where it's still farmland)
        for (int z = 0; z < SOIL; z++) for (int x = 0; x < SOIL; x++) {
            const glm::ivec3 p(corner.x + x, corner.y, corner.z + z);
            const uint16_t id = w.typeAtVoxel(p.x, p.y, p.z);
            if ((id == dry || id == wetB) && id != (wet ? wetB : dry)) b.set(p.x, p.y, p.z, wet ? wetB : dry);
        }
        clearCrop(w, b, corner);
        if (!c || stage < 0 || stage >= (int)c->stages.size()) return;
        // the plants: stacks of the stage's block on a grid in the soil
        const int sp = c->spacing, n = (SOIL - 1) / sp + 1, off = (SOIL - ((n - 1) * sp + 1)) / 2;
        const uint16_t blk = c->stages[(size_t)stage];
        const int h = c->heights[(size_t)stage];
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {
            const int x = corner.x + off + i * sp, z = corner.z + off + j * sp;
            for (int y = corner.y + 1; y <= corner.y + h; y++) {
                const uint16_t id = w.typeAtVoxel(x, y, z);
                if (id == BLOCK_AIR || gCrops.isCropBlock(id)) b.set(x, y, z, blk);
                else break;
            }
        }
    }
};
