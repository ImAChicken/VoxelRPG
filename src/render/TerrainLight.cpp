// TerrainLight.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "TerrainLight.h"

terrainlight::Map::Map(const TerrainGenerator& gen, int chunksX, int chunksZ) : gen(gen) {
        const int wx = chunksX * VOXEL_DIM, wz = chunksZ * VOXEL_DIM;
        cell = std::max(CELL_MIN, (std::max(wx, wz) + MAX_CELLS - 1) / MAX_CELLS);
        nx = std::max(1, (wx + cell - 1) / cell);
        nz = std::max(1, (wz + cell - 1) / cell);
        worker = std::thread([this] { threads::belowNormal(); run(); });     // (the main thread first)
    }

terrainlight::Map::~Map() {
        { std::lock_guard<std::mutex> l(m); stopping = true; }
        wake.notify_all();
        if (worker.joinable()) worker.join();
        if (texH) glDeleteTextures(1, &texH);
        if (texS) glDeleteTextures(1, &texS);
        if (texB) glDeleteTextures(1, &texB);
    }

auto terrainlight::Map::update(glm::vec3 lightDir) -> void {
        std::lock_guard<std::mutex> l(m);
        if (heightsDone && !texH) {
            texH = upload(h, &grassy);
            // ground lit straight from above until the first shadows come
            texS = upload(h);
            sShown = h;
        }
        if (!heightsDone) return;
        // the grass colours: when the thread has coloured them, or again when the setting
        // or biomes.toml changed
        if (bDone) {
            bDone = false;
            if (!texB) glGenTextures(1, &texB);
            glBindTexture(GL_TEXTURE_2D_ARRAY, texB);
            glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, nx, nz, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, bNew.data());
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
            bNew.clear(); bNew.shrink_to_fit();
        }
        const int want = gSettings.grassBiomes * 1000000 + biomecolors::table().version();
        if (!bAsked && want != bFor) { bFor = want; bAsked = true; wake.notify_all(); }
        if (sDone) {
            sDone = false;
            glBindTexture(GL_TEXTURE_2D, texS);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, nx, nz, GL_RED, GL_FLOAT, sNew.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            sShown.swap(sNew);
            haveShadows = true;
        }
        if (!asked && glm::dot(glm::normalize(lightDir), forDir) < std::cos(glm::radians(RETURN_DEG))) {
            forDir = glm::normalize(lightDir);
            asked = true;
            wake.notify_all();
        }
    }

auto terrainlight::Map::upload(const std::vector<float>& v, const std::vector<float>* second) const -> GLuint {
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        if (second && second->size() == v.size()) {
            std::vector<float> rg(v.size() * 2);
            for (size_t i = 0; i < v.size(); i++) { rg[2 * i] = v[i]; rg[2 * i + 1] = (*second)[i]; }
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RG32F, nx, nz, 0, GL_RG, GL_FLOAT, rg.data());
        } else
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, nx, nz, 0, GL_RED, GL_FLOAT, v.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        return t;
    }

auto terrainlight::Map::sample(const std::vector<float>& v, float x, float z) const -> float {
        if (v.empty()) return 0.0f;
        float fx = std::clamp(x / (float)cell - 0.5f, 0.0f, (float)(nx - 1));
        float fz = std::clamp(z / (float)cell - 0.5f, 0.0f, (float)(nz - 1));
        int i0 = (int)fx, j0 = (int)fz, i1 = std::min(i0 + 1, nx - 1), j1 = std::min(j0 + 1, nz - 1);
        float tx = fx - (float)i0, tz = fz - (float)j0;
        auto at = [&](int i, int j) { return v[(size_t)j * nx + i]; };
        return (at(i0, j0) * (1 - tx) + at(i1, j0) * tx) * (1 - tz) + (at(i0, j1) * (1 - tx) + at(i1, j1) * tx) * tz;
    }

auto terrainlight::Map::run() -> void {
        // the heights (cell centres)
        std::vector<float> hh((size_t)nx * nz);
        std::vector<uint8_t> ee((size_t)nx * nz, decor::ECO_NONE);
        std::vector<float> gg((size_t)nx * nz, 0.0f);
        for (int j = 0; j < nz; j++) {
            for (int i = 0; i < nx; i++) {
                TerrainColumn c = gen.column(i * cell + cell / 2, j * cell + cell / 2);
                hh[(size_t)j * nx + i] = (float)std::max(c.ground, c.waterLevel);
                ee[(size_t)j * nx + i] = c.eco;
                gg[(size_t)j * nx + i] = biomecolors::grassyTop(c.top, c.ground, c.waterLevel) ? 1.0f : 0.0f;
            }
            if (j % 64 == 0) { std::lock_guard<std::mutex> l(m); if (stopping) return; }
        }
        {
            std::lock_guard<std::mutex> l(m);
            h = std::move(hh);
            eco = std::move(ee);
            grassy = std::move(gg);
            heightsDone = true;
        }
        for (;;) {
            glm::vec3 dir;
            bool doShadows = false, doGrass = false, perBiome = true;
            {
                std::unique_lock<std::mutex> l(m);
                wake.wait(l, [&] { return stopping || asked || bAsked; });
                if (stopping) return;
                dir = forDir;
                doShadows = asked; doGrass = bAsked;
                perBiome = bFor / 1000000 == 1;
            }
            if (doGrass) {
                std::vector<uint8_t> b = biomecolors::layers(biomecolors::table(), eco, nx, nz, perBiome);
                std::lock_guard<std::mutex> l(m);
                bNew = std::move(b);
                bDone = true;
                bAsked = false;
            }
            if (!doShadows) continue;
            std::vector<float> s = shadows(dir);
            std::lock_guard<std::mutex> l(m);
            sNew = std::move(s);
            sDone = true;
            asked = false;
        }
    }

auto terrainlight::Map::shadows(glm::vec3 L) const -> std::vector<float> {
        std::vector<float> s = h;
        glm::vec2 d(L.x, L.z);
        float across = glm::length(d);
        if (across < 1e-3f) return s;                         // straight overhead: no shadows
        d /= across;
        const float rise = std::max(MIN_RISE, L.y) / across;  // height gained per voxel toward the light
        const bool alongX = std::abs(d.x) >= std::abs(d.y);
        const int nMaj = alongX ? nx : nz, nMin = alongX ? nz : nx;
        const float dMaj = alongX ? d.x : d.y, dMin = alongX ? d.y : d.x;
        const int step = dMaj > 0 ? 1 : -1;                   // toward the light
        const float slide = dMin / std::abs(dMaj);            // minor cells per major cell
        const float drop = (float)cell * std::sqrt(1.0f + slide * slide) * rise;
        auto idx = [&](int maj, int mn) { return alongX ? (size_t)mn * nx + maj : (size_t)maj * nx + mn; };
        const int first = step > 0 ? nMaj - 2 : 1;            // (the row on the light's edge has nothing past it)
        for (int a = first; a >= 0 && a < nMaj; a -= step) {
            const int b = a + step;
            for (int k = 0; k < nMin; k++) {
                float f = (float)k + slide;
                if (f < 0.0f || f > (float)(nMin - 1)) continue;  // (past the map's side: open sea)
                int k0 = (int)f, k1 = std::min(k0 + 1, nMin - 1);
                float t = f - (float)k0;
                float beyond = s[idx(b, k0)] * (1.0f - t) + s[idx(b, k1)] * t;
                float& me = s[idx(a, k)];
                me = std::max(me, beyond - drop);
            }
        }
        return s;
    }

auto terrainlight::bindUniforms(GLuint prog, const Map* map, int sunShading, int terrainShadows, int cloudShadows,
                         float time, glm::vec2 wind) -> void {
    const bool on = map && map->ready();
    if (on) {
        glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, map->heightTexture());
        glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, map->shadowTexture());
        glActiveTexture(GL_TEXTURE0);
    }
    glUniform1i(uniformLoc(prog, "uTerrainH"), 6);
    glUniform1i(uniformLoc(prog, "uTerrainS"), 7);
    glm::vec2 size = on ? map->worldSize() : glm::vec2(1.0f);
    glUniform4f(uniformLoc(prog, "uTerrainMap"), 1.0f / size.x, 1.0f / size.y,
                on ? (float)map->cellSize() : 8.0f, on ? 1.0f : 0.0f);
    glUniform1i(uniformLoc(prog, "uSunShading"), on ? sunShading : 0);
    glUniform1i(uniformLoc(prog, "uTerrainShadows"), on ? terrainShadows : 0);
    glUniform1i(uniformLoc(prog, "uCloudShadows"), cloudShadows);
    glUniform3f(uniformLoc(prog, "uClouds"), wind.x, wind.y, time);
    // the grass's colours (shaders/paint.glsl): the map's, else the default palette's everywhere
    const bool grass = on && map->grassTexture();
    if (grass) { glActiveTexture(GL_TEXTURE16); glBindTexture(GL_TEXTURE_2D_ARRAY, map->grassTexture()); glActiveTexture(GL_TEXTURE0); }
    glUniform1i(uniformLoc(prog, "uBiomeGrass"), 16);
    glUniform4f(uniformLoc(prog, "uBiomeMap"), 1.0f / size.x, 1.0f / size.y, on ? (float)map->cellSize() : 8.0f, grass ? 1.0f : 0.0f);
    const biomecolors::Palette& d = biomecolors::table().defaults();
    const float pal[12] = { d.baseA.x, d.baseA.y, d.baseA.z, d.tipA.x, d.tipA.y, d.tipA.z, d.baseB.x, d.baseB.y, d.baseB.z, d.tipB.x, d.tipB.y, d.tipB.z };
    glUniform3fv(uniformLoc(prog, "uGrassPal"), 4, pal);
    // the fountain's circle of lawn (world/Corruption.h; portals.toml lawn)
    const FrameLight& fl = gFrameLight;
    glUniform4f(uniformLoc(prog, "uLawn"), fl.lawn.x, fl.lawn.y, fl.lawn.z, fl.lawn.w);
    glUniform3fv(uniformLoc(prog, "uLawnPal"), 2, &fl.lawnPal[0].x);
    // a lake turned to light (shaders/glowlake.glsl; Settings > Glowing water)
    glUniform4f(uniformLoc(prog, "uGlowLake"), fl.glowLake.x, fl.glowLake.y, fl.glowLake.z, fl.glowLake.w);
    glUniform4f(uniformLoc(prog, "uGlowPool"), fl.glowPool.x, fl.glowPool.y, fl.glowPool.z, fl.glowPool.w);
    glUniform3fv(uniformLoc(prog, "uGlowPal"), 2, &fl.glowPal[0].x);
    glUniform1i(uniformLoc(prog, "uGlowStyle"), gSettings.glowWater);
}

auto terrainlight::bindFrame(GLuint prog) -> void {
    const auto& pools = gFrameLight.pools;
    glUniform1i(uniformLoc(prog, "uPoolCount"), pools.count);
    if (pools.count) {
        glUniform4fv(uniformLoc(prog, "uPoolCenter"), pools.count, &pools.centers[0].x);
        glUniform4fv(uniformLoc(prog, "uPoolColor"), pools.count, &pools.colors[0].x);
    }
    glUniform1f(uniformLoc(prog, "uFantasyNight"), gFrameLight.fantasyNight);
    gShadows.bindUniforms(prog);                      // (the sun's shadow maps: render/Shadows.h)
    double now = glfwGetTime();
    wind::Now w = wind::at(now);
    bindUniforms(prog, gFrameLight.terrain, gSettings.sunShading, gSettings.terrainShadows, gSettings.cloudShadows,
                 (float)std::fmod(now, 20000.0), glm::vec2(w.dir.x, w.dir.y));
}
