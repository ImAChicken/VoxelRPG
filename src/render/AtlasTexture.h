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

    bool load(const std::string& path, int tileSize = 16, int cols = 16);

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
                   float& u1, float& v1) const;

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
    void buildTileArray(const unsigned char* data, int rows);
    // ── Drawn heights (Settings > Surface depth; chunk.frag reliefH) ──
    // (Claude, 2026-12-11.) A pack's heights.png beside its atlas.png, the same layout: grey is the
    // height (black the bottom of a groove, white the top of a stone), and a tile drawn there (any
    // pixel not see-through) uses it instead of the guess from its colours. Tiles left see-through
    // keep the guess. tools/make_heights.py makes a start for a pack (the bricks' mortar, the boards'
    // gaps, the stones' bevels) to paint over
    std::vector<uint8_t> tileHasHeight;
    GLuint heightId = 0;
    void loadHeights(const std::string& atlasPath, int rows);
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