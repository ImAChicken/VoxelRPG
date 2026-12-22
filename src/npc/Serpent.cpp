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
    const int x0 = (int)std::floor(p.x), z0 = (int)std::floor(p.z);
    if (!ph.columnLoaded(x0, z0)) return false;
    auto wet = [&](int x, int y, int z) { return ph.blockAt(x, y, z) == BLOCK_WATER; };
    int top = INT32_MIN;
    for (int d = 0; d < 80 && top == INT32_MIN; d++) for (int y : { (int)p.y - d, (int)p.y + d }) if (wet(x0, y, z0)) { top = y; break; }
    if (top == INT32_MIN) return false;
    while (wet(x0, top + 1, z0)) top++;
    // how far the water goes each way, deep enough to hide in; the middle moved to its middle, twice
    glm::vec2 c((float)x0, (float)z0); float least = 0;
    for (int pass = 0; pass < 3; pass++) {
        glm::vec2 sum(0.0f); least = 1e9f;
        for (int a = 0; a < 24; a++) {
            const glm::vec2 d(std::cos(PI2 * a / 24), std::sin(PI2 * a / 24)); float r = 0;
            while (r < 260.0f) {
                const glm::vec2 q = c + d * (r + 4.0f); const int x = (int)std::floor(q.x), z = (int)std::floor(q.y);
                if (!ph.columnLoaded(x, z) || !wet(x, top, z) || !wet(x, top - 6, z)) break;
                r += 4.0f;
            }
            sum += d * r; least = std::min(least, r);
        }
        if (pass < 2) { const glm::vec2 n = c + sum / 12.0f * 0.5f; if (wet((int)std::floor(n.x), top, (int)std::floor(n.y))) c = n; }
    }
    middle = glm::vec3(c.x, (float)top + 1.0f, c.y);
    reach = std::max(12.0f, least - 6.0f);
    int bed = top; while (bed > top - 60 && wet((int)std::floor(c.x), bed - 1, (int)std::floor(c.y))) bed--;
    floor = (float)bed;
    found = true;
    return true;
}

auto Serpent::inWater(glm::vec3 p, float margin) const -> glm::vec3 {
    glm::vec2 d(p.x - middle.x, p.z - middle.z); const float l = glm::length(d), r = std::max(4.0f, reach - margin);
    if (l > r) { d *= r / l; p.x = middle.x + d.x; p.z = middle.z + d.y; }
    return p;
}

auto Serpent::retrack(const ChainBody& b) -> void {
    track.clear();
    for (size_t i = 0; i + 1 < b.at.size(); i++) {
        const int n = std::max(1, (int)std::lround(glm::length(b.at[i + 1] - b.at[i]) / TRACK));
        for (int k = 0; k < n; k++) track.push_back(glm::mix(b.at[i], b.at[i + 1], (float)k / n));
    }
    track.push_back(b.at.back());
}

auto Serpent::lead(ChainBody& b, glm::vec3 head) -> void {
    if (track.empty()) retrack(b);
    for (float l = glm::length(head - track.front()); l >= TRACK; l = glm::length(head - track.front()))
        track.push_front(track.front() + (head - track.front()) * (TRACK / l));
    b.at[0] = head;
    // each joint where the track first gets a step away from the one before (straight across, so a bone's always as long)
    size_t j = 1; const size_t n = b.at.size(); const float L = b.def.step;
    float was = 0;
    for (size_t k = 0; k < track.size() && j < n; k++) {
        const float d = glm::length(track[k] - b.at[j - 1]);
        if (d >= L && k > 0) { b.at[j] = glm::mix(track[k - 1], track[k], d > was ? std::clamp((L - was) / (d - was), 0.0f, 1.0f) : 1.0f); j++; was = glm::length(track[k] - b.at[j - 1]); }
        else was = d;
    }
    for (; j < n; j++) {                    // (the track's shorter than it is: straight on)
        const glm::vec3 d = j > 1 ? b.at[j - 1] - b.at[j - 2] : -b.look; const float l = glm::length(d);
        b.at[j] = b.at[j - 1] + (l > 1e-4f ? d / l : glm::vec3(0, 0, -1)) * b.def.step;
    }
    const size_t keep = (size_t)(b.def.step * (float)n / TRACK) + 40;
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
        const float most = std::max(reach + 10.0f, was - speed * 0.3f * dt);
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
    const int n = std::min(b.def.neck, (int)b.at.size() - 2); const float L = b.def.step;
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
        const glm::vec3 want = still[i] + w * (glm::vec3(0, 4.5f * std::sin(ph), 0) + glm::vec3(s.z, 0, -s.x) * (3.5f * std::cos(ph * 0.8f)));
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

auto Serpent::tick(ChainBody& b, float dt, const std::function<float()>& rng) -> void {
    if (b.at.empty()) return;
    b.was = b.at; b.lookWas = b.look; b.hitAge += dt;
    t += dt;
    biting = slamming = false;
    const float top = middle.y, haste = angry ? 1.3f : 1.0f, L = b.def.step, deep = std::max(floor + b.def.girth + 1.0f, top - 24.0f);
    float jaw = 0.0f, fins = 0.35f + 0.15f * std::sin(swum / 9.0f);
    const glm::vec3 toPrey = flat(prey - b.at[0]);
    // its neck pinned where it is, then drawn up to just under the water below its head
    auto pin = [&](glm::vec3 under) {
        still = b.at; base = b.at[(size_t)std::min(b.def.neck, (int)b.at.size() - 2)];
        baseTo = under; baseTo.y = std::max(deep, top - 26.0f);
        // (as far behind as leaves the neck little slack)
        const float len = L * (float)b.def.neck * 0.86f, up = top + b.def.rise - baseTo.y;
        baseTo -= flat(b.look) * std::sqrt(std::max(0.0f, len * len - up * up));
        const float y = baseTo.y; baseTo = inWater(baseTo, 26.0f); baseTo.y = y;         // (off the shore: room to turn away after)
    };
    switch (move) {
    case Move::Swim: {
        // round and round: its home when there's no one, else its prey; in humps
        const glm::vec3 c = hunting ? inWater(prey, 0.0f) : middle;
        const float ring = std::min(hunting ? 58.0f : reach * 0.65f, reach * 0.8f);
        glm::vec3 r = b.at[0] - c; r.y = 0; r = glm::length(r) > 1 ? glm::normalize(r) : glm::vec3(1, 0, 0);
        const float ang = side * 0.55f, cs = std::cos(ang), sn = std::sin(ang);
        const glm::vec3 on(r.x * cs - r.z * sn, 0, r.x * sn + r.z * cs);
        const float amp = hunting ? 16.0f : 12.0f;
        const float y = top - 7.0f + amp * std::sin(swum / (hunting ? 24.0f : 22.0f));
        steer(b, inWater(c + on * ring, 4.0f), hunting ? b.def.fast * 0.8f * haste : b.def.speed, std::max(deep, y), dt);
        slamming = hunting;
        if (hunting && t > next) {
            next = (2.4f + 2.4f * rng()) / haste;
            const float d = glm::length(glm::vec2(prey.x - b.at[0].x, prey.z - b.at[0].z));
            // (room to rear up in: none of its own coils where its head would come out)
            auto open = [&] {
                for (float a : { 8.0f, 20.0f, 32.0f }) {
                    const glm::vec3 q = b.at[0] + way * a;
                    for (size_t i = 5; i < b.at.size(); i++) if (glm::length(glm::vec2(b.at[i].x - q.x, b.at[i].z - q.z)) < b.def.girth * 2.0f + 14.0f) return false;
                }
                return true;
            };
            const bool offshore = glm::length(glm::vec2(prey.x - middle.x, prey.z - middle.z)) < reach * 0.8f;
            if (offshore && reach > 60.0f && rng() < 0.4f) {
                // under, and out over them from the far side
                const glm::vec3 w = toPrey; from = inWater(prey - w * 62.0f, 2.0f); to = inWater(prey + w * 70.0f, 2.0f);
                go(Move::Dive);
            } else if (d < L * b.def.neck + 12.0f && b.at[0].y < top + 4.0f && open()) { from = b.at[0]; go(Move::Rise); }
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
        const float left = top + b.def.rise - b.at[0].y;
        lead(b, inWater(b.at[0] + d * (b.def.fast * 1.1f * haste * std::clamp(left / 12.0f, 0.15f, 1.0f) * dt), 0.0f));
        b.look = glm::normalize(glm::mix(b.look, glm::normalize(glm::mix(d, toPrey, ease((t - 0.7f) * 2.0f))), std::min(1.0f, dt * 5.0f))); fins = 0.8f;
        if (left < 2.0f || t > 3.0f) {
            pin(b.at[0]);
            strikes = 1 + (int)(rng() * (angry ? 3.0f : 2.0f)); go(Move::Sway);
        }
        break;
    }
    case Move::Sway: case Move::Rear: {
        const bool rear = move == Move::Rear;
        const glm::vec3 r(toPrey.z, 0, -toPrey.x);
        glm::vec3 head(middle.x, 0, middle.z);
        head = base + glm::vec3(0, b.def.rise * 0.95f, 0) + toPrey * 14.0f + r * (9.0f * std::sin(t * 1.7f)) + glm::vec3(0, 3.0f * std::sin(t * 2.3f), 0);
        // drawn up and back, but never behind where its neck comes out of the water: that put the neck through its head
        // (Eddie, 2026-12-21: "when it reels its head back it clips through its neck")
        if (rear) head = base + glm::vec3(0, b.def.rise * 1.12f, 0) + toPrey * 4.0f;
        head = glm::mix(b.at[0], head, std::min(1.0f, dt * (rear ? 5.0f : 2.5f)));
        const glm::vec3 face = glm::normalize(prey + glm::vec3(0, 9, 0) - b.at[0]);
        b.look = glm::normalize(glm::mix(b.look, face, std::min(1.0f, dt * 5.0f)));
        raised(b, head, dt);
        fins = rear ? 1.0f : 0.6f + 0.2f * std::sin(t * 3.0f); jaw = rear ? 1.0f : 0.15f;
        const float d = glm::length(prey - base);
        if (!rear) {
            if (!hunting || d > L * b.def.neck + 40.0f || strikes <= 0) {
                // (off along the shore, whichever way it's already leaning)
                const glm::vec3 o = flat(b.at[0] - middle); side = glm::dot(glm::vec3(-o.z, 0, o.x), b.look) > 0 ? 1.0f : -1.0f;
                retrack(b); way = flat(b.at[0] - b.at[1]); next = 1.5f; go(Move::Swim);
            }
            else if (t > 1.0f / haste) go(Move::Rear);
        } else if (t > 0.65f / haste) { from = b.at[0]; aim = prey + glm::vec3(0, 6, 0); blow++; strikes--; go(Move::Strike); }
        break;
    }
    case Move::Strike: {
        const float k = std::min(1.0f, t / 0.26f);
        const glm::vec3 d = aim - from; b.look = glm::normalize(d);
        raised(b, from + (d - b.look * 14.0f) * (k * k), dt * 3.0f);    // (its mouth there, not its neck)
        jaw = 1.0f - 0.6f * std::max(0.0f, k * 3 - 2); fins = 0.2f; biting = true;
        if (k >= 1.0f) go(Move::Rest);
        break;
    }
    case Move::Rest: {
        glm::vec3 head = b.at[0]; head.y += (std::max(top + 6.0f, aim.y) - head.y) * std::min(1.0f, dt * 2.0f);
        const glm::vec3 lie = flat(b.look) + glm::vec3(0, -0.12f, 0);
        b.look = glm::normalize(glm::mix(b.look, glm::normalize(lie), std::min(1.0f, dt * 3.0f)));
        raised(b, head, dt); jaw = 0.75f + 0.25f * std::sin(t * 9.0f);
        if (t > (strikes > 0 ? 0.9f : 1.9f) / haste) go(Move::Sway);
        break;
    }
    case Move::Dive: {
        // off a way, then round and at them; out once it's lined up with room to leap
        const float d = glm::length(glm::vec2(prey.x - b.at[0].x, prey.z - b.at[0].z));
        const bool room = d > 42.0f;
        steer(b, room && t > 0.8f ? prey : from, b.def.fast * 1.2f * haste, deep, dt);
        if (t > 0.8f && room && d < 88.0f && b.at[0].y < deep + 3.0f && glm::dot(way, toPrey) > 0.95f) {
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
    case Move::Reel: {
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
            const float w = std::clamp(t * 0.7f - (float)i * 0.06f, 0.0f, 1.0f), y = floor + b.thick((int)i);
            const float fall = b.at[i].y > top ? 30.0f : 7.0f;
            if (b.at[i].y > y) b.at[i].y = std::max(y, b.at[i].y - fall * w * dt);
        }
        for (size_t i = 1; i < b.at.size(); i++) { const glm::vec3 e = b.at[i] - b.at[i - 1]; const float m = glm::length(e); if (m > 1e-4f) b.at[i] = b.at[i - 1] + e * (L / m); }
        b.look = glm::normalize(glm::mix(b.look, flat(b.look) + glm::vec3(0, -0.3f, 0), std::min(1.0f, dt)));
        jaw = 0.6f; fins = 0.0f;
        break;
    }
    // (its head turns on its neck only so far)
    if (const glm::vec3 d = b.at[0] - b.at[1]; glm::length(d) > 1e-3f) b.look = within(b.look, glm::normalize(d), 0.5f);
    b.jaw += (jaw - b.jaw) * std::min(1.0f, dt * 14.0f);
    b.fins += (fins - b.fins) * std::min(1.0f, dt * 6.0f);
    b.settle();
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
