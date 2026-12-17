// TerrainBake.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "TerrainBake.h"

auto TerrainBake::bilinear(const std::vector<float>& g, float wx, float wz) const -> float {
        float fx = wx / STEP, fz = wz / STEP;
        int x0 = (int)std::floor(fx), z0 = (int)std::floor(fz);
        float tx = fx - x0, tz = fz - z0;
        float a = at(g, x0, z0), b = at(g, x0 + 1, z0), c = at(g, x0, z0 + 1), d = at(g, x0 + 1, z0 + 1);
        return (a * (1 - tx) + b * tx) * (1 - tz) + (c * (1 - tx) + d * tx) * tz;
    }

auto TerrainBake::cubic(const std::vector<float>& g, float wx, float wz) const -> float {
        float fx = wx / STEP, fz = wz / STEP;
        int x0 = (int)std::floor(fx), z0 = (int)std::floor(fz);
        float tx = fx - x0, tz = fz - z0;
        auto w = [](float t, float o[4]) {
            float t2 = t * t, t3 = t2 * t;
            o[0] = 0.5f * (-t3 + 2 * t2 - t);
            o[1] = 0.5f * (3 * t3 - 5 * t2 + 2);
            o[2] = 0.5f * (-3 * t3 + 4 * t2 + t);
            o[3] = 0.5f * (t3 - t2);
        };
        float wx4[4], wz4[4];
        w(tx, wx4); w(tz, wz4);
        float v = 0, lo = 1e9f, hi = -1e9f;
        for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++) {
                float s = at(g, x0 - 1 + i, z0 - 1 + j);
                v += wx4[i] * wz4[j] * s;
                if (i >= 1 && i <= 2 && j >= 1 && j <= 2) { lo = std::min(lo, s); hi = std::max(hi, s); }
            }
        return std::clamp(v, lo, hi);
    }

auto TerrainBake::lake(float wx, float wz, float& surface, bool& lava) const -> bool {
    if (!S) return false;
    int x0 = (int)std::floor(wx / STEP), z0 = (int)std::floor(wz / STEP);
    // only near lake samples
    int flag = 0;
    for (int j = 0; j <= 1; j++) for (int i = 0; i <= 1; i++) {
        int x = std::clamp(x0 + i, 0, S - 1), z = std::clamp(z0 + j, 0, S - 1);
        flag = std::max(flag, (int)lakeFlag[(size_t)z * S + x]);
    }
    if (!flag) return false;
    float f = bilinear(F, wx, wz), g = bilinear(h, wx, wz);
    if (f - g < 0.6f) return false;
    surface = f;
    lava = flag == 2;
    return true;
}

auto TerrainBake::build(int worldVoxels, const Settings& st,
                               const std::function<float(int, int)>& baseHeight,
                               const std::function<float(int, int)>& erodibility,
                               const std::function<int(int, int)>& lakeAt,
                               const std::function<bool(int, int)>& stopRiver,
                               uint32_t seed) -> void {
    const float step = (float)STEP;
    S = worldVoxels / STEP + 1;
    const int n = S * S;
    std::vector<float> base(n), hn(n);
    std::vector<uint8_t> mask(n);
    const float seaN = st.seaLevel / step;
    // heights are worked in sample units (voxels / STEP), so a
    // slope of 1 means 45°, whatever the grid spacing
    // (rows on several threads: each sample stands alone, so the
    // result is the same however the work is split)
    {
        auto rows = [&](int z0, int z1) {
            for (int z = z0; z < z1; z++)
                {
                    for (int x = 0; x < S; x++) {
                        int i = z * S + x;
                        base[i] = baseHeight(x * STEP, z * STEP);
                        hn[i] = base[i] / step;
                        mask[i] = (uint8_t)std::lround(std::clamp(erodibility(x * STEP, z * STEP), 0.0f, 1.0f) * 255.0f);
                    }
                    float p = gBakeProgress.load();
                    while (!gBakeProgress.compare_exchange_weak(p, p + 0.35f / S)) {}
                }
        };
        gBakeStage = 0; gBakeProgress = 0.0f;
        int threads = (int)std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
        std::vector<std::thread> pool;
        for (int t = 0; t < threads; t++)
            pool.emplace_back(rows, S * t / threads, S * (t + 1) / threads);
        for (auto& th : pool) th.join();
    }

    // ── 2 rain: stream-power erosion ──────────────────────
    // Each pass: route the rain (every sample sends its water to
    // its lowest way out, found by flooding up from the sea),
    // count how much passes each sample, then lower each sample
    // toward the one it drains to — more where more water passes
    // (Braun & Willett's implicit scheme, solved from the sea
    // upward, so it stays stable however strong). Big flows cut
    // deep valleys, small ones gullies, and the ridges between
    // stay sharp.
    static const int N8[8][2] = {{-1,-1},{0,-1},{1,-1},{-1,0},{1,0},{-1,1},{0,1},{1,1}};
    auto route = [&](std::vector<int>& recv, std::vector<int>& order, std::vector<float>* Fout) {
        recv.assign(n, -1);
        order.clear(); order.reserve(n);
        std::vector<uint8_t> seen(n, 0);
        std::vector<float> Fl(n);
        using E = std::pair<float, int>;
        std::priority_queue<E, std::vector<E>, std::greater<E>> pq;
        for (int i = 0; i < n; i++) {
            int x = i % S, z = i / S;
            if (hn[i] <= seaN || x == 0 || z == 0 || x == S - 1 || z == S - 1) {
                Fl[i] = hn[i]; seen[i] = 1; pq.push({ Fl[i], i });
            }
        }
        while (!pq.empty()) {
            auto [f, i] = pq.top(); pq.pop();
            order.push_back(i);
            int x = i % S, z = i / S;
            for (auto& o : N8) {
                int nx2 = x + o[0], nz2 = z + o[1];
                if (nx2 < 0 || nz2 < 0 || nx2 >= S || nz2 >= S) continue;
                int j = nz2 * S + nx2;
                if (seen[j]) continue;
                seen[j] = 1;
                Fl[j] = std::max(hn[j], f + 1e-5f);
                recv[j] = i;
                pq.push({ Fl[j], j });
            }
        }
        if (Fout) Fout->swap(Fl);
    };
    std::vector<int> recv, order;
    std::vector<float> A(n);
    gBakeStage = 1;
    for (int pass = 0; pass < st.erosionPasses; pass++) {
        gBakeProgress = 0.35f + 0.4f * pass / st.erosionPasses;
        route(recv, order, nullptr);
        for (int i = 0; i < n; i++) A[i] = hn[i] > seaN ? 1.0f : 0.0f;
        for (int k = (int)order.size() - 1; k >= 0; k--) {
            int i = order[k];
            if (recv[i] >= 0) A[recv[i]] += A[i];
        }
        for (int i : order) {
            int r = recv[i];
            if (r < 0 || hn[i] <= seaN || mask[i] == 0) continue;
            int dxr = std::abs(r % S - i % S), dzr = std::abs(r / S - i / S);
            float dist = (dxr && dzr) ? 1.414f : 1.0f;
            float f = st.streamPower * (mask[i] / 255.0f) * std::sqrt(A[i]) / dist;
            float hNew = (hn[i] + f * hn[r]) / (1.0f + f);
            if (hNew < hn[i]) hn[i] = std::max(hNew, seaN + 0.05f);   // only cut down, never below the sea
        }
    }

    gBakeStage = 2; gBakeProgress = 0.75f;
    // ── 3 scree ───────────────────────────────────────────
    // Where cutting left ground steeper than loose rock can stand
    // (on erodible ground only), the top slides down and piles at
    // the foot: valley walls ease into a V with scree below
    {
        const float talus = st.talus;
        for (int pass = 0; pass < st.thermalPasses; pass++)
            for (int z = 1; z < S - 1; z++)
                for (int x = 1; x < S - 1; x++) {
                    int i = z * S + x;
                    if (mask[i] < 40 || hn[i] <= seaN) continue;
                    float loose = 1e9f;
                    int lowJ = -1; float lowD = 0;
                    for (auto& o : N8) {
                        int j = (z + o[1]) * S + x + o[0];
                        float d = (hn[i] - hn[j]) / ((o[0] && o[1]) ? 1.414f : 1.0f);
                        if (d > lowD) { lowD = d; lowJ = j; }
                    }
                    if (lowJ < 0 || lowD <= talus) continue;
                    float move = std::min(loose, (lowD - talus) * 0.25f * (mask[i] / 255.0f));
                    hn[i] -= move; hn[lowJ] += move;
                }
    }

    // ── 4 lakes and 5 flow ────────────────────────────────
    // Priority flood from the sea and the map edge: every sample
    // is reached from a lower neighbour, which is where its water
    // goes. Hollows get a water level at their spill point.
    gBakeStage = 3; gBakeProgress = 0.8f;
    std::vector<float> Fn;
    route(recv, order, &Fn);
    // lakes: the designed ones, plus the few biggest natural
    // basins; every other hollow is filled with ground (it becomes
    // a flat valley floor) so the land drains like real land
    lakeFlag.assign(n, 0);
    {
        struct Hollow { std::vector<int> cells; float deepest = 0, volume = 0; bool designed = false, lava = false; };
        std::vector<Hollow> hollows;
        std::vector<int> comp(n, -1);
        static const int N4[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
        for (int i = 0; i < n; i++) {
            if (comp[i] >= 0 || Fn[i] - hn[i] < 0.02f || hn[i] <= seaN) continue;
            Hollow hw;
            hw.cells.push_back(i);
            comp[i] = i;
            for (size_t k = 0; k < hw.cells.size(); k++) {
                int c = hw.cells[k], x = c % S, z = c / S;
                float d = Fn[c] - hn[c];
                hw.deepest = std::max(hw.deepest, d);
                hw.volume += d;
                int la = lakeAt(x * STEP, z * STEP);
                if (la) hw.designed = true;
                if (la == 2) hw.lava = true;
                for (auto& o : N4) {
                    int nx2 = x + o[0], nz2 = z + o[1];
                    if (nx2 < 0 || nz2 < 0 || nx2 >= S || nz2 >= S) continue;
                    int j = nz2 * S + nx2;
                    if (comp[j] < 0 && Fn[j] - hn[j] >= 0.02f && hn[j] > seaN) { comp[j] = i; hw.cells.push_back(j); }
                }
            }
            hollows.push_back(std::move(hw));
        }
        // natural candidates, biggest first
        std::vector<int> natural;
        for (int k = 0; k < (int)hollows.size(); k++) {
            const Hollow& hw = hollows[k];
            if (!hw.designed && hw.deepest * step >= st.minLakeDepth && (int)hw.cells.size() >= st.minLakeCells)
                natural.push_back(k);
        }
        std::sort(natural.begin(), natural.end(), [&](int a, int b) { return hollows[a].volume > hollows[b].volume; });
        std::vector<uint8_t> keep(hollows.size(), 0);
        for (int k = 0; k < (int)natural.size() && k < st.maxNaturalLakes; k++) keep[natural[k]] = 1;
        for (int k = 0; k < (int)hollows.size(); k++) {
            Hollow& hw = hollows[k];
            if (hw.designed && hw.deepest * step >= 3.0f && hw.cells.size() >= 12) keep[k] = 1;
            if (keep[k]) {
                stat.lakes++;
                for (int c : hw.cells) lakeFlag[c] = hw.lava ? 2 : 1;
            } else {
                // Drain it: fill the bottom part of the hollow, then
                // cut a notch through the rim down to that level,
                // following the way the water would leave
                int low = hw.cells[0];
                for (int c : hw.cells) if (hn[c] < hn[low]) low = c;
                float spill = Fn[low];
                float level = hn[low] + (spill - hn[low]) * st.fillShare;
                for (int c : hw.cells) hn[c] = std::max(hn[c], std::min(Fn[c], level));
                float L = level;
                for (int c = recv[low], guard = 0; c >= 0 && guard < 4096; c = recv[c], guard++) {
                    L -= 0.002f;
                    if (hn[c] <= L) break;            // past the rim: downhill again
                    hn[c] = L;
                }
            }
        }
    }
    std::vector<float> flow(n, 0.0f);
    for (int i = 0; i < n; i++) if (hn[i] > seaN) flow[i] = 1.0f;
    for (int k = (int)order.size() - 1; k >= 0; k--) {
        int i = order[k];
        if (recv[i] >= 0) flow[recv[i]] += flow[i];
    }

    gBakeStage = 4; gBakeProgress = 0.92f;
    // ── 6 rivers ──────────────────────────────────────────
    // Sources: big-enough flow with no big-enough flow upstream.
    // Each is followed downstream to the sea, a lake, a river
    // already traced (a confluence) or a designed river.
    {
        std::vector<uint8_t> isUp(n, 0);     // has an upstream river cell
        for (int i = 0; i < n; i++)
            if (flow[i] >= st.riverFlow && recv[i] >= 0) isUp[recv[i]] = 1;
        std::vector<uint8_t> traced(n, 0);
        std::vector<int> sources;
        for (int i = 0; i < n; i++)
            if (flow[i] >= st.riverFlow && !isUp[i] && hn[i] > seaN) sources.push_back(i);
        // biggest first, so main stems are traced before tributaries
        std::sort(sources.begin(), sources.end(), [&](int a, int b) { return flow[a] > flow[b]; });
        for (int s : sources) {
            std::vector<int> cells;
            int c = s;
            bool joined = false;
            while (c >= 0) {
                int x = c % S, z = c / S;
                if (stopRiver(x * STEP, z * STEP)) { cells.push_back(c); joined = true; break; }
                if (lakeFlag[c] == 2) break;            // never through lava
                cells.push_back(c);
                if (traced[c]) { joined = true; break; }
                traced[c] = 1;
                if (hn[c] <= seaN) break;
                c = recv[c];
            }
            (void)joined;
            if (cells.size() < 4) continue;
            // every third sample, then corner-cut twice: a smooth line
            std::vector<RiverPoint> pts;
            for (size_t k = 0; k < cells.size(); k++) {
                if (k % 3 && k + 1 != cells.size()) continue;
                int ci = cells[k];
                float f = flow[ci] / st.riverFlow;
                pts.push_back({ (float)(ci % S) * step, (float)(ci / S) * step, Fn[ci] * step,
                                std::clamp(2.5f + 4.0f * std::sqrt(std::max(0.0f, f - 0.99f)), 2.5f, 24.0f) });
            }
            for (int it = 0; it < 2 && pts.size() > 2; it++) {
                std::vector<RiverPoint> out{ pts.front() };
                for (size_t k = 0; k + 1 < pts.size(); k++) {
                    const auto &a = pts[k], &b = pts[k + 1];
                    for (float t : { 0.25f, 0.75f })
                        out.push_back({ a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t,
                                        a.surface + (b.surface - a.surface) * t, a.halfWidth + (b.halfWidth - a.halfWidth) * t });
                }
                out.push_back(pts.back());
                pts.swap(out);
            }
            // the surface only steps down
            for (size_t k = 1; k < pts.size(); k++) pts[k].surface = std::min(pts[k].surface, pts[k - 1].surface);
            lines.push_back(std::move(pts));
        }
        stat.rivers = (int)lines.size();
    }

    // results in voxels, rounded to the precision the cache
    // keeps, so a fresh bake and a reloaded one are identical
    h.resize(n); dh.resize(n); F.resize(n);
    for (int i = 0; i < n; i++) {
        h[i] = quant(hn[i] * step);
        dh[i] = quant(h[i] - base[i]);
        F[i] = quant(std::max(Fn[i], hn[i]) * step);
    }
    gBakeProgress = 1.0f;
}

auto TerrainBake::save(const std::string& path, uint64_t key) const -> bool {
    if (!S) return false;
    const size_t n = (size_t)S * S;
    std::vector<char> raw;
    auto put = [&](const void* p, size_t sz) { const char* c = (const char*)p; raw.insert(raw.end(), c, c + sz); };
    auto put16 = [&](const std::vector<float>& g, float offset) {
        for (size_t i = 0; i < n; i++) {
            int v = (int)std::lround((g[i] + offset) * 16.0f);
            uint16_t u = (uint16_t)std::clamp(v, 0, 65535);
            put(&u, 2);
        }
    };
    put16(h, 0.0f); put16(F, 0.0f); put16(dh, 2048.0f);
    put(lakeFlag.data(), n);
    uint32_t nl = (uint32_t)lines.size(); put(&nl, 4);
    for (const auto& l : lines) {
        uint32_t np = (uint32_t)l.size(); put(&np, 4);
        put(l.data(), np * sizeof(RiverPoint));
    }
    put(&stat, sizeof(stat));
    std::vector<char> packed((size_t)LZ4_compressBound((int)raw.size()));
    int got = LZ4_compress_default(raw.data(), packed.data(), (int)raw.size(), (int)packed.size());
    if (got <= 0) return false;
    std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary);
        if (!f) return false;
        uint32_t magic = 0x4B414256u /* VBAK */, ver = VERSION, side = (uint32_t)S;
        uint64_t rawSize = raw.size();
        f.write((const char*)&magic, 4); f.write((const char*)&ver, 4); f.write((const char*)&key, 8);
        f.write((const char*)&side, 4); f.write((const char*)&rawSize, 8);
        f.write(packed.data(), got);
        if (!f) return false;
    }
    std::remove(path.c_str());
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

auto TerrainBake::load(const std::string& path, uint64_t key) -> bool {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    uint32_t magic = 0, ver = 0, side = 0; uint64_t k = 0, rawSize = 0;
    f.read((char*)&magic, 4); f.read((char*)&ver, 4); f.read((char*)&k, 8);
    f.read((char*)&side, 4); f.read((char*)&rawSize, 8);
    if (!f || magic != 0x4B414256u || ver != VERSION || k != key || side == 0 || side > 8192) return false;
    std::vector<char> packed((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    std::vector<char> raw(rawSize);
    int got = LZ4_decompress_safe(packed.data(), raw.data(), (int)packed.size(), (int)raw.size());
    if (got != (int)rawSize) return false;
    gBakeStage = 5;
    const size_t n = (size_t)side * side;
    size_t off = 0;
    auto take = [&](void* p, size_t sz) { if (off + sz > raw.size()) return false; std::memcpy(p, raw.data() + off, sz); off += sz; return true; };
    auto get16 = [&](std::vector<float>& g, float offset) {
        g.resize(n);
        for (size_t i = 0; i < n; i++) { uint16_t u; if (!take(&u, 2)) return false; g[i] = u / 16.0f - offset; }
        return true;
    };
    S = (int)side;
    if (!get16(h, 0.0f) || !get16(F, 0.0f) || !get16(dh, 2048.0f)) { S = 0; return false; }
    lakeFlag.resize(n);
    if (!take(lakeFlag.data(), n)) { S = 0; return false; }
    uint32_t nl = 0; if (!take(&nl, 4)) { S = 0; return false; }
    lines.assign(nl, {});
    for (auto& l : lines) {
        uint32_t np = 0; if (!take(&np, 4)) { S = 0; return false; }
        l.resize(np);
        if (!take(l.data(), np * sizeof(RiverPoint))) { S = 0; return false; }
    }
    take(&stat, sizeof(stat));
    gBakeProgress = 1.0f;
    return true;
}
