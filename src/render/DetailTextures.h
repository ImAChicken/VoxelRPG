#pragma once
// ── The detailed blocks' pictures on the GPU (game/DetailedBlocks.h) ───────
// (Claude, 2026-12-11.) Each picture in data/textures/sunichawa/ (the pack
// isn't in git: BUILDING.txt) scaled to SIZE square, one layer of a
// mipmapped texture array (unit 20, uDetail), and its depth worked out from
// it, a second array (unit 21, uDetailH): the pack's pictures are painted
// with a dark outline round every stone, board and shingle and lighter
// tops, so its brightness, smoothed and stretched between its darkest and
// lightest few percent, is a good height (the outlines the grooves). A
// picture that's missing leaves its block drawn with its `like` tile.
#include <glad/glad.h>
#include "CoastalPatterns.h"
#include "../voxel/VoxelRegistry.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>
#include "../game/DetailedBlocks.h"
#include "../vendor/stb_image.h"

struct DetailTextures {
    static constexpr int SIZE = 256;           // pixels a side (a 12-voxel picture: about 5 a inch)
    GLuint colorId = 0, heightId = 0;
    int layers = 0;
    // Icons (ui/ItemIcon.h): a corner of each picture (a third of it: a few stones, not a wall's
    // worth), ICON px, ICON_COLS a row, in one 2D texture
    static constexpr int ICON = 64, ICON_COLS = 8;
    GLuint iconTex = 0;
    int iconRows = 1;
    void iconUV(int layer, glm::vec2 uv[4]) const {
        const float cu = 1.0f / ICON_COLS, cv = 1.0f / iconRows;
        const float u0 = (layer % ICON_COLS) * cu, v0 = (layer / ICON_COLS) * cv;
        uv[0] = { u0, v0 }; uv[1] = { u0 + cu, v0 }; uv[2] = { u0 + cu, v0 + cv }; uv[3] = { u0, v0 + cv };
    }

    // Scale an image to SIZE x SIZE (box-filtered: each output pixel the average of what it covers)
    static std::vector<unsigned char> scale(const unsigned char* src, int w, int h) {
        std::vector<unsigned char> out((size_t)SIZE * SIZE * 4);
        for (int y = 0; y < SIZE; y++)
            for (int x = 0; x < SIZE; x++) {
                const int x0 = x * w / SIZE, x1 = std::max(x0 + 1, (x + 1) * w / SIZE);
                const int y0 = y * h / SIZE, y1 = std::max(y0 + 1, (y + 1) * h / SIZE);
                double acc[4] = { 0, 0, 0, 0 }; int n = 0;
                for (int sy = y0; sy < y1; sy++)
                    for (int sx = x0; sx < x1; sx++) {
                        const unsigned char* p = src + ((size_t)sy * w + sx) * 4;
                        for (int c = 0; c < 4; c++) acc[c] += p[c];
                        n++;
                    }
                for (int c = 0; c < 4; c++) out[((size_t)y * SIZE + x) * 4 + c] = (unsigned char)(acc[c] / n + 0.5);
                out[((size_t)y * SIZE + x) * 4 + 3] = 255;     // (blocks are solid)
            }
        return out;
    }
    // Its heights from its brightness: smoothed (the picture repeats: wrapped), stretched between
    // its 4th and 96th percent, the tops eased flat
    static std::vector<unsigned char> heights(const std::vector<unsigned char>& rgba) {
        const int N = SIZE;
        std::vector<float> L((size_t)N * N), T((size_t)N * N);
        for (int i = 0; i < N * N; i++)
            L[(size_t)i] = 0.299f * rgba[(size_t)i * 4] + 0.587f * rgba[(size_t)i * 4 + 1] + 0.114f * rgba[(size_t)i * 4 + 2];
        for (int pass = 0; pass < 2; pass++) {                 // (a small blur twice: soft bevels, no paint grain)
            for (int y = 0; y < N; y++)
                for (int x = 0; x < N; x++) {
                    float s = 0;
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) s += L[(size_t)(((y + dy + N) % N) * N + (x + dx + N) % N)];
                    T[(size_t)(y * N + x)] = s / 9.0f;
                }
            L.swap(T);
        }
        std::vector<float> sorted = L;
        std::sort(sorted.begin(), sorted.end());
        const float lo = sorted[sorted.size() * 4 / 100], hi = sorted[sorted.size() * 96 / 100];
        std::vector<unsigned char> out((size_t)N * N);
        for (int i = 0; i < N * N; i++) {
            float h = std::clamp((L[(size_t)i] - lo) / std::max(hi - lo, 1.0f), 0.0f, 1.0f);
            h = 1.0f - (1.0f - h) * (1.0f - h);                // (eased: the tops flatter, the grooves sharp)
            out[(size_t)i] = (unsigned char)(h * 255.0f + 0.5f);
        }
        return out;
    }

    // Load every listed picture from the pack found under 'root' (data/textures/sunichawa; game/DetailedBlocks.h detailPackDir); marks
    // gDetailed's loaded
    void load(const std::string& root) {
        gDetailed.ensureLoaded();
        std::string dir = detailPackDir(root);
        if (dir.empty()) {
            std::cout << "Detailed blocks: the Sunichawa pack isn't under " << root
                      << " (looked 3 folders deep for " << (gDetailed.list.empty() ? std::string("its pictures") : gDetailed.list.front().image)
                      << "); using built-in patterns and plain tiles. BUILDING.txt says where it goes\n";
            dir = root + "/SeamlessPack1";
        } else if (dir != root + "/SeamlessPack1") {
            std::cout << "Detailed blocks: the pack found at " << dir << "\n";
        }
        if (colorId) { glDeleteTextures(1, &colorId); colorId = 0; }
        if (heightId) { glDeleteTextures(1, &heightId); heightId = 0; }
        layers = std::max(1, (int)gDetailed.list.size());
        std::vector<unsigned char> color((size_t)SIZE * SIZE * 4 * layers, 128), height((size_t)SIZE * SIZE * layers, 128);
        int got = 0, generated = 0, missing = 0;
        for (size_t k = 0; k < gDetailed.list.size(); k++) {
            DetailedBlock& b = gDetailed.list[k];
            b.loaded = false;
            const std::string path = dir + "/" + b.image;
            int w = 0, h = 0, ch = 0;
            unsigned char* px = !b.image.empty() && std::filesystem::exists(path) ? stbi_load(path.c_str(), &w, &h, &ch, 4) : nullptr;
            auto c = px ? scale(px,w,h) : coastfinish::tile(b.pattern,SIZE);
            const bool builtin = px==nullptr;
            stbi_image_free(px);
            if(c.empty()) { missing++; continue; }
            // Derive relief from neutral values before applying the palette.
            const std::vector<unsigned char> hh = heights(c);
            if(builtin) {
                ++generated;
                const auto& block=gRegistry.get(gRegistry.getIDByName(b.block));
                coastfinish::tint(c,block.color);
            }
            std::copy(c.begin(), c.end(), color.begin() + (ptrdiff_t)(k * SIZE * SIZE * 4));
            std::copy(hh.begin(), hh.end(), height.begin() + (ptrdiff_t)(k * SIZE * SIZE));
            b.loaded = true;
            got++;
        }
        if (got) std::cout << "Detailed blocks: " << generated << " built-in, " << got-generated << " external pictures" << "\n";
        if (missing) std::cout << "Detailed blocks: " << missing << " pictures not in " << dir
                               << " (drawn with their 'like' tiles; BUILDING.txt says where the pack goes)\n";
        auto upload = [&](GLuint& id, GLenum fmt, GLenum src, const std::vector<unsigned char>& data) {
            glGenTextures(1, &id);
            glBindTexture(GL_TEXTURE_2D_ARRAY, id);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, fmt, SIZE, SIZE, layers, 0, src, GL_UNSIGNED_BYTE, data.data());
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);   // (painted, not pixel art: smooth)
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
            GLfloat maxAniso = 1.0f;
            glGetFloatv(0x84FF /* GL_MAX_TEXTURE_MAX_ANISOTROPY */, &maxAniso);
            if (glGetError() == GL_NO_ERROR && maxAniso > 1.0f)
                glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, std::min(maxAniso, 8.0f));
            while (glGetError() != GL_NO_ERROR) {}
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        };
        upload(colorId, GL_RGBA8, GL_RGBA, color);
        upload(heightId, GL_R8, GL_RED, height);
        // the icons: each picture's top-left third (of its 256: 85 px), box-filtered to ICON
        iconRows = std::max(1, (layers + ICON_COLS - 1) / ICON_COLS);
        const int IW = ICON * ICON_COLS, IH = ICON * iconRows, CROP = SIZE / 3;
        std::vector<unsigned char> icons((size_t)IW * IH * 4, 0);
        for (int k = 0; k < layers; k++) {
            const unsigned char* src = color.data() + (size_t)k * SIZE * SIZE * 4;
            const int ox = (k % ICON_COLS) * ICON, oy = (k / ICON_COLS) * ICON;
            for (int y = 0; y < ICON; y++)
                for (int x = 0; x < ICON; x++) {
                    const int x0 = x * CROP / ICON, x1 = std::max(x0 + 1, (x + 1) * CROP / ICON);
                    const int y0 = y * CROP / ICON, y1 = std::max(y0 + 1, (y + 1) * CROP / ICON);
                    int acc[3] = { 0, 0, 0 }, n = 0;
                    for (int sy = y0; sy < y1; sy++) for (int sx = x0; sx < x1; sx++) {
                        const unsigned char* p = src + ((size_t)sy * SIZE + sx) * 4;
                        acc[0] += p[0]; acc[1] += p[1]; acc[2] += p[2]; n++;
                    }
                    unsigned char* d = icons.data() + ((size_t)(oy + y) * IW + ox + x) * 4;
                    d[0] = (unsigned char)(acc[0] / n); d[1] = (unsigned char)(acc[1] / n); d[2] = (unsigned char)(acc[2] / n); d[3] = 255;
                }
        }
        if (!iconTex) glGenTextures(1, &iconTex);
        glBindTexture(GL_TEXTURE_2D, iconTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, IW, IH, 0, GL_RGBA, GL_UNSIGNED_BYTE, icons.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    void bind(int colorUnit, int heightUnit) const {
        glActiveTexture(GL_TEXTURE0 + colorUnit);
        glBindTexture(GL_TEXTURE_2D_ARRAY, colorId);
        glActiveTexture(GL_TEXTURE0 + heightUnit);
        glBindTexture(GL_TEXTURE_2D_ARRAY, heightId);
        glActiveTexture(GL_TEXTURE0);
    }
    // each layer's span and depth for the shaders (uDetailSpan[64]: span.xy, depth, -)
    void uniforms(GLuint program, const char* name = "uDetailSpan") const {
        std::vector<float> v((size_t)DetailedBlocks::MAX * 4, 0.0f);
        for (size_t k = 0; k < gDetailed.list.size() && k < (size_t)DetailedBlocks::MAX; k++) {
            v[k * 4] = gDetailed.list[k].span.x; v[k * 4 + 1] = gDetailed.list[k].span.y; v[k * 4 + 2] = gDetailed.list[k].depth;
        }
        glUniform4fv(glGetUniformLocation(program, name), DetailedBlocks::MAX, v.data());
    }
};
// the renderer's (OpenGLRenderer::loadAtlas sets it): the roofs bind it too (render/RoofRenderer.h)
inline const DetailTextures* gDetailTex = nullptr;
inline bool gDetailOn = true;          // Settings > Building textures (main.cpp sets it each frame): icons follow it
