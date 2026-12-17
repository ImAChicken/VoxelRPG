// Headless checks for hair that swings (character/HairSim.h) and the bases' hair bones
// (data/avatars/<id>/hair_bones.bin, tools/avatars/hair_bones.py).
//
// Run from the repo root (it reads data/avatars).
#include "character/HairSim.h"
#include "character/AvatarPieces.h"
#include <cstdio>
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
                valid &= groom.mesh.kind==AvatarPart::Hair && !groom.mesh.idx.empty() &&
                         groom.mesh.idx.size()%3==0 && hair.bones()>0 && hair.bones()<=AV_HAIR_BONES;
                for (auto index:groom.mesh.idx) valid &= index<groom.mesh.v.size();
                for (const auto& v:groom.mesh.v) {
                    valid &= std::isfinite(v.x+v.y+v.z);
                    int total=0;
                    for (int k=0;k<4;k++) {
                        total+=v.weight[k];
                        valid &= v.bone[k]<AJ_COUNT+hair.bones();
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
    for (int mode:{0,4,5,6,7,8,9,10}) {
        AvatarStyle hair; hair.cut=mode; hair.fringe=2; hair.extension=3;
        std::ostringstream stream; hair.write(stream);
        AvatarStyle saved; saved.read(stream.str().substr(11));
        check(hair==saved,"hair mode round trip "+std::to_string(mode));
    }

    FavoriteLooks samples;
    samples.path = "data/avatars/looks.txt";
    samples.load();
    check(samples.list.size() == 4, "four showcase looks");
    Appearance legacy;
    legacy.style.dye=4;
    legacy.read("look_v","3");
    check(!legacy.isAvatar() && legacy.style==AvatarStyle{}, "old looks keep the OG body without style layers");
    AvatarStyle malformed;
    malformed.read("-42 7 9 bad");
    check(malformed.nose==0 && malformed.cheeks==3 && malformed.marks==5 && malformed.side==0,
          "style values stay in range");
    AvatarStyle all;
    all.read("6 3 5 2 1 3 5 4 5 2 3 3 3 2 3 2 3 2 3 4 1 3 3 4 2 2 2 4 4 2 2 2 2");
    check(!all.outer && !all.arms && !all.lower && !all.gaiters && !all.cut,"legacy wardrobe is empty");
    all.outer=3; all.arms=2; all.lower=1; all.gaiters=2;
    std::ostringstream fields;
    all.write(fields);
    AvatarStyle parsed;
    parsed.read(fields.str().substr(std::string("look_style=").size()));
    check(all==parsed && parsed.gaze==4 && parsed.extension==2, "style fields round trip in order");
    std::string invalid;
    for (int i=0;i<34;i++) invalid+="0 ";
    malformed.read(invalid+"90 -1 98 55");
    check(malformed.outer==5 && malformed.arms==0 && malformed.lower==4 && malformed.gaiters==2,
          "new wardrobe fields clamp independently");
    bool layered=true;
    for (int i=0;i<n;i++) {
        auto& b=gAvatars.bases[i];
        Appearance a=Appearance::starter(i);
        AvatarShape shape; avatarShape(b,a,shape);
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
        for (int cut:{1,2,3,5,6,7,8,9,10}) {
            tailored.style.cut=cut;
            AvatarPieces hair(b,shape,tailored);
            cuts &= hair.locks.size()==(cut<=3?4u:0u) && hair.mesh.v.size()>fitted.mesh.v.size()+500;
            auto maxBone=AJ_COUNT+2*hair.locks.size()+hair.cloth.points.size();
            for (auto& v:hair.mesh.v) {
                int sum=0;
                for (int k=0;k<4;k++) { sum+=v.weight[k]; cuts &= v.bone[k]<maxBone; }
                cuts &= sum==255 && std::isfinite(v.x+v.y+v.z);
            }
        }
        check(cuts,b.id+": sculpted cuts have expected chains and valid weights");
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
        }
        bool isolated=true;
        for (int* slot:{&a.style.outer,&a.style.arms,&a.style.lower,&a.style.gaiters}) {
            int count=slot==&a.style.outer?5:slot==&a.style.lower?4:slot==&a.style.gaiters?2:3;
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
    check(layered, "optional layers, independent iris, dyes and moving extensions on every base");
    for (const auto& item : samples.list) {
        const Appearance& sample=item.second;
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
