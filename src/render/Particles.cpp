// Particles.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Particles.h"

auto fx::Particles::load(const std::string& path) -> bool {
        emitters.clear();
        try {
            toml::table t = toml::parse_file(path);
            if (auto* arr = t["emitter"].as_array())
                for (auto& node : *arr) {
                    auto* e = node.as_table();
                    if (!e) continue;
                    Emitter m;
                    m.id = (*e)["id"].value_or(std::string());
                    range(*e, "count", m.countMin, m.countMax);
                    rangef(*e, "speed", m.speedMin, m.speedMax);
                    rangef(*e, "life", m.lifeMin, m.lifeMax);
                    rangef(*e, "size", m.sizeStart, m.sizeEnd);
                    m.spread   = (float)(*e)["spread"].value_or((double)m.spread);
                    m.up       = (float)(*e)["up"].value_or((double)m.up);
                    m.gravity  = (float)(*e)["gravity"].value_or((double)m.gravity);
                    m.drag     = (float)(*e)["drag"].value_or((double)m.drag);
                    m.stretch  = (float)(*e)["stretch"].value_or((double)m.stretch);
                    m.jitter   = (float)(*e)["jitter"].value_or((double)m.jitter);
                    m.additive = (*e)["additive"].value_or(false);
                    m.bounce   = (*e)["bounce"].value_or(false);
                    {
                        const std::string sh = (*e)["shape"].value_or(std::string("puff"));
                        m.shape = sh == "spark" ? Shape::Spark : Shape::Puff;
                    }
                    color(*e, "color", m.colorStart);
                    m.colorEnd = glm::vec4(glm::vec3(m.colorStart), 0.0f);
                    color(*e, "color_end", m.colorEnd);
                    if (auto* c = (*e)["color_vary"].as_array(); c && c->size() >= 3)
                        m.colorVary = glm::vec3((float)(*c)[0].value_or(0.0), (float)(*c)[1].value_or(0.0), (float)(*c)[2].value_or(0.0));
                    m.countMin = std::max(0, m.countMin); m.countMax = std::max(m.countMin, m.countMax);
                    m.lifeMin = std::max(0.02f, m.lifeMin); m.lifeMax = std::max(m.lifeMin, m.lifeMax);
                    if (!m.id.empty()) emitters[m.id] = m;
                }
        } catch (const toml::parse_error& err) {
            std::cerr << path << ": " << err.description() << "\n";
            return false;
        }
        return true;
    }

auto fx::Particles::burst(const std::string& id, glm::vec3 at, glm::vec3 dir, float light, float scale, float sizeScale) -> int {
        const Emitter* e = emitter(id);
        if (!e || gSettings.particles <= 0) return 0;
        if (gSettings.particles == 1) scale *= 0.5f;
        int n = (int)std::round(randf((float)e->countMin, (float)e->countMax + 0.999f) * scale);
        n = std::min<int>(n, (int)(MAX > list.size() ? MAX - list.size() : 0));
        glm::vec3 d = glm::length(dir) > 1e-4f ? glm::normalize(dir) : glm::vec3(0.0f);
        for (int i = 0; i < n; i++) {
            Particle p;
            p.p = at + glm::vec3(randf(-1, 1), randf(-1, 1), randf(-1, 1)) * e->jitter;
            p.v = direction(d, e->spread) * randf(e->speedMin, e->speedMax) + glm::vec3(0.0f, e->up, 0.0f);
            glm::vec3 vary(randf(-1, 1) * e->colorVary.r, randf(-1, 1) * e->colorVary.g, randf(-1, 1) * e->colorVary.b);
            p.c0 = glm::clamp(e->colorStart + glm::vec4(vary, 0.0f), 0.0f, 4.0f);
            p.c1 = glm::clamp(e->colorEnd + glm::vec4(vary, 0.0f), 0.0f, 4.0f);
            p.maxLife = p.life = randf(e->lifeMin, e->lifeMax);
            float sz = randf(0.75f, 1.25f);
            p.s0 = e->sizeStart * sz * sizeScale; p.s1 = e->sizeEnd * sz * sizeScale;
            p.stretch = e->stretch; p.gravity = e->gravity; p.drag = e->drag;
            p.light = std::clamp(light, 0.0f, 1.0f);
            p.additive = e->additive; p.bounce = e->bounce; p.shape = e->shape;
            list.push_back(p);
        }
        return n;
    }

auto fx::Particles::onEvent(const SimEvent& ev, Simulation& sim) -> void {
        if (ev.kind == SimEvent::Kind::Killed) {
            if (Human* b = sim.find(ev.b)) burst(b->noRagdoll ? "death_slime" : "death_dust", b->position + glm::vec3(0, 2, 0), glm::vec3(0, 1, 0), lightAt(b->position));
            return;
        }
        if (ev.kind == SimEvent::Kind::WallHit) {
            if (Human* b = sim.find(ev.b)) burst("wall_dust", ev.at, glm::vec3(0, 0.3f, 0), lightAt(ev.at));
            return;
        }
        if (ev.kind == SimEvent::Kind::PerfectDodge) {
            if (Human* b = sim.find(ev.b)) burst("perfect_dodge", b->position + glm::vec3(0, 7, 0), glm::vec3(0.0f), 1.0f);
            return;
        }
        if (ev.kind != SimEvent::Kind::Hit) return;
        Human* a = sim.find(ev.a);
        Human* b = sim.find(ev.b);
        if (!b) return;
        glm::vec3 at = ev.at != glm::vec3(0.0f) ? ev.at : b->position + glm::vec3(0.0f, b->height * 0.6f, 0.0f);
        glm::vec3 dir = a ? b->position - a->position : glm::vec3(0.0f);
        dir.y = 0.0f;
        dir = glm::length(dir) > 1e-3f ? glm::normalize(dir) : glm::vec3(0.0f);
        float L = lightAt(at);
        bool heavy = ev.attack == AttackKind::Heavy || ev.attack == AttackKind::AirHeavy;
        if (ev.parried) {
            burst("parry_flash", at, -dir, L);
            burst("block_sparks", at, -dir + glm::vec3(0, 0.4f, 0), L, 1.5f);
        } else if (ev.blocked) {
            burst(b->guardStyle.shield ? "block_wood" : "block_sparks", at, -dir + glm::vec3(0, 0.3f, 0), L, heavy ? 1.5f : 1.0f);
            if (ev.guardBroken) burst("guard_break", at, glm::vec3(0, 1, 0), L);
        } else if (ev.amount > 0.0f) {
            // a flash at the contact, bigger for a bigger reaction
            float big = ev.react == React::Launch || ev.react == React::Slam || ev.react == React::Knockdown ? 1.6f
                      : ev.react == React::Stumble ? 1.25f : 1.0f;
            burst("impact_flash", at, glm::vec3(0.0f), L, 1.0f, big + 0.5f * ev.charge);
            if (ev.react == React::Launch && b->grounded) burst("land_dust", b->position + glm::vec3(0, 0.3f, 0), glm::vec3(0, 1, 0), L);
            if (b->noRagdoll) burst("hit_slime", at, dir + glm::vec3(0, 0.5f, 0), L, heavy ? 1.6f : 1.0f);
            else {
                burst("hit_spark", at, dir, L, heavy ? 1.6f : 1.0f);
                burst("hit_puff", at, dir, L, heavy ? 1.5f : 1.0f);
            }
            if (ev.poiseBroken || ev.knockedDown) burst("poise_break", at, glm::vec3(0, 1, 0), L);
            if (a && a->weaponBurn > 0.0f) burst("spell_fire_hit", at, dir + glm::vec3(0, 0.4f, 0), 1.0f, heavy ? 1.4f : 1.0f);   // (a burning weapon: the Flaming Fist)
        }
    }

auto fx::Particles::watch(const std::vector<Human*>& bodies, float dt) -> void {
        std::unordered_map<EntityId, Seen> next;
        next.reserve(bodies.size());
        for (Human* h : bodies) {
            if (!h || h->dead()) continue;
            Seen now;
            now.grounded = h->grounded;
            now.fallSpeed = h->grounded ? 0.0f : std::max(0.0f, -h->velocity.y);
            now.move = (uint8_t)h->move;
            now.attackT = h->attack.active() ? h->attack.t : -1.0f;
            now.attackDef = h->attack.active() ? h->attack.d : nullptr;
            // in water to above the ankles, the surface below the head
            now.wet = h->waterDepth > 1.5f && h->waterDepth < h->standHeight + 0.5f;
            auto it = seen.find(h->uuid);
            if (it != seen.end()) {
                const Seen& was = it->second;
                glm::vec3 feet = h->position + glm::vec3(0.0f, 0.3f, 0.0f);
                float L = lightAt(feet + glm::vec3(0, 1, 0));
                // a landing: dust in a ring
                if (now.grounded && !was.grounded && was.fallSpeed > 25.0f)
                    burst("land_dust", feet, glm::vec3(0, 1, 0), L, std::clamp(was.fallSpeed / 50.0f, 0.6f, 2.0f));
                // a dodge: kicked up behind
                if (now.move != was.move && (h->move == Human::Move::Roll || h->move == Human::Move::Backstep) && h->grounded)
                    burst("dodge_dust", feet, -h->moveDir, L);
                // an attack's step: a scuff as it pushes off
                if (now.attackDef && h->grounded) {
                    const AttackDef& d = *now.attackDef;
                    bool started = was.attackDef != now.attackDef || was.attackT > now.attackT;
                    float from = started ? -1.0f : was.attackT;
                    if (d.stepDistance() >= 6.0f && from < d.lungeFrom && now.attackT >= d.lungeFrom)
                        burst("step_dust", feet, -h->attack.dir, L, std::clamp(d.stepDistance() / 10.0f, 0.6f, 1.8f));
                }
                // ── the water ──
                if (now.wet) {
                    const glm::vec3 surface(h->position.x, h->waterTop + 0.08f, h->position.z);
                    const float Lw = lightAt(surface + glm::vec3(0, 1, 0));
                    // going in: a splash, bigger the faster it fell
                    if (!was.wet && was.fallSpeed > 12.0f)
                        burst("water_splash", surface, glm::vec3(0, 1, 0), Lw, std::clamp(was.fallSpeed / 40.0f, 0.5f, 2.0f));
                    (void)dt;
                }
            }
            next[h->uuid] = now;
        }
        seen.swap(next);
    }

auto fx::Particles::update(float dt, const std::function<bool(glm::vec3)>& solid) -> void {
        dt = std::clamp(dt, 0.0f, 0.1f);
        for (Particle& p : list) {
            p.life -= dt;
            p.v.y -= p.gravity * dt;
            p.v *= std::exp(-p.drag * dt);
            glm::vec3 to = p.p + p.v * dt;
            if (p.bounce && solid && solid(to)) {
                // settle on the top it hit: lose most of the speed
                if (!solid(glm::vec3(to.x, p.p.y, to.z))) { to.y = p.p.y; p.v.y = -p.v.y * 0.25f; p.v.x *= 0.5f; p.v.z *= 0.5f; }
                else { to = p.p; p.v = glm::vec3(0.0f); }
            }
            p.p = to;
        }
        list.erase(std::remove_if(list.begin(), list.end(), [](const Particle& p) { return p.life <= 0.0f; }), list.end());
    }

auto fx::Particles::direction(glm::vec3 d, float spreadDeg) -> glm::vec3 {
        if (d == glm::vec3(0.0f) || spreadDeg >= 179.0f) {
            float z = randf(-1, 1), a = randf(0, 6.2831853f), r = std::sqrt(std::max(0.0f, 1.0f - z * z));
            return glm::vec3(r * std::cos(a), z, r * std::sin(a));
        }
        glm::vec3 side = std::fabs(d.y) < 0.9f ? glm::normalize(glm::cross(d, glm::vec3(0, 1, 0))) : glm::vec3(1, 0, 0);
        glm::vec3 up = glm::cross(side, d);
        float cosMax = std::cos(glm::radians(spreadDeg));
        float c = randf(cosMax, 1.0f), s = std::sqrt(std::max(0.0f, 1.0f - c * c)), a = randf(0, 6.2831853f);
        return glm::normalize(d * c + (side * std::cos(a) + up * std::sin(a)) * s);
    }
