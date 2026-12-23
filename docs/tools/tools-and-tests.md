# Tools and tests

## Generated pictures: re-run the tool, don't edit the png

Many textures are drawn by a script or program, so they can be changed by
changing the rules and re-running it. **Editing the png by hand loses the
change the next time the tool runs.** Run each from the repo root.

| Tool | Makes | Run it after changing |
|---|---|---|
| `tree_impostors` (built with the tests) | the far trees' pictures: `data/textures/tree_impostors_*.png`, `.toml` | a tree recipe, bark, leaf cards, the trunk tubes ([trees](../rendering/trees.md)) |
| `tools/gen_bark_textures.py` | `data/textures/bark.png`: the bark patterns | a bark pattern |
| `tools/gen_leaf_cards.py` | `data/textures/leaf_cards.png`: leaf clusters | a leaf cluster |
| `tools/gen_grass_cards.py` | the grass clump pictures for the grass cards | a grass clump |
| `tools/gen_ground_textures.py` | `data/textures/ground.png` and each pattern block's atlas tile | a ground pattern ([grass and ground](../rendering/grass-and-ground.md)) |
| `tools/gen_roasted_fish.py` | each fish's roasted meal (id + 100) | adding a fish to `fish.toml` |
| `tools/gen_item_icons.py` | icons for items with no model (fish, food, crops, coins, the wolf pelt, meat and bone) | those items |
| `tools/gen_held_models.py` | held tool and weapon models (`data/models/held/`) | a held item's shape |
| `tools/gen_planks.py`, `gen_wall_textures.py`, `gen_palette_textures.py`, `gen_furnishing_textures.py`, `gen_marker_textures.py`, `gen_sky_textures.py`, `gen_crop_textures.py` | atlas tiles in every resource pack for those blocks | those blocks |
| `tools/gen_font_glyphs.py` | missing glyphs in the UI font | a symbol the font lacks |
| `tools/gen_pad_glyphs.py` | controller button pictures | |
| `tools/make_heights.py` | a pack's `heights.png` for Settings > Surface depth | a pack's tiles |
| `tools/avatars/export_avatars.py <builder dir> data/avatars` | data/avatars/ from the character builder (served on :8766; run `builder_consts.py <builder dir>` first): each base's skeleton and meshes, painted presets, baked hair (docs/engine/avatars.md) | the builder's bases change |
| `tools/import_monster.py <file.gltf>` | `data/models/monsters/<name>.vmon` from a rigged glTF; `--hold <held.vxm> --hold-bone … --hold-at … --hold-axes … --hold-scale … --name …` adds a held model riding one bone (the Bladefang's sword: the command is in its docstring and in npcs.toml); `--runes [--rune-at … --rune-axes … --rune-cell …]` tags the forehead's faces as the rune's canvas and the eyes (wolf_rune.vmon; the game paints the glyph on) | importing a monster |
| `tools/import_eye_sheets.py` | the painted eye styles from `art/eye_sheets/` | an eye sheet |

Code tools:

| Tool | Does | When |
|---|---|---|
| `tools/outline_header.py <header.h> …` | moves a header's function bodies (6 lines or more) into its `.cpp`, leaving declarations ([how the code is split](../getting-started/building-and-running.md#how-the-code-is-split-into-files)); `--dry-run` says what would move | big code written in a header |

Browser tools (open the html; they're also artifacts): `tools/vertical_slice_map.html`
(the Vertical Slice's map rules), `tools/vertical_slice2_map.html` (Vertical Slice 2's:
its generator is the one `worldgen/SliceChart2.h` ports, so a seed there is the
same world in the game; "Next with a rare landmark" steps to one with a Glimmer
meadow) and `tools/atv_park.html` (writes `atv_park.toml`).

## The tests

Every system has a **headless test**: a small program in `tests/` that checks
it without a window, built with `-DVOXELRPG_TESTS=ON` (`build.bat tests`,
`./build.sh tests`). Run them **from the repo root**; each prints its checks
and ends with `all passed`. `./build.sh check` builds and runs them all.

`tests/TestWorld.h` gives a test a flat stone world with real physics and a
Simulation, so a test can, say, swing a sword at an NPC and check the hit.

A new test needs a line in `CMakeLists.txt`, in both the `add_executable` list
and the `foreach`, and CMake's configure step re-run.

| Area | Tests |
|---|---|
| Worlds and generation | `flat_test`, `valley_test` (Valley and Vertical Slice), `slice2_test` (Vertical Slice 2: the same world as its preview, its ground, places and Glimmer portal), `slice3_test` (Vertical Slice 3: every size and trail choice has all its places, how much sand, how long the roads), `sky_test`, `smooth_test`, `worlds_test`, `trail_test` (the enemies along the slices' trails; `trail_test list` names the trails), `hub_test` (the Caribbean island kept behind the gate, its shops' counters and what each buys) |
| Characters | `hair_test` (hair that swings, and every avatar base's hair bones; from the repo root) |
| Rendering data | `impostor_test`, `biome_colors_test`, `icon_test` (also: no block uses a tile a sprite spans), `glass_test` |
| Building | `build_test`, `parts_test`, `piece_test`, `plan_test`, `blueprint_test`, `village2_test`, `home_test`, `shack_test`, `king_test` (the Mushroom King's clearing in both slices: its ground, its ring, him, his prize) |
| People and fights | `sim_test`, `npc_test`, `steer_test`, `combat_test`, `hit_test`, `bow_test`, `boss_test`, `slime_test`, `mushroom_test`, `serpent_test` (the sea serpent's line of bones), `monster_test`, `wolf_test`, `ragdoll_test`, `anim_test`, `villager_test`, `roaming_test`, `spawner_test` |
| Gameplay | `dev_menu_test` (every item is on a [dev menu page](#the-dev-menu); from the repo root), `completion_test` ([console Tab](#the-console)), `inventory_test`, `chest_test`, `fishing_test`, `farm_test`, `woodcut_test`, `grapple_test`, `magic_test`, `spell_test`, `atv_test`, `controls_test`, `slope_test` |
| Portals and dungeons | `portal_test`, `seamless_test`, `dungeon_test`, `tile_test` |
| Network and sound | `net_test`, `lan_test`, `wake_test`, `server_test`, `sound_test` |

Also built: `net_bot` (a fake player for a server), and benchmarks
(`light_bench`, `sections_bench`, `stream_bench`, `village_perf`).

## Looking at the game without a GPU

The game runs under Xvfb with Mesa's software renderer, slowly. A **test
script** drives it a line a frame: set `VOXELRPG_SCRIPT=<file>` with lines
like `world <name>`, `camat x y z`, `look yaw pitch`, `wait <frames>`,
`shot <file.png>`, `quit`, plus console commands (`cmd time noon`), and a few
that stand in for the player's hands: `hold <item>`, `attack light|heavy`,
`rest` (sit at the nearest fire), `restpick roast|craft|getup`, `devmenu <page>` (the dev menu open on that page,
counting from 0), `newworld <name> <seed> <type> [bare]` (bare: no plants on dry land), `frames <label>` (the frame
times since the last one: average, median, worst, how many over 25 and 50 ms, and the grass's CPU share), `console <tabs> <text>` (the console open with that typed and Tab pressed that many times). That's how
visual changes are checked: take a shot before and after. `AGENTS.md` has the
exact commands.

## The dev menu

Pause > Dev Menu gives any item to the player (or a villager). Its item pages are listed in
`src/game/DevMenuPages.h`: Blocks, Detailed Blocks, Player Tools, Weapons, Gear, Dev Tools, Decorations,
Spellbooks, Shields & Charms, Food & Drink (anything you eat or drink, raw or cooked), Fishing (everything
`fish.toml` can catch, bait and lures) and **Other**, which has whatever no other page shows (seeds, crops,
materials, coins), so a new kind of item is never missing from the menu. Structures comes last. The tabs wrap onto
more rows when they don't fit. `dev_menu_test` checks every item is on a page.

## The console

` opens it; `help` lists the commands (src/game/Commands.h). Up/Down go back through earlier lines; PageUp/PageDown
and the mouse wheel scroll back through what's been printed.

**Tab** completes the word being typed: a command name, or what that command takes next. One match is filled in;
several: what they all start with, then each Tab goes to the next (Shift+Tab back). While typing, the matches and the
command's usage line show above the input. What a command takes comes from its usage line
(src/game/Completion.h), so a new command completes with nothing extra:

| In the usage line | Tab offers |
|---|---|
| `<item>`, `<block>`, `<spell>`, `<type>`, `<table>`, `<structure>`, `<emitter>`, `<effect>`, `<command>` | those names (the lists are at the end of `registerDefaultCommands`: `reg.argList`) |
| `[player\|dev]`, `<x\|z>`, `[list \| place <name> \| reload]` | the words (for a choice, the word it starts with) |
| `<x y z>`, `[radius 4-256]`, `[count]` | nothing: a value to type (`x y z` is three) |
| `<item>...` | as many items as you like |

A new kind of name: add a list with `reg.argList("<name>", …)` and use `<name>` in the usage line.
`completion_test` checks it against copies of real usage lines.
