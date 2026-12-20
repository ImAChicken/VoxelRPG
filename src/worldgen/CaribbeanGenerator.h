#pragma once
#include "../chunk/TerrainGenerator.h"

// South-facing beach. The level apron is reserved for the hammer pieces.
class CaribbeanGenerator final : public TerrainGenerator {
    int mid;
    float phase;
    ::trees::Places palms;
    bool resort() const { return mid != 8*VOXEL_DIM; }
public:
    CaribbeanGenerator(int s, int chunks) : TerrainGenerator(s), mid(chunks*VOXEL_DIM/2), phase((s%997)*0.02f) {
        plantScale = largeScale = landmarkScale = 0;
        if (!resort()) return;
        plantScale = 1.f;
        // Match the palm model voxel for voxel. Separate short limbs allow a cut
        // section to disappear without losing the whole trunk's tube rendering.
        decor::Shape palm;
        for (int y=0;y<42;y+=3) {
            auto bend=[](int h){return h*h/540.f;};
            decor::Limb limb{{bend(y),float(y),0},{bend(y+3),float(y+3),0},
                              1.85f-y*.019f,1.85f-(y+3)*.019f,BLOCK_LOG_Y,{}};
            for (int j=y;j<y+3;j++) {
                int r=j<3?0:1;
                for(int x=-r;x<=r;x++) for(int z=-r;z<=r;z++)
                    limb.vox.push_back({int8_t(x+j*j/540),int8_t(z),int16_t(j),BLOCK_LOG_Y,0});
            }
            palm.limbs.push_back(std::move(limb));
        }
        const auto skeleton=::trees::build(palm);
        for(const auto& lot : villageSites()) if(lot.name=="coast_palm")
            palms.push_back({skeleton,{lot.at.x,baseY(lot.at),lot.at.y}});
    }
    void treesNear(int x0,int z0,int x1,int z1,::trees::Places& out) const override {
        TerrainGenerator::treesNear(x0,z0,x1,z1,out);
        for(const auto& p : palms) if(p.base.x+5>=x0 && p.base.x-1<=x1 &&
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
    int seaLevel() const override { return 160; }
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
    bool rockInCell(int,int,RockPlace&) const override { return false; }
    glm::ivec3 spawnPoint(int,int) const override { return {mid,164,mid+72}; }
    static bool dock(int x,int z) {
        return (x>=48 && x<64 && z>=96 && z<217) ||
               (x>=64 && x<114 && z>=140 && z<185) ||
               (x>=16 && x<96 && z>=205 && z<217);
    }
    TerrainColumn column(int wx,int wz) const override {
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
        }
        TerrainColumn c;
        c.ground=164-int(std::clamp((coast+10)*.36f,0.f,64.f))+int(relief*(1+.14f*waves));
        c.waterLevel=160;
        c.top=c.ground>167 ? BLOCK_GRASS : BLOCK_SAND;
        if (resort() && c.ground>167) c.eco=island::CaribbeanMountain;
        c.sub=c.top==BLOCK_GRASS ? BLOCK_DIRT : BLOCK_SAND;
        if (resort() && std::hypot(float(wx-mid-GATE_X),float(wz-mid-GATE_Z))<=29) c.top=BLOCK_PLANKS;
        if (dock(wx-mid,wz-mid)) {
            c.deckY=163;
            if ((wx-mid)%12==0 && (wz-mid)%12==0) { c.ground=164; c.top=c.sub=c.deep=BLOCK_PLANKS; }
        }
        return c;
    }
    int getSurfaceY(int x,int z) const override { auto c=column(x,z); return std::max(c.ground,c.deckY+1); }
    int baseY(glm::ivec2 at) const { return getSurfaceY(at.x,at.y); }
    std::vector<VillageSite> villageSites() const override {
        std::vector<VillageSite> lots;
        auto put=[&](int x,int z,const char* part){lots.push_back({{mid+x,mid+z},std::string("coast_")+part,true});};
        put(-120,-61,"inn"); put(-30,-61,"ice"); put(57,-61,"store");
        put(-58,3,"fish"); put(10,3,"cafe"); put(99,9,"bar"); put(69,143,"repairs");
        if (resort()) put(GATE_X-PAVILION_RADIUS,GATE_Z-PAVILION_RADIUS,"pavilion");
        else put(-160,0,"bar");
        for (int x : {-148,-108,-68,-28}) for (int z : {52,85}) {
            put(x,z,"shade"); put(x-5,z+5,"lounger"); put(x+10,z+5,"lounger");
        }
        for (int x : {-82,-10,51,85,126}) put(x,52,"table");
        for (int x : {151,186,210}) put(x,55,"palm");
        put(186,18,"palm"); put(203,-17,"palm"); put(-209,25,"palm");
        put(-192,72,"palm"); put(156,84,"palm"); put(113,78,"shade");
        put(108,85,"lounger"); put(124,85,"lounger");
        for (int x : {-165,-63,21,119,154}) put(x,-48,"palm");
        for (int x : {-175,-94,70,154}) put(x,10,"palm");
        if (resort()) {
            for (int x : {-215,-61,93}) put(x,-168,"apartment");
            put(-356,-55,"hotel"); put(234,-55,"hotel");
            for(int x : {-350,-309,-261,243,289,343}) {
                put(x,28,"palm");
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
