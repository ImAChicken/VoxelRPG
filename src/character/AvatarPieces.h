#pragma once
#include "Avatar.h"

// A small palette mesh per outfit. All coordinates are in the shaped rest pose.
// Hard edges live on the accessories only. Body normals and topology stay intact.
struct AvatarPieces {
    using V = glm::vec3;
    AvatarMesh mesh;
    AvatarImage palette;
    enum Tint { Base, Shade, Light, Accent, AccentDark, Second, SecondDark, Fabric, Trim, Metal, Dark };
    int joint = AJ_HEAD;
    // Accessory draw has its own matrix range after the body joints.
    std::vector<std::vector<V>> locks, tails;

    void triangle(V a, V b, V c, int tint) {
        V n = glm::cross(b-a,c-a);
        if (glm::dot(n,n)<1e-16f) return;
        n = glm::normalize(n)*127.0f;
        for (V p : {a,b,c}) {
            AvatarVertex q{};
            q.x=p.x; q.y=p.y; q.z=p.z;
            q.nx=(int8_t)n.x; q.ny=(int8_t)n.y; q.nz=(int8_t)n.z;
            q.u=(uint16_t)((tint+0.5f)*65535/palette.w);
            q.weight[0]=255; q.bone[0]=(uint8_t)joint;
            mesh.idx.push_back((uint32_t)mesh.v.size());
            mesh.v.push_back(q);
        }
    }
    void quad(V a,V b,V c,V d,int tint) {
        triangle(a,b,c,tint); triangle(c,d,a,tint);
    }
    // Folded, tapered lock with a painted ridge.
    void blade(V root,V bend,V tip,V width,int tint,int shadow) {
        V mid=bend+V(0,0,glm::length(width)*0.38f);
        V l=bend-width, r=bend+width;
        quad(root-width*0.65f,l,mid,root,tint);
        quad(root,mid,r,root+width*0.65f,shadow);
        triangle(l,tip,mid,tint); triangle(mid,tip,r,shadow);
    }
    void band(V centre,V axis,float rx,float rz,float length,int type) {
        V up=glm::normalize(axis);
        V right=glm::normalize(glm::cross(up,V(0,0,1)))*rx;
        V front=glm::normalize(glm::cross(right,up))*rz;
        auto point=[&](int i,float t,float size) {
            float angle=i*6.2831853f/16;
            return centre+length*t*up+size*(std::sin(angle)*right+std::cos(angle)*front);
        };
        for (int i=0;i<16;i++) {
            auto strip=[&](float y0,float y1,int tint,float a=1,float b=1) {
                quad(point(i,y0,a),point(i+1,y0,a),point(i+1,y1,b),point(i,y1,b),tint);
            };
            strip(-0.5f,-0.39f,Trim); strip(0.39f,0.5f,Trim);
            strip(-0.39f,0.39f,type==3 ? Metal : Fabric);
            strip(-0.5f,-0.5f,Dark,0.72f,1); strip(0.5f,0.5f,Dark,1,0.72f);
            if (type==2 && !(i%2)) {
                V peak=(point(i,0,1)+point(i+1,0,1))*0.5f;
                peak+=glm::normalize(peak-centre)*length*0.32f;
                for (int k : {-1,1}) {
                    V a=point(i,k*0.34f,1), b=point(i+1,k*0.34f,1);
                    triangle(a,b,peak,k>0 ? Metal : Trim);
                    triangle(a,point(i,-k*0.34f,1),peak,Dark);
                }
            }
        }
    }

    AvatarPieces(const AvatarBase& b,const AvatarShape& shape,const Appearance& a) {
        const auto& s=a.style;
        mesh.kind=AvatarPart::Wear;
        using RGB=glm::u8vec3;
        auto dark=[](RGB c){return RGB(V(c)*0.54f);};
        for (RGB c : {a.hair,dark(a.hair),RGB(glm::mix(V(a.hair),V(255),0.37f)),
                      s.accent,dark(s.accent),s.second,dark(s.second),s.cloth,s.trim,s.metal,dark(s.cloth)})
            palette.px.insert(palette.px.end(),{c.r,c.g,c.b,255});
        palette.w=(int)palette.px.size()/4; palette.h=1;
        const auto& j=shape.rest;
        const V up(0,1,0);
        const float scale=b.faceW*shape.kHead;
        const auto* face=b.find(AvatarPart::Face,"");
        if (!face || b.eyes.empty()) return;
        float front=0;
        for (auto& q : face->v) front=std::max(front,q.z);
        V origin=j[AJ_HEAD]+(V(0,b.eyes.front().y,front)-b.rest[AJ_HEAD])*shape.kHead;
        auto head=[&](float x,float y,float z){return origin+scale*V(x,y,z);};
        if (s.mask) {
            // Shaped over the nose, narrow at the chin, with side straps.
            for (int dir : {-1,1}) {
                float d=(float)dir;
                V a0=head(0,-0.06f,0.06f), a1=head(0,-0.32f,-0.015f);
                V b0=head(0.285f*d,-0.085f,-0.055f), b1=head(0.245f*d,-0.25f,-0.075f);
                quad(a0,b0,b1,a1,dir<0 ? Fabric : Dark);
                quad(a0,b0,b0+up*0.004f,a0+up*0.004f,Trim);
                V ear=head(0.405f*d,-0.045f,-0.26f);
                quad(b0,ear,ear-up*0.01f,b0-up*0.01f,Dark);
                if (s.mask==2) for (int i=0;i<3;i++) {
                    float x=0.048f+i*0.063f;
                    V q=head(d*x,-0.14f,0.071f-0.38f*x);
                    V down=V(0,-0.014f,-0.004f), across=V(d*0.006f,0,-0.002f);
                    quad(q,q+across,q+across+down,q+down,Metal);
                }
            }
        }
        if (s.extension) for (int dir : {-1,1}) {
            if (s.extension==1 && dir>0) continue;
            float d=s.extension==1?0.f:(float)dir;
            V root=head(d*0.35f,0.43f,-0.58f);
            V mid=head(d*0.61f,0.06f,-0.87f);
            V end=head(d*0.71f,s.extension==3?-0.36f:-1.45f,-1.1f);
            joint=AJ_COUNT+2*(int)locks.size();
            locks.push_back({root,mid,end});
            auto first=mesh.v.size();
            for (int k : {-1,0,1}) {
                V offset=V(scale*0.089f*k,0,0);
                blade(root+offset*0.5f,mid+offset,end+offset*1.6f+V(0,scale*0.18f*std::abs(k),0),
                      V(scale*0.088f,0,0),k==0?Light:Base,Shade);
            }
            for (size_t i=first;i<mesh.v.size();i++)
                if (mesh.v[i].y<mid.y) mesh.v[i].bone[0]++;
            joint=AJ_HEAD;
        }
        if (s.fringe) {
            for (int i=-3;i<=3;i++) {
                float x=i*0.105f;
                float end=s.fringe==1 ? 0.10f : s.fringe==2 ? 0.12f-0.045f*i : 0.18f-0.10f*std::abs(i);
                float dx=s.fringe==2 ? 0.09f : x*0.2f;
                blade(head(x*0.64f,0.52f,-0.22f),head(x,0.23f,0.105f-x*x),
                      head(x+dx,end,0.10f-x*x),V(scale*0.069f,0,0),Base,Shade);
            }
        }
        for (int sign : {-1,1}) {
            float d=(float)sign;
            if (s.locks && (s.locks!=3 || sign>0) && (s.locks!=4 || sign<0)) {
                bool shortLock=s.locks==1;
                V root=head(d*0.29f,0.35f,-0.05f), mid=head(d*0.365f,-0.04f,0.075f);
                V end=head(d*(shortLock?0.47f:0.27f),shortLock?-0.27f:-0.60f,0.105f);
                joint=AJ_COUNT+2*(int)locks.size();
                locks.push_back({root,mid,end});
                auto first=mesh.v.size();
                blade(root,mid,end,
                      V(scale*0.069f,0,0),sign>0?Accent:Second,sign>0?AccentDark:SecondDark);
                for (size_t i=first;i<mesh.v.size();i++)
                    if (mesh.v[i].y<mid.y) mesh.v[i].bone[0]++;
                joint=AJ_HEAD;
            }
            if (s.crest==2 || s.crest==3)
                blade(head(d*0.18f,0.39f,-0.28f),head(d*0.34f,0.57f,-0.23f),
                      head(d*0.45f,0.85f,-0.32f),V(scale*0.105f,0,0),s.crest==2?Base:Metal,s.crest==2?Accent:Dark);
            if (s.earrings && (s.earrings==1 || (s.earrings==2)==(sign>0)))
                blade(head(d*0.405f,-0.11f,-0.21f),head(d*0.45f,-0.22f,-0.17f),
                      head(d*0.45f,-0.36f,-0.16f),V(scale*0.042f,0,0),Trim,Metal);
        }
        if (s.crest==1)
            blade(head(0,0.46f,-0.34f),head(-0.12f,0.78f,-0.26f),head(0.19f,0.72f,-0.25f),
                  V(scale*0.04f,0,0),Base,Light);
        if (s.collar) {
            joint=AJ_NECK;
            float r=b.male ? 0.077f : 0.063f;
            band(glm::mix(j[AJ_NECK],j[AJ_HEAD],0.39f),up,r,r,0.034f,s.collar);
        }
        if (s.belt) {
            joint=AJ_SPINE1;
            V centre=glm::mix(j[AJ_SPINE1],j[AJ_SPINE2],0.26f);
            float rx=0.05f, frontZ=0.05f, backZ=-0.04f;
            // Include the selected shirt when fitting a belt around the waist.
            for (auto* m : {b.find(AvatarPart::Body,""), b.find(AvatarPart::Wear,avlook::TOPS[a.avTop])})
                if (m) for (auto& v : m->v) {
                    if (v.bone[0]>AJ_SPINE3 && v.bone[0]<AJ_THIGH_L) continue;
                    V p=avatarMove(b,shape,{v.x,v.y,v.z},v.bone,v.weight)-centre;
                    if (std::abs(p.y)>0.042f || std::abs(p.x)>0.265f) continue;
                    rx=std::max(rx,std::abs(p.x));
                    frontZ=std::max(frontZ,p.z); backZ=std::min(backZ,p.z);
                }
            centre.z+=(frontZ+backZ)*0.5f;
            float rz=(frontZ-backZ)*0.5f;
            band(centre,up,rx+0.012f,rz+0.012f,0.055f,s.belt);
            V x(0.035f,0,0), y(0,0.029f,0), c=centre+V(0,0,rz+0.014f);
            quad(c-x-y,c+x-y,c+x+y,c-x+y,Metal);
            c.z+=0.002f; x*=0.71f; y*=0.7f;
            quad(c-x-y,c+x-y,c+x+y,c-x+y,Dark);
        }
        // The rest bone often runs forward of the calf centre. Fit to the
        // projected skin cross-section, including the back and sides of a plate.
        std::array<std::vector<V>, AJ_COUNT> surface;
        if (s.wristL || s.wristR || s.cuffL || s.cuffR || s.sleevesL || s.sleevesR) {
            auto collect=[&](const AvatarMesh* m) {
                if (!m) return;
                for (const auto& q:m->v) {
                    int k=q.bone[0];
                    if (k==AJ_UARM_L || k==AJ_UARM_R || k==AJ_LARM_L || k==AJ_LARM_R ||
                        k==AJ_CALF_L || k==AJ_CALF_R)
                        surface[k].push_back(avatarMove(b,shape,{q.x,q.y,q.z},q.bone,q.weight));
                }
            };
            collect(b.find(AvatarPart::Body,""));
            if (a.avTop) collect(b.find(AvatarPart::Wear,avlook::TOPS[a.avTop]));
            if (a.avWarmers) collect(b.find(AvatarPart::Wear,"Legwarmers"));
        }
        auto fitted=[&](V center,V axis,float radius,float length,int type) {
            V along=glm::normalize(axis);
            V x=glm::normalize(glm::cross(along,V(0,0,1))), z=glm::cross(x,along);
            glm::vec2 lo(radius*2),hi(-radius*2);
            std::vector<glm::vec2> section;
            for (V p:surface[joint]) {
                V relative=p-center;
                if (std::abs(glm::dot(relative,along))>length*0.5f+0.009f) continue;
                glm::vec2 uv(glm::dot(relative,x),glm::dot(relative,z));
                if (glm::length(uv)>radius*2.0f) continue;
                lo=glm::min(lo,uv); hi=glm::max(hi,uv); section.push_back(uv);
            }
            if (section.size()<5) { band(center,axis,radius,radius,length,type); return; }
            glm::vec2 offset=(hi+lo)*0.5f;
            glm::vec2 span=glm::max((hi-lo)*0.5f,glm::vec2(radius*0.67f));
            float expand=1;
            for (auto p:section) expand=std::max(expand,glm::length((p-offset)/span));
            span=span*expand+glm::vec2(0.005f);
            band(center+x*offset.x+z*offset.y,axis,span.x,span.y,length,type);
        };
        for (bool left : {false,true}) {
            int wrist=left?s.wristL:s.wristR, calf=left?s.cuffL:s.cuffR;
            joint=left?AJ_LARM_L:AJ_LARM_R;
            V hand=j[left?AJ_HAND_L:AJ_HAND_R];
            float r=shape.kArm*(b.male ? 0.051f : 0.041f);
            int sleeve=left?s.sleevesL:s.sleevesR;
            if (sleeve==2) fitted(glm::mix(hand,j[joint],0.57f),j[joint]-hand,r*1.24f,
                                glm::length(j[joint]-hand)*0.64f,3);
            if (wrist) fitted(glm::mix(hand,j[joint],0.21f),j[joint]-hand,r,wrist==3?0.105f:0.052f,wrist);
            if (sleeve==1) {
                V elbow=j[joint];
                joint=left?AJ_UARM_L:AJ_UARM_R;
                fitted(glm::mix(elbow,j[joint],0.30f),j[joint]-elbow,r*1.39f,0.045f,2);
            }
            joint=left?AJ_CALF_L:AJ_CALF_R;
            V foot=j[left?AJ_FOOT_L:AJ_FOOT_R];
            r=shape.kLeg*(b.male ? 0.078f : 0.071f);
            if (calf) fitted(glm::mix(foot,j[joint],0.7f),j[joint]-foot,r,calf==3?0.17f:0.06f,calf);
            if (s.wings==3) {
                // Split mantle, hinged at the shoulders. Both halves trail the spine.
                float d=left?1.f:-1.f;
                V root=j[AJ_SPINE3]+V(d*0.082f,0.045f,-0.098f);
                V mid=root+V(d*0.022f,-0.335f,-0.111f);
                V end=mid+V(d*0.044f,-0.37f,-0.07f);
                joint=AJ_COUNT+2*(int)(locks.size()+tails.size());
                tails.push_back({root,mid,end});
                auto first=mesh.v.size();
                for (int panel=0;panel<3;panel++) {
                    float l=panel==0 ? -1.f : panel==1 ? -0.88f : 0.88f;
                    float r=panel==0 ? -0.88f : panel==1 ? 0.88f : 1.f;
                    auto edge=[&](V p,float t) { return p+V(d*std::abs(p.x)*t,0,0.022f*std::abs(t)); };
                    int tint=panel==1?Fabric:Trim;
                    quad(edge(root,l),edge(root,r),edge(mid,r),edge(mid,l),tint);
                    quad(edge(mid,l),edge(mid,r),edge(end,r),edge(end,l),tint);
                }
                for (size_t i=first;i<mesh.v.size();i++)
                    if (mesh.v[i].y<mid.y) mesh.v[i].bone[0]++;
            } else if (s.wings) {
                joint=AJ_SPINE3;
                float d=left?1.f:-1.f;
                V root=j[joint]+V(d*0.055f,0,-0.125f);
                for (int i=0;i<3;i++)
                    blade(root,root+V(d*0.29f,0.11f-i*0.095f,-0.135f),
                          root+V(d*(0.53f-i*0.061f),0.38f-i*0.245f,-0.22f),
                          V(0,0.068f,0),s.wings==1?Metal:Fabric,i==0?Trim:Dark);
            }
        }
    }
};
