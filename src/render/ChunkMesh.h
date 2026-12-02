#pragma once
#include <glad/glad.h>
#include <cstddef>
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
        , cutoutCount(o.cutoutCount), paneCount(o.paneCount)
    { std::copy(o.faceStart, o.faceStart + 7, faceStart); o.vao = 0; o.vbo = 0; o.opaqueCount = 0; o.cutoutCount = 0; o.paneCount = 0; takeSmooth(o); }

    ChunkMesh& operator=(ChunkMesh&& o) noexcept {
        if (this != &o) {
            cleanup();
            vao = o.vao; vbo = o.vbo;
            opaqueCount = o.opaqueCount;
            cutoutCount = o.cutoutCount;
            paneCount = o.paneCount;
            std::copy(o.faceStart, o.faceStart + 7, faceStart);
            o.vao = 0; o.vbo = 0;
            o.opaqueCount = 0; o.cutoutCount = 0; o.paneCount = 0;
            takeSmooth(o);
        }
        return *this;
    }

    void upload(const ChunkMeshData& data) {
        uploadSmooth(data.smooth);
        opaqueCount = (GLsizei)data.opaqueCount;
        for (int f = 0; f < 7; f++) faceStart[f] = (GLint)data.faceStart[f];
        if (faceStart[6] != opaqueCount) { for (int f = 0; f < 6; f++) faceStart[f] = 0; faceStart[6] = opaqueCount; }   // (no ranges: all one)
        paneCount = (GLsizei)data.paneCount;
        cutoutCount = (GLsizei)(data.vertices.size()
                                - data.opaqueCount - data.paneCount);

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

    // Leaves and other cut-out blocks — draw two-sided
    void drawCutout() const {
        if (vao == 0 || cutoutCount == 0) return;
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, opaqueCount, cutoutCount);
    }

    // Window glass: see-through sheets, drawn after all solid chunks
    void drawPanes() const {
        if (vao == 0 || paneCount == 0) return;
        glBindVertexArray(vao);
        glDrawArrays(GL_TRIANGLES, opaqueCount + cutoutCount, paneCount);
    }

    void cleanup() {
        releaseBuffers();
        opaqueCount = 0;
        cutoutCount = 0;
        paneCount = 0;
        smoothCount = 0;
    }

    // ── The smooth ground (render/SmoothMesher.h) ─────────
    // Its own buffers and shader (OpenGLRenderer::drawMesh switches to it)
    bool hasSmooth() const { return smoothCount > 0; }
    GLsizei smoothIndices() const { return smoothCount; }
    const uint8_t (&smoothSlots() const)[8][4] { return slots; }
    void drawSmooth() const {
        if (svao == 0 || smoothCount == 0) return;
        glBindVertexArray(svao);
        glDrawElements(GL_TRIANGLES, smoothCount, smoothType, nullptr);
    }

    bool    isEmpty()     const { return opaqueCount + cutoutCount + paneCount + smoothCount == 0; }
    bool    hasCutout()   const { return cutoutCount > 0; }
    bool    hasPanes()    const { return paneCount > 0; }
    GLsizei vertexCount() const { return opaqueCount + cutoutCount + paneCount + smoothCount; }
    GLsizei opaqueVertices() const { return opaqueCount; }

private:
    GLuint  vao = 0, vbo = 0;
    GLsizei opaqueCount = 0;
    GLsizei cutoutCount = 0;
    GLsizei paneCount = 0;
    GLint   faceStart[7] = { 0, 0, 0, 0, 0, 0, 0 };

    // the smooth ground's
    GLuint  svao = 0, svbo = 0, sebo = 0;
    GLsizei smoothCount = 0;
    GLenum  smoothType = GL_UNSIGNED_INT;
    uint8_t slots[8][4] = {};

    void takeSmooth(ChunkMesh& o) {
        svao = o.svao; svbo = o.svbo; sebo = o.sebo; smoothCount = o.smoothCount; smoothType = o.smoothType;
        std::copy(&o.slots[0][0], &o.slots[0][0] + 32, &slots[0][0]);
        o.svao = 0; o.svbo = 0; o.sebo = 0; o.smoothCount = 0;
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
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)offsetof(SmoothVertex, w));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)(offsetof(SmoothVertex, w) + 4));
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
    void releaseBuffers() { releaseCubeBuffers(); releaseSmooth(); }
};
