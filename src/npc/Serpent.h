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
//   Launch   its second phase (under half its health; Eddie, 2026-12-21: "follow through with the lunge and launch out of
//            the water and slither on land"): a strike at someone ashore it doesn't stop, the whole of it out after its head
//   Slither  after them over the land, round what's in its way, rearing low to bite; then home to its water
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
    enum class Move : uint8_t { Swim, Rise, Sway, Rear, Strike, Rest, Dive, Breach, Reel, Dead, Launch, Slither };
    static const char* name(Move m) {
        static const char* N[] = { "swim", "rise", "sway", "rear", "strike", "rest", "dive", "breach", "reel", "dead", "launch", "slither" };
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
    glm::vec3 prey{ 0.0f };                 // their feet: where it last saw them
    bool  sees = false;                     // it can see them now (hunting and not: it's looking for them)
    float unseen = 0.0f;                    // s since it could
    bool  angry = false;                    // under half its health: quicker, less rest
    bool  homeward = false;                 // it's lost them: back to its water
    float homeFor() const { return homeT; }
    void  goHome(ChainBody& b);             // put back in its water at once (nobody there to see)
    bool  ashore = false;                   // out on the land
    std::function<float(glm::vec3)> ground; // the top of what's solid under (or just over) a point; set by the Simulation
    bool  biting = false, slamming = false; // now: its mouth, its body hurts what it touches
    uint32_t blow = 0;                      // counts each bite and breach (nobody's hit twice by one)

    // The next tick. h's joints are moved; `rng` 0..1
    void tick(ChainBody& b, float dt, const std::function<float()>& rng);
    // Its lake, from a point in or over it. False: no water there (or not loaded yet)
    bool findWater(const IPhysics& physics, glm::vec3 from);
    // Hooked (game/Fishing.h; Eddie, 2026-12-21: "just pulls it up from the bobber"): lying under the bobber, out it rises at
    // whoever's on the other end
    bool hooked = false;
    void emerge(ChainBody& b, glm::vec3 bobber, glm::vec3 fisher);
    void go(Move m) { move = m; t = 0.0f; }
    // For a client's copy: the head's put where the server says, the line drawn after it
    static void drag(ChainBody& b, glm::vec3 head, glm::vec3 facing);

private:
    struct Mark { glm::vec3 p; float low; };       // … and the least height the body's middle has there, over the ground
    std::deque<Mark> track;                 // where the head's been, newest first, TRACK apart
    glm::vec3 way{ 0, 0, 1 };               // the way it swims (level)
    float swum = 0.0f, next = 3.0f, side = 1.0f, climb = 0.0f;
    int   strikes = 0;
    float landT = 0.0f, homeT = 0.0f;       // s it's been ashore, on its way home
    bool  launched = false, past = false;
    glm::vec3 base{ 0.0f }, baseTo{ 0.0f }, from{ 0.0f }, aim{ 0.0f }, to{ 0.0f };
    std::vector<glm::vec3> still;           // the coils' places as it reared (they work round them)
    void lead(ChainBody& b, glm::vec3 head);                    // the head there, the joints along its track
    void steer(ChainBody& b, glm::vec3 to, float speed, float y, float dt);
    void raised(ChainBody& b, glm::vec3 head, float dt);        // the neck from its base to a head there, the coils behind
    glm::vec3 inWater(glm::vec3 p, float margin) const;
    void straighten(ChainBody& b, int root);
    void unfold(ChainBody& b);
    void offGround(ChainBody& b);           // every bone up out of the bed, the shore, the land
    int  necks(const ChainBody& b) const { return std::min(ashore ? 6 : b.def.neck, (int)b.at.size() - 2); }
    Mark mark(const ChainBody& b, glm::vec3 p) const;
    bool onLand(const Mark& m) const { return m.low > middle.y - 3.0f + 7.5f; }
    void crawl(ChainBody& b, glm::vec3 to, float speed, float dt);
    void retrack(const ChainBody& b);
};
