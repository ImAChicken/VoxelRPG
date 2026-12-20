// Headless checks for the first boss (docs/world/dungeons.md step 5): the
// Crypt Lord (npcs.toml crypt_lord, style "boss": npc/States.h
// Combat::bossFight), a giant (Appearance::scale / Human::scale), its
// greatsword (movesets.toml greatsword: sweeps, the slam's shockwave
// a ground effect, the charge as a special), and its second phase.
// The arena (bars, coffins, clearing) is in dungeon_test. Makes a flat
// world in saves/_boss_test and deletes it. Run from the repo root.
#include "TestWorld.h"
#include "server/GameSession.h"
#include "server/ChunkKeeper.h"
#include "character/HeldItemModel.h"
#include "character/CharacterModel.h"
#include "character/CharacterAnimator.h"
#include "game/CombatMoves.h"
#include <cstdio>
#include <filesystem>

using namespace testworld;
namespace fs = std::filesystem;

int main() {
    if (!loadData()) { std::printf("run from the repo root (needs data/registry)\n"); return 1; }
    gStructures.load("data/registry/structures.toml");
    gHeldModels.loadDir("data/models/held");
    const char* NAME = "_boss_test";
    std::error_code ec;
    fs::remove_all(std::string("saves/") + NAME, ec);

    std::printf("a giant\n");
    {
        const LookPreset* lp = gNpcTypes.look("crypt_lord");
        Appearance a = lp ? lp->make(3) : Appearance();
        check(lp && std::fabs(a.scale - 1.6f) < 0.01f, "the crypt_lord look: 1.6 times a person (look_scale)");
        CharacterModel big = CharacterModel::build(a);
        Appearance small = a; small.scale = 1.0f;
        CharacterModel norm = CharacterModel::build(small);
        Pose p;
        std::array<glm::mat4, BONE_COUNT> mb, mn;
        worldBoneMatrices(big, p, glm::vec3(0.0f), mb);
        worldBoneMatrices(norm, p, glm::vec3(0.0f), mn);
        float hb = glm::vec3(mb[B_HEAD][3]).y, hn = glm::vec3(mn[B_HEAD][3]).y;
        check(std::fabs(hb / hn - 1.6f) < 0.02f, "  drawn and hit 1.6 times as big (head at " + std::to_string(hb).substr(0, 4) + " voxels)");
        const uint16_t GS = gItems.find("crypt_greatsword");
        check(GS && gHeldModels.find(gItems.get(GS).heldModel) && gItems.get(GS).moveset == "greatsword", "  with a greatsword to swing");
        const Moveset* m = gMovesets.find("greatsword");
        check(m && m->special("gs_charge") && m->heavy && !m->heavy->grounds.empty() && gGroundEffects.find(m->heavy->grounds[0].id) && m->heavy->blade,
              "  its moves: sweeps, a slam that hits and sends a shockwave, a charge (a special)");
    }

    Simulation sim;
    GameSession session(sim);
    FlatOptions flat; flat.plants = false;
    session.beginNew(NAME, 5, GameMode::Survival, WorldType::Flat, 32, -1, TerrainStyle::NoErosion, WorldGenParams(), flat, false);
    session.buildGenerator();
    session.attach();
    sim.roaming.enabled = false;
    ChunkKeeper keeper(*session.world, session.chunkSource());
    glm::vec3 spawn = glm::vec3(session.gen->spawnPoint(session.world->sizeX(), session.world->sizeZ()));
    keeper.loadNow({ spawn, spawn + glm::vec3(150, 0, 0), spawn + glm::vec3(-150, 0, 0), spawn + glm::vec3(0, 0, 150), spawn + glm::vec3(0, 0, -150) });
    auto tick = [&](int n) { for (int i = 0; i < n; i++) { sim.step(DT); session.tickWorld(DT); } };

    Player& p = sim.addPlayer();
    p.setMode(GameMode::Survival);
    p.position = spawn;
    p.health = p.maxHealth = 100000.0f;
    tick(20);

    Npc* lord = sim.npcs().spawn("crypt_lord", spawn + glm::vec3(0, 0, 70), glm::vec3(0, 0, -1));
    check(lord && lord->type->boss && std::fabs(lord->scale - 1.6f) < 0.01f && std::fabs(lord->radius() - Human::RADIUS * 1.6f) < 0.01f,
          "the Crypt Lord spawns a giant: wider and taller (" + std::to_string(lord ? lord->height : 0).substr(0, 4) + " voxels)");
    check(lord && lord->mass > p.mass * 3.0f, "  and heavy (" + std::to_string((int)(lord ? lord->mass : 0)) + " kg)");
    tick(60);
    check(lord && lord->grounded && std::fabs(lord->position.y - spawn.y) < 1.5f, "  it stands on the ground");

    std::printf("its moves\n");
    {
        // far off: it charges
        bool charged = false;
        float startD = glm::length(lord->position - p.position);
        for (int i = 0; i < 60 * 10 && !charged; i++) {
            p.position = spawn; p.velocity = glm::vec3(0.0f);
            sim.setIntent(p.uuid, HumanIntent());
            tick(1);
            sim.takeEvents();
            charged = lord->attack.active() && lord->attack.d && lord->attack.d->id == "gs_charge";
        }
        check(charged, "from " + std::to_string((int)startD) + " voxels it charges");
        float before = glm::length(glm::vec2(lord->position.x - p.position.x, lord->position.z - p.position.z));
        bool hitByCharge = false;
        for (int i = 0; i < 90; i++) {
            p.position.x = spawn.x; p.position.z = spawn.z;
            tick(1);
            for (auto& e : sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.a == lord->uuid && e.b == p.uuid) hitByCharge = true;
        }
        float after = glm::length(glm::vec2(lord->position.x - p.position.x, lord->position.z - p.position.z));
        std::printf("    %.0f -> %.0f voxels away\n", before, after);
        check(after < before - 15.0f, "  covering ground fast");
        (void)hitByCharge;
    }

    // the slam's shockwave: drive the slam by hand, the target out of the blade's reach
    auto slamAt = [&](float dist, bool jump) {
        lord->attack = AttackState();
        lord->stamina = lord->maxStamina;
        lord->hitstun = 0.0f; lord->move = Human::Move::None;
        p.attack = AttackState(); p.hitstun = 0.0f; p.react = React::None;
        lord->position = spawn + glm::vec3(0, 0, dist);
        lord->prevPosition = lord->position;
        lord->velocity = glm::vec3(0.0f);
        lord->facing = glm::vec3(0, 0, -1);
        p.position = spawn; p.velocity = glm::vec3(0.0f);
        tick(5);
        sim.takeEvents();
        lord->facing = glm::vec3(0, 0, -1);
        combat::beginAttack(*lord, AttackKind::Heavy);
        bool hit = false, quake = false, jumped = false;
        for (int i = 0; i < 150; i++) {
            lord->intent = HumanIntent();
            HumanIntent in;
            // jump as the front gets near
            if (jump && !jumped && !sim.groundEffects().empty() && sim.groundEffects()[0].radius > dist - 30.0f) { in.jump = true; jumped = true; }
            sim.setIntent(p.uuid, in);
            p.position.x = spawn.x; p.position.z = spawn.z;
            lord->position.x = spawn.x; lord->position.z = spawn.z + dist;
            tick(1);
            for (auto& e : sim.takeEvents()) {
                if (e.kind == SimEvent::Kind::Quake && e.a == lord->uuid) quake = true;
                if (e.kind == SimEvent::Kind::Hit && e.a == lord->uuid && e.b == p.uuid) hit = true;
            }
        }
        return std::make_pair(quake, hit);
    };
    {
        auto [quake, hit] = slamAt(40.0f, false);
        check(quake, "the slam sends a shockwave along the ground");
        check(hit, "  it reaches you 40 voxels off, standing");
        auto [q2, hit2] = slamAt(40.0f, true);
        check(q2 && !hit2, "  jump it and it passes under you");
        auto [q3, hit3] = slamAt(80.0f, false);
        check(q3 && !hit3, "  it dies out before 80 voxels");
    }

    std::printf("its second phase\n");
    {
        lord->attack = AttackState();
        lord->position = spawn + glm::vec3(0, 0, 20);
        lord->health = lord->maxHealth * 0.45f;
        sim.setIntent(p.uuid, HumanIntent());
        tick(10);
        check(lord->phaseTwo && lord->attackSpeed > 1.1f, "below half its health: its second phase, faster (" + std::to_string(lord->attackSpeed).substr(0, 4) + "x)");
        // it fights: swings land on a player standing close
        int hits = 0;
        for (int i = 0; i < 60 * 8; i++) {
            p.position = spawn; p.velocity = glm::vec3(0.0f);
            sim.setIntent(p.uuid, HumanIntent());
            tick(1);
            for (auto& e : sim.takeEvents()) if (e.kind == SimEvent::Kind::Hit && e.a == lord->uuid && e.b == p.uuid) hits++;
        }
        check(hits >= 2, "  and it keeps on swinging (" + std::to_string(hits) + " hits in 8 s)");
    }

    // ── the golden poles' bosses: the same fight, each with its own weapon and fires or lightning ──
    struct PoleBoss { const char *id,*weapon,*opener,*eye,*rain; int avatar; float poise,speed2; };
    for (const PoleBoss& B : { PoleBoss{"storm_summoner","storm_warhammer","sw_hammerfall","storm_eye","storm_rain",3,180,1.25f},
                               PoleBoss{"flame_tyrant","inferno_blade","ib_flamefall","inferno_eye","inferno_rain",2,150,1.2f} }) {
    std::printf("%s\n",B.id);
    sim.npcs().removeIf([](const Npc&){return true;});
    p.position=spawn; p.velocity={}; p.health=p.maxHealth;
    Npc* storm=sim.npcs().spawn(B.id,spawn+glm::vec3(0,0,16),glm::vec3(0,0,-1));
    check(storm && storm->type->boss && storm->appearance.isAvatar() && storm->appearance.avatar==B.avatar &&
          std::abs(storm->scale-1.6f)<.001f,std::string(B.id)+" uses a giant creator avatar");
    if (storm) {
        const float two=storm->maxHealth*2/3, three=storm->maxHealth/3;
        check(storm->weaponItem==B.weapon && storm->maxStamina==300 && storm->stamina==300 &&
              storm->maxPoise==B.poise*combat::POISE_SCALE,"  its weapon, stamina and poise");
        auto frame=[&]() {
            p.position=spawn; p.velocity=glm::vec3(0);
            sim.setIntent(p.uuid,HumanIntent());
            tick(1);
        };
        int taunt=0;
        std::string opener;
        for (int i=0;i<360 && opener.empty();i++) {
            frame();
            if (storm->roarLeft>0) ++taunt;
            if (storm->attack.active()) opener=storm->attack.def().id;
        }
        check(taunt>=85 && taunt<=100 && opener==B.opener,std::string("  one opening roar before ")+B.opener);
        CharacterModel giant=CharacterModel::build(storm->appearance);
        CharacterAnimator animator;
        AnimInput input;
        input.roar=.5f;
        const auto& pose=animator.update(giant,input,DT);
        check(pose.rot[B_SHOULDER_R].x<-100 && pose.rot[B_HEAD].x<-15,"roar lifts hammer and head");
        storm->health=two+1; frame();
        check(!storm->phaseTwo,"phase one lasts above two thirds");
        storm->arenaCentre=spawn;
        storm->arenaRadius=110;
        sim.takeEvents();
        storm->health=two; frame();
        check(storm->phaseTwo && !storm->phaseThree && storm->untouchable && !storm->attack.active(),"phase two at two thirds shields and interrupts");
        glm::vec3 anchored=storm->position, facing=storm->facing;
        int eye=gGroundEffects.indexOf(B.eye), rain=gGroundEffects.indexOf(B.rain);
        int start=-1,finish=-1,bolts=0,marks=0,regions=0,hit=0;
        bool still=true,contained=true,protectedAll=true;
        for (int i=1;i<=700;i++) {
            if (i==10 || i==500)
                sim.spellHit(p.uuid,*storm,50,300,true,storm->position,{1,0,0},50,5);
            frame();
            for (const auto& event:sim.takeEvents()) {
                if (event.kind==SimEvent::Kind::Quake && event.ground==eye) { start=i; ++marks; }
                if (event.kind==SimEvent::Kind::GroundActed && event.ground==eye) { finish=i; hit=event.count; }
                if (event.kind==SimEvent::Kind::GroundActed && event.ground==rain) {
                    ++bolts;
                    glm::vec3 delta=event.at-spawn;
                    regions|=1<<((delta.x>0?1:0)+(delta.z>0?2:0));
                    contained &= glm::length(glm::vec2(delta.x,delta.z))<=100.01f;
                }
            }
            still &= storm->position==anchored && storm->facing==facing && !storm->attack.active();
            if (finish>=0) break;
            protectedAll &= storm->untouchable && storm->health==two && !storm->stunned();
        }
        check(still && protectedAll,"boss stays planted and immune through windup and storm");
        check(marks==1 && std::abs(start-60)<=2 && std::abs(finish-start-600)<=2 && hit>0,
              "one second then ten seconds of warning before a damaging strike");
        check(bolts>60 && regions==15 && contained,"rain hits all quadrants inside the arena");
        check(!storm->untouchable && storm->roarLeft>1.5f && storm->attackSpeed==B.speed2,"strike drops shield and begins vulnerable roar");
        sim.spellHit(p.uuid,*storm,20,0,false,storm->position,{1,0,0},0,0);
        check(storm->health<two,"player can punish the roar");
        bool resumed=false,early=false;
        for(int i=0;i<360;i++) {
            frame();
            if (storm->attack.active()) {
                early=i<88 || storm->roarLeft>0;
                resumed=true; break;
            }
        }
        check(resumed && !early,"attacks resume only after the roar");
        storm->health=three; frame();
        check(storm->phaseThree && storm->attackSpeed==1.25f && storm->roarLeft==0,"phase three at one third without repeating the opener");
    }
    }
    session.close();
    fs::remove_all(std::string("saves/") + NAME, ec);
    std::printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
