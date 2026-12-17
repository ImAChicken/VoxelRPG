#pragma once
#include "NpcTypes.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

using EntityId = uint64_t;   // (as in npc/Npc.h: so this header compiles on its own)

// ══════════════════════════════════════════════════════════
// Encounters — fights as things the game keeps track of
// ══════════════════════════════════════════════════════════
// An ENCOUNTER opens when the first NPC goes from alert into
// combat against a player, and closes when every NPC in it is
// dead, has fled or gone home — or the players in it are dead or
// got away (no NPC in it has seen them for ESCAPE_AFTER). Opening
// and closing are events (the client shows its popups then).
//
// One encounter per player while they're apart; when one NPC
// fights players from two encounters, they MERGE into one.
// Encounters don't split; each player gets their own review of
// the shared fight (their kills, damage, and a share of XP).
//
// POSITIONS around a target ("slots"). Each NPC type has a list
// of preferred slots (npcs.toml: slots), best first; joining, it
// takes the first one free around its target, so the first
// swordsman goes in front and the next one to the rear flank.
// Slots are angles from the target's FRONT, which is anchored to
// where the front-slot holder is (not the target's camera, which
// would spin everyone around), turning slowly toward the
// target's facing. Slots sit at two distances: ENGAGE (in reach,
// for the one attacking) and HOLD (waiting a turn). A slot inside
// a wall or off a cliff moves to the nearest place to stand.
//
// ATTACK TOKENS: at most TOKENS_PER_TARGET NPCs attack one target
// at a time; the rest hold their slots. An NPC asks for a token
// when it wants to swing and gives it back when the attack ends.
//
// BREADCRUMBS: every player drops one each second (position and
// time) — the truth of where they went. What an NPC *knows* is
// separate: the time it last saw them; its last known position is
// the crumb from then. Battle cries send the newest crumb.
namespace encounter {

constexpr float ESCAPE_AFTER      = 15.0f;   // s unseen by everyone in it → the player got away
constexpr int   TOKENS_PER_TARGET = 2;
constexpr float ENGAGE_DIST       = 9.0f;    // vox from the target
constexpr float HOLD_DIST         = 18.0f;
constexpr float FRONT_TURN        = 0.6f;    // rad/s the front turns toward the target's facing
constexpr float CRUMB_EVERY       = 1.0f;    // s
constexpr size_t CRUMBS_KEPT      = 60;

float slotAngle(Slot s);

struct Crumb { glm::vec3 at; float time; };

// What one player did in an encounter (their review)
struct PlayerTally {
    EntityId player = 0;
    int   kills = 0;
    float dealt = 0.0f, taken = 0.0f;
    bool  died = false, escaped = false;
    float xp = 0.0f;                           // filled when it ends
    std::vector<std::pair<uint16_t, int>> loot; // item, count (none yet: drop tables later)
};

struct Encounter {
    uint32_t id = 0;
    float    started = 0.0f, ended = -1.0f;
    std::vector<EntityId> players;             // in it (fighting or fought)
    std::vector<EntityId> npcs;                // ever in it
    std::vector<EntityId> active;              // still fighting (combat / search)
    std::vector<std::string> enemyNames;       // for the banner
    float    xpPool = 0.0f;                    // from the enemies killed
    int      killed = 0, fled = 0;
    std::unordered_map<EntityId, PlayerTally> tally;

    struct Claim { EntityId npc; EntityId target; Slot slot; };
    std::vector<Claim> claims;
    std::unordered_map<EntityId, glm::vec2> front;           // per target: the front direction (x, z)
    std::unordered_map<EntityId, float> huntTurn;            // per target: how far its hunters' ring has turned (rad)
    std::unordered_map<EntityId, std::vector<EntityId>> tokens;   // per target: who may attack now
    // turns (duelists and packs): per target, when the next attack may
    // start, and who asked first while waiting (they go next)
    std::unordered_map<EntityId, float> nextAt;
    std::unordered_map<EntityId, std::vector<std::pair<EntityId, float>>> waiting;   // npc, when it asked
    std::unordered_map<EntityId, float> lastSeen;            // per player: when anyone in it last saw them

    bool has(const std::vector<EntityId>& v, EntityId x) const { return std::find(v.begin(), v.end(), x) != v.end(); }
};

// What the registry needs from the game
struct Hooks {
    std::function<bool(glm::vec3, glm::vec3&)> standNear;    // a place to stand near a point
    std::function<float()> now;
};

class Registry {
public:
    Hooks hooks;

    // ── Breadcrumbs ───────────────────────────────────────
    void dropCrumbs(EntityId player, glm::vec3 at, float now) {
        auto& t = trails[player];
        if (!t.empty() && now - t.back().time < CRUMB_EVERY) return;
        t.push_back({ at, now });
        while (t.size() > CRUMBS_KEPT) t.pop_front();
    }
    const Crumb* latestCrumb(EntityId player) const {
        auto it = trails.find(player);
        return it == trails.end() || it->second.empty() ? nullptr : &it->second.back();
    }
    // The crumb at (or just before) a time: where they were then
    const Crumb* crumbAt(EntityId player, float time) const;
    // The first crumb after a time (following a trail)
    const Crumb* crumbAfter(EntityId player, float time) const {
        auto it = trails.find(player);
        if (it == trails.end()) return nullptr;
        for (const Crumb& c : it->second) if (c.time > time + 1e-3f) return &c;
        return nullptr;
    }
    const std::deque<Crumb>* trail(EntityId player) const {
        auto it = trails.find(player);
        return it == trails.end() ? nullptr : &it->second;
    }
    void forgetPlayer(EntityId p) { trails.erase(p); }

    // ── Joining and leaving ───────────────────────────────
    // An NPC starts fighting a player. Returns its encounter.
    Encounter& join(EntityId npc, const std::string& npcName, const NpcType* type, EntityId player);
    // An NPC stops fighting: reason "dead", "fled", "return", …
    void leave(EntityId npc, const std::string& reason);
    // Someone in the encounter sees this player now
    void seen(EntityId npc, EntityId player) {
        if (Encounter* e = of(npc)) e->lastSeen[player] = hooks.now ? hooks.now() : 0.0f;
    }

    // ── Score ─────────────────────────────────────────────
    void hit(EntityId attacker, EntityId target, float damage);
    void killed(EntityId killer, EntityId victim, float xp);

    // ── Each tick: close what's over ──────────────────────
    // isGone(player): dead or left the world
    std::vector<uint32_t> update(const std::function<bool(EntityId)>& playerGone);

    // ── Positions ─────────────────────────────────────────
    // Where this NPC should stand: its slot around its target, at
    // the engage distance if it holds an attack token, else hold.
    // false if it has no slot (not in an encounter).
    bool slotSpot(EntityId npc, glm::vec3 targetPos, glm::vec3 targetFacing, glm::vec3 npcPos,
                  glm::vec3& out, bool& engage, Slot& slot, float dt,
                  float engageDist = ENGAGE_DIST, float holdDist = HOLD_DIST);
    // A hunter's place (style "hunt": the wolves): its pack runs a ring
    // round their prey, ring out, spaced evenly round it and all going
    // round together ('orbit' rad/s, the way round from the target's id),
    // each keeping its place in the order they joined. The one holding a
    // token darts in (engageDist); the one next comes in partway, so you
    // can see it coming. false if it has no place (not in an encounter)
    bool huntSpot(EntityId npc, glm::vec3 targetPos, glm::vec3 npcPos, glm::vec3& out, bool& engage, float dt,
                  float engageDist, float ring, float orbit);

    // Ask to attack the target now; true = go. 'attackers': how many
    // may attack it at once (its type's style); 'turns': it waits its
    // turn (the pause after the last attack, and whoever asked first)
    bool requestAttack(EntityId npc, int attackers = TOKENS_PER_TARGET, bool turns = false);
    // Done attacking; 'gap': s before the next turn may start
    void releaseAttack(EntityId npc, float gap = 0.0f);
    // Who goes next against a target (0: no one waiting), and when it may
    EntityId nextUp(const Encounter& e, EntityId target) const {
        auto it = e.waiting.find(target);
        return it == e.waiting.end() || it->second.empty() ? 0 : it->second.front().first;
    }
    float nextAttackAt(const Encounter& e, EntityId target) const {
        auto it = e.nextAt.find(target);
        return it == e.nextAt.end() ? 0.0f : it->second;
    }
    bool holdsToken(EntityId npc) {
        Encounter* e = of(npc);
        const Encounter::Claim* c = e ? claimOf(*e, npc) : nullptr;
        return c && hasToken(*e, c->target, npc);
    }

    // ── Looking things up ─────────────────────────────────
    Encounter* of(EntityId npc) {
        for (auto& e : list) if (e.ended < 0.0f && e.has(e.npcs, npc) && e.has(e.active, npc)) return &e;
        return nullptr;
    }
    Encounter* ofPlayer(EntityId player) {
        for (auto& e : list) if (e.ended < 0.0f && e.has(e.players, player)) return &e;
        return nullptr;
    }
    Encounter* byId(uint32_t id) { for (auto& e : list) if (e.id == id) return &e; return nullptr; }
    const std::vector<Encounter>& all() const { return list; }
    std::vector<uint32_t> takeOpened() { std::vector<uint32_t> v; v.swap(opened); return v; }
    std::vector<std::pair<uint32_t, uint32_t>> takeMerged() { std::vector<std::pair<uint32_t, uint32_t>> v; v.swap(merged); return v; }
    void clear() { list.clear(); trails.clear(); opened.clear(); merged.clear(); }

private:
    std::vector<Encounter> list;
    std::unordered_map<EntityId, std::deque<Crumb>> trails;
    std::vector<uint32_t> opened;
    std::vector<std::pair<uint32_t, uint32_t>> merged;      // (into, from)
    uint32_t nextId = 1;

    Encounter* open();
    Encounter* merge(Encounter& a, Encounter& b);
    const Encounter::Claim* claimOf(Encounter& e, EntityId npc) {
        for (auto& c : e.claims) if (c.npc == npc) return &c;
        return nullptr;
    }
    bool hasToken(Encounter& e, EntityId target, EntityId npc) {
        auto it = e.tokens.find(target);
        return it != e.tokens.end() && std::find(it->second.begin(), it->second.end(), npc) != it->second.end();
    }
    void claimSlot(Encounter& e, EntityId npc, const NpcType* type, EntityId target);
    glm::vec2& frontFor(Encounter& e, EntityId target, glm::vec3 targetPos, glm::vec3 npcPos) {
        auto it = e.front.find(target);
        if (it != e.front.end()) return it->second;
        glm::vec2 off(npcPos.x - targetPos.x, npcPos.z - targetPos.z);   // the first to arrive defines it
        return e.front[target] = glm::length(off) > 1e-3f ? glm::normalize(off) : glm::vec2(0, 1);
    }
};

} // namespace encounter
