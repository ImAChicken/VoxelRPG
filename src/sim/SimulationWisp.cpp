// Simulation::wispTick: the will-o'-wisps (npc/Wisp.h says how they go about it). (Claude, 2026-12-22)
#include "Simulation.h"
#include "../npc/Brain.h"
#include "../npc/Wisp.h"

namespace {
float flat(glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
glm::vec3 level(glm::vec3 v) { v.y = 0.0f; const float l = glm::length(v); return l > 1e-3f ? v / l : glm::vec3(0, 0, 1); }
glm::vec3 turned(glm::vec3 v, float a) { return { v.x * std::cos(a) - v.z * std::sin(a), v.y, v.x * std::sin(a) + v.z * std::cos(a) }; }
int swingOf(const NpcType& t, const char* id) { for (size_t i = 0; i < t.swings.size(); i++) if (t.swings[i].id == id) return (int)i; return -1; }
}

// The top of the ground under p (from a little over it); false: none near, or it's under water
auto Simulation::wispGround(glm::vec3 p, float up, float down, float& y) const -> bool {
    const int x = (int)std::floor(p.x), z = (int)std::floor(p.z), from = (int)std::floor(p.y + up);
    if (!physics->columnLoaded(x, z)) return false;
    for (int k = from; k > from - (int)(up + down); k--)
        if (physics->worldSolidAt(x, k, z)) {
            y = (float)(k + 1);
            Human probe; probe.position = glm::vec3((float)x + 0.5f, y, (float)z + 0.5f);
            physics->probeWater(probe);
            return probe.waterDepth <= 0.0f;
        }
    return false;
}

// Toward a place at a speed, round what's in the way (it only looks where it's going: a light needs no path)
auto Simulation::wispFly(Npc& n, glm::vec3 goal, float speed, float ease) -> void {
    glm::vec3 to = goal - n.position;
    const float d = glm::length(to);
    n.intent.sprint = true; n.intent.speedScale = 1.0f; n.intent.flyMove = glm::vec3(0.0f);
    if (d < 0.05f || n.flyFast < 1.0f) return;
    to /= d;
    speed *= std::min(1.0f, d / std::max(ease, 0.1f));
    const float side = glm::length(glm::vec2(to.x, to.z));
    if (side > 0.2f) {
        const glm::vec3 ahead = level(to);
        auto open = [&](glm::vec3 way) {
            for (float s : { 4.0f, 8.0f, 12.0f }) for (float h : { 0.0f, 4.0f, 8.0f }) {
                if (s > d + 2.0f) continue;
                const glm::vec3 q = n.position + way * s + glm::vec3(0.0f, h, 0.0f);
                if (physics->worldSolidAt((int)std::floor(q.x), (int)std::floor(q.y), (int)std::floor(q.z))) return false;
            }
            return true;
        };
        bool clear = false;
        for (float a : { 0.0f, 0.6f, -0.6f, 1.2f, -1.2f, 1.9f, -1.9f }) {
            const float s = n.wisp->way * a;
            if (const glm::vec3 way = turned(ahead, s); open(way)) { to = glm::vec3(way.x * side, to.y, way.z * side); clear = true; break; }
        }
        if (!clear) to = glm::vec3(0.0f, 1.0f, 0.0f);         // (shut in: up)
    }
    n.intent.flyMove = to * std::min(1.0f, speed / n.flyFast);
}

auto Simulation::wispTick(const std::vector<Human*>& all, float dt) -> void {
    std::vector<Npc*> leads;
    for (auto& np : npcList.all()) if (np->wisp && !np->puppet && np->type) if (np->wisp->led()) leads.push_back(np.get());
    // an echo whose own is gone goes out with it (taken off the list at the next tick's start: this one still holds it)
    for (auto& np : npcList.all()) {
        Npc& n = *np;
        if (!n.wisp || n.puppet || n.wisp->led() || n.dead()) continue;
        const Npc* l = npcList.find(n.wisp->lead);
        if (!l || l->dead() || !l->wisp) { n.fellOutOfWorld = n.untouchable = true; n.swing = -1; }
    }
    if (leads.empty()) return;
    auto alive = [&](EntityId id) -> Npc* { Npc* n = npcList.find(id); return n && !n->dead() ? n : nullptr; };
    auto fair = [&](const Human& b) { return b.isPlayer() && !b.dead() && !b.flying && static_cast<const Player&>(b).rules().hasBody; };
    // out, or lit again (nothing touches it while it's out). crouching tells a server's clients
    auto out = [](Npc& n, bool dark) { n.untouchable = dark; n.crouching = dark; };

    for (Npc* lp : leads) {
        Npc& n = *lp; Wisp& w = *n.wisp; const WispDef& def = n.type->wisp;
        if (n.dead()) { n.untouchable = false; continue; }
        if (n.tier == (uint8_t)NpcManager::Tier::Frozen) continue;
        w.t += dt;
        const float hover = n.type->hover, bob = std::sin(clock * 1.7f + (float)(n.uuid % 97)) * 1.6f;
        auto over = [&](glm::vec3 p, float h) { float y = p.y - hover; if (float g; wispGround(p, 14.0f, 60.0f, g)) y = g; p.y = y + h; return p; };
        auto to = [&](Wisp::Phase p) { w.phase = p; w.t = 0.0f; };
        auto rest = [&] {
            for (EntityId id : w.echoes) if (Npc* e = npcList.find(id)) e->wisp->lead = ~0ull;      // (nobody's: gone, next tick)
            w.echoes.clear(); w.lit = 0; w.prey = 0; w.lost = 0.0f; w.act = Wisp::Act::Drift; n.swing = -1; n.target = 0; out(n, false);
            n.health = n.healthSeen = n.maxHealth;
            brain::change(n, *this, brain::startState(n));
            to(Wisp::Phase::Wait);
        };
        // whom it's to do with: whoever struck it, or the nearest
        Human* struck = nullptr;
        if (n.sinceHurt < dt * 1.5f) if (Human* h = find(n.lastHitBy); h && fair(*h)) struck = h;
        Human* prey = w.prey ? find(w.prey) : nullptr;
        if (prey && !fair(*prey)) prey = nullptr;

        // ── Somewhere to lead to: off away from the trail, on dry, fairly level ground ──
        if (!w.found && (w.phase == Wisp::Phase::Wait)) {
            float best = -1e9f;
            const glm::vec3 away = level(n.homeFacing);
            for (int i = 0; i < 40; i++) {
                const float a = n.randRange(-1.3f, 1.3f), r = def.haunt * n.randRange(0.65f, 1.0f);
                const glm::vec3 p = n.home + turned(away, a) * r;
                float g = 0.0f, wild = 0.0f; int dry = 0;
                if (!wispGround(p, 40.0f, 90.0f, g)) continue;
                for (int k = 0; k < 6; k++) { float y; if (wispGround(glm::vec3(p.x, g, p.z) + turned(glm::vec3(1, 0, 0), (float)k * 1.047f) * 16.0f, 20.0f, 40.0f, y)) { dry++; wild += std::fabs(y - g); } }
                if (dry < 5) continue;
                const float score = r * 0.4f + (trailNear ? std::min(trailNear(p), 200.0f) * 0.8f : 0.0f) - wild * 1.2f - std::fabs(g - n.home.y) * 0.8f - std::fabs(a) * 12.0f;
                if (score > best) { best = score; w.haunt = glm::vec3(p.x, g, p.z); w.found = true; }
            }
            if (!w.found) { n.homeFacing = turned(away, 1.9f); if (w.t > 4.0f) { w.haunt = n.home; w.found = true; } }        // (try another way; nowhere: it turns where it is)
        }

        if ((w.phase == Wisp::Phase::Wait || w.phase == Wisp::Phase::Lead) && struck) {
            w.prey = struck->uuid; prey = struck;
            w.haunt = glm::vec3(n.position.x, struck->position.y, n.position.z); w.found = true;
            to(Wisp::Phase::Turn);
        }

        if (w.phase == Wisp::Phase::Wait) {
            const float a = clock * 0.35f + (float)(n.uuid % 63);
            wispFly(n, over(n.home + glm::vec3(std::cos(a), 0, std::sin(a)) * 5.0f, hover + bob), 30.0f, 12.0f);
            if (!w.found) continue;
            for (Human* b : all) if (fair(*b) && flat(b->position, n.position) < def.notice && std::fabs(b->position.y - n.position.y) < 60.0f) { w.prey = b->uuid; to(Wisp::Phase::Lead); break; }
        } else if (w.phase == Wisp::Phase::Lead) {
            // another came nearer: it's them it leads
            for (Human* b : all) if (fair(*b) && (!prey || flat(b->position, n.position) + 10.0f < flat(prey->position, n.position)) && flat(b->position, n.position) < def.notice) { prey = b; w.prey = b->uuid; }
            const float behind = prey ? flat(prey->position, n.position) : 1e9f, left = flat(n.position, w.haunt);
            w.lost = behind > Wisp::FORGETS ? w.lost + dt : 0.0f;
            if (w.lost > Wisp::LOST) { rest(); continue; }
            if (left < 14.0f && behind < def.notice) { to(Wisp::Phase::Turn); continue; }
            if (prey) n.face(prey->position);
            if (left < 14.0f || behind > Wisp::WAITS) {                                     // it hangs there for them, coming back a little
                const glm::vec3 at = prey && behind > Wisp::WAITS && behind < Wisp::FORGETS ? n.position + level(prey->position - n.position) * 6.0f : n.position;
                wispFly(n, over(at, hover + bob * 1.5f), 9.0f, 8.0f);
            } else {
                const float speed = std::clamp(18.0f + (Wisp::AHEAD - behind) * 3.0f, 12.0f, 66.0f);
                wispFly(n, over(n.position + level(w.haunt - n.position) * std::min(16.0f, left), hover + bob), speed, 6.0f);
            }
        } else if (w.phase == Wisp::Phase::Turn) {
            if (!prey) { rest(); continue; }
            n.target = w.prey;
            if (n.stateName != "combat") brain::change(n, *this, "combat");
            n.face(prey->position);
            wispFly(n, over(n.position, hover + 3.0f), 12.0f, 6.0f);
            // the echoes, one after another, round them
            if (w.lit < def.echoes && w.t > Wisp::TURNING * (0.3f + 0.6f * (float)w.lit / (float)std::max(1, def.echoes))) {
                const glm::vec3 from = level(n.position - prey->position);
                const float a = 6.2832f * (float)(w.lit + 1) / (float)(def.echoes + 1);
                const glm::vec3 at = over(prey->position + turned(from, a) * def.ring, hover);
                w.lit++;
                const std::string id = n.typeId; const EntityId me = n.uuid;
                if (Npc* e = npcList.spawn(id, at, level(prey->position - at), (uint32_t)(n.uuid * 31u + (uint64_t)w.lit))) {      // (n stays: the list holds pointers)
                    e->wisp->lead = me; e->maxHealth = std::max(1.0f, e->maxHealth * def.echoHealth); e->health = e->healthSeen = e->maxHealth;
                    e->target = w.prey; e->wisp->angle = std::atan2(at.z - prey->position.z, at.x - prey->position.x); e->wisp->way = w.lit % 2 ? 1.0f : -1.0f;
                    brain::change(*e, *this, "combat");
                    w.echoes.push_back(e->uuid);
                }
            }
            if (w.t > Wisp::TURNING) {
                w.angle = std::atan2(n.position.z - prey->position.z, n.position.x - prey->position.x); w.act = Wisp::Act::Drift; w.next = 0.7f;
                to(Wisp::Phase::Fight);
            }
        } else {
            // ── The fight ──
            if (prey) for (EntityId id : w.echoes) if (Npc* e = alive(id)) sawTarget(*e, w.prey);          // (the fight's still on: npc/Encounters.h)
            if (prey) sawTarget(n, w.prey);
            if (struck && struck != prey) { prey = struck; w.prey = struck->uuid; }
            if (!prey) for (Human* b : all) if (fair(*b) && flat(b->position, n.position) < 80.0f) { prey = b; w.prey = b->uuid; break; }
            w.lost = !prey || flat(prey->position, w.haunt) > Wisp::KEEP ? w.lost + dt : 0.0f;
            if (w.lost > 2.5f) { rest(); continue; }
            w.echoes.erase(std::remove_if(w.echoes.begin(), w.echoes.end(), [&](EntityId id) { return !alive(id); }), w.echoes.end());
            std::vector<Npc*> every{ &n };
            for (EntityId id : w.echoes) every.push_back(alive(id));
            // whose move it is
            w.next -= dt;
            if (prey && w.next <= 0.0f && !prey->ragdoll.controlsLocked() && prey->getUpGrace <= 0.0f) {
                std::vector<Npc*> ready;
                for (Npc* e : every) if (e->wisp->act == Wisp::Act::Drift && e->wisp->actT > 0.5f && e->hitstun <= 0.0f && clearLine(e->bodyPoint(0.5f), prey->bodyPoint(0.6f))) ready.push_back(e);
                if (!ready.empty()) {
                    Npc& e = *ready[std::min(ready.size() - 1, (size_t)(n.rand01() * (float)ready.size()))];
                    const int dart = swingOf(*e.type, "dart"), flame = swingOf(*e.type, "flame");
                    float total = 0.0f; for (int k : { dart, flame }) if (k >= 0) total += e.type->swings[(size_t)k].weight;
                    const bool darts = dart >= 0 && (flame < 0 || n.rand01() * total < e.type->swings[(size_t)dart].weight);
                    if (const int k = darts ? dart : flame; k >= 0) { e.startSwing(k, clock); e.wisp->act = darts ? Wisp::Act::Flare : Wisp::Act::Throw; e.wisp->actT = 0.0f; }
                    w.next = n.randRange(def.every[0], def.every[1]);
                } else w.next = 0.25f;
            }
            for (Npc* ep : every) {
                Npc& e = *ep; Wisp& x = *e.wisp;
                e.target = w.prey; x.actT += dt;
                if (e.tier == (uint8_t)NpcManager::Tier::Frozen) continue;
                auto act = [&](Wisp::Act a) { x.act = a; x.actT = 0.0f; };
                const glm::vec3 mid = prey ? prey->position : w.haunt;
                const float sway = std::sin(clock * 2.1f + (float)(e.uuid % 89)) * 2.0f;
                auto ring = [&] { return over(mid + glm::vec3(std::cos(x.angle), 0, std::sin(x.angle)) * (def.ring + sway), 0.0f); };
                if (prey && x.act != Wisp::Act::Dart) e.face(prey->position);
                switch (x.act) {
                case Wisp::Act::Drift: {
                    x.angle += x.way * 0.55f * dt;
                    glm::vec3 g = ring(); g.y = std::clamp(g.y, mid.y - 6.0f, mid.y + 10.0f) + hover + sway;
                    wispFly(e, g, 34.0f, 10.0f);
                    break;
                }
                case Wisp::Act::Flare: {
                    // drawn back a little, then straight at where they are
                    if (!prey) { e.swing = -1; act(Wisp::Act::Drift); break; }
                    const glm::vec3 at = prey->bodyPoint(0.45f) - glm::vec3(0, e.height * 0.5f, 0), d = at - e.position;
                    e.intent.sprint = true; e.intent.flyMove = -level(d) * 0.1f;
                    e.swingT = std::min(e.swingT, Wisp::FLARE);
                    if (x.actT >= Wisp::FLARE) { x.aim = glm::length(d) > 1e-3f ? glm::normalize(d) : e.facing; e.facing = level(x.aim); e.velocity = x.aim * Wisp::DART; act(Wisp::Act::Dart); }
                    break;
                }
                case Wisp::Act::Dart: {
                    const NpcType::Swing& sw = e.type->swings[(size_t)std::max(0, swingOf(*e.type, "dart"))];
                    e.intent.sprint = true; e.intent.flyMove = x.aim;
                    e.velocity = x.aim * Wisp::DART;
                    const bool hit = e.swing < 0 || e.swingDone;
                    bool reached = false;
                    if (!hit) {
                        // (its blow waits until it's at somebody)
                        for (Human* b : all) if (fair(*b)) reached = reached || (flat(b->position, e.position) < sw.reach * 0.75f && e.position.y < b->position.y + b->height + 2.0f && e.position.y + e.height > b->position.y - 2.0f);
                        e.swingT = reached ? sw.hitAt : std::min(e.swingT, sw.hitAt - 0.1f);
                    }
                    const glm::vec3 nose = e.bodyPoint(0.5f) + x.aim * 5.0f;
                    const bool wall = physics->worldSolidAt((int)std::floor(nose.x), (int)std::floor(nose.y), (int)std::floor(nose.z));
                    if (hit || wall || x.actT > Wisp::DART_FOR || e.hitstun > 0.0f) { if (!reached) { e.swingDone = true; e.swing = -1; } e.velocity = x.aim * (hit ? -14.0f : 16.0f); act(Wisp::Act::Spent); }
                    break;
                }
                case Wisp::Act::Throw:
                    e.intent.flyMove = glm::vec3(0.0f);
                    if (e.swing < 0) act(Wisp::Act::Spent);
                    break;
                case Wisp::Act::Spent: {
                    glm::vec3 g = over(e.position, hover * 0.8f);
                    wispFly(e, g, 10.0f, 5.0f);
                    if (x.actT > Wisp::SPENT) {                        // out, and round to somewhere else
                        e.swing = -1; act(Wisp::Act::Out);
                        x.angle += n.randRange(1.6f, 4.6f); x.way = n.rand01() < 0.5f ? 1.0f : -1.0f;
                    }
                    break;
                }
                case Wisp::Act::Out: {
                    glm::vec3 g = ring(); g.y += hover;
                    wispFly(e, g, 70.0f, 8.0f);
                    if (x.actT > Wisp::DARK && (glm::length(g - e.position) < 12.0f || x.actT > 2.2f)) act(Wisp::Act::Drift);
                    break;
                }
                }
                out(e, x.act == Wisp::Act::Out);
            }
        }
    }
}
