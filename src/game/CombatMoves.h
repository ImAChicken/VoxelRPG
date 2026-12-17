#pragma once
#include "Combat.h"
#include "ItemRegistry.h"
#include "../entity/Human.h"
#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>

// ══════════════════════════════════════════════════════════
// CombatMoves — starting and running attacks (game/Combat.h)
// ══════════════════════════════════════════════════════════
// Called by physics (VoxelPhysics::moveHuman) each tick for
// every human, so the player and enemies follow the same rules.
// Headless: the combat test drives these directly.
namespace combat {

inline glm::vec3 flatFacing(const Human& h) {
    glm::vec2 f(h.facing.x, h.facing.z);
    float l = glm::length(f);
    f = l > 1e-6f ? f / l : glm::vec2(0, -1);
    return glm::vec3(f.x, 0.0f, f.y);
}

bool beginAttack(Human& h, AttackKind k, int chain = 0, const AttackDef* use = nullptr);

// Start one from the intent, or queue the next light swing of
// a combo (a press once the swing is active). Ground: light /
// heavy. Air: lurch / plunge, once per jump.
// An item's own attack (a spell's cast: ItemDef::cast). Needs
// no weapon; can't start mid-attack, rolling or in the air.
// The body's situation for a spell's 'when' (spell::WHEN_ bits)
uint8_t castSituation(const Human& h);
// A spell's cast (d->spell): where it may be cast, its cooldown, not
// while silenced
bool spellReady(const Human& h, const AttackDef& d);
bool beginCast(Human& h, const AttackDef* d, uint16_t item = 0);

// A press during a swing, kept for when its combo window opens (light,
// or heavy where the attack has a heavy follow-up). Kept from the
// swing's start (the last press wins), and during a hit-stop, so an
// early or mashed press isn't lost
void queueCombo(Human& h, const HumanIntent& in);

// The running heavy (Moveset::runHeavy): held, it charges while the run
// goes on; let go, it strikes (the quick one, or past RUN_CHARGE_MIN the
// charged one) and the run stops. True while it has the buttons (no
// other attack starts)
bool runCharge(Human& h, const HumanIntent& in, float dt);

void startAttack(Human& h, const HumanIntent& in);

// One tick of the attack: its clock (scaled by the weapon's
// weight), the combo, the plunge. Physics calls this after
// moving the body (so it knows if the plunge has landed).
void advanceAttack(Human& h, float dt);

// Poise refills after a few seconds without hits
inline void regainPoise(Human& h, float dt) {
    h.exposed = std::max(0.0f, h.exposed - dt);     // a parried body recovers
    h.sincePoiseHit += dt;
    if (h.sincePoiseHit > POISE_DELAY) h.poise = std::min(h.maxPoise, h.poise + POISE_REFILL * dt);
}

// Stamina comes back after a pause; slower while guarding, not
// at all during an attack or a dodge
void regainStamina(Human& h, float dt);

} // namespace combat
