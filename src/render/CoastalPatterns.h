#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <glm/glm.hpp>

// Original island materials. Build once per texture load, then use the normal
// detail array, icon, height-map and mip chain for both buildings and pieces.
namespace coastfinish {
inline void tint(std::vector<unsigned char>& pixels,const float (&color)[3]) {
    for(size_t i=0;i<pixels.size();i+=4) {
        const float light=pixels[i]*(255.f/184.f);
        for(int k=0;k<3;k++)
            pixels[i+k]=(unsigned char)std::clamp(std::round(light*color[k]),0.f,255.f);
    }
}
inline float hash(int x,int y) {
    uint32_t h=uint32_t(x)*0x9e3779b9u ^ uint32_t(y)*0x85ebca6bu;
    h ^= h>>16; h*=0x7feb352du; h^=h>>15;
    return float(h&65535)/65535.f;
}
inline float frac(float v) { return v-std::floor(v); }
inline float cloud(float x,float y,int n) {
    x*=n; y*=n;
    int i=int(x), j=int(y);
    float a=frac(x), b=frac(y);
    a*=a*(3-2*a); b*=b*(3-2*b);
    auto row=[&](int r){return (1-a)*hash(i,r%n)+a*hash((i+1)%n,r%n);};
    return row(j)*(1-b)+row(j+1)*b-.5f;
}
inline std::vector<unsigned char> tile(const std::string& name,int size) {
    enum Finish { Lime, Boards, Clay, Reed, Stone };
    Finish style;
    if(name=="limewash") style=Lime;
    else if(name=="boards") style=Boards;
    else if(name=="pantiles") style=Clay;
    else if(name=="reed") style=Reed;
    else if(name=="paving") style=Stone;
    else return {};
    std::vector<unsigned char> pixels(size*size*4,255);
    constexpr float tau=6.2831853f;
    for(int j=0;j<size;j++) for(int i=0;i<size;i++) {
        float u=(i+.5f)/size, v=(j+.5f)/size;
        float mottling=cloud(u,v,4)*.14f+cloud(u,v,13)*.06f+cloud(u,v,48)*.04f;
        float light=1+mottling+.022f*(hash(i,j)-.5f);
        if(style==Lime) {
            light+=.035f*cloud(u,v,24);
        } else if(style==Reed) {
            float reed=u*72+.27f*std::sin(tau*(v+u*4));
            int k=int(std::floor(reed)+72)%72;
            float course=frac(v*3+hash(k,3)*.19f);
            light+=.32f*(hash(k,4)-.5f)+.09f*std::sin(tau*reed);
            light*=.68f+.32f*std::min(1.f,course*4);
            if(course>.94f) light+=.13f;
        } else {
            int rows=style==Boards?6:style==Clay?5:4;
            float y=v*rows+.035f*std::sin(tau*(u*2+v*3));
            int row=(int(std::floor(y))+rows)%rows;
            float x=u*(style==Boards?2:style==Clay?7:3)+row*.5f;
            if(style==Clay) {
                // Folded edge pantiles, staggered at each course.
                y=v*rows+.09f*std::cos(tau*u*7);
                row=(int(std::floor(y))+rows)%rows;
                x=u*7+row*.5f;
                light+=.14f*std::sin(tau*x)-.15f*frac(y);
            }
            if(style==Stone) x+=.07f*std::sin(tau*(v*3+u));
            float dx=std::abs(frac(x)-.5f), dy=std::abs(frac(y)-.5f);
            float d=std::min((.5f-dx)*(style==Boards?3.f:1.f),.5f-dy);
            if(style==Stone) d=std::min(d,.64f-std::hypot(dx,dy));
            int col=int(std::floor(x+42))%(style==Boards?2:style==Clay?7:3);
            light+=(hash(col,row)-.5f)*.17f;
            if(style==Boards) {
                float grain=y*5+.45f*std::sin(tau*(u*2+v));
                light+=.052f*std::sin(tau*grain)+.027f*std::sin(tau*(grain*3+u));
                if(dx>.42f && std::abs(dy-.26f)<.032f && dx<.438f) light*=.55f;
            }
            if(d<.025f) light*=.54f;
            else if(d<.062f) light*=frac(y)<.5f?1.14f:.83f;
        }
        for(int c=0;c<3;c++) pixels[(j*size+i)*4+c]=(unsigned char)std::clamp(184.f*light,0.f,255.f);
    }
    return pixels;
}
}
