// Swimming (physics/VoxelPhysics.cpp swimTick; Eddie, 2026-12-21: "players should have to hold a in order not to
// sink"): a pool cut in the flat test world. Run from the repo root.
#include "TestWorld.h"
#include "net/Protocol.h"
#include <cmath>
#include <cstdio>

using namespace testworld;

int main() {
    if (!loadData()) { std::printf("data failed to load\n"); return 1; }
    World w;
    const uint16_t water = gRegistry.getIDByName("water"), air = 0;
    auto fill = [&](int x0, int x1, int z0, int z1, int depth) {
        for (int x = x0; x <= x1; x++)
            for (int z = z0; z <= z1; z++)
                for (int y = GROUND - depth; y < GROUND; y++)
                    if (Chunk* c = w.chunks.getChunk(x / VOXEL_DIM, z / VOXEL_DIM)) c->setBlock(x % VOXEL_DIM, y, z % VOXEL_DIM, water);
        (void)air;
    };
    fill(100, 140, 100, 140, 30);       // a deep pool, its water flush with the ground round it
    fill(20, 60, 20, 30, 6);            // a shallow one, to the knees and thighs
    const float floatY = GROUND - Human::FLOAT_DEPTH * Human::STAND_HEIGHT;

    std::printf("sinking and keeping afloat\n");
    Player& p = w.player(glm::vec3(120.5f, (float)GROUND - 14.0f, 120.5f));
    HumanIntent in;                     // its controls, given every tick (Simulation::setIntent)
    auto tick = [&] { w.sim.setIntent(p.uuid, in); w.sim.step(DT); in.clearOneShots(); };
    auto run = [&](float s) { for (int i = 0; i < (int)(s / DT + 0.5f); i++) tick(); };
    auto until = [&](float s, auto c) { for (int i = 0; i < (int)(s / DT + 0.5f); i++) { tick(); if (c()) return true; } return false; };
    run(0.2f);
    check(p.swimming && std::fabs(p.waterTop - GROUND) < 0.01f, "in the deep pool: swimming, the surface found");
    const float y0 = p.position.y;
    run(2.5f);
    check(p.position.y < y0 - 10.0f, "not holding jump: it sinks (" + std::to_string(y0 - p.position.y) + " voxels in 2.5 s)");
    in.jumpHeld = true;
    const bool up = until(6.0f, [&] { return std::fabs(p.position.y - floatY) < 0.6f; });
    run(1.0f);
    check(up && std::fabs(p.position.y - floatY) < 0.8f, "holding it: up to the surface, head and shoulders out (feet at " +
          std::to_string(p.position.y) + ", afloat at " + std::to_string(floatY) + ")");
    check(p.swimming && !p.grounded, "  and stays afloat");

    std::printf("strokes\n");
    p.position.z = 103.5f;              // (room to swim across)
    in.move = glm::vec2(0.0f, 1.0f);
    run(1.5f);
    const float z0 = p.position.z;
    run(1.0f);
    const float sp = p.position.z - z0;
    check(sp > Human::SWIM_SPEED * 0.8f && sp < Human::SWIM_SPEED * 1.15f, "it swims at its own pace (" + std::to_string(sp) + " vox/s), slower than walking");
    check(std::fabs(p.position.y - floatY) < 1.0f, "  still afloat while swimming");
    in.move = glm::vec2(0.0f);
    in.jump = true; run(0.3f);
    check(p.swimming && p.position.y < floatY + 2.0f, "  a jump press does nothing in the water");

    std::printf("swinging a weapon in the water\n");
    {
        const uint16_t sword = gItems.find("iron_sword");
        p.inventory.add(sword, 1);
        p.inventory.equipFrom(p.inventory.find(sword), EquipSlot::Weapon1);
        p.refreshWeapon();
        // the air's set, slower (Eddie: "the same as the air combat set. Limited moves")
        in.attackLight = true; run(DT * 2.0f);
        const bool began = p.attack.kind == AttackKind::AirLight;
        const float want = began ? p.attack.def().duration : 1.0f;
        float took = 0.0f;
        while (p.attack.active() && took < 8.0f) { run(DT); took += DT; }
        check(began && took > want * 1.3f, "light: the air light, slower than on land (" + std::to_string(took / want) + " times its time)");
        check(p.swimming && std::fabs(p.position.y - floatY) < 1.5f, "  without lifting out of the water");
        in.attackLight = true; run(DT * 2.0f);
        const auto* first = p.attack.d;
        in.attackLight = true;
        const bool chained = until(3.0f, [&] { return p.attack.kind == AttackKind::AirLight && p.attack.d != first; });
        check(chained, "  light again: the air's next");
        until(4.0f, [&] { return !p.attack.active(); });

        // the plunge: down, slower and slower, then spent, in water deep enough (30 under the surface isn't, from the air)
        fill(100, 140, 170, 210, 39);
        auto plunge = [&](float x, float z, float from) {
            in = HumanIntent();
            p.position = glm::vec3(x, from, z); p.velocity = glm::vec3(0.0f); p.attack = AttackState(); p.grounded = false; p.climbedOut = false;
            p.stamina = p.maxStamina;
            if (from < GROUND) in.jumpHeld = true;
            run(DT * 2.0f);
            in.attackHeavy = true;
            struct R { bool began, slammed, slowed = true; float low; } r{ false, false, true, from };
            float last = 1e9f;
            for (int i = 0; i < 300; i++) {
                tick();
                r.began = r.began || p.attack.kind == AttackKind::AirHeavy;
                r.slammed = r.slammed || (p.attack.kind == AttackKind::AirHeavy && p.attack.landed);
                if (p.swimming && p.attack.plunging && p.velocity.y < -1.0f) { r.slowed = r.slowed && -p.velocity.y < last; last = -p.velocity.y; }
                if (r.began && !p.attack.active()) break;
                r.low = std::min(r.low, p.position.y);
            }
            return r;
        };
        const auto deep = plunge(120.5f, 190.5f, GROUND + 25.0f);
        check(deep.began && deep.slowed && !deep.slammed && deep.low < GROUND - 24.0f && deep.low > GROUND - 38.0f,
              "a plunge from the air into deep water: slows and stops " + std::to_string(GROUND - deep.low) + " down, no slam");
        const auto afloat = plunge(120.5f, 190.5f, floatY);
        check(afloat.began && afloat.slowed && !afloat.slammed && afloat.low < floatY - 12.0f, "heavy afloat: a shorter one (" + std::to_string(floatY - afloat.low) + " down)");
        const auto pool = plunge(120.5f, 190.5f, floatY - 14.0f);
        check(pool.began && pool.slammed, "  the bottom in reach: it lands and slams");
        const auto shallow = plunge(40.5f, 25.5f, GROUND + 25.0f);
        check(shallow.began && shallow.slammed, "into shallow water: straight through, and slams");
        in = HumanIntent(); in.jumpHeld = true;
        p.position = glm::vec3(120.5f, floatY, 120.5f); p.velocity = glm::vec3(0.0f); p.attack = AttackState(); p.grounded = false;
        run(1.0f);
    }

    std::printf("aiming in the water\n");
    {
        const RaycastResult in1 = w.physics.raycast(glm::vec3(120.5f, GROUND - 10.0f, 120.5f), glm::vec3(0, -1, 0), 60.0f);
        const RaycastResult in2 = w.physics.raycast(glm::vec3(120.5f, GROUND + 5.0f, 120.5f), glm::vec3(0, -1, 0), 60.0f);
        check(in1.hit && in1.blockID != water && in1.blockPos.y == GROUND - 31, "from under it, through the water to the bottom");
        check(in2.hit && in2.blockID == water, "  from above, the surface (fishing)");
    }

    std::printf("climbing out\n");
    in.move = glm::vec2(1.0f, 0.0f);
    in.jumpHeld = true;
    auto ashore = [&] { return p.grounded && !p.swimming && p.position.y >= GROUND - 0.1f; };
    bool out = until(8.0f, [&] { return ashore() && p.position.x > 141.0f; });
    check(out, "swimming into the bank with jump held: up onto it, standing (at " + std::to_string(p.position.x) + ", " + std::to_string(p.position.y) + ")");
    auto putBack = [&](float x, float z) {
        in = HumanIntent(); in.jumpHeld = true;
        p.position = glm::vec3(x, floatY, z); p.velocity = glm::vec3(0.0f); p.grounded = false; p.climbedOut = false;
        run(0.5f);
    };
    putBack(135.5f, 120.5f);
    in.move = glm::vec2(1.0f, 0.0f); in.jumpHeld = false;
    out = until(4.0f, [&] { return ashore() && p.position.x > 141.0f; });
    check(out, "  without holding jump: swimming at it is enough, before you sink");
    putBack(135.5f, 120.5f);
    in.move = glm::normalize(glm::vec2(1.0f, 1.0f));
    out = until(4.0f, [&] { return ashore() && p.position.x > 141.0f; });
    check(out, "  and at a slant");
    // a shore: a stair of single voxels from the pool's floor up to the ground (x 200 on)
    fill(170, 230, 100, 140, 30);
    for (int x = 200; x <= 230; x++)
        for (int z = 100; z <= 140; z++)
            for (int y = GROUND - 30; y < std::min(GROUND, GROUND - 30 + (x - 199)); y++)
                if (Chunk* c = w.chunks.getChunk(x / VOXEL_DIM, z / VOXEL_DIM)) c->setBlock(x % VOXEL_DIM, y, z % VOXEL_DIM, gRegistry.getIDByName("stone"));
    putBack(190.5f, 120.5f);
    in.move = glm::vec2(1.0f, 0.0f);
    out = until(8.0f, [&] { return ashore() && p.position.x > 228.0f; });
    check(out, "up a sloping shore, afloat (at " + std::to_string(p.position.x) + ", " + std::to_string(p.position.y) + ")");
    in = HumanIntent();
    p.position = glm::vec3(190.5f, (float)GROUND - 29.0f, 120.5f); p.velocity = glm::vec3(0.0f);
    run(1.0f);
    in.move = glm::vec2(1.0f, 0.0f);
    out = until(12.0f, [&] { return ashore() && p.position.x > 228.0f; });
    check(out, "  and along the bottom, never holding it (at " + std::to_string(p.position.x) + ", " + std::to_string(p.position.y) + ")");

    std::printf("wading\n");
    in = HumanIntent();
    p.position = glm::vec3(20.5f, (float)GROUND + 0.5f, 25.5f); p.velocity = glm::vec3(0.0f);
    run(0.5f);
    p.position = glm::vec3(10.5f, (float)GROUND, 25.5f);
    run(0.5f);
    in.move = glm::vec2(1.0f, 0.0f);
    until(4.0f, [&] { return p.position.x > 30.0f && p.grounded; });
    const float x0 = p.position.x;
    run(1.0f);
    const float wade = p.position.x - x0;
    check(!p.swimming && p.waterDepth > 4.0f, "in the shallow pool: wading, not swimming (" + std::to_string(p.waterDepth) + " deep)");
    check(wade < Human::WALK_SPEED * 0.85f && wade > Human::WALK_SPEED * Human::WADE_SLOW * 0.9f,
          "  slowed by the water (" + std::to_string(wade) + " vox/s, " + std::to_string(Human::WALK_SPEED) + " on land)");

    std::printf("an NPC in the water keeps afloat\n");
    {
        Npc* n = w.sim.npcs().spawn("guard", glm::vec3(110.5f, GROUND - 20.0f, 110.5f), glm::vec3(0, 0, 1));
        if (n) {
            n->position = glm::vec3(110.5f, GROUND - 20.0f, 110.5f); n->velocity = glm::vec3(0.0f); n->grounded = false;
            // up from 20 under (no button to hold: NPCs keep afloat on their own); then it may swim off, or climb out
            const bool rose = w.until(4.0f, [&] { return std::fabs(n->position.y - floatY) < 1.0f; });
            check(rose && (n->swimming || n->grounded), "it swims up and floats (feet at " + std::to_string(n->position.y) + ", at " +
                  std::to_string(n->position.x) + ", " + std::to_string(n->position.z) + ")");
            HumanIntent heavy; heavy.attackHeavy = true;
            n->position = glm::vec3(120.5f, floatY, 105.5f); n->velocity = glm::vec3(0.0f); n->grounded = false; n->attack = AttackState(); n->stamina = n->maxStamina;
            w.physics.moveHuman(*n, HumanIntent(), DT);
            w.physics.moveHuman(*n, heavy, DT);
            check(n->attack.kind == AttackKind::AirLight, "  its heavy there is a cut, not a dive to the bottom");
        } else check(false, "an NPC type to spawn");
    }

    std::printf("over the network\n");
    {
        HumanIntent in; in.jumpHeld = true; in.move = glm::vec2(0.0f, 1.0f);
        wire::Writer wr; proto::putIntent(wr, in, nullptr);
        wire::Reader rd(wr.buf);
        HumanIntent back = proto::getIntent(rd);
        check(back.jumpHeld && !back.jump, "jump held goes to the server (Input), apart from a jump press");
    }

    std::printf(failures ? "SOME FAILED\n" : "all passed\n");
    return failures ? 1 : 0;
}
