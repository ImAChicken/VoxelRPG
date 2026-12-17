// TerrainOps.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "TerrainOps.h"

auto terrain::levelColumn(const ChunkManager& w, EditBatch& b, int x, int z, int y,
                        const FlattenOptions& o) -> void {
    auto kept = [&](int py) { return o.keep && o.keep({ x, py, z }); };
    int old = groundLevel(w, x, z, y + o.clearAbove, o.clearAbove + o.maxFill + 1);
    uint16_t top = o.surface;
    if (!top) {
        top = old > 0 ? w.typeAtVoxel(x, old - 1, z) : BLOCK_GRASS;
        if (!isGround(top) || top == BLOCK_STONE) top = BLOCK_GRASS;
    }
    // clear above the level
    for (int py = y; py < y + o.clearAbove; py++) {
        if (py < 0 || py >= WORLD_HEIGHT) continue;
        uint16_t id = w.typeAtVoxel(x, py, z);
        if (id != BLOCK_AIR && id != BLOCK_WATER && !kept(py)) b.set(x, py, z, BLOCK_AIR);
    }
    // fill below, down to the old ground
    int bottom = std::max({ std::min(old, y - 1), y - o.maxFill, 0 });
    for (int py = y - 1; py >= bottom; py--) {
        if (kept(py)) continue;
        uint16_t want = py == y - 1 ? top : o.under;
        uint16_t id = w.typeAtVoxel(x, py, z);
        if (id != want && (py == y - 1 || !isGround(id))) b.set(x, py, z, want);
    }
}

auto terrain::flatten(const ChunkManager& w, glm::ivec2 lo, glm::ivec2 hi, int y,
                         const FlattenOptions& o, EditSource src,
                         const std::string& label) -> EditBatch {
    EditBatch b;
    b.source = src;
    b.label  = label;
    b.undoable = src == EditSource::Dev || src == EditSource::Command;
    if (lo.x > hi.x) std::swap(lo.x, hi.x);
    if (lo.y > hi.y) std::swap(lo.y, hi.y);
    const int f = std::max(0, o.feather);
    for (int z = lo.y - f; z <= hi.y + f; z++)
    for (int x = lo.x - f; x <= hi.x + f; x++) {
        int dx = std::max({ lo.x - x, x - hi.x, 0 });
        int dz = std::max({ lo.y - z, z - hi.y, 0 });
        float d = std::sqrt(float(dx * dx + dz * dz));
        if (d == 0.0f) { levelColumn(w, b, x, z, y, o); continue; }
        if (d > f) continue;
        // the ring: blend from the level back to the old ground
        int old = groundLevel(w, x, z, y + o.clearAbove, o.clearAbove + o.maxFill + 1);
        if (old < 0) continue;
        float k = d / float(f + 1);
        int target = (int)std::lround(y + (old - y) * k);
        if (target != old) levelColumn(w, b, x, z, target, o);
    }
    return b;
}

auto terrain::smoothArea(const ChunkManager& w, glm::ivec2 lo, glm::ivec2 hi, const SmoothOptions& o,
                               EditSource src, const std::string& label) -> SmoothResult {
    SmoothResult out;
    out.batch.source = src; out.batch.label = label;
    out.batch.undoable = src == EditSource::Dev || src == EditSource::Command;
    if (lo.x > hi.x) std::swap(lo.x, hi.x);
    if (lo.y > hi.y) std::swap(lo.y, hi.y);
    const int r = std::max(1, o.radius);
    const glm::ivec2 a = lo - glm::ivec2(r * 2), b = hi + glm::ivec2(r * 2);
    const int W = b.x - a.x + 1, D = b.y - a.y + 1;
    std::vector<float> h((size_t)W * D, -1.0f);
    std::vector<uint8_t> fixedCol((size_t)W * D, 0);
    // the ground's height per column: earth and stone only (a tree's
    // trunk or a building's floor isn't the ground's height); looked for
    // near the last column's, neighbours are close
    auto natural = [&](int x, int y, int z) {
        const uint16_t id = w.typeAtVoxel(x, y, z);
        if (!isGround(id)) return false;
        const std::string& m = gRegistry.get(id).material;
        return m == "dirt" || m == "stone";
    };
    auto earth = [&](int x, int z, int from, int depth) {
        for (int y = from; y >= std::max(0, from - depth); y--) if (natural(x, y, z)) return y + 1;
        return -1;
    };
    int guess = o.probe > 0 ? o.probe : WORLD_HEIGHT - 1;
    for (int z = 0; z < D; z++) {
        int rowGuess = guess;
        for (int x = 0; x < W; x++) {
            const int wx = a.x + x, wz = a.y + z;
            int g = earth(wx, wz, std::min(WORLD_HEIGHT - 1, rowGuess + 48), 112);
            if (g < 0) g = earth(wx, wz, WORLD_HEIGHT - 1, WORLD_HEIGHT);
            if (g < 0) { fixedCol[(size_t)z * W + x] = 1; continue; }
            h[(size_t)z * W + x] = (float)g;
            if (x == 0) guess = g;
            rowGuess = g;
            uint16_t on = w.typeAtVoxel(wx, g, wz), top = w.typeAtVoxel(wx, g - 1, wz);
            if (on == BLOCK_WATER || top == BLOCK_WATER) fixedCol[(size_t)z * W + x] = 2;
            else if (gRegistry.get(on).material == "wood") fixedCol[(size_t)z * W + x] = 1;   // a trunk (or a post) stands on it
            else if (o.keep && (o.keep({ wx, g - 1, wz }) || o.keep({ wx, g, wz }))) fixedCol[(size_t)z * W + x] = 1;
        }
    }
    // a missing column takes its row's last height (so the blur has something)
    for (int z = 0; z < D; z++) { float last = -1;
        for (int x = 0; x < W; x++) { float& v = h[(size_t)z * W + x]; if (v < 0) v = last; else last = v; }
        for (int x = W - 1; x >= 0; x--) { float& v = h[(size_t)z * W + x]; if (v < 0) v = last; else last = v; } }
    // (whole rows with none: past the world's edge, or not loaded) from the rows beside them
    for (int x = 0; x < W; x++) { float last = -1;
        for (int z = 0; z < D; z++) { float& v = h[(size_t)z * W + x]; if (v < 0) v = last; else last = v; }
        for (int z = D - 1; z >= 0; z--) { float& v = h[(size_t)z * W + x]; if (v < 0) v = last; else last = v; } }
    // two separable box blurs
    std::vector<float> t((size_t)W * D), s = h;
    for (int pass = 0; pass < 2; pass++) {
        for (int z = 0; z < D; z++) { double sum = 0; int n = 0;
            for (int x = -r; x < W + r; x++) {
                int add = x + r, sub = x - r - 1;
                if (add >= 0 && add < W) { sum += s[(size_t)z * W + add]; n++; }
                if (sub >= 0 && sub < W) { sum -= s[(size_t)z * W + sub]; n--; }
                if (x >= 0 && x < W) t[(size_t)z * W + x] = (float)(sum / std::max(1, n));
            } }
        for (int x = 0; x < W; x++) { double sum = 0; int n = 0;
            for (int z = -r; z < D + r; z++) {
                int add = z + r, sub = z - r - 1;
                if (add >= 0 && add < D) { sum += t[(size_t)add * W + x]; n++; }
                if (sub >= 0 && sub < D) { sum -= t[(size_t)sub * W + x]; n--; }
                if (z >= 0 && z < D) s[(size_t)z * W + x] = (float)(sum / std::max(1, n));
            } }
    }
    // near water: left alone
    const int sh = std::max(0, o.shore);
    std::vector<uint8_t> nearWater((size_t)W * D, 0);
    for (int z = 0; z < D; z++) for (int x = 0; x < W; x++) if (fixedCol[(size_t)z * W + x] == 2)
        for (int dz = -sh; dz <= sh; dz++) for (int dx = -sh; dx <= sh; dx++) {
            int nx = x + dx, nz = z + dz;
            if (nx >= 0 && nz >= 0 && nx < W && nz < D) nearWater[(size_t)nz * W + nx] = 1;
        }
    for (int wz = lo.y; wz <= hi.y; wz++)
    for (int wx = lo.x; wx <= hi.x; wx++) {
        const size_t i = (size_t)(wz - a.y) * W + (wx - a.x);
        if (fixedCol[i] || nearWater[i]) continue;
        const int edgeD = std::min({ wx - lo.x, hi.x - wx, wz - lo.y, hi.y - wz });
        float k = o.ease > 0 ? std::clamp((edgeD + 1) / (float)o.ease, 0.0f, 1.0f) : 1.0f;
        k = k * k * (3 - 2 * k);
        if (o.weight) k *= std::clamp(o.weight(wx, wz), 0.0f, 1.0f);
        if (k <= 0.0f) continue;
        const int old = (int)h[i];
        uint16_t retopTo = 0;
        if (!o.retop.empty()) {
            const uint16_t top = w.typeAtVoxel(wx, old - 1, wz);
            for (auto [from, to] : o.retop) if (top == from) { retopTo = to; break; }
        }
        const float delta = std::clamp(s[i] - (float)old, (float)-o.maxChange, (float)o.maxChange) * k;
        const int to = (int)std::lround(old + delta);
        if (to == old) { if (retopTo) out.batch.set(wx, old - 1, wz, retopTo); continue; }
        FlattenOptions fo;
        fo.clearAbove = std::max(2, old - to + 2);
        fo.maxFill = o.maxChange + 2;
        fo.keep = o.keep;
        levelColumn(w, out.batch, wx, wz, to, fo);
        if (retopTo) out.batch.set(wx, to - 1, wz, retopTo);
        out.columns++; (to > old ? out.raised : out.lowered)++;
    }
    return out;
}

auto terrain::flattenDisc(const ChunkManager& w, int cx, int cz, float r, int y,
                             const FlattenOptions& o, EditSource src) -> EditBatch {
    EditBatch b;
    b.source = src;
    b.label  = "flatten";
    b.undoable = src == EditSource::Dev || src == EditSource::Command;
    int ri = (int)std::ceil(r);
    for (int z = -ri; z <= ri; z++)
    for (int x = -ri; x <= ri; x++)
        if (x * x + z * z <= r * r) levelColumn(w, b, cx + x, cz + z, y, o);
    return b;
}

auto terrain::shiftDisc(const ChunkManager& w, int cx, int cz, float r, int delta, int probeFrom,
                           const FlattenOptions& o, EditSource src,
                           int lowest, int highest) -> EditBatch {   // levels it won't go past
    EditBatch b;
    b.source = src;
    b.label  = delta > 0 ? "raise ground" : "lower ground";
    b.undoable = src == EditSource::Dev || src == EditSource::Command;
    int ri = (int)std::ceil(r);
    for (int z = -ri; z <= ri; z++)
    for (int x = -ri; x <= ri; x++) {
        float d = std::sqrt(float(x * x + z * z));
        if (d > r) continue;
        int step = (int)std::lround(delta * std::min(1.0f, 1.5f * (1.0f - d / (r + 1.0f))));
        if (step == 0) continue;
        int g = groundLevel(w, cx + x, cz + z, probeFrom, 96);
        if (g < 0) continue;
        int to = std::clamp(g + step, std::min(lowest, g), std::max(highest, g));
        if (to != g) levelColumn(w, b, cx + x, cz + z, to, o);
    }
    return b;
}

auto terrain::paintDisc(const ChunkManager& w, int cx, int cz, float r, uint16_t top, int probeFrom,
                           const FlattenOptions& o, EditSource src) -> EditBatch {
    EditBatch b;
    b.source = src;
    b.label  = "path";
    b.undoable = src == EditSource::Dev || src == EditSource::Command;
    int ri = (int)std::ceil(r);
    for (int z = -ri; z <= ri; z++)
    for (int x = -ri; x <= ri; x++) {
        if (x * x + z * z > r * r) continue;
        int g = groundLevel(w, cx + x, cz + z, probeFrom, 96);
        if (g <= 0) continue;
        glm::ivec3 p(cx + x, g - 1, cz + z);
        if (o.keep && o.keep(p)) continue;
        if (w.typeAtVoxel(p.x, p.y, p.z) != top) b.set(p.x, p.y, p.z, top);
        // plants on it go
        uint16_t above = w.typeAtVoxel(p.x, g, p.z);
        if (above != BLOCK_AIR && !isGround(above) && !(o.keep && o.keep({ p.x, g, p.z }))) b.set(p.x, g, p.z, BLOCK_AIR);
    }
    return b;
}

auto terrain::seat(const ChunkManager& w, glm::ivec2 lo, glm::ivec2 hi, int bottom, int top,
                      const FlattenOptions& o, EditSource src, const std::string& label) -> EditBatch {
    EditBatch b;
    b.source = src;
    b.label  = label;
    b.undoable = src == EditSource::Dev || src == EditSource::Command;
    if (lo.x > hi.x) std::swap(lo.x, hi.x);
    if (lo.y > hi.y) std::swap(lo.y, hi.y);
    if (top < bottom) std::swap(top, bottom);
    const int f = std::max(0, o.feather);
    const int from = top + o.clearAbove, depth = o.clearAbove + o.maxFill + (top - bottom) + 1;
    const int W = hi.x - lo.x + 1, D = hi.y - lo.y + 1;
    std::vector<int> inside((size_t)W * D);
    for (int z = 0; z < D; z++) for (int x = 0; x < W; x++)
        inside[(size_t)z * W + x] = groundLevel(w, lo.x + x, lo.y + z, from, depth);
    for (int z = lo.y - f; z <= hi.y + f; z++)
    for (int x = lo.x - f; x <= hi.x + f; x++) {
        int cx = std::clamp(x, lo.x, hi.x), cz = std::clamp(z, lo.y, hi.y);
        int oldIn = inside[(size_t)(cz - lo.y) * W + (cx - lo.x)];
        int t = oldIn < 0 ? bottom : std::clamp(oldIn, bottom, top);
        if (cx == x && cz == z) {                       // inside the footprint
            if (t != oldIn) levelColumn(w, b, x, z, t, o);
            continue;
        }
        if (t == oldIn) continue;                       // nothing cut or filled at the edge here
        float d = std::sqrt(float((x - cx) * (x - cx) + (z - cz) * (z - cz)));
        if (d > f) continue;
        int old = groundLevel(w, x, z, from, depth);
        if (old < 0) continue;
        // only bring the ring toward the edge's new height, never past its own
        float k = d / float(f + 1);
        int target = (int)std::lround(t + (old - t) * k);
        if ((t > oldIn && target > old) || (t < oldIn && target < old)) levelColumn(w, b, x, z, target, o);
    }
    return b;
}

auto terrain::stripProfile(const ChunkManager& w, glm::ivec2 a, glm::ivec2 b, int width, int probe,
                                     int window, float maxGrade, int startLevel, int endLevel) -> std::vector<int> {
    glm::ivec2 d = glm::sign(b - a);
    if (d == glm::ivec2(0)) d = { 1, 0 };
    glm::ivec2 n(-d.y, d.x);
    int len = std::max(std::abs(b.x - a.x), std::abs(b.y - a.y)) + 1;
    std::vector<float> g(len, -1.0f);
    for (int i = 0; i < len; i++) {
        float sum = 0; int cnt = 0;
        for (int k = -width / 2; k <= width / 2; k++) {
            glm::ivec2 c = a + d * i + n * k;
            int h = groundLevel(w, c.x, c.y, probe, 192);
            if (h >= 0) { sum += (float)h; cnt++; }
        }
        if (cnt) g[i] = sum / cnt;
    }
    // fill gaps from the neighbours
    for (int i = 1; i < len; i++) if (g[i] < 0) g[i] = g[i - 1];
    for (int i = len - 2; i >= 0; i--) if (g[i] < 0) g[i] = g[i + 1];
    std::vector<float> lv(len);
    for (int i = 0; i < len; i++) {
        float sum = 0; int cnt = 0;
        for (int k = -window; k <= window; k++) {
            int j = std::clamp(i + k, 0, len - 1);
            if (g[j] >= 0) { sum += g[j]; cnt++; }
        }
        lv[i] = cnt ? sum / cnt : -1.0f;
    }
    if (startLevel >= 0) lv[0] = (float)startLevel;
    if (endLevel >= 0) lv[len - 1] = (float)endLevel;
    // keep the grade: from each pinned end outward, then back
    for (int i = 1; i < len; i++) lv[i] = std::clamp(lv[i], lv[i - 1] - maxGrade, lv[i - 1] + maxGrade);
    if (endLevel >= 0) lv[len - 1] = (float)endLevel;
    for (int i = len - 2; i >= 0; i--) lv[i] = std::clamp(lv[i], lv[i + 1] - maxGrade, lv[i + 1] + maxGrade);
    if (startLevel >= 0) lv[0] = (float)startLevel;
    std::vector<int> out(len);
    for (int i = 0; i < len; i++) out[i] = lv[i] < 0 ? -1 : (int)std::lround(lv[i]);
    return out;
}

auto terrain::layStrip(const ChunkManager& w, glm::ivec2 a, glm::ivec2 b, int width, const std::vector<int>& level,
                          int feather, const FlattenOptions& o, EditSource src, const std::string& label) -> EditBatch {
    EditBatch out;
    out.source = src;
    out.label  = label;
    out.undoable = src == EditSource::Dev || src == EditSource::Command;
    glm::ivec2 d = glm::sign(b - a);
    if (d == glm::ivec2(0)) d = { 1, 0 };
    glm::ivec2 n(-d.y, d.x);
    const int half = width / 2;
    FlattenOptions verge = o;
    verge.surface = 0;                                  // the verge keeps its own top (grass)
    for (int i = 0; i < (int)level.size(); i++) {
        if (level[i] < 0) continue;
        for (int k = -half - feather; k <= half + feather; k++) {
            glm::ivec2 c = a + d * i + n * k;
            int off = std::abs(k) - half;
            if (off <= 0) { levelColumn(w, out, c.x, c.y, level[i], o); continue; }
            int old = groundLevel(w, c.x, c.y, level[i] + o.clearAbove, o.clearAbove + o.maxFill + 1);
            if (old < 0) continue;
            int target = (int)std::lround(level[i] + (old - level[i]) * (off / float(feather + 1)));
            if (target != old) levelColumn(w, out, c.x, c.y, target, verge);
        }
    }
    return out;
}
