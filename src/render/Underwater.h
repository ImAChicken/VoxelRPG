#pragma once
// The view under the water (Eddie, 2026-12-21: "we need an underwater view as well. We should be able to see the
// same surface texture with a few additional shader passes to make it look underwater").
//
// When the eye is under the surface (main.cpp: FrameLight::underwater), after the whole scene is drawn:
//   rays     light shafts hanging from the surface's web, at a quarter of the size (under_rays.frag)
//   blur     … softened, across then up (under_blur.frag)
//   final    the scene bent a little, the web's light on the bottom, the blue with distance, the shafts
//            (underwater.frag), back over the scene
// The surface itself, seen from below, is chunk.frag's (uSubmerged 2): the same web as from above. It writes its
// depth then (OpenGLRenderer::beginWater), so the blue stops at it. Works on whatever is being drawn into: the glow's
// buffer, the scaled one or the window. Settings > World > Under water (Settings::underwater).

#include "render/Shader.h"
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>

class UnderwaterPass {
public:
    struct Look {
        glm::mat4 invViewProj{ 1.0f };
        glm::vec3 cam{ 0.0f }, lightDir{ 0, 1, 0 }, skyLight{ 1.0f }, wind{ 0.0f };
        float time = 0.0f, surface = 0.0f;     // the surface over the eye (world y)
        glm::vec4 glow{ 0.0f };                // the water's own light, and how much of it (shaders/glowlake.glsl)
        float sky = 1.0f;                      // how much of the sky's light reaches the water here (0 in a cave)
    };

    // 'depth': a copy of the scene's depth, as big as the viewport (OpenGLRenderer::copySceneDepth)
    void draw(GLuint depth, const Look& k) {
        if (!ready && !init()) return;
        GLint vp[4] = { 0, 0, 0, 0 }, fb = 0;
        glGetIntegerv(GL_VIEWPORT, vp);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fb);
        const int w = vp[2], h = vp[3];
        if (w <= 0 || h <= 0) return;
        if (w != W || h != H) resize(w, h);
        // the scene so far (a blit: it also resolves a multisampled window)
        glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)fb);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, scene.fbo);
        glBlitFramebuffer(vp[0], vp[1], vp[0] + w, vp[1] + h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);

        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDepthMask(GL_FALSE);
        glBindVertexArray(vao);
        const int qw = std::max(1, w / 4), qh = std::max(1, h / 4);
        glViewport(0, 0, qw, qh);
        glBindFramebuffer(GL_FRAMEBUFFER, rays[0].fbo);
        look(raysP, k);
        tex(raysP, "uDepth", 0, depth);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        blurP.use();
        for (int i = 0; i < 2; i++) {
            glBindFramebuffer(GL_FRAMEBUFFER, rays[1 - i].fbo);
            tex(blurP, "uSrc", 0, rays[i].tex);
            glUniform2f(glGetUniformLocation(blurP.id, "uStep"), i ? 0.0f : 1.0f / qw, i ? 1.0f / qh : 0.0f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb);
        glViewport(vp[0], vp[1], w, h);
        look(finalP, k);
        tex(finalP, "uScene", 0, scene.tex);
        tex(finalP, "uDepth", 1, depth);
        tex(finalP, "uRays", 2, rays[0].tex);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        for (int i = 2; i >= 0; i--) { glActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, 0); }
        glBindVertexArray(0);
        glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE);
    }

private:
    struct Target { GLuint fbo = 0, tex = 0; };
    Shader raysP, blurP, finalP;
    Target scene, rays[2];
    GLuint vao = 0;
    int W = 0, H = 0;
    bool ready = false, failed = false;

    bool init() {
        if (failed) return false;
        ready = raysP.load("shaders/post.vert", "shaders/under_rays.frag") &&
                blurP.load("shaders/post.vert", "shaders/under_blur.frag") &&
                finalP.load("shaders/post.vert", "shaders/underwater.frag");
        failed = !ready;
        if (ready) glGenVertexArrays(1, &vao);
        return ready;
    }
    static void look(Shader& s, const Look& k) {
        s.use();
        auto at = [&](const char* n) { return glGetUniformLocation(s.id, n); };
        glUniformMatrix4fv(at("uInvViewProj"), 1, GL_FALSE, glm::value_ptr(k.invViewProj));
        glUniform3fv(at("uCam"), 1, glm::value_ptr(k.cam));
        glUniform3fv(at("uLightDir"), 1, glm::value_ptr(k.lightDir));
        glUniform3fv(at("uSkyLight"), 1, glm::value_ptr(k.skyLight));
        glUniform3fv(at("uWind"), 1, glm::value_ptr(k.wind));
        glUniform1f(at("uTime"), k.time);
        glUniform1f(at("uSurface"), k.surface);
        glUniform1f(at("uSky"), k.sky);
        glUniform4fv(at("uGlow"), 1, glm::value_ptr(k.glow));
    }
    static void tex(const Shader& s, const char* n, int unit, GLuint t) {
        glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, t); glActiveTexture(GL_TEXTURE0);
        glUniform1i(glGetUniformLocation(s.id, n), unit);
    }
    static void target(Target& t, int w, int h, GLenum format) {
        if (!t.tex) { glGenTextures(1, &t.tex); glGenFramebuffers(1, &t.fbo); }
        glBindTexture(GL_TEXTURE_2D, t.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    void resize(int w, int h) {
        W = w; H = h;
        target(scene, w, h, GL_RGBA16F);
        for (Target& t : rays) target(t, std::max(1, w / 4), std::max(1, h / 4), GL_R16F);
    }
};
