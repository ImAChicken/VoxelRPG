// Fishing.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Fishing.h"

auto fishing::Catch::fits(const Spot& s) const -> bool {
        if (time == "day" && s.night) return false;
        if (time == "night" && !s.night) return false;
        if (one && std::find(s.out.begin(), s.out.end(), npc) != s.out.end()) return false;
        if (!tags.empty()) {                                        // only at a spot with its tag
            bool any = false;
            for (const std::string& t : tags) any = any || s.tagged(t);
            if (!any) return false;
        }
        if (!tiers.empty() && std::find(tiers.begin(), tiers.end(), s.tier) == tiers.end()) return false;
        if (!lakes.empty() && std::find(lakes.begin(), lakes.end(), s.lake) == lakes.end()) return false;
        if (lakes.empty() && !s.lake.empty() && !junk && !chest && npc.empty()) return false;   // (a lake with its own fish: only those)
        if (!biomes.empty()) {
            bool any = false;
            for (const std::string& b : biomes) any = any || b == s.biome || b == s.group;
            if (!any) return false;
        }
        for (const std::string& w : water) if (w == "any" || w == s.water) return true;
        return false;
    }

auto fishing::Table::load(const char* path) -> bool {
        try {
            auto tbl = toml::parse_file(path);
            Fight d;
            if (auto* r = tbl["reel"].as_table()) d = fightFrom(*r, d);
            if (auto* b = tbl["bite"].as_table()) {
                if (auto* w = (*b)["wait"].as_array(); w && w->size() == 2) {
                    waitLo = (float)(*w)[0].value_or(4.0); waitHi = (float)(*w)[1].value_or(14.0);
                }
                window = (float)(*b)["window"].value_or((double)window);
                nibbles = (int)(*b)["nibbles"].value_or((int64_t)nibbles);
            }
            std::vector<Catch> out;
            for (const char* key : { "fish", "junk", "chest", "monster" }) {
                auto* arr = tbl[key].as_array();
                if (!arr) continue;
                for (auto& node : *arr) {
                    auto* t = node.as_table();
                    if (!t) continue;
                    Catch c;
                    c.junk = std::string(key) == "junk";
                    c.chest = std::string(key) == "chest";
                    c.item = (*t)["item"].value_or(std::string(c.chest ? "chest" : ""));
                    if (std::string(key) == "monster") c.npc = (*t)["npc"].value_or(std::string());
                    if (c.item.empty() && c.npc.empty()) continue;
                    c.name = (*t)["name"].value_or(std::string());
                    c.straight = !(*t)["reel"].value_or(true);
                    c.one = (*t)["one"].value_or(false);
                    c.family = (*t)["family"].value_or(std::string());
                    c.loot = (*t)["loot"].value_or(std::string());
                    if (auto* b = (*t)["biomes"].as_array()) for (auto& x : *b) c.biomes.push_back(x.value_or(std::string()));
                    if (auto* g = (*t)["tags"].as_array()) for (auto& x : *g) c.tags.push_back(x.value_or(std::string()));
                    if (auto* g = (*t)["tiers"].as_array()) for (auto& x : *g) c.tiers.push_back((int)x.value_or(0));
                    if (auto* g = (*t)["lakes"].as_array()) for (auto& x : *g) c.lakes.push_back(x.value_or(std::string()));
                    if (auto* w = (*t)["water"].as_array())
                        for (auto& x : *w) c.water.push_back(x.value_or(std::string()));
                    if (c.water.empty()) c.water.push_back("any");
                    c.time = (*t)["time"].value_or(std::string("any"));
                    c.weight = std::max(0.0f, (float)(*t)["weight"].value_or(1.0));
                    c.rarity = (*t)["rarity"].value_or(std::string("common"));
                    if (auto* s = (*t)["size"].as_array(); s && s->size() == 2) {
                        c.sizeLo = (float)(*s)[0].value_or(0.0); c.sizeHi = (float)(*s)[1].value_or(0.0);
                    }
                    c.fight = fightFrom(*t, d);
                    out.push_back(std::move(c));
                }
            }
            defaults = d;
            all = std::move(out);
            return true;
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
    }

auto fishing::Table::pick(const Spot& s, std::mt19937& rng, const float* scale) const -> const Catch* {
        std::vector<const Catch*> fit = fitting(s);
        auto w = [&](const Catch* c) { return c->weight * (scale ? scale[rarityIndex(*c)] : 1.0f); };
        float total = 0.0f;
        for (const Catch* c : fit) total += w(c);
        if (total <= 0.0f) return nullptr;
        float r = std::uniform_real_distribution<float>(0.0f, total)(rng);
        for (const Catch* c : fit) if ((r -= w(c)) <= 0.0f) return c;
        return fit.back();
    }

auto fishing::Table::fitting(const Spot& s) const -> std::vector<const Catch*> {
        std::vector<const Catch*> out, tagged;
        for (const Catch& c : all) {
            if (!c.fits(s)) continue;
            out.push_back(&c);
            if (!c.tags.empty()) tagged.push_back(&c);
        }
        return tagged.empty() ? out : tagged;
    }

auto fishing::Table::fightFrom(const toml::table& t, Fight f) -> Fight {
        f.speed = (float)t["speed"].value_or((double)f.speed);
        f.dart  = std::clamp((float)t["dart"].value_or((double)f.dart), 0.0f, 1.0f);
        f.pause = std::clamp((float)t["pause"].value_or((double)f.pause), 0.0f, 1.0f);
        f.arc   = std::clamp((float)t["arc"].value_or((double)f.arc), 15.0f, 180.0f);
        f.fill  = std::max(0.01f, (float)t["fill"].value_or((double)f.fill));
        f.drain = std::max(0.0f, (float)t["drain"].value_or((double)f.drain));
        f.pull  = std::clamp((float)t["pull"].value_or((double)f.pull), 0.0f, 1.0f);
        return f;
    }

auto fishing::Reel::update(float dt, glm::vec2 stick, bool hold, std::mt19937& rng) -> void {
        if (result != 0) return;
        dt = std::clamp(dt, 0.0f, 0.05f);
        if (chest) { updateChest(dt, stick, hold); return; }
        auto uni = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        reeling = hold;
        if (glm::length(stick) > 0.35f) target = std::atan2(stick.y, stick.x);
        // the relaxed setting leans the arc toward the fish
        if (relaxed) target += wrap(fishAngle() - target) * std::min(1.0f, dt * 1.2f);
        // the fish drags the arc about (pull)
        pullNext -= dt;
        if (pullNext <= 0.0f) { pullNext = uni(1.2f, 2.8f); pullDir = uni(-1.0f, 1.0f); }
        if (eighths) {
            arcA = std::round(target / (3.14159265f / 4.0f)) * (3.14159265f / 4.0f);
            arcV = 0.0f;
        } else {
            const float k = 1.0f - INERTIA;
            const float stiff = 8.0f + k * 60.0f, damp = 2.0f * std::sqrt(stiff) * 0.9f;
            float d = wrap(target - arcA);
            arcV += (d * stiff - arcV * damp + pullDir * f.pull * 6.0f) * dt;
            arcA = wrap(arcA + arcV * dt);
        }
        // the fish: swims, turns, darts, pauses; tires as the bar fills
        const float tired = 1.0f - 0.35f * bar;
        if (pauseLeft > 0.0f) pauseLeft -= dt;
        else {
            next -= dt;
            if (next <= 0.0f) {
                next = uni(0.4f, 1.3f);
                turn = uni(-1.5f, 1.5f);
                if (uni(0.0f, 1.0f) < f.dart * (1.0f - 0.5f * bar)) {
                    dartLeft = 0.35f;
                    dir += (uni(0.0f, 1.0f) < 0.5f ? 1.0f : -1.0f) * uni(1.2f, 2.7f);
                } else if (uni(0.0f, 1.0f) < f.pause) pauseLeft = uni(0.4f, 1.0f);
            }
            const float sp = f.speed * tired * (dartLeft > 0.0f ? 2.6f : 1.0f);
            dartLeft = std::max(0.0f, dartLeft - dt);
            dir += turn * dt;
            fish += glm::vec2(std::cos(dir), std::sin(dir)) * sp * dt;
            float r = glm::length(fish);
            if (r > EDGE) {
                fish *= EDGE / r;
                dir = std::atan2(-fish.y, -fish.x) + uni(-0.5f, 0.5f);
            }
        }
        // the catch bar
        inArc = std::fabs(wrap(fishAngle() - arcA)) <= arcHalf() || glm::length(fish) < 0.1f;
        const float fill = f.fill * sizeSlow * (relaxed ? 1.4f : 1.0f);
        if (hold) bar += (inArc ? fill : -f.drain) * dt;
        else if (!relaxed) bar -= IDLE_DRAIN * dt;
        bar = std::clamp(bar, 0.0f, 1.0f);
        if (bar >= 1.0f) result = 1;
        else if (bar <= 0.0f) result = -1;
    }

auto fishing::Reel::updateChest(float dt, glm::vec2 stick, bool hold) -> void {
        reeling = hold;
        if (glm::length(stick) > 0.35f) target = std::atan2(stick.y, stick.x);
        if (relaxed) target += wrap(fishAngle() - target) * std::min(1.0f, dt * 1.2f);
        if (eighths) { arcA = std::round(target / (3.14159265f / 4.0f)) * (3.14159265f / 4.0f); arcV = 0.0f; }
        else {
            const float k = 1.0f - INERTIA;
            const float stiff = 8.0f + k * 60.0f, damp = 2.0f * std::sqrt(stiff) * 0.9f;
            arcV += (wrap(target - arcA) * stiff - arcV * damp) * dt;
            arcA = wrap(arcA + arcV * dt);
        }
        inArc = std::fabs(wrap(fishAngle() - arcA)) <= arcHalf() || glm::length(fish) < 0.1f;
        const float fill = f.fill * (relaxed ? 1.4f : 1.0f);
        if (hold && inArc) bar += fill * dt;
        else if (!hold && !relaxed) bar -= CHEST_SETTLE * dt;      // it settles back
        bar = std::clamp(bar, 0.0f, 1.0f);
        const float pulled = std::max(0.0f, (bar - CHEST_START) / (1.0f - CHEST_START));
        fish = chestFrom * (1.0f - 0.92f * pulled);                 // dragged in toward the middle (where it lay: at the start)
        if (bar >= 1.0f) result = 1;
        else if (bar <= 0.0f) result = -1;
    }

auto fishing::Rod::update(float dt, bool press, bool hold, glm::vec3 from, glm::vec3 look, glm::vec2 stick,
                 const World& w, bool relaxed, bool eighths) -> Event {
        t += dt;
        auto uni = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        switch (phase) {
        case Phase::Idle:
            if (press) { phase = Phase::Winding; wind = 0.0f; t = 0.0f; }
            return Event::None;
        case Phase::Winding:
            wind = std::min(1.0f, wind + dt / WIND_TIME);
            if (!hold) {
                glm::vec3 d = glm::normalize(glm::vec3(look.x, std::max(look.y, -0.2f) + 0.55f, look.z));
                bobber = from;
                vel = d * glm::mix(SPEED_LO, SPEED_HI, wind);
                phase = Phase::Flying; t = 0.0f;
                return Event::Cast;
            }
            return Event::None;
        case Phase::Flying: {
            // small steps, so it can't pass through a block
            const int steps = std::max(1, (int)std::ceil(glm::length(vel) * dt / 0.5f));
            const float h = dt / (float)steps;
            for (int i = 0; i < steps; i++) {
                vel.y -= GRAVITY * h;
                glm::vec3 nxt = bobber + vel * h;
                glm::ivec3 c = glm::ivec3(glm::floor(nxt));
                if (w.water && w.water(c)) {
                    // float on top of the water there
                    glm::ivec3 top = c;
                    for (int k = 0; k < 64 && w.water(top + glm::ivec3(0, 1, 0)); k++) top.y++;
                    surface = (float)top.y + 1.0f;
                    bobber = glm::vec3(nxt.x, surface, nxt.z);
                    vel = glm::vec3(0.0f);
                    if (w.spot) spot = w.spot(bobber);
                    else { spot = Spot(); spot.water = w.kind ? w.kind(bobber) : std::string("lake"); }
                    spot.night = w.night;
                    kind = spot.water;
                    startWaiting(w);
                    return hooked == nullptr && !anythingHere(w) ? Event::NothingHere : Event::Land;
                }
                if (w.solid && w.solid(c)) { phase = Phase::Done; caught = false; hooked = nullptr; t = DONE_TIME - 0.5f; return Event::Clunk; }
                bobber = nxt;
            }
            if (t > 3.0f) { phase = Phase::Done; caught = false; hooked = nullptr; t = DONE_TIME - 0.5f; return Event::Clunk; }
            return Event::None;
        }
        case Phase::Waiting: {
            bobber.y = surface + 0.1f + 0.12f * std::sin(t * 2.4f);
            dip = std::max(0.0f, dip - dt * 3.0f);
            if (glm::length(bobber - from) > MAX_LINE) { phase = Phase::Idle; return Event::ReeledIn; }
            if (press) { phase = Phase::Idle; return Event::ReeledIn; }
            if (nibblesLeft > 0 && t >= nibbleAt) {
                nibblesLeft--;
                nibbleAt = t + uni(0.8f, 2.5f);
                dip = 0.35f;
                return Event::Nibble;
            }
            if (t >= biteAt) {
                spot.night = w.night;
                const Catch* c = gFish.pick(spot, rng, rareScale);
                if (!c) { biteAt = t + 1e9f; return Event::None; }      // (nothing lives here)
                hooked = c;
                phase = Phase::Bite; t = 0.0f; dip = 1.0f;
                return Event::Bite;
            }
            return Event::None;
        }
        case Phase::Bite:
            bobber.y = surface - 0.5f;
            if (press || (relaxed && t > 0.35f)) return hook(relaxed, eighths);   // (relaxed: it hooks itself, a beat after the dip)
            if (t > gFish.window) {
                // it got off: wait for another
                hooked = nullptr;
                startWaiting(w);
                return Event::Missed;
            }
            return Event::None;
        case Phase::Reeling:
            reel.update(dt, stick, hold, rng);
            bobber.y = surface - 0.3f + 0.2f * std::sin(t * 9.0f);
            if (reel.result != 0) {
                caught = reel.result > 0;
                phase = Phase::Done; t = 0.0f;
                return caught ? Event::Caught : Event::Escaped;
            }
            return Event::None;
        case Phase::Done:
            if (t > DONE_TIME) { phase = Phase::Idle; hooked = nullptr; }
            return Event::None;
        }
        return Event::None;
    }

auto fishing::Rod::startWaiting(const World& w) -> void {
        (void)w;
        auto uni = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        phase = Phase::Waiting; t = 0.0f; dip = 0.0f;
        biteAt = uni(gFish.waitLo, std::max(gFish.waitLo, gFish.waitHi)) * std::clamp(waitScale, 0.05f, 1.0f);
        nibblesLeft = std::uniform_int_distribution<int>(0, std::max(0, gFish.nibbles))(rng);
        nibbleAt = uni(1.0f, std::max(1.5f, biteAt - 0.8f));
    }

auto fishing::Rod::hook(bool relaxed, bool eighths) -> Event {
        if (!hooked) { phase = Phase::Idle; return Event::None; }
        size = std::uniform_real_distribution<float>(hooked->sizeLo, std::max(hooked->sizeLo, hooked->sizeHi))(rng);
        if (hooked->junk || hooked->straight) { phase = Phase::Done; caught = true; t = 0.0f; return Event::Junk; }
        reel = Reel();
        reel.f = hooked->fight;
        reel.relaxed = relaxed;
        reel.eighths = eighths;
        // the bigger of its kind, the slower the bar fills (down to ×0.7)
        float span = hooked->sizeHi - hooked->sizeLo;
        reel.sizeSlow = span > 0.0f ? 1.0f - 0.3f * (size - hooked->sizeLo) / span : 1.0f;
        reel.dir = std::uniform_real_distribution<float>(-3.14159f, 3.14159f)(rng);
        if (hooked->chest) {
            // it lies out on the bottom somewhere; it starts nearly let go
            reel.chest = true;
            const float a = reel.dir, r = std::uniform_real_distribution<float>(0.55f, 0.78f)(rng);
            reel.chestFrom = glm::vec2(std::cos(a), std::sin(a)) * r;
            reel.fish = reel.chestFrom;
            reel.bar = Reel::CHEST_START;
            reel.arcA = reel.target = a + 3.14159f;                 // (the arc starts across from it)
        }
        phase = Phase::Reeling; t = 0.0f;
        return Event::Hooked;
    }
