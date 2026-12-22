// Headless checks for hair that swings (character/HairSim.h) and the bases' hair bones
// (data/avatars/<id>/hair_bones.bin, tools/avatars/hair_bones.py).
//
// Run from the repo root (it reads data/avatars).
#include "character/HairSim.h"
#include "character/FaceMotion.h"
#include "character/FaceCue.h"
#include "character/AvatarPieces.h"
#include "character/Boardwalk.h"
#include "character/Wardrobe.h"
#include <cstdio>
#include <chrono>
#include <string>

static int failures = 0;
static void check(bool ok, const std::string& what) {
    std::printf("  %s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) failures++;
}

// a head at p (S world units a metre, no turn)
static glm::mat4 headAt(glm::vec3 p, float S) { return glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(S)); }

int main() {
    const float S = 39.37f;   // (inches: the world's)
    // a strand hanging 0.3 m straight down from the back of a head at the origin
    std::vector<std::vector<glm::vec3>> chain = { { { 0, 0, -0.1f }, { 0, -0.1f, -0.1f }, { 0, -0.2f, -0.1f }, { 0, -0.3f, -0.1f } } };
    {
        HairSim blown,slow;
        blown.setup(chain); slow.setup(chain);
        auto still=headAt(glm::vec3(0),S);
        for (int i=0;i<90;i++) {
            blown.step(still,{},1.f/60,{8,0,0});
            if (i%2) slow.step(still,{},1.f/30,{8,0,0});
        }
        auto tip=blown.points(0).back();
        check(tip.x>.003f*S && blown.points(0).front()==S*chain[0].front() &&
              glm::length(tip-slow.points(0).back())<.001f*S,"wind moves free ends at 30 and 60 Hz with roots pinned");
        for (int i=0;i<100;i++) blown.step(still,{},1.f/60);
        check(std::abs(blown.points(0).back().x)<.001f*S,"hair settles after gust");
        HairSim span;
        span.setup({{{0,0,0},{0,-.30f,0}}});
        glm::vec3 centre(.03f,-.15f,0);
        for (int i=0;i<60;i++) span.step(glm::mat4(1),{glm::vec4(centre,.05f)},1.f/60);
        auto end=span.points(0).back();
        check(glm::length(centre-end*glm::dot(centre,end)/glm::dot(end,end))>=.061f &&
              std::abs(glm::length(end)-.30f)<.003f,"shoulder between two clear endpoints blocks the span");
    }
    {
        HairSim fast,slow;
        fast.setup(chain); slow.setup(chain);
        auto at=headAt(glm::vec3(0),S);
        fast.step(at,{},0); slow.step(at,{},0);
        float error=0;
        for (int i=1;i<=120;i++) {
            auto moving=headAt(glm::vec3(std::min(i,60)*.024f,i<60?.3f*std::sin(i*.05236f):0.f,0)*S,S);
            fast.step(moving,{},1.f/60);
            if (i%2==0) {
                slow.step(moving,{},1.f/30);
                error=std::max(error,glm::length(fast.points(0).back()-slow.points(0).back())/S);
            }
        }
        check(error<.01f,"run, jump and stop trajectories agree within 1 cm at 30 and 60 Hz");
    }
    HairSim h; h.setup(chain);
    check(h.bones() == 3, "a chain of 4 points has 3 bones");

    std::printf("still head\n");
    for (int i = 0; i < 120; i++) h.step(headAt(glm::vec3(0.0f), S), {}, 1.0f / 60.0f);
    glm::vec3 tip = h.points(0)[3];
    check(glm::length(tip - glm::vec3(0, -0.3f, -0.1f) * S) < 0.02f * S, "the strand stays in its shape (tip within 2 cm)");
    bool ident = true;
    for (const glm::mat4& L : h.local()) for (int c = 0; c < 4; c++) if (glm::length(L[c] - glm::mat4(1.0f)[c]) > 0.02f) ident = false;
    check(ident, "at rest its bones are the head's (local ≈ identity)");

    std::printf("the head moves sideways, then stops\n");
    float lag = 0.0f; glm::vec3 head(0.0f);
    for (int i = 0; i < 20; i++) {                 // 1 m/s along +x for a third of a second
        head.x += S / 60.0f; h.step(headAt(head, S), {}, 1.0f / 60.0f);
        lag = std::max(lag, head.x - h.points(0)[3].x);
    }
    check(lag > 0.01f * S, "the tip lags behind the head (" + std::to_string(lag / S * 100.0f) + " cm)");
    for (int i = 0; i < 240; i++) h.step(headAt(head, S), {}, 1.0f / 60.0f);
    tip = h.points(0)[3];
    check(std::abs(tip.x - head.x) < 0.02f * S, "and settles back under it after 4 s");
    float len = glm::length(h.points(0)[1] - h.points(0)[0]);
    check(std::abs(len - 0.1f * S) < 0.002f * S, "its segments keep their length");

    std::printf("a sphere in the way\n");
    HairSim g; g.setup(chain);
    std::vector<glm::vec4> sph = { glm::vec4(0.0f, -0.2f * S, -0.08f * S, 0.06f * S) };   // round the strand's middle (a little in front)
    for (int i = 0; i < 180; i++) g.step(headAt(glm::vec3(0.0f), S), sph, 1.0f / 60.0f);
    bool outside = true;
    for (int j = 1; j < 4; j++) if (glm::length(g.points(0)[(size_t)j] - glm::vec3(sph[0])) < sph[0].w - 0.001f * S) outside = false;
    check(outside, "its points stay outside the sphere");

    std::printf("two linked strands\n");
    {   // side by side 6 cm apart; one longer so they swing differently: the link keeps them near their spacing
        std::vector<std::vector<glm::vec3>> two = { { { -0.03f, 0, -0.1f }, { -0.03f, -0.1f, -0.1f }, { -0.03f, -0.2f, -0.1f } },
                                                    { { 0.03f, 0, -0.1f }, { 0.03f, -0.15f, -0.1f }, { 0.03f, -0.3f, -0.1f } } };
        HairSim a, b; a.setup(two); b.setup(two, { { 0, 1 } });
        float worstA = 0, worstB = 0; glm::vec3 hp(0.0f);
        for (int i = 0; i < 90; i++) {
            hp.x += (i < 30 ? 1.5f : 0.0f) * S / 60.0f; hp.z += (i < 30 ? 1.0f : 0.0f) * S / 60.0f;
            a.step(headAt(hp, S), {}, 1.0f / 60.0f); b.step(headAt(hp, S), {}, 1.0f / 60.0f);
            worstA = std::max(worstA, std::abs(glm::length(a.points(1)[1] - a.points(0)[1]) - 0.06f * S));
            worstB = std::max(worstB, std::abs(glm::length(b.points(1)[1] - b.points(0)[1]) - 0.06f * S));
        }
        check(worstB < worstA, "linked, they keep closer to their spacing (" + std::to_string(worstB / S * 100) + " cm off, unlinked " + std::to_string(worstA / S * 100) + " cm)");
    }

    std::printf("a jump\n");
    h.step(headAt(glm::vec3(500.0f, 0, 0), S), {}, 1.0f / 60.0f);
    check(glm::length(h.points(0)[3] - (glm::vec3(500.0f, 0, 0) + glm::vec3(0, -0.3f, -0.1f) * S)) < 0.01f * S, "a teleport puts it back in shape at once");

    std::printf("the bases' hair bones\n");
    check(gClothing.load() && gClothing.get("outer",2).travel==0 && gClothing.get("lower",1).travel>0,"clothing material profiles load");
    check(gHairProfiles.load(),"haircut registry loads");
    int n = gAvatars.load("data/avatars");
    check(n >= 4, "the avatar bases load (" + std::to_string(n) + ")");
    check(gHairProfiles.styles.size()==29 && !gHairProfiles.styles.count("None"),
          "29 sculpted profiles, with Bald unchanged");
    for (const auto& base:gAvatars.bases) {
        bool valid=true, motion=true;
        int count=0;
        for (int id:gAvatars.hairChoices(&base)) {
            const auto& name=gAvatars.hairIds[id];
            if (name=="None") continue;
            auto it=gHairProfiles.styles.find(name);
            if (it==gHairProfiles.styles.end()) { valid=false; continue; }
            ++count;
            Appearance a=Appearance::starter((int)(&base-gAvatars.bases.data()));
            a.avHair=id;
            for (float size:{-1.f,0.f,1.f}) {
                a.head=size;
                a.style.dye=id%6; a.style.shine=id%2;
                AvatarShape shape; avatarShape(base,a,shape);
                AvatarPieces groom(base,shape,a,&it->second);
                HairSim hair; hair.setup(groom.locks);
                bool bangs=groom.bindFringe(AJ_COUNT+hair.bones());
                valid &= groom.mesh.kind==AvatarPart::Hair && !groom.mesh.idx.empty() &&
                         groom.mesh.idx.size()%3==0 && hair.bones()>0 && hair.bones()<=AV_HAIR_BONES;
                for (auto index:groom.mesh.idx) valid &= index<groom.mesh.v.size();
                for (const auto& v:groom.mesh.v) {
                    valid &= std::isfinite(v.x+v.y+v.z);
                    int total=0;
                    for (int k=0;k<4;k++) {
                        total+=v.weight[k];
                        valid &= v.bone[k]<AJ_COUNT+hair.bones()+int(bangs) && v.bone[k]<AV_SKIN;
                    }
                    valid &= total==255;
                }
                hair.gravity=2.6f; hair.maxBend=0.30f;
                for (int t=0;t<12;t++) hair.step(headAt(glm::vec3(t*0.15f,0,0),S),{},1.f/60);
                for (auto& m:hair.local()) for (int i=0;i<4;i++) for (int k=0;k<4;k++)
                    motion &= std::isfinite(m[i][k]);
            }
        }
        check(valid && count==29,base.id+": library geometry, weights and head extremes");
        check(motion,base.id+": simulated library chains remain finite");
    }
    for (int mode:{0,4,5,6,7,8,9,10,11,12,13,14}) {
        AvatarStyle hair; hair.cut=mode; hair.fringe=2; hair.extension=3;
        std::ostringstream stream; hair.write(stream);
        AvatarStyle saved; saved.read(stream.str().substr(11));
        check(hair==saved,"hair mode round trip "+std::to_string(mode));
    }

    FavoriteLooks samples;
    samples.path = "data/avatars/looks.txt";
    samples.load();
    check(samples.list.size() >= 22, "showcase and island looks");
    for(const auto& base:gAvatars.bases) {
        for(const auto& [key,tris]:std::map<std::string,size_t>{
            {"amethyst",6632},{"maple",214},{"maple_skirt",220},{"indigo",282},
            {"haori",70},{"indigo_pants",166},{"steel",1412},{"plate",492},
            {"forest",6886},{"boots",5784}}) {
            auto piece=wardrobe::get(key,base.id);
            check(piece && piece->mesh.v.size()==tris*3 && piece->image.ok(),key.c_str());
        }
    }
    {
        AvatarStyle style{};
        style.cut=15; style.outer=10; style.lower=8;
        std::string items;
        auto append=[&](const char* name){items+=name;};
        wardrobe::selected(style,false,append);
        check(items=="amethystindigohaoriindigo_pants","layered traveler");
        items.clear();
        style.suit=1;
        wardrobe::selected(style,true,append);
        check(items.empty(),"suit and headwear suppress wardrobe");
    }
    for(const auto& base:gAvatars.bases) {
        int id=int(&base-gAvatars.bases.data());
        Appearance test=Appearance::starter(id);
        test.avTop=0;
        test.style=AvatarStyle{};
        test.style.outer=8;
        const auto band=gClothing.get("outer",8).fit;
        bool covered=false,open=true;
        for(auto& q:base.find(AvatarPart::Body,"")->v) {
            covered |= band.covers(q,base);
            if(q.y>=base.rest[AJ_NECK].y || q.y<=base.rest[AJ_PELVIS].y)
                open &= !band.covers(q,base);
        }
        check(covered && open,base.id+" blouse coverage leaves neck and waist");
        float extent[2]{};
        for(int k=0;k<2;k++) {
            test.avBust=k?1.f:-1.f;
            if(id>1) test.avChest=test.avBust;
            AvatarShape shape;
            avatarShape(base,test,shape);
            AvatarPieces blouse(base,shape,test);
            bool valid=true;
            for(size_t i=blouse.garmentBegin;i<blouse.mesh.v.size();i++) {
                auto& v=blouse.mesh.v[i];
                int total=0;
                for(int j=0;j<4;j++) {
                    total+=v.weight[j];
                    valid &= v.bone[j]<AJ_COUNT;
                }
                valid &= total==255 && std::isfinite(v.x+v.y+v.z);
                if(std::abs(v.x)<.15f) extent[k]=std::max(extent[k],v.z);
            }
            check(valid,base.id+" fitted blouse skin weights");
        }
        if(!boardwalk::pack().faces.empty())
            check(extent[1]>extent[0]+.003f,base.id+" blouse follows torso size");
        test.style.lower=7;
        test.style.outer=9;
        AvatarShape shape;
        avatarShape(base,test,shape);
        for(std::string key:{"maple_skirt","maple","indigo","haori"}) {
            auto* part=wardrobe::get(key,base.id);
            if(!part) continue;
            ClothSim sim;
            auto copy=part->mesh.v;
            test.style.outer=(key=="indigo" || key=="haori")?10:9;
            bool changed=false;
            for(auto& q:copy) {
                auto p=avatarMove(base,shape,{q.x,q.y,q.z},q.bone,q.weight);
                q.x=p.x; q.y=p.y; q.z=p.z;
            }
            auto before=copy;
            wardrobe::fitPanels(key,copy,base,shape,test);
            for(size_t n=0;n<copy.size();n++) {
                auto& v=copy[n];
                changed |= v.x!=before[n].x || v.z!=before[n].z;
            }
            check(changed==(key!="maple_skirt"),base.id+" fit only upper panels "+key);
            wardrobe::drape(key,copy,shape,test.style,sim,AJ_COUNT);
            bool moves=false,valid=true;
            for(auto& q:copy) {
                valid &= std::isfinite(q.x+q.y+q.z);
                int total=0;
                for(int i=0;i<4;i++) {
                    total+=q.weight[i];
                    valid &= q.bone[i]<AJ_COUNT+sim.points.size();
                    moves |= q.bone[i]>=AJ_COUNT && q.weight[i]!=0;
                }
                valid &= total==255;
            }
            check(valid && moves,base.id+" drape weights "+key);
        }
    }
    if (samples.list.size()>=7) {
        FavoriteLooks saved;
        saved.path=std::filesystem::temp_directory_path()/
            ("voxel-presets-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".txt");
        auto custom=samples.list[6].second;
        bool ok=saved.put("Personal",custom);
        saved.load();
        ok &= saved.list.size()==1 && saved.list.front().second==custom;
        custom.style.cut=11;
        custom.style.lower=5;
        custom.style.suit=0;
        ok &= saved.put("Personal",custom);
        saved.load();
        ok &= saved.list.size()==1 && saved.list.front().second==custom;
        std::filesystem::remove(saved.path);
        check(ok,"presets save, update and reload with sculpted hair, frames and sweats");
    }
    Appearance legacy;
    legacy.style.dye=4;
    legacy.read("look_v","3");
    check(!legacy.isAvatar() && legacy.style==AvatarStyle{}, "old looks keep the OG body without style layers");
    AvatarStyle oldPaint;
    oldPaint.read(std::string("0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 2 4 0"));
    check(oldPaint.beard==4 && oldPaint.moustache==2 && !oldPaint.beard3D && !oldPaint.moustache3D,
          "existing facial hair saves keep their painted finish");
    Appearance wide;
    wide.read("look_v","3");
    wide.read("look_avshape","0.12 3.35 0.50 -0.22 -0.48 0.14 -0.35 0.15 0");
    check(wide.avChest==.12f && wide.avWaist==3.35f && wide.avThighs==.5f &&
          wide.avArmLen==-.22f && wide.avLegLen==-.48f && wide.avNeck==-.35f,
          "extended waist preserves neighbouring shape values");
    AvatarStyle malformed;
    malformed.read("-42 7 9 bad");
    check(malformed.nose==0 && malformed.cheeks==3 && malformed.marks==5 && malformed.side==0,
          "style values stay in range");
    AvatarStyle all;
    all.read("6 3 5 2 1 3 5 4 5 2 3 3 3 2 3 2 3 2 3 4 1 3 3 4 2 2 2 4 4 2 2 2 2");
    check(!all.outer && !all.arms && !all.lower && !all.gaiters && !all.cut,"legacy wardrobe is empty");
    all.outer=3; all.arms=2; all.lower=1; all.gaiters=2;
    std::ostringstream fields;
    all.hairline=-2; all.temples=4; all.tintOn={1,1,1};
    all.tintRGB[0]={1,2,3}; all.tintRGB[1]={127,128,129}; all.tintRGB[2]={252,253,254};
    check(all.hairRise({.34f,.2f,0})>all.hairRise({0,.2f,0}) && all.hairRise({0,.2f,-.4f})==0,
          "recession lifts temples independently and leaves rear hair fixed");
    all.bellyDepth=-2; all.browAngle=4; all.browWeight=1; all.beardLength=3;
    all.customBeard=1; all.beardColour={0,128,255};
    all.write(fields);
    AvatarStyle parsed;
    parsed.read(fields.str().substr(std::string("look_style=").size()));
    check(all==parsed && parsed.gaze==4 && parsed.extension==2, "style fields round trip in order");
    parsed.read("0");
    check(!parsed.ears && !parsed.gloves && !parsed.hairline && !parsed.temples && !parsed.tintOn[0] && !parsed.tintOn[1] && !parsed.tintOn[2],
          "old presets retain authored hair and colours");
    check(!parsed.customBeard && !parsed.browAngle && !parsed.bellyDepth && !parsed.beardLength,"legacy grooming defaults");
    std::string invalid;
    for (int i=0;i<34;i++) invalid+="0 ";
    malformed.read(invalid+"90 -1 98 55");
    check(malformed.outer==13 && malformed.arms==0 && malformed.lower==10 && malformed.gaiters==3,
          "new wardrobe fields clamp independently");
    bool layered=true;
    for (int i=0;i<n;i++) {
        auto& b=gAvatars.bases[i];
        for(auto key:{"legs/net","legs/net_tights","under/surf","under/reef"}) {
            auto it=b.layer.find(key);
            check(it!=b.layer.end() && std::count(it->second.begin(),it->second.end(),1)>0,b.id+": "+key);
        }
        Appearance a=Appearance::starter(i);
        AvatarShape shape; avatarShape(b,a,shape);
        std::vector<GearLook> kit;
        for (const char* name:{"helmet","cuirass","gauntlets","greaves","boots","pack"}) kit.push_back({name});
        Appearance original=a;
        original.style.cut=3; original.style.suit=1; original.avShoes=1; original.style.wings=4; original.style.gloves=1; original.style.ears=2; original.style.gaiters=3;
        auto resolved=avatarOutfit(original,kit);
        check(!resolved.style.cut && !resolved.style.suit && !resolved.avShoes && !resolved.style.wings && !resolved.style.gloves && !resolved.style.ears && !resolved.style.gaiters &&
              avatarOutfit(original,{})==original,b.id+": equipment masks only occupied cosmetics");
        CharacterModel dressedModel=CharacterModel::build(a);
        avatarFitModel(b,shape,dressedModel,0);
        avatarEquip(b,shape,dressedModel,kit);
        bool finite=!dressedModel.parts[B_HEAD].empty() && !dressedModel.parts[B_SPINE].empty();
        for (const auto& part:dressedModel.parts)
            for (auto& v:part) finite &= std::isfinite(v.x+v.y+v.z);
        check(finite,b.id+": equipped mesh follows the fitted skeleton");
        HairFit bounds;
        bounds.reset(shape);
        const auto& cuff=dressedModel.parts[B_ELBOW_L];
        float opening=0, wrist=0;
        for (const auto& v:cuff) {
            auto& width=v.y<-.8f*glm::length(shape.rest[AJ_HAND_L]-shape.rest[AJ_LARM_L])*dressedModel.avatarK?wrist:opening;
            width=std::max(width,std::abs(v.x));
        }
        check(wrist>0 && wrist<opening,b.id+": fitted gauntlet tapers at wrist");
        float bareRadius=bounds.radius[0];
        bounds.includeGear(shape,dressedModel);
        check(bounds.radius[0]>bareRadius && bounds.radius[1]>bareRadius,b.id+": pauldrons expand hair clearance");
        bool gradual=true;
        for (int row=1;row<HairFit::rows;row++)
            gradual &= std::abs(bounds.planes[2*row].w-bounds.planes[2*row-2].w)
                       <=.76f*(bounds.high-bounds.low)/(HairFit::rows-1)+1e-5f;
        check(gradual,b.id+": pack clearance ramps across neighbouring heights");
        dressedModel.parts[B_SHOULDER_R].clear();
        auto& panel=dressedModel.parts[B_SPINE];
        panel.clear();
        for (float y:{bounds.low,bounds.high,bounds.low}) {
            PartVertex v{};
            v.y=(y-shape.rest[AJ_SPINE1].y)*dressedModel.avatarK;
            v.z=(-.22f-shape.rest[AJ_SPINE1].z)*dressedModel.avatarK;
            v.x=panel.empty()?1.f:-1.f;
            panel.push_back(v);
        }
        bounds.reset(shape);
        bounds.includeGear(shape,dressedModel);
        check(bounds.radius[0]>bareRadius && bounds.radius[1]==bareRadius && bounds.planes[8].w>.23f,
              b.id+": one shoulder and the middle of a long pack edge");
        bounds.reset(shape);
        AvatarVertex jacket{};
        jacket.y=glm::mix(bounds.low,bounds.high,.5f);
        jacket.bone[0]=AJ_SPINE2; jacket.z=-.195f;
        bounds.include(shape,jacket);
        bool enclosed=bounds.planes[8].w>.20f && bounds.planes[10].w>.20f;
        jacket.bone[0]=AJ_HEAD; jacket.z=-1.f;
        bounds.include(shape,jacket);
        check(enclosed && bounds.planes[8].w<.23f,b.id+": jacket sets clearance on both slices, hair does not");
        Appearance outfit=a;
        outfit.style.outer=3; outfit.style.lower=1; outfit.style.arms=3; outfit.style.gaiters=1;
        outfit.style.wings=3; outfit.style.locks=2; outfit.style.extension=2;
        bool fitOK=true;
        for (float size:{-1.f,1.f}) for (int style:{1,2,3}) {
            Appearance look=a;
            look.avTop=1;
            look.avChest=look.avWaist=look.avThighs=look.avBust=size;
            look.style.outer=look.style.arms=style;
            look.style.lower=style==1?1:2;
            look.style.gaiters=style==2?2:1;
            AvatarShape fit; avatarShape(b,look,fit);
            AvatarPieces layers(b,fit,look);
            fitOK &= !layers.mesh.v.empty();
            for (auto& v:layers.mesh.v) {
                int total=0;
                for (int k=0;k<4;k++) {
                    total+=v.weight[k];
                    fitOK &= v.bone[k]<AV_SKIN;
                }
                fitOK &= total==255 && std::isfinite(v.x+v.y+v.z);
            }
        }
        check(fitOK,b.id+": fitted garments at both slider extremes");
        AvatarPieces dressed(b,shape,outfit);
        ClothSim simCloth=dressed.cloth;
        check(simCloth.points.size()==28 && AJ_COUNT+2*(dressed.locks.size()+dressed.tails.size())+
              simCloth.points.size()<=AV_SKIN,b.id+": layered clothing fits alongside hair and mantle");
        outfit.style.outer=2; outfit.style.arms=2; outfit.style.lower=0; outfit.style.gaiters=2;
        check(AvatarPieces(b,shape,outfit).cloth.points.empty(),b.id+": rigid plates need no cloth drivers");
        std::array<glm::mat4,AJ_COUNT> pose;
        auto place=[&](float x){ pose.fill(headAt(glm::vec3(x*S,0,0),S)); };
        auto tick=[&](float x){ place(x); simCloth.step(shape,pose,1.f/60); };
        for (int frame=0;frame<80;frame++) tick(0);
        Appearance tailored=a;
        tailored.style.arms=3; tailored.style.lower=1;
        AvatarPieces fitted(b,shape,tailored);
        int transitions=0, pleatWeights=0;
        for (const auto& q:fitted.mesh.v) {
            if ((q.bone[0]==AJ_UARM_L || q.bone[0]==AJ_UARM_R) &&
                q.bone[1]==q.bone[0]+1 && q.weight[0] && q.weight[1]) transitions++;
            if ((q.bone[1]==AJ_THIGH_L || q.bone[1]==AJ_THIGH_R) && q.weight[1]) pleatWeights++;
        }
        check(transitions>0 && pleatWeights>0,b.id+": sleeve and skirt share joint weights");
        tailored.style.wristL=3; tailored.style.sleevesR=2;
        check(AvatarPieces(b,shape,tailored).mesh.v.size()==fitted.mesh.v.size(),
              b.id+": sleeves cover wrist and arm gear");
        bool cuts=true;
        for (int cut:{1,2,3,5,6,7,8,9,10,11,12,13,14}) {
            tailored.style.cut=cut;
            AvatarPieces hair(b,shape,tailored);
            cuts &= hair.locks.size()==(cut==14?3u:cut<=3 || cut==11 || cut==13?4u:0u) && hair.mesh.v.size()>fitted.mesh.v.size()+500;
            auto maxBone=AJ_COUNT+2*hair.locks.size()+hair.cloth.points.size();
            bool sways=hair.bindFringe((int)maxBone);
            if (cut<=3) cuts &= sways;
            maxBone+=int(sways);
            cuts &= maxBone<=AV_SKIN;
            for (auto& v:hair.mesh.v) {
                int sum=0;
                for (int k=0;k<4;k++) { sum+=v.weight[k]; cuts &= v.bone[k]<maxBone; }
                cuts &= sum==255 && std::isfinite(v.x+v.y+v.z);
            }
        }
        check(cuts,b.id+": sculpted cuts have expected chains and valid weights");
        auto gust=simCloth;
        bool deflected=false,limited=true;
        for (int frame=0;frame<80;frame++) gust.step(shape,pose,1.f/60,{10,0,0});
        for(size_t i=0;i<gust.points.size();i++) {
            auto& point=gust.points[i];
            deflected |= point.offset.x>simCloth.points[i].offset.x+.001f;
            limited &= glm::length(point.offset)<=point.fabric.travel+.0001f;
        }
        check(deflected && limited,b.id+": crosswind moves cloth within material travel");
        auto settled=simCloth;
        tick(0.06f);
        float motion=0,restError=0;
        bool bounded=true;
        for (int frame=0;frame<120;frame++) {
            for (size_t k=0;k<simCloth.points.size();k++) {
                auto& p=simCloth.points[k];
                bounded &= glm::length(p.offset)<=p.fabric.travel+0.0001f;
                float diff=glm::length(p.offset-settled.points[k].offset);
                if (p.skirt) motion=std::max(motion,diff);
                if (frame==119) restError=std::max(restError,diff);
            }
            tick(0.06f);
        }
        check(bounded && motion>0.01f && restError<0.003f,b.id+": hem lags, stays bounded and settles");
        tick(25);
        bool reset=true;
        for (auto& p:simCloth.points) reset &= glm::length(p.offset)<0.012f;
        check(reset,b.id+": teleport clears fabric momentum");
        auto slow=settled, fast=settled;
        for (int frame=1;frame<=60;frame++) {
            place(frame*0.002f);
            fast.step(shape,pose,1.f/60);
            if (frame%2==0) slow.step(shape,pose,1.f/30);
        }
        bool consistent=true;
        for (size_t k=0;k<fast.points.size();k++)
            consistent &= glm::length(fast.points[k].offset-slow.points[k].offset)<0.001f;
        check(consistent,b.id+": same straight motion at 30 and 60 fps");
        place(0);
        glm::vec3 pivot=shape.rest[AJ_THIGH_L];
        pose[AJ_THIGH_L]=glm::translate(glm::rotate(glm::translate(pose[AJ_THIGH_L],pivot),
            -0.81f,glm::vec3(1,0,0)),-pivot);
        for (int frame=0;frame<10;frame++) settled.step(shape,pose,1.f/60);
        float contact=0;
        for (auto& p:settled.points) if (p.skirt) contact=std::max(contact,glm::length(p.offset));
        check(contact>0.02f,b.id+": raised thigh displaces the pleats");

        AvatarPieces plain(b,shape,a);
        layered &= plain.mesh.idx.empty();
        for (int top:{4,5}) for (int lower:{3,4}) {
            Appearance set=a;
            set.style.outer=top; set.style.lower=lower;
            std::ostringstream out;
            set.style.write(out);
            AvatarStyle saved; saved.read(out.str().substr(11));
            AvatarPieces imported(b,shape,set);
            const auto& tex=imported.palette;
            bool ok=saved==set.style && tex.h>1 && int(tex.px.size())==4*tex.w*tex.h;
            int textured=0;
            for (auto& v:imported.mesh.v) {
                if (v.v) ++textured;
                int total=0;
                for (int k=0;k<4;k++) {
                    total+=v.weight[k];
                    ok &= v.bone[k]<AJ_COUNT+imported.cloth.points.size();
                }
                ok &= total==255 && std::isfinite(v.x+v.y+v.z);
            }
            if (top==5 && lower==4) {
                // The OBJ pieces share source UVs but have separate dye rows.
                float hip=shape.rest[AJ_PELVIS].y;
                float height=shape.rest[AJ_NECK].y-hip;
                float hem=hip+height, waist=hip-height;
                for (auto& v:imported.mesh.v) {
                    float row=v.v*tex.h/65535.f;
                    if (row>=561) waist=std::max(waist,v.y);
                    else if (row>=281) hem=std::min(hem,v.y);
                }
                check(tex.h==841 && hem>hip && waist>hem && waist<hip+.20f*height,
                      b.id+": Harbor hem overlaps only the Trail waistband");
            }
            int tris=(top==4?1738:4858)+(lower==3?710:11225);
            check(ok && textured>=tris*3*99/100,b.id+": imported outfit topology, palette and binding");
        }
        for (float length:{-1.f,1.f}) {
            Appearance look=a;
            look.avNeck=length;
            look.style.suit=1;
            look.style.jacket=2;
            look.style.noTie=1;
            AvatarShape fit; avatarShape(b,look,fit);
            AvatarPieces shirt(b,fit,look);
            float neck=fit.rest[AJ_NECK].y;
            float stand=glm::mix(neck,fit.rest[AJ_HEAD].y,.44f);
            float span=0;
            int points=0;
            for (auto& v:shirt.mesh.v) if (std::abs(v.y-stand)<.0001f) {
                span=std::max(span,std::abs(v.x));
                ++points;
            }
            check(points>=24 && span>.03f && span<=.082f,b.id+": collar follows neck length");
        }
        for (int jacket=0;jacket<3;jacket++) for (int noTie=0;noTie<2;noTie++) {
            Appearance formal=a;
            auto& style=formal.style;
            style.suit=1; style.jacket=jacket; style.noTie=noTie;
            style.shirt={191,206,247}; style.tie={51,16,30};
            style.coat={35,45,64}; style.trousers={49,32,47};
            style.outer=5; style.lower=4; style.arms=3;
            std::stringstream data;
            formal.write(data);
            Appearance saved;
            std::string line;
            while (std::getline(data,line)) {
                auto eq=line.find('=');
                if (eq!=std::string::npos) saved.read(line.substr(0,eq),line.substr(eq+1));
            }
            AvatarPieces suit(b,shape,formal);
            bool valid=saved.style==style && suit.palette.h==1 && !suit.mesh.idx.empty();
            valid &= int(suit.cloth.points.size())==(jacket<2?2:0)+(!noTie && jacket!=0?1:0);
            for (auto& q:suit.mesh.v) {
                int total=0;
                for (int k=0;k<4;k++) {
                    total+=q.weight[k];
                    valid &= q.bone[k]<AJ_COUNT+suit.cloth.points.size();
                }
                valid &= total==255 && std::isfinite(q.x+q.y+q.z);
            }
            check(valid,b.id+": suit choices, colours, layers and weights");
            if (noTie) continue;
            // Measure diameters across the sleeve, independent of bone offset.
            bool tapered=true;
            for (int root:{AJ_UARM_L,AJ_UARM_R}) {
                const auto& j=shape.rest;
                auto forearm=j[root+2]-j[root+1];
                auto side=glm::normalize(glm::cross(glm::vec3(0,0,1),j[root+2]-j[root]));
                auto width=[&](float t) {
                    float lo=10,hi=-10;
                    for (auto& q:suit.mesh.v) if (q.bone[0]==root) {
                        auto delta=glm::vec3(q.x,q.y,q.z)-j[root+1];
                        if (std::abs(glm::dot(delta,forearm)/glm::dot(forearm,forearm)-t)>.055f) continue;
                        float x=glm::dot(delta,side);
                        lo=std::min(lo,x); hi=std::max(hi,x);
                    }
                    return hi-lo;
                };
                float upper=width(.16f), mid=width(.42f), wrist=width(.93f);
                tapered &= wrist>0 && wrist<mid && mid<upper && wrist<upper*.68f;
            }
            check(tapered,b.id+": both sleeves taper towards the wrist");
        }
        bool formOK=true;
        Appearance sculpt;
        sculpt.style.nose=2;
        AvatarShape neutral;
        avatarShape(b,sculpt,neutral);
        const auto* faceMesh=b.find(AvatarPart::Face,"");
        for (int n:{-2,2}) {
            auto variant=sculpt;
            auto& s=variant.style;
            s.jawWidth=s.chinShape=s.cheekFill=s.noseSize=s.eyeSpacing=n;
            AvatarShape fit;
            avatarShape(b,variant,fit);
            int changed=0;
            for (auto& v:faceMesh->v) {
                glm::vec3 p=avatarMove(b,fit,{v.x,v.y,v.z},v.bone,v.weight);
                auto q=fit.sculpt(p);
                formOK &= neutral.sculpt(p)==p && std::isfinite(q.x+q.y+q.z);
                changed+=p!=q;
            }
            formOK &= changed>0 && fit.sculpt(fit.mouthAnchor)==fit.mouthAnchor;
            std::vector<uint8_t> before,after;
            gAvatars.faceTexture(b,sculpt,false,0,before);
            gAvatars.faceTexture(b,variant,false,0,after);
            formOK &= before!=after;
            s.beard=4; s.beard3D=1; s.glasses=3;
            AvatarPieces fittedFace(b,fit,variant);
            formOK &= !fittedFace.mesh.idx.empty();
            for (auto& v:fittedFace.mesh.v) formOK &= std::isfinite(v.x+v.y+v.z);
        }
        bool abdomen=true;
        for (int n:{-2,2}) {
            auto look=sculpt;
            look.style.bellyDepth=n;
            AvatarShape shape;
            avatarShape(b,look,shape);
            int moved=0;
            for (auto& v:b.find(AvatarPart::Body,"")->v) {
                glm::vec3 p(v.x,v.y,v.z);
                auto from=avatarMove(b,neutral,p,v.bone,v.weight);
                auto to=avatarMove(b,shape,p,v.bone,v.weight);
                abdomen &= from.x==to.x && from.y==to.y && (to.z-from.z)*n>=0;
                moved+=from.z!=to.z;
            }
            abdomen &= moved>0;
        }
        check(abdomen,b.id+": abdomen depth moves the front without widening the body");
        auto groomed=sculpt;
        auto& facial=groomed.style;
        facial.beard=4; facial.beard3D=1;
        AvatarPieces regular(b,neutral,groomed);
        facial.beardLength=3; facial.customBeard=1; facial.beardColour={230,34,101};
        AvatarPieces longer(b,neutral,groomed);
        bool extends=false;
        for(size_t i=0;i<std::min(regular.mesh.v.size(),longer.mesh.v.size());i++)
            extends |= longer.mesh.v[i].y<regular.mesh.v[i].y;
        check(extends && longer.palette.px!=regular.palette.px,b.id+": beard length and colour change sculpted hair");
        facial.beard3D=0;
        std::vector<uint8_t> natural,tinted;
        gAvatars.faceTexture(b,groomed,false,0,tinted);
        facial.customBeard=0;
        gAvatars.faceTexture(b,groomed,false,0,natural);
        check(tinted!=natural,b.id+": painted facial hair takes separate colour");
        facial.browWeight=2; facial.browAngle=3;
        gAvatars.faceTexture(b,groomed,false,0,tinted);
        check(tinted!=natural,b.id+": brow angle and thickness change face");
        check(formOK,b.id+": facial proportions keep mouth anchor and fit accessories");
        Appearance casual=a;
        casual.style={};
        casual.style.lower=5;
        AvatarPieces sweats(b,shape,casual);
        check(sweats.cloth.points.size()==2,b.id+": cloth folds on both sweatpant legs");
        std::vector<uint8_t> bare,painted,talking;
        gAvatars.faceTexture(b,casual,false,0,bare);
        bool distinct=true;
        for (int* slot:{&casual.style.beard,&casual.style.moustache,&casual.style.glasses}) {
            for (int option=1;option<=(slot==&casual.style.beard?5:3);option++) {
                *slot=option;
                gAvatars.faceTexture(b,casual,false,0,painted);
                gAvatars.faceTexture(b,casual,false,2,talking);
                if (slot==&casual.style.glasses) {
                    AvatarPieces framed(b,shape,casual);
                    distinct &= bare==painted && framed.mesh.idx.size()>sweats.mesh.idx.size();
                } else distinct &= bare!=painted;
                distinct &= painted!=talking;
            }
            *slot=0;
        }
        check(distinct,b.id+": facial accessories preserve speech");
        bool sculpted=true;
        for (int beard=0;beard<=5;beard++) for (int lip=0;lip<=3;lip++) {
            if (!beard && !lip) continue;
            Appearance look;
            look.style.beard=beard;
            look.style.moustache=lip;
            look.style.beard3D=look.style.moustache3D=1;
            AvatarPieces groom(b,shape,look);
            sculpted &= !groom.mesh.idx.empty();
            for (auto& p:groom.mesh.v)
                sculpted &= p.bone[0]==AJ_HEAD && p.weight[0]==255 && std::isfinite(p.x+p.y+p.z);
            for (int level=0;level<3;level++) {
                gAvatars.faceTexture(b,look,false,level,painted);
                gAvatars.faceTexture(b,Appearance{},false,level,bare);
                sculpted &= painted==bare;
            }
        }
        for (int beard3D:{0,1,2}) for (int lip3D:{0,1}) {
            Appearance combo;
            combo.style.moustache=2; combo.style.beard=5;
            combo.style.moustache3D=lip3D; combo.style.beard3D=beard3D;
            AvatarPieces groom(b,shape,combo);
            auto expected=combo;
            if (lip3D) expected.style.moustache=0;
            if (beard3D) expected.style.beard=0;
            gAvatars.faceTexture(b,combo,false,2,painted);
            gAvatars.faceTexture(b,expected,false,2,bare);
            sculpted &= bare==painted && groom.mesh.idx.empty()==(!lip3D && !beard3D);
        }
        check(sculpted,b.id+": sculpted facial hair is head bound and preserves speech pixels");
        bool isolated=true;
        for (int* slot:{&a.style.outer,&a.style.arms,&a.style.lower,&a.style.gaiters}) {
            int count=slot==&a.style.outer?7:slot==&a.style.lower?5:slot==&a.style.gaiters?3:3;
            for (int option=1;option<=count;option++) {
                *slot=option;
                AvatarPieces single(b,shape,a);
                isolated &= !single.mesh.idx.empty() && single.mesh.idx.size()%3==0;
                for (auto index:single.mesh.idx) isolated &= index<single.mesh.v.size();
            }
            *slot=0;
        }
        check(isolated,b.id+": every wardrobe piece works individually");
        auto old=a;
        a.style=all;
        AvatarPieces pieces(b,shape,a);
        layered &= pieces.locks.size()==4 && pieces.tails.size()==2 && a!=old;
        HairSim sim;
        sim.setup(pieces.locks);
        for (int t=0;t<30;t++) sim.step(headAt(glm::vec3(t*0.2f,0,0),S),{},1.f/60);
        layered &= sim.bones()==8 && std::isfinite(sim.points(3).back().x);
        std::vector<uint8_t> px,other;
        a.style.mask=0;
        gAvatars.faceTexture(b,a,false,0,px);
        a.style.iris={0,0,0};
        gAvatars.faceTexture(b,a,false,0,other);
        layered &= px!=other;
        AvatarImage base,dyed;
        gAvatars.wearTexture("Tee",0,base);
        gAvatars.wearTexture("Tee",0,dyed,&a.style);
        layered &= base.ok() && base.px!=dyed.px && base.px.size()==dyed.px.size();
    }
    for (const auto& base:gAvatars.bases) {
        Appearance a;
        a.style.mood=3;
        bool works=true;
        for (bool closed:{true,false}) {
            std::vector<uint8_t> rest,pose,open,again;
            gAvatars.faceTexture(base,a,closed,0,rest);
            for (int cue=1;cue<faceCue::Count;cue++) {
                gAvatars.faceTexture(base,a,closed,0,pose,glm::ivec3(0),cue);
                gAvatars.faceTexture(base,a,closed,2,open,glm::ivec3(0),cue);
                works &= pose!=rest && pose!=open;
            }
            gAvatars.faceTexture(base,a,closed,0,again);
            works &= again==rest && a.style.mood==3;
        }
        check(works,base.id+": speech poses blink, articulate and release to saved mood");
    }
    faceCue::Reactions fx;
    fx.step(.016f,100,100,100,100);
    fx.step(.016f,100,100,100,100);
    check(!fx.white(),"joining and unchanged health skip the hit flash");
    fx.step(.016f,90,15,100,100);
    auto pose=[&](int speech=0){return fx.pose(speech,false,false,false,false,false,false,false);};
    check(fx.white()>.6f && pose(1)==faceCue::Flinch,"damage temporarily overrides dialogue");
    fx.step(.1f,90,21,100,100);
    check(fx.white()>0 && fx.white()<.6f,"white fades after impact");
    fx.step(.11f,90,21,100,100);
    check(!fx.white() && pose()==faceCue::Tired && pose(1)==1,"fatigue holds through recovery and yields to speech");
    fx.step(.01f,95,32,100,100);
    check(!fx.white() && !pose(),"healing and recovered stamina restore the resting face");
    check(fx.pose(0,false,false,true,false,false,false,false)==faceCue::Surprised &&
          fx.pose(0,false,false,false,true,false,false,false)==faceCue::Focus &&
          fx.pose(0,false,false,false,false,true,false,false)==faceCue::Worried &&
          fx.pose(0,false,true,false,false,false,false,false)==faceCue::Tired &&
          fx.pose(0,false,false,false,false,false,true,false)==faceCue::Tired &&
          fx.pose(0,false,false,false,false,false,false,true)==faceCue::Angry,
          "fall, aim, burn, freeze, poison and attack reactions");
    fx.step(.01f,0,0,100,100);
    check(!fx.white() && !pose(1),"no lingering reactions on death");
    fx.step(.01f,100,100,100,100);
    check(!fx.white(),"revival does not flash");
    fx.step(.016f,90,100,100,90);
    check(!fx.white(),"losing max health to food expiry skips the flash");
    fx.observe(true,0);
    check(pose()==faceCue::Surprised && !fx.white(),"first sight surprises without damage flash");
    fx.step(.3f,90,100,100,90);
    fx.observe(true,.3f);
    check(pose()==faceCue::Focus,"sighting settles into focus");
    fx.step(.6f,90,100,100,90);
    fx.observe(false,2.9f); fx.observe(true,.1f);
    check(!pose(),"brief loss of sight cannot restart the alert");
    fx.observe(false,3); fx.observe(true,0);
    check(pose()==faceCue::Surprised,"calm interval rearms alert");
    fx.response.begin(faceCue::Beat::Parry);
    bool parry=pose()==faceCue::Focus;
    fx.step(.25f,90,100,100,90);
    check(parry && pose()==faceCue::Smug && !fx.white(),"clean parry settles into confidence");
    fx.response.begin(faceCue::Beat::Broken);
    fx.step(.016f,80,100,100,90);
    bool broke=pose()==faceCue::Flinch;
    fx.step(.25f,80,100,100,90);
    check(broke && pose()==faceCue::Worried,"guard break follows damage flinch");
    for (auto event:{faceCue::Beat::Block,faceCue::Beat::Dodge}) {
        fx.response.begin(event);
        bool braced=pose()==faceCue::Focus;
        fx.step(.4f,80,100,100,90);
        check(braced && !pose(),"defense returns to rest");
    }
    fx.motion(true,false,false);
    fx.step(.04f,80,100,100,90);
    fx.motion(false,true,false);
    check(pose()==faceCue::Grit && !fx.white(),"fast fall lands braced without a damage flash");
    fx.step(.20f,80,100,100,90);
    fx.motion(false,true,false);
    check(pose()==faceCue::Focus && pose(faceCue::Happy)==faceCue::Happy,"landing settles and yields to speech");
    fx.step(.3f,80,100,100,90);
    fx.motion(true,false,false);
    fx.motion(false,false,true);
    fx.motion(false,true,false);
    check(!pose(),"flight cancels a pending landing");
    fx.step(.01f,18,100,100,90);
    check(pose()==faceCue::Flinch && fx.white()>.6f,"critical hit keeps its flash and flinch");
    fx.step(.21f,18,100,100,90);
    check(pose()==faceCue::Grit && !fx.white(),"critical hit clenches after impact");
    fx.step(1.f,24,100,100,90);
    check(pose()==faceCue::Worried && pose(faceCue::Happy)==faceCue::Happy,"critical health holds through small heals and yields to speech");
    fx.step(.02f,32,100,100,90);
    check(pose()==faceCue::Relief && !fx.white(),"substantial recovery shows relief");
    fx.step(.7f,32,100,100,90);
    check(!pose(),"recovery releases to saved face");
    fx.step(.01f,0,0,100,90);
    fx.step(.01f,90,100,100,90);
    check(!pose() && !fx.white(),"revival skips recovery and damage cues");
    FaceMotion listener;
    listener.perform(.016f,42,0,0,true,true,false);
    bool leads=listener.smooth.x>0 && listener.head.y<5;
    for (int i=0;i<60;i++) listener.perform(1.f/60,42,0,0,true,true,false);
    check(leads && listener.head.y>25 && listener.head.y<29,"eyes lead a bounded listening turn");
    for (int i=0;i<60;i++) listener.perform(1.f/60,175,0,0,true,true,false);
    check(std::abs(listener.head.y)<.1f && !listener.pixels.x,"listener releases a target behind the body");
    for (int i=0;i<10;i++) listener.perform(1.f/60,0,0,1,true,true,false);
    check(listener.head.x>1 && listener.elbow<-1,"phrase onset nods with a restrained arm accent");
    for (int i=0;i<60;i++) listener.perform(1.f/60,0,0,1,true,true,false);
    check(std::abs(listener.head.x)<.1f && std::abs(listener.elbow)<.1f,"sustained speech does not pump the arms");
    FaceMotion resting;
    bool glanced=false;
    for (int i=0;i<330;i++) {
        resting.perform(1.f/60,0,0,0,false,true,false);
        glanced |= resting.pixels.x!=0 && resting.pixels.z>0;
    }
    check(glanced && !resting.pixels.x && !resting.pixels.z,"idle glance relaxes back to centre");
    FaceMotion tiredBreath;
    float peak=0;
    for (int i=0;i<120;i++) {
        tiredBreath.perform(1.f/60,0,0,0,false,true,true);
        peak=std::max(peak,std::abs(tiredBreath.inhale));
    }
    check(peak>1.5f && peak<=2.1f,"winded breathing is stronger but bounded");
    FaceMotion motion;
    for (int i=0;i<20;i++) motion.step(1.f/60,40,30,1);
    bool tracking=motion.pixels==glm::ivec3(2,-1,2);
    motion.step(1.f/60,40,30,0);
    tracking &= motion.pixels.z==2;
    for (int i=0;i<30;i++) motion.step(1.f/30,-40,-25,0);
    tracking &= motion.pixels==glm::ivec3(-2,1,0);
    for (int i=0;i<30;i++) motion.step(1.f/30,180,0,0);
    check(tracking && motion.pixels==glm::ivec3(0),"gaze limits, speech hold and return to authored face");
    bool moving=true;
    for (const auto& base:gAvatars.bases) {
        Appearance a;
        a.style.irisDesign=7;
        a.style.mood=3;
        std::vector<uint8_t> still,shift,lift;
        for (int level=0;level<3;level++) for (bool shut:{false,true}) {
            gAvatars.faceTexture(base,a,shut,level,still);
            gAvatars.faceTexture(base,a,shut,level,shift,{2,-1,0});
            gAvatars.faceTexture(base,a,shut,level,lift,{0,0,2});
            moving &= (still==shift)==shut && still!=lift;
            int mouthTop=int(128*(.5f-(base.mouth.y-base.faceCz)/base.faceW))-5;
            for (int i=128*mouthTop*4;i<int(still.size());i++)
                moving &= still[i]==shift[i] && still[i]==lift[i];
        }
    }
    check(moving,"all bases move brows and open eyes independently of talking mouths");
    bool poses=gAvatars.spriteNames.at("mouths").size()==16, eyes=true;
    for (const auto& base:gAvatars.bases) {
        Appearance a;
        std::vector<uint8_t> rest,soft,wide;
        for (int m=0;m<16;m++) for (int size=0;size<3;size++) {
            a.avMouth=m;
            a.style.lips=size;
            gAvatars.faceTexture(base,a,false,0,rest);
            gAvatars.faceTexture(base,a,false,1,soft);
            gAvatars.faceTexture(base,a,false,2,wide);
            poses &= rest!=soft && soft!=wide && rest!=wide;
        }
        for (int i=0;i<9;i++) {
            a.style.irisDesign=0;
            gAvatars.faceTexture(base,a,true,0,rest);
            gAvatars.faceTexture(base,a,false,0,soft);
            a.style.irisDesign=i+1;
            gAvatars.faceTexture(base,a,true,0,wide);
            eyes &= rest==wide;
            gAvatars.faceTexture(base,a,false,0,wide);
            if (i>0) eyes &= soft!=wide;
            std::stringstream saved;
            a.style.write(saved);
            AvatarStyle loaded;
            loaded.read(saved.str().substr(11));
            eyes &= loaded==a.style;
        }
    }
    check(poses,"16 distinct rest, soft and wide poses at every lip size and base");
    check(eyes,"iris swaps preserve blinks and survive look saves");
    check(layered, "optional layers, independent iris, dyes and moving extensions on every base");
    for (const auto& item : samples.list) {
        const Appearance& sample=item.second;
        if(item.first=="Mica - boardwalk") {
            check(sample.style.crest==4 && sample.avUnder==6 && sample.style.lower==6 && sample.style.outer==8 && sample.avEyes==25,"Mica layers");
            check(gAvatars.spriteNames.at("eyes").at(sample.avEyes)=="Boardwalk","Mica eye picker");
            auto display=avatarOutfit(sample,{});
            if(boardwalk::pack().faces.empty()) {
                check(display.style.outer==1 && display.style.lower==1,"Mica local artwork fallback");
            } else {
                auto& base=gAvatars.bases[sample.avatar];
                AvatarShape fit;
                avatarShape(base,sample,fit);
                AvatarPieces outfit(base,fit,display);
                check(outfit.mesh.idx.size()>1200 && outfit.palette.h>=129,"Mica source mesh and pixel atlas");
                std::vector<uint8_t> portrait,plain;
                gAvatars.faceTexture(base,sample,false,0,portrait);
                display.avEyes=8;
                gAvatars.faceTexture(base,display,false,0,plain);
                check(portrait!=plain,"Mica imported eye art");
            }
        }
        if(item.first=="Mica - lagoon") {
            check(sample.style.outer==13 && sample.avUnder==6 && !sample.style.lower,"open beach preset");
            if(!boardwalk::pack().faces.empty()) {
                const auto& base=gAvatars.bases[sample.avatar];
                AvatarShape shape;
                avatarShape(base,sample,shape);
                AvatarPieces open(base,shape,sample);
                auto original=sample;
                original.style.outer=8;
                AvatarPieces closed(base,shape,original);
                int cut=0;
                if(open.palette.px.size()==closed.palette.px.size())
                    for(size_t i=3;i<open.palette.px.size();i+=4)
                        if(!open.palette.px[i] && closed.palette.px[i]) cut++;
                check(cut>0 && open.mesh.idx.size()>0 && gClothing.get("outer",13).fit.coverHigh==0,
                      "open inset exposes swim layer and leaves body unmasked");
            }
        }
        if(item.first=="Solana - reef")
            check(sample.avLegs==7 && sample.avUnder==6,"Solana layers");
        if(item.first=="Archer") {
            auto& style=sample.style;
            check(style.cut==14 && style.ears==2 && style.gloves==1 && style.wings==4 &&
                  style.gaiters==3 && style.outer==6,"Archer wearable choices");
        }
        std::stringstream text;
        sample.write(text);
        Appearance copy;
        std::string line;
        while (std::getline(text,line)) {
            size_t eq=line.find('=');
            if (eq!=std::string::npos) copy.read(line.substr(0,eq),line.substr(eq+1));
        }
        check(copy==sample && text.str().size()<4096,item.first+" save and network look round trip");
        bool valid=true;
        for (int base=0;base<n;base++) {
            auto& B=gAvatars.bases[base];
            Appearance a=copy;
            a.avatar=base;
            std::vector<uint8_t> normal,blink,speak;
            gAvatars.faceTexture(B,a,false,0,normal);
            gAvatars.faceTexture(B,a,true,0,blink);
            gAvatars.faceTexture(B,a,false,1,speak);
            valid &= normal.size()==128*128*4 && normal!=blink && normal!=speak;
            for (float f : {-1.f,0.f,1.f}) {
                a.head=a.avWaist=a.avThighs=a.limbs=a.avNeck=f;
                AvatarShape shape;
                avatarShape(B,a,shape);
                AvatarPieces pieces(B,shape,a);
                valid &= !pieces.mesh.idx.empty() && pieces.mesh.idx.size()%3==0;
                int limit=AJ_COUNT+2*(int)(pieces.locks.size()+pieces.tails.size())+(int)pieces.cloth.points.size();
                valid &= limit<=AV_SKIN;
                for (auto& q:pieces.mesh.v)
                    valid &= q.bone[0]<limit && q.bone[1]<limit && q.bone[2]<limit && q.bone[3]<limit &&
                             q.weight[0]+q.weight[1]+q.weight[2]+q.weight[3]==255 &&
                             std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
            }
        }
        check(valid,item.first+" blink, speech and accessories on all bases at slider extremes");
    }
    for (const AvatarBase& B : gAvatars.bases) {
        int hairs = 0, rigged = 0, linked = 0; bool sane = true;
        for (const AvatarMesh& m : B.meshes) {
            if (m.kind != AvatarPart::Hair) continue;
            hairs++;
            auto it = B.hairRigs.find(m.name);
            if (it == B.hairRigs.end()) continue;
            rigged++; if (!it->second.links.empty()) linked++;
            int bones = 0; for (auto& c : it->second.chains) bones += (int)c.size() - 1;
            if (bones > AV_HAIR_BONES) sane = false;
            for (const auto& p : it->second.pts) {
                int sum = p[4] + p[5] + p[6] + p[7];
                if (sum != 255) sane = false;
                for (int j = 0; j < 4; j++) if (p[(size_t)j + 4] && p[(size_t)j] > bones) sane = false;
            }
        }
        check(rigged == hairs && hairs > 0, B.id + ": every hairstyle has its bones (" + std::to_string(rigged) + "/" + std::to_string(hairs) + ")");
        check(sane, B.id + ": weights add up and point at its own bones");
        check(linked > hairs / 2, B.id + ": most hairstyles have linked chains (" + std::to_string(linked) + ")");
        check(B.hairSpheres.size() >= 4, B.id + ": the spheres the hair stays out of (" + std::to_string(B.hairSpheres.size()) + ")");
    }
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
