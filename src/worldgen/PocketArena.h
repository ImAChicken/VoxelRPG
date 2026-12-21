#pragma once
// ══════════════════════════════════════════════════════════
// A pocket's sky rooms: the fountain's second door
// ══════════════════════════════════════════════════════════
// (Claude, 2026-12-21; ROADMAP "The spell shrine". Eddie: "Put a second one
// in another cardinal direction. This should be a door into another sub world
// with the floating dungeon rooms with skyboxes as we discussed. These can be
// a set of combat challenges with a prize at the end".)
//
//   the door     a second arch on the pocket island's edge, another of the
//                four ways out than the far island's (worldgen/PocketCourse.h)
//   the rooms    far out that way, floating, one after another: a paved floor
//                on a hanging rock, walled round with sky walls (blocks.toml
//                sky_wall: drawn as the sky, so each room seems to float alone
//                in open sky), lamps on four pillars, an arch at each end
//   the way on   each room's far arch is a portal to the next once its fights
//                are won (GameSession::tickArena; the fights and each room's
//                sky are portals.toml `arena`); the last one's leads home, to
//                the outer face of the door's arch, and its prize waits on a
//                plinth in its middle
//
// The third door's duel (Eddie, 2026-12-21: "A duel") is another of these, of
// one room with a champion in it: tag 'D' (the sky rooms 'A').
//
// Every room's portals keep your heading (all of them face along the way
// out), so the sky you see through one is the sky there. Made from the course's
// text (world.vxrp `course=`), so a server, its clients and the far view agree.
// No GL.
#include <glm/glm.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

class Chunk;
class TerrainGenerator;
struct TerrainColumn;

namespace pocket {

struct Arena {
    static constexpr int MAX_ROOMS = 6;
    static constexpr int HALF = 32;          // the floor inside the walls: -HALF .. HALF-1 from the middle
    static constexpr int WALL = 2;           // the sky walls' thickness, just outside that
    static constexpr int WALL_H = 56;        // and their height over the floor
    static constexpr int ARCH_IN = 8;        // the arches stand this far in from the walls at either end
    static constexpr int SPACING = 420;      // from one room's middle to the next
    static constexpr int PILLAR = 22;        // the lamp pillars' place (each way from the middle) ...
    static constexpr int PILLAR_H = 14;      // ... and height (the lamp on top)

    bool       on = false;
    char       tag = 'A';        // which set: 'A' the sky rooms of waves, 'D' the duel
    glm::ivec2 dir{ 0, 1 };      // the way out (along an axis)
    glm::ivec3 door{ 0 };        // its arch on the pocket island: the platform's middle, the first air over it
    int        distance = 0;     // from the door to the first room's middle
    int        rooms = 0;
    uint32_t   seed = 0;

    // A room's middle (y: the first air over its floor), and the arches at its near and far ends (as `door`)
    glm::ivec3 room(int i) const;
    glm::ivec3 entry(int i) const { return room(i) - glm::ivec3(dir.x, 0, dir.y) * (HALF - ARCH_IN); }
    glm::ivec3 exit(int i) const  { return room(i) + glm::ivec3(dir.x, 0, dir.y) * (HALF - ARCH_IN); }
    glm::vec3  prize() const;    // over the last room's plinth
    // the room a point is in (inside its walls, between its floor and their top): -1 none
    int roomAt(glm::vec3 p) const;
    // where a room's fights stand when they begin: the far half, spread out (n of them, k this one)
    glm::vec3 spawnAt(int room, int k, int n) const;

    std::string text() const;
    bool read(const std::string& t);     // (its tag from the text)

    // Of the four ways out from 'centre' but 'not' (and 'not2'), the one whose rooms all fit inside the world, its door on
    // dry land, with the lowest ground in the way (as Course::choose). reach: the pocket island's (radius + rim)
    static Arena choose(const TerrainGenerator& land, glm::vec3 centre, float reach, int sizeVoxels,
                        int distance, int rooms, uint32_t seed, glm::ivec2 notDir, glm::ivec2 notDir2 = glm::ivec2(0), char tag = 'A');

    // A column of the sky (PocketGenerator): the rooms' floors and the rock under them
    void column(int wx, int wz, TerrainColumn& c) const;
    // Everything standing on the floors (walls, pillars, arches, the plinth): into a section's voxels
    bool partsIn(int cx, int cz) const;
    int  partsTop() const;
    void parts(uint16_t* vox, int x0, int z0, int y0) const;
    // Onto a chunk copied for the pocket: the door's platform and arch (as Course::stampDoor)
    void stampDoor(Chunk& chunk, int cx, int cz, const TerrainGenerator& land) const;
    bool inLane(glm::vec3 centre, int x, int z) const;
};

} // namespace pocket
