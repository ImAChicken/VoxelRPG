// LightBake.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "LightBake.h"

auto light::LightTable::build(const VoxelRegistry& reg, int skyGap) -> std::shared_ptr<const LightTable> {
        auto t = std::make_shared<LightTable>();
        t->skyGap = skyGap;
        t->pass.assign(std::max<size_t>(reg.size(), 1), 15);
        t->glow.assign(t->pass.size(), 0);
        t->skipTop.assign(t->pass.size(), 0);
        t->leaf.assign(t->pass.size(), 0);
        t->filter.assign(t->pass.size(), CLEAR);
        for (size_t i = 0; i < reg.size(); i++) {
            const VoxelTypeDef& d = reg.get((uint16_t)i);
            t->leaf[i] = d.material == "organic" && d.opacity == VoxelOpacity::Partial;
            t->skipTop[i] = d.isPlant() || i == BLOCK_LEAVES || i == BLOCK_LOG_Y || i == BLOCK_LOG_X || i == BLOCK_LOG_Z ||
                            d.name == "twigs" || d.name == "berries" || d.name == "dark_log" ||
                            (d.material == "organic" && d.opacity == VoxelOpacity::Partial);   // every kind of leaves
            t->pass[i] = i == 0 ? 0 : d.lightPass;
            t->glow[i] = (uint16_t)((d.light[0] << 8) | (d.light[1] << 4) | d.light[2]);
            if (d.filters()) t->filter[i] = filterOf(d.filter);
        }
        return t;
    }

auto light::Baker::bake(const Snap9& cols, const LightTable& lt, int cx, int cz, ColumnLight& out) -> void {
        thread_local std::vector<uint8_t>  opq, passv, leafv;
        thread_local std::vector<uint16_t> glowv, L, filt, T;
        // Only as high as anything is built: every cell above the highest section
        // that has a block in it (any of the nine columns) is open sky, full light,
        // and is never stored (2026-12-04: the bake had cleared and walked all 512
        // cell layers, most of them sky)
        int topSec = -1;
        for (int oz = 0; oz < 3; oz++) for (int ox = 0; ox < 3; ox++) {
            const Snap* col = cols[oz][ox];
            if (!col) continue;
            for (int sy = SECTIONS - 1; sy > topSec; sy--) {
                const auto& rle = (*col)[sy];
                if (rle && !(rle->types.size() == 1 && rle->types[0] == BLOCK_AIR)) { topSec = sy; break; }
            }
        }
        const int Rb = fullHeight ? RY : std::min(RY, (topSec + 1) * SC + 2);
        const size_t N = (size_t)RX * RX * Rb;
        opq.assign(N, 0); passv.assign(N, 0); glowv.assign(N, 0); leafv.assign(N, 0);
        bool anyFilter = false;              // any tinted glass near: then the tint is worked out
        filt.clear();
        auto ci = [](int x, int y, int z) { return ((size_t)y * RX + x) * RX + z; };
        int topCell = 0;
        out.topY.fill(0); out.topId.fill(0); out.emitters.clear();

        // ── voxels → cells ────────────────────────────────
        const int D = VOXEL_DIM;
        for (int oz = -1; oz <= 1; oz++)
        for (int ox = -1; ox <= 1; ox++) {
            const Snap* col = cols[oz + 1][ox + 1];
            if (!col) continue;                                  // edge of the world: open air
            // this column's voxels inside the region, in its own coordinates
            int xa = std::max(0, -MARGIN * CELL - ox * D), xb = std::min(D, D + MARGIN * CELL - ox * D);
            int za = std::max(0, -MARGIN * CELL - oz * D), zb = std::min(D, D + MARGIN * CELL - oz * D);
            if (xa >= xb || za >= zb) continue;
            const bool center = ox == 0 && oz == 0;
            for (int sy = 0; sy < SECTIONS; sy++) {
                const auto& rle = (*col)[sy];
                if (!rle) continue;
                const int y0 = sy * D;
                auto addVoxel = [&](int x, int y, int z, uint16_t id) {
                    // offset first so the division never sees a negative (it rounds toward zero)
                    int rx = (ox * D + x + MARGIN * CELL) / CELL, rz = (oz * D + z + MARGIN * CELL) / CELL, ry = (y0 + y) / CELL;
                    size_t c = ci(rx, ry, rz);
                    uint8_t p = id < lt.pass.size() ? lt.pass[id] : 15;
                    if (p >= 15) opq[c]++;
                    else passv[c] = std::max(passv[c], p);
                    if (id < lt.leaf.size() && lt.leaf[id] && leafv[c] < 255) leafv[c]++;
                    if (id < lt.filter.size() && lt.filter[id] != CLEAR) {
                        if (!anyFilter) { filt.assign(N, CLEAR); anyFilter = true; }
                        filt[c] = lt.filter[id];         // (a pane is one voxel thick: once per cell)
                    }
                    uint16_t g = id < lt.glow.size() ? lt.glow[id] : 0;
                    if (g) {
                        uint16_t& e = glowv[c];
                        e = (uint16_t)((std::max(e >> 8, g >> 8) << 8) | (std::max((e >> 4) & 15, (g >> 4) & 15) << 4) |
                                       std::max(e & 15, g & 15));
                    }
                    topCell = std::max(topCell, ry);
                    if (center && !(id < lt.skipTop.size() && lt.skipTop[id])) {
                        int s = (z / 4) * ColumnLight::SUM + x / 4;
                        if (y0 + y + 1 > out.topY[s]) { out.topY[s] = (uint16_t)(y0 + y + 1); out.topId[s] = id; }
                    }
                };
                if (rle->types.size() == 1) {
                    uint16_t id = rle->types[0];
                    if (id == BLOCK_AIR) continue;
                    // a whole section of one block: fill its cells directly
                    uint8_t p = id < lt.pass.size() ? lt.pass[id] : 15;
                    for (int y = 0; y < D; y += CELL)
                    for (int x = xa; x < xb; x += CELL)
                    for (int z = za; z < zb; z += CELL) {
                        size_t c = ci((ox * D + x + MARGIN * CELL) / CELL, (y0 + y) / CELL, (oz * D + z + MARGIN * CELL) / CELL);
                        if (p >= 15) opq[c] = 8; else passv[c] = std::max(passv[c], p);
                        if (id < lt.leaf.size() && lt.leaf[id]) leafv[c] = 8;
                        if (id < lt.filter.size() && lt.filter[id] != CLEAR) {
                            if (!anyFilter) { filt.assign(N, CLEAR); anyFilter = true; }
                            filt[c] = lt.filter[id];
                        }
                    }
                    topCell = std::max(topCell, (y0 + D) / CELL - 1);
                    if (center)
                        for (auto& t : out.topY) t = (uint16_t)std::max<int>(t, y0 + D);
                    if (center) for (size_t s = 0; s < out.topId.size(); s++) if (out.topY[s] == y0 + D) out.topId[s] = id;
                    continue;
                }
                uint32_t start = 0;
                for (size_t r = 0; r < rle->ends.size(); r++) {
                    uint32_t end = rle->ends[r];
                    uint16_t id = rle->types[r];
                    if (id != BLOCK_AIR) {
                        for (uint32_t i = start; i < end;) {
                            int z = (int)(i % D), x = (int)((i / D) % D), y = (int)(i / (D * D));
                            uint32_t rowEnd = std::min(end, i + (uint32_t)(D - z));
                            if (x >= xa && x < xb) {
                                int z1 = z + (int)(rowEnd - i);
                                for (int zz = std::max(z, za); zz < std::min(z1, zb); zz++) addVoxel(x, y, zz, id);
                            }
                            i = rowEnd;
                        }
                    }
                    start = end;
                }
            }
        }
        topCell = std::min(Rb - 1, topCell + 2);

        // a cell's final pass: blocks if most voxels block
        for (size_t c = 0; c < N; c++) passv[c] = opq[c] >= 5 ? 15 : passv[c];

        // ── sky: straight down, then sideways ─────────────
        // Straight down, leaves let the sky through: they are
        // counted for the canopy instead (shaded green, see canopy)
        L.assign(N, 0);
        std::vector<int> q;
        q.reserve(1 << 16);
        out.canopy.clear();
        bool anyLeaf = false;
        std::vector<uint16_t> canopy((size_t)TEX * TEX * 3, 0);
        if (anyFilter) T.assign(N, CLEAR);
        for (int x = 0; x < RX; x++)
        for (int z = 0; z < RX; z++) {
            int s = 15, gap = 0;
            uint16_t tint = CLEAR;          // the glass the sky has come down through
            int tx = x - (MARGIN - 1), tz = z - (MARGIN - 1);
            bool record = tx >= 0 && tx < TEX && tz >= 0 && tz < TEX;
            uint16_t* cn = record ? &canopy[((size_t)tz * TEX + tx) * 3] : nullptr;
            for (int y = Rb - 1; y >= 0; y--) {
                size_t c = ci(x, y, z);
                if (y <= topCell) {
                    int p = passv[c];
                    if (p < 15 && leafv[c] >= 2 && s > 0) {
                        p = 0;
                        if (cn) {
                            if (cn[0] == 0) cn[2] = (uint16_t)y;
                            cn[0]++; cn[1] = (uint16_t)y;
                            anyLeaf = true;
                        }
                    }
                    s = p >= 15 ? 0 : std::max(0, s - p);
                    gap = passv[c] ? 0 : gap + 1;
                    if (lt.skyGap && gap >= lt.skyGap) { s = 15; tint = CLEAR; }       // (far under whatever that was)
                    if (anyFilter && filt[c] != CLEAR) tint = through(tint, filt[c]);
                }
                L[c] = (uint16_t)s;
                if (anyFilter) T[c] = tint;
                if (s == 0 && y < topCell && !lt.skyGap) {
                    // rest of the column below stays dark (already 0)
                    break;
                }
            }
        }
        // seeds: lit cells next to a darker open cell
        static const int N6[6][3] = {{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{0,1,0},{0,-1,0}};
        for (int y = 0; y <= topCell; y++)
        for (int x = 0; x < RX; x++)
        for (int z = 0; z < RX; z++) {
            size_t c = ci(x, y, z);
            int s = L[c] & 15;
            if (s < 2) continue;
            for (auto& o : N6) {
                int nx = x + o[0], ny = y + o[1], nz = z + o[2];
                if (nx < 0 || nz < 0 || nx >= RX || nz >= RX || ny < 0 || ny >= Rb) continue;
                size_t n = ci(nx, ny, nz);
                if (passv[n] < 15 && (L[n] & 15) < s - 1) { q.push_back((int)c); break; }
            }
        }
        if (anyLeaf) out.canopy.swap(canopy);
        spread(Rb, q, passv, L, [](uint16_t v) { return (int)(v & 15); },
               [](uint16_t v, int s) { return (uint16_t)((v & ~15) | s); }, ci,
               anyFilter ? &filt : nullptr, anyFilter ? &T : nullptr);

        // ── glowing blocks: each colour floods out ────────
        q.clear();
        for (int y = 0; y <= topCell; y++)
        for (int x = 0; x < RX; x++)
        for (int z = 0; z < RX; z++) {
            size_t c = ci(x, y, z);
            uint16_t g = glowv[c];
            if (!g) continue;
            L[c] = (uint16_t)((L[c] & 15) | ((g >> 8) << 12) | (((g >> 4) & 15) << 8) | ((g & 15) << 4));
            q.push_back((int)c);
            if (x >= MARGIN && x < MARGIN + SC && z >= MARGIN && z < MARGIN + SC)
                out.emitters.push_back({ cx * D + (x - MARGIN) * CELL + 1, y * CELL + 1, cz * D + (z - MARGIN) * CELL + 1,
                                         (uint8_t)(g >> 8), (uint8_t)((g >> 4) & 15), (uint8_t)(g & 15) });
        }
        spreadRGB(Rb, q, passv, L, ci, anyFilter ? &filt : nullptr);

        // ── out: one texture's worth per section ──────────
        for (int sy = 0; sy < SECTIONS; sy++) {
            SectionLight& sl = out.sections[(size_t)sy];
            int cy0 = sy * SC - 1;
            auto get = [&](int x, int y, int z) -> uint16_t {
                if (y >= Rb) return pack(15, 0, 0, 0);
                if (y < 0) return 0;
                return L[ci(x, y, z)];
            };
            uint16_t first = get(MARGIN - 1, cy0, MARGIN - 1);
            bool same = true;
            if (cy0 > topCell + 1) same = first == pack(15, 0, 0, 0);
            else {
                for (int y = 0; y < TEX && same; y++)
                for (int x = 0; x < TEX && same; x++)
                for (int z = 0; z < TEX; z++)
                    if (get(MARGIN - 1 + x, cy0 + y, MARGIN - 1 + z) != first) { same = false; break; }
            }
            sl.uniform = same;
            sl.value = first;
            sl.tint.clear();
            if (anyFilter && cy0 <= topCell + 1) {
                // the sky's colour through glass, where any of it is tinted
                bool tinted = false;
                auto tAt = [&](int x, int y, int z) -> uint16_t {
                    if (y < 0 || y >= Rb) return CLEAR;
                    return T[ci(x, y, z)];
                };
                for (int y = 0; y < TEX && !tinted; y++)
                for (int x = 0; x < TEX && !tinted; x++)
                for (int z = 0; z < TEX; z++)
                    if (tAt(MARGIN - 1 + x, cy0 + y, MARGIN - 1 + z) != CLEAR) { tinted = true; break; }
                if (tinted) {
                    sl.tint.resize((size_t)TEX * TEX * TEX);
                    for (int z = 0; z < TEX; z++)
                    for (int y = 0; y < TEX; y++)
                    for (int x = 0; x < TEX; x++)
                        sl.tint[SectionLight::at(x, y, z)] = tAt(MARGIN - 1 + x, cy0 + y, MARGIN - 1 + z);
                }
            }
            if (same) { sl.cells.clear(); sl.cells.shrink_to_fit(); continue; }
            sl.cells.resize((size_t)TEX * TEX * TEX);
            for (int z = 0; z < TEX; z++)
            for (int y = 0; y < TEX; y++)
            for (int x = 0; x < TEX; x++)
                sl.cells[SectionLight::at(x, y, z)] = get(MARGIN - 1 + x, cy0 + y, MARGIN - 1 + z);
        }
    }
