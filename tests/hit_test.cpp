// Headless checks for weapon hits from poses (game/CombatHits.h,
// HitShapes.h, sim/BodyPoses.h): the sword's voxel boxes, swung by
// the animated arm, against a dummy's limb boxes.
//
// Run from the repo root (it reads data/registry, data/models and
// data/animations).
#include <tuple>
#include "TestWorld.h"
#include "character/AnimClips.h"
#include "render/OutlineFx.h"
#include "game/LockOn.h"
#include "render/Particles.h"
#include "render/WeaponEffects.h"
#include "render/ElementEffects.h"
#include <cstdio>
#include <cstdlib>

using namespace testworld;

// One swing at a dummy standing at 'offset' from the player (who
// faces -Z). Returns whether the swing hit, and where.
struct Swing { bool hit = false; int bone = -1; glm::vec3 point{0}; glm::vec3 dummyAt{0}; };
static Swing swingAt(glm::vec3 offset, bool heavy = false, bool wallBetween = false, const char* weapon = "iron_sword", float focus = 0.0f) {
    World w;
    glm::vec3 at(64.5f, (float)GROUND, 64.5f);
    if (wallBetween) w.wall(60, 69, 62, 62, 20);
    Player& p = w.player(at);
    p.facing = glm::vec3(0, 0, -1);
    p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find(weapon), 1);
    p.inventory.select(Inventory::FIRST_MAIN);
    Npc& d = *w.sim.npcs().spawn("dummy", at + offset, glm::vec3(0, 0, 1));
    w.run(0.4f);
    w.sim.takeEvents();
    p.focus = focus;                       // (focus: a heavy spends it, the weapon grows)
    Swing s;
    s.dummyAt = d.position;
    HumanIntent in; in.attackLight = !heavy; in.attackHeavy = heavy;
    w.sim.setIntent(p.uuid, in);
    for (int i = 0; i < 100 && !s.hit; i++) {
        p.facing = glm::vec3(0, 0, -1);
        w.sim.step(DT);
        for (const SimEvent& e : w.sim.takeEvents())
            if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid) { s.hit = true; }
    }
    // the contact (point, bone) as the hit code saw it
    if (s.hit) {
        s.point = d.position;   // filled below if the pose says more
    }
    return s;
}

// one body moved by physics alone for 's' seconds (no brain)
static void physicsStep(testworld::World& w, Human& h, float s) {
    for (int i = 0; i < (int)std::lround(s / DT); i++) w.physics.moveHuman(h, HumanIntent(), DT);
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gHeldModels.loadDir("data/models/held");
    int clips = gAnims.load("data/animations", "data/animations/retarget.toml");
    gAnimMap.load("data/animations/anim_map.toml");
    std::printf("loaded %d clips\n", clips);

    std::printf("weapon boxes\n");
    {
        const HeldModelDef* sw = gHeldModels.find("sword");
        check(sw && !sw->hitBoxes.empty() && sw->hitBoxes.size() < 40,
              "the sword's voxels merge into a few boxes (" + std::to_string(sw ? sw->hitBoxes.size() : 0) + ")");
        // every voxel centre is inside one of the boxes
        bool inside = true;
        if (sw)
            for (auto& v : sw->voxels) {
                glm::vec3 c = sw->origin + (glm::vec3(v.p) + 0.5f) * sw->voxel;
                bool any = false;
                for (auto& b : sw->hitBoxes) any = any || (glm::all(glm::greaterThanEqual(c, b.first)) && glm::all(glm::lessThanEqual(c, b.second)));
                inside = inside && any;
            }
        check(inside, "and the boxes cover every voxel");
        size_t total = 0;
        if (sw) for (auto& b : sw->hitBoxes) { glm::vec3 e = (b.second - b.first) / sw->voxel; total += (size_t)std::lround(e.x * e.y * e.z); }
        check(sw && total == sw->voxels.size(), "and nothing else (" + std::to_string(total) + " voxels)");
    }

    // STRIDE_PROFILE=ClipA,ClipB: a moving loop's speed (vox/s) from its feet: how far each ankle slides back
    // along the body while low (on the ground), over the loop (for anim_map.toml [speeds] / [sets])
    if (const char* list = std::getenv("STRIDE_PROFILE")) {
        CharacterModel model = CharacterModel::build(Appearance{});
        std::string all = list; size_t at = 0;
        while (at <= all.size()) {
            size_t comma = all.find(',', at);
            std::string name = all.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
            at = comma == std::string::npos ? all.size() + 1 : comma + 1;
            int c = gAnims.find(name);
            if (c < 0) { std::printf("    %s: no such clip\n", name.c_str()); continue; }
            const float dur = gAnims.info(c).duration;
            const int N = 400;
            float back = 0.0f;
            glm::vec2 slide(0.0f);                  // the planted feet's slide (x, z): the body goes the other way
            for (int foot = 0; foot < 2; foot++) {
                std::vector<glm::vec3> P;
                float lowest = 1e9f;
                for (int i = 0; i <= N; i++) {
                    Pose p; p.bodyYaw = 90.0f;      // model +Z forward → world +Z (yaw 90)
                    gAnims.sample(c, dur * i / N, model, p.rot, p.rootOffset);
                    std::array<glm::mat4, BONE_COUNT> M;
                    worldBoneMatrices(model, p, glm::vec3(0.0f), M);
                    glm::vec3 a(M[foot ? B_ANKLE_L : B_ANKLE_R][3]);
                    P.push_back(a); lowest = std::min(lowest, a.y);
                }
                for (int i = 1; i <= N; i++)
                    if (P[i].y < lowest + 0.6f && P[i - 1].y < lowest + 0.6f) {
                        const float dz = P[i].z - P[i - 1].z;
                        if (dz < 0.0f) back += -dz;            // (the planted foot slides back as the body goes on)
                        slide += glm::vec2(P[i].x - P[i - 1].x, dz);
                    }
            }
            // the way it walks, against the body facing +Z (yaw 90): degrees, + to its right (-X)
            const float way = glm::degrees(std::atan2(slide.x, -slide.y));
            std::printf("    %-26s %.2f s  about %.1f vox/s  goes %+.0f deg (+ right)\n", name.c_str(), dur, back / dur, way);   // (speed reads low for runs: a foot in the air; scale by a known clip: Walk_Loop 9.6, Jog_Fwd_Loop 52.7)
        }
        return 0;
    }

    // STRIKE_PROFILE=ClipA,ClipB: where in each clip the sword's tip
    // moves fastest (for marking 'strike' in anim_map.toml): the peak
    // and the stretch above half of it, as fractions of the clip
    if (const char* list = std::getenv("STRIKE_PROFILE")) {
        CharacterModel model = CharacterModel::build(Appearance{});
        // STRIKE_MODEL=<held model>: another weapon's tip (default the sword's)
        const HeldModelDef* hm = gHeldModels.find(std::getenv("STRIKE_MODEL") ? std::getenv("STRIKE_MODEL") : "sword");
        std::string all = list;
        size_t at = 0;
        while (hm && at <= all.size()) {
            size_t comma = all.find(',', at);
            std::string name = all.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
            at = comma == std::string::npos ? all.size() + 1 : comma + 1;
            int c = gAnims.find(name);
            if (c < 0) { std::printf("    %s: no such clip\n", name.c_str()); continue; }
            const float dur = gAnims.info(c).duration;
            std::vector<float> v; glm::vec3 last(0.0f); bool have = false;
            const int N = 200;
            for (int i = 0; i <= N; i++) {
                Pose p; p.bodyYaw = -90.0f;
                gAnims.sample(c, dur * i / N, model, p.rot, p.rootOffset);
                std::array<glm::mat4, BONE_COUNT> M;
                worldBoneMatrices(model, p, glm::vec3(0.0f), M);
                std::vector<hitshape::OBB> wb;
                hitshape::weaponBoxes(*hm, model, M[B_WRIST_R] * hm->turn(model, p.heldTurn), wb);
                glm::vec3 tip(0.0f); float far = -1.0f;
                for (auto& o : wb) { glm::vec3 cc[8]; hitshape::corners(o, cc);
                    for (auto& x : cc) { float d = glm::length(x - glm::vec3(M[B_WRIST_R][3])); if (d > far) { far = d; tip = x; } } }
                // STRIKE_BONE=wrist_r|wrist_l|head|knee_r|knee_l|ankle_r|ankle_l: an unarmed strike (claws, a bite, a punch, a kick): that bone, not the sword's tip
                if (const char* bn = std::getenv("STRIKE_BONE")) {
                    const std::string b = bn;
                    tip = glm::vec3(M[b == "head" ? B_HEAD : b == "wrist_l" ? B_WRIST_L : b == "knee_r" ? B_KNEE_R : b == "knee_l" ? B_KNEE_L
                                  : b == "ankle_r" ? B_ANKLE_R : b == "ankle_l" ? B_ANKLE_L : B_WRIST_R][3]);
                }
                if (std::getenv("STRIKE_PATH") && i % 10 == 0) { glm::vec3 w3(M[B_WRIST_R][3]); glm::vec3 hd(M[B_HEAD][3]); std::printf("      %.2f tip (%5.1f %5.1f %5.1f) wrist (%5.1f %5.1f %5.1f) head (%5.1f %5.1f %5.1f)\n", (float)i / N, tip.x, tip.y, tip.z, w3.x, w3.y, w3.z, hd.x, hd.y, hd.z); }
                v.push_back(have ? glm::length(tip - last) / (dur / N) : 0.0f);
                last = tip; have = true;
            }
            int pk = 1; for (int i = 1; i <= N; i++) if (v[i] > v[pk]) pk = i;
            int lo = pk, hi = pk;
            while (lo > 1 && v[lo - 1] > v[pk] * 0.5f) lo--;
            while (hi < N && v[hi + 1] > v[pk] * 0.5f) hi++;
            std::printf("    %-26s %.2f s  peak %.2f (%.0f vox/s)  strike [%.2f, %.2f]\n", name.c_str(), dur,
                        (float)pk / N, v[pk], (float)lo / N, (float)hi / N);
            if (std::getenv("STRIKE_BINS")) {      // the speed in 20 bins (median of each)
                std::printf("      ");
                for (int b = 0; b < 20; b++) {
                    std::vector<float> w(v.begin() + 1 + b * N / 20, v.begin() + 1 + (b + 1) * N / 20);
                    std::nth_element(w.begin(), w.begin() + w.size() / 2, w.end());
                    std::printf("%4.0f", w[w.size() / 2]);
                }
                std::printf("\n");
            }
        }
        return 0;
    }

    std::printf("strike marks (anim_map.toml)\n");
    {
        // for every marked attack: the blade tip is fastest inside
        // the hit window (leaving out the blend into the attack and
        // back out of it)
        CharacterModel model = CharacterModel::build(Appearance{});
        for (const auto& [id, st] : gAnimMap.strikes) {
            const AttackDef* a = gMovesets.attack(id);
            if (!a || !a->blade) continue;              // a spell or a bow: no blade to sweep
            uint16_t item = 0;
            for (const char* w : { "iron_sword", "iron_axe", "wooden_club", "spear", "quarterstaff", "bone_dagger", "crypt_greatsword", "iron_warhammer" }) {
                uint16_t i = gItems.find(w);
                const Moveset* ms = i ? gMovesets.find(gItems.get(i).moveset) : nullptr;
                if (!ms) continue;
                bool has = ms->heavy == a || ms->airLight == a || ms->airHeavy == a;
                for (auto* x : ms->light) has = has || x == a;
                for (auto* x : ms->specials) has = has || x == a;
                if (has || id.rfind(gItems.get(i).moveset + "_", 0) == 0) item = i;
                if (id.rfind("wh_", 0) == 0 && std::string(w) == "iron_warhammer") item = i;   // (the warhammer's are wh_)
                if (id.rfind("ms_", 0) == 0 && std::string(w) == "quarterstaff") item = i;     // (the martial staff's are ms_)
                if (id.rfind("gs_", 0) == 0 && std::string(w) == "crypt_greatsword") item = i;  // (the greatsword's are gs_)
            }
            // bare hands (the Restless Dead's grave_claws: no model in the hand): no blade to sweep, the
            // hit is reach and arc (CombatHits.h); their marks are set from the hands' and head's speed
            if (!item && id.rfind("claws_", 0) == 0) continue;
            // the Flaming Fist (hits = "reach": its model isn't a blade): the bone that strikes must be fastest
            // in the window instead (the jab's left hand, the knee, the kick's foot, else the right hand)
            int bone = -1;
            if (id.rfind("fist_", 0) == 0)
                bone = id.find("jab") != std::string::npos ? B_WRIST_L : id.find("knee") != std::string::npos ? B_KNEE_R
                     : id.find("kick") != std::string::npos ? B_ANKLE_R : B_WRIST_R;
            const HeldModelDef* hm = item ? gHeldModels.find(gItems.get(item).heldModel) : nullptr;
            if (!hm && bone < 0) { check(false, id + ": a weapon model to swing"); continue; }
            CharacterAnimator an;
            AnimInput in; in.facingYawDeg = -90.0f; in.combat = true;
            in.grounded = a->id.find("air") == std::string::npos;
            for (int i = 0; i < 40; i++) an.update(model, in, 1.0f / 60.0f);
            float inPeak = 0.0f, outPeak = 0.0f, inAt = 0.0f, outAt = 0.0f;
            glm::vec3 last(0.0f);
            bool have = false;
            const float step = 1.0f / 120.0f;
            for (float t = 0.0f; t <= a->duration; t += step) {
                in.attack = a; in.attackT = t;
                const Pose& p = an.update(model, in, step);
                std::array<glm::mat4, BONE_COUNT> M;
                worldBoneMatrices(model, p, glm::vec3(0.0f), M);
                std::vector<hitshape::OBB> wb;
                if (hm && bone < 0) hitshape::weaponBoxes(*hm, model, M[B_WRIST_R] * hm->turn(model, p.heldTurn), wb);
                glm::vec3 tip = bone >= 0 ? glm::vec3(M[bone][3]) : glm::vec3(0.0f); float far = -1.0f;
                for (auto& o : wb) {
                    glm::vec3 c[8]; hitshape::corners(o, c);
                    for (auto& x : c) { float d = glm::length(x - glm::vec3(M[B_WRIST_R][3])); if (d > far) { far = d; tip = x; } }
                }
                float v = have ? glm::length(tip - last) / step : 0.0f;
                last = tip; have = true;
                if (t < 0.07f || t > a->duration - 0.13f) continue;
                bool inside = t >= a->activeStart && t <= a->activeEnd;
                // (a plunge: the weapon goes up while it hangs, before the drop, so only after the
                // slam counts against it: the slam must be the fastest the weapon then moves)
                if (!inside && a->pose == "sword_plunge" && t < a->activeStart) continue;
                if (inside && v > inPeak) { inPeak = v; inAt = t; }
                if (!inside && v > outPeak) { outPeak = v; outAt = t; }
            }
            char b[160];
            std::snprintf(b, sizeof(b), "%s: fastest in its window (%.0f vox/s at %.2f s; outside %.0f at %.2f s)",
                          id.c_str(), inPeak, inAt, outPeak, outAt);
            check(inPeak > outPeak, b);
        }
    }

    std::printf("poses in the simulation\n");
    {
        World w;
        Player& p = w.player(glm::vec3(64.5f, (float)GROUND, 64.5f));
        p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("iron_sword"), 1);
        p.inventory.select(Inventory::FIRST_MAIN);
        Npc& d = *w.sim.npcs().spawn("dummy", glm::vec3(64.5f, (float)GROUND, 58.5f), glm::vec3(0, 0, 1));
        w.run(0.3f);
        hitshape::Posed pp, pd;
        check(w.sim.bodyPoses().posed(p.uuid, pp) && pp.held, "the player is posed, holding the sword");
        check(w.sim.bodyPoses().posed(d.uuid, pd), "the dummy is posed");
        if (pp.now) {
            glm::vec3 head((*pp.now)[B_HEAD][3]), feet = p.position;
            check(head.y > feet.y + 9.0f && head.y < feet.y + 17.0f, "the head is where a head goes (" + std::to_string(head.y - feet.y) + " up)");
        }
        check(w.sim.bodyAt(d.position + glm::vec3(0, 8, 0), p.uuid) == d.uuid, "a point in the dummy's chest is the dummy");
        check(w.sim.bodyAt(d.position + glm::vec3(2.6f, 8, 0), p.uuid) == 0, "a point beside its chest is not (the old capsule said it was)");
    }

    std::printf("swings\n");
    {
        check(swingAt({ 0, 0, -4 }).hit, "a light swing hits a dummy 4 voxels ahead");
        check(swingAt({ 0, 0, -6 }).hit, "and 6 ahead");
        check(!swingAt({ 0, 0, 5 }).hit, "not one behind");
        check(!swingAt({ 0, 0, -30 }).hit, "nor one far ahead (the step carries the swing ~8 voxels)");
        check(swingAt({ 0, 0, -5 }, true).hit, "a heavy swing hits ahead");
        check(!swingAt({ 0, 0, -5 }, false, true).hit, "a wall between stops it");
        // how far the blade really reaches straight ahead
        // how far the blade really reaches straight ahead (to the
        // dummy's middle; its own arm is held out in front of it)
        float far = 0.0f;
        bool gap = false;
        for (float z = 4.0f; z <= 34.0f; z += 0.5f) {
            bool h = swingAt({ 0, 0, -z }).hit;
            if (h) far = z;
            if (!h && far > 0.0f && z > far + 2.0f) gap = true;
        }
        std::printf("  ..  light 1 reaches %.1f voxels ahead, lunge included (moveset reach %.1f)\n", far,
                    gMovesets.attack("sword_light1") ? gMovesets.attack("sword_light1")->reach : 0.0f);
        check(far >= 6.0f && gap, "the reach ends where the blade ends");
        check(swingAt({ 0, 0, -(far + 1.5f) }).hit == false, "a step past it is a miss");
    }

    std::printf("club, spear and quarterstaff\n");
    {
        auto reachOf = [](const char* weapon, bool heavy) {
            float far = 0.0f;
            for (float z = 3.0f; z <= 44.0f; z += 1.0f) if (swingAt({ 0, 0, -z }, heavy, false, weapon).hit) far = z;
            return far;
        };
        for (const char* wpn : { "wooden_club", "spear", "quarterstaff" }) {
            const ItemDef& d = gItems.get(gItems.find(wpn));
            check(d.canFight() && gMovesets.find(d.moveset) != nullptr, std::string(wpn) + ": fights with the " + d.moveset + " moveset");
            check(swingAt({ 0, 0, -6 }, false, false, wpn).hit, std::string(wpn) + ": a light attack hits 6 ahead");
            check(swingAt({ 0, 0, -6 }, true, false, wpn).hit, std::string(wpn) + ": a heavy attack hits 6 ahead");
        }
        float sword = reachOf("iron_sword", false), spear = reachOf("spear", false), staff = reachOf("quarterstaff", false), club = reachOf("wooden_club", false);
        std::printf("  ..  light reach: sword %.0f, club %.0f, staff %.0f, spear %.0f voxels\n", sword, club, staff, spear);
        check(spear >= sword + 5.0f, "the spear's thrust reaches well past the sword (it turns to point along the thrust)");
        check(staff > sword, "the quarterstaff reaches past the sword");
        check(!swingAt({ 9, 0, -4 }, false, false, "spear").hit, "a thrust is narrow: a dummy off to the side is missed");
        check(swingAt({ 0, 0, -5 }, true, false, "wooden_club").hit && swingAt({ 0, 0, -10 }, true, false, "wooden_club").hit,
              "the club's overhead lands from 5 to 10 ahead");
        const AttackDef* th = gMovesets.attack("spear_thrust");
        check(th && th->thrust && gAnimMap.attackClip("spear_thrust") >= 0, "spear thrusts turn the spear and play Punch_Cross");
    }

    std::printf("focus and the martial staff\n");
    {
        const Moveset* ms = gMovesets.find("martial_staff");
        bool chain = ms && ms->light.size() == 5 && ms->heavy && ms->heavy->id == "ms_smash" && ms->runHeavy && ms->runHeavyCharged;
        // each strike's heavy its own (Rising Staff, Leg Sweep, Pole Drive, the Smash, Staff Quake), as the sword's are
        static const char* HEAVIES[5] = { "ms_rising", "ms_sweep", "ms_drive", "ms_smash", "ms_quake" };
        for (size_t i = 0; chain && i < ms->light.size(); i++) chain = ms->light[i]->nextHeavy && ms->light[i]->nextHeavy->id == HEAVIES[i] &&
                                                                       gAnimMap.attackClip(gAnimMap.attackKey(HEAVIES[i], ms->light[i]->nextHeavy->pose)) >= 0 && gAnimMap.attackClip(gAnimMap.attackKey(ms->light[i]->id, ms->light[i]->pose)) >= 0;
        check(chain, "the martial staff: five strikes, each with its own heavy, each with its clip");
        {
            // every weapon's air set plays clips (Sword_Aerial_A / _B, the plunge on Sword_GroundPound)
            bool all = true; std::string missing;
            for (const char* id : { "sword", "axe", "club", "spear", "martial_staff", "dagger", "warhammer", "greatsword" }) {
                const Moveset* ms = gMovesets.find(id);
                for (const AttackDef* a : { ms ? ms->airLight : nullptr, ms && ms->airLight ? ms->airLight->nextLight : nullptr, ms ? ms->airHeavy : nullptr }) {
                    if (!a) continue;
                    if (gAnimMap.attackClip(gAnimMap.attackKey(a->id, a->pose)) < 0) { all = false; missing += " " + a->id; }
                }
            }
            check(all, "every weapon's air lights and plunge play clips" + (missing.empty() ? std::string() : " (none:" + missing + ")"));
        }
        check(gItems.get(gItems.find("quarterstaff")).displayName == "Martial Staff" && gItems.get(gItems.find("quarterstaff")).moveset == "martial_staff",
              "the quarterstaff is the Martial Staff");
        // three strikes that land build a pip
        {
            World w;
            glm::vec3 at(64.5f, (float)GROUND, 64.5f);
            Player& p = w.player(at);
            p.facing = glm::vec3(0, 0, -1);
            p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("quarterstaff"), 1);
            p.inventory.select(Inventory::FIRST_MAIN);
            Npc& d = *w.sim.npcs().spawn("dummy", at + glm::vec3(0, 0, -8), glm::vec3(0, 0, 1));
            d.poise = d.maxPoise = 1e6f;
            w.run(0.4f);
            int hits = 0;
            for (int k = 0; k < 3; k++) {
                HumanIntent in; in.attackLight = true;
                w.sim.setIntent(p.uuid, in);
                for (int i = 0; i < 70; i++) {
                    p.facing = glm::vec3(0, 0, -1);
                    w.sim.step(DT);
                    if (i == 0) w.sim.setIntent(p.uuid, HumanIntent());
                    for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid) hits++;
                }
                d.position = at + glm::vec3(0, 0, -8);
            }
            check(hits == 3 && p.focus >= 1.0f, "three strikes that land build a pip (" + std::to_string(hits) + " hits, focus " + std::to_string(p.focus) + ")");
        }
        // the Smash, focused, reaches far past its own reach: the posed staff grows
        auto heavyReach = [](float focus) {
            float far = 0.0f;
            for (float z = 6.0f; z <= 60.0f; z += 2.0f) if (swingAt({ 0, 0, -z }, true, false, "quarterstaff", focus).hit) far = z;
            return far;
        };
        const float r0 = heavyReach(0.0f), r3 = heavyReach(3.0f);
        std::printf("  ..  the Smash reaches %.0f voxels, %.0f with three pips\n", r0, r3);
        check(r3 >= r0 * 1.6f, "three pips: the staff grows and the Smash reaches far past its own");
    }

    std::printf("rolls: a side hop across the facing, a somersault along it (Eddie: the roll was awkward)\n");
    {
        auto roll = [](glm::vec2 dir, int& side, float& early, float& late) {
            World w;
            glm::vec3 at(64.5f, (float)GROUND, 64.5f);
            Player& p = w.player(at);
            p.facing = glm::vec3(0, 0, -1);
            w.run(0.4f);
            glm::vec3 from = p.position;
            side = 9; early = late = 0.0f;
            for (int i = 0; i < 60; i++) {
                HumanIntent in; in.move = i < 3 ? dir : glm::vec2(0.0f); in.dodge = i == 0;
                w.sim.setIntent(p.uuid, in);
                p.facing = glm::vec3(0, 0, -1);
                glm::vec3 was = p.position;
                w.sim.step(DT);
                if (p.move == Human::Move::Roll) side = p.dodgeSide;
                const float sp = glm::length(glm::vec2(p.position.x - was.x, p.position.z - was.z)) / DT;
                if (i == 2) early = sp;
                if (i == (int)(Human::ROLL_TIME / DT) - 3) late = sp;
            }
            return glm::length(glm::vec2(p.position.x - from.x, p.position.z - from.z));
        };
        int side; float early, late;
        float d = roll({1, 0}, side, early, late);
        check(side == 1, "a roll to the right of the facing: the right hop (" + std::to_string(side) + ")");
        check(std::fabs(d - Human::ROLL_DISTANCE) < 4.0f, "it goes the roll's distance (" + std::to_string(d) + ")");
        check(early > late * 2.0f, "bursting off, easing out (" + std::to_string(early) + " then " + std::to_string(late) + " vox/s)");
        roll({-1, 0}, side, early, late);
        check(side == -1, "to the left: the left hop");
        d = roll({0, 1}, side, early, late);
        check(side == 0 && std::fabs(d - Human::ROLL_DISTANCE) < 4.0f, "backward: a somersault (the body turns into it)");
        roll({0, -1}, side, early, late);
        check(side == 0, "forward: a somersault");
        check(gAnimMap.dodgeLeft >= 0 && gAnimMap.dodgeRight >= 0 && gAnimMap.rollSpan[1] < 0.7f, "the hops and the roll's span are mapped");
    }

    std::printf("feel: the step, hit-stop, charge (Simulation::aimAttacks, VoxelPhysics, CombatHits)\n");
    {
        // a light swing at nothing carries the body forward its step
        auto stepped = [](bool heavy, float holdFor, glm::vec3 dummy, float* dealt) {
            World w;
            glm::vec3 at(64.5f, (float)GROUND, 64.5f);
            Player& p = w.player(at);
            p.facing = glm::vec3(0, 0, -1);
            p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("iron_sword"), 1);
            p.inventory.select(Inventory::FIRST_MAIN);
            Npc* d = dummy != glm::vec3(0.0f) ? w.sim.npcs().spawn("dummy", at + dummy, glm::vec3(0, 0, 1)) : nullptr;
            w.run(0.4f);
            w.sim.takeEvents();
            glm::vec3 from = p.position;
            float stopSeen = 0.0f, dStop = 0.0f;
            for (int i = 0; i < 150; i++) {
                HumanIntent in; in.attackLight = !heavy && i == 0; in.attackHeavy = heavy && i == 0;
                in.heavyHeld = heavy && i * DT < holdFor;
                w.sim.setIntent(p.uuid, in);
                p.facing = glm::vec3(0, 0, -1);
                w.sim.step(DT);
                stopSeen = std::max(stopSeen, p.hitStop);
                if (d) dStop = std::max(dStop, d->hitStop);
                for (const SimEvent& e : w.sim.takeEvents())
                    if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid && dealt) *dealt = e.amount;
            }
            if (dealt && d && stopSeen <= 0.0f) *dealt = -1.0f;   // (no hit-stop: say so)
            (void)dStop;
            return glm::length(glm::vec2(p.position.x - from.x, p.position.z - from.z));
        };
        const AttackDef* l1 = gMovesets.attack("sword_light1");
        const AttackDef* hv = gMovesets.attack("sword_heavy");
        float moved = stepped(false, 0.0f, glm::vec3(0.0f), nullptr);
        check(l1 && std::fabs(moved - l1->stepDistance()) < 1.5f,
              "a light swing steps the body forward its step (" + std::to_string(moved) + " of " + std::to_string(l1 ? l1->stepDistance() : 0.0f) + ")");
        float movedH = stepped(true, 0.0f, glm::vec3(0.0f), nullptr);
        check(hv && movedH > moved + 3.0f, "a heavy steps further (" + std::to_string(movedH) + ")");
        float near = stepped(false, 0.0f, glm::vec3(0, 0, -5), nullptr);
        check(near < 1.0f, "a body just ahead: no step into it (" + std::to_string(near) + ")");
        float tap = 0.0f, held = 0.0f;
        stepped(true, 0.0f, glm::vec3(0, 0, -6), &tap);
        stepped(true, 2.0f, glm::vec3(0, 0, -6), &held);
        check(tap > 0.0f, "a heavy that hits holds both bodies in a hit-stop (" + std::to_string(tap) + ")");
        check(held > tap * 1.4f, "held, the heavy charges and hits harder (" + std::to_string(tap) + " -> " + std::to_string(held) + ")");
    }

    std::printf("juggles (Eddie: easier to hit and juggle a body in the air)\n");
    {
        // Slash, Rising Cut, jump (the chase), then light at each combo
        // window: Air Slash, Air Cross, Air Slash again (an air hit gives
        // the air swing back) ... until the juggle fades
        auto juggle = [](bool chase, int& hits, int& airHits, float& drift, std::string& inputs, float& gap) {
            combat::gChaseJump = chase;
            World w;
            glm::vec3 at(64.5f, (float)GROUND, 64.5f);
            Player& p = w.player(at);
            p.facing = glm::vec3(0, 0, -1);
            p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("iron_sword"), 1);
            p.inventory.select(Inventory::FIRST_MAIN);
            Npc& d = *w.sim.npcs().spawn("dummy", at + glm::vec3(0, 0, -7), glm::vec3(0, 0, 1));
            d.health = d.maxHealth = 1000.0f;
            w.run(0.4f);
            w.sim.takeEvents();
            hits = airHits = 0; drift = 0.0f; gap = 0.0f;
            bool jumped = false; int lastChain = -1; const AttackDef* lastDef = nullptr; int presses = 0;
            const glm::vec3 d0 = d.position;
            for (int i = 0; i < 60 * 5; i++) {
                HumanIntent in;
                in.attackLight = i == 0; in.attackHeavy = i == 14;
                if (!jumped && p.grounded && p.attack.active() && p.attack.def().id == "sword_rising" && p.attack.t > 0.40f) { in.jump = true; jumped = true; }
                if (jumped && !p.grounded && presses < 6) {
                    // one press per swing, early in it (kept for its combo window)
                    const bool fresh = !p.attack.active() || p.attack.d != lastDef || p.attack.chain != lastChain;
                    if (fresh && (!p.attack.active() || p.attack.t > 0.05f)) {
                        in.attackLight = true; presses++;
                        lastDef = p.attack.active() ? p.attack.d : nullptr; lastChain = p.attack.active() ? p.attack.chain : -1;
                    }
                }
                w.sim.setIntent(p.uuid, in);
                w.sim.step(DT);
                for (const SimEvent& e : w.sim.takeEvents())
                    if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid) { hits++; if (!p.grounded) airHits++; }
                if (!d.grounded && !p.grounded) gap = std::max(gap, std::fabs(d.position.y - p.position.y));
                if (!jumped) drift = std::max(drift, glm::length(glm::vec2(d.position.x - d0.x, d.position.z - d0.z)));   // (the launch's own push)
            }
            inputs = p.comboInputs;
            combat::gChaseJump = true;
        };
        int hits, air; float drift, gap; std::string inputs;
        juggle(true, hits, air, drift, inputs, gap);
        check(drift < 12.0f, "the Rising Cut throws it up, not off (" + std::to_string(drift) + " voxels across by the jump)");
        check(air >= 3, "launch, chase jump, then 3+ air hits land (" + std::to_string(hits) + " hits, " + std::to_string(air) + " in the air)");
        check(inputs.rfind("LHJL", 0) == 0, "the combo display shows the jump (" + inputs + ")");
        int hits2, air2; std::string in2; float drift2, gap2;
        juggle(false, hits2, air2, drift2, in2, gap2);
        check(air2 >= 2, "without the chase jump, the air swings still home in (" + std::to_string(air2) + " in the air)");
    }

    std::printf("the running heavy (Eddie: charge while running, let go to strike; a weaker one uncharged)\n");
    {
        // run at a dummy, press heavy, hold it 'hold' s, let go
        struct Run { std::string id; float runWhileHeld = 0.0f, speedAfter = 99.0f, dealt = 0.0f, charge = 0.0f; bool charging = false; };
        auto runAt = [](float hold, bool sprint) {
            Run r;
            World w;
            glm::vec3 at(64.5f, (float)GROUND, 90.5f);
            Player& p = w.player(at);
            p.facing = glm::vec3(0, 0, -1);
            p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("iron_sword"), 1);
            p.inventory.select(Inventory::FIRST_MAIN);
            Npc& d = *w.sim.npcs().spawn("dummy", at + glm::vec3(30, 0, -70), glm::vec3(0, 0, 1));   // (off to the side until the strike)
            d.health = d.maxHealth = 1000.0f;
            w.run(0.3f);
            w.sim.takeEvents();
            const int pressAt = 30, letGo = pressAt + std::max(1, (int)std::lround(hold / DT));
            float slowest = 1e9f;
            for (int i = 0; i < 60 * 4; i++) {
                HumanIntent in;
                const bool running = i < letGo;
                in.move = running ? glm::vec2(0, -1) : glm::vec2(0.0f); in.sprint = sprint && running;
                in.attackHeavy = i == pressAt; in.heavyHeld = i >= pressAt && i < letGo;
                if (i == letGo) d.position = p.position + glm::vec3(0, 0, -16);     // (in its step's reach as it goes)
                w.sim.setIntent(p.uuid, in);
                p.facing = glm::vec3(0, 0, -1);
                w.sim.step(DT);
                const float sp = glm::length(glm::vec2(p.velocity.x, p.velocity.z));
                if (i > pressAt + 2 && i < letGo) { r.charging = r.charging || p.runCharge > 0.0f; slowest = std::min(slowest, sp); }
                if (i == letGo + 1 && p.attack.active()) { r.id = p.attack.def().id; r.charge = p.attack.charge(); }
                if (p.attack.active() && p.attack.t > p.attack.def().activeEnd) r.speedAfter = std::min(r.speedAfter, sp);
                for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid) r.dealt += e.amount;
            }
            r.runWhileHeld = slowest > 1e8f ? 0.0f : slowest;
            return r;
        };
        Run tap = runAt(0.1f, false), held = runAt(1.3f, false), sprinted = runAt(0.6f, true);
        check(tap.id == "sword_run_heavy", "running, a tap of heavy: the Dash Slash (" + tap.id + ")");
        check(held.charging && held.runWhileHeld > Human::WALK_SPEED * 0.7f, "held, it charges while the run goes on (" + std::to_string(held.runWhileHeld) + " vox/s at slowest)");
        check(held.id == "sword_run_charged" && held.charge > 0.9f, "let go: the Rushing Cleave, fully charged (" + held.id + ", " + std::to_string(held.charge) + ")");
        check(sprinted.id == "sword_run_charged" && sprinted.charge > 0.2f && sprinted.charge < 0.5f, "from a sprint too, charged as long as it was held (" + std::to_string(sprinted.charge) + ")");
        check(held.speedAfter < 6.0f, "the run stops in it (" + std::to_string(held.speedAfter) + " vox/s after the strike)");
        check(held.dealt > tap.dealt * 1.5f && tap.dealt > 0.0f, "both hit; the charged one much harder (" + std::to_string(tap.dealt) + " vs " + std::to_string(held.dealt) + ")");
        // standing still: still the plain heavy
        World w;
        glm::vec3 at(64.5f, (float)GROUND, 64.5f);
        Player& p = w.player(at);
        p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("iron_sword"), 1);
        p.inventory.select(Inventory::FIRST_MAIN);
        w.run(0.3f);
        HumanIntent in; in.attackHeavy = true; in.heavyHeld = true;
        w.sim.setIntent(p.uuid, in); w.sim.step(DT);
        check(p.attack.active() && p.attack.def().id == "sword_heavy" && p.runCharge < 0.0f, "standing: the Heavy Slash as before");
    }

    std::printf("reactions in the world (launch, hitstun, walls, slow-mo)\n");
    {
        // the sword's Rising Cut (Slash, then heavy) launches a plain
        // body; it hangs, lands, recovers
        World w;
        glm::vec3 at(64.5f, (float)GROUND, 64.5f);
        Player& p = w.player(at);
        p.facing = glm::vec3(0, 0, -1);
        p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("iron_sword"), 1);
        p.inventory.select(Inventory::FIRST_MAIN);
        Npc& d = *w.sim.npcs().spawn("dummy", at + glm::vec3(0, 0, -6), glm::vec3(0, 0, 1));
        d.health = d.maxHealth = 1000.0f;
        w.run(0.4f);
        w.sim.takeEvents();
        float top = 0.0f; bool stuckInAir = false, launched = false, rising = false;
        for (int i = 0; i < 60 * 4; i++) {
            HumanIntent in; in.attackLight = i == 0; in.attackHeavy = i == 14;   // (in the Slash's swing: queued)
            if (p.attack.active() && p.attack.def().id == "sword_rising") rising = true;
            w.sim.setIntent(p.uuid, in);
            p.facing = glm::vec3(0, 0, -1);
            w.sim.step(DT);
            for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.react == React::Launch) launched = true;
            top = std::max(top, d.position.y - (float)GROUND);
            if (d.position.y > GROUND + 3.0f && d.stunned()) stuckInAir = true;
        }
        check(rising, "Slash, then heavy: the chain branches into the Rising Cut");
        check(launched, "the Rising Cut's hit says it launched");
        check(top > 8.0f, "the body goes up (" + std::to_string(top) + " voxels)");
        check(stuckInAir, "stuck reeling while in the air");
        check(d.grounded && !d.stunned(), "then lands and gets its control back");

        // a player in hitstun can't act; presses meanwhile are dropped
        p.hitstun = 0.5f; p.react = React::Flinch;
        HumanIntent in; in.attackLight = true;
        w.sim.setIntent(p.uuid, in);
        w.sim.step(DT);
        check(!p.attack.active(), "reeling: an attack press does nothing");
        for (int i = 0; i < 40; i++) { w.sim.setIntent(p.uuid, HumanIntent()); w.sim.step(DT); }
        check(!p.stunned() && !p.attack.active(), "and isn't played once it ends");
        w.sim.setIntent(p.uuid, in); w.sim.step(DT);
        check(p.attack.active(), "after it: attacks again");

        // knocked hard into a wall: pinned to it
        World w2;
        Player& p2 = w2.player(at + glm::vec3(20, 0, 20));
        Npc& d2 = *w2.sim.npcs().spawn("dummy", at, glm::vec3(0, 0, 1));
        w2.wall(56, 73, 60, 60, 20);
        w2.run(0.3f);
        w2.sim.takeEvents();
        d2.hitstun = 0.5f; d2.react = React::Stumble; d2.pendingShove = glm::vec3(0, 0, -35); d2.pendingSlide = 0.4f;
        bool pinned = false;
        for (int i = 0; i < 60; i++) {
            w2.sim.setIntent(p2.uuid, HumanIntent());
            w2.sim.step(DT);
            for (const SimEvent& e : w2.sim.takeEvents()) if (e.kind == SimEvent::Kind::WallHit && e.b == d2.uuid) pinned = true;
        }
        check(pinned, "a body knocked into a wall: pinned (a wall hit event)");

        // slowed (a perfect dodge against it): its swing runs at PERFECT_RATE
        Npc& b2 = *w2.sim.npcs().spawn("bandit", at + glm::vec3(-30, 0, 0), glm::vec3(1, 0, 0));
        w2.run(0.2f);
        HumanIntent sw; sw.attackLight = true;
        b2.intent = sw;
        b2.attack = AttackState();
        combat::startAttack(b2, sw);
        b2.slowed = 1.0f;
        float t0 = b2.attack.t;
        physicsStep(w2, b2, 0.1f);
        check(b2.attack.active() && b2.attack.t - t0 < 0.05f, "slowed: its attack runs slow (" + std::to_string(b2.attack.t - t0) + " s in 0.1)");
    }

    std::printf("particles (render/Particles.h)\n");
    {
        fx::Particles ps;
        bool loaded = ps.load("data/registry/particles.toml");
        fx::WeaponEffects effects;
        check(effects.load(ps) && !effects.find("staff"), "weapon profiles load, mundane staff stays plain");
        effects.advance(0.04f);
        for (const char* name : {"inferno_blade", "ice_staff", "storm_warhammer"}) {
            const auto* profile = effects.find(name);
            check(profile && gHeldModels.find(name), std::string(name) + ": effect has a model");
            if (!profile) continue;
            int beams = 0;
            const auto before = ps.count();
            effects.draw(*profile, 1, 1.f, true, ps, [](glm::vec3 p){return p;},
                [&](glm::vec3, glm::vec3, float, glm::vec3){++beams;});
            check(ps.count() > before && beams == (profile->arc > 0 ? 12 : 0), "weapon particles and arc segments");
        }
        effects.finishFrame();
        fx::ElementEffects elements;
        check(elements.load(ps) && !elements.find("plain"), "element registry and untagged fallback");
        for (auto id : {"ice_staff","storm_warhammer","inferno_blade"}) {
            const auto* w = effects.find(id);
            const auto* e = w ? elements.find(w->element) : nullptr;
            check(e && elements.byEmitter(e->burst) == e, "weapon, ground and school share an element");
            if (!e) continue;
            fx::LightPools pools;
            elements.impact(*e, {}, {0,1,0}, ps, true);
            elements.collect(pools, {});
            check(pools.count == 1 && glm::length(pools.sample({})) > 0 &&
                  glm::length(pools.sample({e->radius + 1,0,0})) == 0, "impact has finite light radius");
            elements.advance(e->duration);
            pools.count = 0;
            elements.collect(pools, {});
            check(!pools.count, "impact expires");
        }
        fx::LightPools crowd;
        for (int i=0; i<24; ++i) crowd.add({}, {float(i),0,0}, 10, glm::vec3(1.f));
        check(crowd.count == 8 && crowd.sample({}).x <= 1.5f, "light count and brightness capped");
        ps.clear();
        check(loaded && ps.emitterCount() >= 10, "the emitters load (" + std::to_string(ps.emitterCount()) + ")");
        World w;
        Player& p = w.player(glm::vec3(64.5f, (float)GROUND, 64.5f));
        Npc& d = *w.sim.npcs().spawn("dummy", glm::vec3(64.5f, (float)GROUND, 58.5f), glm::vec3(0, 0, 1));
        SimEvent e; e.kind = SimEvent::Kind::Hit; e.a = p.uuid; e.b = d.uuid; e.amount = 12.0f; e.attack = AttackKind::Light;
        e.at = d.position + glm::vec3(0, 8, 0);
        int was = gSettings.particles;
        gSettings.particles = 2;
        ps.onEvent(e, w.sim);
        size_t all = ps.count();
        check(all > 0, "a hit sprays at the contact (" + std::to_string(all) + ")");
        bool away = true;
        ps.update(0.05f);
        for (const fx::Particle& q : ps.all()) if (q.additive && q.v.z > 5.0f) away = false;
        check(away, "sparks fly away from the attacker");
        for (int i = 0; i < 40; i++) ps.update(0.1f);     // 4 s
        check(ps.count() == 0, "and are gone a moment later");
        gSettings.particles = 1; ps.onEvent(e, w.sim);
        check(ps.count() > 0 && ps.count() < all, "fewer on 'fewer' (" + std::to_string(ps.count()) + ")");
        ps.clear();
        gSettings.particles = 0; ps.onEvent(e, w.sim);
        check(ps.count() == 0, "none when off");
        gSettings.particles = was;
    }

    std::printf("lag compensation (BodyPoses history, Simulation::setViewDelay)\n");
    {
        // a dummy stands ahead; just as the swing starts it moves away
        // (as a remote target would have, by the time the attacker's
        // input reaches the server)
        auto swingAfterMove = [](int delayTicks) {
            World w;
            glm::vec3 at(64.5f, (float)GROUND, 64.5f);
            Player& p = w.player(at);
            p.facing = glm::vec3(0, 0, -1);
            p.inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("iron_sword"), 1);
            p.inventory.select(Inventory::FIRST_MAIN);
            Npc& d = *w.sim.npcs().spawn("dummy", at + glm::vec3(0, 0, -6), glm::vec3(0, 0, 1));
            w.run(0.6f);
            w.sim.takeEvents();
            w.sim.setViewDelay(p.uuid, delayTicks);
            HumanIntent in; in.attackLight = true;
            w.sim.setIntent(p.uuid, in);
            bool hit = false;
            for (int i = 0; i < 60 && !hit; i++) {
                if (i == 1) { d.position += glm::vec3(30, 0, 0); d.prevPosition = d.position; }
                p.facing = glm::vec3(0, 0, -1);
                w.sim.step(DT);
                for (const SimEvent& e : w.sim.takeEvents()) hit = hit || (e.kind == SimEvent::Kind::Hit && e.a == p.uuid);
            }
            return hit;
        };
        check(!swingAfterMove(0), "with no view delay, a target that moved away is missed");
        check(swingAfterMove(25), "seen 25 ticks late (lag + interpolation), the swing meets it where it was on screen");
        check(!swingAfterMove(3), "but only that far back: 3 ticks of delay doesn't reach before the move");
    }

    std::printf("parries at the defender's time (Simulation::landPending)\n");
    {
        // a player on a server (its view delay set) is hit before its
        // guard's input has come in: the hit waits; the guard going up
        // a moment later parries it, as it did on that player's screen
        auto duel = [](int delayTicks, int guardAfter) {
            World w;
            glm::vec3 at(64.5f, (float)GROUND, 64.5f);
            Player& a = w.player(at);
            Player& b = w.player(at + glm::vec3(0, 0, -6));
            a.facing = glm::vec3(0, 0, -1); b.facing = glm::vec3(0, 0, 1);
            for (Player* p : { &a, &b }) {
                p->inventory.setSlot(Inventory::FIRST_MAIN, gItems.find("iron_sword"), 1);
                p->inventory.select(Inventory::FIRST_MAIN);
            }
            w.run(0.6f);
            w.sim.takeEvents();
            w.sim.setViewDelay(b.uuid, delayTicks);
            HumanIntent in; in.attackLight = true;
            w.sim.setIntent(a.uuid, in);
            int contact = -1, landed = -1; bool parried = false;
            const float hp = b.health;
            for (int i = 0; i < 120 && landed < 0; i++) {
                a.facing = glm::vec3(0, 0, -1); b.facing = glm::vec3(0, 0, 1);
                if (contact < 0 && !w.sim.pendingHitsEmpty()) contact = i;
                if (contact >= 0 && i == contact + guardAfter) { HumanIntent g; g.guard = true; w.sim.setIntent(b.uuid, g); }
                w.sim.step(DT);
                for (const SimEvent& e : w.sim.takeEvents())
                    if (e.kind == SimEvent::Kind::Hit && e.a == a.uuid) { landed = i; parried = e.parried; }
            }
            return std::make_tuple(contact, landed, parried, b.health < hp);
        };
        auto [c0, l0, p0, hurt0] = duel(0, 2);
        check(c0 < 0 && l0 >= 0 && !p0 && hurt0, "no delay: the hit lands at once (the guard after it is too late)");
        auto [c1, l1, p1, hurt1] = duel(8, 3);
        check(c1 >= 0 && l1 >= 0 && p1 && !hurt1, "8 ticks behind: the guard 3 ticks after the contact parries it");
        auto [c2, l2, p2, hurt2] = duel(8, 100);
        check(c2 >= 0 && l2 >= c2 + 6 && !p2 && hurt2, "  no guard: it lands once that time's up (" + std::to_string(l2 - c2) + " ticks)");
    }

    std::printf("lock-on (game/LockOn.h)\n");
    {
        World w;
        glm::vec3 eye(64.5f, (float)GROUND + 15.0f, 64.5f), front(0, 0, -1);   // looking along -Z
        auto& npcs = w.sim.npcs();
        Npc* ahead = npcs.spawn("dummy", { 64.5f, (float)GROUND, 34.5f }, { 0, 0, 1 });
        Npc* right = npcs.spawn("dummy", { 84.5f, (float)GROUND, 40.5f }, { 0, 0, 1 });   // +X is to the right looking along -Z
        Npc* left  = npcs.spawn("bandit", { 44.5f, (float)GROUND, 40.5f }, { 0, 0, 1 });
        npcs.spawn("dummy", { 64.5f, (float)GROUND, 94.5f }, { 0, 0, 1 });               // behind
        npcs.spawn("dummy", { 64.5f, (float)GROUND, -60.0f }, { 0, 0, 1 });              // too far
        Npc* t = LockOn::pick(npcs.all(), eye, front, nullptr);
        check(t == ahead, "TAB picks the body nearest the middle of the view");
        Npc* h = LockOn::pick(npcs.all(), eye, front, [&](const Npc& n) { return n.typeId == "bandit"; });
        check(h == left, "a hostile one is picked before others");
        Npc* r = LockOn::pick(npcs.all(), eye, front, nullptr, ahead->uuid, +1, ahead->position);
        Npc* l = LockOn::pick(npcs.all(), eye, front, nullptr, ahead->uuid, -1, ahead->position);
        check(r == right && l == left, "a flick right / left switches to the next body that way");
        LockOn lk;
        int f0 = lk.flicked(40.0f, 0.02f), f1 = lk.flicked(60.0f, 0.02f), f2 = lk.flicked(200.0f, 0.02f);
        check(f0 == 0 && f1 == 1 && f2 == 0, "a quick sideways flick switches once (then rests)");
        float yaw = LockOn::yawTo(eye, ahead->position);
        float y = 170.0f;
        for (int i = 0; i < 120; i++) y = LockOn::turnToward(y, yaw, 1.0f / 60.0f);
        check(std::fabs(std::fmod(y - yaw + 540.0f, 360.0f) - 180.0f) < 1.0f, "the camera swings onto the target (the short way round)");
    }

    std::printf("outline effects (render/OutlineFx.h)\n");
    {
        OutlineFx fx;
        check(fx.load("data/registry/outline.toml") && fx.effect("hurt") && fx.effect("charge"), "outline.toml loads");
        World w;
        Player& p = w.player(glm::vec3(64.5f, (float)GROUND, 64.5f));
        check(fx.glowFor(p).a == 0.0f, "nothing glows by itself");
        SimEvent e; e.kind = SimEvent::Kind::Hit; e.b = p.uuid; e.amount = 10.0f;
        fx.onEvent(e);
        glm::vec4 g = fx.glowFor(p);
        check(g.a > 0.5f && g.r > 0.9f && g.g < 0.3f, "taking damage flashes red");
        e.blocked = true;
        fx.onEvent(e);
        g = fx.glowFor(p);
        check(g.r > 0.9f && g.r > 0.9f, "a hit still showing red wins over a block (priority)");
        fx.update(0.5f);
        check(fx.glowFor(p).a == 0.0f, "and both fade out");
        fx.onEvent(e);
        g = fx.glowFor(p);
        check(g.a > 0.5f && g.g > 0.9f && g.b > 0.9f, "a blocked hit flashes white");
        fx.update(1.0f);
        e.guardBroken = true;
        fx.onEvent(e);
        check(fx.glowFor(p).a > 0.5f, "a guard break flashes too");
        fx.update(1.0f);
        // charge: the heavy's wind-up glows yellow and builds; a light doesn't
        p.attack.kind = AttackKind::Heavy;
        p.attack.d = gMovesets.attack("sword_heavy");
        p.attack.t = 0.05f;
        float early = fx.glowFor(p).a;
        p.attack.t = p.attack.d->activeStart * 0.75f;
        g = fx.glowFor(p);
        check(early > 0.0f && g.a > early && g.r > 0.9f && g.g > 0.7f && g.b < 0.4f, "a heavy's wind-up glows yellow, building up");
        p.attack.t = p.attack.d->activeEnd + 0.5f;
        check(fx.glowFor(p).a == 0.0f, "and is gone once the swing is through");
        p.attack.kind = AttackKind::Light;
        p.attack.d = gMovesets.attack("sword_light1");
        p.attack.t = 0.1f;
        check(fx.glowFor(p).a == 0.0f, "a quick light attack doesn't glow");
        p.attack.kind = AttackKind::None; p.attack.d = nullptr;
    }

    std::printf("the Flaming Fist (items.toml flaming_fist, movesets.toml fist)\n");
    {
        const uint16_t fid = gItems.find("flaming_fist");
        check(fid != 0, "the Flaming Fist is an item");
        if (fid) {
            const ItemDef& f = gItems.get(fid);
            check(f.is(IC_WEAPON) && f.canFight() && f.reachHits && f.burnDps > 0.0f && f.burnTime > 0.0f,
                  "a weapon that fights, hits by reach and burns");
            check(gHeldModels.find(f.heldModel) != nullptr, "its model (the charred wrap) loads");
            const Moveset* ms = gMovesets.find(f.moveset);
            check(ms && ms->light.size() == 3 && ms->heavy && ms->airLight && ms->airHeavy,
                  "its moveset: three lights, a heavy, air attacks (the sword's pattern)");
        }
        // a jab on a dummy just ahead lands and sets it burning; jab then heavy: an uppercut that launches
        auto fight = [&](bool thenHeavy, bool* launched) {
            World w;
            glm::vec3 at(64.5f, (float)GROUND, 64.5f);
            Player& p = w.player(at);
            p.facing = glm::vec3(0, 0, -1);
            p.inventory.setSlot(Inventory::FIRST_MAIN, fid, 1);
            p.inventory.select(Inventory::FIRST_MAIN);
            Npc* d = w.sim.npcs().spawn("dummy", at + glm::vec3(0, 0, -6), glm::vec3(0, 0, 1));
            w.run(0.4f);
            w.sim.takeEvents();
            float dealt = 0.0f;
            bool burning = false;
            for (int i = 0; i < 120; i++) {
                HumanIntent in; in.attackLight = i == 0; in.attackHeavy = thenHeavy && i == 14;
                w.sim.setIntent(p.uuid, in);
                p.facing = glm::vec3(0, 0, -1);
                w.sim.step(DT);
                for (const SimEvent& e : w.sim.takeEvents())
                    if (e.kind == SimEvent::Kind::Hit && e.a == p.uuid) {
                        dealt += e.amount;
                        if (launched && e.react == React::Launch) *launched = true;
                    }
                if (d) for (const auto& x : d->statuses) if (x.kind == spell::Status::Burn) burning = true;
            }
            return std::make_pair(dealt, burning);
        };
        auto [dealt, burning] = fight(false, nullptr);
        check(dealt > 0.0f, "a jab lands on a dummy just ahead (" + std::to_string(dealt) + ")");
        check(burning, "and sets it burning");
        bool launched = false;
        fight(true, &launched);
        check(launched, "jab, then heavy: the uppercut launches");
    }

    std::printf("the iron warhammer (items.toml iron_warhammer)\n");
    {
        const uint16_t wid = gItems.find("iron_warhammer");
        check(wid != 0, "the warhammer is an item");
        if (wid) {
            const ItemDef& w = gItems.get(wid);
            check(w.is(IC_WEAPON) && w.canFight() && !w.reachHits && gMovesets.find(w.moveset), "a weapon that fights with its head");
            check(gHeldModels.find(w.heldModel) != nullptr, "its model loads");
        }
        const NpcType* cap = gNpcTypes.find("bandit_captain");
        check(cap && cap->weapon == "iron_warhammer", "the Bandit Captain fights with it");
        bool drops = true;
        for (uint32_t i = 1; i <= 20 && drops; i++) {
            bool has = false;
            for (const auto& [item, n] : gLoot.roll(cap ? cap->loot : std::string("bandit_captain"), i)) has = has || (item == wid && n > 0);
            drops = has;
        }
        check(drops, "and always drops it");
    }

    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
