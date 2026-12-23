#pragma once
#include "GradedRoads.h"
#include "../chunk/TerrainGenerator.h"

// South-facing beach. The level apron is reserved for the hammer pieces.
class CaribbeanGenerator final : public TerrainGenerator {
    int mid;
    float phase;
    ::trees::Places palms;
    const uint16_t flagstone=gRegistry.getIDByName("pale_flagstone");
    const uint16_t edging=gRegistry.getIDByName("cobble_paving");
    const uint16_t boards=gRegistry.getIDByName("weathered_boards");

    // Baked into the surface so paths never obstruct a doorway or raise a lot.
    uint16_t promenade(int x,int z,uint16_t ground) const {
        if(x < -365 || x>365 || z < -112 || z>110) return ground;
        float radius=std::hypot(float(x-GATE_X),float(z-GATE_Z));
        if(radius<=29) return BLOCK_PLANKS;
        if(radius<43) return radius<32 || radius>40 ? edging : flagstone;
        int dist=999;
        auto lane=[&](int at,int low,int high,int along,int across){
            if(along>=low && along<=high) dist=std::min(dist,std::abs(at-across));
        };
        lane(-84,-196,196,x,z);
        lane(-14,-199,200,x,z);
        lane(44,-195,202,x,z);
        for(int u : {-193,-67,0,57,191}) lane(u,-85,45,z,x);
        for(int u : {-78,77,-155,6,160}) lane(u,-112,-82,z,x);
        for(int u : {-96,-10,77,138}) lane(u,-28,-14,z,x);
        for(int u : {-38,30,121}) lane(u,36,45,z,x);
        for(int u : {-294,295}) lane(u,2,16,z,x);
        lane(16,-350,-188,x,z); lane(16,188,350,x,z);
        if(dist<=7) return dist>5 ? edging : flagstone;
        if(z>=44 && x>=48 && x<64) return boards;
        return ground;
    }
    GradedRoads paths;
    uint16_t dirtPath=gRegistry.getIDByName("dirt_path");
    uint16_t limestone=gRegistry.getIDByName("limestone");
    uint16_t darkStone=gRegistry.getIDByName("limestone_dark");
    static float streamX(float z) { return -68.f+11.f*std::sin(z*.035f); }
    static int poolLevel(int z) {
        return z<-478?436:z<-386?380:z<-326?315:z<-275?243:191;
    }
    static float streamEdge(int x,int z) {
        // Pool bulges immediately downstream of the lips. Rounded spring and outlet.
        float d=std::abs(x-streamX(float(z)))-13.f;
        for (int lip : {-478,-386,-326,-275,-247}) {
            if(z<lip) continue;
            d=std::min(d,std::hypot(x-streamX(float(lip+14)),float(z-lip-14))-21.f);
        }
        if(z<-553) d=std::hypot(x-streamX(-553),float(z+553))-10.f;
        if(z>-232) d=std::hypot(x-streamX(-232),float(z+232))-10.f;
        return d;
    }
    void routes() {
        // The two gaps in the apartment row lead to the plunge pool and east ridge.
        auto add=[&](std::vector<glm::vec2> p,float ascent) {
            paths.add(std::move(p),GradedRoads::TRAIL_HALF,[&](float x,float z) {
                if(z>=-190) return 164.f;
                return float(land(mid+int(x),mid+int(z)).ground);
            },ascent,60.f);
        };
        add({{-78,-111},{-78,-160},{-78,-183},{-99,-199},{-130,-218},{-158,-213},{-161,-245},{-130,-250},{-110,-239}},30.f);
        add({{77,-111},{77,-155},{77,-183},{91,-214},{181,-230},{265,-244},
             {303,-268},{286,-300},{177,-309},{36,-308},{-3,-334},
             {21,-367},{158,-383},{297,-385},{325,-419},{290,-448},
             {150,-454},{27,-446},{-5,-470},{35,-515},{158,-514},
             {243,-544},{223,-575},{80,-590},{-48,-605},{-124,-644},
             {-130,-693},{-86,-716},{-38,-699}},410.f);
    }
    bool resort() const { return mid != 8*VOXEL_DIM; }
public:
    bool isResort() const { return resort(); }
    CaribbeanGenerator(int s, int chunks) : TerrainGenerator(s), mid(chunks*VOXEL_DIM/2), phase((s%997)*0.02f) {
        plantScale = largeScale = landmarkScale = 0;
        if (!resort()) return;
        plantScale = 1.f;
        routes();
        // Match the palm model voxel for voxel. Separate short limbs allow a cut
        // section to disappear without losing the whole trunk's tube rendering.
        for(int sign:{1,-1}) {
        decor::Shape palm;
        for (int y=0;y<42;y+=3) {
            auto bend=[sign](int h){return sign*h*h/540.f;};
            decor::Limb limb{{bend(y),float(y),0},{bend(y+3),float(y+3),0},
                              1.85f-y*.019f,1.85f-(y+3)*.019f,BLOCK_LOG_Y,{}};
            for (int j=y;j<y+3;j++) {
                int r=j<3?0:1;
                for(int x=-r;x<=r;x++) for(int z=-r;z<=r;z++)
                    limb.vox.push_back({int8_t(x+sign*(j*j/540)),int8_t(z),int16_t(j),BLOCK_LOG_Y,0});
            }
            palm.limbs.push_back(std::move(limb));
        }
        const auto skeleton=::trees::build(palm);
        for(const auto& lot : villageSites()) if(lot.name==(sign>0?"coast_palm":"coast_palm_west"))
            palms.push_back({skeleton,{lot.at.x,baseY(lot.at),lot.at.y}});
        }
    }
    void treesNear(int x0,int z0,int x1,int z1,::trees::Places& out) const override {
        TerrainGenerator::treesNear(x0,z0,x1,z1,out);
        for(const auto& p : palms) if(p.base.x+5>=x0 && p.base.x-5<=x1 &&
            p.base.z+1>=z0 && p.base.z-1<=z1) out.push_back(p);
    }
    static bool lodging(const std::string& name) {
        return name=="coast_hotel" || name=="coast_apartment";
    }
    static glm::ivec3 bedOffset(int room) {
        return {4+24*(room%5),1+28*(room/5),4};
    }
    static constexpr int GATE_X=-132, GATE_Z=13, PAVILION_RADIUS=32;
    bool gateSite(glm::ivec3& at, int& axis) const override {
        if (!resort()) return false;
        at={mid+GATE_X,164,mid+GATE_Z};
        axis=0;
        return true;
    }
    // Its bonfire (Eddie, 2026-12-23: "we also may need to add a bonfire to the Caribbean island world"): on the sand between the
    // spawn and the pier, clear of the loungers (GameSession::tickCoast puts it there)
    static constexpr int FIRE_X=20, FIRE_Z=90;
    bool bonfireAt(glm::ivec3& at) const {
        if (!resort()) return false;
        at={mid+FIRE_X,getSurfaceY(mid+FIRE_X,mid+FIRE_Z),mid+FIRE_Z};
        return true;
    }
    int seaLevel() const override { return 160; }
    // Which of the island's waters a bobber is in, for its own fish (fish.toml `lakes`, game/Fishing.h Spot::lake;
    // Eddie, 2026-12-21: the Caribbean village's own fish): the stream's plunge pools up the mountain, else the sea
    std::string fishKeyAt(float wx,float wz) const {
        if (!resort()) return "";
        const int x=int(std::floor(wx))-mid, z=int(std::floor(wz))-mid;
        if (z>=-563 && z<=-222 && x>=-110 && x<=-26 && streamEdge(x,z)<=2.f) return "caribbean_stream";
        return "caribbean_sea";
    }
    std::string waterKindAt(float wx,float wz) const { return fishKeyAt(wx,wz)=="caribbean_stream" ? "river" : "sea"; }
    float forestCover(int x,int z) const override {
        const auto c=column(x,z);
        if (c.eco!=island::CaribbeanMountain || !decorSet) return 0.f;
        float elevation=std::clamp((490.f-c.ground)/155.f,0.f,1.f);
        return elevation*std::clamp(.74f+treeNoise.GetNoise(float(x),float(z)),.15f,.97f);
    }
    bool treeInCell(int i,int j,int& x,int& z,int& type) const override {
        if (!resort() || !decorSet) return false;
        x=i*TREE_CELL+5+int(cellRandom(i,j,1)*(TREE_CELL-10));
        z=j*TREE_CELL+5+int(cellRandom(i,j,2)*(TREE_CELL-10));
        if (cellRandom(i,j,3)>=forestCover(x,z)) return false;
        float grade=0;
        if (paths.at(float(x-mid),float(z-mid),grade)<17.f) return false;
        const int ground=getSurfaceY(x,z);
        // Avoid exposed cliffs and keep crowns back from the resort terrace.
        if (ground<182) return false;
        for (int d : {-5,5})
            if (std::abs(getSurfaceY(x+d,z)-ground)>6 || std::abs(getSurfaceY(x,z+d)-ground)>6) return false;
        float roll=cellRandom(i,j,4);
        for (auto [di,share] : decorSet->list(decor::Layer::Tree,island::CaribbeanMountain)) {
            roll-=share;
            if (roll>=0) continue;
            int count=int(decorSet->defs[di].variants.size());
            if (!count || firstTreeOfDef[di]<0) return false;
            type=firstTreeOfDef[di]+int(cellRandom(i,j,6)*count)%count;
            return ground+trees[type].height<=WORLD_HEIGHT;
        }
        return false;
    }
    glm::vec4 atmosphere(glm::vec3 p,bool night) const {
        if(!resort()) return glm::vec4(0);
        const float x=p.x-mid,z=p.z-mid;
        float falls=0;
        for(int lip:{-478,-386,-326,-275}) {
            const float y=std::clamp(p.y,float(poolLevel(lip)),float(poolLevel(lip-1)));
            const float d=glm::length(glm::vec3(x-streamX(float(lip)),p.y-y,z-lip));
            falls=std::max(falls,1.f-d/96.f);
        }
        float surf=0;
        if(std::abs(p.y-160)<52) {
            for(int i=0;i<8;i++){
                const float angle=i*0.78539816f;
                for(int radius:{16,48,88}) {
                    int h=land(int(p.x+radius*std::cos(angle)),int(p.z+radius*std::sin(angle))).ground;
                    if(h<160) {surf=std::max(surf,1.f-radius/110.f); break;}
                }
            }
            surf*=1.f-std::abs(p.y-160)/52.f;
        }
        float town=std::clamp(1.f-glm::length(glm::vec3(x*0.58f,p.y-164,z))/120.f,0.f,1.f);
        float insects=night && p.y>160 && p.y<460 ? 0.052f : 0.f;
        return {0.41f*surf,0.55f*falls,insects,town*(night?0.055f:0.22f)};
    }
    // A wet cell is eligible only on the sea shelf. Reserve two water
    // voxels above every patch so the water surface and bobbers stay clear.
    void carveSection(uint16_t* vox,int x0,int z0,int y0,
                      const std::vector<TerrainColumn>& cols) const override {
        constexpr int D=VOXEL_DIM;
        if(!resort() || y0>158 || y0+D<=141) return;
        const uint16_t corals[]={gRegistry.getIDByName("reef_coral"),gRegistry.getIDByName("reef_amber"),gRegistry.getIDByName("reef_blue")};
        const auto grass=gRegistry.getIDByName("sea_grass");
        for(int i=0;i<D;i++) for(int j=0;j<D;j++) {
            const auto& c=cols[size_t(i)*D+j];
            const int depth=160-c.ground;
            if(c.waterLevel!=160 || c.top!=BLOCK_SAND || depth<5 || depth>19 || c.deckY>=160) continue;
            int x=x0+i,z=z0+j;
            uint32_t key=uint32_t(x/12)*0x9e3779b9u ^ uint32_t(z/12)*0x85ebca6bu ^ uint32_t(phase*1000);
            key^=key>>16; key*=0x7feb352du; key^=key>>15;
            int a=x%12-4-int(key%4), b=z%12-4-int((key>>5)%4);
            int r=a*a+b*b;
            if(r>20 || key%5==0) continue;
            uint32_t fleck=(key^uint32_t(x*719+z*37))*0x45d9f3bu;
            int h=0;
            uint16_t id=limestone;
            if(r<7) h=1+(r<3);
            else if((fleck>>16)%4==0) { id=grass; h=1; }
            if(r<=10 && key%3!=0 && (a==0 || b==0 || (b==1 && std::abs(a)==2))) {
                id=corals[(key>>12)%3];
                h=std::min(depth-2, 2+(r==0?2:r>=4?1:0)+int((fleck>>20)%2));
            }
            for(int k=0;k<h;k++) {
                const int y=c.ground+k-y0;
                if(y<0 || y>=D) continue;
                auto& cell=vox[Chunk::index(i,y,j)];
                if(id && cell==BLOCK_WATER) {
                    // Stone base, raised branches and contrasting tips.
                    if(id==grass || id==limestone) cell=id;
                    else if(k==0) cell=limestone;
                    else cell=(k==h-1 && r>=4)?corals[0]:id;
                }
            }
        }
    }
    bool rockInCell(int,int,RockPlace&) const override { return false; }
    glm::ivec3 spawnPoint(int,int) const override { return {mid,164,mid+72}; }
    static bool dock(int x,int z) {
        return (x>=48 && x<64 && z>=96 && z<217) ||
               (x>=64 && x<114 && z>=140 && z<185) ||
               (x>=16 && x<96 && z>=205 && z<217);
    }
    TerrainColumn land(int wx,int wz) const {
        float x=float(wx-mid), z=float(wz-mid);
        // Extend the northern mountain behind the wider beach. Preserve the inlet under the pier.
        if (resort()) {
            const float inlet = std::clamp((std::abs(x-64.f)-54.f)/112.f,0.f,1.f);
            x /= 2.35f;
            z /= z<0 ? 4.6f : 1.f+.32f*inlet;
        }
        float waves=std::sin(x*.028f+phase)*std::cos(z*.037f)+.48f*std::sin((x+z)*.071f);
        float coast=std::sqrt(x*x*.56f+(z+85)*(z+85))-209-9*waves;
        // Sand spits at either end enclose the swimming cove.
        auto radius=[&](float a,float b){ return std::hypot(x-a,z-b); };
        coast=std::min({coast,radius(-190,34)-104-6*waves,radius(188,18)-104-6*waves,
                        radius(-362,-92)-42-5*waves,radius(313,132)-29-3*waves});
        if (x>=-176 && x<=176 && z>=-84 && z<=98) coast=std::min(coast,-12.f);
        float hill=std::max(0.f,1.f-radius(-22,-167)/149.f);
        float relief=hill*hill*129+std::max(0.f,1-radius(135,-120)/99.f)*53;
        relief*=std::clamp((-z-65)/48,0.f,1.f);
        if (resort()) {
            if (std::abs(wx-mid)<=365 && wz-mid>=-186 && wz-mid<=42) coast=std::min(coast,-12.f);
            // Broad shoulders rise from the coastal rim, with a flat setback
            // behind the apartments. A high central summit and two lower spurs.
            float inland=std::max(float(mid-wz-182),std::min(float(std::abs(wx-mid)-370),float(mid-wz-40)));
            float foot=std::clamp(std::min(inland,(-coast-4.f)*3.f)/145.f,0.f,1.f);
            float peak=std::max({0.f,1.f-radius(-16,-152)/148.f,
                            .69f-radius(107,-129)/95.f,.57f-radius(-127,-117)/92.f});
            relief=foot*(57+353*peak+14*std::sin(x*.11f+z*.051f)+9*std::cos(z*.17f));
            // Shape a broad east shoulder under the traverses so they cross
            // the slope instead of cutting a sequence of deep parallel trenches.
            float east=float(wx-mid), north=float(mid-wz);
            float ramp=std::clamp((north-188)*.82f,0.f,398.f);
            float across=std::clamp(std::min((east+208)/125.f,(448-east)/140.f),0.f,1.f);
            float blend=across*std::clamp((820-north)/160.f,0.f,1.f)*std::clamp((north-180)/60.f,0.f,1.f);
            float shelf=ramp*(1.f+.046f*waves)+std::min(ramp*.15f,9.f)*std::sin(x*.083f+z*.17f);
            relief+=(shelf/(1+.14f*waves)-relief)*blend*.88f;
            float cap=std::clamp((100.f-std::hypot(float(wx-mid+38),float(wz-mid+699)))/70.f,0.f,1.f);
            relief+=(410.f/(1+.14f*waves)-relief)*cap*cap*(3-2*cap);
        }
        TerrainColumn c;
        c.ground=164-int(std::clamp((coast+10)*.36f,0.f,64.f))+int(relief*(1+.14f*waves));
        c.waterLevel=160;
        c.top=c.ground>167 ? BLOCK_GRASS : BLOCK_SAND;
        if (resort() && c.ground>167) c.eco=island::CaribbeanMountain;
        c.sub=c.top==BLOCK_GRASS ? BLOCK_DIRT : BLOCK_SAND;
        if (resort() && c.ground==164) c.top=promenade(wx-mid,wz-mid,c.top);
        if (dock(wx-mid,wz-mid)) {
            c.deckY=163;
            if(resort()) c.deck=boards;
            if ((wx-mid)%12==0 && (wz-mid)%12==0) { c.ground=164; c.top=c.sub=c.deep=BLOCK_PLANKS; }
        }
        return c;
    }
    glm::vec2 flowAt(int wx,int wz) const override {
        int x=wx-mid,z=wz-mid;
        if (!resort() || z<-563 || z>-222 || x<-108 || x>-28 || streamEdge(x,z)>0.f) return {};
        return glm::normalize(glm::vec2(.385f*std::cos(z*.035f),1.f));
    }
    TerrainColumn column(int wx,int wz) const override {
        TerrainColumn c=land(wx,wz);
        const int x=wx-mid,z=wz-mid;
        if (!resort() || z>-100) return c;
        const int raw=c.ground;
        bool rock=false;
        if (raw>175) {
            const int dx=land(wx+4,wz).ground-raw, dz=land(wx,wz+4).ground-raw;
            rock=dx*dx+dz*dz>=25;
        }
        if (x>=-135 && x<=-3 && z>=-593 && z<=-192) {
            float edge=streamEdge(x,z);
            int level=poolLevel(z);
            if (edge<=0.f) {
                // The lip's full water face meets the next pool. Mesher::findFalls
                // supplies the existing spray and animated waterfall material.
                c.waterLevel=level;
                c.ground=std::min(level-4-int(std::min(7.f,-edge*.45f)),poolLevel(z+1)-2);
                c.top=darkStone; c.strata=2; c.eco=decor::ECO_NONE;
                return c;
            }
            if (edge<28.f) {
                float u=edge/28.f;
                int bank=level+2+int(edge*.5f);
                // Round the rim beside the plunges. The channel itself retains
                // a sharp drop so the waterfall mesher sees one continuous lip.
                for(int lip : {-478,-386,-326,-275}) if(z>=lip && z<lip+14)
                    bank+=int((poolLevel(lip-1)-level)*(1.f-(z-lip)/14.f));
                c.ground=int(bank+(raw-bank)*u*u*(3-2*u));
                rock=true;
            }
        }
        float grade=0.f;
        float d=paths.at(x+.5f,z+.5f,grade);
        if (d<GradedRoads::TRAIL_HALF+GradedRoads::BANK) {
            if(z>=-169) grade=164.f;
            float bank=std::max(0.f,d-GradedRoads::TRAIL_HALF);
            float graded=grade+std::clamp(float(c.ground)-grade,-bank,bank);
            // Fade the cut beyond the walkable strip, including on steep faces.
            float t=bank/GradedRoads::BANK;
            c.ground=int(std::round(graded+(c.ground-graded)*t*t*(3-2*t)));
            if(d<GradedRoads::TRAIL_HALF-.5f+treeNoise.GetNoise(x*20.f,z*20.f)) {
                c.top=dirtPath; c.sub=BLOCK_DIRT; c.eco=decor::ECO_NONE;
                return c;
            }
            if(std::abs(raw-c.ground)>5) rock=true;
        }
        if(rock) {
            c.strata=2;
            c.strataOff=int8_t(4*std::sin(x*.012f)+3*std::sin(z*.02f));
            c.top=((c.ground+c.strataOff)/9)%4==0?darkStone:limestone;
            c.eco=decor::ECO_NONE;
        }
        return c;
    }
    int getSurfaceY(int x,int z) const override { auto c=column(x,z); return std::max(c.ground,c.deckY+1); }
    int baseY(glm::ivec2 at) const { return getSurfaceY(at.x,at.y); }
    std::vector<VillageSite> villageSites() const override {
        std::vector<VillageSite> lots;
        auto put=[&](int x,int z,const char* part){lots.push_back({{mid+x,mid+z},std::string("coast_")+part,true});};
        put(-120,-61,"inn"); put(-30,-61,"ice"); put(57,-61,"store");
        if (resort()) put(123,-61,"soup");                       // (the cook-shack, between two palms)
        put(-58,3,"fish"); put(10,3,"cafe"); put(99,9,"bar"); put(69,143,"repairs");
        if (resort()) put(GATE_X-PAVILION_RADIUS,GATE_Z-PAVILION_RADIUS,"pavilion");
        else put(-160,0,"bar");
        for (int x : {-148,-108,-68,-28}) for (int z : {52,85}) {
            put(x,z,"shade"); put(x-5,z+5,"lounger"); put(x+10,z+5,"lounger");
        }
        for (int x : {-82,-10,51,85,126}) put(x,52,"table");
        for (int x : {151,186,210}) put(x,55,"palm");
        if(resort()) for(int x:{-175,-94,70,154}) put(x+10,10,"banana");
        put(186,18,"palm"); put(203,-17,"palm"); put(-209,25,"palm");
        put(-192,72,"palm"); put(156,84,"palm"); put(113,78,"shade");
        put(108,85,"lounger"); put(124,85,"lounger");
        for (int x : {-165,-63,21,119,154}) put(x,-48,"palm");
        for (int x : {-175,-94,70,154}) put(x,10,"palm");
        if (resort()) {
            for(int x : {-181,-82,-52,14,72,167}) {
                put(x,-6,"post");
                put(x,(x==-52 || x==14) ? 37 : 32,"post");
            }
            for(int x : {-178,-97,-50,16,107,166}) put(x,-76,"bench");
            for(int x : {-179,-94,-47,22,100,168}) put(x,-69,"planter");
            for(int x : {-323,-254,245,333}) put(x,6,"lantern");
            put(-166,40,"bench"); put(-115,40,"bench");
            put(48,112,"lantern"); put(59,112,"lantern");
            for (int x : {-215,-61,93}) put(x,-168,"apartment");
            put(-356,-55,"hotel"); put(234,-55,"hotel");
            for(int x : {-350,-309,-261,243,289,343}) {
                put(x,28,"palm_west");
                put(x,-88,"palm");
            }
            for(int x : {-228,-162,-78,76,155,228}) put(x,-93,"palm");
            // Palm groves on the two outer beaches leave room for player construction.
            for(int side : {-1,1}) for(int row=0;row<4;row++) for(int k=0;k<4;k++) {
                int x=side*(398+38*k+int(10*std::sin(phase+row*4+k)));
                int z=-90+row*59+int(13*std::cos(phase+k+side));
                if(getSurfaceY(mid+x,mid+z)==164) put(x,z,"palm");
            }
            for(int x : {-309,-267,254,296}) {
                put(x,56,"shade"); put(x-5,61,"lounger"); put(x+10,61,"lounger");
            }
        }
        // The original 16-chunk cove keeps its saved lot layout.
        if (resort()) return lots;
        for (int z=-252;z<=-87;z+=33) for(int x=-185;x<=180;x+=38) {
            int a=x+int(10*std::sin(phase+z+x)), b=z+int(6*std::cos(phase+x));
            if(getSurfaceY(mid+a,mid+b)>164) put(a,b,"palm");
        }
        return lots;
    }
};
