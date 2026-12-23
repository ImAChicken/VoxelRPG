// Headless checks for flat worlds (worldgen/FlatGenerator.h):
// a level field of the chosen block, and trees, plants and decor
// each only when switched on. Run from the repo root.
#include "TestWorld.h"
#include "game/DetailedBlocks.h"
#include "render/BuildingPatterns.h"
#include <fstream>
#include <cstdlib>
#include "game/StructureRegistry.h"
#include "worldgen/WorldType.h"
#include "world/WorldSaveManager.h"
#include <filesystem>
#include <fstream>
#include <cstdio>
#include <sstream>

using namespace testworld;

static std::unique_ptr<TerrainGenerator> flatGen(const FlatOptions& o) {
    return makeGenerator(WorldType::Flat, 7, CLASSIC_WORLD_SIZE, -1, TerrainStyle::GuidedRivers, "", WorldGenParams(), o);
}
static bool isWood(uint16_t t) { return t == BLOCK_LOG_Y || t == BLOCK_LOG_X || t == BLOCK_LOG_Z; }

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    decor::current() = decor::Loader::load(gRegistry, "data/registry/decorations.toml");

    std::printf("Caribbean village and hammer kit\n");
    {
        const WorldType type = worldTypeFromKey("caribbean");
        check(type == WorldType::Caribbean && std::string(worldTypeKey(type)) == "caribbean", "island save key");
        check(gStructures.load("data/registry/structures.toml"), "load coastal models");
        const int n = worldSizeFor(type, 0);
        auto g = makeGenerator(type, 7, n, -1, TerrainStyle::NoErosion, "", WorldGenParams(), FlatOptions());
        auto spawn = g->spawnPoint(n,n);
        check(spawn.y == g->getSurfaceY(spawn.x,spawn.z) && spawn.y > g->seaLevel(), "dry beach spawn");
        check(g->column(0,0).waterLevel == 160 && g->column(0,0).ground < 160, "open sea");
        bool ok = true;
        gDetailed.ensureLoaded();
        // the building materials: every one a pattern of ours (render/BuildingPatterns.h), repeating without a seam, its
        // colours apart from it, with heights for Surface depth
        bool patterns = true, seams = true, deep = true; std::string bad;
        for (const auto& block : gDetailed.list) {
            constexpr int N = 256;
            const auto px = buildpattern::mask(block.pattern, N);
            if (px.size() != (size_t)N * N * 4 || !block.image.empty() || !gRegistry.getIDByName(block.block)) { patterns = false; bad += " " + block.block; continue; }
            auto step = [&](int x0, int y0, int x1, int y1) { return std::abs((int)px[(size_t)(y0 * N + x0) * 4] - (int)px[(size_t)(y1 * N + x1) * 4]); };
            // (from one line of it to the next, wrapped: the repeat's own line no rougher than its roughest)
            double most[2] = { 0, 0 }, wrapped[2] = { 0, 0 };
            for (int m = 0; m < N; m++) {
                double a = 0, b = 0; const int n = (m + 1) % N;
                for (int k = 0; k < N; k++) { a += step(m, k, n, k); b += step(k, m, k, n); }
                if (m == N - 1) { wrapped[0] = a; wrapped[1] = b; } else { most[0] = std::max(most[0], a); most[1] = std::max(most[1], b); }
            }
            if (wrapped[0] > most[0] * 1.15 || wrapped[1] > most[1] * 1.15) { seams = false; bad += " " + block.block; }
            if (buildpattern::hasHeights(block.pattern)) {
                double joint = 0, top = 0; int nj = 0, nt = 0;
                for (size_t i = 0; i < px.size(); i += 4) { if (px[i + 1] > 200) { joint += px[i + 3]; nj++; } else if (px[i + 1] < 20) { top += px[i + 3]; nt++; } }
                if (nj < N || joint / nj > 40 || top / std::max(nt, 1) < joint / nj + 70) { deep = false; bad += " " + block.block; }
            }
        }
        check(patterns && gDetailed.list.size() >= 27, "every building material is a pattern of our own, no picture files" + bad);
        check(seams, "  each repeats without a seam" + (seams ? std::string() : bad));
        check(deep, "  the joints sunk and the stones raised, for Surface depth" + (deep ? std::string() : bad));
        {
            auto a = buildpattern::mask("brick", 64), b = a;
            buildpattern::paint(a, { 0.5f, 0.2f, 0.1f }, { 0.9f, 0.9f, 0.9f }, { 0.5f, 0.2f, 0.1f }); buildpattern::paint(b, { 0.1f, 0.2f, 0.5f }, { 0.9f, 0.9f, 0.9f }, { 0.1f, 0.2f, 0.5f });
            bool swapped = true; for (size_t i = 0; i < a.size(); i += 4) swapped &= std::abs(a[i] - b[i + 2]) < 2 && std::abs(a[i + 2] - b[i]) < 2;
            check(swapped, "  one pattern, any colours: a red brick and a blue one");
        }
        if (const char* sheet = std::getenv("DETAIL_SHEET")) {      // every material, two repeats each way, the heights beside it
            constexpr int N = 256, C = 6; const int n = (int)gDetailed.list.size(), rows = (n + C - 1) / C, W = C * (N + N / 2), H = rows * N;
            std::vector<unsigned char> im((size_t)W * H * 3, 0);
            for (int k = 0; k < n; k++) {
                const auto& m = gDetailed.list[(size_t)k]; auto px = buildpattern::mask(m.pattern, N); if (px.empty()) continue; const auto raw = px;
                const auto& bc = gRegistry.get(gRegistry.getIDByName(m.block)).color;
                auto pick = [](const std::array<float, 3>& a, glm::vec3 o) { return a[0] < 0 ? o : glm::vec3(a[0], a[1], a[2]); };
                const glm::vec3 col = pick(m.color, glm::vec3(bc[0], bc[1], bc[2]));
                buildpattern::paint(px, col, pick(m.joint, col * 0.85f), pick(m.accent, col));
                for (int y = 0; y < N; y++) for (int x = 0; x < N + N / 2; x++) {
                    unsigned char* o = &im[(size_t)(((k / C) * N + y) * W + (k % C) * (N + N / 2) + x) * 3];
                    if (x < N) for (int c = 0; c < 3; c++) o[c] = px[(size_t)(((y * 3 / 2) % N) * N + (x * 3 / 2) % N) * 4 + c];
                    else for (int c = 0; c < 3; c++) o[c] = raw[(size_t)(y * N + (x - N) * 2) * 4 + 3];
                }
            }
            std::ofstream f(sheet, std::ios::binary); f << "P6\n" << W << " " << H << "\n255\n"; f.write((const char*)im.data(), (std::streamsize)im.size());
        }
        std::vector<unsigned char> swatch={184,184,184,255,92,92,92,255};
        const float turquoise[3]={0.f,.8f,.6f};
        coastfinish::tint(swatch,turquoise);
        check(swatch[0]==0 && swatch[1]==204 && swatch[2]==153 && swatch[3]==255 &&
              swatch[5]==102 && swatch[6]==77,"independent tint channels preserve grayscale shading");
        auto sign=gStructures.find("coast_sign");
        if(auto* t=gStructures.get(sign)){
            auto spec=gStructures.normalize(*t,PieceSpec::parse("out=hotel_42;in=neon_pink;h=2;w=2"));
            auto& v=gStructures.shape(sign,spec,0,0);
            check(v.size==glm::ivec3(96,12,2) && v.at(0,0,0)==gRegistry.getIDByName("hibiscus_paint") &&
                std::count(v.data.begin(),v.data.end(),gRegistry.getIDByName("neon_pink"))>0 &&
                gStructures.normalize(*t,PieceSpec::parse(spec))==spec &&
                gStructures.shape(sign,spec,0,1).size==glm::ivec3(2,12,96),"custom sign material, lettering, rotation and saved spec");
        } else check(false,"sign registered");
        bool kit=true;
        for(const char* key : {"bench","planter","lantern","rail","awning","shutter","neon_cyan","neon_pink","desk","kitchen","shelf","post","palm_west","banana"}) {
            auto* piece=gStructures.get(gStructures.find(std::string("coast_")+key));
            if(!piece || !piece->inBuildMenu || piece->group!="coast") { kit=false; continue; }
            for(int r=0;r<4;r++) {
                const auto& model=piece->shape(0,r);
                if(std::none_of(model.data.begin(),model.data.end(),[](auto b){return b!=BLOCK_AIR;})) kit=false;
            }
        }
        check(kit,"Caribbean hammer pieces rotate");
        check(g->column(2048+57,2048+75).top==gRegistry.getIDByName("weathered_boards") &&
              g->column(2048-132,2048+48).top==gRegistry.getIDByName("pale_flagstone") &&
              g->column(2048+8,2048-14).ground==164,"pier walk and pavilion paving stay flush");
        int shops = 0, residents=0, guests=0, pavilions=0;
        glm::ivec3 gate(0);
        int axis=-1;
        CaribbeanGenerator legacy(7,16);
        check(!legacy.gateSite(gate,axis) && legacy.spawnPoint(16,16).x==1024, "legacy cove keeps original spawn");
        for(int seed : {7,42,137,937}) {
            CaribbeanGenerator current(seed,32);
            int land=0, mountain=0;
            for(int x=-1120;x<1120;x+=6) for(int z=-1500;z<350;z+=6) {
                auto col=current.column(2048+x,2048+z);
                if(col.ground>160) ++land;
                if(col.ground>167) ++mountain;
            }
            float share=float(mountain)/land;
            std::printf("seed %d dry land %d, mountain %.3f\n",seed,land*36,share);
            check(land*36>1550000 && share>.71f && share<.79f,"large island with three quarters mountain");
        }
        // Search the actual painted columns rather than the planned centreline.
        // A walkable route needs a dry, graded strip wide enough for the body.
        const auto path=gRegistry.getIDByName("dirt_path");
        auto walk=[&](glm::ivec2 start,glm::ivec2 end) {
            std::vector<glm::ivec2> queue{start};
            std::vector<bool> seen(1024*1024);
            auto col=[&](glm::ivec2 p){return g->column(2048+p.x,2048+p.y);};
            auto dry=[&](glm::ivec2 p){
                auto c=col(p);
                return c.top==path && c.waterLevel<=c.ground && c.eco==decor::ECO_NONE;
            };
            if(!dry(start)) return false;
            for(size_t i=0;i<queue.size();i++) {
                auto p=queue[i];
                if(p==end) return true;
                int y=col(p).ground;
                for(glm::ivec2 dir : {glm::ivec2(1,0),glm::ivec2(-1,0),glm::ivec2(0,1),glm::ivec2(0,-1)}) {
                    auto q=p+dir;
                    if(q.x<-512 || q.x>=512 || q.y>=0 || q.y<=-1024) continue;
                    int index=-q.y*1024+q.x+512;
                    if(seen[index] || !dry(q) || std::abs(col(q).ground-y)>1) continue;
                    seen[index]=true;
                    if(dry(q+glm::ivec2(3,0)) && dry(q-glm::ivec2(3,0)) &&
                       dry(q+glm::ivec2(0,3)) && dry(q-glm::ivec2(0,3))) queue.push_back(q);
                }
            }
            return false;
        };
        check(walk({77,-111},{-38,-699}) && g->getSurfaceY(2010,1349)==574,"walk from east gap to summit");
        check(walk({-78,-111},{-110,-239}),"walk from west gap to waterfall overlook");
        bool terrace=true;
        for (const auto& lot:g->villageSites()) if(CaribbeanGenerator::lodging(lot.name))
            for(int x=0;x<122;x++) for(int z=0;z<58;z++)
                if(g->getSurfaceY(lot.at.x+x,lot.at.y+z)!=164) terrace=false;
        check(terrace,"trail grading leaves all lodging foundations level");
        bool falls=true;
        for(int lip : {-478,-386,-326,-275}) {
            int x=2048-68+int(11*std::sin(lip*.035f)), z=2048+lip;
            auto a=g->column(x,z-1), b=g->column(x,z);
            if(a.waterLevel-b.waterLevel<40 || a.ground>b.waterLevel ||
               b.ground>=b.waterLevel || g->flowAt(x,z).y<.8f) falls=false;
        }
        check(falls,"four flowing water faces extend into receiving pools");
        trees::Places palms;
        g->treesNear(1800,1900,2300,2180,palms);
        check(!palms.empty() && palms.front().sk && palms.front().sk->limbs.size()==14 &&
              palms.front().sk->limbs.front().id==BLOCK_LOG_Y,"palm tube skeletons");
        const auto& resort=dynamic_cast<const CaribbeanGenerator&>(*g);
        {
            auto falls=resort.atmosphere({1980,350,1662},false);
            auto lane=resort.atmosphere({2048,164,2048},false);
            auto night=resort.atmosphere({2048,164,2048},true);
            check(falls.y>0.3f && lane.w>night.w && night.z>lane.z && legacy.atmosphere({1024,164,1024},false)==glm::vec4(0),
                  "coastal sounds follow falls, village, time and map size");
            const int D=VOXEL_DIM;
            std::vector<TerrainColumn> shelf(D*D);
            for(auto& c:shelf) { c.ground=150; c.waterLevel=160; c.top=BLOCK_SAND; }
            std::vector<uint16_t> water(VOXEL_COUNT,BLOCK_WATER);
            resort.carveSection(water.data(),2048,2176,128,shelf);
            bool clear=true;
            for(int x=0;x<D;x++) for(int z=0;z<D;z++)
                if(water[Chunk::index(x,30,z)]!=BLOCK_WATER || water[Chunk::index(x,31,z)]!=BLOCK_WATER) clear=false;
            for(auto name:{"reef_blue","reef_amber"})
                check(std::count(water.begin(),water.end(),gRegistry.getIDByName(name))>0,name);
            check(clear && std::count(water.begin(),water.end(),gRegistry.getIDByName("reef_coral"))>0 &&
                  std::count(water.begin(),water.end(),gRegistry.getIDByName("sea_grass"))>0,
                  "coral and grass leave surface water clear");
            auto repeat=water;
            std::fill(water.begin(),water.end(),BLOCK_WATER);
            resort.carveSection(water.data(),2048,2176,128,shelf);
            check(repeat==water,"reef patches repeat from world coordinates");
        }
        int planted=0, limbo=0, grape=0;
        bool separated=true;
        for (const auto& lot : g->villageSites()) if(lot.name=="coast_palm") {
            ++planted;
            if(g->column(lot.at.x,lot.at.y).eco!=decor::ECO_NONE) separated=false;
        }
        for (int i=0;i<128;i++) for(int j=0;j<128;j++) {
            int x,z,k;
            if(!resort.treeInCell(i,j,x,z,k)) continue;
            const auto& name=g->treeKindName(k);
            if(name.find("gumbo_limbo_")==0) ++limbo;
            else if(name.find("sea_grape_")==0) ++grape;
            else separated=false;
            if(g->column(x,z).eco!=island::CaribbeanMountain || !g->treeKindSkeleton(k)) separated=false;
        }
        std::printf("coastal palms %d, mountain gumbo limbo %d, sea grape %d\n",planted,limbo,grape);
        check(planted>0 && separated && limbo>0 && grape>0, "only biome trees on slopes, planted palms at coast");
        check(n==32 && g->gateSite(gate,axis) && axis==0, "new resort provides south facing portal");
        for (const auto& lot : g->villageSites()) {
            const auto* t = gStructures.get(gStructures.find(lot.name));
            if (!t || t->group != "coast") { ok=false; continue; }
            const auto& v = t->shape(0,0);
            if (v.size.x < 40) continue;
            if(lot.name=="coast_pavilion") {
                ++pavilions;
                bool open=gate.x==lot.at.x+32 && gate.z==lot.at.y+32 && gate.y==164;
                for(int x=21;x<=42;x++) for(int z=23;z<=41;z++) for(int y=0;y<27;y++)
                    if(v.at(x,y,z)!=BLOCK_AIR) open=false;
                check(open && v.at(32,50,32)!=BLOCK_AIR,"covered gate and clear arrival lanes");
                continue;
            }
            if(CaribbeanGenerator::lodging(lot.name)) {
                const bool hotel=lot.name=="coast_hotel";
                const auto* bed=gStructures.get(gStructures.find(hotel?"blue_bed":"green_bed"));
                if(!bed || !bed->hasTag("bed")) { ok=false; continue; }
                const auto& b=bed->shape(0,0);
                auto door=gStructures.find("dark_ledged_door"), frame=gStructures.find("white_plaster_doorway_4");
                if(!door || !frame) { ok=false; continue; }
                const auto& jamb=gStructures.shape(frame,"h=27",0,0);
                if(jamb.size!=glm::ivec3(12,27,2)) ok=false;
                for(int room=0;room<10;room++) {
                    auto p=CaribbeanGenerator::bedOffset(room);
                    auto clear=[&](const VoxelVolume& piece,int dx) {
                        for(int x=0;x<piece.size.x;x++) for(int y=0;y<piece.size.y;y++)
                        for(int z=0;z<piece.size.z;z++) if(piece.at(x,y,z)!=BLOCK_AIR) {
                            if(v.at(p.x+8+dx+x,p.y+y,29+z)!=BLOCK_AIR) ok=false;
                            if(dx && z<2 && jamb.at(dx+x,y,z)!=BLOCK_AIR) ok=false;
                        }
                    };
                    if(v.at(p.x,p.y+7,25)==BLOCK_AIR) ok=false;
                    auto plaster=gRegistry.getIDByName("white_plaster");
                    if(v.at(p.x,p.y+20,1)!=plaster || v.at(p.x,p.y+20,29)!=plaster ||
                       v.at(p.x,p.y+20,0)==BLOCK_AIR || v.at(p.x,p.y+20,30)==BLOCK_AIR) ok=false;
                    clear(jamb,0);
                    clear(gStructures.shape(door,"",0,0),1);
                    clear(gStructures.shape(door,"",1,0),1);
                    for(int x=0;x<b.size.x;x++) for(int z=0;z<b.size.z;z++) {
                        if(v.at(p.x+x,p.y-1,p.z+z)==BLOCK_AIR) ok=false;
                        for(int y=0;y<b.size.y;y++) if(v.at(p.x+x,p.y+y,p.z+z)!=BLOCK_AIR) ok=false;
                    }
                    for(int x=10;x<18;x++) for(int z=5;z<41;z++) for(int y=0;y<18;y++)
                        if(v.at(p.x+x,p.y+y,z)!=BLOCK_AIR) ok=false;
                    if(hotel) ++guests; else ++residents;
                }
                for(int i=0;i<28;i++) if(v.at(44+i,i+1,49)==BLOCK_AIR) ok=false;
                continue;
            }
            shops++;
            auto plaster=gRegistry.getIDByName("white_plaster");
            for(auto pair : {std::pair<int,int>{2,3}, {v.size.x-3,v.size.x-4}})
                if(v.at(pair.first,21,11)==BLOCK_AIR || v.at(pair.second,21,11)!=plaster) ok=false;
            if(v.at(8,21,3)!=plaster || v.at(8,21,2)==BLOCK_AIR ||
               v.at(8,21,v.size.z-9)!=plaster || v.at(8,21,v.size.z-8)==BLOCK_AIR) ok=false;
            if (lot.name=="coast_inn") {
                bool stairs=true;
                for(int i=0;i<28;i++) {
                    if(v.at(34-i,i+1,8)==BLOCK_AIR) stairs=false;
                    for(int j=2;j<=19;j++) if(v.at(34-i,i+j,8)!=BLOCK_AIR) stairs=false;
                }
                check(stairs, "inn staircase and headroom");
            }
            for (int rot=0;rot<4;rot++) {
                const auto& q = t->shape(0,rot);
                if(q.size.x != (rot%2?v.size.z:v.size.x)) ok=false;
            }
            for(int x=0;x<v.size.x;x++) for(int z=0;z<v.size.z;z++)
                if(g->getSurfaceY(lot.at.x+x,lot.at.y+z)!=164) ok=false;
            for(int y=1;y<=18;y++) for(int z=13;z<v.size.z;z++)
                for(int x=v.size.x/2-4;x<v.size.x/2+4;x++) if(v.at(x,y,z)!=BLOCK_AIR) ok=false;
        }
        check(ok && shops==7 && pavilions==1, "level shops, pavilion and open entrances");
        check(residents==30 && guests==20, "separate apartment and hotel bed counts");
    }
    std::printf("a bare field\n");
    {
        FlatOptions o; o.ground = "sand"; o.trees = o.plants = o.decor = false;
        auto g = flatGen(o);
        check(g->getSurfaceY(100, 900) == 40 && g->getSurfaceY(3000, 10) == 40, "level everywhere");
        auto ch = g->generateChunk(3, 4);
        int sand = 0, other = 0;
        for (int x = 0; x < 128; x++)
            for (int z = 0; z < 128; z++) {
                if (ch->typeAt(x, 39, z) == BLOCK_SAND) sand++; else other++;
                for (int y = 40; y < 200; y += 7) if (ch->typeAt(x, y, z) != BLOCK_AIR) other++;
            }
        check(sand == 128 * 128 && other == 0, "a sand field with nothing on it");
        check(ch->typeAt(5, 36, 5) == BLOCK_SAND && ch->typeAt(5, 20, 5) == BLOCK_STONE, "sand a few deep, stone under it");
        glm::ivec3 sp = g->spawnPoint(CLASSIC_WORLD_SIZE, CLASSIC_WORLD_SIZE);
        check(sp.y == 40 && sp.x == CLASSIC_WORLD_SIZE * 64, "spawn in the middle, on the field");
        check(g->forestCover(500, 500) == 0.0f, "no forest for the far view");
    }

    std::printf("what grows\n");
    {
        FlatOptions all; all.ground = "grass"; all.trees = all.plants = all.decor = true;
        auto g = flatGen(all);
        check(g->column(10, 10).top == BLOCK_GRASS && g->column(10, 10).sub == BLOCK_DIRT, "grass over dirt");
        auto count = [](TerrainGenerator& gen, int& plants, int& wood, int& decorPieces) {
            plants = wood = decorPieces = 0;
            for (int cx = 4; cx < 8; cx++) {
                auto c = gen.generateChunk(cx, 5);
                for (int x = 0; x < 128; x++)
                    for (int z = 0; z < 128; z++) {
                        uint16_t t = c->typeAt(x, 40, z);
                        if (t != BLOCK_AIR && !isWood(t)) plants++;
                        for (int y = 40; y < 80; y++) if (isWood(c->typeAt(x, y, z))) wood++;
                    }
            }
        };
        int plants, wood, d;
        count(*g, plants, wood, d);
        std::printf("  ..  all on: %d things on the ground, %d wood voxels\n", plants, wood);
        check(plants > 500 && wood > 100, "trees and plants grow when on");
        FlatOptions treesOnly = all; treesOnly.plants = treesOnly.decor = false;
        auto g2 = flatGen(treesOnly);
        int p2, w2, d2;
        count(*g2, p2, w2, d2);
        check(w2 > 100 && p2 == 0, "trees only: trees and nothing else");
        FlatOptions plantsOnly = all; plantsOnly.trees = plantsOnly.decor = false;
        auto g3 = flatGen(plantsOnly);
        int p3, w3, d3;
        count(*g3, p3, w3, d3);
        check(p3 > 500 && w3 == 0, "plants only: no trees");
    }

    std::printf("saving\n");
    {
        FlatOptions o; o.ground = "gravel"; o.trees = true; o.plants = false; o.decor = true; o.biome = island::Forest;
        std::ostringstream out;
        o.write(out);
        FlatOptions back;
        std::istringstream in(out.str());
        std::string line;
        while (std::getline(in, line)) { size_t e = line.find('='); back.read(line.substr(0, e), line.substr(e + 1)); }
        check(back.ground == "gravel" && back.trees && !back.plants && back.decor && back.biome == island::Forest,
              "the options save and load");
        check(worldTypeFromKey(worldTypeKey(WorldType::Flat)) == WorldType::Flat &&
              worldSizeFor(WorldType::Flat, 128) == CLASSIC_WORLD_SIZE, "a flat world is the Classic size");
    }

    std::printf("dev worlds (world/WorldSaveManager.h)\n");
    {
        namespace fs = std::filesystem;
        fs::path home = fs::current_path();
        fs::path tmp = fs::temp_directory_path() / "voxelrpg_devworld_test";
        fs::remove_all(tmp);
        fs::create_directories(tmp);
        fs::current_path(tmp);                 // saves/ and devworlds/ in here, not the repo
        WorldSaveManager m;
        FlatOptions o; o.ground = "stone";
        check(m.createWorld("Arena", 5, GameMode::Dev, WorldType::Flat, 32, -1, TerrainStyle::GuidedRivers,
                            WorldGenParams(), o, true) && m.isDevWorld() && m.getWorldPath() == "devworlds/Arena",
              "a new dev world goes in devworlds/");
        { std::ofstream f("devworlds/Arena/structures.dat"); f << "structures 1\ninst 1 training_post 10 40 10 0 0 0 0 0 0 0\n"; }
        fs::create_directories("devworlds/not a world");      // no world.vxrp: not listed
        check(WorldSaveManager::list(true) == std::vector<std::string>{ "Arena" }, "listed with the dev worlds");
        check(WorldSaveManager::list(false).empty(), "not with the ordinary ones");
        std::string why;
        check(WorldSaveManager::copyWorld(true, "Arena", false, "Copy", why), "copied into a new world");
        check(fs::exists("saves/Copy/structures.dat"), "with everything in it");
        WorldSaveManager m2;
        check(m2.loadWorld("Copy", false) && m2.getName() == "Copy" && !m2.isDevWorld() &&
              m2.getWorldType() == WorldType::Flat && m2.getFlatOptions().ground == "stone", "under its new name, as an ordinary world");
        check(!WorldSaveManager::copyWorld(true, "Arena", false, "Copy", why), "never over a world that's there");
        check(WorldSaveManager::uniqueName(false, "Copy") == "Copy 2", "a free name is found");
        WorldSaveManager m3;
        check(m3.loadWorld("Arena", true) && m3.isDevWorld(), "the dev world still opens as one");
        fs::current_path(home);
        fs::remove_all(tmp);
    }

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
