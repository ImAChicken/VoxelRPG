// SpellSystem.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "SpellSystem.h"
#include "../entity/Player.h"

auto SpellSystem::castFrom(Human& c, const spell::Def& d, float power, int depth) -> void {
        if (depth == 0 && d.cooldown > 0.0f) setCooldown(c, d);
        if (d.use == spell::Use::Toggle && depth == 0) { toggleAura(c, d); return; }
        glm::vec3 dir = aimOf(c, d);
        glm::vec3 from = c.position + glm::vec3(0.0f, c.height * 0.7f, 0.0f);
        world.spellFx(d, Cast, from, dir, c.uuid, 0);
        deliver(d, c.uuid, &c, from, dir, power, depth);
    }

auto SpellSystem::tick(float dt) -> void {
        flyBolts(dt);
        runZones(dt);
        for (Beam& b : beamList) b.age += dt;
        beamList.erase(std::remove_if(beamList.begin(), beamList.end(), [](const Beam& b) { return b.age > BEAM_SHOW; }), beamList.end());
        for (Human* h : world.spellBodies()) {
            channelTick(*h, dt);
            auraTick(*h, dt);
            statusTick(*h, dt);
            for (auto& c : h->cooldowns) c.second -= dt;
            h->cooldowns.erase(std::remove_if(h->cooldowns.begin(), h->cooldowns.end(), [](auto& c) { return c.second <= 0.0f; }), h->cooldowns.end());
        }
    }

auto SpellSystem::apply(const spell::Def& d, uint64_t owner, Human& t, glm::vec3 at, glm::vec3 dir, float power, float k) -> void {
        if (t.dead()) {
            // a player down for less than respawn::REVIVE_WINDOW: a heal brings them back up where they lie (the
            // Simulation stands them up: game/Respawn.h); nothing else reaches a body
            if (!t.canRevive()) return;
            for (const spell::Effect& e : d.effects)
                if (e.kind == spell::EffectKind::Heal)
                    t.health = std::min(t.maxHealth, t.health + e.amount * power * (e.falloff + (1.0f - e.falloff) * std::clamp(k, 0.0f, 1.0f)));
            if (t.health > 0.0f) t.health = std::max(t.health, 1.0f);
            return;
        }
        glm::vec3 flat(dir.x, 0.0f, dir.z);
        flat = glm::length(flat) > 1e-3f ? glm::normalize(flat) : glm::vec3(0, 0, 1);
        float dmg = 0.0f, poise = 0.0f, knock = 0.0f, lift = 0.2f;
        bool knockdown = false, struck = false;
        for (const spell::Effect& e : d.effects) {
            float f = e.falloff + (1.0f - e.falloff) * std::clamp(k, 0.0f, 1.0f);
            switch (e.kind) {
            case spell::EffectKind::Damage:
                dmg += e.amount * power * f * (1.0f - std::clamp(t.resist[(int)e.element], -1.0f, 1.0f));
                struck = true;
                break;
            case spell::EffectKind::Poise:
                poise += e.amount * power * f; knockdown = knockdown || e.knockdown; struck = true;
                break;
            case spell::EffectKind::Push: {
                float sp = e.amount * power * f;
                if (std::fabs(sp) > std::fabs(knock)) { knock = sp; lift = e.lift; }
                struck = true;
                break;
            }
            case spell::EffectKind::Status:
                addStatus(t, e.status, e.time, e.amount * power, owner);
                if (e.status == spell::Status::Freeze) { t.velocity.x = t.velocity.z = 0.0f; t.attack = AttackState(); }
                break;
            case spell::EffectKind::Heal:
                t.health = std::min(t.maxHealth, t.health + e.amount * power * f);
                break;
            case spell::EffectKind::Ward:
                t.ward = std::max(t.ward, e.amount * power);
                t.wardLeft = std::max(t.wardLeft, e.time > 0.0f ? e.time : 10.0f);
                break;
            case spell::EffectKind::Blink: blink(t, e.amount * power); break;
            case spell::EffectKind::Light: world.spellFx(d, Light, at, glm::vec3(0.0f, e.time, 0.0f), owner, t.uuid); break;
            case spell::EffectKind::Place: break;          // (where it lands, not on a body)
            }
        }
        if (struck) {
            glm::vec3 push = knock < 0.0f ? -flat : flat;
            world.spellHit(owner, t, dmg, poise, knockdown, at, push, std::fabs(knock), lift);
        }
    }

auto SpellSystem::reaches(const spell::Def& d, uint64_t owner, const Human& b) -> bool {
        if (b.dead()) {
            // a fallen player who can still be revived (game/Respawn.h): a heal for allies reaches them
            if (!b.canRevive() || d.targets == spell::Targets::Enemies) return false;
            bool heals = false;
            for (const spell::Effect& e : d.effects) heals = heals || e.kind == spell::EffectKind::Heal;
            if (!heals) return false;
            Human* c = world.spellBody(owner);
            return d.targets == spell::Targets::All || (c && c->isPlayer() && b.isPlayer());
        }
        Human* c = world.spellBody(owner);
        switch (d.targets) {
        case spell::Targets::Self:    return b.uuid == owner;
        case spell::Targets::All:     return true;
        case spell::Targets::Allies:  return c ? (b.uuid == owner || world.spellAlly(*c, b)) : b.isPlayer();
        default:                      return b.uuid != owner && (c ? world.spellEnemy(*c, b) : b.isPlayer());
        }
    }

auto SpellSystem::aimOf(Human& c, const spell::Def& d) -> glm::vec3 {
        glm::vec3 f = c.attack.active() ? c.attack.dir : c.facing;
        f.y = 0.0f;
        f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, 1);
        glm::vec3 from = c.position + glm::vec3(0.0f, c.height * 0.7f, 0.0f);
        glm::vec3 aim = f;
        aimDist = d.range;
        // an NPC: at its target (the spell's own aim help is for players)
        if (!c.isPlayer()) {
            if (Human* t = world.spellBody(npcTarget ? npcTarget(c) : 0); t && !t->dead()) {
                glm::vec3 to = t->position + glm::vec3(0.0f, t->height * 0.5f, 0.0f) - from;
                float dist = glm::length(to);
                if (dist > 1e-3f) {
                    aimDist = std::min(dist, d.range);
                    float tt = dist / std::max(d.speed, 1.0f);
                    return glm::normalize(to + glm::vec3(0.0f, 0.5f * d.gravity * tt * tt, 0.0f));
                }
            }
        }
        if (c.isPlayer()) {
            float pr = glm::radians(std::clamp(c.aimPitch, -80.0f, 80.0f));
            aim = glm::normalize(f * std::cos(pr) + glm::vec3(0.0f, std::sin(pr), 0.0f));
        }
        if (d.assist <= 0.0f) return aim;
        float best = std::cos(glm::radians(d.assist));
        glm::vec3 pick = aim;
        for (Human* b : world.spellBodies()) {
            if (b == &c || !reaches(d, c.uuid, *b) || d.targets != spell::Targets::Enemies) continue;
            glm::vec3 to = b->position + glm::vec3(0.0f, b->height * 0.5f, 0.0f) - from;
            float dist = glm::length(to);
            if (dist < 1e-3f || dist > d.range) continue;
            glm::vec3 fl = glm::normalize(glm::vec3(to.x, 0.0f, to.z) + glm::vec3(1e-6f));
            float c2 = glm::dot(fl, f);
            if (c2 < best || !world.spellClear(from, from + to)) continue;
            best = c2;
            aimDist = dist;
            float t = dist / std::max(d.speed, 1.0f);                    // lifted for the drop on the way
            pick = glm::normalize(to + glm::vec3(0.0f, 0.5f * d.gravity * t * t, 0.0f));
        }
        return pick;
    }

auto SpellSystem::deliver(const spell::Def& d, uint64_t owner, Human* c, glm::vec3 from, glm::vec3 dir, float power, int depth, bool child) -> void {
        glm::vec3 flat(dir.x, 0.0f, dir.z);
        flat = glm::length(flat) > 1e-3f ? glm::normalize(flat) : glm::vec3(0, 0, 1);
        const uint32_t first = nextId + 1;         // (for a server's clients: its bolts' and zones' ids)
        glm::vec3 shownAt = from;                  // … and where it went
        switch (d.delivery) {
        case spell::Delivery::Self:
            if (c) { apply(d, owner, *c, from, flat, power); world.spellFx(d, Hit, from, flat, owner, owner); }
            else burst(d, owner, from, flat, std::max(d.radius, 3.0f), power);    // from a point: those right there
            break;
        case spell::Delivery::Touch: {
            float reach = std::min(d.range, TOUCH_REACH);
            Human* best = nullptr; float bestD = 1e9f;
            float cosArc = std::cos(glm::radians(std::clamp(d.arc, 0.0f, 180.0f)));
            for (Human* b : world.spellBodies()) {
                if (!reaches(d, owner, *b)) continue;
                glm::vec3 off = b->position - (c ? c->position : from); off.y = 0.0f;
                float dist = glm::length(off) - b->hitRadius;
                if (dist > reach) continue;
                if (glm::length(off) > 1e-3f && glm::dot(glm::normalize(off), flat) < cosArc && dist > 1.0f) continue;
                if (dist < bestD) { bestD = dist; best = b; }
            }
            if (best) {
                glm::vec3 at = best->bodyPoint(0.6f);
                apply(d, owner, *best, at, flat, power);
                world.spellFx(d, Hit, at, flat, owner, best->uuid);
                castChild(d.onHit, owner, at, flat, power, depth);
            }
            break;
        }
        case spell::Delivery::Cone: {
            float cosArc = std::cos(glm::radians(std::clamp(d.arc, 0.0f, 180.0f)));
            glm::vec3 base = c ? c->position : from;
            for (Human* b : world.spellBodies()) {
                if (!reaches(d, owner, *b)) continue;
                glm::vec3 to = b->position - base; to.y = 0.0f;
                float dist = glm::length(to);
                if (dist > d.range || dist < 1e-3f) continue;
                glm::vec3 bd = to / dist;
                if (glm::dot(bd, flat) < cosArc) continue;
                if (!world.spellClear(from, b->position + glm::vec3(0.0f, b->height * 0.6f, 0.0f))) continue;
                glm::vec3 at = b->bodyPoint(0.6f);
                apply(d, owner, *b, at, bd, power, 1.0f - dist / d.range);
                world.spellFx(d, Hit, at, bd, owner, b->uuid);
            }
            castChild(d.onHit, owner, from + flat * d.range * 0.5f, flat, power, depth);
            break;
        }
        case spell::Delivery::Projectile: {
            int n = std::max(1, d.count);
            for (int i = 0; i < n; i++) {
                float yaw = (i - (n - 1) * 0.5f) * glm::radians(d.spread);
                glm::vec3 v(dir.x * std::cos(yaw) - dir.z * std::sin(yaw), dir.y, dir.x * std::sin(yaw) + dir.z * std::cos(yaw));
                Bolt b;
                b.id = ++nextId; b.d = &d; b.owner = owner; b.power = power; b.depth = depth;
                b.pos = from + glm::normalize(glm::vec3(v.x, 0.0f, v.z) + glm::vec3(1e-6f)) * ((c ? c->radius() : 0.0f) + 1.0f);
                b.vel = glm::normalize(v) * d.speed;
                b.bounces = d.bounces; b.pierce = d.pierce;
                boltList.push_back(b);
            }
            break;
        }
        case spell::Delivery::Beam: {
            glm::vec3 end = from + dir * d.range;
            int pierce = d.pierce;
            std::vector<uint64_t> hit;
            bool stop = false;
            for (float s = STEP; s <= d.range && !stop; s += STEP) {
                glm::vec3 q = from + dir * s;
                for (Human* b : world.spellBodies()) {
                    if (!reaches(d, owner, *b) || std::find(hit.begin(), hit.end(), b->uuid) != hit.end()) continue;
                    if (!inBody(*b, q, 0.5f)) continue;
                    hit.push_back(b->uuid);
                    apply(d, owner, *b, q, dir, power);
                    world.spellFx(d, Hit, q, dir, owner, b->uuid);
                    if (pierce-- <= 0) { end = q; stop = true; break; }
                }
                if (stop) break;
                if (world.spellSolid((int)std::floor(q.x), (int)std::floor(q.y), (int)std::floor(q.z))) { end = q; stop = true; }
            }
            Beam bm; bm.d = &d; bm.a = from; bm.b = end;
            beamList.push_back(bm);
            shownAt = end;
            if (stop) castChild(d.onHit, owner, end, dir, power, depth);
            break;
        }
        case spell::Delivery::Area: {
            glm::vec3 at = c && d.atSelf ? c->position : !c ? from : groundAlong(from, dir, std::min(d.range, aimDist + 1.0f));
            Zone z = zone(d, owner, at, power, depth);
            z.radius = d.radius;
            shownAt = at;
            placeEffects(d, owner, at, flat);
            zoneList.push_back(z);
            runZone(zoneList.back(), 0.0f);                          // its first go, now
            break;
        }
        case spell::Delivery::Wall: {
            glm::vec3 centre = (c ? c->position : from) + flat * std::max(d.range, 4.0f);
            centre = ground(centre);
            shownAt = centre;
            glm::vec3 side(-flat.z, 0.0f, flat.x);
            if (!d.place.empty()) {
                // turned to lie across the way (a quarter turn per 90°)
                int rot = ((int)std::lround(std::atan2(flat.z, flat.x) / 1.5707963f) + 1) % 4;
                rot = (rot + 4) % 4;
                world.spellPlace(owner, d.place, centre + glm::vec3(0, 1, 0),
                                 glm::ivec3((int)std::floor(centre.x), (int)std::floor(centre.y) - 1, (int)std::floor(centre.z)), rot);
            }
            if (!d.effects.empty()) {
                Zone z = zone(d, owner, centre, power, depth);
                z.strip = true; z.a = centre - side * (d.width * 0.5f); z.b = centre + side * (d.width * 0.5f);
                z.radius = 2.0f;
                zoneList.push_back(z);
            }
            world.spellFx(d, Hit, centre, flat, owner, 0);
            break;
        }
        case spell::Delivery::Rune: {
            glm::vec3 at = c ? groundAlong(from, dir, std::max(std::min(d.range, aimDist + 1.0f), 2.0f)) : ground(from);
            Zone z = zone(d, owner, at, power, depth);
            z.rune = true; z.arm = RUNE_ARM; z.radius = d.radius;
            if (z.left <= 0.0f) z.left = 60.0f;
            shownAt = at;
            zoneList.push_back(z);
            break;
        }
        case spell::Delivery::Ground: {
            // where it aims, on the ground (or round the caster: at = "self")
            glm::vec3 at = c && d.atSelf ? ground(c->position + glm::vec3(0, 1, 0))
                         : c ? groundAlong(from, dir, std::max(std::min(d.range, aimDist + 1.0f), 2.0f)) : ground(from);
            world.spellGround(d.ground, owner, at, flat, power);
            world.spellFx(d, Hit, at, flat, owner, 0);
            break;
        }
        case spell::Delivery::Summon: {
            glm::vec3 base = c ? c->position : from;
            int n = std::max(1, d.count);
            for (int i = 0; i < n; i++) {
                float a = std::atan2(flat.z, flat.x) + (i - (n - 1) * 0.5f) * 0.9f;
                glm::vec3 at = ground(base + glm::vec3(std::cos(a), 0.0f, std::sin(a)) * 6.0f + glm::vec3(0, 2, 0));
                world.spellSummon(d.summon, at, flat, owner, d.duration > 0.0f ? d.duration : 30.0f);
                world.spellFx(d, Hit, at, flat, owner, 0);
            }
            break;
        }
        }
        world.spellCast(d, owner, from, dir, shownAt, power, child, first);
    }

auto SpellSystem::show(const spell::Def& d, uint64_t owner, glm::vec3 from, glm::vec3 dir, glm::vec3 at, float power, uint32_t first) -> void {
        glm::vec3 flat(dir.x, 0.0f, dir.z);
        flat = glm::length(flat) > 1e-3f ? glm::normalize(flat) : glm::vec3(0, 0, 1);
        const Human* c = world.spellBody(owner);
        switch (d.delivery) {
        case spell::Delivery::Projectile: {
            int n = std::max(1, d.count);
            for (int i = 0; i < n; i++) {
                float yaw = (i - (n - 1) * 0.5f) * glm::radians(d.spread);
                glm::vec3 v(dir.x * std::cos(yaw) - dir.z * std::sin(yaw), dir.y, dir.x * std::sin(yaw) + dir.z * std::cos(yaw));
                Bolt b;
                b.id = ++nextId; b.d = &d; b.owner = owner; b.power = power;
                b.ghost = true; b.server = first + (uint32_t)i;
                b.pos = from + glm::normalize(glm::vec3(v.x, 0.0f, v.z) + glm::vec3(1e-6f)) * ((c ? c->radius() : 0.0f) + 1.0f);
                b.vel = glm::normalize(v) * d.speed;
                b.bounces = d.bounces;
                boltList.push_back(b);
            }
            break;
        }
        case spell::Delivery::Beam: {
            Beam bm; bm.d = &d; bm.a = from; bm.b = at;
            beamList.push_back(bm);
            break;
        }
        case spell::Delivery::Area: case spell::Delivery::Wall: case spell::Delivery::Rune: {
            if (d.delivery == spell::Delivery::Wall && d.effects.empty()) break;   // (only a structure: the server sets it down)
            Zone z = zone(d, owner, at, power, 0);
            z.ghost = true; z.server = first;
            z.radius = d.radius;
            if (d.delivery == spell::Delivery::Wall) {
                glm::vec3 side(-flat.z, 0.0f, flat.x);
                z.strip = true; z.a = at - side * (d.width * 0.5f); z.b = at + side * (d.width * 0.5f); z.radius = 2.0f;
            }
            if (d.delivery == spell::Delivery::Rune) { z.rune = true; z.arm = RUNE_ARM; if (z.left <= 0.0f) z.left = 60.0f; }
            zoneList.push_back(z);
            break;
        }
        default: break;        // the rest is the moment's flash (Msg::Spell fx), the server's ground effects and summons
        }
    }

auto SpellSystem::gone(const spell::Def& d, uint64_t owner, uint32_t id, glm::vec3 at) -> void {
        for (size_t i = 0; i < boltList.size(); i++)
            if (boltList[i].ghost && boltList[i].server == id && boltList[i].d == &d) { boltList.erase(boltList.begin() + (long)i); return; }
        for (size_t i = 0; i < zoneList.size(); i++)
            if (zoneList[i].ghost && zoneList[i].server == id && zoneList[i].d == &d) { zoneList.erase(zoneList.begin() + (long)i); return; }
        // yours, flown here ahead of the server's (a round trip): the nearest of that spell
        long best = -1; float bestD = 40.0f;
        for (size_t i = 0; i < boltList.size(); i++) {
            const Bolt& b = boltList[i];
            if (b.ghost || b.owner != owner || b.d != &d) continue;
            float dd = glm::length(b.pos - at);
            if (dd < bestD) { bestD = dd; best = (long)i; }
        }
        if (best >= 0) boltList.erase(boltList.begin() + best);
    }

auto SpellSystem::burst(const spell::Def& d, uint64_t owner, glm::vec3 at, glm::vec3 dir, float radius, float power) -> void {
        for (Human* b : world.spellBodies()) {
            if (!reaches(d, owner, *b)) continue;
            float dist = glm::length(b->bodyPoint(0.5f) - at);
            if (dist > radius + b->hitRadius) continue;
            apply(d, owner, *b, b->bodyPoint(0.5f), dir, power, 1.0f - dist / std::max(radius, 1e-3f));
        }
    }

auto SpellSystem::placeEffects(const spell::Def& d, uint64_t owner, glm::vec3 at, glm::vec3 dir) -> void {
        (void)dir;
        for (const spell::Effect& e : d.effects)
            if (e.kind == spell::EffectKind::Place && !e.place.empty())
                world.spellPlace(owner, e.place, at + glm::vec3(0, 0.5f, 0),
                                 glm::ivec3((int)std::floor(at.x), (int)std::floor(at.y) - 1, (int)std::floor(at.z)), 0);
    }

auto SpellSystem::groundAlong(glm::vec3 from, glm::vec3 dir, float range) -> glm::vec3 {
        glm::vec3 last = from;
        for (float s = STEP; s <= range; s += STEP) {
            glm::vec3 q = from + dir * s;
            if (world.spellSolid((int)std::floor(q.x), (int)std::floor(q.y), (int)std::floor(q.z))) break;
            last = q;
        }
        return ground(last);
    }

auto SpellSystem::flyBolts(float dt) -> void {
        for (size_t i = 0; i < boltList.size();) {
            Bolt& p = boltList[i];
            const spell::Def& d = *p.d;
            // homing: turned toward an enemy ahead
            if (d.homing > 0.0f && !p.ghost) {
                glm::vec3 v = glm::normalize(p.vel);
                Human* tgt = nullptr; float best = std::cos(glm::radians(40.0f));
                for (Human* b : world.spellBodies()) {
                    if (!reaches(d, p.owner, *b)) continue;
                    glm::vec3 to = b->bodyPoint(0.5f) - p.pos;
                    float l = glm::length(to);
                    if (l < 1e-3f || l > d.range) continue;
                    float c2 = glm::dot(to / l, v);
                    if (c2 > best) { best = c2; tgt = b; }
                }
                if (tgt) {
                    glm::vec3 want = glm::normalize(tgt->bodyPoint(0.5f) - p.pos);
                    float ang = std::acos(std::clamp(glm::dot(v, want), -1.0f, 1.0f));
                    float turn = glm::radians(d.homing) * dt;
                    if (ang > 1e-4f) {
                        float k = std::min(1.0f, turn / ang);
                        p.vel = glm::normalize(glm::mix(v, want, k)) * glm::length(p.vel);
                    }
                }
            }
            glm::vec3 from = p.pos;
            p.vel.y -= d.gravity * dt;
            glm::vec3 to = p.pos + p.vel * dt;
            float len = glm::length(to - from);
            int steps = std::max(1, (int)std::ceil(len / STEP));
            bool done = false;
            glm::vec3 prev = from;
            for (int s = 1; s <= steps && !done; s++) {
                glm::vec3 q = from + (to - from) * ((float)s / steps);
                for (Human* b : world.spellBodies()) {
                    if (p.ghost) break;                          // (a server's: it says when it hits)
                    if (b->uuid == p.owner || !reaches(d, p.owner, *b)) continue;
                    if (std::find(p.passed.begin(), p.passed.end(), b->uuid) != p.passed.end()) continue;
                    if (!inBody(*b, q, 0.6f)) continue;
                    glm::vec3 dir = glm::length(p.vel) > 1e-3f ? glm::normalize(p.vel) : glm::vec3(0, 0, 1);
                    boltHits++;
                    apply(d, p.owner, *b, q, dir, p.power);
                    world.spellFx(d, Hit, q, dir, p.owner, b->uuid);
                    castChild(d.onHit, p.owner, q, dir, p.power, p.depth);
                    if (p.pierce > 0) { p.pierce--; p.passed.push_back(b->uuid); continue; }
                    done = true;
                    break;
                }
                if (done) break;
                glm::ivec3 v((int)std::floor(q.x), (int)std::floor(q.y), (int)std::floor(q.z));
                if (world.spellSolid(v.x, v.y, v.z) || q.y < 0.0f) {
                    if (p.bounces > 0) {
                        // off the wall: the parts of its way that went into it turn back
                        glm::ivec3 pv((int)std::floor(prev.x), (int)std::floor(prev.y), (int)std::floor(prev.z));
                        bool flipped = false;
                        for (int ax = 0; ax < 3; ax++) {
                            if (pv[ax] == v[ax]) continue;
                            glm::ivec3 t = pv; t[ax] = v[ax];
                            if (world.spellSolid(t.x, t.y, t.z)) { p.vel[ax] = -p.vel[ax] * 0.85f; flipped = true; }
                        }
                        if (!flipped) p.vel = -p.vel * 0.85f;
                        p.bounces--;
                        to = prev;
                        if (!p.ghost) world.spellFx(d, Tick, prev, glm::normalize(p.vel + glm::vec3(1e-6f)), p.owner, 0);
                        break;
                    }
                    if (p.ghost) { done = true; break; }        // (into a wall: gone, the flash is the server's)
                    glm::vec3 dir = glm::length(p.vel) > 1e-3f ? glm::normalize(p.vel) : glm::vec3(0, 0, 1);
                    world.spellFx(d, Hit, prev, dir, p.owner, 0);
                    for (const spell::Effect& e : d.effects)
                        if (e.kind == spell::EffectKind::Place && !e.place.empty()) world.spellPlace(p.owner, e.place, prev, v, 0);
                    castChild(d.onHit, p.owner, prev, dir, p.power, p.depth);
                    done = true;
                    break;
                }
                prev = q;
            }
            p.travelled += len;
            p.pos = to;
            if (!done && p.travelled > d.range) {
                if (!p.ghost) {
                    world.spellFx(d, Expire, p.pos, glm::normalize(p.vel + glm::vec3(1e-6f)), p.owner, 0);
                    castChild(d.onExpire, p.owner, p.pos, glm::normalize(p.vel + glm::vec3(1e-6f)), p.power, p.depth);
                }
                done = true;
            }
            if (done && !p.ghost) world.spellGone(d, p.owner, p.id, p.pos);
            if (done) boltList.erase(boltList.begin() + (long)i);
            else i++;
        }
    }

auto SpellSystem::runZones(float dt) -> void {
        for (size_t i = 0; i < zoneList.size();) {
            bool gone = runZone(zoneList[i], dt);
            if (gone) zoneList.erase(zoneList.begin() + (long)i);
            else i++;
        }
    }

auto SpellSystem::runZone(Zone& z, float dt) -> bool {
        const spell::Def& d = *z.d;
        z.age += dt;
        z.left -= dt;
        z.next -= dt;
        if (z.ghost) return z.left <= 0.0f && !z.rune;     // (a server's: drawn; a rune goes when the server says)
        if (z.rune) {
            z.arm -= dt;
            if (z.left <= 0.0f) { world.spellFx(d, Expire, z.pos, glm::vec3(0, 1, 0), z.owner, 0); world.spellGone(d, z.owner, z.id, z.pos); return true; }
            if (z.arm > 0.0f) return false;
            for (Human* b : world.spellBodies()) {
                if (!reaches(d, z.owner, *b)) continue;
                if (glm::length(glm::vec2(b->position.x - z.pos.x, b->position.z - z.pos.z)) > z.radius + b->hitRadius) continue;
                if (std::fabs(b->position.y - z.pos.y) > 4.0f) continue;
                // set off
                world.spellFx(d, Hit, z.pos, glm::vec3(0, 1, 0), z.owner, b->uuid);
                if (!d.onHit.empty()) castChild(d.onHit, z.owner, z.pos, glm::vec3(0, 1, 0), z.power, z.depth);
                else burst(d, z.owner, z.pos, glm::vec3(0, 1, 0), z.radius, z.power);
                world.spellGone(d, z.owner, z.id, z.pos);
                return true;
            }
            return false;
        }
        if (z.next <= 0.0f) {
            z.next += std::max(d.every, 0.05f);
            for (Human* b : world.spellBodies()) {
                if (!reaches(d, z.owner, *b)) continue;
                glm::vec3 p = b->bodyPoint(0.3f);
                float dist;
                if (z.strip) {
                    glm::vec3 ab = z.b - z.a, ap = p - z.a;
                    float u = std::clamp(glm::dot(glm::vec2(ap.x, ap.z), glm::vec2(ab.x, ab.z)) / std::max(glm::dot(glm::vec2(ab.x, ab.z), glm::vec2(ab.x, ab.z)), 1e-3f), 0.0f, 1.0f);
                    glm::vec3 c = z.a + ab * u;
                    dist = glm::length(glm::vec2(p.x - c.x, p.z - c.z));
                    if (dist > z.radius + b->hitRadius || std::fabs(p.y - z.pos.y) > d.height + 2.0f) continue;
                } else {
                    dist = glm::length(glm::vec2(p.x - z.pos.x, p.z - z.pos.z));
                    if (dist > z.radius + b->hitRadius || p.y < z.pos.y - 4.0f || p.y > z.pos.y + std::max(z.radius, 8.0f)) continue;
                }
                glm::vec3 out = p - z.pos; out.y = 0.0f;
                out = glm::length(out) > 1e-3f ? glm::normalize(out) : glm::vec3(0, 0, 1);
                apply(d, z.owner, *b, p, out, z.power, 1.0f - dist / std::max(z.radius, 1e-3f));
            }
            world.spellFx(d, Tick, z.pos, glm::vec3(0, 1, 0), z.owner, 0);
        }
        if (z.left <= 0.0f) {
            world.spellFx(d, Expire, z.pos, glm::vec3(0, 1, 0), z.owner, 0);
            castChild(d.onExpire, z.owner, z.pos, glm::vec3(0, 1, 0), z.power, z.depth);
            return true;
        }
        return false;
    }

auto SpellSystem::channelTick(Human& h, float dt) -> void {
        AttackState& a = h.attack;
        if (!a.active() || h.dead() || !a.d->channel || a.d->spell.empty()) return;
        if (a.t < a.d->activeStart || !a.held || a.channelled >= a.d->channelMax) return;
        const spell::Def* d = gSpells.find(a.d->spell);
        if (!d) return;
        float& pool = h.isPlayer() ? h.mana : h.stamina;           // (a player's mana; an NPC's stamina)
        if (!h.infiniteStamina) pool -= d->drain * dt;
        if (pool <= 0.0f) { pool = 0.0f; a.channelled = a.d->channelMax; return; }   // spent: it ends
        float every = std::max(d->every, 0.05f);
        while ((float)(a.ticks + 1) * every <= a.channelled) {
            a.ticks++;
            castFrom(h, *d, a.power, 1);
        }
    }

auto SpellSystem::auraTick(Human& h, float dt) -> void {
        if (!h.aura) return;
        const spell::Def& d = *h.aura;
        if (h.dead()) { h.aura = nullptr; return; }
        float& pool = h.isPlayer() ? h.mana : h.stamina;           // (a player's mana; an NPC's stamina)
        if (!h.infiniteStamina) pool -= d.drain * dt;
        if (!h.isPlayer()) h.staminaWait = std::max(h.staminaWait, 0.2f);
        if (pool <= 0.0f) { pool = 0.0f; h.aura = nullptr; world.spellFx(d, AuraOff, h.position, glm::vec3(0, 1, 0), h.uuid, 0); return; }
        h.auraTick -= dt;
        if (h.auraTick > 0.0f) return;
        h.auraTick += std::max(d.every, 0.1f);
        glm::vec3 at = h.position + glm::vec3(0.0f, h.height * 0.5f, 0.0f);
        for (Human* b : world.spellBodies()) {
            if (!reaches(d, h.uuid, *b)) continue;
            float dist = glm::length(b->bodyPoint(0.5f) - at);
            if (dist > d.radius + b->hitRadius) continue;
            glm::vec3 out = b->position - h.position; out.y = 0.0f;
            apply(d, h.uuid, *b, b->bodyPoint(0.5f), glm::length(out) > 1e-3f ? glm::normalize(out) : glm::vec3(0, 0, 1), 1.0f,
                  1.0f - dist / std::max(d.radius, 1e-3f));
        }
        world.spellFx(d, Tick, h.position, glm::vec3(0, 1, 0), h.uuid, 0);
    }

auto SpellSystem::addStatus(Human& t, spell::Status s, float time, float amount, uint64_t from) -> void {
        if (s == spell::Status::None || time <= 0.0f) return;
        for (Human::StatusOn& x : t.statuses)
            if (x.kind == s) { x.left = std::max(x.left, time); x.amount = std::max(x.amount, amount); x.from = from; return; }
        Human::StatusOn x; x.kind = s; x.left = time; x.amount = amount; x.from = from; x.tick = DOT_EVERY;
        t.statuses.push_back(x);
    }

auto SpellSystem::statusTick(Human& h, float dt) -> void {
        if (h.wardLeft > 0.0f) { h.wardLeft -= dt; if (h.wardLeft <= 0.0f) { h.wardLeft = 0.0f; h.ward = 0.0f; } }
        h.tickFood(dt);                                          // meals (Human::FoodOn)
        if (h.isPlayer() && !h.dead() && h.health < h.maxHealth) {
            const Player& player = static_cast<const Player&>(h);
            const auto& inv = player.inventory;
            const int set = std::clamp(inv.activeWeapon, 0, CombatKit::SETS - 1);
            for (uint16_t id : player.kit.sets[set].charms) {
                if (id && gItems.get(id).name == "renewal_charm" && inv.find(id) >= 0) {
                    h.health = std::min(h.maxHealth, h.health + 3.0f * dt);
                    break; // both slots can reference the same inventory item
                }
            }
        }
        if (h.statuses.empty()) return;
        for (Human::StatusOn& x : h.statuses) {
            x.left -= dt;
            if (h.dead()) continue;
            if (x.kind == spell::Status::Regen) { h.health = std::min(h.maxHealth, h.health + x.amount * dt); continue; }
            if (x.kind == spell::Status::Burn || x.kind == spell::Status::Poison) {
                x.tick -= dt;
                if (x.tick <= 0.0f && x.left > -dt) {
                    x.tick += DOT_EVERY;
                    spell::Element el = x.kind == spell::Status::Burn ? spell::Element::Fire : spell::Element::Nature;
                    float dmg = x.amount * (1.0f - std::clamp(h.resist[(int)el], -1.0f, 1.0f));
                    world.spellHit(x.from, h, dmg, 0.0f, false, h.bodyPoint(0.5f), glm::vec3(0.0f), 0.0f, 0.0f);
                }
            }
        }
        h.statuses.erase(std::remove_if(h.statuses.begin(), h.statuses.end(), [](const Human::StatusOn& x) { return x.left <= 0.0f; }), h.statuses.end());
    }

auto SpellSystem::blink(Human& h, float dist) -> void {
        glm::vec3 f = h.facing; f.y = 0.0f;
        f = glm::length(f) > 1e-3f ? glm::normalize(f) : glm::vec3(0, 0, 1);
        glm::vec3 best = h.position;
        for (float s = 1.0f; s <= dist; s += 1.0f) {
            glm::vec3 p = h.position + f * s;
            if (!world.spellRoom(p, h.radius(), h.height)) {
                // a step up?
                if (world.spellRoom(p + glm::vec3(0, 3, 0), h.radius(), h.height)) { best = p + glm::vec3(0, 3, 0); continue; }
                break;
            }
            if (!world.spellClear(best + glm::vec3(0, h.height * 0.5f, 0), p + glm::vec3(0, h.height * 0.5f, 0))) break;
            best = p;
        }
        h.position = best;
        h.velocity = glm::vec3(f.x, 0.0f, f.z) * 10.0f;
    }
