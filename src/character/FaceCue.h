#pragma once
#include <algorithm>

// Transient speech and creator poses. Rest uses the avatar's saved mood.
namespace faceCue {
enum Pose { Rest, Happy, Angry, Worried, Surprised, Smug, Skeptical, Flinch, Focus, Tired, Count };

// A short event can outlive one animation frame without changing the saved mood.
enum class Beat { None, Spotted, Parry, Dodge, Broken, Block };
struct Response {
    Beat beat=Beat::None;
    float elapsed=0;
    void begin(Beat b) { beat=b; elapsed=0; }
    void tick(float dt) {
        elapsed+=std::max(0.f,dt);
        if (elapsed>=.85f) beat=Beat::None;
    }
    int pose() const {
        switch (beat) {
        case Beat::Spotted: return elapsed<.26f ? Surprised : elapsed<.76f ? Focus : Rest;
        case Beat::Parry: return elapsed<.16f ? Focus : elapsed<.64f ? Smug : Rest;
        case Beat::Dodge: return elapsed<.36f ? Focus : Rest;
        case Beat::Broken: return elapsed<.85f ? Worried : Rest;
        case Beat::Block: return elapsed<.24f ? Focus : Rest;
        default: return Rest;
        }
    }
};

// Per rendered body. The simulation's sinceHurt also resets on revives
// and absorbed hits, so watch actual health loss instead.
struct Reactions {
    float previous=-1, age=1;
    bool tired=false;
    Response response;
    float unseen=3.f;
    // All enemies share one alert. Brief occlusion or a second enemy joining
    // an ongoing encounter must not restart the expression.
    void observe(bool seen,float dt) {
        if (!seen) { unseen=std::min(3.f,unseen+std::max(dt,0.f)); return; }
        if (unseen>=3.f && previous>0 && age>=.19f && !response.pose())
            response.begin(Beat::Spotted);
        unseen=0;
    }
    void step(float dt,float health,float stamina,float maximum,float maxHealth) {
        age=std::min(1.f,age+std::max(0.f,dt));
        if (health<=0 || previous<=0) age=1;
        else if (health<std::min(previous,maxHealth)) age=0; // exclude expiring food buffs
        response.tick(dt);
        if (health<=0) { response={}; unseen=3.f; }
        if (age==0 && response.beat!=Beat::Broken) response={};
        previous=health;
        tired=health>0 && maximum>0 && stamina<maximum*(tired?.30f:.16f);
    }
    float white() const {
        float f=std::clamp((.15f-age)/.11f,0.f,1.f);
        return .62f*f*f*(3-2*f);
    }
    int pose(int speech,bool stunned,bool frozen,bool falling,bool focused,
             bool burning,bool poisoned,bool attacking) const {
        if (previous<=0) return Rest;
        if (age<.19f || stunned) return Flinch;
        if (frozen) return Tired;
        if (falling) return Surprised;
        if (response.beat!=Beat::Spotted && response.pose()) return response.pose();
        if (focused) return Focus;
        if (attacking) return Angry;
        if (response.pose()) return response.pose();
        if (speech) return speech;
        if (burning) return Worried;
        if (poisoned || tired) return Tired;
        return Rest;
    }
};
}
