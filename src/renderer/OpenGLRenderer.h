#pragma once
#include "render/Underwater.h"
#include "IRenderer.h"
#include <glad/glad.h>
#include "render/UniformCache.h"
#include "render/GrassField.h"
#include <unordered_map>
#include <glm/gtc/matrix_transform.hpp>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vector>
#include <iostream>
#include "../render/Shader.h"
#include "../render/Sky.h"
#include "../render/TerrainLight.h"
#include "../render/Wind.h"
#include "../game/Settings.h"
#include "../render/ChunkMesh.h"
#include "../render/AtlasTexture.h"
#include "../render/DetailTextures.h"
#include "../render/BoxRenderer.h"
#include "../ui/UIRenderer.h"
#include "../render/Camera.h"
#include "../render/PostFx.h"
#include "../vendor/stb_image.h"
#include <cstring>
#include <vector>
#include "../chunk/Chunk.h"

// OpenGL mesh-based renderer
// Implements IRenderer using traditional rasterization
// Future: RaytracingRenderer implements same interface
// Swap renderer by changing one line in main.cpp

class OpenGLRenderer : public IRenderer {
public:
    // Where bodies meet the water this frame (render/WaterMask.h): its texture (unit 24) and rect (x0, z0, 1 / span,
    // on); main.cpp sets them before the water's drawn, beginWater hands them to chunk.frag's uBodyFoam
    GLuint bodyFoamTex = 0;
    glm::vec4 bodyFoamRect{ 0.0f };
    bool init(int screenW, int screenH) override;

    void shutdown() override {
        post.cleanup();
        atlas.cleanup();
        boxRenderer.cleanup();
        uiRenderer.cleanup();
    }

    void resize(int screenW, int screenH) override {
        width  = screenW;
        height = screenH;
        glViewport(0, 0, width, height);
        uiRenderer.resize(screenW, screenH);
    }

    void beginFrame() override;

    void endFrame() override {
        // nothing needed — swap handled by main
    }

    void setCamera(const Camera& camera,
                   float aspectRatio) override {
        viewMatrix = camera.getViewMatrix();
        projMatrix = camera.getProjectionMatrix(
                         aspectRatio);
        cameraPos  = camera.position;
    }

    void drawChunk(const Chunk& chunk,
                   glm::vec3 worldPos) override {
        // Kept for interface compliance. Chunks are drawn
        // from pre-built meshes — see drawMesh below.
        (void)chunk; (void)worldPos;
    }

    // ── World pass ────────────────────────────────────────
    // Call once per frame before drawing chunk meshes.
    // Sets everything that is the same for every chunk:
    // shader, camera matrices, atlas, depth test and
    // back-face culling.
    void beginWorldDraw();

    // What's the same for every section this frame, for one of the world's
    // shaders (the cubes', the smooth ground's)
    void frameUniforms(GLuint p);

    // The block atlas (props draw with it too)
    const AtlasTexture& getAtlas() const { return atlas; }
    bool hasAtlas() const { return atlasLoaded; }

    // Draw one chunk mesh whose corner sits at 'origin'.
    // Chunks completely outside the camera's view are skipped.
    //   lightTex  the section's baked light (3D texture), or 0
    //   tintTex   the sky's colour through window glass (3D), or 0
    void drawMesh(const ChunkMesh& mesh, glm::vec3 origin, GLuint lightTex = 0, GLuint canopyTex = 0, GLuint flowTex = 0,
                  GLuint tintTex = 0);

    // ── The world pass by kind (Settings > Speed > Draw order: By kind) ──
    // The same as drawMesh for each section, but each kind of mesh drawn for
    // every section before the next kind (the cubes, the smooth ground, the
    // crowns, the cards, then the cut-outs), so each program is set once a
    // kind instead of switched four or five times a section. The sections in
    // the order given (near to far: what's near fills the depth first); the
    // cubes of all of them first, so everything after is tested against them
    struct WorldSec {
        const ChunkMesh* mesh; glm::vec3 origin;
        GLuint light, canopy, flow, tint;
    };
    void drawWorldByKind(const std::vector<WorldSec>& secs);

    // ── Shadows from the sun (render/Shadows.h; Settings > Shadows) ──
    // Before the world pass: if (beginShadows()) for each map c:
    // beginShadowLayer(c), drawShadow for each section, then endShadows.
    // The world's own shaders, depth only (uShadowPass), every face the
    // sun sees, two-sided
    glm::vec3 shadowLightPoint{ 0.0f };
    GLint shadowPrevFbo = 0, shadowPrevView[4] = { 0, 0, 0, 0 }, shadowPrevDraw = GL_BACK, shadowPrevRead = GL_BACK;
    bool beginShadows();
    // Whether map c needs drawing this frame (the far one is kept some frames)
    bool shadowLayerNeeded(int c) const { return c == 0 || farRedraw; }
    static constexpr int FAR_EVERY = 4;   // the far shadow map: redrawn at least every this many frames
    bool farRedraw = true;
    int farAge = 0;
    glm::vec3 farDrawnAt{ 0.0f }, farDrawnDir{ 0.0f, 1.0f, 0.0f };
    void beginShadowLayer(int c);
    static constexpr float CARD_RANGE = 300.0f;   // the farthest leaf cards reach (voxels; Settings > Card reach); past it, the leaf blocks
    // Settings > Card reach: how near the leaf cards (and the crowns' blobs) are drawn
    // (All: every voxel chunk, out to where the far trees' pictures take over: Eddie, 2026-12-07,
    // "for these medium distance ones, we see the blobs, but they look bad without the cards ontop")
    static float cardRange() {
        if (gSettings.cardReach == 3) return std::max(CARD_RANGE, gSettings.chunkDistance * (float)VOXEL_DIM * 1.5f);
        return gSettings.cardReach == 0 ? 150.0f : gSettings.cardReach == 1 ? 220.0f : CARD_RANGE;
    }
    // the sun's maps keep the cards to 300 at most (past it the leaf cubes cast, as before)
    static float shadowCardRange() { return std::min(cardRange(), CARD_RANGE); }
    // Settings > Card density: the share of a section's cards drawn at this
    // distance (all near, thinning to a third at the reach; the cards are in a
    // shuffled order in each group, so any share of them is spread evenly)
    static float cardShare(float dist);
    static float nearestTo(glm::vec3 origin, glm::vec3 p) {     // a section's nearest point to p
        const glm::vec3 q = glm::clamp(p, origin, origin + glm::vec3((float)VOXEL_DIM));
        return glm::length(q - p);
    }
    // How far a section's trees count for their cards (reach, share): its box's nearest point, or across the ground
    // with the eye's height over the treetops (treeLift) as the vertical side, whichever is further. The box alone
    // is coarse up and down (a section is 128 tall: an eye high over a forest in the same section counted as among
    // the trees). Eddie, 2026-12-12: "We need to do the same thing with the trees too. From above and high up, they
    // don't need full detail"
    float cardDist(glm::vec3 origin) const {
        const glm::vec2 c(cameraPos.x, cameraPos.z), lo(origin.x, origin.z);
        const float across = glm::length(glm::clamp(c, lo, lo + glm::vec2((float)VOXEL_DIM)) - c);
        return std::max(nearestTo(origin, cameraPos), std::hypot(across, treeLift));
    }
    int shadowLayer = 0;
    // A map is drawn in parts, each part over every section, so each program
    // is set once a part (not switched for every section): the solid cubes
    // (a depth-only program: shaders/shadow.frag), the smooth ground, the
    // crowns' blobs, then what needs its pixels tested (cut-out leaves, cards)
    enum ShadowPart { SH_SOLID, SH_SMOOTH, SH_CROWN, SH_LEAVES, SH_CARDS, SH_PARTS };
    bool shadowSectionVisible(glm::vec3 origin) const { return boxInFrustum(origin, origin + glm::vec3((float)VOXEL_DIM)); }
    void beginShadowPart(int part);
    int shadowPart = SH_SOLID;
    // One part of one section (visible: shadowSectionVisible). Settings > Shadow
    // trees: Blobs: within the cards' reach the crowns' blobs cast for the leaf
    // cubes under cards (solid: no cut-out test), plants are left out (they
    // cast none: chunk.frag throws them away), and the far map has no cards;
    // Leaf blocks: as before (every leaf cube and plant, the blobs and, in the
    // near map, the cards)
    void drawShadow(const ChunkMesh& mesh, glm::vec3 origin);
    void endShadows();

    // ── Window glass ──────────────────────────────────────
    // After every solid chunk, far to near: beginPanes, drawPanes for
    // each section with any, endPanes. A pane both shows its own colour
    // (the lead, a sheen) and filters what's behind it: dual-source
    // blending, out = pane + behind * filter (shaders/chunk.frag)
    // ── The water's top with waves (Settings > Water: Waves) ──
    // After everything solid, far sections first: blended over what's
    // under it (see-through shallows), not writing depth
    bool waterInline = true;              // false while the world's own water pass is to come (main)
    // A copy of the scene's depth so far, for the water to read (how much
    // water is in front of the ground: the shore's soft line and its foam)
    GLuint depthCopyFbo = 0, depthCopyTex = 0;
    int depthCopyW = 0, depthCopyH = 0;
    bool depthCopyOk = true;              // (false if the copy can't be made here: the water's plain edge)
    bool copySceneDepth();
    // The eye under the water: the screen passes over the scene so far (render/Underwater.h)
    UnderwaterPass under;
    void drawUnderwater();
    // ── Grass blades round the camera (render/GrassField.h; Settings > Grass) ──
    // One draw: an instance a blade, made on the card from the field's map.
    // 'tint': the grass block's colour (its top tile's average)
    glm::vec3 viewPosition() const { return cameraPos; }      // (where this frame is drawn from)
    // Each atlas tile's painted material (shaders/paint.glsl classes: 0 not
    // painted, 1 grass, 2 dirt, 3 sand, 4 rock, 5 snow), from main
    void setGroundPaint(const std::vector<int>& cls) {
        for (int i = 0; i < 256; i++) paintClass[i] = i < (int)cls.size() ? cls[i] : 0;
    }
    // Each atlas tile's ground pattern (blocks.toml `ground`), from main: look[tile] 0 none, else
    // 1 + an entry of looks (its pattern's layer in ground.png, its tint)
    static constexpr int MAX_GROUND_LOOKS = 16;
    void setGroundLooks(const std::vector<int>& look, const std::vector<glm::vec4>& looks);
    int atlasColumns() const { return atlas.columns(); }
    // A grass map to its texture (made the first time; then only the rows read since)
    void sendField(GrassField& field, GLuint& tex);

    // How far the blades and cards reach (voxels; Settings > Grass: Short, Full). Eddie,
    // 2026-12-03: "the close grass blades probably need to be drawn 3x or 4x further. And
    // the lower res panels probably need to go twice as far as that"
    // (Eddie, after seeing it: "maybe 2.5x was better than 3.5x")
    // (and on the plants' reach, a chunk is 128 voxels: "maybe just 1 or .5 chunks then. It needs to extend further")
    static float grassReach(int style) { return style == 2 ? 176.0f : 96.0f; }
    // placed grass and flowers drawn by the grass shader out to here (a chunk at Full, half at Short;
    // past the near map the mid map carries them)
    static float plantReach(int style) { return style == 2 ? 128.0f : 64.0f; }
    // the near map's circle (voxels): every blade inside, the mid map's fewer, wider ones outside. Twice the area of
    // the old square (52 / 72 from the middle to its side): pi r^2 = 2 (2 half)^2 (Eddie, 2026-12-12: "The closest lod
    // for grass is drawn in a square around the player. I think the effect would be more subtle if it was a circle.
    // Circle might want to be twice the area of the square")
    static float nearBladeRadius(int style) { return (style == 2 ? 72.0f : 52.0f) * 2.0f * 0.79788f; }   // (115 / 83)
    static float grassCardReach(int style) { return 2.0f * grassReach(style); }
    // the distant grass: from where the cards thin out to here (voxels); about 8 times the cards' reach
    static float grassDistantReach(int style) { return 8.0f * grassCardReach(style); }

    // The blades: the near map (a cell a voxel, every blade) inside a circle (nearBladeRadius), the mid map (a cell
    // every 2) from there to the reach, fewer and wider with distance (grass.vert: the same cover on screen).
    // Drawn in tiles of 8 x 8 cells: a tile out of view (the frustum; its height the map's scan, GrassField scanY),
    // or wholly on the other side of the circle or past the reach, isn't drawn. The tiles left are grouped by the
    // most blades a cell can have at the tile's nearest point (one draw each), their corners in a texture buffer
    // (grassTileTex, unit 22). Which map draws a voxel: the near one if its mid cell's middle is inside the
    // circle, else the mid one (the same test both sides: no seam, nothing twice)
    static constexpr int GRASS_TILE = 8;
    // How high the eye is over the ground under it, past a standing (or third-person) eye's height (voxels;
    // set each frame by main.cpp): every grass distance is measured with it as the vertical side, so rising
    // hands the near blades to the mid map's, those to the cards, the cards to the distant grass, as walking
    // away does (Eddie, 2026-12-12: "Maybe near grass should start to be replaced with the far grass based on
    // vertical distance as well?"). One number for the frame, not each cell's own: the maps' and rings' borders
    // stay shared (no seams), at the cost of ignoring a valley seen from a cliff top
    float grassLift = 0.0f;
    static constexpr float GRASS_EYE = 24.0f;    // (an eye this far over the ground counts as standing on it)
    // the trees': the eye over the ground past a tall tree's top (render: cardDist)
    float treeLift = 0.0f;
    static constexpr float TREE_EYE = 48.0f;
    void setGrassEye(float eyeOverGround) {
        grassLift = std::max(0.0f, eyeOverGround - GRASS_EYE);
        treeLift = std::max(0.0f, eyeOverGround - TREE_EYE);
    }
    void drawGrass(GrassField& nearF, GrassField& midF, int style, glm::vec3 tint);

    // Grass cards: a ring of Kenney grass clumps past the blades, from the coarse
    // map (gGrassFar). Coming in where the blades thin out; Full out to 140
    // voxels, Short to 96 (Settings > Grass far: Cards)
    // The distant grass (Settings > Grass distant): low cards over all the land past the grass
    // cards, out to grassDistantReach, placed from the world's height map (its grass channel:
    // render/TerrainLight.h). Rings round the camera on a world grid, each ring's spacing
    // double the last; the shader keeps a share of each grid's cards so the number on screen
    // falls smoothly with distance. No CPU work: a few instanced draws. (Eddie, 2026-12-07:
    // "render grass in the far chunks like with the trees with some low res cards")
    //
    // In two halves when there's a far view (FarTerrain): pass 1, with the world, the cards over
    // the voxel chunks; pass 2, inside the far view's own pass (its projection, its depth, before
    // the depth is cleared for the world), the cards past them, so the far trees' pictures and
    // the far hills stand in front of the grass behind them. Pass 0: all of it with the world.
    // Which half a card is in: the far view's mask of the chunks drawn from voxels (uNearMask)
    void drawGrassDistant(int style, glm::vec3 tint, int pass = 0, const glm::mat4* projection = nullptr,
                          GLuint nearMask = 0, glm::ivec2 worldChunks = glm::ivec2(0));

    // Set while the grass through a portal is drawn: that view's projection (its near plane on the far opening)
    const glm::mat4* grassProjection = nullptr;
    void drawGrassCards(GrassField& far, int style, glm::vec3 tint);

    void beginWater();
    void drawWater(const ChunkMesh& mesh, glm::vec3 origin, GLuint lightTex = 0, GLuint canopyTex = 0, GLuint flowTex = 0,
                   GLuint tintTex = 0);
    void endWater() {
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
    }

    void beginPanes();
    void drawPanes(const ChunkMesh& mesh, glm::vec3 origin, GLuint lightTex = 0, GLuint canopyTex = 0, GLuint flowTex = 0,
                   GLuint tintTex = 0) {
        if (!atlasLoaded || !mesh.hasPanes()) return;
        if (!boxInFrustum(origin, origin + glm::vec3((float)VOXEL_DIM))) return;
        bindSection(origin, lightTex, canopyTex, flowTex, tintTex);
        mesh.drawPanes();
    }
    void endPanes() {
        glUniform1i(uniformLoc(shader.id, "uPanePass"), 0);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_CULL_FACE);
    }

    // The section's own textures only (units 1-4), for any of the world's programs
    void bindSectionTextures(GLuint lightTex, GLuint canopyTex, GLuint flowTex, GLuint tintTex);
    void bindSection(glm::vec3 origin, GLuint lightTex, GLuint canopyTex, GLuint flowTex, GLuint tintTex);

    // Call after the last chunk, before any UI
    void endWorldDraw() {
        glBindVertexArray(0);
        glDisable(GL_CULL_FACE);
    }

    // A plain coloured box in the world — a stand-in for
    // anything without a model yet (see BoxRenderer.h).
    // Call after endWorldDraw() and before any UI.
    void drawBox(glm::vec3 base, glm::vec3 size,
                 float yawDeg, glm::vec3 color) {
        boxRenderer.draw(projMatrix * viewMatrix,
                         base, size, yawDeg, color);
        drawCallCount++;
    }

    UIRenderer* getUIRenderer() override {
        return &uiRenderer;
    }

    bool loadAtlas(const std::string& path,
                   int tileSize,
                   int cols) override;

    void setWireframe(bool enabled) override {
        wireframe = enabled;
    }

    void setFogEnabled(bool enabled) override {
        fogEnabled = enabled;
        // TODO M8 — pass to shader uniform
    }

    void setFogDistance(float dist) override {
        fogDistance = dist;
        // TODO M8 — pass to shader uniform
    }

    int getDrawCalls()   const override { return drawCallCount; }
    int getVertexCount() const override { return vertexCount; }
    int getFacesSkipped() const { return facesSkipped; }
    int getScreenWidth() const override { return width; }
    int getScreenHeight()const override { return height; }

    // Direct shader access for main loop
    Shader& getShader() { return shader; }

    // ── Sky and distance haze ─────────────────────────────
    // The sky is the fog colour, so far land fades into it.
    // Density: about 75% haze at 12,000 voxels (4,000 ft).
    static constexpr glm::vec3 FOG_COLOR   = glm::vec3(0.58f, 0.72f, 0.93f);
    static constexpr float     FOG_DENSITY = 1.15e-4f;
    // The fog used this frame: thicker than FOG_DENSITY when
    // the render distance is short, so the world fades out
    // before it ends. Set by main from the settings.
    static inline float        fogDensity  = FOG_DENSITY;

    const glm::mat4& getViewMatrix() const { return viewMatrix; }
    // Inside the world pass (after beginWorldDraw): draw with another
    // projection than the one culling went by (a portal's view: the
    // near plane leaned onto the far opening, render/PortalView.h)
    // ── Occlusion culling (gSettings.occlusion) ───────────
    // Each section in view gets a query after the world pass: its box
    // drawn against the depth buffer (nothing written), "any sample
    // passed?". The answer is read a frame or two later, never waited
    // for; a section none of whose box showed isn't drawn until a query
    // says it shows again (a frame late: a section coming out from
    // behind a hill can pop in for a frame). The one round the camera,
    // and one with no answer yet, always draw.
    //   occludedSection   before drawing: skip it?
    //   queueOcclusion    it's in view: test it after the pass
    //   runOcclusion      after the world pass: the queries
    struct OccQuery { GLuint q = 0; bool visible = true, pending = false; uint32_t used = 0; };
    std::unordered_map<uint64_t, OccQuery> occ;
    std::vector<std::pair<uint64_t, glm::vec3>> occTests;
    uint32_t occFrame = 0;
    int occSkipped = 0;
    static uint64_t sectionKey(int cx, int sy, int cz) {
        return ((uint64_t)(uint32_t)cx << 40) ^ ((uint64_t)(uint32_t)cz << 8) ^ (uint64_t)(uint32_t)sy;
    }
    bool sectionInView(glm::vec3 origin) const { return boxInFrustum(origin, origin + glm::vec3((float)VOXEL_DIM)); }
    bool occludedSection(uint64_t key, glm::vec3 origin);
    void queueOcclusion(uint64_t key, glm::vec3 origin) { occTests.push_back({ key, origin }); }
    void runOcclusion(const glm::mat4& viewProj);
    // ── Render scale (gSettings.renderScale) ─────────────
    // The 3D scene is drawn into an offscreen buffer the window's size,
    // using only a part of it (scale × scale), then stretched over the
    // window before the HUD, which stays sharp. Fewer pixels to shade on
    // a weak GPU. "Auto" times the scene on the GPU and steers the scale
    // between AUTO_MIN and 1 to fit a 60 fps frame.
    //   beginScene(scale)   before the scene: draw into the buffer (1: the window itself)
    //   endScene()          after it: onto the window
    //   sceneW/H            the part drawn into (the window's size at 1)
    //   targetW/H           the whole buffer (for passes that size their own)
    static constexpr float AUTO_MIN = 0.5f, AUTO_BUDGET_MS = 13.0f, AUTO_SLACK_MS = 9.0f;
    float autoScale = 1.0f;
    int sceneW() const { return sceneActive ? sw : width; }
    int sceneH() const { return sceneActive ? sh : height; }
    int targetW() const { return sceneActive ? tw : width; }
    int targetH() const { return sceneActive ? th : height; }
    // the scale for a setting (0 full, 1 auto, 2.. fixed)
    float scaleFor(int setting) const {
        static const float fixed[] = { 1.0f, 1.0f, 0.85f, 0.7f, 0.5f };
        if (setting == 1) return autoScale;
        return fixed[std::clamp(setting, 0, 4)];
    }
    void beginScene(float scale, bool timeIt);
    // The sky walls (blocks.toml sky_wall): the sky just drawn, copied for chunk.frag to show on their faces
    // (unit 23). Call after the sky, before the world; on: Settings > Sky walls is Sky and this world has them
    // (with it off, or not called this frame, they draw their tile)
    void copySky(bool on);
    void endScene();
    float sceneMs() const { return lastSceneMs; }

    // Everything drawn again (the world changed under it: a new world, a teleport)
    void resetOcclusion() { for (auto& [k, o] : occ) { o.visible = true; } }
    // Called before the sections: a camera that jumped (a teleport, a
    // portal) starts again with everything shown
    glm::vec3 occCam{ 0.0f };
    void occlusionFrom(glm::vec3 cam) {
        if (glm::length(cam - occCam) > 12.0f) resetOcclusion();
        occCam = cam;
    }
    int occludedLastFrame() const { return occSkipped; }   // (read at the frame's end)

    // More planes to cull sections by, until the next beginWorldDraw:
    // a portal view only sees through its opening
    void narrowFrustum(const glm::vec4* planes, int n) {
        for (int i = 0; i < n && frustumPlanes < 11; i++) frustum[frustumPlanes++] = planes[i];
    }
    void overrideProjection(const glm::mat4& p);

    // A block's colour seen from far away: the average of its
    // top tile in the atlas
    glm::u8vec3 tileAverage(int tx, int ty) const { return atlas.averageColor(tx, ty); }

private:
    Shader      shader;
    Shader      smoothShader;                 // the smooth ground (render/SmoothMesher.h)
    Shader      cardShader;                   // leaf cards (render/LeafCards.h)
    GLint       cLocOrigin = -1, cLocProjection = -1;
    Shader      crownShader;                  // the crowns' soft middles (render/CrownMesher.h)
    Shader      grassShader;                  // grass blades round the camera (render/GrassField.h)
    GLuint      grassVao = 0;                 // (empty: the blades come from their numbers)
    Shader      grassCardShader;              // grass cards past the blades (shaders/grasscard.*)
    Shader      grassFarShader;               // the distant grass (shaders/grassfar.vert + grasscard.frag)
    GLuint      grassCardTex = 0;             // the clumps, a layer each (data/textures/grass_cards.png)
    int         grassCardLayers = 0;
    GLuint      grassTileBuf = 0, grassTileTex = 0;   // the blade tiles drawn this frame (drawGrass), unit 22
    GLint       paintClass[256] = {};         // each atlas tile's painted material (setGroundPaint)                 // the field's map (RGBA32F: top, flags, its world x, z)
    GLuint      skyCopyTex = 0, skyCopyFbo = 0;   // copySky: the sky behind the world this frame
    int         skyCopyW = 0, skyCopyH = 0;
    bool        skyWalls = false;
    Shader      depthShader;                  // the sun's maps, solid cubes: chunk.vert + shaders/shadow.frag (depth only)
    GLint       dLocOrigin = -1;
    GLint       kLocOrigin = -1, kLocProjection = -1;
    GLuint      cardTex = 0;                  // the leaf clusters, a layer a variant (data/textures/leaf_cards.png)
    GLuint      barkTex = 0;                  // the bark patterns, a layer each (data/textures/bark.png; unit 12 during the world's solids)
    GLuint      groundTex = 0;                // the ground's patterns, a layer each (data/textures/ground.png; unit 17)
    GLint       groundLook[256] = {};         // each atlas tile's: 0 none, 1 + its entry in groundLooks (setGroundLooks)
    GLfloat     groundLooks[MAX_GROUND_LOOKS * 4] = {};   // an entry: its tint (rgb), its layer
    // a strip of square pictures as a texture array, a layer each (the leaf clusters, the grass clumps); its layer count
    int loadCardTexture(const char* path, GLuint& tex);
    GLint       sLocOrigin = -1, sLocSlots = -1, sLocProjection = -1;
    AtlasTexture atlas;
    DetailTextures detail;          // the detailed blocks' pictures (game/DetailedBlocks.h)
    UIRenderer  uiRenderer;
    BoxRenderer boxRenderer;

    glm::mat4   viewMatrix = glm::mat4(1.0f);
    glm::mat4   projMatrix = glm::mat4(1.0f);

    // A 1³ light texture of open sky, for sections whose light
    // isn't baked yet
    GLuint fullSky = 0;
    GLuint noCanopy = 0;
    GLuint noFlow = 0;
    GLuint noFlowTexture();
    GLuint noCanopyTexture();
    GLuint clearTint = 0;
    GLuint clearTintTexture();
    GLuint fullSkyTexture();
    GLint locView = -1, locProjection = -1, locChunkOrigin = -1;
    GLint locAtlas = -1, locTileUV = -1, locVoxelsPerTile = -1;
    GLint locCamPos = -1, locFogColor = -1, locFogDensity = -1;
    glm::vec3 cameraPos = glm::vec3(0.0f);

    // The six planes of the camera's view volume, each stored
    // as (normal, distance). A point is inside when
    // dot(normal, point) + distance >= 0 for all six.
    // (and up to 5 more: narrowFrustum, a portal's opening)
    glm::vec4 frustum[11];
    int frustumPlanes = 6;

    void extractFrustum(const glm::mat4& m);

    // True unless the box is entirely behind one of the planes
    bool boxInFrustum(glm::vec3 lo, glm::vec3 hi) const;

public:
    // What was drawn last frame, by kind (F3): vertices (indices for the
    // indexed meshes: the smooth ground and the crowns) and GL draw calls,
    // for the world pass and each shadow map
    struct DrawStats {
        int cubes = 0, cutout = 0, cardLeaves = 0, cards = 0, crowns = 0, smooth = 0, water = 0;
        int shadow[2] = { 0, 0 };          // vertices into each shadow map
        int shadowSecs[2] = { 0, 0 };      // sections drawn into it
        bool shadowKept[2] = { false, false };   // the map kept from an earlier frame (not redrawn)
        int calls = 0;                     // GL draw calls (world and shadows)
    };
    DrawStats stats, lastStats;
    int farShadowLast = 0;                 // vertices into the far shadow map the last time it was drawn
private:
    int  width         = 1280;
    int  height        = 720;
    int  drawCallCount = 0;
    int  vertexCount   = 0;
    int  facesSkipped  = 0;       // solid vertices not drawn this frame: their faces all faced away (ChunkMesh::drawOpaque)
    GLuint sceneFbo = 0, sceneColor = 0, sceneDepth = 0;
    PostFx post;
    bool   usePost = false;
public:
    bool   postOn = true;                // Settings > Glow (main sets it each frame)
private:
    int    tw = 0, th = 0, sw = 0, sh = 0;
    bool   sceneActive = false, timing = false, qOpen = false;
    GLuint sceneQ[4] = {};
    bool   sceneQBusy[4] = {};
    int    qAt = 0, steerFrames = 0;
    float  steerSum = 0.0f, lastSceneMs = 0.0f;
    void makeSceneTarget();
    // Auto scale: half a second of scene times, then a small step
    void steer(float ms);
    GLuint occProg = 0, occVao = 0, occVbo = 0;
    void makeOccProgram();
    bool atlasLoaded   = false;
    bool wireframe     = false;
    bool fogEnabled    = false;
    float fogDistance  = 256.0f;
};
