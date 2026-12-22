// Simulation::swarmTick: the viper swarms (npc/ViperSwarm.h says how they go about it). (Claude, 2026-12-22)
#include "Simulation.h"
#include "../npc/Brain.h"
#include "../npc/Viper.h"
#include "../npc/ViperSwarm.h"

namespace {
float flat(glm::vec3 a, glm::vec3 b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }
glm::vec2 way(glm::vec3 from, glm::vec3 to) { const glm::vec2 d(to.x - from.x, to.z - from.z); const float l = glm::length(d); return l > 1e-3f ? d / l : glm::vec2(0, 1); }
}

auto Simulation::swarmTick(const std::vector<Human*>& all, float dt) -> void {
    std::vector<Npc*> kin;
    for (auto& np : npcList.all()) if (np->viper && np->chain && np->chain->def.swarm > 0 && !np->puppet) kin.push_back(np.get());
    if (kin.empty()) { swarmList.clear(); return; }
    auto alive = [&](EntityId id) -> Npc* { Npc* n = npcList.find(id); return n && !n->dead() ? n : nullptr; };
    auto fair = [&](const Npc& n, const Human& b) { return !b.dead() && !b.flying && &b != &n && !(b.chain && b.chain->def.swarm) && mayHit(n, b) && !(b.isPlayer() && !static_cast<const Player&>(b).rules().hasBody); };
    for (Npc* n : kin) if (n->dead() && n->swarm) {
        n->swarm = 0; n->chain->shut = false;
        if (auto it = ballCuts.find(n->lastHitBy); it != ballCuts.end()) it->second.killed++;
    }
    {
        std::vector<Npc*> living; for (Npc* n : kin) if (!n->dead()) living.push_back(n);
        cutsOnly(all, living, ViperSwarm::LIGHT_CUTS, ViperSwarm::HEAVY_CUTS);
    }

    for (size_t si = 0; si < swarmList.size();) {
        ViperSwarm& s = swarmList[si];
        s.line.erase(std::remove_if(s.line.begin(), s.line.end(), [&](EntityId id) { return !alive(id); }), s.line.end());
        Npc* h = alive(s.head);
        // ── The head: killed, or only struck, the next in line leads ──
        const bool struck = h && (h->sinceHurt < dt * 1.5f || !h->hits.empty() || glm::length(h->pendingShove) > 9.0f || (h->swing < 0 && h->shoveTime > 0.0f));
        if ((!h || struck) && !s.line.empty()) {
            if (h) { s.line.push_back(h->uuid); h->swarmFight = false; }
            // (the foremost that isn't off biting)
            size_t k = 0; for (size_t i = 0; i < s.line.size(); i++) if (Npc* n = alive(s.line[i]); n && n != h && n->swing < 0 && clock > n->swarmRun) { k = i; break; }
            Npc* next = alive(s.line[k]); s.line.erase(s.line.begin() + (long)k);
            if (h) next->home = h->home;
            h = next; s.head = h->uuid; s.led++;
            h->swarmRun = 0.0f; h->path.clear();
            for (EntityId id : s.line) alive(id)->swarm = s.head;
            h->swarm = s.head; h->swarmFight = s.fight;
            if (s.fight) h->target = s.prey;
        }
        if (!h || s.line.empty()) {                                  // the last of it: a snake like any other
            if (h) { h->swarm = 0; h->swarmFight = false; if (s.fight) if (Human* t = find(s.prey)) { NpcEvent e; e.kind = NpcEvent::Kind::SawEnemy; e.who = t->uuid; e.at = t->position; h->post(e); } }
            swarmList.erase(swarmList.begin() + (long)si);
            continue;
        }
        std::vector<Npc*> line; for (EntityId id : s.line) line.push_back(alive(id));
        auto giveUp = [&](const char* then) {
            s.fight = false; s.prey = 0; s.unseen = 0.0f; h->swarmFight = false; h->target = 0;
            for (Npc* n : line) { n->target = 0; n->swarmRun = 0.0f; }
            for (Npc* n : line) leaveFight(*n, "lost");
            leaveFight(*h, "lost");
            brain::change(*h, *this, then);
        };
        if (h->tier == (uint8_t)NpcManager::Tier::Frozen) {          // (everyone's far off: none of them goes anywhere)
            if (s.fight) giveUp("return");
            for (Npc* n : line) n->intent.move = glm::vec2(0.0f);
            si++; continue;
        }
        s.peak = std::max(s.peak, s.size());
        std::vector<Npc*> every = line; every.push_back(h);

        // ── Whom they're after: anyone one of them sees close by, or who hurt one ──
        Human* prey = s.prey ? find(s.prey) : nullptr;
        if (prey && !fair(*h, *prey)) prey = nullptr;
        bool sees = false;
        if (clock >= s.look) {
            s.look = clock + 0.25f;
            const float up = 5.0f;
            if (s.fight && prey) for (const Npc* n : every) if (glm::length(prey->position - n->position) < ViperSwarm::KEEP && clearLine(n->position + glm::vec3(0, up, 0), prey->bodyPoint(0.7f))) { sees = true; break; }
            if (!sees) {
                float best = 1e9f; Human* found = nullptr;
                for (Human* b : all) {
                    if (!fair(*h, *b)) continue;
                    for (const Npc* n : every) {
                        const float d = glm::length(b->position - n->position); const bool hurt = n->lastHitBy == b->uuid && n->sinceHurt < 2.0f;
                        if (d < best && d < (hurt ? ViperSwarm::KEEP : ViperSwarm::NOTICE) && clearLine(n->position + glm::vec3(0, up, 0), b->bodyPoint(0.7f))) { best = d; found = b; }
                    }
                }
                if (found) { prey = found; sees = true; }
            }
            if (sees) {
                if (!s.fight || s.prey != prey->uuid) {
                    s.fight = true; s.prey = prey->uuid; s.t = 0.0f; s.through = false; s.nextBite = clock + 0.5f; s.side = h->rand01() < 0.5f ? 1.0f : -1.0f;
                    h->swarmFight = true; h->target = s.prey; h->swing = -1;
                }
                for (Npc* n : every) if (!fights.of(n->uuid)) { n->target = s.prey; joinFight(*n, s.prey); }      // (each of them's in it: it's won when the last one's dead)
                s.unseen = 0.0f; sawTarget(*h, s.prey);
            } else if (s.fight) s.unseen += 0.25f;
        }
        if (s.fight && prey && s.unseen <= 0.0f) s.seenAt = prey->position;
        if (s.fight && (!prey || s.unseen > ViperSwarm::FORGET || (h->type->leash > 0.0f && flat(h->position, h->home) > h->type->leash && s.unseen > 1.0f))) {
            giveUp("return");
        }

        // ── The head's way ──
        s.drop(h->position);
        const float pace = glm::length(glm::vec2(h->velocity.x, h->velocity.z));
        s.still = pace < 2.5f ? s.still + dt : 0.0f;
        if (s.fight) {
            s.t += dt;
            const glm::vec3 at = s.seenAt; const glm::vec2 off = way(at, h->position); const float d = flat(h->position, at);
            glm::vec3 to;
            if (s.through) {                                         // over them and out the other side, the rest after it
                to = s.beyond;
                if (flat(h->position, to) < 7.0f || s.t > 2.4f) { s.through = false; s.t = 0.0f; if (h->rand01() < 0.4f) s.side = -s.side; }
            } else {
                const float ring = 24.0f + 5.0f * std::sin(clock * 1.1f), a = s.side * 0.85f, c = std::cos(a), sn = std::sin(a);
                to = at + glm::vec3(off.x * c - off.y * sn, 0, off.x * sn + off.y * c) * ring;
                if (s.t > 1.6f + 1.6f * h->rand01() && d < 40.0f && s.unseen <= 0.0f) { s.through = true; s.t = 0.0f; s.beyond = at - glm::vec3(off.x, 0, off.y) * 27.0f; }
            }
            if (h->swing < 0 && clock > h->swarmRun) { h->walkTo(*this, to, d > 60.0f ? 0.8f : 0.66f, true, 0.5f); }
            h->stateName = "combat";
        }

        // ── Who breaks off to bite ──
        if (s.fight && prey && s.unseen <= 0.0f && clock >= s.nextBite) {
            int out = 0; Npc* go = nullptr; float best = ViperSwarm::RANGE;
            for (Npc* n : every) {
                if (n->swing >= 0 || clock < n->swarmRun) { out++; continue; }
                if (n == h && s.size() > 4) continue;                // (the head leads: it bites when there are few)
                const float d = glm::length(prey->position - n->position);
                if (n->grounded && clock >= n->swarmReady && d < best) { best = d; go = n; }
            }
            if (go && out < ViperSwarm::BITERS) { go->swarmRun = clock + 1.8f; go->target = s.prey; s.nextBite = clock + ViperSwarm::EVERY; }
        }
        auto bite = [&](Npc& n) {
            const float d = flat(n.position, prey->position);
            const glm::vec2 w = way(n.position, prey->position);
            if (d < 14.0f && n.grounded && std::fabs(prey->position.y - n.position.y) < 9.0f) {
                std::vector<int> can; for (int i = 0; i < (int)n.type->swings.size(); i++) if (n.swingPick(i, clock)) can.push_back(i);
                if (!can.empty()) {
                    n.facing = glm::vec3(w.x, 0, w.y); n.startSwing(can[(size_t)(n.rand01() * 0.999f * (float)can.size())], clock);
                    n.swarmReady = clock + n.randRange(2.0f, 3.8f); n.swarmRun = 0.0f; n.intent.move = glm::vec2(0.0f);
                    return;
                }
            }
            n.intent.move = w; n.facing = glm::vec3(w.x, 0, w.y); n.intent.sprint = true; n.intent.speedScale = 0.75f;
        };
        if (s.fight && prey && h->swing < 0 && clock <= h->swarmRun) bite(*h);

        // ── The rest: each its own way along the crumbs ──
        const bool nest = !s.fight && s.still > 0.8f;
        for (int k = 0; k < (int)line.size(); k++) {
            Npc& n = *line[(size_t)k];
            n.swarm = s.head; n.stateName = s.fight ? "combat" : "idle"; n.intent.jump = false;
            n.stamina = n.maxStamina;
            if (n.swing >= 0) { n.intent.move = glm::vec2(0.0f); continue; }
            if (s.fight && prey && clock <= n.swarmRun) { bite(n); continue; }
            const glm::vec3 at = nest ? h->position + ViperSwarm::nestOf(k) : s.along(h->position, ViperSwarm::backOf(k), ViperSwarm::asideOf(k) + 1.3f * std::sin(clock * 1.7f + (float)k * 2.1f));
            const float e = flat(n.position, at); const glm::vec2 w = way(n.position, at);
            if (e < (nest ? 2.5f : pace < 3.0f ? 2.0f : 0.8f)) { n.intent.move = glm::vec2(0.0f); n.swarmStuck = 0.0f; continue; }
            const float want = std::clamp(((nest ? 0.0f : pace) + e * 2.6f) / Human::SPRINT_SPEED, 0.16f, 0.85f);
            n.swarmStuck = glm::length(glm::vec2(n.velocity.x, n.velocity.z)) < want * 12.0f ? n.swarmStuck + dt : std::max(0.0f, n.swarmStuck - dt * 2.0f);
            if (e > 50.0f || n.swarmStuck > 1.2f) { n.walkTo(*this, at, want, true, 1.0f); if (n.swarmStuck > 3.0f) n.swarmStuck = 0.0f; }     // (off the trail, or something's in its way)
            else { n.intent.move = w; n.facing = glm::vec3(w.x, 0, w.y); n.intent.sprint = true; n.intent.speedScale = want; if (n.swarmStuck > 0.35f) n.intent.jump = true; }
        }
        h->stamina = h->maxStamina;
        si++;
    }

    // ── On their own: into the nearest swarm, or a new one ──
    std::vector<Npc*> alone;
    for (Npc* n : kin) if (!n->dead() && !n->swarm && n->tier != (uint8_t)NpcManager::Tier::Frozen) alone.push_back(n);
    for (Npc* n : alone) {
        ViperSwarm* to = nullptr; float best = ViperSwarm::GATHER;
        for (ViperSwarm& s : swarmList) if (Npc* h = alive(s.head)) if (const float d = flat(n->position, h->position); d < best && s.size() < ViperSwarm::MOST) { best = d; to = &s; }
        if (!to) {
            Npc* other = nullptr; for (Npc* o : alone) if (o != n && !o->swarm && flat(o->position, n->position) < ViperSwarm::GATHER) other = o;
            if (!other) continue;                                    // (one by itself: its own brain)
            ViperSwarm s; s.head = n->uuid; n->swarm = n->uuid; n->swarmFight = false; swarmList.push_back(s);
            continue;
        }
        to->line.push_back(n->uuid); n->swarm = to->head; n->swing = -1; n->intent = HumanIntent(); n->swarmFight = false;
        leaveFight(*n, "joined");
    }
}
