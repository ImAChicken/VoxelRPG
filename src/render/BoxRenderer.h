#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <iostream>

// ══════════════════════════════════════════════════════════
// BoxRenderer — plain coloured boxes in the world
// ══════════════════════════════════════════════════════════
// A stand-in for things that have no model yet. Right now
// that is the player's body in third person; the real
// player model replaces it later. Also handy for debug
// markers.
//
// One unit cube lives on the GPU; each box is that cube
// stretched, turned and moved by a matrix.
class BoxRenderer {
public:
    bool init();

    // Draw one box.
    //   base    centre of the bottom face, world voxels
    //   size    width (x), height (y), depth (z)
    //   yawDeg  turn about the vertical axis; 0 = the box's
    //           +X side faces world +X
    //   color   red, green, blue, each 0..1
    void draw(const glm::mat4& viewProj, glm::vec3 base,
              glm::vec3 size, float yawDeg, glm::vec3 color, bool keepCull = false);

    // A thin bar from a to b (a rope, a beam), 'thick' voxels across
    void beam(const glm::mat4& viewProj, glm::vec3 a, glm::vec3 b, float thick, glm::vec3 color);

    // The toon outline of a box (the characters' edge lines, for
    // bodies drawn as boxes): its back faces only, grown by
    // 'thick' voxels all round, in the line colour. Drawn before or
    // after the box itself; the box's own faces hide the inside.
    void drawOutline(const glm::mat4& viewProj, glm::vec3 base, glm::vec3 size, float yawDeg,
                     glm::vec3 color, float thick);

    void cleanup() {
        if (vbo)     glDeleteBuffers(1, &vbo);
        if (vao)     glDeleteVertexArrays(1, &vao);
        if (program) glDeleteProgram(program);
        vbo = vao = program = 0;
    }

private:
    GLuint program = 0, vao = 0, vbo = 0;
    GLint  locViewProj = -1, locModel = -1, locColor = -1;

    static GLuint compile(GLenum type, const char* src);
};
