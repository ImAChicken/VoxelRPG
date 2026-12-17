#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <array>
#include <map>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>
#include "../character/CharacterAnimator.h"
#include "../character/HeldItemModel.h"
#include "../character/FaceComposer.h"
#include "../character/MonsterModel.h"
#include "../character/AvatarPieces.h"

// ══════════════════════════════════════════════════════════
// Character — one human's look, meshes, face and animation
// ══════════════════════════════════════════════════════════
// Owns the GPU copy of a CharacterModel and its painted face.
// setAppearance() rebuilds both when the look changes.
// Upload a part mesh into a VAO (positions, normals, colours,
// part id), creating the buffers the first time
inline void uploadPartMesh(const std::vector<PartVertex>& v, GLuint& vao, GLuint& vbo) {
    if (!vao) { glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); }
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(PartVertex)), v.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(PartVertex), (void*)offsetof(PartVertex, x));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, sizeof(PartVertex), (void*)offsetof(PartVertex, nx));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(2, 3, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(PartVertex), (void*)offsetof(PartVertex, r));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(3, 1, GL_UNSIGNED_BYTE, GL_FALSE, sizeof(PartVertex), (void*)offsetof(PartVertex, a));
    glEnableVertexAttribArray(3);
    glBindVertexArray(0);
}

class Character {
public:
    Character() = default;
    ~Character() { release(); }
    Character(const Character&) = delete;
    Character& operator=(const Character&) = delete;

    // Rebuild the body (main thread, GL context current).
    // Does nothing if neither the look nor the hair mesh mode
    // has changed.
    // gear: what it wears (GearLook.h), built onto the body
    void setAppearance(const Appearance& a, HairMesh mode = HairMesh::Shards, bool force = false,
                       const std::vector<GearLook>& gear = {}) {
        if (!force && built && a == look && mode == hairMode && gear == wearing) return;
        look = a;
        hairMode = mode;
        wearing = gear;
        model = CharacterModel::build(a, mode, a.isAvatar() ? nullptr : &wearing);
        avBase = a.isAvatar() ? gAvatars.base(a.avatar) : nullptr;   // (no avatar data: the built body)
        if (avBase) { avatarShape(*avBase, a, avShape); avatarFitModel(*avBase, avShape, model, avatarLift(*avBase, avShape, a, model.heightIn)); }
        upload();
        built = true;
    }

    // ── An avatar (character/Avatar.h) ────────────────────
    // Its meshes on the GPU, each with its texture painted from
    // the look; the face in its blink and mouth shapes.
    const AvatarBase* avBase = nullptr;
    AvatarShape       avShape;   // its proportions (the joints moved; the meshes moved at upload)
    struct AvPart { GLuint vao = 0, vbo = 0, ebo = 0, tex = 0; GLsizei count = 0; bool accessory = false; AvatarPart kind = AvatarPart::Body; };
    std::vector<AvPart> avParts;
    // the hair's swing (character/HairSim.h): stepped by the first draw after animate(), the other draws (normals,
    // edges, a portal's copy) use the same bones; the spheres it keeps out of (shaped, metres, on their joints)
    mutable HairSim hairSim, lockSim, mantleSim;
    mutable float   hairDt = 0.0f;
    std::vector<HairSphere> hairSph;
    GLuint avFace[2 * FaceComposer::MOUTHS] = {};
    bool   isAvatar() const { return avBase != nullptr; }
    GLuint avFaceNow() const { return avFace[(blinking() ? 1 : 0) * FaceComposer::MOUTHS + mouthShape()]; }
    // how high the shoes' soles lift it (inches)
    static float avatarLift(const AvatarBase& b, const AvatarShape& S, const Appearance& a, float heightIn) {
        if (a.avShoes <= 0) return 0.0f;
        const AvatarMesh* m = b.find(AvatarPart::Shoes, avlook::SHOES[a.avShoes]);
        if (!m) return 0.0f;
        float lo = 0.0f;
        for (const AvatarVertex& v : m->v) lo = std::min(lo, avatarMove(b, S, { v.x, v.y, v.z }, v.bone, v.weight).y);
        return -lo * heightIn / std::max(S.height, 0.5f);
    }
    // a mesh's points moved to this look's proportions
    std::vector<AvatarVertex> shaped(const AvatarMesh& m) const {
        std::vector<AvatarVertex> v = m.v;
        for (AvatarVertex& q : v) { glm::vec3 p = avatarMove(*avBase, avShape, { q.x, q.y, q.z }, q.bone, q.weight); q.x = p.x; q.y = p.y; q.z = p.z; }
        return v;
    }

    const Pose& animate(const AnimInput& in, float dt) {
        blinkClock += dt;
        hairDt += dt;                       // (the hair steps when it's next drawn: it needs the world pose)
        animatedOnce = true;
        return animator.update(model, in, dt);
    }
    bool posed() const { return animatedOnce; }
    // the feet on the drawn ground (CharacterAnimator::plantFeet)
    template <class GroundFn>
    void plantFeet(glm::vec3 feet, const GroundFn& g, float dt) { animator.plantFeet(model, feet, g, dt); }

    const Appearance&     appearance() const { return look; }
    const CharacterModel& getModel()   const { return model; }
    const Pose&           pose()       const { return animator.current(); }
    bool                  ready()      const { return built && vao != 0; }
    bool                  animatedOnce = false;
    void                  resetAnimation()   { animator.reset(); }

    // What the right hand holds (character/HeldItemModel.h).
    // Rebuilt only when it, the body or the hair mesh mode
    // changes.
    void setHeldModel(const std::string& which) {
        if (which == heldKind && heldFor == model.heightIn && heldMode == hairMode && heldGen == gHeldModels.generation()) return;
        heldKind = which; heldFor = model.heightIn; heldMode = hairMode; heldGen = gHeldModels.generation();
        const HeldModelDef* d = which.empty() ? nullptr : gHeldModels.find(which);
        std::vector<PartVertex> v = d ? d->mesh(model, hairMode) : std::vector<PartVertex>();
        heldCount = (GLsizei)v.size();
        if (heldCount) uploadPartMesh(v, heldVao, heldVbo);
    }
    GLuint  heldVao = 0, heldVbo = 0;
    GLsizei heldCount = 0;
    // The held item's thrust turn for the current pose
    float heldGrow = 1.0f;          // × the held item's length (AttackState::grow: a focused or charged heavy)
    glm::mat4 heldTurn() const {
        const HeldModelDef* d = heldKind.empty() ? nullptr : gHeldModels.find(heldKind);
        return d ? d->turn(model, animator.current().heldTurn) * d->stretch(model, heldGrow) : glm::mat4(1.0f);
    }

    // What the left hand holds (the active off-hand slot): the
    // same models, mirrored onto the left wrist
    void setOffhandModel(const std::string& which) {
        if (which == offKind && offFor == model.heightIn && offMode == hairMode && offGen == gHeldModels.generation()) return;
        offKind = which; offFor = model.heightIn; offMode = hairMode; offGen = gHeldModels.generation();
        const HeldModelDef* d = which.empty() ? nullptr : gHeldModels.find(which);
        std::vector<PartVertex> v = d ? d->mesh(model, hairMode) : std::vector<PartVertex>();
        for (PartVertex& p : v) { p.x = -p.x; p.nx = (int8_t)-p.nx; }
        for (size_t i = 0; i + 2 < v.size(); i += 3) std::swap(v[i + 1], v[i + 2]);   // keep the winding
        offCount = (GLsizei)v.size();
        if (offCount) uploadPartMesh(v, offVao, offVbo);
    }
    GLuint  offVao = 0, offVbo = 0;
    GLsizei offCount = 0;

    // A skeleton from outside the animation (the ragdoll), in
    // world voxels; drawn instead of the animated pose until
    // cleared. The animation keeps running underneath.
    void setWorldPose(const std::array<glm::mat4, BONE_COUNT>& m) { worldMats = m; useWorld = true; }
    void clearWorldPose()                                          { useWorld = false; }
    bool hasWorldPose() const                                      { return useWorld; }
    const std::array<glm::mat4, BONE_COUNT>& worldPose() const     { return worldMats; }

    // Eyes close for a moment every few seconds
    bool blinking() const { return std::fmod(blinkClock, 3.6f) < 0.13f; }

    // ── Used by CharacterRenderer ─────────────────────────
    GLuint vao = 0, vbo = 0;
    // the painted face: eyes open / blinking × mouth shut … wide
    // (FaceComposer::MOUTHS), [blink * MOUTHS + mouth]
    GLuint faceTex[2 * FaceComposer::MOUTHS] = {};
    // How open the mouth is (0 .. 1), set each frame while it talks
    // (audio: AudioEngine::mouthOf)
    void setTalk(float open) { talkOpen = open; }
    int mouthShape() const { return talkOpen < 0.18f ? 0 : talkOpen < 0.55f ? 1 : 2; }
    GLuint faceNow() const { return faceTex[(blinking() ? 1 : 0) * FaceComposer::MOUTHS + mouthShape()]; }
    std::array<GLint, BONE_COUNT>   first{};
    std::array<GLsizei, BONE_COUNT> count{};

private:
    Appearance        look;
    std::vector<GearLook> wearing;
    HairMesh          hairMode = HairMesh::Shards;
    CharacterModel    model;
    CharacterAnimator animator;
    bool              built = false;
    float             blinkClock = 0.0f;
    float             talkOpen = 0.0f;
    std::array<glm::mat4, BONE_COUNT> worldMats{};
    bool              useWorld = false;
    std::string       heldKind;
    uint32_t          heldGen = 0;
    float             heldFor = 0.0f;
    HairMesh          heldMode = HairMesh::Shards;
    std::string       offKind;
    uint32_t          offGen = 0;
    float             offFor = 0.0f;
    HairMesh          offMode = HairMesh::Shards;

    static GLuint avTexture(GLuint t, int w, int h, const uint8_t* px) {
        if (!t) glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);   // (the pixel look)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        return t;
    }
    void releaseAvatar() {
        for (AvPart& p : avParts) {
            if (p.ebo) glDeleteBuffers(1, &p.ebo);
            if (p.vbo) glDeleteBuffers(1, &p.vbo);
            if (p.vao) glDeleteVertexArrays(1, &p.vao);
            if (p.tex && p.kind != AvatarPart::Face) glDeleteTextures(1, &p.tex);
        }
        avParts.clear();
        if (avFace[0]) glDeleteTextures(2 * FaceComposer::MOUTHS, avFace);
        for (GLuint& t : avFace) t = 0;
    }
    void uploadAvatar() {
        releaseAvatar();
        if (!avBase) return;
        const AvatarBase& B = *avBase;
        const float k = model.avatarK;
        auto add = [&](const AvatarMesh& m, GLuint tex, std::vector<AvatarVertex> v, std::vector<uint32_t> idx) {
            if (idx.empty()) return;
            AvPart p; p.kind = m.kind; p.tex = tex;
            glGenVertexArrays(1, &p.vao); glGenBuffers(1, &p.vbo); glGenBuffers(1, &p.ebo);
            glBindVertexArray(p.vao);
            glBindBuffer(GL_ARRAY_BUFFER, p.vbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(AvatarVertex)), v.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, p.ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
            const GLsizei st = sizeof(AvatarVertex);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, st, (void*)offsetof(AvatarVertex, x));
            glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, st, (void*)offsetof(AvatarVertex, nx));
            glVertexAttribPointer(2, 2, GL_UNSIGNED_SHORT, GL_TRUE, st, (void*)offsetof(AvatarVertex, u));
            glVertexAttribIPointer(3, 4, GL_UNSIGNED_BYTE, st, (void*)offsetof(AvatarVertex, bone));
            glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(AvatarVertex, weight));
            for (int i = 0; i < 5; i++) glEnableVertexAttribArray(i);
            glBindVertexArray(0);
            p.count = (GLsizei)idx.size();
            avParts.push_back(p);
        };
        std::vector<uint8_t> px;
        // the body: painted; where a tight piece covers it, not drawn; in shoes, the feet tucked a little inside them
        if (const AvatarMesh* m = B.find(AvatarPart::Body, "")) {
            gAvatars.bodyTexture(B, look, px);
            GLuint t = avTexture(0, 256, 256, px.data());
            const uint8_t hideBit = (uint8_t)((look.avBottom == 1 ? 1 : look.avBottom == 2 ? 2 : 0) | avlook::TOP_HIDE[std::clamp(look.avTop, 0, 3)]);
            std::vector<uint32_t> idx, right;
            for (size_t i = 0; i + 2 < m->idx.size(); i += 3) {
                const AvatarVertex *a = &m->v[m->idx[i]], *b = &m->v[m->idx[i + 1]], *c = &m->v[m->idx[i + 2]];
                if ((a->hide & hideBit) && (b->hide & hideBit) && (c->hide & hideBit)) continue;
                // Select by rest position, independent of the UV islands or the pose.
                auto& side = look.style.rightLeg && a->x+b->x+c->x < 0 ? right : idx;
                side.insert(side.end(), { m->idx[i], m->idx[i + 1], m->idx[i + 2] });
            }
            std::vector<AvatarVertex> v = shaped(*m);
            if (look.avShoes > 0) {
                static const float TOP[5] = { 0, 0.10f, 0.25f, 0.10f, 0.14f };   // (the builder's: how far up the shoe comes)
                const float top = TOP[look.avShoes] * B.shoeK;
                std::map<int, glm::vec3> bins;   // (side, 1 cm of height) → x, z sums and a count
                auto key = [&](const AvatarVertex& q) { return (q.x > 0 ? 1000 : 0) + (int)std::floor(q.y / 0.01f); };
                for (const AvatarVertex& q : v) if (q.y <= top) { glm::vec3& s = bins[key(q)]; s += glm::vec3(q.x, q.z, 1.0f); }
                for (AvatarVertex& q : v) if (q.y <= top) {
                    glm::vec3 s = bins[key(q)]; float cx = s.x / s.z, cz = s.y / s.z;
                    float f = q.y < 0.09f ? 0.86f : 0.86f + 0.08f * std::min(1.0f, (q.y - 0.09f) / 0.06f);
                    q.x = cx + (q.x - cx) * f; q.z = cz + (q.z - cz) * f;
                }
            }
            if (!right.empty()) {
                Appearance other=look;
                other.avLegs=look.style.rightLeg-1;
                other.legColor=look.style.rightLegColour;
                gAvatars.bodyTexture(B,other,px);
                add(*m,avTexture(0,256,256,px.data()),v,std::move(right));
            }
            add(*m, t, std::move(v), std::move(idx));
        }
        if (const AvatarMesh* m = B.find(AvatarPart::Face, "")) {
            for (int f = 0; f < 2 * FaceComposer::MOUTHS; f++) {
                gAvatars.faceTexture(B, look, f / FaceComposer::MOUTHS == 1, f % FaceComposer::MOUTHS, px);
                avFace[f] = avTexture(0, AvatarLibrary::FR, AvatarLibrary::FR, px.data());
            }
            add(*m, avFace[0], shaped(*m), m->idx);
        }
        auto withTex = [&](const AvatarMesh* m, const AvatarImage& im) {
            if (!m || !im.ok()) return;
            add(*m, avTexture(0, im.w, im.h, im.px.data()), shaped(*m), m->idx);
        };
        AvatarImage im;
        const AvatarMesh* cap = B.find(AvatarPart::Cap, "");
        if (cap) { gAvatars.hairTexture(B, cap->name, look.hair, im); withTex(cap, im); }
        if (!gAvatars.hairIds.empty()) {
            const std::string& h = gAvatars.hairIds[(size_t)std::clamp(look.avHair, 0, (int)gAvatars.hairIds.size() - 1)];
            hairSim.clear(); hairSph.clear();
            if (const AvatarMesh* m = B.find(AvatarPart::Hair, h)) {
                gAvatars.hairTexture(B, h, look.hair, im);
                auto rig = B.hairRigs.find(h);
                if (im.ok()) {
                    auto v = shaped(*m);
                    if (rig != B.hairRigs.end()) {   // hair that swings: its points on the hair's bones (after the 23 joints), its chains shaped too
                        for (size_t i = 0; i < v.size(); i++)
                            for (int j = 0; j < 4; j++) {
                                uint8_t b = rig->second.pts[i][(size_t)j];
                                v[i].bone[j] = (uint8_t)(b == 0 ? AJ_HEAD : AJ_COUNT + b - 1); v[i].weight[j] = rig->second.pts[i][(size_t)j + 4];
                            }
                        const uint8_t hb[4] = { (uint8_t)AJ_HEAD, 0, 0, 0 }, hw[4] = { 255, 0, 0, 0 };
                        std::vector<std::vector<glm::vec3>> chains = rig->second.chains;
                        for (auto& c : chains) for (glm::vec3& p : c) p = avatarMove(B, avShape, p, hb, hw);
                        hairSim.setup(chains, rig->second.links);
                        for (const HairSphere& s : B.hairSpheres) {
                            const uint8_t sb[4] = { (uint8_t)s.joint, 0, 0, 0 };
                            hairSph.push_back({ s.joint, avatarMove(B, avShape, s.c, sb, hw), s.r });
                        }
                    }
                    // Classify in the bind pose, so the colour follows the original hair bones.
                    const auto& style=look.style;
                    auto paint=[&](glm::u8vec3 colour,std::vector<uint32_t> ids) {
                        if (ids.empty()) return;
                        gAvatars.hairTexture(B,h,colour,im);
                        if (style.shine) {
                            auto& keys=B.hairKeys.at(h).px;
                            for (size_t i=0;i<keys.size();i+=4) if (keys[i]==2)
                                for (int c=0;c<3;c++) im.px[i+c]=style.second[c];
                        }
                        add(*m,avTexture(0,im.w,im.h,im.px.data()),v,std::move(ids));
                    };
                    if (!style.dye) paint(look.hair,m->idx);
                    else {
                        std::vector<uint32_t> primary,accent;
                        float low=B.height, high=0;
                        for (auto& q:m->v) { low=std::min(low,q.y); high=std::max(high,q.y); }
                        for (size_t i=0;i+2<m->idx.size();i+=3) {
                            glm::vec3 p(0);
                            for (int k=0;k<3;k++) {
                                auto& q=m->v[m->idx[i+k]];
                                p+=glm::vec3(q.x,q.y,q.z)/3.0f;
                            }
                            float height=(p.y-low)/std::max(0.001f,high-low);
                            bool dyed=style.dye==1 ? p.x>0 : style.dye==2 ? height<0.32f :
                                      style.dye==3 ? height>0.78f : style.dye==4 ? p.z>B.rest[AJ_HEAD].z+0.045f :
                                      (int)std::floor(std::abs(p.x)*55)%3==1;
                            auto& idx=dyed?accent:primary;
                            idx.insert(idx.end(),m->idx.begin()+i,m->idx.begin()+i+3);
                        }
                        paint(look.hair,std::move(primary)); paint(style.accent,std::move(accent));
                    }
                }
            }
        }
        if (look.avShoes > 0) {
            const char* n = avlook::SHOES[look.avShoes];
            auto it = gAvatars.shoes.find(n);
            if (it != gAvatars.shoes.end()) withTex(B.find(AvatarPart::Shoes, n), it->second);
        }
        // a top: drawn over the rest; the shorts or skirt under it lose what it covers (their waistband stays inside)
        const uint8_t topBit = avlook::TOP_HIDE[std::clamp(look.avTop, 0, 3)];
        if (look.avBottom > 0) {
            const char* n = avlook::BOTTOMS[look.avBottom]; gAvatars.wearTexture(n, look.avBottomCol, im, (look.style.fabric & 2) ? &look.style : nullptr);
            if (const AvatarMesh* m = B.find(AvatarPart::Wear, n); m && im.ok()) {
                std::vector<uint32_t> idx;
                for (size_t i = 0; i + 2 < m->idx.size(); i += 3) {
                    if (topBit && (m->v[m->idx[i]].hide & topBit) && (m->v[m->idx[i + 1]].hide & topBit) && (m->v[m->idx[i + 2]].hide & topBit)) continue;
                    idx.insert(idx.end(), { m->idx[i], m->idx[i + 1], m->idx[i + 2] });
                }
                add(*m, avTexture(0, im.w, im.h, im.px.data()), shaped(*m), std::move(idx));
            }
        }
        if (look.avTop > 0) { const char* n = avlook::TOPS[look.avTop]; gAvatars.wearTexture(n, look.avTopCol, im, (look.style.fabric & 1) ? &look.style : nullptr); withTex(B.find(AvatarPart::Wear, n), im); }
        if (look.avWarmers > 0) { gAvatars.wearTexture("Legwarmers", look.avWarmersCol, im); withTex(B.find(AvatarPart::Wear, "Legwarmers"), im); }
        AvatarPieces pieces(B,avShape,look);
        lockSim.setup(pieces.locks);
        lockSim.gravity=1.5f;
        lockSim.maxBend=0.22f;
        mantleSim.setup(pieces.tails,{{0,1}});
        mantleSim.gravity=3.5f;
        mantleSim.maxBend=0.36f;
        if (!pieces.mesh.idx.empty()) {
            const auto& pal=pieces.palette;
            add(pieces.mesh,avTexture(0,pal.w,1,pal.px.data()),std::move(pieces.mesh.v),std::move(pieces.mesh.idx));
            avParts.back().accessory=true;
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        (void)k;
    }

    void upload() {
        uploadAvatar();
        std::vector<PartVertex> all;
        for (int b = 0; b < BONE_COUNT; b++) {
            first[b] = (GLint)all.size();
            count[b] = (GLsizei)model.parts[b].size();
            all.insert(all.end(), model.parts[b].begin(), model.parts[b].end());
        }
        uploadPartMesh(all, vao, vbo);

        // the painted face, open and blinking, each with its mouth shapes
        std::vector<uint8_t> px;
        for (int k = 0; k < 2 * FaceComposer::MOUTHS; k++) {
            gFaces.compose(look, k / FaceComposer::MOUTHS == 1, px, k % FaceComposer::MOUTHS);
            if (!faceTex[k]) glGenTextures(1, &faceTex[k]);
            glBindTexture(GL_TEXTURE_2D, faceTex[k]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);   // soft low-res paint
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, FaceComposer::R, FaceComposer::R, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    void release() {
        if (vbo) glDeleteBuffers(1, &vbo);
        if (vao) glDeleteVertexArrays(1, &vao);
        if (heldVbo) glDeleteBuffers(1, &heldVbo);
        if (heldVao) glDeleteVertexArrays(1, &heldVao);
        if (offVbo) glDeleteBuffers(1, &offVbo);
        if (offVao) glDeleteVertexArrays(1, &offVao);
        if (faceTex[0]) glDeleteTextures(2 * FaceComposer::MOUTHS, faceTex);
        releaseAvatar();
        vao = vbo = heldVao = heldVbo = offVao = offVbo = 0;
        heldCount = offCount = 0; heldKind.clear(); offKind.clear();
        for (GLuint& t : faceTex) t = 0;
    }
};

// How the toon edge lines are drawn (Settings)
struct EdgeStyle {
    int mode  = 1;     // 0 off, 1 lines, 2 lines + colour echo
    int color = 0;     // 0 solid black, 1 tinted by the surface
};

// ══════════════════════════════════════════════════════════
// CharacterRenderer — draws Characters
// ══════════════════════════════════════════════════════════
//   colour pass   faceted body with toon bands (a few hard
//                 light steps), then the face card
//   edge pass     the characters again into an off-screen
//                 buffer of normals and depth; a full-screen
//                 pass draws lines where depth or surface
//                 direction jumps, and around silhouettes.
//                 The lines carry the character's depth, so
//                 walls in front of a character hide them.
//                 Each character can also carry a glow
//                 (render/OutlineFx.h: hurt, charging …): its
//                 colour goes into its lines, a soft halo around
//                 it and both tones of the echo.
class CharacterRenderer {
public:
    // How the next characters drawn are lit (set per character
    // from the baked light where it stands; the creator's
    // preview uses the defaults)
    glm::vec3 lightDir  = glm::normalize(glm::vec3(0.33f, 0.74f, 0.58f));
    glm::vec3 skyTint   = glm::vec3(1.0f);
    glm::vec3 blockTint = glm::vec3(0.0f);
    // At a portal (world/PortalLinks.h; main.cpp's portal bodies), for
    // the next draws until reset:
    //   xform   moves the whole body (a copy of one going through,
    //           drawn where it comes out)
    //   clip    a plane (n, d): only what's in front (n·p + d ≥ 0) is
    //           drawn; (0,0,0,1) keeps everything
    glm::mat4 xform = glm::mat4(1.0f);
    glm::vec4 clip  = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    bool paintedAvatars = true;
    int       runeGlow = 1;   // Settings > Rune glow (rune_glow): 0 plain, 1 the monsters' runes and casting eyes glow (main.cpp sets it)
    void resetPortal() { xform = glm::mat4(1.0f); clip = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f); }
    bool init() {
        body = link(R"(#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
uniform mat4 uViewProj; uniform mat4 uModel; uniform vec3 uCamPos; uniform vec4 uClip;
// the whole body in one draw: its bones' matrices, and where each
// bone's vertices start (they're one after another, in bone order)
uniform int uSkinned; uniform mat4 uBones[15]; uniform int uFirst[15];
out vec3 vColor; out vec3 vNormal; out float vDist;
mat4 modelOf() {
    if (uSkinned == 0) return uModel;
    int b = 0;
    for (int i = 1; i < 15; i++) if (gl_VertexID >= uFirst[i]) b = i;
    return uBones[b];
}
void main() {
    mat4 M = modelOf();
    vec4 world = M * vec4(aPos, 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    vNormal = mat3(M) * aNormal;
    vColor = aColor; vDist = length(world.xyz - uCamPos);
    gl_Position = uViewProj * world;
})", R"(#version 460 core
in vec3 vColor; in vec3 vNormal; in float vDist;
uniform vec3 uFogColor; uniform float uFogDensity;
uniform vec3 uLightDir;     // toward the sun or moon
uniform vec3 uSkyTint;      // sky light reaching the character (baked light × sun/moon)
uniform vec3 uBlockTint;    // glowing blocks' light reaching it
out vec4 outColor;
void main() {
    // toon: a soft sky/ground fill plus the sun or moon in three
    // hard steps, gentle for a muted look; nearby lamps add their colour
    vec3 n = normalize(vNormal);
    float d = max(dot(n, uLightDir), 0.0);
    float ramp = d < 0.25 ? 0.49 : (d < 0.5 ? 0.76 : 1.0);
    vec3 fill = mix(vec3(0.80, 0.75, 0.93), vec3(1.0), n.y * 0.5 + 0.5);
    vec3 c = vColor * (uSkyTint * fill * (0.55 + 0.45 * ramp) + uBlockTint);
    float fog = 1.0 - exp(-vDist * uFogDensity);
    outColor = vec4(mix(c, uFogColor, fog), 1.0);
})");
        face = link(R"(#version 460 core
layout(location = 0) in vec2 aCorner;       // -0.5 .. 0.5
uniform mat4 uViewProj; uniform mat4 uModel; uniform vec3 uCenter; uniform float uSize; uniform vec4 uClip;
out vec2 vUv;
void main() {
    vUv = vec2(aCorner.x + 0.5, 0.5 - aCorner.y);
    vec4 world = uModel * vec4(uCenter + vec3(aCorner * uSize, 0.0), 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    gl_Position = uViewProj * world;
})", R"(#version 460 core
in vec2 vUv; uniform sampler2D uFace; uniform vec3 uTint;
out vec4 outColor;
void main() {
    vec4 c = texture(uFace, vUv);
    if (c.a < 0.35) discard;
    outColor = vec4(c.rgb * uTint, 1.0);
})");
        normals = link(R"(#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in float aPart;
uniform mat4 uViewProj; uniform mat4 uModel; uniform mat4 uView; uniform vec4 uClip;
uniform int uSkinned; uniform mat4 uBones[15]; uniform int uFirst[15];   // (as the body pass)
out vec3 vN; out vec3 vColor; flat out float vPart;
mat4 modelOf() {
    if (uSkinned == 0) return uModel;
    int b = 0;
    for (int i = 1; i < 15; i++) if (gl_VertexID >= uFirst[i]) b = i;
    return uBones[b];
}
void main() {
    mat4 M = modelOf();
    vN = mat3(uView) * (mat3(M) * aNormal);
    vColor = aColor; vPart = aPart;
    vec4 world = M * vec4(aPos, 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    gl_Position = uViewProj * world;
})", R"(#version 460 core
in vec3 vN; in vec3 vColor; flat in float vPart;
uniform vec4 uGlow;                        // the character's outline glow (rgb, a = strength)
layout(location = 0) out vec4 outNormal;
layout(location = 1) out vec4 outAlbedo;   // a = which part (body, hair, hat …)
layout(location = 2) out vec4 outGlow;
void main() { outNormal = vec4(normalize(vN) * 0.5 + 0.5, 1.0); outAlbedo = vec4(vColor, vPart / 255.0); outGlow = uGlow; }
)");
        // ── Monsters (character/MonsterModel.h): a mesh skinned to its own
        // skeleton, up to 4 bones a vertex; the same toon bands, and into
        // the same edge buffer as the characters
        static const char* MON_VS = R"(#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in uvec4 aBone;
layout(location = 4) in vec4 aWeight;
layout(location = 5) in uint aTag;   // 0 the body, 1 an eye, 2 the rune's canvas (tools/import_monster.py --runes)
uniform mat4 uViewProj; uniform mat4 uView; uniform vec3 uCamPos; uniform vec4 uClip;
uniform mat4 uSkin[64];          // per bone: rest → posed, in the world
out vec3 vColor; out vec3 vNormal; out vec3 vViewN; out float vDist; flat out uint vTag;
out vec3 vRest;                  // where it is at rest (model units): the rune's paint is laid on by it
void main() {
    mat4 M = uSkin[aBone.x] * aWeight.x + uSkin[aBone.y] * aWeight.y + uSkin[aBone.z] * aWeight.z + uSkin[aBone.w] * aWeight.w;
    vec4 world = M * vec4(aPos, 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    vNormal = mat3(M) * aNormal;
    vViewN = mat3(uView) * vNormal;
    vColor = aColor; vDist = length(world.xyz - uCamPos); vTag = aTag; vRest = aPos;
    gl_Position = uViewProj * world;
})";
        monBody = link(MON_VS, R"(#version 460 core
in vec3 vColor; in vec3 vNormal; in vec3 vViewN; in float vDist; flat in uint vTag; in vec3 vRest;
uniform vec3 uFogColor; uniform float uFogDensity;
uniform vec3 uLightDir; uniform vec3 uSkyTint; uniform vec3 uBlockTint;
uniform vec4 uFlash;             // rgb, a = how much (a hit's flash)
uniform int  uRune;              // 1: it has a rune, painted on its canvas (0: none)
uniform vec4 uRuneColor;         // its colour; a = how lit the eyes are (0..1, as it casts)
uniform int  uRuneGlow;          // Settings > Rune glow: 0 plain (painted on, lit like the body), 1 glowing
uniform vec3 uRuneAt, uRuneR, uRuneU;   // the glyph's middle at rest, its right and up (unit), model units
uniform float uRuneCell;         // one of its 7 x 7 cells
uniform int  uRuneRows[7];       // the glyph: a row each, top (toward uRuneU) first, bit i = column i from the left
out vec4 outColor;
void main() {
    // the rune, painted on the canvas: which glyph cell this pixel is in, at rest
    bool rune = false;
    if (vTag == 2u && uRune == 1) {
        vec3 p = vRest - uRuneAt;
        float cx = dot(p, uRuneR) / uRuneCell + 3.5, cy = 3.5 - dot(p, uRuneU) / uRuneCell;
        if (cx >= 0.0 && cx < 7.0 && cy >= 0.0 && cy < 7.0) rune = ((uRuneRows[int(cy)] >> int(cx)) & 1) != 0;
    }
    // (the characters' toon light: three hard steps of the sun or moon over a soft fill)
    vec3 n = normalize(vNormal);
    float d = max(dot(n, uLightDir), 0.0);
    float ramp = d < 0.25 ? 0.49 : (d < 0.5 ? 0.76 : 1.0);
    vec3 fill = mix(vec3(0.80, 0.75, 0.93), vec3(1.0), n.y * 0.5 + 0.5);
    vec3 c = vColor * (uSkyTint * fill * (0.55 + 0.45 * ramp) + uBlockTint);
    if (rune) {
        // the rune: its own light, brighter as it casts (plain: paint, lit like the rest)
        vec3 lit = uRuneColor.rgb * (uSkyTint * fill * (0.55 + 0.45 * ramp) + uBlockTint);
        c = uRuneGlow == 1 ? uRuneColor.rgb * (0.8 + 0.6 * uRuneColor.a) : lit;
    } else if (vTag == 1u && uRuneGlow == 1 && uRuneColor.a > 0.0) {
        vec3 lit = uRuneColor.rgb / max(max(uRuneColor.r, uRuneColor.g), max(uRuneColor.b, 1e-3));   // (its hue at full brightness)
        c = mix(c, lit, uRuneColor.a);                                                                // the eyes lit
    }
    c = mix(c, uFlash.rgb, uFlash.a);
    float fog = 1.0 - exp(-vDist * uFogDensity);
    outColor = vec4(mix(c, uFogColor, fog), 1.0);
})");
        monNormals = link(MON_VS, R"(#version 460 core
in vec3 vColor; in vec3 vNormal; in vec3 vViewN; in float vDist;
uniform vec4 uGlow;
layout(location = 0) out vec4 outNormal;
layout(location = 1) out vec4 outAlbedo;
layout(location = 2) out vec4 outGlow;
void main() {
    outNormal = vec4(normalize(vViewN) * 0.5 + 0.5, 1.0); outAlbedo = vec4(vColor, 0.0); outGlow = uGlow; }
)");
        // an avatar (character/Avatar.h): its meshes skinned to its 23 bones, textured, with the same light bands
        static const char* AV_VS = R"(#version 460 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in uvec4 aBone;
layout(location = 4) in vec4 aWeight;
uniform mat4 uViewProj; uniform mat4 uView; uniform vec3 uCamPos; uniform vec4 uClip;
uniform mat4 uSkin[64];          // per bone: rest (metres) → posed, in the world (the 23 joints, then the hair's: AV_SKIN)
out vec3 vNormal; out vec3 vViewN; out vec2 vUv; out float vDist;
void main() {
    mat4 M = uSkin[aBone.x] * aWeight.x + uSkin[aBone.y] * aWeight.y + uSkin[aBone.z] * aWeight.z + uSkin[aBone.w] * aWeight.w;
    vec4 world = M * vec4(aPos, 1.0);
    gl_ClipDistance[0] = dot(vec4(world.xyz, 1.0), uClip);
    vNormal = mat3(M) * aNormal;
    vViewN = mat3(uView) * vNormal;
    vUv = aUv; vDist = length(world.xyz - uCamPos);
    gl_Position = uViewProj * world;
})";
        avBody = link(AV_VS, R"(#version 460 core
in vec3 vNormal; in vec3 vViewN; in vec2 vUv; in float vDist;
uniform sampler2D uTex;
uniform int uPainted;
uniform int uBaked;              // 1: the hair, its light already painted in (lit only by the sky and lamps)
uniform vec3 uFogColor; uniform float uFogDensity;
uniform vec3 uLightDir; uniform vec3 uSkyTint; uniform vec3 uBlockTint;
out vec4 outColor;
void main() {
    vec4 t = texture(uTex, vUv);
    if (t.a < 0.5) discard;
    vec3 n = normalize(vNormal); if (!gl_FrontFacing) n = -n;
    float d = max(dot(n, uLightDir), 0.0);
    float ramp = d < 0.25 ? 0.49 : (d < 0.5 ? 0.76 : 1.0);
    vec3 fill = mix(vec3(0.80, 0.75, 0.93), vec3(1.0), n.y * 0.5 + 0.5);
    vec3 light = uBaked == 1 ? uSkyTint * 0.95 + uBlockTint : uSkyTint * fill * (0.55 + 0.45 * ramp) + uBlockTint;
    // A warm midtone and cool occlusion. The face gets a lighter shadow
    // so pixel lashes and pupils stay distinct in grazing light.
    if (uPainted != 0 && uBaked == 0) {
        vec3 band = d < 0.16 ? vec3(0.63,0.54,0.72) :
                    d < 0.54 ? vec3(0.91,0.79,0.84) : vec3(1.06,1.01,0.98);
        if (uPainted == 2) band = mix(band,vec3(1.04,1.0,0.98),0.56);
        light = band * uSkyTint + uBlockTint;
    }
    vec3 c = t.rgb * light;
    float fog = 1.0 - exp(-vDist * uFogDensity);
    outColor = vec4(mix(c, uFogColor, fog), 1.0);
})");
        avNormals = link(AV_VS, R"(#version 460 core
in vec3 vNormal; in vec3 vViewN; in vec2 vUv; in float vDist;
uniform sampler2D uTex; uniform vec4 uGlow; uniform float uPart;
layout(location = 0) out vec4 outNormal;
layout(location = 1) out vec4 outAlbedo;
layout(location = 2) out vec4 outGlow;
void main() {
    vec4 t = texture(uTex, vUv);
    if (t.a < 0.5) discard;
    vec3 n = normalize(vViewN); if (!gl_FrontFacing) n = -n;
    outNormal = vec4(n * 0.5 + 0.5, 1.0); outAlbedo = vec4(t.rgb, uPart / 255.0); outGlow = uGlow; }
)");
        edges = link(R"(#version 460 core
const vec2 P[3] = vec2[3](vec2(-1,-1), vec2(3,-1), vec2(-1,3));
void main() { gl_Position = vec4(P[gl_VertexID], 0.0, 1.0); }
)", R"(#version 460 core
uniform sampler2D tNormal, tAlbedo, tDepth, tGlow;
uniform vec2 uInvSize; uniform int uMode, uColor; uniform float uThick;
out vec4 outColor;
float sil(vec2 uv) { return texture(tNormal, uv).a; }
void main() {
    vec2 uv = gl_FragCoord.xy * uInvSize;
    vec4 n0 = texture(tNormal, uv);
    float d0 = texture(tDepth, uv).r;
    float edge = 0.0, depth = n0.a > 0.5 ? d0 : 1.0;
    vec4 a0 = texture(tAlbedo, uv);
    vec3 under = a0.rgb;
    vec4 glow = n0.a > 0.5 ? texture(tGlow, uv) : vec4(0.0);   // the glow of the figure this line belongs to
    vec2 o[4] = vec2[4](vec2(1,0), vec2(-1,0), vec2(0,1), vec2(0,-1));
    for (int i = 0; i < 4; i++) {
        vec2 q = uv + o[i] * uInvSize * uThick;
        vec4 n = texture(tNormal, q);
        float d = texture(tDepth, q).r;
        if (n0.a > 0.5 && n.a > 0.5) {
            // depth jump (compare in a roughly linear form) or a sharp crease
            float l0 = 1.0 / (1.0 - d0 + 1e-6), l1 = 1.0 / (1.0 - d + 1e-6);
            float de = abs(l1 - l0) / max(l0, 1e-6);
            float ne = 1.0 - dot(normalize(n0.rgb * 2.0 - 1.0), normalize(n.rgb * 2.0 - 1.0));
            edge = max(edge, max(step(0.045, de), step(0.55, ne)));
            // where hair meets a hat (or the body), always a line
            if (abs(texture(tAlbedo, q).a - a0.a) > 0.002) { edge = 1.0; depth = min(depth, d); }
        } else if (n0.a > 0.5 || n.a > 0.5) {
            edge = 1.0;                                     // silhouette, both sides
            if (n.a > 0.5) {
                depth = min(depth, d); under = texture(tAlbedo, q).rgb;
                vec4 g = texture(tGlow, q);
                if (g.a > glow.a) glow = g;
            }
        }
    }
    vec3 ink = vec3(0.05, 0.04, 0.06);
    vec4 c = vec4(0.0);
    if (edge > 0.5 && (uMode >= 1 || glow.a > 0.02)) {
        vec3 line = uColor == 1 ? mix(under * 0.35, ink, 0.55) : ink;
        // a glowing figure's lines take its colour (they stay ink
        // when lines are off and only the glow shows)
        c = vec4(mix(line, glow.rgb, glow.a), uMode >= 1 ? 1.0 : glow.a);
    }
    if (uMode == 2 && c.a == 0.0 && n0.a < 0.5) {
        // colour echo behind the figure, like a print misregistration;
        // a glowing figure echoes in two tones of its glow
        vec2 qa = uv + vec2(-7.0, 5.0) * uInvSize, qb = uv + vec2(7.0, -3.0) * uInvSize;
        if (sil(qa) > 0.5) {
            vec4 g = texture(tGlow, qa);
            c = vec4(mix(vec3(0.84, 0.64, 0.74), g.rgb, g.a), 0.6 + 0.3 * g.a); depth = texture(tDepth, qa).r;
        } else if (sil(qb) > 0.5) {
            vec4 g = texture(tGlow, qb);
            c = vec4(mix(vec3(0.62, 0.72, 0.84), g.rgb * 0.55, g.a), 0.6 + 0.3 * g.a); depth = texture(tDepth, qb).r;
        }
    }
    if (c.a == 0.0 && n0.a < 0.5) {
        // the halo: a glowing figure within a few pixels
        float best = 0.0; vec3 hc = vec3(0.0); float hd = 1.0;
        for (int r = 1; r <= 2; r++) {
            float rad = uThick * (r == 1 ? 2.5 : 4.5), fall = r == 1 ? 0.7 : 0.35;
            for (int i = 0; i < 8; i++) {
                float an = 0.7854 * float(i) + 0.39 * float(r);
                vec2 q = uv + vec2(cos(an), sin(an)) * rad * uInvSize;
                if (sil(q) < 0.5) continue;
                vec4 g = texture(tGlow, q);
                if (g.a * fall > best) { best = g.a * fall; hc = g.rgb; hd = texture(tDepth, q).r; }
            }
        }
        if (best > 0.01) { c = vec4(hc, best); depth = hd; }
    }
    if (c.a == 0.0) discard;
    gl_FragDepth = depth - 0.00002;
    outColor = c;
})");
        if (!body || !face || !normals || !edges || !monBody || !monNormals) return false;

        // face card corners
        const float q[12] = { -0.5f,-0.5f, 0.5f,-0.5f, 0.5f,0.5f, -0.5f,-0.5f, 0.5f,0.5f, -0.5f,0.5f };
        glGenVertexArrays(1, &quadVao); glGenBuffers(1, &quadVbo);
        glBindVertexArray(quadVao);
        glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(q), q, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        glEnableVertexAttribArray(0);
        glGenVertexArrays(1, &emptyVao);
        glBindVertexArray(0);
        return true;
    }

    void cleanup() {
        for (GLuint p : { body, face, normals, edges, monBody, monNormals, avBody, avNormals }) if (p) glDeleteProgram(p);
        body = face = normals = edges = monBody = monNormals = avBody = avNormals = 0;
        for (auto& [m, g] : monMeshes) { if (g.vbo) glDeleteBuffers(1, &g.vbo); if (g.vao) glDeleteVertexArrays(1, &g.vao); }
        monMeshes.clear();
        if (quadVbo) glDeleteBuffers(1, &quadVbo);
        if (quadVao) glDeleteVertexArrays(1, &quadVao);
        if (emptyVao) glDeleteVertexArrays(1, &emptyVao);
        quadVbo = quadVao = emptyVao = 0;
        freeTargets();
    }

    // Model-to-world for a character standing at 'feet' (world voxels)
    static glm::mat4 rootTransform(const Character& ch, glm::vec3 feet) {
        return characterRoot(ch.getModel(), ch.pose(), feet);
    }

    // Each part's world matrix: the ragdoll's skeleton when the
    // character has one (Character::setWorldPose), otherwise
    // the animation placed at the feet
    static void bodyMatrices(const Character& ch, glm::vec3 feet, std::array<glm::mat4, BONE_COUNT>& out) {
        if (ch.hasWorldPose()) { out = ch.worldPose(); return; }
        worldBoneMatrices(ch.getModel(), ch.pose(), feet, out);
    }

    // Colour pass for one character
    void draw(const Character& ch, const glm::mat4& viewProj, glm::vec3 feet, glm::vec3 camPos,
              glm::vec3 fogColor, float fogDensity) {
        if (!body || !ch.ready()) return;
        std::array<glm::mat4, BONE_COUNT> mats;
        bodyMatrices(ch, feet, mats);
        for (glm::mat4& m : mats) m = xform * m;
        glEnable(GL_CLIP_DISTANCE0);

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
        glUseProgram(body);
        glUniformMatrix4fv(loc(body, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
        glUniform3f(loc(body, "uCamPos"), camPos.x, camPos.y, camPos.z);
        glUniform3f(loc(body, "uFogColor"), fogColor.r, fogColor.g, fogColor.b);
        glUniform1f(loc(body, "uFogDensity"), fogDensity);
        glUniform3f(loc(body, "uLightDir"), lightDir.x, lightDir.y, lightDir.z);
        glUniform3f(loc(body, "uSkyTint"), skyTint.x, skyTint.y, skyTint.z);
        glUniform3f(loc(body, "uBlockTint"), blockTint.x, blockTint.y, blockTint.z);
        glUniform4fv(loc(body, "uClip"), 1, glm::value_ptr(clip));
        GLint lm = loc(body, "uModel");
        glBindVertexArray(ch.vao);
        if (!ch.isAvatar()) drawBones(body, ch, mats, lm);
        else glUniform1i(loc(body, "uSkinned"), 0);   // (the held items below: placed by uModel)
        if (ch.heldCount) {                       // the tool in the right hand
            glBindVertexArray(ch.heldVao);
            glm::mat4 hm = mats[B_WRIST_R] * ch.heldTurn();                 // a thrust turns the item
            glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(hm));
            glDrawArrays(GL_TRIANGLES, 0, ch.heldCount);
            glBindVertexArray(ch.vao);
        }
        if (ch.offCount) {                        // the off-hand item
            glBindVertexArray(ch.offVao);
            glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(mats[B_WRIST_L]));
            glDrawArrays(GL_TRIANGLES, 0, ch.offCount);
            glBindVertexArray(ch.vao);
        }
        if (ch.isAvatar()) {                      // an avatar: its own meshes, no face card
            glUseProgram(avBody);
            glUniformMatrix4fv(loc(avBody, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
            glUniform3f(loc(avBody, "uCamPos"), camPos.x, camPos.y, camPos.z);
            glUniform3f(loc(avBody, "uFogColor"), fogColor.r, fogColor.g, fogColor.b);
            glUniform1f(loc(avBody, "uFogDensity"), fogDensity);
            glUniform3f(loc(avBody, "uLightDir"), lightDir.x, lightDir.y, lightDir.z);
            glUniform3f(loc(avBody, "uSkyTint"), skyTint.x, skyTint.y, skyTint.z);
            glUniform3f(loc(avBody, "uBlockTint"), blockTint.x, blockTint.y, blockTint.z);
            glUniform4fv(loc(avBody, "uClip"), 1, glm::value_ptr(clip));
            drawAvatar(avBody, ch, mats, true);
            glDisable(GL_CLIP_DISTANCE0);
            return;
        }
        // face card on the front of the head
        glDisable(GL_CULL_FACE);
        glUseProgram(face);
        glm::mat4 hm = mats[B_HEAD];
        glUniformMatrix4fv(loc(face, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
        glUniformMatrix4fv(loc(face, "uModel"), 1, GL_FALSE, glm::value_ptr(hm));
        const CharacterModel& m = ch.getModel();
        glUniform3f(loc(face, "uCenter"), m.faceCenter.x, m.faceCenter.y, m.faceCenter.z);
        glUniform1f(loc(face, "uSize"), m.faceSize);
        glUniform4fv(loc(face, "uClip"), 1, glm::value_ptr(clip));
        {
            glm::vec3 t = glm::min(skyTint * 0.9f + blockTint, glm::vec3(1.2f));
            glUniform3f(loc(face, "uTint"), t.x, t.y, t.z);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, ch.faceNow());
        glUniform1i(loc(face, "uFace"), 0);
        glBindVertexArray(quadVao);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindVertexArray(0);
        glDisable(GL_CLIP_DISTANCE0);
    }

    // (xform, clip: as above, for a body at a portal)
    // A monster instead of a character: its model and its bones'
    // skinning matrices in the world (ch null)
    struct Placed {
        const Character* ch; glm::vec3 feet; glm::vec4 glow = glm::vec4(0.0f);
        glm::mat4 xform = glm::mat4(1.0f); glm::vec4 clip = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
        const MonsterModel* mon = nullptr; const std::vector<glm::mat4>* skin = nullptr;
    };

    // Colour pass for a monster: skin = each bone's rest → posed matrix
    // in the world (MonsterModel::skin, then placed); flash: a hit's
    // flash (rgb, a = how much); rune: what's painted on its forehead (a
    // rune caster: npcs.toml body.rune), and how lit its eyes are
    struct MonsterRune {
        const uint8_t* rows = nullptr;                  // the glyph (NpcTypes.h RUNE_GLYPHS): null, none
        glm::vec3 color{ 1.0f }; float eyes = 0.0f;
        glm::vec3 at{ 0.0f }, right{ 1, 0, 0 }, up{ 0, 0, -1 }; float cell = 0.05f;
    };
    void drawMonster(const MonsterModel& m, const std::vector<glm::mat4>& skin, const glm::mat4& viewProj,
                     glm::vec3 camPos, glm::vec3 fogColor, float fogDensity, glm::vec4 flash = glm::vec4(0.0f),
                     const MonsterRune* rune = nullptr) {
        const MonGpu* g = monMesh(m);
        if (!monBody || !g || skin.empty()) return;
        glEnable(GL_CLIP_DISTANCE0);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
        glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
        glUseProgram(monBody);
        glUniformMatrix4fv(loc(monBody, "uViewProj"), 1, GL_FALSE, glm::value_ptr(viewProj));
        glUniform3f(loc(monBody, "uCamPos"), camPos.x, camPos.y, camPos.z);
        glUniform3f(loc(monBody, "uFogColor"), fogColor.r, fogColor.g, fogColor.b);
        glUniform1f(loc(monBody, "uFogDensity"), fogDensity);
        glUniform3f(loc(monBody, "uLightDir"), lightDir.x, lightDir.y, lightDir.z);
        glUniform3f(loc(monBody, "uSkyTint"), skyTint.x, skyTint.y, skyTint.z);
        glUniform3f(loc(monBody, "uBlockTint"), blockTint.x, blockTint.y, blockTint.z);
        glUniform4fv(loc(monBody, "uClip"), 1, glm::value_ptr(clip));
        glUniform4fv(loc(monBody, "uFlash"), 1, glm::value_ptr(flash));
        glUniform1i(loc(monBody, "uRune"), rune && rune->rows ? 1 : 0);
        glUniform4fv(loc(monBody, "uRuneColor"), 1, glm::value_ptr(rune ? glm::vec4(rune->color, rune->eyes) : glm::vec4(0.0f)));
        glUniform1i(loc(monBody, "uRuneGlow"), runeGlow);
        if (rune && rune->rows) {
            glUniform3fv(loc(monBody, "uRuneAt"), 1, glm::value_ptr(rune->at));
            glUniform3fv(loc(monBody, "uRuneR"), 1, glm::value_ptr(rune->right));
            glUniform3fv(loc(monBody, "uRuneU"), 1, glm::value_ptr(rune->up));
            glUniform1f(loc(monBody, "uRuneCell"), rune->cell);
            GLint rows[7];
            for (int i = 0; i < 7; i++) rows[i] = rune->rows[i];
            glUniform1iv(loc(monBody, "uRuneRows[0]"), 7, rows);
        }
        uploadSkin(monBody, skin);
        glBindVertexArray(g->vao);
        glDrawArrays(GL_TRIANGLES, 0, g->count);
        glBindVertexArray(0);
        glDisable(GL_CLIP_DISTANCE0);
    }

    // Edge lines for the characters just drawn. The viewport is
    // the one they were drawn in; fbW/fbH the whole framebuffer.
    void drawEdges(const std::vector<Placed>& list, const glm::mat4& view, const glm::mat4& proj,
                   int vx, int vy, int vw, int vh, int fbW, int fbH, EdgeStyle style) {
        if (list.empty() || !normals) return;
        if (style.mode == 0) {      // lines off: only glowing figures need the pass
            bool any = false;
            for (const Placed& p : list) any = any || p.glow.a > 0.004f;
            if (!any) return;
        }
        ensureTargets(fbW, fbH);
        GLint prevFbo = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);

        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(vx, vy, vw, vh);
        glEnable(GL_SCISSOR_TEST); glScissor(vx, vy, vw, vh);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); glDepthMask(GL_TRUE);
        glEnable(GL_CULL_FACE); glCullFace(GL_BACK);
        glDisable(GL_BLEND);
        glUseProgram(normals);
        glm::mat4 vp = proj * view;
        glUniformMatrix4fv(loc(normals, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
        glUniformMatrix4fv(loc(normals, "uView"), 1, GL_FALSE, glm::value_ptr(view));
        GLint lm = loc(normals, "uModel");
        GLint lg = loc(normals, "uGlow");
        GLint lc = loc(normals, "uClip");
        glEnable(GL_CLIP_DISTANCE0);
        for (const Placed& p : list) {
            if (p.mon && p.skin) {                     // a monster: its own program
                const MonGpu* g = monMesh(*p.mon);
                if (!g) continue;
                glUseProgram(monNormals);
                glUniformMatrix4fv(loc(monNormals, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
                glUniformMatrix4fv(loc(monNormals, "uView"), 1, GL_FALSE, glm::value_ptr(view));
                glUniform4fv(loc(monNormals, "uGlow"), 1, glm::value_ptr(p.glow));
                glUniform4fv(loc(monNormals, "uClip"), 1, glm::value_ptr(p.clip));
                uploadSkin(monNormals, *p.skin);
                glBindVertexArray(g->vao);
                glDrawArrays(GL_TRIANGLES, 0, g->count);
                glUseProgram(normals);
                continue;
            }
            if (!p.ch || !p.ch->ready()) continue;
            glUniform4fv(lg, 1, glm::value_ptr(p.glow));
            glUniform4fv(lc, 1, glm::value_ptr(p.clip));
            std::array<glm::mat4, BONE_COUNT> mats;
            bodyMatrices(*p.ch, p.feet, mats);
            for (glm::mat4& m : mats) m = p.xform * m;
            if (p.ch->isAvatar()) {                    // an avatar: its own program, then back for its held items
                glUseProgram(avNormals);
                glUniformMatrix4fv(loc(avNormals, "uViewProj"), 1, GL_FALSE, glm::value_ptr(vp));
                glUniformMatrix4fv(loc(avNormals, "uView"), 1, GL_FALSE, glm::value_ptr(view));
                glUniform4fv(loc(avNormals, "uGlow"), 1, glm::value_ptr(p.glow));
                glUniform4fv(loc(avNormals, "uClip"), 1, glm::value_ptr(p.clip));
                drawAvatar(avNormals, *p.ch, mats, false);
                glUseProgram(normals);
                glUniform1i(loc(normals, "uSkinned"), 0);
            }
            glBindVertexArray(p.ch->vao);
            if (!p.ch->isAvatar()) drawBones(normals, *p.ch, mats, lm);
            if (p.ch->heldCount) {
                glBindVertexArray(p.ch->heldVao);
                glm::mat4 hm = mats[B_WRIST_R] * p.ch->heldTurn();
                glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(hm));
                glDrawArrays(GL_TRIANGLES, 0, p.ch->heldCount);
            }
            if (p.ch->offCount) {
                glBindVertexArray(p.ch->offVao);
                glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(mats[B_WRIST_L]));
                glDrawArrays(GL_TRIANGLES, 0, p.ch->offCount);
            }
        }
        glDisable(GL_CLIP_DISTANCE0);
        glDisable(GL_CULL_FACE);

        // composite onto the screen, depth-tested against the world
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
        glViewport(vx, vy, vw, vh);
        glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(edges);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texNormal);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, texAlbedo);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, texDepth);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, texGlow);
        glUniform1i(loc(edges, "tGlow"), 3);
        glUniform1i(loc(edges, "tNormal"), 0);
        glUniform1i(loc(edges, "tAlbedo"), 1);
        glUniform1i(loc(edges, "tDepth"), 2);
        glUniform2f(loc(edges, "uInvSize"), 1.0f / fbW, 1.0f / fbH);
        glUniform1i(loc(edges, "uMode"), style.mode);
        glUniform1i(loc(edges, "uColor"), style.color);
        glUniform1f(loc(edges, "uThick"), fbH >= 1000 ? 1.6f : 1.1f);
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
        glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
    }

    // A character alone in a rectangle of the screen (pixels,
    // origin top-left) — the creator's preview. Clears depth
    // there and leaves the viewport as it found it.
    void drawPreview(const Character& ch, int x, int y, int w, int h, int screenW, int screenH,
                     float turnDeg, EdgeStyle style, float focus = 0.0f, int lighting = 0) {
        if (!body || !ch.ready() || w <= 0 || h <= 0) return;
        GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
        int gy = screenH - y - h;
        glViewport(x, gy, w, h);
        glEnable(GL_SCISSOR_TEST); glScissor(x, gy, w, h);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);

        // The camera is framed for the tallest body (6'0"), not
        // this one, so shorter characters really look shorter.
        // focus 0: the whole body; 1: close on this one's head
        const float frame = 18.0f;
        float tall = ch.getModel().heightIn / 4.0f;
        glm::vec3 target(0.0f, frame * 0.55f + (tall * 0.92f - frame * 0.55f) * focus, 0.0f);
        float dist = frame * (2.3f - 1.6f * focus);
        if (ch.isAvatar()) {
            // Keep the eyes near the centre even on the shorter bases.
            target.y -= focus*0.52f;
            dist *= 1.0f - 0.13f*focus;
        }
        glm::vec3 eye = target + glm::vec3(std::sin(glm::radians(turnDeg)) * dist, frame * (0.25f - 0.17f * focus),
                                           std::cos(glm::radians(turnDeg)) * dist);
        glm::mat4 proj = glm::perspective(glm::radians(32.0f), (float)w / (float)h, 0.5f, 500.0f);
        glm::mat4 view = glm::lookAt(eye, target, glm::vec3(0, 1, 0));
        const auto oldSky=skyTint, oldBlock=blockTint, oldDir=lightDir;
        if (lighting!=3) {
            skyTint=lighting==1 ? glm::vec3(1.15f,0.75f,0.57f) :
                    lighting==2 ? glm::vec3(0.54f,0.61f,0.92f) : glm::vec3(1.0f);
            blockTint=lighting==2 ? glm::vec3(0.11f,0.035f,0.12f) : glm::vec3(0.025f);
            lightDir=glm::normalize(glm::vec3(lighting==1 ? -0.85f : 0.42f,0.58f,0.86f));
        }
        draw(ch, proj * view, glm::vec3(0.0f), eye, glm::vec3(0.0f), 0.0f);
        skyTint=oldSky; blockTint=oldBlock; lightDir=oldDir;
        drawEdges({ { &ch, glm::vec3(0.0f) } }, view, proj, x, gy, w, h, screenW, screenH, style);
        glViewport(vp[0], vp[1], vp[2], vp[3]);
    }

private:
    GLuint body = 0, face = 0, normals = 0, edges = 0, monBody = 0, monNormals = 0, avBody = 0, avNormals = 0;
    // An avatar's parts with one program (its colour pass or its normals): skinned to its 23 bones from the body's
    // 15; the hair and clothes drawn from both sides (thin sheets), the body and face from the front
    void drawAvatar(GLuint prog, const Character& ch, const std::array<glm::mat4, BONE_COUNT>& mats, bool colour) {
        std::array<glm::mat4, AV_SKIN> skin;
        std::array<glm::mat4, AJ_COUNT> joints;
        avatarSkin(ch.avShape, ch.getModel(), mats, joints);
        std::copy(joints.begin(), joints.end(), skin.begin());
        int n = AJ_COUNT;
        if (ch.hairDt>0) {
            ch.lockSim.step(joints[AJ_HEAD],{},ch.hairDt);
            ch.mantleSim.step(joints[AJ_SPINE3],{},ch.hairDt);
        }
        if (const int hb = ch.hairSim.bones(); hb > 0) {   // the hair's bones: stepped once a frame, after the head's
            if (ch.hairDt > 0.0f) {
                std::vector<glm::vec4> sph;
                const float S = glm::length(glm::vec3(joints[AJ_HEAD][0]));
                for (const HairSphere& s : ch.hairSph) sph.push_back(glm::vec4(glm::vec3(joints[(size_t)s.joint] * glm::vec4(s.c, 1.0f)), s.r * S));
                ch.hairSim.step(joints[AJ_HEAD], sph, ch.hairDt);

            }
            const auto& L = ch.hairSim.local();
            for (int i = 0; i < hb && AJ_COUNT + i < AV_SKIN; i++) skin[(size_t)(AJ_COUNT + i)] = joints[AJ_HEAD] * L[(size_t)i];
            n = std::min(AV_SKIN, AJ_COUNT + hb);
        }
        ch.hairDt=0;
        glUniformMatrix4fv(loc(prog, "uSkin"), n, GL_FALSE, glm::value_ptr(skin[0]));
        glActiveTexture(GL_TEXTURE0);
        glUniform1i(loc(prog, "uTex"), 0);
        for (const Character::AvPart& p : ch.avParts) {
            // The accessory batch is last and can reuse the hairstyle matrix slots.
            if (p.accessory && (ch.lockSim.bones() || ch.mantleSim.bones())) {
                int next=AJ_COUNT;
                for (auto& m:ch.lockSim.local()) skin[next++]=joints[AJ_HEAD]*m;
                for (auto& m:ch.mantleSim.local()) skin[next++]=joints[AJ_SPINE3]*m;
                glUniformMatrix4fv(loc(prog,"uSkin"),next,GL_FALSE,glm::value_ptr(skin[0]));
            }
            bool sheet = p.kind == AvatarPart::Hair || p.kind == AvatarPart::Cap || p.kind == AvatarPart::Wear || p.kind == AvatarPart::Shoes;
            if (sheet) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
            glBindTexture(GL_TEXTURE_2D, p.kind == AvatarPart::Face ? ch.avFaceNow() : p.tex);
            if (colour) {
                glUniform1i(loc(prog,"uPainted"),paintedAvatars ? (p.kind==AvatarPart::Face ? 2 : 1) : 0);
                glUniform1i(loc(prog,"uBaked"),p.kind==AvatarPart::Hair || p.kind==AvatarPart::Cap ? 1 : 0);
            }
            else {   // (a line where hair meets skin, shoes or clothes: the parts differ; not between body and face)
                float part = p.kind == AvatarPart::Hair || p.kind == AvatarPart::Cap ? 201.0f : p.kind == AvatarPart::Shoes ? 202.0f :
                             p.kind == AvatarPart::Wear ? 203.0f : 200.0f;
                glUniform1f(loc(prog, "uPart"), part);
            }
            glBindVertexArray(p.vao);
            glDrawElements(GL_TRIANGLES, p.count, GL_UNSIGNED_INT, nullptr);
        }
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
    }
    // each monster model's mesh on the GPU, made the first time it's drawn
    struct MonGpu { GLuint vao = 0, vbo = 0; GLsizei count = 0; };
    std::map<const MonsterModel*, MonGpu> monMeshes;
    const MonGpu* monMesh(const MonsterModel& m) {
        auto it = monMeshes.find(&m);
        if (it != monMeshes.end()) return it->second.count ? &it->second : nullptr;
        MonGpu& g = monMeshes[&m];
        if (m.verts.empty()) return nullptr;
        glGenVertexArrays(1, &g.vao); glGenBuffers(1, &g.vbo);
        glBindVertexArray(g.vao);
        glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(m.verts.size() * sizeof(MonsterVertex)), m.verts.data(), GL_STATIC_DRAW);
        const GLsizei st = sizeof(MonsterVertex);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, st, (void*)offsetof(MonsterVertex, x));
        glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, st, (void*)offsetof(MonsterVertex, nx));
        glVertexAttribPointer(2, 3, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(MonsterVertex, r));
        glVertexAttribIPointer(3, 4, GL_UNSIGNED_BYTE, st, (void*)offsetof(MonsterVertex, bone));
        glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(MonsterVertex, weight));
        glVertexAttribIPointer(5, 1, GL_UNSIGNED_BYTE, st, (void*)offsetof(MonsterVertex, pad1));
        for (int i = 0; i < 6; i++) glEnableVertexAttribArray(i);
        glBindVertexArray(0);
        g.count = (GLsizei)m.verts.size();
        return &g;
    }
    void uploadSkin(GLuint prog, const std::vector<glm::mat4>& skin) {
        GLsizei n = (GLsizei)std::min<size_t>(skin.size(), 64);
        glUniformMatrix4fv(loc(prog, "uSkin"), n, GL_FALSE, glm::value_ptr(skin[0]));
    }
    GLuint quadVao = 0, quadVbo = 0, emptyVao = 0;
    GLuint fbo = 0, texNormal = 0, texAlbedo = 0, texDepth = 0, texGlow = 0;
    int    fbW = 0, fbH = 0;

    // (looked up once each: the names are string literals, one address each)
    std::map<std::pair<GLuint, const char*>, GLint> locs;
    GLint loc(GLuint p, const char* n) {
        auto k = std::make_pair(p, n);
        auto it = locs.find(k);
        if (it != locs.end()) return it->second;
        return locs[k] = glGetUniformLocation(p, n);
    }
    // A body's bones in one draw (prog's uSkinned path), or a draw a
    // bone if its parts aren't one run in bone order; then uSkinned off
    // again for the held items (uModel)
    void drawBones(GLuint prog, const Character& ch, const std::array<glm::mat4, BONE_COUNT>& mats, GLint lm) {
        bool run = BONE_COUNT == 15;
        for (int b = 1; b < BONE_COUNT && run; b++) run = ch.first[b] == ch.first[b - 1] + ch.count[b - 1];
        if (run) {
            GLint f[BONE_COUNT];
            for (int b = 0; b < BONE_COUNT; b++) f[b] = ch.first[b];
            glUniform1i(loc(prog, "uSkinned"), 1);
            glUniformMatrix4fv(loc(prog, "uBones"), BONE_COUNT, GL_FALSE, glm::value_ptr(mats[0]));
            glUniform1iv(loc(prog, "uFirst"), BONE_COUNT, f);
            const GLsizei total = ch.first[BONE_COUNT - 1] + ch.count[BONE_COUNT - 1] - ch.first[0];
            if (total > 0) glDrawArrays(GL_TRIANGLES, ch.first[0], total);
            glUniform1i(loc(prog, "uSkinned"), 0);
            return;
        }
        for (int b = 0; b < BONE_COUNT; b++) {
            if (!ch.count[b]) continue;
            glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(mats[b]));
            glDrawArrays(GL_TRIANGLES, ch.first[b], ch.count[b]);
        }
    }

    void ensureTargets(int w, int h) {
        if (fbo && w == fbW && h == fbH) return;
        freeTargets();
        fbW = w; fbH = h;
        auto tex = [&](GLuint& t, GLint internal, GLenum fmt, GLenum type) {
            glGenTextures(1, &t);
            glBindTexture(GL_TEXTURE_2D, t);
            glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, type, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        };
        tex(texNormal, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        tex(texAlbedo, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        tex(texGlow, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE);
        tex(texDepth, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT);
        GLint before = 0; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &before);    // (put back after: the scene may be drawing into its own target)
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texNormal, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, texAlbedo, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT2, GL_TEXTURE_2D, texGlow, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, texDepth, 0);
        const GLenum bufs[3] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2 };
        glDrawBuffers(3, bufs);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cerr << "CharacterRenderer: edge buffer incomplete\n";
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)before);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    void freeTargets() {
        if (fbo) glDeleteFramebuffers(1, &fbo);
        GLuint t[4] = { texNormal, texAlbedo, texDepth, texGlow };
        for (GLuint x : t) if (x) glDeleteTextures(1, &x);
        fbo = texNormal = texAlbedo = texDepth = texGlow = 0;
        fbW = fbH = 0;
    }

    static GLuint compile(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            std::cerr << "CharacterRenderer: shader error: " << log << "\n";
            glDeleteShader(s);
            return 0;
        }
        return s;
    }
    static GLuint link(const char* vs, const char* fs) {
        GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
        if (!v || !f) return 0;
        GLuint p = glCreateProgram();
        glAttachShader(p, v); glAttachShader(p, f);
        glLinkProgram(p);
        glDeleteShader(v); glDeleteShader(f);
        GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) { std::cerr << "CharacterRenderer: link failed\n"; glDeleteProgram(p); return 0; }
        return p;
    }
};
