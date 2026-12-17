// BuildPlan.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "BuildPlan.h"

auto plan::Wall::openingAt(float t, int y) const -> int {
        for (size_t i = 0; i < openings.size(); i++) {
            const Opening& o = openings[i];
            if (t >= o.lo() - 1.5f && t < o.lo() + o.width + 0.5f && (y < 0 || (y >= o.sill - 1 && y <= o.sill + o.height))) return (int)i;
        }
        return -1;
    }

auto plan::Roof::facets() const -> std::vector<glm::vec3> {
        glm::vec2 L = glm::vec2(lo()) + 0.5f, H = glm::vec2(hi()) + 0.5f, m = (L + H) * 0.5f, half = glm::max((H - L) * 0.5f, glm::vec2(1.0f));
        std::vector<glm::vec3> f;
        auto alongZ = [&](float k) { f.push_back({ 0, k, k * (half.y - m.y) }); f.push_back({ 0, -k, k * (half.y + m.y) }); };
        auto alongX = [&](float k) { f.push_back({ k, 0, k * (half.x - m.x) }); f.push_back({ -k, 0, k * (half.x + m.x) }); };
        switch (style) {
        case RoofStyle::Gable:
            if ((axis & 1) == 0) alongZ(peak / half.y); else alongX(peak / half.x);
            break;
        case RoofStyle::Hip: {
            float k = peak / std::min(half.x, half.y);
            alongZ(k); alongX(k);
            break;
        }
        case RoofStyle::Shed: {
            // rising toward +z, +x, -z, -x (axis 0..3)
            float D = (axis & 1) == 0 ? H.y - L.y : H.x - L.x, s0 = (axis & 1) == 0 ? L.y : L.x;
            float k = peak / std::max(D, 1.0f);
            glm::vec3 g = (axis & 1) == 0 ? glm::vec3(0, k, -k * s0) : glm::vec3(k, 0, -k * s0);
            if (axis >= 2) g = glm::vec3(-g.x, -g.y, (float)peak - g.z);
            f.push_back(g);
            break;
        }
        default: f.push_back({ 0, 0, 0 }); break;
        }
        return f;
    }

auto plan::Stair::count(int rise) const -> int {
        switch (shape) {
        case StairShape::L: case StairShape::U: return steps(rise) + 1;   // the landing is one more
        case StairShape::Spiral: return std::max(8, steps(rise) * 2);
        default: return steps(rise);
        }
    }

auto plan::Stair::stepAt(glm::ivec2 v, int rise) const -> int {
        glm::ivec2 d = v - at;
        const glm::ivec2 f = fwd(), sd = side();
        const int i = d.x * f.x + d.y * f.y;
        int j = d.x * sd.x + d.y * sd.y;
        const int N = count(rise), lo = jlo(), hi = jhi();
        if (shape == StairShape::Spiral) {
            const float r = (float)width + 0.5f, dist = std::sqrt((float)(d.x * d.x + d.y * d.y));
            if (dist > r) return -1;
            if (dist < 1.0f) return N - 1;                       // the post
            float a = std::atan2((float)(j * (turn < 0 ? -1 : 1)), (float)i);
            if (a < 0) a += 6.2831853f;
            return std::min(N - 1, (int)(a / 6.2831853f * (float)N));
        }
        if (turn < 0 && shape != StairShape::Straight) j = lo + hi - j;
        if (shape == StairShape::Straight)
            return (i >= 0 && i < N * STEP && j >= lo && j <= hi) ? i / STEP : -1;
        const int n1 = (N - 1) / 2, n2 = N - 1 - n1, A = n1 * STEP, B = A + width;
        if (j >= lo && j <= hi) {
            if (i >= 0 && i < A) return i / STEP;
            if (i >= A && i < B) return n1;
        }
        if (shape == StairShape::L) {
            if (j > hi && i >= A && i < B) { int k = j - hi - 1; if (k < n2 * STEP) return n1 + 1 + k / STEP; }
            return -1;
        }
        // U: the landing runs across both flights, the second comes back beside the first
        if (j > hi && j <= hi + width) {
            if (i >= A && i < B) return n1;
            int k = A - 1 - i;
            if (k >= 0 && k < n2 * STEP) return n1 + 1 + k / STEP;
        }
        return -1;
    }

auto plan::Stair::exitDir() const -> int {
        switch (shape) {
        case StairShape::Straight: return dir & 3;
        case StairShape::L: { glm::ivec2 s = side() * (turn < 0 ? -1 : 1); return s.x > 0 ? 0 : s.y > 0 ? 1 : s.x < 0 ? 2 : 3; }
        case StairShape::U: return (dir + 2) & 3;
        default: return -1;
        }
    }

auto plan::Stair::box(int rise, glm::ivec2& lo, glm::ivec2& hi) const -> void {
        if (shape == StairShape::Spiral) { lo = at - glm::ivec2(width); hi = at + glm::ivec2(width); return; }
        const int N = count(rise), n1 = (N - 1) / 2, n2 = N - 1 - n1, A = n1 * STEP, B = A + width;
        int i0 = 0, i1 = N * STEP - 1, j0 = jlo(), j1 = jhi();
        if (shape == StairShape::L) { i1 = B - 1; j1 = jhi() + n2 * STEP; }
        if (shape == StairShape::U) { i0 = std::min(0, A - n2 * STEP); i1 = B - 1; j1 = jhi() + width; }
        lo = glm::ivec2(INT32_MAX); hi = glm::ivec2(INT32_MIN);
        for (int i : { i0, i1 }) for (int j : { j0, j1 }) { glm::ivec2 c = toPlan(i, j); lo = glm::min(lo, c); hi = glm::max(hi, c); }
    }

auto plan::Fence::columns() const -> std::vector<glm::ivec2> {
        glm::ivec2 d = b - a;
        int n = std::max(std::abs(d.x), std::abs(d.y));
        std::vector<glm::ivec2> out;
        for (int i = 0; i <= n; i++) {
            float t = n ? (float)i / n : 0.0f;
            out.push_back(a + glm::ivec2((int)std::lround(d.x * t), (int)std::lround(d.y * t)));
        }
        return out;
    }

auto plan::Fence::at(int i, int n, int y) const -> int {
        const int h = height;
        auto post = [&](int every) { return i == 0 || i == n - 1 || i % every == 0; };
        switch (style) {
        case FenceStyle::Picket:
            if (post(8)) return y <= h ? 1 : 0;
            if (y == 2 || y == h - 3) return 2;
            return (i % 2 == 0 && y < h) ? 2 : 0;
        case FenceStyle::Rail:
            if (post(6)) return y <= h ? 1 : 0;
            return (y == h / 3 || y == h - 2) ? 2 : 0;
        case FenceStyle::Panel:
            if (post(8)) return y <= h ? 1 : 0;
            return y < h ? 2 : 0;
        default:   // baluster
            if (i == 0 || i == n - 1) return y <= h ? 1 : 0;
            if (y == h - 1) return 2;
            return (i % 2 == 0 && y < h - 1) ? 2 : 0;
        }
    }

auto plan::snapDirection(glm::vec2 d) -> glm::ivec2 {
    static const glm::ivec2 DIRS[] = { {1, 0}, {2, 1}, {1, 1}, {1, 2}, {0, 1}, {-1, 2}, {-1, 1}, {-2, 1},
                                       {-1, 0}, {-2, -1}, {-1, -1}, {-1, -2}, {0, -1}, {1, -2}, {1, -1}, {2, -1} };
    if (glm::length(d) < 1e-4f) return glm::ivec2(1, 0);
    glm::vec2 n = glm::normalize(d);
    glm::ivec2 best = DIRS[0]; float bd = -2.0f;
    for (glm::ivec2 c : DIRS) { float k = glm::dot(n, glm::normalize(glm::vec2(c))); if (k > bd) { bd = k; best = c; } }
    return best;
}

auto plan::snapEnd(glm::ivec2 a, glm::vec2 to, int step) -> glm::ivec2 {
    glm::ivec2 dir = snapDirection(to - glm::vec2(a));
    glm::vec2 d(dir);
    float steps = glm::dot(to - glm::vec2(a), d) / glm::dot(d, d);
    int n = (int)std::round(steps / (float)std::max(step, 1)) * std::max(step, 1);
    return a + dir * std::max(0, n);
}

auto plan::Plan::levelCount() const -> int {
        int n = 1;
        for (const Wall& w : walls) n = std::max(n, w.level + 1);
        for (const Deck& d : decks) n = std::max(n, d.level + 1);
        for (const Pillar& q : pillars) n = std::max(n, q.level + 1);
        for (const Roof& r : roofs) n = std::max(n, r.level + 1);
        for (const Stair& t : stairs) n = std::max(n, t.level + 2);
        for (const Fence& f : fences) n = std::max(n, f.level + 1);
        return n;
    }

auto plan::Plan::railColumns(int k) const -> std::vector<std::pair<glm::ivec2, int>> {
        std::vector<std::pair<glm::ivec2, int>> out;
        if (!rails || k < 1) return out;
        auto deckAt = [&](glm::ivec2 v) { for (const Deck& d : decks) if (d.level == k && d.covers(v)) return true; return false; };
        auto wallAt = [&](glm::ivec2 v) {
            for (const Wall& w : walls) if (w.level == k && w.covers(glm::vec2(v) + 0.5f)) return true;
            return false;
        };
        static const glm::ivec2 N8[8] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1} };
        std::unordered_set<int64_t> on;
        auto kk = [](glm::ivec2 v) { return ((int64_t)v.x << 32) ^ (int64_t)(uint32_t)v.y; };
        std::vector<glm::ivec2> cols;
        for (const Deck& d : decks) {
            if (d.level != k) continue;
            glm::ivec2 lo = d.vlo(), hi = d.vhi();
            for (int z = lo.y; z <= hi.y; z++)
                for (int x = lo.x; x <= hi.x; x++) {
                    const glm::ivec2 v(x, z);
                    if (on.count(kk(v)) || stairwell(k, v) || wallAt(v)) continue;
                    bool rail = false, exit = false;
                    for (int n = 0; n < 8; n++) {
                        const glm::ivec2 u = v + N8[n];
                        if (stairwell(k, u)) {
                            rail = true;
                            for (const Stair& t : stairs) {
                                if (t.level + 1 != k) continue;
                                const int rise = stairRise(t.level), s = t.stepAt(u, rise), last = t.count(rise) - 1;
                                if (s < 0) continue;
                                const int e = t.exitDir();
                                if (e < 0) { if (s >= last - 1) exit = true; continue; }
                                static const glm::ivec2 D[4] = { {1, 0}, {0, 1}, {-1, 0}, {0, -1} };
                                if (s == last && N8[n] == -D[e]) exit = true;   // right behind it: the way off
                            }
                        } else if (n < 4 && !deckAt(u) && !wallAt(u)) rail = true;
                    }
                    if (rail && !exit) { on.insert(kk(v)); cols.push_back(v); }
                }
        }
        for (glm::ivec2 v : cols) {
            bool e = on.count(kk(v + glm::ivec2(1, 0))), w = on.count(kk(v - glm::ivec2(1, 0)));
            bool nn = on.count(kk(v + glm::ivec2(0, 1))), s = on.count(kk(v - glm::ivec2(0, 1)));
            int links = (int)e + (int)w + (int)nn + (int)s;
            bool straight = links == 2 && ((e && w) || (nn && s));
            out.push_back({ v, straight || links > 2 ? 2 : 1 });
        }
        return out;
    }

auto plan::Plan::bounds(glm::ivec2& lo, glm::ivec2& hi, int margin) const -> void {
        lo = glm::ivec2(INT32_MAX); hi = glm::ivec2(INT32_MIN);
        for (const Foundation& f : foundations) { lo = glm::min(lo, f.vlo()); hi = glm::max(hi, f.vhi()); }
        for (const Wall& w : walls) {
            lo = glm::min(lo, glm::min(w.a, w.b) - glm::ivec2(w.thick)); hi = glm::max(hi, glm::max(w.a, w.b) + glm::ivec2(w.thick));
        }
        for (const Pillar& q : pillars) { lo = glm::min(lo, q.at - glm::ivec2(q.size)); hi = glm::max(hi, q.at + glm::ivec2(q.size)); }
        for (const Roof& r : roofs) { lo = glm::min(lo, r.lo() - glm::ivec2(r.overhang)); hi = glm::max(hi, r.hi() + glm::ivec2(r.overhang)); }
        for (const Deck& d : decks) { lo = glm::min(lo, d.vlo()); hi = glm::max(hi, d.vhi()); }
        for (const Fence& f : fences) { lo = glm::min(lo, glm::min(f.a, f.b)); hi = glm::max(hi, glm::max(f.a, f.b)); }
        for (const Farm& f : farms) { lo = glm::min(lo, f.vlo()); hi = glm::max(hi, f.vhi()); }
        for (const Stair& t : stairs) {
            glm::ivec2 l, h;
            t.box(stairRise(t.level), l, h);
            lo = glm::min(lo, l); hi = glm::max(hi, h);
        }
        if (lo.x > hi.x) { lo = hi = glm::ivec2(0); }
        lo -= glm::ivec2(margin); hi += glm::ivec2(margin);
    }

auto plan::Plan::topY() const -> int {
        int t = floorY();
        for (const Wall& w : walls) t = std::max(t, levelY(w.level) + heightOf(w));
        for (const Pillar& q : pillars) t = std::max(t, levelY(q.level) + pillarHeight(q));
        for (const Roof& r : roofs) t = std::max(t, levelY(r.level) + roofBase(r) + r.peak + 1);
        for (const Deck& d : decks) t = std::max(t, levelY(d.level));
        for (const Stair& s2 : stairs) t = std::max(t, levelY(s2.level + 1));
        for (const Fence& f : fences) t = std::max(t, levelY(f.level + 1) + f.height + 1);
        return t;
    }

auto plan::Plan::pillarHeight(const Pillar& q) const -> int {
        if (q.height > 0) return q.height;
        int h = 0;
        for (const Wall& w : walls)
            if (w.level == q.level && w.distance(glm::vec2(q.at) + glm::vec2(0.5f)) <= w.thick * 0.5f + q.size * 0.5f) h = std::max(h, heightOf(w));
        return h > 0 ? h : levelHeight(q.level);
    }

auto plan::Plan::write(std::ostream& o) const -> void {
        o << "plan " << id << " " << origin.x << " " << origin.y << " " << origin.z << " " << floor << " "
          << (palette.empty() ? "-" : palette) << "\n";
        for (const Foundation& f : foundations) o << " f " << f.a.x << " " << f.a.y << " " << f.b.x << " " << f.b.y << "\n";
        for (const Wall& w : walls)
            o << " w " << w.a.x << " " << w.a.y << " " << w.b.x << " " << w.b.y << " " << w.height << " " << w.thick << " "
              << w.paint[0] << " " << w.paint[1] << " " << w.level << "\n";
        for (size_t i = 0; i < walls.size(); i++)
            for (const Opening& h : walls[i].openings)
                o << " h " << i << " " << h.along << " " << h.width << " " << h.height << " " << h.sill << " " << (int)h.fill << " "
                  << (h.door.empty() ? "-" : h.door) << " " << h.doorId << "\n";
        for (const Pillar& q : pillars)
            o << " p " << q.at.x << " " << q.at.y << " " << q.size << " " << (q.round ? 1 : 0) << " " << q.height << " " << q.block << " " << q.level << "\n";
        for (const Roof& r : roofs)
            o << " r " << r.a.x << " " << r.a.y << " " << r.b.x << " " << r.b.y << " " << (int)r.style << " " << r.axis << " " << r.peak << " "
              << r.overhang << " " << r.thick << " " << r.base << " " << r.block << " " << r.level << "\n";
        for (const Deck& d : decks) o << " d " << d.a.x << " " << d.a.y << " " << d.b.x << " " << d.b.y << " " << d.level << "\n";
        for (const Stair& t : stairs) o << " s " << t.at.x << " " << t.at.y << " " << t.dir << " " << t.width << " " << t.level << " " << t.block << " "
                                         << (int)t.shape << " " << t.turn << "\n";
        for (const Fence& f : fences)
            o << " n " << f.a.x << " " << f.a.y << " " << f.b.x << " " << f.b.y << " " << f.level << " " << (int)f.style << " " << f.height << " " << f.block << "\n";
        for (const Farm& f : farms) o << " F " << f.a.x << " " << f.a.y << " " << f.b.x << " " << f.b.y << " " << f.gate << "\n";
        if (!levelH.empty()) { o << " L"; for (int h : levelH) o << " " << h; o << "\n"; }
        if (!rails) o << " R 0\n";
        o << "end\n";
    }

auto plan::Plan::read(std::istream& in, const std::string& head, Plan& p) -> bool {
        std::istringstream h(head);
        std::string k, pal;
        if (!(h >> k >> p.id >> p.origin.x >> p.origin.y >> p.origin.z >> p.floor >> pal) || k != "plan") return false;
        p.palette = pal == "-" ? std::string() : pal;
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream l(line);
            std::string t; l >> t;
            if (t == "end") return true;
            if (t == "f") { Foundation f; l >> f.a.x >> f.a.y >> f.b.x >> f.b.y; p.foundations.push_back(f); }
            else if (t == "w") {
                Wall w; l >> w.a.x >> w.a.y >> w.b.x >> w.b.y >> w.height >> w.thick >> w.paint[0] >> w.paint[1];
                if (!(l >> w.level)) w.level = 0;
                p.walls.push_back(w);
            }
            else if (t == "d") { Deck d; l >> d.a.x >> d.a.y >> d.b.x >> d.b.y >> d.level; p.decks.push_back(d); }
            else if (t == "s") {
                Stair st; int sh = 0, tn = 1;
                l >> st.at.x >> st.at.y >> st.dir >> st.width >> st.level >> st.block;
                if (l >> sh >> tn) { st.shape = (StairShape)std::clamp(sh, 0, (int)StairShape::COUNT - 1); st.turn = tn < 0 ? -1 : 1; }
                p.stairs.push_back(st);
            }
            else if (t == "n") {
                Fence f; int st = 0;
                l >> f.a.x >> f.a.y >> f.b.x >> f.b.y >> f.level >> st >> f.height >> f.block;
                f.style = (FenceStyle)std::clamp(st, 0, (int)FenceStyle::COUNT - 1);
                p.fences.push_back(f);
            }
            else if (t == "F") { Farm f; l >> f.a.x >> f.a.y >> f.b.x >> f.b.y >> f.gate; f.gate &= 3; p.farms.push_back(f); }
            else if (t == "R") { int on = 1; l >> on; p.rails = on != 0; }
            else if (t == "L") { int h; p.levelH.clear(); while (l >> h) p.levelH.push_back(h); }
            else if (t == "h") {
                Opening h; size_t wi = 0; int f = 0;
                l >> wi >> h.along >> h.width >> h.height >> h.sill >> f >> h.door >> h.doorId;
                h.fill = (Fill)std::clamp(f, 0, 2);
                if (h.door == "-") h.door.clear();
                if (wi < p.walls.size()) p.walls[wi].openings.push_back(h);
            }
            else if (t == "r") {
                Roof r; int st = 0;
                l >> r.a.x >> r.a.y >> r.b.x >> r.b.y >> st >> r.axis >> r.peak >> r.overhang >> r.thick >> r.base >> r.block;
                if (!(l >> r.level)) r.level = 0;
                r.style = (RoofStyle)std::clamp(st, 0, (int)RoofStyle::COUNT - 1);
                p.roofs.push_back(r);
            }
            else if (t == "p") {
                Pillar q; int r = 0; l >> q.at.x >> q.at.y >> q.size >> r >> q.height >> q.block;
                if (!(l >> q.level)) q.level = 0;
                q.round = r != 0; p.pillars.push_back(q);
            }
        }
        return true;
    }

auto plan::rooms(const Plan& p, int level) -> Rooms {
    Rooms r;
    p.bounds(r.lo, r.hi, 2);
    r.w = r.hi.x - r.lo.x + 1; r.h = r.hi.y - r.lo.y + 1;
    r.cell.assign((size_t)r.w * r.h, 2);
    for (const Wall& wl : p.walls) {
        if (wl.level != level) continue;
        glm::ivec2 a = glm::min(wl.a, wl.b) - glm::ivec2(wl.thick), b = glm::max(wl.a, wl.b) + glm::ivec2(wl.thick);
        for (int z = std::max(a.y, r.lo.y); z <= std::min(b.y, r.hi.y); z++)
            for (int x = std::max(a.x, r.lo.x); x <= std::min(b.x, r.hi.x); x++)
                if (wl.covers(glm::vec2(x + 0.5f, z + 0.5f))) r.cell[(size_t)((z - r.lo.y) * r.w + (x - r.lo.x))] = 1;
    }
    // outside: everything the edge reaches without crossing a wall
    std::vector<int> stack;
    auto push = [&](int x, int z) {
        size_t i = (size_t)(z * r.w + x);
        if (r.cell[i] != 2) return;
        r.cell[i] = 0; stack.push_back((int)i);
    };
    for (int x = 0; x < r.w; x++) { push(x, 0); push(x, r.h - 1); }
    for (int z = 0; z < r.h; z++) { push(0, z); push(r.w - 1, z); }
    while (!stack.empty()) {
        int i = stack.back(); stack.pop_back();
        int x = i % r.w, z = i / r.w;
        if (x > 0) push(x - 1, z);
        if (x + 1 < r.w) push(x + 1, z);
        if (z > 0) push(x, z - 1);
        if (z + 1 < r.h) push(x, z + 1);
    }
    return r;
}

auto plan::voxels(const Plan& p, const Looks& L) -> Voxels {
    Voxels out;
    const glm::ivec3 o = p.origin;
    const glm::ivec2 N[4] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
    // foundations: from a little under the ground to the floor; their
    // top under a room is the floor
    if (p.hasFoundation()) {
        Rooms r = rooms(p, 0);
        const int y0 = o.y - SINK, yTop = p.floorY() - 1;
        std::unordered_set<int64_t> seen;
        for (const Foundation& f : p.foundations) {
            glm::ivec2 lo = f.vlo(), hi = f.vhi();
            for (int z = lo.y; z <= hi.y; z++)
                for (int x = lo.x; x <= hi.x; x++) {
                    if (!seen.insert(key(x, 0, z)).second) continue;
                    bool room = r.at({ x, z }) == 2;
                    for (int y = y0; y <= yTop; y++)
                        out[key(o.x + x, y, o.z + z)] = (y == yTop && room && L.floor) ? L.floor : L.base;
                }
        }
    }
    // storey by storey: its deck (above the ground floor), walls, openings, pillars
    const int levels = p.levelCount();
    for (int lv = 0; lv < levels; lv++) {
        const int wy = p.levelY(lv);
        bool any = false;
        for (const Wall& w : p.walls) any = any || w.level == lv;
        Rooms r = any ? rooms(p, lv) : Rooms();
        for (const Deck& d : p.decks) {
            if (d.level != lv) continue;
            glm::ivec2 lo = d.vlo(), hi = d.vhi();
            for (int z = lo.y; z <= hi.y; z++)
                for (int x = lo.x; x <= hi.x; x++) {
                    if (p.stairwell(lv, { x, z })) continue;
                    for (int y = wy - DECK; y < wy; y++) out[key(o.x + x, y, o.z + z)] = L.floor ? L.floor : L.base;
                }
        }
        // walls: each column it covers, the face by what's beside it
        for (const Wall& wl : p.walls) {
            if (wl.level != lv) continue;
            glm::ivec2 a = glm::min(wl.a, wl.b) - glm::ivec2(wl.thick), b = glm::max(wl.a, wl.b) + glm::ivec2(wl.thick);
            for (int z = a.y; z <= b.y; z++)
                for (int x = a.x; x <= b.x; x++) {
                    glm::vec2 c(x + 0.5f, z + 0.5f);
                    if (!wl.covers(c)) continue;
                    // beside outside ground (an outer face), a room (an inner one), or neither (the core)
                    bool outside = false, inside = false;
                    for (glm::ivec2 n : N) {
                        uint8_t k = r.at(glm::ivec2(x, z) + n);
                        outside = outside || k == 0;
                        inside = inside || k == 2;
                    }
                    uint16_t own = wl.paint[wl.side(c)];
                    uint16_t id = outside ? (own ? own : L.fill) : inside ? (own ? own : L.paint) : L.fill;
                    // a wall along a roof's edge goes up to its underside (a gable end)
                    const int wallTop = p.wallTop(wl, { x, z });
                    for (int y = wy; y < wy + wallTop; y++) {
                        int64_t k = key(o.x + x, y, o.z + z);
                        // where walls cross, an outer face wins over a core
                        auto it = out.find(k);
                        if (it == out.end() || it->second == L.fill || !outside) out[k] = id;
                    }
                }
        }
        // openings: their holes cut through their own wall (not a wall
        // crossing it), a frame round each, glass in a window's middle.
        // A frame shows over a wall crossing it too: the crossing wall's
        // plain voxels never cut a frame short (2026-11-28)
        for (size_t wi = 0; wi < p.walls.size(); wi++) {
            const Wall& wl = p.walls[wi];
            if (wl.level != lv || wl.openings.empty()) continue;
            glm::ivec2 a = glm::min(wl.a, wl.b) - glm::ivec2(wl.thick), b = glm::max(wl.a, wl.b) + glm::ivec2(wl.thick);
            for (int z = a.y; z <= b.y; z++)
                for (int x = a.x; x <= b.x; x++) {
                    glm::vec2 c(x + 0.5f, z + 0.5f);
                    if (!wl.covers(c)) continue;
                    bool other = false;
                    for (size_t j = 0; j < p.walls.size() && !other; j++) other = j != wi && p.walls[j].level == lv && p.walls[j].covers(c);
                    float t = wl.along(c);
                    if (wl.openingAt(t) < 0) continue;
                    bool middle = wl.distance(c) <= 0.51f;
                    for (const Opening& h : wl.openings)
                        for (int y = h.sill - 1; y <= h.sill + h.height; y++) {
                            if (y < 0 || y >= p.wallTop(wl, { x, z })) continue;
                            int64_t k = key(o.x + x, wy + y, o.z + z);
                            if (h.holds(t, y)) {
                                if (other) continue;                     // (not through the wall crossing it)
                                if (h.fill == Fill::Window && middle && L.glass) out[k] = L.glass;
                                else out.erase(k);
                            } else if (h.frames(t, y) && L.frame) out[k] = L.frame;
                        }
                }
        }
        // pillars: through whatever's there, from the floor up
        for (const Pillar& q : p.pillars) {
            if (q.level != lv) continue;
            int h = p.pillarHeight(q), rr = q.size / 2 + 1;
            uint16_t id = q.block ? q.block : (L.post ? L.post : L.fill);
            for (int z = q.at.y - rr; z <= q.at.y + rr; z++)
                for (int x = q.at.x - rr; x <= q.at.x + rr; x++) {
                    if (!q.covers({ x, z })) continue;
                    for (int y = wy; y < wy + h; y++) out[key(o.x + x, y, o.z + z)] = id;
                }
        }
    }
    // stairs: solid steps from their level's floor to the next's (the deck
    // above is cut away over them)
    for (const Stair& t : p.stairs) {
        const int rise = p.stairRise(t.level), wy = p.levelY(t.level);
        const uint16_t id = t.block ? t.block : (L.floor ? L.floor : L.base);
        glm::ivec2 lo, hi;
        t.box(rise, lo, hi);
        for (int z = lo.y; z <= hi.y; z++)
            for (int x = lo.x; x <= hi.x; x++) {
                int st = t.stepAt({ x, z }, rise);
                if (st < 0) continue;
                const int top = t.top(st, rise);
                for (int y = wy; y < wy + top; y++) out[key(o.x + x, y, o.z + z)] = id;
            }
    }
    // fences and railings
    for (const Fence& f : p.fences) {
        const std::vector<glm::ivec2> cols = f.columns();
        const int n = (int)cols.size(), wy = p.levelY(f.level);
        const uint16_t board = f.block ? f.block : (L.frame ? L.frame : L.fill), post = f.block ? f.block : (L.post ? L.post : board);
        for (int i = 0; i < n; i++) {
            const glm::ivec2 v = cols[(size_t)i];
            const int foot = wy + p.footAt(f.level, v);
            for (int y = 0; y <= f.height; y++) {
                int k = f.at(i, n, y);
                if (k) out[key(o.x + v.x, foot + y, o.z + v.y)] = k == 1 ? post : board;
            }
        }
    }
    // farms: the plots' soil and paths at the ground, a picket fence round
    // them with a gate gap (posts either side of it)
    for (const Farm& fm : p.farms) {
        const glm::ivec2 lo = fm.vlo(), hi = fm.vhi();
        const int gy = o.y - 1;
        const uint16_t soilB = L.farmland ? L.farmland : L.base, pathB = L.path ? L.path : L.base;
        for (int z = lo.y; z <= hi.y; z++) for (int x = lo.x; x <= hi.x; x++) {
            out[key(o.x + x, gy, o.z + z)] = Farm::soil({ x, z }) ? soilB : pathB;
            out[key(o.x + x, gy - 1, o.z + z)] = pathB;
        }
        const uint16_t board = L.frame ? L.frame : L.fill, post = L.post ? L.post : board;
        // the ring, corner to corner; the gate: 3 voxels open in the middle of its side
        const glm::ivec2 c[4] = { lo, { hi.x, lo.y }, hi, { lo.x, hi.y } };
        const int sideOf[4] = { 0, 1, 2, 3 };   // edge k runs c[k] -> c[k+1]: N, E, S, W
        for (int k = 0; k < 4; k++) {
            Fence f; f.a = c[k]; f.b = c[(k + 1) & 3]; f.style = FenceStyle::Picket; f.height = 9;
            const std::vector<glm::ivec2> cols = f.columns();
            const int n = (int)cols.size(), mid = n / 2;
            for (int i = 0; i < n; i++) {
                const bool gap = sideOf[k] == fm.gate && std::abs(i - mid) <= 1;
                const bool gatePost = sideOf[k] == fm.gate && std::abs(i - mid) == 2;
                if (gap) continue;
                for (int y = 0; y <= f.height; y++) {
                    int kind = gatePost ? (y <= f.height ? 1 : 0) : f.at(i, n, y);
                    if (kind) out[key(o.x + cols[(size_t)i].x, o.y + y, o.z + cols[(size_t)i].y)] = kind == 1 ? post : board;
                }
            }
        }
    }
    // the plan's own railings (posts at ends and corners, balusters with a gap between)
    for (int lv = 1; lv < p.levelCount(); lv++) {
        const int wy = p.levelY(lv), h = Plan::RAIL_H;
        const uint16_t board = L.frame ? L.frame : L.fill, post = L.post ? L.post : board;
        for (const auto& [v, kind] : p.railColumns(lv))
            for (int y = 0; y < h; y++) {
                uint16_t id = 0;
                if (kind == 1) id = post;
                else if (y == h - 1 || y == 0) id = board;
                else if (((v.x + v.y) & 1) == 0) id = board;
                if (id) out[key(o.x + v.x, wy + y, o.z + v.y)] = id;
            }
    }
    // roofs: a slab over each column, thick enough to close the steps
    // between it and its neighbours. Where two roofs overlap (a wing's
    // running into the main one) only the higher shows there, so they
    // meet in valleys instead of one poking through the other
    // (Claude, 2026-11-27)
    std::vector<int> roofBy;
    std::vector<std::vector<glm::vec3>> roofF;
    for (const Roof& rf : p.roofs) { roofBy.push_back(p.levelY(rf.level) + p.roofBase(rf)); roofF.push_back(rf.facets()); }
    for (size_t ri = 0; ri < p.roofs.size(); ri++) {
        const Roof& rf = p.roofs[ri];
        const uint16_t id = rf.block ? rf.block : (L.roof ? L.roof : L.fill);
        const int by = roofBy[ri];
        glm::ivec2 lo = rf.lo() - glm::ivec2(rf.overhang), hi = rf.hi() + glm::ivec2(rf.overhang);
        const std::vector<glm::vec3>& F = roofF[ri];
        auto topOf = [&](glm::ivec2 v) { return (int)std::floor(Roof::at(F, glm::vec2(v) + 0.5f) + 1e-3f); };
        auto under = [&](glm::ivec2 v, int worldTop) {
            for (size_t rj = 0; rj < p.roofs.size(); rj++) {
                if (rj == ri || !p.roofs[rj].over(v)) continue;
                int t2 = roofBy[rj] + (int)std::floor(Roof::at(roofF[rj], glm::vec2(v) + 0.5f) + 1e-3f);
                if (t2 > worldTop) return true;
            }
            return false;
        };
        for (int z = lo.y; z <= hi.y; z++)
            for (int x = lo.x; x <= hi.x; x++) {
                int t = topOf({ x, z });
                if (under({ x, z }, by + t)) continue;
                int low = t - rf.thick + 1;
                for (glm::ivec2 n : N) {
                    glm::ivec2 q(x + n.x, z + n.y);
                    if (rf.over(q)) low = std::min(low, topOf(q) - rf.thick + 2);
                }
                for (int y = low; y <= t; y++) out[key(o.x + x, by + y, o.z + z)] = id;
            }
    }
    return out;
}
