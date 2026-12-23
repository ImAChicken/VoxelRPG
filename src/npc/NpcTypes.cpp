// NpcTypes.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "NpcTypes.h"

auto slotFromName(const std::string& n) -> Slot {
    if (n == "front") return Slot::Front;
    if (n == "front_left") return Slot::FrontLeft;
    if (n == "front_right") return Slot::FrontRight;
    if (n == "left") return Slot::Left;
    if (n == "right") return Slot::Right;
    if (n == "rear_left") return Slot::RearLeft;
    if (n == "rear_right") return Slot::RearRight;
    if (n == "rear_flank" || n == "rear") return Slot::RearFlank;
    return Slot::Ring;
}

auto LookPreset::make(uint32_t seed) const -> Appearance {
        Appearance a = creatorLook ? *creatorLook : random ? Appearance::random(seed) : Appearance();
        for (auto& [k, v] : keys) a.read(k, v);
        uint32_t r = seed * 2654435761u + 7u;
        for (auto& [k, list] : choices) {
            if (list.empty()) continue;
            r = r * 1664525u + 1013904223u;
            uint32_t pick = r >> 8;
            if (creatorLook) {                  // (many parts chosen: each well apart from the last. The rest keep the looks they've had)
                uint32_t h = seed * 2654435761u; for (char c : k) h = (h ^ (uint8_t)c) * 16777619u;
                h ^= h >> 16; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; pick = h ^ (h >> 16);
            }
            a.read(k, list[pick % list.size()]);
        }
        return a;
    }

auto NpcTypeRegistry::load(const char* typesPath, const char* presetsPath) -> bool {
        std::unordered_map<std::string, std::unique_ptr<NpcType>> t2;
        std::unordered_map<std::string, std::unique_ptr<LookPreset>> p2;
        try {
            FavoriteLooks creator;
            creator.path="data/avatars/looks.txt";
            creator.load();
            auto tbl = toml::parse_file(presetsPath);
            if (auto arr = tbl["preset"].as_array())
                for (auto& e : *arr) {
                    auto* t = e.as_table(); if (!t) continue;
                    auto p = std::make_unique<LookPreset>();
                    p->id = (*t)["id"].value_or(std::string());
                    if (auto name=(*t)["creator"].value<std::string>()) {
                        for (const auto& entry:creator.list)
                            if (entry.first==*name && entry.second.isAvatar()) {
                                p->creatorLook=std::make_unique<Appearance>(entry.second);
                                break;
                            }
                        if (!p->creatorLook) std::cerr<<"Unknown creator look: "<<*name<<" in "<<p->id<<'\n';
                    }
                    p->random = (*t)["random"].value_or(true);
                    p->textureSet = (*t)["texture_set"].value_or(std::string());
                    for (auto& [k, v] : *t) {
                        std::string key(k.str());
                        if (key.rfind("look_", 0) == 0) { if (auto s = v.value<std::string>()) p->keys.push_back({ key, *s }); }
                        else if (key.size() > 8 && key.compare(key.size() - 8, 8, "_choices") == 0) {
                            std::vector<std::string> list;
                            if (auto a = v.as_array()) for (auto& x : *a) if (auto s = x.value<std::string>()) list.push_back(*s);
                            p->choices.push_back({ "look_" + key.substr(0, key.size() - 8), list });
                        }
                    }
                    if (!p->id.empty()) p2[p->id] = std::move(p);
                }
        } catch (const toml::parse_error& e) {
            std::cerr << presetsPath << ": " << e.description() << "\n";
        }
        try {
            auto tbl = toml::parse_file(typesPath);
            auto pair = [](const toml::node_view<toml::node>& n, float& a, float& b) {
                if (auto arr = n.as_array(); arr && arr->size() == 2) {
                    a = (float)arr->get(0)->value_or(0.0); b = (float)arr->get(1)->value_or(0.0);
                }
            };
            if (auto arr = tbl["npc"].as_array())
                for (auto& e : *arr) {
                    auto* tp = e.as_table(); if (!tp) continue;
                    toml::table& t = *tp;
                    auto d = std::make_unique<NpcType>();
                    d->id = t["id"].value_or(std::string());
                    d->name = t["name"].value_or(d->id);
                    d->faction = t["faction"].value_or(std::string());
                    d->look = t["look"].value_or(std::string());
                    d->animSet = t["anim_set"].value_or(std::string());
                    d->weapon = t["weapon"].value_or(std::string());
                    d->offhand = t["offhand"].value_or(std::string());
                    if (auto* vt = t["voice"].as_table()) {
                        Voice& v = d->voice;
                        auto f = [&](const char* k, float& out) { if (auto x = (*vt)[k].value<double>()) out = (float)*x; };
                        f("pitch", v.pitch); f("range", v.range); f("size", v.size); f("speed", v.speed);
                        f("breath", v.breath); f("rough", v.rough); f("nasal", v.nasal); f("volume", v.volume);
                        std::string st = (*vt)["style"].value_or(std::string("soft"));
                        v.style = st == "chirpy" ? 1 : st == "grunty" ? 2 : 0;
                        v.clamp();
                        d->hasVoice = true;
                    }
                    d->voiceVary = (float)t["voice_vary"].value_or(0.08);
                    if (auto* bt = t["barks"].as_table())
                        for (auto&& [k, v] : *bt)
                            if (auto* a = v.as_array())
                                for (auto& x : *a) if (auto line = x.value<std::string>()) d->barks[std::string(k.str())].push_back(*line);
                    d->loot = t["loot"].value_or(std::string());
                    if (auto* pr = t["prize"].as_array())
                        for (auto& e : *pr)
                            if (auto* pt = e.as_table())
                                if (auto item = (*pt)["item"].value<std::string>()) 
                                    d->prize.push_back({ *item, std::max(1, (int)(*pt)["count"].value_or((int64_t)1)) });
                    if (auto* r = t["coins"].as_array(); r && r->size() == 2) {
                        d->coinsLeast = std::max(0, (int)(*r)[0].value_or((int64_t)0));
                        d->coinsMost = std::max(d->coinsLeast, (int)(*r)[1].value_or((int64_t)0));
                    }
                    d->trader = t["trader"].value_or(std::string());
                    if (auto* w = t["wear"].as_array())
                        for (auto& x : *w) if (auto v = x.value<std::string>()) d->wear.push_back(*v);
                    d->pack = std::clamp((int)t["pack"].value_or((int64_t)(d->loot.empty() ? 0 : 20)), 0, 50);
                    d->health = (float)t["health"].value_or(100.0);
                    d->climb = (float)t["climb"].value_or(1.0);
                    d->poise = (float)t["poise"].value_or(35.0);
                    d->armor = std::clamp((int)t["armor"].value_or((int64_t)0), 0, 4);
                    if (auto s = t["states"].as_array())
                        for (auto& x : *s) if (auto v = x.value<std::string>()) d->states.push_back(*v);
                    d->start = t["start"].value_or(std::string(d->has("patrol") ? "patrol" : "idle"));
                    d->wander = t["idle"].value_or(std::string("stand")) == "wander";
                    d->wanderRadius = (float)t["wander_radius"].value_or(16.0);
                    d->territoryRadius = (float)t["territory"]["radius"].value_or(0.0);
                    d->leash = (float)t["territory"]["leash"].value_or(0.0);
                    d->patrolPoints = (int)t["patrol_points"].value_or((int64_t)0);
                    d->sightRange = (float)t["sight"]["range"].value_or(60.0);
                    d->sightFov = (float)t["sight"]["fov"].value_or(140.0);
                    d->hearing = (float)t["hearing"].value_or(1.0);
                    pair(t["alert_time"], d->alertMin, d->alertMax);
                    d->cryRange = (float)t["battle_cry"]["range"].value_or(0.0);
                    d->cryCooldown = (float)t["battle_cry"]["cooldown"].value_or(20.0);
                    if (auto s = t["slots"].as_array())
                        for (auto& x : *s) if (auto v = x.value<std::string>()) d->slots.push_back(slotFromName(*v));
                    if (d->slots.empty()) d->slots = { Slot::Front, Slot::Left, Slot::Right, Slot::RearFlank, Slot::Ring };
                    d->aggression = (float)t["aggression"].value_or(0.7);
                    d->reaction   = (float)t["reaction"].value_or(0.3);
                    d->readChance = std::clamp((float)t["read_chance"].value_or(0.6), 0.0f, 1.0f);
                    d->turnSpeed  = std::max(30.0f, (float)t["turn_speed"].value_or(540.0));
                    d->style = t["style"].value_or(std::string("duelist"));
                    if (d->style == "pack")       { d->attackers = 2; d->gapMin = 0.3f; d->gapMax = 0.7f; d->engageDist = 9.0f; d->holdDist = 18.0f; }
                    else if (d->style == "horde") { d->attackers = 5; d->gapMin = 0.0f; d->gapMax = 0.0f; d->engageDist = 7.0f; d->holdDist = 10.0f; }
                    else if (d->style == "boss") {}
                    else if (d->style == "ranged") { d->attackers = 3; d->gapMin = 0.0f; d->gapMax = 0.0f; d->holdDist = 40.0f; }
                    else if (d->style == "caster") { d->attackers = 3; d->gapMin = 0.0f; d->gapMax = 0.0f; d->holdDist = 36.0f; }
                    else if (d->style == "hunt")  { d->hunt = true; d->attackers = 1; d->gapMin = 0.5f; d->gapMax = 1.2f; d->engageDist = 9.0f; d->holdDist = 24.0f; }
                    else d->style = "duelist";
                    pair(t["range"], d->rangeMin, d->rangeMax);
                    pair(t["draw"], d->drawMin, d->drawMax);
                    pair(t["shot_gap"], d->shotGapMin, d->shotGapMax);
                    if (auto* f = t["fight"].as_table()) {
                        NpcType::Fight& g = d->fightWith;
                        auto num = [&](const char* k, float& v) { v = (float)(*f)[k].value_or((double)v); };
                        num("reach", g.reach); num("heavy", g.heavy); num("hold", g.hold); num("combo_chance", g.comboChance); num("finish", g.finish);
                        num("roll", g.roll); num("guard", g.guard); num("slip", g.slip); num("rush", g.rush);
                        g.combo = std::clamp((int)(*f)["combo"].value_or((int64_t)g.combo), 0, 6);
                        pair((*f)["rush_from"], g.rushMin, g.rushMax);
                    }
                    d->leader = t["leader"].value_or(false);
                    d->sidearm = t["sidearm"].value_or(std::string());
                    d->boss = t["boss"].value_or(false);
                    d->phase = (float)t["phase"].value_or(0.5);
                    d->phaseThree=(float)t["phase_three"].value_or(0.0);
                    d->phaseThreeSpeed=(float)t["phase_three_speed"].value_or(1.0);
                    d->stamina=(float)t["stamina"].value_or(100.0);
                    d->openingRoar=(float)t["opening_roar"].value_or(0.0);
                    d->openingHeavy=t["opening_heavy"].value_or(false);
                    if (auto storm=t["storm_transition"].as_table()) {
                        d->stormStrike=(*storm)["strike"].value_or("");
                        d->stormRain=(*storm)["rain"].value_or("");
                        d->stormWindup=std::max(0.f,(float)(*storm)["windup"].value_or(1.0));
                        d->stormInterval=std::max(.1f,(float)(*storm)["interval"].value_or(.5));
                        d->stormCount=std::clamp((*storm)["count"].value_or(8),1,32);
                    }
                    d->phaseSpeed = (float)t["phase_speed"].value_or(1.25);
                    if (d->style == "boss") { d->attackers = 1; d->gapMin = 0.0f; d->gapMax = 0.0f; }
                    d->attackers = std::max(1, (int)t["attackers"].value_or((int64_t)d->attackers));
                    pair(t["attack_gap"], d->gapMin, d->gapMax);
                    d->engageDist = (float)t["engage_dist"].value_or((double)d->engageDist);
                    d->holdDist = (float)t["hold_dist"].value_or((double)d->holdDist);
                    d->huntOrbit = (float)t["hunt_orbit"].value_or((double)d->huntOrbit);
                    d->menuProtected = t["on_menu_attack"].value_or(std::string("interrupt")) == "protected";
                    d->healsAfter = (float)t["heals_after"].value_or(0.0);
                    d->tracks = t["tracks"].value_or(false);
                    d->xp = (float)t["xp"].value_or(-1.0);
                    if (auto* b = t["body"].as_table()) {
                        d->shape = (*b)["shape"].value_or(std::string("human"));
                        d->bodyHeight = (float)(*b)["height"].value_or(0.0);
                        d->bodyWidth = (float)(*b)["width"].value_or(0.0);
                        d->hitHeight = (float)(*b)["hit_height"].value_or(0.0);
                        d->accel = (float)(*b)["accel"].value_or(0.0);
                        d->bodyKg = (float)(*b)["mass"].value_or(0.0);
                        if (auto* c = (*b)["color"].as_array(); c && c->size() == 3)
                            d->color = { (float)c->get(0)->value_or(0.4), (float)c->get(1)->value_or(0.8), (float)c->get(2)->value_or(0.4) };
                        d->model = (*b)["model"].value_or(std::string());
                        if (auto* cl = (*b)["clips"].as_table()) {
                            MonsterClipNames& n = d->clips;
                            auto get = [&](const char* k, std::string& into) { if (auto v = (*cl)[k].value<std::string>()) into = *v; };
                            get("idle", n.idle); get("walk", n.walk); get("run", n.run); get("jump", n.jump);
                            get("attack", n.attack); get("attack2", n.attack2); get("hit", n.hit); get("death", n.death); get("cast", n.cast);
                            get("wary", n.wary);
                            if (auto* ca = (*cl)["calm"].as_array()) for (auto& x : *ca) if (auto v = x.value<std::string>()) n.calm.push_back(*v);
                            n.walkSpeed = (float)(*cl)["walk_speed"].value_or((double)n.walkSpeed);
                            n.runSpeed = (float)(*cl)["run_speed"].value_or((double)n.runSpeed);
                        }
                        if (auto* mo = (*b)["motion"].as_table()) {      // weight over its clips (character/MonsterMotion.h)
                            MonsterMotionDef& m = d->clips.motion;
                            m.on = true;
                            m.turn   = std::clamp((float)(*mo)["turn"].value_or((double)m.turn), 1.0f, 30.0f);
                            m.lean   = (float)(*mo)["lean"].value_or(1.0);
                            m.loose  = (float)(*mo)["loose"].value_or(1.0);
                            m.squash = (float)(*mo)["squash"].value_or(1.0);
                            m.flinch = (float)(*mo)["flinch"].value_or(1.0);
                            auto names = [&](const char* k, std::vector<std::string>& into) {
                                if (auto* a = (*mo)[k].as_array()) for (auto& x : *a) if (auto v = x.value<std::string>()) into.push_back(*v);
                            };
                            names("spine", m.spine); names("swing", m.swing); names("back", m.back);
                            m.four = (*mo)["four"].value_or(false);
                        }
                        if (auto r = (*b)["rune"].value<std::string>()) d->rune = runeIndex(*r);
                        if (auto* c = (*b)["rune_color"].as_array(); c && c->size() == 3)
                            d->runeColor = { (float)c->get(0)->value_or(1.0), (float)c->get(1)->value_or(0.5), (float)c->get(2)->value_or(0.2) };
                        auto v3 = [](auto n, glm::vec3& out) {
                            if (auto* a = n.as_array(); a && a->size() == 3)
                                out = { (float)a->get(0)->value_or(0.0), (float)a->get(1)->value_or(0.0), (float)a->get(2)->value_or(0.0) };
                        };
                        v3((*b)["rune_at"], d->runeAt);
                        v3((*b)["lights"], d->lights);
                        if (auto* ax = (*b)["rune_axes"].as_array(); ax && ax->size() == 2) {
                            glm::vec3 r = d->runeRight, u = d->runeUp;
                            if (auto* a = ax->get(0)->as_array(); a && a->size() == 3) r = { (float)a->get(0)->value_or(1.0), (float)a->get(1)->value_or(0.0), (float)a->get(2)->value_or(0.0) };
                            if (auto* a = ax->get(1)->as_array(); a && a->size() == 3) u = { (float)a->get(0)->value_or(0.0), (float)a->get(1)->value_or(0.0), (float)a->get(2)->value_or(-1.0) };
                            if (glm::length(r) > 1e-4f) d->runeRight = glm::normalize(r);
                            if (glm::length(u) > 1e-4f) d->runeUp = glm::normalize(u);
                        }
                        d->runeCell = std::max(0.001f, (float)(*b)["rune_cell"].value_or((double)d->runeCell));
                    }
                    if (auto* sp = t["spawn_pack"].as_table()) {
                        if (auto* sz = (*sp)["size"].as_array(); sz && sz->size() == 2) {
                            d->packMin = std::max(1, (int)(*sz)[0].value_or((int64_t)1));
                            d->packMax = std::clamp((int)(*sz)[1].value_or((int64_t)d->packMin), d->packMin, 12);
                        }
                        if (auto* pw = (*sp)["with"].as_table())
                            for (auto& [k, v] : *pw) d->packWith.push_back({ std::string(k.str()), std::clamp((int)v.value_or((int64_t)1), 0, 12) });
                        if (auto* pn = (*sp)["rest"].as_table())
                            for (auto& [k, v] : *pn) d->packNpcs.push_back({ std::string(k.str()), std::max(0.0f, (float)v.value_or(1.0)) });
                    }
                    if (auto* c = t["chain"].as_table()) {
                        ChainDef& k = d->chain;
                        auto num = [&](const char* key, float& v) { v = (float)(*c)[key].value_or((double)v); };
                        k.joints = std::clamp((int)(*c)["joints"].value_or((int64_t)26), 4, 48);
                        k.neck = std::clamp((int)(*c)["neck"].value_or((int64_t)k.neck), 2, k.joints - 2);
                        num("step", k.step); num("girth", k.girth); num("tail", k.tail); num("head_ahead", k.headAhead);
                        if (auto* a = (*c)["head"].as_array(); a && a->size() == 3)
                            k.head = { (float)a->get(0)->value_or(9.0), (float)a->get(1)->value_or(10.0), (float)a->get(2)->value_or(14.0) };
                        num("head_share", k.headShare); num("mouth_share", k.mouthShare); num("neck_share", k.neckShare);
                        num("body_share", k.bodyShare); num("tail_share", k.tailShare);
                        num("speed", k.speed); num("fast", k.fast); num("turn", k.turn); num("rise", k.rise); num("slither", k.slither);
                        num("bite", k.bite); num("slam", k.slam); num("sight", k.sight); num("keep", k.keep); num("forget", k.forget);
                        k.step = std::max(1.0f, k.step);
                        k.calm = (*c)["manner"].value_or(std::string()) == "calm"; k.land = (*c)["manner"].value_or(std::string()) == "viper"; num("tall", k.tall); k.swarm = (int)(*c)["swarm"].value_or((int64_t)0); k.ball = (int)(*c)["ball"].value_or((int64_t)0);
                        k.jet = (*c)["jet"].value_or(std::string()); k.wave = (*c)["wave"].value_or(std::string()); k.whirl = (*c)["whirl"].value_or(std::string());
                    }
                    if (auto* wt = t["wisp"].as_table()) {
                        WispDef& k = d->wisp; k.on = true;
                        k.echoes = std::clamp((int)(*wt)["echoes"].value_or((int64_t)k.echoes), 0, 8);
                        k.echoHealth = (float)(*wt)["echo_health"].value_or((double)k.echoHealth);
                        k.notice = (float)(*wt)["notice"].value_or((double)k.notice);
                        k.haunt = (float)(*wt)["haunt"].value_or((double)k.haunt);
                        k.ring = (float)(*wt)["ring"].value_or((double)k.ring);
                        if (auto* a = (*wt)["every"].as_array(); a && a->size() == 2) { k.every[0] = (float)(*a)[0].value_or(1.1); k.every[1] = std::max(k.every[0], (float)(*a)[1].value_or(2.0)); }
                    }
                    if (auto* h = t["hop"].as_table()) {
                        d->hops = true;
                        d->hopEvery = (float)(*h)["every"].value_or(0.45);
                        d->hopSpeed = (float)(*h)["speed"].value_or(18.0);
                        d->hopHeight = (float)(*h)["height"].value_or(3.0);
                        d->hopClimb = (float)(*h)["climb"].value_or(9.0);
                        d->lungeSpeed = (float)(*h)["lunge_speed"].value_or(15.0);
                        d->lungeHeight = (float)(*h)["lunge_height"].value_or(5.0);
                        // flat ground: up and down again at the lunge's speed (gravity 40)
                        d->lungeRange = d->lungeSpeed * 2.0f * std::sqrt(2.0f * d->lungeHeight / 40.0f);
                    }
                    if (auto* ca = t["casts"].as_array())
                        for (auto& e : *ca)
                            if (auto* ct = e.as_table()) {
                                NpcType::Cast c;
                                c.spell = (*ct)["spell"].value_or(std::string());
                                if (auto* r = (*ct)["range"].as_array(); r && r->size() == 2) {
                                    c.rangeMin = (float)(*r)[0].value_or(0.0); c.rangeMax = (float)(*r)[1].value_or(60.0);
                                }
                                c.every = (float)(*ct)["every"].value_or(4.0);
                                if (!c.spell.empty()) d->casts.push_back(c);
                            }
                    if (auto* rs = t["resist"].as_table())
                        for (auto& [k, v] : *rs) d->resist[(int)spell::elementFrom(std::string(k.str()))] = (float)v.value_or(0.0);
                    if (auto* f = t["fly"].as_table()) {
                        d->flies = true;
                        d->flySpeed = (float)(*f)["speed"].value_or(20.0);
                        d->flyFast = (float)(*f)["fast"].value_or(42.0);
                        d->hover = (float)(*f)["hover"].value_or(18.0);
                        if (auto* gp = (*f)["grapple_point"].as_array(); gp && gp->size() >= 3) {
                            d->grapplePoint = true;
                            d->grappleAt = glm::vec3((float)(*gp)[0].value_or(0.0), (float)(*gp)[1].value_or(0.0), (float)(*gp)[2].value_or(0.0));
                        }
                    }
                    if (auto* sw = t["swings"].as_array())
                        for (auto& e : *sw)
                            if (auto* st = e.as_table()) {
                                NpcType::Swing s;
                                s.clip = (*st)["clip"].value_or(std::string());
                                s.damage = (float)(*st)["damage"].value_or((double)s.damage);
                                s.poise = (float)(*st)["poise"].value_or((double)s.poise);
                                s.knock = (float)(*st)["knock"].value_or((double)s.knock);
                                s.reach = (float)(*st)["reach"].value_or((double)s.reach);
                                s.arc = (float)(*st)["arc"].value_or((double)s.arc);
                                s.hitAt = (float)(*st)["hit_at"].value_or((double)s.hitAt);
                                s.length = std::max(0.1f, (float)(*st)["length"].value_or((double)s.length));
                                s.speed = std::max(0.1f, (float)(*st)["speed"].value_or((double)s.speed));
                                s.weight = std::max(0.0f, (float)(*st)["weight"].value_or((double)s.weight));
                                s.knockdown = (*st)["knockdown"].value_or(false);
                                s.spell = (*st)["spell"].value_or(std::string());
                                if (s.hitAt < 0.0f) s.hits = false;
                                if (auto* r = (*st)["range"].as_array(); r && r->size() == 2) {
                                    s.rangeMin = (float)(*r)[0].value_or(0.0); s.rangeMax = (float)(*r)[1].value_or((double)s.reach);
                                }
                                if (auto* l = (*st)["leap"].as_table()) {
                                    s.leapAt = std::max(0.0f, (float)(*l)["at"].value_or(0.1));
                                    s.leapSpeed = (float)(*l)["speed"].value_or(30.0);
                                    s.leapLift = std::max(0.0f, (float)(*l)["lift"].value_or(0.0));
                                    s.leapAim = (*l)["aim"].value_or(s.leapSpeed > 0.0f);
                                    s.leapSlam = std::max(0.0f, (float)(*l)["slam"].value_or(0.0));
                                }
                                s.land = (*st)["land"].value_or(false);
                                s.track = (float)(*st)["track"].value_or((double)s.track);
                                s.ground = (*st)["ground"].value_or(std::string());
                                s.groundAt = (float)(*st)["ground_at"].value_or(0.0);
                                if (auto* e = (*st)["status"].as_table()) {
                                    s.status = spell::statusFrom((*e)["status"].value_or(std::string())); s.statusAmount = (float)(*e)["amount"].value_or(0.0); s.statusTime = (float)(*e)["time"].value_or(3.0);
                                }
                                s.least = (int)(*st)["least"].value_or((int64_t)0); s.most = (int)(*st)["most"].value_or((int64_t)999);
                                s.id = (*st)["id"].value_or(std::string());
                                s.next = (*st)["next"].value_or(std::string());
                                s.nextAt = (float)(*st)["next_at"].value_or((double)s.length);
                                s.nextChance = (float)(*st)["next_chance"].value_or(0.5);
                                s.below = (float)(*st)["below"].value_or(1.0);
                                s.every = (float)(*st)["every"].value_or(0.0);
                                s.opening = (*st)["opening"].value_or(false);
                                if (auto* ps = (*st)["poses"].as_array())
                                    for (auto& k : *ps)
                                        if (auto* ka = k.as_array(); ka && ka->size() >= 3)
                                            s.poses.push_back({ (float)(*ka)[0].value_or(0.0), (*ka)[1].value_or(std::string()), (float)(*ka)[2].value_or(0.0),
                                                                ka->size() > 3 ? (int)(*ka)[3].value_or((int64_t)0) : 0 });
                                d->swings.push_back(s);
                            }
                    if (auto* c = t["contact"].as_table()) {
                        d->contactDamage = (float)(*c)["damage"].value_or(0.0);
                        d->contactPoise = (float)(*c)["poise"].value_or(0.0);
                        d->contactKnock = (float)(*c)["knock"].value_or(0.0);
                        d->contactEvery = (float)(*c)["every"].value_or(0.8);
                    }
                    if (d->id.empty()) continue;
                    t2[d->id] = std::move(d);
                }
        } catch (const toml::parse_error& e) {
            std::cerr << typesPath << ": " << e.description() << "\n";
            return false;
        }
        for (auto& [k, v] : types) retired.push_back(std::move(v));
        types = std::move(t2);
        presets = std::move(p2);
        std::cout << "NPC types: " << types.size() << ", looks: " << presets.size() << "\n";
        return true;
    }
