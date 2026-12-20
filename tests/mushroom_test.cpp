// Headless checks for the mushroom monsters (npcs.toml mushnub,
// mushnub_evolved, mushroom_king): bodies drawn as monster models
// (character/MonsterModel.h). The Mushnubs get about like slimes; the
// King walks and fights with his own swings (Simulation::swingTick),
// never goes limp from a hit, and dies on his own clip. Run from the
// repo root.
#include "TestWorld.h"
#include "character/MonsterAnim.h"
#include <cstdio>

using namespace testworld;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gMonsters.load("data/models/monsters");

    std::printf("the types\n");
    const NpcType* mn = gNpcTypes.find("mushnub");
    const NpcType* ev = gNpcTypes.find("mushnub_evolved");
    const NpcType* kg = gNpcTypes.find("mushroom_king");
    check(mn && ev && kg, "mushnub, mushnub_evolved, mushroom_king are in the registry");
    if (!mn || !ev || !kg) return 1;
    for (const NpcType* t : { mn, ev, kg }) {
        const MonsterModel* m = gMonsters.find(t->model);
        check(m != nullptr, t->id + ": its model (" + t->model + ") is there");
        if (!m) continue;
        bool clips = m->clip(t->clips.idle) >= 0 && m->clip(t->clips.walk) >= 0 && m->clip(t->clips.death) >= 0;
        for (const NpcType::Swing& s : t->swings) {
            clips = clips && m->clip(s.clip) >= 0;
            float last = -1.0f;
            for (const MonsterKey& k : s.poses) {
                const bool ok = m->clip(k.clip) >= 0 && k.at > last && k.at <= s.length + 1e-4f && k.t >= 0.0f && k.t <= m->seconds(m->clip(k.clip)) + 0.01f;
                if (!ok) std::printf("    %s %s: the pose at %.2f (%s %.2f)\n", t->id.c_str(), s.id.c_str(), k.at, k.clip.c_str(), k.t);
                clips = clips && ok; last = k.at;
            }
            bool next = s.next.empty();
            for (const NpcType::Swing& o : t->swings) next = next || o.id == s.next;
            check(next && (s.ground.empty() || gGroundEffects.indexOf(s.ground) >= 0), "  " + s.id + " goes on into a move it has, and its ground effect is there");
        }
        check(clips, "  the clips it names (and its poses) are in the model");
    }
    check(mn->hops && mn->contactDamage > 0.0f && !mn->person(), "a Mushnub hops and hurts by touch, like a slime");
    check(!kg->person() && !kg->hops && kg->swings.size() >= 8, "the King walks and has his swings (" + std::to_string(kg->swings.size()) + ")");

    std::printf("the King's fight\n");
    {
        World w;
        Player& p = w.player(glm::vec3(256, GROUND, 256));
        p.facing = glm::vec3(0, 0, 1);
        w.run(0.3f);
        Npc* k = w.sim.npcs().spawn("mushroom_king", glm::vec3(256, GROUND, 300), glm::vec3(0, 0, -1));
        check(k && k->noRagdoll && std::fabs(k->height - 26.0f) < 0.01f, "spawned big, with no ragdoll");
        if (!k) return 1;
        bool fought = w.until(5.0f, [&] { return k->stateName == "combat"; });
        check(fought, "he sees her and fights");
        float hp = p.health;
        int swings = 0; bool was = false;
        bool hurt = w.until(20.0f, [&] { if (k->swing >= 0 && !was) swings++; was = k->swing >= 0; return p.health < hp; });
        std::printf("    %d swing(s) before one landed; %.0f damage\n", swings, hp - p.health);
        check(hurt && swings > 0, "he closes in and his swing hurts her");

        // her guard raised toward him takes it
        p.health = p.maxHealth;
        const uint16_t SWORD = gItems.find("iron_sword");
        p.inventory.add(SWORD, 1);
        p.inventory.equipFrom(p.inventory.find(SWORD), EquipSlot::Weapon1);
        p.combatStance = true;
        p.refreshWeapon();
        w.run(3.0f);                                    // (up again, if he knocked her down)
        float before = p.health;
        int blocked = 0;
        HumanIntent g; g.guard = true;
        int through = 0;                                // swings that got past it (his spore cloud is no swing)
        w.sim.takeEvents();                             // (what happened before)
        for (int i = 0; i < 60 * 15; i++) {
            glm::vec3 d = k->position - p.position;
            if (glm::length(glm::vec2(d.x, d.z)) > 1e-3f) p.facing = glm::normalize(glm::vec3(d.x, 0, d.z));
            w.sim.setIntent(p.uuid, g);
            p.stamina = p.maxStamina;
            w.sim.step(DT);
            for (const SimEvent& e : w.sim.takeEvents()) {
                if (e.kind == SimEvent::Kind::Hit && e.a == k->uuid && e.blocked) blocked++;
                if (e.kind == SimEvent::Kind::Hit && e.a == k->uuid && !e.blocked && e.attack != AttackKind::Cast) {
                    through++;
                    std::printf("    past her guard: %.0f, swing %s at %.2f\n", e.amount, k->swing >= 0 ? kg->swings[k->swing].id.c_str() : "none", k->swingT);
                }
            }
        }
        (void)before;
        check(blocked > 0 && through == 0, "a guard toward him blocks his swings (" + std::to_string(blocked) + " blocked)");

        // his moves: out of reach he springs (the leap up off the ground and down, a ring left), the
        // rush; close in, his punch and club run on into each other
        {
            std::map<std::string, int> used;
            float top = 0.0f; int rings = 0, was2 = -1; bool opened = false;
            p.guarding = false;
            for (int i = 0; i < 60 * 90; i++) {
                p.health = p.maxHealth; p.stamina = p.maxStamina; k->health = k->maxHealth * 0.4f;
                if (i % 600 == 0) { p.position = k->position + glm::vec3(0, 0, -45); p.velocity = glm::vec3(0); p.ragdoll.reset(); }
                w.sim.setIntent(p.uuid, HumanIntent());
                w.sim.step(DT);
                if (k->swing >= 0 && (k->swing != was2 || k->swingT < DT * 1.5f)) used[kg->swings[k->swing].id]++;
                was2 = k->swing;
                if (k->swing >= 0) opened = opened || kg->swings[k->swing].opening;
                top = std::max(top, k->position.y - (float)GROUND);
                for (const SimEvent& e : w.sim.takeEvents()) if (e.kind == SimEvent::Kind::Quake && e.a == k->uuid) rings++;
            }
            std::string s; for (auto& [id, c] : used) s += id + " " + std::to_string(c) + "  ";
            std::printf("    in 90 s: %s(%.1f up, %d rings)\n", s.c_str(), top, rings);
            check(used["leap"] > 0 && used["leap_again"] > 0 && top > 6.0f && rings > 0, "  he leaps at her, comes down with a shockwave, and under half his health goes straight up again");
            check(used["rush"] > 0 && used["punch"] > 0 && used["club"] > 0 && used["backswing"] > 0 && used["overhead"] > 0, "  he rushes, punches, clubs, swings back and brings it down");
            check(!opened, "  the roar only once, as the fight opened");
            check(k->swing < 0 || k->swingT < 4.0f, "  and no swing hangs");
        }

        // hit hard, he's only pushed: never limp
        bool limp = false;
        for (int i = 0; i < 10; i++) {
            k->hit(k->bodyPoint(0.5f), glm::vec3(0, 0, 1) * 60.0f * k->mass);
            w.sim.step(DT);
            limp = limp || k->ragdoll.isLimp();
        }
        check(!limp && !k->dead(), "hits push him; he never goes limp");
        k->health = 0.0f;
        w.run(0.5f);
        check(k->dead() && !k->ragdoll.isLimp(), "he dies without a ragdoll (his Death clip shows it)");
    }

    std::printf("which clip plays\n");
    {
        const MonsterModel* m = gMonsters.find("mushroomking");
        MonsterAnimator an;
        MonsterAnimInput in;
        for (int i = 0; i < 10; i++) an.update(*m, kg->clips, in, DT);
        check(an.now() == MonsterAnimator::Role::Idle, "standing: Idle");
        in.speed = 9.0f;
        for (int i = 0; i < 10; i++) an.update(*m, kg->clips, in, DT);
        check(an.now() == MonsterAnimator::Role::Walk, "walking: Walk");
        in.attacking = true; in.attackClip = &kg->swings[1].clip; in.attackRate = 0.5f;
        in.sinceHurt = 0.0f;
        an.update(*m, kg->clips, in, DT);
        check(an.now() == MonsterAnimator::Role::Attack, "swinging (even as a hit lands): the swing's clip");
        in.attacking = false;
        for (int i = 0; i < 3; i++) an.update(*m, kg->clips, in, DT);
        check(an.now() == MonsterAnimator::Role::Hit, "hit: HitReact");
        in.motion = true;
        an.update(*m, kg->clips, in, DT);
        check(an.now() == MonsterAnimator::Role::Walk, "  with his motion on he walks on through it (MonsterMotion rocks him instead)");
        in.dead = true;
        an.update(*m, kg->clips, in, DT);
        check(an.now() == MonsterAnimator::Role::Dead, "dead: Death");
    }

    std::printf("his weight (MonsterMotion)\n");
    {
        const MonsterModel* m = gMonsters.find("mushroomking");
        const MonsterMotionDef& d = kg->clips.motion;
        check(d.on && !d.spine.empty() && !d.swing.empty(), "he has it");
        const float sc = 26.0f / m->height();
        MonsterMotion mo; MonsterMotionInput in; in.scale = sc;
        MonsterPose rest, p; m->sample(m->clip("Idle"), 0.0f, true, rest);
        auto tick = [&](float dt) { mo.update(d, in, dt); p = rest; mo.apply(*m, d, p); };
        auto off = [&] {                                        // how far any bone is from the clip's, model units
            std::vector<glm::mat4> a, b; m->globals(rest, a); m->globals(p, b);
            float o = 0; for (size_t i = 0; i < a.size(); i++) o = std::max(o, glm::length(glm::vec3(a[i][3] - b[i][3])));
            return o;
        };
        for (int i = 0; i < 240; i++) tick(DT);
        check(off() < 0.02f && std::fabs(mo.angle()) < 0.01f, "  standing, he's as his clip has him (" + std::to_string(off()) + ")");
        // turned about: swings round, not at once, the chest ahead of the feet, and settles
        in.facing = glm::vec3(1, 0, 0);
        tick(DT);
        const float first = mo.angle();
        for (int i = 0; i < 6; i++) tick(DT);
        const bool leads = mo.chest() > mo.angle() + 0.1f, steps = mo.shuffle() > 1.0f;
        for (int i = 0; i < 120; i++) tick(DT);
        check(first < 0.3f && leads && steps && std::fabs(mo.angle() - 1.5708f) < 0.03f, "  he swings round to a new way, chest first, his feet stepping");
        // off at a run and to a stop: forward, then back
        float fwd = 0, bk = 0;
        in.vel = glm::vec3(30, 0, 0);
        for (int i = 0; i < 30; i++) { in.pos += in.vel * DT; tick(DT); fwd = std::max(fwd, mo.leaning().x); }
        in.vel = glm::vec3(0);
        for (int i = 0; i < 30; i++) { tick(DT); bk = std::min(bk, mo.leaning().x); }
        check(fwd > 0.2f && bk < -0.15f, "  he leans into a start and back out of a stop");
        // sideways: the legs turned that way, the chest still on you; backwards: the walk backwards
        in.vel = glm::vec3(0, 0, 15);
        for (int i = 0; i < 60; i++) { in.pos += in.vel * DT; tick(DT); }
        check(std::fabs(mo.angle() - mo.chest()) > 0.8f && std::fabs(mo.chest() - 1.5708f) < 0.1f, "  sidestepping, his legs go that way and his chest stays");
        in.vel = glm::vec3(-12, 0, 0);
        for (int i = 0; i < 60; i++) { in.pos += in.vel * DT; tick(DT); }
        check(mo.backwards(), "  backing off, his walk runs backwards");
        in.vel = glm::vec3(0);
        for (int i = 0; i < 240; i++) tick(DT);
        in.sinceHurt = 0.0f;
        float rock = 0; tick(DT); for (int i = 0; i < 30; i++) { in.sinceHurt += DT; tick(DT); rock = std::max(rock, off()); }
        for (int i = 0; i < 180; i++) { in.sinceHurt += DT; tick(DT); }
        check(rock > 0.1f && off() < 0.02f, "  a hit rocks him (" + std::to_string(rock) + ") and he settles");
        // down out of the air: squashed, and back
        in.airborne = true; in.vel = glm::vec3(0, -60, 0); for (int i = 0; i < 15; i++) tick(DT);
        in.airborne = false; in.vel = glm::vec3(0);
        float low = 1; for (int i = 0; i < 30; i++) { tick(DT); low = std::min(low, mo.scale().y); }
        for (int i = 0; i < 180; i++) tick(DT);
        check(low < 0.92f && std::fabs(mo.scale().y - 1.0f) < 0.01f, "  landing squashes him to " + std::to_string(low));
        // a slow machine's long frames: nothing blows up
        bool sane = true;
        for (int i = 0; i < 200; i++) {
            in.facing = glm::vec3(std::cos(i * 0.9f), 0, std::sin(i * 0.9f)); in.vel = in.facing * 40.0f; in.pos += in.vel * 0.1f;
            tick(0.1f);
            sane = sane && std::isfinite(off()) && off() < 2.0f;
        }
        check(sane, "  at 10 frames a second too");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
