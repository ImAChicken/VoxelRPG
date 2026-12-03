#pragma once
#include <glad/glad.h>
#include "render/UniformCache.h"
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <iostream>

// ══════════════════════════════════════════════════════════
// Shadows from the sun (Settings > Shadows)
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-02; ROADMAP "Rendering: the look" step 6.) The world as
// the sun sees it, its depth only, round the camera: a near map (sharp) and
// a far one (wider, softer). Anything nearer the sun than what's at a point
// shades it: trees, houses, the ground's own bumps, leaf cards (their
// clusters' shapes), plants. Drawn with the world's own shaders in a
// depth-only pass (uShadowPass), so swaying leaves and waves cast what's
// seen. Read in shaders/terrainlight.glsl's sunLight(), so everything that
// takes the sun from there (blocks, the smooth ground, leaf cards, roofs,
// props, the far view) gets them, with the hills' shadows and the clouds'.
// The maps follow the camera in whole texels (no crawling at their edges).
// At night the moon casts them, fainter.
//
// High: 2 maps of 2048 (48 and 200 voxels round); Low: 1 of 1024 (96).

struct ShadowMaps {
    GLuint fbo = 0, tex = 0;
    int size = 0, layers = 0;
    int cascades = 0;                   // in use this frame (0: none)
    glm::mat4 vp[2] = { glm::mat4(1.0f), glm::mat4(1.0f) };
    float strength = 1.0f;              // how dark (the moon's are fainter)
    bool farValid = false;              // the far map (layer 1) holds a drawing still good to read (Settings > Far shadows)

    void ensure(int s, int n) {
        if (tex && s == size && n <= layers) return;
        cleanup();
        farValid = false;
        size = s; layers = 2;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, size, size, layers, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glGenFramebuffers(1, &fbo);
    }

    // The sun's view of a cascade round 'center': radius r (voxels), looking
    // along 'toLight' reversed; snapped to whole texels
    glm::mat4 cascade(glm::vec3 center, glm::vec3 toLight, float r) const {
        const glm::vec3 d = glm::normalize(toLight);
        const glm::vec3 up = std::fabs(d.y) > 0.95f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
        const float depth = 420.0f;
        glm::mat4 view = glm::lookAt(center + d * depth, center, up);
        glm::mat4 proj = glm::ortho(-r, r, -r, r, 1.0f, depth * 2.0f);
        // snap: move the view so the centre lands on a whole texel
        glm::vec4 c = proj * view * glm::vec4(center, 1.0f);
        const float texels = size * 0.5f;
        glm::vec2 off = glm::vec2(std::round(c.x * texels), std::round(c.y * texels)) / texels - glm::vec2(c.x, c.y);
        proj = glm::translate(glm::mat4(1.0f), glm::vec3(off, 0.0f)) * proj;
        return proj * view;
    }

    // Start drawing cascade c into its layer (depth only)
    void beginLayer(int c) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, tex, 0, c);
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
        glViewport(0, 0, size, size);
        glClear(GL_DEPTH_BUFFER_BIT);
    }

    // For a shader that reads them (shaders/terrainlight.glsl): unit 8 (6, 7: the hills' maps; 9: leaf cards)
    void bindUniforms(GLuint p) const {
        glActiveTexture(GL_TEXTURE8);
        glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
        glActiveTexture(GL_TEXTURE0);
        glUniform1i(uniformLoc(p, "uShadowMap"), 8);
        glUniformMatrix4fv(uniformLoc(p, "uShadowMat"), 2, GL_FALSE, glm::value_ptr(vp[0]));
        glUniform4f(uniformLoc(p, "uShadowInfo"), (float)(tex ? cascades : 0), size ? 1.0f / size : 0.0f, 0.0f, strength);
    }

    void cleanup() {
        if (fbo) glDeleteFramebuffers(1, &fbo);
        if (tex) glDeleteTextures(1, &tex);
        fbo = tex = 0; size = layers = 0; cascades = 0;
    }
};

inline ShadowMaps gShadows;
