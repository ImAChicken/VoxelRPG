// Headless checks for the wolves (npcs.toml wolf, wolf_blade and the rune
// wolves): their moves (swings picked by distance, the pounce's leap: npc/
// NpcTypes.h Swing range and leap, Simulation::swingTick), their packs
// (spawn_pack: NpcManager::spawnPack), the rune wolves' model (tools/
// import_monster.py --runes: the glyphs and the eyes tagged) and casting,
// and what a wolf leaves (loot.toml wolf, wolf_blade). Run from the repo root.
#include "TestWorld.h"
#include <cstdio>
#include <map>
#include <set>

using namespace testworld;

static int swingIndex(const NpcType* t, const std::string& clip, bool hits) {
    for (size_t i = 0; i < t->swings.size(); i++)
        if (t->swings[i].clip == clip && t->swings[i].hits == hits) return (int)i;
    return -1;
}

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gMonsters.load("data/models/monsters");

    std::printf("the types\n");
    const NpcType* wolf = gNpcTypes.find("wolf");
    const NpcType* blade = gNpcTypes.find("wolf_blade");
    check(wolf && blade, "wolf and wolf_blade are in the registry");
    if (!wolf || !blade) return 1;
    const char* runeIds[RUNE_COUNT] = { "wolf_rune_fire", "wolf_rune_frost", "wolf_rune_storm", "wolf_rune_nature" };
    std::vector<const NpcType*> all = { wolf, blade };
    for (int r = 0; r < RUNE_COUNT; r++) {
        const NpcType* t = gNpcTypes.find(runeIds[r]);
        check(t && t->rune == r && t->model == "wolf_rune" && !t->casts.empty(),
              std::string(runeIds[r]) + ": the " + RUNE_NAMES[r] + " rune, the rune model, spells to cast");
        if (!t) return 1;
        for (const NpcType::Cast& c : t->casts) check(gSpells.attack(c.spell) != nullptr, "  casts " + c.spell + " (spells.toml)");
        all.push_back(t);
    }
    for (const NpcType* t : all) {
        const MonsterModel* m = gMonsters.find(t->model);
        bool clips = m && m->clip(t->clips.idle) >= 0 && m->clip(t->clips.walk) >= 0 && m->clip(t->clips.death) >= 0 &&
                     (t->clips.cast.empty() || m->clip(t->clips.cast) >= 0);
        for (const NpcType::Swing& s : t->swings) clips = clips && m && m->clip(s.clip) >= 0;
        check(clips, t->id + ": its model and every clip it names");
        check(t->loot == "wolf" || t->loot == "wolf_blade", "  it leaves a wolf's loot (" + t->loot + ")");
    }
    const int pounce = swingIndex(wolf, "Gallop_Jump", true);
    const int hop = swingIndex(wolf, "Gallop_Jump", false);
    check(pounce >= 0 && wolf->swings[pounce].rangeMin > 0.0f && wolf->swings[pounce].leapLift > 0.0f && wolf->swings[pounce].knockdown,
          "the wolf's pounce: picked from out of reach, a leap up, can knock you down");
    check(hop >= 0 && wolf->swings[hop].leapSpeed < 0.0f && wolf->swings[hop].maxRange() <= 12.0f, "its hop back: no blow, backwards, only up close");
    check(swingIndex(blade, "Gallop_Jump", true) >= 0 && !blade->swings[swingIndex(blade, "Gallop_Jump", true)].leapAim,
          "the Bladefang's dash cut: a leap that carries on past you");

    std::printf("the rune model\n");
    {
        // (painted on, not built on: the rune model is the wolf with its forehead and eyes tagged)
        const MonsterModel* m = gMonsters.find("wolf_rune");
        const MonsterModel* w = gMonsters.find("wolf");
        check(m && w && m->verts.size() == w->verts.size(), "wolf_rune.vmon is the wolf, nothing added");
        if (m && w) {
            int head = -1;
            for (size_t i = 0; i < m->bones.size(); i++) if (m->bones[i].name == "Head") head = (int)i;
            std::map<int, int> tags;
            bool onHead = true, same = true;
            int covered = 0;
            for (size_t i = 0; i < m->verts.size(); i++) {
                const MonsterVertex& v = m->verts[i];
                tags[v.pad1]++;
                same = same && v.x == w->verts[i].x && v.r == w->verts[i].r;
                if (v.pad1 == 2) onHead = onHead && v.bone[0] == head;
            }
            check(same, "  the same mesh and colours");
            check(tags[1] > 0 && tags[2] > 0 && tags.size() == 3, "its eyes and its forehead's canvas tagged (" + std::to_string(tags[1] / 3) +
                  " eye triangles, " + std::to_string(tags[2] / 3) + " canvas)");
            check(onHead && head >= 0, "  the canvas rides its head");
            // every lit cell of every glyph lands on the canvas (some canvas face under it, near the skin)
            const NpcType* t = gNpcTypes.find("wolf_rune_fire");
            glm::vec3 N = glm::normalize(glm::cross(t->runeRight, t->runeUp));
            if (N.y < 0.0f) N = -N;
            int cells = 0;
            for (int g = 0; g < RUNE_COUNT; g++)
                for (int y = 0; y < 7; y++)
                    for (int x = 0; x < 7; x++) {
                        if (!((RUNE_GLYPHS[g][y] >> x) & 1)) continue;
                        cells++;
                        glm::vec3 c = t->runeAt + t->runeRight * ((x - 3.0f + 0.2f) * t->runeCell) + t->runeUp * ((3.0f - y + 0.15f) * t->runeCell);   // (off the head's middle seam)
                        bool hit = false;
                        for (size_t i = 0; i + 2 < m->verts.size() && !hit; i += 3) {
                            if (m->verts[i].pad1 != 2) continue;
                            glm::vec3 a(m->verts[i].x, m->verts[i].y, m->verts[i].z), b(m->verts[i + 1].x, m->verts[i + 1].y, m->verts[i + 1].z),
                                      d(m->verts[i + 2].x, m->verts[i + 2].y, m->verts[i + 2].z);
                            // down the canvas's normal through the cell's middle: inside the triangle?
                            glm::vec3 n = glm::cross(b - a, d - a);
                            float den = glm::dot(n, N);
                            if (std::fabs(den) < 1e-6f) continue;
                            float s = glm::dot(n, a - c) / den;
                            if (std::fabs(s) > t->runeCell * 4.0f) continue;
                            glm::vec3 q = c + N * s;
                            glm::vec3 c1 = glm::cross(b - a, q - a), c2 = glm::cross(d - b, q - b), c3 = glm::cross(a - d, q - d);
                            hit = glm::dot(c1, n) >= 0 && glm::dot(c2, n) >= 0 && glm::dot(c3, n) >= 0;
                        }
                        covered += hit;
                    }
            check(covered == cells, "every glyph's cells land on the canvas (" + std::to_string(covered) + " of " + std::to_string(cells) + ")");
            bool plain = true;
            for (const MonsterVertex& v : w->verts) plain = plain && v.pad1 == 0;
            check(plain, "the plain wolf has no tags");
        }
    }

    std::printf("packs\n");
    {
        World w;
        std::set<std::string> rest;
        bool mix = true, homes = true, lead = true;
        for (uint32_t s = 1; s <= 40; s++) {
            auto pack = w.sim.npcs().spawnPack("wolf", glm::vec3(256, GROUND, 256), glm::vec3(0, 0, 1), s);
            std::map<std::string, int> kinds;
            for (Npc* n : pack) {
                kinds[n->typeId]++;
                homes = homes && glm::length(n->home - pack[0]->home) < 0.01f;
                if (n->typeId != "wolf" && n->typeId != "wolf_blade") rest.insert(n->typeId);
            }
            int others = (int)pack.size() - kinds["wolf"] - kinds["wolf_blade"];
            mix = mix && pack.size() >= 5 && pack.size() <= 7 && kinds["wolf"] == 3 && kinds["wolf_blade"] == 1 && others >= 1;
            lead = lead && !pack.empty() && pack[0]->typeId == "wolf_blade";
        }
        check(mix, "spawnpack wolf: 3 wolves, a Bladefang, and 1 to 3 more");
        check(rest.size() == RUNE_COUNT, "  the rest rune wolves, of every kind (" + std::to_string(rest.size()) + " kinds in 40 packs)");
        check(lead, "  the Bladefang leads, in the middle");
        check(homes, "  the pack shares a home (they wander together)");
        auto blades = w.sim.npcs().spawnPack("wolf_blade", glm::vec3(256, GROUND, 256), glm::vec3(0, 0, 1), 7);
        int bw = 0; for (Npc* n : blades) bw += n->typeId == "wolf";
        check(bw == 3 && blades.size() >= 5, "spawnpack wolf_blade: the same pack");
        auto alone = w.sim.npcs().spawnPack("dummy", glm::vec3(256, GROUND, 256), glm::vec3(0, 0, 1), 3);
        check(alone.size() == 1, "a kind with no spawn_pack: one alone");
    }

    std::printf("how it moves (character/MonsterMotion.h, on four legs)\n");
    {
        bool all4 = true, poses = true;
        for (const NpcType* t : all) {
            all4 = all4 && t->clips.motion.on && t->clips.motion.four && t->accel > 0.0f && !t->clips.wary.empty();
            const MonsterModel* m = gMonsters.find(t->model);
            for (const auto& sw : t->swings) {
                poses = poses && m && !sw.poses.empty() && sw.poses.back().at <= sw.length + 1e-3f;
                for (const MonsterKey& k : sw.poses) poses = poses && m && m->clip(k.clip) >= 0;
            }
            for (const std::string& b : t->clips.motion.swing) {
                bool is = false; if (m) for (const auto& x : m->bones) is = is || x.name == b;
                poses = poses && is;
            }
        }
        check(all4, "every wolf has weight, a stance for a fight, and takes a moment to get going");
        check(poses, "  its moves posed from clips its model has");
        const MonsterModel* m = gMonsters.find("wolf");
        const MonsterMotionDef& d = wolf->clips.motion;
        MonsterMotion mo; MonsterMotionInput in; in.scale = 11.0f / m->height();
        MonsterPose rest, p; m->sample(m->clip("Idle"), 0.0f, true, rest);
        auto tick = [&](int n) { for (int i = 0; i < n; i++) { in.pos += in.vel * DT; mo.update(d, in, DT); p = rest; mo.apply(*m, d, p); } };
        int head = -1; for (size_t i = 0; i < m->bones.size(); i++) if (m->bones[i].name == "Head") head = (int)i;
        auto nose = [&] {                                   // which way its head is from its body, in the world
            std::vector<glm::mat4> g; m->globals(p, g);
            const glm::vec3 h = glm::vec3(mo.root(glm::vec3(0), in.scale) * g[(size_t)head][3]);
            return std::atan2(h.x, h.z);
        };
        tick(60);
        // round its prey: facing it (+z), running to +x: the body goes where it runs, the head stays toward the prey
        in.vel = glm::vec3(30, 0, 0); tick(60);
        check(std::fabs(mo.angle() - 1.5708f) < 0.1f && nose() < 1.45f, "running round you its body points the way it runs, its head kept toward you");
        // a turn: banked into it
        float bank = 0; for (int i = 0; i < 40; i++) { const float a = 1.5708f - i * 0.06f; in.vel = glm::vec3(std::sin(a), 0, std::cos(a)) * 35.0f; in.facing = glm::normalize(in.vel); tick(1); bank = std::min(bank, mo.tilting().y); }
        check(bank < -0.06f, "  it banks into a turn (" + std::to_string(bank) + ")");
        in.vel = glm::vec3(0); in.facing = glm::vec3(0, 0, 1); tick(240);
        check(glm::length(mo.tilting()) < 0.01f && std::fabs(mo.angle()) < 0.02f, "  and stands level again");
        in.slope = glm::vec2(0.5f, 0.0f); tick(120);
        check(mo.tilting().x < -0.4f && mo.tilting().x > -0.55f, "  on a hill it lies along the slope");
        in.airborne = true; in.slope = glm::vec2(0.0f); in.vel = glm::vec3(0, 15, 40); tick(10); const float up = mo.tilting().x;
        in.vel = glm::vec3(0, -15, 40); tick(25);
        check(up < 0.0f && mo.tilting().x > 0.05f, "  nose up as it springs, down as it lands");
    }

    std::printf("the hunt\n");
    {
        // four wolves round her: they ring her, go round together, and dart
        // in one at a time, running back out after
        World w;
        Player& p = w.player(glm::vec3(256, GROUND, 256));
        w.run(0.3f);
        std::vector<Npc*> pack;
        for (int i = 0; i < 4; i++) {
            float a = 0.6f * i;
            if (Npc* n = w.sim.npcs().spawn("wolf", glm::vec3(256 + std::cos(a) * 40.0f, GROUND, 256 + std::sin(a) * 40.0f), glm::vec3(0, 0, -1))) pack.push_back(n);
        }
        check(wolf->hunt && wolf->attackers == 1, "wolves hunt (style \"hunt\"): one at a time");
        auto angleOf = [&](const Npc* n) { return std::atan2(n->position.z - p.position.z, n->position.x - p.position.x); };
        int most = 0, attacks = 0, backOut = 0, outs = 0;
        std::vector<int> swingWas(pack.size(), -1);
        std::vector<float> since(pack.size(), -1.0f);
        float turned = 0.0f, spreadMin = 9.0f;
        std::vector<float> last(pack.size(), 0.0f);
        bool haveLast = false;
        float t = 0.0f;
        w.until(24.0f, [&] {
            p.health = p.maxHealth; t += DT;
            int now = 0;
            for (size_t i = 0; i < pack.size(); i++) {
                Npc* n = pack[i];
                now += n->swing >= 0;
                if (n->swing >= 0 && swingWas[i] < 0) { attacks++; since[i] = 0.0f; }
                if (since[i] >= 0.0f) {
                    since[i] += DT;
                    float d = glm::length(glm::vec2(n->position.x - p.position.x, n->position.z - p.position.z));
                    if (n->swing < 0 && d > wolf->holdDist * 0.7f) { backOut++; since[i] = -1.0f; }
                    else if (since[i] > 4.0f) { outs++; since[i] = -1.0f; }
                }
                swingWas[i] = n->swing;
            }
            most = std::max(most, now);
            if (t > 6.0f) {
                // the ring: how far round they've gone, the way they go, and how evenly they're spread
                float sum = 0.0f;
                for (size_t i = 0; i < pack.size(); i++) {
                    float a = angleOf(pack[i]);
                    if (haveLast) sum += std::remainder(a - last[i], 6.2831853f);
                    last[i] = a;
                }
                if (haveLast) turned += sum / pack.size();
                haveLast = true;
                std::vector<float> as;
                for (Npc* n : pack) if (n->swing < 0) as.push_back(angleOf(n));
                std::sort(as.begin(), as.end());
                for (size_t i = 0; i + 1 < as.size(); i++) spreadMin = std::min(spreadMin, as[i + 1] - as[i]);
            }
            return false;
        });
        std::printf("    %d attacks, at most %d at once; back out to the ring after %d (%d didn't); the ring turned %.1f rad, closest two %.2f rad apart\n",
                    attacks, most, backOut, outs, turned, spreadMin);
        check(attacks >= 3 && most <= 1, "they take turns: one darting in at a time");
        check(backOut >= attacks - 1 && backOut > outs, "  after a turn, back out to the ring");
        check(std::fabs(turned) > 2.0f, "the ring goes round her");
        check(spreadMin > 0.25f, "  spread round her, not bunched");
    }

    std::printf("the pounce\n");
    {
        // (running in, a wolf pounces more often than not: a fresh world a try
        // until one does, watching its first swing)
        bool sprang = false;
        float carried = 0.0f, rose = 0.0f, left = 1e9f;
        for (int attempt = 0; attempt < 10 && !sprang; attempt++) {
            World w;
            Player& p = w.player(glm::vec3(256, GROUND, 256));
            w.run(0.3f + 0.17f * attempt);
            Npc* n = w.sim.npcs().spawn("wolf", glm::vec3(256, GROUND, 284), glm::vec3(0, 0, -1));
            if (!n) return 1;
            glm::vec3 from(0.0f);
            float topY = 0.0f;
            bool other = false;
            w.until(12.0f, [&] {
                p.health = p.maxHealth;
                if (n->swing >= 0 && n->swing != pounce) { other = true; return true; }
                if (n->swing == pounce && n->swingT < 0.05f) { from = n->position; topY = from.y; }
                if (n->swing == pounce) topY = std::max(topY, n->position.y);
                if (n->swing == pounce && n->swingDone) {
                    sprang = true;
                    carried = glm::length(glm::vec2(n->position.x - from.x, n->position.z - from.z));
                    rose = topY - from.y;
                    left = glm::length(glm::vec2(n->position.x - p.position.x, n->position.z - p.position.z));
                    return true;
                }
                return false;
            });
            std::printf("    try %d: %s\n", attempt + 1, sprang ? "a pounce" : other ? "walked in" : "nothing");
        }
        std::printf("    carried %.1f vox, rose %.1f, landed %.1f from her\n", carried, rose, left);
        check(sprang, "running in from out of reach, it pounces");
        check(carried > 10.0f && rose > 3.0f, "  a leap: through the air, most of the way");
        check(left < wolf->swings[pounce].reach + Human::RADIUS, "  landing in reach of her");
    }

    std::printf("the hop back\n");
    {
        // (which swing it picks up close is chance: here the hop itself, started by hand)
        World w;
        Player& p = w.player(glm::vec3(256, GROUND, 256));
        w.run(0.3f);
        Npc* n = w.sim.npcs().spawn("wolf", glm::vec3(256, GROUND, 263), glm::vec3(0, 0, -1));
        if (!n) return 1;
        w.run(0.2f);
        n->facing = glm::vec3(0, 0, -1);
        n->swing = hop; n->swingT = 0.0f; n->swingDone = false; n->swingLeapt = false;
        glm::vec3 from = n->position;
        float top = from.y;
        w.until(1.0f, [&] { p.health = p.maxHealth; top = std::max(top, n->position.y); return n->swing < 0; });
        float back = n->position.z - from.z;
        std::printf("    hopped %.1f vox back, %.1f up\n", back, top - from.y);
        check(back > 4.0f && top - from.y > 0.3f, "its hop back: up and away from her, no blow");
        bool pickable = false;
        for (const NpcType::Swing& sw : wolf->swings) pickable = pickable || (&sw == &wolf->swings[hop] && sw.maxRange() >= 11.0f);
        check(pickable, "  picked up close (in reach of a bite)");
    }

    std::printf("a rune wolf casts\n");
    {
        World w;
        Player& p = w.player(glm::vec3(256, GROUND, 256));
        w.run(0.3f);
        Npc* n = w.sim.npcs().spawn("wolf_rune_fire", glm::vec3(256, GROUND, 290), glm::vec3(0, 0, -1));
        if (!n) return 1;
        bool cast = false, bolt = false;
        w.until(15.0f, [&] {
            p.health = p.maxHealth;
            cast = cast || (n->attack.active() && n->attack.kind == AttackKind::Cast);
            bolt = bolt || !w.sim.spells().bolts().empty();
            return cast && bolt;
        });
        check(cast, "Emberfang casts at her from range");
        check(bolt, "  a firebolt flies");
    }

    std::printf("what a wolf leaves\n");
    {
        const uint16_t PELT = gItems.find("wolf_pelt"), MEAT = gItems.find("wolf_meat"), BONE = gItems.find("bone"),
                       SWORD = gItems.find("iron_sword"), ROAST = gItems.find("roasted_wolf_meat");
        check(PELT && MEAT && BONE && ROAST, "wolf_pelt, wolf_meat, roasted_wolf_meat and bone are items");
        check(gItems.get(MEAT).roastsTo == "roasted_wolf_meat" && gItems.get(ROAST).meal(), "  the meat roasts into a meal");
        bool pelts = true, meatOk = true, boneOk = true, noSword = true;
        std::set<int> meats, bones;
        for (uint32_t s = 1; s <= 300; s++) {
            std::map<uint16_t, int> got;
            for (auto& [id, c] : gLoot.roll("wolf", s)) got[id] += c;
            pelts = pelts && got[PELT] == 1;
            meatOk = meatOk && got[MEAT] >= 0 && got[MEAT] <= 2; meats.insert(got[MEAT]);
            boneOk = boneOk && got[BONE] >= 0 && got[BONE] <= 1; bones.insert(got[BONE]);
            noSword = noSword && got[SWORD] == 0;
        }
        check(pelts, "a pelt, every time");
        check(meatOk && meats.size() == 3, "0 to 2 wolf meat");
        check(boneOk && bones.size() == 2, "0 or 1 bone");
        check(noSword, "no sword from a plain wolf");
        int swords = 0, bladePelts = 0;
        for (uint32_t s = 1; s <= 1000; s++) {
            std::map<uint16_t, int> got;
            for (auto& [id, c] : gLoot.roll("wolf_blade", s)) got[id] += c;
            swords += got[SWORD] > 0; bladePelts += got[PELT] == 1;
        }
        std::printf("    the Bladefang: its sword %d times in 1000\n", swords);
        check(bladePelts == 1000 && swords > 40 && swords < 220, "the Bladefang: a wolf's, and its sword now and then (a low chance)");
    }

    std::printf("%s\n", failures ? "SOME FAILED" : "all passed");
    return failures ? 1 : 0;
}
