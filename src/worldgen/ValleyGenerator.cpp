// ValleyGenerator.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "ValleyGenerator.h"

ValleyGenerator::ValleyGenerator(uint64_t seed, int sizeChunks, int style, bool flushBanks) : TerrainGenerator((int)(seed % 1000000)), size(sizeChunks), fine((uint32_t)(seed * 2654435761u + 99u)) {
        lipUp = flushBanks ? 0.0f : 1.0f;
        valley::Params P;
        P.seed = (uint32_t)(seed % 1000000007ull) + 1u;
        valley::applyStyle(P, style);
        canyon = style == valley::STYLE_CANYON;
        P.tiers = TIERS;
        V = (float)size * VOXEL_DIM / valley::Chart::G;
        P.yScale = (float)YS; P.cellVox = V;     // (the chart settles its water for this scale)
        P.riverCut = RIVER_WIDTH; P.streamCut = STREAM_WIDTH;
        chart = valley::build(P);
        lakeF.assign(chart.lake.begin(), chart.lake.end());
        {   // softened (twice over its neighbours): a mask blended between samples has a
            // staircase edge; softened, the shore curves (columns add a wobble: lakeAt)
            const int G = valley::Chart::G;
            for (int pass = 0; pass < 2; pass++) {
                std::vector<float> b(lakeF.size());
                for (int z = 0; z < G; z++) for (int x = 0; x < G; x++) {
                    float sum = 0.0f;
                    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++)
                        sum += lakeF[(size_t)(std::clamp(z + dz, 0, G - 1) * G + std::clamp(x + dx, 0, G - 1))] * ((dx == 0 ? 2.0f : 1.0f) * (dz == 0 ? 2.0f : 1.0f));
                    b[(size_t)(z * G + x)] = sum / 16.0f;
                }
                lakeF.swap(b);
            }
        }
        lakeY = waterTop(chart.lakeLevel);       // (every water top by the same rule: waterTop)
        pondFields();
        lakeDistance();
        indexWater();
        landmarkScale = 0.0f;                    // (the valley's own landmarks come later)
        hasGate = findGate(gateAt, gateAxis);    // (worked out once: trees keep clear of it)
        findSites();
    }

auto ValleyGenerator::plan(const ShapeOf& shapeOf) -> void {
        planList.assign(siteList.size(), Planned());
        for (size_t i = 0; i < siteList.size(); i++) {
            const auto [type, shape] = shapeOf ? shapeOf(siteList[i]) : std::pair<uint16_t, const VoxelVolume*>(0, nullptr);
            Planned& p = planList[i];
            p.type = type; p.shape = shape;
            p.origin = siteList[i].at;                       // (at.y: the highest ground under it: the pad)
            p.r = shape ? std::max(shape->size.x, shape->size.z) / 2 + 2 : 5;
        }
        planTrails();
        planned = true;
    }

auto ValleyGenerator::trailAt(float wx, float wz, float& y) const -> float {
        float best = 1e9f; y = 0.0f;
        const int bx = (int)std::floor(wx / BUCKET), bz = (int)std::floor(wz / BUCKET);
        auto it = trailBuckets.find(key(bx, bz));
        if (it == trailBuckets.end()) return best;
        const glm::vec2 p(wx, wz);
        for (int si : it->second) {
            const TrailSeg& s = trailSegs[(size_t)si];
            const glm::vec2 ab = s.b - s.a;
            const float L2 = glm::dot(ab, ab);
            const float t = L2 > 0 ? std::clamp(glm::dot(p - s.a, ab) / L2, 0.0f, 1.0f) : 0.0f;
            const float d = glm::length(s.a + ab * t - p);
            if (d < best) { best = d; y = s.ya + (s.yb - s.ya) * t; }
        }
        return best;
    }

auto ValleyGenerator::nearestWater(float wx, float wz) const -> WaterHit {
        // Per line (the river, each stream), its nearest stretch by distance from its middle:
        // within one line that's the stretch beside you (its width varies: by distance past
        // its edge a wider stretch further along could win, and the level would jump).
        // Between lines, the one whose edge is nearest (a wide river over a narrow stream)
        constexpr int MAXL = 16;
        WaterHit per[MAXL];
        bool nearStep = false;
        float lip = -1e9f;
        const int bx = (int)std::floor(wx / BUCKET), bz = (int)std::floor(wz / BUCKET);
        auto it = buckets.find(key(bx, bz));
        if (it == buckets.end()) return WaterHit();
        const glm::vec2 p(wx, wz);
        for (int si : it->second) {
            const Seg& s = segs[(size_t)si];
            const glm::vec2 ab = s.b - s.a;
            const float L2 = glm::dot(ab, ab);
            float t = L2 > 0 ? glm::dot(p - s.a, ab) / L2 : 0.0f;
            t = std::clamp(t, 0.0f, 1.0f);
            const float d = glm::length(s.a + ab * t - p);
            const float w = s.wa + (s.wb - s.wa) * t;
            const float lv = s.step ? (t < valley::Line::STEP_AT ? s.la : s.lb) : s.la + (s.lb - s.la) * t;
            if (d - w < 8.0f) lip = std::max(lip, s.step ? s.la : lv);
            // by a step: near where it drops, across the whole width (whichever segment is nearest)
            if (s.step && (s.la - s.lb) * YS >= 2.0f && glm::length(p - (s.a + ab * valley::Line::STEP_AT)) < std::max(s.wa, s.wb) + 4.0f) nearStep = true;
            WaterHit& h = per[std::min(s.line, MAXL - 1)];
            if (d < h.d) {
                h.d = d; h.w = w; h.level = lv; h.trib = s.trib;
                h.dir = L2 > 0 ? ab / std::sqrt(L2) : glm::vec2(0); h.t = s.ta + (s.tb - s.ta) * t;
            }
        }
        // inside the river's own water the river decides (a stream joining it, even halfway
        // down a cascade, is the river's water there); else the line whose edge is nearest
        WaterHit best;
        if (per[0].d < per[0].w) best = per[0];
        else for (const WaterHit& h : per) if (h.d < 1e8f && h.d - h.w < best.d - best.w) best = h;
        best.lip = lip;
        best.atStep = nearStep;
        best.rd = per[0].d; best.rw = per[0].w; best.rlevel = per[0].level; best.rt = per[0].t;
        // in a plunge pool: the water below the fall, out to the pool's rim
        float pd;
        if (const Pool* pl = poolAt(wx, wz, pd)) {
            if (best.d < 1e8f) {
                // its rim is the water's edge (inside it, whatever the line's width here; and
                // round it, the banks are measured from its rim, so they hold it)
                best.w = std::max(best.w, best.d + (pl->r - pd));
                if (pd < pl->r) { best.level = std::min(best.level, pl->level); best.pool = 1.0f - pd / pl->r; }
            }
        }
        return best;
    }

auto ValleyGenerator::smoothSlope(float cx, float cz) const -> float {
        float sum = 0.0f;
        for (const glm::vec2 o : { glm::vec2(-0.6f, -0.6f), glm::vec2(0.6f, -0.6f), glm::vec2(-0.6f, 0.6f), glm::vec2(0.6f, 0.6f), glm::vec2(0.0f) }) {
            const float x = cx + o.x, z = cz + o.y;
            const float gx = (chart.at(chart.H, x + 1, z) - chart.at(chart.H, x - 1, z)) * YS / (2 * V);
            const float gz = (chart.at(chart.H, x, z + 1) - chart.at(chart.H, x, z - 1)) * YS / (2 * V);
            sum += std::sqrt(gx * gx + gz * gz);
        }
        return sum / 5.0f;
    }

auto ValleyGenerator::pondAt(int wx, int wz) const -> PondHit {
        PondHit ph;
        if (chart.ponds.empty()) return ph;
        const float cx = (wx + 0.5f) / V, cz = (wz + 0.5f) / V;
        float k = chart.at(pondF, cx, cz);
        if (k <= 0.0f) return ph;
        const int G = valley::Chart::G, sx = (int)cx, sz = (int)cz;
        for (int r = 0; r <= 3 && ph.id < 0; r++)
            for (int dz = -r; dz <= r && ph.id < 0; dz++) for (int dx = -r; dx <= r; dx++) {
                const int x = std::clamp(sx + dx, 0, G - 1), z = std::clamp(sz + dz, 0, G - 1);
                if (chart.pond[(size_t)(z * G + x)] >= 0) { ph.id = chart.pond[(size_t)(z * G + x)]; break; }
            }
        if (ph.id < 0) return ph;
        if (k < 1.0f) k = std::clamp(k + fine.fbm(wx / 30.0f - 7.1f, wz / 30.0f + 3.9f, 3) * 1.1f * k * (1.0f - k), 0.0f, 1.0f);
        ph.k = k; ph.top = waterTop(chart.ponds[(size_t)ph.id].level);
        return ph;
    }

auto ValleyGenerator::waterGap(int wx, int wz, float lk, const WaterHit& w) const -> float {
        float dw = 1e9f;
        if (w.d < 1e8f) dw = w.d - w.w;
        if (lk > 0.02f) dw = 0.0f;
        else dw = std::min(dw, std::max(0.0f, chart.at(lakeD, (wx + 0.5f) / V, (wz + 0.5f) / V) - 0.5f) * V);
        if (!chart.ponds.empty()) dw = std::min(dw, std::max(0.0f, chart.at(pondD, (wx + 0.5f) / V, (wz + 0.5f) / V) - 1.0f) * V);
        return dw;
    }

auto ValleyGenerator::erosionAt(int wx, int wz, float yBase, float h, float gx, float gz, float dw) const -> float {
        if (!erosionOn) return 0.0f;
        const float mount = valley::smooth(0.35f, 0.75f, h);
        // (a clean floor by the water down in the valley; in the mountains the gullies run
        // nearly to the bank)
        const float atten = valley::smooth(6.0f, 70.0f - 50.0f * mount, dw);
        if (atten <= 0.0f) return 0.0f;
        float ft = std::clamp((h - 0.5f) / 0.3f, -1.0f, 1.0f);
        ft = std::min(ft, -1.0f + 2.0f * valley::smooth(0.0f, 140.0f, dw));
        const erosion::Result r = erosion::filter(glm::vec2((float)wx, (float)wz) / ERO_UNIT, glm::vec3(yBase / ERO_UNIT, gx, gz), ft, eroParams);
        return (r.delta.x - ft * r.magnitude) * ERO_UNIT * (0.45f + 0.75f * mount) * atten;
    }

auto ValleyGenerator::terraceAt(int wx, int wz, float y, float h, float slope, float dw, float& share, bool& riser) const -> float {
        share = 0.0f; riser = false;
        if (!canyon) return 0.0f;
        const float mount = valley::smooth(0.28f, 0.6f, h), steep = valley::smooth(0.2f, 0.8f, slope);
        share = std::max(0.9f * mount, steep) * valley::smooth(8.0f, 60.0f, dw);
        if (share <= 0.0f) return 0.0f;
        const float off = 7.0f * fine.fbm(wx / 260.0f + 5.5f, wz / 260.0f - 2.5f, 2);
        const float yy = (y + off) / TERRACE, k = std::floor(yy), f = yy - k;
        const float stepped = (k + valley::smooth(0.55f, 1.0f, f)) * TERRACE - off;
        riser = f > 0.58f && f < 0.97f && slope * 3.0f * share > 0.9f;
        return (stepped - y) * share;
    }

auto ValleyGenerator::nearStep(float wx, float wz) const -> bool {
        const int bx = (int)std::floor(wx / BUCKET), bz = (int)std::floor(wz / BUCKET);
        auto it = buckets.find(key(bx, bz));
        if (it == buckets.end()) return false;
        const glm::vec2 p(wx, wz);
        for (int si : it->second) {
            const Seg& s = segs[(size_t)si];
            if (s.step && glm::length(p - (s.a + (s.b - s.a) * valley::Line::STEP_AT)) < std::max(s.wa, s.wb) + 4.0f) return true;
        }
        return false;
    }

auto ValleyGenerator::column(int wx, int wz) const -> TerrainColumn {
        TerrainColumn c;
        c.subDepth = DIRT_DEPTH;
        const float cx = (wx + 0.5f) / V, cz = (wz + 0.5f) / V;
        const float h = chart.at(chart.H, cx, cz);
        const int si = std::clamp((int)cz, 0, valley::Chart::G - 1) * valley::Chart::G + std::clamp((int)cx, 0, valley::Chart::G - 1);
        const int biome = chart.biomeAt(si);
        // the land, with fine detail: a little on the floor, a lot on the mountains
        const float mount = valley::smooth(0.35f, 0.75f, h);
        float y = (float)Y0 + h * YS
                + fine.fbm(wx / 48.0f, wz / 48.0f, 3) * (2.0f + 10.0f * mount)
                + (fine.ridged(wx / 90.0f, wz / 90.0f, 3) - 0.5f) * 30.0f * mount;
        // slope (voxels up per voxel across), from the chart
        const float gx = (chart.at(chart.H, cx + 1, cz) - chart.at(chart.H, cx - 1, cz)) * YS / (2 * V);
        const float gz = (chart.at(chart.H, cx, cz + 1) - chart.at(chart.H, cx, cz - 1)) * YS / (2 * V);
        const float slope = std::sqrt(gx * gx + gz * gz);
        const float lk = lakeAt(wx, wz);
        const WaterHit w = lk <= 0.5f ? nearestWater((float)wx + 0.5f, (float)wz + 0.5f) : WaterHit();
        // the erosion filter: gullies and ridges between the chart's scale and the fine noise
        const float dw = waterGap(wx, wz, lk, w);
        y += erosionAt(wx, wz, y, h, gx, gz, dw);
        // canyon country: the land stepped into beds
        float terr = 0.0f; bool riser = false;
        y += terraceAt(wx, wz, y, h, slope, dw, terr, riser);
        float ground = y;
        c.top = BLOCK_GRASS; c.sub = BLOCK_DIRT; c.deep = BLOCK_STONE;
        // planned: the sites' pads and the trails, graded into the land (before the
        // water's cuts and lifts, which come after and win)
        bool onTrail = false, onPad = false;
        if (planned) {
            for (const Planned& p : planList) {
                const float d = glm::length(glm::vec2((float)(wx - p.origin.x), (float)(wz - p.origin.z)));
                if (d > (float)p.r + 30.0f) continue;
                const float allow = std::max(0.0f, d - (float)p.r) * 1.0f;   // (banks a voxel a voxel out from the pad)
                ground = (float)p.origin.y + std::clamp(ground - (float)p.origin.y, -allow, allow);
                onPad = onPad || d <= (float)p.r;
            }
            float ty = 0.0f;
            const float td = trailAt((float)wx + 0.5f, (float)wz + 0.5f, ty);
            if (td < TRAIL_REACH) {
                const float allow = std::max(0.0f, td - TRAIL_HALF) * 1.0f;
                ground = ty + std::clamp(ground - ty, -allow, allow);
                onTrail = td < TRAIL_HALF;
            }
        }
        bool wet = false, shore = false, bank = false, stepLip = false, inPool = false;
        float gorge = 0.0f;
        bool gorgeWall = false;
        bool gorgeLift = false;   // (canyon country: raised as a gorge's side)
        // the lake
        if (lk > 0.5f) {
            ground = std::min(ground, (float)lakeY - (2.0f + (lk - 0.5f) * 2.0f * 14.0f));
            c.waterLevel = lakeY; wet = true;
        } else if (lk > 0.2f) {
            ground = std::min(ground, (float)lakeY + (0.5f - lk) * 40.0f);
            shore = true;
        }
        // a pond (still water of its own: no river comes near one)
        const PondHit ph = pondAt(wx, wz);
        if (ph.id >= 0) {
            if (ph.k > 0.5f) {
                ground = std::min(ground, (float)ph.top - 1.0f - (1.5f + (ph.k - 0.5f) * 2.0f * 7.0f));
                c.waterLevel = ph.top; wet = true;
            } else if (ph.k > 0.2f) {
                ground = std::min(ground, (float)ph.top + (0.5f - ph.k) * 30.0f);
                shore = true;
            }
        }
        // rivers, cut in exactly (not in the lake's water, nor a pond's: theirs)
        if (lk <= 0.5f && !(ph.id >= 0 && ph.k > 0.5f)) {
            if (w.d < 1e8f) {
                const float L = (float)Y0 + w.level * YS;
                stepLip = w.atStep;
                if (w.d < w.w) {
                    float depth = (w.trib ? 1.0f : 1.5f) + (w.trib ? 1.0f : 3.0f) * (1.0f - w.d / w.w);
                    if (w.pool > 0.0f) {                       // (a plunge pool: a bowl under the fall)
                        float pd; const Pool* pl = poolAt((float)wx + 0.5f, (float)wz + 0.5f, pd);
                        if (pl) depth = std::max(depth, 1.5f + pl->depth * std::sqrt(w.pool));
                        inPool = true;
                    }
                    ground = std::min(ground, L - depth);
                    c.waterLevel = waterTop(w.level); wet = true;
                } else {
                    const float out = w.d - w.w;
                    // a gorge: the banks stand up as rock where the river cuts down through a step
                    gorge = w.trib ? 0.0f : gorgeAt(w.t, wx, wz);
                    // the banks rise at least as steeply as the land round them: a gentle bank on
                    // the valley floor, a V-shaped ravine on a mountainside (not a cone cut out of
                    // the mountain for a hundred voxels round the stream)
                    const float rise = std::max(0.45f, smoothSlope(cx, cz) * 1.1f + 0.2f);
                    // (steepening smoothly towards the edge of its reach, so it stops cutting
                    // before it gets there: no seam, and no wall where it ends)
                    const float far = std::max(0.0f, out - (REACH - 50.0f));
                    const float bankY = L + 0.5f + out * (rise + 2.4f * gorge) + out * out * 0.004f + far * far * 0.06f;
                    gorgeWall = gorge > 0.25f && out < 3.0f + 16.0f * gorge && std::min(ground, bankY) - L > 2.0f + out * 1.1f;
                    if (bankY < ground) ground = bankY;
                    // a bank is never below its water (no wall of water): a lip flush with the top of
                    // the highest water near, and where the land is lower than that, the
                    // bank slopes down to it (the chart lets water stand at most a few
                    // voxels over the land, so this is a low levee, never a dam)
                    // (it falls away from the shoulder as steeply as the land: on a mountainside a
                    // stream running across the slope gets a narrow shoulder on its downhill side,
                    // not a ramp filling the slope out to the edge of its reach)
                    // (flush with the water's top, 2026-12-03: no brown strip; a quarter voxel's
                    // slack, as the level read here can be a hair under the next column's)
                    const float bankTop = lipUp > 0.0f ? (float)waterTop(std::max(w.level, w.lip)) + lipUp
                                                       : (float)waterTop(std::max(w.level, w.lip) + 0.25f / YS);
                    ground = std::max(ground, bankTop - std::max(0.0f, out - 3.0f) * std::max(0.9f, rise));   // (a narrow bank, not a plane)
                    if (out < 3.0f) bank = true;
                }
            }
        }
        // round the lake the ground never dips below its water (no wall of water at the shore),
        // and land lower than the lake rises to it gently, over about SHORE_RAMP voxels, instead
        // of standing a one-voxel lip on a cliff (a dike) (2026-11-30, Claude). After the
        // rivers' cuts, on dry ground only: every cut first, then every lift that holds water
        // in (raising dry ground never stands water beside lower air) (2026-12-01, Claude)
        if (!wet && ph.id >= 0 && ph.k > 0.02f) ground = std::max(ground, (float)ph.top + lipUp);   // (a pond's lip: flush with its water)
        if (!wet && lk <= 0.5f) {
            if (lk > 0.02f) ground = std::max(ground, (float)lakeY + lipUp);
            else {
                const float dv = std::max(0.0f, chart.at(lakeD, cx, cz) - 0.5f) * V;   // voxels from the shore
                const float lift = (float)lakeY + lipUp - ground;
                if (dv < SHORE_RAMP && lift > 0) {
                    const float g = 1.0f - valley::smooth(0.0f, 1.0f, dv / SHORE_RAMP);   // 1 at the shore .. 0 at the ramp's end
                    ground += lift * g;
                }
            }
        }
        // canyon country: here and there the river runs in a gorge, the land beside it
        // standing up as rock walls a dozen voxels over its water, flat-topped back from it
        // and easing down to the land round about (a lift, on dry ground only: after every
        // cut; not on a trail or a site's pad, which keep their grading: a trail comes
        // down to its ford through a notch). The streams joining it there run in slots
        if (canyon && !wet && !onTrail && !onPad && lk <= 0.02f && ph.id < 0 && w.rd < 1e8f) {
            const float o = w.rd - w.rw;
            const float gs = o >= 0.0f ? canyonGorgeAt(w.rt) : 0.0f;
            if (gs > 0.0f && o < GORGE_FADE) {
                const float hg = 9.0f + 5.0f * (0.5f + 0.5f * fine.n2(wx / 90.0f + 3.3f, wz / 90.0f - 6.1f));
                const float target = (float)Y0 + w.rlevel * YS + 1.0f + std::min(hg, 1.0f + o * 4.0f);
                const float k = gs * (1.0f - valley::smooth(GORGE_TOP, GORGE_FADE, o));
                if (target > ground) {
                    ground += (target - ground) * k;
                    gorgeLift = k > 0.3f;
                    if (o < hg / 4.0f + 1.5f && k > 0.5f) gorgeWall = true;
                }
            }
        }
        c.ground = (int)std::floor(ground);
        if (wet && c.waterLevel <= c.ground) c.waterLevel = c.ground + 1;
        // top blocks by biome, slope and height
        c.eco = ecoOf(biome);
        if (canyon && (biome == valley::MEADOW || biome == valley::SCRUB || biome == valley::HEATH)) c.eco = island::CanyonMesa;   // (its bushes and rocks)
        switch (biome) {
        case valley::PEAK:  c.top = BLOCK_SNOW; c.sub = BLOCK_STONE; c.subDepth = 2; break;
        case valley::CRAG:  c.top = fine.n2(wx / 9.0f, wz / 9.0f) > 0.2f ? BLOCK_GRAVEL : BLOCK_STONE; c.sub = BLOCK_STONE; c.subDepth = 3; break;
        case valley::FEN:   if (fine.n2(wx / 14.0f, wz / 14.0f) > 0.15f) c.top = BLOCK_MUD; break;
        default: break;
        }
        // bare rock where it's steep: grey stone, mossy in the woods' shade, lichen up high
        // (the Northeast's worn granite more than one bare grey)
        const float rn = fine.n2(wx / 6.0f + 3.3f, wz / 6.0f - 1.7f);
        auto rock = [&]() -> uint16_t {
            if (biome == valley::PINE || biome == valley::OLDWOOD || biome == valley::BIRCH) return rn > 0.15f ? rockMoss() : BLOCK_STONE;
            if (biome == valley::HEATH || biome == valley::CRAG) return rn > 0.25f ? rockLichen() : BLOCK_STONE;
            return rn > 0.45f ? rockLichen() : BLOCK_STONE;
        };
        if (canyon) {   // canyon country: drier, open ground, the beds showing in its walls
            if (biome == valley::MEADOW || biome == valley::SCRUB || biome == valley::HEATH) {
                const float dry = fine.n2(wx / 11.0f + 7.1f, wz / 11.0f - 3.9f);
                const float crop = fine.fbm(wx / 26.0f - 4.4f, wz / 26.0f + 9.2f, 2);   // (bedrock showing through)
                static const uint16_t redSand = [] { uint16_t id = gRegistry.getIDByName("red_sand"); return id ? id : BLOCK_DIRT; }();
                if (crop > 0.42f && dw > 6.0f) { c.top = strataBlock(c.ground - 1, h < 0.3f ? 1 : 2); c.subDepth = 1; }
                else if (dry > 0.3f) c.top = BLOCK_DIRT;
                else if (dry < -0.5f) c.top = BLOCK_GRAVEL;
                else if (dry < -0.3f && h < 0.32f && dw > 6.0f) c.top = redSand;
            }
            if (terr > 0.3f || gorgeLift) {
                c.strata = (uint8_t)(h + 0.06f * fine.n2(wx / 140.0f, wz / 140.0f) < 0.3f ? 1 : 2);   // red beds low, limestone above
                c.strataOff = (int8_t)std::lround(5.0f * fine.n2(wx / 200.0f - 1.3f, wz / 200.0f + 8.2f));
            }
        }
        auto bedRock = [&]() -> uint16_t { return c.strata ? strataBlock(c.ground - 1 + c.strataOff, c.strata) : rock(); };
        if (canyon && riser && c.top != BLOCK_SNOW) { c.top = bedRock(); c.subDepth = 2; }
        if (slope > 1.4f) { c.top = bedRock(); c.sub = BLOCK_STONE; c.subDepth = 2; }
        else if (slope > 1.0f && c.top == BLOCK_GRASS) { c.top = fine.n2(wx / 7.0f, wz / 7.0f) > 0.0f ? bedRock() : BLOCK_GRAVEL; }
        if (c.ground > yOf(0.86f) + (int)(fine.n2(wx / 30.0f, wz / 30.0f) * 20) && slope < 1.3f) c.top = BLOCK_SNOW;
        if (wet) { c.top = c.waterLevel - c.ground > 3 ? BLOCK_GRAVEL : BLOCK_SAND; c.sub = BLOCK_GRAVEL; c.subDepth = 2; }
        else if (shore) { c.top = lk > 0.35f ? BLOCK_SAND : (fine.n2(wx / 6.0f, wz / 6.0f) > 0.3f ? BLOCK_GRAVEL : c.top); }
        else if (bank && c.top == BLOCK_GRASS) { c.top = fine.n2(wx / 5.0f, wz / 5.0f) > 0.25f ? BLOCK_GRAVEL : BLOCK_GRASS; }
        if (wet || shore || (bank && !gorgeLift) || onTrail || onPad || inPool) c.strata = 0;   // (soil and gravel by the water and underfoot)
        if (!wet && gorgeWall) { c.top = bedRock(); c.sub = BLOCK_STONE; c.subDepth = 1; }   // a gorge's walls
        if (!wet && (onTrail || onPad)) {   // a trail's packed dirt (gravel in it), a site's trodden pad
            c.top = fine.n2(wx / 3.0f, wz / 3.0f) > 0.35f ? BLOCK_GRAVEL : BLOCK_DIRT; c.sub = BLOCK_DIRT; c.subDepth = DIRT_DEPTH;
        }
        if (stepLip) { c.top = wet ? BLOCK_STONE : rock(); c.sub = BLOCK_STONE; c.subDepth = 2; }   // a step's rock lip
        {   // a plunge pool's rock: its bed, and its rim; a trail passing a big fall runs on rock (the ledge path)
            float pd;
            if (const Pool* pl = poolAt((float)wx + 0.5f, (float)wz + 0.5f, pd)) {
                if (inPool) { c.top = fine.n2(wx / 4.0f, wz / 4.0f) > 0.2f ? BLOCK_STONE : BLOCK_GRAVEL; c.sub = BLOCK_STONE; c.subDepth = 2; }
                else if (!wet && pd < pl->r + 5.0f + fine.n2(wx / 5.0f, wz / 5.0f) * 2.0f) { c.top = rock(); c.sub = BLOCK_STONE; c.subDepth = 2; }
                else if (!wet && onTrail && pl->drop >= LEDGE_DROP && pd < pl->r + 40.0f) { c.top = rock(); c.sub = BLOCK_STONE; c.subDepth = 2; }
            }
        }
        return c;
    }

auto ValleyGenerator::spawnSpot() const -> glm::vec3 {
        const valley::Line& r = chart.river;
        const size_t k = startIndex();
        const glm::vec2 a = r.pts[k > 2 ? k - 2 : 0], b = r.pts[std::min(r.pts.size() - 1, k + 2)];
        glm::vec2 dir = b - a; dir = glm::length(dir) > 0 ? glm::normalize(dir) : glm::vec2(0, 1);
        const glm::vec2 side(-dir.y, dir.x);
        const float off = r.width[k] * RIVER_WIDTH + 1.2f;   // (in samples: just past the water as it's cut)
        glm::vec2 best = r.pts[k] + side * off;
        for (float s : { 1.0f, -1.0f }) {
            const glm::vec2 q = r.pts[k] + side * off * s;
            if (chart.at(chart.H, q.x, q.y) < chart.at(chart.H, best.x, best.y)) best = q;
        }
        return glm::vec3(best.x * V, 0, best.y * V);
    }

auto ValleyGenerator::startIndex() const -> size_t {
        const valley::Line& r = chart.river;
        const int G = valley::Chart::G;
        size_t k = r.pts.size() - 1;
        for (size_t j = 0; j < r.pts.size(); j++) {           // (the first point at the basin's water)
            bool at = false;
            for (int dz = -2; dz <= 2 && !at; dz++) for (int dx = -2; dx <= 2; dx++) {
                const int x = std::clamp((int)r.pts[j].x + dx, 0, G - 1), z = std::clamp((int)r.pts[j].y + dz, 0, G - 1);
                if (chart.pond[(size_t)(z * G + x)] == 0) { at = true; break; }
            }
            if (at) { k = j; break; }
        }
        const float want = r.arc[k] - 50.0f / V;
        while (k > 0 && r.arc[k] > want) k--;
        return k;
    }

auto ValleyGenerator::riverSpot(float t, float back, int r, glm::ivec3& out) const -> bool {
        const valley::Line& rv = chart.river;
        if (rv.pts.size() < 4) return false;
        const float total = rv.arc.back();
        size_t k = 0;
        while (k + 1 < rv.pts.size() && rv.arc[k] < t * total) k++;
        const glm::vec2 a = rv.pts[k > 2 ? k - 2 : 0], b = rv.pts[std::min(rv.pts.size() - 1, k + 2)];
        glm::vec2 down = b - a; down = glm::length(down) > 0 ? glm::normalize(down) : glm::vec2(0, 1);
        const glm::vec2 side(-down.y, down.x);
        const glm::vec2 mid = rv.pts[k] * V;
        const float halfW = rv.width[k] * RIVER_WIDTH * V;
        float best = 1e9f;
        for (float s : { 1.0f, -1.0f })
            for (float along : { 0.0f, 10.0f, -10.0f, 22.0f, -22.0f })
                for (float extra : { 0.0f, 6.0f, 12.0f, 20.0f }) {
                    const glm::vec2 p = mid + down * along + side * s * (halfW + back + extra);
                    if (!inside((int)p.x, (int)p.y, r + 4)) continue;
                    bool wet = false; int lo = 1 << 20, hi = -(1 << 20);
                    for (int dz = -r; dz <= r && !wet; dz += 2)
                        for (int dx = -r; dx <= r && !wet; dx += 2) {
                            const TerrainColumn c = column((int)p.x + dx, (int)p.y + dz);
                            wet = c.waterLevel > c.ground;
                            lo = std::min(lo, c.ground); hi = std::max(hi, c.ground);
                        }
                    if (wet) continue;
                    const float score = (float)(hi - lo) + 0.08f * (std::fabs(along) + extra);
                    if (score < best) { best = score; out = { (int)p.x, hi, (int)p.y }; }
                }
        return best < 1e8f;
    }

auto ValleyGenerator::findSites() -> void {
        siteList.clear();
        auto add = [&](Site::Kind k, float t, float back, int r) {
            Site s; s.kind = k;
            if (!riverSpot(t, back, r, s.at)) return;
            // (its tier by where on the river it was put, not by the nearest stretch of river:
            // with meanders the next loop over can be nearer)
            s.tier = 1 + std::min(TIERS - 1, (int)std::floor((1.0f - t) * (float)TIERS));
            siteList.push_back(s);
        };
        // (t: 1 at the gate .. 0 at the lake; tier k covers t from 1 - (k-1)/4 down to 1 - k/4)
        add(Site::Bonfire, 0.88f, 9.0f, 5);
        add(Site::Bonfire, 0.72f, 9.0f, 5);
        add(Site::Bonfire, 0.47f, 9.0f, 5);
        add(Site::Bonfire, 0.22f, 9.0f, 5);
        add(Site::Den, 0.81f, 6.0f, 4);
        add(Site::Den, 0.57f, 6.0f, 4);
        add(Site::Camp, 0.62f, 10.0f, 5);
        add(Site::Camp, 0.40f, 10.0f, 5);
        add(Site::Camp, 0.30f, 10.0f, 5);
        add(Site::Grave, 0.35f, 24.0f, 3);
        add(Site::Camp, 0.10f, 10.0f, 5);
        add(Site::Grave, 0.15f, 26.0f, 3);
        add(Site::Grave, 0.05f, 30.0f, 3);
        // (last, so older saves' placed sites keep their numbers) the lookout at the high lake:
        // the spot at the top, where the main trail ends (2026-12-02, Claude)
        {
            Site s; s.kind = Site::Lookout; s.tier = TIERS;
            if (lookoutSpot(s.at)) siteList.push_back(s);
        }
    }

auto ValleyGenerator::lookoutSpot(glm::ivec3& out) const -> bool {
        const int G = valley::Chart::G;
        glm::vec2 from(spawnSpot().x, spawnSpot().z);
        for (const Site& st : siteList) if (st.kind == Site::Bonfire) from = glm::vec2((float)st.at.x, (float)st.at.z);
        float best = 1e9f; glm::ivec3 found{ 0 };
        for (int i = 0; i < G * G; i++) {
            const float ld = lakeD[(size_t)i];
            if (ld < 1.3f || ld > 2.3f) continue;
            const glm::vec2 c((i % G + 0.5f) * V, (i / G + 0.5f) * V);
            const float d = glm::length(c - from);
            if (d >= best) continue;
            const WaterHit w = nearestWater(c.x, c.y);
            if (w.d < w.w + 14.0f) continue;
            int hi = -1000; bool dry = true;
            for (int dz = -6; dz <= 6 && dry; dz += 2) for (int dx = -6; dx <= 6; dx += 2) {
                const TerrainColumn col = column((int)c.x + dx, (int)c.y + dz);
                if (col.waterLevel > col.ground) { dry = false; break; }
                hi = std::max(hi, col.ground);
            }
            if (!dry) continue;
            best = d; found = glm::ivec3((int)c.x, hi, (int)c.y);
        }
        if (best > 1e8f) return false;
        out = found;
        return true;
    }

auto ValleyGenerator::trailPath(glm::vec2 from, glm::vec2 to, const std::vector<float>& wetCost) const -> std::vector<glm::vec2> {
        const int G = valley::Chart::G;
        auto idx = [&](glm::vec2 v) { return std::clamp((int)(v.y / V), 0, G - 1) * G + std::clamp((int)(v.x / V), 0, G - 1); };
        const int s = idx(from), g = idx(to);
        static const int DIR[16][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 },
                                        { 2, 1 }, { 1, 2 }, { -1, 2 }, { -2, 1 }, { -2, -1 }, { -1, -2 }, { 1, -2 }, { 2, -1 } };
        std::vector<float> cost((size_t)G * G, 1e30f);
        std::vector<int> from_((size_t)G * G, -1);
        std::vector<uint8_t> done((size_t)G * G, 0);
        using Q = std::pair<float, int>;
        std::priority_queue<Q, std::vector<Q>, std::greater<Q>> open;
        auto h = [&](int i) { return std::hypot((float)(i % G - g % G), (float)(i / G - g / G)); };
        cost[(size_t)s] = 0; open.push({ h(s), s });
        while (!open.empty()) {
            const int i = open.top().second; open.pop();
            if (done[(size_t)i]) continue;
            done[(size_t)i] = 1;
            if (i == g) break;
            const int x = i % G, z = i / G;
            const float hi = chart.H[(size_t)i];
            for (const auto& d : DIR) {
                const int X = x + d[0], Z = z + d[1];
                if (X < 1 || Z < 1 || X >= G - 1 || Z >= G - 1) continue;
                const int j = Z * G + X;
                if (done[(size_t)j] || wetCost[(size_t)j] >= 1e8f) continue;
                const float len = std::sqrt((float)(d[0] * d[0] + d[1] * d[1]));
                const float steep = std::fabs(chart.H[(size_t)j] - hi) * YS / (len * V);
                float c = len * (1.0f + (steep * TRAIL_STEEP) * (steep * TRAIL_STEEP)) + wetCost[(size_t)j];
                if (std::abs(d[0]) + std::abs(d[1]) == 3) {   // (a long step: what it passes over too)
                    const int m = (z + d[1] / 2) * G + (x + d[0] / 2);
                    if (wetCost[(size_t)m] >= 1e8f) continue;
                    c += wetCost[(size_t)m];
                }
                const float ng = cost[(size_t)i] + c;
                if (ng < cost[(size_t)j]) { cost[(size_t)j] = ng; from_[(size_t)j] = i; open.push({ ng + h(j), j }); }
            }
        }
        std::vector<glm::vec2> out;
        if (from_[(size_t)g] < 0 && g != s) return out;
        for (int i = g; i >= 0; i = from_[(size_t)i]) out.push_back(glm::vec2((i % G + 0.5f) * V, (i / G + 0.5f) * V));
        std::reverse(out.begin(), out.end());
        out.front() = from; out.back() = to;
        return out;
    }

auto ValleyGenerator::planBridges() -> void {
        bridgeList.clear();
        for (auto& t : trailList) {
            auto riverAt = [&](const glm::vec3& q) {
                const TerrainColumn c = column((int)q.x, (int)q.z);
                if (c.waterLevel <= c.ground) return -1;
                const WaterHit w = nearestWater(q.x, q.z);
                return (w.d < w.w && !w.trib) ? c.waterLevel : -1;
            };
            size_t k = 0;
            while (k < t.size()) {
                if (riverAt(t[k]) < 0) { k++; continue; }
                size_t j = k; int top = 0;
                while (j < t.size()) { const int r = riverAt(t[j]); if (r < 0) break; top = std::max(top, r); j++; }
                if (k == 0 || j >= t.size()) { k = j; continue; }       // (not across: it starts or ends in the water)
                // square across the river: along x or z, whichever is nearer straight across
                // it where the trail crosses (a diagonal deck came out ragged, its edges
                // stepping a voxel at a time), from bank to bank and a little onto each
                // (2026-12-02, Claude; Eddie: the bridges looked ragged)
                const glm::vec2 a0(t[k - 1].x, t[k - 1].z), b0(t[j].x, t[j].z);
                const glm::vec2 mid = (a0 + b0) * 0.5f;
                const WaterHit wm = nearestWater(mid.x, mid.y);
                const glm::vec2 across = glm::length(wm.dir) > 0 ? glm::vec2(-wm.dir.y, wm.dir.x) : b0 - a0;
                glm::vec2 ax = std::fabs(across.x) >= std::fabs(across.y) ? glm::vec2(1, 0) : glm::vec2(0, 1);
                if (glm::dot(ax, b0 - a0) < 0) ax = -ax;
                const glm::vec2 m(std::floor(mid.x) + 0.5f, std::floor(mid.y) + 0.5f);
                auto bankAt = [&](float sgn) {   // voxels out from m along ax to the first dry ground
                    for (int d = 0; d < 60; d++) {
                        const glm::vec2 q = m + ax * (sgn * (float)d);
                        const TerrainColumn c = column((int)std::floor(q.x), (int)std::floor(q.y));
                        if (c.waterLevel <= c.ground) return (float)d;
                    }
                    return 1e9f;
                };
                float da = bankAt(-1.0f), db = bankAt(1.0f);
                glm::vec2 a = m - ax * (da + 2.0f), b = m + ax * (db + 2.0f);
                if (da + db > 90.0f) {   // (the other way across, then as the trail went: a ragged bridge over wading)
                    ax = glm::vec2(ax.y, ax.x);
                    if (glm::dot(ax, b0 - a0) < 0) ax = -ax;
                    da = bankAt(-1.0f); db = bankAt(1.0f);
                    a = m - ax * (da + 2.0f); b = m + ax * (db + 2.0f);
                    if (da + db > 90.0f) {
                        const glm::vec2 dir = glm::length(b0 - a0) > 0 ? glm::normalize(b0 - a0) : glm::vec2(1, 0);
                        a = a0 - dir * 2.0f; b = b0 + dir * 2.0f;
                    }
                }
                if (glm::length(b - a) > 94.0f) { k = j; continue; }   // (too wide to span: it fords)
                const int ga = column((int)std::floor(a.x), (int)std::floor(a.y)).ground, gb = column((int)std::floor(b.x), (int)std::floor(b.y)).ground;
                Bridge br; br.a = a; br.b = b; br.y = std::max(top + 2, std::min(ga, gb));
                // (a second trail crossing beside one already bridged takes that bridge: not two side by side)
                bool shared = false;
                for (const Bridge& o : bridgeList)
                    if (glm::length((o.a + o.b) * 0.5f - (a + b) * 0.5f) < 30.0f) { br = o; a = o.a; b = o.b; shared = true; break; }
                if (!shared) bridgeList.push_back(br);
                if (glm::dot(b - a, b0 - a0) < 0) std::swap(a, b);   // (the trail's way over it)
                // the trail goes over it: its points in the water onto the deck
                for (size_t q = k; q < j; q++) {
                    const glm::vec2 p = a + (b - a) * (((float)(q - k) + 0.5f) / (float)(j - k));
                    t[q].x = p.x; t[q].z = p.y;
                }
                // the trail comes to the deck at each end, gently
                for (size_t q = 0; q < t.size(); q++) {
                    const float da = (float)((long)q - (long)(k - 1)), db = (float)((long)q - (long)j);
                    const float near = std::min(std::fabs(da), std::fabs(db)) * 3.0f;   // (voxels along it: about 3 a point)
                    if (q >= k && q < j) t[q].y = (float)br.y;
                    else if (near < 24.0f) t[q].y += ((float)br.y - t[q].y) * (1.0f - near / 24.0f);
                }
                k = j;
            }
        }
    }

auto ValleyGenerator::planTrails() -> void {
        trailList.clear(); trailSegs.clear(); trailBuckets.clear();
        const int G = valley::Chart::G;
        // what each sample costs a trail: the lake never; the river and streams a ford
        std::vector<float> wetCost((size_t)G * G, 0.0f);
        for (int i = 0; i < G * G; i++) {
            if (chart.lake[(size_t)i] || chart.pond[(size_t)i] >= 0) { wetCost[(size_t)i] = 1e9f; continue; }
            const WaterHit w = nearestWater((i % G + 0.5f) * V, (i / G + 0.5f) * V);
            if (w.d < w.w + 3.0f) wetCost[(size_t)i] = w.trib ? 3.0f : 6.0f;   // (a ford: a few steps in the water, not a long way round)
        }
        // the main trail: from where you arrive up past each bonfire, to the lake's shore
        std::vector<glm::vec2> stops;
        const glm::vec3 sp = spawnSpot();
        stops.push_back(glm::vec2(sp.x, sp.z));
        for (const Site& st : siteList) if (st.kind == Site::Bonfire) stops.push_back(glm::vec2((float)st.at.x, (float)st.at.z));
        bool atLookout = false;
        for (const Site& st : siteList) if (st.kind == Site::Lookout) { stops.push_back(glm::vec2((float)st.at.x, (float)st.at.z)); atLookout = true; }
        if (!atLookout) {   // the shore: the dry sample next to the lake nearest the last stop
            float best = 1e9f; glm::vec2 shore = stops.back();
            for (int i = 0; i < G * G; i++) {
                if (chart.lake[(size_t)i] || wetCost[(size_t)i] > 0.0f) continue;
                const int x = i % G, z = i / G;
                bool by = false;
                for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) by = by || chart.lake[(size_t)(std::clamp(z + dz, 0, G - 1) * G + std::clamp(x + dx, 0, G - 1))];
                if (!by) continue;
                const glm::vec2 c((x + 0.5f) * V, (z + 0.5f) * V);
                const float d = glm::length(c - stops.back());
                if (d < best) { best = d; shore = c; }
            }
            stops.push_back(shore);
        }
        std::vector<glm::vec2> main;
        for (size_t k = 0; k + 1 < stops.size(); k++) {
            std::vector<glm::vec2> leg = trailPath(stops[k], stops[k + 1], wetCost);
            if (leg.empty()) continue;
            if (!main.empty()) leg.erase(leg.begin());
            main.insert(main.end(), leg.begin(), leg.end());
        }
        auto addTrail = [&](std::vector<glm::vec2> pts) {
            if (pts.size() < 2) return;
            pts = valley::chaikin(valley::chaikin(pts));
            // every 3 voxels or so, its ground: the land there (above any water), smoothed along it
            std::vector<glm::vec2> rs{ pts.front() };
            for (size_t k = 1; k < pts.size(); k++) {
                const glm::vec2 a = pts[k - 1], b = pts[k];
                const int n = std::max(1, (int)std::ceil(glm::length(b - a) / 3.0f));
                for (int j = 1; j <= n; j++) rs.push_back(a + (b - a) * ((float)j / n));
            }
            std::vector<float> ys(rs.size());
            for (size_t k = 0; k < rs.size(); k++) { const TerrainColumn c = column((int)rs[k].x, (int)rs[k].y); ys[k] = (float)std::max(c.ground, c.waterLevel + 1); }
            std::vector<glm::vec3> t(rs.size());
            for (size_t k = 0; k < rs.size(); k++) {
                float sum = 0; int cnt = 0;
                for (int j = -5; j <= 5; j++) { const int q = (int)k + j; if (q >= 0 && q < (int)rs.size()) { sum += ys[(size_t)q]; cnt++; } }
                t[k] = glm::vec3(rs[k].x, sum / cnt, rs[k].y);
            }
            trailList.push_back(std::move(t));
        };
        addTrail(main);
        // spurs: from the main trail's nearest point out to each camp, den and grave
        for (const Site& st : siteList) {
            if (st.kind == Site::Bonfire || st.kind == Site::Lookout || main.empty()) continue;
            const glm::vec2 at((float)st.at.x, (float)st.at.z);
            glm::vec2 near = main.front(); float best = 1e9f;
            for (const glm::vec2& q : main) { const float d = glm::length(q - at); if (d < best) { best = d; near = q; } }
            if (best < 20.0f) continue;                           // (the trail passes by it)
            addTrail(trailPath(near, at, wetCost));
        }
        planBridges();
        // its segments, bucketed (as the water's)
        for (const auto& t : trailList)
            for (size_t k = 0; k + 1 < t.size(); k++) {
                TrailSeg sg{ glm::vec2(t[k].x, t[k].z), glm::vec2(t[k + 1].x, t[k + 1].z), t[k].y, t[k + 1].y };
                const int id = (int)trailSegs.size();
                trailSegs.push_back(sg);
                const float r = TRAIL_REACH + 2.0f;
                const int x0 = (int)std::floor((std::min(sg.a.x, sg.b.x) - r) / BUCKET), x1 = (int)std::floor((std::max(sg.a.x, sg.b.x) + r) / BUCKET);
                const int z0 = (int)std::floor((std::min(sg.a.y, sg.b.y) - r) / BUCKET), z1 = (int)std::floor((std::max(sg.a.y, sg.b.y) + r) / BUCKET);
                for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) trailBuckets[key(x, z)].push_back(id);
            }
    }

auto ValleyGenerator::findGate(glm::ivec3& at, int& axis) const -> bool {
        const valley::Line& r = chart.river;
        if (r.pts.size() < 4) return false;
        const glm::vec3 s = spawnSpot();
        const size_t k = startIndex();
        const glm::vec2 a = r.pts[k > 2 ? k - 2 : 0], b = r.pts[std::min(r.pts.size() - 1, k + 2)];
        glm::vec2 down = b - a; down = glm::length(down) > 0 ? glm::normalize(down) : glm::vec2(0, 1);   // (toward the basin)
        glm::vec2 away = glm::vec2(s.x, s.z) / V - r.pts[k];                                             // (from the water)
        away = glm::length(away) > 0 ? glm::normalize(away) : glm::vec2(-down.y, down.x);
        // the flattest dry spot a little way down the river from the
        // spawn, back from the water; the arch on the highest ground under
        // it (the footing fills below it)
        const glm::vec2 from(s.x, s.z);
        float best = 1e9f;
        glm::ivec3 pick(0);
        for (float dn : { 22.0f, 16.0f, 28.0f, 34.0f })
            for (float aw : { 8.0f, 12.0f, 16.0f, 20.0f, 26.0f }) {
                const glm::vec2 p = from + down * dn + away * aw;
                // (turned to face the spawn, as Portals turns it: its arch across the other axis)
                const int ax = std::fabs(from.x - p.x) > std::fabs(from.y - p.y) ? 1 : 0;
                const glm::vec2 across = ax == 0 ? glm::vec2(1, 0) : glm::vec2(0, 1);
                bool wet = false; int lo = 1 << 20, hi = -(1 << 20);
                for (int u = -9; u <= 9 && !wet; u++)
                    for (int d = -3; d <= 3 && !wet; d += 3) {
                        const glm::vec2 q = p + across * (float)u + glm::vec2(across.y, across.x) * (float)d;
                        const TerrainColumn c = column((int)std::floor(q.x), (int)std::floor(q.y));
                        wet = c.waterLevel > c.ground;
                        lo = std::min(lo, c.ground); hi = std::max(hi, c.ground);
                    }
                if (wet) continue;
                const float score = (float)(hi - lo) + 0.15f * (dn + aw);
                if (score < best) { best = score; pick = { (int)std::floor(p.x), hi, (int)std::floor(p.y) }; axis = ax; }
            }
        if (best > 1e8f) {                                      // (all wet: up the bank)
            const glm::vec2 p = from + away * 30.0f;
            pick = { (int)p.x, getSurfaceY((int)p.x, (int)p.y), (int)p.y };
        }
        at = pick;                                              // (ground: the first air)
        return true;
    }

auto ValleyGenerator::spawnPoint(int worldSizeX, int worldSizeZ) const -> glm::ivec3 {
        (void)worldSizeX; (void)worldSizeZ;
        const glm::vec3 s = spawnSpot();
        const int x = (int)s.x, z = (int)s.z;
        const TerrainColumn c = column(x, z);
        return { x, std::max(c.ground, c.waterLevel), z };
    }

auto ValleyGenerator::carveSection(uint16_t* vox, int x0, int z0, int y0, const std::vector<TerrainColumn>& cols) const -> void {
        if (!planned) return;
        const int D = VOXEL_DIM;
        // the bridges: deck, rails, posts, supports down to the bed
        for (const Bridge& br : bridgeList) {
            const glm::vec2 ab = br.b - br.a;
            const float len = glm::length(ab);
            if (len <= 0) continue;
            const glm::vec2 dir = ab / len, side(-dir.y, dir.x);
            const float lo = std::min(br.a.x, br.b.x) - 4, hi = std::max(br.a.x, br.b.x) + 4;
            const float lz = std::min(br.a.y, br.b.y) - 4, hz = std::max(br.a.y, br.b.y) + 4;
            if (hi < x0 || lo >= x0 + D || hz < z0 || lz >= z0 + D || br.y + 3 < y0 || br.y - 40 >= y0 + D) continue;
            auto put = [&](int wx, int wy, int wz, uint16_t b, bool onlyAir) {
                const int x = wx - x0, y = wy - y0, z = wz - z0;
                if (x < 0 || z < 0 || y < 0 || x >= D || z >= D || y >= D) return;
                uint16_t& v = vox[((size_t)y * D + x) * D + z];
                if (!onlyAir || v == BLOCK_AIR || v == BLOCK_WATER) v = b;
            };
            for (float s = 0.0f; s <= len; s += 0.5f)
                for (float o = -BRIDGE_HALF - 0.5f; o <= BRIDGE_HALF + 0.5f; o += 0.5f) {
                    const glm::vec2 p = br.a + dir * s + side * o;
                    const int wx = (int)std::floor(p.x), wz = (int)std::floor(p.y);
                    put(wx, br.y - 1, wz, BLOCK_PLANKS, false);                       // the deck
                    for (int y = br.y; y < br.y + 3; y++) put(wx, y, wz, BLOCK_AIR, false);   // (clear above it)
                    const bool edge = std::fabs(o) > BRIDGE_HALF;
                    const int along = (int)std::floor(s);
                    if (edge) {
                        put(wx, br.y + 1, wz, BLOCK_LOG_Y, false);                    // the rail
                        if (along % 4 == 0) put(wx, br.y, wz, BLOCK_LOG_Y, false);    // its posts
                        if (along % 8 == 0 && s > 2.0f && s < len - 2.0f) {           // supports, down to the bed
                            const int lx = wx - x0, lzz = wz - z0;
                            const int bed = (lx >= 0 && lzz >= 0 && lx < D && lzz < D) ? cols[(size_t)lx * D + lzz].ground : br.y - 12;
                            for (int y = br.y - 2; y >= bed; y--) put(wx, y, wz, BLOCK_LOG_Y, false);
                        }
                    }
                }
        }
        for (const Planned& p : planList) {
            if (!p.shape || p.shape->empty()) continue;
            const VoxelVolume& v = *p.shape;
            const glm::ivec3 o = p.origin - v.anchor;
            if (o.x >= x0 + D || o.x + v.size.x <= x0 || o.z >= z0 + D || o.z + v.size.z <= z0 || o.y >= y0 + D || o.y + v.size.y <= y0) continue;
            for (int y = 0; y < v.size.y; y++) for (int z = 0; z < v.size.z; z++) for (int x = 0; x < v.size.x; x++) {
                const uint16_t b = v.at(x, y, z);
                if (b == BLOCK_AIR) continue;
                const int lx = o.x + x - x0, ly = o.y + y - y0, lz = o.z + z - z0;
                if (lx < 0 || lz < 0 || ly < 0 || lx >= D || lz >= D || ly >= D) continue;
                vox[((size_t)ly * D + lx) * D + lz] = b;
            }
        }
    }

auto ValleyGenerator::partsTop(int cx, int cz) const -> int {
        if (!planned) return 0;
        const int D = VOXEL_DIM, x0 = cx * D, z0 = cz * D;
        int top = 0;
        for (const Bridge& br : bridgeList) {
            if (std::max(br.a.x, br.b.x) + 4 < x0 || std::min(br.a.x, br.b.x) - 4 >= x0 + D ||
                std::max(br.a.y, br.b.y) + 4 < z0 || std::min(br.a.y, br.b.y) - 4 >= z0 + D) continue;
            top = std::max(top, br.y + 3);
        }
        for (const Planned& p : planList) {
            if (!p.shape) continue;
            const glm::ivec3 o = p.origin - p.shape->anchor;
            if (o.x >= x0 + D || o.x + p.shape->size.x <= x0 || o.z >= z0 + D || o.z + p.shape->size.z <= z0) continue;
            top = std::max(top, o.y + p.shape->size.y);
        }
        return top;
    }

auto ValleyGenerator::keptClear(int wx, int wz, float margin) const -> bool {
        if (!planned) return false;
        for (const Planned& p : planList)
            if (glm::length(glm::vec2((float)(wx - p.origin.x), (float)(wz - p.origin.z))) < (float)p.r + margin) return true;
        float ty;
        return trailAt((float)wx + 0.5f, (float)wz + 0.5f, ty) < TRAIL_HALF + margin;
    }

auto ValleyGenerator::treeInCell(int cellX, int cellZ, int& wx, int& wz, int& type) const -> bool {
        const int margin = 5, span = TREE_CELL - margin * 2;
        wx = cellX * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 1) * (float)span);
        wz = cellZ * TREE_CELL + margin + (int)(cellRandom(cellX, cellZ, 2) * (float)span);
        if (!inside(wx, wz, 8)) return false;
        if (hasGate && glm::length(glm::vec2((float)(wx - gateAt.x), (float)(wz - gateAt.z))) < GATE_CLEAR) return false;
        if (keptClear(wx, wz, 12.0f)) return false;   // (a big tree's branches reach out round its trunk)
        const int si = sampleAt(wx, wz);
        const int biome = chart.biomeAt(si);
        const float share = treeShare(biome) * (0.6f + 0.8f * (0.5f + 0.5f * fine.fbm(wx / 160.0f, wz / 160.0f, 2)))
                          * (canyon ? 0.5f : 1.0f);   // (canyon country: open, the pines in stands)
        if (cellRandom(cellX, cellZ, 3) > share) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.top == BLOCK_SAND || c.top == BLOCK_STONE || c.top == BLOCK_SNOW || c.top == BLOCK_GRAVEL) return false;
        const WaterHit w = nearestWater((float)wx, (float)wz);
        if (w.d < w.w + 5.0f) return false;
        // the kind: the biome's own trees, else the usual by biome
        const float roll = cellRandom(cellX, cellZ, 4);
        type = biome == valley::PINE || biome == valley::HEATH ? (roll < 0.85f ? TREE_PINE : TREE_OAK)
             : biome == valley::OLDWOOD ? (roll < 0.6f ? TREE_OAK : roll < 0.9f ? TREE_ANCIENT : TREE_PINE)
             : biome == valley::FEN ? (roll < 0.5f ? TREE_DEAD : TREE_OAK)
             : (roll < 0.8f ? TREE_OAK : TREE_PINE);
        if (canyon && biome != valley::FEN) type = roll < 0.8f ? TREE_PINE : roll < 0.9f ? TREE_DEAD : TREE_OAK;   // (ponderosa country)
        type = replaceTree(type, cellX, cellZ);
        if (decorSet && !firstTreeOfDef.empty() && c.eco < decor::BIOMES && !canyon) {   // (canyon country keeps its pines: the mesa's trees are autumn maples)
            float r2 = cellRandom(cellX, cellZ, 5), acc = 0.0f;
            for (const auto& [di, sh] : decorSet->list(decor::Layer::Tree, c.eco)) {
                acc += sh;
                if (r2 >= acc) continue;
                const int first = firstTreeOfDef[(size_t)di];
                const int nv = (int)decorSet->defs[(size_t)di].variants.size();
                if (first >= 0 && nv > 0) type = first + (int)(cellRandom(cellX, cellZ, 6) * nv) % nv;
                break;
            }
        }
        if (c.ground + trees[(size_t)type].height > WORLD_HEIGHT) type = TREE_DEAD;
        return c.ground + trees[(size_t)type].height <= WORLD_HEIGHT;
    }

auto ValleyGenerator::decorInCell(int cellX, int cellZ, DecorPlace& out) const -> bool {
        if (!decorSet || largeScale <= 0.0f) return false;
        const int margin = 1, span = DECOR_CELL - margin * 2;
        const float roll = cellRandom(cellX, cellZ, 31) / largeScale;
        if (roll > 0.6f) return false;
        const int wx = cellX * DECOR_CELL + margin + (int)(cellRandom(cellX, cellZ, 32) * span);
        const int wz = cellZ * DECOR_CELL + margin + (int)(cellRandom(cellX, cellZ, 33) * span);
        if (!inside(wx, wz, 4)) return false;
        if (keptClear(wx, wz, 4.0f)) return false;
        const TerrainColumn c = column(wx, wz);
        if (c.waterLevel > c.ground || c.eco >= decor::BIOMES) return false;
        const auto& list = decorSet->list(decor::Layer::Large, c.eco);
        float acc = 0.0f; int pick = -1;
        for (const auto& [di, dens] : list) { acc += dens; if (roll < acc) { pick = di; break; } }
        if (pick < 0) return false;
        const decor::Def& d = decorSet->defs[(size_t)pick];
        if (d.variants.empty() || std::find(d.on.begin(), d.on.end(), c.top) == d.on.end()) return false;
        const WaterHit w = nearestWater((float)wx, (float)wz);
        if (w.d < w.w + 2.0f) return false;
        const int var = (int)(cellRandom(cellX, cellZ, 35) * d.variants.size()) % (int)d.variants.size();
        out.shape = &d.variants[(size_t)var];
        out.wx = wx; out.wz = wz; out.wy = c.ground;
        return out.wy + out.shape->top <= WORLD_HEIGHT;
    }

auto ValleyGenerator::gorgeAt(float t, int wx, int wz) const -> float {
        float g = 0.0f;
        for (const valley::Fall& f : chart.falls) g = std::max(g, 1.0f - valley::smooth(0.015f, 0.05f, std::fabs(t - f.t)));
        const float mid = valley::smooth(0.12f, 0.25f, t) * (1.0f - valley::smooth(0.72f, 0.85f, t));
        g = std::max(g, mid * valley::smooth(0.15f, 0.45f, fine.fbm(t * 9.0f + 2.5f, 0.37f, 2)));
        (void)wx; (void)wz;
        return g;
    }

auto ValleyGenerator::pondFields() -> void {
        const int G = valley::Chart::G;
        pondF.assign((size_t)G * G, 0.0f); pondD.assign((size_t)G * G, 1e6f);
        if (chart.ponds.empty()) return;
        for (int i = 0; i < G * G; i++) if (chart.pond[(size_t)i] >= 0) { pondF[(size_t)i] = 1.0f; pondD[(size_t)i] = 0.0f; }
        for (int pass = 0; pass < 2; pass++) {
            std::vector<float> b(pondF.size());
            for (int z = 0; z < G; z++) for (int x = 0; x < G; x++) {
                float sum = 0.0f;
                for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++)
                    sum += pondF[(size_t)(std::clamp(z + dz, 0, G - 1) * G + std::clamp(x + dx, 0, G - 1))] * ((dx == 0 ? 2.0f : 1.0f) * (dz == 0 ? 2.0f : 1.0f));
                b[(size_t)(z * G + x)] = sum / 16.0f;
            }
            pondF.swap(b);
        }
        auto relax = [&](int i, int j, float c) { if (pondD[(size_t)j] + c < pondD[(size_t)i]) pondD[(size_t)i] = pondD[(size_t)j] + c; };
        for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) { const int i = y * G + x; if (x > 0) relax(i, i - 1, 1); if (y > 0) { relax(i, i - G, 1); if (x > 0) relax(i, i - G - 1, 1.414f); if (x < G - 1) relax(i, i - G + 1, 1.414f); } }
        for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) { const int i = y * G + x; if (x < G - 1) relax(i, i + 1, 1); if (y < G - 1) { relax(i, i + G, 1); if (x < G - 1) relax(i, i + G + 1, 1.414f); if (x > 0) relax(i, i + G - 1, 1.414f); } }
    }

auto ValleyGenerator::lakeDistance() -> void {
        const int G = valley::Chart::G;
        lakeD.assign((size_t)G * G, 1e6f);
        for (int i = 0; i < G * G; i++) if (chart.lake[(size_t)i]) lakeD[(size_t)i] = 0;
        const float D1 = 1.0f, D2 = 1.41421f;
        for (int y = 0; y < G; y++) for (int x = 0; x < G; x++) {
            float& d = lakeD[(size_t)(y * G + x)];
            if (x > 0) d = std::min(d, lakeD[(size_t)(y * G + x - 1)] + D1);
            if (y > 0) {
                d = std::min(d, lakeD[(size_t)((y - 1) * G + x)] + D1);
                if (x > 0) d = std::min(d, lakeD[(size_t)((y - 1) * G + x - 1)] + D2);
                if (x < G - 1) d = std::min(d, lakeD[(size_t)((y - 1) * G + x + 1)] + D2);
            }
        }
        for (int y = G - 1; y >= 0; y--) for (int x = G - 1; x >= 0; x--) {
            float& d = lakeD[(size_t)(y * G + x)];
            if (x < G - 1) d = std::min(d, lakeD[(size_t)(y * G + x + 1)] + D1);
            if (y < G - 1) {
                d = std::min(d, lakeD[(size_t)((y + 1) * G + x)] + D1);
                if (x < G - 1) d = std::min(d, lakeD[(size_t)((y + 1) * G + x + 1)] + D2);
                if (x > 0) d = std::min(d, lakeD[(size_t)((y + 1) * G + x - 1)] + D2);
            }
        }
    }

auto ValleyGenerator::ecoOf(int b) -> uint8_t {
        using namespace island;
        switch (b) {
        case valley::PEAK:    return decor::ECO_NONE;
        case valley::CRAG:    return MidMountain;
        case valley::HEATH:   return HighlandMoor;
        case valley::PINE:    return DenseForest;
        case valley::OLDWOOD: return Forest;
        case valley::BIRCH:   return Forest;
        case valley::MEADOW:  return Grassland;
        case valley::SCRUB:   return Shrubland;
        case valley::FEN:     return Marsh;
        case valley::SHORE:   return Riparian;
        default:              return Plains;
        }
    }

auto ValleyGenerator::treeShare(int b) -> float {
        switch (b) {
        case valley::PINE: return 0.75f; case valley::OLDWOOD: return 0.7f; case valley::BIRCH: return 0.45f;
        case valley::FEN: return 0.15f; case valley::SHORE: return 0.1f; case valley::MEADOW: return 0.06f;
        case valley::SCRUB: return 0.08f; case valley::HEATH: return 0.06f; case valley::CRAG: return 0.02f;
        default: return 0.0f;
        }
    }

auto ValleyGenerator::indexWater() -> void {
        int lineNo = 0;
        auto add = [&](const valley::Line& l, bool trib, float widthScale) {
            const int thisLine = lineNo++;
            const float total = l.arc.empty() ? 1.0f : std::max(1.0f, l.arc.back());
            for (size_t k = 0; k + 1 < l.pts.size(); k++) {
                Seg s;
                s.a = l.pts[k] * V; s.b = l.pts[k + 1] * V;
                s.la = l.level[k]; s.lb = l.level[k + 1];
                s.wa = l.width[k] * V * widthScale; s.wb = l.width[k + 1] * V * widthScale;
                s.ta = l.arc[k] / total; s.tb = l.arc[k + 1] / total;
                s.trib = trib;
                s.step = k < l.step.size() && l.step[k];
                s.line = thisLine;
                const int id = (int)segs.size();
                segs.push_back(s);
                const float r = std::max(s.wa, s.wb) + REACH;
                const int x0 = (int)std::floor((std::min(s.a.x, s.b.x) - r) / BUCKET), x1 = (int)std::floor((std::max(s.a.x, s.b.x) + r) / BUCKET);
                const int z0 = (int)std::floor((std::min(s.a.y, s.b.y) - r) / BUCKET), z1 = (int)std::floor((std::max(s.a.y, s.b.y) + r) / BUCKET);
                for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) buckets[key(x, z)].push_back(id);
            }
        };
        add(chart.river, false, RIVER_WIDTH);   // (a chart sample is 12 voxels: the lab's widths are generous)
        for (const valley::Line& t : chart.tribs) add(t, true, STREAM_WIDTH);
        // plunge pools: at the foot of every step of POOL_DROP voxels or more
        for (const Seg& sg : segs) {
            const float drop = (sg.la - sg.lb) * YS;
            if (!sg.step || drop < POOL_DROP) continue;
            const glm::vec2 ab = sg.b - sg.a;
            const float len = glm::length(ab);
            if (len <= 0) continue;
            const glm::vec2 dir = ab / len, at = sg.a + ab * valley::Line::STEP_AT;
            Pool pl;
            pl.w = std::max(sg.wa, sg.wb);
            pl.r = pl.w * (sg.trib ? 1.9f : 1.3f) + 2.0f + std::min(drop, 20.0f) * 0.25f;
            pl.c = at + dir * (pl.r + 2.0f);                  // (just below the drop: it meets the higher water only there)
            pl.at = at;
            pl.level = sg.lb;
            pl.depth = std::min(9.0f, 1.5f + drop * 0.45f);
            pl.drop = drop;
            // only where it fits: no water at another level (the ledges above and below on a
            // cascade, a loop of the river) within reach of its rim; one pool to a place
            // (sampled over its area and a margin: the water there as it is, by line; the higher
            // water above a drop ends at the drop, so a capsule round each stretch won't do)
            bool fits = true;
            const float reach = pl.r + 4.0f;
            for (float dz = -reach; dz <= reach && fits; dz += 2.0f)
                for (float dx = -reach; dx <= reach && fits; dx += 2.0f) {
                    if (dx * dx + dz * dz > reach * reach) continue;
                    if (glm::length(pl.c + glm::vec2(dx, dz) - at) < 6.0f) continue;   // (the drop itself: the step's own)
                    const WaterHit h = nearestWater(pl.c.x + dx, pl.c.y + dz);
                    if (h.d < h.w + 2.0f && std::fabs(h.level - pl.level) * YS > 0.6f) fits = false;
                }
            for (const Pool& q : pools) fits = fits && glm::length(q.c - pl.c) > q.r + pl.r + 6.0f;
            if (!fits) continue;
            const int id = (int)pools.size();
            pools.push_back(pl);
            const float r = pl.r + 40.0f;
            for (int z = (int)std::floor((pl.c.y - r) / BUCKET); z <= (int)std::floor((pl.c.y + r) / BUCKET); z++)
                for (int x = (int)std::floor((pl.c.x - r) / BUCKET); x <= (int)std::floor((pl.c.x + r) / BUCKET); x++) poolBuckets[key(x, z)].push_back(id);
        }
    }

auto ValleyGenerator::poolAt(float wx, float wz, float& d) const -> const Pool* {
        d = 1e9f;
        auto it = poolBuckets.find(key((int)std::floor(wx / BUCKET), (int)std::floor(wz / BUCKET)));
        if (it == poolBuckets.end()) return nullptr;
        const Pool* best = nullptr;
        for (int id : it->second) {
            const Pool& p = pools[(size_t)id];
            const float dd = glm::length(glm::vec2(wx, wz) - p.c);
            if (dd < d) { d = dd; best = &p; }
        }
        return best;
    }
