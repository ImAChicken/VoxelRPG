#pragma once
#include "TorsoSurface.h"
#include <fstream>
#include <numeric>
#include <map>

namespace wardrobe {
struct Piece {
    AvatarImage image;
    AvatarMesh mesh;
    bool load(const std::string& key,const std::string& base) {
        const std::string stem="data/avatars/wardrobe/"+key;
        std::ifstream in(stem+"_"+base+".bin",std::ios::binary);
        uint32_t count=0;
        if(!in.read(reinterpret_cast<char*>(&count),4) || !count || count%3 || count>90000) return false;
        mesh.kind=key=="amethyst"?AvatarPart::Hair:AvatarPart::Wear;
        mesh.name=key;
        mesh.v.resize(count);
        if(!in.read(reinterpret_cast<char*>(mesh.v.data()),count*sizeof(AvatarVertex))) return false;
        for(const auto& v:mesh.v) {
            int sum=0;
            for(int i=0;i<4;i++) {
                if(v.bone[i]>=AJ_COUNT) return false;
                sum+=v.weight[i];
            }
            if(sum!=255 || !std::isfinite(v.x+v.y+v.z)) return false;
        }
        mesh.idx.resize(count);
        std::iota(mesh.idx.begin(),mesh.idx.end(),0u);
        return image.load(stem+".png");
    }
};

// Render-thread cache. Load only selected pieces, once per base.
inline const Piece* get(const std::string& key,const std::string& base) {
    static std::map<std::string,Piece> pieces;
    auto [it,added]=pieces.try_emplace(key+"_"+base);
    if(added && !it->second.load(key,base)) it->second=Piece{};
    return it->second.mesh.v.empty()?nullptr:&it->second;
}

template<class Emit> void selected(const AvatarStyle& s,bool covered,Emit emit) {
    if(s.cut==15 && !covered) emit("amethyst");
    if(s.suit) return;
    if(s.outer==9) emit("maple");
    if(s.outer==10) { emit("indigo"); emit("haori"); }
    if(s.outer==11) emit("steel");
    if(s.outer==12) emit("forest");
    if(s.lower==7) emit("maple_skirt");
    if(s.lower==8) emit("indigo_pants");
    if(s.lower==9) emit("plate");
    if(s.lower==10) emit("boots");
}


// The authored panels terminate at the shoulder seam. Keep the sleeves and
// everything below the sash free for the motion controls.
inline void fitPanels(const std::string& key,std::vector<AvatarVertex>& vertices,
                      const AvatarBase& base,const AvatarShape& shape,const Appearance& look) {
    if(key!="maple" && key!="indigo" && key!="haori") return;
    auto fit=gClothing.get("outer",look.style.outer).fit;
    if(!fit.strength) return;
    bool coat=key=="haori";
    if(coat) fit.thickness+=.026f;
    std::vector<glm::vec3> support;
    auto scan=[&](const AvatarMesh* mesh) {
        if(!mesh) return;
        for(const auto& v:mesh->v) {
            if(v.bone[0]>AJ_SPINE3 && v.bone[0]!=AJ_CLAV_L && v.bone[0]!=AJ_CLAV_R) continue;
            support.push_back(avatarMove(base,shape,{v.x,v.y,v.z},v.bone,v.weight));
        }
    };
    scan(base.find(AvatarPart::Body,""));
    if(look.avTop) scan(base.find(AvatarPart::Wear,avlook::TOPS[look.avTop]));
    TorsoSurface surface(base,shape,true);
    float hip=shape.rest[AJ_PELVIS].y,h=shape.rest[AJ_NECK].y-hip;
    for(auto& v:vertices) {
        float t=(v.y-hip)/h;
        float amount=glm::smoothstep(.15f,.41f,t)*(1-glm::smoothstep(.13f,.23f,std::abs(v.x)));
        if(amount<=0 || v.bone[0]>AJ_SPINE3) continue;
        float radius=std::hypot(v.x,v.z);
        if(radius<.005f) continue;
        glm::vec3 dir(v.x/radius,0,v.z/radius);
        // The outer shoulder needs the original sleeve cap height. Lower only
        // the stand beside the neck, tapering off before the clavicle.
        float collar=1-glm::smoothstep(.054f,.106f,std::abs(v.x));
        amount*=1-glm::smoothstep(.73f,.92f,t)*(1-collar);
        float drop=glm::smoothstep(.83f,1.12f,t)*amount*collar;
        v.y-=drop*(key=="maple"?.043f:.019f);
        float depth=.065f;
        for(auto& p:support) {
            float dy=std::abs(p.y-v.y);
            if(dy<.07f) depth=std::max(depth,glm::dot(dir,p)-std::max(0.f,dy-.02f));
        }
        auto p=surface.wrap({v.x,v.y,v.z},dir*depth,fit,v,amount,coat || look.avTop!=0);
        v.x=p.x; v.z=p.z;
    }
    // Each imported triangle owns its vertices, including the UV seams.
    for(size_t i=0;i+2<vertices.size();i+=3) {
        auto point=[&](int k){auto& v=vertices[i+k];return glm::vec3(v.x,v.y,v.z);};
        auto n=glm::cross(point(1)-point(0),point(2)-point(0));
        if(glm::dot(n,n)<1e-16f) continue;
        n=glm::normalize(n)*127.f;
        for(int k=0;k<3;k++) {
            auto& v=vertices[i+k];
            v.nx=int8_t(n.x); v.ny=int8_t(n.y); v.nz=int8_t(n.z);
        }
    }
}

// Split a share of a parent joint's influence onto a translated copy of that
// same joint. Preserve the original rest transform and the other influences.
// Only modify the renderer's shaped copy, never the shared asset cache.
inline void drape(const std::string& key,std::vector<AvatarVertex>& vertices,
                  const AvatarShape& shape,const AvatarStyle& style,ClothSim& sim,int first) {
    bool skirt=key=="maple_skirt", sleeves=key=="maple" || key=="indigo";
    if(!skirt && !sleeves && key!="haori") return;
    auto fabric=gClothing.get(skirt?"lower":"outer",skirt?style.lower:style.outer);
    if(fabric.travel<=0) return;
    fabric.travel*=skirt?.7f:.36f;
    const int count=skirt?4:2;
    int start=int(sim.points.size());
    if(first+start+count>AV_SKIN-1) return; // reserve the fringe
    const auto& rest=shape.rest;
    for(int i=0;i<count;i++) {
        int parent=sleeves?(i?AJ_UARM_R:AJ_UARM_L):AJ_PELVIS;
        float side=i%2?-1.f:1.f;
        glm::vec3 anchor=sleeves?rest[parent+1]:rest[parent]+glm::vec3(side*.14f,skirt?-.55f:-.14f,i<2?.14f:-.14f);
        if(key=="haori") anchor.z=rest[parent].z-.15f;
        sim.points.push_back({anchor,parent,fabric,skirt?start+(i^1):-1,skirt});
    }
    for(auto& v:vertices) {
        int group=(v.x<0?1:0)+(skirt && v.z<0?2:0);
        int parent=sim.points[start+group].parent;
        float amount=sleeves?glm::smoothstep(.03f,.19f,rest[parent].y-v.y):
            glm::smoothstep(.01f,skirt?.52f:.16f,rest[parent].y-v.y);
        if(amount<=0 || v.weight[3]) continue;
        for(int j=0;j<3;j++) if(v.bone[j]==parent && v.weight[j]) {
            v.bone[3]=uint8_t(first+start+group);
            v.weight[3]=uint8_t(std::round(v.weight[j]*amount));
            v.weight[j]-=v.weight[3];
            break;
        }
    }
}
}
