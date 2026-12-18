#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

// Local visual offsets in face pixels. Positive yaw points toward face +X.
struct FaceMotion {
    glm::vec3 smooth{0};
    glm::ivec3 pixels{0};
    float speech=0;
    glm::vec3 head{0};
    float clock=0,quiet=1,nodAge=1,attention=0;
    float inhale=0,elbow=0;
    // Work in degrees. The eye pixels lead the slower neck and settle
    // as it takes up part of the angle. Never follow a target behind us.
    void perform(float dt,float yaw,float pitch,float open,bool listening,bool idle,bool winded) {
        if (dt<=0) return;
        clock=std::fmod(clock+dt,360.f);
        yaw=std::remainder(yaw,360.f);
        const float visible=std::clamp((100.f-std::abs(yaw))/35.f,0.f,1.f);
        float engage=idle && listening ? visible : 0.f;
        attention+=(engage-attention)*(1-std::exp(-dt*6.f));
        nodAge+=dt;
        if (open>.18f) {
            if (quiet>.30f && nodAge>.75f && idle) nodAge=0;
            quiet=0;
        } else quiet+=dt;
        float nod=nodAge<.54f ? std::sin(nodAge*11.6355f)*std::exp(-nodAge*3.f) : 0.f;
        float glance=0;
        if (idle && !listening && quiet>1 && std::abs(yaw)<5) {
            float t=std::fmod(clock,12.f);
            float u=std::clamp((std::fmod(t,6.f)-3.9f)/1.05f,0.f,1.f);
            glance=(t<6?12.f:-12.f)*std::sin(u*3.141593f);
        }
        // CharacterAnimator already follows vertical look. Add only the nod.
        glm::vec3 target(6.f*nod,
                         .65f*std::clamp(yaw,-44.f,44.f)*engage+glance*.24f,
                         2.6f*attention*std::sin(clock*1.7f)+nod*3.f);
        float blend=1-std::exp(-dt*8.f);
        head+=((idle?target:glm::vec3(0))-head)*blend;
        step(dt,yaw-head.y+glance,pitch*(1.f-.65f*attention)+head.x,open);
        if (idle && !listening && quiet>1 && std::abs(glance)>8) pixels.z=1;
        float breath=winded ? 2.1f*std::sin(clock*4.2f) : .48f*std::sin(clock*1.8f);
        inhale+=((idle?breath:0.f)-inhale)*blend;
        elbow+=((idle?-14.f*std::max(nod,0.f):0.f)-elbow)*blend;
    }

    void step(float dt,float yaw,float pitch,float open) {
        if (dt<=0) return;
        // Fast accents, slower release across the gaps between syllables.
        speech+=(open-speech)*(1-std::exp(-dt*(open>speech ? 24.f : 6.f)));
        yaw=std::remainder(yaw,360.f);
        float side=std::clamp(yaw/24.f,-1.f,1.f)*std::clamp((100.f-std::abs(yaw))/35.f,0.f,1.f);
        glm::vec3 goal(2*side,-std::clamp(pitch/22.f,-1.f,1.f),std::clamp((speech-.12f)*3,0.f,2.f));
        smooth+=(goal-smooth)*(1-std::exp(-dt*18.f));
        // A dead band keeps the nearest pixel stable at slow camera speeds.
        for (int i=0;i<3;i++)
            if (std::abs(smooth[i]-pixels[i])>.6f) pixels[i]=int(std::round(smooth[i]));
    }
};
