// Serpent.h's function bodies
#include "Serpent.h"
#include "../physics/IPhysics.h"
#include "../voxel/Voxel.h"

namespace {
constexpr float TRACK = 0.75f;              // voxels between two points of the head's track
constexpr float PI2 = 6.2831853f;
glm::vec3 flat(glm::vec3 v) { v.y = 0; const float l = glm::length(v); return l > 1e-4f ? v / l : glm::vec3(0, 0, 1); }
// a turned toward b until they're within that cosine of each other
glm::vec3 within(glm::vec3 a, glm::vec3 b, float c) {
    const float d = glm::dot(a, b); if (d >= c) return a;
    glm::vec3 o = a - b * d; const float l = glm::length(o);
    o = l > 1e-3f ? o / l : glm::normalize(glm::cross(b, glm::vec3(0.31f, 0.2f, 0.93f)));
    return b * c + o * std::sqrt(1.0f - c * c);
}
float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }
}

auto Serpent::findWater(const IPhysics& ph, glm::vec3 p) -> bool {
    int x0 = (int)std::floor(p.x), z0 = (int)std::floor(p.z);
    if (!ph.columnLoaded(x0, z0)) return false;
    auto wet = [&](int x, int y, int z) { return ph.blockAt(x, y, z) == BLOCK_WATER; };
    int top = INT32_MIN;
    for (int d = 0; d < 80 && top == INT32_MIN; d++) for (int y : { (int)p.y - d, (int)p.y + d }) if (wet(x0, y, z0)) { top = y; break; }
    if (top == INT32_MIN && waited % 30 == 0)                               // (the nearest there is, then: a lake's worth of it, not a puddle)
        for (int r = 6; r < 260 && top == INT32_MIN; r += 6) for (int a = 0; a < 24 && top == INT32_MIN; a++) {
            const int x = (int)std::floor(p.x + std::cos(PI2 * a / 24) * r), z = (int)std::floor(p.z + std::sin(PI2 * a / 24) * r);
            if (!ph.columnLoaded(x, z)) continue;
            for (int y = (int)p.y + 12; y > (int)p.y - 50; y--) if (wet(x, y, z)) { if (wet(x, y - 5, z)) { top = y; x0 = x; z0 = z; } break; }
        }
    waited++;
    if (top == INT32_MIN) return false;
    while (wet(x0, top + 1, z0)) top++;
    // how far the water goes each way, deep enough to hide in; the middle moved to its middle, twice
    glm::vec2 c((float)x0, (float)z0); float least = 0; bool dark = false; shore.assign(24, 0.0f);
    for (int pass = 0; pass < 9; pass++) {
        glm::vec2 sum(0.0f); least = 1e9f; dark = false;
        for (int a = 0; a < 24; a++) {
            const glm::vec2 d(std::cos(PI2 * a / 24), std::sin(PI2 * a / 24)); float r = 0;
            while (r < 260.0f) {
                const glm::vec2 q = c + d * (r + 4.0f); const int x = (int)std::floor(q.x), z = (int)std::floor(q.y);
                if (!ph.columnLoaded(x, z)) { dark = true; break; }
                if (!wet(x, top, z) || !wet(x, top - 2, z)) break;       // (it slides over the shallows)
                r += 4.0f;
            }
            sum += d * r; least = std::min(least, r); shore[(size_t)a] = r;
        }
        if (pass < 8) { const glm::vec2 n = c + sum / 12.0f * 0.5f; if (wet((int)std::floor(n.x), top, (int)std::floor(n.y))) c = n; }
    }
    if (dark && waited < 60 * 15) return false;                             // (some of it not here yet)
    middle = glm::vec3(c.x, (float)top + 1.0f, c.y);
    reach = std::max(12.0f, least - 6.0f);
    broad = 0.0f; for (float r : shore) broad += r / 24.0f;
    broad = std::max(reach, broad - 6.0f);
    int bed = top; while (bed > top - 60 && wet((int)std::floor(c.x), bed - 1, (int)std::floor(c.y))) bed--;
    floor = (float)bed;
    found = true;
    return true;
}

auto Serpent::edge(glm::vec2 w) const -> float {
    if (!roams || shore.size() != 24 || glm::length(w) < 1e-3f) return reach;
    const float a = std::atan2(w.y, w.x) / PI2 * 24.0f, f = a - std::floor(a); const int i = ((int)std::floor(a) % 24 + 24) % 24;
    const float r0 = shore[(size_t)i], r1 = shore[(size_t)(i + 1) % 24];
    return std::max(12.0f, std::min(glm::mix(r0, r1, f), std::min(r0, r1) + 20.0f) - 6.0f);        // (not cut across a headland between two of them)
}

auto Serpent::inWater(glm::vec3 p, float margin) const -> glm::vec3 {
    glm::vec2 d(p.x - middle.x, p.z - middle.z); const float l = glm::length(d), r = std::max(4.0f, edge(d) - margin);
    if (l > r) { d *= r / l; p.x = middle.x + d.x; p.z = middle.z + d.y; }
    return p;
}

auto Serpent::retrack(const ChainBody& b) -> void {
    track.clear();
    for (size_t i = 0; i + 1 < b.at.size(); i++) {
        const int n = std::max(1, (int)std::lround(glm::length(b.at[i + 1] - b.at[i]) / TRACK));
        for (int k = 0; k < n; k++) track.push_back(mark(b, glm::mix(b.at[i], b.at[i + 1], (float)k / n)));
    }
    track.push_back(mark(b, b.at.back()));
}

auto Serpent::mark(const ChainBody& b, glm::vec3 p) const -> Mark { return { p, ground ? ground(p) + b.def.girth + 0.5f : -1e9f }; }

auto Serpent::lead(ChainBody& b, glm::vec3 head) -> void {
    if (track.empty()) retrack(b);
    for (float l = glm::length(head - track.front().p); l >= TRACK; l = glm::length(head - track.front().p))
        track.push_front(mark(b, track.front().p + (head - track.front().p) * (TRACK / l)));
    b.at[0] = head;
    // each joint where the track first gets a step away from the one before (straight across, so a bone's always as long)
    size_t j = 1; const size_t n = b.at.size(); const float L = b.def.step;
    float was = 0;
    for (size_t k = 0; k < track.size() && j < n; k++) {
        const float d = glm::length(track[k].p - b.at[j - 1]);
        if (d >= L && k > 0) { b.at[j] = glm::mix(track[k - 1].p, track[k].p, d > was ? std::clamp((L - was) / (d - was), 0.0f, 1.0f) : 1.0f); j++; was = glm::length(track[k].p - b.at[j - 1]); }
        else was = d;
    }
    for (; j < n; j++) {                    // (the track's shorter than it is: drawn along after)
        const glm::vec3 d = b.at[j] - b.at[j - 1]; const float l = glm::length(d);
        b.at[j] = b.at[j - 1] + (l > 1e-4f ? d / l : -b.look) * b.def.step;
    }
    unfold(b);
    const size_t keep = (size_t)(b.def.step * (float)n / TRACK) * 2;
    while (track.size() > keep) track.pop_back();
}

auto Serpent::steer(ChainBody& b, glm::vec3 dest, float speed, float y, float dt) -> void {
    // turned toward it no faster than it can, weaving as it goes
    const glm::vec3 want = flat(dest - b.at[0]);
    const float cur = std::atan2(way.x, way.z), aimA = std::atan2(want.x, want.z) + 0.38f * std::sin(swum / 34.0f);
    const float turn = b.def.turn * std::max(1.0f, speed / b.def.speed) * dt;
    const float a = cur + std::clamp(std::remainder(aimA - cur, PI2), -turn, turn);
    way = glm::vec3(std::sin(a), 0, std::cos(a));
    glm::vec3 p = b.at[0] + way * speed * dt;
    {   // (back over its water from wherever a strike left it, no faster than it swims)
        const glm::vec2 c(p.x - middle.x, p.z - middle.z); const float r = glm::length(c), was = glm::length(glm::vec2(b.at[0].x - middle.x, b.at[0].z - middle.z));
        const float most = std::max(edge(c) + 10.0f, was - speed * 0.3f * dt);
        if (r > most) { p.x = middle.x + c.x * most / r; p.z = middle.z + c.y * most / r; }
    }
    if (t <= dt * 1.5f) climb = b.along(b.at, 0).y * speed;            // (on the way its line already goes)
    climb += (std::clamp((y - b.at[0].y) * 3.5f, -speed * 0.9f, speed * 0.9f) - climb) * std::min(1.0f, dt * 2.8f);
    p.y = b.at[0].y + climb * dt;
    swum += speed * dt;
    const glm::vec3 d = p - b.at[0];
    if (glm::length(d) > 1e-4f) b.look = glm::normalize(glm::mix(b.look, glm::normalize(d), std::min(1.0f, dt * 9.0f)));
    lead(b, p);
}

auto Serpent::raised(ChainBody& b, glm::vec3 head, float dt) -> void {
    const int n = necks(b); const float L = b.def.step;
    base += (baseTo - base) * std::min(1.0f, dt * 2.5f);
    // never further off than its neck is long
    glm::vec3 d = head - base; const float most = L * (float)n * 0.97f, l = glm::length(d);
    if (l > most) head = base + d * (most / l);
    // the neck eased toward a swan's curve (up out of the water, then over toward the head), then made the right length from
    // both ends in turn
    const glm::vec3 up1 = base + glm::vec3(0, L * n * 0.45f, 0) - flat(b.look) * 12.0f, up2 = head - b.look * (L * 3.0f) - glm::vec3(0, L * 0.6f, 0);
    const float k = std::min(1.0f, dt * 7.0f);
    for (int i = 1; i < n; i++) {
        const float u = 1.0f - (float)i / n, v = 1 - u;
        b.at[(size_t)i] = glm::mix(b.at[(size_t)i], base * (v * v * v) + up1 * (3 * v * v * u) + up2 * (3 * v * u * u) + head * (u * u * u), k);
    }
    // the coils behind: about their places as it reared, a wave running back through them
    for (size_t i = (size_t)n + 1; i < b.at.size() && i < still.size(); i++) {
        const float w = std::min(1.0f, (float)(i - n) / 3.0f), ph = (float)i * 0.75f - t * 2.4f;
        const glm::vec3 s = flat(still[i - 1] - still[i]);
        const glm::vec3 want = still[i] + w * (glm::vec3(0, ashore ? 0.0f : 4.5f * std::sin(ph), 0) + glm::vec3(s.z, 0, -s.x) * (3.5f * std::cos(ph * 0.8f)));
        b.at[i] = glm::mix(b.at[i], want, std::min(1.0f, dt * 4.0f));
    }
    b.at[(size_t)n] = base;
    b.at[0] = head;
    straighten(b, n);
}

// The whole line made to its lengths and no sharper bent than a spine goes (so spare length makes a curve, not a crease),
// the head held, the neck's root nearly; then once more from the head down, so every bone is just as long as it is
auto Serpent::straighten(ChainBody& b, int root) -> void {
    const int n = (int)b.at.size(); const float L = b.def.step, open = 1.72f * L;       // (two bones apart: about 60 degrees at most)
    auto apart = [&](int i, int j, float want, bool least) {
        glm::vec3 e = b.at[(size_t)j] - b.at[(size_t)i]; float l = glm::length(e);
        if (least && l >= want) return;
        if (l < 1e-3f) { e = glm::vec3(0.3f, 1, 0.2f); l = glm::length(e); }
        const float wi = i == 0 ? 0.0f : i == root ? 0.15f : 1.0f, wj = j == root ? 0.15f : 1.0f;
        e *= (want - l) / (l * (wi + wj));
        b.at[(size_t)i] -= e * wi; b.at[(size_t)j] += e * wj;
    };
    // the neck leaves the back of the skull, and nothing further down comes into the head
    const float clear = b.def.girth + b.def.head.x + 1.0f;
    auto skull = [&] {
        glm::vec3 d = b.at[0] - b.at[1]; const float l = glm::length(d); d = l > 1e-3f ? d / l : b.look;
        b.at[1] = b.at[0] - within(d, b.look, 0.6f) * L;
        const glm::vec3 a = b.at[0], s = b.look * (b.def.headAhead + b.def.head.z * 0.8f);
        for (int i = 3; i < n; i++) {
            const glm::vec3 q = a + s * std::clamp(glm::dot(b.at[(size_t)i] - a, s) / glm::dot(s, s), 0.0f, 1.0f);
            glm::vec3 o = b.at[(size_t)i] - q; const float r = glm::length(o);
            if (r >= clear) continue;
            o = r > 0.5f ? o / r : -b.up[0];                 // (right in it: out by its throat)
            b.at[(size_t)i] = q + o * clear;
        }
    };
    for (int it = 0; it < 14; it++) {
        skull();
        for (int i = 0; i + 2 < n; i++) apart(i, i + 2, open, true);
        for (int i = 0; i + 1 < n; i++) apart(i, i + 1, L, false);
    }
    unfold(b);
}

// From the head down: every bone just as long as it is, and none bent past what a spine does
auto Serpent::unfold(ChainBody& b) -> void {
    const int n = (int)b.at.size(); const float L = b.def.step;
    for (int i = 1; i < n; i++) {
        glm::vec3 e = b.at[(size_t)i] - b.at[(size_t)i - 1]; const float l = glm::length(e);
        e = l > 1e-4f ? e / l : glm::vec3(0, 1, 0);
        if (i == 1) e = -within(-e, b.look, 0.5f);
        if (i > 1) {                        // (and never past that bend)
            const glm::vec3 f = glm::normalize(b.at[(size_t)i - 1] - b.at[(size_t)i - 2]); const float c = glm::dot(e, f);
            if (c < 0.42f) { glm::vec3 a = e - f * c; const float m = glm::length(a); a = m > 1e-3f ? a / m : glm::normalize(glm::cross(f, glm::vec3(0.2f, 0.3f, 1))); e = f * 0.42f + a * 0.9075f; }
        }
        b.at[(size_t)i] = b.at[(size_t)i - 1] + e * L;
    }
}

// Nothing of it in the ground: a bone too low is lifted onto it, and the ones behind drawn after so none is stretched
// (Eddie, 2026-12-21: "it does sometimes swim into the sand")
auto Serpent::offGround(ChainBody& b) -> void {
    if (!ground) return;
    const int n = (int)b.at.size(); const float L = b.def.step;
    for (int i = 0; i < n; i++) {
        glm::vec3& p = b.at[(size_t)i];
        const float r = (i == 0 ? b.def.head.y : b.thick(i)) + 0.3f;
        // (in a wall or a trunk: back where it was, never up it)
        if (i < (int)b.was.size() && ground(p) - (p.y - r) > 15.0f && ground(b.was[(size_t)i]) - (p.y - r) < 15.0f) { p.x = b.was[(size_t)i].x; p.z = b.was[(size_t)i].z; }
        for (int it = 0; it < 4; it++) {
            const float g = ground(p) + r;
            if (p.y >= g || g - p.y > 24.0f) break;
            p.y = g;
            if (i == 0 || it == 3) break;
            // the bone made its length again, level enough to stay up there
            glm::vec3 e = p - b.at[(size_t)i - 1]; const float up = std::clamp(e.y, -L * 0.95f, L * 0.95f), h = glm::length(glm::vec2(e.x, e.z));
            const float want = std::sqrt(L * L - up * up);
            const glm::vec3 f = h > 1e-3f ? glm::vec3(e.x / h, 0, e.z / h) : -flat(b.look);
            p = b.at[(size_t)i - 1] + f * want + glm::vec3(0, up, 0);
        }
        if (i + 1 < n) {
            glm::vec3 e = b.at[(size_t)i + 1] - p; const float l = glm::length(e);
            if (std::fabs(l - L) > 0.02f) b.at[(size_t)i + 1] = p + (l > 1e-4f ? e / l : -flat(b.look)) * L;
        }
    }
}

auto Serpent::emerge(ChainBody& b, glm::vec3 bobber, glm::vec3 fisher) -> void {
    // its body the way there's most water, away from them if it can be
    const glm::vec3 off = -flat(fisher - bobber); const float L = b.def.step, len = L * (float)(b.def.joints - 1);
    glm::vec3 back = off; float best = -1e9f;
    for (int k = 0; k < 24; k++) {
        const float a = PI2 * (float)k / 24.0f; const glm::vec3 d(std::sin(a), 0, std::cos(a));
        float wet = 0;
        for (float r = 0; r <= len; r += 9.0f) { const glm::vec3 q = bobber + d * r; if (!ground || ground(glm::vec3(q.x, middle.y, q.z)) < middle.y - 2.0f) wet += 1.0f; else break; }
        const float w = wet + 6.0f * glm::dot(d, off);
        if (w > best) { best = w; back = d; }
    }
    const float bed = ground ? ground(glm::vec3(bobber.x, middle.y, bobber.z)) : floor;
    b.lay(glm::vec3(bobber.x, std::max(bed + b.def.head.y + 0.5f, middle.y - 9.0f), bobber.z), -back);
    for (int k = 0; k < 3; k++) { offGround(b); unfold(b); }
    b.was = b.at;
    track.clear(); way = -back; ashore = homeward = launched = false; landT = homeT = unseen = 0;
    hunting = sees = true; prey = fisher; next = 1.0f; go(Move::Rise);
}

auto Serpent::goHome(ChainBody& b) -> void {
    b.lay(middle - glm::vec3(0, 6, 0), glm::vec3(0, 0, 1));
    track.clear(); ashore = homeward = hunting = false; homeT = landT = 0; way = glm::vec3(0, 0, 1); next = 3.0f; go(Move::Swim);
}

// Over the land: its head just off it, the body along behind in wide bends, round whatever's too tall to climb
auto Serpent::crawl(ChainBody& b, glm::vec3 dest, float speed, float dt) -> void {
    const glm::vec3 want = flat(dest - b.at[0]);
    const float cur = std::atan2(way.x, way.z), here = ground ? ground(b.at[0]) : middle.y;
    float aimA = std::atan2(want.x, want.z) + 0.75f * std::sin(swum / 13.0f);
    auto clear = [&](float a) {
        const glm::vec3 f(std::sin(a), 0, std::cos(a)), r(f.z, 0, -f.x);
        for (float d : { 16.0f, 27.0f }) for (float o : { -8.0f, 0.0f, 8.0f }) {
            const float g = ground(glm::vec3(b.at[0].x, here, b.at[0].z) + f * d + r * o) - here;
            if (g > 7.0f + d * 0.35f || g < -30.0f) return false;
        }
        return true;
    };
    float k = 1.0f;
    if (ground && !clear(aimA)) {
        bool found = false;
        for (float o : { 0.5f, 1.0f, 1.5f, 2.1f }) for (float sg : { side, -side }) if (!found && clear(aimA + o * sg)) { aimA += o * sg; side = sg; found = true; }
        k = found ? 0.8f : 0.4f;
    }
    const float turn = b.def.turn * 1.4f * dt;             // (a loop wide enough for its own body)
    const float a = cur + std::clamp(std::remainder(aimA - cur, PI2), -turn, turn);
    way = glm::vec3(std::sin(a), 0, std::cos(a));
    glm::vec3 p = b.at[0] + way * (speed * k * dt);
    if (const glm::vec3 r(way.z, 0, -way.x), q(p.x, here, p.z); ground && (ground(q + way * 9.0f) - here > 11.0f || ground(q + r * 7.0f + way * 4.0f) - here > 11.0f || ground(q - r * 7.0f + way * 4.0f) - here > 11.0f)) p = b.at[0];       // (a wall: it doesn't go up it, it turns)
    const float low = std::max(ground ? ground(p) : middle.y, middle.y - 6.0f) + b.def.head.y + 1.0f;
    p.y = b.at[0].y + std::clamp(low - b.at[0].y, -40.0f * dt, 40.0f * dt);
    swum += speed * k * dt;
    b.look = glm::normalize(glm::mix(b.look, way + glm::vec3(0, std::clamp((low - b.at[0].y) * 0.05f, -0.4f, 0.4f), 0), std::min(1.0f, dt * 8.0f)));
    lead(b, p);
}

auto Serpent::tick(ChainBody& b, float dt, const std::function<float()>& rng) -> void {
    if (b.at.empty()) return;
    b.was = b.at; b.lookWas = b.look; b.hitAge += dt;
    t += dt;
    biting = slamming = false;
    const float top = middle.y, haste = angry ? 1.3f : 1.0f, L = b.def.step, deep = std::max((ground ? ground(b.at[0]) : floor) + b.def.head.y + 0.5f, top - 24.0f);
    const bool onShore = ground && hunting && ground(prey + glm::vec3(0, 4, 0)) > top - 5.0f;       // whom it's after is out of the water
    // what of its track hangs in the air over the land comes down onto it (a launch's arc, once it's through)
    if (move != Move::Launch && move != Move::Breach)
        for (Mark& m : track) if (onLand(m) || (ashore && m.p.y > top + 10.0f)) m.p.y = std::max(onLand(m) ? m.low : top - 4.0f, m.p.y - 60.0f * dt);
    if (ashore) landT += dt;
    float jaw = 0.0f, fins = 0.35f + 0.15f * std::sin(swum / 9.0f);
    const bool water = b.def.water(), fond = !hunting && company;
    if (hunting) peek = false;
    const glm::vec3 eye = peek || fond ? friendAt : prey;
    const float high = peek ? 21.0f : b.def.rise;           // (only looking: not so far out)
    const glm::vec3 toPrey = flat(eye - b.at[0]);
    // its neck pinned where it is, then drawn up to just under the water below its head
    auto pin = [&](glm::vec3 under) {
        still = b.at; base = b.at[(size_t)necks(b)];
        if (ashore) { baseTo = base; return; }
        baseTo = under; baseTo.y = std::max(deep, top - 26.0f);
        // (as far behind as leaves the neck little slack)
        const float len = L * (float)b.def.neck * (peek ? 0.6f : 0.86f), up = top + high - baseTo.y;
        baseTo -= flat(b.look) * std::sqrt(std::max(0.0f, len * len - up * up));
        const float y = baseTo.y; baseTo = inWater(baseTo, 26.0f); baseTo.y = y; if (water && ground) baseTo.y = std::max(y, ground(baseTo) + b.def.girth + 2.0f);         // (off the shore: room to turn away after)
    };
    // (room to rear up in: none of its own coils where its head would come out)
    auto open = [&](size_t from, float pad = 14.0f) {
        for (float a : { 8.0f, 20.0f, 32.0f }) {
            const glm::vec3 q = b.at[0] + way * a;
            for (size_t i = from; i < b.at.size(); i++) if (glm::length(glm::vec2(b.at[i].x - q.x, b.at[i].z - q.z)) < b.def.girth * 2.0f + pad) return false;
        }
        return true;
    };
    homeT = homeward ? homeT + dt : 0.0f;
    switch (move) {
    case Move::Swim: {
        // round and round: its home when there's no one, else its prey; in humps
        const glm::vec3 c = hunting ? inWater(prey, !water ? 0.0f : onShore ? 76.0f : 20.0f) : fond ? inWater(friendAt, ground && ground(friendAt + glm::vec3(0, 4, 0)) > top - 5.0f ? 66.0f : 12.0f) : middle;       // (a calm one's rounds are all in the water)
        const float ring = std::min(hunting ? (water ? 68.0f : 58.0f) : fond ? 50.0f : (roams ? broad : reach) * 0.65f, (roams ? broad : reach) * 0.8f);
        glm::vec3 r = b.at[0] - c; r.y = 0; r = glm::length(r) > 1 ? glm::normalize(r) : glm::vec3(1, 0, 0);
        const float ang = side * 0.55f, cs = std::cos(ang), sn = std::sin(ang);
        const glm::vec3 on(r.x * cs - r.z * sn, 0, r.x * sn + r.z * cs);
        const float amp = hunting && !water ? 16.0f : b.def.calm ? 9.0f : 12.0f;
        const float y = top - 7.0f + amp * std::sin(swum / (hunting ? 24.0f : 22.0f));
        glm::vec3 to2 = inWater(c + on * ring, 4.0f);
        // (going round and never placed for anything: straight at them, till it is)
        if (water && hunting && t > next + 5.0f) to2 = inWater(prey, 28.0f);
        if (fond && t > next + 6.0f) to2 = inWater(friendAt, 28.0f);
        steer(b, to2, hunting ? b.def.fast * 0.8f * haste : b.def.speed, std::max(deep, y), dt);
        slamming = hunting && !water;
        // someone by its water: up it comes for a look, now and then
        if (fond && t > next) {
            const float d = glm::length(glm::vec2(friendAt.x - b.at[0].x, friendAt.z - b.at[0].z));
            if (d < 95.0f && d > 24.0f && glm::dot(way, toPrey) > 0.1f && b.at[0].y < top + 2.0f && open(5, 3.0f)) { peek = true; go(Move::Rise); }
            else next = t + 0.4f;
            break;
        }
        if (hunting && water && sees && t > next) {
            const float d = glm::length(glm::vec2(prey.x - b.at[0].x, prey.z - b.at[0].z));
            const glm::vec3 root = b.at[b.at.size() - 10]; const float tail = glm::length(glm::vec2(prey.x - root.x, prey.z - root.z));
            const glm::vec2 out(prey.x - middle.x, prey.z - middle.z); const bool offshore = glm::length(out) < edge(out) - 12.0f;
            // what it means to do, held to for a while; past that, whatever it's placed for
            const bool canWhirl = !onShore && offshore && broad > 55.0f && did != Plan::Whirl;
            if (plan == Plan::None) { const float r = rng(); plan = canWhirl && r < 0.45f ? Plan::Whirl : did != Plan::Sweep && r > 0.70f ? Plan::Sweep : Plan::Rise; }
            const bool any = t > next + 4.0f;
            auto start = [&](Plan p) { did = p; plan = Plan::None; };
            if (canWhirl && (any || plan == Plan::Whirl)) {
                start(Plan::Whirl);
                aim = glm::vec3(prey.x, top, prey.z); casts.push_back({ Cast::Whirl, aim, toPrey, 0.6f }); go(Move::Whirl);
            } else if ((any || plan == Plan::Sweep) && tail > 28.0f && tail < 76.0f) { start(Plan::Sweep); still = b.at; side = rng() < 0.5f ? 1.0f : -1.0f; from = prey; go(Move::Sweep); }
            else if ((any || plan == Plan::Rise) && glm::dot(way, toPrey) > 0.1f && d > 30.0f && d < 118.0f && b.at[0].y < top + 4.0f && open(5, 6.0f)) { start(Plan::Rise); from = b.at[0]; go(Move::Rise); }
            break;
        }
        if (hunting && !water && sees && t > next) {
            next = (2.4f + 2.4f * rng()) / haste;
            const float d = glm::length(glm::vec2(prey.x - b.at[0].x, prey.z - b.at[0].z));
            // (its second phase: at anyone ashore it can see, from the water nearest them)
            const glm::vec3 edge = inWater(prey, 0.0f);
            const bool after = angry && onShore && glm::length(glm::vec2(edge.x - b.at[0].x, edge.z - b.at[0].z)) < 85.0f;
            const bool offshore = glm::length(glm::vec2(prey.x - middle.x, prey.z - middle.z)) < reach * 0.8f;
            if (offshore && reach > 60.0f && rng() < 0.4f) {
                // under, and out over them from the far side
                const glm::vec3 w = toPrey; from = inWater(prey - w * 62.0f, 2.0f); to = inWater(prey + w * 70.0f, 2.0f);
                go(Move::Dive);
            } else if ((after || d < L * b.def.neck + 12.0f) && b.at[0].y < top + 4.0f && open(5)) { from = b.at[0]; go(Move::Rise); }
            else next = 0.3f;
            if (rng() < 0.4f) side = -side;
        }
        break;
    }
    case Move::Rise: {
        // it curves up out of its swim, the neck after it
        const float k = ease(t / 0.8f), a = std::atan2(way.x, way.z), w = std::atan2(toPrey.x, toPrey.z);
        const float turned = a + std::clamp(std::remainder(w - a, PI2), -1.6f * dt, 1.6f * dt); way = glm::vec3(std::sin(turned), 0, std::cos(turned));
        const glm::vec3 d = glm::normalize(way * (1.0f - 0.97f * k) + glm::vec3(0, k, 0));
        const float left = top + high - b.at[0].y;
        lead(b, inWater(b.at[0] + d * (b.def.fast * 1.1f * haste * std::clamp(left / 12.0f, 0.15f, 1.0f) * dt), 0.0f));
        b.look = glm::normalize(glm::mix(b.look, glm::normalize(glm::mix(d, toPrey, ease((t - 0.7f) * 2.0f))), std::min(1.0f, dt * 5.0f))); fins = 0.8f;
        if (left < 2.0f || t > 3.0f) {
            pin(b.at[0]);
            if (peek) { go(Move::Watch); break; }
            strikes = 1 + (int)(rng() * (angry ? 3.0f : 2.0f)); go(Move::Sway);
        }
        break;
    }
    case Move::Sway: case Move::Rear: {
        const bool rear = move == Move::Rear;
        if (water) for (size_t i = (size_t)necks(b) + 1; i < still.size(); i++) still[i].y += (std::min(still[i].y, top - 20.0f) - still[i].y) * std::min(1.0f, dt * 2.5f);      // (its coils let down out of the way: it throws itself on the water)
        const glm::vec3 r(toPrey.z, 0, -toPrey.x);
        glm::vec3 head(middle.x, 0, middle.z);
        head = base + glm::vec3(0, b.def.rise * 0.95f, 0) + toPrey * 14.0f + r * (9.0f * std::sin(t * 1.7f)) + glm::vec3(0, 3.0f * std::sin(t * 2.3f), 0);
        // drawn up and back, but never behind where its neck comes out of the water: that put the neck through its head
        // (Eddie, 2026-12-21: "when it reels its head back it clips through its neck")
        if (rear) head = base + glm::vec3(0, b.def.rise * 1.12f, 0) + toPrey * 4.0f;
        if (ashore) head = base + glm::vec3(0, 26.0f, 0) + flat(prey - base) * 35.0f;       // (its neck's short here: up, and back only a little)
        head = glm::mix(b.at[0], head, std::min(1.0f, dt * (rear ? 5.0f : 2.5f)));
        const glm::vec3 face = glm::normalize(prey + glm::vec3(0, 9, 0) - b.at[0]);
        b.look = glm::normalize(glm::mix(b.look, face, std::min(1.0f, dt * 5.0f)));
        raised(b, head, dt);
        fins = rear ? 1.0f : 0.6f + 0.2f * std::sin(t * 3.0f); jaw = rear ? 1.0f : 0.15f;
        const float d = glm::length(prey - base);
        // (on land: got round behind it, or in under its neck, it can't bite them without biting itself; round after them)
        if (ashore && (glm::dot(flat(prey - base), way) < 0.72f || glm::length(glm::vec2(prey.x - base.x, prey.z - base.z)) < 56.0f)) { retrack(b); next = 0.7f; go(Move::Slither); }
        else if (!rear) {
            if (ashore) { retrack(b); go(Move::Slither); }
            else if (!hunting || !sees || d > L * b.def.neck + (water ? 130.0f : angry && onShore ? 400.0f : 40.0f) || strikes <= 0) {
                // (off along the shore, whichever way it's already leaning)
                const glm::vec3 o = flat(b.at[0] - middle); side = glm::dot(glm::vec3(-o.z, 0, o.x), b.look) > 0 ? 1.0f : -1.0f;
                retrack(b); way = flat(b.at[0] - b.at[1]); next = 1.5f; go(Move::Swim);
            }
            else if (t > 1.0f / haste) go(Move::Rear);
        } else if (water && t > 0.75f / haste) {
            // with the water: a jet, or a wave, turn about (and now and then the same again)
            from = b.at[0]; strikes--; blow++; wavesNext = rng() < 0.75f ? !wavesNext : wavesNext;
            const glm::vec3 w = toPrey; const float far = glm::length(glm::vec2(prey.x - from.x, prey.z - from.z));
            bool room = false;               // (not down onto its own coils: a shorter throw, if it must)
            for (float out = std::clamp(far - 34.0f, 16.0f, L * b.def.neck * 0.6f); wavesNext && !room && out > 12.0f; out -= 8.0f) {
                aim = from + w * out; aim.y = top - 1.0f; room = true;
                for (size_t i = (size_t)b.def.neck + 1; i < b.at.size(); i++) room = room && (b.at[i].y < top - 15.0f || glm::length(glm::vec2(b.at[i].x - aim.x, b.at[i].z - aim.z)) > b.def.girth * 2.0f + 9.0f);
            }
            if (wavesNext && room) go(Move::Surge);
            else {                          // (it starts beside them and comes across: there's a moment to run)
                side = rng() < 0.5f ? 1.0f : -1.0f; aim = prey + glm::vec3(w.z, 0, -w.x) * (side * 24.0f) + glm::vec3(0, 7, 0); spat = 0.0f; go(Move::Jet);
            }
        } else if (!water && t > 0.65f / haste) { from = b.at[0]; aim = prey + glm::vec3(0, 6, 0); blow++; strikes--;
            const glm::vec3 w = flat(prey - b.at[0]); const float far = glm::length(glm::vec2(prey.x - b.at[0].x, prey.z - b.at[0].z));
            if (ashore) { to = prey + w * 10.0f; retrack(b); go(Move::Strike); }
            else {
                // its second phase: at someone ashore it doesn't stop at the bite
                to = b.at[0] + w * std::min(far + 26.0f, 125.0f);
                const float g = ground ? ground(glm::vec3(to.x, top + 10.0f, to.z)) : 1e9f;
                if (angry && onShore && g > top - 5.0f && g < top + 24.0f && (!launched || rng() < 0.65f || far > L * b.def.neck)) {
                    to.y = g + b.def.head.y + 1.0f; launched = true; retrack(b); go(Move::Launch);
                } else if (far > L * b.def.neck + 30.0f) { strikes = 0; go(Move::Sway); }
                else go(Move::Strike);
            }
        }
        break;
    }
    case Move::Strike: {
        const float k = std::min(1.0f, t / (ashore ? 0.32f : 0.26f));
        if (ashore) {       // (nothing to hold to: the whole of it goes with the bite)
            glm::vec3 p = glm::mix(from, to, k * k); const float g = (ground ? ground(p) : p.y) + b.def.head.y + 1.0f;
            p.y = std::max(g, from.y + (g - from.y) * std::min(1.0f, k * 1.25f));
            if (const glm::vec3 d = p - b.at[0]; glm::length(d) > 0.05f) b.look = glm::normalize(glm::mix(b.look, glm::normalize(d), 0.5f));
            way = flat(to - from); lead(b, p); biting = true; jaw = 1.0f - 0.6f * std::max(0.0f, k * 3 - 2);
            if (k >= 1.0f) go(Move::Rest);
            break;
        }
        const glm::vec3 d = aim - from; b.look = glm::normalize(d);
        raised(b, from + (d - b.look * 14.0f) * (k * k), dt * 3.0f);    // (its mouth there, not its neck)
        jaw = 1.0f - 0.6f * std::max(0.0f, k * 3 - 2); fins = 0.2f; biting = true;
        if (k >= 1.0f) go(Move::Rest);
        break;
    }
    case Move::Rest: {
        if (ashore) {
            glm::vec3 p = b.at[0]; const float g = (ground ? ground(p) : p.y) + b.def.head.y + 0.5f; p.y += (g - p.y) * std::min(1.0f, dt * 6.0f);
            b.look = glm::normalize(glm::mix(b.look, flat(b.look), std::min(1.0f, dt * 5.0f)));
            lead(b, p); jaw = 0.75f + 0.25f * std::sin(t * 9.0f);
            if (t > 1.3f) { next = 1.6f; go(Move::Slither); }
            break;
        }
        glm::vec3 head = b.at[0]; head.y += (std::max(top + 6.0f, aim.y) - head.y) * std::min(1.0f, dt * 2.0f);
        if (water) { head.x += (aim.x - head.x) * std::min(1.0f, dt * 2.2f); head.z += (aim.z - head.z) * std::min(1.0f, dt * 2.2f); }      // (spent: its head comes down by them)
        const glm::vec3 lie = flat(b.look) + glm::vec3(0, -0.12f, 0);
        b.look = glm::normalize(glm::mix(b.look, glm::normalize(lie), std::min(1.0f, dt * 3.0f)));
        raised(b, head, dt); jaw = 0.75f + 0.25f * std::sin(t * 9.0f);
        if (t > (strikes > 0 ? 0.9f : 1.9f) / haste) go(Move::Sway);
        break;
    }
    case Move::Dive: {
        // off a way, then round and at them; out once it's lined up with room to leap
        const float d = glm::length(glm::vec2(prey.x - b.at[0].x, prey.z - b.at[0].z));
        const bool room = d > 42.0f; const float low = water ? std::max(deep, top - 17.0f) : deep;
        steer(b, room && t > 0.8f ? prey : from, b.def.fast * 1.2f * haste, low, dt);
        if (t > 0.8f && room && d < 88.0f && b.at[0].y < low + 3.0f && glm::dot(way, toPrey) > 0.95f) {
            from = b.at[0]; to = inWater(prey + way * 66.0f, 2.0f);
            const glm::vec3 g = to - from;
            if (glm::length(glm::vec2(g.x, g.z)) > 70.0f && glm::dot(flat(g), way) > 0.85f) { blow++; go(Move::Breach); }
        }
        if (move == Move::Dive && (t > 7.0f || !hunting)) { next = 1.0f; go(Move::Swim); }
        break;
    }
    case Move::Breach: {
        // one arch from where it is to the far side, its top over the prey
        const float T = 1.7f / haste, u = std::min(1.0f, t / T);
        glm::vec3 p = glm::mix(from, to, u); const float hgt = 40.0f + (top - from.y);
        p.y = from.y + (deep - from.y) * u + hgt * 4 * u * (1 - u);
        const glm::vec3 d = p - b.at[0]; if (glm::length(d) > 1e-3f) b.look = glm::normalize(d);
        way = flat(to - from); lead(b, p); swum += glm::length(d);
        jaw = u < 0.6f ? 0.8f : 0.0f; fins = 1.0f; slamming = true; biting = u > 0.15f && u < 0.95f;
        if (u >= 1.0f) { next = 1.5f; go(Move::Swim); }
        break;
    }
    case Move::Launch: {
        // the lunge it doesn't stop: head first over the shore and down past them, the rest pouring out of the water after
        const float T = std::clamp(glm::length(to - from) / 105.0f, 0.5f, 1.2f), u = std::min(1.0f, t / T);
        glm::vec3 p = glm::mix(from, to, u); p.y += 9.0f * 4 * u * (1 - u);
        if (ground) p.y = std::max(p.y, ground(p) + b.def.head.y + 1.0f);
        const glm::vec3 d = p - b.at[0]; if (glm::length(d) > 1e-3f) b.look = glm::normalize(glm::mix(b.look, glm::normalize(d), std::min(1.0f, dt * 14.0f)));
        way = flat(to - from); lead(b, p); swum += glm::length(d);
        jaw = u < 0.8f ? 1.0f : 0.2f; fins = 0.5f; biting = slamming = true;
        if (u >= 1.0f) { ashore = true; homeward = false; landT = 0; next = 0.8f; go(Move::Slither); }
        break;
    }
    case Move::Slither: {
        // after them however far that is (Eddie: "you can lead it away"); looking about where it last saw them when it can't;
        // home once it's lost them
        homeward = !hunting;
        const float d = glm::length(glm::vec2(prey.x - b.at[0].x, prey.z - b.at[0].z));
        // (the last of a launch's speed still in it as it lands)
        glm::vec3 dest = homeward ? middle : prey;
        // (close by them it goes on past and comes round again, or it'd only wind itself about them)
        if (d < 20.0f) past = true; else if (d > 62.0f) past = false;
        if (past && !homeward) dest = b.at[0] + way * 60.0f;
        if (!homeward && !sees && d < 40.0f) dest = prey + glm::vec3(std::sin(unseen * 0.9f), 0, std::cos(unseen * 0.9f)) * 45.0f;
        crawl(b, dest, b.def.slither * haste * (1.0f + 1.4f * std::max(0.0f, 1.0f - landT * 1.6f)), dt);
        slamming = true; fins = 0.6f + 0.2f * std::sin(t * 4.0f); jaw = 0.12f;
        const bool level = b.at[(size_t)necks(b)].y < b.at[0].y + 8.0f;
        if (sees && !homeward && t > next && open(8) && d < 46.0f && d > 16.0f && level && glm::dot(way, toPrey) > 0.6f) { pin(b.at[0]); strikes = 1; go(Move::Rear); }
        if ((ground ? ground(b.at[0]) : top) < top - 9.0f && (homeward || !onShore)) { ashore = homeward = false; launched = false; next = 2.5f; go(Move::Swim); }
        break;
    }
    case Move::Watch: {
        // looking at whoever's there, its head going a little from side to side
        const glm::vec3 r(toPrey.z, 0, -toPrey.x);
        glm::vec3 head = base + glm::vec3(0, high * 0.95f + 1.6f * std::sin(t * 1.2f), 0) + toPrey * 15.0f + r * (5.0f * std::sin(t * 0.7f));
        head = glm::mix(b.at[0], head, std::min(1.0f, dt * 2.0f));
        const glm::vec3 face = glm::normalize(friendAt + glm::vec3(0, 11, 0) + r * (7.0f * std::sin(t * 0.9f)) - b.at[0]);
        b.look = glm::normalize(glm::mix(b.look, face, std::min(1.0f, dt * 3.0f)));
        raised(b, head, dt); fins = 0.6f + 0.25f * std::sin(t * 1.5f);
        if (!company || hunting || t > 9.0f || glm::length(friendAt - base) > 190.0f) { peek = false; retrack(b); way = flat(b.at[0] - b.at[1]); side = rng() < 0.5f ? 1.0f : -1.0f; next = hunting ? 0.8f : 7.0f + 6.0f * rng(); go(Move::Swim); }
        break;
    }
    case Move::Jet: {
        // its head held back where it is, the stream coming across after them as fast as it can turn it
        const float last = angry ? 2.3f : 1.7f;
        glm::vec3 to2 = prey + glm::vec3(0, 7, 0) - aim; const float l = glm::length(to2), most = 30.0f * haste * dt;
        aim += l > most ? to2 * (most / l) : to2;
        glm::vec3 head = base + glm::vec3(0, b.def.rise * 0.92f, 0) + toPrey * 12.0f;
        const glm::vec3 mouth = b.at[0] + b.look * (b.def.headAhead + b.def.head.z * 0.85f);
        b.look = glm::normalize(glm::mix(b.look, glm::normalize(aim - b.at[0]), std::min(1.0f, dt * 9.0f)));
        raised(b, glm::mix(b.at[0], head, std::min(1.0f, dt * 3.0f)), dt); jaw = 0.75f; fins = 1.0f;
        if (t > 0.15f && (spat -= dt) <= 0.0f) { spat += 0.06f; casts.push_back({ Cast::Jet, mouth, glm::normalize(aim - mouth), 0.0f }); }
        if (t > last) { aim = prey - toPrey * 13.0f + glm::vec3(0, 6, 0); go(Move::Rest); }
        break;
    }
    case Move::Surge: {
        const float k = std::min(1.0f, t / 0.42f); const glm::vec3 d = aim - from;
        b.look = glm::normalize(glm::mix(b.look, glm::normalize(d), std::min(1.0f, dt * 14.0f)));
        raised(b, from + d * (k * k) + glm::vec3(0, 14.0f * k * (1 - k), 0), dt * 3.0f); jaw = 0.2f; fins = 1.0f;
        if (k >= 1.0f) {
            const glm::vec3 w = flat(prey - from), at(aim.x, top, aim.z);
            for (int i = 0; i < (angry ? 3 : 1); i++) casts.push_back({ Cast::Wave, at, w, 0.75f * (float)i });
            aim = prey - w * 13.0f + glm::vec3(0, 6, 0); go(Move::Rest);
        }
        break;
    }
    case Move::Sweep: {
        // the last of it up out of the water, held there (the warning), then round across them, low
        const int root = (int)b.at.size() - 10; const float lift = ease(t / 0.8f), swing = ease((t - 0.95f) / 0.5f), done = ease((t - 1.55f) / 0.7f);
        glm::vec3 r0 = still[(size_t)root]; r0.y += (top + 5.0f - r0.y) * lift * (1 - done);
        const glm::vec3 w = flat(from - r0); const float a0 = std::atan2(w.x, w.z);
        for (int i = 1; i < (int)b.at.size(); i++) {
            glm::vec3 want = still[(size_t)i];
            if (i <= root) want.y += (std::max(0.0f, r0.y - still[(size_t)root].y)) * std::max(0.0f, 1.0f - (float)(root - i) / 4.0f) + 1.5f * std::sin(t * 2.0f + (float)i * 0.6f);
            else {
                const float n = (float)(i - root), lag = 0.05f * n * (1.0f - std::fabs(2 * swing - 1)) * (swing > 0 && swing < 1 ? 1.0f : 0.0f);
                const float a = a0 + side * (1.35f - 2.7f * std::max(0.0f, swing - lag)), el = 1.05f * (1 - ease((t - 0.85f) / 0.25f)) + 0.03f;
                want = r0 + glm::vec3(std::sin(a) * std::cos(el), std::sin(el), std::cos(a) * std::cos(el)) * (L * n);
                want = glm::mix(want, still[(size_t)i], done); want = glm::mix(still[(size_t)i], want, lift);
            }
            b.at[(size_t)i] = glm::mix(b.at[(size_t)i], want, std::min(1.0f, dt * (done <= 0 ? 6.0f + 16.0f * std::min(1.0f, swing * 5.0f) : 6.0f)));
        }
        b.at[0] = still[0]; b.at[0].y += (std::min(top - 4.0f, still[0].y) - still[0].y) * lift; b.look = glm::normalize(glm::mix(b.look, flat(b.look), std::min(1.0f, dt * 3.0f)));
        slamming = swing > 0.02f && done <= 0.2f; fins = 0.7f;
        if (t > 2.3f) { retrack(b); way = flat(b.at[0] - b.at[1]); next = 1.2f; go(Move::Swim); }
        break;
    }
    case Move::Whirl: {
        glm::vec3 r = b.at[0] - aim; r.y = 0; r = glm::length(r) > 1 ? glm::normalize(r) : glm::vec3(1, 0, 0);
        const float cs = std::cos(side * 0.6f), sn = std::sin(side * 0.6f);
        steer(b, inWater(aim + glm::vec3(r.x * cs - r.z * sn, 0, r.x * sn + r.z * cs) * 48.0f, 2.0f), b.def.fast * 1.4f, std::max(deep, top - 17.0f), dt); fins = 0.1f;
        if (t > 5.0f || !hunting) {
            const glm::vec3 w = toPrey; next = 1.5f;
            if (hunting && !onShore && broad > 60.0f && rng() < 0.75f) { from = inWater(prey - w * 62.0f, 2.0f); to = inWater(prey + w * 70.0f, 2.0f); go(Move::Dive); }
            else go(Move::Swim);
        }
        break;
    }
    case Move::Reel: {
        if (ashore) {
            glm::vec3 p = b.at[0]; const float g = (ground ? ground(p) : p.y) + b.def.head.y + 0.5f + 1.5f * std::fabs(std::sin(t * 3.0f)); p.y += (g - p.y) * std::min(1.0f, dt * 5.0f);
            b.look = glm::normalize(glm::mix(b.look, flat(b.look) + glm::vec3(0, 0.12f * std::sin(t * 5.0f), 0), std::min(1.0f, dt * 4.0f)));
            lead(b, p); jaw = 0.8f; fins = 0.0f;
            if (t > 4.0f) { next = 1.0f; go(Move::Slither); }
            break;
        }
        if (t <= dt * 1.5f) { const glm::vec3 u = b.at[(size_t)std::min(b.def.neck, (int)b.at.size() - 2)]; pin(u); from = baseTo + flat(b.look) * (L * b.def.neck * 0.78f); }
        glm::vec3 head = b.at[0]; const glm::vec3 lie(from.x, top + 5.0f + 1.5f * std::sin(t * 4.0f), from.z);
        head += (lie - head) * std::min(1.0f, dt * 3.5f);
        b.look = glm::normalize(glm::mix(b.look, flat(from - baseTo) + glm::vec3(0.0f, 0.15f * std::sin(t * 5.0f), 0.0f), std::min(1.0f, dt * 4.0f)));
        raised(b, head, dt); jaw = 0.8f; fins = 0.0f;
        if (t > 4.0f) { retrack(b); way = flat(b.at[0] - b.at[1]); next = 1.0f; go(Move::Swim); }
        break;
    }
    case Move::Dead:
        // over it goes, and down, the head first
        for (size_t i = 0; i < b.at.size(); i++) {
            const float w = std::clamp(t * 0.7f - (float)i * 0.06f, 0.0f, 1.0f), y = (ground ? ground(b.at[i]) : floor) + b.thick((int)i);
            const float fall = b.at[i].y > top ? 30.0f : 7.0f;
            if (b.at[i].y > y) b.at[i].y = std::max(y, b.at[i].y - fall * w * dt);
        }
        for (size_t i = 1; i < b.at.size(); i++) { const glm::vec3 e = b.at[i] - b.at[i - 1]; const float m = glm::length(e); if (m > 1e-4f) b.at[i] = b.at[i - 1] + e * (L / m); }
        b.look = glm::normalize(glm::mix(b.look, flat(b.look) + glm::vec3(0, -0.3f, 0), std::min(1.0f, dt)));
        jaw = 0.6f; fins = 0.0f;
        break;
    }
    if (move != Move::Dead) {
        // no bone further in a tick than a body moves (the tail, as one move hands over to the next), and all of it off the
        // ground, its lengths and bends kept
        const float most = (move == Move::Strike || move == Move::Launch || move == Move::Breach || move == Move::Sweep || move == Move::Surge ? 800.0f : 330.0f) * dt;
        for (size_t i = 1; i < b.at.size(); i++) { const glm::vec3 d = b.at[i] - b.was[i]; if (const float l = glm::length(d); l > most) b.at[i] = b.was[i] + d * (most / l); }
        for (int k = 0; k < (water ? 5 : 3); k++) { unfold(b); offGround(b); }
    }
    // (its head turns on its neck only so far)
    if (const glm::vec3 d = b.at[0] - b.at[1]; glm::length(d) > 1e-3f) b.look = within(b.look, glm::normalize(d), 0.5f);
    b.jaw += (jaw - b.jaw) * std::min(1.0f, dt * 14.0f);
    b.fins += (fins - b.fins) * std::min(1.0f, dt * 6.0f);
    b.settle(dt);
}

auto Serpent::drag(ChainBody& b, glm::vec3 head, glm::vec3 facing) -> void {
    if (b.at.empty()) return;
    b.was = b.at; b.lookWas = b.look;
    if (glm::length(facing) > 1e-3f) b.look = glm::normalize(facing);
    b.at[0] = head;
    for (size_t i = 1; i < b.at.size(); i++) {
        const glm::vec3 d = b.at[i] - b.at[i - 1]; const float l = glm::length(d);
        b.at[i] = b.at[i - 1] + (l > 1e-4f ? d / l : -b.look) * b.def.step;
    }
    b.settle();
}
