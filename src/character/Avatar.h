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
    void prepare() {
        auto R = [&](int j) { return rest[(size_t)j]; };
        static const int CHILD[AJ_COUNT] = { AJ_PELVIS, AJ_SPINE1, AJ_SPINE2, AJ_SPINE3, AJ_NECK, AJ_UARM_L, AJ_LARM_L, AJ_HAND_L, -1, AJ_UARM_R, AJ_LARM_R,
                                              AJ_HAND_R, -1, AJ_HEAD, -1, AJ_CALF_L, AJ_FOOT_L, AJ_BALL_L, -1, AJ_CALF_R, AJ_FOOT_R, AJ_BALL_R, -1 };
        for (int j = 0; j < AJ_COUNT; j++) tail[(size_t)j] = CHILD[j] >= 0 ? R(CHILD[j]) : R(j);
        tail[AJ_HEAD] = R(AJ_HEAD) + glm::vec3(0, height - R(AJ_HEAD).y, 0);
        tail[AJ_HAND_L] = R(AJ_HAND_L) + (R(AJ_HAND_L) - R(AJ_LARM_L)) * 0.45f; tail[AJ_HAND_R] = R(AJ_HAND_R) + (R(AJ_HAND_R) - R(AJ_LARM_R)) * 0.45f;
        tail[AJ_BALL_L] = R(AJ_BALL_L) + (R(AJ_BALL_L) - R(AJ_FOOT_L)) * 0.5f; tail[AJ_BALL_R] = R(AJ_BALL_R) + (R(AJ_BALL_R) - R(AJ_FOOT_R)) * 0.5f;
        // the chest's most forward point each side, between the middle of the back and the shoulders
        const AvatarMesh* b = find(AvatarPart::Body, "");
        float best[2] = { -1e9f, -1e9f };
        const float y0 = R(AJ_SPINE2).y, y1 = R(AJ_UARM_L).y, xs = std::fabs(R(AJ_UARM_L).x) * 0.8f;
        if (b) for (const AvatarVertex& v : b->v) {
            float ax = std::fabs(v.x);
            if (v.y < y0 || v.y > y1 || ax < 0.03f || ax > xs) continue;
            int sd = v.x > 0 ? 1 : 0;
            if (v.z > best[sd]) { best[sd] = v.z; apex[sd] = { v.x, v.y, v.z }; }
        }
        // the buttocks' most backward point each side, from a little above the hip joints to the top of the thighs
        float back[2] = { 1e9f, 1e9f };
        const float hy = R(AJ_THIGH_L).y, hx = std::fabs(R(AJ_THIGH_L).x) * 1.7f;
        if (b) for (const AvatarVertex& v : b->v) {
            float ax = std::fabs(v.x);
            if (v.y < hy - 0.17f || v.y > hy + 0.06f || ax < 0.025f || ax > hx) continue;
            int sd = v.x > 0 ? 1 : 0;
            if (v.z < back[sd]) { back[sd] = v.z; rear[sd] = { v.x, v.y, v.z }; }
        }
    }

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
    std::vector<int> hairChoices(const AvatarBase* b) const {
        std::vector<int> o; int none = -1;
        for (int i = 0; i < (int)hairIds.size(); i++) {
            if (hairIds[(size_t)i] == "None") { none = i; continue; }
            if (!b || b->find(AvatarPart::Hair, hairIds[(size_t)i])) o.push_back(i);
        }
        if (none >= 0) o.push_back(none);
        return o;
    }
    // A new character's hairstyle for the men, from the SirLancelot pack when it's there (short parted, side-swept
    // short); otherwise the look keeps what Appearance::starter gave it
    void starterHair(Appearance& a) const {
        static const char* WANT[] = { nullptr, nullptr, "VR1_8", "VR2_1" };
        if (a.avatar < 0 || a.avatar > 3 || !WANT[a.avatar]) return;
        const AvatarBase* b = base(a.avatar);
        for (int i = 0; i < (int)hairIds.size(); i++)
            if (hairIds[(size_t)i] == WANT[a.avatar] && b && b->find(AvatarPart::Hair, hairIds[(size_t)i])) { a.avHair = i; return; }
    }
    // (the creator's lists, as C strings for its grids)
    std::vector<const char*> labels(const std::vector<std::string>& v) const {
        std::vector<const char*> o; for (const std::string& s : v) o.push_back(s.c_str()); return o;
    }

    // Everything under dir (data/avatars). Returns the bases loaded.
    int load(const std::string& dir) {
        bases.clear(); hairIds.clear(); hairLabels.clear(); spriteNames.clear(); wear.clear(); shoes.clear();
        namespace fs = std::filesystem;
        toml::table t;
        try { t = toml::parse_file((fs::path(dir) / "avatars.toml").string()); } catch (...) { return 0; }
        if (auto* h = t["hairs"].as_array())
            for (auto& e : *h) if (auto* p = e.as_array(); p && p->size() >= 2) {
                hairIds.push_back(p->get(0)->value_or(std::string())); hairLabels.push_back(p->get(1)->value_or(std::string()));
            }
        // the face sprites
        sheet.load((fs::path(dir) / "face_sprites.png").string());
        if (auto* sp = t["sprites"].as_table()) {
            if (auto* k = (*sp)["keys"].as_table())
                for (auto& [key, v] : *k) if (auto* a = v.as_array(); a && a->size() == 3)
                    keyRgb.push_back({ key.str()[0], glm::ivec3(a->get(0)->value_or(0), a->get(1)->value_or(0), a->get(2)->value_or(0)) });
            for (auto& [set, v] : *sp) {
                auto* s = v.as_table(); if (!s || set.str() == "keys") continue;
                Set S; S.cw = (*s)["cell"][0].value_or(0); S.ch = (*s)["cell"][1].value_or(0); S.y = (*s)["y"].value_or(0);
                if (auto* n = (*s)["names"].as_array()) for (auto& e : *n) S.names.push_back(e.value_or(std::string()));
                spriteNames[std::string(set.str())] = S.names;
                if (set.str() == "eyes") {   // (the closed eyes are the blink, not a choice)
                    auto& v = spriteNames["eyes"]; v.erase(std::remove(v.begin(), v.end(), std::string("Closed")), v.end());
                }
                sets[std::string(set.str())] = S;
            }
        }
        if (auto* c = t["colours"].as_table())
            for (auto& [k, v] : *c) {
                std::string key(k.str());
                if (key.rfind("face_", 0) == 0) { if (auto* tb = v.as_table()) for (auto& [l, col] : *tb) faceCols[key.substr(5) + std::string(l.str())] = look::hex(col.value_or(std::string("#000000")).c_str()); }
                else if (key.rfind("layer_", 0) == 0) { if (auto* a = v.as_array()) for (size_t i = 0; i < 3 && i < a->size(); i++) layerSlots[key.substr(6)][i] = look::hex(a->get(i)->value_or(std::string("#000000")).c_str()); }
            }
        if (auto* w = t["wear"].as_table())
            for (auto& [name, v] : *w) {
                Wear W; auto* tb = v.as_table(); if (!tb) continue;
                W.accent = look::hex((*tb)["accent"].value_or(std::string("#ffffff")).c_str());
                if (auto* ps = (*tb)["presets"].as_array())
                    for (auto& e : *ps) if (auto* p = e.as_array(); p && p->size() >= 5) {
                        WearPreset P; P.name = p->get(0)->value_or(std::string());
                        for (int i = 0; i < 4; i++) P.c[i] = look::hex(p->get((size_t)i + 1)->value_or(std::string("#000000")).c_str());
                        W.presets.push_back(P);
                    }
                std::string n(name.str());
                if (W.keys.load((fs::path(dir) / ("wear_" + n + ".png")).string())) {   // a key per pixel: nearest of the five
                    static const int KEY[5][3] = { {0, 160, 255}, {0, 60, 140}, {255, 255, 255}, {0, 0, 0}, {255, 255, 0} };
                    W.key.resize((size_t)W.keys.w * W.keys.h);
                    for (size_t i = 0; i < W.key.size(); i++) {
                        int best = 0, bd = 1 << 30;
                        for (int k = 0; k < 5; k++) {
                            int e = std::abs(W.keys.px[i * 4] - KEY[k][0]) + std::abs(W.keys.px[i * 4 + 1] - KEY[k][1]) + std::abs(W.keys.px[i * 4 + 2] - KEY[k][2]);
                            if (e < bd) { bd = e; best = k; }
                        }
                        W.key[i] = (uint8_t)best;
                    }
                }
                wear[n] = std::move(W);
            }
        for (const char* s : avlook::SHOES) {
            if (std::string(s) == "None") continue;
            AvatarImage im; if (im.load((fs::path(dir) / (std::string("shoes_") + s + ".png")).string())) shoes[s] = std::move(im);
        }
        if (auto* bs = t["base"].as_array())
            for (auto& e : *bs) if (auto* b = e.as_table()) {
                AvatarBase B;
                B.id = (*b)["id"].value_or(std::string()); B.name = (*b)["name"].value_or(B.id);
                B.male = (*b)["male"].value_or(false); B.height = (float)(*b)["height"].value_or(1.7); B.shoeK = (float)(*b)["shoe_k"].value_or(1.0);
                if (auto* f = (*b)["face"].as_table()) {
                    B.faceW = (float)(*f)["w"].value_or(0.21); B.faceCx = (float)(*f)["cx"].value_or(0.0); B.faceCz = (float)(*f)["cz"].value_or(1.54);
                    if (auto* ey = (*f)["eyes"].as_array()) for (auto& q : *ey) if (auto* a = q.as_array(); a && a->size() == 2)
                        B.eyes.push_back({ (float)a->get(0)->value_or(0.0), (float)a->get(1)->value_or(0.0) });
                    B.mouth = { (float)(*f)["mouth"][0].value_or(0.0), (float)(*f)["mouth"][1].value_or(0.0) };
                    B.nose  = { (float)(*f)["nose"][0].value_or(0.0),  (float)(*f)["nose"][1].value_or(0.0) };
                }
                if (auto* p = (*b)["presets"].as_table())
                    for (auto& [k, v] : *p) if (auto* a = v.as_array()) for (auto& n : *a) B.presets[std::string(k.str())].push_back(n.value_or(std::string()));
                if (auto* p = (*b)["preset_labels"].as_table())
                    for (auto& [k, v] : *p) if (auto* a = v.as_array()) for (auto& n : *a) B.presetLabels[std::string(k.str())].push_back(n.value_or(std::string()));
                fs::path bd = fs::path(dir) / B.id;
                if (!readVav((bd / "avatar.vav").string(), B)) continue;
                {   // more hairstyles in their own file, when it's there (the SirLancelot pack's)
                    AvatarBase X;
                    if (readVav((bd / "hair_extra.vav").string(), X))
                        for (AvatarMesh& m : X.meshes) if (m.kind == AvatarPart::Hair) B.meshes.push_back(std::move(m));
                }
                for (auto& [k, names] : B.presets)
                    for (const std::string& n : names) {
                        std::string f = n; for (char& c : f) if (c == '+' || c == ' ') c = '_';
                        int w = 0, h = 0, ch = 0;
                        unsigned char* d = stbi_load((bd / ("layer_" + k + "_" + f + ".png")).string().c_str(), &w, &h, &ch, 1);
                        if (d && w == 256 && h == 256) B.layer[k + "/" + n].assign(d, d + 256 * 256);
                        if (d) stbi_image_free(d);
                    }
                readHairBones((bd / "hair_bones.bin").string(), B);   // (optional: without it the hair stays on the head)
                for (const AvatarMesh& m : B.meshes)
                    if (m.kind == AvatarPart::Hair || m.kind == AvatarPart::Cap) {
                        AvatarImage im; if (im.load((bd / ("hair_" + m.name + ".png")).string())) B.hairKeys[m.name] = std::move(im);
                    }
                B.prepare();
                bases.push_back(std::move(B));
            }
        return (int)bases.size();
    }

    // ── Painting the textures from a look ───────────────────
    static glm::u8vec3 scale(glm::u8vec3 c, float f) { return glm::u8vec3(glm::clamp(glm::vec3(c) * f, glm::vec3(0.0f), glm::vec3(255.0f))); }
    static glm::u8vec3 toward(glm::u8vec3 c, glm::u8vec3 d, float f) { return glm::u8vec3(glm::vec3(c) + (glm::vec3(d) - glm::vec3(c)) * f); }

    // The body: the skin, then the legwear, the underwear and the jeans painted over it (256 × 256 RGBA)
    void bodyTexture(const AvatarBase& b, const Appearance& a, std::vector<uint8_t>& out) const {
        out.assign(256 * 256 * 4, 255);
        const std::vector<uint8_t>* L[3] = {};
        std::array<glm::u8vec3, 3> C[3];
        const int pick[3] = { a.avLegs, a.avUnder, a.avJeans };
        const glm::u8vec3 main[3] = { a.legColor, a.topColor, a.bottomColor };
        for (int l = 0; l < 3; l++) {
            const char* ln = avlook::LAYERS[l];
            auto pr = b.presets.find(ln);
            if (pr != b.presets.end() && pick[l] >= 0 && pick[l] < (int)pr->second.size()) {
                auto it = b.layer.find(std::string(ln) + "/" + pr->second[(size_t)pick[l]]);
                if (it != b.layer.end()) L[l] = &it->second;
            }
            auto s = layerSlots.find(ln);
            C[l] = s != layerSlots.end() ? s->second : std::array<glm::u8vec3, 3>{ glm::u8vec3(40), glm::u8vec3(200), glm::u8vec3(230) };
            C[l][0] = main[l];
            if (l == 2) { C[l][1] = scale(main[l], 0.58f); C[l][2] = toward(main[l], glm::u8vec3(255), 0.45f); }   // denim: its seams and fades
        }
        for (int i = 0; i < 256 * 256; i++) {
            glm::u8vec3 c = a.skin;
            for (int l = 0; l < 3; l++) if (L[l]) { uint8_t v = (*L[l])[(size_t)i]; if (v >= 1 && v <= 3) c = C[l][v - 1]; }
            out[(size_t)i * 4] = c.r; out[(size_t)i * 4 + 1] = c.g; out[(size_t)i * 4 + 2] = c.b; out[(size_t)i * 4 + 3] = 255;
        }
    }

    static constexpr int FR = 128;   // the face texture's size: the sprites' pixels
    // The face, as the builder draws it: the skin, then cheeks, brows, the eyes (frame, then the iris on its own),
    // nose and mouth, each a sprite of colour keys in this look's colours. mouthShape: 0 the look's own, 1 a little
    // open, 2 open (talking); blink: the closed eyes.
    void faceTexture(const AvatarBase& b, const Appearance& a, bool blink, int mouthShape, std::vector<uint8_t>& out) const {
        out.assign((size_t)FR * FR * 4, 255);
        for (int i = 0; i < FR * FR; i++) { out[(size_t)i * 4] = a.skin.r; out[(size_t)i * 4 + 1] = a.skin.g; out[(size_t)i * 4 + 2] = a.skin.b; }
        std::map<std::string, glm::u8vec3> col = faceCols;
        col["eyesI"] = a.eyes; col["eyesD"] = scale(a.eyes, 0.42f); col["eyesH"] = toward(a.eyes, glm::u8vec3(255), 0.88f);
        if (a.makeupOn) col["eyesR"] = a.makeup;
        col["browsL"] = scale(a.hair, 0.62f); col["browsD"] = scale(a.hair, 0.38f);
        auto px = [&](glm::vec2 p) {
            return glm::vec2(((p.x - b.faceCx) / b.faceW + 0.5f) * FR, (1.0f - ((p.y - b.faceCz) / b.faceW + 0.5f)) * FR);
        };
        auto name = [&](const char* set, int i) -> std::string {
            auto it = spriteNames.find(set); if (it == spriteNames.end() || it->second.empty()) return {};
            return it->second[(size_t)std::clamp(i, 0, (int)it->second.size() - 1)];
        };
        const float eyeY = (float)a.eyeHeight * 0.5f;   // (the face's eye height setting: half a sprite pixel a step)
        const AvatarStyle& st = a.style;
        // Expression overrides leave the underlying face intact. Speech and blinks win.
        const int mood = std::clamp(st.mood, 0, 5);
        static constexpr int brows[] = {0,0,2,3,6,1}, mouths[] = {0,1,8,2,3,9};
        static constexpr int lifts[] = {0,-3,-1,1,3};
        auto resizeSprite=[](AvatarSprite src,int size,int tilt) {
            if (!size && !tilt) return src;
            AvatarSprite result=src;
            float scale=size==1 ? 0.8f : size==2 ? 1.2f : 1.f;
            float slope=tilt==1 ? -0.15f : tilt==2 ? 0.15f : tilt==3 ? -0.29f : tilt==4 ? 0.29f : 0.f;
            for (int y=0;y<src.h;y++) for (int x=0;x<src.w;x++) {
                float dx=x-0.5f*(src.w-1);
                int X=(int)std::round(dx/scale+0.5f*(src.w-1)), Y=y+(int)std::round(dx*slope);
                result.k[y*src.w+x]=(X<0 || X>=src.w || Y<0 || Y>=src.h) ? 0 : src.k[Y*src.w+X];
            }
            return result;
        };
        for (const glm::vec2& e : b.eyes) {
            bool flip = e.x > 0; float side = flip ? 1.0f : -1.0f;
            glm::vec2 p = px(e); p.x += side * 1.0f; p.y += eyeY;
            const auto tint = flip && st.splitEyes ? st.iris : a.eyes;
            col["eyesI"] = tint; col["eyesD"] = scale(tint, 0.42f);
            col["eyesH"] = toward(tint, glm::u8vec3(255), 0.88f);
            stamp(out, sprite("cheeks", name("cheeks", st.cheeks)), "cheeks", col, p.x, p.y+12, flip);
            if (st.marks && (!st.side || st.side == (flip ? 1 : 2))) {
                // Small pixel motifs relative to each base's eye sockets.
                auto dot = [&](int x, int y) {
                    static const int offset[]={0,-6,-3,3,6};
                    x+=offset[std::clamp(st.markX,0,4)];
                    y+=offset[std::clamp(st.markY,0,4)];
                    int X = (int)std::round(p.x + side*x), Y = (int)std::round(p.y)+y;
                    if (X<0 || X>=FR || Y<0 || Y>=FR) return;
                    for (int k=0;k<3;k++) out[4*(Y*FR+X)+k] = st.ink[k];
                };
                if (st.marks==1) {
                    for (int x=-6;x<=6;x+=3) dot(x,11+((x+7)*5)%4);
                    dot(-3,15); dot(5,14);
                } else if (st.marks==2) {
                    for (int j=0;j<18;j++) dot(7-j/2,7+j);
                    for (int j=3;j<17;j+=4) for (int k=-2;k<=2;k++) dot(7-j/2+k,7+j+k/2);
                } else if (st.marks==3) {
                    for (int j=-5;j<=5;j++) for (int x=-1;x<=1;x++) if (std::abs(j)<3 || !x) {
                        dot(j,14+x); dot(x,14+j);
                    }
                } else if (st.marks==4) {
                    for (int j=0;j<10;j++) for (int k=0;k<3;k++) {
                        dot(9-j,10+j/3+k); dot(8-j,16+j/3+k);
                    }
                } else { dot(5,12); dot(6,12); dot(6,13); }
            }
            stamp(out, resizeSprite(sprite("brows", name("brows", mood ? brows[mood] : a.avBrows)),st.browWidth,0), "brows", col,
                  p.x + side, p.y - 13.0f + lifts[std::clamp(st.browLift,0,4)], flip);
            AvatarSprite eye = sprite("eyes", blink ? std::string("Closed") : name("eyes", a.avEyes));
            eye=resizeSprite(eye,0,st.gaze);
            // the frame (the whites where the iris was), then the iris inside the whites
            AvatarSprite frame = eye, iris = eye;
            for (size_t i = 0; i < eye.k.size(); i++) {
                bool ir = eye.k[i] == 'I' || eye.k[i] == 'D' || eye.k[i] == 'H';
                frame.k[i] = ir ? 'W' : eye.k[i]; iris.k[i] = ir ? eye.k[i] : 0;
            }
            if (!blink && st.irisSize) {
                auto original=iris.k;
                int sumX=0,sumY=0,count=0;
                for (int i=0;i<(int)original.size();i++) if (original[i]) {
                    sumX+=i%eye.w; sumY+=i/eye.w; count++;
                }
                if (count) {
                    float cx=(float)sumX/count, cy=(float)sumY/count, scale=st.irisSize==1?1.32f:0.76f;
                    for (int i=0;i<(int)original.size();i++) if (frame.k[i]=='W') {
                        int X=(int)std::round(cx+(i%eye.w-cx)*scale);
                        int Y=(int)std::round(cy+(i/eye.w-cy)*scale);
                        iris.k[i]=X>=0 && X<eye.w && Y>=0 && Y<eye.h ? original[Y*eye.w+X] : 0;
                    }
                }
            }
            if (!blink && st.pupil) {
                int x0=eye.w, x1=-1, y0=eye.h, y1=-1;
                for (int i=0;i<(int)iris.k.size();i++) if (iris.k[i]) {
                    x0=std::min(x0,i%eye.w); x1=std::max(x1,i%eye.w);
                    y0=std::min(y0,i/eye.w); y1=std::max(y1,i/eye.w);
                }
                for (int y=y0;y<=y1;y++) for (int x=x0;x<=x1;x++) {
                    auto& key=iris.k[y*eye.w+x];
                    if (!key || key=='H') continue;
                    int dx=std::abs(2*x-x0-x1), dy=std::abs(2*y-y0-y1);
                    bool dark=st.pupil==1 ? dx<=1 : st.pupil==2 ? dx+dy<=5 : (dx<=1 || dy<=1);
                    key=dark ? 'D' : 'I';
                }
            }
            stamp(out, frame, "eyes", col, p.x, p.y, flip);
            if (!blink) stamp(out, iris, "eyes", col, p.x, p.y, flip);
        }
        stamp(out, sprite("noses", name("noses", st.nose)), "noses", col, px(b.nose).x + 0.5f, px(b.nose).y - 1.0f, false);
        std::string m = mouthShape == 1 ? "Small o" : mouthShape == 2 ? "Open smile" : name("mouths", mood ? mouths[mood] : a.avMouth);
        glm::vec2 mp = px(b.mouth);
        stamp(out, resizeSprite(sprite("mouths", m),st.lips,0), "mouths", col, mp.x, mp.y, false);
    }

    // The baked hair in a colour: its base, the shade, the shine and the deepest shade from the hair colour
    void hairTexture(const AvatarBase& b, const std::string& mesh, glm::u8vec3 hair, AvatarImage& out) const {
        auto it = b.hairKeys.find(mesh);
        if (it == b.hairKeys.end()) { out = AvatarImage(); return; }
        const AvatarImage& k = it->second;
        glm::u8vec3 c[4] = { hair, scale(hair, 0.72f), toward(hair, glm::u8vec3(255), 0.7f), scale(hair, 0.46f) };
        out.w = k.w; out.h = k.h; out.px.resize(k.px.size());
        for (size_t i = 0; i + 3 < k.px.size(); i += 4) {
            glm::u8vec3 v = c[std::min<int>(k.px[i], 3)];
            out.px[i] = v.r; out.px[i + 1] = v.g; out.px[i + 2] = v.b; out.px[i + 3] = k.px[i + 3];
        }
    }

    // A worn piece in one of its colour presets
    void wearTexture(const std::string& name, int preset, AvatarImage& out, const AvatarStyle* style = nullptr) const {
        auto it = wear.find(name);
        if (it == wear.end() || !it->second.keys.ok()) { out = AvatarImage(); return; }
        const Wear& W = it->second;
        glm::u8vec3 c[5] = { glm::u8vec3(180), glm::u8vec3(120), glm::u8vec3(240), glm::u8vec3(20), W.accent };
        if (!W.presets.empty()) { const WearPreset& P = W.presets[(size_t)std::clamp(preset, 0, (int)W.presets.size() - 1)]; for (int i = 0; i < 4; i++) c[i] = P.c[i]; }
        out.w = W.keys.w; out.h = W.keys.h; out.px.resize((size_t)out.w * out.h * 4);
        if (style && style->fabric) {
            c[0]=style->cloth; c[1]=scale(c[0],0.65f); c[2]=toward(c[0],glm::u8vec3(255),0.35f);
            c[3]=scale(c[0],0.38f); c[4]=style->trim;
        }
        for (size_t i=0;i<W.key.size();i++) {
            const int key=W.key[i];
            glm::u8vec3 v=c[key];
            if (style && style->pattern && key<3) {
                int x=int(i%out.w), y=int(i/out.w);
                bool stripe=style->pattern==1 ? y%12<3 : style->pattern==2 ? (x/7+y/7)%2 :
                            style->pattern==3 ? (x+y)%16<4 : (x%16<2 || y%16<2);
                if (stripe) v=scale(style->trim,key==1 ? 0.65f : 1.0f);
            }
            for (int k=0;k<3;k++) out.px[4*i+k]=v[k];
            out.px[4*i+3]=255;
        }
    }

    const std::vector<WearPreset>* wearPresets(const std::string& name) const {
        auto it = wear.find(name); return it == wear.end() ? nullptr : &it->second.presets;
    }

private:
    struct Set { int cw = 0, ch = 0, y = 0; std::vector<std::string> names; };
    std::map<std::string, Set> sets;
    AvatarImage sheet;
    struct KeyRgb { char k; glm::ivec3 c; };
    std::vector<KeyRgb> keyRgb;

    AvatarSprite sprite(const std::string& set, const std::string& name) const {
        AvatarSprite s;
        auto it = sets.find(set); if (it == sets.end() || !sheet.ok()) return s;
        const Set& S = it->second;
        auto n = std::find(S.names.begin(), S.names.end(), name); if (n == S.names.end()) return s;
        int i = (int)(n - S.names.begin()), ox = (i % 8) * S.cw, oy = S.y + (i / 8) * S.ch;
        s.w = S.cw; s.h = S.ch; s.k.assign((size_t)S.cw * S.ch, 0);
        for (int y = 0; y < S.ch; y++) for (int x = 0; x < S.cw; x++) {
            int X = ox + x, Y = oy + y; if (X >= sheet.w || Y >= sheet.h) continue;
            const uint8_t* p = &sheet.px[((size_t)Y * sheet.w + X) * 4];
            if (p[3] < 128) continue;
            int bd = 1 << 30; char best = 0;
            for (const KeyRgb& k : keyRgb) { int e = std::abs(p[0] - k.c.r) + std::abs(p[1] - k.c.g) + std::abs(p[2] - k.c.b); if (e < bd) { bd = e; best = k.k; } }
            s.k[(size_t)y * S.cw + x] = best;
        }
        return s;
    }
    static void stamp(std::vector<uint8_t>& img, const AvatarSprite& sp, const char* set, const std::map<std::string, glm::u8vec3>& col,
                      float cx, float cy, bool flip) {
        if (!sp.w) return;
        int x0 = (int)std::lround(cx - sp.w / 2.0f), y0 = (int)std::lround(cy - sp.h / 2.0f);
        for (int y = 0; y < sp.h; y++) for (int x = 0; x < sp.w; x++) {
            char k = sp.k[(size_t)y * sp.w + (flip ? sp.w - 1 - x : x)]; if (!k) continue;
            auto c = col.find(std::string(set) + k); if (c == col.end()) continue;
            int X = x0 + x, Y = y0 + y; if (X < 0 || Y < 0 || X >= FR || Y >= FR) continue;
            size_t j = ((size_t)Y * FR + X) * 4; img[j] = c->second.r; img[j + 1] = c->second.g; img[j + 2] = c->second.b; img[j + 3] = 255;
        }
    }
    // <id>/hair_bones.bin (tools/avatars/hair_bones.py has the layout); a rig whose point count isn't its mesh's is left out
    static bool readHairBones(const std::string& path, AvatarBase& B) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        char magic[4]; f.read(magic, 4); if (!f || std::memcmp(magic, "VHB2", 4) != 0) return false;
        uint32_t ns = 0; f.read((char*)&ns, 4); if (ns > 64) return false;
        for (uint32_t i = 0; i < ns; i++) {
            uint8_t j[4]; float v[4]; f.read((char*)j, 4); f.read((char*)v, 16);
            if (j[0] < AJ_COUNT) B.hairSpheres.push_back({ (int)j[0], { v[0], v[1], v[2] }, v[3] });
        }
        uint32_t nr = 0; f.read((char*)&nr, 4); if (!f || nr > 1000) return false;
        for (uint32_t r = 0; r < nr; r++) {
            char name[32]; uint32_t np = 0, nc = 0;
            f.read(name, 32); f.read((char*)&np, 4); f.read((char*)&nc, 4);
            if (!f || nc > 64 || np > 1000000) return false;
            AvatarBase::HairRig R;
            for (uint32_t c = 0; c < nc; c++) {
                uint8_t k[4]; f.read((char*)k, 4);
                std::vector<glm::vec3> js(k[0]);
                for (auto& p : js) f.read((char*)&p, 12);
                R.chains.push_back(std::move(js));
            }
            uint32_t nl = 0; f.read((char*)&nl, 4); if (!f || nl > 256) return false;
            for (uint32_t l = 0; l < nl; l++) {
                uint8_t ab[4]; f.read((char*)ab, 4);
                if (ab[0] < nc && ab[1] < nc) R.links.push_back({ ab[0], ab[1] });
            }
            R.pts.resize(np); f.read((char*)R.pts.data(), (std::streamsize)np * 8);
            if (!f) return false;
            std::string n(name, strnlen(name, 32));
            const AvatarMesh* m = B.find(AvatarPart::Hair, n);
            int bones = 0; for (auto& c : R.chains) bones += (int)c.size() - 1;
            if (m && m->v.size() == np && bones <= AV_HAIR_BONES) B.hairRigs[n] = std::move(R);
        }
        return true;
    }
    static bool readVav(const std::string& path, AvatarBase& B) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        char magic[4]; f.read(magic, 4); if (std::memcmp(magic, "VAV1", 4) != 0) return false;
        uint32_t nj = 0; f.read((char*)&nj, 4); if (nj != AJ_COUNT) return false;
        for (uint32_t j = 0; j < nj; j++) {
            char name[24]; int32_t par; float p[3];
            f.read(name, 24); f.read((char*)&par, 4); f.read((char*)p, 12);
            B.parent[j] = par; B.rest[j] = { p[0], p[1], p[2] };
        }
        uint32_t nm = 0; f.read((char*)&nm, 4);
        for (uint32_t i = 0; i < nm && f; i++) {
            char name[32], tex[32]; uint8_t kind, pad[3]; uint32_t nv = 0, ni = 0;
            f.read(name, 32); f.read((char*)&kind, 1); f.read((char*)pad, 3); f.read(tex, 32); f.read((char*)&nv, 4); f.read((char*)&ni, 4);
            AvatarMesh m; m.name.assign(name, strnlen(name, 32)); m.tex.assign(tex, strnlen(tex, 32)); m.kind = (AvatarPart)kind;
            m.v.resize(nv); f.read((char*)m.v.data(), (std::streamsize)(nv * sizeof(AvatarVertex)));
            m.idx.resize(ni); f.read((char*)m.idx.data(), (std::streamsize)(ni * 4));
            B.meshes.push_back(std::move(m));
        }
        return (bool)f;
    }
};
inline AvatarLibrary gAvatars;

// ── Proportions ───────────────────────────────────────────
// An avatar's shape from the look's sliders (each -1 … 1, 0 the base as made): its joints moved (lengths, widths),
// and every mesh's points with them (thickness, waist, hips, chest, head), the clothes and hair the same way as the
// skin under them (they share its weights), so they keep fitting. Like the character builder's reshape, with more.
struct AvatarShape {
    std::array<glm::vec3, AJ_COUNT> rest{};   // the joints, moved (metres)
    float height = 1.7f;                      // the body's top, moved
    // (what moved each joint, and the factors, for the points)
    std::array<glm::vec3, AJ_COUNT> dHead{}, dTail{};
    float kArm = 1, kLeg = 1, kWaist = 1, kHip = 1, kChest = 1, kHead = 1, kButt = 1, kBust = 1;
};
inline void avatarShape(const AvatarBase& b, const Appearance& a, AvatarShape& S) {
    auto f = [](float v, float range) { return 1.0f + std::clamp(v, -1.0f, 1.0f) * range; };
    const float kTorso = f(a.avTorsoLen, 0.14f), kNeck = f(a.avNeck, 0.45f), kArmL = f(a.avArmLen, 0.12f), kLegL = f(a.avLegLen, 0.12f);
    const float kSh = f(a.shoulders, 0.16f);
    S.kHip = f(a.hips, 0.14f); S.kWaist = f(a.avWaist, 0.16f); S.kArm = f(a.limbs, 0.3f); S.kLeg = f(a.avThighs, 0.25f);
    S.kChest = f(a.avChest, 0.14f); S.kBust = a.avatar <= 1 ? f(a.avBust, 0.6f) : 1.0f; S.kHead = f(a.head, 0.12f); S.kButt = f(a.avButt, 0.55f);
    const auto& R = b.rest;
    auto& J = S.rest; J = R;
    // top-down: each joint from its (moved) parent, its offset scaled as its bone's length (or width) changes
    auto from = [&](int j, int p, glm::vec3 k) { J[(size_t)j] = J[(size_t)p] + (R[(size_t)j] - R[(size_t)p]) * k; };
    const glm::vec3 one(1.0f);
    from(AJ_SPINE1, AJ_PELVIS, glm::vec3(kTorso)); from(AJ_SPINE2, AJ_SPINE1, glm::vec3(kTorso)); from(AJ_SPINE3, AJ_SPINE2, glm::vec3(kTorso));
    from(AJ_NECK, AJ_SPINE3, glm::vec3(1, 0.5f + 0.5f * kNeck, 1)); from(AJ_HEAD, AJ_NECK, glm::vec3(1, kNeck, 1));
    for (int L = 0; L < 2; L++) {
        int cl = L ? AJ_CLAV_L : AJ_CLAV_R, ua = L ? AJ_UARM_L : AJ_UARM_R, la = L ? AJ_LARM_L : AJ_LARM_R, ha = L ? AJ_HAND_L : AJ_HAND_R;
        int th = L ? AJ_THIGH_L : AJ_THIGH_R, ca = L ? AJ_CALF_L : AJ_CALF_R, fo = L ? AJ_FOOT_L : AJ_FOOT_R, ba = L ? AJ_BALL_L : AJ_BALL_R;
        from(cl, AJ_SPINE3, glm::vec3(kSh, 1, 1)); from(ua, cl, glm::vec3(kSh, 1, 1));
        from(la, ua, glm::vec3(kArmL)); from(ha, la, glm::vec3(kArmL));
        from(th, AJ_PELVIS, glm::vec3(S.kHip, 1, 1)); from(ca, th, glm::vec3(kLegL)); from(fo, ca, glm::vec3(kLegL)); from(ba, fo, one);
    }
    // the feet back on the ground: the whole body up (or down) by what the legs gained
    const float up = R[AJ_FOOT_L].y - J[AJ_FOOT_L].y;
    for (glm::vec3& p : J) p.y += up;
    for (int j = 0; j < AJ_COUNT; j++) S.dHead[(size_t)j] = J[(size_t)j] - R[(size_t)j];
    static const int CHILD[AJ_COUNT] = { AJ_PELVIS, AJ_SPINE1, AJ_SPINE2, AJ_SPINE3, AJ_NECK, AJ_UARM_L, AJ_LARM_L, AJ_HAND_L, -1, AJ_UARM_R, AJ_LARM_R,
                                          AJ_HAND_R, -1, AJ_HEAD, -1, AJ_CALF_L, AJ_FOOT_L, AJ_BALL_L, -1, AJ_CALF_R, AJ_FOOT_R, AJ_BALL_R, -1 };
    for (int j = 0; j < AJ_COUNT; j++) S.dTail[(size_t)j] = CHILD[j] >= 0 ? S.dHead[(size_t)CHILD[j]] : S.dHead[(size_t)j];
    S.height = b.height + S.dHead[AJ_HEAD].y + (b.height - R[AJ_HEAD].y) * (S.kHead - 1.0f);
}
// One point (metres, at rest) of any of the avatar's meshes, with its bone weights
inline glm::vec3 avatarMove(const AvatarBase& b, const AvatarShape& S, glm::vec3 p, const uint8_t bone[4], const uint8_t weight[4]) {
    const auto& R = b.rest;
    float w[AJ_COUNT] = {};
    for (int i = 0; i < 4; i++) if (weight[i] && bone[i] < AJ_COUNT) w[bone[i]] += weight[i] / 255.0f;
    glm::vec3 q = p;
    // thicker or thinner arms and legs: away from or toward each limb bone's line, by its share
    for (int j : { AJ_UARM_L, AJ_LARM_L, AJ_UARM_R, AJ_LARM_R, AJ_THIGH_L, AJ_CALF_L, AJ_THIGH_R, AJ_CALF_R }) {
        if (w[j] <= 0.0f) continue;
        glm::vec3 a = R[(size_t)j], ab = b.tail[(size_t)j] - a;
        float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-8f), 0.0f, 1.0f);
        float k = (j == AJ_UARM_L || j == AJ_LARM_L || j == AJ_UARM_R || j == AJ_LARM_R) ? S.kArm : S.kLeg;
        q += (p - (a + ab * t)) * ((k - 1.0f) * w[j]);
    }
    // the waist: narrower or wider, most at the waist, less toward the chest
    const float wT = std::min(1.0f, w[AJ_PELVIS] + w[AJ_SPINE1] + w[AJ_SPINE2] + w[AJ_SPINE3]);
    const float waistY = R[AJ_SPINE1].y, shY = R[AJ_UARM_L].y, cz = R[AJ_SPINE2].z;
    if (wT > 0.0f && S.kWaist != 1.0f) {
        float fade = std::clamp(1.0f - (p.y - waistY) / std::max(shY - waistY, 0.05f) * 0.65f, 0.35f, 1.0f);
        if (p.y < waistY) fade = std::clamp(1.0f - (waistY - p.y) / 0.12f, 0.0f, 1.0f);   // (fading out to the hips)
        q.x *= 1.0f + (S.kWaist - 1.0f) * wT * fade;
        q.z = cz + (q.z - cz) * (1.0f + (S.kWaist - 1.0f) * 0.6f * wT * fade);
    }
    // the hips: wider round the hip joints' height
    if (S.kHip != 1.0f) {
        const float hipY = R[AJ_THIGH_L].y, wh = std::min(1.0f, w[AJ_PELVIS] + w[AJ_THIGH_L] + w[AJ_THIGH_R] + w[AJ_SPINE1] * 0.5f);
        float g = std::exp(-((p.y - hipY) * (p.y - hipY)) / (0.11f * 0.11f));
        q.x *= 1.0f + (S.kHip - 1.0f) * 0.8f * g * wh;
    }
    // the chest: a bigger or smaller ribcage (every base), widest round the middle of the chest, fading to the waist and neck
    if (S.kChest != 1.0f) {
        const float wr = std::min(1.0f, w[AJ_SPINE2] + w[AJ_SPINE3] + w[AJ_CLAV_L] + w[AJ_CLAV_R] + w[AJ_SPINE1] * 0.4f);
        const float cy = (R[AJ_SPINE3].y + R[AJ_SPINE2].y) * 0.5f, ax = R[AJ_SPINE3].z;
        float g = std::exp(-((p.y - cy) * (p.y - cy)) / (0.13f * 0.13f)) * wr;
        q.x *= 1.0f + (S.kChest - 1.0f) * g;
        q.z = ax + (q.z - ax) * (1.0f + (S.kChest - 1.0f) * g);
    }
    // the bust (the women): fuller or flatter, round each side's front point
    if (S.kBust != 1.0f) {
        const float wc = std::min(1.0f, w[AJ_SPINE2] + w[AJ_SPINE3] + w[AJ_CLAV_L] + w[AJ_CLAV_R] + w[AJ_SPINE1] * 0.5f);
        for (const glm::vec3& ap : b.apex) {
            if (ap == glm::vec3(0.0f)) continue;
            glm::vec3 d = p - ap; float g = std::exp(-glm::dot(d, d) / (0.075f * 0.075f));
            if (p.z < ap.z - 0.09f) g = 0.0f;                       // (the front of the chest only)
            glm::vec3 c = ap - glm::vec3(0, 0.01f, 0.06f);
            q += (p - c) * ((S.kBust - 1.0f) * g * wc);
        }
    }
    // the buttocks: fuller or flatter, round each side's backmost point
    if (S.kButt != 1.0f) {
        const float wb = std::min(1.0f, w[AJ_PELVIS] + w[AJ_THIGH_L] + w[AJ_THIGH_R] + w[AJ_SPINE1] * 0.5f);
        for (const glm::vec3& ap : b.rear) {
            if (ap == glm::vec3(0.0f)) continue;
            glm::vec3 d = p - ap; d.y *= 0.85f; float g = std::exp(-glm::dot(d, d) / (0.085f * 0.085f));
            if (p.z > ap.z + 0.10f) g = 0.0f;                       // (the back only)
            glm::vec3 c = ap + glm::vec3(0, 0.0f, 0.07f);
            q += (p - c) * ((S.kButt - 1.0f) * g * wb);
        }
    }
    // the head: bigger or smaller round its joint (the face, the hair and the cap with it)
    if (S.kHead != 1.0f) {
        float wh = std::min(1.0f, w[AJ_HEAD] + w[AJ_NECK] * 0.3f);
        q = R[AJ_HEAD] + (q - R[AJ_HEAD]) * (1.0f + (S.kHead - 1.0f) * wh);
    }
    // the lengths and widths: each point moves as its bones' joints did, along the bone by how far down it it is
    glm::vec3 d(0.0f);
    for (int j = 0; j < AJ_COUNT; j++) {
        if (w[j] <= 0.0f) continue;
        glm::vec3 a = R[(size_t)j], ab = b.tail[(size_t)j] - a;
        float t = glm::dot(ab, ab) > 1e-8f ? std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
        d += (S.dHead[(size_t)j] * (1.0f - t) + S.dTail[(size_t)j] * t) * w[j];
    }
    return q + d;
}

// ── The body sized to the avatar ──────────────────────────
// The 15-bone skeleton on the base's own joints, scaled to the
// look's height: arms and legs straight down with the base's
// limb lengths (the animator's rest), the rest where the base
// has them. lift: inches the whole body stands higher (on soles).
inline void avatarFitModel(const AvatarBase& b, const AvatarShape& S, CharacterModel& m, float lift) {
    const float H = m.heightIn, k = H / std::max(S.height, 0.5f);   // inches a metre
    auto J = [&](int j) { return S.rest[(size_t)j] * k; };
    const float thighL = glm::length(J(AJ_CALF_L) - J(AJ_THIGH_L)), shinL = glm::length(J(AJ_FOOT_L) - J(AJ_CALF_L));
    const float footY = J(AJ_FOOT_L).y + lift;
    const float hipUp = J(AJ_THIGH_L).y - J(AJ_PELVIS).y;
    const float rootY = footY + shinL + thighL - hipUp;
    glm::vec3 pel = J(AJ_PELVIS);
    m.bones[B_ROOT]  = { -1, { pel.x, rootY, pel.z } };
    m.bones[B_SPINE] = { B_ROOT, J(AJ_SPINE1) - J(AJ_PELVIS) };
    m.bones[B_HEAD]  = { B_SPINE, J(AJ_HEAD) - J(AJ_SPINE1) };
    for (int sx : { -1, 1 }) {
        bool L = sx > 0;
        int ua = L ? AJ_UARM_L : AJ_UARM_R, la = L ? AJ_LARM_L : AJ_LARM_R, ha = L ? AJ_HAND_L : AJ_HAND_R;
        int th = L ? AJ_THIGH_L : AJ_THIGH_R;
        m.bones[L ? B_SHOULDER_L : B_SHOULDER_R] = { B_SPINE, J(ua) - J(AJ_SPINE1) };
        m.bones[L ? B_ELBOW_L : B_ELBOW_R]       = { L ? B_SHOULDER_L : B_SHOULDER_R, { 0, -glm::length(J(la) - J(ua)), 0 } };
        m.bones[L ? B_WRIST_L : B_WRIST_R]       = { L ? B_ELBOW_L : B_ELBOW_R, { 0, -glm::length(J(ha) - J(la)), 0 } };
        m.bones[L ? B_HIP_L : B_HIP_R]           = { B_ROOT, J(th) - J(AJ_PELVIS) };
        m.bones[L ? B_KNEE_L : B_KNEE_R]         = { L ? B_HIP_L : B_HIP_R, { 0, -thighL, 0 } };
        m.bones[L ? B_ANKLE_L : B_ANKLE_R]       = { L ? B_KNEE_L : B_KNEE_R, { 0, -shinL, 0 } };
    }
    m.rootHeight = rootY; m.footHeight = footY; m.thighLen = thighL; m.shinLen = shinL;
    m.avatarK = k; m.avatarLift = lift;
    for (auto& p : m.parts) p.clear();   // (nothing of the built body is drawn)
}

// ── The avatar's 23 bones from the body's 15 ──────────────
// W: the body's world bone matrices (CharacterAnimator's
// worldBoneMatrices, or the ragdoll's). out: per avatar joint,
// rest (metres, model space) → posed, in the world.
inline void avatarSkin(const AvatarShape& S, const CharacterModel& m, const std::array<glm::mat4, BONE_COUNT>& W,
                       std::array<glm::mat4, AJ_COUNT>& out) {
    const float k = m.avatarK;
    auto J = [&](int j) { return S.rest[(size_t)j] * k; };
    const float s = glm::length(glm::vec3(W[B_ROOT][0]));
    auto rot = [&](int bone) { return glm::normalize(glm::quat_cast(glm::mat3(W[(size_t)bone]) / std::max(s, 1e-6f))); };
    auto pos = [&](int bone) { return glm::vec3(W[(size_t)bone][3]); };
    // the base's A-pose lined up on the body's rest (arms and legs straight down)
    auto align = [&](int from, int to) {
        glm::vec3 d = glm::normalize(J(to) - J(from)), down(0, -1, 0);
        float c = glm::dot(d, down);
        if (c > 0.9999f) return glm::quat(1, 0, 0, 0);
        glm::vec3 ax = glm::cross(d, down);
        if (glm::length(ax) < 1e-6f) ax = glm::vec3(0, 0, 1);
        return glm::angleAxis(std::acos(std::clamp(c, -1.0f, 1.0f)), glm::normalize(ax));
    };
    std::array<glm::quat, AJ_COUNT> R; std::array<glm::vec3, AJ_COUNT> P;
    const glm::quat qr = rot(B_ROOT), qs = rot(B_SPINE), qh = rot(B_HEAD);
    R[AJ_ROOT] = qr; R[AJ_PELVIS] = qr;
    R[AJ_SPINE1] = glm::slerp(qr, qs, 0.35f); R[AJ_SPINE2] = glm::slerp(qr, qs, 0.7f); R[AJ_SPINE3] = qs;
    R[AJ_NECK] = glm::slerp(qs, qh, 0.5f); R[AJ_HEAD] = qh;
    P[AJ_ROOT] = pos(B_ROOT); P[AJ_PELVIS] = pos(B_ROOT); P[AJ_SPINE1] = pos(B_SPINE); P[AJ_HEAD] = pos(B_HEAD);
    auto chain = [&](int j, int from) { P[(size_t)j] = P[(size_t)from] + s * (R[(size_t)from] * (J(j) - J(from))); };
    chain(AJ_SPINE2, AJ_SPINE1); chain(AJ_SPINE3, AJ_SPINE2); chain(AJ_NECK, AJ_SPINE3);
    for (int sx : { -1, 1 }) {
        bool L = sx > 0;
        int cl = L ? AJ_CLAV_L : AJ_CLAV_R, ua = L ? AJ_UARM_L : AJ_UARM_R, la = L ? AJ_LARM_L : AJ_LARM_R, ha = L ? AJ_HAND_L : AJ_HAND_R;
        int th = L ? AJ_THIGH_L : AJ_THIGH_R, ca = L ? AJ_CALF_L : AJ_CALF_R, fo = L ? AJ_FOOT_L : AJ_FOOT_R, ba = L ? AJ_BALL_L : AJ_BALL_R;
        R[(size_t)cl] = qs; chain(cl, AJ_SPINE3);
        const glm::quat aUa = align(ua, la), aLa = align(la, ha), aTh = align(th, ca), aCa = align(ca, fo);
        R[(size_t)ua] = rot(L ? B_SHOULDER_L : B_SHOULDER_R) * aUa; P[(size_t)ua] = pos(L ? B_SHOULDER_L : B_SHOULDER_R);
        R[(size_t)la] = rot(L ? B_ELBOW_L : B_ELBOW_R) * aLa;       P[(size_t)la] = pos(L ? B_ELBOW_L : B_ELBOW_R);
        R[(size_t)ha] = rot(L ? B_WRIST_L : B_WRIST_R) * aLa;       P[(size_t)ha] = pos(L ? B_WRIST_L : B_WRIST_R);
        R[(size_t)th] = rot(L ? B_HIP_L : B_HIP_R) * aTh;           P[(size_t)th] = pos(L ? B_HIP_L : B_HIP_R);
        R[(size_t)ca] = rot(L ? B_KNEE_L : B_KNEE_R) * aCa;         P[(size_t)ca] = pos(L ? B_KNEE_L : B_KNEE_R);
        R[(size_t)fo] = rot(L ? B_ANKLE_L : B_ANKLE_R) * aCa;       P[(size_t)fo] = pos(L ? B_ANKLE_L : B_ANKLE_R);
        R[(size_t)ba] = R[(size_t)fo]; chain(ba, fo);
    }
    for (int j = 0; j < AJ_COUNT; j++) {
        glm::mat4 M = glm::translate(glm::mat4(1.0f), P[(size_t)j]) * glm::mat4_cast(R[(size_t)j]);
        M = glm::scale(M, glm::vec3(s * k));                       // (metres at rest → inches → the world)
        out[(size_t)j] = glm::translate(M, -S.rest[(size_t)j]);
    }
}
