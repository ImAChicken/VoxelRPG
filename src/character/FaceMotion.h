#pragma once
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

// Local visual offsets in face pixels. Positive yaw points toward face +X.
struct FaceMotion {
    glm::vec3 smooth{0};
    glm::ivec3 pixels{0};
    float speech=0;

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
