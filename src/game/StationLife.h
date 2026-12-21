#pragma once
#include "Villagers.h"
#include "../npc/Shift.h"

namespace villagers {
// For generated, south-facing rooms with a door directly on the shell
// or on a doorway fitting. Keep the work anchor independent of the bed.
inline Doorway frontDoor(const StructureInstance& door) {
    Doorway d;
    d.door=door.id;
    d.in=glm::vec3(door.origin)+glm::vec3(5,0,-4);
    d.out=glm::vec3(door.origin)+glm::vec3(5,0,12);
    return d;
}

// Match CaribbeanGenerator::promenade and dock. Each leg stays within
// the steering search radius. Other settlements can supply their own roads.
inline void resortRoads(VillageLife& life,int mid) {
    auto lane=[&](LifePlace& place){
        auto p=place.door?place.out:place.spot;
        int x=int(p.x)-mid,z=int(p.z)-mid;
        auto via=[&](int a,int b){place.toSquare.push_back({float(mid+a),164.f,float(mid+b)});};
        if(z>120) {
            via(56,180); via(56,120); via(56,44);
        } else if(z>0) {
            via(x,44);
            if(x < -100) via(-69,44);
            via(x<0?-67:57,44);
            via(x<0?-67:57,-14);
        } else if(z<-65) {
            int cross=x<-32?-67:57;
            if(x>130) via(124,-84);
            via(cross,-84); via(cross,-14);
        } else via(x,-14);
    };
    life.square={float(mid),164.f,float(mid-14)};
    lane(life.work); lane(life.bed);
    for(auto& p:life.haunts) lane(p);
}

inline bool assignShift(Npc& worker, const StructureInstance& post, NpcManager& people,
                        StructureManager& sm, const ChunkManager& world, const std::string& housing,
                        const std::function<void(VillageLife&)>& roads) {
    auto shift=shifts::find(worker.typeId);
    if(!shift || worker.life.on || !worker.hasState("routine")) return true;
    VillageLife life;
    life.job=worker.typeId;
    life.title=shift->title;
    life.work.valid=true;
    life.work.spot=worker.home;
    life.work.facing=worker.homeFacing;
    const StructureInstance* visits[2]={};
    std::vector<const StructureInstance*> beds,doors;
    auto dist=[&](const StructureInstance& a){
        return glm::length(glm::vec3(a.origin)-worker.home);
    };
    sm.forEachInstance([&](const StructureInstance& item){
        const auto* t=sm.typeOf(item);
        if(!t) return;
        if(t->kind==StructureKind::Door) {
            if(item.support==post.support) {
                auto d=frontDoor(item);
                life.work.door=d.door; life.work.in=d.in; life.work.out=d.out;
            } else doors.push_back(&item);
        }
        if(t->hasTag("bed")) {
            auto shell=sm.get(item.support);
            if(shell && sm.typeOf(*shell) && sm.typeOf(*shell)->name==housing &&
               item.origin.y==shell->origin.y+1) beds.push_back(&item);
        }
        for(int i=0;i<2;i++) if(t->name==(i?shift->after:shift->before) &&
            (!visits[i] || dist(item)<dist(*visits[i]))) visits[i]=&item;
    });
    std::sort(beds.begin(),beds.end(),[&](auto a,auto b){
        return dist(*a)==dist(*b)?a->id<b->id:dist(*a)<dist(*b);
    });
    auto clear=[&](glm::vec3 p){return standable(world,int(p.x),int(p.y),int(p.z));};
    for(auto bed:beds) {
        if(!world.isColumnLoaded(bed->origin.x,bed->origin.z)) continue;
        const StructureInstance* front=nullptr;
        for(auto door:doors) {
            auto frame=sm.get(door->support);
            if(frame && frame->support==bed->support && door->origin.y==bed->origin.y &&
               (!front || glm::distance(glm::vec3(door->origin),glm::vec3(bed->origin)) <
                          glm::distance(glm::vec3(front->origin),glm::vec3(bed->origin)))) front=door;
        }
        if(!front) continue;
        bool taken=false;
        for(auto& n:people.all()) if(n->life.on && n->life.bed.door==front->id) taken=true;
        if(taken) continue;
        auto d=frontDoor(*front);
        if(!clear(d.in) || !clear(d.out)) continue;
        village::Lot room;
        room.lo=bed->origin;
        room.size={24,28,30};
        auto slots=bedsIn(room,{bed->id},sm,world,d);
        if(slots.empty() || !clear(slots.front().place.spot)) continue;
        life.bed=slots.front().place;
        life.bed.lieAt=lieFeet(life.bed,worker.appearance.heightVoxels);
        break;
    }
    if(!life.bed.valid) return false;
    for(auto v:visits) {
        LifePlace dest;
        if(v) {
            glm::ivec3 lo,hi;
            sm.bounds(*v,lo,hi);
            dest.spot=roomToStand(world,{float((lo.x+hi.x)/2),worker.home.y,float(hi.z+6)});
            dest.facing={0,0,-1};
            dest.valid=clear(dest.spot);
        }
        life.haunts.push_back(dest.valid?dest:life.bed);
    }
    roads(life);
    life.on=true;
    worker.life=std::move(life);
    if(worker.stateName=="idle") worker.state.reset(); // enter through brain::startState
    return true;
}
}
