#pragma once
// ══════════════════════════════════════════════════════════
// The corruption: a world's ground taken into a pocket world
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-17; Eddie's design, ROADMAP "The golden pole and the
// corrupted pocket world".) Touch the golden pole (the Vertical Slice's
// last landmark) and:
//
//   Spreading  chunk by chunk, spiralling out from the pole, every chunk
//              within radius + rim is copied into a new instance (a
//              pocket world, world type "pocket"), cut round into a
//              floating disc on the way (cut()). The ground turns blood
//              red as each chunk is taken (shaders/fog.glsl corrupt()),
//              the sky and light turn at once. 'spread_seconds' in all
//   Open       the copies are all made: the pocket world opens, and
//              anyone inside the radius is moved into it where they
//              stand (main.cpp: the land is a copy, so nothing seems to
//              change but the sky). Here the circle is a veil of mist
//              (fog.glsl veil()); walking into it is walking in
//   Done       the pocket's boss fell and it closed (players put back
//              where they stood): the land here is itself again, the
//              pole spent
//
// The world it came from is never changed: the red and the veil are
// drawn, not built. A pocket world carries the same State (pocket =
// true) naming the world it came from. Numbers from portals.toml
// (realm::DungeonKind: radius, rim, spread_seconds, underside, boss).
//
// Saved in each world's folder as corruption.dat. GL-free (voxelrpg_core).
#include "../chunk/Chunk.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <string>
#include <vector>

class TerrainGenerator;

namespace corruption {

enum class Phase : uint8_t { None = 0, Spreading = 1, Open = 2, Done = 3 };

struct State {
    Phase       phase = Phase::None;
    bool        pocket = false;          // this world is the pocket (the copy)
    glm::vec3   centre{ 0.0f };          // the pole
    float       radius = 320.0f, rim = 96.0f, underside = 150.0f, spreadSeconds = 8.0f;
    float       ringY = -1.0f;      // the ground's height round the circle, where its mist stands (-1: not known; the pole's)
    float ringGround() const { return ringY >= 0.0f ? ringY : centre.y; }
    float       t = 0.0f;                // s since the spread began
    std::string kind = "corrupted_pocket";   // portals.toml id
    std::string instance;                // the other side's instance id (from here: the pocket's; in a pocket: the world it came from, "" = the realm's main)
    std::string world;                   // the other side's world name
    std::string boss;                    // (a pocket) the NPC type fought there
    bool        bossSpawned = false;     // (a pocket)
    bool        prize = false;           // (a pocket with a course) what waits at its end has been put there
    int         arena = 0;               // (a pocket with sky rooms: worldgen/PocketArena.h) how many of them are won
    bool        arenaPrize = false;      // ... and what waits in the last has been put there
    int         chosen = 0;              // (a pocket with doors) the door chosen: 0 none yet, 1 the far island, 2 the sky rooms, 3 the duel
    int         duel = 0;                // (the duel: its room won, 0 or 1) and its prize put there
    bool        duelPrize = false;
    bool        again = false;           // (Done) left without being won (the fountain): what began it isn't spent
    // Water turned to light by this pole's boss falling (Eddie, 2026-12-21: "after defeating the final boss and the pocket
    // clears, the big lake should turn to glowing water"; portals.toml `lake`): which lake it will turn; and once it has,
    // which, by which pocket's kind (its colours), from where the ring runs out, and s since. Kept for good
    std::string lake;
    std::string glowLake, glowKind;
    glm::vec3   glowFrom{ 0.0f };
    float       glowAge = -1.0f;
    static constexpr float GLOW_WAIT = 6.0f, GLOW_SPEED = 85.0f, GLOW_FULL = 40.0f;   // s first (the red's fading to night), voxels/s, s when it's all done
    bool  glows() const { return glowAge >= 0.0f && !glowLake.empty(); }
    float glowRing() const { return glowAge >= GLOW_FULL ? 1.0e6f : std::max(0.0f, glowAge - GLOW_WAIT) * GLOW_SPEED; }
    // has the ring been over this point (of that lake)?
    bool  glowsAt(glm::vec3 p) const { return glows() && glm::length(glm::vec2(p.x - glowFrom.x, p.z - glowFrom.z)) < glowRing(); }
    void  glowTick(float dt) { if (glows() && glowAge < GLOW_FULL) glowAge = std::min(GLOW_FULL, glowAge + dt); }
    void  turnLake(const std::string& which, const std::string& byKind, glm::vec3 from) { glowLake = which; glowKind = byKind; glowFrom = from; glowAge = 0.0f; }
    std::vector<glm::vec3> spent;        // the poles beaten here before this one (a world can have several, one at a time)

    // Is the pole at 'p' (its centre) spent: this one's done, or it was before?
    bool isSpent(glm::vec3 p) const;
    // The pocket it went into has closed: the land's itself again, and what began it spent, unless it's one with
    // no boss that was only left
    void finish(const State& pocketState);
    bool active() const { return phase == Phase::Spreading || phase == Phase::Open; }
    // 0..1 through the spread
    float progress() const { return spreadSeconds > 0.0f ? std::min(1.0f, t / spreadSeconds) : 1.0f; }
    // How red the sky is: up in the first 1.5 s, full in a pocket
    float skyAmount() const { return pocket || active() ? 1.0f : 0.0f; }   // (red at once: Eddie, 2026-12-17)
    // Inside the circle (flat distance): where the veil is, where you cross
    bool inside(glm::vec3 p) const { return glm::length(glm::vec2(p.x - centre.x, p.z - centre.z)) < radius; }

    bool save(const std::string& folder) const;
    bool load(const std::string& folder);
    // the same as text (corruption.dat's lines; a server sends them to its clients: RealmServer realmTextFor)
    std::string text() const;
    void read(const std::string& text);
};

// Dying in a pocket: back in the world it came from, just outside the veil on the side 'from' is on, on dry
// ground (dry: the ground's height at x, z, false in water). false: nowhere found
bool wayOut(const State& pocket, glm::vec3 from, const std::function<bool(int, int, int&)>& dry, glm::vec3& out);

// The chunks to copy: every one touching the circle of 'reach' round
// 'centre', nearest ring first, round each ring by angle (the red you
// see is the mist wall's, shaders/corrupt.glsl: it sweeps out in time
// with the copying, which is done when the wall reaches the circle)
float spiralKey(glm::ivec2 chunk, glm::ivec2 centreChunk);
std::vector<glm::ivec2> spiral(glm::vec3 centre, float reach);

// One chunk's copy made into the pocket's: every column past the disc's
// edge emptied, and under the ground the disc's underside cut away
// (deepest under the middle, a thin ragged lip at the edge). 'ground'
// gives the land's surface height (the world it came from)
void cut(Chunk& c, int cx, int cz, const State& s, const std::function<int(int, int)>& ground);

// Is a tree standing at (x, z) inside a pocket's clearing, 'reach' voxels round the middle (a ragged edge)?
bool inClearing(const State& s, float reach, int x, int z);

// Out of a closing pocket: has this body strayed off the copied island (out on its course, worldgen/PocketCourse.h),
// so the same spot in the world it came from is open air?
bool strayed(const State& pocket, glm::vec3 p);

// In a pocket, falling past this height kills: the deepest its underside goes below where you last stood, or below
// the fountain's own ground when you dropped onto the island from over it (its course's end)
float killHeight(const State& pocket, float lastStood);

// The copying, on worker threads (a chunk is a few tens of ms)
class Spread {
public:
    // a loaded chunk: its sections as they are now (taken on the main thread);
    // one that isn't loaded: read through 'source' (its file, else the seed)
    struct Job {
        int cx = 0, cz = 0;
        std::vector<std::shared_ptr<const RleData>> sections;   // empty: use source
    };
    // Start copying one chunk into folder's chunks/
    void start(Job job, const State& s, const std::string& folder,
               std::function<ChunkPtr(int, int)> source, std::function<int(int, int)> ground,
               std::function<void(Chunk&, int, int)> clear = nullptr,    // (done to the copy first: the clearing)
               std::function<void(Chunk&, int, int)> over = nullptr);    // (and after the cut: what hangs over the island)
    // Finished copies taken off; true when none are running
    bool poll();
    size_t running() const { return jobs.size(); }
    size_t done = 0, failed = 0;
private:
    std::vector<std::future<bool>> jobs;
};

} // namespace corruption
