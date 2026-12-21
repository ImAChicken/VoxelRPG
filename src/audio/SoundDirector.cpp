// SoundDirector.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "SoundDirector.h"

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
        default: break;
        }
    }

auto sound::SoundDirector::frame(float dt, Simulation& sim, NpcManager& npcs, const Player& self, const std::vector<SimEvent>& events,
               const std::function<uint16_t(int, int, int)>& blockAt, float exposure, double seconds, glm::vec4 coast) -> void {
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
            if (person && h.grounded && speed > 2.0f && !h.dead()) {
                b.stride += speed * dt;
                float len = 4.0f + speed * 0.25f;
                if (b.stride >= len) {
                    b.stride -= len;
                    if (inEarshot) {
                        PlayDesc d;
                        d.pos = h.position + glm::vec3(0.0f, 0.3f, 0.0f);
                        d.gain = h.crouching ? 0.25f : h.sprinting ? 0.9f : 0.55f;
                        d.pitch = 0.94f + unit() * 0.12f;
                        gAudio.play(gSfx.get(sfx::Kind::Step, underfoot(h, blockAt), rng()), d);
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
                    gAudio.play(gSfx.get(cast ? sfx::Kind::Cast : sfx::Kind::Swing, "air", rng()), d);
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
            if (clock - it->second.seen > 30.0f) it = bodies.erase(it); else ++it;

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
            } else if (e.kind == SimEvent::Kind::GroundActed) {
                // a ground effect went off (a lightning strike): a big blast where it fell
                PlayDesc d; d.pos = e.at;
                gAudio.play(gSfx.get(sfx::Kind::Blast, "stone", rng(), std::clamp(e.amount / 4.0f, 1.0f, 3.0f)), d);
            }
        }

        // ── the wind: a bed that swells with the gusts where you're exposed
        if (!windId || !gAudio.playing(windId)) {
            PlayDesc d; d.inWorld = false; d.bus = Bus::Ambience; d.gain = 0.0f;
            windId = gAudio.play(gSfx.get(sfx::Kind::Wind, "air", 0), d);
        }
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
