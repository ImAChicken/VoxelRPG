#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include "PropRenderer.h"
#include "Shader.h"
#include "DetailTextures.h"
#include "Sky.h"
#include "AtlasTexture.h"
#include "../world/StructureManager.h"
#include "../world/PlanManager.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

// ══════════════════════════════════════════════════════════
// RoofRenderer — roofs as one sloped surface, eaves overhanging
// ══════════════════════════════════════════════════════════
// A roof piece (structures.toml shape = "slope") is a staircase
// of voxels: that's what you stand on, build against, break. With
// Settings → Roofs: Smooth this draws over it what a roof looks
// like (shaders/roof.*):
//   - one sloped top surface through the steps' outer edges, and a
//     smooth underside through their inner ones, so the steps are
//     hidden inside a slab (inside the house the ceiling is smooth)
//   - courses: rows of tiles, slates or thatch running along the
//     eave, each a little tilted (light catches its lower lip, the
//     row above shades its top), tiles and slates staggered with
//     joints, thatch in combed streaks; the block's own texture under
//     it, offset row to row so it doesn't repeat
//   - overhang: the eave runs on 3 voxels past the wall and down the
//     slope, the ends (verges) 2 past the gable, with a fascia, barge
//     boards and a soffit under them. Where another roof piece carries
//     on (along the ridge, or down the slope) there's no overhang
// Roofs of the hammer's Build tab (world/PlanManager.h, plan::Roof) are
// drawn the same way: each of their slopes a plane, cut where it meets
// the others (ridge, hips), edged with a fascia all round. Where two of
// a plan's roofs overlap, each is cut away under the other (2026-11-27),
// so an L's roofs meet in a valley.
// Only drawn: the voxels are as they were (the plain setting shows
// them). Lit like props: the world's baked light per vertex (block
// RGB, sky, canopy), sampled just off the surface.
class RoofRenderer {
public:
    bool init() { return shader.load("shaders/roof.vert", "shaders/roof.frag"); }
    void cleanup() {
        for (auto& [id, m] : meshes) m.release();
        for (auto& [id, m] : planMeshes) m.release();
        meshes.clear(); planMeshes.clear(); seen = ~0ull; seenPlans = ~0ull;
    }
    void setBlocks(std::shared_ptr<const BlockRenderTable> t) { table = std::move(t); cleanup(); }

    // Keep the meshes in step with the roofs placed (cheap when
    // nothing changed), relight a few each frame, draw them all
    void draw(const StructureManager& sm, const PlanManager* plans, const glm::mat4& view, const glm::mat4& proj, glm::vec3 camPos,
              const AtlasTexture& atlas, const PropLightFn& lightAt);

    size_t count() const { return meshes.size() + planMeshes.size(); }
    // plan id → world height: its roofs from there up aren't drawn (the build camera's cutaway)
    std::unordered_map<uint32_t, int> cuts;

    // ── The shape (public for tests) ──────────────────────
    // A roof piece's overhangs: 0 where another roof piece carries on
    struct Overhang { float eave = 0, left = 0, right = 0; };
    static constexpr float EAVE = 3.0f, VERGE = 2.0f;

    // Is the voxel at p part of another roof piece?
    static bool roofAt(const StructureManager& sm, glm::ivec3 p, uint32_t self) {
        const StructureInstance* o = sm.instanceAt(p);
        if (!o || o->id == self) return false;
        const StructureType* t = gStructures.get(o->type);
        return t && t->slope;
    }
    // Local (unturned) corner coordinates → world, for a piece W wide, R run
    static glm::vec3 toWorld(glm::vec3 lo, int rot, int W, int R, float x, float y, float z);
    static glm::vec3 dirToWorld(int rot, glm::vec3 n);
    // The low corner of a placed roof's box. A piece's origin is where
    // its unturned (0,0,0) voxel went; after a turn that's another
    // corner of the box, and toWorld() works from the low one
    static glm::vec3 cornerOf(const StructureInstance& s, const StructureType& t) {
        return glm::vec3(s.origin - gStructures.shape(t.id, s.spec, 0, s.rot).anchor);
    }
    // A placed roof's own (unturned) size: its width can be its own (PieceSpec w)
    static glm::ivec3 sizeOf(const StructureInstance& s, const StructureType& t) {
        return gStructures.shape(t.id, s.spec, 0, 0).size;
    }
    static Overhang overhangOf(const StructureManager& sm, const StructureInstance& s, const StructureType& t);

private:
    // pos (world), uv (voxels: along the eave, up the slope), normal,
    // atlas tile, style (0 tiles, 1 slate, 2 thatch, 3 trim), light
    struct Vert {
        float x, y, z, u, v, nx, ny, nz;
        uint8_t tileX, tileY, style, pad;
        uint8_t r, g, b, sky;
        float shade;
    };
    struct Mesh {
        GLuint vao = 0, vbo = 0;
        GLsizei count = 0;
        std::vector<Vert> verts;
        glm::vec3 centre{ 0.0f };
        float baseY = 0.0f;            // a plan roof's eaves (world)
        uint64_t sig = 0;
        int relightIn = 0;
        int fresh = 0;                 // relights left at the quick pace
        void release() {
            if (vbo) glDeleteBuffers(1, &vbo);
            if (vao) glDeleteVertexArrays(1, &vao);
            vao = vbo = 0; count = 0;
        }
    };

    Shader shader;
    std::shared_ptr<const BlockRenderTable> table;
    std::unordered_map<uint64_t, Mesh> meshes;            // roof pieces, by instance id
    std::unordered_map<uint64_t, Mesh> planMeshes;     // (plan << 16) | roof
    uint64_t seen = ~0ull, seenPlans = ~0ull;

    static uint8_t styleOf(const std::string& block) {
        if (block.find("thatch") != std::string::npos) return 2;
        if (block.find("slate") != std::string::npos) return 1;
        return 0;
    }

    void rebuild(const StructureManager& sm);

    void build(Mesh& m, const StructureInstance& s, const StructureType& t, const Overhang& o);

    // ── Plan roofs (the Build tab) ────────────────────────
    void rebuildPlans(const PlanManager& pm);
    // a convex polygon (x, z) cut to where a * x + b * z + c <= 0
    static std::vector<glm::vec2> clipPoly(const std::vector<glm::vec2>& in, glm::vec3 h);
    void buildPlanRoof(Mesh& m, const plan::Plan& p, const plan::Roof& r, uint16_t block);

    void relight(Mesh& m, const PropLightFn& lightAt);

    static void upload(Mesh& m);
};
