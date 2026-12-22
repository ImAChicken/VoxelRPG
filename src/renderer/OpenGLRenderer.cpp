// OpenGLRenderer.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "OpenGLRenderer.h"

auto OpenGLRenderer::init(int screenW, int screenH) -> bool {
        width  = screenW;
        height = screenH;

        glViewport(0, 0, width, height);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        if (!shader.load("shaders/chunk.vert",
                         "shaders/chunk.frag")) {
            std::cerr << "OpenGLRenderer: shader load failed\n";
            return false;
        }

        // bloom and soft highlights after the scene (render/PostFx.h; Settings > Glow)
        post.init();

        // leaf cards (render/LeafCards.h): their shader and the clusters' picture
        if (!cardShader.load("shaders/leaves.vert", "shaders/leaves.frag"))
            std::cerr << "OpenGLRenderer: leaf card shader failed (leaves stay cubes)\n";
        else {
            cLocOrigin = uniformLoc(cardShader.id, "uChunkOrigin");
            cLocProjection = uniformLoc(cardShader.id, "uProjection");
            loadCardTexture("data/textures/leaf_cards.png", cardTex);
        }

        // the crowns' soft middles under the cards (render/CrownMesher.h)
        if (!depthShader.load("shaders/chunk.vert", "shaders/shadow.frag"))
            std::cerr << "OpenGLRenderer: shadow depth shader failed (the solid cubes cast with the world's own)\n";
        else dLocOrigin = uniformLoc(depthShader.id, "uChunkOrigin");
        // grass blades round the camera (render/GrassField.h)
        if (!grassShader.load("shaders/grass.vert", "shaders/grass.frag"))
            std::cerr << "OpenGLRenderer: grass shader failed (no grass blades)\n";
        glGenVertexArrays(1, &grassVao);
        // grass cards past the blades (shaders/grasscard.*; Settings > Grass far)
        if (!grassCardShader.load("shaders/grasscard.vert", "shaders/grasscard.frag"))
            std::cerr << "OpenGLRenderer: grass card shader failed (no grass cards)\n";
        else grassCardLayers = loadCardTexture("data/textures/grass_cards.png", grassCardTex);
        // the distant grass: the same pictures, placed from the world's height map (shaders/grassfar.vert)
        if (!grassFarShader.load("shaders/grassfar.vert", "shaders/grasscard.frag"))
            std::cerr << "OpenGLRenderer: distant grass shader failed (no distant grass)\n";
        if (!crownShader.load("shaders/crown.vert", "shaders/crown.frag"))
            std::cerr << "OpenGLRenderer: crown shader failed (no blobs under the leaf cards)\n";
        else {
            kLocOrigin = uniformLoc(crownShader.id, "uChunkOrigin");
            kLocProjection = uniformLoc(crownShader.id, "uProjection");
        }

        // the smooth ground (render/SmoothMesher.h): its own shader
        if (!smoothShader.load("shaders/smooth.vert", "shaders/smooth.frag"))
            std::cerr << "OpenGLRenderer: smooth ground shader failed (the ground stays cubes)\n";
        else {
            sLocOrigin = uniformLoc(smoothShader.id, "uChunkOrigin");
            sLocSlots  = uniformLoc(smoothShader.id, "uSlots");
            sLocProjection = uniformLoc(smoothShader.id, "uProjection");
            // the round trunks' bark patterns (tools/gen_bark_textures.py), wrapping round and along
            if (loadCardTexture("data/textures/bark.png", barkTex) > 0) {
                glBindTexture(GL_TEXTURE_2D_ARRAY, barkTex);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
                glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
            }
            // the ground's patterns (tools/gen_ground_textures.py; a resource pack's own first),
            // lying flat and wrapping both ways
            if (loadCardTexture(gResourcePacks.textureFile("ground.png").string().c_str(), groundTex) > 0) {
                glBindTexture(GL_TEXTURE_2D_ARRAY, groundTex);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
                glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
            }
        }

        // Look the uniforms up once instead of every draw call
        locView        = uniformLoc(shader.id, "uView");
        locProjection  = uniformLoc(shader.id, "uProjection");
        locChunkOrigin = uniformLoc(shader.id, "uChunkOrigin");
        locAtlas       = uniformLoc(shader.id, "uAtlas");
        locTileUV      = uniformLoc(shader.id, "uTileUV");
        locVoxelsPerTile =
            uniformLoc(shader.id, "uVoxelsPerTile");
        locCamPos      = uniformLoc(shader.id, "uCamPos");
        locFogColor    = uniformLoc(shader.id, "uFogColor");
        locFogDensity  = uniformLoc(shader.id, "uFogDensity");

        if (!uiRenderer.init(screenW, screenH)) {
            std::cerr << "OpenGLRenderer: UI init failed\n";
            return false;
        }

        if (!uiRenderer.loadFont()) {
            std::cerr << "OpenGLRenderer: font load failed\n";
            return false;
        }

        if (!boxRenderer.init()) {
            std::cerr << "OpenGLRenderer: box renderer init failed\n";
            return false;
        }

        std::cout << "OpenGLRenderer initialized "
                  << screenW << "x" << screenH << "\n";
        return true;
    }

auto OpenGLRenderer::beginFrame() -> void {
        lastStats = stats;
        if (stats.shadow[1] > 0) farShadowLast = stats.shadow[1];
        stats = DrawStats();
        drawCallCount  = 0;
        vertexCount    = 0;
        facesSkipped   = 0;
        occSkipped = 0;

        glClearColor(FOG_COLOR.r, FOG_COLOR.g, FOG_COLOR.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT |
                GL_DEPTH_BUFFER_BIT);

        if (wireframe)
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        else
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }

auto OpenGLRenderer::beginWorldDraw() -> void {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);

        // Chunk meshes are wound counter-clockwise when seen
        // from outside, so the inside faces can be skipped.
        // Roughly halves the pixels the GPU has to fill.
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);

        if (smoothShader.id) { smoothShader.use(); frameUniforms(smoothShader.id); }
        if (cardShader.id) { cardShader.use(); frameUniforms(cardShader.id); glUniform1i(uniformLoc(cardShader.id, "uCards"), 9); }
        if (crownShader.id) { crownShader.use(); frameUniforms(crownShader.id); }
        shader.use();
        frameUniforms(shader.id);
        atlas.bind(0);
        atlas.bindTiles(5); atlas.bindHeights(19); detail.bind(20, 21);
        glActiveTexture(GL_TEXTURE9); glBindTexture(GL_TEXTURE_2D_ARRAY, cardTex); glActiveTexture(GL_TEXTURE0);
        glActiveTexture(GL_TEXTURE12); glBindTexture(GL_TEXTURE_2D_ARRAY, barkTex); glActiveTexture(GL_TEXTURE0);
        glActiveTexture(GL_TEXTURE17); glBindTexture(GL_TEXTURE_2D_ARRAY, groundTex); glActiveTexture(GL_TEXTURE0);

        extractFrustum(projMatrix * viewMatrix);
    }

auto OpenGLRenderer::frameUniforms(GLuint p) -> void {
        glUniformMatrix4fv(uniformLoc(p, "uView"), 1, GL_FALSE,
                           glm::value_ptr(viewMatrix));
        glUniformMatrix4fv(uniformLoc(p, "uProjection"), 1, GL_FALSE,
                           glm::value_ptr(projMatrix));

        // Texture tiling: how big one atlas tile is in UVs,
        // and how many voxels it stretches over
        glUniform1i(uniformLoc(p, "uAtlas"), 0);
        glUniform2f(uniformLoc(p, "uTileUV"), atlas.tileU(), atlas.tileV());
        glUniform1f(uniformLoc(p, "uVoxelsPerTile"), atlas.voxelsPerTile());
        glUniform3f(uniformLoc(p, "uCamPos"), cameraPos.x, cameraPos.y, cameraPos.z);
        {   // light and haze for this frame (render/Sky.h)
            const FrameLight& fl = gFrameLight;
            auto v3 = [&](const char* n, glm::vec3 v) { glUniform3f(uniformLoc(p, n), v.x, v.y, v.z); };
            auto f1 = [&](const char* n, float v) { glUniform1f(uniformLoc(p, n), v); };
            v3("uSkyLight", fl.sky.skyLight); v3("uLightDir", fl.sky.lightDir()); v3("uAmbient", fl.sky.ambient);
            v3("uFogHorizon", fl.sky.horizon); v3("uFogSunGlow", fl.sky.sunGlow); v3("uSunDir", fl.sky.sunDir);
            f1("uFogDensity", fl.fogDensity); f1("uSeamStart", fl.seamStart); f1("uSeamEnd", fl.seamEnd);
            glUniform1i(uniformLoc(p, "uSubmerged"), fl.submerged ? (fl.underwater ? 2 : 1) : 0);
            glUniform1i(uniformLoc(p, "uCoastal"), fl.coastal ? 1 : 0);
            glUniform1i(uniformLoc(p, "uOutdoorLights"), fl.outdoorLights ? 1 : 0);
            f1("uSeamHaze", fl.seamHaze); f1("uNight", fl.sky.night);
            fl.corruptUniforms([&](const char* n) { return uniformLoc(p, n); });   // (shaders/corrupt.glsl: world/Corruption.h)
            // plants: off-grid, rounded light and wind (render/Wind.h), or plain
            double now = glfwGetTime();
            wind::Now w = wind::at(now);
            f1("uTime", (float)std::fmod(now, 3600.0));
            glUniform3f(uniformLoc(p, "uWind"), w.dir.x, w.dir.y, w.strength);
            glUniform1i(uniformLoc(p, "uPlantStyle"), gSettings.plantStyle);
            glUniform1i(uniformLoc(p, "uPlantFacing"), gSettings.plantFacing);
            glUniform1i(uniformLoc(p, "uPlantNormals"), gSettings.plantSlope);
            glUniform1i(uniformLoc(p, "uLightCurve"), gSettings.lightCurve);
            // water: moving along its flow (world/LightBake.h flow), or plain
            glUniform1i(uniformLoc(p, "uFlow"), 3);
            glUniform1i(uniformLoc(p, "uWaterStyle"), gSettings.waterStyle);
            glUniform1i(uniformLoc(p, "uFloatPlants"), gSettings.waterStyle == 2 && gSettings.waterPlants == 1 ? 1 : 0);
            {
                FaceUV wf = gResourcePacks.getFaceUV("water");
                glUniform4f(uniformLoc(p, "uWaterTiles"), (float)wf.topX, (float)wf.topY, (float)wf.sideX, (float)wf.sideY);
            }
            glUniform1i(uniformLoc(p, "uTiles"), 5);
            glUniform1i(uniformLoc(p, "uHeights"), 19);   // a pack's drawn heights (AtlasTexture::loadHeights; Surface depth)
            glUniform1i(uniformLoc(p, "uDetail"), 20);    // the detailed blocks' pictures and depth (render/DetailTextures.h)
            glUniform1i(uniformLoc(p, "uDetailH"), 21);
            detail.uniforms(p);
            glUniform1i(uniformLoc(p, "uBark"), 12);     // (unit 12 is the water's reflection later in the frame; the world's solids come first)
            // the painted ground (shaders/paint.glsl; Settings > Ground look)
            glUniform1i(uniformLoc(p, "uGroundPaint"), gSettings.groundPaint);
            glUniform1i(uniformLoc(p, "uBlockTint"), gSettings.blockTint);
            glUniform1i(uniformLoc(p, "uRelief"), gSettings.relief);
            glUniform1iv(uniformLoc(p, "uPaintClass"), 256, paintClass);
            // the ground's patterns (Settings > Ground detail): each atlas tile's (setGroundLooks)
            glUniform1i(uniformLoc(p, "uGround"), 17);
            glUniform1i(uniformLoc(p, "uGroundDetail"), groundTex ? gSettings.groundDetail : 0);
            glUniform1iv(uniformLoc(p, "uGroundLook"), 256, groundLook);
            glUniform4fv(uniformLoc(p, "uGroundLooks"), MAX_GROUND_LOOKS, groundLooks);
            // the grass past its cards takes on its colour from afar (smooth.frag; Settings > Grass far off)
            {
                const int gs = gSettings.grassStyle;
                const float reach = gs <= 0 ? 0.0f : gSettings.grassCards == 1 ? grassCardReach(gs) : grassReach(gs);
                if (gSettings.grassFarLook == 1 && gSettings.groundPaint == 1) glUniform2f(uniformLoc(p, "uGrassFar"), reach * 0.7f, std::max(reach, 1.0f));
                else glUniform2f(uniformLoc(p, "uGrassFar"), -1.0f, -1.0f);
            }
            // the eye over the ground past standing height: the grass's distances count it (grassLift; chunk.frag's
            // placed plants coming back, chunk.vert's facing pictures, smooth.frag's far colour, as the grass shaders)
            glUniform1f(uniformLoc(p, "uGrassLift"), grassLift);
            // placed grass and flowers drawn by the grass shader this near (0: their sprites)
            glUniform1f(uniformLoc(p, "uPlantReach"), gSettings.plantPaint == 1 && gSettings.grassStyle > 0 ? plantReach(gSettings.grassStyle) : 0.0f);
            // past it, the sprites in the grass shader's look (chunk.frag paintedPlant): the clumps on unit 15
            glUniform1i(uniformLoc(p, "uPlantLook"), gSettings.plantPaint == 1 && grassCardTex ? 1 : 0);
            glUniform1i(uniformLoc(p, "uGrassCards"), 15);
            glUniform1i(uniformLoc(p, "uGrassCardLayers"), grassCardLayers);
            if (grassCardTex) { glActiveTexture(GL_TEXTURE15); glBindTexture(GL_TEXTURE_2D_ARRAY, grassCardTex); glActiveTexture(GL_TEXTURE0); }
            glUniform1i(uniformLoc(p, "uAO"), gSettings.aoStyle);
            glUniform1i(uniformLoc(p, "uVegetationShader"), gSettings.vegetationShader);
            glUniform1i(uniformLoc(p, "uLeafStyle"), gSettings.leafStyle);
            glUniform1f(uniformLoc(p, "uCardRange"), cardRange());
            glUniform1i(uniformLoc(p, "uTexFilter"), atlas.arrayId ? gSettings.texFilter : 0);
            glUniform1i(uniformLoc(p, "uAtlasCols"), atlas.columns());
            glUniform1i(uniformLoc(p, "uLight"), 1);
            glUniform1i(uniformLoc(p, "uCanopy"), 2);
            glUniform1i(uniformLoc(p, "uTint"), 4);
            glUniform1i(uniformLoc(p, "uPanePass"), 0);
            glUniform1i(uniformLoc(p, "uShadowPass"), 0);
            {   // the sky walls (copySky): their tile marks them
                const FaceUV sw = gResourcePacks.getFaceUV("sky_wall");
                const bool known = gRegistry.getIDByName("sky_wall") != 0;
                glUniform2f(uniformLoc(p, "uSkyTile"), known ? (float)sw.sideX : -1.0f, known ? (float)sw.sideY : -1.0f);
                glUniform1i(uniformLoc(p, "uSkyWalls"), skyWalls ? 1 : 0);
                glUniform1i(uniformLoc(p, "uSkyCopy"), 23);
            }
            // the water's look (Settings > Water look): toon layers; the scene's
            // depth only in the world's own water pass (beginWater)
            glUniform1i(uniformLoc(p, "uWaterLook"), gSettings.waterLook);
            glUniform1i(uniformLoc(p, "uWaterFalls"), gSettings.waterFalls);
            glUniform1i(uniformLoc(p, "uDepthOn"), 0);
            glUniform1i(uniformLoc(p, "uSceneDepth"), 10);
            glUniform1i(uniformLoc(p, "uBodyFoam"), 24);
            glUniform1i(uniformLoc(p, "uRefl0"), 11);
            glUniform1i(uniformLoc(p, "uRefl1"), 12);
            glUniform1i(uniformLoc(p, "uRefl2"), 13);
            glUniform1i(uniformLoc(p, "uReflOn"), gSkyRefl.on ? 1 : 0);
            glUniform3f(uniformLoc(p, "uReflW"), gSkyRefl.w.x, gSkyRefl.w.y, gSkyRefl.w.z);
            glUniform3f(uniformLoc(p, "uReflTurn"), gSkyRefl.turn.x, gSkyRefl.turn.y, gSkyRefl.turn.z);
            if (gSkyRefl.on)
                for (int k = 0; k < 3; k++) { glActiveTexture(GL_TEXTURE11 + k); glBindTexture(GL_TEXTURE_2D, gSkyRefl.tex[k]); }
            glActiveTexture(GL_TEXTURE0);
            terrainlight::bindFrame(p);
        }
    }

auto OpenGLRenderer::drawMesh(const ChunkMesh& mesh, glm::vec3 origin, GLuint lightTex, GLuint canopyTex, GLuint flowTex,
                  GLuint tintTex) -> void {
        if (!atlasLoaded || mesh.isEmpty()) return;

        glm::vec3 size((float)VOXEL_DIM);
        if (!boxInFrustum(origin, origin + size)) return;
        bindSection(origin, lightTex, canopyTex, flowTex, tintTex);

        const int cubesDrawn = (int)mesh.drawOpaque(cameraPos - origin);
        const int skipped = (int)mesh.opaqueVertices() - cubesDrawn;
        facesSkipped += skipped;
        stats.cubes += cubesDrawn; stats.calls++;

        // leaf cards: their own shader for a moment, two-sided; only within
        // their reach (past it the leaf blocks are the trees: shaders/chunk.frag)
        const float near = cardDist(origin);
        const bool cardsHere = mesh.hasCards() && cardShader.id && cardTex && near < cardRange();
        // first the crowns' soft middles (they hide what's behind them: the
        // cards on the crowns' far sides, the trunks, the ground)
        // (past the cards' reach, Settings > Far trees: Blobs puts the blob there
        // in place of the leaf cubes: solid, cheaper than the cut-out leaves)
        const bool farBlob = !cardsHere && gSettings.farTrees == 1 && gSettings.leafStyle == 2 && mesh.hasCrown() && crownShader.id;
        if ((cardsHere || farBlob) && mesh.hasCrown() && crownShader.id) {
            crownShader.use();
            glUniform3f(kLocOrigin, origin.x, origin.y, origin.z);
            mesh.drawCrown();
            shader.use();
            stats.crowns += (int)mesh.crownIndices(); stats.calls++;
        }
        if (cardsHere) {
            cardShader.use();
            glUniform3f(cLocOrigin, origin.x, origin.y, origin.z);
            glDisable(GL_CULL_FACE);
            stats.cards += (int)mesh.drawCards(cameraPos - origin, cardShare(near)); stats.calls++;
            glEnable(GL_CULL_FACE);
            shader.use();
        }
        // the smooth ground: its own shader for a moment
        if (mesh.hasSmooth() && smoothShader.id) {
            smoothShader.use();
            glUniform3f(sLocOrigin, origin.x, origin.y, origin.z);
            GLint sl[32];
            const auto& S = mesh.smoothSlots();
            for (int k = 0; k < 32; k++) sl[k] = S[k / 4][k % 4];
            glUniform4iv(sLocSlots, 8, sl);
            mesh.drawSmooth();
            shader.use();
            stats.smooth += (int)mesh.smoothIndices(); stats.calls++;
        }

        // the water's top with waves: here only where there's no later water
        // pass (a portal's view); the world's own comes after everything solid
        if (waterInline && mesh.hasWater()) {
            glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            mesh.drawWater();
        }

        // Leaves: two-sided, so the far side of a canopy
        // shows through the gaps in the near side
        // (the leaf cubes under cards: near, the crowns and cards stand in for
        // them (chunk.frag throws their pixels away anyway), so they're left out:
        // Settings > Leaf cubes near: Skipped; past the reach with Far trees:
        // Blobs, the blob instead)
        if (mesh.hasCutout()) {
            const bool skipCarded = (cardsHere && gSettings.nearLeafCubes == 1) || farBlob;
            glDisable(GL_CULL_FACE);
            const int n = (int)mesh.drawCutout(!skipCarded);
            glEnable(GL_CULL_FACE);
            const int carded = skipCarded ? 0 : (int)mesh.cardLeafVertices();
            stats.cutout += n - carded; stats.cardLeaves += carded; stats.calls++;
        }

        drawCallCount++;
        vertexCount += (int)mesh.vertexCount() - skipped;
    }

auto OpenGLRenderer::drawWorldByKind(const std::vector<WorldSec>& secs) -> void {
        if (!atlasLoaded) return;
        static std::vector<const WorldSec*> in;
        in.clear();
        for (const WorldSec& q : secs)
            if (!q.mesh->isEmpty() && boxInFrustum(q.origin, q.origin + glm::vec3((float)VOXEL_DIM))) in.push_back(&q);
        // the cubes
        shader.use();
        for (const WorldSec* q : in) {
            const ChunkMesh& mesh = *q->mesh;
            bindSection(q->origin, q->light, q->canopy, q->flow, q->tint);
            const int drawn = (int)mesh.drawOpaque(cameraPos - q->origin);
            const int skipped = (int)mesh.opaqueVertices() - drawn;
            facesSkipped += skipped;
            stats.cubes += drawn; stats.calls++;
            drawCallCount++;
            vertexCount += (int)mesh.vertexCount() - skipped;
        }
        // the smooth ground
        if (smoothShader.id) {
            smoothShader.use();
            for (const WorldSec* q : in) {
                const ChunkMesh& mesh = *q->mesh;
                if (!mesh.hasSmooth()) continue;
                bindSectionTextures(q->light, q->canopy, q->flow, q->tint);
                glUniform3f(sLocOrigin, q->origin.x, q->origin.y, q->origin.z);
                GLint sl[32];
                const auto& S = mesh.smoothSlots();
                for (int k = 0; k < 32; k++) sl[k] = S[k / 4][k % 4];
                glUniform4iv(sLocSlots, 8, sl);
                mesh.drawSmooth();
                stats.smooth += (int)mesh.smoothIndices(); stats.calls++;
            }
        }
        auto cardsHereOf = [&](const ChunkMesh& mesh, glm::vec3 origin) {
            return mesh.hasCards() && cardShader.id && cardTex && cardDist(origin) < cardRange();
        };
        auto farBlobOf = [&](const ChunkMesh& mesh, bool cardsHere) {
            return !cardsHere && gSettings.farTrees == 1 && gSettings.leafStyle == 2 && mesh.hasCrown() && crownShader.id;
        };
        // the crowns' blobs (near: under the cards; far, with Far trees: Blobs, for the leaf cubes)
        if (crownShader.id) {
            crownShader.use();
            for (const WorldSec* q : in) {
                const ChunkMesh& mesh = *q->mesh;
                if (!mesh.hasCrown()) continue;
                const bool cardsHere = cardsHereOf(mesh, q->origin);
                if (!cardsHere && !farBlobOf(mesh, cardsHere)) continue;
                bindSectionTextures(q->light, q->canopy, q->flow, q->tint);
                glUniform3f(kLocOrigin, q->origin.x, q->origin.y, q->origin.z);
                mesh.drawCrown();
                stats.crowns += (int)mesh.crownIndices(); stats.calls++;
            }
        }
        glDisable(GL_CULL_FACE);
        // the cards
        if (cardShader.id && cardTex) {
            cardShader.use();
            for (const WorldSec* q : in) {
                const ChunkMesh& mesh = *q->mesh;
                if (!cardsHereOf(mesh, q->origin)) continue;
                bindSectionTextures(q->light, q->canopy, q->flow, q->tint);
                glUniform3f(cLocOrigin, q->origin.x, q->origin.y, q->origin.z);
                stats.cards += (int)mesh.drawCards(cameraPos - q->origin, cardShare(cardDist(q->origin))); stats.calls++;
            }
        }
        // the cut-outs (leaves, plants; the leaf cubes under cards as drawMesh decides)
        shader.use();
        for (const WorldSec* q : in) {
            const ChunkMesh& mesh = *q->mesh;
            if (!mesh.hasCutout()) continue;
            const bool cardsHere = cardsHereOf(mesh, q->origin);
            const bool skipCarded = (cardsHere && gSettings.nearLeafCubes == 1) || farBlobOf(mesh, cardsHere);
            bindSection(q->origin, q->light, q->canopy, q->flow, q->tint);
            const int n = (int)mesh.drawCutout(!skipCarded);
            const int carded = skipCarded ? 0 : (int)mesh.cardLeafVertices();
            stats.cutout += n - carded; stats.cardLeaves += carded; stats.calls++;
        }
        glEnable(GL_CULL_FACE);
    }

auto OpenGLRenderer::beginShadows() -> bool {
        const SkyState& sky = gFrameLight.sky;
        glm::vec3 ld = glm::normalize(sky.lightDir());
        float strength = SkyState::smooth(0.06f, 0.22f, ld.y) * (sky.night > 0.5f ? 0.55f : 1.0f);
        if (gSettings.shadowStyle == 0 || strength <= 0.01f || !atlasLoaded) { gShadows.cascades = 0; gShadows.farValid = false; return false; }
        const bool high = gSettings.shadowStyle == 2;
        gShadows.ensure(high ? 2048 : 1024, 2);
        gShadows.cascades = high ? 2 : 1;
        gShadows.strength = strength;
        // centred a little ahead of the camera (more of the map where it looks)
        glm::vec3 fwd = glm::vec3(glm::inverse(viewMatrix) * glm::vec4(0, 0, -1, 0));
        fwd.y = 0.0f;
        if (glm::length(fwd) > 0.01f) fwd = glm::normalize(fwd);
        if (high) {
            gShadows.vp[0] = gShadows.cascade(cameraPos + fwd * 20.0f, ld, 48.0f);
            // the far map: redrawn every few frames, or when the camera or the sun
            // has moved enough (Settings > Far shadows); kept, with the matrix it
            // was drawn with, in between
            const glm::vec3 farCenter = cameraPos + fwd * 90.0f;
            farAge++;
            const bool stale = gSettings.shadowFar == 0 || !gShadows.farValid || farAge >= FAR_EVERY
                            || glm::length(farCenter - farDrawnAt) > 12.0f || glm::dot(ld, farDrawnDir) < 0.99996f;
            farRedraw = stale;
            if (stale) {
                gShadows.vp[1] = gShadows.cascade(farCenter, ld, 200.0f);
                farDrawnAt = farCenter; farDrawnDir = ld; farAge = 0;
                gShadows.farValid = true;
            }
        } else {
            gShadows.farValid = false;
            gShadows.vp[0] = gShadows.cascade(cameraPos + fwd * 40.0f, ld, 96.0f);
        }
        shadowLightPoint = cameraPos + ld * 100000.0f;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &shadowPrevFbo);
        glGetIntegerv(GL_VIEWPORT, shadowPrevView);
        glGetIntegerv(GL_DRAW_BUFFER, &shadowPrevDraw);
        glGetIntegerv(GL_READ_BUFFER, &shadowPrevRead);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDisable(GL_CULL_FACE);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.5f, 2.0f);
        atlas.bind(0);
        atlas.bindTiles(5); atlas.bindHeights(19); detail.bind(20, 21);
        glActiveTexture(GL_TEXTURE9); glBindTexture(GL_TEXTURE_2D_ARRAY, cardTex); glActiveTexture(GL_TEXTURE0);
        return true;
    }

auto OpenGLRenderer::beginShadowLayer(int c) -> void {
        gShadows.beginLayer(c);
        shadowLayer = c;
        const glm::mat4 I(1.0f);
        auto set = [&](GLuint p) {
            glUseProgram(p);
            frameUniforms(p);
            glUniformMatrix4fv(uniformLoc(p, "uView"), 1, GL_FALSE, glm::value_ptr(I));
            glUniformMatrix4fv(uniformLoc(p, "uProjection"), 1, GL_FALSE, glm::value_ptr(gShadows.vp[c]));
            glUniform1i(uniformLoc(p, "uShadowPass"), 1);
        };
        if (smoothShader.id) set(smoothShader.id);
        if (cardShader.id) { set(cardShader.id); glUniform1i(uniformLoc(cardShader.id, "uCards"), 9); }
        if (crownShader.id) set(crownShader.id);
        if (depthShader.id) set(depthShader.id);
        set(shader.id);
        extractFrustum(gShadows.vp[c]);
    }

auto OpenGLRenderer::cardShare(float dist) -> float {
        if (gSettings.cardDensity == 0) return 1.0f;
        const float reach = std::min(cardRange(), CARD_RANGE);
        const float t = std::clamp((dist - 48.0f) / std::max(reach - 48.0f, 1.0f), 0.0f, 1.0f);
        // past 300 (Card reach: All) still fewer, as a tree gets smaller on screen: half at
        // 300, a quarter at 600, never under 15% (the blob under them fills in, and
        // shaders/leaves.frag draws each card's leaves fuller far off)
        if (dist > reach) return std::max(0.15f, 0.33f * reach / dist * (1.0f + 0.5f * std::clamp((dist - reach) / 200.0f, 0.0f, 1.0f)));   // (half again by 500: leaves.frag drops the deep ones there)
        return 1.0f - 0.67f * t;
    }

auto OpenGLRenderer::beginShadowPart(int part) -> void {
        shadowPart = part;
        if (part == SH_SOLID) { if (depthShader.id && gSettings.shadowTrees == 1) depthShader.use(); else shader.use(); }
        else if (part == SH_SMOOTH) { if (smoothShader.id) smoothShader.use(); }
        else if (part == SH_CROWN) { if (crownShader.id) crownShader.use(); }
        else if (part == SH_CARDS) { if (cardShader.id) cardShader.use(); }
        else shader.use();
    }

auto OpenGLRenderer::drawShadow(const ChunkMesh& mesh, glm::vec3 origin) -> void {
        const float near = nearestTo(origin, cameraPos);
        const bool cardsHere = mesh.hasCards() && near < shadowCardRange();
        const bool blobs = gSettings.shadowTrees == 1;
        const bool farMap = shadowLayer == 1;
        int v = 0;
        switch (shadowPart) {
        case SH_SOLID:
            if (mesh.opaqueVertices() == 0) return;
            if (depthShader.id && blobs) glUniform3f(dLocOrigin, origin.x, origin.y, origin.z);
            else bindSection(origin, 0, 0, 0, 0);
            v = (int)mesh.drawOpaque(shadowLightPoint - origin);
            stats.shadowSecs[shadowLayer]++;
            break;
        case SH_SMOOTH: {
            if (!mesh.hasSmooth() || !smoothShader.id) return;
            glUniform3f(sLocOrigin, origin.x, origin.y, origin.z);
            GLint sl[32];
            const auto& S = mesh.smoothSlots();
            for (int k = 0; k < 32; k++) sl[k] = S[k / 4][k % 4];
            glUniform4iv(sLocSlots, 8, sl);
            mesh.drawSmooth();
            v = (int)mesh.smoothIndices();
            break;
        }
        case SH_CROWN:
            if (!mesh.hasCrown() || !crownShader.id || !cardsHere) return;
            glUniform3f(kLocOrigin, origin.x, origin.y, origin.z);
            mesh.drawCrown();
            v = (int)mesh.crownIndices();
            break;
        case SH_LEAVES: {
            if (!mesh.hasCutout()) return;
            const bool blobHere = cardsHere && mesh.hasCrown();
            bindSection(origin, 0, 0, 0, 0);
            if (!blobs) v = (int)mesh.drawCutout();
            else v = (int)mesh.drawCutoutLeaves(!blobHere);    // (no plants; the blob for the leaf cubes under cards)
            if (v == 0) return;
            break;
        }
        case SH_CARDS:
            if (!mesh.hasCards() || !cardShader.id || !cardTex || farMap || !cardsHere) return;
            glUniform3f(cLocOrigin, origin.x, origin.y, origin.z);
            v = (int)mesh.drawCards(shadowLightPoint - origin, cardShare(near));
            break;
        }
        stats.calls++;
        stats.shadow[shadowLayer] += v;
    }

auto OpenGLRenderer::endShadows() -> void {
        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)shadowPrevFbo);
        glDrawBuffer((GLenum)shadowPrevDraw);
        glReadBuffer((GLenum)shadowPrevRead);
        glViewport(shadowPrevView[0], shadowPrevView[1], shadowPrevView[2], shadowPrevView[3]);
        glBindVertexArray(0);
        // the programs' own camera again (uShadowPass back to 0 in frameUniforms)
        if (smoothShader.id) { smoothShader.use(); frameUniforms(smoothShader.id); }
        if (cardShader.id) { cardShader.use(); frameUniforms(cardShader.id); }
        if (crownShader.id) { crownShader.use(); frameUniforms(crownShader.id); }
        shader.use();
        frameUniforms(shader.id);
        glActiveTexture(GL_TEXTURE12); glBindTexture(GL_TEXTURE_2D_ARRAY, barkTex); glActiveTexture(GL_TEXTURE0);   // (frameUniforms put the sky's reflection there)
        extractFrustum(projMatrix * viewMatrix);
    }

auto OpenGLRenderer::copySceneDepth() -> bool {
        if (!depthCopyOk) return false;
        GLint fb = 0, vp[4] = { 0, 0, 0, 0 };
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
        glGetIntegerv(GL_VIEWPORT, vp);
        const int w = vp[2], h = vp[3];
        if (w <= 0 || h <= 0) return false;
        if (!depthCopyTex || w != depthCopyW || h != depthCopyH) {
            if (!depthCopyTex) { glGenTextures(1, &depthCopyTex); glGenFramebuffers(1, &depthCopyFbo); }
            glBindTexture(GL_TEXTURE_2D, depthCopyTex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, w, h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, depthCopyFbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, depthCopyTex, 0);
            glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
            glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb);
            depthCopyW = w; depthCopyH = h;
        }
        while (glGetError() != GL_NO_ERROR) {}
        glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)fb);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, depthCopyFbo);
        glBlitFramebuffer(vp[0], vp[1], vp[0] + w, vp[1] + h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb);
        if (glGetError() != GL_NO_ERROR) {
            depthCopyOk = false;
            std::cerr << "Water: can't copy the scene's depth here (different formats); the shore's soft line is off\n";
            return false;
        }
        return true;
    }

auto OpenGLRenderer::setGroundLooks(const std::vector<int>& look, const std::vector<glm::vec4>& looks) -> void {
        for (int i = 0; i < 256; i++) groundLook[i] = i < (int)look.size() ? look[(size_t)i] : 0;
        for (int i = 0; i < MAX_GROUND_LOOKS; i++) {
            const glm::vec4 v = i < (int)looks.size() ? looks[(size_t)i] : glm::vec4(0.0f);
            groundLooks[i * 4] = v.x; groundLooks[i * 4 + 1] = v.y; groundLooks[i * 4 + 2] = v.z; groundLooks[i * 4 + 3] = v.w;
        }
    }

auto OpenGLRenderer::sendField(GrassField& field, GLuint& tex) -> void {
        if (!tex) {
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, field.size, field.size, 0, GL_RGBA, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            std::fill(field.rowDirty.begin(), field.rowDirty.end(), (uint8_t)1);
            field.dirty = true;
        }
        if (!field.dirty) return;
        glBindTexture(GL_TEXTURE_2D, tex);
        int n = 0;
        for (uint8_t r : field.rowDirty) n += r;
        if (n > field.size / 3) {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, field.size, field.size, GL_RGBA, GL_FLOAT, field.cols.data());
        } else {
            for (int r = 0; r < field.size; r++)
                if (field.rowDirty[(size_t)r])
                    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, r, field.size, 1, GL_RGBA, GL_FLOAT, &field.cols[(size_t)r * field.size]);
        }
        std::fill(field.rowDirty.begin(), field.rowDirty.end(), (uint8_t)0);
        field.dirty = false;
        glBindTexture(GL_TEXTURE_2D, 0);
    }

auto OpenGLRenderer::drawGrass(GrassField& nearF, GrassField& midF, int style, glm::vec3 tint) -> void {
        if (style <= 0 || !grassShader.id) return;
        sendField(nearF, nearF.tex);
        sendField(midF, midF.tex);
        const bool full = style == 2;
        const float dens = full ? 12.0f : 7.0f, d0 = full ? 32.0f : 24.0f, densMin = full ? 0.6f : 0.45f;
        const float reach = grassReach(style);
        const float nearR = std::min(nearBladeRadius(style), (float)(nearF.size / 2 - 3));   // voxels
        const GLuint p = grassShader.id;
        grassShader.use();
        frameUniforms(p);
        if (grassProjection) glUniformMatrix4fv(uniformLoc(p, "uProjection"), 1, GL_FALSE, glm::value_ptr(*grassProjection));
        glUniform1f(uniformLoc(p, "uGrassDens"), dens);
        glUniform1f(uniformLoc(p, "uGrassD0"), d0);
        glUniform1f(uniformLoc(p, "uGrassDensMin"), densMin);
        glUniform1f(uniformLoc(p, "uGrassReach"), reach);
        glUniform1f(uniformLoc(p, "uGrassHeight"), full ? 2.2f : 1.8f);
        glUniform3f(uniformLoc(p, "uGrassTint"), tint.x, tint.y, tint.z);
        glUniform1i(uniformLoc(p, "uGrassMap"), 14);
        glUniform1f(uniformLoc(p, "uNearR"), nearR);
        glUniform1f(uniformLoc(p, "uGrassLift"), grassLift);
        glUniform1i(uniformLoc(p, "uMidStep"), midF.step);
        glUniform1i(uniformLoc(p, "uTiles"), 22);
        glUniform1i(uniformLoc(p, "uTileSize"), GRASS_TILE);
        if (!grassProjection) extractFrustum(projMatrix * viewMatrix);      // (through a portal: the opening's, set already)
        // the most blades a cell can have at this distance (grass.vert's falloff)
        auto perCell = [&](float dNear, int st) {
            if (st == 1 && dNear <= d0) return (int)dens;
            const float dn = std::max(dNear, 1.0f);
            const float de = std::max(dens * std::min(1.0f, std::pow(d0 / dn, 1.5f)), densMin);
            return std::clamp((int)std::ceil(de * (float)(st * st)) + 1, 1, 24);
        };
        // each map's tiles kept, by blades a cell: [map][per] -> tile corners (world cells)
        std::vector<int32_t> corners;
        struct Group { int map, per, first, count; };
        std::vector<Group> groups;
        const glm::vec2 cam(cameraPos.x, cameraPos.z);
        for (int m = 0; m < 2; m++) {
            GrassField& f = m == 0 ? nearF : midF;
            const int st = f.step;
            const float lo = m == 0 ? 0.0f : nearR - 10.0f, hi = m == 0 ? nearR + 2.0f : reach + 2.0f;   // voxels
            const int half = std::min((int)std::ceil(hi / (float)st) + 1, f.size / 2 - 1);            // cells
            const float yLo = (float)(f.scanY - f.scanDown - 2), yHi = (float)(f.scanY + f.scanUp + 4);   // (read round the player's height)
            std::vector<std::vector<int32_t>> byPer(25);
            const int t0x = (int)std::floor((float)(f.centre.x - half) / GRASS_TILE), t1x = (int)std::floor((float)(f.centre.x + half - 1) / GRASS_TILE);
            const int t0z = (int)std::floor((float)(f.centre.y - half) / GRASS_TILE), t1z = (int)std::floor((float)(f.centre.y + half - 1) / GRASS_TILE);
            for (int tz = t0z; tz <= t1z; tz++)
                for (int tx = t0x; tx <= t1x; tx++) {
                    const glm::vec2 a((float)(tx * GRASS_TILE * st), (float)(tz * GRASS_TILE * st));
                    const glm::vec2 b = a + glm::vec2((float)(GRASS_TILE * st));
                    const glm::vec2 c = glm::clamp(cam, a, b);
                    const float dNear = std::hypot(glm::length(cam - c), grassLift);   // (with the lift: grass.vert's distance)
                    const glm::vec2 far(std::max(std::abs(cam.x - a.x), std::abs(cam.x - b.x)), std::max(std::abs(cam.y - a.y), std::abs(cam.y - b.y)));
                    if (dNear > hi || std::hypot(glm::length(far), grassLift) < lo) continue;
                    if (!boxInFrustum(glm::vec3(a.x - 3.0f, yLo, a.y - 3.0f), glm::vec3(b.x + 3.0f, yHi, b.y + 3.0f))) continue;
                    auto& v = byPer[(size_t)perCell(dNear, st)];
                    v.push_back(tx * GRASS_TILE); v.push_back(tz * GRASS_TILE);
                }
            for (int per = 1; per <= 24; per++) {
                auto& v = byPer[(size_t)per];
                if (v.empty()) continue;
                groups.push_back({ m, per, (int)corners.size() / 2, (int)v.size() / 2 });
                corners.insert(corners.end(), v.begin(), v.end());
            }
        }
        if (groups.empty()) { shader.use(); return; }
        if (!grassTileBuf) {
            glGenBuffers(1, &grassTileBuf);
            glGenTextures(1, &grassTileTex);
        }
        glBindBuffer(GL_TEXTURE_BUFFER, grassTileBuf);
        glBufferData(GL_TEXTURE_BUFFER, (GLsizeiptr)(corners.size() * sizeof(int32_t)), corners.data(), GL_STREAM_DRAW);
        glActiveTexture(GL_TEXTURE22);
        glBindTexture(GL_TEXTURE_BUFFER, grassTileTex);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RG32I, grassTileBuf);
        glBindBuffer(GL_TEXTURE_BUFFER, 0);
        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glBindVertexArray(grassVao);
        int boundMap = -1;
        for (const Group& g : groups) {
            GrassField& f = g.map == 0 ? nearF : midF;
            if (g.map != boundMap) {
                glActiveTexture(GL_TEXTURE14); glBindTexture(GL_TEXTURE_2D, f.tex); glActiveTexture(GL_TEXTURE0);
                glUniform1i(uniformLoc(p, "uGrassN"), f.size);
                glUniform1i(uniformLoc(p, "uGrassStep"), f.step);
                glUniform1i(uniformLoc(p, "uRingKind"), g.map);
                boundMap = g.map;
            }
            glUniform1i(uniformLoc(p, "uTileFirst"), g.first);
            glUniform1i(uniformLoc(p, "uGrassPer"), g.per);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 5, g.count * GRASS_TILE * GRASS_TILE * g.per);
            stats.calls++;
        }
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
        shader.use();
    }

auto OpenGLRenderer::drawGrassDistant(int style, glm::vec3 tint, int pass, const glm::mat4* projection,
                          GLuint nearMask, glm::ivec2 worldChunks) -> void {
        if (style <= 0 || !grassFarShader.id || !grassCardTex || grassCardLayers <= 0) return;
        if (!gFrameLight.terrain || !gFrameLight.terrain->ready()) return;
        if (pass != 0 && !nearMask) pass = 0;
        const float cardReach = grassCardReach(style), r0 = cardReach * 0.7f, reach = grassDistantReach(style);
        const float step0 = 4.0f;                           // the first ring's grid (the cards' own)
        const GLuint p = grassFarShader.id;
        grassFarShader.use();
        frameUniforms(p);
        glActiveTexture(GL_TEXTURE15); glBindTexture(GL_TEXTURE_2D_ARRAY, grassCardTex); glActiveTexture(GL_TEXTURE0);
        glUniform1i(uniformLoc(p, "uCardTex"), 15);
        glUniform1i(uniformLoc(p, "uCardsPer"), 2);
        glUniform1f(uniformLoc(p, "uGrassLift"), grassLift);
        glUniform1i(uniformLoc(p, "uPass"), pass);
        if (pass != 0) {
            glActiveTexture(GL_TEXTURE18); glBindTexture(GL_TEXTURE_2D, nearMask); glActiveTexture(GL_TEXTURE0);
            glUniform1i(uniformLoc(p, "uNearMask"), 18);
            glUniform2i(uniformLoc(p, "uWorldChunks"), worldChunks.x, worldChunks.y);
        }
        if (projection) glUniformMatrix4fv(uniformLoc(p, "uProjection"), 1, GL_FALSE, glm::value_ptr(*projection));
        glUniform2f(uniformLoc(p, "uFarSpacing"), step0, r0);           // (4 voxels apart at r0, wider in proportion further)
        glUniform4f(uniformLoc(p, "uFarFade"), r0, cardReach * 0.95f, reach * 0.65f, reach);
        glUniform1f(uniformLoc(p, "uGrassHeight"), style == 2 ? 2.2f : 1.8f);
        glUniform1i(uniformLoc(p, "uCardLayers"), grassCardLayers);
        glUniform3f(uniformLoc(p, "uGrassTint"), tint.x, tint.y, tint.z);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glBindVertexArray(grassVao);
        float rIn = r0, st = step0;
        while (rIn < reach) {
            // Overlap the last tenth of each band with the next coarser grid.
            // the square of cells that holds it (from the square inside its inner circle to its outer)
            const float rOut = std::min(rIn * 2.0f, reach);
            // (the band is in distance with the lift: across the ground its inside is nearer)
            const float start = rIn == r0 ? rIn : rIn * 0.9f;
            const float rInH = std::sqrt(std::max(start * start - grassLift * grassLift, 0.0f));
            const int in = std::max(0, (int)std::floor(rInH / 1.4143f / st) - 1), out = (int)std::ceil(rOut / st) + 1;
            glUniform3f(uniformLoc(p, "uRingD"), start, rIn, rOut);
            glUniform1f(uniformLoc(p, "uFarStep"), st);
            glUniform1i(uniformLoc(p, "uRingIn"), in);
            glUniform1i(uniformLoc(p, "uRingOut"), out);
            const int cells = (2 * out) * (2 * out) - (2 * in) * (2 * in);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, cells * 2);
            stats.calls++;
            rIn *= 2.0f; st *= 2.0f;
        }
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
        shader.use();
    }

auto OpenGLRenderer::drawGrassCards(GrassField& far, int style, glm::vec3 tint) -> void {
        if (style <= 0 || !grassCardShader.id || !grassCardTex || grassCardLayers <= 0) return;
        sendField(far, far.tex);
        const float bladeReach = grassReach(style);
        const float outer = grassCardReach(style);
        const int cells = std::min((int)std::ceil(outer / (float)far.step) + 1, far.size / 2 - 1);
        const int per = 3;
        const GLuint p = grassCardShader.id;
        grassCardShader.use();
        frameUniforms(p);
        if (grassProjection) glUniformMatrix4fv(uniformLoc(p, "uProjection"), 1, GL_FALSE, glm::value_ptr(*grassProjection));
        glUniform1f(uniformLoc(p, "uGrassLift"), grassLift);
        glActiveTexture(GL_TEXTURE13); glBindTexture(GL_TEXTURE_2D, far.tex);
        glActiveTexture(GL_TEXTURE15); glBindTexture(GL_TEXTURE_2D_ARRAY, grassCardTex); glActiveTexture(GL_TEXTURE0);
        glUniform1i(uniformLoc(p, "uCardMap"), 13);
        glUniform1i(uniformLoc(p, "uCardTex"), 15);
        glUniform1i(uniformLoc(p, "uCardN"), far.size);
        glUniform2i(uniformLoc(p, "uCardCentre"), far.centre.x, far.centre.y);
        glUniform1i(uniformLoc(p, "uCardStep"), far.step);
        glUniform1i(uniformLoc(p, "uCardCells"), cells);
        glUniform1i(uniformLoc(p, "uCardsPer"), per);
        glUniform2f(uniformLoc(p, "uCardInner"), bladeReach * 0.7f, bladeReach * 0.95f);
        glUniform2f(uniformLoc(p, "uCardOuter"), outer * 0.7f, outer);
        glUniform1f(uniformLoc(p, "uGrassHeight"), style == 2 ? 2.2f : 1.8f);
        glUniform1i(uniformLoc(p, "uCardLayers"), grassCardLayers);
        glUniform3f(uniformLoc(p, "uGrassTint"), tint.x, tint.y, tint.z);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glBindVertexArray(grassVao);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (cells * 2) * (cells * 2) * per);
        glBindVertexArray(0);
        glEnable(GL_CULL_FACE);
        shader.use();
    }

auto OpenGLRenderer::beginWater() -> void {
        shader.use();
        frameUniforms(shader.id);                 // (this frame's camera again: a portal's view may have changed them)
        if (gSettings.waterLook == 1 && copySceneDepth()) {
            glActiveTexture(GL_TEXTURE10); glBindTexture(GL_TEXTURE_2D, depthCopyTex); glActiveTexture(GL_TEXTURE0);
            glUniform1i(uniformLoc(shader.id, "uDepthOn"), 1);
            glUniform4f(uniformLoc(shader.id, "uDepthInfo"), Camera::NEAR_PLANE, Camera::FAR_PLANE,
                        1.0f / (float)depthCopyW, 1.0f / (float)depthCopyH);
        }
        // where bodies meet the water (render/WaterMask.h): white over their waterline, a little out
        const bool foam = bodyFoamTex && bodyFoamRect.w > 0.5f;
        if (foam) { glActiveTexture(GL_TEXTURE24); glBindTexture(GL_TEXTURE_2D, bodyFoamTex); glActiveTexture(GL_TEXTURE0); }
        glUniform4fv(uniformLoc(shader.id, "uBodyFoamRect"), 1, glm::value_ptr(foam ? bodyFoamRect : glm::vec4(0.0f)));
        extractFrustum(projMatrix * viewMatrix);
        atlas.bind(0);
        atlas.bindTiles(5); atlas.bindHeights(19); detail.bind(20, 21);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        if (gFrameLight.underwater) glDepthMask(GL_TRUE);     // (from below: the water's blue stops at the surface, render/Underwater.h)
        if(gFrameLight.submerged && gSettings.waterStyle==2) glDisable(GL_CULL_FACE);
        else glEnable(GL_CULL_FACE);
    }

auto OpenGLRenderer::drawWater(const ChunkMesh& mesh, glm::vec3 origin, GLuint lightTex, GLuint canopyTex, GLuint flowTex,
                   GLuint tintTex) -> void {
        if (!atlasLoaded || !mesh.hasWater()) return;
        if (!boxInFrustum(origin, origin + glm::vec3((float)VOXEL_DIM))) return;
        bindSection(origin, lightTex, canopyTex, flowTex, tintTex);
        mesh.drawWater();
        stats.water += (int)mesh.waterVertices(); stats.calls++;
    }

auto OpenGLRenderer::drawUnderwater() -> void {
        if (!copySceneDepth()) return;                     // (can't read the depth here: left as it is)
        const FrameLight& fl = gFrameLight;
        const wind::Now w = wind::at(glfwGetTime());
        UnderwaterPass::Look k;
        k.invViewProj = glm::inverse(projMatrix * viewMatrix);
        k.cam = cameraPos; k.lightDir = fl.sky.lightDir(); k.skyLight = fl.sky.skyLight;
        k.wind = glm::vec3(w.dir.x, w.dir.y, w.strength);
        k.time = (float)std::fmod(glfwGetTime(), 3600.0);  // (the surface's own clock: frameUniforms)
        k.surface = fl.waterOver; k.sky = fl.waterSky;
        if (gSettings.glowWater == 1) k.glow = glm::vec4(glm::mix(fl.glowPal[0], fl.glowPal[1], 0.35f), fl.eyeGlow);
        under.draw(depthCopyTex, k);
    }

auto OpenGLRenderer::beginPanes() -> void {
        shader.use();
        frameUniforms(shader.id);                 // (this frame's camera again: a portal's view may have changed them)
        extractFrustum(projMatrix * viewMatrix);
        atlas.bind(0);
        glEnable(GL_DEPTH_TEST);
        glUniform1i(uniformLoc(shader.id, "uPanePass"), 1);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_SRC1_COLOR);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
    }

auto OpenGLRenderer::bindSectionTextures(GLuint lightTex, GLuint canopyTex, GLuint flowTex, GLuint tintTex) -> void {
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_3D, tintTex ? tintTex : clearTintTexture());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_3D, lightTex ? lightTex : fullSkyTexture());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, canopyTex ? canopyTex : noCanopyTexture());
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, flowTex ? flowTex : noFlowTexture());
        glActiveTexture(GL_TEXTURE0);
    }

auto OpenGLRenderer::bindSection(glm::vec3 origin, GLuint lightTex, GLuint canopyTex, GLuint flowTex, GLuint tintTex) -> void {
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_3D, tintTex ? tintTex : clearTintTexture());
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_3D, lightTex ? lightTex : fullSkyTexture());
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, canopyTex ? canopyTex : noCanopyTexture());
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, flowTex ? flowTex : noFlowTexture());
        glActiveTexture(GL_TEXTURE0);
        glUniform3f(locChunkOrigin, origin.x, origin.y, origin.z);
    }

auto OpenGLRenderer::loadAtlas(const std::string& path,
                   int tileSize,
                   int cols) -> bool {
        if (!atlas.load(path, tileSize, cols)) {
            std::cerr << "OpenGLRenderer: atlas load failed: "
                      << path << "\n";
            return false;
        }
        atlasLoaded = true;
        // the detailed blocks' pictures (game/DetailedBlocks.h; the pack isn't in git: BUILDING.txt)
        detail.load("data/textures/sunichawa");   // (the pack anywhere under it: detailPackDir)
        gDetailTex = &detail;
        return true;
    }

auto OpenGLRenderer::occludedSection(uint64_t key, glm::vec3 origin) -> bool {
        auto it = occ.find(key);
        if (it == occ.end()) return false;
        OccQuery& o = it->second;
        if (o.pending) {
            GLuint ready = 0;
            glGetQueryObjectuiv(o.q, GL_QUERY_RESULT_AVAILABLE, &ready);
            if (ready) { GLuint any = 0; glGetQueryObjectuiv(o.q, GL_QUERY_RESULT, &any); o.visible = any != 0; o.pending = false; }
        }
        // round the camera (its near plane can cut the box): always
        const glm::vec3 lo = origin - glm::vec3(4.0f), hi = origin + glm::vec3((float)VOXEL_DIM + 4.0f);
        if (glm::all(glm::greaterThanEqual(cameraPos, lo)) && glm::all(glm::lessThanEqual(cameraPos, hi))) return false;
        if (!o.visible) occSkipped++;
        return !o.visible;
    }

auto OpenGLRenderer::runOcclusion(const glm::mat4& viewProj) -> void {
        occFrame++;
        if (occTests.empty()) return;
        if (!occProg) makeOccProgram();
        glUseProgram(occProg);
        glBindVertexArray(occVao);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_FALSE);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        GLint lm = uniformLoc(occProg, "uMVP");
        for (auto& [key, origin] : occTests) {
            OccQuery& o = occ[key];
            o.used = occFrame;
            if (o.pending) continue;                     // (its last one not answered yet)
            if (!o.q) glGenQueries(1, &o.q);
            glm::mat4 m = viewProj * glm::translate(glm::mat4(1.0f), origin - glm::vec3(0.5f)) * glm::scale(glm::mat4(1.0f), glm::vec3((float)VOXEL_DIM + 1.0f));
            glUniformMatrix4fv(lm, 1, GL_FALSE, glm::value_ptr(m));
            glBeginQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE, o.q);
            glDrawArrays(GL_TRIANGLES, 0, 36);
            glEndQuery(GL_ANY_SAMPLES_PASSED_CONSERVATIVE);
            o.pending = true;
        }
        occTests.clear();
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glBindVertexArray(0);
        // sections not in view a while: their queries go
        if (occFrame % 120 == 0)
            for (auto it = occ.begin(); it != occ.end();)
                if (occFrame - it->second.used > 600) { if (it->second.q) glDeleteQueries(1, &it->second.q); it = occ.erase(it); } else ++it;
    }

auto OpenGLRenderer::beginScene(float scale, bool timeIt) -> void {
        timing = timeIt;
        if (timing) {
            if (!sceneQ[0]) glGenQueries(4, sceneQ);
            if (!sceneQBusy[qAt]) { glBeginQuery(GL_TIME_ELAPSED, sceneQ[qAt]); sceneQBusy[qAt] = true; qOpen = true; }
            else qOpen = false;
        }
        usePost = postOn && post.ok();
        sceneActive = scale < 0.999f || usePost;
        if (!sceneActive) return;
        sw = std::max(1, (int)std::round(width * scale));
        sh = std::max(1, (int)std::round(height * scale));
        if (usePost) {                                       // into the float buffer (render/PostFx.h)
            post.ensureTarget(width, height);
            tw = width; th = height;
            glBindFramebuffer(GL_FRAMEBUFFER, post.sceneFbo());
        } else {
            if (!sceneFbo || tw != width || th != height) makeSceneTarget();
            glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
        }
        glViewport(0, 0, sw, sh);
        glClearColor(FOG_COLOR.r, FOG_COLOR.g, FOG_COLOR.b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }

auto OpenGLRenderer::copySky(bool on) -> void {
        skyWalls = on;
        if (!on) return;
        GLint vp[4] = { 0, 0, 0, 0 }, from = 0;
        glGetIntegerv(GL_VIEWPORT, vp);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &from);
        const int w = vp[0] + vp[2], h = vp[1] + vp[3];
        if (w <= 0 || h <= 0) { skyWalls = false; return; }
        if (!skyCopyTex || skyCopyW < w || skyCopyH < h) {
            if (!skyCopyTex) glGenTextures(1, &skyCopyTex);
            skyCopyW = std::max(w, skyCopyW); skyCopyH = std::max(h, skyCopyH);
            glBindTexture(GL_TEXTURE_2D, skyCopyTex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, skyCopyW, skyCopyH, 0, GL_RGBA, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glBindTexture(GL_TEXTURE_2D, 0);
            if (!skyCopyFbo) glGenFramebuffers(1, &skyCopyFbo);
            glBindFramebuffer(GL_FRAMEBUFFER, skyCopyFbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, skyCopyTex, 0);
            glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)from);
        }
        // (a blit, not a copy: it also resolves a multisampled window)
        glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)from);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, skyCopyFbo);
        glBlitFramebuffer(vp[0], vp[1], w, h, vp[0], vp[1], w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)from);
        glActiveTexture(GL_TEXTURE23); glBindTexture(GL_TEXTURE_2D, skyCopyTex); glActiveTexture(GL_TEXTURE0);
    }

auto OpenGLRenderer::endScene() -> void {
        if (sceneActive && usePost) {
            post.finish(sw, sh, width, height);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, width, height);
            sceneActive = false;
        } else if (sceneActive) {
            glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, sw, sh, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, width, height);
            sceneActive = false;
        }
        if (timing) {
            if (qOpen) glEndQuery(GL_TIME_ELAPSED);
            qAt = (qAt + 1) % 4;
            // the oldest answer (three frames ago): never waited for
            if (sceneQBusy[qAt]) {
                GLuint ready = 0;
                glGetQueryObjectuiv(sceneQ[qAt], GL_QUERY_RESULT_AVAILABLE, &ready);
                if (ready) {
                    GLuint64 ns = 0; glGetQueryObjectui64v(sceneQ[qAt], GL_QUERY_RESULT, &ns);
                    sceneQBusy[qAt] = false;
                    steer((float)ns / 1.0e6f);
                }
            }
        }
    }

auto OpenGLRenderer::overrideProjection(const glm::mat4& p) -> void {
        glUniformMatrix4fv(locProjection, 1, GL_FALSE, glm::value_ptr(p));
        if (smoothShader.id) {                                     // (the smooth ground's too, then back)
            smoothShader.use();
            glUniformMatrix4fv(sLocProjection, 1, GL_FALSE, glm::value_ptr(p));
            shader.use();
        }
        if (cardShader.id) {                                       // (and the leaf cards')
            cardShader.use();
            glUniformMatrix4fv(cLocProjection, 1, GL_FALSE, glm::value_ptr(p));
            shader.use();
        }
        if (crownShader.id) {                                      // (and the crowns')
            crownShader.use();
            glUniformMatrix4fv(kLocProjection, 1, GL_FALSE, glm::value_ptr(p));
            shader.use();
        }
    }

auto OpenGLRenderer::loadCardTexture(const char* path, GLuint& tex) -> int {
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load(path, &w, &h, &n, 4);
        if (!px || h <= 0 || w % h != 0) { std::cerr << "OpenGLRenderer: no cards (" << path << ")\n"; if (px) stbi_image_free(px); return 0; }
        const int layers = w / h;
        std::vector<unsigned char> arr((size_t)h * h * 4 * layers);
        for (int L = 0; L < layers; L++)
            for (int y = 0; y < h; y++)
                std::memcpy(&arr[(((size_t)L * h + y) * h) * 4], px + ((size_t)y * w + (size_t)L * h) * 4, (size_t)h * 4);
        stbi_image_free(px);
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, h, h, layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, arr.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        return layers;
    }

auto OpenGLRenderer::noFlowTexture() -> GLuint {
        if (!noFlow) {
            int8_t v[2] = { 0, 0 };
            glGenTextures(1, &noFlow);
            glBindTexture(GL_TEXTURE_2D, noFlow);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8_SNORM, 1, 1, 0, GL_RG, GL_BYTE, v);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        return noFlow;
    }

auto OpenGLRenderer::noCanopyTexture() -> GLuint {
        if (!noCanopy) {
            uint16_t v[3] = { 0, 0, 0 };
            glGenTextures(1, &noCanopy);
            glBindTexture(GL_TEXTURE_2D, noCanopy);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16UI, 1, 1, 0, GL_RGB_INTEGER, GL_UNSIGNED_SHORT, v);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        return noCanopy;
    }

auto OpenGLRenderer::clearTintTexture() -> GLuint {
        if (!clearTint) {
            uint16_t v = 0xFFFF;   // every colour gets through
            glGenTextures(1, &clearTint);
            glBindTexture(GL_TEXTURE_3D, clearTint);
            glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA4, 1, 1, 1, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, &v);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glBindTexture(GL_TEXTURE_3D, 0);
        }
        return clearTint;
    }

auto OpenGLRenderer::fullSkyTexture() -> GLuint {
        if (!fullSky) {
            uint16_t v = 15;   // sky 15, no block light
            glGenTextures(1, &fullSky);
            glBindTexture(GL_TEXTURE_3D, fullSky);
            glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA4, 1, 1, 1, 0, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, &v);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
        return fullSky;
    }

auto OpenGLRenderer::extractFrustum(const glm::mat4& m) -> void {
        glm::vec4 r0(m[0][0], m[1][0], m[2][0], m[3][0]);
        glm::vec4 r1(m[0][1], m[1][1], m[2][1], m[3][1]);
        glm::vec4 r2(m[0][2], m[1][2], m[2][2], m[3][2]);
        glm::vec4 r3(m[0][3], m[1][3], m[2][3], m[3][3]);
        frustum[0] = r3 + r0;   // left
        frustum[1] = r3 - r0;   // right
        frustum[2] = r3 + r1;   // bottom
        frustum[3] = r3 - r1;   // top
        frustum[4] = r3 + r2;   // near
        frustum[5] = r3 - r2;   // far
        frustumPlanes = 6;
    }

auto OpenGLRenderer::boxInFrustum(glm::vec3 lo, glm::vec3 hi) const -> bool {
        for (int i = 0; i < frustumPlanes; i++) {
            const glm::vec4& p = frustum[i];
            // The box corner furthest along the plane normal
            glm::vec3 v(p.x >= 0 ? hi.x : lo.x,
                        p.y >= 0 ? hi.y : lo.y,
                        p.z >= 0 ? hi.z : lo.z);
            if (p.x * v.x + p.y * v.y + p.z * v.z + p.w < 0)
                return false;
        }
        return true;
    }

auto OpenGLRenderer::makeSceneTarget() -> void {
        if (sceneFbo) { glDeleteFramebuffers(1, &sceneFbo); glDeleteRenderbuffers(1, &sceneColor); glDeleteRenderbuffers(1, &sceneDepth); }
        tw = width; th = height;
        glGenRenderbuffers(1, &sceneColor);
        glBindRenderbuffer(GL_RENDERBUFFER, sceneColor);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, tw, th);
        glGenRenderbuffers(1, &sceneDepth);
        glBindRenderbuffer(GL_RENDERBUFFER, sceneDepth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, tw, th);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glGenFramebuffers(1, &sceneFbo);
        glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, sceneColor);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, sceneDepth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            std::cerr << "OpenGLRenderer: scene buffer incomplete\n";
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

auto OpenGLRenderer::steer(float ms) -> void {
        lastSceneMs = ms;
        steerSum += ms; steerFrames++;
        if (steerFrames < 30) return;
        // (the time is for the scale it was drawn at: per pixel, roughly)
        const float avg = steerSum / (float)steerFrames;
        steerSum = 0.0f; steerFrames = 0;
        if (avg > AUTO_BUDGET_MS)     autoScale = std::max(AUTO_MIN, autoScale - (avg > AUTO_BUDGET_MS * 1.4f ? 0.1f : 0.05f));
        else if (avg < AUTO_SLACK_MS) autoScale = std::min(1.0f, autoScale + 0.05f);
    }

auto OpenGLRenderer::makeOccProgram() -> void {
        auto compile = [](GLenum type, const char* src) {
            GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, nullptr); glCompileShader(s); return s;
        };
        GLuint vs = compile(GL_VERTEX_SHADER, "#version 460 core\nlayout(location=0) in vec3 aPos; uniform mat4 uMVP;\nvoid main(){ gl_Position = uMVP * vec4(aPos, 1.0); }\n");
        GLuint fs = compile(GL_FRAGMENT_SHADER, "#version 460 core\nout vec4 o; void main(){ o = vec4(1.0); }\n");
        occProg = glCreateProgram(); glAttachShader(occProg, vs); glAttachShader(occProg, fs); glLinkProgram(occProg);
        glDeleteShader(vs); glDeleteShader(fs);
        // a unit cube's 12 triangles
        const float c[8][3] = { {0,0,0},{1,0,0},{1,1,0},{0,1,0},{0,0,1},{1,0,1},{1,1,1},{0,1,1} };
        const int f[36] = { 0,1,2, 0,2,3, 4,6,5, 4,7,6, 0,4,5, 0,5,1, 3,2,6, 3,6,7, 0,3,7, 0,7,4, 1,5,6, 1,6,2 };
        std::vector<float> v;
        for (int i : f) { v.push_back(c[i][0]); v.push_back(c[i][1]); v.push_back(c[i][2]); }
        glGenVertexArrays(1, &occVao); glGenBuffers(1, &occVbo);
        glBindVertexArray(occVao); glBindBuffer(GL_ARRAY_BUFFER, occVbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr); glEnableVertexAttribArray(0);
        glBindVertexArray(0);
    }
