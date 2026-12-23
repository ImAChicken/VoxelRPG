// SoundDirector.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "SoundDirector.h"
#include "../npc/Serpent.h"

auto sound::SoundDirector::say(uint64_t who, const Voice& v, const std::string& line, glm::vec3 at) -> void {
        if (!gAudio.ok() || line.empty()) return;
        PlayDesc d;
        d.pos = at;
        d.follow = who;
        gAudio.speak(gLines.get(v, line), d);
    }

auto sound::SoundDirector::bark(const Npc& n, const std::string& when, float chance) -> void {
        if (!n.type) return;
        const std::vector<std::string>* lines = n.type->barksFor(when);
        if (!lines) return;
        Body& b = bodies[n.uuid];
        if (clock - b.lastBark < (when == "die" ? 0.0f : 1.6f)) return;
        if (unit() > chance) return;
        b.lastBark = clock;
        say(n.uuid, voiceOf(n), (*lines)[rng() % lines->size()], mouthOf(n));
    }

auto sound::SoundDirector::onRequest(const WorldRequest& q, uint16_t typeBefore, uint16_t placed) -> void {
        using Op = WorldRequest::Op;
        glm::vec3 at = glm::vec3(q.pos) + 0.5f;
        auto play = [&](sfx::Kind k, const std::string& mat, float gain = 1.0f, float size = 1.0f) {
            PlayDesc d; d.pos = at; d.gain = gain;
            gAudio.play(gSfx.get(k, mat, rng(), size), d);
        };
        switch (q.op) {
        case Op::Break:
            if (typeBefore) play(sfx::Kind::Break, MaterialTable::nameFor(typeBefore));
            break;
        case Op::BreakCube:
            at = (glm::vec3(q.lo) + glm::vec3(q.hi)) * 0.5f + 0.5f;
            play(sfx::Kind::Break, MaterialTable::nameFor(typeBefore ? typeBefore : 1), 1.0f, 2.0f);
            break;
        case Op::Place:
            play(sfx::Kind::Place, placed ? MaterialTable::nameFor(placed) : std::string("wood"), 0.8f);
            break;
        case Op::Piece: case Op::Blueprint:
            at = glm::vec3(q.lo) + 0.5f;
            play(sfx::Kind::Place, "wood", 1.0f, 2.0f);
            break;
        case Op::Door:      play(sfx::Kind::Door, "wood"); break;
        case Op::AxeHit:    at = q.point; play(sfx::Kind::Chop, "wood"); break;
        case Op::Blast:     at = glm::vec3(q.pos); play(sfx::Kind::Blast, "stone", 1.0f); break;
        case Op::Hoe:       play(sfx::Kind::Step, "dirt", 0.8f); break;
        case Op::Farm:                                                            // planting, picking; the can poured or filled
            if (gItems.get(q.item).waterCan > 0) play(sfx::Kind::Cue, "pour"); else play(sfx::Kind::Step, "plant", 0.9f);
            break;
        case Op::Eat: {
            PlayDesc d; d.inWorld = false; d.gain = 0.7f;
            gAudio.play(gItems.get(q.item).drink() ? gSfx.get(sfx::Kind::Cue, "drink", rng()) : gSfx.get(sfx::Kind::Eat, "air", rng()), d);
            break;
        }
        default: break;
        }
    }

// A body in water: falling in, wading, swimming, its head going under and coming up
auto sound::SoundDirector::inWater(const Human& h, Body& b, float dt, bool person, bool heard) -> void {
        const bool wet = h.waterDepth > 0.5f && !h.flier;
        const glm::vec3 surface(h.position.x, std::max(h.waterTop, h.position.y + 0.3f) + 0.2f, h.position.z);
        auto play = [&](sfx::Kind k, float gain, float pitch, float size = 1.0f, bool below = false, const char* what = "fluid") {
            if (!heard) return;
            PlayDesc d; d.gain = gain; d.pitch = pitch * (0.93f + unit() * 0.14f);
            d.pos = below ? h.position + glm::vec3(0.0f, h.height * 0.6f, 0.0f) : surface;
            gAudio.play(gSfx.get(k, what, rng(), size), d);
        };
        const float fell = std::min(b.fall, h.velocity.y);
        if (wet && !b.wet && b.met && fell < -13.0f && clock - b.lastPlunge > 0.4f) {       // in, from the air
            play(sfx::Kind::Plunge, std::clamp(-fell / 45.0f, 0.35f, 1.0f), h.radius() > 3.0f ? 0.8f : 1.0f, std::clamp(-fell / 40.0f, 0.4f, 1.6f));
            b.lastPlunge = clock;
        }
        if (!wet && b.wet && b.met && person && !h.dead() && b.stroke + b.tread > 0.0f) play(sfx::Kind::Surface, 0.45f, 1.1f);   // out onto the bank, streaming
        b.wet = wet; b.met = true;
        if (!wet) { b.stroke = b.tread = 0.0f; b.under = false; return; }
        b.fall = 0.0f;                                       // (sunk to the bottom isn't a landing)
        // the head
        const bool was = b.under;
        b.under = h.waterDepth > h.eyeHeight + (b.under ? -0.5f : 0.8f);
        if (person && !h.dead() && b.under != was) {
            if (b.under) { if (clock - b.lastPlunge > 0.5f) play(sfx::Kind::Dive, 0.55f, 1.0f); }
            else play(sfx::Kind::Surface, 0.6f, 1.0f);
        }
        if (!h.swimming || h.dead()) return;                 // (wading: the footsteps' place)
        // strokes: one each length of the way, up and down counted under water; treading water, a slow slosh
        const float along = glm::length(glm::vec2(h.velocity.x, h.velocity.z)), speed = b.under ? glm::length(h.velocity) : along;
        if (speed > 4.0f) {
            b.tread = 0.01f;
            b.stroke += speed * dt;
            if (b.stroke >= 14.0f) {
                b.stroke -= 14.0f;
                if (b.under) play(sfx::Kind::Stroke, 0.5f, 0.62f, 1.0f, true);
                else play(sfx::Kind::Stroke, h.sprinting || along > Human::SWIM_SPEED + 2.0f ? 0.8f : 0.5f, person ? 1.0f : 0.8f);
            }
        } else if (!b.under) {
            b.tread += dt;
            if (b.tread > 2.3f) { b.tread = 0.01f; play(sfx::Kind::Stroke, 0.45f, 0.95f, 1.0f, false, "tread"); }
        }
    }

// The sea serpent (a chain body): each place it breaks the surface, in or out, by how fast and how thick it is there; and
// the water it pushes along when it swims at the top
auto sound::SoundDirector::serpent(const Npc& n, Body& b, float dt) -> void {
        const ChainBody& c = *n.chain;
        const float top = n.serpent->middle.y;
        const bool fresh = b.over.size() != c.at.size();
        if (fresh) b.over.assign(c.at.size(), 0);
        float hard = 0.0f; size_t where = 0; bool awash = false;
        for (size_t j = 0; j < c.at.size(); j++) {
            const uint8_t up = c.at[j].y > top;
            const float v = std::fabs(c.at[j].y - c.was[j].y) * 60.0f;
            if (!fresh && up != b.over[j] && v * c.thick((int)j) > hard) { hard = v * c.thick((int)j); where = j; }
            b.over[j] = up;
            awash = awash || std::fabs(c.at[j].y - top) < c.thick((int)j);
        }
        auto play = [&](sfx::Kind k, glm::vec3 at, float gain, float pitch, float size) {
            PlayDesc d; d.pos = glm::vec3(at.x, top + 0.5f, at.z); d.gain = gain; d.pitch = pitch * (0.92f + unit() * 0.16f);
            gAudio.play(gSfx.get(k, "serpent", rng(), size), d);
        };
        // (its humps rolling through the surface as it swims are the churn below, not splashes: only a rise, a leap, a fall is)
        if (hard > 260.0f && clock - b.lastPlunge > 0.35f) {
            const float size = std::clamp(hard / 220.0f, 0.6f, 2.5f);
            play(sfx::Kind::Plunge, c.at[where], std::clamp(size * 0.9f, 0.6f, 1.6f), 0.82f - 0.12f * std::min(size, 2.0f), size);
            b.lastPlunge = clock;
        }
        if (awash && !n.dead()) {
            b.stroke += glm::length(c.at[0] - c.was[0]) * 60.0f * dt;
            if (b.stroke > 26.0f) { b.stroke = 0.0f; play(sfx::Kind::Stroke, c.at[rng() % std::max<size_t>(1, c.at.size() / 2)], 1.1f, 0.5f, 1.0f); }
        }
    }

// A snake on the land (npc/Viper.h): the grass as it goes over it, a hiss as it sees you and now and then coiled, a shorter,
// sharper one as it's about to strike
auto sound::SoundDirector::viper(const Npc& n, Body& b, float dt, float speed) -> void {
        if (n.dead() || (n.chain->clump && !n.chain->solid)) return;       // (a ball of them: its heart is heard for them all)
        const bool ball = n.chain->clump, many = n.chain->def.swarm > 0;      // (one of a swarm: only some of them are heard, and less often)
        auto play = [&](sfx::Kind k, const char* what, float gain, float pitch) {
            PlayDesc d; d.pos = n.position + glm::vec3(0, 3, 0); d.gain = gain; d.pitch = pitch * (0.93f + unit() * 0.14f);
            gAudio.play(gSfx.get(k, what, rng()), d);
        };
        b.stride += speed * dt;
        if (b.stride > 7.0f) { b.stride = 0.0f; if (!many || n.uuid % 4 == 0) play(sfx::Kind::Step, "plant", 0.35f, 1.3f); }
        const bool up = n.stateName == "combat" || n.stateName == "alert" || (n.puppet && n.shownFight);
        b.tread = up ? b.tread - dt : 0.0f;
        if (up && b.tread <= 0.0f && n.swing < 0) { b.tread = ball ? 0.35f + 0.5f * unit() : many ? 5.0f + 9.0f * unit() : 3.0f + 3.0f * unit(); play(sfx::Kind::Cue, "viper_hiss", ball ? 0.55f : 0.8f, ball ? 1.1f + 0.3f * unit() : 1.0f); }
        const uint8_t striking = n.swing >= 0;
        if (b.over.size() != 1) b.over.assign(1, 0);
        if (striking && !b.over[0]) { play(sfx::Kind::Cue, "viper_strike", 0.9f, 1.0f); b.tread = std::max(b.tread, 2.0f); }
        b.over[0] = striking;
    }

// A will-o'-wisp (npc/Wisp.h): a small bell now and then while it leads, lower as it turns on you, a rush as it darts, and
// a last one as it goes out for good
auto sound::SoundDirector::wisp(const Npc& n, Body& b, float dt) -> void {
        auto play = [&](const char* what, float gain, float pitch) {
            PlayDesc d; d.pos = n.position + glm::vec3(0, 3, 0); d.gain = gain; d.pitch = pitch * (0.95f + unit() * 0.1f);
            gAudio.play(gSfx.get(sfx::Kind::Cue, what, rng()), d);
        };
        if (b.over.size() != 3) b.over.assign(3, 0);
        const uint8_t fights = n.stateName == "combat" || (n.puppet && n.shownFight), moves = n.swing >= 0, dead = n.dead();
        const bool echo = n.type && n.maxHealth < n.type->health * 0.9f;
        if (fights && !b.over[0]) play("wisp_turn", echo ? 0.45f : 1.0f, echo ? 1.35f : 1.0f);
        if (moves && !b.over[1]) play("wisp_dart", 0.8f, 1.0f);
        if (dead && !b.over[2]) play("wisp_out", echo ? 0.6f : 1.0f, echo ? 1.3f : 1.0f);
        b.over = { fights, moves, dead };
        if (!fights && !dead && (b.tread -= dt) <= 0.0f) { b.tread = 1.8f + 2.6f * unit(); play("wisp_call", 0.7f, unit() < 0.5f ? 1.0f : 1.19f); }
    }

auto sound::SoundDirector::spellSet(sfx::Kind k, const spell::Def& s, const std::string& after) const -> std::string {
        if (gSfx.has(k, s.id + after)) return s.id + after;
        if (gSfx.has(k, s.school + after)) return s.school + after;
        return "";
    }

// A spell held on (spells.toml use = "channel": the Arcane Beam): its loop for as long as the attack stands at its active
// window, then what it dies away with. By the attack's own clock, so another player's sounds too
auto sound::SoundDirector::channel(const Human& h, Body& b, float dt, bool heard) -> void {
        const AttackState& a = h.attack;
        const spell::Def* s = nullptr;
        if (heard && !h.dead() && a.active() && a.def().channel && !a.def().spell.empty() && a.t >= a.def().activeStart && a.t <= a.def().activeEnd)
            s = gSpells.find(a.def().spell);
        if (s && b.channelOf.empty()) b.channelOf = spellSet(sfx::Kind::Channel, *s);
        if (b.channelOf.empty()) return;
        const glm::vec3 at = h.eyePosition() + h.facing * 6.0f;
        if (s) {
            if (!gAudio.playing(b.channel)) { PlayDesc d; d.pos = at; d.gain = 0.0f; b.channel = gAudio.play(gSfx.get(sfx::Kind::Channel, b.channelOf, 0), d); }
            b.channelGain += (1.0f - b.channelGain) * (1.0f - std::exp(-dt * 5.0f));      // (up under its start: the cast's own sound)
        } else if (b.channel) {
            if (b.channelGain > 0.2f && gSfx.has(sfx::Kind::Channel, b.channelOf + "_end")) { PlayDesc d; d.pos = at; gAudio.play(gSfx.get(sfx::Kind::Channel, b.channelOf + "_end", rng()), d); b.channelGain = 0.19f; }
            b.channelGain *= std::exp(-dt * 14.0f);
            if (b.channelGain < 0.01f) { gAudio.stop(b.channel); b.channel = 0; b.channelGain = 0.0f; b.channelOf.clear(); return; }
        } else { b.channelOf.clear(); return; }
        gAudio.setPos(b.channel, at);
        gAudio.setGain(b.channel, b.channelGain);
    }

// A spell landing (its cast is in frame): a sound of its own by its id, else its school's
// (data/audio/sounds.toml [spell_hit.*]); made in code where there's no recording, lightning a crack
auto sound::SoundDirector::spell(const SimEvent& e, const Player& self) -> void {
        const spell::Def* s = gSpells.at(e.spell);
        if (!s || glm::length(e.at - self.position) > 360.0f) return;
        if (s->delivery == spell::Delivery::Ground) return;      // (it's only been marked out: its strike is a ground effect's)
        const bool lands = e.stage == SpellSystem::Hit || e.stage == SpellSystem::Expire;
        if (!lands) return;
        float& last = spellAt.emplace(e.spell, -10.0f).first->second;
        if (clock - last < (s->use == spell::Use::Channel ? 0.45f : 0.09f)) return;      // (a beam burning on: now and then)
        last = clock;
        PlayDesc d; d.pos = e.at; d.pitch = 0.95f + unit() * 0.1f; d.gain = e.stage == SpellSystem::Expire ? 0.5f : 0.9f;
        bool heals = false;
        for (const auto& f : s->effects) heals = heals || f.kind == spell::EffectKind::Heal;
        const std::string what = gSfx.has(sfx::Kind::SpellHit, s->id) ? s->id : gSfx.has(sfx::Kind::SpellHit, heals ? "heal" : s->school) ? (heals ? "heal" : s->school) : "";
        if (!what.empty()) gAudio.play(gSfx.get(sfx::Kind::SpellHit, what, rng()), d);
        else if (s->school == "shock") gAudio.play(gSfx.get(sfx::Kind::Zap, "air", rng()), d);
        else gAudio.play(gSfx.get(sfx::Kind::SpellHit, s->school, rng()), d);
    }

auto sound::SoundDirector::frame(float dt, Simulation& sim, NpcManager& npcs, const Player& self, const std::vector<SimEvent>& events,
               const std::function<uint16_t(int, int, int)>& blockAt, float exposure, double seconds, glm::vec4 coast, bool earsUnder) -> void {
        clock += dt;
        if (!gAudio.ok()) return;
        // ── bodies: steps, landings, swings, spotting, idle chatter
        auto body = [&](const Human& h, bool person, const Npc* npc) {
            Body& b = bodies[h.uuid];
            b.seen = clock;
            glm::vec2 v(h.velocity.x, h.velocity.z);
            float speed = glm::length(v);
            // far bodies only keep their state (no sound)
            float dist = glm::length(h.position - self.position);
            bool inEarshot = dist < 360.0f;
            if (npc && npc->viper) { if (inEarshot) viper(*npc, b, dt, speed); }
            else if (npc && npc->wisp) { if (inEarshot) wisp(*npc, b, dt); }
            else if (h.chain) { if (npc && npc->serpent && npc->serpent->found && inEarshot) serpent(*npc, b, dt); }
            else inWater(h, b, dt, person, inEarshot);
            channel(h, b, dt, inEarshot);
            // landing
            if (h.grounded && !b.grounded && b.fall < -18.0f && inEarshot && !h.dead()) {
                float size = std::clamp(-b.fall / 60.0f, 0.3f, 1.5f);
                std::string mat = person ? underfoot(h, blockAt) : std::string("slime");
                PlayDesc d; d.pos = h.position; d.gain = 0.7f + size * 0.3f;
                gAudio.play(gSfx.get(person ? sfx::Kind::Land : sfx::Kind::Land, mat, rng(), size), d);
                b.stride = 0.0f;
            }
            b.fall = h.grounded ? 0.0f : std::min(b.fall, h.velocity.y);
            b.grounded = h.grounded;
            // footsteps: a stride gets longer the faster you go
            if (person && h.grounded && !h.swimming && speed > 2.0f && !h.dead()) {
                b.stride += speed * dt;
                float len = 4.0f + speed * 0.25f;
                if (b.stride >= len) {
                    b.stride -= len;
                    if (inEarshot) {
                        PlayDesc d;
                        d.pos = h.position + glm::vec3(0.0f, 0.3f, 0.0f);
                        d.gain = h.crouching ? 0.25f : h.sprinting ? 0.9f : 0.55f;
                        d.pitch = 0.94f + unit() * 0.12f;
                        if (h.waterDepth > 0.5f) {           // wading: the water, louder the deeper; under it, the bottom's soft thud
                            d.pos.y = b.under ? d.pos.y : h.waterTop + 0.2f;
                            d.gain *= b.under ? 0.5f : 0.7f + 0.5f * std::min(1.0f, h.waterDepth / 8.0f);
                            if (b.under) d.pitch *= 0.6f;
                            gAudio.play(gSfx.get(sfx::Kind::Wade, "fluid", rng(), h.waterDepth < 2.5f ? 0.5f : 1.0f), d);
                        } else gAudio.play(gSfx.get(sfx::Kind::Step, underfoot(h, blockAt), rng()), d);
                        // walking through grass / plants: a rustle too
                        glm::ivec3 f = glm::ivec3(glm::floor(h.position + glm::vec3(0, 0.6f, 0)));
                        if (uint16_t id = blockAt(f.x, f.y, f.z); id && (gRegistry.get(id).flags & VF_PLANT)) {
                            PlayDesc r = d; r.gain *= 0.7f;
                            gAudio.play(gSfx.get(sfx::Kind::Step, "plant", rng()), r);
                        }
                    }
                }
            } else if (h.grounded) b.stride = std::min(b.stride, 2.0f);
            // a swing as the hit window opens; a spell as it leaves the hand
            if (h.attack.active()) {
                const AttackDef& ad = h.attack.def();
                if (b.attackT < ad.activeStart && h.attack.t >= ad.activeStart && inEarshot) {
                    PlayDesc d; d.pos = h.eyePosition(); d.pitch = 0.9f + unit() * 0.2f;
                    bool cast = h.attack.kind == AttackKind::Cast;
                    if (h.swimming && !cast) { d.gain = 0.9f; d.pitch *= 1.15f; }                // (a blade dragged through water)
                    // a spell: its own as it leaves the hand, else its school's; a drink and a throw are casts too
                    std::string mine;
                    if (cast && !ad.spell.empty()) if (const spell::Def* s = gSpells.find(ad.spell)) mine = spellSet(sfx::Kind::Cast, *s);
                    if (!mine.empty()) { d.gain = 0.9f; d.pitch = 0.95f + unit() * 0.1f; gAudio.play(gSfx.get(sfx::Kind::Cast, mine, rng()), d); }
                    else if (cast && ad.id == "drink") gAudio.play(gSfx.get(sfx::Kind::Cue, "drink", rng()), d);
                    else if (cast && ad.id == "throw_can") gAudio.play(gSfx.get(sfx::Kind::Swing, "air", rng()), d);
                    else gAudio.play(gSfx.get(cast ? sfx::Kind::Cast : h.swimming ? sfx::Kind::Stroke : sfx::Kind::Swing, h.swimming && !cast ? "fluid" : "air", rng()), d);
                }
                b.attackT = h.attack.t;
            } else b.attackT = -1.0f;
            // an NPC: barks when it notices someone, and now and then by itself
            if (npc && inEarshot && !h.dead()) {
                const std::string& st = npc->stateName;
                if (st != b.state) {
                    bool calm = b.state.empty() || b.state == "idle" || b.state == "patrol" || b.state == "return";
                    if ((st == "alert" || st == "combat") && calm && clock - b.lastSpot > 20.0f) { bark(*npc, "spot", 0.85f); b.lastSpot = clock; }
                    b.state = st;
                }
                if (npc->shaken && !b.shaken) bark(*npc, "shaken", 0.8f);        // (their leader's down)
                b.shaken = npc->shaken;
                if (npc->phaseTwo && !b.phased) { bark(*npc, "phase", 1.0f); b.phased = true; }
                if ((st == "idle" || st == "patrol") && clock >= b.nextIdle) {
                    if (b.nextIdle > 0.0f && dist < 140.0f) bark(*npc, "idle", 0.5f);
                    b.nextIdle = clock + 14.0f + unit() * 30.0f;
                }
            }
        };
        for (const auto& p : sim.players()) body(*p, true, nullptr);
        for (auto& np : npcs.all()) body(*np, np->type ? np->type->person() : true, np.get());
        // forget bodies gone a while
        for (auto it = bodies.begin(); it != bodies.end();)
            if (it->second.channel && clock - it->second.seen > 0.2f) { gAudio.stop(it->second.channel); it->second.channel = 0; it->second.channelGain = 0.0f; it->second.channelOf.clear(); it++; }
            else if (clock - it->second.seen > 30.0f) it = bodies.erase(it); else ++it;

        // ── what happened: hits, guards, deaths
        for (const SimEvent& e : events) {
            if (e.kind == SimEvent::Kind::Hit) {
                Human* target = sim.find(e.b);
                if (!target) continue;
                // where the blade met the body (the hit's contact), else its chest
                glm::vec3 at = e.at != glm::vec3(0.0f) ? e.at : target->position + glm::vec3(0.0f, target->height * 0.6f, 0.0f);
                PlayDesc d; d.pos = at;
                if (e.blocked) {
                    // the guard: a shield is wood, a blade metal
                    bool shield = target->guardStyle.shield;
                    gAudio.play(gSfx.get(sfx::Kind::Block, shield ? "wood" : "metal", rng()), d);
                } else if (e.amount > 0.0f) {
                    d.gain = std::clamp(0.5f + e.amount / 30.0f, 0.5f, 1.0f);
                    gAudio.play(gSfx.get(sfx::Kind::Hit, target->noRagdoll ? "slime" : "dirt", rng(), std::clamp(e.amount / 20.0f, 0.5f, 2.0f)), d);
                    if (Npc* n = npcs.find(e.b)) { if (!n->dead()) bark(*n, "hurt", 0.6f); }
                    else if (target->isPlayer() && !target->dead()) {
                        // a player grunts in their own voice
                        Body& b = bodies[e.b];
                        if (clock - b.lastBark > 2.0f && unit() < 0.5f) {
                            static const char* GRUNT[] = { "Ugh!", "Agh!", "Hngh!", "Oof!" };
                            b.lastBark = clock;
                            say(e.b, static_cast<const Player*>(target)->appearance.voice, GRUNT[rng() % 4], mouthOf(*target));
                        }
                    }
                }
            } else if (e.kind == SimEvent::Kind::Killed) {
                if (Npc* n = npcs.find(e.b)) bark(*n, "die", 1.0f);
            } else if (e.kind == SimEvent::Kind::Spell) {
                spell(e, self);
            } else if (e.kind == SimEvent::Kind::Revived) {
                PlayDesc d; d.pos = e.at != glm::vec3(0.0f) ? e.at : self.position; d.gain = 0.9f;
                if (gSfx.has(sfx::Kind::Cue, "revived")) gAudio.play(gSfx.get(sfx::Kind::Cue, "revived", rng()), d);
            } else if (e.kind == SimEvent::Kind::GroundActed) {
                if (const auto* g = gGroundEffects.at(e.ground); g && g->water) continue;       // (heard as it goes, below)
                // a ground effect went off (a lightning strike): a big blast where it fell. A spell's area is one too: only
                // fire and lightning go off like that (a heal or a frost has its own sound, above)
                if (const auto* g = gGroundEffects.at(e.ground); g && g->id.rfind("spell:", 0) == 0) {
                    const spell::Def* s = gSpells.find(g->id.substr(6));
                    if (s && ((s->school != "fire" && s->school != "shock") || !spellSet(sfx::Kind::SpellHit, *s).empty())) continue;      // (it's heard landing)
                }
                PlayDesc d; d.pos = e.at;
                // a bolt out of the sky, a pillar out of the ground: theirs, deeper the bigger; a rain of them not all at once
                if (const auto* g = gGroundEffects.at(e.ground); g && (g->bolt || g->pillar) && gSfx.has(sfx::Kind::SpellHit, g->bolt ? "bolt" : "pillar")) {
                    float& last = spellAt.emplace(-1 - e.ground, -10.0f).first->second;
                    if (clock - last < 0.14f) continue;
                    last = clock;
                    d.pitch = std::clamp(1.35f - g->radius * 0.02f, 0.8f, 1.3f) * (0.94f + unit() * 0.12f);
                    d.gain = std::clamp(0.4f + g->radius * 0.035f, 0.5f, 1.1f);
                    gAudio.play(gSfx.get(sfx::Kind::SpellHit, g->bolt ? "bolt" : "pillar", rng()), d);
                    continue;
                }
                gAudio.play(gSfx.get(sfx::Kind::Blast, "stone", rng(), std::clamp(e.amount / 4.0f, 1.0f, 3.0f)), d);
            }
        }

        // ── on the water: a wave breaking as it starts and rushing on, a whirlpool turning
        for (const auto& w : sim.groundEffects()) {
            const auto* g = gGroundEffects.at(w.def);
            const float age = sim.groundAge(w);
            if (!g || !g->water || age < 0.0f || glm::length(w.origin - self.position) > 360.0f) continue;
            const bool wave = g->shape == ground::Shape::Ring;
            float& last = spellAt.emplace(-100000 - (int)(w.id % 90000u), -10.0f).first->second;
            const bool first = last < 0.0f;
            if (clock - last < (wave ? 0.34f : 0.55f)) continue;
            last = clock;
            PlayDesc d; d.pitch = 0.92f + unit() * 0.16f;
            d.pos = wave ? w.origin + w.dir * std::min(w.radius, std::max(0.0f, glm::dot(self.position - w.origin, w.dir))) : w.origin;
            if (first && gSfx.has(sfx::Kind::SpellHit, wave ? "wave" : "whirlpool")) { d.gain = 1.0f; gAudio.play(gSfx.get(sfx::Kind::SpellHit, wave ? "wave" : "whirlpool", rng()), d); }
            else { d.gain = wave ? 0.9f : 1.0f; d.pitch *= wave ? 0.75f : 0.55f; gAudio.play(gSfx.get(sfx::Kind::Stroke, "serpent", rng(), 1.0f), d); }
        }
        // ── the wind: a bed that swells with the gusts where you're exposed
        if (!windId || !gAudio.playing(windId)) {
            PlayDesc d; d.inWorld = false; d.bus = Bus::Ambience; d.gain = 0.0f;
            windId = gAudio.play(gSfx.get(sfx::Kind::Wind, "air", 0), d);
        }
        // ── the ears under water: its own low bed (the rest goes dull in the engine: setUnderWater)
        underGain += ((earsUnder ? 0.55f : 0.0f) - underGain) * (1.0f - std::exp(-dt * 6.0f));
        if (underGain > 0.002f || earsUnder) {
            if (!underId || !gAudio.playing(underId)) {
                PlayDesc d; d.inWorld = false; d.bus = Bus::Ambience; d.gain = 0.0f;
                underId = gAudio.play(gSfx.get(sfx::Kind::Under, "fluid", 0), d);
            }
            gAudio.setGain(underId, underGain);
        } else if (underId) { gAudio.stop(underId); underId = 0; }
        wind::Now w = wind::at(seconds);
        float target = std::clamp(exposure, 0.0f, 1.0f) * (0.25f + w.strength * 0.75f) * 0.6f;
        windGain += (target - windGain) * (1.0f - std::exp(-dt * 1.5f));
        gAudio.setGain(windId, windGain);
        const sfx::Kind sounds[]={sfx::Kind::Surf,sfx::Kind::Cascade,sfx::Kind::Cicadas,sfx::Kind::Harbor};
        for(int i=0;i<4;i++){
            float gain=coast[i]*(0.15f+0.85f*std::clamp(exposure,0.f,1.f));
            coastGain[i]+=(gain-coastGain[i])*(1-std::exp(-dt*2.f));
            if(coastGain[i]<0.001f && gain==0) {
                if(coastId[i]) gAudio.stop(coastId[i]);
                coastId[i]=0;
                continue;
            }
            if(!coastId[i] || !gAudio.playing(coastId[i])) {
                PlayDesc d; d.inWorld=false; d.bus=Bus::Ambience; d.gain=0;
                coastId[i]=gAudio.play(gSfx.get(sounds[i],"air",0),d);
            }
            if(coastId[i]) gAudio.setGain(coastId[i],coastGain[i]);
        }
    }

auto sound::SoundDirector::underfoot(const Human& h, const std::function<uint16_t(int, int, int)>& blockAt) -> std::string {
        glm::ivec3 f = glm::ivec3(glm::floor(h.position));
        for (int dy = 1; dy <= 2; dy++)
            if (uint16_t id = blockAt(f.x, f.y - dy, f.z); id && !(gRegistry.get(id).flags & VF_PLANT))
                return MaterialTable::nameFor(id);
        return "dirt";
    }
