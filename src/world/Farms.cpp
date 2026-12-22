// Farms.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Farms.h"

auto addStatusOn(Human& h, spell::Status s, float time, float amount) -> void {
    if (s == spell::Status::None || time <= 0.0f) return;
    for (Human::StatusOn& x : h.statuses)
        if (x.kind == s) { x.left = std::max(x.left, time); x.amount = std::max(x.amount, amount); return; }
    Human::StatusOn x; x.kind = s; x.left = time; x.amount = amount;
    h.statuses.push_back(x);
}

auto foodEffects(Human& h, const ItemDef& d, uint16_t id, std::string* why) -> bool {
    if (!d.food()) return false;
    if (d.meal()) {
        // a meal goes in a food slot (Human::eatFood)
        std::string no = h.eatFood(id, d.foodHealth, d.foodStamina, d.foodRegen, d.foodDuration, d.foodStaminaRegen);
        if (why) *why = no;
        if (!no.empty()) return false;
    }
    if (d.foodHeal > 0.0f) addStatusOn(h, spell::Status::Regen, d.foodTime, d.foodHeal / d.foodTime);
    if (!d.foodBuff.empty()) addStatusOn(h, spell::statusFrom(d.foodBuff), d.foodBuffTime, d.foodBuffAmount);
    return true;
}

auto FarmStore::advanceTo(int day) -> int {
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

auto FarmStore::use(glm::ivec3 aimed, Inventory& inv, uint16_t held, int& water) -> Result {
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

auto FarmStore::describe(glm::ivec3 aimed, uint16_t held, int water) const -> std::string {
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

auto FarmStore::sync() -> int {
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

auto FarmStore::save(const std::string& path) const -> void {
        std::ofstream o(path);
        o << "day " << today << "\n";
        for (const auto& [k, s] : plots) {
            if (s.crop.empty() && s.last.empty() && s.watered < 0) continue;
            glm::ivec3 c = unkey(k);
            o << "plot " << c.x << " " << c.y << " " << c.z << " " << (s.crop.empty() ? "-" : s.crop) << " " << s.grown << " " << s.watered << " "
              << (s.last.empty() ? "-" : s.last) << "\n";
        }
    }

auto FarmStore::load(const std::string& path) -> void {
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

auto FarmStore::clearCrop(const ChunkManager& w, EditBatch& b, glm::ivec3 corner) -> void {
        for (int z = 0; z < SOIL; z++) for (int x = 0; x < SOIL; x++)
            for (int y = corner.y + 1; y <= corner.y + 8; y++) {
                const glm::ivec3 p(corner.x + x, y, corner.z + z);
                if (gCrops.isCropBlock(w.typeAtVoxel(p.x, p.y, p.z))) b.set(p.x, p.y, p.z, BLOCK_AIR);
            }
    }

auto FarmStore::draw(const ChunkManager& w, EditBatch& b, glm::ivec3 corner, const CropDef* c, int stage, bool wet, uint16_t dry, uint16_t wetB) -> void {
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
