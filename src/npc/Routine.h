#pragma once
#include "Brain.h"
#include "VillageLife.h"
#include <cmath>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// routine — a villager's day (npc/VillageLife.h has its places)
// ══════════════════════════════════════════════════════════
// By the hour (NpcWorld::hourOfDay, each villager a little early
// or late):
//   22 - 6   asleep in its bed (lying down)
//    6 - 8   at home
//    8 - 12  at work (no job: about the house or out)
//   12 - 13.5 out: the square, the well or the church
//   13.5 - 18 at work
//   18 - 22  at home (some go out first)
// It walks there along a route through doors: to the inside of
// the building it's in, opens the door, steps out, shuts it; to
// the outside of the next, opens, steps in, shuts; then to its
// spot. Seeing an enemy or hearing a fight sends it to alert
// (villagers then flee); after, "return" brings it home and the
// routine picks up again from wherever it is. Asleep, it hears
// and sees nothing until it's hurt.
namespace npcstates {

class Routine : public NpcState {
public:
    enum class Doing : uint8_t { Sleep, Home, Work, Out };
    static constexpr float WALK  = 0.45f;     // strolling
    static constexpr float GIVE_UP = 40.0f;   // s on one leg of a route before skipping it
    static constexpr float INSIDE_NEAR = 7.0f;

    const char* name() const override { return "routine"; }

    void enter(Npc& n, NpcWorld& w) override;
    // Which building it's in now (near the inside of one of its
    // doors, or its bed): worked out from where it stands. Near a
    // door's inside spot; or further in (a church, after running from
    // a fight): it sees the inside spot and not the outside one (the
    // shut door between), or the inside one is the nearer
    void locate(Npc& n, NpcWorld& w);
    void exit(Npc& n, NpcWorld&) override { wake(n); n.pathBudget = 0; }

    void tick(Npc& n, NpcWorld& w, float dt) override;

    bool onEvent(Npc& n, NpcWorld& w, const NpcEvent& e) override;

    std::string debug(const Npc& n) const override;

    // What it wants to be doing at this hour
    static Doing doingAt(const Npc& n, float h, bool evenDay);

private:
    struct Step {
        glm::vec3 to{ 0.0f };
        uint32_t  open = 0, close = 0;   // a door to open / shut on arriving
        bool      enters = false, leaves = false;
        bool      road = false;          // a waypoint on the roads: near is enough
        LifePlace enteredPlace;
    };
    std::vector<Step> steps;
    const LifePlace* goal = nullptr;
    int   goalHaunt = -2;
    LifePlace inside;                    // the building it's in (door 0: outdoors)
    LifePlace at;                        // the place it last reached (its way to the square)
    float legTime = 0.0f;
    float fidgetWalk = 0.0f;             // how long the current few steps have taken
    uint32_t toClose = 0;                // a door still to shut behind it
    float closeFor = 0.0f;
    float bestLeft = 1e9f, sinceBetter = 0.0f;   // getting any closer?
    int   retries = 0;
    bool  settled = false;
    float fidget = 0.0f;
    glm::vec3 fidgetTo{ 0.0f };
    Doing lastDoing = Doing::Home;

    // A different outing each part of the day, per villager
    static uint32_t mix(uint32_t a) { a ^= a >> 16; a *= 0x7feb352du; a ^= a >> 15; a *= 0x846ca68bu; a ^= a >> 16; return a; }
    bool evenDay(const Npc& n, NpcWorld& w) const {
        return (mix((uint32_t)n.uuid ^ (uint32_t)(w.now() / 600.0f)) & 1u) == 0;
    }
    Doing doing(const Npc& n, NpcWorld& w, float h) {
        lastDoing = doingAt(n, h, evenDay(n, w));
        return lastDoing;
    }
    const LifePlace* placeFor(const Npc& n, NpcWorld& w, Doing d, int& haunt) const;

    void plan(Npc& n, const LifePlace& to, int haunt, Doing d);

    void settle(Npc& n, NpcWorld& w, const LifePlace& p, Doing d, float dt);

    // Up out of bed: standing beside it
    void wake(Npc& n) {
        if (!n.lying) return;
        n.lying = false;
        if (n.life.bed.valid) n.position = n.prevPosition = n.life.bed.spot;
        n.velocity = glm::vec3(0.0f);
    }
};

} // namespace npcstates
