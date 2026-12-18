#pragma once
#include "Appearance.h"
#include "GearLook.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

// ══════════════════════════════════════════════════════════
// CharacterModel — a stylised low-poly human
// ══════════════════════════════════════════════════════════
// Built entirely from an Appearance, nothing hand-modelled:
//
//   body      faceted tubes ("lofts": rings of points joined
//             up) for every body part, shaped by build, height
//             and the sliders, with the outfit's colours and
//             extra pieces (sleeves, skirts, bibs, belts …)
//   hair      a voxel grid filled from simple shapes (cones,
//             a cap, slabs), then turned into angled shards
//             by surface nets — or left as cubes
//   extras    hats, ears, horns, headscarf: their OWN voxel
//             grid and mesh, so they never fuse with the hair
//   face      not geometry: a painted card on the front of the
//             head (FaceComposer.h)
//
// Parts hang on the same skeleton the animator drives
// (CharacterAnimator.h). Units are inches; the renderer scales
// by 1/4 into world voxels. Model space: +Y up, +Z forward
// (the way the body faces), +X to the body's left.

enum Bone : int {
    B_ROOT,                       // pelvis (hip height)
    B_SPINE,                      // torso, from the top of the pelvis
    B_HEAD,                       // from the top of the neck
    B_SHOULDER_L, B_ELBOW_L, B_WRIST_L,
    B_SHOULDER_R, B_ELBOW_R, B_WRIST_R,
    B_HIP_L, B_KNEE_L, B_ANKLE_L,
    B_HIP_R, B_KNEE_R, B_ANKLE_R,
    BONE_COUNT
};

enum class HairMesh : int { Voxels, Shards, SoftShards };

// One vertex: position (inches from its joint), flat face
// normal, colour
struct PartVertex {
    float   x, y, z;
    int8_t  nx, ny, nz, pad;
    uint8_t r, g, b, a;
};

struct CharacterModel {
    struct BoneDef {
        int       parent = -1;
        glm::vec3 offset = {0, 0, 0};   // joint position in the parent's frame (inches)
    };
    std::array<BoneDef, BONE_COUNT>                 bones;
    std::array<std::vector<PartVertex>, BONE_COUNT> parts;   // one mesh per bone

    float heightIn   = 68.0f;   // standing height (inches)
    float worldScale = 0.25f;   // inches → world voxels (× Appearance::scale: a giant)
    float rootHeight = 34.0f;   // root joint above the soles when standing straight
    float footHeight = 2.5f;    // ankle joint above the sole
    float thighLen   = 15.0f, shinLen = 15.5f;
    // An avatar's body (character/Avatar.h avatarFitModel): its inches a
    // metre (0: the built body), and how much higher it stands (soles)
    float avatarK = 0.0f, avatarLift = 0.0f;

    // The painted face card, in the head bone's frame
    glm::vec3 faceCenter = {0, 4, 4.7f};
    float     faceSize   = 8.0f;

    // The body's measurements (inches), kept so worn gear can be
    // built to fit it (gearParts)
    struct Fit {
        float s = 1, torsoH = 15.5f, bellyTop = 6.5f, waistW = 10, shoulderW = 13.5f, torsoD = 7.2f, chestR = 0;
        float pelvH = 5, hipW = 12, pelvD = 7.2f, neckH = 2.2f;
        float hw = 9.4f, hh = 12.3f, hd = 10;
        float uArmL = 11, uArmT = 3.3f, fArmL = 10, fArmT = 2.9f, handL = 5;
        float thighL = 15, thighT = 5.2f, shinL = 15.5f, shinT = 3.9f, footH = 2.5f, fl = 8.4f, fw = 3.6f;
    };
    Fit fit;

    size_t triangleCount() const {
        size_t n = 0;
        for (auto& p : parts) n += p.size() / 3;
        return n;
    }

    // ══════════════════════════════════════════════════════
    // gear: worn pieces built around the body (GearLook.h)
    static CharacterModel build(const Appearance& c, HairMesh hairMode = HairMesh::Shards,
                                const std::vector<GearLook>* gear = nullptr);

    // Worn gear built to fit a body: one mesh per bone, in each
    // bone's frame like the body's parts (GearLook.h for shapes)
    static std::array<std::vector<PartVertex>, BONE_COUNT> gearParts(const Fit& f, const std::vector<GearLook>& gear, bool avatar=false);

    // A voxel grid filled from a shape and meshed the way the hair
    // is (voxels or shards, per the hair mesh setting). Used for
    // things held in the hands (character/HeldItemModel.h).
    //   role(p)   0 = empty, else an index into colours (0..4)
    //   lo, hi    the box to fill; vox = voxel size (inches)
    static void meshVoxelShape(glm::vec3 lo, glm::vec3 hi, float vox, const std::function<int(glm::vec3)>& role,
                               const glm::vec3* colours, HairMesh mode, std::vector<PartVertex>& out) {
        Grid g(lo, hi, vox);
        g.fill([&](glm::vec3 p) { return role(p); });
        meshGrid(g, colours, mode, out);
    }

private:
    using V3 = glm::vec3;

    struct Ring {
        float y, rx, rz, x = 0, z = 0;
        Ring(float y, float rx, float rz, float x = 0, float z = 0) : y(y), rx(rx), rz(rz), x(x), z(z) {}
    };

    static V3 col(const char* hex) { return V3(look::hex(hex)); }
    static V3 shade(V3 c, float k) { return glm::min(c * k, V3(255.0f)); }

    static void tri(std::vector<PartVertex>& out, V3 a, V3 b, V3 c, V3 colour);

    // Faceted tube through the rings; angle 0 faces +Z (the
    // front). 'jag' pulls every other point in: pleats.
    static void loft(std::vector<PartVertex>& out, const std::vector<Ring>& rings, int sides, V3 colour,
                     float jag = 0.0f, bool capStart = true, bool capEnd = true);

    // A box of size 'size' centred on 'at', optionally tipped
    // forward about X
    static void box(std::vector<PartVertex>& out, V3 size, V3 at, V3 colour, float rotX = 0.0f);

    // ── Voxel grids for hair and extras ───────────────────
    struct Grid {
        V3 min; float v; int n[3];
        std::vector<uint8_t> r;
        Grid(V3 lo, V3 hi, float v) : min(lo), v(v) {
            for (int a = 0; a < 3; a++) n[a] = (int)std::ceil((hi[a] - lo[a]) / v) + 2;
            r.assign((size_t)n[0] * n[1] * n[2], 0);
        }
        size_t idx(int x, int y, int z) const { return ((size_t)z * n[1] + y) * n[0] + x; }
        uint8_t get(int x, int y, int z) const {
            if (x < 0 || y < 0 || z < 0 || x >= n[0] || y >= n[1] || z >= n[2]) return 0;
            return r[idx(x, y, z)];
        }
        V3 centre(int x, int y, int z) const { return min + (V3(x, y, z) - 0.5f) * v; }
        template <class F> void fill(F fn) {
            for (int z = 1; z < n[2] - 1; z++)
                for (int y = 1; y < n[1] - 1; y++)
                    for (int x = 1; x < n[0] - 1; x++)
                        if (int role = fn(centre(x, y, z))) r[idx(x, y, z)] = (uint8_t)role;
        }
        bool empty() const { for (uint8_t b : r) if (b) return false; return true; }
    };

    // tapered cone from a (radius r0) to b (radius r1); sz
    // squashes it front to back
    static bool cone(V3 p, V3 a, V3 b, float r0, float r1, float sz = 1.0f);

    // like cone(), but cut flat at both ends instead of rounded —
    // for hat crowns, whose rounded bottom would bulge down into
    // the hair
    static bool frustum(V3 p, V3 a, V3 b, float r0, float r1, float sz = 1.0f) {
        V3 ab = b - a;
        float t = glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-9f);
        return t >= 0.0f && t <= 1.0f && cone(p, a, b, r0, r1, sz);
    }

    using Shape = std::function<int(V3)>;   // role at a point (0 = empty)

    static void buildHair(const Appearance& c, float w, float h, float d, HairMesh mode, std::vector<PartVertex>& out);

    static void meshGrid(const Grid& g, const V3* colours, HairMesh mode, std::vector<PartVertex>& out) {
        if (g.empty()) return;
        if (mode == HairMesh::Voxels) meshCubes(g, colours, out);
        else meshShards(g, colours, mode == HairMesh::SoftShards ? 2 : 0, out);
    }

    static void meshCubes(const Grid& g, const V3* colours, std::vector<PartVertex>& out);

    // Surface nets: one vertex per surface cell at the mean of its
    // edge crossings, one quad per voxel edge that crosses the
    // surface. Voxel stairs become angled facets: shards.
    static void meshShards(const Grid& g, const V3* colours, int relax, std::vector<PartVertex>& out);
};
