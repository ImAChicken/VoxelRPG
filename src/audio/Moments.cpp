// Moments.h's function bodies: the menus, finds, the ATVs' engines, the golden pole
#include "Moments.h"
#include <algorithm>
#include <cmath>

namespace sound {

void Moments::ui(const char* c, float gain, float pitch) {
    if (!gAudio.ok()) return;
    PlayDesc d; d.inWorld = false; d.bus = Bus::Interface; d.gain = gain; d.pitch = pitch;
    gAudio.play(gSfx.get(sfx::Kind::Ui, c, n++), d);
}
uint32_t Moments::cue(const char* c, glm::vec3 at, float gain, float pitch) {
    if (!gAudio.ok()) return 0;
    PlayDesc d; d.pos = at; d.gain = gain; d.pitch = pitch;
    return gAudio.play(gSfx.get(sfx::Kind::Cue, c, n++), d);
}
void Moments::make(sfx::Kind k, glm::vec3 at, bool here, float gain, float pitch) {
    if (!gAudio.ok()) return;
    PlayDesc d; d.pos = at; d.inWorld = !here; d.gain = gain; d.pitch = pitch;
    gAudio.play(gSfx.get(k, "air", n++), d);
}

void Moments::menus(float dt, NavCue did, const std::string& label, bool menu, bool chest) {
    clock += dt;
    if (did == NavCue::Back) { ui("back"); lastBack = clock; }
    else if (did == NavCue::Click) {
        if (label.rfind("Cook", 0) == 0 || label.rfind("Roast", 0) == 0) ui("cook");
        else ui("click");
    }
    else if (did == NavCue::Choice) ui("choice");
    else if (did == NavCue::Slide && clock - lastMove > 0.05f) { ui("slide"); lastMove = clock; }
    else if (did == NavCue::Move && clock - lastMove > 0.05f && clock - opened > 0.2f) { ui("move"); lastMove = clock; }
    if (menu != wasMenu) {
        if (menu) { ui(chest ? "chest_open" : "open"); opened = clock; }
        else if (wasChest) ui("chest_close");
        else if (clock - lastBack > 0.3f) ui("close");           // (its Back button already said so)
        wasMenu = menu; wasChest = chest;
    }
}

void Moments::coins(int now) {
    if (now >= 0 && lastCoins >= 0 && now != lastCoins) ui("coins");
    lastCoins = now;
}

void Moments::pickup(int rarity) {
    if (rarity >= 3) { ui("find"); lastPick = clock; return; }
    if (clock - lastPick < 0.07f) return;                        // (a pile of them: not all at once)
    lastPick = clock;
    ui("pickup", 0.9f + 0.1f * rarity, 1.0f + 0.12f * rarity + 0.03f * (float)(n % 3u));
}

void Moments::atvs(float dt, const std::vector<std::unique_ptr<Atv>>& all, glm::vec3 ear) {
    if (!gAudio.ok() || dt <= 0.0f) return;
    for (auto& [id, e] : engines) e.seen = false;
    for (const auto& v : all) {
        Engine& e = engines[v->id];
        const bool fresh = !e.seen && e.last == glm::vec3(0.0f);
        e.seen = true;
        const bool on = v->rider != 0 && !v->wrecked();
        if (on && !e.on && !fresh) cue("engine_start", v->pos, 0.8f, 1.25f);
        // how fast, by where it's been: true for others' on a server too
        const float now = fresh ? 0.0f : glm::length(glm::vec2(v->pos.x - e.last.x, v->pos.z - e.last.z)) / dt;
        const float gained = (std::min(now, Atv::TOP_SPEED * 1.5f) - e.speed) * (1.0f - std::exp(-dt * 8.0f));
        e.speed += gained; e.last = v->pos; e.on = on;
        if (v->grounded) { if (e.air > 0.35f) cue("atv_land", v->pos, std::clamp(0.4f + e.air * 0.4f, 0.4f, 1.0f), 0.8f); e.air = 0.0f; } else e.air = std::max(e.air, v->airTime);
        const bool near = glm::length(v->pos - ear) < 420.0f;
        e.gain += ((on && near ? 1.0f : 0.0f) - e.gain) * (1.0f - std::exp(-dt * (on ? 4.0f : 7.0f)));
        if (on && near && !gAudio.playing(e.id)) {
            const sfx::Buffer& b = gSfx.get(sfx::Kind::Engine, "atv", 0);
            PlayDesc d; d.pos = v->pos; d.gain = 0.0f;
            e.id = gAudio.play(b, d);
        }
        if (!e.id) continue;
        if (!on && e.gain < 0.02f) { gAudio.stop(e.id); e.id = 0; continue; }
        // four gears: it climbs through each and drops back at the change; pulling hard is a little more, the air free
        const float f = std::clamp(e.speed / Atv::TOP_SPEED, 0.0f, 1.0f) * 3.999f, gear = std::floor(f), in = f - gear;
        float want = e.speed < 4.0f ? 0.0f : 0.30f + 0.10f * gear + (0.45f - 0.05f * gear) * in + std::clamp(gained / dt / 200.0f, -0.1f, 0.2f);
        if (!v->grounded && v->airTime > 0.15f && on) want = std::min(1.1f, want + 0.3f);
        e.rev += (want - e.rev) * (1.0f - std::exp(-dt * 9.0f));
        gAudio.setPos(e.id, v->pos);
        gAudio.setPitch(e.id, 0.85f + 1.25f * e.rev);
        gAudio.setGain(e.id, e.gain * (0.45f + 0.55f * std::min(1.0f, e.rev)));
    }
    for (auto it = engines.begin(); it != engines.end();)
        if (!it->second.seen) { if (it->second.id) gAudio.stop(it->second.id); it = engines.erase(it); } else ++it;
}

void Moments::pole(float dt, const Pole& p) {
    if (!p.state) return;
    const corruption::State& c = *p.state;
    using P = corruption::Phase;
    const bool red = p.blood > 0.0f;
    const glm::vec2 off(p.you.x - c.centre.x, p.you.z - c.centre.z);
    const float d = glm::length(off);
    // the circle's edge nearest you: where the wall of mist stands
    const glm::vec3 wall(c.centre.x + off.x / std::max(d, 1.0f) * c.radius, p.you.y, c.centre.z + off.y / std::max(d, 1.0f) * c.radius);
    if (p.world != world) {
        if (known && (pocket || c.pocket)) make(sfx::Kind::Mist, wall, true, c.pocket ? 0.8f : 0.6f, c.pocket ? 0.8f : 1.1f);     // carried across
    } else if (c.phase != phase) {
        if (c.phase == P::Spreading) {                            // touched
            if (red) make(sfx::Kind::Omen, c.centre + glm::vec3(0, 12, 0), d < 260.0f, 1.0f);
            else make(sfx::Kind::Shimmer, c.centre + glm::vec3(0, 12, 0), d < 120.0f, 0.8f);
        } else if (c.phase == P::Open && phase == P::Spreading) make(sfx::Kind::Mist, wall, d < c.radius + 60.0f, 1.0f);
        else if (c.phase == P::Done && c.pocket) make(sfx::Kind::Shimmer, p.you, true, 0.9f, 0.8f);      // it's over
    }
    // the ground itself: louder as the red spreads, then the pocket's, low, till it's won
    float want = 0.0f;
    if (!c.pocket && c.phase == P::Spreading) want = (0.35f + 0.65f * std::clamp(c.t / 8.0f, 0.0f, 1.0f)) * std::clamp(1.0f - (d - c.radius) / 500.0f, 0.0f, 1.0f);
    else if (!c.pocket && c.phase == P::Open) want = 0.30f * std::clamp(1.0f - std::fabs(d - c.radius) / 160.0f, 0.0f, 1.0f);
    else if (c.pocket && c.phase != P::Done) want = 0.28f;
    if (!red) want *= 0.3f;
    rumbleGain += (want - rumbleGain) * (1.0f - std::exp(-dt * 1.8f));
    if (gAudio.ok()) {
        if (rumbleGain > 0.004f && !gAudio.playing(rumble)) { PlayDesc r; r.inWorld = false; r.gain = 0.0f; rumble = gAudio.play(gSfx.get(sfx::Kind::Rumble, "air", 0), r); }
        if (rumble) { if (rumbleGain <= 0.004f) { gAudio.stop(rumble); rumble = 0; } else gAudio.setGain(rumble, rumbleGain); }
    }
    // home: the red going out of the sky
    if (!c.pocket && p.fading > 0.0f && p.fading < 1.0f && lastFade >= 1.0f && red) make(sfx::Kind::Shimmer, p.you, true, 0.55f, 0.6f);
    lastFade = p.fading;
    // and the ring reaching the lake
    const float r = c.glows() ? c.glowRing() : 0.0f;
    if (p.lake.z > 0.0f && r > 0.0f && r < 1.0e5f && p.world == world) {
        const glm::vec2 to(p.lake.x - c.glowFrom.x, p.lake.y - c.glowFrom.z);
        const float reach = std::max(1.0f, glm::length(to) - p.lake.z);
        if (ring < reach && r >= reach) {
            const glm::vec2 y(p.you.x - p.lake.x, p.you.z - p.lake.y);
            const float yd = std::max(1.0f, glm::length(y)), s = std::min(1.0f, p.lake.z * 0.9f / yd);
            make(sfx::Kind::Shimmer, glm::vec3(p.lake.x + y.x * s, p.lake.w, p.lake.y + y.y * s), yd < p.lake.z + 200.0f, 1.0f);
        }
    }
    ring = r;
    world = p.world; phase = c.phase; pocket = c.pocket; known = true;
}

void Moments::stopLoops() {
    for (auto& [id, e] : engines) if (e.id) gAudio.stop(e.id);
    engines.clear();
    if (rumble) gAudio.stop(rumble);
    rumble = 0; rumbleGain = 0.0f; known = false; world.clear(); phase = corruption::Phase::None; pocket = false; ring = 0.0f; lastFade = 0.0f;
}

} // namespace sound
