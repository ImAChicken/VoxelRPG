#pragma once
#include <algorithm>

// Transient speech and creator poses. Rest uses the avatar's saved mood.
namespace faceCue {
enum Pose { Rest, Happy, Angry, Worried, Surprised, Smug, Skeptical, Flinch, Focus, Tired, Grit, Relief, Count };

// A short event can outlive one animation frame without changing the saved mood.
enum class Beat { None, Spotted, Parry, Dodge, Broken, Block, Landing, Critical, Recover };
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
        case Beat::Landing: return elapsed<.18f ? Grit : elapsed<.47f ? Focus : Rest;
        case Beat::Critical: return elapsed<.47f ? Grit : elapsed<.85f ? Worried : Rest;
        case Beat::Recover: return elapsed<.65f ? Relief : Rest;
        case Beat::Block: return elapsed<.24f ? Focus : Rest;
        default: return Rest;
        }
    }
};

// Per rendered body. The simulation's sinceHurt also resets on revives
// and absorbed hits, so watch actual health loss instead.
struct Reactions {
    float previous=-1, age=1;
    bool tired=false, critical=false;
    float fallWindow=0;
    Response condition;
    void motion(bool falling,bool grounded,bool flying) {
        if (previous<=0 || flying) { fallWindow=0; return; }
        if (grounded) {
            if (fallWindow>0 && age>=.19f && !critical && !response.pose())
                condition.begin(Beat::Landing);
            fallWindow=0;
        } else if (falling) fallWindow=.18f;
    }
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
        condition.tick(dt);
        fallWindow=std::max(0.f,fallWindow-std::max(0.f,dt));
        if (health<=0 || previous<=0 || maxHealth<=0) {
            condition={};
            fallWindow=0;
            critical=health>0 && health<=.20f*maxHealth;
        } else {
            if (age==0) condition={};
            if (!critical && health<=.20f*maxHealth) {
                critical=true;
                if (health<previous) condition.begin(Beat::Critical);
            } else if (critical && health>=.35f*maxHealth) {
                critical=false;
                condition={};
                if (health>previous) condition.begin(Beat::Recover);
            }
        }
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
        if (poisoned) return Tired;
        if (condition.pose()) return condition.pose();
        if (critical) return Worried;
        if (tired) return Tired;
        return Rest;
    }
};
}
