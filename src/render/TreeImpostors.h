#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <toml++/toml.hpp>
#include <cstddef>
#include <cstring>
#include <functional>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>
#include "Shader.h"
#include "ImpostorBake.h"
#include "../chunk/TerrainGenerator.h"
#include "../vendor/stb_image.h"

// ══════════════════════════════════════════════════════════
// Tree impostors: the far trees as picture cards (Settings > Far forest: Pictures)
// ══════════════════════════════════════════════════════════
// The pictures tests/tree_impostors.cpp bakes (render/ImpostorBake.h), on
// the GPU: the leaf and trunk atlases (a kind a layer), and a small table a
// row per kind the generator grows (its pictures' middle and reach, its bark
// colour and tones, its leaf blocks' colours, its layer), drawn by
// shaders/impostor.* (FarTerrain asks for one card a tree). A kind the
// pictures don't have (a new tree not baked yet) has reach 0: FarTerrain draws
// its crown the old way. (Claude, 2026-12-07)
class TreeImpostors {
public:
    struct Instance { float x, y, z, kind, scale; };

    ~TreeImpostors() { release(); }

    bool ready() const { return shader.id && leafTex && trunkTex && kindTex; }
    bool has(int kind) const { return kind >= 0 && kind < (int)layerOf.size() && layerOf[(size_t)kind] >= 0; }
    // a generator kind's pictures: their middle from its base, their reach (0: it has none)
    glm::vec4 reachOf(int kind) const { return has(kind) ? reaches[(size_t)kind] : glm::vec4(0.0f); }

    // textureFile(name): where a texture is (the resource pack's own first);
    // colorOf(block): its colour far off (0..1)
    bool load(const std::function<std::string(const std::string&)>& textureFile, const TerrainGenerator& gen,
              const std::function<glm::vec3(uint16_t)>& colorOf) {
        release();
        if (!shader.load("shaders/impostor.vert", "shaders/impostor.frag")) { std::cerr << "TreeImpostors: shader failed (far crowns instead)\n"; return false; }
        toml::table t;
        try { t = toml::parse_file(textureFile("tree_impostors.toml")); }
        catch (const toml::parse_error& e) { std::cerr << "TreeImpostors: no tree_impostors.toml (run tree_impostors): " << e << "\n"; return false; }
        views = (int)t["views"].value_or((int64_t)impostor::VIEWS);
        leafPx = (int)t["leaf_px"].value_or((int64_t)impostor::LEAF_PX);
        trunkPx = (int)t["trunk_px"].value_or((int64_t)impostor::TRUNK_PX);
        struct Pic { int layer; glm::vec3 c; float r; std::vector<std::string> leaves; };
        std::unordered_map<std::string, Pic> pics;
        if (auto* arr = t["kind"].as_array())
            for (auto& e : *arr) {
                auto* k = e.as_table();
                if (!k) continue;
                Pic p;
                p.layer = (int)(*k)["layer"].value_or((int64_t)-1);
                if (auto* c = (*k)["center"].as_array()) for (int i = 0; i < 3 && i < (int)c->size(); i++) p.c[i] = (float)(*c)[(size_t)i].value_or(0.0);
                p.r = (float)(*k)["radius"].value_or(0.0);
                if (auto* l = (*k)["leaves"].as_array()) for (auto& n : *l) p.leaves.push_back(n.value_or(std::string()));
                pics[(*k)["name"].value_or(std::string())] = p;
            }
        int layers = 0;
        leafTex = loadLayers(textureFile("tree_impostors_leaves.png"), layers);
        int tl = 0;
        trunkTex = loadLayers(textureFile("tree_impostors_trunks.png"), tl);
        if (!leafTex || !trunkTex || tl != layers) { std::cerr << "TreeImpostors: the pictures are missing or don't match (run tree_impostors)\n"; release(); return false; }
        // the table: a row a kind the generator grows
        const int n = gen.treeKindCount();
        layerOf.assign((size_t)n, -1);
        reaches.assign((size_t)n, glm::vec4(0.0f));
        std::vector<float> rows((size_t)n * COLS * 4, 0.0f);
        int missing = 0;
        for (int k = 0; k < n; k++) {
            auto it = pics.find(gen.treeKindName(k));
            if (it == pics.end() || it->second.layer < 0 || it->second.layer >= layers) { missing++; continue; }
            const Pic& p = it->second;
            layerOf[(size_t)k] = p.layer;
            reaches[(size_t)k] = glm::vec4(p.c, p.r);
            float* r = &rows[(size_t)k * COLS * 4];
            r[0] = p.c.x; r[1] = p.c.y; r[2] = p.c.z; r[3] = p.r;
            // the bark: the recipe's (decorations.toml), else the wood block's
            glm::vec3 bark(0.4f, 0.3f, 0.2f); float tones = 4.0f;
            if (auto sk = gen.treeKindSkeleton(k)) { bark = sk->bark.color; tones = (float)sk->bark.tones; }
            else {
                std::vector<glm::ivec4> vox;
                gen.treeKindVoxels(k, vox);
                for (const glm::ivec4& v : vox) if (TerrainGenerator::woodBlock((uint16_t)v.w)) { const auto& d = gRegistry.get((uint16_t)v.w); bark = glm::vec3(d.color[0], d.color[1], d.color[2]); break; }
            }
            r[4] = bark.x; r[5] = bark.y; r[6] = bark.z; r[7] = tones;
            for (int i = 0; i < 4; i++) {
                const std::string& name = i < (int)p.leaves.size() ? p.leaves[(size_t)i] : (p.leaves.empty() ? std::string("leaves") : p.leaves[0]);
                const glm::vec3 c = colorOf(gRegistry.getIDByName(name));
                r[8 + i * 4] = c.x; r[9 + i * 4] = c.y; r[10 + i * 4] = c.z; r[11 + i * 4] = 1.0f;
            }
            r[24] = (float)p.layer;
        }
        if (missing) std::cerr << "TreeImpostors: " << missing << " tree kinds have no pictures (crowns for those; run tree_impostors)\n";
        glGenTextures(1, &kindTex);
        glBindTexture(GL_TEXTURE_2D, kindTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, COLS, std::max(1, n), 0, GL_RGBA, GL_FLOAT, rows.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        // the card: a quad, corners -1..1
        const float quad[8] = { -1, -1, 1, -1, -1, 1, 1, 1 };
        glGenBuffers(1, &quadVbo);
        glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        std::cout << "Tree impostors: " << layers << " kinds' pictures (" << views << " x " << views << " views)\n";
        return true;
    }

    // A region's cards: its own buffer of instances, drawn with the quad
    struct Batch {
        GLuint vao = 0, vbo = 0;
        GLsizei count = 0;
        void release() { if (vao) glDeleteVertexArrays(1, &vao); if (vbo) glDeleteBuffers(1, &vbo); vao = vbo = 0; count = 0; }
    };
    void upload(Batch& b, const std::vector<Instance>& inst) const {
        if (inst.empty() || !quadVbo) { b.release(); return; }
        if (!b.vao) { glGenVertexArrays(1, &b.vao); glGenBuffers(1, &b.vbo); }
        glBindVertexArray(b.vao);
        glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
        glEnableVertexAttribArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(inst.size() * sizeof(Instance)), inst.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), (void*)offsetof(Instance, x));
        glEnableVertexAttribArray(1);
        glVertexAttribDivisor(1, 1);
        glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Instance), (void*)offsetof(Instance, scale));
        glEnableVertexAttribArray(2);
        glVertexAttribDivisor(2, 1);
        glBindVertexArray(0);
        b.count = (GLsizei)inst.size();
    }
    // Before the batches: the program, its textures (units 2-4; the near mask
    // stays on 1) and the frame's uniforms (setFrame: the far terrain's light)
    void begin(const glm::mat4& vp, glm::vec3 cam, const std::function<void(GLuint)>& setFrame) const {
        shader.use();
        const GLuint p = shader.id;
        glUniformMatrix4fv(glGetUniformLocation(p, "uViewProj"), 1, GL_FALSE, &vp[0][0]);
        glUniform3f(glGetUniformLocation(p, "uCamPos"), cam.x, cam.y, cam.z);
        glUniform1i(glGetUniformLocation(p, "uViews"), views);
        glUniform1i(glGetUniformLocation(p, "uLeafPx"), leafPx);
        glUniform1i(glGetUniformLocation(p, "uTrunkPx"), trunkPx);
        glUniform1i(glGetUniformLocation(p, "uNearMask"), 1);
        glUniform1i(glGetUniformLocation(p, "uLeafPics"), 2);
        glUniform1i(glGetUniformLocation(p, "uTrunkPics"), 3);
        glUniform1i(glGetUniformLocation(p, "uKinds"), 4);
        setFrame(p);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, leafTex);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, trunkTex);
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, kindTex);
        glActiveTexture(GL_TEXTURE0);
    }
    void draw(const Batch& b) const {
        if (!b.count) return;
        glBindVertexArray(b.vao);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, b.count);
    }
    GLuint program() const { return shader.id; }

private:
    static constexpr int COLS = 7;     // the table's columns: middle+reach, bark, 4 leaf colours, layer
    Shader shader;
    GLuint leafTex = 0, trunkTex = 0, kindTex = 0, quadVbo = 0;
    int views = impostor::VIEWS, leafPx = impostor::LEAF_PX, trunkPx = impostor::TRUNK_PX;
    std::vector<int> layerOf;          // a generator kind's layer (-1: no pictures)
    std::vector<glm::vec4> reaches;

    // square layers stacked down, to a 2D array (exact texels: no filtering, no mips)
    static GLuint loadLayers(const std::string& path, int& layers) {
        int w = 0, h = 0, n = 0;
        unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, 4);
        if (!px || w <= 0 || h % w != 0) { if (px) stbi_image_free(px); layers = 0; return 0; }
        layers = h / w;
        GLuint tex = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, w, w, layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        stbi_image_free(px);
        return tex;
    }
    void release() {
        if (leafTex) glDeleteTextures(1, &leafTex);
        if (trunkTex) glDeleteTextures(1, &trunkTex);
        if (kindTex) glDeleteTextures(1, &kindTex);
        if (quadVbo) glDeleteBuffers(1, &quadVbo);
        leafTex = trunkTex = kindTex = quadVbo = 0;
        layerOf.clear();
        reaches.clear();
    }
};
