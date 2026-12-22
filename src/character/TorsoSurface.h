#pragma once
#include "AvatarPieces.h"

// Temporary acceleration structure for fitting a garment in shaped rest space.
// Horizontal rays select the outermost torso triangle, never a hanging arm.
class TorsoSurface {
    using V=glm::vec3;
    const AvatarMesh* body=nullptr;
    std::vector<V> points;
    std::array<std::vector<size_t>,32> bins;
    float hip,height;
    int bin(float y) const { return int(glm::clamp((y-hip)*32/height,0.f,31.f)); }
public:
    TorsoSurface(const AvatarBase& base,const AvatarShape& shape,bool enabled) {
        if(!enabled || !(body=base.find(AvatarPart::Body,""))) return;
        hip=shape.rest[AJ_PELVIS].y;
        height=std::max(.01f,shape.rest[AJ_NECK].y-hip);
        points.reserve(body->v.size());
        for(const auto& q:body->v)
            points.push_back(shape.sculpt(avatarMove(base,shape,{q.x,q.y,q.z},q.bone,q.weight)));
        for(size_t i=0;i+2<body->idx.size();i+=3) {
            float low=hip+height,high=hip;
            bool torso=true;
            for(int j=0;j<3;j++) {
                auto id=body->idx[i+j];
                int b=body->v[id].bone[0];
                if(b>AJ_SPINE3 && b!=AJ_CLAV_L && b!=AJ_CLAV_R) torso=false;
                low=std::min(low,points[id].y);
                high=std::max(high,points[id].y);
            }
            if(torso) for(int k=bin(low);k<=bin(high);k++) bins[k].push_back(i);
        }
    }

    // envelope is the support hull of the body plus any visible inner layers.
    // Transfer the hit triangle's interpolated weights, retaining the strongest four.
    V wrap(V p,V envelope,const GarmentFit& fit,AvatarVertex& dst,float blend,bool layered) const {
        float r=std::hypot(p.x,p.z);
        if(!body || r<.001f || blend<=0 || fit.strength<=0) return p;
        V dir(p.x/r,0,p.z/r), origin(0,p.y,0);
        float depth=0;
        size_t hit=0;
        V bary{};
        for(size_t i:bins[bin(p.y)]) {
            V a=points[body->idx[i]],e=points[body->idx[i+1]]-a,f=points[body->idx[i+2]]-a;
            V cross=glm::cross(dir,f),d=origin-a;
            float det=glm::dot(e,cross);
            if(std::abs(det)<1e-9f) continue;
            float u=glm::dot(d,cross)/det;
            V q=glm::cross(d,e);
            float v=glm::dot(dir,q)/det;
            if(u<-.0001f || v<-.0001f || u+v>1.0001f) continue;
            float t=glm::dot(f,q)/det;
            if(t>depth) { depth=t; hit=i; bary={1-u-v,u,v}; }
        }
        float outer=std::max(depth,glm::dot(envelope,dir));
        float target=(layered || !depth ? outer : glm::mix(depth,outer,fit.tension))+fit.thickness;
        float amount=blend*fit.strength;
        if(depth>0) {
            std::array<float,AJ_COUNT> weights{};
            auto add=[&](const AvatarVertex& q,float w) {
                for(int k=0;k<4;k++) if(q.bone[k]<AJ_COUNT) weights[q.bone[k]]+=q.weight[k]*w;
            };
            add(dst,1-amount);
            for(int k=0;k<3;k++) add(body->v[body->idx[hit+k]],amount*bary[k]);
            float total=0, selected[4]{};
            for(int k=0;k<4;k++) {
                auto best=std::max_element(weights.begin(),weights.end());
                dst.bone[k]=uint8_t(best-weights.begin());
                selected[k]=*best;
                total+=*best;
                *best=0;
            }
            int left=255;
            for(int k=3;k>0;k--) {
                dst.weight[k]=uint8_t(255*selected[k]/std::max(1.f,total));
                left-=dst.weight[k];
            }
            dst.weight[0]=uint8_t(left);
        }
        return p+dir*(glm::mix(r,glm::mix(std::max(r,target),target,fit.strength),blend)-r);
    }
};
