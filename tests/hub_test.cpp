// The economy hub: the Caribbean island kept behind the starter gate (world/Realm.h, portals.toml
// persistent = true), its shops' counters (structures.toml shop_counter_{m}, each building's
// `fittings`, GameSession::tickVillages) and what each shop buys (traders.toml, game/Trade.h kindOf).
// (Claude, 2026-12-20, for Eddie: "I'm thinking about making this our main economy hub")
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "world/Realm.h"
#include "game/Trade.h"
#include "game/ShopRequest.h"
#include "game/Cooking.h"
#include "game/CraftRequest.h"
#include "npc/Pathfinder.h"
#include "npc/Routine.h"
#include <set>
#include "game/Crops.h"
#include "game/Palettes.h"
#include "game/Portals.h"
#include "worldgen/CaribbeanGenerator.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>

using namespace testworld;
namespace fs = std::filesystem;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    if (decor::current()->defs.empty()) decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");
    gStructures.load("data/registry/structures.toml");
    gStructures.addDecorTrees(*decor::current());
    gBlueprints.load(); gBuildPalettes.load();
    gCrops.load();
    fishing::gFish.load();
    trade::gTraders.load();
    realm::gDungeonKinds.load();
    std::error_code ec;

    std::printf("what each shop buys\n");
    auto trader = [](const char* id) { return trade::gTraders.find(id); };
    auto item = [](const char* n) -> const ItemDef& { return gItems.get(gItems.find(n)); };
    struct Want { const char* shop; const char* item; bool takes; };
    const Want wants[] = {
        { "general", "iron_sword", true }, { "general", "perch", true }, { "general", "wolf_pelt", true },
        { "smith", "iron_sword", true }, { "smith", "chainmail", true }, { "smith", "wooden_shield", true }, { "smith", "wolf_pelt", true },
        { "smith", "perch", false }, { "smith", "book_firebolt", false }, { "smith", "iron_axe", false },
        { "tackle", "perch", true }, { "tackle", "old_boot", true }, { "tackle", "iron_sword", false },
        { "cafe", "carrot", true }, { "cafe", "wheat_seeds", true }, { "cafe", "bread", true }, { "cafe", "perch", false }, { "cafe", "wolf_pelt", false },
        { "spells", "book_firebolt", true }, { "spells", "iron_sword", false },
        { "bar", "beer", false },
        { "soup", "serpent_stew", true }, { "soup", "perch", false }, { "soup", "iron_sword", false },
    };
    bool all = true;
    for (const Want& w : wants) {
        const trade::Trader* t = trader(w.shop);
        const bool got = t && t->takes(item(w.item));
        if (got != w.takes) { all = false; std::printf("    the %s %s %s\n", w.shop, got ? "takes" : "won't take", w.item); }
    }
    check(all, "each shop takes its own trade's goods (" + std::to_string(std::size(wants)) + " asked)");
    {
        const trade::Trader* g = trader("general"); const trade::Trader* s = trader("smith");
        const ItemDef& sword = item("iron_sword");
        check(g && s && g->payFor(sword) * 2 <= s->payFor(sword), "  the general store pays half what the smith does (" +
              std::to_string(g ? g->payFor(sword) : 0) + " to " + std::to_string(s ? s->payFor(sword) : 0) + ")");
    }
    {
        // rewards stay rewards: nothing a boss, the King or the far island's course gives is for sale
        std::vector<std::string> prizes = { "storm_warhammer", "inferno_blade", "book_call_mushnubs" };
        for (const auto& k : realm::gDungeonKinds.all()) for (const auto& p : k.coursePrizes) prizes.push_back(p);
        std::string sold;
        for (const char* id : { "general", "tackle", "cafe", "bar", "smith", "spells", "soup" })
            if (const trade::Trader* t = trader(id))
                for (const auto& o : t->stock)
                    for (const auto& p : prizes) if (o.item == gItems.find(p)) sold += std::string(" ") + id + ":" + p;
        check(sold.empty(), "  no prize is sold" + sold);
    }
    {
        // no money from nothing: buying what a pot needs and selling what it makes never pays, whichever shops you use
        check(cooking::gRecipes.load(), "the pot's recipes");
        const char* shops[] = { "general", "tackle", "cafe", "bar", "smith", "spells", "soup" };
        std::map<uint16_t, int> cost;                       // (the least one costs, bought or cooked)
        for (const char* id : shops) if (const trade::Trader* t = trader(id))
            for (const auto& o : t->stock) { auto it = cost.find(o.item); if (it == cost.end() || o.price < it->second) cost[o.item] = o.price; }
        auto best = [&](uint16_t i) { int b = 0; for (const char* id : shops) if (const trade::Trader* t = trader(id)) b = std::max(b, t->payFor(gItems.get(i))); return b; };
        std::string pays, said; int priced = 0;
        for (int pass = 0; pass < 3; pass++) for (const cooking::Recipe* r : cooking::gRecipes.at("pot")) {
            int sum = 0; bool all = true;
            for (const auto& in : r->takes) {
                int least = 1 << 20;
                for (const auto& [i, c] : cost) if (in.takes(gItems.get(i))) least = std::min(least, c - (gItems.get(i).leaves.empty() ? 0 : best(gItems.find(gItems.get(i).leaves))));
                if (least == 1 << 20) all = false; else sum += least * in.count;
            }
            if (!all) continue;                             // (something in it can't be bought: the serpent's)
            const int each = (sum + r->count - 1) / r->count;
            if (auto it = cost.find(r->makes); it == cost.end() || each < it->second) cost[r->makes] = each;
            if (pass < 2) continue;
            priced++; said += " " + r->id + " " + std::to_string(sum) + " for " + std::to_string(best(r->makes) * r->count);
            if (best(r->makes) * r->count > sum) pays += " " + r->id;
        }
        check(priced == 4 && pays.empty(), "  cooking bought food to sell it never pays:" + said + (pays.empty() ? "" : "; these do:" + pays));
    }

    std::printf("the counters\n");
    {
        std::string bad;
        int counters = 0;
        for (const char* id : { "general", "tackle", "cafe", "bar", "smith", "spells", "soup" }) {
            const StructureType* t = gStructures.get(gStructures.find(std::string("shop_counter_") + id));
            if (!t) { bad += std::string(" no shop_counter_") + id; continue; }
            counters++;
            if (t->station != "trade" || t->trader != id || !trader(id)) bad += std::string(" ") + id + " opens '" + t->trader + "'";
        }
        check(bad.empty() && counters == 7, "one counter piece per shop, each opening its own trader (" + std::to_string(counters) + ")" + bad);
        int fitted = 0; std::string missing;
        for (const char* b : { "coast_inn", "coast_ice", "coast_fish", "coast_cafe", "coast_store", "coast_repairs", "coast_bar", "coast_soup" }) {
            const StructureType* t = gStructures.get(gStructures.find(b));
            if (!t || t->fittings.empty()) { missing += std::string(" ") + b; continue; }
            for (const auto& f : t->fittings) { if (!gStructures.find(f.piece)) missing += " " + f.piece; else fitted++; }
        }
        check(missing.empty() && fitted == 9, "every shop building has its counter (" + std::to_string(fitted) + ")" + missing);
    }

    std::printf("built on a new island\n");
    {
        const std::string NAME = "_hub_test";
        fs::remove_all("saves/" + NAME, ec);
        GameSession s;
        check(s.beginNew(NAME, 7, GameMode::Survival, WorldType::Caribbean, 0, -1, TerrainStyle::NoErosion, WorldGenParams(), FlatOptions(), false), "  a Caribbean world (seed 7)");
        s.buildGenerator(); s.attach(); s.sim.roaming.enabled = false;
        std::vector<glm::vec3> lots;
        std::map<std::string, glm::ivec2> where;
        for (const auto& l : s.gen->villageSites())
            if (const StructureType* t = gStructures.get(gStructures.find(l.name)); t && (!t->fittings.empty() || CaribbeanGenerator::lodging(l.name))) {
                lots.push_back(glm::vec3((float)l.at.x, 164.0f, (float)l.at.y));
                where[l.name] = l.at;
            }
        ChunkKeeper keeper(*s.world, s.chunkSource());
        keeper.loadNow(lots);
        for (int i = 0; i < 3; i++) s.tickVillages(lots);
        if (std::getenv("HUB_WHY")) {               // (what's in a counter's way)
            const glm::ivec2 at = where["coast_store"];
            const int base = dynamic_cast<const CaribbeanGenerator&>(*s.gen).baseY(at);
            std::map<std::string, int> in;
            for (int y = 1; y < 11; y++) for (int z = 6; z < 12; z++) for (int x = 12; x < 28; x++) {
                const uint16_t b = s.world->typeAtVoxel(at.x + x, base + y, at.y + z);
                if (b != BLOCK_AIR) in[gRegistry.get(b).name + " y" + std::to_string(y)]++;
            }
            for (const auto& [n, c] : in) std::printf("    %s %d\n", n.c_str(), c);
        }
        // every counter, inside its own building
        std::map<std::string, int> found;
        std::string outside;
        s.structs->forEachInstance([&](const StructureInstance& si) {
            const StructureType* t = gStructures.get(si.type);
            if (!t || t->kind != StructureKind::Station || (t->station != "trade" && t->station != "bank")) return;
            const std::string key = t->station == "bank" ? std::string("bank") : t->trader;
            found[key]++;
            bool in = false;
            for (const auto& [b, at] : where) {
                const StructureType* bt = gStructures.get(gStructures.find(b));
                const glm::ivec3 size = bt->shape(0, 0).size;
                if (si.origin.x >= at.x && si.origin.x < at.x + size.x && si.origin.z >= at.y && si.origin.z < at.y + size.z) in = true;
            }
            if (!in) outside += " " + key;
        });
        std::string got;
        for (const auto& [k, n] : found) got += " " + k + (n > 1 ? " x" + std::to_string(n) : "");
        bool each = found.size() == 8;
        for (const char* k : { "general", "tackle", "cafe", "bar", "smith", "spells", "soup", "bank" }) each = each && found[k] >= 1;
        check(each, "  the seven shops and the bank are open:" + got);
        std::map<std::string,EntityId> staff;
        std::set<uint32_t> rooms;
        int count=0;
        for(auto& n:s.sim.npcs().all()) if(n->typeId.find("vendor_")==0) {
            staff[n->typeId]=n->uuid; count++;
            using Day=npcstates::Routine;
            check(n->life.on && n->life.bed.lie && n->life.bed.door && rooms.insert(n->life.bed.door).second &&
                  n->life.work.spot==n->home && n->life.haunts.size()==2,n->typeId+" private room and shift");
            if(n->typeId=="vendor_bar") check(Day::doingAt(*n,1,false)==Day::Doing::Work &&
                Day::doingAt(*n,3,false)==Day::Doing::Sleep && Day::doingAt(*n,12,false)==Day::Doing::Out,"overnight shift");
            check(n->appearance.isAvatar(),n->typeId+" uses a creator avatar");
            check(n->type && n->type->trader.empty() && villagers::standable(*s.world,int(n->home.x),int(n->home.y),int(n->home.z)),n->typeId+" has a clear post and no trade menu");
        }
        check(count==8 && staff.size()==8,"eight distinct attendants after repeated ticks: "+std::to_string(count));
        std::vector<uint32_t> doors;
        s.structs->forEachInstance([&](const StructureInstance& si){
            if(s.structs->typeOf(si)->kind==StructureKind::Door) doors.push_back(si.id);
        });
        check(doors.size()==54,"four shops and fifty lodging doors: "+std::to_string(doors.size()));
        nav::Pathfinder walk(*s.physics);
        for(auto id:doors) {
            auto* door=s.structs->get(id);
            auto why=s.structs->toggleDoor(*door,EditSource::Script,[](glm::ivec3){return false;});
            auto p=door->origin;
            bool clear=why.empty();
            auto* parent=s.structs->get(door->support);
            bool shop=parent && !s.structs->typeOf(*parent)->fittings.empty();
            if(shop) {
                const auto& fit=s.structs->typeOf(*parent)->fittings.front();
                auto dim=gStructures.get(gStructures.find(fit.piece))->shape(0,0).size;
                auto goal=parent->origin+fit.at+glm::ivec3(dim.x/2,0,dim.z+3);
                clear &= walk.find(glm::vec3(p)+glm::vec3(5,-1,12),glm::vec3(goal)).reached;
            } else for(int z=-3;z<=9;z++) clear &= villagers::standable(*s.world,p.x+5,p.y,p.z+z);
            if(shop && why.empty()) {
                // Check the old canopy in the hinge sweep separately after closing.
                auto block=[&](uint16_t mat) {
                    EditBatch batch;
                    batch.set(p.x,p.y+19,p.z+8,mat);
                    s.editor->apply(std::move(batch));
                };
                auto toggle=[&](){return s.structs->toggleDoor(*door,EditSource::Script,[](glm::ivec3){return false;});};
                check(toggle().empty(),"close before legacy check");
                block(BLOCK_STONE);
                check(!toggle().empty(),"a solid obstruction still blocks the door");
                auto name=s.structs->typeOf(*parent)->name;
                block(gRegistry.getIDByName(name=="coast_inn"?"canopy_white":name=="coast_repairs"?"canopy_cyan":"canopy_rose"));
                check(toggle().empty(),"legacy canopy clears the hinge");
            }
            if(!clear) std::printf("blocked %d,%d,%d %s\n",p.x,p.y,p.z,why.c_str());
            if(why.empty()) clear &= s.structs->toggleDoor(*door,EditSource::Script,[](glm::ivec3){return false;}).empty();
            check(clear,"entrance opens, has a walkable lane and closes");
        }
        for(const auto& [name,at]:where) {
            auto* type=gStructures.get(gStructures.find(name));
            if(type->fittings.empty()) continue;
            const auto& fit=type->fittings.front();
            auto* counter=gStructures.get(gStructures.find(fit.piece));
            auto dim=counter->shape(0,0).size;
            int x=at.x+fit.at.x+dim.x/2, z=at.y+fit.at.z+dim.z+3;
            std::string key=counter->station=="bank"?"bank":"trade:"+counter->trader;
            if(name=="coast_cafe" || name=="coast_fish" || name=="coast_bar" || name=="coast_soup") {
                auto size=type->shape(0,0).size;
                check(walk.find({float(at.x+size.x/2),164.f,float(at.y+size.z+3)},
                                {float(x),165.f,float(z)}).reached,name+" open shop access");
            }
            check(shopreq::nearStation(*s.structs,key,glm::vec3(float(x),165.f,float(z))),name+" direct service");
        }
        {   // The Soup Pot's own pot (Eddie, 2026-12-21: "We should have a shop in the Caribbean island with a cooking pot")
            const StructureInstance* pot=nullptr;
            s.structs->forEachInstance([&](const StructureInstance& si){ if(gStructures.get(si.type)->station=="pot") pot=&si; });
            const auto shack=where["coast_soup"];
            check(pot!=nullptr,"a cooking pot at The Soup Pot");
            if(pot) {
                glm::ivec3 lo,hi; s.structs->bounds(*pot,lo,hi);
                check(lo.x>=shack.x && hi.x<shack.x+30 && lo.z>=shack.y && hi.z<shack.y+38,"  under its roof");
                for(auto& n:s.sim.npcs().all()) if(n->typeId=="vendor_soup") check(n->home.z<shack.y+11 && n->home.x<shack.x+20,"  its cook behind the counter, clear of the pot");
                const glm::vec3 by(float((lo.x+hi.x)/2),165.f,float(lo.z-4));
                check(walk.find({float(shack.x+8),164.f,float(shack.y+44)},by).reached && craftreq::nearStation(*s.structs,"pot",by),"  walked up to from the street, and cooked at");
            }
        }
        s.sim.day.frozen=true;
        auto& observer=s.sim.addPlayer();
        observer.position={2048,185,2048};
        for(float hour:{3.5f,12.f,17.f}) {
            s.sim.day.time=hour/24.f;
            for(int frame=0;frame<3000;frame++) s.sim.step(1.f/30);
            for(auto& n:s.sim.npcs().all()) if(n->life.on) {
                if(hour<4) check(n->lying,n->typeId+" went to bed");
                if((hour==12 && n->typeId!="vendor_bar") || (hour==17 && n->typeId=="vendor_bar"))
                    check(glm::distance(n->position,n->home)<5,n->typeId+" back on shift");
                auto p=n->position;
                auto dest=hour<4?n->life.bed.spot:n->home;
                std::printf("route %.0f %s %.0f %.0f %.0f -> %.0f %.0f %s\n",hour,n->typeId.c_str(),p.x,p.y,p.z,dest.x,dest.z,n->stateName.c_str());
            }
        }
        check(s.save(true),"save staffed Caribbean");
        {
            GameSession reopened;
            check(reopened.begin(NAME,false),"reopen staffed Caribbean");
            reopened.buildGenerator(); reopened.attach();
            ChunkKeeper loaded(*reopened.world,reopened.chunkSource());
            loaded.loadNow(lots);
            reopened.tickVillages(lots);
            int after=0;
            for(auto& n:reopened.sim.npcs().all()) if(n->typeId.find("vendor_")==0) {
                ++after;
                check(n->life.on && rooms.count(n->life.bed.door), "retains room "+n->typeId);
                check(staff[n->typeId]==n->uuid,"retains "+n->typeId);
            }
            check(after==8,"no duplicate attendants on reload");
            // an island made before it had The Soup Pot: the lot's still to build, so it's built on the next visit
            std::vector<uint32_t> gone; uint32_t shell=0;
            reopened.structs->forEachInstance([&](const StructureInstance& si){ if(gStructures.get(si.type)->name=="coast_soup") shell=si.id; });
            reopened.structs->remove(shell,EditSource::Script);
            reopened.sim.npcs().removeIf([](const Npc& n){return n.typeId=="vendor_soup";});
            check(reopened.save(true),"  saved without it");
        }
        {
            std::string lines, l; const std::string file="saves/"+NAME+"/villages.dat", mine=std::to_string(where["coast_soup"].x)+" "+std::to_string(where["coast_soup"].y);
            { std::ifstream in(file); while(std::getline(in,l)) if(l!=mine) lines+=l+"\n"; }
            { std::ofstream(file)<<lines; }
            GameSession old;
            check(old.begin(NAME,false),"an island from before The Soup Pot");
            old.buildGenerator(); old.attach();
            ChunkKeeper loaded(*old.world,old.chunkSource());
            loaded.loadNow(lots);
            for(int i=0;i<70;i++) old.tickVillages(lots);
            int pots=0, counters=0, cooks=0;
            old.structs->forEachInstance([&](const StructureInstance& si){ auto* t=gStructures.get(si.type); pots+=t->station=="pot"; counters+=t->trader=="soup"; });
            for(auto& n:old.sim.npcs().all()) cooks+=n->typeId=="vendor_soup";
            check(pots==1 && counters==1 && cooks==1,"  gets the shack, its pot and its cook ("+std::to_string(pots)+", "+std::to_string(counters)+", "+std::to_string(cooks)+")");
        }
        check(outside.empty(), "  each inside its building" + outside);
        fs::remove_all("saves/" + NAME, ec);
    }

    std::printf("kept behind the gate\n");
    {
        const std::string MAIN = "_hub_realm";
        fs::remove_all("saves/" + MAIN, ec);
        fs::create_directories("saves/" + MAIN, ec);
        const realm::DungeonKind* k = realm::gDungeonKinds.find("caribbean");
        check(k && k->persistent && k->type == WorldType::Caribbean && k->menu, "portals.toml: the Caribbean island, kept, on the gate's menu");
        realm::Realm R;
        R.load(MAIN, false);
        realm::Instance* i = R.create("caribbean", 11);
        check(i && i->id == "caribbean" && fs::exists(R.keptFolder("caribbean") + "/world.vxrp"), "opened: one folder, instances/caribbean");
        { std::ofstream mark(R.keptFolder("caribbean") + "/built.txt"); mark << "a house\n"; }
        const float left = i ? i->left : 0.0f;
        const auto events = R.tick(1e6f);
        check(events.empty() && R.find("caribbean") && R.find("caribbean")->left == left, "  no clock: never warned, never closes by itself");
        R.beaten("caribbean");
        check(!R.find("caribbean")->cleared, "  and nothing shortens it");
        check(R.leftText(*R.find("caribbean")) == "kept", "  shown as kept");
        check(R.remove("caribbean") && !R.find("caribbean") && fs::exists(R.keptFolder("caribbean") + "/built.txt"),
              "the gate closed: its record goes, the island stays");
        i = R.create("caribbean", 99);
        check(i && i->id == "caribbean" && R.instances.size() == 1 && fs::exists(R.keptFolder("caribbean") + "/built.txt"),
              "opened again: the same island, as it was left");
        check(R.create("caribbean", 5) == R.find("caribbean") && R.instances.size() == 1, "  opening it twice is the one island");
        realm::Realm again; again.load(MAIN, false);
        check(again.find("caribbean") != nullptr, "  and it's still open after the game is reopened");
        R.close("caribbean");
        bool closed = false;
        for (const auto& e : R.tick(31.0f)) closed = closed || (e.kind == realm::Realm::Event::Kind::Closed && e.id == "caribbean");
        check(closed, "closed at a gate: everyone out after its warning");
        R.remove("caribbean");
        check(fs::exists(R.keptFolder("caribbean") + "/built.txt"), "  still kept");
        // a pocket or trip opened from it goes as always
        i = R.create("caribbean", 1);
        realm::Instance* trip = R.create("crypt", 3, nullptr, 0, "caribbean");
        const std::string tripFolder = trip ? R.instanceFolder(*trip) : "";
        R.remove("caribbean");
        check(!tripFolder.empty() && !fs::exists(tripFolder) && fs::exists(R.keptFolder("caribbean") + "/built.txt"),
              "  what was opened from it is deleted with its gate; the island isn't");
        // reset: grown again from nothing
        std::string why;
        R.here = "caribbean"; R.create("caribbean", 1);
        const bool refused = !R.reset("caribbean", {}, &why);
        check(refused && fs::exists(R.keptFolder("caribbean")), "reset refused while you're in it (" + why + ")");
        R.here.clear();
        check(R.reset("caribbean") && !fs::exists(R.keptFolder("caribbean")) && !R.find("caribbean"), "portal reset: its folder deleted, open or not");
        i = R.create("caribbean", 2);
        check(i && !fs::exists(R.keptFolder("caribbean") + "/built.txt"), "  the next trip makes it fresh");
        R.remove("caribbean");
        check(R.reset("caribbean") && !fs::exists(R.keptFolder("caribbean")), "  reset with its gate closed too");
        const bool crypt = R.reset("crypt", {}, &why);
        check(!crypt, "  only a kept world resets (" + why + ")");
        fs::remove_all("saves/" + MAIN, ec);
    }
    std::printf("gates connect to any world (Eddie: \"Portals essentially let a player travel to whatever other portal is available\")\n");
    {
        const std::string MAIN = "_hub_gates";
        fs::remove_all("saves/" + MAIN, ec);
        fs::create_directories("saves/" + MAIN, ec);
        PortalDirector P;
        auto& R = P.realm;
        R.load(MAIN, false);
        const std::string HOME = realm::Realm::MAIN;
        auto pick = [&](const std::string& action, const std::string& from) {
            for (size_t i = 0; i < P.options.size(); i++) if (P.options[i].action == action) return P.choose((int)i, from);
            return std::string("(no option " + action + ")");
        };
        auto has = [&](const std::string& action) { for (const auto& o : P.options) if (o.action == action) return true; return false; };
        // the starter gate opens the slice
        P.openMenu();
        pick("open:vertical_slice", HOME);
        realm::Instance* slice = R.gateInstance();
        const std::string S = slice ? slice->id : "";
        check(slice && R.linkOf(S) == HOME, "the starter gate opens onto the slice, and the slice's gate onto home");
        // in the slice: its gate's menu offers home and the Caribbean island
        R.here = S;
        P.openMenu();
        check(has("open:caribbean") && has("disconnect"), "  in the slice, its gate offers the Caribbean island (and disconnecting)");
        pick("open:caribbean", S);
        const realm::Instance* isle = R.find("caribbean");
        check(isle && R.linkOf(S) == "caribbean" && R.linkOf("caribbean") == S, "  picked: the slice's gate opens onto the island, and back");
        check(R.mainLink.empty(), "  and the starter gate, its old partner, goes dark");
        // the clocks: the slice waits while you're in it; the island never counts
        const float before = R.find(S)->left;
        R.tick(60.0f);
        check(R.find(S)->left == before, "the slice's clock waits while you're in it");
        R.here = "caribbean";
        R.tick(60.0f);
        check(R.find(S)->left == before, "  and while a gate opens onto it");
        P.openMenu();
        check(has("connect:" + HOME) && has("connect:" + S) == false, "on the island: home to connect to (the slice is already its partner)");
        pick("connect:" + HOME, "caribbean");
        check(R.linkOf("caribbean") == HOME && R.mainLink == "caribbean" && R.linkOf(S).empty(), "  the island's gate onto home: the slice is left unpaired");
        R.tick(60.0f);
        check(R.find(S)->left < before - 59.0f, "  nobody in it, no gate onto it: its clock runs");
        P.openMenu();
        check(has("connect:" + S), "  it can still be connected to while it's open");
        pick("disconnect", "caribbean");
        check(R.linkOf("caribbean").empty() && R.mainLink.empty(), "disconnect: the island's gate and the starter gate dark");
        // saved and read back, and as a server tells a client
        R.connect(HOME, S);
        R.save();
        realm::Realm again; again.load(MAIN, false);
        check(again.mainLink == S && again.linkOf(S) == HOME && again.linkOf("caribbean").empty(), "the pairs are saved (realm.dat)");
        PortalDirector C;
        C.readRemote("here " + S + "\ninst " + S + " vertical_slice 100 0 0\ninst caribbean caribbean 100 0 0\npair " + HOME + " " + S + "\n");
        check(C.realm.linkOf(S) == HOME && C.realm.mainLink == S, "  and as a server tells its clients");
        // a closed world's partner goes dark
        R.here.clear();
        R.remove(S);
        check(R.mainLink.empty(), "a world that goes leaves its partner's gate dark");
        // a pocket has no gate to pair
        realm::Instance* pocket = R.create("corrupted_pocket", 5, nullptr, 32, "caribbean");
        check(pocket && !R.connect(HOME, pocket->id), "a pocket world can't be paired (it has no gate)");
        R.remove("caribbean");
        R.reset("caribbean");
        fs::remove_all("saves/" + MAIN, ec);
    }

    fs::remove_all("saves/_hub_test", ec);
    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
