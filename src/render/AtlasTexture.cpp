// AtlasTexture.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "AtlasTexture.h"
#include "../voxel/VoxelRegistry.h"
#include <algorithm>

auto AtlasTexture::load(const std::string& path, int tileSize, int cols) -> bool {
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

        // The bundled packs reserve three empty tiles for coastal limewash.
        // Apply the pack's plaster grain before both atlas and mip array uploads.
        const auto pack = std::filesystem::path(path).parent_path().filename().string();
        if ((pack=="default" || pack=="jrpg" || pack=="darktest") &&
            cols==16 && width==16*tileSize && height==16*tileSize) {
            const char* names[]={"lagoon_paint","hibiscus_paint","mango_paint","neon_cyan","neon_pink"};
            int paint[5][3]{};
            for (int n=0;n<5;n++) for (int c=0;c<3;c++)
                paint[n][c]=int(255*gRegistry.get(gRegistry.getIDByName(names[n])).color[c]);
            for(int j=0;j<tileSize;j++) for(int i=0;i<tileSize;i++){
                const int src=4*((14*tileSize+j)*width+3*tileSize+i);
                const int grain=(int(data[src])+int(data[src+1])+int(data[src+2])-540)/13;
                for(int n=0;n<5;n++){
                    const int dest=4*((15*tileSize+j)*width+(9+n)*tileSize+i);
                    for(int c=0;c<3;c++) data[dest+c]=(unsigned char)std::clamp(paint[n][c]+(n<3?grain:0),0,255);
                    data[dest+3]=255;
                }
            }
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

auto AtlasTexture::getTileUV(int tx, int ty,
                   float& u0, float& v0,
                   float& u1, float& v1) const -> void {
        float invW = 1.0f / (float)width;
        float invH = 1.0f / (float)height;

        u0 = (float)(tx * tileSize)           * invW;
        v0 = (float)(ty * tileSize)           * invH;
        u1 = (float)((tx + 1) * tileSize - 1) * invW;
        v1 = (float)((ty + 1) * tileSize - 1) * invH;
    }

auto AtlasTexture::buildTileArray(const unsigned char* data, int rows) -> void {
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

auto AtlasTexture::loadHeights(const std::string& atlasPath, int rows) -> void {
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
