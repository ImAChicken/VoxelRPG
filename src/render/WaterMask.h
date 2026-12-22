#pragma once
// Where bodies meet the water (Eddie, 2026-12-21: "The intersection between the player and water surface should
// be traced and a white foam should fill that part of the waters surface and a bit out from the player").
//
// Each frame, the bodies standing or swimming in water near the camera are drawn from straight above into a small
// mask (SIZE texels over SPAN voxels, centred on the camera), each one cut to a thin band round its own water's
// surface (the orthographic view's near and far planes: BAND voxels above and below). What's left is the body's
// outline at the waterline: filled where it lies along the surface (a swimmer's back), and its edges drawn as lines
// for the upright parts (seen from above they're edge-on and wouldn't fill). The water's shader (chunk.frag,
// uBodyFoam) reads the mask at the water's own point: white over the outline, and out a little from it through the
// mask's blurrier mip levels, broken up by noise. Settings > World > Water foam (Settings::bodyFoam).
//
// GL only: drawn in main.cpp after the bodies, read by OpenGLRenderer::beginWater (texture unit 24).

#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <functional>

class WaterMask {
public:
    static constexpr int   SIZE = 256;         // texels a side (4 a voxel)
    static constexpr float SPAN = 64.0f;       // voxels a side
    // ... and while a long body's near (the sea serpent: it fights from further off than people do), a mask this many times
    // as wide with the same texels a voxel, so the foam looks the same (Eddie, 2026-12-22: "the serpent intersecting the
    // water surface should also draw white foam on the surface"). Made the first time it's wanted
    static constexpr int   WIDE = 5;
    static constexpr float BAND = 0.6f;        // voxels above and below the surface kept

    GLuint texture() const { return set[wide].tex; }
    // x0, z0 of the mask's corner, 1 / SPAN, and 1 when it holds anything this frame (else the water skips it)
    glm::vec4 rect() const { return glm::vec4(origin.x, origin.y, 1.0f / span(), used ? 1.0f : 0.0f); }

    // Start a frame's mask round 'centre' (the camera); snapped to whole texels so it doesn't shimmer as it moves
    void begin(glm::vec3 centre, bool wideOne = false) {
        wide = wideOne ? 1 : 0;
        if (!set[wide].fbo) make();
        const float texel = SPAN / SIZE;
        origin = glm::vec2(std::floor(centre.x / texel) * texel - span() * 0.5f, std::floor(centre.z / texel) * texel - span() * 0.5f);
        used = false;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prevFbo);
        glGetIntegerv(GL_VIEWPORT, prevView);
        glBindFramebuffer(GL_FRAMEBUFFER, set[wide].fbo);
        glViewport(0, 0, size(), size());
        glDisable(GL_BLEND);
        glClearColor(0, 0, 0, 0);
        glClearDepth(1.0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    // The view for a body in water whose surface is at 'top': straight down, the band round the surface only.
    // draw(viewProj) draws the body with it; called filled, then as lines. grow: voxels it's spread out on every side (a
    // big body churns up more round it), by drawing it again a little off to each
    void body(float top, const std::function<void(const glm::mat4&)>& draw, float grow = 0.0f) {
        const glm::vec2 c = origin + glm::vec2(span() * 0.5f);
        // looking down -y from just over the band; x across, -z up the picture (so v runs with +z)
        const glm::mat4 view = glm::lookAt(glm::vec3(c.x, top + BAND + 1.0f, c.y), glm::vec3(c.x, top - 10.0f, c.y), glm::vec3(0, 0, -1));
        const glm::mat4 proj = glm::ortho(-span() * 0.5f, span() * 0.5f, -span() * 0.5f, span() * 0.5f, 1.0f, 1.0f + 2.0f * BAND);
        const glm::mat4 vp = proj * view;
        draw(vp);
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        draw(vp);
        for (int ring = 1; ring <= 2 && grow > 0.0f; ring++) for (int k = 0; k < 8; k++) {
            const float a = 0.7853982f * (float)k + 0.39f * (float)ring, r = grow * 0.5f * (float)ring;
            draw(glm::translate(vp, glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r)));
        }
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        used = true;
    }

    // Done: the blurrier levels made (the shader's "a bit out"), the frame's framebuffer and viewport back
    void end() {
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prevFbo);
        glViewport(prevView[0], prevView[1], prevView[2], prevView[3]);
        if (used) { glBindTexture(GL_TEXTURE_2D, set[wide].tex); glGenerateMipmap(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, 0); }
    }

    void cleanup() {
        for (Set& s : set) {
            if (s.fbo) { glDeleteFramebuffers(1, &s.fbo); glDeleteTextures(1, &s.tex); glDeleteRenderbuffers(1, &s.depth); }
            s = Set();
        }
    }

private:
    struct Set { GLuint fbo = 0, tex = 0, depth = 0; } set[2];     // the usual one, the wide one
    int wide = 0;
    float span() const { return SPAN * (wide ? WIDE : 1); }
    int   size() const { return SIZE * (wide ? WIDE : 1); }
    GLint prevFbo = 0, prevView[4] = { 0, 0, 0, 0 };
    glm::vec2 origin{ 0.0f };
    bool used = false;

    void make() {
        GLuint &fbo = set[wide].fbo, &tex = set[wide].tex, &depth = set[wide].depth;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        const int levels = 1 + (int)std::log2((float)size());
        glTexStorage2D(GL_TEXTURE_2D, levels, GL_RGBA8, size(), size());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size(), size());
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
};
