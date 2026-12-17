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

    void triangle(V a, V b, V c, int tint);
    void quad(V a,V b,V c,V d,int tint) {
        triangle(a,b,c,tint); triangle(c,d,a,tint);
    }
    // Folded, tapered lock with a painted ridge.
    void blade(V root,V bend,V tip,V width,int tint,int shadow);
    void band(V centre,V axis,float rx,float rz,float length,int type);

    AvatarPieces(const AvatarBase& b,const AvatarShape& shape,const Appearance& a);
};
