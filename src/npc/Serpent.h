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
// The moon serpent (Eddie, 2026-12-22) is the same line with another manner (ChainDef `calm`, `water()`): it swims by
// whoever comes to its lake and looks at them, and hurt, it fights with the water (`casts`: the Simulation leaves them):
//
//   Watch    its head a little out of the water, looking at you
//   Jet      out of a Rear: a stream of water from its mouth, swept onto you
//   Surge    out of a Rear: thrown down on the water in front of you; a wave rolls out from there
//   Sweep    its tail up out of the water, and round across the shore
//   Whirl    round and round under you: a whirlpool; then sometimes up through it (Dive, Breach)
//
// The Simulation runs it (serpentTick) and deals what it touches. It keeps to its water: a lake's middle and how far
// it reaches are found from where it's put. (Claude, 2026-12-21)
#include "../entity/ChainBody.h"
#include <cstdint>
#include <deque>
#include <functional>

class IPhysics;

struct Serpent {
    enum class Move : uint8_t { Swim, Rise, Sway, Rear, Strike, Rest, Dive, Breach, Reel, Dead, Launch, Slither, Watch, Jet, Surge, Sweep, Whirl };
    static const char* name(Move m) {
        static const char* N[] = { "swim", "rise", "sway", "rear", "strike", "rest", "dive", "breach", "reel", "dead", "launch", "slither", "watch", "jet", "surge", "sweep", "whirl" };
        return N[(int)m];
    }
    Move  move = Move::Swim;
    float t = 0.0f;                         // s into it
    // its water
    bool  found = false;
    glm::vec3 middle{ 0.0f };               // y: the water's top
    std::vector<float> shore;               // how far its water goes each way from the middle (24 of them); used when `roams`
    bool  roams = false;                    // it keeps to all its lake, whatever its shape (the moon serpent), not the round of `reach` in it
    float edge(glm::vec2 way) const;        // how far it may go that way
    float broad = 60.0f;                    // … about how far, all round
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
    // someone it isn't fighting, near its water, that it's curious about (a calm one; set each tick), and where
    bool  company = false;
    glm::vec3 friendAt{ 0.0f };
    uint64_t companyId = 0;
    // what it does with the water this tick: the Simulation leaves it and empties this
    struct Cast { enum What : uint8_t { Jet, Wave, Whirl } what; glm::vec3 at, dir; float delay; };
    std::vector<Cast> casts;
    uint32_t blow = 0;                      // counts each bite and breach (nobody's hit twice by one)

    // The next tick. h's joints are moved; `rng` 0..1
    void tick(ChainBody& b, float dt, const std::function<float()>& rng);
    // Its lake, from a point in or over it. False: no water there (or not loaded yet)
    // … or near it: saved with its head over the shore, or out on the land. While some of the lake isn't loaded it waits, a while
    bool findWater(const IPhysics& physics, glm::vec3 from);
    int  waited = 0;
    glm::vec3 inWater(glm::vec3 p, float margin) const;                     // the nearest place in its water, that far in from its edge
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
    bool  launched = false, past = false, peek = false, wavesNext = false;
    enum class Plan : uint8_t { None, Whirl, Sweep, Rise } plan = Plan::None, did = Plan::None;    // (its next move with the water, and its last)
    float spat = 0.0f;                      // s to its jet's next drop
    glm::vec3 base{ 0.0f }, baseTo{ 0.0f }, from{ 0.0f }, aim{ 0.0f }, to{ 0.0f };
    std::vector<glm::vec3> still;           // the coils' places as it reared (they work round them)
    void lead(ChainBody& b, glm::vec3 head);                    // the head there, the joints along its track
    void steer(ChainBody& b, glm::vec3 to, float speed, float y, float dt);
    void raised(ChainBody& b, glm::vec3 head, float dt);        // the neck from its base to a head there, the coils behind

    void straighten(ChainBody& b, int root);
    void unfold(ChainBody& b);
    void offGround(ChainBody& b);           // every bone up out of the bed, the shore, the land
    int  necks(const ChainBody& b) const { return std::min(ashore ? 6 : b.def.neck, (int)b.at.size() - 2); }
    Mark mark(const ChainBody& b, glm::vec3 p) const;
    bool onLand(const Mark& m) const { return m.low > middle.y - 3.0f + 7.5f; }
    void crawl(ChainBody& b, glm::vec3 to, float speed, float dt);
    void retrack(const ChainBody& b);
};
