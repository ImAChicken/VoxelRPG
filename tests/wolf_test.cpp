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
        const MonsterModel* m = gMonsters.find("wolf_rune");
        check(m != nullptr, "wolf_rune.vmon is there");
        if (m) {
            int head = -1;
            for (size_t i = 0; i < m->bones.size(); i++) if (m->bones[i].name == "Head") head = (int)i;
            std::map<int, int> tags;
            bool onHead = true;
            glm::vec3 eyeMid(0.0f), runeMid(0.0f); int ne = 0, nr = 0;
            for (const MonsterVertex& v : m->verts) {
                tags[v.pad1]++;
                if (v.pad1 >= 2) { onHead = onHead && v.bone[0] == head && v.weight[0] == 255; runeMid += glm::vec3(v.x, v.y, v.z); nr++; }
                if (v.pad1 == 1) { eyeMid += glm::vec3(v.x, v.y, v.z); ne++; }
            }
            check(tags[1] > 0, "its eyes are tagged (" + std::to_string(tags[1] / 3) + " triangles)");
            bool every = true;
            for (int r = 0; r < RUNE_COUNT; r++) every = every && tags[2 + r] > 0;
            check(every && tags.size() == 2 + RUNE_COUNT, "a glyph for each rune, nothing else tagged");
            check(onHead && head >= 0, "the glyphs ride its head");
            if (ne && nr) {
                eyeMid /= (float)ne; runeMid /= (float)nr;
                check(runeMid.y > eyeMid.y && std::fabs(runeMid.x) < 0.05f && std::fabs(runeMid.z - eyeMid.z) < 0.4f,
                      "the glyphs sit on its forehead, above and between its eyes");
            }
            const MonsterModel* w = gMonsters.find("wolf");
            bool plain = w != nullptr;
            if (w) for (const MonsterVertex& v : w->verts) plain = plain && v.pad1 == 0;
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
        World w;
        Player& p = w.player(glm::vec3(256, GROUND, 256));
        w.run(0.3f);
        Npc* n = w.sim.npcs().spawn("wolf", glm::vec3(256, GROUND, 262), glm::vec3(0, 0, -1));
        if (!n) return 1;
        glm::vec3 from(0.0f);
        bool backed = false;
        w.until(40.0f, [&] {
            p.health = p.maxHealth;
            if (n->swing == hop && n->swingT < 0.05f) from = n->position;
            if (n->swing == hop && n->swingT > 0.6f) {
                backed = glm::length(glm::vec2(n->position.x - p.position.x, n->position.z - p.position.z)) >
                         glm::length(glm::vec2(from.x - p.position.x, from.z - p.position.z)) + 3.0f;
                return true;
            }
            return false;
        });
        check(backed, "up close, now and then it hops back away from her");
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
