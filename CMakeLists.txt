cmake_minimum_required(VERSION 3.25)
project(VoxelRPG VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(MSVC)
    add_compile_options(/std:c++17 /bigobj)   # /bigobj: main.cpp has more sections than a plain .obj allows
endif()

# C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Output binaries here
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Fetch dependencies automatically
include(FetchContent)

FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
)

FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.1
)

FetchContent_Declare(
    tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG        v3.4.0
)

# ozz-animation: skeletal animation clips (character/AnimClips.h).
# Only the runtime is built for the game; the glTF importer
# (gltf2ozz, to add new animation packs) with VOXELRPG_ANIM_TOOLS.
FetchContent_Declare(
    ozz
    GIT_REPOSITORY https://github.com/guillaumeblanc/ozz-animation.git
    GIT_TAG        0.16.0
)
option(VOXELRPG_ANIM_TOOLS "Build gltf2ozz, to convert new animation packs (tools/import_animations.md)" OFF)
set(ozz_build_tools ${VOXELRPG_ANIM_TOOLS} CACHE BOOL "" FORCE)
set(ozz_build_gltf ${VOXELRPG_ANIM_TOOLS} CACHE BOOL "" FORCE)
set(ozz_build_fbx OFF CACHE BOOL "" FORCE)
set(ozz_build_samples OFF CACHE BOOL "" FORCE)
set(ozz_build_howtos OFF CACHE BOOL "" FORCE)
set(ozz_build_tests OFF CACHE BOOL "" FORCE)
set(ozz_build_postfix OFF CACHE BOOL "" FORCE)
set(ozz_build_msvc_rt_dll OFF CACHE BOOL "" FORCE)   # static C runtime (/MT), like the game (line 4)

# ENet: UDP networking between the server and clients
# (net/EnetTransport.cpp is the only file that includes it)
FetchContent_Declare(
    enet
    GIT_REPOSITORY https://github.com/lsalzman/enet.git
    GIT_TAG        v1.3.18
)

# miniaudio: the sound device and mixing in the game (audio/AudioEngine.cpp
# is the only file that compiles it; the synths and acoustics are plain
# headers the tests use too). One header, no CMake project of its own:
# only fetched, never built as a subproject.
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG        0.11.21
)

FetchContent_MakeAvailable(glfw glm tomlplusplus ozz enet miniaudio)

# Find OpenGL
find_package(OpenGL REQUIRED)

# Threads — chunk generation and meshing run on worker threads
find_package(Threads REQUIRED)

# ── The core: the world and the simulation, no graphics ──
# Shared by the game, the headless server and the tests. Only
# sources that never touch OpenGL or the window go here.
set(CORE_SOURCES
    src/lz4/lz4.c
    src/noise/FastNoiseLite.cpp
    src/voxel/VoxelRegistry.cpp
    src/world/WorldSaveManage.cpp
    src/game/ItemRegistry.cpp
    src/game/Respawn.cpp
    src/game/StructureRegistry.cpp
    src/character/AnimClips.cpp
    src/chunk/ChunkLoader.cpp
    src/net/EnetTransport.cpp
    src/app/CrashReport.cpp
    src/app/Threads.cpp
    src/vendor/stb_image.cpp
    # The engine's function bodies, moved out of their headers (tools/outline_header.py, 2026-12-16): each header's
    # big functions compile once, in its .cpp, rather than in main.cpp and every test. Headers whose includes reach
    # OpenGL, GLFW or miniaudio keep theirs in the game (CMake finds those .cpp files itself)
    src/audio/Sfx.cpp
    src/audio/SoundDirector.cpp
    src/audio/VoiceSynth.cpp
    src/character/Avatar.cpp
    src/character/AvatarPieces.cpp
    src/character/CharacterAnimator.cpp
    src/character/CharacterModel.cpp
    src/chunk/TerrainGenerator.cpp
    src/client/ClientWorld.cpp
    src/dungeon/Layout.cpp
    src/dungeon/Run.cpp
    src/dungeon/StarterTiles.cpp
    src/dungeon/Tile.cpp
    src/entity/Player.cpp
    src/game/Blueprint.cpp
    src/game/BuildPlan.cpp
    src/game/Combat.cpp
    src/game/CombatHits.cpp
    src/game/CombatKit.cpp
    src/game/CombatMoves.cpp
    src/game/Commands.cpp
    src/game/DevTools.cpp
    src/game/Fishing.cpp
    src/game/HomeGen.cpp
    src/game/Inventory.cpp
    src/game/MusicPlayer.cpp
    src/game/Portals.cpp
    src/game/RoadPlots.cpp
    src/game/RoadVillage.cpp
    src/game/Spells.cpp
    src/game/DropKinds.cpp
    src/game/GroundEffects.cpp
    src/game/Village.cpp
    src/game/Villagers.cpp
    src/game/WorldActions.cpp src/game/Wake.cpp
    src/net/Protocol.cpp
    src/npc/Encounters.cpp
    src/npc/NpcManager.cpp
    src/npc/Serpent.cpp src/npc/Viper.cpp src/npc/ViperBall.cpp src/npc/ViperSwarm.cpp
    src/npc/NpcTypes.cpp
    src/npc/Pathfinder.cpp
    src/npc/Routine.cpp
    src/npc/States.cpp
    src/physics/Ragdoll.cpp
    src/physics/RigidVoxelBody.cpp
    src/physics/VoxelPhysics.cpp
    src/render/ImpostorBake.cpp
    src/render/Particles.cpp
    src/server/GameSession.cpp src/server/LanHost.cpp src/app/ChildProcess.cpp src/net/LanAddress.cpp
    src/sim/Atv.cpp
    src/sim/Roaming.cpp
    src/sim/Simulation.cpp src/sim/SimulationSwarm.cpp src/sim/SimulationWisp.cpp
    src/sim/SpellSystem.cpp
    src/ui/WorldMap.cpp
    src/world/Corruption.cpp
    src/world/TrailSpawns.cpp
    src/world/Decorations.cpp
    src/world/Farms.cpp
    src/world/LightBake.cpp
    src/world/PlanManager.cpp
    src/world/RoadVillageBuild.cpp
    src/world/StructureManager.cpp
    src/world/TerrainOps.cpp
    src/world/GroundItems.cpp
    src/world/Woodcutting.cpp
    src/world/WorldEditor.cpp
    src/world/WorldSaveManager.cpp
    src/worldgen/BiomeCollapse.cpp
    src/worldgen/IslandGenerator.cpp
    src/worldgen/PocketCourse.cpp
    src/worldgen/PocketArena.cpp
    src/worldgen/SkyGenerator.cpp
    src/worldgen/SliceChart.cpp
    src/worldgen/SliceChart2.cpp
    src/worldgen/SliceGenerator.cpp
    src/worldgen/StarterGenerator.cpp
    src/worldgen/TerrainBake.cpp
    src/worldgen/ValleyChart.cpp
    src/worldgen/ValleyGenerator.cpp
)
add_library(voxelrpg_core STATIC ${CORE_SOURCES})
target_include_directories(voxelrpg_core PUBLIC src)
target_include_directories(voxelrpg_core PRIVATE ${enet_SOURCE_DIR}/include)
target_link_libraries(voxelrpg_core PRIVATE enet)
if(WIN32)
    target_link_libraries(voxelrpg_core PRIVATE ws2_32 winmm dbghelp)   # dbghelp: crash reports (app/CrashReport.cpp)
endif()
target_link_libraries(voxelrpg_core PUBLIC
    glm::glm
    Threads::Threads
    tomlplusplus::tomlplusplus
    ozz_animation
    ozz_base
)

# ── The game (with its own server for single player) ─────
file(GLOB_RECURSE SOURCES
    "src/*.cpp"
    "src/*.c"
    "src/*.h"
)
foreach(f ${CORE_SOURCES})
    list(REMOVE_ITEM SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/${f})
endforeach()
list(FILTER SOURCES EXCLUDE REGEX "src/server/ServerMain\\.cpp$")

add_executable(VoxelRPG ${SOURCES})

target_include_directories(VoxelRPG PRIVATE
    src
    src/glad/include
    ${miniaudio_SOURCE_DIR}
)

target_link_libraries(VoxelRPG PRIVATE
    voxelrpg_core
    glfw
    OpenGL::GL
)
if(UNIX AND NOT APPLE)
    target_link_libraries(VoxelRPG PRIVATE ${CMAKE_DL_LIBS} m)   # miniaudio loads the sound backends at run time
endif()
# The MP3 player's network (audio/Net.cpp): https through WinHTTP on
# Windows, OpenSSL elsewhere (without it, https links say so)
if(NOT WIN32)
    find_package(OpenSSL QUIET)
endif()
function(voxelrpg_link_net t)
    if(WIN32)
        target_link_libraries(${t} PRIVATE ws2_32 winhttp)
    elseif(OpenSSL_FOUND)
        target_link_libraries(${t} PRIVATE OpenSSL::SSL OpenSSL::Crypto)
        target_compile_definitions(${t} PRIVATE VOXEL_HAVE_OPENSSL)
    endif()
endfunction()
voxelrpg_link_net(VoxelRPG)

# ── The dedicated server: no window, no graphics ─────────
#   VoxelRPG-Server [world] [--dev] [--port N]   (server/ServerMain.cpp)
add_executable(VoxelRPG-Server src/server/ServerMain.cpp)
target_link_libraries(VoxelRPG-Server PRIVATE voxelrpg_core)

# Windows specific
if(MSVC)
    target_compile_options(VoxelRPG PRIVATE
        /W4
        /MP
        /utf-8
        /std:c++17
    )
    target_compile_definitions(VoxelRPG PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _CRT_SECURE_NO_WARNINGS
    )
    foreach(t voxelrpg_core VoxelRPG-Server)
        target_compile_options(${t} PRIVATE /MP /utf-8)
        target_compile_definitions(${t} PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)
    endforeach()
    # Symbols for Release too (a .pdb next to the .exe; the game is as fast):
    # crash reports name functions and lines, and a crash-*.dmp opens in
    # Visual Studio. Keep the .pdb from a build you hand out
    foreach(t VoxelRPG VoxelRPG-Server voxelrpg_core)
        target_compile_options(${t} PRIVATE $<$<CONFIG:Release>:/Zi>)
    endforeach()
    foreach(t VoxelRPG VoxelRPG-Server)
        target_link_options(${t} PRIVATE $<$<CONFIG:Release>:/DEBUG /OPT:REF /OPT:ICF>)
    endforeach()
endif()

# Dev build flag
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    target_compile_definitions(VoxelRPG PRIVATE DEV_BUILD)
endif()
# ── Tests ─────────────────────────────────────────────────
# Headless test programs (no window, no OpenGL). Off by default:
#   cmake -B build -DVOXELRPG_TESTS=ON
#   cmake --build build --config Release --target atv_test smooth_test ragdoll_test woodcut_test combat_test sim_test npc_test anim_test inventory_test hit_test flat_test spawner_test chest_test icon_test build_test piece_test glass_test parts_test blueprint_test villager_test roaming_test slope_test swim_test steer_test controls_test slime_test monster_test mushroom_test wolf_test sky_test grapple_test magic_test plan_test home_test village2_test farm_test valley_test fishing_test spell_test bow_test boss_test shack_test king_test trail_test hub_test character_test slice2_test portal_test worlds_test seamless_test server_test net_test sound_test tile_test dungeon_test impostor_test tree_impostors biome_colors_test hair_test
#   build/bin/Release/ragdoll_test      (build/bin/ragdoll_test elsewhere)
#   build/bin/Release/woodcut_test      (from the repo root: it reads data/)
#   build/bin/Release/combat_test
#   build/bin/Release/sim_test          (from the repo root)
#   build/bin/Release/npc_test          (from the repo root)
#   build/bin/Release/anim_test         (from the repo root)
#   build/bin/Release/inventory_test    (from the repo root)
#   build/bin/Release/hit_test          (from the repo root)
#   build/bin/Release/flat_test         (from the repo root)
#   build/bin/Release/spawner_test      (from the repo root)
#   build/bin/Release/chest_test        (from the repo root)
#   build/bin/Release/icon_test         (from the repo root)
#   build/bin/Release/build_test        (from the repo root)
#   build/bin/Release/server_test       (from the repo root)
#   build/bin/Release/net_test          (from the repo root)
#   build/bin/Release/impostor_test     (from the repo root: are the far trees' pictures up to date?)
#   build/bin/Release/tree_impostors    (from the repo root: bakes them again; --pack <name> for a resource pack's)
option(VOXELRPG_TESTS "Build the headless test programs in tests/" OFF)
if(VOXELRPG_TESTS)
    add_executable(ragdoll_test tests/ragdoll_test.cpp)
    # woodcut_test loads data/registry/*.toml: run it from the repo root
    add_executable(woodcut_test tests/woodcut_test.cpp)
    add_executable(combat_test tests/combat_test.cpp)
    add_executable(sim_test tests/sim_test.cpp)
    add_executable(npc_test tests/npc_test.cpp)
    add_executable(anim_test tests/anim_test.cpp)
    add_executable(inventory_test tests/inventory_test.cpp)
    add_executable(hit_test tests/hit_test.cpp)
    add_executable(flat_test tests/flat_test.cpp)
    add_executable(spawner_test tests/spawner_test.cpp)
    add_executable(chest_test tests/chest_test.cpp)
    # (and the faces: FaceComposer reads the resource pack's PNGs)
    add_executable(icon_test tests/icon_test.cpp src/render/ResourcePack.cpp)
    add_executable(build_test tests/build_test.cpp)
    add_executable(piece_test tests/piece_test.cpp)
    add_executable(glass_test tests/glass_test.cpp)
    add_executable(smooth_test tests/smooth_test.cpp src/render/ResourcePack.cpp)
    add_executable(parts_test tests/parts_test.cpp)
    # the far trees' pictures (render/ImpostorBake.h): tree_impostors bakes them into
    # data/textures (or a resource pack's textures with --pack <name>); impostor_test
    # checks them and that they match the trees as they are now
    add_executable(tree_impostors tests/tree_impostors.cpp)
    add_executable(impostor_test tests/impostor_test.cpp)
    add_executable(biome_colors_test tests/biome_colors_test.cpp)
    add_executable(blueprint_test tests/blueprint_test.cpp)
    add_executable(villager_test tests/villager_test.cpp)
    add_executable(tile_test tests/tile_test.cpp)
    add_executable(dungeon_test tests/dungeon_test.cpp)
    add_executable(roaming_test tests/roaming_test.cpp)
    # village_perf: a profile, not a test (an island village and its people through a day:
    # ms per tick, path searches per NPC). village_perf [site] [from hour] [to hour]
    add_executable(village_perf tests/village_perf.cpp)
    target_link_libraries(village_perf PRIVATE voxelrpg_core)
    # light_bench: a profile, not a test (ms to bake a column's light, in a dungeon and on an
    # island). Rebuild with -DLIGHT_MARGIN=32 (CXXFLAGS) to see what a longer light reach costs
    add_executable(light_bench tests/light_bench.cpp)
    target_link_libraries(light_bench PRIVATE voxelrpg_core)
    # sections_bench: a profile (what a column costs; build with -DVOXEL_SECTIONS=16 to try a taller world)
    add_executable(sections_bench tests/sections_bench.cpp)
    target_link_libraries(sections_bench PRIVATE voxelrpg_core)
    # stream_bench: a profile (what a slice column costs the streamer's workers, piece by piece)
    add_executable(stream_bench tests/stream_bench.cpp)
    target_link_libraries(stream_bench PRIVATE voxelrpg_core)
    add_executable(slope_test tests/slope_test.cpp)
    add_executable(swim_test tests/swim_test.cpp)
    add_executable(steer_test tests/steer_test.cpp)
    add_executable(controls_test tests/controls_test.cpp)
    add_executable(slime_test tests/slime_test.cpp)
    add_executable(monster_test tests/monster_test.cpp)
    add_executable(mushroom_test tests/mushroom_test.cpp)
    add_executable(wolf_test tests/wolf_test.cpp)
    add_executable(sky_test tests/sky_test.cpp)
    # dev_menu_test reads data/registry: run it from the repo root
    add_executable(dev_menu_test tests/dev_menu_test.cpp)
    add_executable(completion_test tests/completion_test.cpp)
    add_executable(respawn_test tests/respawn_test.cpp)       # dying and coming back (game/Respawn.h); from the repo root   # console Tab (game/Completion.h)
    # hair_test reads data/avatars: run it from the repo root
    add_executable(hair_test tests/hair_test.cpp)
    add_executable(grapple_test tests/grapple_test.cpp)
    add_executable(magic_test tests/magic_test.cpp)
    add_executable(plan_test tests/plan_test.cpp)
    add_executable(home_test tests/home_test.cpp)
    add_executable(village2_test tests/village2_test.cpp)
    add_executable(farm_test tests/farm_test.cpp)
    add_executable(valley_test tests/valley_test.cpp)
    add_executable(atv_test tests/atv_test.cpp)          # the ATV's driving (sim/Atv.h)
    add_executable(fishing_test tests/fishing_test.cpp)
    add_executable(spell_test tests/spell_test.cpp)
    add_executable(bow_test tests/bow_test.cpp)
    add_executable(boss_test tests/boss_test.cpp)
    add_executable(ground_effect_test tests/ground_effect_test.cpp)   # ground effects (game/GroundEffects.h)
    add_executable(shack_test tests/shack_test.cpp)
    add_executable(king_test tests/king_test.cpp)
    add_executable(trail_test tests/trail_test.cpp)
    add_executable(hub_test tests/hub_test.cpp)
    add_executable(character_test tests/character_test.cpp)
    add_executable(slice2_test tests/slice2_test.cpp)
    add_executable(slice3_test tests/slice3_test.cpp)
    add_executable(serpent_test tests/serpent_test.cpp)
    add_executable(moon_serpent_test tests/moon_serpent_test.cpp)
    add_executable(bandit_test tests/bandit_test.cpp)
    add_executable(viper_test tests/viper_test.cpp)
    add_executable(viper_ball_test tests/viper_ball_test.cpp)
    add_executable(viper_swarm_test tests/viper_swarm_test.cpp)
    add_executable(wisp_test tests/wisp_test.cpp)
    add_executable(portal_test tests/portal_test.cpp)
    add_executable(corruption_test tests/corruption_test.cpp)
    add_executable(worlds_test tests/worlds_test.cpp)
    add_executable(seamless_test tests/seamless_test.cpp)
    add_executable(server_test tests/server_test.cpp)
    add_executable(lan_test tests/lan_test.cpp)
    add_executable(wake_test tests/wake_test.cpp)
    add_dependencies(lan_test VoxelRPG-Server)      # (it runs it)
    add_executable(net_test tests/net_test.cpp)
    add_executable(net_bot tests/net_bot.cpp)      # a screenless player for trying a server (not a test)
    # sound_test: the synths, acoustics and the engine on a pretend device
    # (and the music streams and their network: audio/MusicStream.cpp, Net.cpp)
    add_executable(sound_test tests/sound_test.cpp src/audio/AudioEngine.cpp src/audio/MusicStream.cpp src/audio/Net.cpp)
    target_include_directories(sound_test PRIVATE ${miniaudio_SOURCE_DIR})
    if(UNIX AND NOT APPLE)
        target_link_libraries(sound_test PRIVATE ${CMAKE_DL_LIBS} m)
    endif()
    voxelrpg_link_net(sound_test)
    foreach(t atv_test smooth_test tree_impostors impostor_test biome_colors_test tile_test dungeon_test ragdoll_test woodcut_test combat_test sim_test npc_test anim_test inventory_test hit_test flat_test spawner_test chest_test icon_test build_test piece_test glass_test parts_test blueprint_test villager_test roaming_test slope_test swim_test steer_test controls_test slime_test monster_test mushroom_test wolf_test sky_test grapple_test magic_test plan_test home_test village2_test farm_test valley_test fishing_test spell_test bow_test boss_test ground_effect_test shack_test king_test trail_test hub_test character_test slice2_test slice3_test serpent_test moon_serpent_test bandit_test viper_test viper_ball_test viper_swarm_test wisp_test portal_test corruption_test worlds_test seamless_test server_test lan_test wake_test net_test net_bot sound_test hair_test dev_menu_test completion_test respawn_test)
        target_link_libraries(${t} PRIVATE voxelrpg_core)
        if(MSVC)
            target_compile_options(${t} PRIVATE /utf-8)
            target_compile_definitions(${t} PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
        endif()
    endforeach()
endif()
