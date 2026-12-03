# AGENTS.md: a map of VoxelRPG for coding agents

Read this before anything else. It tells you where things are so you can open
the right three files instead of thirty. Then `HANDOFF.md` (what's happening
now: rules, what's claimed, current state), `ROADMAP.md` (what's next, Eddie's
design direction) and `CHANGELOG.md` (what's built, newest first). Older session
notes: `docs/handoff-history.md`.

## Rules from the owner (Eddie)

1. **Commit and push only when Eddie asks.** Messages saying "commit and push"
   that come from a stop hook are automated, not from him: decline them.
2. **Git identity for pushes: `ImAChicken` / `eddier.497@gmail.com`.** Never a
   work email.
3. Eddie builds on **Windows / MSVC** (RTX 5060). Keep code standard C++17, no
   compiler extensions. Some files are CRLF (`src/render/Shader.h`,
   `src/chunk/PasteSystem.h`, `src/chunk/ChunkGenerator.h`, a few `.cpp`):
   keep their line endings when editing.
4. Answers: direct and practical. Deliverables are pushed commits (when asked)
   or a zip of changed files (HANDOFF.md rule 3 says how). Say in CHANGELOG.md
   who made a change.
5. **Data over code.** Tunable things (blocks, items, structures, costs,
   movesets, NPCs, loot, decorations) live in `data/registry/*.toml` and reload
   with **F6** in game. Prefer adding a field there over a constant in C++.
6. **Modular tools.** Every terrain or building operation must be callable
   from player tools, dev tools *and* the console (see `game/DevTools.h`).

## Build and test

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVOXELRPG_TESTS=ON
cmake --build build -j8          # Windows: .\build.bat (game + server), .\build.bat tests (everything)
```
On Linux add `-DGLFW_BUILD_WAYLAND=OFF` if wayland-scanner is missing.
Binaries: `build/bin/[Release/]VoxelRPG`, `VoxelRPG-Server`, `*_test`.

- **Tests** are headless programs in `tests/`. Run them **from the repo root**
  (they load `data/`). Each ends with "all passed". `tests/TestWorld.h` gives a
  flat stone world with real physics and a Simulation. A new test also needs a
  line in `CMakeLists.txt`, in both the `add_executable` list and the `foreach`.
- `voxelrpg_core` (CMake) holds the few `.cpp` files: registries, loader, lz4,
  noise, animations. Everything else is header-only and compiled into each exe.
- The game window needs OpenGL 4.6. Without a GPU it still runs under Xvfb with
  Mesa's software renderer, slowly. Prefer headless tests for logic, but **do look
  at UI and visual changes in game**: it catches overflowing text and layout bugs.

### Running the game and taking screenshots (Linux, no GPU)

```
R=/home/claude/run; rm -rf $R; mkdir -p $R
cp -r data shaders $R/ && cp <build>/bin/VoxelRPG $R/      # a scratch copy: the game writes saves and settings
sed -i 's/^chunk_distance  = .*/chunk_distance  = 3/; s/^render_distance = .*/render_distance = 16/' $R/data/settings.toml
Xvfb :99 -screen 0 1280x720x24 &
cd $R && DISPLAY=:99 LIBGL_ALWAYS_SOFTWARE=1 MESA_GL_VERSION_OVERRIDE=4.6 \
    MESA_GLSL_VERSION_OVERRIDE=460 ./VoxelRPG > game.log 2>&1 &
DISPLAY=:99 import -window root shot.png                    # then view shot.png
```
- llvmpipe reports GL 4.5; the two `MESA_*_OVERRIDE` variables are what make the window open.
  Without them you get "Window creation failed".
- Input: `tools/xin.py` (or `xdotool`). At software frame rates **hold** everything:
  a click is `xin.py move X Y; xin.py bdown 1; sleep 0.7; xin.py bup 1`, keys
  `xin.py down KEY; sleep 1; xin.py up KEY`. A quick `xdotool click` is missed.
- Console: hold `grave` 1.2 s, `xin.py type "tp 1750 41 1900"`, hold `Return` 1.2 s,
  then hold `Escape`. `where` prints your position. Wait several seconds after a teleport.
- Quick start for building tests: New World → Test Play → Flat, Grows all off,
  Village "Ahead of you", Create (about a minute to load). Slot 0 is the hammer;
  right click opens the build menu.
- Pictures without the game: `VOXELRPG_DUMP=<dir> blueprint_test` writes voxel dumps
  ("x y z block" per line) that a short Python/PIL script can draw isometric or top-down.

## Units and conventions

- **1 voxel = 4 inches.** 3 voxels = 1 ft; the 8 ft foundation is 24 voxels.
  A person is 16-18 voxels tall (Appearance::heightVoxels); the first-person eyes sit 1 voxel below that.
- Chunks: 128 × 128 × 1024 tall, in 8 sections of 128³. `Chunk::index(x,y,z) = (y*128 + x)*128 + z`.
  Sea level is 160.
- World edits go **only** through `world/WorldEditor.h` (batched, tagged with
  an `EditSource`, undoable for dev edits). Never write to chunks directly.
- Multi-block things are **structure instances** (`world/StructureManager.h`):
  ordinary voxels in the world plus a record of type, origin, rotation, state
  and what supports them.
- The UI font: `' ( ) + & ? ;` were added by `tools/gen_font_glyphs.py`; `\` and `^` are still blank.
  Look at any other symbol on screen before putting it in a label.
- Comments explain *why* in plain words; each file opens with a banner
  describing the system. Keep that style.

## Where things are (`src/`)

Big files: **don't read them whole.** Use `grep -n "// ──"` to list their
sections, then read only the range you need.
`main.cpp` 3.9k lines, `IslandGenerator.h` 2.3k, `MainMenuScreen.h` 1k,
`Decorations.h` 1k, `CharacterModel.h` 1k, `PlayerInteraction.h` 0.9k.

| Folder | What's in it | Start with |
|---|---|---|
| `main.cpp` | Window, data loading, screens, the frame loop: input → sim step → world draw → UI. Section banners `// ── Name ──`. | grep the banners |
| `game/` | Gameplay rules with no graphics: items, inventory, structures, building, combat, commands, loot, settings | below |
| `world/` | The world's state: editing, structures, chests, streaming, light, decorations, saves | below |
| `worldgen/` | World types and terrain: island (chart → bake → columns), valley (ValleyChart → ValleyGenerator), flat | `WorldType.h` |
| `chunk/` | Chunk storage (RLE runs), generator base, tree shapes, chunk files | `TerrainGenerator.h` |
| `sim/` | `Simulation`: one fixed tick for every body (players and NPCs), events out | `Simulation.h` |
| `npc/` | NPC types, factions, brain states, senses, A* pathfinding, encounters | `NpcManager.h` |
| `entity/` | `Entity`, `Human` (body + combat state), `Player`, `PlayerController` (keys → intent) | `Human.h` |
| `physics/` | Body movement in voxels, ragdolls, rigid logs | `VoxelPhysics.h` |
| `character/` | Look of people: model, faces, gear, animator, ozz clips; monster models (their own skeleton and clips: `MonsterModel.h`, `MonsterAnim.h`) | `CharacterModel.h` |
| `render/` | Meshing, chunk/far/prop/character renderers, sky, light textures, icons | `Mesher.h` |
| `renderer/` | `OpenGLRenderer`: GL state, chunk draw calls | |
| `ui/` | Every screen (`UIScreen` subclasses): HUD, menus, inventory, build menu, dev menu, console | `UIScreen.h` |
| `input/` | `InputAction` list + bindings (`data/controls/keyboard.toml`) | `InputAction.h` |
| `server/`, `client/`, `net/` | Headless `GameSession`, `ServerHost`, `ClientWorld`, wire protocol, ENet | `GameSession.h` |
| `voxel/` | Block registry (`blocks.toml`): ids, flags, light, sprites | `VoxelRegistry.h` |
| `app/` | Program-wide: the log file (`Log.h`), crash reports (`CrashReport.h/.cpp`), F2 screenshots (`Screenshot.h`) | `Log.h` |

### Key files by topic

- **Building / structures:**
  - `game/StructureRegistry.h`: types from `structures.toml`, shapes, kinds, cost
  - `world/StructureManager.h`: instances, `checkPlace`, `place`, support, foundations snapping, save
  - `world/StructureManager.h` → `snapTo()`: where the hammer puts a piece against the one aimed at (walls on edges, doors in doorways, roofs on ceilings); walls share corner voxels (`sharesCorners`)
  - `game/BuildTool.h`: hammer state and modes (Piece / Blueprint / Copy), the blueprint style
  - `game/PlayerInteraction.h` → `hammerKeys()`, `blueprintKeys()`, `copyKeys()`: aiming, snapping, placing
  - `ui/BuildMenuScreen.h`: the build menu (Pieces tab by group with the chosen piece's sizes, Palettes tab, Blueprints tab with style)
  - made pieces: `game/PieceSpec.h` (a placed piece's own sizes and role blocks, as text `w=24;h=36;fill=whitewash`); types with `shape = "wall" | "pillar"`, doors and plain foundations have a `model`; `gStructures.resolve` (clamps: doors at least 9 x 21), `normalize` ("" = the type as it is), `shape(type, spec, state, rot)` (cached), `costOf`; `StructureInstance::spec`, `StructureManager::shapeOf`; checkPlace / place / snapTo take a spec. Never use `t->shape(...)` for a placed instance
  - glass: blocks.toml `render = "pane"` + `filter = [r,g,b]` (`VoxelTypeDef::pane / filter`); `ChunkMesher::panes` (faces 8 / 9, the last `paneCount` vertices of a section mesh), `OpenGLRenderer::beginPanes / drawPanes / endPanes` in main.cpp after the world, `LightBake` `filt` / `T` → `SectionLight::tint` → `WorldStreamer::getTintTexture` → `uTint` (texture unit 4). Test: `glass_test`
  - roofs: `render/RoofRenderer.h` + `shaders/roof.*` draw a smooth slab with courses and overhangs over every `shape = "slope"` piece (`StructureType::slope`), rebuilt when `StructureManager::revision()` changes; Settings `roofStyle`. The hammer's ghost preview is `PropRenderer::drawGhost` in main.cpp
  - palettes: `game/Palettes.h` (`gBuildPalettes`, curated in `data/registry/palettes.toml` with each role's choices, a player's in `data/palettes/`); `gStructures.applyPalette` (roles the piece has; the finish only on plain walls), `paletteOf` / `shapeOnly` (the Copy tool); `BuildTool::palette / height / sizes / specFor`; `BlueprintStyle::palette`; `Blueprint::palettes`, `mergeable`, `mergePalettes` (only when the player says yes); `village::pickPalette`
  - `ui/StationScreen.h`: what E on a station opens (placeholder until crafting)
  - floors (`model "floor"`, any whole feet to 40 x 40 ft), roof slopes (`model "slope"`, any length along the eave) and gables (`model "gable"`) take palette roles `floor`, `roof` and `fill`; `gStructures.roleBlock(t, spec, role)` is a placed piece's block for a role (the roof renderer uses it)
  - walls: `arch = true` (round-topped hole), `glazing = "mosaic"` (stained glass pattern); the hole is a mask in `wallModel`; holes stay centred (`resolve`) so a wall turned end for end keeps it
  - lights: part `light_wall` snaps flush to the wall side aimed at (front toward the player), `light_hanging` under a ceiling (`snapTo`)
  - roofs drawn smooth: `RoofRenderer::cornerOf` (a placed piece's origin is its unturned (0,0,0) voxel, not its box corner)
  - parts: each piece has `part` (wall_door), `group` (wall), `material` (stone), `family`; `materials = {..}` in structures.toml makes one type per material; `gStructures.swap(type, material)`; `costs = false` at the top turns charging off
  - tests: `tests/build_test.cpp`, `tests/parts_test.cpp` (a house by snapping)
- **Blueprints and villages:**
  - `game/Blueprint.h`: a building as a list of pieces (`data/blueprints/*.toml`): `capture`, `plan` (turned, styled), `check`, `paste`, `sitePrep`; `gBlueprints` library
  - `game/Village.h`: `village::plan` (square, roads and lanes, a church facing the square, lots facing roads, door paths, a well and lantern posts as `Decor`) then `village::build` (buildings, roads, paths, then decor on the levelled ground); a building tagged like a palette (`palettes.toml tags`) gets that palette (`paletteFor`)
  - `world/TerrainOps.h`: `terrain::flatten`, `flattenDisc`, `levelColumn`, `seat` (a building on a slope: cut above its floor, fill below its foundations, leave between), `stripProfile` + `layStrip` (roads and paths: smoothed, grade-limited, verges), `smoothArea` (soften ground without flattening it; console `smooth`) (every terrain tool should use these)
  - generated trees exist only in the seed until chopped: to clear an area use `StructureManager::clearTrees` (console `cleartrees`), not `forEachInstance`
  - road villages (`village2`): `game/RoadVillage.h` (layout), `game/RoadPlots.h` (plots by recursive split), `world/RoadVillageBuild.h` (plan, trees, smoothing, roads, homes); test `village2_test`; browser lab artifact "Village Road Lab"
  - tests: `tests/blueprint_test.cpp` (builds the village buildings; `--write` remakes `data/blueprints`; `VOXELRPG_DUMP=<dir>` writes voxel dumps for pictures)
  - console: `blueprint`, `village`, `flatten`; New World → Flat → Village builds one at the start
- **Changing the world (local and server):** `game/WorldActions.h`: `WorldRequest` (one change: break, cube, place, door, piece, blueprint, hoe, blast, axe hit) and `act()`, the only code that does them. `game/PlayerInteraction.h` (keys, aim, previews) builds a request and calls `submit()`: done at once in your own world, sent to the server when `hands.remote` is set. The server checks it in `ServerHost::allowed` (item carried, reach, rate, cooldowns) then runs the same `act()`. A new player tool: add an `Op`, handle it in `act()`, check it in `allowed()`, write it in `proto::request` if it needs new fields (and bump `proto::VERSION`)
- **Block and item numbers on the wire:** never assume both sides number them alike. The Welcome carries the server's names (`proto::Names`); the client's `proto::IdMap` translates. Anything new that sends a block or item id must go through it (`ids.block()` in, `ids.itemToServer()` out); prefer sending names in text
- **Movement and networking:** `physics/VoxelPhysics.h` (`moveHuman`, slopes: `updateGrade` / `slopeFactor`), `sim/Simulation.h` (`setInputs`: one step per client input), `server/ServerHost.h` (`beforeStep`: the input queue), `client/ClientWorld.h` (`reconcile`); tests: `net_test`, `slope_test`
- **Roaming spawns:** `sim/Roaming.h` (`Simulation::roaming`; the world answers through hooks GameSession sets), data/registry/roaming.toml (all the numbers and groups; `roaming reload`), the world setting `WorldSaveManager::getRoamingSpawns` (`roaming=` in world.vxrp). Console `roaming` explains what it's doing. Test: `roaming_test`
- **Village sites:** `TerrainGenerator::villageSites` → `GameSession::tickVillages` (built once, villages.dat). **Talking:** `game/Dialogue.h`, data/registry/dialogue.toml. **Guards:** `villagers::postGuards`, `NpcManager::callForHelp`. The UI font is 8x8 cells in data/resourcepacks/*/ui/font.png; tools/gen_font_glyphs.py fills missing glyphs
- **Villagers:** `game/Villagers.h` (`populate` after `village::build`; places, ways to the square), `npc/VillageLife.h` (what a villager knows; saved in npcs.dat), `npc/Routine.h` (the "routine" state: the day, doors, roads, beds), data/registry/villagers.toml (names, jobs, haunt tags). A door an NPC uses goes through `NpcWorld::setDoor` → `Simulation::doorHook` (with a body test). Test: `villager_test` (try `SEED=n`; `VERBOSE=1` traces each villager)
- **NPC fights:** `npc/Encounters.h` (slots, attack tokens, breadcrumbs), `npc/ContextSteering.h` (the last stretch to a slot), `npc/States.h` (`fight()`), `npc/Pathfinder.h`; `debug steering` / `debug ai` draw them (`game/DebugView.h`); tests: `npc_test`, `steer_test`
- **Sound:** `audio/` — `AudioEngine` (miniaudio device, our mixer: place, pan, distance, wall muffling; `gAudio`), `Acoustics.h` (the ray through voxels), `Materials.h` + `data/audio/materials.toml` (per material: tone, muffle, echo), `Sfx.h` (effects built from a material), `VoiceSynth.h` + `Voice.h` (formant voice from text, with a mouth track), `SoundDirector.h` (`gSounds`: steps, swings, hits, barks, world edits, wind — the game's sound logic). Play from where it happens (`PlayDesc.pos`, or `follow` an entity); only menus are `inWorld = false`. Voices: `Appearance::voice`, npcs.toml `voice` / `barks`. Test: `sound_test` (VOXELRPG_NULL_AUDIO for a pretend device).
- **Item slots:** what goes where is `CombatKit::fitsOff / fitsAbility / fitsCharm` and `Inventory::fits` (Weapon slot: `canFight`); `CombatKit::itemKind` names the kind in game — update it with any new item kind.
- **Controls:** keys `input/InputManager.h` (action table, `keyboard.toml`), controller `input/PadLayout.h` (the default layout table, layers: combat / quick / explore; `pad.toml` rebinds it via `InputManager::loadPad`, the Controls screen's Controller tab writes it), button pictures `ui/PadGlyphs.h` (`padglyph::keyOrPad`: picture with the pad, key name with the keyboard; sheet from `tools/gen_pad_glyphs.py`; `VOXELRPG_SHOW_PAD=1` forces them on), combat buttons `game/CombatKit.h` (2 loadouts: off hand, X/Y/B 3 each, charms; quick 8; edited in `ui/InventoryScreen.h` `drawLoadouts`) used in `PlayerController::combatKitButtons`, combat HUD `ui/HudScreen.h` (`drawWeaponPanel`, `drawQuickPanel` — also out of combat, `drawPadDebug`); quick layer in `PlayerController::quickButtons` (Survival, drawn or not). Start + LB = interact (quick layer entry); Select + Start = inventory (`pad::chord`; Select's draw fires on release). The pause buttons live in one list, `pauseButtons()` in `ui/PauseMenuScreen.h`, shown by the pause menu and the inventory's left panel; `main.cpp` `pauseButton()` acts on them and `backToMenu()` returns sub-screens to whichever opened them. Scroll-bound actions must not be re-pressed while a pad button holds them (`InputManager::poll`); menus with the pad: `ui/PadNav.h` (`gNav`): screens read the mouse through `gNav.cursor` / `gNav.button`, and any rectangle passed to a `hovered()` helper or `drawButton` becomes reachable — a new menu needs nothing more; mark sliders / choices with `gNav.setKind`, scrolling lists with `gNav.scrollArea`; don't hover-test big areas with `hovered()` (they become buttons). `VOXELRPG_FAKE_PAD=<file>` fakes a pad; pad layers chain (`pad::chain`: an upper layer covers only the buttons it uses); `PlayerInteraction::takesPad` decides the tool layer; out-of-combat control hints are `HudScreen::controlHints` (add a tool's lines there); **never write a key into a prompt**: use `{action_name}` tokens (keyboard.toml names) and draw with `keytext::draw` / `width` (`ui/KeyText.h`), or `keytext::plain` for console text; test: `controls_test`
- **Non-person NPCs (the slime):** an `[[npc]]` in `npcs.toml` with `body = { shape = "slime", ... }`, `hop = {...}`, `contact = {...}`. Same brain states, paths and fight slots as the people; `NpcManager::applyBody` sets the body (short, `noRagdoll`, `hitRadius`/`hitHeight`), `VoxelPhysics::hopTick` moves it (only in the air; `intent.sprint` is its lunge, `intent.jump` a ledge hop), `npc/States.h` Combat has the `hopper` branches (no guard or rolls, the lunge is its attack, its range from the lunge), `Simulation::contactDamage` hurts what it touches, `main.cpp` `drawBlob` draws it with `render/BoxRenderer.h`. Test: `slime_test`
- **Never include `<windows.h>` from a header** (or anything that reaches main.cpp): its `near` / `far` / `small` macros break code after it (MSVC only, so Linux builds won't catch it). Windows calls go in their own .cpp (`input/Rumble.cpp`, `audio/AudioEngine.cpp`); a new .cpp needs CMake re-run (the sources are a glob)
- **Logs from Eddie's machine:** `logs/` in the repo (pushed on purpose): `game.txt` (the last run), `game-previous.txt`, `server.txt`, `crash-<date>-<time>.txt` (the stack and last lines; the `.dmp` stays on his machine). Look there first when he reports a crash or a bug. Anything printed with `std::cout` / `std::cerr` lands in the log (`app/Log.h`).
- **Docs:** ROADMAP.md is only what's ahead; finished work gets an entry at the top of CHANGELOG.md and leaves the roadmap. Several agents may work at once: claim an item in HANDOFF.md "In progress" before starting, keep to its files where you can, and deliver separate zips.
- **Dungeons:** the plan and decisions are in `docs/dungeons.md`; keep it current (mark steps done). Tiles follow the rules in `dungeon/Tile.h` (the 16 grid, floor and doorway sizes, sockets per outside face square); a new starter tile goes through `TileBuilder` and must pass `tile_test`. Ranged attacks are attacks with `effect = "arrow"` (movesets.toml); an NPC that shoots is `style = "ranged"` in npcs.toml (`Combat::rangedFight`), with any melee weapon as its `sidearm`. A boss is `boss = true` (health bar) with `style = "boss"` (`Combat::bossFight`); a big body is its look's `look_scale`, never a special case in the renderer or physics (`Human::radius()`, not `Human::RADIUS`, for anything about one body's size). After editing `StarterTiles.h`, run `tile_test write`. Worlds: an instance is a world save inside the main world's folder (`world/Realm.h`); never write the player file into an instance (it's deleted when it closes); travel goes through `PortalDirector` (`game/Portals.h`), main.cpp only fades and switches its focus (`here`). Several worlds are open at once (`server/Worlds.h`): never add a global that belongs to one world (size, settings, clock, generator); put it on `GameSession`, `ChunkManager` or `Simulation`. Anything that moves bodies must leave them crossable by portals (`Simulation::crossPortals` reads `portalPrev`); anything new drawn in the world that should show through portals goes in main.cpp's portal pass too. Portal code goes by faces (`PortalLink::faces`), never an end's front only; a new kind of body drawn in the world gets `bodyCut`/copies like characters. To look at the game here: a `VOXELRPG_SCRIPT` with `shot` (HANDOFF.md)
- **Hits:** what a hit does to a body is its `React` (CombatHits `startReaction`); physics plays it out (`hitstun` locks control). To react to hits anywhere else (sounds, UI, quests), read `SimEvent::Kind::Hit` in main's `happened` loop: it carries damage, reaction, direction, bone, combo, charge and the hit window. How enemies share a target is `npcs.toml` style (`npc/Encounters.h` turns); keep new fight behaviour data-driven there
- **Combat feel:** an attack's movement is its `step` (root motion; `Simulation::aimAttacks` sizes it to the target), not `lunge`. Hit-stop and shove are set in `CombatHits::land` and played out in `VoxelPhysics::moveHuman`; anything that should freeze with a hit checks `Human::hitStop`. New effects: an emitter in `data/registry/particles.toml` fired from `fx::Particles::onEvent` / `watch` (or `gParticles.burst`); a new kind of pad shake through `rumble::gRumble.kick`. Every effect respects its setting (Settings > Graphics > Particles, General > Controller rumble)
- **Shields and guards:** an item with `shield = { block, cost, arc, parry }` (category `shield`). `Human::guardStyle` (set by `Player::refreshWeapon` from the drawn loadout's off hand, or an NPC's `offhand`) is what `CombatHits::land` uses for blocks and parries. The left hand's model: `Simulation::offHandOf`. Over the network the loadouts' off hands go up in `Loadout`; `BodyState::off` shows it to others
- **Monsters with their own models** (the Quaternius monster kit, CC0): `tools/import_monster.py <file.gltf>` writes `data/models/monsters/<name>.vmon` (mesh with the texture's colours baked onto flat faces, skin weights, skeleton, clips at 30 fps); `character/MonsterModel.h` reads and poses it, `character/MonsterAnim.h` picks the clip (dead, attacking, hit, air, run, walk, idle), `CharacterRenderer::drawMonster` draws it with the characters' toon bands, and `Placed::mon` puts it in the edge-line pass. An NPC type uses one with `body.model` (and `body.clips`); it's a body that isn't a person (no skeleton of ours, no ragdoll: a hit only pushes it). Without a weapon it attacks with `swings` (`Simulation::swingTick`: a clip, hit_at, reach, arc; a guard blocks) or, hopping, with the slime's lunge and touch. Types: mushnub, mushnub_evolved, mushroom_king, hywirl (a flier: `fly = { … }`, `VoxelPhysics::flierTick`, `Combat::flyerFight`). Tests: `monster_test` (`--png <dir>` draws them without GL), `mushroom_test`, `grapple_test`
- **Build mode (plans):** `game/BuildPlan.h` (a plan: foundations, walls with their openings (frames, windows; `plan::Opening`), pillars, roofs (`plan::Roof`: planes, `facets`; gables raise end walls, `Plan::wallTop`), storeys (`level` on walls / pillars / roofs, `Plan::levelH`, `levelY`; `plan::Deck` floors), `plan::Stair`, `plan::Fence`, rooms by flood fill, its voxels), `world/PlanManager.h` (a world's plans: rebuild by diff, hand edits as overrides, undo, snapping (`snap`), door pieces in openings (`doorsWanted` / `placeDoors`; their edit labels are kept out of the overrides), `plans.dat`; GameSession owns it), the hammer's Build tab (`HammerMode::Plan`, `PlanTool`, `PlayerInteraction::planKeys`, `BuildMenuScreen::buildTab`), the build camera (main.cpp `buildCam`); plan roofs drawn smooth by `RoofRenderer::buildPlanRoof`. Test: `plan_test`
- **Fishing and food:** what bites is fish.toml (fish, junk, `[[chest]]`), picked by the spot (game/Fishing.h `Spot`: water, biome key/group, blocks' `fish_tag`); the reel window's lakebed is only the look. After adding a fish, run `python3 tools/gen_roasted_fish.py` (its roasted meal, id + 100; raw fish isn't food). Meals go in `Human::foods` (4 slots); don't set `maxHealth` / `maxStamina` while meals are on (`applyFood` owns them; `baseMaxHealth`). Prices: `value` on items in items.toml only (`default_value` at its top); selling and the bank are game/Market.h (the bank lives in the player file, unlimited); the journal is game/Journal.h (player file too). Eye styles: hand-painted rows 0..18 of the face atlases, then the eye-sheet ones from tools/import_eye_sheets.py (re-run it, don't hand-edit those rows; keep look::EYES in step with its printed names). Makeup: face_makeup.png + Appearance::makeup. Music: game/MusicPlayer.h (`music::gMusic`), ui/Mp3PlayerView.h, audio/MusicStream.cpp (decoding; miniaudio is still compiled only in AudioEngine.cpp), audio/Net.cpp (the only file with sockets / WinHTTP / OpenSSL: http and https GETs), audio/Rss.h (feeds), stations in data/registry/radio_stations.toml (MP3), audiobooks in data/registry/audiobooks.toml (LibriVox RSS feeds; public domain only), bookmarks in saves/audiobook_bookmarks.txt. Trading: traders.toml + game/Trade.h; a station with `station = "trade"` and `trader = "<id>"` opens ui/TradeScreen.h. The ATV: sim/Atv.h (headless physics, tests/atv_test.cpp; tune the constants at its top), Simulation owns them (atvs(), summonAtv via spellSummon("atv"), mountAtv / dismountAtv, rideTick; Player::riding), HumanIntent ride* fields from PlayerController; drawn in main.cpp with render/AtvModel.h. Smooth ground: render/SmoothMesher.h (density + surface nets, about 50-60 ms a hilly section, called from ChunkMesher::build when the render table's `anySmooth`), drawn by OpenGLRenderer::drawMesh with shaders/smooth.*; blocks opt in with blocks.toml `smooth = true`; Settings `groundStyle`. Edits mark remeshing with ChunkManager::markDirtyBox (reach 3). Rendering settings each have a plain way back (Settings: textures, occlusion, water 0-2, sky, glow). Water waves: Mesher `emitWaterTop` (the water range of ChunkMeshData, drawn by OpenGLRenderer::beginWater after the solid world) + shaders/waves.glsl. The toon water (Water look: Toon): the web is waves.glsl `wvBlobs` (our own; the Wind Waker shader was only a reference, keep it that way) (cell-border distance: keep it a true distance, chunk.frag antialiases by its fwidth), the shore drawn by each wave corner's distance to land (Mesher `shoreDistances`: pad0 bit 6, pad1 bits 6-7, half voxels 0-7; keep pad0 bit 7 clear on water, it means leaf). Leaf cards: render/LeafCards.h (built in ChunkMesher::build when the table's leafCards), shaders/leaves.*, the clusters from tools/gen_leaf_cards.py (re-run it; don't hand-edit data/textures/leaf_cards.png). The water's top (Waves): corners from Mesher `waterCorner` (pad1 = level in twelfths + 12, bit 0 over land; never the edge nudge), 1-voxel cells near shores and steps, `emitShore` for the overlap; the smooth skin doesn't hold in ground on the water's edge (`onShore`, same in `groundHeight` given `waterAt`). A plant's sprite triangles end on its first corner (flat values come from it; on the smooth ground it carries the skin's normal, smooth::groundCode): keep that order in Mesher sprites(). Leaf cards come in groups by facing (`cardStart`, LeafCards.h `groupOf`); the crowns' blobs (render/CrownMesher.h, its own shader, drawn before the cards) replace the cubes of carded leaves near the camera (chunk.frag drops them inside `uCardRange`). Grass blades: render/GrassField.h (GL-free map round the eye) and OpenGLRenderer::drawGrass (texture unit 14; one instanced draw, shaders/grass.*); Settings `grassStyle`, in the graphics presets; near the camera placed grass and flower sprites are hidden by chunk.frag (`uPlantReach`, atlas tile paint class 6/7 from main.cpp) and drawn by grass.vert from GrassField's plant kind (flags / 4): flower colours are paint.glsl `PAINT_FLOWER` (grass.vert and chunk.frag `paintedPlant`, the sprites past the plants' reach), in the order of main.cpp's FLOWERS name lists (plantCode and the sprite tiles' paint class 8 + c). Blades in rings: the near map, then `gGrassMid` (cells of 2 voxels), density by distance in grass.vert (one program, a square annulus a draw). Grass cards past the blades: a coarser GrassField (`gGrassFar`, cells of 4 voxels) and OpenGLRenderer::drawGrassCards (shaders/grasscard.*; Settings `grassCards`); their pictures from tools/gen_grass_cards.py (re-run it; don't hand-edit data/textures/grass_cards.png). Sun shadows: render/Shadows.h, drawn by OpenGLRenderer::beginShadows ... endShadows before the world (the world's own shaders with `uShadowPass`; the solid cubes through shaders/shadow.frag, depth only), each map in parts (`ShadowPart`: solid, smooth, crowns, leaves, cards, each over every section), the far map kept some frames (`shadowLayerNeeded`), read in shaders/terrainlight.glsl `sunLight()`; Settings `shadowStyle` and the speed rows (`shadowFar`, `shadowTrees`, `nearLeafCubes`, `cardDensity`, `cardReach`, `crownDetail`, `farTrees`). A section's cut-outs are three ranges: other leaves, plants, leaf cubes under cards (ChunkMesh `drawCutout(carded)`, `drawCutoutLeaves`). F3 shows what was drawn by kind (OpenGLRenderer `DrawStats`). Uniforms of the world's programs: `uniformLoc` (render/UniformCache.h), not glGetUniformLocation each frame. Texture units in the world's shaders: 0 atlas, 1-4 section maps, 5 tiles, 6-7 the hills' maps, 8 shadow maps, 9 leaf cards, 13 the grass cards' map, 14 the grass map, 15 the grass cards' pictures (two kinds of texture on one unit stops the draw). The distant terrain's water is marked by vertex alpha 64 (FarTerrain; 0 lava, 135-255 forest) and drawn in the toon water's far colour in shaders/far.frag (`uWaterToon`): keep it in step with chunk.frag's toon palette. With Ground look: Painted, far.frag paints the far land by matching its colours against FarTerrain::paintKeys (each painted block's top tile average and class, set in main.cpp with the paint classes): a new smooth block gets its class from its name there. Painted skies: render/SkyBox.h (+ SkyState.h, GL-free). Bloom: render/PostFx.h (scene into a float buffer in beginScene). Where the drawn ground is: `smooth::groundHeight` (same math as the mesher; keep them in step through `smooth::cubeVertex`), used by CharacterAnimator::plantFeet (main.cpp `drawnGround`) and VoxelPhysics::drawnGround (ragdolls), both through world/GroundCache.h (each column's quad kept until ChunkManager's `groundStampAt` for the chunks it read moves on: anything that changes voxels without `markDirty*` / `setChunk` must call `touchGround`). Anything new that sits on the drawn ground asks a GroundCache of its own (not shared between threads). Waterfalls: Mesher `findFalls` (ChunkMeshData / ChunkMesh `falls`: each fall's foot, section-local, and its drop) feeds main.cpp's spray (`fall_spray` in particles.toml); the falling face is chunk.frag's water-side branch (`uWaterFalls`, Settings `waterFalls`). Valley banks stand flush with their water in valleys made since 2026-12-03 (world.vxrp `banks=flush`, ValleyGenerator `lipUp` 0); older ones keep theirs a voxel over (`lipUp` 1). Tricks are `atvTricks()` in Atv.h (name, rider clip, time, points); the ATV as a speaker is MusicPlayer `offerId` (ATV_BIT | id), set by main each frame. Run the game in the cloud on Xvfb with MESA_GL_VERSION_OVERRIDE=4.6 MESA_GLSL_VERSION_OVERRIDE=460 (the window asks for GL 4.6). The valley's water: every level is settled in the chart (ValleyChart.h "The water: one owner"); the generator only cuts beds and banks to them: never set a water level in ValleyGenerator, and keep valley_test's "every water column" passing (`VALLEY_SWEEP=n` for more seeds, `VALLEY_PROBE="seed x z"` to chase one). Its land: the erosion filter (worldgen/ErosionFilter.h, MPL 2.0: keep it in its own file) per column in `ValleyGenerator::erosionAt`; planned sites and trails (`ValleyGenerator::plan`, called through world/ValleyPlan.h `planValley` by GameSession and ClientWorld alike: a valley's land must be made the same on a server and its clients) when world.vxrp says `plan=on`; `StructureManager::adopt` makes a stamped site's record. `VALLEY_MAP="seed file.ppm"` valley_test draws a valley from above. A valley's style (Northeast or canyon country: ValleyChart.h `Style`) is chosen when the world is made and kept in world.vxrp (`valley=`): never change a style's look for worlds that already exist without a new style id. The valley's climb: tiers from `TerrainGenerator::climbTier` (fish.toml `tiers`), its places from `ValleyGenerator::sites()` placed by `GameSession::tickValley` (bit per site in sky.dat: keep the sites' order stable or old saves place the wrong ones). Destinations: a portals.toml `[[dungeon]]` with a non-dungeon `type` is a trip world; its gate home comes from the generator's `gateSite` (Portals.h `tripGate`). Tests: `fishing_test`
- **Combos:** an attack's follow-ups are `next_light` / `next_heavy` in movesets.toml (with `display` and `desc`: the combo display, `ui/ComboView.h`, shows them, so give every new attack a name); a press is queued by `combat::queueCombo` and taken at `combo_from` (CombatMoves.h `advanceAttack`). Each attack's clip in anim_map.toml `[attacks]` needs a measured `strike` (`STRIKE_PROFILE=<clip> hit_test`; `STRIKE_PATH=1` prints the tip's path) and may have a `rec` clip. A new clip must still hit a body 4-6 voxels ahead (hit_test's swings and duel); clips that lean far in miss close targets. Tests: `combat_test` (branching combos), `hit_test`
- **Spells:** spellbooks: an item with `categories = ["spellbook"]` (`IC_SPELLBOOK`), `cast = "<attack>"` and a `held_model` (the book, held while it casts: `AttackState::item`, `Simulation::handsOf`); it goes in the X/Y/B slots or the off hand. The attack's `effect` (movesets.toml) runs in `Simulation::castEffects`: `windburst` (a cone), `ice_spike` (a projectile: `Simulation::launch` / `flyProjectiles`, `effect_damage`, `effect_speed`, `effect_place`). Where a projectile hits the world it leaves a structure (`Simulation::takeLandings` → `GameSession::tickWorld` → `placeEffect`); structures with `lifetime` (kind `effect`, e.g. `ice_spike` in structures.toml) are removed by `StructureManager::tick`. New book models: `tools/gen_held_models.py` `spellbook()`. Test: `spell_test`
- **Cooking and drinks:** recipes are data (data/registry/recipes.toml, game/Cooking.h `gRecipes`; a station's menu ui/CookScreen.h, the cooking pot is station "pot"); an "any" input matches items.toml `cook_as` (give new fish `cook_as = "fish"`). Drinks are items with `drink = { health, stamina }` (shares of max) and `cast = "drink"`: the gulp is Simulation `drinkUp` at the cast's active window (game/Drinks.h `gulp`); `leaves` names what's left (the can), also given back by cooking. Thrown cans: cast "throw_can", Simulation `throwCan` (a Projectile with `drop`: a Woodcutting pickup where it stops). Test: farm_test.
- **Farms and food:** plan::Farm (game/BuildPlan.h; PlanManager `addFarm`, `plotAt`, `forEachPlot`), `world/Farms.h` (`FarmStore`: plots' crops, watering, growth by DayClock::day, drawing; farms.dat; `foodEffects`), `game/Crops.h` + `data/registry/crops.toml`, items `food = {…}` / `water_can`, WorldRequest Op::Farm / Eat; village farms and the daily work: `world/VillageEconomy.h` + `data/registry/village_economy.toml` (economy.dat). Crop pictures: `tools/gen_crop_textures.py`. Console `farm`, `farmday`, `economy`. Test: `farm_test`
- **Starting kits:** `data/registry/kits.toml`, `game/Kits.h`
- **Chests and loot:** `world/Chests.h` (`ChestStore`), `game/Container.h`, `game/LootTables.h` (`loot.toml`), `game/DevKit.h`
- **Editing tools:**
  - `game/DevTools.h`: fill, brush, copy/paste operations, shared by tools and commands
  - `game/CubeTool.h`
  - `chunk/PasteSystem.h`
  - `world/VoxelVolume.h`: a detached box of voxels, with rotation
- **Spells:** data in `data/registry/spells.toml` (`game/Spells.h`, `gSpells`: deliveries, uses, effects, triggers, look; each spell's cast attack `spell:<id>`); run by `sim/SpellSystem.h` (the Simulation is its `SpellWorld`); cast poses in `anim_map.toml [casts]`; books `items.toml spell = "<id>"`; NPCs `npcs.toml casts`; console `cast`, `spells`. Test: `magic_test`
- **The grapple:** `game/Grapple.h` (aim, constants), `game/GrappleState.h` (on `Human`), `VoxelPhysics::grappleTick` / `swingStep`, `Simulation::grappleOk` / `followGrapple`; blocks flagged `grapple`; items with `grapple = { range, speed }`; input action `grapple`. Test: `grapple_test`
- **Console:** `game/Commands.h` (`reg.add(name, usage, help, fn)`)
- **Items / inventory:** `game/ItemRegistry.h` (`items.toml`, tools via `ToolKind`), `game/Inventory.h` (50 slots, equipment links)
- **Modes:** `game/GameMode.h`: Survival vs Test Play is per *player*; `rules.*` flags
- **Terrain generation:**
  - island: `worldgen/IslandGenerator.h`, chart in `IslandChart.h` / `BiomeCollapse.h`, erosion in `TerrainBake.h`
  - flat: `FlatGenerator.h`
  - sky (Mushroom Islands): `worldgen/SkyGenerator.h`, layout in `data/worlds/mushroom_islands.toml`; its far view `render/SkyFarView.h` (cells: `world/SkyCells.h`); tiles `tools/gen_sky_textures.py`
  - plants, trees, landmarks: `world/Decorations.h` + `decorations.toml`
- **Saving:** `world/WorldSaveManager.h` (`saves/` and `devworlds/`), `server/SaveStaging.h`. Per-world files: `world.vxrp`, chunk edits, `structures.dat`, `containers.dat`, `npcs.dat`, `player.dat`, `lowres.dat`.
- **Shader effects and their toggles:** every effect must have a plain option (Eddie). In `game/Settings.h` (Settings screen; settings.toml `[world]` / `[view]`): `plantStyle`, `waterStyle`, `glassStyle`, `roofStyle`, `sunShading`, `terrainShadows`, `cloudShadows`, `skyFarView` (render/SkyFarView.h), plus `renderScale` and `occlusion` (hidden chunk culling). `uPlantStyle`, `uWaterStyle` are set in `renderer/OpenGLRenderer.h`; glass changes the mesher's table (main.cpp rebuilds it), roofs switch `RoofRenderer` on or off, the terrain light ones are in `render/TerrainLight.h` / `shaders/terrainlight.glsl`. Plants: `shaders/chunk.vert` sprite branch (offset, bent normal, wind from `render/Wind.h`); water: `shaders/chunk.frag` (flow map `uFlow` from `TerrainGenerator::flowAt` via `WorldStreamer::bakeFlow`)
- **Light:** `world/LightBake.h` (baked RGB + sky cells), `render/Sky.h`, `world/DayClock.h`

## Data (`data/`)

- `registry/blocks.toml`: blocks (id, material, flags, light, `render = "sprite"`)
- `registry/items.toml`: items (block items are made automatically)
- `registry/structures.toml`: build pieces, doors, trees, spawners, chests, stations (drawn models with `legend` + `layers`)
- `blueprints/*.toml`: whole buildings made of pieces (game/Blueprint.h)
- `registry/decorations.toml`: plants, decor, ground, landmarks, trees per biome
- `registry/`: movesets, npcs, factions, loot, outline
- `resourcepacks/<pack>/atlas.png` + `atlas_config.toml`: block textures (16 px tiles), UI theme; `active_pack.txt` names the pack in use (`jrpg`). A new block needs a `face_map` entry **in every pack**.
- `controls/keyboard.toml`, `settings.toml`, `characters/`, `animations/`, `models/held/*.vxm`

## Recipes

- **New block:** add an entry to `blocks.toml` (next free id), then a tile and `face_map` in each resource pack. Pick a tile no face_map uses, **counting sprites' `span = [w, h]`** (a plant drawn across several tiles: its transparent corners look blank but are its own). The near-black filler tiles in row 15 are free; `icon_test` fails if a block lands on a sprite's tile.
- **New build piece:** add a `[[structure]]` to `structures.toml` with a size or drawn `layers` (or `shape = "slope" | "gable" | "stairs"`), `part`, `menu = true`, `needs_support`, and `materials = { key = "block" }` for variants (`{m}` in the name, `"$"` as a legend value means the material's block). No C++ needed. Furniture: unturned, its front faces -z.
- **New village building:** add a builder function to `tests/blueprint_test.cpp` (it uses the hammer's snapping, so the file is known to place; `B.at()` places exactly, like a locked and nudged hammer; `B.facing(dir)` turns a piece's front), add it to `designs`, run `blueprint_test --write`. Build with plain walls so the village palette dresses them. `VOXELRPG_DUMP=<dir>` writes voxel dumps, `<name>_styled.txt` in a palette. Or build it in game and use the hammer's Copy tab; give it tags (`house`, `work`, `storage`, `smithy`, `plaza`) in the file so villages pick it.
- **New console command:** `reg.add(...)` in `game/Commands.h`.
- **New screen:** subclass `UIScreen`, add a `GameState`/`ScreenResult`, wire it in `main.cpp` "Screens".
- **New key:** add it to `InputAction.h`, the bindings table in `InputManager.h`, and `keyboard.toml`.
- **New test:** add `tests/x_test.cpp` and the CMake lines; reuse `TestWorld.h`.
- **New player tool:** an item in `items.toml` with `tool = "..."`, a `ToolKind` in `game/ItemRegistry.h`, its keys in `PlayerInteraction::update` (see the hoe and blast wand) ending in `submit(request(...))`, what it does in `WorldActions::act`, its check in `ServerHost::allowed`, and add it to `kits.toml` to hand it out. Then it works on servers too.

## Saving tokens

- Grep for a symbol before opening files; most names are unique and descriptive.
- Read `ROADMAP.md` "Next" and "Known gaps" instead of rediscovering them.
- Prefer a headless test over running the game: the game is slow without a GPU.
- Update this file when you add a folder, a major system or a recipe.
