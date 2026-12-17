#pragma once
#include "Npc.h"
#include "Brain.h"
#include "States.h"
#include "Routine.h"
#include "Factions.h"
#include "NpcTypes.h"
#include "../character/AnimMap.h"
#include "../physics/IPhysics.h"
#include "../game/ItemRegistry.h"
#include "../game/Combat.h"
#include <glm/glm.hpp>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// NpcManager — every NPC in the world
// ══════════════════════════════════════════════════════════
// Spawns NPCs from their type (npcs.toml), and runs each one's
// tick for the Simulation: notice damage and deaths, senses
// (staggered, a few times a second), think, move, ragdoll.
class NpcManager {
public:
    static constexpr float REMOVE_DEAD_AFTER = 20.0f;
    static constexpr float KEEP_LOOT_BODY    = 300.0f;   // a body that may still hold items stays this long
    static constexpr float ALLY_DEATH_RANGE  = 60.0f;

    // A newly made NPC rises out of the ground, if its kind's animation set has a spawn clip (a
    // zombie: anim_map.toml [sets.zombie] spawn): it can't act until it's up (npc/Brain.h), and
    // a hit stops it rising. For the crypt's spawners and coffins (dungeon/Run.h, sim/Spawners.h),
    // not NPCs loaded from a save
    static void rise(Npc& n) {
        const AnimMap* m = gAnimSets.get(n.animSet);
        if (!m || m->spawn < 0) return;
        n.riseFor = n.rising = std::max(0.5f, gAnims.info(m->spawn).duration * 0.85f);   // (a little quicker than the clip)
    }
    // A new NPC of a type at a spot; nullptr if the type is unknown
    // ── A pack (npcs.toml spawn_pack, the spawnpack command): the ones its
    // 'with' names (the first at 'at', the rest round it), then up to its
    // size picked by weight from its 'rest'; no 'with': this kind at 'at' and
    // the rest. Spread a few voxels apart, all with one home (so they wander
    // together). seed picks the size and the mix. A kind with no spawn_pack:
    // one alone. The ones made, the middle one first
    std::vector<Npc*> spawnPack(const std::string& typeId, glm::vec3 at, glm::vec3 facing, uint32_t seed);
    static constexpr float PACK_SPREAD = 9.0f;   // vox: how far a pack's members stand from its leader

    Npc* spawn(const std::string& typeId, glm::vec3 at, glm::vec3 facing, uint32_t seed = 0);

    // Its body from its type: a person, or a slime (short, no
    // ragdoll, hops). Also for a client's copies of a server's
    // NPCs (puppets), so they're drawn and collide the same.
    static void applyBody(Npc& n, const NpcType& t);

    // How much of an NPC is simulated, by distance to the nearest
    // player with a body:
    //   Full    everything, every tick
    //   Lite    body every tick, senses at LITE_SENSE_HZ (far
    //           enough that nobody notices the difference)
    //   Frozen  nothing: held where it is (too far, or the ground
    //           under it isn't loaded — it would fall through)
    enum class Tier : uint8_t { Full, Lite, Frozen };
    static constexpr float FULL_RANGE = 192.0f, LITE_RANGE = 400.0f, LITE_SENSE_HZ = 2.0f;

    // One physics tick for every NPC. players: where the players
    // with bodies are (for the tiers)
    void tick(float dt, IPhysics& physics, NpcWorld& world, const std::vector<Noise>& noises,
              const std::vector<glm::vec3>& players);

    // A flier whose brain steered it like a walker (intent.move: the
    // wander, going home): the same way through the air, keeping its
    // type's hover height over the ground below (or its height, over
    // the void), bobbing a little; it climbs over what's ahead
    static void flySteer(Npc& n, IPhysics& physics, float now);

    // Nothing to move it: on the ground, not trying to go anywhere,
    // not moving, not hit, not swinging, not ragdolled
    static bool restingStill(const Npc& n);

    // A player starts / ends talking to an NPC. Returns false if
    // it can't talk now (no 'unavailable' state, fighting, dead).
    bool openMenu(Npc& n, EntityId player);
    void closeMenu(Npc& n) { NpcEvent e; e.kind = NpcEvent::Kind::MenuClosed; n.post(e); }
    std::vector<EntityId> takeClosedMenus() { std::vector<EntityId> v; v.swap(closedMenus); return v; }

    // ── Saving (the world's npcs.dat) ─────────────────────
    // One line each: type, position, home, facing, health, patrol
    // points. They come back in their type's start state; what
    // they were doing and knew is not kept. A pack that's been
    // read follows its line as "p.…" lines (Container::write);
    // an unread one is only its type's loot table, so nothing.
    // The dead aren't saved (nor what's on them).
    void save(const std::string& path) const;
    int load(const std::string& path);

    void clear() { list.clear(); }
    // Remove the ones a test picks; how many went
    int removeIf(const std::function<bool(const Npc&)>& pick) {
        size_t before = list.size();
        list.erase(std::remove_if(list.begin(), list.end(), [&](const std::unique_ptr<Npc>& n) { return pick(*n); }), list.end());
        return (int)(before - list.size());
    }
    std::vector<std::unique_ptr<Npc>>& all() { return list; }
    // An NPC leaving for another world (server/Worlds.h) / arriving
    std::unique_ptr<Npc> take(EntityId id) {
        for (auto it = list.begin(); it != list.end(); ++it)
            if ((*it)->uuid == id) { std::unique_ptr<Npc> n = std::move(*it); list.erase(it); return n; }
        return nullptr;
    }
    Npc& adopt(std::unique_ptr<Npc> n) { list.push_back(std::move(n)); return *list.back(); }
    Npc* find(EntityId id) { for (auto& n : list) if (n->uuid == id) return n.get(); return nullptr; }

private:
    std::vector<std::unique_ptr<Npc>> list;
    std::vector<EntityId> closedMenus;

    // A villager is hurt: every friendly NPC near that can fight (the
    // village's guards) goes for whoever did it — a player too (a
    // grudge: hostile to them whatever the factions say)
    static constexpr float HELP_RANGE = 160.0f;
    void callForHelp(Npc& hurt, NpcWorld& world);
    void died(Npc& dead, NpcWorld& world);
};
