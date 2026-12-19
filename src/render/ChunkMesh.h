#pragma once
#include <glad/glad.h>
#include <cstddef>
#include <cmath>
#include <algorithm>
#include <glm/glm.hpp>
#include "render/Mesher.h"

// ── ChunkMesh — one chunk's triangles on the GPU ──────────
// The CPU-side ChunkMeshData is built on a worker thread by
// ChunkMesher. upload() copies it into a vertex buffer and
// must be called on the main thread (the one that owns the
// OpenGL context).
class ChunkMesh {
public:
    ChunkMesh() = default;
    ~ChunkMesh() { cleanup(); }

    ChunkMesh(const ChunkMesh&)            = delete;
    ChunkMesh& operator=(const ChunkMesh&) = delete;

    ChunkMesh(ChunkMesh&& o) noexcept
        : vao(o.vao), vbo(o.vbo)
        , opaqueCount(o.opaqueCount)
        , cutoutCount(o.cutoutCount), paneCount(o.paneCount), waterCount(o.waterCount)
    { std::copy(o.faceStart, o.faceStart + 7, faceStart); o.vao = 0; o.vbo = 0; o.opaqueCount = 0; o.cutoutCount = 0; o.paneCount = 0; o.waterCount = 0; takeSmooth(o); }

    ChunkMesh& operator=(ChunkMesh&& o) noexcept {
        if (this != &o) {
            cleanup();
            vao = o.vao; vbo = o.vbo;
            opaqueCount = o.opaqueCount;
            cutoutCount = o.cutoutCount;
            paneCount = o.paneCount;
            waterCount = o.waterCount; o.waterCount = 0;
            std::copy(o.faceStart, o.faceStart + 7, faceStart);
            o.vao = 0; o.vbo = 0;
            o.opaqueCount = 0; o.cutoutCount = 0; o.paneCount = 0;
            takeSmooth(o);
        }
        return *this;
    }

    void upload(const ChunkMeshData& data) {
        uploadSmooth(data.smooth);
        uploadCards(data.cards);
        for (int g = 0; g <= leafcards::GROUPS; g++) cardStart[g] = (GLint)data.cardStart[g];
        if (cardStart[leafcards::GROUPS] != cardCount) { for (int g = 0; g < leafcards::GROUPS; g++) cardStart[g] = 0; cardStart[leafcards::GROUPS] = cardCount; }
        uploadCrown(data.crown);
        opaqueCount = (GLsizei)data.opaqueCount;
        for (int f = 0; f < 7; f++) faceStart[f] = (GLint)data.faceStart[f];
        if (faceStart[6] != opaqueCount) { for (int f = 0; f < 6; f++) faceStart[f] = 0; faceStart[6] = opaqueCount; }   // (no ranges: all one)
        paneCount = (GLsizei)data.paneCount;
        waterCount = (GLsizei)data.waterCount;
        falls = data.falls;
        cardLeafCount = (GLsizei)data.cardLeafCount;
        plantCount = (GLsizei)data.plantCount;
        cutoutCount = (GLsizei)(data.vertices.size()
                                - data.opaqueCount - data.paneCount - data.waterCount);

        if (data.vertices.empty()) {
            // Nothing to draw — release any old buffers (the smooth ground has its own)
            releaseCubeBuffers();
            return;
        }

        if (vao == 0) {
            glGenVertexArrays(1, &vao);
            glGenBuffers(1, &vbo);
        }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER,
            (GLsizeiptr)(data.vertices.size() * sizeof(ChunkVertex)),
            data.vertices.data(), GL_STATIC_DRAW);

        // location 0 — x, y, z, face   (4 unsigned bytes)
        // location 1 — tileX, tileY    (+ 2 padding bytes)
        // The "I" in glVertexAttribIPointer keeps them as
        // integers in the shader instead of converting to float
        glVertexAttribIPointer(0, 4, GL_UNSIGNED_BYTE,
            sizeof(ChunkVertex),
            (void*)offsetof(ChunkVertex, x));
        glEnableVertexAttribArray(0);

        glVertexAttribIPointer(1, 4, GL_UNSIGNED_BYTE,
            sizeof(ChunkVertex),
            (void*)offsetof(ChunkVertex, tileX));
        glEnableVertexAttribArray(1);

        glBindVertexArray(0);
    }

    // Solid blocks — draw with back-face culling on. cam: the camera
    // from the section's corner (vox): a direction whose faces all
    // face away from it is skipped (Face order: +y -y +z -z -x +x).
    // Returns the vertices drawn.
    GLsizei drawOpaque(glm::vec3 cam = glm::vec3(64.0f)) const {
        if (vao == 0 || opaqueCount == 0) return 0;
        const float S = 128.0f;                                 // (VOXEL_DIM: a section's size)
        const bool see[6] = { cam.y > 0.0f, cam.y < S, cam.z > 0.0f, cam.z < S, cam.x < S, cam.x > 0.0f };
        GLint first[6]; GLsizei count[6]; int n = 0; GLsizei drawn = 0;
        for (int f = 0; f < 6; f++) {
            GLsizei c = faceStart[f + 1] - faceStart[f];
            if (!see[f] || c <= 0) continue;
            if (n > 0 && first[n - 1] + count[n - 1] == faceStart[f]) count[n - 1] += c;     // (next to the last: one run)
            else { first[n] = faceStart[f]; count[n] = c; n++; }
            drawn += c;
        }
        if (n == 0) return 0;
        glBindVertexArray(vao);
        if (n == 1) glDrawArrays(GL_TRIANGLES, first[0], count[0]);
        else glMultiDrawArrays(GL_TRIANGLES, first, count, n);
        return drawn;
    }

    // Leaves and other cut-out blocks — draw two-sided. carded: the leaf
    // cubes under cards too (the last of them; near, the crowns' blobs and
    // the cards stand in for them, so they're left out). Returns the vertices
    GLsizei drawCutout(bool carded = true) const {
        const GLsizei n = carded ? cutoutCount : cutoutCount - cardLeafCount;
        if (vao == 0 || n <= 0) return 0;
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, opaqueCount, n);
        return n;
    }
    // For the sun's maps: the cut-out leaves without the plants (they cast
    // none), and the leaf cubes under cards only if 'carded'
    GLsizei drawCutoutLeaves(bool carded) const {
        if (vao == 0 || cutoutCount == 0) return 0;
        const GLsizei leaves = cutoutCount - plantCount - cardLeafCount;
        GLint first[2]; GLsizei count[2]; int n = 0;
        if (leaves > 0) { first[n] = opaqueCount; count[n] = leaves; n++; }
        if (carded && cardLeafCount > 0) { first[n] = opaqueCount + leaves + plantCount; count[n] = cardLeafCount; n++; }
        if (n == 0) return 0;
        glBindVertexArray(vao);
        glMultiDrawArrays(GL_TRIANGLES, first, count, n);
        return (n > 0 ? count[0] : 0) + (n > 1 ? count[1] : 0);
    }
    GLsizei cutoutVertices() const { return cutoutCount; }
    GLsizei cardLeafVertices() const { return cardLeafCount; }
    GLsizei waterVertices() const { return waterCount; }
    GLsizei cardVertices() const { return cardCount; }
    GLsizei crownIndices() const { return crownCount; }

    // Window glass: see-through sheets, drawn after all solid chunks
    void drawPanes() const {
        if (vao == 0 || paneCount == 0) return;
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, opaqueCount + cutoutCount, paneCount);
    }

    // The water's top with waves: after the solid world, blended
    void drawWater() const {
        if (vao == 0 || waterCount == 0) return;
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, opaqueCount + cutoutCount + paneCount, waterCount);
    }
    bool hasWater() const { return waterCount > 0; }
    std::vector<glm::vec4> falls;    // waterfalls' feet, section-local (ChunkMeshData::falls): their spray

    void cleanup() {
        releaseBuffers();
        opaqueCount = 0;
        cutoutCount = 0;
        cardLeafCount = 0;
        plantCount = 0;
        paneCount = 0;
        waterCount = 0;
        smoothCount = 0;
        cardCount = 0;
    }

    // ── The smooth ground (render/SmoothMesher.h) ─────────
    // Its own buffers and shader (OpenGLRenderer::drawMesh switches to it)
    bool hasSmooth() const { return smoothCount > 0; }
    // the leaf cards (render/LeafCards.h)
    bool hasCards() const { return cardCount > 0; }
    // 'cam': the camera from the section's corner; the groups of cards facing
    // out the far side of their crowns from it are skipped (behind the blobs)
    // share: the part of each group drawn (its cards are in a shuffled order:
    // a share is an even thinning). Returns the vertices drawn
    GLsizei drawCards(glm::vec3 cam = glm::vec3(64.0f), float share = 1.0f) const {
        if (cvao == 0 || cardCount == 0) return 0;
        const float S = 128.0f;
        const bool see[leafcards::GROUPS] = { cam.y > 0.0f, cam.y < S, cam.z > 0.0f, cam.z < S, cam.x < S, cam.x > 0.0f, true };
        GLint first[leafcards::GROUPS]; GLsizei count[leafcards::GROUPS]; int n = 0;
        GLsizei drawn = 0;
        for (int g = 0; g < leafcards::GROUPS; g++) {
            GLsizei c = cardStart[g + 1] - cardStart[g];
            if (share < 1.0f) c = (GLsizei)(std::ceil(c / 6 * share)) * 6;
            if (!see[g] || c <= 0) continue;
            if (n > 0 && first[n - 1] + count[n - 1] == cardStart[g]) count[n - 1] += c;
            else { first[n] = cardStart[g]; count[n] = c; n++; }
            drawn += c;
        }
        if (n == 0) return 0;
        glBindVertexArray(cvao);
        glMultiDrawArrays(GL_TRIANGLES, first, count, n);
        return drawn;
    }
    // the crowns' soft middles (render/CrownMesher.h)
    bool hasCrown() const { return crownCount > 0; }
    void drawCrown() const {
        if (kvao == 0 || crownCount == 0) return;
        glBindVertexArray(kvao);
        glDrawElements(GL_TRIANGLES, crownCount, crownType, nullptr);
    }
    GLsizei smoothIndices() const { return smoothCount; }
    const uint8_t (&smoothSlots() const)[8][4] { return slots; }
    void drawSmooth() const {
        if (svao == 0 || smoothCount == 0) return;
        glBindVertexArray(svao);
        glDrawElements(GL_TRIANGLES, smoothCount, smoothType, nullptr);
    }

    bool    isEmpty()     const { return opaqueCount + cutoutCount + paneCount + waterCount + smoothCount + cardCount + crownCount == 0; }
    bool    hasCutout()   const { return cutoutCount > 0; }
    bool    hasPanes()    const { return paneCount > 0; }
    GLsizei vertexCount() const { return opaqueCount + cutoutCount + paneCount + waterCount + smoothCount + cardCount + crownCount; }
    GLsizei opaqueVertices() const { return opaqueCount; }

private:
    GLuint  vao = 0, vbo = 0;
    GLsizei opaqueCount = 0;
    GLsizei cutoutCount = 0;
    GLsizei paneCount = 0;
    GLsizei waterCount = 0;
    GLsizei cardLeafCount = 0;          // the cut-outs' last: leaf cubes under cards
    GLsizei plantCount = 0;             // the cut-outs' middle: plants
    GLint   faceStart[7] = { 0, 0, 0, 0, 0, 0, 0 };

    // the smooth ground's
    GLuint  svao = 0, svbo = 0, sebo = 0;
    GLsizei smoothCount = 0;
    GLenum  smoothType = GL_UNSIGNED_INT;
    uint8_t slots[8][4] = {};

    GLuint  cvao = 0, cvbo = 0;
    GLsizei cardCount = 0;
    GLint   cardStart[leafcards::GROUPS + 1] = {};
    GLuint  kvao = 0, kvbo = 0, kebo = 0;
    GLsizei crownCount = 0;
    GLenum  crownType = GL_UNSIGNED_INT;
    void uploadCrown(const crown::Mesh& m) {
        crownCount = (GLsizei)m.idx.size();
        if (m.idx.empty()) { releaseCrown(); return; }
        if (kvao == 0) { glGenVertexArrays(1, &kvao); glGenBuffers(1, &kvbo); glGenBuffers(1, &kebo); }
        glBindVertexArray(kvao);
        glBindBuffer(GL_ARRAY_BUFFER, kvbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(m.verts.size() * sizeof(crown::Vertex)), m.verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, kebo);
        if (m.verts.size() < 65536) {                               // (16-bit indices: half the memory and reading)
            std::vector<uint16_t> i16(m.idx.begin(), m.idx.end());
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(i16.size() * 2), i16.data(), GL_STATIC_DRAW);
            crownType = GL_UNSIGNED_SHORT;
        } else {
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(m.idx.size() * sizeof(uint32_t)), m.idx.data(), GL_STATIC_DRAW);
            crownType = GL_UNSIGNED_INT;
        }
        const GLsizei st = sizeof(crown::Vertex);
        glVertexAttribIPointer(0, 3, GL_UNSIGNED_SHORT, st, (void*)offsetof(crown::Vertex, x));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, st, (void*)offsetof(crown::Vertex, nx));
        glEnableVertexAttribArray(1);
        glVertexAttribIPointer(2, 2, GL_UNSIGNED_BYTE, st, (void*)offsetof(crown::Vertex, tileX));
        glEnableVertexAttribArray(2);
        glBindVertexArray(0);
    }
    void releaseCrown() {
        if (kvao) { glDeleteVertexArrays(1, &kvao); kvao = 0; }
        if (kvbo) { glDeleteBuffers(1, &kvbo); kvbo = 0; }
        if (kebo) { glDeleteBuffers(1, &kebo); kebo = 0; }
        crownCount = 0;
    }
    void uploadCards(const std::vector<leafcards::Vertex>& v) {
        cardCount = (GLsizei)v.size();
        if (v.empty()) { releaseCards(); return; }
        if (cvao == 0) { glGenVertexArrays(1, &cvao); glGenBuffers(1, &cvbo); }
        glBindVertexArray(cvao);
        glBindBuffer(GL_ARRAY_BUFFER, cvbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(v.size() * sizeof(leafcards::Vertex)), v.data(), GL_STATIC_DRAW);
        const GLsizei st = sizeof(leafcards::Vertex);
        glVertexAttribIPointer(0, 3, GL_UNSIGNED_SHORT, st, (void*)offsetof(leafcards::Vertex, x));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, st, (void*)offsetof(leafcards::Vertex, nx));
        glEnableVertexAttribArray(1);
        glVertexAttribIPointer(2, 4, GL_UNSIGNED_BYTE, st, (void*)offsetof(leafcards::Vertex, corner));   // corner, tileX, tileY, depth
        glEnableVertexAttribArray(2);
        glVertexAttribIPointer(3, 1, GL_UNSIGNED_BYTE, st, (void*)offsetof(leafcards::Vertex, phase));
        glVertexAttribIPointer(4, 1, GL_UNSIGNED_SHORT, st, (void*)offsetof(leafcards::Vertex, toCenter));
        glEnableVertexAttribArray(4);
        glEnableVertexAttribArray(3);
        glBindVertexArray(0);
    }
    void releaseCards() {
        if (cvao) { glDeleteVertexArrays(1, &cvao); cvao = 0; }
        if (cvbo) { glDeleteBuffers(1, &cvbo); cvbo = 0; }
        cardCount = 0;
    }
    void takeCards(ChunkMesh& o) {
        cvao = o.cvao; cvbo = o.cvbo; cardCount = o.cardCount;
        std::copy(o.cardStart, o.cardStart + leafcards::GROUPS + 1, cardStart);
        o.cvao = 0; o.cvbo = 0; o.cardCount = 0;
        kvao = o.kvao; kvbo = o.kvbo; kebo = o.kebo; crownCount = o.crownCount; crownType = o.crownType;
        o.kvao = 0; o.kvbo = 0; o.kebo = 0; o.crownCount = 0;
    }

    void takeSmooth(ChunkMesh& o) {
        svao = o.svao; svbo = o.svbo; sebo = o.sebo; smoothCount = o.smoothCount; smoothType = o.smoothType;
        cardLeafCount = o.cardLeafCount; o.cardLeafCount = 0;
        plantCount = o.plantCount; o.plantCount = 0;
        falls = std::move(o.falls); o.falls.clear();
        std::copy(&o.slots[0][0], &o.slots[0][0] + 32, &slots[0][0]);
        o.svao = 0; o.svbo = 0; o.sebo = 0; o.smoothCount = 0;
        takeCards(o);
    }

    void uploadSmooth(const SmoothMesh& m) {
        smoothCount = (GLsizei)m.idx.size();
        std::copy(&m.slots[0][0], &m.slots[0][0] + 32, &slots[0][0]);
        if (m.idx.empty()) { releaseSmooth(); return; }
        if (svao == 0) { glGenVertexArrays(1, &svao); glGenBuffers(1, &svbo); glGenBuffers(1, &sebo); }
        glBindVertexArray(svao);
        glBindBuffer(GL_ARRAY_BUFFER, svbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(m.verts.size() * sizeof(SmoothVertex)), m.verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sebo);
        if (m.verts.size() < 65536) {                               // (16-bit indices: half the memory)
            std::vector<uint16_t> i16(m.idx.begin(), m.idx.end());
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(i16.size() * 2), i16.data(), GL_STATIC_DRAW);
            smoothType = GL_UNSIGNED_SHORT;
        } else {
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(m.idx.size() * 4), m.idx.data(), GL_STATIC_DRAW);
            smoothType = GL_UNSIGNED_INT;
        }
        const GLsizei st = sizeof(SmoothVertex);
        glVertexAttribIPointer(0, 3, GL_UNSIGNED_SHORT, st, (void*)offsetof(SmoothVertex, x));
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, st, (void*)offsetof(SmoothVertex, nx));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(4, 1, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(SmoothVertex, ao));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(SmoothVertex, w));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)(offsetof(SmoothVertex, w) + 4));
        glEnableVertexAttribArray(5);
        glVertexAttribIPointer(5, 2, GL_UNSIGNED_BYTE, st, (void*)offsetof(SmoothVertex, pad2));   // (a round trunk's bark tile)
        glEnableVertexAttribArray(3);
        glBindVertexArray(0);
    }

    void releaseSmooth() {
        if (svao) { glDeleteVertexArrays(1, &svao); svao = 0; }
        if (svbo) { glDeleteBuffers(1, &svbo); svbo = 0; }
        if (sebo) { glDeleteBuffers(1, &sebo); sebo = 0; }
        smoothCount = 0;
    }

    void releaseCubeBuffers() {
        if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
        if (vbo) { glDeleteBuffers(1, &vbo);      vbo = 0; }
    }
    void releaseBuffers() { releaseCubeBuffers(); releaseSmooth(); releaseCards(); releaseCrown(); }
};
