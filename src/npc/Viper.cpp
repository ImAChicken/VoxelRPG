// Viper.h's function bodies
#include "Viper.h"

namespace {
constexpr float TRACK = 0.4f;               // voxels between two points of the head's track
constexpr int   NECK = 6;                   // joints that rise out of the coil and are thrown
glm::vec3 flat(glm::vec3 v, glm::vec3 other = glm::vec3(0, 0, 1)) { v.y = 0; const float l = glm::length(v); return l > 1e-4f ? v / l : other; }
float ease(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); }
}

auto Viper::tick(ChainBody& b, const In& in, float dt) -> void {
    const int n = (int)b.at.size(); if (n < NECK + 4) return;
    const float L = b.def.step, r = b.def.girth, u1 = L / 2.6f;       // (u1: its size against the one these numbers were set on)
    auto low = [&](glm::vec3 p, int i) { return (in.ground ? in.ground(glm::vec3(p.x, p.y + 3.0f, p.z)) : in.pos.y) + b.thick(i); };
    if (!begun || glm::length(b.at[0] - in.pos) > 40.0f) {                     // (just here, or moved: laid out behind)
        begun = true; track.clear(); coil = still = 0.0f;
        const glm::vec3 f = flat(in.facing);
        b.lay(in.pos + f * 3.0f + glm::vec3(0, r, 0), f);
        for (int i = 0; i < n; i++) b.at[(size_t)i].y = low(b.at[(size_t)i], i);
        b.was = b.at; centre = in.pos;
    }
    b.was = b.at; b.lookWas = b.look; b.hitAge += dt; time += dt;
    const float speed = glm::length(glm::vec2(in.vel.x, in.vel.z));
    const glm::vec3 f = flat(in.facing), side(f.z, 0, -f.x);
    float jaw = 0.0f;

    // the lengths made right again from the head back, each bone on or over the ground
    auto settleOn = [&](int from, int bends) {         // (bends: the joints up to there held to how sharp it can bend)
        for (int i = std::max(1, from); i < n; i++) {
            glm::vec3 e = b.at[(size_t)i] - b.at[(size_t)i - 1]; const float l = glm::length(e);
            e = l > 1e-4f ? e / l : -f;
            if (i > 1 && i < bends) {       // (bent no sharper than it can)
                const glm::vec3 w = glm::normalize(b.at[(size_t)i - 1] - b.at[(size_t)i - 2]); const float c = glm::dot(e, w);
                if (c < 0.25f) { glm::vec3 o = e - w * c; const float m = glm::length(o); o = m > 1e-3f ? o / m : glm::normalize(glm::vec3(w.z, 0.01f, -w.x)); e = w * 0.25f + o * 0.968f; }
            }
            b.at[(size_t)i] = b.at[(size_t)i - 1] + e * L;
            const float g = low(b.at[(size_t)i], i);
            if (b.at[(size_t)i].y >= g || g - b.at[(size_t)i].y > 8.0f) continue;
            // (up onto it, and out to the side as far as keeps the bone its length)
            const float up = std::clamp(g - b.at[(size_t)i - 1].y, -L * 0.95f, L * 0.95f);
            const glm::vec3 h = flat(e, flat(b.at[(size_t)i - 1] - b.at[0], -f));
            b.at[(size_t)i] = b.at[(size_t)i - 1] + h * std::sqrt(L * L - up * up) + glm::vec3(0, up, 0);
        }
    };

    // The track its leading joint has made, newest first. What of it hangs in the air comes down onto the ground, and stays there
    auto lay = [&](glm::vec3 p) { for (float l = glm::length(p - track.front().p); l >= TRACK; l = glm::length(p - track.front().p)) track.push_front({ track.front().p + (p - track.front().p) * (TRACK / l), false }); };
    auto fall = [&](float skip) {                       // (not the first `skip` of it: its head's held up)
        float back = 0.0f;
        for (size_t k = 0; k < track.size(); k++, back += TRACK) {
            Mark& m = track[k]; if (m.down) continue;
            const float g = low(m.p, NECK), most = back < skip ? 6.0f * dt : 34.0f * dt;
            if (std::fabs(m.p.y - g) <= most) { m.p.y = g; m.down = back >= skip; } else m.p.y += m.p.y > g ? -most : most;
        }
    };
    // the joints after `from`, each where the track first gets a bone's length from the one before (so all of it goes where
    // the joint that leads went)
    auto follow = [&](int from) {
        size_t j = (size_t)from + 1; float was = 0.0f;
        for (size_t k = 0; k < track.size() && j < (size_t)n; k++) {
            const float d = glm::length(track[k].p - b.at[j - 1]);
            if (d >= L && k > 0) { b.at[j] = glm::mix(track[k - 1].p, track[k].p, d > was ? std::clamp((L - was) / (d - was), 0.0f, 1.0f) : 1.0f); j++; was = glm::length(track[k].p - b.at[j - 1]); }
            else was = d;
        }
        for (; j < (size_t)n; j++) {           // (its end past where the track does: drawn along)
            const glm::vec3 e = b.at[j] - b.at[j - 1]; const float l = glm::length(e);
            b.at[j] = b.at[j - 1] + (l > 1e-4f ? e / l : -f) * L;
        }
        while (track.size() > (size_t)(L * n / TRACK) + 60) track.pop_back();
    };
    auto retrack = [&](int from) {
        track.clear();
        for (int i = from; i + 1 < n; i++) for (int k = 0; k < (int)(L / TRACK); k++) track.push_back({ glm::mix(b.at[(size_t)i], b.at[(size_t)i + 1], k * TRACK / L), false });
        track.push_back({ b.at.back(), false });
    };

    if (in.dead) {
        // limp: everything down onto the ground, its head too
        for (int i = 0; i < n; i++) b.at[(size_t)i].y += (low(b.at[(size_t)i], i) - 0.1f - b.at[(size_t)i].y) * std::min(1.0f, dt * 7.0f);
        for (int i = 1; i < n; i++) { const glm::vec3 e = b.at[(size_t)i] - b.at[(size_t)i - 1]; const float l = glm::length(e); if (l > 1e-4f) b.at[(size_t)i] = b.at[(size_t)i - 1] + e * (L / l); }
        b.look = glm::normalize(glm::mix(b.look, flat(b.look, f), std::min(1.0f, dt * 5.0f)));
        b.jaw += (0.35f - b.jaw) * std::min(1.0f, dt * 4.0f); tongue = 0.0f;
        b.settle(dt);
        return;
    }

    const bool striking = in.strike >= 0.0f;
    const bool stretched = in.air || (speed > 4.5f && !(striking && !in.springs)) || (striking && in.springs && (in.strike > in.hitAt * 0.55f || coil <= 0.0f));
    still = stretched ? 0.0f : still + dt;
    if (stretched && coil > 0.0f) { track.clear(); coil = 0.0f; heading = flat(b.at[0] - in.pos, f); }              // (off again: the head leads out of the coil, the rest unwinds after it)
    if (stretched) {
        if (track.empty()) retrack(0);
        // the head a little ahead of its body, weaving
        const glm::vec3 want = speed > 1.0f ? flat(in.vel, f) : f;
        const float cur = std::atan2(heading.x, heading.z), turn = 7.0f * dt, now = cur + std::clamp(std::remainder(std::atan2(want.x, want.z) - cur, 6.2831853f), -turn, turn);
        heading = glm::vec3(std::sin(now), 0, std::cos(now));
        const glm::vec3 way = heading, across(way.z, 0, -way.x);
        swum += speed * dt;
        const float amp = 2.7f * u1 * std::min(1.0f, speed / 14.0f) * (in.springs && striking ? 0.0f : 1.0f);
        glm::vec3 head = in.pos + way * (4.0f * u1) + across * (amp * std::sin(swum / (4.6f * u1)));
        lift += (((striking ? 5.0f : in.fighting ? 2.6f : 0.6f) * u1) - lift) * std::min(1.0f, dt * 8.0f);
        head.y = std::max(low(head, 0) + lift, striking ? in.pos.y + 4.0f : in.air ? in.pos.y + 1.5f : -1e9f);
        head = glm::mix(b.at[0], head, std::min(1.0f, dt * 16.0f));
        const glm::vec3 go = head - b.at[0];
        const glm::vec3 look = striking ? glm::normalize(in.at - b.at[0] + glm::vec3(1e-4f)) : glm::length(go) > 1e-3f ? glm::normalize(glm::vec3(go.x, go.y * 0.4f, go.z) + way * 0.06f) : way;
        b.look = glm::normalize(glm::mix(b.look, look, std::min(1.0f, dt * 12.0f)));
        lay(head); fall(3.0f * L); b.at[0] = head; follow(0);
        settleOn(1, n);
        centre = in.pos;
        if (striking) jaw = 1.0f;
    } else {
        const float all = L * (float)(n - NECK);                                 // how much of it there is to wind
        if (coil <= 0.0f || glm::length(glm::vec2(centre.x - in.pos.x, centre.z - in.pos.z)) > 7.0f) {
            // starting to wind up: round whichever way it's already going
            retrack(NECK); centre = in.pos; wound = 0.0f; root = b.at[(size_t)NECK];
            heading = flat(b.at[(size_t)NECK] - b.at[(size_t)NECK + 2], f);
            const glm::vec3 to = centre - b.at[(size_t)NECK];
            wind = heading.x * to.z - heading.z * to.x > 0.0f ? 1.0f : -1.0f;
        }
        coil = std::min(1.0f, coil + dt * 1.5f);
        // the root of its neck goes round where it stands in a closing round, and the rest is drawn in after it
        if (wound < all && !(striking && !in.springs)) {
            glm::vec3 p = root; const float go = 46.0f * dt * std::min(1.0f, 0.25f + (all - wound) / 12.0f);
            glm::vec3 out = p - centre; out.y = 0; const float d = glm::length(out); out = d > 0.1f ? out / d : -heading;
            const float R = (6.4f - 3.3f * wound / all) * u1;
            const glm::vec3 round(-out.z * wind, 0, out.x * wind), want = flat(round - out * std::clamp((d - R) / (2.5f * u1), -1.5f, 4.0f), heading);
            const float cur = std::atan2(heading.x, heading.z), turn = go / (2.7f * u1), now = cur + std::clamp(std::remainder(std::atan2(want.x, want.z) - cur, 6.2831853f), -turn, turn);
            heading = glm::vec3(std::sin(now), 0, std::cos(now));
            p += heading * go; p.y = low(p, NECK);
            if (d < R + 2.5f) wound += go;
            lay(p); root = p;
        } else if (track.size() < 2) root = b.at[(size_t)NECK];
        b.at[(size_t)NECK] = root;
        fall(0.0f); follow(NECK);
        // its head: laid on the coil at rest; up, back over it and swaying when it's seen you; thrown in a strike
        const float up = low(centre, 0);
        glm::vec3 head = centre + f * (9.4f * u1); head.y = low(head, 0) + 0.5f * r;
        glm::vec3 look = f; float quick = 4.0f;
        if (in.fighting) {
            head = centre + f * 1.0f + side * (1.5f * std::sin(time * 1.9f)); head.y = up + 8.6f * u1 + 0.6f * std::sin(time * 2.7f);
            look = glm::normalize(in.at - b.at[0] + glm::vec3(1e-4f)); quick = 6.0f;
        } else look = glm::normalize(f + side * (0.35f * std::sin(time * 0.5f)));
        float bow = in.fighting ? 0.8f : 0.3f;
        if (striking && !in.springs) {
            const float t = in.strike, go = std::max(0.05f, in.hitAt - 0.09f);
            const glm::vec3 back = centre - f * (1.8f * u1);
            glm::vec3 to = in.at - centre; const float far = glm::length(glm::vec2(to.x, to.z));
            const glm::vec3 w = flat(to, f); glm::vec3 out = centre + w * std::clamp(far - b.def.headAhead - 1.0f, 5.0f, in.reach); out.y = std::max(low(out, 0) + 0.8f, std::min(in.at.y, up + 9.0f * u1));
            if (t < go) { head = glm::vec3(back.x, up + 9.8f * u1, back.z); jaw = ease(t / go * 1.6f - 0.6f); quick = 9.0f; look = glm::normalize(in.at - b.at[0] + glm::vec3(1e-4f)); }
            else if (t < in.hitAt + 0.10f) { head = out; quick = 38.0f; jaw = 1.0f; bow = 0.15f; look = w; }
            else { const float u = ease((t - in.hitAt - 0.10f) / std::max(0.1f, (in.length - in.hitAt) * 0.7f)); head = glm::mix(glm::vec3(out.x, up + 2.0f, out.z), head, u); quick = 9.0f; jaw = 1.0f - u; bow = 0.3f + 0.7f * u; }
        }
        head = glm::mix(b.at[0], head, std::min(1.0f, dt * quick));
        const glm::vec3 rt = b.at[(size_t)NECK]; glm::vec3 d = head - rt;
        if (const float most = L * NECK * 0.97f, l = glm::length(d); l > most) { head = rt + d * (most / l); }
        b.look = glm::normalize(glm::mix(b.look, look, std::min(1.0f, dt * (striking ? 16.0f : 6.0f))));
        b.at[0] = head;
        // the neck between them: up out of the coil and over toward the head
        const glm::vec3 c1 = rt + glm::vec3(0, L * NECK * 0.42f * bow, 0) - f * (3.0f * bow * u1), c2 = head - b.look * (L * 2.0f) + glm::vec3(0, 0.6f * bow, 0);
        for (int i = 1; i < NECK; i++) {
            const float u = 1.0f - (float)i / NECK, v = 1 - u;
            b.at[(size_t)i] = glm::mix(b.at[(size_t)i], rt * (v * v * v) + c1 * (3 * v * v * u) + c2 * (3 * v * u * u) + head * (u * u * u), std::min(1.0f, dt * std::max(10.0f, quick)));
        }
        // its bones to their lengths: the neck between its two ends, the coil on from there
        for (int it = 0; it < 30; it++) {
            for (int i = NECK - 1; i >= 0; i--) {                                 // (no crease: two bones apart at least so far, the root's too)
                glm::vec3 e = b.at[(size_t)i] - b.at[(size_t)i + 2]; float l = glm::length(e); const float least = 1.45f * L;
                if (l >= least) continue;
                if (l < 1e-2f) { e = glm::vec3(0.1f, 1, 0); l = 1.0f; }
                const float wj = i + 2 >= NECK ? 0.0f : 0.5f, wi = i == 0 ? 0.1f : 1.0f - wj;
                e *= (least - l) / l; b.at[(size_t)i] += e * wi; b.at[(size_t)i + 2] -= e * wj;
            }
            for (int i = 0; i < NECK; i++) {
                glm::vec3 e = b.at[(size_t)i + 1] - b.at[(size_t)i]; float l = glm::length(e); if (l < 1e-3f) { e = glm::vec3(0, 1, 0.1f); l = 1.0f; }
                const float wi = i == 0 ? 0.1f : 1.0f, wj = i + 1 == NECK ? 0.0f : 1.0f;
                e *= (L - l) / (l * (wi + wj)); b.at[(size_t)i] -= e * wi; b.at[(size_t)i + 1] += e * wj;
            }
        }
        for (int i = 1; i < NECK; i++) b.at[(size_t)i].y = std::max(b.at[(size_t)i].y, low(b.at[(size_t)i], i));
    }
    // no bone further in a tick than a strike goes
    for (int i = 1; stretched && i < n; i++) if (const glm::vec3 d = b.at[(size_t)i] - b.was[(size_t)i]; glm::length(d) > 420.0f * dt) b.at[(size_t)i] = b.was[(size_t)i] + d * (420.0f * dt / glm::length(d));
    for (int k = 0; stretched && k < 3; k++) settleOn(1, n);
    if (const glm::vec3 d = b.at[0] - b.at[1]; glm::length(d) > 1e-3f) {       // (its head turns on its neck only so far)
        const glm::vec3 w = glm::normalize(d); const float c = glm::dot(b.look, w);
        if (c < 0.1f) { glm::vec3 o = b.look - w * c; const float l = glm::length(o); o = l > 1e-3f ? o / l : side; b.look = glm::normalize(w * 0.1f + o * 0.995f); }
    }
    b.jaw += (jaw - b.jaw) * std::min(1.0f, dt * 18.0f);
    // its tongue: a few quick flicks, a while between
    const float c = std::fmod(time, in.fighting ? 1.7f : 3.1f);
    tongue = jaw > 0.2f || c > 0.75f ? 0.0f : std::max(0.0f, std::sin(c * 25.1f)) * 0.6f + 0.4f;
    b.tongue = tongue;
    b.settle(dt);
}
