// Encounters.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Encounters.h"

auto encounter::slotAngle(Slot s) -> float {               // degrees from the front, positive to the target's left
    switch (s) {
    case Slot::Front: return 0.0f;
    case Slot::FrontLeft: return 45.0f;
    case Slot::FrontRight: return -45.0f;
    case Slot::Left: return 90.0f;
    case Slot::Right: return -90.0f;
    case Slot::RearLeft: return 135.0f;
    case Slot::RearRight: return -135.0f;
    case Slot::RearFlank: return 180.0f;
    default: return 0.0f;
    }
}

auto encounter::Registry::crumbAt(EntityId player, float time) const -> const Crumb* {
        auto it = trails.find(player);
        if (it == trails.end()) return nullptr;
        const Crumb* best = nullptr;
        for (const Crumb& c : it->second) { if (c.time <= time + 1e-3f) best = &c; else break; }
        return best ? best : (it->second.empty() ? nullptr : &it->second.front());
    }

auto encounter::Registry::join(EntityId npc, const std::string& npcName, const NpcType* type, EntityId player) -> Encounter& {
        Encounter* withNpc = of(npc);
        Encounter* withPlayer = ofPlayer(player);
        Encounter* e;
        if (withNpc && withPlayer && withNpc != withPlayer) e = merge(*withNpc, *withPlayer);
        else if (withNpc) e = withNpc;
        else if (withPlayer) e = withPlayer;
        else e = open();
        if (!e->has(e->players, player)) { e->players.push_back(player); e->tally[player].player = player; }
        if (!e->has(e->npcs, npc)) { e->npcs.push_back(npc); e->enemyNames.push_back(npcName); }
        if (!e->has(e->active, npc)) e->active.push_back(npc);
        e->lastSeen[player] = hooks.now ? hooks.now() : 0.0f;
        claimSlot(*e, npc, type, player);
        return *e;
    }

auto encounter::Registry::leave(EntityId npc, const std::string& reason) -> void {
        Encounter* e = of(npc);
        if (!e) return;
        e->active.erase(std::remove(e->active.begin(), e->active.end(), npc), e->active.end());
        e->claims.erase(std::remove_if(e->claims.begin(), e->claims.end(), [&](auto& c) { return c.npc == npc; }), e->claims.end());
        for (auto& [t, v] : e->tokens) v.erase(std::remove(v.begin(), v.end(), npc), v.end());
        if (reason == "fled") e->fled++;
    }

auto encounter::Registry::hit(EntityId attacker, EntityId target, float damage) -> void {
        for (auto& e : list) {
            if (e.ended >= 0.0f) continue;
            if (e.has(e.players, attacker) && e.has(e.npcs, target)) e.tally[attacker].dealt += damage;
            if (e.has(e.players, target) && e.has(e.npcs, attacker)) e.tally[target].taken += damage;
        }
    }

auto encounter::Registry::killed(EntityId killer, EntityId victim, float xp) -> void {
        for (auto& e : list) {
            if (e.ended >= 0.0f) continue;
            if (e.has(e.npcs, victim)) {
                e.killed++;
                e.xpPool += xp;
                if (e.has(e.players, killer)) e.tally[killer].kills++;
            }
            if (e.has(e.players, victim)) e.tally[victim].died = true;
        }
        leave(victim, "dead");
    }

auto encounter::Registry::update(const std::function<bool(EntityId)>& playerGone) -> std::vector<uint32_t> {
        std::vector<uint32_t> closed;
        float now = hooks.now ? hooks.now() : 0.0f;
        for (auto& e : list) {
            if (e.ended >= 0.0f) continue;
            bool anyPlayer = false;
            for (EntityId p : e.players) {
                PlayerTally& t = e.tally[p];
                if (t.escaped || t.died) continue;
                if (playerGone(p)) { t.died = true; continue; }
                if (now - e.lastSeen[p] > ESCAPE_AFTER) { t.escaped = true; continue; }
                anyPlayer = true;
            }
            if (e.active.empty() || !anyPlayer) {
                e.ended = now;
                int share = 0;
                for (EntityId p : e.players) if (!e.tally[p].died) share++;
                for (EntityId p : e.players) {
                    PlayerTally& t = e.tally[p];
                    t.xp = (!t.died && share) ? e.xpPool / share : 0.0f;   // shared by those still standing
                }
                e.claims.clear(); e.tokens.clear();
                closed.push_back(e.id);
            }
        }
        // forget old ones
        list.erase(std::remove_if(list.begin(), list.end(), [&](const Encounter& e) { return e.ended >= 0.0f && now - e.ended > 30.0f; }), list.end());
        return closed;
    }

auto encounter::Registry::slotSpot(EntityId npc, glm::vec3 targetPos, glm::vec3 targetFacing, glm::vec3 npcPos,
                  glm::vec3& out, bool& engage, Slot& slot, float dt,
                  float engageDist, float holdDist) -> bool {
        Encounter* e = of(npc);
        if (!e) return false;
        const Encounter::Claim* c = nullptr;
        for (auto& x : e->claims) if (x.npc == npc) c = &x;
        if (!c) return false;
        slot = c->slot;
        engage = hasToken(*e, c->target, npc);
        // the one going next comes in partway, so you can see it coming
        bool next = !engage && nextUp(*e, c->target) == npc;
        float dist = engage ? engageDist : next ? (engageDist + holdDist) * 0.5f : holdDist;
        glm::vec2& f = frontFor(*e, c->target, targetPos, npcPos);
        // the front holder defines the front; it turns slowly toward the target's facing
        glm::vec2 tf(targetFacing.x, targetFacing.z);
        if (glm::length(tf) > 1e-3f) {
            tf = glm::normalize(tf);
            float a = std::atan2(f.y, f.x), b = std::atan2(tf.y, tf.x);
            float d = std::remainder(b - a, 6.2831853f);
            a += std::clamp(d, -FRONT_TURN * dt, FRONT_TURN * dt);
            f = glm::vec2(std::cos(a), std::sin(a));
        }
        glm::vec2 dir;
        if (c->slot == Slot::Ring) {
            glm::vec2 off(npcPos.x - targetPos.x, npcPos.z - targetPos.z);
            dir = glm::length(off) > 1e-3f ? glm::normalize(off) : f;
        } else {
            float r = glm::radians(slotAngle(c->slot));
            glm::vec2 left(f.y, -f.x);
            dir = f * std::cos(r) + left * std::sin(r);
        }
        glm::vec3 want = targetPos + glm::vec3(dir.x, 0.0f, dir.y) * dist;
        glm::vec3 stand;
        out = (hooks.standNear && hooks.standNear(want, stand)) ? stand : want;
        return true;
    }

auto encounter::Registry::huntSpot(EntityId npc, glm::vec3 targetPos, glm::vec3 npcPos, glm::vec3& out, bool& engage, float dt,
                  float engageDist, float ring, float orbit) -> bool {
        Encounter* e = of(npc);
        if (!e) return false;
        const Encounter::Claim* c = claimOf(*e, npc);
        if (!c) return false;
        engage = hasToken(*e, c->target, npc);
        const bool next = !engage && nextUp(*e, c->target) == npc;
        int idx = 0, count = 0;
        for (const auto& x : e->claims) {
            if (x.target != c->target || !e->has(e->active, x.npc)) continue;
            if (x.npc == npc) idx = count;
            count++;
        }
        count = std::max(count, 1);
        const float way = huntWay(c->target);
        auto [it, fresh] = e->huntTurn.try_emplace(c->target, 0.0f);
        if (fresh) {
            // the ring starts turned so this one's place is where it is now
            glm::vec2 off(npcPos.x - targetPos.x, npcPos.z - targetPos.z);
            if (glm::length(off) > 1e-3f) it->second = std::atan2(off.y, off.x) - 6.2831853f * idx / count;
        }
        if (idx == 0) it->second += way * orbit * dt;               // (the first in the ring turns it, once a tick)
        float a = it->second + 6.2831853f * idx / count;
        glm::vec2 dir(std::cos(a), std::sin(a));
        float dist = engage ? engageDist : next ? ring * 0.75f : ring;
        glm::vec3 want = targetPos + glm::vec3(dir.x, 0.0f, dir.y) * dist;
        glm::vec3 stand;
        out = (hooks.standNear && hooks.standNear(want, stand)) ? stand : want;
        return true;
    }

auto encounter::Registry::requestAttack(EntityId npc, int attackers, bool turns) -> bool {
        Encounter* e = of(npc);
        if (!e) return true;                    // not in one: free to swing
        const Encounter::Claim* c = claimOf(*e, npc);
        if (!c) return true;
        auto& v = e->tokens[c->target];
        if (std::find(v.begin(), v.end(), npc) != v.end()) return true;
        const float now = hooks.now ? hooks.now() : 0.0f;
        auto& q = e->waiting[c->target];
        // forget those that stopped asking (dead, moved on)
        q.erase(std::remove_if(q.begin(), q.end(), [&](auto& w) { return now - w.second > 3.0f || !e->has(e->active, w.first); }), q.end());
        auto mine = std::find_if(q.begin(), q.end(), [&](auto& w) { return w.first == npc; });
        if (mine != q.end()) mine->second = now; else q.push_back({ npc, now });
        bool full = (int)v.size() >= attackers;
        bool early = turns && now < e->nextAt[c->target];
        bool notFirst = turns && !q.empty() && q.front().first != npc;
        if (full || early || notFirst) return false;
        q.erase(std::remove_if(q.begin(), q.end(), [&](auto& w) { return w.first == npc; }), q.end());
        v.push_back(npc);
        return true;
    }

auto encounter::Registry::releaseAttack(EntityId npc, float gap) -> void {
        Encounter* e = of(npc);
        if (!e) return;
        const float now = hooks.now ? hooks.now() : 0.0f;
        for (auto& [t, v] : e->tokens) {
            auto it = std::find(v.begin(), v.end(), npc);
            if (it == v.end()) continue;
            v.erase(it);
            e->nextAt[t] = std::max(e->nextAt[t], now + gap);
        }
    }

auto encounter::Registry::open() -> Encounter* {
        Encounter e;
        e.id = nextId++;
        e.started = hooks.now ? hooks.now() : 0.0f;
        list.push_back(e);
        opened.push_back(e.id);
        return &list.back();
    }

auto encounter::Registry::merge(Encounter& a, Encounter& b) -> Encounter* {
        bool aOlder = a.started < b.started || (a.started == b.started && a.id < b.id);
        uint32_t keep = aOlder ? a.id : b.id, drop = aOlder ? b.id : a.id;
        Encounter& k = *byId(keep);
        Encounter& d = *byId(drop);
        for (EntityId p : d.players) if (!k.has(k.players, p)) k.players.push_back(p);
        for (EntityId n : d.npcs) if (!k.has(k.npcs, n)) k.npcs.push_back(n);
        for (EntityId n : d.active) if (!k.has(k.active, n)) k.active.push_back(n);
        for (auto& s : d.enemyNames) k.enemyNames.push_back(s);
        for (auto& c : d.claims) k.claims.push_back(c);
        for (auto& [t, f] : d.front) if (!k.front.count(t)) k.front[t] = f;
        for (auto& [t, v] : d.tokens) for (EntityId n : v) k.tokens[t].push_back(n);
        for (auto& [p, t] : d.lastSeen) k.lastSeen[p] = std::max(k.lastSeen[p], t);
        for (auto& [p, t] : d.tally) {
            PlayerTally& x = k.tally[p];
            x.player = p; x.kills += t.kills; x.dealt += t.dealt; x.taken += t.taken; x.died |= t.died;
        }
        k.xpPool += d.xpPool; k.killed += d.killed; k.fled += d.fled;
        merged.push_back({ keep, drop });
        uint32_t keepId = keep;
        list.erase(std::remove_if(list.begin(), list.end(), [&](const Encounter& e) { return e.id == drop; }), list.end());
        opened.erase(std::remove(opened.begin(), opened.end(), drop), opened.end());
        return byId(keepId);
    }

auto encounter::Registry::claimSlot(Encounter& e, EntityId npc, const NpcType* type, EntityId target) -> void {
        for (auto& c : e.claims) if (c.npc == npc) { if (c.target == target) return; c.target = target; }
        e.claims.erase(std::remove_if(e.claims.begin(), e.claims.end(), [&](auto& c) { return c.npc == npc; }), e.claims.end());
        std::vector<Slot> prefs = type && !type->slots.empty() ? type->slots : std::vector<Slot>{ Slot::Front, Slot::Ring };
        auto taken = [&](Slot s) {
            if (s == Slot::Ring) return false;              // the ring holds any number
            for (auto& c : e.claims) if (c.target == target && c.slot == s) return true;
            return false;
        };
        Slot pick = Slot::Ring;
        for (Slot s : prefs) if (!taken(s)) { pick = s; break; }
        if (pick == Slot::Ring)                              // all of its favourites taken: any free one
            for (int i = 0; i < (int)Slot::Ring; i++) if (!taken((Slot)i)) { pick = (Slot)i; break; }
        e.claims.push_back({ npc, target, pick });
    }
