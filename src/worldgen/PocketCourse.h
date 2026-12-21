#pragma once
// ══════════════════════════════════════════════════════════
// A pocket's far island and its platforming course
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-20; ROADMAP "The spell shrine". Eddie: "This door will
// go to an island visible in the distance ... The portal should go to the
// far island, that way the player will see the original island when they
// look back. The end of the platforming island should go high up above the
// original one".)
//
//   the door     on a paved platform at the pocket island's edge, an arch
//                facing the fountain; the forest between is cleared
//   the island   'distance' voxels out the same way, floating; its arch
//                (the door's other end) lets you out still heading outward
//   the stones   off to one side of it, round and back over the sky to the
//                original island, climbing 'rise' voxels in all; a wide one
//                every REST_EVERY to rest on (falling brings you back to the
//                last of these)
//   the end      an island straight over the fountain (Eddie: "directly above
//                the original so you can drop down"), with a glowing obelisk
//                (the goal, seen from everywhere) and the prize on a plinth
//
// All of it follows from a short text (world.vxrp `course=`), so a server,
// its clients and the far view (render/SkyFarView.h) make the same one from
// PocketGenerator. No GL.
#include "PocketArena.h"
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class Chunk;
class TerrainGenerator;
struct TerrainColumn;

namespace pocket {

struct Stone {
    glm::vec3 at{ 0.0f };      // the middle of its top (y: the first air over it)
    float     r = 8.0f;        // how far it reaches
    float     depth = 10.0f;   // how far its rock hangs under the middle
    bool      rest = false;    // a place to rest (a paved rim): falls come back here
    uint32_t  salt = 0;
};

struct Course {
    static constexpr int REST_EVERY = 7;
    // the arch's opening (the door that fits it: 10 x 24 voxels), the platform it stands on
    static constexpr int OPEN_W = 10, OPEN_H = 24, POST = 3, PLATFORM = 18, BLEND = 34;
    static constexpr float DOOR_IN = 44.0f;       // voxels in from the pocket island's edge
    static constexpr float LANE = 45.0f, LANE_WIDENS = 0.12f;   // the cleared lane: half its width, and how much more a voxel out

    bool       on = false;
    glm::ivec2 dir{ 1, 0 };     // the way out (along an axis)
    glm::ivec3 door{ 0 };       // the platform's middle: the first air over it
    int        distance = 0;    // how far out the far island is, at least (the stones' steps make up the rest)
    int        back = 0;        // from the door back to the fountain (what the end stands over)
    int        rise = 0;
    uint32_t   seed = 0;
    // made by build():
    std::vector<Stone> list;    // [0] the far island, the stones, the end island last
    glm::ivec3 arrive{ 0 };     // the far island's arch (as 'door')
    glm::vec3  prize{ 0.0f };   // over the end's plinth: what's won waits here
    Arena      arena;           // the second door's sky rooms (worldgen/PocketArena.h; in the same text)
    Arena      duel;            // the third door's duel: one room, tag 'D'

    void build();
    std::string text() const;
    bool read(const std::string& t);

    // Where to put it: of the four ways out from 'centre', the one with room for all of it whose lane sees the
    // sky best (the lowest ground between), its door on dry land. reach: the pocket island's (radius + rim)
    static Course choose(const TerrainGenerator& land, glm::vec3 centre, float reach, int sizeVoxels,
                         int distance, int rise, uint32_t seed);

    // How far a single jump goes up 'up' voxels at a speed (Human::GRAVITY, JUMP_HEIGHT); a stone's outline;
    // the gap from stone i to the next, edge to edge
    static float jumpReach(float up, float speed);
    float edge(const Stone& s, float angle) const;
    float gapAfter(size_t i) const;

    // A column of the sky (PocketGenerator)
    void column(int wx, int wz, TerrainColumn& c) const;
    // An arch standing at 'at': every block of it (the opening left out); facing along 'dir' (archAt)
    void arch(glm::ivec3 at, const std::function<void(glm::ivec3, uint16_t)>& put) const { archAt(dir, at, put); }
    static void archAt(glm::ivec2 dir, glm::ivec3 at, const std::function<void(glm::ivec3, uint16_t)>& put);
    // a door's platform and arch (stampDoor), its lane (inLane), for any door: the sky rooms' too
    static void stampDoorAt(glm::ivec2 dir, glm::ivec3 door, Chunk& chunk, int cx, int cz, const TerrainGenerator& land);
    static bool laneHas(glm::ivec2 dir, glm::vec3 centre, int x, int z);
    // Onto a chunk copied for the pocket: the platform (levelled into the land round it) and the door's arch
    void stampDoor(Chunk& chunk, int cx, int cz, const TerrainGenerator& land) const;
    // ... and the stones that hang over the island, the end among them (a copied chunk isn't made by the pocket's
    // generator; after corruption::cut, which takes out what's past the island's edge)
    void stampStones(Chunk& chunk, int cx, int cz) const;
    bool inLane(glm::vec3 centre, int x, int z) const;

    // Falling: the stone a body last stood by (-1: not on the course), and where it's put back
    int  stoneNear(glm::vec3 p) const;
    glm::vec3 restFor(int stone) const;
    static constexpr float FALL = 70.0f;          // voxels under where you last stood

private:
    glm::vec4 box{ 0.0f };      // x0 z0 x1 z1 round all of it (most of the sky is outside)
};

} // namespace pocket
