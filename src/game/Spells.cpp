// Spells.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Spells.h"

auto spell::elementFrom(const std::string& s) -> Element {
    if (s == "fire") return Element::Fire;
    if (s == "frost") return Element::Frost;
    if (s == "shock") return Element::Shock;
    if (s == "arcane") return Element::Arcane;
    if (s == "wind") return Element::Wind;
    if (s == "nature") return Element::Nature;
    return Element::Physical;
}

auto spell::statusFrom(const std::string& s) -> Status {
    if (s == "burn") return Status::Burn;
    if (s == "slow") return Status::Slow;
    if (s == "freeze") return Status::Freeze;
    if (s == "poison") return Status::Poison;
    if (s == "silence") return Status::Silence;
    if (s == "haste") return Status::Haste;
    if (s == "regen") return Status::Regen;
    if (s == "vigor") return Status::Vigor;
    return Status::None;
}

auto spell::deliveryFrom(const std::string& s, bool& ok) -> Delivery {
    ok = true;
    if (s == "self") return Delivery::Self;
    if (s == "touch") return Delivery::Touch;
    if (s == "cone") return Delivery::Cone;
    if (s == "projectile") return Delivery::Projectile;
    if (s == "beam") return Delivery::Beam;
    if (s == "area") return Delivery::Area;
    if (s == "wall") return Delivery::Wall;
    if (s == "rune" || s == "trap") return Delivery::Rune;
    if (s == "summon") return Delivery::Summon;
    if (s == "ground") return Delivery::Ground;
    ok = false;
    return Delivery::Projectile;
}

auto spell::useFrom(const std::string& s, bool& ok) -> Use {
    ok = true;
    if (s == "tap") return Use::Tap;
    if (s == "cast") return Use::Cast;
    if (s == "charge") return Use::Charge;
    if (s == "channel") return Use::Channel;
    if (s == "toggle") return Use::Toggle;
    ok = false;
    return Use::Cast;
}

auto spell::Registry::load(const char* path) -> bool {
        std::vector<std::unique_ptr<Def>> defs;
        std::vector<std::unique_ptr<AttackDef>> atks;
        try {
            auto tbl = toml::parse_file(path);
            auto* arr = tbl["spell"].as_array();
            if (!arr) { std::cerr << path << ": no [[spell]] entries\n"; return false; }
            for (auto& node : *arr) {
                auto* t = node.as_table();
                if (!t) continue;
                auto d = std::make_unique<Def>();
                toml::table& v = *t;
                d->id = v["id"].value_or(std::string());
                if (d->id.empty()) continue;
                d->name = v["name"].value_or(d->id);
                d->school = v["school"].value_or(std::string("arcane"));
                bool ok = true;
                d->delivery = deliveryFrom(v["delivery"].value_or(std::string("projectile")), ok);
                if (!ok) std::cerr << path << ": " << d->id << ": unknown delivery\n";
                d->use = useFrom(v["use"].value_or(std::string("cast")), ok);
                if (!ok) std::cerr << path << ": " << d->id << ": unknown use\n";
                if (auto* w = v["when"].as_array()) {
                    d->when = 0;
                    for (auto& x : *w) {
                        std::string s = x.value_or(std::string());
                        if (s == "ground") d->when |= WHEN_GROUND;
                        else if (s == "air") d->when |= WHEN_AIR;
                        else if (s == "sprinting") d->when |= WHEN_SPRINT;
                        else if (s == "grappling") d->when |= WHEN_GRAPPLE;
                        else if (s == "rolling") d->when |= WHEN_ROLL;
                        else std::cerr << path << ": " << d->id << ": unknown when '" << s << "'\n";
                    }
                }
                d->hands = (int)v["hands"].value_or((int64_t)1);
                d->anim = v["anim"].value_or(std::string("push"));
                if (auto* tg = v["tags"].as_array()) for (auto& x : *tg) if (auto s = x.value<std::string>()) d->tags.push_back(*s);
                std::string tgt = v["targets"].value_or(std::string(d->delivery == Delivery::Self ? "self" : "enemies"));
                d->targets = tgt == "allies" ? Targets::Allies : tgt == "all" ? Targets::All : tgt == "self" ? Targets::Self : Targets::Enemies;
                if (auto* c = v["cost"].as_table()) {
                    // mana by default (Eddie, 2026-12-13: "Spells should [expend] mana by default"); an
                    // old cost.stamina alone is read as its mana
                    if ((*c)["mana"]) { d->mana = (float)(*c)["mana"].value_or((double)d->mana); d->stamina = (float)(*c)["stamina"].value_or(0.0); }
                    else d->mana = (float)(*c)["stamina"].value_or((double)d->mana);
                    d->cooldown = (float)(*c)["cooldown"].value_or(0.0);
                    d->drain = (float)(*c)["drain"].value_or(0.0);
                }
                d->castTime = (float)v["cast_time"].value_or(d->use == Use::Tap ? 0.08 : 0.35);
                d->recover = (float)v["recover"].value_or(d->use == Use::Tap ? 0.25 : 0.35);
                d->chargeTime = (float)v["charge_time"].value_or(1.0);
                d->chargePower = (float)v["charge_power"].value_or(2.0);
                auto f = [&](const char* k, float& into) { into = (float)v[k].value_or((double)into); };
                f("range", d->range); f("radius", d->radius); f("width", d->width); f("height", d->height);
                f("arc", d->arc); f("duration", d->duration); f("every", d->every); f("speed", d->speed);
                f("gravity", d->gravity); f("homing", d->homing); f("spread", d->spread); f("assist", d->assist);
                d->count = (int)v["count"].value_or((int64_t)1);
                d->bounces = (int)v["bounces"].value_or((int64_t)0);
                d->pierce = (int)v["pierce"].value_or((int64_t)0);
                d->atSelf = v["at"].value_or(std::string()) == "self";
                d->onHit = v["on_hit"].value_or(std::string());
                d->onExpire = v["on_expire"].value_or(std::string());
                d->summon = v["summon"].value_or(std::string());
                d->ground = v["ground"].value_or(std::string());
                if (d->delivery == Delivery::Ground && d->ground.empty()) std::cerr << path << ": " << d->id << ": delivery ground without a ground effect\n";
                d->nextLight = v["next_light"].value_or(std::string());
                d->nextHeavy = v["next_heavy"].value_or(std::string());
                d->comboFrom = (float)v["combo_from"].value_or(-1.0);
                d->place = v["place"].value_or(std::string());
                if (auto* ef = v["effects"].as_array())
                    for (auto& e : *ef) {
                        auto* et = e.as_table();
                        if (!et) continue;
                        Effect x;
                        std::string k = (*et)["kind"].value_or(std::string("damage"));
                        if (k == "damage") x.kind = EffectKind::Damage;
                        else if (k == "push") x.kind = EffectKind::Push;
                        else if (k == "pull") { x.kind = EffectKind::Push; }
                        else if (k == "poise") x.kind = EffectKind::Poise;
                        else if (k == "status") x.kind = EffectKind::Status;
                        else if (k == "heal") x.kind = EffectKind::Heal;
                        else if (k == "ward") x.kind = EffectKind::Ward;
                        else if (k == "place") x.kind = EffectKind::Place;
                        else if (k == "blink") x.kind = EffectKind::Blink;
                        else if (k == "light") x.kind = EffectKind::Light;
                        else { std::cerr << path << ": " << d->id << ": unknown effect '" << k << "'\n"; continue; }
                        x.amount = (float)(*et)["amount"].value_or(0.0);
                        if (k == "pull") x.amount = -std::fabs(x.amount);
                        x.time = (float)(*et)["time"].value_or(0.0);
                        x.lift = (float)(*et)["lift"].value_or(0.2);
                        x.falloff = (float)(*et)["falloff"].value_or(1.0);
                        x.knockdown = (*et)["knockdown"].value_or(false);
                        x.element = elementFrom((*et)["type"].value_or(d->school));
                        if (x.kind == EffectKind::Status) {
                            x.status = statusFrom((*et)["status"].value_or(std::string()));
                            if (x.status == Status::None) std::cerr << path << ": " << d->id << ": unknown status\n";
                        }
                        x.place = (*et)["structure"].value_or(std::string());
                        d->effects.push_back(x);
                    }
                // the look: by school unless named
                std::string sc = d->school;
                if (auto* lk = v["look"].as_table()) {
                    if (auto* c = (*lk)["color"].as_array(); c && c->size() >= 3)
                        d->look.color = glm::vec3((float)(*c)[0].value_or(1.0), (float)(*c)[1].value_or(1.0), (float)(*c)[2].value_or(1.0));
                    d->look.cast = (*lk)["cast"].value_or(std::string());
                    d->look.trail = (*lk)["trail"].value_or(std::string());
                    d->look.hit = (*lk)["hit"].value_or(std::string());
                    d->look.tick = (*lk)["tick"].value_or(std::string());
                    d->look.light = (float)(*lk)["light"].value_or(0.0);
                }
                if (d->look.cast.empty()) d->look.cast = "spell_" + sc + "_cast";
                if (d->look.trail.empty()) d->look.trail = "spell_" + sc + "_trail";
                if (d->look.hit.empty()) d->look.hit = "spell_" + sc + "_hit";
                if (d->look.tick.empty()) d->look.tick = "spell_" + sc + "_tick";
                // its cast: an attack like any other
                auto a = std::make_unique<AttackDef>();
                a->id = "spell:" + d->id;
                a->pose = "cast_" + d->anim;
                a->spell = d->id;
                a->effect = "spell";
                a->blade = false;
                a->damage = 0.0f; a->poise = 0.0f; a->reach = 0.0f; a->knock = 0.0f;
                a->stamina = d->stamina;
                a->activeStart = d->castTime;
                a->activeEnd = d->castTime + 0.05f;
                a->duration = d->castTime + 0.05f + d->recover;
                a->cancelFrom = d->castTime + 0.05f + d->recover * 0.4f;
                a->track = 540.0f;
                a->cooldown = d->cooldown;
                a->when = d->when;
                if (d->use == Use::Charge) {
                    a->chargeAt = d->castTime * 0.9f;
                    a->chargeTime = d->chargeTime;
                    a->chargeDamage = d->chargePower;
                    a->chargePoise = d->chargePower;
                }
                if (d->use == Use::Channel) {
                    a->channel = true;
                    a->channelMax = d->duration > 0.0f ? d->duration : 6.0f;
                }
                // follow-ups: attacks of the movesets (loaded first: gMovesets)
                if (d->comboFrom >= 0.0f) {
                    a->comboFrom = d->comboFrom;
                    a->nextLightId = d->nextLight;
                    a->nextHeavyId = d->nextHeavy;
                    a->nextLight = d->nextLight.empty() ? nullptr : gMovesets.attack(d->nextLight);
                    a->nextHeavy = d->nextHeavy.empty() ? nullptr : gMovesets.attack(d->nextHeavy);
                    if ((!d->nextLight.empty() && !a->nextLight) || (!d->nextHeavy.empty() && !a->nextHeavy))
                        std::cerr << path << ": " << d->id << ": a follow-up isn't an attack in movesets.toml\n";
                }
                d->attack = a.get();
                atks.push_back(std::move(a));
                defs.push_back(std::move(d));
            }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        // the old ones are kept (a body may be mid-cast with one)
        for (auto& d : list) retiredDefs.push_back(std::move(d));
        for (auto& a : attacks) retiredAtks.push_back(std::move(a));
        list = std::move(defs);
        attacks = std::move(atks);
        byId.clear();
        for (size_t i = 0; i < list.size(); i++) { list[i]->index = (int)i; byId[list[i]->id] = list[i].get(); }
        std::cout << "Spells: " << list.size() << " from " << path << "\n";
        return true;
    }
