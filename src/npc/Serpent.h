#pragma once
// ══════════════════════════════════════════════════════════
// Serpent — what moves a body that's a line of bones
// ══════════════════════════════════════════════════════════
// (entity/ChainBody.h; Eddie, 2026-12-21: "move in patterns".) It leads with its head and the rest goes where the head
// went: every joint sits a step further back along the head's own track, so weaving the head slithers the body, and
// letting it rise and dip as it swims stands arches out of the water for the body to slide through. Its moves:
//
//   Swim     round its home, or round you when it's hunting you, humping out of the water
//   Rise     the head straight up out of the water in front of you, the neck following
//   Sway     reared up, watching you, the coils behind working in place; then
//   Rear     drawn back, mouth open: the warning
//   Strike   the head thrown at where you were as it let go
//   Rest     its head down where it bit, mouth open: the time to hit it
//   Dive     under, to the far side of you, and
//   Breach   out in one high arch over you and back in
//   Reel     its poise broken: head down on the water, dazed
//   Dead     it goes over and sinks, tail last
//
// The Simulation runs it (serpentTick) and deals what it touches. It keeps to its water: a lake's middle and how far
// it reaches are found from where it's put. (Claude, 2026-12-21)
#include "../entity/ChainBody.h"
#include <cstdint>
#include <deque>
#include <functional>

class IPhysics;

struct Serpent {
    enum class Move : uint8_t { Swim, Rise, Sway, Rear, Strike, Rest, Dive, Breach, Reel, Dead };
    static const char* name(Move m) {
        static const char* N[] = { "swim", "rise", "sway", "rear", "strike", "rest", "dive", "breach", "reel", "dead" };
        return N[(int)m];
    }
    Move  move = Move::Swim;
    float t = 0.0f;                         // s into it
    // its water
    bool  found = false;
    glm::vec3 middle{ 0.0f };               // y: the water's top
    float reach = 60.0f, floor = 0.0f;      // voxels it keeps within; the bed's height at the middle
    // whom it's after (set each tick; none: it swims about)
    bool  hunting = false;
    glm::vec3 prey{ 0.0f };                 // their feet
    bool  angry = false;                    // under half its health: quicker, less rest
    bool  biting = false, slamming = false; // now: its mouth, its body hurts what it touches
    uint32_t blow = 0;                      // counts each bite and breach (nobody's hit twice by one)

    // The next tick. h's joints are moved; `rng` 0..1
    void tick(ChainBody& b, float dt, const std::function<float()>& rng);
    // Its lake, from a point in or over it. False: no water there (or not loaded yet)
    bool findWater(const IPhysics& physics, glm::vec3 from);
    void go(Move m) { move = m; t = 0.0f; }
    // For a client's copy: the head's put where the server says, the line drawn after it
    static void drag(ChainBody& b, glm::vec3 head, glm::vec3 facing);

private:
    std::deque<glm::vec3> track;            // where the head's been, newest first, TRACK apart
    glm::vec3 way{ 0, 0, 1 };               // the way it swims (level)
    float swum = 0.0f, next = 3.0f, side = 1.0f, climb = 0.0f;
    int   strikes = 0;
    glm::vec3 base{ 0.0f }, baseTo{ 0.0f }, from{ 0.0f }, aim{ 0.0f }, to{ 0.0f };
    std::vector<glm::vec3> still;           // the coils' places as it reared (they work round them)
    void lead(ChainBody& b, glm::vec3 head);                    // the head there, the joints along its track
    void steer(ChainBody& b, glm::vec3 to, float speed, float y, float dt);
    void raised(ChainBody& b, glm::vec3 head, float dt);        // the neck from its base to a head there, the coils behind
    glm::vec3 inWater(glm::vec3 p, float margin) const;
    void straighten(ChainBody& b, int root);
    void retrack(const ChainBody& b);
};
