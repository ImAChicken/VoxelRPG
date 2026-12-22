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
#include "../character/FaceMotion.h"
#include "../character/FaceCue.h"
#include "../character/MonsterModel.h"
#include "../character/AvatarPieces.h"

// ══════════════════════════════════════════════════════════
// Character — one human's look, meshes, face and animation
// ══════════════════════════════════════════════════════════
// Owns the GPU copy of a CharacterModel and its painted face.
// setAppearance() rebuilds both when the look changes.
// Upload a part mesh into a VAO (positions, normals, colours,
// part id), creating the buffers the first time
void uploadPartMesh(const std::vector<PartVertex>& v, GLuint& vao, GLuint& vbo);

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
                       const std::vector<GearLook>& gear = {});

    // ── An avatar (character/Avatar.h) ────────────────────
    // Its meshes on the GPU, each with its texture painted from
    // the look; the face in its blink and mouth shapes.
    const AvatarBase* avBase = nullptr;
    AvatarShape       avShape;   // its proportions (the joints moved; the meshes moved at upload)
    struct AvPart { GLuint vao = 0, vbo = 0, ebo = 0, tex = 0; GLsizei count = 0; float hairLow=10, hairHigh=-10; bool accessory = false; AvatarPart kind = AvatarPart::Body; };
    std::vector<AvPart> avParts;
    // the hair's swing (character/HairSim.h): stepped by the first draw after animate(), the other draws (normals,
    // edges, a portal's copy) use the same bones; the spheres it keeps out of (shaped, metres, on their joints)
    HairFit hairFit;
    mutable ClothSim cloth, shirtHem;
    int fitView=0; // creator preview only, never part of Appearance
    unsigned clothingRevision=0, hairRevision=0;
    mutable HairSim hairSim, lockSim, mantleSim, fringeSim;
    bool groomFringe=false, accessoryFringe=false;
    glm::vec3 breeze{0}, travelVelocity{0};
    float mantleDrag=1;
    mutable float   hairDt = 0.0f;
    std::vector<HairSphere> hairSph;
    GLuint avFace[2 * FaceComposer::MOUTHS] = {};
    bool hasGear() const { return !wearing.empty(); }
    bool   isAvatar() const { return avBase != nullptr; }
    FaceMotion expression;
    faceCue::Reactions effects;
    int reaction=0;
    mutable int cachedReaction[2 * FaceComposer::MOUTHS] = {};
    mutable glm::ivec3 cachedMotion[2 * FaceComposer::MOUTHS] = {};
    GLuint avFaceNow() const;
    // how high the shoes' soles lift it (inches)
    static float avatarLift(const AvatarBase& b, const AvatarShape& S, const Appearance& a, float heightIn);
    // a mesh's points moved to this look's proportions
    std::vector<AvatarVertex> shaped(const AvatarMesh& m) const {
        std::vector<AvatarVertex> v = m.v;
        for (AvatarVertex& q : v) { glm::vec3 p = avatarMove(*avBase, avShape, { q.x, q.y, q.z }, q.bone, q.weight);
            if (m.kind==AvatarPart::Face || m.kind==AvatarPart::Body) p=avShape.sculpt(p);
            q.x = p.x; q.y = p.y; q.z = p.z; }
        return v;
    }

    const Pose& animate(const AnimInput& in, float dt, float gazeYaw=0,bool listening=false) {
        if (!in.stopped) blinkClock += dt;
        travelVelocity=in.velocity;
        hairDt += dt;                       // (the hair steps when it's next drawn: it needs the world pose)
        animatedOnce = true;
        animator.update(model,in,dt);
        if (isAvatar() && !in.stopped) {
            bool idle=in.grounded && !in.flying && !in.lying && !in.dead && !in.frozen &&
                in.move==AnimInput::Move::None && in.swing<0 && !in.attack && !in.guard &&
                in.react==React::None && in.down<0 && in.getUp<0 && in.rise<0 &&
                in.previewClip<0 && in.activityClip<0 && glm::dot(in.velocity,in.velocity)<1.f &&
                (!in.combat || listening) && reaction!=faceCue::Flinch && reaction!=faceCue::Focus;
            expression.perform(dt,gazeYaw,in.lookPitchDeg,talkOpen,listening,idle,effects.tired);
            if (idle) animator.addExpression(expression.head,expression.inhale,
                heldKind.empty() && offKind.empty() && !in.combat ? expression.elbow : 0.f);
        }
        return animator.current();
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
    void                  resetAnimation()   { animator.reset(); expression={}; effects={}; setTalk(0); }

    // What the right hand holds (character/HeldItemModel.h).
    // Rebuilt only when it, the body or the hair mesh mode
    // changes.
    void setHeldModel(const std::string& which);
    GLuint  heldVao = 0, heldVbo = 0;
    GLsizei heldCount = 0;
    // The held item's thrust turn for the current pose
    float heldGrow = 1.0f;          // × the held item's length (AttackState::grow: a focused or charged heavy)
    const std::string& heldModelId() const { return heldKind; }
    glm::mat4 heldTurn() const {
        const HeldModelDef* d = heldKind.empty() ? nullptr : gHeldModels.find(heldKind);
        return d ? d->turn(model, animator.current().heldTurn) * d->stretch(model, heldGrow) : glm::mat4(1.0f);
    }

    // What the left hand holds (the active off-hand slot): the
    // same models, mirrored onto the left wrist
    void setOffhandModel(const std::string& which);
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
    void setTalk(float open,int cue=0) { talkOpen=open; reaction=cue; }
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

    static GLuint avTexture(GLuint t, int w, int h, const uint8_t* px);
    void releaseAvatar();
    void uploadAvatar();

    void upload();
    void release();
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
    // Drawing into the water's mask (render/WaterMask.h): no faces culled, so its line pass draws every edge
    bool maskPass = false;
    bool init();

    void cleanup();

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
              glm::vec3 fogColor, float fogDensity);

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
                     const MonsterRune* rune = nullptr);

    // Edge lines for the characters just drawn. The viewport is
    // the one they were drawn in; fbW/fbH the whole framebuffer.
    void drawEdges(const std::vector<Placed>& list, const glm::mat4& view, const glm::mat4& proj,
                   int vx, int vy, int vw, int vh, int fbW, int fbH, EdgeStyle style);

    // A character alone in a rectangle of the screen (pixels,
    // origin top-left) — the creator's preview. Clears depth
    // there and leaves the viewport as it found it.
    void drawPreview(const Character& ch, int x, int y, int w, int h, int screenW, int screenH,
                     float turnDeg, EdgeStyle style, float focus = 0.0f, int lighting = 0);

private:
    GLuint body = 0, face = 0, normals = 0, edges = 0, monBody = 0, monNormals = 0, avBody = 0, avNormals = 0;
    // An avatar's parts with one program (its colour pass or its normals): skinned to its 23 bones from the body's
    // 15; the hair and clothes drawn from both sides (thin sheets), the body and face from the front
    void drawAvatar(GLuint prog, const Character& ch, const std::array<glm::mat4, BONE_COUNT>& mats, bool colour);
    // each monster model's mesh on the GPU, made the first time it's drawn
    struct MonGpu { GLuint vao = 0, vbo = 0; GLsizei count = 0; };
    std::map<const MonsterModel*, MonGpu> monMeshes;
    const MonGpu* monMesh(const MonsterModel& m);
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
    void drawBones(GLuint prog, const Character& ch, const std::array<glm::mat4, BONE_COUNT>& mats, GLint lm);

    void ensureTargets(int w, int h);
    void freeTargets();

    static GLuint compile(GLenum type, const char* src);
    static GLuint link(const char* vs, const char* fs);
};
