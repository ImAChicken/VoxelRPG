#pragma once
#include "Respawn.h"
#include "../worldgen/WorldType.h"
#include <string>

namespace realm { class Realm; }
class GameSession;

// ══════════════════════════════════════════════════════════
// Wake: where a character is when the game opens on them
// ══════════════════════════════════════════════════════════
// Eddie, 2026-12-23: "the last characters last opened world should be opened behind the start menu. Either sitting at the
// last bonfire in that world, or the first bonfire if they have never accessed one." ... "Saving in corrupted instances
// without a bonfire should send them back to the previous worlds bonfire. Quiting from a server or other unreachable bonfire
// should load the player at the starter Island bonfire."
//
//   world     the realm's world they were in, if it's still open and has a bonfire (or they've rested in it); else the one
//             it was opened from, and so on up to the main world
//   fire      their last one there, else the world's first (firstFire: by its generator, so it's known before it's built)
//   seat      a place to sit by it, on the drawn ground
// GL-free: main.cpp's start menu, wake_test
namespace wake {

// Worlds the game puts bonfires in
bool hasFires(WorldType t);
// Which world of a loaded realm: an instance's id, "" the main one. away: they were in the instance realm.here says
std::string worldFor(const realm::Realm& r, const respawn::Points& p, bool away);
// A world's first bonfire (where the game puts it). false: none
bool firstFire(const GameSession& s, glm::vec3& fire);
// The bonfire standing nearest a point, once its ground's loaded
bool fireNear(const GameSession& s, glm::vec3 at, float within, glm::vec3& fire);
// Somewhere to sit by a fire, its ground loaded: on the side of 'towards' when it can. false: nowhere (yet)
bool seat(const GameSession& s, glm::vec3 fire, glm::vec3 towards, glm::vec3& out);
// Its ground's here
bool loadedRound(const GameSession& s, glm::vec3 p, int r);

} // namespace wake
