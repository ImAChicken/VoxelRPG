#pragma once
#include "Avatar.h"

// Material is independent of a piece's painted colours. Unknown pieces stay rigid.
struct GarmentFit {
    float strength=0, thickness=.014f, tension=.5f;
    float coverLow=0, coverHigh=0;
    bool covers(const AvatarVertex& q,const AvatarBase& base) const {
        if(coverHigh<=coverLow || q.bone[0]>AJ_SPINE3) return false;
        float hip=base.rest[AJ_PELVIS].y, h=base.rest[AJ_NECK].y-hip;
        return q.y>hip+h*coverLow && q.y<hip+h*coverHigh;
    }
};
struct ClothMaterial {
    float travel=0, spring=0.16f, damping=0.8f, gravity=0, drag=1;
    GarmentFit fit{};
};
struct ClothingTable {
    std::map<std::pair<std::string,int>,ClothMaterial> entries;
    unsigned revision=0;
    bool load(const std::string& path="data/registry/clothing.toml");
    ClothMaterial get(const std::string& slot,int id) const;
};
inline ClothingTable gClothing;

// One simulated point drives multiple vertices. State lives on each rendered
// character, never in a save or network message. Offsets are local metres.
struct ClothSim {
    using V=glm::vec3;
    struct Point {
        V bind;
        int parent;
        ClothMaterial fabric;
        int neighbour=-1;
        bool skirt=false;
        V last{0}, position{0}, previous{0}, offset{0};
    };
    std::vector<Point> points;
    float elapsed=0;
    bool ready=false;
    void step(const AvatarShape& shape,const std::array<glm::mat4,AJ_COUNT>& pose,float dt,V air=V(0));
};


// Names match avatars.toml, so the saved hair index stays independent of the profile.
struct HairProfile {
    std::string fringe, back;
    float length, side, wave, spread, lift;
};
struct HairProfiles {
    std::map<std::string,HairProfile> styles;
    unsigned revision=0;
    bool load(const std::string& path="data/registry/haircuts.toml");
};
inline HairProfiles gHairProfiles;

// A small palette mesh per outfit. All coordinates are in the shaped rest pose.
// Hard edges live on the accessories only. Body normals and topology stay intact.
// Eight supporting planes per slice, in shaped rest metres. Built once at upload.
struct HairFit {
    static constexpr int rows=10;
    std::array<glm::vec4,2*rows> planes{};
    float low=0,high=0;
    float radius[2]={};
    void reset(const AvatarShape& shape);
    void include(const AvatarShape& shape,const AvatarVertex& vertex);
    void includeGear(const AvatarShape& shape,const CharacterModel& model);
};

struct AvatarPieces {
    using V = glm::vec3;
    ClothSim cloth;
    AvatarMesh mesh;
    AvatarImage palette;
    enum Tint { Base, Shade, Light, Accent, AccentDark, Second, SecondDark, Fabric, Trim, Metal, Dark, Half, Glint, Piping };
    int joint = AJ_HEAD;
    // Accessory draw has its own matrix range after the body joints.
    std::vector<std::vector<V>> locks, tails;

    // Only the generated hair section is eligible, never facial hair or clothes.
    size_t fringeBegin=0, fringeEnd=0, garmentBegin=0;
    V fringeOrigin{0};
    float fringeScale=0;
    bool bindFringe(int bone);
    void facialHair(const AvatarBase& b,const Appearance& a,V origin,float scale,int tintStart);
    void haircut(const AvatarBase& b,const Appearance& a,V origin,float scale,const HairProfile* profile=nullptr);
    void layers(const AvatarBase& b,const AvatarShape& shape,const Appearance& a);
    void triangle(V a, V b, V c, int tint);
    void quad(V a,V b,V c,V d,int tint) {
        triangle(a,b,c,tint); triangle(c,d,a,tint);
    }
    // Folded, tapered lock with a painted ridge.
    void blade(V root,V bend,V tip,V width,int tint,int shadow);
    void band(V centre,V axis,float rx,float rz,float length,int type);

    AvatarPieces(const AvatarBase& b,const AvatarShape& shape,const Appearance& a,const HairProfile* profile=nullptr);
};
