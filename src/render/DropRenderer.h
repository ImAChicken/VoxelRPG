#pragma once
// ══════════════════════════════════════════════════════════
// DropRenderer — items lying about or waiting, as little models
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-20; game/DropKinds.h says how each one behaves.)
// An item with a held model shows that; any other shows its menu picture cut
// out and given some thickness. (Blocks are drawn by PropRenderer::drawBlock,
// textured as the world is.) One mesh an item, kept. Its own frame: y up its
// long side, z through its thickness, centred on 0, in voxels.
#include "Shader.h"
#include "Sky.h"
#include "TerrainLight.h"
#include "PropRenderer.h"          // PropLightSample
#include "../character/HeldItemModel.h"
#include "../game/ItemRegistry.h"
#include "../game/Settings.h"
#include "../ui/ItemIcon.h"
#include <glm/gtc/type_ptr.hpp>
#include <unordered_map>
#include <vector>

class DropRenderer {
public:
    bool init() { return shader.load("shaders/drop.vert", "shaders/drop.frag"); }
    // (items or models read again: F6)
    void clear() {
        for (auto& [id, m] : meshes) { if (m.vbo) glDeleteBuffers(1, &m.vbo); if (m.vao) glDeleteVertexArrays(1, &m.vao); }
        meshes.clear();
    }

    void begin(const glm::mat4& view, const glm::mat4& proj, glm::vec3 cam) {
        shader.use();
        const GLuint p = shader.id;
        auto loc = [&](const char* n) { return glGetUniformLocation(p, n); };
        auto v3 = [&](const char* n, glm::vec3 v) { glUniform3f(loc(n), v.x, v.y, v.z); };
        glUniformMatrix4fv(loc("uView"), 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(loc("uProjection"), 1, GL_FALSE, glm::value_ptr(proj));
        v3("uCamPos", cam);
        const FrameLight& fl = gFrameLight;
        v3("uSkyLight", fl.sky.skyLight); v3("uLightDir", fl.sky.lightDir()); v3("uAmbient", fl.sky.ambient);
        v3("uFogHorizon", fl.sky.horizon); v3("uFogSunGlow", fl.sky.sunGlow); v3("uSunDir", fl.sky.sunDir);
        glUniform1f(loc("uFogDensity"), fl.fogDensity);
        glUniform1f(loc("uNight"), fl.sky.night);
        glUniform1i(loc("uLightCurve"), gSettings.lightCurve);
        fl.corruptUniforms([&](const char* n) { return glGetUniformLocation(p, n); });
        terrainlight::bindFrame(p);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDisable(GL_CULL_FACE);           // (thin cut-outs, and held models' frames aren't all right-handed)
    }
    void draw(const ItemDef& d, const glm::mat4& model, const PropLightSample& s, glm::vec3 glow) {
        const Mesh& m = meshFor(d);
        if (!m.count) return;
        const GLuint p = shader.id;
        glUniformMatrix4fv(glGetUniformLocation(p, "uModel"), 1, GL_FALSE, glm::value_ptr(model));
        glUniform4f(glGetUniformLocation(p, "uFlatLight"), s.r / 15.0f, s.g / 15.0f, s.b / 15.0f, s.sky / 15.0f);
        glUniform1f(glGetUniformLocation(p, "uFlatShade"), s.shade);
        glUniform3f(glGetUniformLocation(p, "uGlow"), glow.x, glow.y, glow.z);
        glBindVertexArray(m.vao);
        glDrawArrays(GL_TRIANGLES, 0, m.count);
    }
    void end() { glBindVertexArray(0); glEnable(GL_CULL_FACE); }

private:
    struct Vert { glm::vec3 p, n, c; };
    struct Mesh { GLuint vao = 0, vbo = 0; GLsizei count = 0; };
    Shader shader;
    std::unordered_map<uint16_t, Mesh> meshes;

    const Mesh& meshFor(const ItemDef& d) {
        auto it = meshes.find(d.id);
        if (it != meshes.end()) return it->second;
        std::vector<Vert> v;
        const HeldModelDef* h = d.heldModel.empty() ? nullptr : gHeldModels.find(d.heldModel);
        if (h) {
            // its own frame in inches (u along, v edge, w across) → y, x, z, 4 inches a voxel
            for (const PartVertex& q : h->meshLocal(HairMesh::Voxels))
                v.push_back({ glm::vec3(q.y, q.x, q.z) * 0.25f, glm::normalize(glm::vec3(q.ny, q.nx, q.nz) + glm::vec3(1e-4f)), glm::vec3(q.r, q.g, q.b) / 255.0f });
        } else cutOut(d.id, v);
        fit(v);
        Mesh m;
        m.count = (GLsizei)v.size();
        if (m.count) {
            glGenVertexArrays(1, &m.vao); glGenBuffers(1, &m.vbo);
            glBindVertexArray(m.vao);
            glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(Vert)), v.data(), GL_STATIC_DRAW);
            for (GLuint a = 0; a < 3; a++) {
                glVertexAttribPointer(a, 3, GL_FLOAT, GL_FALSE, sizeof(Vert), (void*)(a * sizeof(glm::vec3)));
                glEnableVertexAttribArray(a);
            }
            glBindVertexArray(0);
        }
        return meshes[d.id] = m;
    }

    // Centred, no longer than 8 voxels (a greatsword) and no smaller than 1.8 (a seed), so it can be seen
    static void fit(std::vector<Vert>& v) {
        if (v.empty()) return;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const Vert& a : v) { lo = glm::min(lo, a.p); hi = glm::max(hi, a.p); }
        const glm::vec3 s = hi - lo;
        const float longest = std::max(s.x, std::max(s.y, std::max(s.z, 1e-3f))), k = std::clamp(longest, 1.8f, 8.0f) / longest;
        for (Vert& a : v) a.p = (a.p - (lo + hi) * 0.5f) * k;
    }

    // An item's picture (ui/ItemIcon.h gItemIcons), 32 x 32, as a plate with sides
    static void cutOut(uint16_t item, std::vector<Vert>& out) {
        const ItemIconSheet& sh = gItemIcons;
        auto it = sh.slot.find(item);
        if (it == sh.slot.end() || sh.px.empty()) return;
        constexpr int N = 32;
        const int x0 = (it->second % sh.cols) * sh.cell, y0 = (it->second / sh.cols) * sh.cell, W = sh.cols * sh.cell, step = std::max(1, sh.cell / N);
        auto at = [&](int x, int y) -> const uint8_t* {
            if (x < 0 || y < 0 || x >= N || y >= N) return nullptr;
            const uint8_t* q = &sh.px[((size_t)(y0 + y * step) * W + x0 + x * step) * 4];
            return q[3] > 110 ? q : nullptr;
        };
        constexpr float S = 2.6f / N, T = 0.13f;
        auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n, glm::vec3 col) {
            for (const glm::vec3& p : { a, b, c, a, c, d }) out.push_back({ p, n, col });
        };
        for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            const uint8_t* q = at(x, y);
            if (!q) continue;
            const glm::vec3 col = glm::vec3(q[0], q[1], q[2]) / 255.0f;
            const float l = x * S, r = l + S, t = -y * S, b = t - S;         // (the picture's first row is its top)
            quad({ l, b, T }, { r, b, T }, { r, t, T }, { l, t, T }, { 0, 0, 1 }, col);
            quad({ r, b, -T }, { l, b, -T }, { l, t, -T }, { r, t, -T }, { 0, 0, -1 }, col);
            if (!at(x - 1, y)) quad({ l, b, -T }, { l, b, T }, { l, t, T }, { l, t, -T }, { -1, 0, 0 }, col * 0.85f);
            if (!at(x + 1, y)) quad({ r, b, T }, { r, b, -T }, { r, t, -T }, { r, t, T }, { 1, 0, 0 }, col * 0.85f);
            if (!at(x, y - 1)) quad({ l, t, T }, { r, t, T }, { r, t, -T }, { l, t, -T }, { 0, 1, 0 }, col);
            if (!at(x, y + 1)) quad({ l, b, -T }, { r, b, -T }, { r, b, T }, { l, b, T }, { 0, -1, 0 }, col * 0.7f);
        }
    }
};
