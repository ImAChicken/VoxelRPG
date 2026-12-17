#pragma once
#include "../render/DebugDraw.h"
#include "../sim/Simulation.h"
#include "../world/Woodcutting.h"
#include "Combat.h"
#include "CombatHits.h"
#include "../dungeon/Workshop.h"
#include "../worldgen/DungeonGenerator.h"
#include <glm/glm.hpp>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// ══════════════════════════════════════════════════════════
// DebugView — what the debug overlay shows (F3)
// ══════════════════════════════════════════════════════════
// Reads the simulation and queues lines and labels into a
// DebugDraw. Each layer can be switched on its own (console:
// debug <layer> [on|off], or 'debug' to list them).
//
//   bodies   collision capsules (colour = state), facing and
//            velocity arrows
//   ragdoll  the 20 ragdoll points and their links, coloured by
//            ragdoll state (white animated, yellow reacting,
//            red limp, blue recovering)
//   combat   what hits: every posed body's limb boxes (dim
//            white; orange on the one a blade just touched) and
//            the weapon's boxes in its hand (yellow; red while
//            the attack's hit window is open). Attacks without a
//            posed blade (the plunge's slam, unarmed, far
//            bodies) show their reach and arc instead (dim: the
//            whole swing, bright red: swept so far), with the
//            height band. Guard cones, i-frames (green capsule)
//   labels   over each body: health, stamina, attack and its
//            time, move, ragdoll state, mass; NPC kind and plan
//   props    fallen logs (bounds, awake / asleep / hinged,
//            health), wood drops, the axe's traced blade
//   sight    the last line-of-sight checks of attacks (green
//            clear, red blocked)
//   world    chunk borders around the player
//   ai       NPC brains: state, home, territory (grey) and leash
//            (red), patrol route, sight cone (red: sees its
//            target), last known spot of its target, its path
//            (cyan; magenta: can't get all the way); players'
//            breadcrumbs (yellow); each NPC's slot in its
//            encounter, a red ring = holds an attack token;
//            spawner structures: where they spawn (green: awake,
//            grey: asleep), how near a player must be (dim), and
//            a label with their count and next spawn
//   spawns   roaming spawns (sim/Roaming.h): round each player the
//            ring they may appear in (min / max distance, dim), and
//            the spots tried in the last 20 s: green with the group
//            that came, red with why the spot was turned down
//   steering context steering in fights (npc/ContextSteering.h):
//            a ring round each NPC with a spoke in toward it on
//            each of the 16 ways, as long and thick as that way's
//            weight (interest less danger), coloured blue → yellow
//            → green as it gets heavier; red spokes out from the
//            ring where danger wins; the way it took (white, to the
//            middle) and a line to the spot it steers for
//   fight    turns and reactions (npc/Encounters.h, game/Combat.h
//            React): round each player fought, the attack ring
//            (red) and the waiting ring (grey) of the enemies'
//            styles; from each enemy a line to where it's heading,
//            red = its turn (attacking), yellow = next, grey =
//            waiting, labelled with its style; over the player the
//            pause left before the next turn. Every body reeling
//            from a hit: its reaction, hitstun left (a shrinking
//            bar), juggles, slowed (perfect dodge), get-up grace
//   tiles    dungeon tiles being built (dungeon/Workshop.h): the
//            plot's box and its half-cell grid; each socket as a
//            square on its face (door green, open white, shaft
//            yellow); each marker with its settings. The same for
//            every tile laid out by "tile showcase"
//   dungeon  a Dungeon world's layout (dungeon/Layout.h): every tile's
//            box, coloured by its part (portal purple, main path gold,
//            corridors on it tan, side rooms green, stair blue, boss
//            pink, dead ends grey), the main path as a line from the
//            portal to the boss, walled-up doors in red; near you,
//            each tile's name and place on the path
//   pad      the controller, bottom left of the screen: its
//            buttons lit while held — or while the key bound to the
//            same action is (input/PadLayout.h) — sticks, layer
//
// Colours of a capsule: cyan player, white NPC, orange
// attacking, blue guarding, green invulnerable, grey dead.
struct DebugLayers {
    bool on = false;
    bool bodies = true, ragdoll = true, combat = true, labels = true,
         props = true, sight = true, world = true, ai = true, steering = true, pad = true, spawns = true, fight = true, tiles = true,
         dungeonMap = true;

    bool* find(const std::string& n);
    std::string list() const {
        auto f = [](const char* n, bool b) { return std::string(n) + (b ? " on" : " off"); };
        return f("bodies", bodies) + ", " + f("ragdoll", ragdoll) + ", " + f("combat", combat) + ", " +
               f("labels", labels) + ", " + f("props", props) + ", " + f("sight", sight) + ", " + f("world", world) + ", " +
               f("ai", ai) + ", " + f("steering", steering) + ", " + f("pad", pad) + ", " + f("spawns", spawns) + ", " + f("fight", fight) + ", " + f("tiles", tiles) + ", " + f("dungeon", dungeonMap);
    }
};
inline DebugLayers gDebug;

namespace debugview {

const glm::vec3 CYAN(0.2f, 0.9f, 1.0f), WHITE(1.0f), ORANGE(1.0f, 0.55f, 0.1f), BLUE(0.3f, 0.5f, 1.0f),
                GREEN(0.2f, 1.0f, 0.3f), GREY(0.5f), RED(1.0f, 0.2f, 0.15f), YELLOW(1.0f, 0.9f, 0.2f),
                MAGENTA(1.0f, 0.3f, 1.0f);

const char* moveName(Human::Move m);
const char* ragName(Ragdoll::State s);
glm::vec3 ragColor(Ragdoll::State s);
// A direction at 'deg' (positive left) around a facing
glm::vec3 around(glm::vec3 facing, float deg);
// An arc of 'deg0'..'deg1' around a facing, at radius r and height y
void sector(DebugDraw& dd, glm::vec3 at, glm::vec3 facing, float deg0, float deg1, float r,
                   glm::vec3 c, float alpha, bool spokes);

// An oriented box as twelve lines
inline void obb(DebugDraw& dd, const hitshape::OBB& o, glm::vec3 c, float alpha) {
    glm::vec3 k[8];
    hitshape::corners(o, k);
    static const int E[12][2] = { {0,1},{2,3},{4,5},{6,7},{0,2},{1,3},{4,6},{5,7},{0,4},{1,5},{2,6},{3,7} };
    for (auto& e : E) dd.line(k[e[0]], k[e[1]], c, alpha);
}

// The shapes hits use (sim/BodyPoses.h, game/HitShapes.h)
void hitShapes(DebugDraw& dd, const Simulation& sim, const Human& h);

void body(DebugDraw& dd, const Human& h, bool isPlayer, const std::string& title, bool posedBlade = false);

// Everything, for one frame
void build(DebugDraw& dd, Simulation& sim, const Woodcutting* wood, const Player& local,
                  const std::vector<std::array<glm::vec3, 3>>& axeBlade);

} // namespace debugview
