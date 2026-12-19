// Combat.h's function bodies (moved out of the header by tools/outline_header.py: compiled once, here,
// rather than in everything that includes it). Declarations and the small inline ones are in the header.
#include "Combat.h"

auto Moveset::get(AttackKind k, int chain) const -> const AttackDef* {
        switch (k) {
        case AttackKind::Light: return light.empty() ? nullptr : light[(size_t)chain % light.size()];
        case AttackKind::Heavy: return heavy;
        case AttackKind::AirLight: return airLight;
        case AttackKind::AirHeavy: return airHeavy;
        default: return nullptr;
        }
    }

auto combat::weightScales(const Moveset& m, float weightKg) -> WeightScales {
    float d = weightKg - m.refWeight;
    WeightScales w;
    w.speed   = std::clamp(1.0f - 0.06f * d, 0.6f, 1.3f);
    w.stamina = std::clamp(1.0f + 0.12f * d, 0.5f, 2.0f);
    w.poise   = std::clamp(1.0f + 0.15f * d, 0.5f, 2.5f);
    return w;
}

auto combat::kindName(AttackKind k) -> const char* {
    switch (k) {
    case AttackKind::Light:    return "light";
    case AttackKind::Heavy:    return "heavy";
    case AttackKind::AirLight: return "air light";
    case AttackKind::AirHeavy: return "plunge";
    case AttackKind::Cast:     return "cast";
    case AttackKind::Shot:     return "shot";
    default:                   return "none";
    }
}

auto combat::MovesetRegistry::load(const char* path) -> bool {
        std::unordered_map<std::string, std::unique_ptr<AttackDef>> atk;
        std::unordered_map<std::string, std::unique_ptr<Moveset>> sets;
        try {
            auto tbl = toml::parse_file(path);
            auto pair = [](const toml::node_view<toml::node>& n, float& a, float& b) {
                if (auto arr = n.as_array(); arr && arr->size() == 2) {
                    a = (float)arr->get(0)->value_or(0.0); b = (float)arr->get(1)->value_or(0.0);
                }
            };
            // like = "<attack>": start from that attack's table, this one's keys over it (the Storm
            // Warhammer's moves: the iron one's swings with their own links and lightning)
            std::unordered_map<std::string, const toml::table*> raw;
            if (auto arr = tbl["attack"].as_array())
                for (auto& e : *arr) if (auto* t = e.as_table()) raw[(*t)["id"].value_or(std::string())] = t;
            if (auto arr = tbl["attack"].as_array())
                for (auto& e : *arr) {
                    auto* t = e.as_table(); if (!t) continue;
                    auto d = std::make_unique<AttackDef>();
                    toml::table merged;
                    const std::string like = (*t)["like"].value_or(std::string());
                    if (!like.empty()) {
                        auto b = raw.find(like);
                        if (b == raw.end()) std::cerr << path << ": attack " << (*t)["id"].value_or(std::string()) << ": like '" << like << "', no such attack\n";
                        else {
                            if ((*b->second)["like"]) std::cerr << path << ": attack " << like << " is itself like another: only one step is followed\n";
                            merged = *b->second;
                            merged.erase("display"); merged.erase("desc");     // (its own name or none: never another's)
                        }
                        if (b != raw.end() && !merged.contains("pose")) merged.insert_or_assign("pose", like);   // (its pose: the one it's like)
                        for (auto&& [k, val] : *t) merged.insert_or_assign(k, val);
                    }
                    toml::table& v = like.empty() ? *t : merged;
                    d->id = v["id"].value_or(std::string());
                    d->pose = v["pose"].value_or(d->id);
                    d->duration = (float)v["duration"].value_or(0.5);
                    pair(v["active"], d->activeStart, d->activeEnd);
                    if (auto* hw = v["hits"].as_array()) {
                        for (auto& w : *hw)
                            if (auto* p = w.as_array(); p && p->size() == 2)
                                d->windows.push_back({ (float)p->get(0)->value_or(0.0), (float)p->get(1)->value_or(0.0) });
                        std::sort(d->windows.begin(), d->windows.end(), [](glm::vec2 a, glm::vec2 b) { return a.x < b.x; });
                        if (!d->windows.empty()) { d->activeStart = d->windows.front().x; d->activeEnd = d->windows.back().y; }
                    }
                    d->react = reactFromName(v["react"].value_or(std::string()));
                    d->hitstun = (float)v["hitstun"].value_or(-1.0);
                    d->damage = (float)v["damage"].value_or(1.0);
                    d->poise = (float)v["poise"].value_or(10.0);
                    d->stamina = (float)v["stamina"].value_or(10.0);
                    d->reach = (float)v["reach"].value_or(10.0);
                    pair(v["arc"], d->arcFrom, d->arcTo);
                    pair(v["band"], d->yLo, d->yHi);
                    d->knock = (float)v["knock"].value_or(14.0);
                    d->lift = (float)v["lift"].value_or(0.15);
                    d->knockdown = v["knockdown"].value_or(false);
                    d->lunge = (float)v["lunge"].value_or(0.0);
                    pair(v["lunge_time"], d->lungeFrom, d->lungeTo);
                    pair(v["step_time"], d->lungeFrom, d->lungeTo);
                    d->step = (float)v["step"].value_or(-1.0);
                    d->stepCurve = (float)v["step_curve"].value_or(1.5);
                    d->hitstop = (float)v["hitstop"].value_or(-1.0);
                    d->track = (float)v["track"].value_or(720.0);
                    pair(v["charge"], d->chargeAt, d->chargeTime);
                    if (!v["charge"]) d->chargeAt = -1.0f;
                    d->chargeDamage = (float)v["charge_damage"].value_or(1.6);
                    d->chargePoise = (float)v["charge_poise"].value_or(1.6);
                    d->comboFrom = (float)v["combo_from"].value_or(-1.0);
                    d->nextLightId = v["next_light"].value_or(std::string());
                    d->nextHeavyId = v["next_heavy"].value_or(std::string());
                    d->display = v["display"].value_or(std::string());
                    d->desc = v["desc"].value_or(std::string());
                    d->cancelFrom = (float)v["cancel_from"].value_or((double)d->duration);
                    d->armorFrom = (float)v["armor_from"].value_or(-1.0);
                    d->guardCrush = std::max(1.0f, (float)v["guard_crush"].value_or(1.0));
                    d->thrust = v["grip"].value_or(std::string()) == "thrust";
                    d->effect = v["effect"].value_or(std::string());
                    d->effectRange = (float)v["effect_range"].value_or(20.0);
                    d->effectArc = (float)v["effect_arc"].value_or(60.0);
                    d->effectDamage = (float)v["effect_damage"].value_or(0.0);
                    d->effectPoise = (float)v["effect_poise"].value_or(0.0);
                    d->effectKnock = (float)v["effect_knock"].value_or(0.0);
                    d->effectSpeed = (float)v["effect_speed"].value_or(60.0);
                    d->effectGravity = (float)v["effect_gravity"].value_or(20.0);
                    d->effectPlace = v["effect_place"].value_or(std::string());
                    d->blade = v["blade"].value_or(d->effect.empty());
                    d->effectReact = reactFromName(v["effect_react"].value_or(std::string()));
                    d->castSpell = v["cast_spell"].value_or(std::string());
                    if (const toml::array* ga = v["ground_effects"].as_array())
                        for (const toml::node& gn : *ga) {
                            const toml::table* gt = gn.as_table();
                            if (!gt || !(*gt)["id"]) { std::cerr << path << ": " << d->id << ": a ground effect without an id\n"; continue; }
                            AttackDef::GroundLeave g;
                            g.id = (*gt)["id"].value_or(std::string());
                            if (const auto at = (*gt)["at"].value<double>()) g.at = (float)*at;   // else "strike"
                            const std::string where = (*gt)["where"].value_or(std::string("ahead"));
                            g.round = where == "round";
                            if (where == "head") std::cerr << path << ": " << d->id << ": ground effect where = \"head\" isn't built yet: ahead\n";
                            g.offset = (float)(*gt)["offset"].value_or(g.round ? 0.0 : 4.0);
                            g.count = std::max(0, (int)(*gt)["count"].value_or((int64_t)1));
                            g.perPip = std::max(0, (int)(*gt)["per_pip"].value_or((int64_t)0));
                            g.spread = (float)(*gt)["spread"].value_or(0.0);
                            g.stagger = std::max(0.0f, (float)(*gt)["stagger"].value_or(0.0));
                            const std::string pat = (*gt)["pattern"].value_or(std::string("ring"));
                            using P = AttackDef::GroundLeave::Pattern;
                            g.pattern = pat == "line" ? P::Line : pat == "spokes" ? P::Spokes : pat == "spiral" ? P::Spiral : P::Ring;
                            if (pat != "ring" && pat != "line" && pat != "spokes" && pat != "spiral")
                                std::cerr << path << ": attack " << d->id << ": ground effect pattern '" << pat << "'? (ring, line, spokes, spiral)\n";
                            g.steps = std::max(1, (int)(*gt)["steps"].value_or((int64_t)3));
                            g.spacing = (float)(*gt)["spacing"].value_or(10.0);
                            d->grounds.push_back(g);
                        }
                    if (d->id.empty()) { std::cerr << path << ": an attack without an id\n"; continue; }
                    atk[d->id] = std::move(d);
                }
            auto ref = [&](const std::string& set, const std::string& id) -> const AttackDef* {
                if (id.empty()) return nullptr;
                auto it = atk.find(id);
                if (it == atk.end()) { std::cerr << path << ": moveset " << set << ": no attack '" << id << "'\n"; return nullptr; }
                return it->second.get();
            };
            if (auto arr = tbl["moveset"].as_array())
                for (auto& e : *arr) {
                    auto* t = e.as_table(); if (!t) continue;
                    toml::table& v = *t;
                    auto m = std::make_unique<Moveset>();
                    m->id = v["id"].value_or(std::string());
                    m->refWeight = (float)v["ref_weight"].value_or(1.5);
                    if (auto l = v["light"].as_array())
                        for (auto& x : *l) if (const AttackDef* a = ref(m->id, x.value_or(std::string()))) m->light.push_back(a);
                    m->heavy = ref(m->id, v["heavy"].value_or(std::string()));
                    m->airLight = ref(m->id, v["air_light"].value_or(std::string()));
                    m->airHeavy = ref(m->id, v["air_heavy"].value_or(std::string()));
                    m->runHeavy = ref(m->id, v["run_heavy"].value_or(std::string()));
                    m->runHeavyCharged = ref(m->id, v["run_heavy_charged"].value_or(std::string()));
                    if (auto l = v["specials"].as_array())
                        for (auto& x : *l) if (const AttackDef* a = ref(m->id, x.value_or(std::string()))) m->specials.push_back(a);
                    sets[m->id] = std::move(m);
                }
        } catch (const toml::parse_error& e) {
            std::cerr << path << ": " << e.description() << "\n";
            return false;
        }
        // the combo branches, by id
        for (auto& [k, v] : atk) {
            auto to = [&](const std::string& id) -> const AttackDef* {
                if (id.empty()) return nullptr;
                auto it = atk.find(id);
                if (it == atk.end()) { std::cerr << path << ": attack " << k << ": no attack '" << id << "' to go on to\n"; return nullptr; }
                return it->second.get();
            };
            v->nextLight = to(v->nextLightId);
            v->nextHeavy = to(v->nextHeavyId);
        }
        // Keep the old objects alive: bodies may point at them
        // mid-swing (a reload during a fight)
        for (auto& [k, v] : attacks) retired.push_back(std::move(v));
        for (auto& [k, v] : movesets) retiredSets.push_back(std::move(v));
        attacks = std::move(atk);
        movesets = std::move(sets);
        std::cout << "Movesets: " << movesets.size() << " (" << attacks.size() << " attacks) from " << path << "\n";
        return true;
    }

auto AttackState::grow(bool playerSwing) const -> float {
        if (!d) return 1.0f;
        const float g = combat::FOCUS_GROW * (float)focus + combat::CHARGE_GROW * charge();
        const bool melee = playerSwing && d->blade && d->effect != "arrow";
        const float extra = !melee ? 0.0f :
            (kind == AttackKind::Light || kind == AttackKind::AirLight) ? 0.15f :
            (kind == AttackKind::Heavy || kind == AttackKind::AirHeavy) ? 0.25f : 0.0f;
        if (g <= 0.0f && extra == 0.0f) return 1.0f;
        auto ss = [](float a, float b, float x) { const float v = std::clamp((x - a) / std::max(b - a, 1e-4f), 0.0f, 1.0f); return v * v * (3.0f - 2.0f * v); };
        const float in = focus > 0 ? ss(0.0f, std::max(d->activeStart * 0.8f, 0.05f), t) : 1.0f;   // (a charge's grows as it charges)
        const float strike = ss(d->activeStart * 0.35f, d->activeStart, t)
                           * (1.0f - ss(d->activeEnd, std::min(d->duration, d->activeEnd + 0.14f), t));
        return 1.0f + extra * strike + g * in * (1.0f - ss(d->activeEnd, d->activeEnd + 0.3f, t));
    }

auto combatanim::keys(const std::string& pose) -> const std::vector<Key>& {
    //                  t      spine           head          shoulder R          elbow R      wrist R       shoulder L       elbow L     hipL kneeL kneeR drop
    static const std::vector<Key> L1 = {
        { 0.00f, { 5,   0, 0}, {0,  0, 0}, { -55,   0, -15}, { -70,0,0}, {  0,  0, 0}, {-30,  0, 15}, {-60,0,0},   0,  10,  10, 0 },
        { 0.17f, {-4, -38, 0}, {0, 30, 0}, { -85, -55, -45}, { -60,0,0}, {-20,-60, 0}, {-45, 25, 25}, {-70,0,0}, -15,  25,  15, 1 },
        { 0.32f, {14,  34, 0}, {0,-24, 0}, { -80,  65, -10}, { -10,0,0}, { 30,-60, 0}, {-15,-10, 20}, {-40,0,0}, -28,  30,  18, 2 },
        { 0.60f, { 5,   0, 0}, {0,  0, 0}, { -55,   0, -15}, { -70,0,0}, {  0,  0, 0}, {-30,  0, 15}, {-60,0,0},   0,  10,  10, 0 },
    };
    static const std::vector<Key> L2 = {
        { 0.00f, {14,  30, 0}, {0,-22, 0}, { -80,  60, -10}, { -30,0,0}, { 20,-60, 0}, {-15,-10, 20}, {-40,0,0}, -20,  25,  15, 1 },
        { 0.13f, {16,  38, 0}, {0,-28, 0}, { -75,  75,  -5}, { -80,0,0}, {-10, 60, 0}, {-15,-10, 20}, {-40,0,0}, -20,  25,  15, 1 },
        { 0.28f, {-2, -36, 0}, {0, 28, 0}, { -85, -60, -50}, { -15,0,0}, { 20, 60, 0}, {-45, 25, 25}, {-70,0,0}, -28,  30,  18, 2 },
        { 0.58f, { 5,   0, 0}, {0,  0, 0}, { -55,   0, -15}, { -70,0,0}, {  0,  0, 0}, {-30,  0, 15}, {-60,0,0},   0,  10,  10, 0 },
    };
    static const std::vector<Key> HV = {
        { 0.00f, { 5,   0, 0}, {0,  0, 0}, { -55,   0, -15}, { -70,0,0}, {  0,  0, 0}, {-30,  0, 15}, {-60,0,0},   0,  10,  10, 0 },
        { 0.45f, {-14, -8, 0}, {0,  6, 0}, {-172,   0, -12}, {-105,0,0}, {-40,  0, 0}, {-165, 0, 15}, {-100,0,0}, -10,  15,  10, 0 },
        { 0.52f, {-15,-10, 0}, {0,  8, 0}, {-176,   0, -12}, {-110,0,0}, {-45,  0, 0}, {-168, 0, 15}, {-105,0,0}, -10,  15,  10, 0 },
        { 0.66f, {32,   4, 0}, {0, -4, 0}, { -38,   0, -10}, { -10,0,0}, { 45,  0, 0}, { -40, 0, 10}, {-20,0,0}, -40,  50,  35, 6 },
        { 1.10f, { 5,   0, 0}, {0,  0, 0}, { -55,   0, -15}, { -70,0,0}, {  0,  0, 0}, {-30,  0, 15}, {-60,0,0},   0,  10,  10, 0 },
    };
    static const std::vector<Key> AL = {
        { 0.00f, {10, -30, 0}, {0, 24, 0}, { -85, -55, -45}, { -60,0,0}, {-20,-60, 0}, {-45, 25, 25}, {-70,0,0}, -40,  60,  30, 0 },
        { 0.26f, {28,  36, 0}, {0,-26, 0}, { -80,  70,  -8}, { -10,0,0}, { 30,-60, 0}, {-15,-10, 20}, {-40,0,0}, -50,  70,  40, 0 },
        { 0.55f, {10,   0, 0}, {0,  0, 0}, { -55,   0, -15}, { -70,0,0}, {  0,  0, 0}, {-30,  0, 15}, {-60,0,0}, -20,  40,  20, 0 },
    };
    static const std::vector<Key> AH = {
        { 0.00f, {-8,   0, 0}, {0,  0, 0}, {-170,   0, -10}, { -60,0,0}, { 80,  0, 0}, {-170, 0, 10}, {-60,0,0}, -50,  80,  60, 0 },
        { 0.18f, {20,   0, 0}, {0, 10, 0}, { -70,   0, -10}, { -20,0,0}, { 85,  0, 0}, { -70, 0, 10}, {-20,0,0}, -30,  40,  30, 0 },
        { 0.24f, {40,   0, 0}, {0, 15, 0}, { -40,   0, -10}, { -10,0,0}, { 80,  0, 0}, { -40, 0, 10}, {-10,0,0}, -80, 110,  90, 14 },
        { 0.85f, { 5,   0, 0}, {0,  0, 0}, { -55,   0, -15}, { -70,0,0}, {  0,  0, 0}, {-30,  0, 15}, {-60,0,0},   0,  10,  10, 0 },
    };
    static const std::vector<Key> NONE;
    if (pose == "sword_light1")    return L1;
    if (pose == "sword_light2")    return L2;
    if (pose == "sword_heavy")     return HV;
    if (pose == "sword_air_light") return AL;
    if (pose == "sword_plunge")    return AH;
    return NONE;
}

auto combatanim::apply(const std::string& pose, float duration, float t, std::array<glm::vec3, BONE_COUNT>& rot, float& rootDrop) -> void {
    const auto& K = keys(pose);
    if (K.size() < 2 || t < 0.0f) return;
    size_t i = 0;
    while (i + 2 < K.size() && t > K[i + 1].t) i++;
    const Key& a = K[i];
    const Key& b = K[i + 1];
    float u = std::clamp((t - a.t) / std::max(b.t - a.t, 1e-4f), 0.0f, 1.0f);
    u = u * u * (3.0f - 2.0f * u);
    // in and out of the attack from the base pose
    auto ss = [](float a0, float b0, float x) { float v = std::clamp((x - a0) / (b0 - a0), 0.0f, 1.0f); return v * v * (3 - 2 * v); };
    float w = ss(0.0f, 0.06f, t) * (1.0f - ss(duration - 0.18f, duration, t));
    auto L = [&](const glm::vec3& x, const glm::vec3& y) { return x + (y - x) * u; };
    auto put = [&](int bone, glm::vec3 v) { rot[bone] += (v - rot[bone]) * w; };
    put(B_SPINE, L(a.spine, b.spine));
    put(B_HEAD, L(a.head, b.head));
    put(B_SHOULDER_R, L(a.shR, b.shR));
    put(B_ELBOW_R, L(a.elR, b.elR));
    put(B_WRIST_R, L(a.wrR, b.wrR));
    put(B_SHOULDER_L, L(a.shL, b.shL));
    put(B_ELBOW_L, L(a.elL, b.elL));
    rot[B_HIP_L].x  += (a.hipL + (b.hipL - a.hipL) * u) * w;
    rot[B_KNEE_L].x += (a.kneeL + (b.kneeL - a.kneeL) * u) * w;
    rot[B_KNEE_R].x += (a.kneeR + (b.kneeR - a.kneeR) * u) * w;
    rootDrop += (a.drop + (b.drop - a.drop) * u) * w;
}
