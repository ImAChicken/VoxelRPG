#pragma once
// ══════════════════════════════════════════════════════════
// Avatar — one of the character builder's base models, drawn
// instead of the built body (Appearance::avatar >= 0)
// ══════════════════════════════════════════════════════════
// The bases (a woman, a thick woman, a young man, a buffed man)
// come from the character builder (charbuilder), exported by
// tools/export_avatars.py into data/avatars/: per base its
// skeleton and meshes (<id>/avatar.vav: body, face mask, scalp
// cap, each hairstyle as the builder bakes it, shoes, clothes),
// the painted presets as slot maps (<id>/layer_*.png) and the
// baked hair's colour keys (<id>/hair_*.png); avatars.toml has
// the rest (face feature positions, preset names, colours).
//
// The 15-bone body (CharacterModel) still does everything a
// body does: the animator, the clip retargeting, the ragdoll,
// the held items, the feet on the ground. For an avatar it is
// sized to the base's own joints (arms and legs straight down,
// the way the animator expects them), and the base's 23 bones
// follow it each frame (avatarSkin): each one turns with the
// body bone it hangs on, lined up from the base's A-pose; the
// spine's three and the neck share the turn between pelvis,
// chest and head. Its textures are painted here from the look:
// the body (skin, then legwear, underwear, jeans), the face
// (the builder's pixel sprites, recoloured), the hair (its
// baked keys in the hair colour), the clothes (colour keys).
// (Claude, 2026-12-14)
#include "Appearance.h"
#include "CharacterModel.h"
#include "HairSim.h"
#include "../vendor/stb_image.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <toml++/toml.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

struct AvatarVertex {               // (the file's layout, and the GPU's)
    float    x, y, z;               // metres, at rest (model space: +Y up, +Z front, +X the body's left)
    int8_t   nx, ny, nz;
    uint8_t  hide;                  // the body: bit 0 under shorts, bit 1 under the skirt, bits 2-4 under the T-shirt,
                                    // striped tee, flannel (not drawn there); the shorts and skirt: bits 2-4 too
    uint16_t u, v;                  // / 65535
    uint8_t  bone[4];
    uint8_t  weight[4];             // / 255
};
static_assert(sizeof(AvatarVertex) == 28, "AvatarVertex is packed as the file has it");

// the bases' joints, in the file's order (tools/export_avatars.py JOINTS)
enum AvatarJoint : int {
    AJ_ROOT, AJ_PELVIS, AJ_SPINE1, AJ_SPINE2, AJ_SPINE3,
    AJ_CLAV_L, AJ_UARM_L, AJ_LARM_L, AJ_HAND_L, AJ_CLAV_R, AJ_UARM_R, AJ_LARM_R, AJ_HAND_R,
    AJ_NECK, AJ_HEAD, AJ_THIGH_L, AJ_CALF_L, AJ_FOOT_L, AJ_BALL_L, AJ_THIGH_R, AJ_CALF_R, AJ_FOOT_R, AJ_BALL_R,
    AJ_COUNT
};

enum class AvatarPart : uint8_t { Body, Face, Cap, Hair, Shoes, Wear };

// the avatar shader's skin matrices: the 23 joints, then the hair's bones (character/HairSim.h)
inline constexpr int AV_SKIN = 64, AV_HAIR_BONES = AV_SKIN - AJ_COUNT;

struct AvatarMesh {
    std::string name, tex;
    AvatarPart kind = AvatarPart::Body;
    std::vector<AvatarVertex> v;
    std::vector<uint32_t> idx;
};

struct AvatarImage {
    int w = 0, h = 0;
    std::vector<uint8_t> px;        // RGBA
    bool ok() const { return w > 0 && h > 0; }
    bool load(const std::string& path) {
        int n = 0; unsigned char* d = stbi_load(path.c_str(), &w, &h, &n, 4);
        if (!d) { w = h = 0; return false; }
        px.assign(d, d + (size_t)w * h * 4); stbi_image_free(d); return true;
    }
};

// A face sprite: a colour key letter per pixel (0 none)
struct AvatarSprite { int w = 0, h = 0; std::vector<char> k; };

struct AvatarBase {
    std::string id, name;
    bool  male = false;
    float height = 1.7f;            // metres, the body's top
    float shoeK = 1.0f;             // its shins against the first base's (the builder's shoe tucking)
    std::array<int, AJ_COUNT>       parent{};
    std::array<glm::vec3, AJ_COUNT> rest{};
    std::vector<AvatarMesh> meshes;
    // the face mask's features (metres: x across, z up; the face texture spans w round (cx, cz))
    float faceW = 0.21f, faceCx = 0.0f, faceCz = 1.54f;
    std::vector<glm::vec2> eyes;
    glm::vec2 mouth{0.0f}, nose{0.0f};
    std::map<std::string, std::vector<std::string>> presets;       // layer → its presets' ids
    std::map<std::string, std::vector<std::string>> presetLabels;  // … and what they're called
    std::map<std::string, std::vector<uint8_t>>     layer;         // "layer/name" → 256 × 256 slots (0 none, 1..3)
    std::map<std::string, AvatarImage>              hairKeys;      // mesh name → its baked keys (R: 0..3, A: drawn)
    // hair that swings (character/HairSim.h; tools/avatars/hair_bones.py → <id>/hair_bones.bin): per hairstyle its
    // chains' points at rest and its points' hair weights (bone 0 the head, k ≥ 1 hair bone k-1); the spheres the
    // hair stays out of
    struct HairRig { std::vector<std::vector<glm::vec3>> chains; std::vector<std::pair<int, int>> links; std::vector<std::array<uint8_t, 8>> pts; };
    std::map<std::string, HairRig>                  hairRigs;
    std::vector<HairSphere>                         hairSpheres;

    // worked out once at load (prepare): each joint's tail (its child, or a stub along it), the chest's front points
    std::array<glm::vec3, AJ_COUNT> tail{};
    glm::vec3 apex[2] = { glm::vec3(0.0f), glm::vec3(0.0f) };     // her right, her left
    glm::vec3 rear[2] = { glm::vec3(0.0f), glm::vec3(0.0f) };     // the buttocks' most backward points, the same sides
    void prepare();

    const AvatarMesh* find(AvatarPart k, const std::string& n) const {
        for (const AvatarMesh& m : meshes) if (m.kind == k && (n.empty() || m.name == n)) return &m;
        return nullptr;
    }
};

// What the creator offers for avatars (the names the meshes and files have, and what's shown)
namespace avlook {
    inline constexpr const char* SHOES[]       = { "None", "Chunky", "Boots", "Sneakers", "HighTops" };
    inline constexpr const char* SHOE_LABELS[] = { "Barefoot", "Chunky", "Ankle boots", "Sneakers", "High-tops" };
    inline constexpr const char* BOTTOMS[]     = { "None", "Shorts", "Skirt" };
    inline constexpr const char* BOTTOM_LABELS[] = { "None", "Shorts", "Pleated skirt" };
    inline constexpr const char* TOPS[]        = { "None", "Tee", "StripedTee", "Flannel" };   // (tools/avatars/add_shirts.py)
    inline constexpr const char* TOP_LABELS[]  = { "None", "T-shirt", "Striped tee", "Flannel" };
    inline constexpr uint8_t     TOP_HIDE[]    = { 0, 4, 8, 16 };   // the hide bit of the skin (and shorts / skirt) under each
    inline constexpr const char* WARMERS[]     = { "None", "Legwarmers" };
    inline constexpr const char* WARMER_LABELS[] = { "None", "Leg warmers" };
    inline constexpr const char* LAYERS[]      = { "legs", "under", "bottoms" };   // painted on, bottom to top over the skin
}

class AvatarLibrary {
public:
    struct WearPreset { std::string name; glm::u8vec3 c[4]; };   // I, D, W, L
    struct Wear { std::vector<WearPreset> presets; glm::u8vec3 accent{255}; AvatarImage keys; std::vector<uint8_t> key; };

    std::vector<AvatarBase> bases;
    std::vector<std::string> hairIds, hairLabels;       // the hairstyles (mesh names; "None": the cap alone)
    std::map<std::string, std::vector<std::string>> spriteNames;   // eyes, brows, mouths, cheeks, noses
    std::map<std::string, Wear> wear;
    std::map<std::string, AvatarImage> shoes;
    std::map<std::string, std::array<glm::u8vec3, 3>> layerSlots;   // a layer's default slot colours
    std::map<std::string, glm::u8vec3> faceCols;                    // "eyesI" … the face sprites' default colours

    bool loaded() const { return !bases.empty(); }
    int  count() const { return (int)bases.size(); }
    const AvatarBase* base(int i) const { return i >= 0 && i < (int)bases.size() ? &bases[(size_t)i] : nullptr; }
    // The hairstyles the creator offers for a base: the ones it has (an optional file may be missing), Bald last.
    // Indices into hairIds, so a saved look keeps its hairstyle whatever is listed
    std::vector<int> hairChoices(const AvatarBase* b) const;
    // A new character's hairstyle for the men, from the SirLancelot pack when it's there (short parted, side-swept
    // short); otherwise the look keeps what Appearance::starter gave it
    void starterHair(Appearance& a) const;
    // (the creator's lists, as C strings for its grids)
    std::vector<const char*> labels(const std::vector<std::string>& v) const {
        std::vector<const char*> o; for (const std::string& s : v) o.push_back(s.c_str()); return o;
    }

    // Everything under dir (data/avatars). Returns the bases loaded.
    int load(const std::string& dir);

    // ── Painting the textures from a look ───────────────────
    static glm::u8vec3 scale(glm::u8vec3 c, float f) { return glm::u8vec3(glm::clamp(glm::vec3(c) * f, glm::vec3(0.0f), glm::vec3(255.0f))); }
    static glm::u8vec3 toward(glm::u8vec3 c, glm::u8vec3 d, float f) { return glm::u8vec3(glm::vec3(c) + (glm::vec3(d) - glm::vec3(c)) * f); }

    // The body: the skin, then the legwear, the underwear and the jeans painted over it (256 × 256 RGBA)
    void bodyTexture(const AvatarBase& b, const Appearance& a, std::vector<uint8_t>& out) const;

    static constexpr int FR = 128;   // the face texture's size: the sprites' pixels
    // The face, as the builder draws it: the skin, then cheeks, brows, the eyes (frame, then the iris on its own),
    // nose and mouth, each a sprite of colour keys in this look's colours. mouthShape: 0 the look's own, 1 a little
    // open, 2 open (talking); blink: the closed eyes.
    void faceTexture(const AvatarBase& b, const Appearance& a, bool blink, int mouthShape, std::vector<uint8_t>& out, glm::ivec3 motion = glm::ivec3(0), int reaction=0) const;

    // The baked hair in a colour: its base, the shade, the shine and the deepest shade from the hair colour
    void hairTexture(const AvatarBase& b, const std::string& mesh, glm::u8vec3 hair, AvatarImage& out) const;

    // A worn piece in one of its colour presets
    void wearTexture(const std::string& name, int preset, AvatarImage& out, const AvatarStyle* style = nullptr) const;

    const std::vector<WearPreset>* wearPresets(const std::string& name) const {
        auto it = wear.find(name); return it == wear.end() ? nullptr : &it->second.presets;
    }

private:
    struct Set { int cw = 0, ch = 0, y = 0; std::vector<std::string> names; };
    std::map<std::string, Set> sets;
    AvatarImage sheet;
    struct KeyRgb { char k; glm::ivec3 c; };
    std::vector<KeyRgb> keyRgb;

    AvatarSprite sprite(const std::string& set, const std::string& name) const;
    static void stamp(std::vector<uint8_t>& img, const AvatarSprite& sp, const char* set, const std::map<std::string, glm::u8vec3>& col,
                      float cx, float cy, bool flip);
    // <id>/hair_bones.bin (tools/avatars/hair_bones.py has the layout); a rig whose point count isn't its mesh's is left out
    static bool readHairBones(const std::string& path, AvatarBase& B);
    static bool readVav(const std::string& path, AvatarBase& B);
};
inline AvatarLibrary gAvatars;

// ── Proportions ───────────────────────────────────────────
// An avatar's shape from the look's sliders (each -1 … 1, 0 the base as made): its joints moved (lengths, widths),
// and every mesh's points with them (thickness, waist, hips, chest, head), the clothes and hair the same way as the
// skin under them (they share its weights), so they keep fitting. Like the character builder's reshape, with more.
struct AvatarShape {
    // Shape the head and fitted accessories in the same scaled rest space.
    glm::vec3 mouthAnchor{0}, faceForm{0};
    float faceUnit=0, noseHeight=0, noseScale=0;
    glm::vec3 sculpt(glm::vec3 p) const;
    std::array<glm::vec3, AJ_COUNT> rest{};   // the joints, moved (metres)
    float height = 1.7f;                      // the body's top, moved
    // (what moved each joint, and the factors, for the points)
    std::array<glm::vec3, AJ_COUNT> dHead{}, dTail{};
    float bellyDepth=0;
    float kArm = 1, kLeg = 1, kWaist = 1, kHip = 1, kChest = 1, kHead = 1, kButt = 1, kBust = 1;
};
void avatarShape(const AvatarBase& b, const Appearance& a, AvatarShape& S);
// One point (metres, at rest) of any of the avatar's meshes, with its bone weights
glm::vec3 avatarMove(const AvatarBase& b, const AvatarShape& S, glm::vec3 p, const uint8_t bone[4], const uint8_t weight[4]);

// ── The body sized to the avatar ──────────────────────────
// The 15-bone skeleton on the base's own joints, scaled to the
// look's height: arms and legs straight down with the base's
// limb lengths (the animator's rest), the rest where the base
// has them. lift: inches the whole body stands higher (on soles).
// Resolve occupied cosmetic slots on a copy. Inventory never rewrites the saved look.
Appearance avatarOutfit(Appearance look,const std::vector<GearLook>& gear);
void avatarEquip(const AvatarBase& base,const AvatarShape& shape,CharacterModel& model,const std::vector<GearLook>& gear);
void avatarFitModel(const AvatarBase& b, const AvatarShape& S, CharacterModel& m, float lift);

// ── The avatar's 23 bones from the body's 15 ──────────────
// W: the body's world bone matrices (CharacterAnimator's
// worldBoneMatrices, or the ragdoll's). out: per avatar joint,
// rest (metres, model space) → posed, in the world.
void avatarSkin(const AvatarShape& S, const CharacterModel& m, const std::array<glm::mat4, BONE_COUNT>& W,
                       std::array<glm::mat4, AJ_COUNT>& out);
