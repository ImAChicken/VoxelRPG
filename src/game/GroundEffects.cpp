// Ground effects' loader (game/GroundEffects.h): data/registry/ground_effects.toml
#include "GroundEffects.h"
#include "Spells.h"
#include <toml++/toml.hpp>
#include <iostream>

namespace ground {

const char* shapeName(Shape s) {
    switch (s) { case Shape::Circle: return "circle"; case Shape::Ring: return "ring"; case Shape::Strip: return "strip"; default: return "arc"; }
}
const char* triggerName(Trigger t) {
    switch (t) { case Trigger::Front: return "front"; case Trigger::Enter: return "enter"; case Trigger::Every: return "every"; default: return "once"; }
}

bool Registry::load(const char* path) {
    std::vector<Def> out;
    try {
        toml::table t = toml::parse_file(path);
        if (const toml::array* arr = t["effect"].as_array())
            for (const toml::node& n : *arr) {
                const toml::table* e = n.as_table();
                if (!e) continue;
                const toml::table& v = *e;
                Def d;
                d.id = v["id"].value_or(std::string());
                if (d.id.empty()) { std::cerr << path << ": a ground effect without an id\n"; continue; }
                const std::string sh = v["shape"].value_or(std::string("ring"));
                d.shape = sh == "circle" ? Shape::Circle : sh == "strip" ? Shape::Strip : sh == "arc" ? Shape::Arc : Shape::Ring;
                if (const toml::table* g = v["grow"].as_table()) {
                    d.growFrom = (float)(*g)["from"].value_or((double)d.growFrom);
                    d.growTo = (float)(*g)["to"].value_or((double)d.growTo);
                    d.growSpeed = (float)(*g)["speed"].value_or((double)d.growSpeed);
                }
                d.arc = (float)v["arc"].value_or((double)d.arc);
                const std::string tr = v["trigger"].value_or(std::string("front"));
                d.trigger = tr == "enter" ? Trigger::Enter : tr == "every" ? Trigger::Every : tr == "once" ? Trigger::Once : Trigger::Front;
                const std::string to = v["touches"].value_or(std::string("enemies"));
                d.touches = to == "allies" ? Touches::Allies : to == "all" ? Touches::All : to == "none" ? Touches::None : Touches::Enemies;
                d.groundOnly = v["ground_only"].value_or(true);
                d.frontWidth = (float)v["front_width"].value_or((double)d.frontWidth);
                d.water = v["water"].value_or(false);
                d.pull = (float)v["pull"].value_or(0.0); d.core = (float)v["core"].value_or(0.0);
                d.radius = (float)v["radius"].value_or((double)d.radius);
                d.width = (float)v["width"].value_or((double)d.width);
                d.every = std::max(0.05f, (float)v["every"].value_or((double)d.every));
                d.telegraph = std::max(0.0f, (float)v["telegraph"].value_or(0.0));
                d.unavoidable = v["unavoidable"].value_or(false);
                d.reachHeight = (float)v["reach_height"].value_or((double)d.reachHeight);
                if (const toml::table* f = v["effects"].as_table()) {
                    d.damage = (float)(*f)["damage"].value_or(0.0);
                    d.poise = (float)(*f)["poise"].value_or(0.0);
                    d.knock = (float)(*f)["knock"].value_or(0.0);
                    const React r = reactFromName((*f)["react"].value_or(std::string()));
                    if (r != React::None) d.react = r;
                }
                if (const toml::table* en = v["ends"].as_table()) {
                    d.endsGrown = (*en)["grown"].value_or(false);
                    d.endsSeconds = (float)(*en)["seconds"].value_or(0.0);
                    d.endsTriggers = (int)(*en)["triggers"].value_or((int64_t)0);
                }
                d.persistent = v["persistent"].value_or(false);
                if (const toml::table* em = v["emit"].as_table()) {
                    d.emitSummon = (*em)["summon"].value_or(std::string());
                    d.emitCount = std::max(0, (int)(*em)["count"].value_or((int64_t)1));
                    d.emitPerPip = std::max(0, (int)(*em)["per_pip"].value_or((int64_t)0));
                    d.emitLife = (float)(*em)["life"].value_or(30.0);
                    d.emitSpread = (float)(*em)["spread"].value_or(6.0);
                    if (d.emitSummon.empty()) std::cerr << path << ": ground effect " << d.id << ": emit without a summon (only summons are built)\n";
                }
                if (const toml::table* l = v["look"].as_table()) {
                    d.particles = (*l)["particles"].value_or(std::string());
                    d.shake = (float)(*l)["shake"].value_or(0.0);
                    d.shakeReach = (float)(*l)["shake_reach"].value_or((double)d.shakeReach);
                    if (const toml::array* c = (*l)["color"].as_array(); c && c->size() >= 3)
                        d.color = glm::vec3((float)(*c)[0].value_or(1.0), (float)(*c)[1].value_or(1.0), (float)(*c)[2].value_or(1.0));
                    d.mark = (*l)["mark"].value_or(false);
                    d.bolt = (*l)["bolt"].value_or(false);
                    d.pillar = (*l)["pillar"].value_or(false);
                    d.actParticles = (*l)["act"].value_or(std::string());
                }
                // (built: rings acting on their front, circles acting once, circles and strips acting every so
                // often or on the first to enter; the rest is read, and waits)
                std::string missing;
                const bool ringFront = d.shape == Shape::Ring && d.trigger == Trigger::Front;
                const bool circleOnce = d.shape == Shape::Circle && d.trigger == Trigger::Once;
                const bool zone = (d.shape == Shape::Circle || d.shape == Shape::Strip) &&
                                  (d.trigger == Trigger::Every || d.trigger == Trigger::Enter || d.trigger == Trigger::Once);
                if (!ringFront && !circleOnce && !zone) missing = std::string("shape ") + shapeName(d.shape) + " with trigger " + triggerName(d.trigger);
                else if (!d.emitSummon.empty() && !circleOnce) missing = "emit on anything but a circle acting once";
                else if (d.persistent) missing = "persistent";
                if (!missing.empty()) {
                    d.built = false;
                    std::cerr << path << ": ground effect " << d.id << ": " << missing << " isn't built yet (docs/engine/ground-effects.md)\n";
                }
                if (d.trigger == Trigger::Once && d.endsTriggers <= 0) d.endsTriggers = 1;   // (once: it's done when it has acted)
                if (d.shape == Shape::Circle || d.shape == Shape::Strip) d.endsGrown = false;
                if (!d.endsGrown && d.endsSeconds <= 0.0f && d.endsTriggers <= 0) {
                    d.endsGrown = true;
                    std::cerr << path << ": ground effect " << d.id << ": nothing ends it; it ends when grown\n";
                }
                out.push_back(d);
            }
    } catch (const toml::parse_error& e) {
        std::cerr << path << ": " << e.description() << "\n";
        return false;
    }
    // every spell delivered as an area, a wall (with effects) or a rune: its zone (sim/SpellSystem.cpp deliver)
    int zones = 0;
    for (const auto& sp : gSpells.all()) {
        const spell::Def& s = *sp;
        const bool area = s.delivery == spell::Delivery::Area, wall = s.delivery == spell::Delivery::Wall && !s.effects.empty(),
                   rune = s.delivery == spell::Delivery::Rune;
        if (!area && !wall && !rune) continue;
        Def d;
        d.id = spellId(s.id);
        d.spell = s.id;
        d.color = s.look.color;
        d.groundOnly = false;
        d.endsGrown = false;
        d.every = std::max(s.every, 0.05f);
        if (rune) {                                   // armed after a moment; the first over it sets it off
            d.shape = Shape::Circle; d.trigger = Trigger::Enter; d.radius = s.radius;
            d.telegraph = RUNE_ARM; d.endsTriggers = 1; d.endsSeconds = s.duration > 0.0f ? s.duration : 60.0f;
            d.reachHeight = 4.0f;
        } else if (wall) {                            // a strip across the way, everyone in it each `every`
            d.shape = Shape::Strip; d.trigger = Trigger::Every; d.width = s.width; d.radius = 2.0f;
            d.endsSeconds = std::max(s.duration, 0.05f); d.reachHeight = s.height + 2.0f;
        } else {                                      // a circle: every `every` for its duration (0: once)
            d.shape = Shape::Circle; d.radius = s.radius; d.reachHeight = std::max(s.radius, 8.0f);
            if (s.duration > 0.0f) { d.trigger = Trigger::Every; d.endsSeconds = s.duration; }
            else { d.trigger = Trigger::Once; d.endsTriggers = 1; }
        }
        out.push_back(d);
        zones++;
    }
    list = std::move(out);
    byId.clear();
    for (size_t i = 0; i < list.size(); i++) byId[list[i].id] = i;
    std::cout << "Ground effects: " << list.size() - zones << " from " << path << ", " << zones << " spells' zones\n";
    return true;
}

} // namespace ground
