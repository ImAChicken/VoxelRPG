// CombatMoves.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "CombatMoves.h"

auto combat::beginAttack(Human& h, AttackKind k, int chain, const AttackDef* use) -> bool {
    if (!h.moveset) return false;
    const AttackDef* d = use ? use : h.moveset->get(k, chain);
    if (!d) return false;
    WeightScales w = weightScales(*h.moveset, h.weaponWeight);
    if (!h.spend(d->stamina * w.stamina)) return false;
    // sprinting into it: the run carries on into the swing (fading)
    glm::vec2 carry(0.0f);
    const bool runHeavy = d == h.moveset->runHeavy || d == h.moveset->runHeavyCharged;    // (it stops the run)
    if (h.sprinting && h.grounded && !runHeavy && (k == AttackKind::Light || k == AttackKind::Heavy))
        carry = glm::vec2(h.velocity.x, h.velocity.z) * CARRY_KEEP;
    // A walking light carries a fraction of entry velocity. Cap the speed
    // so chaining out of another lunge cannot compound its root motion.
    else if (h.isPlayer() && h.grounded && k == AttackKind::Light && d->blade && d->effect != "arrow") {
        glm::vec2 incoming(h.velocity.x, h.velocity.z);
        carry = incoming * (0.38f * std::min(1.0f, Human::WALK_SPEED / std::max(glm::length(incoming), 0.01f)));
    }
    // the combo so far: a new chain starts it again, unless the last
    // attack ended only a moment ago (a juggle carried on)
    if (chain == 0 && h.comboIdle > Human::COMBO_DROP) { h.comboInputs.clear(); h.comboHits = 0; h.comboLaunched = false; }
    if (h.comboInputs.size() < 12) h.comboInputs += (k == AttackKind::Heavy || k == AttackKind::AirHeavy) ? 'H' : 'L';
    h.comboIdle = 0.0f;
    h.attack = AttackState();
    h.attack.carry = carry;
    h.attack.kind = k;
    h.attack.chain = chain;
    h.attack.d = d;
    h.attack.speed = w.speed * h.attackSpeed;
    h.attack.poiseScale = w.poise;
    h.attack.dir = flatFacing(h);
    h.move = Human::Move::None;                      // an air dodge burst ends
    h.sprinting = false;
    if (!h.grounded) h.hasAirAttack = false;
    // a player's heavy (the plunge too) spends their focus, every whole pip (a weapon's swing: not a bow's draw)
    if ((k == AttackKind::Heavy || k == AttackKind::AirHeavy) && h.isPlayer() && d->blade && d->effect != "arrow" && h.focus >= 1.0f) {
        h.attack.focus = (int)std::floor(h.focus);
        h.focus -= (float)h.attack.focus;
    }
    if (k == AttackKind::AirLight) h.velocity.y = std::max(h.velocity.y, LURCH_UP);
    if (k == AttackKind::AirHeavy) h.velocity = glm::vec3(0.0f);
    return true;
}

auto combat::castSituation(const Human& h) -> uint8_t {
    if (h.grapple.active()) return spell::WHEN_GRAPPLE;
    if (h.move == Human::Move::Roll || h.move == Human::Move::Backstep) return spell::WHEN_ROLL;
    if (!h.grounded) return spell::WHEN_AIR;
    if (h.sprinting) return spell::WHEN_SPRINT;
    return spell::WHEN_GROUND;
}

auto combat::spellReady(const Human& h, const AttackDef& d) -> bool {
    if (d.spell.empty()) return true;
    const spell::Def* s = gSpells.find(d.spell);
    if (!s) return false;
    if (h.has(spell::Status::Silence) || h.has(spell::Status::Freeze)) return false;
    if (h.cooldownOf(s) > 0.0f) return false;
    return s->castable(castSituation(h));
}

auto combat::beginCast(Human& h, const AttackDef* d, uint16_t item) -> bool {
    if (!d || h.dead() || h.attack.active() || h.exposed > 0.0f || h.flying) return false;
    const bool spellCast = !d->spell.empty();
    if (!spellCast && (h.move == Human::Move::Roll || h.move == Human::Move::Backstep)) return false;
    if (!spellReady(h, *d)) return false;
    // a player's spell costs mana (NPCs cast free); not enough, no cast
    const spell::Def* sd = spellCast ? gSpells.find(d->spell) : nullptr;
    const float manaCost = sd && h.isPlayer() && !h.infiniteStamina ? sd->mana : 0.0f;
    if (manaCost > 0.0f && h.mana < manaCost) { h.manaShort = 0.6f; return false; }
    if (!h.spend(d->stamina)) return false;
    h.mana -= manaCost;
    h.attack = AttackState();
    h.attack.kind = AttackKind::Cast;
    h.attack.d = d;
    h.attack.item = item;
    h.attack.dir = flatFacing(h);
    h.move = Human::Move::None;
    h.sprinting = false;
    return true;
}

auto combat::queueCombo(Human& h, const HumanIntent& in) -> void {
    AttackState& a = h.attack;
    if (!a.active() || !(in.attackLight || in.attackHeavy)) return;
    const AttackDef& d = a.def();
    if (d.comboFrom < 0.0f || a.t <= 0.0f) return;
    if (in.attackHeavy && d.nextHeavy) { a.queuedHeavy = true; a.queuedLight = false; }
    else if (in.attackLight) { a.queuedLight = true; a.queuedHeavy = false; }
}

auto combat::runCharge(Human& h, const HumanIntent& in, float dt) -> bool {
    if (h.runCharge < 0.0f) return false;
    const Moveset* m = h.moveset;
    if (!m || !m->runHeavy || !h.grounded || h.move != Human::Move::None || h.exposed > 0.0f || h.hitstun > 0.0f || h.dead()) {
        h.runCharge = -1.0f; return false;            // knocked out of it, jumped, rolled
    }
    if (in.heavyHeld) {
        const float most = RUN_CHARGE_MIN + (m->runHeavyCharged ? m->runHeavyCharged->chargeTime : 0.0f);
        h.runCharge = std::min(h.runCharge + dt, most);
        return true;
    }
    const float held = h.runCharge;
    h.runCharge = -1.0f;
    const bool full = held >= RUN_CHARGE_MIN && m->runHeavyCharged;
    if (beginAttack(h, AttackKind::Heavy, 0, full ? m->runHeavyCharged : m->runHeavy)) {
        h.attack.held = false;
        if (full) h.attack.charged = held - RUN_CHARGE_MIN;
    }
    return true;
}

auto combat::startAttack(Human& h, const HumanIntent& in) -> void {
    if (in.useItem) {
        const ItemDef& item = gItems.get(in.useItem);
        if (item.valid() && !item.spell.empty()) beginCast(h, gSpells.attack(item.spell), in.useItem);
        else if (item.valid() && !item.cast.empty()) beginCast(h, gMovesets.attack(item.cast), in.useItem);
        return;
    }
    if (in.special && !in.special->spell.empty()) { beginCast(h, in.special); return; }   // a spell by name (an NPC's)
    if (in.special && !h.attack.active() && h.moveset && h.weaponDamage > 0.0f && !h.dead() && h.grounded && h.exposed <= 0.0f &&
        h.move != Human::Move::Roll && h.move != Human::Move::Backstep && !h.flying) {
        beginAttack(h, AttackKind::Heavy, 0, in.special);              // a special: as a heavy, by name
        return;
    }
    if (!(in.attackLight || in.attackHeavy) || !h.moveset || h.weaponDamage <= 0.0f || h.dead()) return;
    if (h.exposed > 0.0f) return;                   // parried: reeling, can't attack yet
    if (h.move == Human::Move::Roll || h.move == Human::Move::Backstep) return;
    if (h.flying) return;
    AttackState& a = h.attack;
    if (a.active()) { queueCombo(h, in); return; }
    // a player's heavy while running: the running heavy's charge
    // (runCharge; NPCs keep their own heavies, as their AI expects)
    if (in.attackHeavy && h.isPlayer() && h.grounded && h.moveset && h.moveset->runHeavy &&
        glm::length(glm::vec2(h.velocity.x, h.velocity.z)) >= RUN_CHARGE_SPEED) { h.runCharge = 0.0f; return; }
    AttackKind k = h.grounded ? (in.attackHeavy ? AttackKind::Heavy : AttackKind::Light)
                              : (in.attackHeavy ? AttackKind::AirHeavy : AttackKind::AirLight);
    // one air swing per jump, but the plunge any time: it's the way down
    // (after an air chain that's over, a fresh heavy still plunges)
    if (!h.grounded && !h.hasAirAttack && k != AttackKind::AirHeavy) return;
    beginAttack(h, k);
}

auto combat::advanceAttack(Human& h, float dt) -> void {
    AttackState& a = h.attack;
    if (!a.active()) { h.comboIdle += dt; return; }
    if (a.stop > 0.0f) { a.stop -= dt; a.prevT = a.t; return; }   // hit-stop
    a.prevT = a.t;
    const AttackDef& d = a.def();
    // the rotation window: while winding up it turns toward its
    // target (or where its body faces), no faster than 'track';
    // from the hit window on it's locked
    if (a.t < d.activeStart) {
        glm::vec3 want = flatFacing(h);
        if (a.hasAim) {
            glm::vec3 to = a.aim - h.position; to.y = 0.0f;
            if (glm::length(to) > 0.5f) want = glm::normalize(to);
        }
        float rate = glm::radians(d.track) * (h.isPlayer() ? 1.0f : NPC_TRACK) * dt;
        float cur = std::atan2(a.dir.z, a.dir.x), tgt = std::atan2(want.z, want.x);
        float diff = std::remainder(tgt - cur, 6.2831853f);
        cur += std::clamp(diff, -rate, rate);
        a.dir = glm::vec3(std::cos(cur), 0.0f, std::sin(cur));
    }
    // a charge: held at charge_at while the button is down
    if (a.charging()) { a.charged += dt; return; }
    // a channel: held at its active window while the button is down
    // (the spell repeats meanwhile: sim/SpellSystem.h)
    if (d.channel && a.held && a.t >= d.activeStart && a.channelled < d.channelMax) { a.channelled += dt; a.prevT = a.t; return; }
    if (a.kind == AttackKind::AirHeavy && !a.landed) {
        if (a.t < PLUNGE_HANG) a.t = std::min(a.t + dt, PLUNGE_HANG);
        else if (h.grounded) { a.plunging = false; a.landed = true; a.t = a.prevT = SLAM_AT; }
        else a.plunging = true;
        return;
    }
    a.t += dt * a.speed;
    // the combo: a queued press cuts the recovery short. On the
    // ground a light goes to next_light (else the light list's next),
    // a heavy to next_heavy; in the air a light chains to next_light
    // (air lights in a row), a heavy to next_heavy (the plunge)
    if ((a.queuedLight || a.queuedHeavy) && d.comboFrom >= 0.0f && a.t >= d.comboFrom) {
        // (a cast with follow-ups chains on like a ground attack: spells.toml next_light / next_heavy)
        const bool ground = h.grounded && (a.kind == AttackKind::Light || a.kind == AttackKind::Heavy || a.kind == AttackKind::Cast);
        const bool air = !h.grounded && a.kind == AttackKind::AirLight;
        const int next = a.chain + 1;
        if (a.queuedHeavy && d.nextHeavy && (ground || air)) {
            AttackKind k = ground ? AttackKind::Heavy : AttackKind::AirHeavy;
            if (beginAttack(h, k, next, d.nextHeavy)) return;
        } else if (a.queuedLight && ground && (d.nextLight || a.kind == AttackKind::Light)) {
            if (beginAttack(h, AttackKind::Light, next, d.nextLight)) return;
        } else if (a.queuedLight && air && (d.nextLight || h.hasAirAttack)) {
            // in the air: the next air light, or round to the first again
            // when a hit has given the air swing back (a juggle goes on)
            if (beginAttack(h, AttackKind::AirLight, d.nextLight ? next : 0, d.nextLight)) return;
        }
        a.queuedLight = a.queuedHeavy = false;
    }
    if (a.t >= d.duration) a = AttackState();
}

auto combat::regainStamina(Human& h, float dt) -> void {
    if (h.infiniteStamina) { h.stamina = h.maxStamina; return; }
    if (h.attack.active() || h.move != Human::Move::None) return;
    h.staminaWait -= dt;
    if (h.staminaWait > 0.0f) return;
    const float vigor = h.has(spell::Status::Vigor) ? 1.0f + h.statusAmount(spell::Status::Vigor) : 1.0f;   // (food)
    h.stamina = std::min(h.maxStamina, h.stamina + STAMINA_REGEN * vigor * dt * (h.guarding ? 0.4f : 1.0f));
}
