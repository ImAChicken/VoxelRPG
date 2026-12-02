#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <algorithm>
#include <iostream>
#include <vector>
#include "Shader.h"

// ══════════════════════════════════════════════════════════
// After the scene: bloom and soft highlights (Settings > Glow)
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-02; ROADMAP "Rendering: the look" steps 5-6.) The scene
// is drawn into a floating-point buffer (it can be brighter than white:
// lamps, the sun on water, glowing blocks), then:
//   bright   what's over the threshold, at half size (shaders/post_bright.frag)
//   down     halved again and again, a few levels (post_down.frag)
//   up       back up, each level added onto the one above (post_up.frag)
//   final    the scene plus the bloom, highlights rolled off softly instead
//            of clipping, onto the window (post_final.frag)
// The roll-off leaves everything under its knee as it was: the game's
// colours were tuned without it. Render scale still works: the scene uses
// part of the buffer (sw x sh of tw x th) and the final pass stretches it.
//
// OpenGLRenderer::beginScene / endScene use it when Settings > Glow is on.

class PostFx {
public:
    float threshold = 0.92f, knee = 0.35f;     // bloom: from how bright (0..1+)
    float strength = 0.55f;                     // how much bloom is added
    float shoulderKnee = 0.80f;                 // highlights: rolled off from here

    bool init() {
        bool ok = bright.load("shaders/post.vert", "shaders/post_bright.frag") &&
                  down.load("shaders/post.vert", "shaders/post_down.frag") &&
                  up.load("shaders/post.vert", "shaders/post_up.frag") &&
                  fin.load("shaders/post.vert", "shaders/post_final.frag");
        glGenVertexArrays(1, &vao);
        ready = ok;
        if (!ok) std::cerr << "PostFx: shaders failed (Glow off)\n";
        return ok;
    }
    bool ok() const { return ready; }

    // The scene's buffer, the size of the window (tw x th)
    GLuint sceneFbo() const { return fbo; }
    void ensureTarget(int w, int h) {
        if (fbo && w == tw && h == th) return;
        freeTarget();
        tw = w; th = h;
        glGenTextures(1, &color);
        glBindTexture(GL_TEXTURE_2D, color);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, tw, th, 0, GL_RGBA, GL_FLOAT, nullptr);
        params(GL_LINEAR);
        glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, tw, th);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) std::cerr << "PostFx: scene buffer incomplete\n";
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    // After the scene (drawn into sceneFbo, sw x sh of it): bloom, then onto the
    // window (winW x winH)
    void finish(int sw, int sh, int winW, int winH) {
        if (!ready || !fbo) return;
        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDepthMask(GL_FALSE);
        glBindVertexArray(vao);
        // the bloom's levels for this size (half the scene, then halving)
        const int bw = std::max(1, sw / 2), bh = std::max(1, sh / 2);
        if (bw != lw || bh != lh) makeLevels(bw, bh);
        // bright: scene → level 0
        glBindFramebuffer(GL_FRAMEBUFFER, levels[0].fbo);
        glViewport(0, 0, levels[0].w, levels[0].h);
        bright.use();
        bindTex(0, color);
        set2(bright, "uSrcScale", glm::vec2((float)sw / tw, (float)sh / th));
        set2(bright, "uTexel", glm::vec2(0.5f / tw, 0.5f / th));
        glUniform1i(glGetUniformLocation(bright.id, "uSrc"), 0);
        glUniform1f(glGetUniformLocation(bright.id, "uThreshold"), threshold);
        glUniform1f(glGetUniformLocation(bright.id, "uKnee"), knee);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        // down
        down.use();
        glUniform1i(glGetUniformLocation(down.id, "uSrc"), 0);
        for (size_t i = 1; i < levels.size(); i++) {
            glBindFramebuffer(GL_FRAMEBUFFER, levels[i].fbo);
            glViewport(0, 0, levels[i].w, levels[i].h);
            bindTex(0, levels[i - 1].tex);
            set2(down, "uTexel", glm::vec2(0.5f / levels[i - 1].w, 0.5f / levels[i - 1].h));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        // up: each level added onto the one above
        up.use();
        glUniform1i(glGetUniformLocation(up.id, "uSrc"), 0);
        glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
        for (size_t i = levels.size() - 1; i > 0; i--) {
            glBindFramebuffer(GL_FRAMEBUFFER, levels[i - 1].fbo);
            glViewport(0, 0, levels[i - 1].w, levels[i - 1].h);
            bindTex(0, levels[i].tex);
            set2(up, "uTexel", glm::vec2(1.0f / levels[i].w, 1.0f / levels[i].h));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_BLEND);
        // final: onto the window
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, winW, winH);
        fin.use();
        bindTex(0, color);
        bindTex(1, levels[0].tex);
        glUniform1i(glGetUniformLocation(fin.id, "uScene"), 0);
        glUniform1i(glGetUniformLocation(fin.id, "uBloom"), 1);
        set2(fin, "uSceneScale", glm::vec2((float)sw / tw, (float)sh / th));
        glUniform1f(glGetUniformLocation(fin.id, "uBloomStrength"), strength / (float)std::max<size_t>(1, levels.size()));
        glUniform1f(glGetUniformLocation(fin.id, "uKneeT"), shoulderKnee);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0);
        glBindVertexArray(0);
        glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST);
    }

    void cleanup() {
        freeTarget(); freeLevels();
        if (vao) { glDeleteVertexArrays(1, &vao); vao = 0; }
    }

private:
    Shader bright, down, up, fin;
    GLuint vao = 0;
    bool ready = false;
    GLuint fbo = 0, color = 0, depth = 0;
    int tw = 0, th = 0;
    struct Level { GLuint fbo = 0, tex = 0; int w = 0, h = 0; };
    std::vector<Level> levels;
    int lw = 0, lh = 0;

    static void params(GLint filter) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    static void bindTex(int unit, GLuint t) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, t); glActiveTexture(GL_TEXTURE0); }
    static void set2(const Shader& s, const char* n, glm::vec2 v) { glUniform2f(glGetUniformLocation(s.id, n), v.x, v.y); }
    void makeLevels(int w, int h) {
        freeLevels();
        lw = w; lh = h;
        for (int i = 0; i < 6 && w >= 4 && h >= 4; i++) {
            Level L; L.w = w; L.h = h;
            glGenTextures(1, &L.tex);
            glBindTexture(GL_TEXTURE_2D, L.tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, w, h, 0, GL_RGB, GL_FLOAT, nullptr);
            params(GL_LINEAR);
            glGenFramebuffers(1, &L.fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, L.fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, L.tex, 0);
            levels.push_back(L);
            w /= 2; h /= 2;
        }
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    void freeLevels() {
        for (Level& L : levels) { if (L.fbo) glDeleteFramebuffers(1, &L.fbo); if (L.tex) glDeleteTextures(1, &L.tex); }
        levels.clear(); lw = lh = 0;
    }
    void freeTarget() {
        if (fbo) glDeleteFramebuffers(1, &fbo);
        if (color) glDeleteTextures(1, &color);
        if (depth) glDeleteRenderbuffers(1, &depth);
        fbo = color = depth = 0; tw = th = 0;
    }
};
