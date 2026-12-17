#pragma once
#include "../lz4/lz4.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <string>
#include <cmath>
#include <cstdint>
#include <functional>
#include <queue>
#include <thread>
#include <vector>

// ══════════════════════════════════════════════════════════
// TerrainBake — the whole island's ground, worked out once
// ══════════════════════════════════════════════════════════
// Noise alone gives soft, blobby hills. Real land is shaped by
// water: rain runs downhill, picks up soil, carves gullies and
// valleys, sharpens ridges and drops what it carries where it
// slows down; loose stones slide until they come to rest in
// scree slopes. Water does that over the whole slope above a
// spot, so it can't be worked out column by column. Instead the
// ground is laid out on a grid (one sample every STEP voxels),
// eroded once when the world opens, and read from then on.
//
//   1  base      the generator's own height (chart + biome relief)
//   2  rain      the rain is routed downhill and each spot is cut
//                down in proportion to the water passing it and its
//                slope (stream-power erosion): big flows cut valleys,
//                small ones gullies, ridges stay sharp. How hard each
//                spot erodes comes from its biome (mountains a lot,
//                plains a little, beaches and villages not at all)
//   3  scree     ground left steeper than loose rock can stand
//                slides down and piles at the foot (thermal erosion)
//   4  lakes     hollows fill with water up to where they would
//                spill over; tiny pits are filled in with ground
//   5  flow      how much rain passes each spot on its way to
//                the sea
//   6  rivers    lines where the flow is big enough, traced from
//                source to mouth; width grows with the flow, the
//                water surface always steps down toward the sea
//
// Runs on one thread in a fixed order, so the same seed always
// gives the same ground. Everything is read-only afterwards, so
// the chunk workers can read it freely.
// How far along the bake is, for the loading screen (0..1),
// and which step it's on
inline std::atomic<float> gBakeProgress{ 0.0f };
inline std::atomic<int>   gBakeStage{ 0 };
inline const char* bakeStageName(int s) {
    static const char* names[] = { "Laying out the ground", "Rain is carving valleys", "Scree is settling",
                                   "Lakes are filling", "Streams are finding their way", "Reading the saved land" };
    return names[std::clamp(s, 0, 5)];
}

class TerrainBake {
public:
    // Bump when anything here changes what a bake produces, so
    // old cached bakes are rebuilt
    static constexpr uint32_t VERSION = 1;

    static constexpr int STEP = 8;            // voxels per sample

    struct RiverPoint { float x, z, surface, halfWidth; };
    using RiverLine = std::vector<RiverPoint>;

    struct Settings {
        float seaLevel   = 160.0f;
        int   erosionPasses = 5;
        float talus         = 1.6f;           // steepest loose rock stands (rise/run, 1.6 ≈ 58°)
        float streamPower   = 0.03f;          // how hard flowing water cuts (× √flow)
        float riverFlow  = 2600.0f;           // samples draining into a spot before it's a river
        int   thermalPasses = 4;
        float minLakeDepth  = 14.0f;          // voxels, for a natural lake to stay
        int   minLakeCells  = 200;            // samples
        int   maxNaturalLakes = 4;            // besides the designed ones
        float fillShare = 0.5f;               // of an unwanted hollow's depth filled in; the rest is cut through its rim
    };

    // Statistics for the log
    struct Stats { int lakes = 0; int rivers = 0; };

    TerrainBake() = default;

    //   worldVoxels    world width (and depth) in voxels
    //   baseHeight     ground height at a world point, before erosion
    //   erodibility    0..1 at a world point: how much it erodes
    //   lakeAt         0 none, 1 a designed lake, 2 a designed lava lake
    //   stopRiver      true at world points where traced rivers
    //                  should end (they've joined a designed river)
    void build(int worldVoxels, const Settings& st,
               const std::function<float(int, int)>& baseHeight,
               const std::function<float(int, int)>& erodibility,
               const std::function<int(int, int)>& lakeAt,
               const std::function<bool(int, int)>& stopRiver,
               uint32_t seed);

    bool ready() const { return S > 0; }

    // Save / load the finished bake (see the cache notes below)
    bool save(const std::string& path, uint64_t key) const;
    bool load(const std::string& path, uint64_t key);
    static float quant(float v) { return std::round(v * 16.0f) / 16.0f; }
    int  size()  const { return S; }

    // ── Touch-ups after the bake (sample grid, voxels) ────
    // Used by the world type to settle river banks; never saved,
    // so they are made again the same way on every load.
    float sampleHeight(int x, int z) const { return h[(size_t)z * S + x]; }
    bool  sampleLake(int x, int z) const   { return lakeFlag[(size_t)z * S + x] != 0; }
    void  setSampleHeight(int x, int z, float v) { h[(size_t)z * S + x] = v; F[(size_t)z * S + x] = std::max(F[(size_t)z * S + x], v); }
    float sampleWater(int x, int z) const  { return F[(size_t)z * S + x]; }
    void  clearLakeSample(int x, int z)    { lakeFlag[(size_t)z * S + x] = 0; }
    void  makeLakeSample(int x, int z, float surface) {
        size_t i = (size_t)z * S + x;
        lakeFlag[i] = 1;
        F[i] = std::max(F[i], surface);
    }

    // Ground height at a world point (smooth, between samples)
    float height(float wx, float wz) const { return cubic(h, wx, wz); }
    // Change from erosion: + where material was laid down, − where cut
    float change(float wx, float wz) const { return bilinear(dh, wx, wz); }
    // Lake water: depth above the ground (0 = none) and surface
    bool lake(float wx, float wz, float& surface, bool& lava) const;
    // Steepness (rise over run) of the eroded ground
    float slope(float wx, float wz) const {
        float a = height(wx - 4, wz), b = height(wx + 4, wz);
        float c = height(wx, wz - 4), d = height(wx, wz + 4);
        return std::max(std::fabs(b - a), std::fabs(d - c)) / 8.0f;
    }

    const std::vector<RiverLine>& rivers() const { return lines; }
    const Stats& stats() const { return stat; }

    // Water surface (filled height) at a world point — the level
    // a river or lake here sits at
    float filled(float wx, float wz) const { return bilinear(F, wx, wz); }

private:
    int S = 0;                       // samples per side
    std::vector<float>   h;          // eroded ground, voxels
    std::vector<float>   dh;         // h − base
    std::vector<float>   F;          // water level (h, raised in hollows)
    std::vector<uint8_t> lakeFlag;   // 1 water, 2 lava
    std::vector<RiverLine> lines;
    Stats stat;

    int cellOf(float wx, float wz) const {
        int x = (int)std::floor(wx / STEP + 0.5f), z = (int)std::floor(wz / STEP + 0.5f);
        if (x < 0 || z < 0 || x >= S || z >= S) return -1;
        return z * S + x;
    }
    float at(const std::vector<float>& g, int x, int z) const {
        x = std::clamp(x, 0, S - 1); z = std::clamp(z, 0, S - 1);
        return g[(size_t)z * S + x];
    }
    float bilinear(const std::vector<float>& g, float wx, float wz) const;
    // Catmull-Rom over 4 × 4 samples, clamped to the middle four
    // so it never overshoots into bumps
    float cubic(const std::vector<float>& g, float wx, float wz) const;
};

// ── Implementation ────────────────────────────────────────




// ── Cache ─────────────────────────────────────────────────
// Heights are kept to 1/16 voxel (16-bit), lake flags as bytes,
// river lines as floats; the lot LZ4-compressed. 'key' says what
// the bake was made from (seed, world type, options), so a
// mismatch rebuilds.



