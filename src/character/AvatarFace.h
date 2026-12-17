#pragma once
#include "Avatar.h"

namespace avatarFace {
// Keys use the exported mouth palette. Each slash advances one pixel row.
// Empty rests keep the original atlas and its saved selection order.
struct Mouth { const char *name, *rest, *soft, *wide; };
constexpr Mouth mouths[] = {
    {"Neutral","","LLLLLL/LDDDDL/LLLLLL","LLLLLL/LDDDDDDL/LDDRRDDL/LRRRRL/LLLL"},
    {"Smile","","L......L/LLDDDDLL/LLLL","L........L/LWWWWWWWWL/LDDDDDDL/LRRRRL/LLLL"},
    {"Frown","","LLLLLL/LLDDDDLL/L.LLLL.L","LLLLLL/LDDDDDDL/LDDDDDDDDL/L.LRRRRL.L/LLLL"},
    {"Small o","","LLLL/LDDDDL/LDDDDL/LDRRDL/LLLL","LLLL/LDDDDL/LDDDDDDL/LDDRRDDL/LRRRRL/LLLL"},
    {"Open smile","","LLLLLLLLLL/LWWWWWWWWL/LDRRRRDL/LLLLLL","LLLLLLLLLLLL/LWWWWWWWWWWL/LDDDDDDDDL/LDDRRDDL/LRRRRL/LLLL"},
    {"Shout","","LLLLLL/LWWWWWWL/LDDDDDDL/LDRRRRDL/LLLLLL","LLLLLLLL/LWWWWWWWWL/LDDDDDDDDDDL/LDDDDDDDDDDL/LDDDDDDDDDDL/LDDRRRRRRDDL/LRRRRRRRRL/LLLLLLLL"},
    {"Cat","","L...LL...L/LLLDDLLL/LDDL/LL","L...LL...L/LLLDDLLL/LDDDDL/LDRRDL/LRRL/LL"},
    {"Pout","","LLLL/LDDDL./LLLL","LLLL/LDDDDL/LDDDDL/LRRRL./LLLL"},
    {"Grit","","LLLLLLLLLL/LWLWWWWLWL/LDDDDDDDDL/LLLLLLLLLL","LLLLLLLLLL/LWLWWWWLWL/LDDDDDDDDL/LDDRRRRDDL/LWWWWWWWWL/LLLLLLLLLL"},
    {"Smug","",".......L/..LLLLL./..LDDL../...LL...",".........L/....LLLLL./..LLWWWL../..LDDDL.../...LRRL.../....LL...."},
    {"Fang","LLLLLLLL/LWL...../.L......","LLLLLLLL/LWDDDDDL/.LLLLLL.","LLLLLLLLLL/LWWDDDDDDL/.LWDDDDDL./.LDRRRRDL./..LLLLLL.."},
    {"Wry","L........./.LLLLLLL..","L........./.LLLLLLL../..LDDDL.../...LLL....","L........./.LLLLLLL../.LWWWWWWL./..LDDDDDL./...LRRRL../....LLL..."},
    {"Tiny","LLLL","LLLL/LDDL/LLLL","LL/LDDL/LDDL/LRRL/LL"},
    {"Uneasy",".LL..LL.../L..LL..LLL",".LL..LL.../L..LLDDLLL/....LLL...","..LL..LL../.LDDLLDDL./L.LDDDDDLL/...LRRRL../....LLL..."},
    {"Grin","L..........L/.LLLLLLLLLL./..LWWWWWL.../...LLLLL....","L..........L/.LLLLLLLLLL./..LWWWWWWL../..LDDDDDDL../...LLLLLL...","L..........L/.LLLLLLLLLL./.LWWWWWWWWL./..LDDDDDDL../..LDRRRRDL../...LLLLLL..."},
    {"Doll","LL..LL/LLRRLL/LLLL","LL..LL/LRRRRL/LDDDDL/LRRL","LL..LL/LRRRRRRL/LDDDDDDL/LDDRRDDL/LRRRRL/LLLL"}
};

inline AvatarSprite pose(const Mouth& m, int level) {
    std::string rows = level==2 ? m.wide : level==1 ? m.soft : m.rest;
    AvatarSprite s{16,10,std::vector<char>(160)};
    int y=6-(int(std::count(rows.begin(),rows.end(),'/'))+1)/2;
    std::istringstream in(rows);
    for (std::string row; std::getline(in,row,'/'); ++y) {
        int x=(16-int(row.size()))/2;
        for (char key:row) {
            if (key!='.') s.k[y*16+x]=key;
            ++x;
        }
    }
    return s;
}

inline bool pigment(char k) { return k=='I' || k=='D' || k=='H'; }

// The Heart sprite uses the lash key inside the iris as well as below the lid.
inline bool heartPixel(const AvatarSprite& eye,int i) {
    if (eye.k[i]!='R') return false;
    for (int j=i+eye.w;j<int(eye.k.size());j+=eye.w)
        if (pigment(eye.k[j])) return true;
    return false;
}

inline void transplant(AvatarSprite& eye, const AvatarSprite& donor, bool heart) {
    if (eye.w!=donor.w || eye.h!=donor.h) return;
    auto centre=[](const AvatarSprite& s) {
        int left=s.w,right=-1,top=s.h,bottom=-1;
        for (int i=0;i<int(s.k.size());++i) if (pigment(s.k[i])) {
            left=std::min(left,i%s.w); right=std::max(right,i%s.w);
            top=std::min(top,i/s.w); bottom=std::max(bottom,i/s.w);
        }
        return glm::ivec2((left+right)/2,(top+bottom)/2);
    };
    auto offset=centre(donor)-centre(eye);
    for (int i=0;i<int(eye.k.size());++i) {
        char& key=eye.k[i];
        if (key!='W' && !pigment(key) && !(heart && heartPixel(eye,i))) continue;
        int x=i%eye.w+offset.x,y=i/eye.w+offset.y;
        key='W';
        if (x<0 || x>=eye.w || y<0 || y>=eye.h) continue;
        int j=y*eye.w+x;
        if (pigment(donor.k[j])) key=donor.k[j];
        else if (heartPixel(donor,j)) key='D';
    }
}
}
