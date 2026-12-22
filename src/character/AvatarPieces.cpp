// AvatarPieces.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "AvatarPieces.h"
#include "GarmentFit.h"
#include "Boardwalk.h"
#include "TorsoSurface.h"
#include "OutfitMesh.h"
#include <stdexcept>
#include <iostream>

bool HairProfiles::load(const std::string& path) {
    try {
        auto table=toml::parse_file(path);
        auto* rows=table["styles"].as_table();
        if (!rows || rows->empty()) throw std::runtime_error("missing styles");
        decltype(styles) fresh;
        for (auto& [key,value]:*rows) {
            auto* row=value.as_table();
            if (!row || key.str()=="None") throw std::runtime_error("invalid hair profile");
            auto choice=[&](const char* field,std::initializer_list<const char*> allowed) {
                auto v=(*row)[field].value_or(std::string());
                if (std::find(allowed.begin(),allowed.end(),v)==allowed.end()) throw std::runtime_error(field);
                return v;
            };
            auto number=[&](const char* field,float lo,float hi) {
                float v=(*row)[field].value_or(-1.f);
                if (!std::isfinite(v) || v<lo || v>hi) throw std::runtime_error(field);
                return v;
            };
            fresh.emplace(std::string(key.str()),HairProfile{
                choice("fringe",{"fang","split","open","sweep","blunt","jagged","part","petal","arch","point"}),
                choice("back",{"spikes","layers","sheet","wave","twins","bob","lowtails","crown","crop",
                               "wings","pony","tousle","buns","side","pony_side","braids","bowl"}),
                number("length",0.2f,3.5f),number("side",0.15f,1.6f),number("wave",0,0.4f),
                number("spread",0,0.65f),number("lift",0,0.2f)});
        }
        styles.swap(fresh);
        ++revision;
        return true;
    } catch (const std::exception& e) {
        std::cerr<<"Hair profiles: "<<e.what()<<" ("<<path<<")\n";
        return false;
    }
}

ClothMaterial ClothingTable::get(const std::string& slot,int id) const {
    auto it=entries.find({slot,id});
    return it==entries.end() ? ClothMaterial{} : it->second;
}

bool ClothingTable::load(const std::string& path) {
    // Swap only a complete parse so F6 cannot leave half the outfit updated.
    try {
        auto table=toml::parse_file(path);
        auto garments=table["garment"].as_array();
        if (!garments || garments->empty()) throw std::runtime_error("missing garments");
        decltype(entries) fresh;
        for (auto& entry:*garments) {
            if (!entry.is_table()) throw std::runtime_error("invalid garment");
            auto& g=*entry.as_table();
            auto slot=g["slot"].value_or(std::string{});
            int id=g["id"].value_or(0);
            auto tag=g["material"].value_or(std::string{});
            auto profile=table["materials"][tag];
            if (slot.empty() || id<1 || !profile.is_table()) throw std::runtime_error("invalid garment or material");
            auto number=[&](const char* key,float fallback,float high) {
                float v=profile[key].value_or(fallback);
                if (!std::isfinite(v) || v<0 || v>high) throw std::runtime_error(key);
                return v;
            };
            ClothMaterial m{number("travel",-1,0.18f),number("spring",0.16f,0.6f),
                            number("damping",0.80f,0.98f),number("gravity",0,15),number("drag",1,2)};
            auto fitValue=[&](const char* key,float fallback,float high) {
                if(!g.contains(key)) return fallback;
                auto v=g[key].value<float>();
                if(!v || !std::isfinite(*v) || *v<0 || *v>high) throw std::runtime_error(key);
                return *v;
            };
            m.fit={fitValue("fit",0,1),fitValue("thickness",.014f,.08f),fitValue("tension",.5f,1),
                   fitValue("cover_low",0,1),fitValue("cover_high",0,1)};
            if(g.contains("cover_low")!=g.contains("cover_high") ||
               (g.contains("cover_low") && m.fit.coverLow>=m.fit.coverHigh))
                throw std::runtime_error("invalid garment coverage");
            if (!fresh.emplace(std::make_pair(slot,id),m).second) throw std::runtime_error("duplicate garment");
        }
        entries.swap(fresh);
        ++revision;
        return true;
    } catch (const std::exception& e) {
        std::cerr<<"Clothing registry: "<<e.what()<<" ("<<path<<")\n";
        return false;
    }
}

void ClothSim::step(const AvatarShape& shape,const std::array<glm::mat4,AJ_COUNT>& pose,float dt,V air) {
    if (points.empty() || !(dt>0)) return;
    const float scale=glm::length(V(pose[AJ_PELVIS][0]));
    if (!(scale>1e-6f)) { ready=false; return; }
    auto world=[&](int k,V p){ return V(pose[k]*glm::vec4(p,1)); };
    constexpr float tick=1.f/60;
    auto& lead=points.front();
    if (!ready || dt>0.25f || glm::length(world(lead.parent,lead.bind)-lead.last)>1.5f*scale) {
        for (auto& p:points) {
            p.last=p.position=p.previous=world(p.parent,p.bind);
            p.offset=V(0);
        }
        ready=true; elapsed=0;
    }
    // Interpolate the body target over substeps so a slow frame is not an impulse.
    elapsed+=std::min(dt,0.25f);
    while (elapsed>=tick) {
        for (auto& p:points) {
            auto& m=p.fabric;
            V target=glm::mix(p.last,world(p.parent,p.bind),tick/elapsed);
            V velocity=(p.position-p.previous)*m.damping;
            p.previous=p.position;
            p.position+=velocity+(air*m.drag+V(0,-m.gravity,0))*(scale*tick*tick);
            p.position=glm::mix(p.position,target,m.spring);
            p.last=target;
        }
        // Couple neighbouring points around the skirt, leaving jacket fronts open.
        for (int pass=0;pass<2;pass++) {
            for (auto& p:points) if (p.neighbour>=0) {
                auto& q=points[p.neighbour];
                V diff=((q.position-q.last)-(p.position-p.last))*0.18f;
                p.position+=diff; q.position-=diff;
            }
        }
        for (auto& p:points) {
            auto rotation=glm::mat3(pose[p.parent])/scale;
            V delta=(p.position-p.last)/scale;
            if (p.skirt) {
                // Closest point on each posed thigh capsule. Lift the edge as the
                // leg swings out so the material can pass over the knee.
                for (int k:{AJ_THIGH_L,AJ_THIGH_R}) {
                    V hip=world(k,shape.rest[k]);
                    V axis=world(k,shape.rest[k+1])-hip;
                    V d=p.last+delta*scale-hip;
                    float u=glm::clamp(glm::dot(d,axis)/std::max(glm::dot(axis,axis),1e-8f),0.f,1.f);
                    V away=(d-u*axis)/scale;
                    float dist=glm::length(away), radius=0.11f*shape.kLeg+0.017f;
                    if (dist<radius) {
                        V normal=dist>1e-5f ? away/dist : rotation[2];
                        delta+=(normal+rotation[1]*0.45f)*(radius-dist);
                    }
                }
            }
            if (p.neighbour>=0 || p.parent==AJ_PELVIS || p.parent==AJ_SPINE2) {
                V outward=rotation*glm::normalize(V(p.bind.x,0,p.bind.z));
                float inward=p.skirt ? 0.035f : 0.009f;
                delta+=outward*std::max(0.f,-inward-glm::dot(delta,outward));
            }
            float len=glm::length(delta);
            if (len>p.fabric.travel) delta*=p.fabric.travel/len;
            p.position=p.last+delta*scale;
            p.offset=glm::transpose(rotation)*delta;
        }
        elapsed-=tick;
    }
}


auto AvatarPieces::triangle(V a, V b, V c, int tint) -> void {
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

auto AvatarPieces::blade(V root,V bend,V tip,V width,int tint,int shadow) -> void {
        V mid=bend+V(0,0,glm::length(width)*0.38f);
        V l=bend-width, r=bend+width;
        quad(root-width*0.65f,l,mid,root,tint);
        quad(root,mid,r,root+width*0.65f,shadow);
        triangle(l,tip,mid,tint); triangle(mid,tip,r,shadow);
    }

auto AvatarPieces::band(V centre,V axis,float rx,float rz,float length,int type) -> void {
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

// Build in face-width units relative to the eyes. Scalp dimensions vary
// independently of face width on the four bases.
// The guides are in face widths relative to the mouth. Sample the actual
// triangles at the roots so a beard follows each base and its head scale.
void AvatarPieces::facialHair(const AvatarBase& b,const Appearance& a,V origin,float scale,int tintStart) {
    const auto& s=a.style;
    const auto& face=*b.find(AvatarPart::Face,"");
    float front=0,chin=b.mouth.y;
    for (const auto& p:face.v) {
        front=std::max(front,p.z);
        chin=std::min(chin,p.y);
    }
    origin+=scale*V(b.mouth.x,b.mouth.y-b.eyes.front().y,0)/b.faceW;
    const int rootTint=tintStart,midTint=tintStart+1,darkTint=tintStart+2;
    auto world=[&](V p){
        if (s.beard>1 && s.beard3D && s.beardLength)
            p.y-=.036f*s.beardLength*glm::smoothstep(.065f,.17f,-p.y);
        return origin+p*scale;
    };
    auto surface=[&](float x,float y) {
        float X=b.mouth.x+x*b.faceW,Y=b.mouth.y+y*b.faceW;
        float z=-.45f;
        for (size_t i=0;i+2<face.idx.size();i+=3) {
            const auto& u=face.v[face.idx[i]];
            const auto& v=face.v[face.idx[i+1]];
            const auto& w=face.v[face.idx[i+2]];
            float dx=v.x-u.x,dy=v.y-u.y,ex=w.x-u.x,ey=w.y-u.y;
            float det=dx*ey-dy*ex;
            if (std::abs(det)<1e-10f) continue;
            float t=((X-u.x)*ey-(Y-u.y)*ex)/det;
            float r=((Y-u.y)*dx-(X-u.x)*dy)/det;
            if (t<-.001f || r<-.001f || t+r>1.001f) continue;
            z=std::max(z,(u.z+t*(v.z-u.z)+r*(w.z-u.z)-front)/b.faceW);
        }
        return V(x,y,z);
    };
    if (s.beard3D && s.beard) {
        const bool bushy=s.beard==5, silver=s.beard3D==2;
        const int pale=palette.w-3;
        const bool full=s.beard>=4, goatee=s.beard==2, stubble=s.beard==1;
        int shadowTint=silver?pale+1:stubble?palette.w-1:midTint;
        float drop=(b.mouth.y-chin)/b.faceW;
        float bulk=bushy?.105f:stubble?.009f:full?.066f:goatee?.047f:.033f;
        // A continuous cheek-to-chin shell under overlapping tapered locks.
        for (float d:{-1.f,1.f}) {
            std::array<V,5> prev{};
            int count=goatee?4:10;
            for (int i=0;i<=count;i++) {
                float t=i/10.f;
                float x=d*(.25f*t);
                float y=-.052f+.058f*glm::smoothstep(.26f,.5f,t)
                    +.164f*glm::smoothstep(.52f,1.12f,t);
                if (full) y+=.018f*glm::smoothstep(.32f,.58f,t);
                if (goatee) y-=.012f*t;
                if (bushy) y+=.012f*std::sin(i*2.f+d)*t;
                if (!goatee) y+=(bushy?.065f:.026f)*glm::smoothstep(.45f,.9f,t);
                V root=surface(x,y);
                V out(d*t,0,1-.75f*t);
                float volume=bulk*(1-(bushy?.09f:.44f)*t);
                float bottom=-drop-bulk*1.16f+(.095f+drop+bulk)*t*t;
                float endX=x*(bushy?1.16f:.84f+.25f*t);
                if (goatee) endX=x*.85f;
                V point(endX,bottom,-.15f-.21f*t*t);
                if (bushy) {
                    point.y+=.016f*std::sin(i*2.2f)*t;
                    point.x+=d*.055f*std::sin(t*3.14f);
                }
                if (!goatee && !stubble) point.x+=d*.025f*std::sin(t*3.14f);
                V middle=glm::mix(root,point,.54f)+out*volume;
                if (bushy) middle.x+=d*.044f*std::sin(t*2.6f);
                middle.z=std::max(middle.z,surface(middle.x,middle.y).z+volume);
                std::array<V,5> row={root-out*.008f,root+out*volume*.48f-V(0,.012f,0),
                    middle,point+out*volume*.48f,point-V(0,0,.097f*(1-t))};
                if (i) {
                    for (int k=0;k<4;k++) {
                        int ink=stubble?shadowTint:k==3?darkTint:i%3==0?midTint:rootTint;
                        if (silver) ink=pale+(k==3?2:k==0 || i<6?1:0);
                        quad(world(prev[k]),world(row[k]),world(row[k+1]),world(prev[k+1]),ink);
                    }
                    V start=(prev[1]+row[1])*.5f,mid=(prev[2]+row[2])*.5f;
                    V tip=(prev[3]+row[3])*.5f;
                    if (stubble) {
                        for (int k=0;k<3;k++) {
                            V p=glm::mix(start,mid,.15f+.32f*k)+V(d*.005f*(k%2),0,.003f);
                            triangle(world(p),world(p+V(.005f,0,0)),world(p+V(.002f,-.011f,.002f)),darkTint);
                        }
                    } else {
                        // Sweep side locks down toward the chin. Vary the ends
                        // and overlap the underlying panels at the cheek line.
                        float wave=std::sin(i*2.45f+d*.81f);
                        float cheek=glm::smoothstep(.4f,.84f,t);
                        V across=glm::normalize(V(d,0,-t*.86f));
                        float reach=volume*(.26f+.19f*wave)+.043f*cheek;
                        tip+=V(-d*cheek*.041f,-reach,.022f+.065f*cheek);
                        V bend=mid+V(-d*.014f*cheek,-.014f*cheek,.009f)+out*(.012f+.012f*wave);
                        V wide=across*(.023f+.018f*cheek+.005f*wave);
                        int highlight=silver?pale+(i>=3 && i<=5):i%3?rootTint:midTint;
                        int shadow=silver?pale+(i==4?2:1):i%2?midTint:darkTint;
                        blade(world(start),world(bend),world(tip),wide*scale,highlight,shadow);
                        if (bushy || (full && i%2)) {
                            V upper=glm::mix(start,bend,.34f)+out*.016f;
                            V lower=glm::mix(bend,tip,.61f)+V(-d*.009f,-.011f,.019f);
                            V ridge=glm::mix(upper,lower,.58f)+out*.026f;
                            blade(world(upper),world(ridge),world(lower),wide*(.63f*scale),
                                  silver && i!=4?pale:highlight,silver && i<3?pale:shadow);
                        }
                    }
                }
                prev=row;
            }
            if (!goatee) {
                // Sideburns turn back toward the ears, closing the profile.
                V ear=surface(d*.267f,.219f);
                V rear(d*.292f,.16f,-.40f);
                V fold(d*(bushy?.35f:.30f),.12f,-.275f);
                if (stubble) fold.x*=.94f;
                int ink=shadowTint;
                quad(world(prev[0]),world(ear),world(fold),world(prev[2]),ink);
                triangle(world(prev[1]),world(prev[0]),world(prev[2]),ink);
                quad(world(ear),world(rear),world(prev[3]),world(fold),silver?pale+2:darkTint);
                triangle(world(prev[2]),world(fold),world(prev[3]),silver?pale:rootTint);
            }
            if (goatee) for (int k=1;k<4;k++)
                triangle(world(prev[0]),world(prev[k]),world(prev[k+1]),darkTint);
        }
    }
    if (s.moustache3D && s.moustache) {
        bool pencil=s.moustache==1, curl=s.moustache==3;
        for (float d:{-1.f,1.f}) {
            std::array<V,4> prev{};
            for (int i=0;i<=7;i++) {
                float t=i/7.f;
                float x=d*(.003f+t*(curl?.201f:pencil?.107f:.135f));
                float y=.057f+.002f*std::sin(t*4.f)-.066f*glm::smoothstep(.48f,1.f,t);
                if (curl) y+=.122f*glm::smoothstep(.68f,1.f,t);
                if (pencil) y+=.018f*t;
                V p=surface(x,y);
                if (curl) p.z=std::max(p.z,-.094f+.045f*t*t);
                if (!pencil && t<.7f) p.z=std::max(p.z,-.098f-.03f*t);
                float r=(pencil?.011f:.024f)*(.87f+.34f*std::sin(t*3.72f));
                if (i==7) r=.002f;
                V crest=p+V(0,0,r*1.14f+.009f);
                std::array<V,4> row={p+V(0,r,.006f),crest,p+V(0,-r,.009f),p-V(0,0,.018f)};
                if (i) for (int k=0;k<4;k++) {
                    int n=(k+1)%4;
                    quad(world(prev[k]),world(row[k]),world(row[n]),world(prev[n]),
                         k==0?(i==4?midTint:rootTint):k==1?midTint:darkTint);
                }
                prev=row;
            }
        }
    }
}

void HairFit::reset(const AvatarShape& shape) {
    low=shape.rest[AJ_PELVIS].y-.08f;
    high=glm::mix(shape.rest[AJ_NECK].y,shape.rest[AJ_HEAD].y,.72f);
    radius[0]=radius[1]=.055f*shape.kArm;
    planes.fill(glm::vec4(.045f));
}

void HairFit::include(const AvatarShape& shape,const AvatarVertex& v) {
    int k=v.bone[0];
    glm::vec3 p(v.x,v.y,v.z);
    if (k==AJ_UARM_L || k==AJ_UARM_R) {
        auto axis=shape.rest[k+1]-shape.rest[k];
        auto d=p-shape.rest[k];
        float t=glm::dot(d,axis)/std::max(glm::dot(axis,axis),1e-8f);
        if (t>=-.12f && t<=.84f) {
            auto& r=radius[k==AJ_UARM_R];
            r=std::max(r,std::min(.13f,glm::length(d-t*axis)));
        }
        return;
    }
    if (!(k<=AJ_SPINE3 || k==AJ_CLAV_L || k==AJ_CLAV_R || k==AJ_NECK)) return;
    if (p.y<low-.05f || p.y>high+.02f || high<=low) return;
    // Each vertex influences both adjacent rows, including the underside of collars.
    float row=glm::clamp((p.y-low)*(rows-1)/(high-low),0.f,float(rows-1));
    glm::vec4 cardinal(p.x,-p.x,p.z,-p.z);
    glm::vec4 diagonal(p.x+p.z,-p.x-p.z,p.x-p.z,p.z-p.x);
    for (int i=int(row);i<=std::min(int(row)+1,rows-1);i++) {
        planes[2*i]=glm::max(planes[2*i],cardinal+glm::vec4(.014f));
        planes[2*i+1]=glm::max(planes[2*i+1],diagonal*.70710678f+glm::vec4(.014f));
    }
}

void HairFit::includeGear(const AvatarShape& shape,const CharacterModel& model) {
    const float k=model.avatarK;
    if (k<=0 || high<=low) return;
    // Rigid gear has long triangle edges. Sample the edges at each crossed
    // height so a flat pack back cannot disappear between its end rings.
    const auto& torso=model.parts[B_SPINE];
    auto point=[&](const PartVertex& v) {
        return shape.rest[AJ_SPINE1]+glm::vec3(v.x,v.y,v.z)/k;
    };
    auto sample=[&](glm::vec3 p) {
        AvatarVertex q{};
        q.x=p.x; q.y=p.y; q.z=p.z; q.bone[0]=AJ_SPINE2;
        include(shape,q);
    };
    for (size_t i=0;i+2<torso.size();i+=3) {
        for (int edge=0;edge<3;edge++) {
            auto a=point(torso[i+edge]), b=point(torso[i+(edge+1)%3]);
            sample(a);
            if (a.y>b.y) std::swap(a,b);
            for (int r=0;r<rows;r++) {
                float y=glm::mix(low,high,float(r)/(rows-1));
                if (a.y<y && y<b.y) sample(glm::mix(a,b,(y-a.y)/(b.y-a.y)));
            }
        }
    }
    // Round the approach to a pack or rolled blanket. Only grow clearance,
    // never average a measured contact back into the gear.
    const float step=(high-low)/(rows-1);
    auto ramp=[&](int dst,int src) {
        auto& rear=planes[2*dst].w;
        rear=std::max(rear,planes[2*src].w-.76f*step);
        auto& diagonal=planes[2*dst+1];
        const auto& next=planes[2*src+1];
        diagonal.y=std::max(diagonal.y,next.y-.76f*step);
        diagonal.z=std::max(diagonal.z,next.z-.76f*step);
    };
    for (int i=1;i<rows;i++) ramp(i,i-1);
    for (int i=rows-2;i>=0;i--) ramp(i,i+1);
    // Shoulder gear is authored down local -Y. Use the radial extent
    // around that axis so each side follows its own posed upper arm.
    for (int side=0;side<2;side++) {
        for (const auto& v:model.parts[side?B_SHOULDER_R:B_SHOULDER_L]) {
            float extent=glm::length(glm::vec2(v.x,v.z))/k;
            radius[side]=std::max(radius[side],extent);
        }
    }
}

bool AvatarPieces::bindFringe(int bone) {
    if (bone>=AV_SKIN || fringeScale<=0) return false;
    bool any=false;
    for (size_t i=fringeBegin;i<fringeEnd;i++) {
        auto& v=mesh.v[i];
        if (v.bone[0]!=AJ_HEAD || v.weight[0]!=255) continue;
        V p=(V(v.x,v.y,v.z)-fringeOrigin)/fringeScale;
        float front=glm::smoothstep(-.07f,.055f,p.z);
        float tip=1.f-glm::smoothstep(.06f,.41f,p.y);
        float center=1.f-glm::smoothstep(.29f,.46f,std::abs(p.x));
        int weight=int(230.f*front*tip*center);
        if (!weight) continue;
        v.bone[1]=(uint8_t)bone; v.weight[1]=(uint8_t)weight; v.weight[0]=(uint8_t)(255-weight);
        any=true;
    }
    return any;
}

void AvatarPieces::haircut(const AvatarBase& b,const Appearance& a,V origin,float scale,const HairProfile* profile) {
    const auto& s=a.style;
    const std::string fringe=profile?profile->fringe:"";
    const std::string backStyle=profile?profile->back:"";
    const bool bob=s.cut==1 || backStyle=="bob", sweep=s.cut==14 || s.cut==2 || fringe=="sweep";
    const auto* cap=b.find(AvatarPart::Cap,"");
    float top=0.60f, depth=0.8f, width=0.42f;
    if (cap) for (auto& v:cap->v) {
        top=std::max(top,(v.y-b.eyes.front().y)/b.faceW);

        width=std::max(width,std::abs(v.x)/b.faceW);
    }
    // The cap's rear is measured from the front of the face.
    if (auto* face=b.find(AvatarPart::Face,"")) {
        float front=0, rear=0;
        for (auto& v:face->v) front=std::max(front,v.z);
        if (cap) for (auto& v:cap->v) rear=std::min(rear,v.z);
        depth=std::max(depth,(front-rear)/b.faceW);
    }
    float rx=width+0.102f, rz=depth*0.5f+0.105f, cy=top+0.093f;
    if (profile) {
        cy+=profile->lift;
        rx+=profile->spread*0.066f;
        if (backStyle=="crop" || backStyle=="bowl") rx-=0.026f;
    }
    const bool waves=s.cut==13;
    const bool highPart=s.cut==11 || waves, curls=s.cut==12;
    const bool shortCut=s.cut>=5 && s.cut<=12 && !highPart;
    if (shortCut) {
        rx-=0.047f;
        rz-=0.042f;
        cy-=0.040f;
    }
    auto P=[&](V p){return origin+scale*p;};
    auto dye=[&](int i,float y,bool front) {
        bool on=s.dye==1?i>0:s.dye==2?y<-0.32f:s.dye==3?y>0.46f:
                s.dye==4?front:s.dye==5 && std::abs(i)%4==1;
        return on?Accent:Base;
    };
    int shine=s.shine && !s.tintOn[2]?Second:Glint;
    // A continuous underlayer, then separate panels over the forehead.
    auto dome=[&](int i,int k) {
        static constexpr float radii[]={0,0.41f,0.74f,0.91f,0.96f,0.99f,1.f,1.01f,0.94f};
        static constexpr float levels[]={1,0.95f,0.81f,0.61f,0.51f,0.42f,0.39f,0,-0.5f};
        float angle=i*6.2831853f/32, f=std::cos(angle);
        float radius=radii[k]*(1+(profile?0.025f:0.012f)*std::sin(8*angle+0.34f*k));
        float y=levels[k]*cy;
        if (k>6) y=glm::mix(y,0.282f+0.012f*(8-k),glm::smoothstep(0.35f,0.70f,f));
        if (highPart && k>=4) {
            float recede=glm::smoothstep(.43f,.78f,f);
            float edge=.354f+.045f*std::sin(std::abs(angle)*3.2f);
            y=glm::mix(y,glm::mix(cy*.72f,edge,(k-4)*.25f),recede);
            radius-=.045f*recede;
        }
        if ((shortCut || s.cut==14) && k>6) {
            // Close taper above the ears, dropping toward the nape.
            float edge=glm::mix(-0.29f,0.032f,glm::smoothstep(-0.94f,-0.14f,f));
            edge=glm::mix(edge,0.31f,glm::smoothstep(0.31f,0.73f,f));
            y=k==7?glm::mix(cy*levels[6],edge,0.62f):edge;
            radius*=k==7?0.99f:0.96f;
        }
        return P({rx*radius*std::sin(angle),y,rz*radius*f-depth*0.5f});
    };
    for (int i=-16;i<16;i++) for (int k=0;k<8;k++) {
        int tint=dye(i,0.70f-k*0.11f,std::abs(i)<5);
        if (shortCut && k>=5 && std::abs(i)>=5) tint=tint==Accent?AccentDark:Shade;
        else if (!curls && k==4 && i%5!=0 && (!shortCut || std::abs(i)<4)) tint=shine;
        else if (k>5 && std::abs(i)>6) tint=tint==Accent?AccentDark:Shade;
        else if (i%4==0 && tint==Base) tint=Half;
        quad(dome(i,k),dome(i,k+1),dome(i+1,k+1),dome(i+1,k),tint);
    }
    // Broad fringe with a bevel under each cut end and a broken band of light.
    const float ends[]={-0.98f,-0.72f,-0.40f,-0.16f,0.17f,0.44f,0.76f,0.98f};
    if (!highPart && !shortCut && (!profile || (!s.fringe && fringe!="open"))) for (int i=0;i<7;i++) {
        auto bang=[&](float u,int row) {
            static constexpr float heights[]={0.925f,0.77f,0.61f,0.52f,0.438f,0.0f,0.0f};
            static constexpr float reach[]={0.52f,0.84f,0.97f,1.017f,1.033f,1.02f,0.99f};
            float v=row/6.f;
            float x=glm::mix(ends[i],ends[i+1],u);
            float x0=x;
            if (sweep) x=glm::mix(x*0.65f-0.27f,x+0.17f*(1-x*x),std::min(1.f,v*1.32f));
            else x+=0.028f*v*(i-3)/3.f;
            float y=heights[row]*cy;
            if (row==2 || row==3) y+=0.012f*std::cos(i*1.8f);
            if (row>=5) {
                float line=sweep?0.245f-0.124f*x0:(bob?0.208f:0.243f)-0.042f*x0*x0;
                if (bob && (i==1 || i==5)) line-=0.038f*u;
                y=line+0.026f*std::sin(i*3.9f)+(row==6?-0.016f:0.f);
                x+=u<0.5f?0.021f:-0.021f;
            }
            if (profile) {
                float side=i<3?-1.f:1.f;
                float t=glm::smoothstep(0.24f,0.88f,v);
                float tip=row>=5?1.f:0.f;
                if (fringe=="part" || fringe=="split") {
                    x+=side*t*(fringe=="part"?0.35f:0.20f)*(1-std::abs(x));
                    y+=tip*0.09f*(1-std::abs(x0));
                }
                if (fringe=="arch") y+=tip*(0.085f-0.17f*x0*x0);
                if (fringe=="fang" || fringe=="point" || fringe=="petal" || fringe=="jagged") {
                    float centre=(ends[i]+ends[i+1])*0.5f;
                    float skew=fringe=="jagged"?0.17f*std::sin(i*7.8f):0.055f*std::sin(i*4.f);
                    x=glm::mix(x,centre+skew,tip*0.90f);
                    x+=skew*t*(1-tip)*0.65f;
                    float fall=fringe=="petal"?0.034f:0.066f;
                    if (i==3 && fringe!="petal") fall=fringe=="point"?0.218f:0.158f;
                    y-=tip*(fall+0.04f*std::cos(i*3.f));
                }
                if (backStyle=="bowl") y-=0.057f*tip;
            }
            if(s.cut==14 && row>=5) {
                float part=.5f*(ends[i]+ends[i+1]);
                float taper=row==6?.93f:.25f;
                x=glm::mix(x,part+.21f*(1-part*part),taper);
                y-=taper*(i==3?.16f:i%2?.093f:.035f);
            }
            float arc=x*1.04f;
            return P({rx*reach[row]*std::sin(arc),y,rz*reach[row]*std::cos(arc)-depth*0.5f+0.014f});
        };
        for (int row=0;row<6;row++) {
            int tint=dye(i-3,row==0?0.6f:0.2f,true);
            if (row==2 && i!=1 && i!=6) tint=shine;
            if (row==5) tint=tint==Accent?AccentDark:Shade;
            quad(bang(0,row),bang(0,row+1),bang(1,row+1),bang(1,row),tint);
        }
    }
    // Cross-sections share a raised ridge, a darker underside and narrowing ends.
    auto lock=[&](std::array<V,5> path,V across,float size,int tint,int chain) {
        constexpr float w[]={0.48f,1.f,0.92f,0.60f,0.015f};
        V side=glm::normalize(across);
        V normal=glm::normalize(glm::cross(side,V(0,1,0)));
        if (shortCut) {
            V ridge=glm::cross(side,path[4]-path[0]);
            if (glm::length(ridge)>0.001f) {
                normal=glm::normalize(ridge);
                if (normal.y+normal.z<0) normal=-normal;
            }
        }
        // Sample the guide curve between its five authored points. Long locks
        // keep a broad ridge through the bends and narrow toward their ends.
        int steps=profile?2:1;
        auto edge=[&](int sample,int e) {
            int k=sample/steps;
            V p=path[k];
            float r=w[k]*size;
            if (sample%steps) {
                int prev=std::max(0,k-1), next=std::min(4,k+2);
                p=(9.f*(path[k]+path[k+1])-path[prev]-path[next])/16.f;
                r=(w[k]+w[k+1])*size*0.5f;
            }
            if (e==0) return P(p-side*r);
            if (e==1) return P(p+normal*r*0.45f+side*r*0.24f);
            if (e==2) return P(p+side*r);
            return P(p-normal*r*0.40f);
        };
        for (int sample=0;sample<4*steps;sample++) for (int e=0;e<4;e++) {
            int k=sample/steps;
            int ink=tint;
            if (tint==Base && s.dye==2 && k>=3) ink=Accent;
            if (s.cut==14 && !profile && path[0].z<-.6f && e>=2) ink=e==2?Base:(k==1?Light:Half);
            else if (e>=2) ink=ink==Accent?AccentDark:ink==Second?SecondDark:Shade;
            else if (e==1 && ink==Base) ink=k==1?shine:Half;
            size_t begin=mesh.v.size();
            quad(edge(sample,e),edge(sample+1,e),edge(sample+1,(e+1)%4),edge(sample,(e+1)%4),ink);
            if (chain<0) continue;
            for (size_t q=begin;q<mesh.v.size();q++) {
                auto& v=mesh.v[q];
                float t=glm::clamp((P(path[0]).y-v.y)/((path[0].y-path[4].y)*scale),0.f,1.f);
                v.bone[0]=AJ_HEAD;
                v.bone[1]=(uint8_t)chain;
                v.bone[2]=(uint8_t)(chain+1);
                v.weight[0]=(uint8_t)(255*(1-glm::smoothstep(0.08f,0.40f,t)));
                v.weight[2]=(uint8_t)(255*glm::smoothstep(0.41f,0.84f,t));
                v.weight[1]=255-v.weight[0]-v.weight[2];
            }
        }
    };
    if (s.cut==14) {
        // Guide the two cheek locks separately from the tied bundle.
        auto chain=[&](V a,V m,V e) {
            int bone=AJ_COUNT+2*int(locks.size());
            locks.push_back({P(a),P(m),P(e)});
            return bone;
        };
        for(float d:{-1.f,1.f}) {
            V a(d*.33f,.31f,-.11f), m(d*.449f,-.14f,-.05f), e(d*.421f,d>0?-.82f:-.74f,.14f);
            int bone=chain(a,m,e);
            lock({a,{d*.41f,.14f,-.04f},m,{d*.46f,-.48f,.045f},e},
                 {1,0,-d*.46f},.092f,Base,bone);
            lock({a,{d*.44f,.23f,-.17f},{d*.48f,.10f,-.18f},
                  {d*.49f,-.06f,-.16f},{d*.55f,-.24f,-.12f}}, {1,0,-d},.072f,Half,-1);
        }
        V tie(0,.24f,-depth-.06f), bend(.092f,-.06f,-depth-.42f), tip(.16f,-.71f,-depth-.64f);
        int bone=chain(tie,bend,tip);
        joint=AJ_HEAD;
        band(P(tie),V(0,-.36f,-1),scale*.116f,scale*.108f,scale*.13f,1);
        for(int k=-1;k<=1;k++) {
            V off(.093f*k,0,.025f*k*k);
            lock({tie+off*.55f,tie+off+V(.025f,-.06f,-.18f),bend+off,
                  glm::mix(bend,tip,.55f)+off,tip+off+V(.02f,.12f*k*k,.065f*k)},
                  {1,0,.21f*k},.115f,k==1?Half:Base,bone);
        }
        joint=AJ_HEAD;
        return;
    }
    if (shortCut) {
        // Broad crown panels. Each fringe tip has an authored height and sweep
        // in face widths and radians. The side panels continue around the nape.
        struct Cut {
            float tips[6], sweep[6];
            float taper, temple, nape, flare, lift;
        };
        static constexpr Cut cuts[]={
            {{.19f,.23f,.24f,.18f,.23f,.14f},{-.05f,.04f,.07f,.10f,.12f,.12f},.58f,.14f,.34f,.10f,.02f},
            {{.05f,.15f,.015f,.12f,.04f,.11f},{-.24f,-.13f,.16f,.28f,.15f,.31f},.04f,.32f,.57f,.39f,.08f},
            {{.03f,.24f,.16f,.08f,-.08f,.02f},{-.18f,.31f,.51f,.49f,.43f,.32f},.18f,.31f,.42f,.19f,.04f},
            {{.15f,.26f,.34f,.37f,.30f,.18f},{-.41f,-.35f,-.24f,-.16f,-.12f,.12f},.28f,.20f,.38f,.18f,.14f},
            {{.09f,.19f,.11f,.16f,.21f,.06f},{-.33f,-.29f,-.16f,.11f,.34f,.41f},.06f,.25f,.62f,.52f,.10f},
            {{-.24f,-.04f,.11f,.08f,-.06f,-.22f},{-.07f,-.16f,-.19f,.25f,.19f,.08f},.13f,.47f,.68f,.13f,.03f}
        };
        const auto& cut=cuts[curls?0:s.cut-5];
        for (int i=-9;i<9;i++) {
            int n=i<0?-i-1:i;
            float sign=i<0?-1.f:1.f;
            bool bang=n<3;
            float a=(i+.5f)*0.349066f;
            float tip=bang?cut.tips[i+3]:n==3?-cut.temple:
                      n==4?-.06f:-cut.nape*(.62f+.38f*std::cos(n*2.5f));
            float bend=bang?cut.sweep[i+3]:sign*(n==3?-.16f:.22f);
            float flare=bang?.07f:n==3?.04f:n%2?cut.flare:cut.flare*.43f;
            float lift=cut.lift*(bang?1.f:.38f);
            auto point=[&](int row,int col) {
                constexpr float radius[]={.12f,.56f,.89f,1.015f,1.052f,1.08f,1.04f};
                constexpr float level[]={.99f,.93f,.74f,.57f,.47f,.34f,0};
                constexpr float flow[]={-.52f,-.36f,-.09f,.11f,.26f,.55f,1.f};
                if (row==0) return P({0,cy+cut.lift,-depth*.5f});
                float u=col==0?-1.f:col==2?1.f:.18f;
                float w=row==6?(bang?cut.taper:.05f):row==5?.84f:1.f;
                float angle=a+bend*flow[row]+u*w*.181f;
                if (s.cut==7 || s.cut==8) angle+=(s.cut==7?-.36f:.48f)*(1.f-row/6.f);
                if (s.cut==10 && bang) angle+=sign*.09f*(row/6.f);
                float r=radius[row]+(row==6?flare:row==5?flare*.24f:0);
                if (s.cut==8 && bang) r+=.15f*std::sin(row*.52f);
                if (col==1) r+=row==6?.004f:.027f;
                if (col==3) r-=.068f;
                float y=level[row]*cy+lift*(1.f-row/6.f);
                if (row==5) y=glm::mix(.36f*cy,tip,.33f);
                if (row==6) y=tip+.018f*u;
                if (s.cut==8 && bang) y+=.12f*std::sin(row*.52f)*(1.f-n*.28f);
                if (s.cut==5 && row>3) y+=.035f*(row-3);
                if (row==3 || row==4) y+=.019f*std::sin(i*2.f);
                return P({rx*r*std::sin(angle),y,rz*r*std::cos(angle)-depth*.5f});
            };
            for (int row=0;row<6;row++) for (int col=0;col<4;col++) {
                int ink=dye(i,row<2?.58f:row==5?tip:.25f,bang);
                if (col>=2) ink=ink==Accent?AccentDark:Shade;
                else if (!curls && row==3 && (i+9)%4!=0 && (col==0 || n%2)) ink=shine;
                else if (col==1 && ink==Base && (n%2 || row>=4)) ink=Half;
                int next=(col+1)%4;
                quad(point(row,col),point(row+1,col),point(row+1,next),point(row,next),ink);
            }
        }
        if (curls) {
            // Stagger overlapping C-shaped locks around the top and hairline.
            for (int band=0;band<3;band++) {
                int count=band==0?9:band==1?8:5;
                for (int i=0;i<count;i++) {
                    float u=(i-(count-1)*.5f)*.276f;
                    float a=u+.08f*band+.039f*std::sin(i*3.7f);
                    float sweep=band==0?.97f:band==1?.89f:.61f;
                    float lift=band==0?.46f:band==1?.67f:.88f;
                    V center(rx*sweep*std::sin(a),cy*lift+.061f*std::sin(i*4.f+band*2.f),
                             rz*sweep*std::cos(a)-depth*.5f);
                    V side(std::cos(a),0,-std::sin(a)),out(std::sin(a),0,std::cos(a));
                    float r=.073f+.018f*std::cos(i*2.f);
                    auto curl=[&](int k,int edge) {
                        float t=k*.55f+1.47f*i+band;
                        float w=k==8?.014f:k==7?.049f:.081f;
                        V radial=side*std::sin(t)+V(0,std::cos(t),0);
                        return P(center+radial*(r+(edge==0?w:edge==2?-w:0))+
                            out*(.039f+(edge==1?w:edge==3?-w:0)+.004f*k));
                    };
                    for (int k=0;k<8;k++) for (int e=0;e<4;e++) {
                        int next=(e+1)%4;
                        int ink=e>=2?Shade:e==1?Half:dye(i,.4f,true);
                        quad(curl(k,e),curl(k+1,e),curl(k+1,next),curl(k,next),ink);
                    }
                }
            }
        }
        // Break the round contour with swept crown and temple locks.
        auto flick=[&](int i,V start,V middle,V end,V side,float size) {
            lock({start,glm::mix(start,middle,.62f),middle,glm::mix(middle,end,.52f),end},
                 side,size,dye(i,middle.y,false),-1);
        };
        float z=-depth*.5f;
        for (float d:{-1.f,1.f}) {
            float reach=rx*(1.10f+cut.flare);
            flick(int(d)*4,{d*rx*.45f,cy*.83f,z},{d*rx*.99f,cy*.57f,z+.09f},
                  {d*reach,cy*(s.cut==9?.48f:.28f),z-.14f},{0,.72f,-d},.13f);
        }
        if (s.cut==6 || s.cut==9 || s.cut==10) {
            float d=s.cut==10?1.f:-1.f;
            for (int j=0;j<(s.cut==9?5:2);j++) {
                float offset=s.cut==9?.34f-j*.17f:.08f-j*.16f;
                float h=cy+cut.lift;
                float span=s.cut==9?.13f:s.cut==6?.49f:.29f;
                flick(j,{0,cy*.78f,z+offset},{d*span*.45f,h+(s.cut==9?.05f:-.018f),z+offset},
                      {d*span,h+(s.cut==9?.32f-.04f*j:.105f-.20f*j),z+offset-.29f},
                      {1,0,.25f*d},s.cut==9?.17f:.069f);
            }
        }
        return;
    }
    if (profile) {
        // Guide chains are local to the hair draw. Their matrix slots are reused
        // later by accessories, so adding braids never steals a clothing joint.
        const auto& style=*profile;
        auto guide=[&](V root,V bend,V tip) {
            int first=AJ_COUNT+2*(int)locks.size();
            locks.push_back({P(root),P(bend),P(tip)});
            return first;
        };
        // A wrap or a braided knot. The two rings leave a flat highlight facet.
        auto knot=[&](V c,V radius,int tint,int bone) {
            joint=bone;
            auto point=[&](int i,int row) {
                float angle=i*6.2831853f/9+row*0.21f;
                float f=row==0 || row==3?0.46f:1.f;
                return P(c+radius*V(std::sin(angle)*f,1.f-row*(2.f/3),std::cos(angle)*f));
            };
            for (int i=0;i<9;i++) for (int k=0;k<3;k++)
                quad(point(i,k),point(i,k+1),point(i+1,k+1),point(i+1,k),
                     k==2 ? Shade : k==0 && i%3 ? shine : tint);
            for (int i=0;i<9;i++) {
                triangle(point(i,0),point(i+1,0),P(c+V(0,radius.y*1.12f,0)),tint);
                triangle(point(i+1,3),point(i,3),P(c-V(0,radius.y*1.12f,0)),Shade);
            }
            joint=AJ_HEAD;
        };
        bool twins=backStyle=="twins" || backStyle=="lowtails" || backStyle=="wings";
        bool pony=backStyle=="pony" || backStyle=="pony_side";
        bool braid=backStyle=="braids" || backStyle=="buns" || backStyle=="wings";
        bool loose=backStyle=="layers" || backStyle=="wave" || backStyle=="sheet" || backStyle=="crown";
        bool cropped=backStyle=="bowl" || backStyle=="crop";
        bool spike=backStyle=="spikes" || backStyle=="tousle" || backStyle=="side";
        for (int sign:{-1,1}) {
            float d=(float)sign;
            float wave=style.wave, flare=style.spread;
            float length=twins || pony ? 0.29f : style.length;
            // Lay rear sections in fans. The ends turn in for round cuts and
            // flare in alternating directions on feathered and spiked styles.
            int rear=guide({d*0.26f,0.33f,-depth},{d*0.33f,-length*0.38f,-depth-0.13f},
                           {d*0.40f,-length,-depth-(length>1?0.59f:0.10f)});
            int count=backStyle=="sheet"?6:5;
            for (int k=0;k<count;k++) {
                float a0=(k+0.5f)*1.58f/count;
                float x=rx*std::sin(a0), z=-depth*0.5f-rz*std::cos(a0);
                float phase=(k%2?1.f:-1.f);
                float drop=length*(1.f-(backStyle=="sheet"?0.022f:0.09f)*((k*3+(sign>0))%4));
                float trail=glm::smoothstep(0.5f,1.6f,length)*(0.45f+0.091f*k);
                float sway=phase*wave;
                float finish=backStyle=="bob" || cropped ? -0.08f : flare*(0.55f+phase*0.34f);
                float span=backStyle=="sheet"?0.138f:0.148f;
                lock({V(d*x*0.6f,cy*0.8f,z+0.12f),V(d*x*1.045f,0.23f,z-0.027f),
                      V(d*(x+wave*0.42f+0.06f*sway),-drop*0.26f,z-0.04f-trail*0.38f),
                      V(d*(x+flare*0.38f-sway*0.83f),-drop*0.69f,z-trail*0.78f-sway*0.88f),
                      V(d*(x+finish+sway*0.51f),-drop,z-trail-0.07f-phase*wave*0.39f)},
                     V(std::cos(a0),0,-d*std::sin(a0)),span,dye(sign*(k+1),0,false),rear);
            }
            if (spike || backStyle=="layers") {
                int blades=spike ? 4 : 2;
                for (int k=0;k<blades;k++) {
                    float y=0.36f-k*0.143f;
                    float tip=rx+flare*(k%2?0.55f:1.0f);
                    float tilt=backStyle=="tousle"?0.105f-k*0.056f:-0.09f*k-0.04f;
                    lock({V(d*0.20f,cy*0.86f,-0.31f),V(d*0.39f,y+0.17f,-0.36f),
                          V(d*0.49f,y+0.06f,-0.32f),V(d*(tip-0.09f),y,-0.32f-0.08f*k),
                          V(d*tip,y+tilt,-0.49f-0.08f*k)},V(0.44f,d*0.86f,-d*0.45f),
                          0.108f,dye(sign*(k+1),0,false),-1);
                }
            }
            if (twins || (pony && sign==1)) {
                bool high=backStyle=="pony", low=backStyle=="lowtails";
                float x=high?0.f:d*(low?0.39f:0.455f);
                V tie(x,high?cy-0.055f:low?-0.12f:cy*0.63f,high?-depth:-depth*0.72f);
                V crest=tie+V(high?0.f:d*flare*0.5f,low?0.01f:0.095f,-0.15f);
                float len=style.length;
                V bend(x+(high?0.f:d*flare),-len*0.25f,high?-depth-0.63f:low?0.055f:-depth-0.14f);
                V end(x+(high?0.13f:d*(flare-0.09f)),-len,low?0.49f:-depth-0.86f);
                int tail=guide(tie,bend,end);
                knot(tie,V(0.155f,0.15f,0.153f),dye(sign,0,false),AJ_HEAD);
                knot(crest,V(0.145f,0.129f,0.155f),Base,AJ_HEAD);
                for (int k=-2;k<=2;k++) {
                    float f=k*(low?0.062f:0.084f);
                    V width(f,0,-std::abs(f)*0.6f);
                    lock({crest+width*0.3f,glm::mix(crest,bend,0.38f)+width+V(d*wave*0.21f,0.065f,0),
                          bend+width*1.23f+V(-d*wave*0.32f,0,0.071f),glm::mix(bend,end,0.61f)+width+V(d*wave*0.26f,0,-0.08f),
                          end+width*1.53f+V(-d*wave*0.68f,0.12f*std::abs(k),0.075f*k)},
                         V(1,0,k*0.21f),0.10f,k==0?Half:dye(sign*(k+3),0,false),tail);
                }
            }
            if (backStyle=="buns" || backStyle=="crown") {
                bool bun=backStyle=="buns";
                int n=bun?1:7;
                for (int k=0;k<n;k++) {
                    float t=k*0.26f;
                    V c=bun ? V(0.48f*d,cy*0.89f,-0.60f) :
                              V(d*rx*std::sin(t),cy*(0.80f-0.29f*t),rz*std::cos(t)-depth*0.5f-0.085f);
                    knot(c,bun?V(0.213f,0.25f,0.21f):V(0.098f,0.119f,0.10f),
                         bun && sign<0?Accent:dye(sign*(k+1),0,false),AJ_HEAD);
                    if (bun) knot(c+V(d*0.08f,0.06f,-0.07f),V(0.16f,0.205f,0.19f),Half,AJ_HEAD);
                }
            }
            float drop=style.side;
            if (backStyle=="side" && sign<0) drop=0.29f;
            if (sweep && sign<0) drop*=0.57f;
            float forward=drop>0.64f?0.38f:0.012f;
            int frontChain=guide({d*0.39f,0.30f,-0.09f},{d*0.455f,-drop*0.32f,0.035f},{d*0.49f,-drop,forward});
            if (!s.locks || (s.locks==3 && sign<0) || (s.locks==4 && sign>0)) {
                float side=backStyle=="bob"?0.29f:backStyle=="wave"?0.56f:0.405f;
                lock({V(d*0.23f,cy*0.85f,-0.16f),V(d*0.39f,0.32f,-0.066f),
                      V(d*0.449f,0.024f,0.004f),V(d*(0.44f+wave*0.48f),-drop*0.56f,forward*0.76f),
                      V(d*side,-drop,forward)},V(1,0,-d*0.72f),cropped?0.071f:0.112f,dye(sign,0,true),frontChain);
                if (loose && drop>0.61f)
                    lock({V(d*0.31f,0.41f,-0.19f),V(d*0.48f,0.14f,-0.15f),
                          V(d*0.54f,-0.18f,0.01f),V(d*(0.55f+wave*0.73f),-drop*0.61f,0.17f),
                          V(d*(0.48f+0.24f*wave),-drop*0.85f,0.25f)},V(1,0,-0.60f*d),0.081f,Half,frontChain);
            }
            if (braid) {
                // Interleave two cords with opposite phase around a shared axis.
                float len=backStyle=="wings"?0.72f:backStyle=="buns"?1.06f:1.39f;
                auto centre=[&](float t) {
                    return V(d*(0.455f+0.092f*std::sin(t*3.14f)),0.02f-t*len,-0.17f+0.62f*glm::smoothstep(0.f,0.78f,t));
                };
                int plait=guide(centre(0),centre(0.5f),centre(1));
                auto cord=[&](float t,float phase) {
                    float angle=t*25.13274f+phase;
                    return centre(t)+V(0.029f*std::sin(angle),0,0.027f*std::cos(angle));
                };
                for (int k=0;k<16;k++) for (float phase:{0.f,3.14159f}) {
                    V a0=cord(k/16.f,phase),a1=cord((k+1)/16.f,phase);
                    V x(0.057f,0,0),z(0,0,0.052f);
                    size_t start=mesh.v.size();
                    quad(P(a0-x),P(a1-x),P(a1+z),P(a0+z),phase==0?Base:Half);
                    quad(P(a0+z),P(a1+z),P(a1+x),P(a0+x),k%4?Base:shine);
                    quad(P(a0+x),P(a1+x),P(a1-z),P(a0-z),Shade);
                    quad(P(a0-z),P(a1-z),P(a1-x),P(a0-x),Half);
                    for (size_t id=start;id<mesh.v.size();id++) {
                        auto& v=mesh.v[id];
                        float t=(P(centre(0)).y-v.y)/(scale*len);
                        v.bone[0]=(uint8_t)plait; v.bone[1]=(uint8_t)(plait+1);
                        v.weight[1]=(uint8_t)(255*glm::smoothstep(0.39f,0.61f,t)); v.weight[0]=255-v.weight[1];
                    }
                }
                knot(centre(1),V(0.075f,0.065f,0.075f),Trim,plait+1);
            }
        }
        if (!s.fringe) {
            // Forelocks sit above the underlayer, taper toward the temples
            // and leave the eyes clear at the widest point of each panel.
            if (sweep || fringe=="split" || fringe=="part" || fringe=="open") {
                for (int sign:{-1,1}) {
                    float d=(float)sign;
                    float part=sweep?-0.29f:fringe=="split"?0.09f:0.f;
                    float height=fringe=="open"?0.38f:fringe=="part"?0.32f:0.23f;
                    for (int k=0;k<2;k++) {
                        float step=0.071f*k;
                        float stop=height+step;
                        lock({V(part*0.62f,cy-0.035f,-0.31f),
                              V(part+d*0.075f,cy*0.76f,-0.012f-step),
                              V(part*0.48f+d*0.24f,stop+0.105f,0.116f-step),
                              V(d*(0.37f+step),stop-0.012f,-0.005f-step*0.5f),
                              V(d*(0.47f+step),stop-0.18f+step,-0.079f)},
                             V(0.55f,0.68f*d,-0.31f*d),0.105f,dye(sign,0,true),-1);
                    }
                }
            }
            if (spike || fringe=="point" || fringe=="fang") {
                int direction=backStyle=="side"?1:-1;
                for (int k=0;k<3;k++) {
                    float d=(float)(k-1);
                    float off=fringe=="jagged"?direction*0.18f:0.025f;
                    float stop=fringe=="point"?0.012f:fringe=="jagged"?0.115f:0.078f;
                    float tip=k==1?stop:0.195f+0.046f*d;
                    lock({V(d*0.08f-off,cy*0.89f,-0.25f),
                          V(d*0.16f-off*0.61f,cy*0.70f,0.043f),
                          V(d*0.21f,cy*0.45f,0.15f-0.044f*std::abs(d)),
                          V(d*0.22f+off*0.43f,tip+0.125f,0.16f-0.054f*std::abs(d)),
                          V(d*0.315f+off,tip,0.145f-0.063f*std::abs(d))},
                         V(1,0,0),k==1?0.128f:0.11f,dye(k-1,0,true),-1);
                }
            }
        }
        if (backStyle=="sheet" && fringe=="point") {
            lock({V(0,cy-0.13f,-0.4f),V(0.05f,cy,-0.44f),
                  V(0.075f,cy+0.085f,-0.47f),V(0.055f,cy+0.126f,-0.46f),
                  V(-0.055f,cy+0.16f,-0.41f)},V(1,0,0),0.036f,Base,-1);
        }
        if (spike) {
            // Offset, swept tufts follow the skull instead of standing upright.
            float lean=backStyle=="tousle"?-1.f:1.f;
            for (int i=0;i<3;i++) {
                float x=lean*(i-1)*0.17f, z=-0.32f-i*0.13f;
                lock({V(x-lean*0.18f,cy-0.19f,z-0.06f),V(x-lean*0.04f,cy-0.052f,z),
                      V(x+lean*0.12f,cy+0.017f-i*0.03f,z+0.018f),
                      V(x+lean*0.26f,cy+0.065f-i*0.057f,z-0.038f),
                      V(x+lean*(0.34f+i*0.042f),cy+(i==0?0.155f:-0.074f*i),z-0.145f)},
                     V(0.28f,0.96f,0.1f),0.111f,i==0?Half:Base,-1);
            }
        }
        joint=AJ_HEAD;
        return;
    }

    for (int sign:{-1,1}) {
        float d=float(sign);
        if (highPart) {
            for (int k=0;k<3;k++) {
                float v=.06f*k;
                lock({V(d*.025f,cy*.81f,-.25f-v),V(d*.14f,cy*.69f,-.052f-v),
                      V(d*.34f,.38f,-.035f-v),V(d*.45f,.19f,-.091f-v),
                      V(d*.49f,-.19f-v,-.14f-v)},V(.53f,d*.84f,-d*.21f),.094f,k==1?Half:Base,-1);
            }
        }
        float length=waves?.94f:bob?0.54f:sweep?(sign>0?1.83f:1.49f):2.04f;
        int chain=AJ_COUNT+2*(int)locks.size();
        locks.push_back({P({d*0.27f,0.28f,-depth}),P({d*0.35f,-length*0.4f,-depth-0.09f}),
                         P({d*0.43f,-length,-depth-0.57f})});
        for (int k=0;k<4;k++) {
            float a0=0.22f+k*0.40f;
            float x=rx*std::sin(a0), back=-0.5f*depth-rz*std::cos(a0);
            float reach=length*(1.f-0.095f*((k*3+(sign>0?1:0))%4));
            float trail=waves?.18f:bob?0.095f:0.56f+0.13f*k;
            float wave=waves?.22f:bob ? 0.025f : (sweep?0.17f:0.11f);
            float sway=(k%2?1.f:-1.f)*wave;
            lock({V(d*x*0.55f,cy*0.76f,back+0.11f),V(d*x*1.04f,0.22f,back-0.024f),
                  V(d*(x*1.08f+wave*0.5f),-reach*0.29f,back-trail*0.48f),
                  V(d*(x+(bob?0.08f:0.185f)+sway*0.65f),-reach*(k%2?0.63f:0.74f),back-trail*0.85f+sway*0.55f),
                  V(d*(x+(k%2?0.17f:0.065f)-sway*0.72f),-reach,back-trail-0.10f*k+sway)},
                 V(std::cos(a0),0,-d*std::sin(a0)),0.18f,dye(sign*(k+1),0,false),chain);
        }
        if (waves) {
            // Fan the temple sections back into a wavy, shoulder-length bob.
            int side=AJ_COUNT+2*(int)locks.size();
            locks.push_back({P({d*.38f,.25f,-.24f}),P({d*.49f,-.14f,-.28f}),P({d*.52f,-.61f,-.52f})});
            for (int k=0;k<5;k++) {
                float t=k*.25f,z=-.12f-.59f*t;
                float wave=.049f*std::sin(4.f*k+d);
                lock({V(d*.22f,cy*.82f,z-.12f),V(d*.47f,.32f,z),
                      V(d*(.44f+wave),.015f,z-.064f),
                      V(d*(.59f-wave),-.29f-t*.09f,z+.018f),
                      V(d*(.49f+wave),-.54f-t*.29f,z-.14f)},
                     V(.66f,0,-d*.83f),.144f,k%2?Half:Base,side);
                lock({V(d*.065f,cy*.85f,-.27f),V(d*.23f,cy*.91f,-.21f-t*.32f),
                      V(d*.43f,cy*.62f,-.19f-t*.29f),V(d*.52f,.25f,z),
                      V(d*(.53f-wave),.066f,z-.15f)},V(.83f,.38f*d,-d*.52f),.09f,Base,-1);
            }
            continue;
        }
        if (sweep && sign>0) {
            // Swept forelock over the part, distinct from the shorter panels.
            lock({V(-0.34f,cy*0.78f,-0.23f),V(-0.08f,cy*0.72f,0.045f),
                  V(0.18f,cy*0.53f,0.12f),V(0.33f,0.21f,0.085f),
                  V(0.39f,-0.045f,0.047f)},V(0.68f,0.72f,0),0.111f,Base,-1);
        }
        // Temple flicks break the outline above the ears.
        lock({V(d*0.18f,cy*0.84f,-0.29f),V(d*0.32f,cy*0.67f,-0.24f),
              V(d*0.45f,0.26f,-0.205f),V(d*0.585f,0.083f,-0.24f),
              V(d*(bob?0.76f:0.68f),bob?0.14f:-0.065f,-0.30f)},
              V(1,0,-d*0.64f),0.105f,Base,-1);
        if (bob) {
            lock({V(d*0.31f,0.32f,-0.48f),V(d*0.44f,0.145f,-0.47f),
                  V(d*0.525f,-0.01f,-0.43f),V(d*0.60f,-0.15f,-0.40f),
                  V(d*0.70f,-0.165f,-0.39f)},V(1,0,-d*0.6f),0.108f,Base,chain);
        }
        bool coloured=s.locks && (s.locks!=3 || sign>0) && (s.locks!=4 || sign<0);
        float end=s.locks==1?-0.36f:bob?-0.58f:sweep && sign<0?-0.46f:-1.32f;
        float out=end<-0.65f?0.43f:0.014f;
        chain=AJ_COUNT+2*(int)locks.size();
        locks.push_back({P({d*0.38f,0.32f,-0.10f}),P({d*0.46f,-0.12f,0.025f}),P({d*0.38f,end,out})});
        lock({V(d*0.27f,cy*0.77f,-0.16f),V(d*0.405f,0.285f,-0.075f),
              V(d*0.445f,-0.035f,0.023f),V(d*(bob?0.46f:0.63f),end*0.62f,out*0.81f),
              V(d*(bob?0.29f:0.42f),end,out)},
              V(1,0,-d*0.75f),bob?0.086f:0.128f,coloured?(sign>0?Accent:Second):dye(sign,0,true),chain);
        if (!bob && end<-0.7f) {
            // A second, shorter ribbon crosses the shoulder on a different arc.
            lock({V(d*0.32f,0.47f,-0.23f),V(d*0.48f,0.17f,-0.145f),
                  V(d*0.50f,-0.19f,-0.04f),V(d*0.73f,-0.63f,0.27f),
                  V(d*0.84f,end*0.77f,0.32f)},V(1,0,-0.6f*d),0.107f,Base,chain);
        }
    }
}

AvatarPieces::AvatarPieces(const AvatarBase& b,const AvatarShape& shape,const Appearance& a,const HairProfile* profile) {
        const auto& s=a.style;
        mesh.kind=AvatarPart::Wear;
        using RGB=glm::u8vec3;
        auto dark=[](RGB c){return RGB(V(c)*0.54f);};
        for (RGB c : {a.hair,dark(a.hair),RGB(glm::mix(V(a.hair),V(255),0.37f)),
                      s.accent,dark(s.accent),s.second,dark(s.second),s.cloth,s.trim,s.metal,dark(s.cloth),
                      RGB(V(a.hair)*0.79f),s.tintOn[2]?s.tintRGB[2]:RGB(glm::mix(V(a.hair),V(255),0.24f)),RGB(glm::mix(V(s.cloth),V(s.trim),0.37f))})
            palette.px.insert(palette.px.end(),{c.r,c.g,c.b,255});
        if (s.suit && !profile) {
            auto light=[](RGB c){return RGB(glm::mix(V(c),V(255),.102f));};
            for (RGB c:{s.coat,dark(s.coat),light(s.coat),s.shirt,RGB(V(s.shirt)*.78f),
                        s.tie,RGB(glm::mix(V(s.tie),V(255),.046f)),s.trousers,RGB(V(s.trousers)*.72f),RGB(V(s.coat)*.29f)})
                palette.px.insert(palette.px.end(),{c.r,c.g,c.b,255});
        }
        const int earTint=int(palette.px.size()/4);
        if (!profile && s.ears) {
            for(RGB c:{a.skin,RGB(V(a.skin)*V(.82f,.6f,.57f))})
                palette.px.insert(palette.px.end(),{c.r,c.g,c.b,255});
        }
        int tintStart=int(palette.px.size()/4);
        RGB beard=s.facialTone(a.hair);
        if (!profile && !s.mask && ((s.beard3D && s.beard) || (s.moustache3D && s.moustache)))
            for (RGB c:{beard,RGB(V(beard)*.79f),dark(beard)})
                palette.px.insert(palette.px.end(),{c.r,c.g,c.b,255});
        int rim=int(palette.px.size()/4);
        if (!profile && s.glasses) {
            RGB frame=s.glasses==1?RGB(167,122,70):RGB(28,24,29);
            palette.px.insert(palette.px.end(),{frame.r,frame.g,frame.b,255});
        }
        if (!profile && s.beard==1 && s.beard3D==1) {
            RGB tint=RGB(glm::mix(V(a.skin),V(beard),.41f));
            palette.px.insert(palette.px.end(),{tint.r,tint.g,tint.b,255});
        }
        if (!profile && s.beard && s.beard3D==2)
            palette.px.insert(palette.px.end(),{192,184,171,255,135,128,119,255,88,81,77,255});
        palette.w=(int)palette.px.size()/4; palette.h=1;
        joint=AJ_HEAD;
        const auto& j=shape.rest;
        const V up(0,1,0);
        const float scale=b.faceW*shape.kHead;
        const auto* face=b.find(AvatarPart::Face,"");
        if (!face || b.eyes.empty()) return;
        float front=0;
        for (auto& q : face->v) front=std::max(front,q.z);
        V origin=j[AJ_HEAD]+(V(0,b.eyes.front().y,front)-b.rest[AJ_HEAD])*shape.kHead;
        auto head=[&](float x,float y,float z){return origin+scale*V(x,y,z);};
        fringeOrigin=origin; fringeScale=scale;
        if (profile) {
            mesh.kind=AvatarPart::Hair;
            haircut(b,a,origin,scale,profile);
            fringeEnd=mesh.v.size();
            return;
        }
        size_t faceStart=mesh.v.size();
        if (!s.mask && ((s.beard3D && s.beard) || (s.moustache3D && s.moustache)))
            facialHair(b,a,origin,scale,tintStart);
        if (s.glasses) {
            // Solid stepped frames in head space. Keep the lens openings empty.
            auto block=[&](V lo,V hi,int ink) {
                V p=origin+scale*lo;
                V x((hi.x-lo.x)*scale,0,0),y(0,(hi.y-lo.y)*scale,0),z(0,0,(hi.z-lo.z)*scale);
                quad(p,p+y,p+x+y,p+x,ink);
                quad(p+z,p+x+z,p+x+y+z,p+y+z,ink);
                quad(p,p+z,p+y+z,p+y,ink);
                quad(p+x,p+x+y,p+x+y+z,p+x+z,ink);
                quad(p+y,p+y+z,p+x+y+z,p+x+y,ink);
                quad(p,p+x,p+x+z,p+z,ink);
            };
            float y=.015f-a.eyeHeight/256.f;
            // Fit against the bridge and brow, rather than the tip of the nose.
            float bridge=-.12f, temple=-.19f;
            for (auto& p:face->v) {
                float x=std::abs(p.x)/b.faceW;
                float dy=(p.y-b.eyes.front().y)/b.faceW-y;
                float depth=(p.z-front)/b.faceW;
                if (x<.06f && std::abs(dy-.02f)<.05f) bridge=std::max(bridge,depth);
                if (x>.22f && x<.35f && std::abs(dy)<.14f) temple=std::max(temple,depth);
            }
            float z=s.mask?.076f:std::min(.014f,bridge+.017f);
            float bend=s.mask?.064f:glm::clamp(z-temple-.054f,.06f,.115f);
            float center=std::abs(b.eyes.front().x)/b.faceW-.012f+s.eyeSpacing*2.f/AvatarLibrary::FR;
            float width=center-.042f-std::max(0,s.eyeSpacing)*1.5f/AvatarLibrary::FR;
            float thick=s.glasses==1?.009f:.013f;
            float span=center-width+.008f;
            block({-span,y+.012f,z},{span,y+.029f,z+.018f},rim);
            for (float d:{-1.f,1.f}) {
                auto bar=[&](float l,float r,float low,float high,float back,float front,int ink) {
                    block({d>0?l:-r,y+low,back},{d>0?r:-l,y+high,front},ink);
                };
                // Polygonal rims with a heavier upper edge on browline frames.
                auto corner=[&](int i,bool inner,float depth) {
                    float t=i*6.2831853f/20;
                    float x=std::cos(t),v=std::sin(t);
                    if (s.glasses!=1) {
                        x=std::copysign(std::sqrt(std::abs(x)),x);
                        v=std::copysign(std::sqrt(std::abs(v)),v);
                    }
                    if (s.glasses==3 && v<0) v*=1.f-.22f*x*x;
                    float h=inner?thick*(v>0 && s.glasses==3?1.85f:1.f):0;
                    float u=center+x*(width-(inner?thick:0.f));
                    return head(d*u,y+v*((s.glasses==1?.107f:.096f)-h),z+depth-bend*(u-.042f)/(2*width));
                };
                for (int i=0;i<20;i++) {
                    V a0=corner(i,false,0),a1=corner(i+1,false,0);
                    V b0=corner(i,true,0),b1=corner(i+1,true,0);
                    V step(0,0,.018f*scale);
                    quad(a0,a1,b1,b0,rim);
                    quad(a0+step,b0+step,b1+step,a1+step,rim);
                    quad(a0,a0+step,a1+step,a1,rim);
                    quad(b0,b1,b1+step,b0+step,rim);
                }
                float outer=center+width;
                bar(outer-.024f,.39f,.014f,.045f,z-bend,z-bend+.023f,rim);
                bar(.369f,.39f,.014f,.044f,-.42f,z-bend+.018f,rim);
                bar(.369f,.39f,-.014f,.024f,-.48f,-.39f,rim);
                bar(outer+.006f,outer+.021f,.023f,.036f,z-bend+.023f,z-bend+.027f,Metal);
            }
        }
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
        for (size_t i=faceStart;i<mesh.v.size();i++) {
            auto& v=mesh.v[i];
            V p=shape.sculpt({v.x,v.y,v.z});
            v.x=p.x; v.y=p.y; v.z=p.z;
        }
        bool custom=s.cut>0 && s.cut!=4;
        fringeBegin=mesh.v.size();
        if (custom && s.cut!=15) haircut(b,a,origin,scale);
        fringeEnd=mesh.v.size();
        if (!custom && s.extension) for (int dir : {-1,1}) {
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
        if (!custom && s.fringe) {
            fringeBegin=mesh.v.size();
            for (int i=-3;i<=3;i++) {
                float x=i*0.105f;
                float end=s.fringe==1 ? 0.10f : s.fringe==2 ? 0.12f-0.045f*i : 0.18f-0.10f*std::abs(i);
                float dx=s.fringe==2 ? 0.09f : x*0.2f;
                blade(head(x*0.64f,0.52f,-0.22f),head(x,0.23f,0.105f-x*x),
                      head(x+dx,end,0.10f-x*x),V(scale*0.069f,0,0),Base,Shade);
            }
            fringeEnd=mesh.v.size();
        }
        for (int sign : {-1,1}) {
            float d=(float)sign;
            if (!custom && s.locks && (s.locks!=3 || sign>0) && (s.locks!=4 || sign<0)) {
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
            if (s.crest==4) {
                // Cupped ears with a rolled rim and a recessed dye panel.
                auto ring=[&](int i,float r,float depth) {
                    float x=r*std::cos(i*.5235988f);
                    return head(d*.484f+x,.542f+r*std::sin(i*.5235988f),-.31f+depth-d*x*.32f);
                };
                for(int i=0;i<12;++i) {
                    int j=i+1;
                    auto a0=ring(i,.283f,0),a1=ring(j,.283f,0);
                    auto b0=ring(i,.234f,.078f),b1=ring(j,.234f,.078f);
                    auto c0=ring(i,.192f,.075f),c1=ring(j,.192f,.075f);
                    triangle(a0,a1,b1,Base); triangle(a0,b1,b0,Base);
                    triangle(b0,b1,c1,Dark); triangle(b0,c1,c0,Dark);
                    triangle(c0,c1,ring(0,0,.038f),Accent);
                    triangle(a1,a0,ring(0,0,-.088f),Base);
                }
            }
            if (s.crest==2 || s.crest==3)
                blade(head(d*0.18f,0.39f,-0.28f),head(d*0.34f,0.57f,-0.23f),
                      head(d*0.45f,0.85f,-0.32f),V(scale*0.105f,0,0),s.crest==2?Base:Metal,s.crest==2?Accent:Dark);
            if (s.ears) {
                joint=AJ_HEAD;
                V upper=head(d*.38f,.055f,-.23f), lower=head(d*.39f,-.15f,-.235f);
                V tip=head(d*(s.ears==1?.63f:.79f),s.ears==1?.09f:.19f,-.40f);
                V ridge=head(d*.53f,.045f,-.19f), inner=head(d*.506f,-.053f,-.198f);
                triangle(upper,ridge,tip,earTint);
                triangle(upper,lower,ridge,earTint);
                triangle(lower,inner,ridge,earTint+1);
                triangle(inner,tip,ridge,earTint+1);
                triangle(lower,tip,inner,earTint);
                triangle(upper,tip,lower,earTint);
            }
            if (s.earrings && (s.earrings==1 || (s.earrings==2)==(sign>0)))
                blade(head(d*0.405f,-0.11f,-0.21f),head(d*0.45f,-0.22f,-0.17f),
                      head(d*0.45f,-0.36f,-0.16f),V(scale*0.042f,0,0),Trim,Metal);
        }
        if (s.crest==1)
            blade(head(0,0.46f,-0.34f),head(-0.12f,0.78f,-0.26f),head(0.19f,0.72f,-0.25f),
                  V(scale*0.04f,0,0),Base,Light);
        if (!s.suit && s.collar) {
            joint=AJ_NECK;
            float r=b.male ? 0.077f : 0.063f;
            band(glm::mix(j[AJ_NECK],j[AJ_HEAD],0.39f),up,r,r,0.034f,s.collar);
        }
        if (!s.suit && s.belt) {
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
        if (!s.suit && (s.wristL || s.wristR || s.cuffL || s.cuffR || s.sleevesL || s.sleevesR)) {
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
            bool covered=s.arms==3 || (left && s.arms==1);
            if (!covered && sleeve==2) fitted(glm::mix(hand,j[joint],0.57f),j[joint]-hand,r*1.24f,
                                glm::length(j[joint]-hand)*0.64f,3);
            if (!covered && wrist) fitted(glm::mix(hand,j[joint],0.21f),j[joint]-hand,r,wrist==3?0.105f:0.052f,wrist);
            if (!covered && sleeve==1) {
                V elbow=j[joint];
                joint=left?AJ_UARM_L:AJ_UARM_R;
                fitted(glm::mix(elbow,j[joint],0.30f),j[joint]-elbow,r*1.39f,0.045f,2);
            }
            joint=left?AJ_CALF_L:AJ_CALF_R;
            V foot=j[left?AJ_FOOT_L:AJ_FOOT_R];
            r=shape.kLeg*(b.male ? 0.078f : 0.071f);
            if (calf && !s.gaiters) fitted(glm::mix(foot,j[joint],0.7f),j[joint]-foot,r,calf==3?0.17f:0.06f,calf);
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
            } else if (s.wings==1 || s.wings==2) {
                joint=AJ_SPINE3;
                float d=left?1.f:-1.f;
                V root=j[joint]+V(d*0.055f,0,-0.125f);
                for (int i=0;i<3;i++)
                    blade(root,root+V(d*0.29f,0.11f-i*0.095f,-0.135f),
                          root+V(d*(0.53f-i*0.061f),0.38f-i*0.245f,-0.22f),
                          V(0,0.068f,0),s.wings==1?Metal:Fabric,i==0?Trim:Dark);
            }
        }
        // Faceted leather sections in rest space, rigid to their attachment joint.
        auto section=[&](V a,V b,float r,float end,int color,int sides=10) {
            V axis=glm::normalize(b-a);
            V x=glm::normalize(glm::cross(axis,std::abs(axis.z)>.92f?V(0,1,0):V(0,0,1)));
            V z=glm::cross(axis,x);
            auto radial=[&](int i) { float t=i*6.2831853f/sides; return x*std::cos(t)+z*std::sin(t); };
            for(int i=0;i<sides;i++) {
                V u=radial(i),v=radial(i+1);
                quad(a+r*u,a+r*v,b+end*v,b+end*u,color);
            }
        };
        if (s.wings==4) {
            joint=AJ_SPINE3;
            V top=j[AJ_CLAV_R]+V(-.142f,.085f,-.211f);
            V base=j[AJ_SPINE1]+V(.128f,-.082f,-.196f);
            V axis=glm::normalize(top-base), across=glm::normalize(V(axis.y,-axis.x,0));
            section(base,top,.057f,.082f,Accent);
            for(float u:{.22f,.74f}) {
                V p=glm::mix(base,top,u);
                float r=glm::mix(.057f,.082f,u)+.004f;
                // The case stands off the back on two leather loops.
                V mount=glm::mix(p,j[AJ_SPINE2],.35f);
                mount.z=-.066f;
                section(p,mount,.024f,.032f,AccentDark,6);
                section(p,p+axis*.024f,r,r+.001f,AccentDark);
                section(p,p+axis*.005f,r+.001f,r+.001f,Metal);
            }
            section(base-axis*.012f,base+axis*.03f,.061f,.064f,AccentDark);
            section(top-axis*.046f,top,.086f,.086f,AccentDark);
            section(top-axis*.013f,top,.087f,.087f,Metal);
            section(top,top-axis*.025f,.086f,.001f,AccentDark);
            section(base-axis*.012f,base,.061f,.001f,AccentDark);
            for(int i=-1;i<=1;i++) {
                V root=top+across*(i*.041f), dir=glm::normalize(axis+across*(i*.105f));
                V end=root+dir*(.225f-.038f*i*i);
                section(root-dir*.045f,end,.006f,.006f,Metal,6);
                for(float side:{-1.f,1.f}) {
                    V wing=side*across*.023f;
                    quad(end-dir*.112f,end-dir*.029f,end+wing,end-dir*.084f+wing,side<0?Trim:Fabric);
                }
            }
        }
        if (s.gloves) {
            // Follow the actual hand surface, retaining the wrist blend.
            if(auto body=b.find(AvatarPart::Body,"")) {
                for(size_t i=0;i+2<body->idx.size();i+=3) {
                    bool glove=false;
                    for(int k=0;k<3;k++) {
                        auto bone=body->v[body->idx[i+k]].bone[0];
                        glove|=bone==AJ_HAND_L || bone==AJ_HAND_R;
                    }
                    if(!glove) continue;
                    for(int k=0;k<3;k++) {
                        auto v=body->v[body->idx[i+k]];
                        V p=avatarMove(b,shape,{v.x,v.y,v.z},v.bone,v.weight)+V(v.nx,v.ny,v.nz)*(.003f/127.f);
                        v.x=p.x; v.y=p.y; v.z=p.z; v.hide=0;
                        v.u=uint16_t((Accent+.5f)*65535/palette.w); v.v=32767;
                        mesh.idx.push_back(uint32_t(mesh.v.size())); mesh.v.push_back(v);
                    }
                }
            }
            for(bool left:{false,true}) {
                joint=left?AJ_LARM_L:AJ_LARM_R;
                V wrist=j[left?AJ_HAND_L:AJ_HAND_R], fore=j[joint]-wrist;
                float r=shape.kArm*(b.male?.049f:.043f);
                section(wrist-.03f*fore,wrist+.36f*fore,r,r*1.22f,AccentDark);
                section(wrist+.04f*fore,wrist+.31f*fore,r*1.09f,r*1.25f,Accent);
                section(wrist+.29f*fore,wrist+.36f*fore,r*1.27f,r*1.29f,Metal);
            }
        }
        garmentBegin=mesh.v.size();
        layers(b,shape,a);
    }

// Build once per appearance. Cross sections follow the shaped body and shirt,
// including their front/back offset. Between rows, share the spine rotation.
void AvatarPieces::layers(const AvatarBase& b,const AvatarShape& shape,const Appearance& a) {
    const auto& s=a.style;
    if (!(s.suit || s.outer || s.arms || s.lower || s.gaiters)) return;
    const auto& j=shape.rest;
    std::vector<V> torso;
    std::array<std::vector<V>,AJ_COUNT> limb;
    auto scan=[&](const AvatarMesh* m) {
        if (!m) return;
        for (auto& q:m->v) {
            int k=q.bone[0];
            if (k>=AJ_COUNT) continue;
            V p=avatarMove(b,shape,{q.x,q.y,q.z},q.bone,q.weight);
            limb[k].push_back(p);
            if (k<=AJ_SPINE3 || k==AJ_CLAV_L || k==AJ_CLAV_R ||
                k==AJ_THIGH_L || k==AJ_THIGH_R) torso.push_back(p);
        }
    };
    scan(b.find(AvatarPart::Body,""));
    if (!s.suit && a.avTop && s.outer!=4) scan(b.find(AvatarPart::Wear,avlook::TOPS[a.avTop]));
    if (!s.suit && a.avBottom && s.lower<3) scan(b.find(AvatarPart::Wear,avlook::BOTTOMS[a.avBottom]));
    if (!s.suit && s.lower!=5 && a.avWarmers) scan(b.find(AvatarPart::Wear,"Legwarmers"));
    const float hip=j[AJ_PELVIS].y, neck=j[AJ_NECK].y, h=neck-hip;
    const float tau=6.2831853f;
    // Intersect adjacent tangent planes of the horizontal convex hull.
    enum { N=24 };
    using Ring=std::array<V,N+1>;
    auto ring=[&](float t,float ease,bool pleat) {
        Ring row;
        float y=hip+h*t;
        std::array<float,N+1> support{};
        for (int i=0;i<=N;i++) {
            float angle=(i-0.5f)*tau/N;
            V dir(std::sin(angle),0,std::cos(angle));
            float distance=0.062f;
            for (V p:torso) {
                float dy=std::abs(p.y-y);
                if (dy<0.095f) distance=std::max(distance,glm::dot(dir,p)-std::max(0.f,dy-0.026f)*0.8f);
            }
            support[i]=distance+ease;
        }
        for (int i=0;i<N;i++) {
            float angle=i*tau/N;
            V radial(std::sin(angle),0,std::cos(angle));
            V tangent(radial.z,0,-radial.x);
            float u=(support[i]+support[i+1])/(2*std::cos(tau/(2*N)));
            float v=(support[i+1]-support[i])/(2*std::sin(tau/(2*N)));
            float drop=pleat ? glm::clamp(-t/0.32f,0.f,1.f) : 0.f;
            // Shape the pleats progressively below the hip, raising side seams.
            float fold=drop*(i%2 ? 0.015f : -0.003f);
            float lift=drop*(0.031f*radial.x*radial.x+0.009f*std::sin(4*angle)+.007f*std::cos(6*angle));
            row[i]=V(0,y+lift,0)+radial*(u+fold)+tangent*(v+drop*0.009f*std::sin(6*angle));
        }
        row[N]=row[0];
        return row;
    };
    const auto fitting=gClothing.get("outer",s.outer).fit;
    TorsoSurface surface(b,shape,!s.suit && (s.outer<=8 || s.outer==13) && fitting.strength>0);
    // Preserve the fitted body's clearance. Transfer the source silhouette
    // relative to its waist instead of scaling every avatar to the source rig.
    auto drape=[&](Ring row,const int (&section)[26],const int (&waist)[26],float strength) {
        for (int i=0;i<N;i++) {
            float angle=i*tau/N;
            V radial(std::sin(angle),0,std::cos(angle));
            float growth=(section[0]-waist[0])*radial.x*radial.x+
                         (section[1]-waist[1])*radial.z*radial.z;
            float offset=section[2+i]+0.24f*growth;
            row[i]+=radial*glm::clamp(offset*.001f*strength,-.003f,.026f);
        }
        row[N]=row[0];
        return row;
    };
    // Twelve drivers per hem, two per pair of sleeves or shorts. The draw
    // reuses the hair matrix slots after the locks and cape have taken theirs.
    constexpr int segments=12;
    static_assert(AJ_COUNT+12+2*segments+4<=AV_SKIN,"accessory skin budget");
    const int base=AJ_COUNT+2*(int)(locks.size()+tails.size());
    auto driver=[&](V bind,int parent,ClothMaterial material,bool skirt=false) {
        if (material.travel<=0 || base+(int)cloth.points.size()>=AV_SKIN) return -1;
        cloth.points.push_back({bind,parent,material,-1,skirt});
        return base+(int)cloth.points.size()-1;
    };
    auto hemDrivers=[&](const Ring& row,bool skirt,int parent,ClothMaterial m) {
        if (m.travel<=0 || base+(int)cloth.points.size()+segments>AV_SKIN) return -1;
        int first=base+(int)cloth.points.size();
        for (int k=0;k<segments;k++) {
            driver(row[k*2+1],parent,m,skirt);
            if (skirt || k+1<segments)
                cloth.points.back().neighbour=first-base+(k+1)%segments;
        }
        return first;
    };
    const bool sweats=!s.suit && s.lower==5;
    if (s.suit || sweats) {
        const bool coat=s.jacket!=2, open=s.jacket==1;
        // Matching indices in the suit-only extension of the gear palette.
        enum { Wool=14, Shadow, Lapel, Cotton, Fold, Silk, Knot, Button=23 };
        const int Trouser=sweats?7:21, Crease=sweats?10:22;
        auto spine=[&](size_t first,int free=-1,float limit=0.f) {
            for (size_t i=first;i<mesh.v.size();i++) {
                auto& q=mesh.v[i];
                int k=AJ_PELVIS;
                while (k<AJ_SPINE2 && q.y>j[k+1].y) ++k;
                float u=glm::clamp((q.y-j[k].y)/(j[k+1].y-j[k].y),0.f,1.f);
                int amount=0;
                if (free>=0) {
                    float t=(q.y-hip)/h;
                    amount=int(175*(1-glm::smoothstep(limit,limit+.16f,t)));
                    q.bone[2]=uint8_t(free);
                    q.weight[2]=uint8_t(amount);
                }
                q.bone[0]=uint8_t(k); q.bone[1]=uint8_t(k+1);
                q.weight[1]=uint8_t((255-amount)*u);
                q.weight[0]=255-amount-q.weight[1];
            }
        };
        size_t begin=mesh.v.size();
        if (s.suit) {
        auto stud=[&](V p,float r,int tint) {
            for (int i=0;i<8;i++) {
                auto rim=[&](float a){return p+r*V(std::sin(a),std::cos(a),0);};
                triangle(rim(i*tau/8),rim((i+1)*tau/8),p+V(0,0,.004f),tint);
            }
        };
        // Shared stations keep the placket, tie and lapels on the same chest.
        constexpr float levels[]={-.105f,.025f,.125f,.18f,.27f,.39f,.50f,.61f,.70f,.78f,.84f,.90f,.96f,1.02f};
        constexpr int last=13;
        Ring body[last+1];
        // Centre the stand on the shaped neck. Several bases weight the
        // neck to the head or clavicles, and its centre can sit behind the joint.
        float neckLength=j[AJ_HEAD].y-neck;
        float topY=neck+.44f*neckLength;
        V low(1.f),high(-1.f);
        int samples=0;
        for (int bone:{AJ_NECK,AJ_HEAD,AJ_SPINE3,AJ_CLAV_L,AJ_CLAV_R}) for (V p:limb[bone]) {
            if (std::abs(p.y-topY)>.14f*neckLength || std::abs(p.x)>.09f || std::abs(p.z)>.11f) continue;
            low=glm::min(low,p); high=glm::max(high,p);
            ++samples;
        }
        float collarX=samples?glm::clamp((high.x-low.x)*.5f+.005f,.036f,.081f):.054f;
        float collarZ=samples?glm::clamp((high.z-low.z)*.5f+.005f,.034f,.078f):.052f;
        float centreZ=samples?(high.z+low.z)*.5f:0;
        auto collar=[&](int i,float ease,float y) {
            float a0=(i%N)*tau/N;
            return V((collarX+ease)*std::sin(a0),y,centreZ+(collarZ+ease)*std::cos(a0));
        };
        float breadth=glm::clamp(std::abs(j[AJ_UARM_L].x)*.38f,.066f,.094f);
        float suitEase=gClothing.get("suit",1).fit.thickness;
        for (int k=0;k<=last;k++) {
            float t=levels[k];
            body[k]=ring(t,suitEase,false);
            for (int i=0;i<=N;i++) {
                auto& p=body[k][i];
                if (k>=11) p.y+=.023f-.15f*std::abs(p.x);
                if (k==12) p.y+=.009f;
                if (k==last) p=collar(i,.009f,neck+.31f*neckLength);
            }
        }
        auto front=[&](int k,float x,float extra) {
            V p=body[k][0];
            p.x=x; p.z+=extra;
            return p;
        };
        joint=AJ_PELVIS;
        begin=mesh.v.size();
        for (int k=2;k<last;k++) {
            for (int i=0;i<N;i++)
                quad(body[k][i],body[k][i+1],body[k+1][i+1],body[k+1][i],Cotton);
            if (!coat || open || (s.noTie && k>=7)) {
                auto placket=[&](int row,float d){return front(row,d*.009f,.004f);};
                quad(placket(k,-1),placket(k,1),placket(k+1,1),placket(k+1,-1),Fold);
                if (s.noTie && k>=4 && k%2==0) stud(front(k,0,.008f),.0065f,Button);
            }
        }
        spine(begin);
        begin=mesh.v.size();
        for (int i=0;i<N;i++) {
            V a0=collar(i,0,topY), a1=collar(i+1,0,topY);
            quad(body[last][i],body[last][i+1],a1,a0,Cotton);
            quad(a0,a1,collar(i+1,-.007f,topY-.003f),collar(i,-.007f,topY-.003f),Fold);
        }
        spine(begin);
        if (!s.noTie) {
            begin=mesh.v.size();
            int bottom=coat && !open?6:3;
            auto ribbon=[&](int k,int side) {
                float w=k==bottom?0.f:k==12?.016f:.019f+.013f*(1.f-levels[k]);
                return front(k,w*side,side==0?.021f:.013f);
            };
            for (int k=bottom;k<12;k++) for (int d:{-1,1})
                quad(ribbon(k,0),ribbon(k,d),ribbon(k+1,d),ribbon(k+1,0),d<0?Silk:Knot);
            V knot=collar(0,.020f,topY-.003f), half(.023f,0,0);
            quad(front(12,-.017f,.024f),front(12,.017f,.024f),knot+half,knot-half,Silk);
            auto m=gClothing.get("suit",2);
            m.travel*=.27f;
            int tip=bottom==3?driver(front(3,0,.016f),AJ_SPINE1,m):-1;
            spine(begin,tip,levels[bottom]);
        }
        if (coat) {
            auto cloth=gClothing.get("suit",1);
            cloth.travel*=open?.42f:.19f;
            for (int d:{-1,1}) {
                begin=mesh.v.size();
                auto panel=[&](int k,int n) {
                    float v=glm::smoothstep(.49f,1.f,levels[k]);
                    float gap=open?breadth*(1.14f-.34f*levels[k]):.004f*v;
                    gap+=v*(open?.018f:breadth*.82f);
                    if (k==0) gap+=open?.018f:.039f;
                    if (open && k<5) gap+=.019f*(5-k)/5.f;
                    V p=body[k][d>0?n:N-n];
                    float a0=n*tau/N;
                    p+=V(d*std::sin(a0),0,std::cos(a0))*(k==0?.029f:k<=3?.032f:.016f);
                    if (k==last) {
                        p+=V(d*.013f*std::sin(a0),-.005f,.013f*std::cos(a0));
                        gap=std::min(gap,collarX*.75f);
                    }
                    if (n<=2) {
                        V edge=front(k,d*gap,.032f);
                        if (k==0) edge.y+=.023f;
                        if (n==0) return edge;
                        V end=body[k][d>0?3:N-3]+V((k==last?.033f:.012f)*d,0,.014f);
                        p=glm::mix(edge,end,n/3.f);
                        p.z+=.012f;
                    }
                    return p;
                };
                for (int k=0;k<last;k++) {
                    for (int n=0;n<12;n++)
                        quad(panel(k,n),panel(k,n+1),panel(k+1,n+1),panel(k+1,n),
                             n==5 || n==11?Shadow:Wool);
                    if (k>=6) {
                        // Notched lapel, broad at the shoulder and pointed at the closure.
                        auto fold=[&](int r,float width) {
                            V p=panel(r,0)+V(0,0,.009f);
                            p.x+=d*width*breadth;
                            return p;
                        };
                        constexpr float widths[]={0,.30f,.54f,.79f,.99f,.55f,.90f,.12f};
                        quad(fold(k,0),fold(k,widths[k-6]),fold(k+1,widths[k-5]),fold(k+1,0),Lapel);
                    }
                    if ((k==3 || k==4 || k==5) && d==1)
                        stud(panel(k,0)+V(open?.018f:0.f,0,.013f),.013f,Button);
                }
                V left=panel(3,1)+V(0,0,.008f), right=panel(3,3)+V(0,.013f,.008f);
                V drop(0,-.016f,.003f);
                quad(left,right,right+drop,left+drop,Lapel);
                int free=driver(panel(0,3),AJ_PELVIS,cloth);
                spine(begin,free,.01f);
            }
        }
        begin=mesh.v.size();
        for (int d:{-1,1}) {
            V point=front(11,d*.048f,.041f);
            V edge=collar(0,.017f,topY)+V(d*.019f,0,0);
            V corner=collar(d>0?4:N-4,.011f,topY-.003f);
            V crease=front(12,d*.031f,.037f);
            V outer=front(12,d*.071f,.034f);
            quad(edge,crease,outer,corner,Cotton);
            triangle(crease,point,outer,Fold);
        }
        spine(begin);
        }
        // Fit each sleeve and trouser leg to its own two-bone chain.
        Ring waist=ring(.198f,.030f,false), belt=ring(.139f,.031f,false), seat=ring(-.058f,.026f,false);
        if (sweats) {
            joint=AJ_PELVIS;
            waist=ring(.139f,.012f,false);
            belt=ring(.086f,.015f,false);
            seat=ring(-.058f,.021f,false);
            Ring lip=ring(.144f,.003f,false);
            for (int i=0;i<N;i++) {
                float sag=.009f*std::max(0.f,std::cos(i*tau/N));
                waist[i].y-=sag; belt[i].y-=sag; lip[i].y-=sag;
            }
            lip[N]=lip[0]; waist[N]=waist[0]; belt[N]=belt[0];
            for (int i=0;i<N;i++) quad(lip[i],lip[i+1],waist[i+1],waist[i],Fabric);
            for (float d:{-1.f,1.f}) {
                V top=glm::mix(waist[0],belt[0],.44f)+V(.009f*d,0,.006f);
                V mid=belt[0]+V(.013f*d,-.012f,.013f);
                V end=glm::mix(belt[0],seat[0],d>0?.86f:.68f)+V(.019f*d,0,.015f);
                V w(.0025f,0,0);
                quad(top-w,top+w,mid+w,mid-w,Trim);
                quad(mid-w,mid+w,end+w,end-w,Trim);
                V tip(0,-.009f,0);
                quad(end-w,end+w,end+tip+w,end+tip-w,Metal);
            }
        }
        if (!sweats && (!coat || open)) {
            begin=mesh.v.size();
            V top=waist[0]+V(0,0,.007f),bottom=belt[0]+V(0,0,.007f),w(.024f,0,0);
            quad(top-w,top+w,bottom+w,bottom-w,Metal);
            V inset(.017f,0,0),out(0,0,.002f);
            V l=glm::mix(top,bottom,.2f)+out,r=glm::mix(top,bottom,.8f)+out;
            quad(l-inset,l+inset,r+inset,r-inset,Crease);
            spine(begin);
        }
        for (auto* row:{&waist,&belt,&seat}) (*row)[0].x=(*row)[N].x=(*row)[12].x=0;
        for (int d:{-1,1}) for (bool leg:{false,true}) {
            if (sweats && !leg) continue;
            int root=leg?(d>0?AJ_THIGH_L:AJ_THIGH_R):(d>0?AJ_UARM_L:AJ_UARM_R);
            V axis=glm::normalize(j[root+2]-j[root]);
            V x=glm::normalize(glm::cross(V(0,0,1),axis)),z=glm::cross(axis,x);
            float r=leg?shape.kLeg*.104f:shape.kArm*(b.male?.073f:.061f);
            // The forearm bone runs forward of the mesh centre. Sample two
            // cross sections away from the hand and interpolate their offsets.
            auto armOffset=[&](float t) {
                V axisArm=j[root+2]-j[root+1];
                V mid=j[root+1]+axisArm*t;
                glm::vec2 lo(1.f),hi(-1.f);
                for (V p:limb[root+1]) {
                    V delta=p-mid;
                    if (std::abs(glm::dot(delta,axisArm))>.12f*glm::dot(axisArm,axisArm)) continue;
                    glm::vec2 uv(glm::dot(x,delta),glm::dot(z,delta));
                    lo=glm::min(lo,uv);
                    hi=glm::max(hi,uv);
                }
                glm::vec2 offset=(lo+hi)*.5f;
                return x*offset.x+z*offset.y;
            };
            V elbowOffset=leg?V(0):armOffset(.18f);
            V wristOffset=leg?V(0):armOffset(.77f);
            auto loop=[&](float t,float width) {
                std::array<V,12> row;
                V center=t<=1?glm::mix(j[root],j[root+1],t):glm::mix(j[root+1],j[root+2],t-1);
                float radius=r*width;
                bool tapered=!leg && t>.5f;
                if (tapered) {
                    float u=glm::smoothstep(1.18f,1.77f,t);
                    center+=glm::mix(elbowOffset,wristOffset,u)*glm::smoothstep(.45f,1.15f,t);
                } else if (t>-.09f) for (int bone:{root,root+1}) for (V p:limb[bone]) {
                    V delta=p-center;
                    float along=glm::dot(delta,axis);
                    if (std::abs(along)<.032f)
                        radius=std::max(radius,std::min(r*1.13f,glm::length(delta-axis*along)+.006f));
                }
                for (int i=0;i<12;i++) {
                    float angle=d*i*tau/12;
                    float ridge=leg && !sweats && (i==0 || i==6)?.009f:0.f;
                    row[i]=center+radius*(tapered?.91f:1.f)*x*std::sin(angle)+(radius+ridge)*z*std::cos(angle);
                }
                return row;
            };
            int foldBone=-1;
            if (sweats) {
                auto knit=gClothing.get("lower",5);
                knit.travel*=.22f;
                foldBone=driver(glm::mix(j[root+1],j[root+2],.68f),root+1,knit);
            }
            auto prev=loop(leg?.32f:-.18f,leg?1.02f:.48f);
            auto bind=[&](size_t first) {
                for (size_t k=first;k<mesh.v.size();k++) {
                    auto& q=mesh.v[k];
                    V p(q.x,q.y,q.z);
                    float t=glm::dot(p-j[root],axis)/glm::length(j[root+1]-j[root]);
                    float w=glm::smoothstep(.78f,1.22f,t);
                    int other=root+1;
                    if (leg && t<.49f) {
                        w=1.f-glm::smoothstep(.01f,.42f,t)*glm::smoothstep(0.f,.089f,std::abs(p.x));
                        other=AJ_PELVIS;
                    } else if (!leg && t<.22f) {
                        w=.55f*(1-glm::smoothstep(-.18f,.22f,t));
                        other=root-1;
                    }
                    q.bone[0]=uint8_t(root); q.bone[1]=uint8_t(other);
                    q.weight[1]=uint8_t(w*255); q.weight[0]=255-q.weight[1];
                    if (foldBone>=0 && t>1.24f) {
                        float follow=glm::smoothstep(1.24f,1.63f,t)*(1-glm::smoothstep(1.73f,1.88f,t));
                        q.bone[0]=uint8_t(foldBone);
                        q.weight[0]=uint8_t(follow*190);
                        q.weight[1]=255-q.weight[0];
                    }
                }
            };
            if (leg) {
                auto seam=[&](const Ring& row,int i) {
                    if (i<=6) return row[d>0?2*i:N-2*i];
                    float t=(i-6)/6.f;
                    V p=glm::mix(row[12],row[0],t);
                    p.y-=.091f*std::sin(t*3.14159f);
                    return p;
                };
                begin=mesh.v.size();
                for (int i=0;i<12;i++) {
                    if (i<6) {
                        quad(seam(waist,i),seam(waist,i+1),seam(belt,i+1),seam(belt,i),Crease);
                        if (sweats) {
                            auto gather=[&](int k) {
                                V p=glm::mix(seam(belt,k),seam(seat,k),.34f);
                                V dir=glm::normalize(V(p.x,0,p.z));
                                return p+dir*(k%2?.007f:.002f);
                            };
                            quad(seam(belt,i),seam(belt,i+1),gather(i+1),gather(i),Fabric);
                            quad(gather(i),gather(i+1),seam(seat,i+1),seam(seat,i),Fabric);
                        } else quad(seam(belt,i),seam(belt,i+1),seam(seat,i+1),seam(seat,i),Trouser);
                    }
                    quad(seam(seat,i),seam(seat,i+1),prev[(i+1)%12],prev[i],Trouser);
                }
                bind(begin);
            }
            auto section=[&](float t,float width,int tint) {
                auto next=loop(t,width);
                begin=mesh.v.size();
                for (int i=0;i<12;i++) {
                    int n=(i+1)%12;
                    quad(prev[i],prev[n],next[n],next[i],leg && !sweats && i==6?Crease:tint);
                }
                bind(begin);
                prev=next;
            };
            if (sweats) {
                // Loose knit pools over a narrow ribbed ankle cuff.
                section(.55f,1.15f,Trouser); section(.86f,1.08f,Trouser);
                section(.99f,1.02f,Trouser); section(1.12f,1.11f,Trouser);
                section(1.36f,1.03f,Trouser); section(1.65f,.98f,Trouser);
                section(1.73f,.90f,Trouser); section(1.81f,.99f,Trouser);
                section(1.86f,.91f,Trouser); section(1.88f,.63f,Crease);
                section(1.97f,.60f,Crease); section(1.97f,.33f,Crease);
            } else if (leg) {
                section(.59f,.94f,Trouser); section(.88f,.81f,Trouser);
                section(1.f,.79f,Trouser); section(1.18f,.80f,Trouser);
                section(1.45f,.77f,Trouser); section(1.78f,.68f,Trouser);
                section(1.89f,.70f,Trouser); section(1.93f,.66f,Crease); section(1.93f,.34f,Crease);
            } else {
                int main=coat?Wool:Cotton;
                section(-.05f,1.08f,main); section(.12f,1.14f,main);
                section(.55f,coat?1.04f:1.f,main); section(.87f,coat?.94f:.90f,main);
                section(1.f,coat?.89f:.85f,main);
                section(1.16f,coat?.82f:.78f,main);
                section(1.42f,coat?.70f:.66f,main);
                section(1.70f,coat?.59f:.55f,main);
                section(1.80f,coat?.56f:.52f,coat?Shadow:Fold);
                section(1.82f,.49f,Fold); section(1.93f,.48f,Cotton);
                section(1.93f,.34f,Fold);
            }
        }
        if (s.suit) return;
    }
    int jacket=-1, pleats=-1;

    const bool apron=s.outer==7;
    const bool ranger=s.outer==6 || apron;
    if (ranger || (s.outer && s.outer<4) || s.lower==1) {
        size_t first=mesh.v.size();
        joint=AJ_PELVIS;
        bool plate=s.outer==2, bomber=s.outer==3;
        float hem=ranger ? -.30f : bomber ? 0.04f : plate ? 0.29f : 0.44f;
        if (ranger) {
            // Fit each band to the body hull. Sample the harness on the same
            // rings so it shares spine weights and follows chest scaling.
            auto tunic=[&](float t) {
                Ring row=ring(t,.021f+.14f*std::max(0.f,-t),false);
                for(int i=0;i<=N;i++) {
                    float a=i*tau/N;
                    if(t<0) row[i].y+=.014f*std::cos(4*a)*(-t/.30f);
                    if(t==.92f) row[i].y+=.037f;
                    if(t>.92f) row[i]=V(.088f*std::sin(a),neck+.035f-.038f*std::pow(std::max(0.f,std::cos(a)),8.f),.085f*std::cos(a));
                }
                return row;
            };
            Ring prev=tunic(hem);
            jacket=hemDrivers(prev,true,AJ_PELVIS,gClothing.get("outer",s.outer));
            float u=-4.f;
            for(float t:{-.27f,-.24f,-.14f,0.f,.09f,.11f,.18f,.20f,.31f,.43f,.55f,.64f,.70f,.81f,.92f,1.f}) {
                Ring next=tunic(t);
                for(int i=0;i<N;i++) {
                    int edge=std::min(i,N-1-i);
                    int tint=t<-.26f ? Trim : edge==5 ? Dark : Fabric;
                    if(t>.09f && t<=.20f) tint=t==.18f ? (edge==0?Metal:Accent) : AccentDark;
                    if(apron) {
                        // Two shoulder straps, brass studs, bib, waist tie and folded hem.
                        if(edge<3 && t<=.70f) tint=Accent;
                        if(edge==2 && t>.70f) tint=t==.81f?Metal:AccentDark;
                        if(t==.70f && edge<3) tint=Trim;
                        if(t==.18f || t==-.27f) tint=AccentDark;
                        if(t==.20f) tint=Trim;
                        if(edge<2 && t<=.09f && t>=-.14f) {
                            V lip(0,0,.007f);
                            quad(prev[i]+lip,prev[i+1]+lip,next[i+1]+lip,next[i]+lip,t==.09f?Trim:AccentDark);
                        }
                    }
                    if(t==1.f || (!apron && t==.92f && edge<3)) {
                        auto line=[&](int k,float h) {
                            V p=glm::mix(prev[k],next[k],h);
                            return p+glm::normalize(V(p.x,.08f,p.z))*.004f;
                        };
                        float from=t==1.f?.72f:.18f+.18f*edge;
                        quad(line(i,from),line(i+1,from),line(i+1,from+.14f),line(i,from+.14f),Trim);
                    }
                    quad(prev[i],prev[i+1],next[i+1],next[i],tint);
                    // Stitched chevrons follow the front panels and their skin weights.
                    if(!apron && ((t==-.14f && edge<4) || (t==.70f && edge<2))) {
                        auto stitch=[&](int n,float f){ return glm::mix(prev[n],next[n],f)+V(0,0,.003f); };
                        float l=i%2?.19f:.68f, r=.87f-l;
                        quad(stitch(i,l),stitch(i+1,r),stitch(i+1,r+.16f),stitch(i,l+.16f),Trim);
                    }
                }
                if(!apron && t>.20f && t<=.92f) {
                    auto point=[&](const Ring& row,float f) {
                        f+=N;
                        int k=int(f);
                        V p=glm::mix(row[k%N],row[(k+1)%N],f-k);
                        p.z+=.022f;
                        return p;
                    };
                    float v=glm::mix(-4.f,3.7f,(t-.20f)/.72f);
                    quad(point(prev,u-.58f),point(prev,u+.58f),point(next,v+.58f),point(next,v-.58f),t==.70f?Metal:Accent);
                    u=v;
                }
                prev=next;
            }
        }
        if (s.outer && s.outer<4) {
            float ease=bomber ? 0.029f : plate ? 0.026f : 0.018f;
            Ring prev=ring(hem,ease*0.65f,false);
            int level=0;
            const auto& outline=garmentFit::jacket;
            if (!plate) prev=drape(prev,outline[0],outline[0],.6f);
            jacket=hemDrivers(prev,false,bomber?AJ_PELVIS:AJ_SPINE2,gClothing.get("outer",s.outer));
            for (float t:{hem+0.04f,hem+0.08f,0.59f,0.72f,0.86f,0.96f,1.01f}) {
                float waist=glm::smoothstep(0.04f,0.23f,t)*(1-glm::smoothstep(0.23f,0.55f,t));
                Ring next=ring(t,ease*(1-0.33f*waist),false);
                if (!plate) next=drape(next,outline[++level],outline[0],bomber?.52f:.78f);
                if (!plate) for (int i=0;i<=N;i++) {
                    int edge=std::min(i,N-i);
                    float lapel=glm::smoothstep(0.62f,0.97f,t);
                    if (edge==1 || edge==2) {
                        next[i].x+=(i<N/2?1.f:-1.f)*lapel*(edge==1?0.048f:0.036f);
                        next[i].z-=lapel*0.017f;
                    }
                    if (edge==1 && t<0.60f) next[i].x*=0.56f;
                    float a0=i*tau/N;
                    if (t<hem+0.1f) next[i].y+=0.012f*std::sin(a0+0.6f);
                    if (bomber && level==2) {
                        next[i]+=V(std::sin(a0),0,std::cos(a0))*(.012f+.006f*std::cos(6*a0));
                        next[i].y+=.008f*std::sin(5*a0);
                    }
                    if (!bomber && edge<=3 && level<=2)
                        next[i].y-=.019f*(3-edge)*(1-level*.4f);
                }
                if (t>=0.86f) {
                    // Slope the yoke toward the arm sockets instead of a flat shelf.
                    for (auto& p:next) {
                        float side=std::abs(p.x);
                        p.y+=t>.9f?.027f-.16f*side:.012f-.14f*side;
                        p.x*=t>0.9f?.965f:1.01f;
                        p.z*=1.06f;
                    }
                }
                if (t>1) {
                    for (int i=0;i<=N;i++)
                        next[i]=V(0.085f*std::sin(i*tau/N),neck+.025f,0.079f*std::cos(i*tau/N));
                }
                for (int i=0;i<N;i++) {
                    int edge=std::min(i,N-1-i);
                    if (!plate && edge==0) continue;
                    int tint=plate ? Metal : Fabric;
                    if (!plate && edge==1) tint=t>.86f ? Trim : Dark;
                    else if (!plate && t>1) tint=Dark;
                    else if (t<hem+0.05f || t>1) tint=Trim;
                    else if (t<hem+0.09f || edge==5 || (plate && edge==4)) tint=Dark;
                    else if (plate && (edge==0 || (t==0.86f && edge>=2))) tint=Fabric;
                    else if (plate && t==0.72f && edge==1) tint=Trim;
                    else if (bomber && edge>=8 && t==0.86f) tint=Trim;
                    else if (!bomber && !plate && i==2 && t==0.72f) tint=Metal;
                    quad(prev[i],prev[i+1],next[i+1],next[i],tint);
                    if (!plate && edge==2 && t==.72f) {
                        // Welt pocket inset on the chest, anchored to the same spine blend.
                        V out(0,0,.005f);
                        V l=glm::mix(prev[i],next[i],.32f)+out;
                        V r=glm::mix(prev[i+1],next[i+1],.55f)+out;
                        V lip(0,.009f,.002f);
                        quad(l,r,r+lip,l+lip,Dark);
                        quad(l+lip,r+lip,r+lip*1.38f,l+lip*1.38f,Trim);
                    }
                    if (plate && t==0.72f && edge==0) {
                        V jewel=glm::mix(prev[0],next[0],0.5f)+V(0,0,0.016f);
                        V tip=jewel+V(0,0.066f,0), base=jewel-V(0,0.066f,0);
                        V side=jewel+V(i==0?0.042f:-0.042f,0,0);
                        V point=jewel+V(0,0,0.026f);
                        triangle(tip,side,point,i==0?Metal:Trim);
                        triangle(base,point,side,i==0?Trim:Dark);
                    }
                    if (edge==1 && !plate) {
                        int side=i==1?i:i+1;
                        V across=V(i==1?0.006f:-0.006f,0,0), out(0,0,0.002f);
                        quad(prev[side]+out,prev[side]+across+out,next[side]+across+out,next[side]+out,Trim);
                        if (t==0.86f) {
                            V tip=prev[side]+V(i==1?0.031f:-0.031f,-0.046f,0.022f);
                            triangle(next[i],next[i+1],tip,Trim);
                            triangle(prev[side],next[side],tip,Dark);
                        }
                    }
                }
                prev=next;
            }
        }
        size_t skirtStart=mesh.v.size();
        if (s.lower==1) {
            const auto& outline=garmentFit::skirt;
            int level=0;
            Ring prev=drape(ring(0.19f,0.016f,false),outline[0],outline[0],.5f);
            for (float t:{0.13f,0.03f,-0.06f,-0.14f,-0.22f,-0.285f,-0.31f,-0.34f}) {
                Ring next=ring(t,0.018f+std::max(0.f,-t)*0.105f,t<=0);
                next=drape(next,outline[++level],outline[0],.74f);
                for (int i=0;i<N;i++)
                    quad(next[i],next[i+1],prev[i+1],prev[i],
                         t==0.13f || t==-0.31f ? Trim : t==-.34f ? Dark : (i%4==1 ? Dark : Fabric));
                prev=next;
            }
            pleats=hemDrivers(prev,true,AJ_PELVIS,gClothing.get("lower",s.lower));
        }
        for (size_t i=first;i<mesh.v.size();i++) {
            auto& q=mesh.v[i];
            int k=AJ_PELVIS;
            while (k<AJ_SPINE2 && q.y>j[k+1].y) ++k;
            float blend=glm::clamp((q.y-j[k].y)/(j[k+1].y-j[k].y),0.f,1.f);
            q.bone[0]=(uint8_t)k; q.bone[1]=(uint8_t)(k+1);
            q.weight[1]=(uint8_t)(255*blend); q.weight[0]=255-q.weight[1];
            bool skirt=i>=skirtStart;
            int start=skirt ? pleats : jacket;
            float t=(q.y-hip)/h;
            // Keep a shared centre panel and transfer the side seams to the
            // corresponding leg. Preserve two influences for the cloth solver.
            float thigh=0;
            if (skirt && t<0.04f) {
                float drop=glm::clamp((0.04f-t)/0.36f,0.f,1.f);
                float side=glm::clamp(std::abs(q.x)/0.125f,0.f,1.f);
                thigh=drop*side*0.49f;
                q.bone[0]=AJ_PELVIS;
                q.bone[1]=q.x>=0?AJ_THIGH_L:AJ_THIGH_R;
                q.weight[1]=(uint8_t)(255*thigh);
                q.weight[0]=255-q.weight[1];
            }
            if (start<0) continue;
            float influence=glm::clamp(skirt ? (0.04f-t)/0.36f : (hem+0.15f-t)/0.15f,0.f,1.f);
            if (influence<=0) continue;
            float f=std::atan2(q.x,q.z)*segments/tau;
            if (f<0) f+=segments;
            f-=0.5f;
            if (!skirt && !ranger) f=glm::clamp(f,0.f,float(segments-1));
            int sector=(int)std::floor(f);
            int amount=(int)std::round(255*influence*(1-thigh));
            if (!skirt) q.weight[1]=(uint8_t)((255-amount)*blend);
            q.weight[0]=(uint8_t)(255-amount-q.weight[1]);
            q.bone[2]=(uint8_t)(start+(sector+segments)%segments);
            q.bone[3]=(uint8_t)(start+(sector+1)%segments);
            q.weight[3]=(uint8_t)(amount*(f-sector));
            q.weight[2]=(uint8_t)(amount-q.weight[3]);

        }
    }
    // One continuous sleeve from shoulder to wrist. Measured silhouette:
    // full above the elbow, gathered below it, then a soft roll at the cuff.
    auto sleeve=[&](int arm,float r) {
        struct Row { float t,width,forearm,loose; int colour; };
        const bool puff=s.arms==3;
        const Row pattern[]={
            {-0.21f,0.54f,0,0,Dark}, {-0.09f,1.28f,0,0,Fabric},
            {0.08f,1.30f,0,0,Fabric}, {0.16f,1.26f,0,0,Trim},
            {0.35f,1.17f,0,0,Fabric}, {0.65f,1.30f,0,0,Fabric},
            {0.82f,1.44f,0.07f,0,Fabric}, {0.94f,1.39f,0.28f,0,Fabric},
            {1.01f,1.24f,0.55f,0,Dark}, {1.10f,1.13f,0.82f,0,Fabric},
            {1.24f,1.10f,1,0,Fabric}, {1.52f,1.04f,1,0.28f,Fabric},
            {1.67f,1.13f,1,0.77f,Fabric}, {1.74f,1.04f,1,1,Dark},
            {1.78f,0.84f,1,0.62f,Dark}, {1.82f,0.83f,1,0.32f,Trim},
            {1.92f,0.80f,1,0,Dark}, {1.92f,0.45f,1,0,Dark}
        };
        int elbow=arm+1;
        V upper=j[elbow]-j[arm],lower=j[elbow+1]-j[elbow];
        V dir=glm::normalize(upper+lower);
        V x=glm::normalize(glm::cross(V(0,0,1),dir)),z=glm::cross(dir,x);
        auto material=gClothing.get("arms",s.arms);
        material.travel*=0.44f;
        int freeBone=driver(j[elbow]+0.67f*lower,elbow,material);
        // Fit the shirt underneath at each section without letting a single
        // armpit vertex inflate the whole arm.
        auto section=[&](Row row) {
            std::array<V,12> loop;
            V center=j[elbow]+(row.t-1)*(row.t<1?upper:lower);
            float radius=r*row.width;
            if (!puff && row.width>1) radius=r*(1.f+(row.width-1)*0.64f);
            if (row.t>=.08f && row.t<=1.24f) {
                const auto& width=garmentFit::sleeve;
                float u=(row.t-.08f)*7.f/1.16f;
                int k=std::min(6,int(u));
                float fullness=glm::mix(float(width[k]),float(width[k+1]),u-k)/width[0];
                radius=glm::mix(radius,r*(fullness+(puff?.24f:.11f)),.63f);
                center.y-=r*.36f*std::max(0.f,fullness-1.f);
            }
            if (row.width>0.6f) for (int bone:{arm,elbow}) for (V p:limb[bone]) {
                V d=p-center;
                float depth=glm::dot(d,dir);
                if (std::abs(depth)<0.028f)
                    radius=std::max(radius,std::min(1.58f*r,glm::length(d-depth*dir)+0.012f));
            }
            for (int i=0;i<12;i++) {
                float angle=i*tau/12;
                float gather=std::sin(4*angle+row.t*4.7f);
                float fold=(row.t>0.54f && row.t<1.77f)?gather:0.f;
                loop[i]=center+(x*std::sin(angle)+z*std::cos(angle))*radius*(1+0.077f*fold)
                        +dir*(0.009f*fold);
            }
            return loop;
        };
        auto prev=section(pattern[0]);
        joint=arm;
        for (size_t k=1;k<sizeof(pattern)/sizeof(pattern[0]);k++) {
            Row row=pattern[k];
            auto next=section(row);
            for (int i=0;i<12;i++) {
                int b1=(i+1)%12;
                size_t begin=mesh.v.size();
                int tint=row.colour;
                if (tint==Fabric && (i==3 || i==8) && k>3) tint=Dark;
                if (k==5 && (i==0 || i==11)) tint=i==0?Piping:Dark;
                quad(prev[i],next[i],next[b1],prev[b1],tint);
                for (size_t q=begin;q<mesh.v.size();q++) {
                    auto& v=mesh.v[q];
                    V pos(v.x,v.y,v.z);
                    const Row& at=(pos==next[i] || pos==next[b1])?row:pattern[k-1];
                    float shoulder=glm::clamp((0.24f-at.t)*0.91f,0.f,0.36f);
                    v.bone[1]=(uint8_t)elbow;
                    v.bone[2]=(uint8_t)(arm-1);
                    v.bone[3]=(uint8_t)(freeBone<0?elbow:freeBone);
                    v.weight[2]=(uint8_t)(255*shoulder);
                    v.weight[3]=(uint8_t)(255*at.loose);
                    v.weight[1]=(uint8_t)(255*at.forearm-v.weight[3]);
                    v.weight[0]=255-v.weight[1]-v.weight[2]-v.weight[3];
                }
            }
            prev=next;
        }
    };

    // Rigid plates, boot tops and cargo pockets.
    auto tube=[&](int bone,float start,float end,float minRadius,int cut) {
        size_t begin=mesh.v.size();
        joint=bone;
        V axis=j[bone+1]-j[bone], down=glm::normalize(axis);
        V x=glm::normalize(glm::cross(V(0,0,1),down)), z=glm::cross(down,x);
        float radius=minRadius;
        for (V p:limb[bone]) {
            V d=p-j[bone];
            float t=glm::dot(d,axis)/glm::dot(axis,axis);
            if (t>=start && t<=end)
                radius=std::max(radius,std::min(minRadius*1.55f,glm::length(d-axis*t)+0.009f));
        }
        bool shin=bone==AJ_CALF_L || bone==AJ_CALF_R;
        if (shin) radius=shape.kLeg*(b.male?0.088f:0.083f);
        auto point=[&](int i,float t,float scale) {
            float angle=i*tau/12;
            float taper=cut==4 ? 1.0f-0.14f*t+.046f*std::sin(t*3.14159f) : 1.0f;
            V offset=shin ? V(0,0,-0.019f+0.022f*t) : V(0);
            if (cut==2 && !shin) {
                float ridge=std::max(0.f,glm::dot(x*std::sin(angle)+z*std::cos(angle),V(0,1,0)));
                scale*=.91f+.18f*ridge+.08f*std::sin(t*3.14159f);
                t+=.18f*ridge*(t-.5f);
            }
            if (cut==4) {
                // Round out the seat and give the inseam room to bend.
                float top=1.f-glm::smoothstep(0.f,.57f,t);
                offset+=z*(.023f*top*std::cos(angle));
                float inside=std::sin(angle)*(bone==AJ_THIGH_L?-1.f:1.f);
                if (inside>0.f) offset+=z*(.027f*top*inside*std::sin(2*angle)*
                                            (bone==AJ_THIGH_L?-1.f:1.f));
            }
            if (cut==4 && t>.01f) {
                float lift=(bone==AJ_THIGH_L?1.f:-1.f)*std::sin(angle);
                t-=t*(.074f*lift+.021f*std::sin(3*angle));
            }
            if (shin) {
                // Calf fullness below the knee, a narrow ankle and angled top.
                float high=glm::smoothstep(0.0f,0.35f,t);
                float low=glm::smoothstep(0.32f,0.86f,t);
                float width=0.86f+0.065f*high-0.22f*low;
                float depth=1.02f+0.035f*high-0.29f*low;
                float lip=0.026f*(1.f-high)*(0.58f-std::cos(angle));
                if (cut==5) {
                    float wrinkle=std::sin(3*angle+8*t)*glm::smoothstep(.34f,.82f,t);
                    lip+=.007f*wrinkle;
                    scale*=1.f+.045f*wrinkle;
                }
                return offset+j[bone]+axis*glm::mix(start,end,t)+down*lip+
                       radius*scale*(x*width*std::sin(angle)+z*depth*std::cos(angle));
            }
            return offset+j[bone]+axis*glm::mix(start,end,t)+radius*taper*scale*(x*std::sin(angle)+z*std::cos(angle));
        };
        if (cut==4) {
            // Join each leg opening to one half of the waistband. The inner
            // arcs of both legs meet along the same central crotch seam.
            bool left=bone==AJ_THIGH_L;
            Ring waist=ring(0.17f,0.014f,false), seam=ring(0.115f,0.017f,false);
            Ring hips=ring(-0.076f,0.026f,false);
            for (Ring* row:{&waist,&seam,&hips})
                (*row)[0].x=(*row)[N].x=(*row)[N/2].x=0;
            auto edge=[&](const Ring& row,int i) {
                int k=std::min(12,i*2);
                if (i<=6) return row[left?k:N-k];
                float t=(i-6)/6.f;
                V p=glm::mix(row[12],row[0],t);
                p.x=0;
                p.y-=0.083f*std::sin(t*tau*0.5f);
                p.z+=.024f*std::sin((t-.5f)*tau);
                return p;
            };
            for (int i=0;i<12;i++) {
                int side=left?1:-1;
                if (i<6) {
                    quad(edge(waist,i),edge(seam,i),edge(seam,i+1),edge(waist,i+1),Dark);
                    quad(edge(seam,i),edge(hips,i),edge(hips,i+1),edge(seam,i+1),Fabric);
                }
                quad(edge(hips,i),point(side*i,0,1),point(side*(i+1),0,1),edge(hips,i+1),Fabric);
            }
            for (size_t k=begin;k<mesh.v.size();k++) {
                auto& v=mesh.v[k];
                float side=glm::clamp(std::abs(v.x)/0.095f,0.f,1.f);
                float drop=glm::clamp((hip+0.06f-v.y)/0.16f,0.f,1.f);
                v.bone[1]=AJ_PELVIS;
                v.weight[0]=(uint8_t)(255*side*drop);
                v.weight[1]=255-v.weight[0];
            }
            begin=mesh.v.size();
        }

        for (int i=0;i<12;i++) {
            auto panel=[&](float a0,float a1,float r0,float r1,int tint) {
                if (shin && cut==6) tint=a0<.1f?Metal:a0>=.64f?AccentDark:Accent;
                if (ranger && shin && cut==5) tint=tint==Trim?Metal:tint==Dark?AccentDark:Accent;
                quad(point(i,a0,r0),point(i,a1,r1),point(i+1,a1,r1),point(i+1,a0,r0),tint);
            };
            bool metal=cut==2;
            float bulge=metal && !shin ? 1.11f : 1.06f;
            if (cut!=4) panel(0,0,0.5f,1,Dark);
            panel(0,0.1f,1,bulge,cut==4?Fabric:Trim);
            if (shin) {
                int tint=metal ? (i==0 || i==11 ? Metal : i==1 || i==10 ? Piping : Dark) : Fabric;
                panel(0.1f,0.34f,bulge,1.02f,tint);
                panel(0.34f,0.64f,1.02f,1.f,tint);
            } else panel(0.1f,0.64f,bulge,bulge,(i==3 || i==8) ? Dark : metal ? Metal : Fabric);
            panel(0.64f,0.82f,shin?1.f:bulge,1,shin?Dark:metal ? Metal : Fabric);
            panel(0.82f,0.9f,1,1,Trim);
            panel(0.9f,1,1,0.9f,Dark);
            panel(1,1,0.9f,0.45f,Dark);
            if (cut==4 && ((bone==AJ_THIGH_L && (i==1 || i==2)) ||
                           (bone==AJ_THIGH_R && (i==9 || i==10)))) {
                for (int k:{i,i+1}) {
                    if (k==2 || k==10) continue;
                    quad(point(k,0.29f,1.02f),point(k,0.37f,1.22f),
                         point(k,0.68f,1.13f),point(k,0.76f,1.01f),Dark);
                }
                panel(0.29f,0.37f,1.06f,1.22f,Trim);
                panel(0.37f,0.68f,1.22f,1.13f,Dark);
                panel(0.68f,0.76f,1.13f,1.01f,Fabric);
            }
            if (cut==6) {
                panel(-.08f,.07f,1.21f,1.19f,Accent);
                panel(.07f,.105f,1.19f,1.18f,Metal);
                panel(.105f,.13f,1.18f,1.07f,AccentDark);
                panel(.72f,.78f,1.07f,1.07f,i==0 || i==11?Metal:Accent);
            }
            if (cut==5 && i==0) {
                for (float t:{0.16f,0.33f,0.50f}) for (int sign:{-1,1}) {
                    float size=sign>0 ? 1.22f : 1.20f;
                    quad(point(sign,t,size),point(-sign,t+0.13f,size),
                         point(-sign,t+0.155f,size),point(sign,t+0.025f,size),Metal);
                }
            }
        }
        if (!shin && cut!=4) return;
        auto material=shin ? gClothing.get("gaiters",s.gaiters) : gClothing.get("lower",s.lower);
        material.travel*=shin ? 0.24f : 0.42f;
        int freeBone=driver(j[bone]+axis*end,bone,material);
        for (size_t i=begin;i<mesh.v.size();i++) {
            auto& q=mesh.v[i];
            float along=glm::dot(V(q.x,q.y,q.z)-j[bone],axis)/glm::dot(axis,axis);
            float follow=glm::clamp((along-start)/(end-start)*1.7f-0.7f,0.f,1.f);
            if (cut==4 && along<start+0.06f) {
                float side=glm::clamp(std::abs(q.x)/0.095f,0.f,1.f);
                float drop=glm::clamp((hip+0.06f-q.y)/0.16f,0.f,1.f);
                q.bone[1]=AJ_PELVIS;
                q.weight[0]=(uint8_t)(255*side*drop);
                q.weight[1]=255-q.weight[0];
            } else if (freeBone>=0) {
                q.bone[1]=(uint8_t)freeBone;
                q.weight[1]=(uint8_t)(255*follow);
                q.weight[0]=255-q.weight[1];
            }
        }
    };
    for (bool left:{false,true}) {
        int arm=left?AJ_UARM_L:AJ_UARM_R, leg=left?AJ_THIGH_L:AJ_THIGH_R;
        float r=shape.kArm*(b.male?0.068f:0.057f);
        if (ranger) tube(arm,-.18f,.67f,r*1.03f,1);
        if (s.outer<4 && s.arms==2) tube(arm,-0.14f,0.44f,r*1.24f,2);
        if (s.outer<4 && (s.arms==3 || (s.arms==1 && left))) sleeve(arm,r);
        if (s.lower==2) tube(leg,0.34f,0.90f,shape.kLeg*0.092f,4);
        if (!sweats && s.gaiters) tube(leg+1,0.25f,a.avShoes==2?0.81f:0.93f,shape.kLeg*0.065f,s.gaiters==3?6:s.gaiters==1?5:2);
    }
    if ((s.outer>=4 && s.outer<=5 && !ranger) || s.lower==3 || s.lower==4) {
        // Row zero retains the existing gear swatches and their normalized U.
        // Each imported vertex keeps its original UV in the remaining rows.
        auto swatches=palette.px;
        palette.px.clear();
        const bool separate=s.outer==5 && s.lower==4;
        palette.w=280; palette.h=separate?841:561;
        palette.px.reserve(palette.w*palette.h*4);
        for (int i=0;i<palette.w;i++) {
            auto first=swatches.begin()+4*(i*(swatches.size()/4)/palette.w);
            palette.px.insert(palette.px.end(),first,first+4);
        }
        using RGB=glm::u8vec3;
        const RGB dyes[]={RGB(V(s.cloth)*.44f),RGB(V(s.cloth)*.74f),s.cloth,
                          s.trim,s.metal,RGB(glm::mix(V(s.cloth),V(255),.13f))};
        // Only split the shared OBJ atlas when both pieces are equipped.
        // Use mask indices so matching dye colours never change the material.
        palette.px.resize(palette.w*palette.h*4);
        int pixel=palette.w;
        for (auto& run:outfitMesh::mask) {
            RGB c=dyes[run[0]];
            RGB shade=(run[0]==3 || run[0]==4)?c:RGB(V(c)*.66f);
            for (int n=0;n<run[1];n++,pixel++) {
                auto put=[&](int at,RGB colour) {
                    auto* out=palette.px.data()+4*at;
                    out[0]=colour.r; out[1]=colour.g; out[2]=colour.b; out[3]=255;
                };
                put(pixel,c);
                if (separate && pixel>=281*palette.w) put(pixel+280*palette.w,shade);
            }
        }
        // Retarget the T-pose to the shaped rig. Cross sections provide a
        // clearance floor, without replacing the imported folds or triangles.
        constexpr int rows=32;
        std::array<Ring,rows+1> envelope;
        for (int k=0;k<=rows;k++) envelope[k]=ring(-.4f+1.4f*k/rows,.009f,false);
        auto fit=[&](V p,float amount,AvatarVertex* torsoVertex=nullptr) {
            float t=glm::clamp(((p.y-hip)/h+.4f)*rows/1.4f,0.f,float(rows));
            int k=std::min(rows-1,int(t));
            V dir(p.x,0,p.z);
            float radius=glm::length(dir);
            if (radius<.001f) return p;
            dir/=radius;
            float f=std::atan2(p.x,p.z)*N/tau;
            if (f<0) f+=N;
            int i=std::min(N-1,int(f));
            auto sample=[&](int r){return glm::mix(envelope[r][i],envelope[r][i+1],f-i);};
            V hull=glm::mix(sample(k),sample(k+1),t-k);
            if(torsoVertex && fitting.strength>0)
                return surface.wrap(p,hull-dir*.009f,fitting,*torsoVertex,amount,s.outer==5 && a.avTop!=0);
            float target=glm::dot(dir,hull);
            return p+dir*(amount*std::max(0.f,target-radius));
        };
        int hem=-1;
        if (s.lower==3) {
            Ring bottom=ring(-.32f,.038f,false);
            hem=hemDrivers(bottom,true,AJ_PELVIS,gClothing.get("lower",3));
        }
        int sleeves[2]={-1,-1}, cuffs[2]={-1,-1};
        for (int side=0;side<2;side++) {
            int arm=side?AJ_UARM_R:AJ_UARM_L, leg=side?AJ_THIGH_R:AJ_THIGH_L;
            if (s.outer>=4 && s.outer<=5 && !ranger) {
                auto m=gClothing.get("outer",s.outer);
                m.travel*=.21f;
                sleeves[side]=driver(glm::mix(j[arm],j[arm+1],s.outer==4?.96f:.61f),arm,m);
            }
            if (s.lower==4) {
                auto m=gClothing.get("lower",4);
                m.travel*=.26f;
                cuffs[side]=driver(glm::mix(j[leg],j[leg+1],.72f),leg,m);
            }
        }
        float shoulder=std::abs(j[AJ_UARM_L].x);
        float across=glm::clamp(shoulder/.107f,1.23f,2.12f);
        float hips=glm::clamp(std::abs(j[AJ_THIGH_L].x)/.09f,1.12f,1.75f);
        std::vector<AvatarVertex> fitted(sizeof(outfitMesh::points)/sizeof(outfitMesh::points[0]));
        for (size_t i=0;i<fitted.size();i++) {
            auto& src=outfitMesh::points[i];
            bool second=i>=outfitMesh::shirtStart;
            bool shorts=i>=outfitMesh::shortsStart;
            bool skirt=!second && src.y<10000;
            if (second ? (shorts?s.lower!=4:s.outer!=5) : (skirt?s.lower!=3:s.outer!=4)) continue;
            V v=V(src.x,src.y,src.z)*.0001f;
            auto& q=fitted[i];
            q.u=src.u;
            q.v=uint16_t(((shorts && separate?561u:second?281u:1u)*65535u+280u*src.v)/palette.h);
            V p;
            auto bind=[&](int a0,int a1,float mix) {
                q.bone[0]=uint8_t(a0); q.bone[1]=uint8_t(a1);
                q.weight[1]=uint8_t(glm::clamp(mix,0.f,1.f)*255);
                q.weight[0]=255-q.weight[1];
            };
            auto loose=[&](int bone,float weight) {
                if (bone<0) return;
                q.bone[2]=uint8_t(bone);
                q.weight[2]=uint8_t(q.weight[0]*weight);
                q.weight[0]-=q.weight[2];
            };
            if (skirt) {
                float drop=glm::clamp((.985f-v.y)/.25f,0.f,1.f);
                p=V(v.x*(hips+.17f*drop),hip+h*(.21f-.59f*drop),(v.z-.022f)*1.52f);
                p=fit(p,1.f);
                float side=glm::smoothstep(.01f,.16f,std::abs(p.x));
                bind(AJ_PELVIS,p.x>0?AJ_THIGH_L:AJ_THIGH_R,.45f*side*drop);
                if (hem>=0) {
                    float sector=std::atan2(p.x,p.z)*segments/tau+segments-.5f;
                    int k=int(sector);
                    q.bone[2]=uint8_t(hem+k%segments);
                    q.bone[3]=uint8_t(hem+(k+1)%segments);
                    int amount=int(q.weight[0]*glm::smoothstep(.35f,1.f,drop));
                    q.weight[0]-=uint8_t(amount);
                    q.weight[3]=uint8_t(amount*(sector-k));
                    q.weight[2]=uint8_t(amount-q.weight[3]);
                }
            } else if (shorts) {
                int leg=v.x>0?AJ_THIGH_L:AJ_THIGH_R;
                float u=(.87f-v.y)/.355f;
                float follow=glm::smoothstep(-.045f,.31f,u);
                float side=v.x>0?1.f:-1.f;
                // Keep the top of the waistband below the shirt opening.
                float rise=u<0.f?.52f:.85f;
                V seat=V(v.x*(hips+.31f),hip-h*u*rise,(v.z-.009f)*1.61f);
                V center=glm::mix(j[leg],j[leg+1],u);
                V radial=V((v.x-side*.070f)*1.69f,0,(v.z-.009f)*1.6f)*shape.kLeg;
                float radius=glm::length(radial);
                float clearance=shape.kLeg*(.124f-.021f*u);
                if (radius>.001f && radius<clearance+.009f)
                    radial*=(clearance+.009f+.16f*(radius-clearance-.009f))/radius;
                V legPoint=center+radial;
                p=glm::mix(fit(seat,1.f),legPoint,follow);
                bind(leg,AJ_PELVIS,1.f-follow);
                loose(cuffs[v.x<0],.54f*glm::smoothstep(.55f,.73f,u));
            } else {
                int arm=v.x>0?AJ_UARM_L:AJ_UARM_R;
                float x=std::abs(v.x);
                float t=second?(v.y-.868f)/.44f:(v.y-.877f)/.41f;
                float lift=glm::smoothstep(.75f,1.f,t);
                p=V(v.x*across,hip+h*t,(v.z-.028f+.035f*lift)*(b.male?1.55f:1.32f));
                if (second) {
                    float width=glm::mix(hips+.25f,glm::clamp(shoulder/.15f,1.2f,1.78f),
                                         glm::smoothstep(.1f,.83f,t));
                    p=V(v.x*width,hip+h*t,(v.z+.025f*lift)*(b.male?1.55f:1.38f));
                    p.z*=1.f+.15f*(1.f-glm::smoothstep(.08f,.33f,t));
                }
                float amount=1.f-glm::smoothstep(.88f,1.f,t);
                float blend=glm::smoothstep(.064f,.139f,x)*glm::smoothstep(.0f,.48f,src.arm/255.f);
                if (second) blend=glm::smoothstep(.123f,.21f,x)*glm::smoothstep(1.075f,1.145f,v.y);
                if (blend>0) {
                    p=fit(p,amount);
                    if (second && a.avTop) p.z*=1.08f;
                    float u=second?(x-.148f)/.216f:(x-.107f)/.198f;
                    V axis=glm::normalize(j[arm+1]-j[arm]);
                    V up=glm::normalize(V(0,1,0)-axis*axis.y);
                    V front=glm::normalize(glm::cross(axis,up))*(v.x>0?1.f:-1.f);
                    V offset=up*(v.y-1.222f+.005f*u)+front*(v.z+.011f+.016f*u);
                    if (second) offset=up*(v.y-1.245f+.095f*u)+front*(v.z+.033f);
                    float radius=glm::length(offset);
                    float clearance=(b.male?.091f:.079f)-.019f*glm::clamp(u,0.f,1.f);
                    if (radius>.001f) offset*=std::max(clearance/radius,b.male?1.63f:1.43f);
                    V sleeve=j[arm]+u*(j[arm+1]-j[arm])+offset*shape.kArm;
                    p=glm::mix(p,sleeve,blend);
                    if (u>.75f) bind(arm,arm+1,glm::smoothstep(.75f,1.25f,u));
                    else bind(arm,AJ_SPINE3,1.f-blend);
                    loose(sleeves[v.x<0],.65f*glm::smoothstep(second?.4f:.76f,second?.69f:1.f,u));
                } else {
                    int k=AJ_PELVIS;
                    while (k<AJ_SPINE3-1 && p.y>j[k+1].y) ++k;
                    bind(k,k+1,(p.y-j[k].y)/(j[k+1].y-j[k].y));
                    p=fit(p,amount,&q);
                    if (second && a.avTop) p.z*=1.08f;
                }
            }
            q.x=p.x; q.y=p.y; q.z=p.z;
        }
        if (separate) {
            // Fit the shirt last, using the actual dressed pelvis (including
            // pocket flaps) rather than just the body under both garments.
            std::array<float,N> clearance{};
            for (size_t k=outfitMesh::shortsStart;k<fitted.size();k++) {
                const auto& p=fitted[k];
                if (p.y<hip+.055f*h) continue;
                for (int i=0;i<N;i++) {
                    float a0=i*tau/N;
                    clearance[i]=std::max(clearance[i],p.x*std::sin(a0)+p.z*std::cos(a0));
                }
            }
            for (int k=outfitMesh::shirtStart;k<outfitMesh::shortsStart;k++) {
                auto& p=fitted[k];
                float t=(p.y-hip)/h;
                if (t>.44f) continue;
                float lift=1.f-glm::smoothstep(-.19f,.44f,t);
                p.y+=.235f*h*lift;
                p.x*=1.f-.10f*lift;
                p.z*=1.f-.09f*lift;
                float radius=std::hypot(p.x,p.z);
                if (radius<.001f) continue;
                float outside=1.f;
                for (int i=0;i<N;i++) {
                    float a0=i*tau/N;
                    float projection=p.x*std::sin(a0)+p.z*std::cos(a0);
                    if (projection>.001f)
                        outside=std::min(outside,radius*(clearance[i]+.009f)/projection);
                }
                float amount=1.f-glm::smoothstep(.18f,.38f,(p.y-hip)/h);
                float scale=1.f+amount*std::max(0.f,outside/radius-1.f);
                p.x*=scale; p.z*=scale;
                // The overlap moves with the same joint as the waistband.
                if (p.bone[0]!=AJ_PELVIS) continue;
                float spine=glm::smoothstep(.19f,.34f,(p.y-hip)/h);
                // Surface transfer can populate all four influences. Fade each
                // non-pelvis contribution into the waistband without adding mass.
                p.weight[0]=255;
                for(int k=1;k<4;k++) {
                    p.weight[k]=uint8_t(spine*p.weight[k]);
                    p.weight[0]-=p.weight[k];
                }
            }
        }
        auto emit=[&](const auto& faces) {
            for (auto& face:faces) {
                auto pos=[&](int n){auto& q=fitted[face[n]]; return V(q.x,q.y,q.z);};
                size_t start=mesh.v.size();
                triangle(pos(0),pos(1),pos(2),Fabric);
                for (size_t k=start;k<mesh.v.size();k++) {
                    auto& q=mesh.v[k];
                    auto v=fitted[face[k-start]];
                    v.nx=q.nx; v.ny=q.ny; v.nz=q.nz;
                    q=v;
                }
            }
        };
        if (s.outer==4) emit(outfitMesh::top);
        if (s.lower==3) emit(outfitMesh::skirt);
        if (s.outer==5) emit(outfitMesh::tops);
        if (s.lower==4) emit(outfitMesh::bottoms);
    }
    const bool openBoardwalk=s.outer==13;
    const bool blouse=s.outer==8 || openBoardwalk;
    if ((blouse || s.lower==6) && !boardwalk::pack().faces.empty()) {
        // Keep the first row of swatches and any other garment's UVs.
        const auto& source=boardwalk::pack();
        int w=palette.w,base=palette.h;
        auto old=std::move(palette.px);
        palette.w=std::max(w,256); palette.h=base+128;
        palette.px.resize(4*palette.w*palette.h);
        for(auto& q:mesh.v) q.v=uint16_t((base==1?32767u:unsigned(q.v)*base)/palette.h);
        for(int y=0;y<base;y++) for(int x=0;x<palette.w;x++)
            std::copy_n(old.data()+4*(y*w+x*w/palette.w),4,palette.px.data()+4*(y*palette.w+x));
        for(int y=0;y<128;y++) for(int x=0;x<128;x++) for(int part=0;part<2;part++) {
            auto* src=source.fabric.px.data()+4*(128*y+x);
            auto* dst=palette.px.data()+4*((base+y)*palette.w+x+128*part);
            bool skin=src[0]>110 && src[0]>src[1]+10 && src[1]>src[2]+5;
            for(int k=0;k<3;k++) {
                float val=src[k];
                if(skin) val=part ? a.bottomColor[k]*src[0]/232.f :
                                      s.trim[k]*src[0]/232.f;
                dst[k]=uint8_t(glm::clamp(val,0.f,255.f));
            }
            // Cut away the donor skin in both render passes. The selected swim
            // layer stays on the shaped body underneath, with no torso mask.
            dst[3]=(openBoardwalk && part==0 && skin)?0:255;
        }
        std::array<Ring,33> hull;
        for(int k=0;k<=32;k++) hull[k]=ring(k/24.f-.25f,0,false);
        for(auto& f:source.faces) {
            bool pants=f.part==2 || f.part==3;
            if(pants?s.lower!=6:!blouse) continue;
            V p[3]; AvatarVertex q[3]{};
            for(int i=0;i<3;i++) {
                auto v=f.corner[i];
                float x=std::abs(v.x),sgn=v.x<0?-1.f:1.f;
                float t=pants?(v.z-1.88f)*.84f:.32f+(v.z-2.2f)*.80f;
                float shoulder=glm::smoothstep(2.65f,3.f,v.z);
                V point(v.x*(pants?.293f*shape.kHip:.324f-.011f*shoulder),hip+h*t,-v.y*(pants?.35f:(v.y<0?.418f:.372f)));
                float angle=std::atan2(point.x,point.z)*N/tau;
                if(angle<0) angle+=N;
                int k=std::min(N-1,int(angle));
                float row=glm::clamp((t+.25f)*24,0.f,31.999f);
                auto section=[&](int r){return glm::mix(hull[r][k],hull[r][k+1],angle-k);};
                V shell=glm::mix(section(int(row)),section(int(row)+1),row-int(row));
                auto bind=[&](int a0,int a1,float amount){
                    q[i].bone[0]=uint8_t(a0); q[i].bone[1]=uint8_t(a1);
                    q[i].weight[1]=uint8_t(255*glm::clamp(amount,0.f,1.f));
                    q[i].weight[0]=255-q[i].weight[1];
                };
                if(f.part==3) {
                    float u=.36f+(1.55f-v.z)*.86f;
                    point=glm::mix(j[AJ_THIGH_R],j[AJ_CALF_R],u)+
                          V((v.x+.36f)*.352f,0,.022f-v.y*.42f)*shape.kLeg;
                    bind(AJ_THIGH_R,AJ_CALF_R,0.f);
                } else if(pants) {
                    int leg=v.x>0?AJ_THIGH_L:AJ_THIGH_R;
                    float drop=glm::smoothstep(0.f,.21f,-t);
                    V center=glm::mix(j[leg],j[leg+1],-t);
                    V radial((v.x-sgn*.36f)*.298f,0,-(v.y-.032f)*.369f);
                    float r=glm::length(radial);
                    if(r>.001f) radial*=std::max(1.f,.106f*shape.kLeg/r);
                    point=glm::mix(point,center+radial,drop*glm::smoothstep(0.f,.15f,x));
                    if(v.y<-.12f) point.z=std::max(point.z,.137f+.004f*drop-.035f*glm::smoothstep(.37f,.64f,x));
                    if(v.y>.12f) point.z=std::min(point.z,-.154f+.03f*drop+.04f*glm::smoothstep(.37f,.64f,x));
                    bind(AJ_PELVIS,leg,drop*glm::smoothstep(.0f,.14f,x));
                } else if(x>.35f && v.z>2.74f) {
                    int arm=v.x>0?AJ_UARM_L:AJ_UARM_R;
                    float u=(x-.45f)*1.54f,blend=glm::smoothstep(.35f,.62f,x);
                    V axis=glm::normalize(j[arm+1]-j[arm]);
                    V up=glm::normalize(V(0,1,0)-axis*axis.y);
                    V front=glm::normalize(glm::cross(axis,up))*sgn;
                    V offset=up*(v.z-2.905f)-front*(v.y-.06f);
                    float r=glm::length(offset);
                    // Match the open shirt cap to the shoulder span before
                    // blending onto the upper arm. Leave the neckline alone.
                    float broad=openBoardwalk?glm::smoothstep(.158f,.215f,std::abs(j[arm].x)):0.f;
                    point.x*=1.f+.28f*broad;
                    point.y+=.033f*broad*glm::smoothstep(2.9f,3.04f,v.z);
                    if(r>.001f) offset*=std::max(.68f+.15f*broad,(.077f+.025f*broad)/r);
                    point=glm::mix(point,glm::mix(j[arm],j[arm+1],u)+offset*shape.kArm,blend);
                    // Round the back of wide deltoids where the sleeve joins
                    // the torso. The front edge stays on the neckline.
                    point.z-=.031f*broad*glm::smoothstep(.04f,.15f,v.y);
                    bind(AJ_SPINE3,arm,blend);
                } else {
                    int bone=AJ_PELVIS;
                    while(bone<AJ_SPINE3-1 && point.y>j[bone+1].y) ++bone;
                    bind(bone,bone+1,(point.y-j[bone].y)/(j[bone+1].y-j[bone].y));
                }
                if(!pants) {
                    float sleeve=glm::smoothstep(.35f,.62f,x)*glm::smoothstep(2.7f,2.9f,v.z);
                    float amount=(1-sleeve)*(1-glm::smoothstep(.87f,1.04f,t));
                    auto profile=fitting;
                    if(f.part==4) profile.thickness+=.009f;
                    point=surface.wrap(point,shell,profile,q[i],amount,a.avTop!=0);
                }
                p[i]=point;
                q[i].u=uint16_t(65535*(128*int(pants)+128*glm::clamp(v.u,0.f,.99999f))/palette.w);
                q[i].v=uint16_t(65535*(base+128*glm::clamp(v.v,0.f,.99999f))/palette.h);
            }
            auto first=mesh.v.size();
            triangle(p[0],p[1],p[2],Fabric);
            for(size_t i=first;i<mesh.v.size();i++) {
                auto& dst=mesh.v[i]; auto& src=q[i-first];
                dst.u=src.u; dst.v=src.v;
                for(int k=0;k<4;k++) {dst.bone[k]=src.bone[k]; dst.weight[k]=src.weight[k];}
            }
        }
    }
}
