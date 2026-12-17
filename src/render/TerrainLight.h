#pragma once
#include "app/Threads.h"
#include "Shadows.h"
#include <glad/glad.h>
#include "render/UniformCache.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>
#include <GLFW/glfw3.h>
#include "../chunk/TerrainGenerator.h"
#include "Sky.h"
#include "Wind.h"
#include "../game/Settings.h"
#include "BiomeColors.h"

// ══════════════════════════════════════════════════════════
// TerrainLight — sun and shade from the shape of the land
// ══════════════════════════════════════════════════════════
// A coarse height map of the whole world (one cell per CELL_MIN
// voxels or more, at most MAX_CELLS a side), from the generator,
// built once on a thread of its own. From it, for the light of the
// moment (sun or moon):
//
//   sun shading      the ground's smooth normal (the height map's
//                    slope): a hillside facing the sun is bright,
//                    one facing away dim, changing through the day.
//                    The voxels' top faces near the ground take it
//                    instead of straight up (shaders/terrainlight.glsl
//                    terrainNormal); the distant terrain too.
//   terrain shadows  per cell, the "shadow height": anything lower
//                    is behind a hill from the light. Swept across
//                    the map toward the light, each cell from its
//                    neighbour on the light's side (S = max(height,
//                    S beyond − drop over a cell)), so a sun angle
//                    costs one pass; worked out again (on the
//                    thread) when the light has turned RETURN_DEG.
//                    Long shadows into the valleys at dawn and dusk.
//   cloud shadows    drifting patches (shader only, with the wind).
//   grass colours    each cell's biome (the generator's TerrainColumn eco,
//                    read with the heights), its grass palette from
//                    data/registry/biomes.toml (render/BiomeColors.h),
//                    softened across the borders: 4 layers (base A, tip
//                    A, base B, tip B) for shaders/paint.glsl, unit 16
//                    (Settings > Grass colours: One palette, the default's).
//   where grass is   each cell's top block grass or not (biomecolors::grassyTop), in the
//                    height texture's second channel: the distant grass
//                    cards stand on it (shaders/grassfar.vert)
//
// Coarse by design: mountains and ridges shade valleys; a house
// doesn't cast one (player builds and edits aren't in the map).
// Each is a setting (Settings > Graphics: Sun shading, Terrain
// shadows, Cloud shadows); off is the plain look.
//
// Owned by the world's FarTerrain (same lifetime as the generator).
// gFrameLight.terrain points at the one in view; every world shader
// gets it through bindUniforms (no map: everything lit).
namespace terrainlight {

class Map {
public:
    static constexpr int   CELL_MIN   = 8;       // voxels per cell at least
    static constexpr int   MAX_CELLS  = 1024;    // per side at most
    static constexpr float RETURN_DEG = 0.35f;   // the light turned this much: shadows again
    static constexpr float MIN_RISE   = 0.03f;   // (the light's slope never below this: low sun, very long shadows)

    Map(const TerrainGenerator& gen, int chunksX, int chunksZ);
    ~Map();
    Map(const Map&) = delete;
    Map& operator=(const Map&) = delete;

    // Each frame, before drawing: uploads what the thread finished,
    // asks for shadows again when the light has turned
    void update(glm::vec3 lightDir);

    bool ready() const { return texH != 0; }

    GLuint heightTexture() const { return texH; }
    GLuint shadowTexture() const { return texS; }
    GLuint grassTexture() const { return texB; }      // (0 until coloured)
    int cellSize() const { return cell; }
    glm::vec2 worldSize() const { return glm::vec2((float)(nx * cell), (float)(nz * cell)); }

    // 0..1: how much of the light reaches p past the hills (characters;
    // the main thread's copy of the shadows last uploaded)
    float sunAt(glm::vec3 p, float bias = 6.0f) const {
        if (!haveShadows) return 1.0f;
        float s = sample(sShown, p.x, p.z);
        float t = std::clamp((p.y - (s - bias - 6.0f)) / 6.0f, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
    float groundAt(float x, float z) const { return ready() ? sample(h, x, z) : 0.0f; }

private:
    const TerrainGenerator& gen;
    int cell = CELL_MIN, nx = 1, nz = 1;
    std::vector<float> h;          // ground (or water) height per cell
    std::vector<float> sNew;       // the thread's latest shadows (waiting to upload)
    std::vector<float> sShown;     // the ones on the GPU
    GLuint texH = 0, texS = 0, texB = 0;
    std::vector<uint8_t> eco;      // each cell's biome (TerrainColumn eco)
    std::vector<float> grassy;     // each cell's top is grass (1) or not (0): the height texture's second channel
    std::vector<uint8_t> bNew;     // the thread's grass colours (waiting to upload)
    bool bDone = false, bAsked = false;
    int bFor = -1;                 // what they were coloured for (the setting, the table's version)
    bool heightsDone = false, sDone = false, asked = false, stopping = false, haveShadows = false;
    glm::vec3 forDir{ 0.0f, -1.0f, 0.0f };   // (an impossible light: the first update asks)
    std::mutex m;
    std::condition_variable wake;
    std::thread worker;

    // (with a second channel: the heights and whether each cell is grass, RG)
    GLuint upload(const std::vector<float>& v, const std::vector<float>* second = nullptr) const;
    // bilinear, cell centres at (i + 0.5) × cell, clamped at the edges
    float sample(const std::vector<float>& v, float x, float z) const;

    void run();

    // One sweep toward the light: along the axis the light's mostly
    // across (major), each row from its neighbour one cell nearer the
    // light, between two cells of it on the other axis
    std::vector<float> shadows(glm::vec3 L) const;
};

// The uniforms every world shader takes (shaders/terrainlight.glsl):
// the two maps on texture units 6 and 7. map null: all of it off.
void bindUniforms(GLuint prog, const Map* map, int sunShading, int terrainShadows, int cloudShadows,
                         float time, glm::vec2 wind);

// The same for the frame (gFrameLight.terrain, the settings)
void bindFrame(GLuint prog);

} // namespace terrainlight
