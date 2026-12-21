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
    in.attackLight = true; run(0.1f);
    check(!p.attack.active(), "  nor an attack");

    std::printf("climbing out\n");
    in.move = glm::vec2(1.0f, 0.0f);
    in.jumpHeld = true;
    const bool out = until(8.0f, [&] { return p.grounded && !p.swimming && p.position.x > 141.0f && p.position.y >= GROUND - 0.1f; });
    check(out, "swimming into the bank with jump held: up onto it, standing (at " + std::to_string(p.position.x) + ", " + std::to_string(p.position.y) + ")");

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
