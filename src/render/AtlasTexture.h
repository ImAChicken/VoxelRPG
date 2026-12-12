#pragma once
#include <glad/glad.h>
#include <string>
#include <vector>
#include <filesystem>
#include <glm/glm.hpp>
#include <iostream>
#include "../vendor/stb_image.h"

class AtlasTexture {
public:
    GLuint id         = 0;
    int    width      = 0;
    int    height     = 0;
    int    tileSize   = 16;
    int    atlasCols  = 16;
    std::vector<glm::u8vec3> tileAverage;   // per tile, row-major
    // per tile: its lighter pixels are the fewer (mortar lighter than the bricks): for Surface depth
    // (chunk.frag reliefH) the light ones are then the grooves, not the dark ones
    std::vector<uint8_t> tileLightGrooves;

    // How many pixels of a tile one voxel face shows.
    // 4 → a 16px tile stretches over 4 voxels, then repeats.
    static constexpr int VOXEL_SAMPLE = 4;

    bool load(const std::string& path, int tileSize = 16, int cols = 16) {
        this->tileSize  = tileSize;
        this->atlasCols = cols;

        stbi_set_flip_vertically_on_load(false);

        int channels;
        unsigned char* data = stbi_load(
            path.c_str(), &width, &height, &channels, 4);

        if (!data) {
            std::cerr << "Failed to load atlas: " << path << "\n";
            std::cerr << "stb error: " << stbi_failure_reason() << "\n";
            return false;
        }

        // Reloading (resource pack hot-swap) replaces the old
        // texture instead of leaking it
        cleanup();

        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_2D, id);

        // Nearest neighbor — crisp pixel art look
        // NOTE: the MIN filter line is required. OpenGL's default
        // MIN filter expects mipmaps; without them the texture is
        // "incomplete" and every sample comes back solid black.
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
            width, height, 0,
            GL_RGBA, GL_UNSIGNED_BYTE, data);

        // Average colour of every tile — what a block looks
        // like from far away (render/FarTerrain.h)
        int rows = tileSize > 0 ? height / tileSize : 0;
        tileAverage.assign((size_t)atlasCols * std::max(rows, 0), glm::u8vec3(128));
        tileLightGrooves.assign(tileAverage.size(), 0);
        for (int ty = 0; ty < rows; ty++)
        for (int tx = 0; tx < atlasCols; tx++) {
            double r = 0, g = 0, b = 0, n = 0;
            for (int y = 0; y < tileSize; y++)
            for (int x = 0; x < tileSize; x++) {
                int px = tx * tileSize + x, py = ty * tileSize + y;
                if (px >= width || py >= height) continue;
                const unsigned char* p = data + ((size_t)py * width + px) * 4;
                if (p[3] < 128) continue;        // see-through pixels don't count
                r += p[0]; g += p[1]; b += p[2]; n += 1;
            }
            if (n > 0)
                tileAverage[(size_t)ty * atlasCols + tx] =
                    glm::u8vec3((uint8_t)(r / n), (uint8_t)(g / n), (uint8_t)(b / n));
            // which side of the tile's brightness is the fewer pixels (the grooves: mortar, gaps): counted
            // against its middle brightness, only clearly lighter or darker pixels
            if (n > 0) {
                const double avgL = (0.299 * r + 0.587 * g + 0.114 * b) / n;
                int lighter = 0, darker = 0;
                for (int y = 0; y < tileSize; y++)
                for (int x = 0; x < tileSize; x++) {
                    int px = tx * tileSize + x, py = ty * tileSize + y;
                    if (px >= width || py >= height) continue;
                    const unsigned char* p = data + ((size_t)py * width + px) * 4;
                    if (p[3] < 128) continue;
                    const double l = 0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2];
                    if (l > avgL + 12.0) lighter++; else if (l < avgL - 12.0) darker++;
                }
                tileLightGrooves[(size_t)ty * atlasCols + tx] = lighter > 0 && lighter < darker ? 1 : 0;
            }
        }

        buildTileArray(data, rows);
        stbi_image_free(data);
        loadHeights(path, rows);
        glBindTexture(GL_TEXTURE_2D, 0);

        std::cout << "Atlas loaded: " << path
                  << " (" << width << "x" << height << ")\n";
        return true;
    }

    bool lightGrooves(int tx, int ty) const {
        size_t i = (size_t)ty * atlasCols + tx;
        return i < tileLightGrooves.size() && tileLightGrooves[i];
    }
    glm::u8vec3 averageColor(int tx, int ty) const {
        size_t i = (size_t)ty * atlasCols + tx;
        return i < tileAverage.size() ? tileAverage[i] : glm::u8vec3(128);
    }

    // Get UV coordinates for a tile at (tx, ty) in the atlas grid
    // Returns bottom-left UV of the tile
    // face = 0 top, 1 bottom, 2-5 sides
    void getTileUV(int tx, int ty,
                   float& u0, float& v0,
                   float& u1, float& v1) const {
        float invW = 1.0f / (float)width;
        float invH = 1.0f / (float)height;

        u0 = (float)(tx * tileSize)           * invW;
        v0 = (float)(ty * tileSize)           * invH;
        u1 = (float)((tx + 1) * tileSize - 1) * invW;
        v1 = (float)((ty + 1) * tileSize - 1) * invH;
    }

    // Size of one tile in UV space
    float tileU() const {
        return width  > 0 ? (float)tileSize / (float)width  : 0.0f;
    }
    float tileV() const {
        return height > 0 ? (float)tileSize / (float)height : 0.0f;
    }

    // How many voxels one full tile stretches across
    float voxelsPerTile() const {
        return (float)tileSize / (float)VOXEL_SAMPLE;
    }

    // ── The tiles one by one, mipmapped (Settings > Textures: Smooth far) ──
    // (Claude, 2026-12-02; ROADMAP "Rendering: the look" step 5.) The atlas
    // itself can't have mipmaps: its small images would bleed into each
    // other far off. A 2D array with one layer a tile can: each tile
    // shrinks on its own, repeats on its own (GL_REPEAT), and is filtered
    // with anisotropy. Close up it's still nearest-neighbour (crisp pixel
    // art); far off it fades down instead of shimmering. Layer of tile
    // (x, y): y * cols + x. See-through pixels take the tile's average
    // colour first, so leaves don't go dark at the edges far off
    void buildTileArray(const unsigned char* data, int rows) {
        if (arrayId) { glDeleteTextures(1, &arrayId); arrayId = 0; }
        layers = atlasCols * std::max(rows, 0);
        if (layers <= 0 || tileSize <= 0) return;
        std::vector<unsigned char> px((size_t)tileSize * tileSize * 4 * (size_t)layers);
        for (int ty = 0; ty < rows; ty++)
        for (int tx = 0; tx < atlasCols; tx++) {
            const size_t L = (size_t)ty * atlasCols + tx;
            const glm::u8vec3 avg = tileAverage[L];
            for (int y = 0; y < tileSize; y++)
            for (int x = 0; x < tileSize; x++) {
                const int sx = tx * tileSize + x, sy = ty * tileSize + y;
                unsigned char* o = px.data() + ((L * tileSize + y) * tileSize + x) * 4;
                if (sx >= width || sy >= height) { o[0] = o[1] = o[2] = o[3] = 0; continue; }
                const unsigned char* p = data + ((size_t)sy * width + sx) * 4;
                if (p[3] < 128) { o[0] = avg.r; o[1] = avg.g; o[2] = avg.b; o[3] = p[3]; }
                else { o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = p[3]; }
            }
        }
        glGenTextures(1, &arrayId);
        glBindTexture(GL_TEXTURE_2D_ARRAY, arrayId);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, tileSize, tileSize, layers, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
        GLfloat maxAniso = 1.0f;
        glGetFloatv(0x84FF /* GL_MAX_TEXTURE_MAX_ANISOTROPY */, &maxAniso);
        if (glGetError() == GL_NO_ERROR && maxAniso > 1.0f)
            glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY */, std::min(maxAniso, 8.0f));
        while (glGetError() != GL_NO_ERROR) {}
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }
    // ── Drawn heights (Settings > Surface depth; chunk.frag reliefH) ──
    // (Claude, 2026-12-11.) A pack's heights.png beside its atlas.png, the same layout: grey is the
    // height (black the bottom of a groove, white the top of a stone), and a tile drawn there (any
    // pixel not see-through) uses it instead of the guess from its colours. Tiles left see-through
    // keep the guess. tools/make_heights.py makes a start for a pack (the bricks' mortar, the boards'
    // gaps, the stones' bevels) to paint over
    std::vector<uint8_t> tileHasHeight;
    GLuint heightId = 0;
    void loadHeights(const std::string& atlasPath, int rows) {
        if (heightId) { glDeleteTextures(1, &heightId); heightId = 0; }
        tileHasHeight.assign((size_t)atlasCols * std::max(rows, 0), 0);
        const size_t slash = atlasPath.find_last_of("/\\");
        const std::string hp = (slash == std::string::npos ? std::string() : atlasPath.substr(0, slash + 1)) + "heights.png";
        int w = 0, h = 0, ch = 0;
        unsigned char* hd = std::filesystem::exists(hp) ? stbi_load(hp.c_str(), &w, &h, &ch, 4) : nullptr;
        const int L = std::max(layers, 1);
        std::vector<unsigned char> px((size_t)std::max(tileSize, 1) * std::max(tileSize, 1) * L, 128);
        int drawn = 0;
        if (hd && w == width && h == height) {
            for (int ty = 0; ty < rows; ty++)
            for (int tx = 0; tx < atlasCols; tx++) {
                const size_t T = (size_t)ty * atlasCols + tx;
                bool any = false;
                for (int y = 0; y < tileSize; y++)
                for (int x = 0; x < tileSize; x++) {
                    const unsigned char* p = hd + ((size_t)(ty * tileSize + y) * w + tx * tileSize + x) * 4;
                    px[(T * tileSize + y) * tileSize + x] = p[0];
                    if (p[3] >= 128) any = true;
                }
                tileHasHeight[T] = any;
                drawn += any;
            }
        } else if (hd) std::cerr << hp << ": not the atlas's size (" << w << "x" << h << ", the atlas " << width << "x" << height << "): not used\n";
        if (hd) stbi_image_free(hd);
        if (drawn) std::cout << "Heights: " << drawn << " tiles drawn in " << hp << "\n";
        glGenTextures(1, &heightId);
        glBindTexture(GL_TEXTURE_2D_ARRAY, heightId);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, std::max(tileSize, 1), std::max(tileSize, 1), L, 0, GL_RED, GL_UNSIGNED_BYTE, px.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);   // (smooth between the drawn pixels: rounded stones)
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }
    bool hasHeight(int tx, int ty) const {
        size_t i = (size_t)ty * atlasCols + tx;
        return i < tileHasHeight.size() && tileHasHeight[i];
    }
    void bindHeights(int unit) const {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D_ARRAY, heightId);
        glActiveTexture(GL_TEXTURE0);
    }
    void bindTiles(int unit) const {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D_ARRAY, arrayId);
        glActiveTexture(GL_TEXTURE0);
    }
    int columns() const { return atlasCols; }

    void bind(int unit = 0) const {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, id);
    }

    GLuint arrayId = 0;
    int    layers  = 0;
    void cleanup() {
        if (arrayId) { glDeleteTextures(1, &arrayId); arrayId = 0; }
        if (id) { glDeleteTextures(1, &id); id = 0; }
    }
};