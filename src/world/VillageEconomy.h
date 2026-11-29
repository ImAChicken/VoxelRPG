#pragma once
// A village's daily work, "on paper" (2026-11-28; Eddie: "I just want the
// villagers to self organize for now like a factory... We also need
// bakeries for bread and pies and an inn that serves other foods").
//
// A village built by village2 (world/RoadVillageBuild.h) is registered
// here with its farms (plan ids), its storehouse's, bakery's and inn's
// chests (structure instance ids) and its homes. Each new day:
//   farms     tended (world/Farms.h): ripe plots harvested into the
//             storehouse, empty ones replanted with their last crop from
//             the storehouse's seeds, planted ones watered for the day
//   recipes   data/registry/village_economy.toml, each job's in order:
//             ingredients from the storehouse (then the job's own
//             building), what's made into the job's building, up to its
//             daily most and its keep
//   eating    each home eats from the bakery and the inn
// All in the buildings' chests (world/Chests.h), so it's what a player
// opening them finds. Nothing walks yet: villagers acting it out comes
// with road villages' villagers. Saved in economy.dat.
#include "Farms.h"
#include "Chests.h"
#include "StructureManager.h"
#include <toml++/toml.hpp>
#include <fstream>
#include <sstream>

namespace economy {

struct Recipe {
    std::string job, name;
    std::vector<std::pair<uint16_t, int>> takes, makes;
    int most = 1, keep = 24;
};

class Rules {
public:
    std::vector<Recipe> recipes;
    int perHome = 1;
    bool load(const std::string& path = "data/registry/village_economy.toml") {
        recipes.clear();
        toml::table t;
        try { t = toml::parse_file(path); }
        catch (const toml::parse_error& e) { std::printf("village_economy.toml: %s\n", e.what()); return false; }
        perHome = (int)t["eating"]["per_home"].value_or((int64_t)1);
        auto items = [](const toml::table* tb, std::vector<std::pair<uint16_t, int>>& out) {
            if (!tb) return;
            for (auto& [k, v] : *tb) {
                uint16_t id = gItems.find(std::string(k.str()));
                if (id) out.push_back({ id, (int)v.value_or((int64_t)1) });
                else std::printf("village_economy.toml: no item '%s'\n", std::string(k.str()).c_str());
            }
        };
        if (auto* arr = t["recipe"].as_array())
            for (auto& n : *arr) {
                auto* r = n.as_table();
                if (!r) continue;
                Recipe x;
                x.job = (*r)["job"].value_or(std::string());
                x.name = (*r)["name"].value_or(std::string());
                items((*r)["takes"].as_table(), x.takes);
                items((*r)["makes"].as_table(), x.makes);
                x.most = std::max(1, (int)(*r)["most"].value_or((int64_t)1));
                x.keep = std::max(1, (int)(*r)["keep"].value_or((int64_t)24));
                if (!x.makes.empty()) recipes.push_back(std::move(x));
            }
        return true;
    }
};
inline Rules gRules;

struct Village {
    std::string name;
    glm::ivec3 center{ 0 };
    std::vector<uint32_t> farms;                  // farm plan ids
    std::vector<uint32_t> store, bakery, inn;     // chest instance ids
    int homes = 0;
    int lastDay = -1;                             // the day it last worked
    // what it did the last day (for the console)
    int harvested = 0, replanted = 0, watered = 0, made = 0, eaten = 0;
};

class Economy {
public:
    std::vector<Village> villages;

    // ── The chests of a building, as one store ────────────
    struct Store {
        std::vector<Inventory*> boxes;
        int count(uint16_t id) const { int n = 0; for (const Inventory* b : boxes) n += b->count(id); return n; }
        bool take(uint16_t id, int n) {
            if (count(id) < n) return false;
            for (Inventory* b : boxes) { int k = std::min(n, b->count(id)); if (k > 0 && b->take(id, k)) n -= k; if (n <= 0) break; }
            return n <= 0;
        }
        int add(uint16_t id, int n) { for (Inventory* b : boxes) { n = b->add(id, n); if (n <= 0) return 0; } return n; }
        bool empty() const { return boxes.empty(); }
    };
    static Store storeOf(const std::vector<uint32_t>& ids, StructureManager& sm, ChestStore& chests) {
        Store s;
        for (uint32_t id : ids) {
            const StructureInstance* in = sm.get(id);
            const StructureType* t = in ? sm.typeOf(*in) : nullptr;
            if (!t || t->slots <= 0) continue;
            s.boxes.push_back(&chests.get(id, *t).read());
        }
        return s;
    }

    // ── A day's work ──────────────────────────────────────
    // Every village that hasn't worked today does (the farms' day must
    // already be counted: FarmStore::advanceTo)
    int work(int day, FarmStore& farms, PlanManager& plans, StructureManager& sm, ChestStore& chests) {
        int n = 0;
        for (Village& v : villages) if (v.lastDay < day) { workDay(v, day, farms, plans, sm, chests); n++; }
        return n;
    }
    void workDay(Village& v, int day, FarmStore& farms, PlanManager& plans, StructureManager& sm, ChestStore& chests) {
        v.lastDay = day;
        v.harvested = v.replanted = v.watered = v.made = v.eaten = 0;
        Store store = storeOf(v.store, sm, chests), bakery = storeOf(v.bakery, sm, chests), inn = storeOf(v.inn, sm, chests);
        // the farms
        for (uint32_t fid : v.farms) {
            const plan::Plan* fp = plans.get(fid);
            if (!fp) continue;
            plans.forEachPlot([&](glm::ivec3 corner, const plan::Plan& p, int) {
                if (p.id != fid) return;
                PlotState& s = farms.state(corner);
                if (const CropDef* c = gCrops.find(s.crop); c && c->ripe(s.grown)) {
                    farms.harvest(corner);
                    if (!store.empty()) { if (c->produce) store.add(c->produce, c->yield); if (c->seed && c->seedsBack) store.add(c->seed, c->seedsBack); }
                    v.harvested++;
                }
                if (s.crop.empty() && !s.last.empty()) {
                    const CropDef* c = gCrops.find(s.last);
                    if (c && c->seed && store.take(c->seed, 1)) { farms.plant(corner, c->id); v.replanted++; }
                }
                if (farms.water(corner)) v.watered++;
            });
        }
        // the jobs
        for (const Recipe& r : gRules.recipes) {
            Store* own = r.job == "baker" ? &bakery : r.job == "innkeeper" ? &inn : nullptr;
            if (!own || own->empty()) continue;           // (no such building in this village)
            for (int k = 0; k < r.most; k++) {
                bool full = false;
                for (auto& [id, n] : r.makes) if (own->count(id) + n > r.keep) full = true;
                if (full) break;
                bool have = true;
                for (auto& [id, n] : r.takes) if (store.count(id) + own->count(id) < n) have = false;
                if (!have) break;
                for (auto& [id, n] : r.takes) { int fromOwn = std::min(n, own->count(id)); if (fromOwn) own->take(id, fromOwn); if (n - fromOwn) store.take(id, n - fromOwn); }
                for (auto& [id, n] : r.makes) own->add(id, n);
                v.made++;
            }
        }
        // eating: bread first, then the inn's meals
        for (int h = 0; h < v.homes * gRules.perHome; h++) {
            bool ate = false;
            for (Store* s : { &bakery, &inn }) {
                for (const Recipe& r : gRules.recipes) {
                    if ((s == &bakery) != (r.job == "baker")) continue;
                    for (auto& [id, n] : r.makes) if (gItems.get(id).food() && s->take(id, 1)) { ate = true; break; }
                    if (ate) break;
                }
                if (ate) break;
            }
            if (ate) v.eaten++;
        }
    }

    // ── Saving (economy.dat) ──────────────────────────────
    void save(const std::string& path) const {
        std::ofstream o(path);
        auto list = [&](const char* k, const std::vector<uint32_t>& ids) { o << " " << k << " " << ids.size(); for (uint32_t i : ids) o << " " << i; };
        for (const Village& v : villages) {
            o << "village " << (v.name.empty() ? "-" : v.name) << " " << v.center.x << " " << v.center.y << " " << v.center.z << " " << v.homes << " " << v.lastDay;
            list("farms", v.farms); list("store", v.store); list("bakery", v.bakery); list("inn", v.inn);
            o << "\n";
        }
    }
    void load(const std::string& path) {
        villages.clear();
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream l(line);
            std::string t; l >> t;
            if (t != "village") continue;
            Village v;
            l >> v.name >> v.center.x >> v.center.y >> v.center.z >> v.homes >> v.lastDay;
            if (v.name == "-") v.name.clear();
            std::string k; size_t n;
            while (l >> k >> n) {
                std::vector<uint32_t>* to = k == "farms" ? &v.farms : k == "store" ? &v.store : k == "bakery" ? &v.bakery : k == "inn" ? &v.inn : nullptr;
                for (size_t i = 0; i < n; i++) { uint32_t id; l >> id; if (to) to->push_back(id); }
            }
            villages.push_back(std::move(v));
        }
    }
};

} // namespace economy
