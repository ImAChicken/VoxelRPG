#pragma once
#include "Avatar.h"
#include <fstream>

namespace boardwalk {
struct Corner { float x,y,z,u,v; };
struct Face { int part; Corner corner[3]; };
struct Pack {
    AvatarImage fabric,eyes[6];
    std::vector<Face> faces;
    bool load(const std::string& dir) {
        std::ifstream mesh(dir+"/mesh.txt");
        if(!mesh || !fabric.load(dir+"/nazrintexture.png") || fabric.w!=128 || fabric.h!=128) return false;
        int i=0;
        for(auto name:{"face","face3","face5","face6","face8","face91"}) {
            auto& eye=eyes[i++];
            if(!eye.load(dir+"/"+name+".png") || eye.w!=42 || eye.h!=64) return false;
        }
        Face f;
        while(mesh>>f.part) {
            if(f.part<1 || f.part>4 || faces.size()>=448) return false;
            for(auto& p:f.corner)
                if(!(mesh>>p.x>>p.y>>p.z>>p.u>>p.v)) return false;
            faces.push_back(f);
        }
        return faces.size()==448;
    }
};
inline const Pack& pack() {
    static const Pack data=[] {
        Pack p;
        if(!p.load("data/avatars/boardwalk")) return Pack{};
        return p;
    }();
    return data;
}
}
