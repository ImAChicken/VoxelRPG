# Data and registries

**Data over code** is the engine's first rule: anything you might want to
tune lives in a TOML file in `data/registry/`, not as a constant in C++. Most
of them reload in game with **F6** (`reload_registry` in
`data/controls/keyboard.toml`); a few apply only to new worlds or new players,
and each file's header says so.

Each file opens with a comment block explaining its fields: that header is the
reference for the format. This page says what each file is for.

## The world

| File | What it holds | Read by |
|---|---|---|
| `blocks.toml` | every block: id, name, flags (solid, plant, grapple...), `floats` ([water plants](../rendering/water.md#water-plants)), light it gives and lets through, `smooth`, `material`, `color`, `bark`, `ground` pattern, sprites | `voxel/VoxelRegistry.h` |
| `decorations.toml` | what dresses the ground: trees (`[[tree]]` recipes), plants, bushes, logs, ground patches, landmarks; which biomes they grow in | `world/Decorations.h` |
| `biomes.toml` | each biome's two pairs of grass colours (the Glimmer meadow's teal and violet among them) | `render/BiomeColors.h` ([grass](../rendering/grass-and-ground.md)) |
| `detailed.toml` | detailed blocks: a pattern, its colours and depth for each of the hammer's hi-res [building materials](../rendering/building-materials.md) (F7 reloads it) | `game/DetailedBlocks.h` |
| `structures.toml` | multi-block structures that are one object in the world: building pieces, doors, stations | `game/StructureRegistry.h` |
| `palettes.toml` | building palettes: a block for each role of a building (wall, roof, floor, trim) | `game/Palettes.h` |
| `portals.toml` | portals and the dungeons behind them | `world/Realm.h` ([dungeons](../world/dungeons.md)) |
| `atv_park.toml` | the Vertical Slice's ATV park layout (written by `tools/atv_park.html`) | `worldgen/AtvPark.h` |

## Items, combat and magic

| File | What it holds | Read by |
|---|---|---|
| `haircuts.toml` | sculpted hairstyle profiles keyed by avatar mesh name, reloaded by F6 | `character/AvatarPieces.cpp` |
| `clothing.toml` | cosmetic garment slots, material tags and movement settings ([avatar layers](../engine/avatars.md)) | `character/AvatarPieces.cpp` |
| `items.toml` | everything that isn't a block (ids 1000 and up; every block is also an item with its own id): tools, weapons, food, fish, prices (`value`) | item registry |
| `kits.toml` | named kits (`items`, `include` of the `kit` command's lists), and `[world]`: which kit a new character gets by world type | [Characters](../engine/characters.md) |
| `movesets.toml` | how each kind of weapon fights: attacks, combos, steps, hit windows (the martial staff's among them) | [combat](../engine/combat.md) |
| `spells.toml` | spells, built from parts (no code for a new spell); each costs mana (`cost.mana`, [combat](../engine/combat.md#mana)) | `game/Spells.h`, `sim/SpellSystem.h` |
| `loot.toml` | what containers hold before anyone looks | `game/LootTables.h` |
| `weapon_fx.toml` | held model colors, anchors, emitters, arcs and element | `render/WeaponEffects.h` |
| `elements.toml` | school colors, local light, impact bursts and debris | `render/ElementEffects.h` |
| `particles.toml` | particle bursts, fired by id (`particle <id>` in the console to try one) | `render/Particles.h` |
| `outline.toml` | glows and flashes on a character's outline | `render/OutlineFx.h` |

## People and creatures

| File | What it holds | Read by |
|---|---|---|
| `npcs.toml` | NPC types: body, look, weapon, style of fighting, faction, voice; a monster's `swings` (`range`, `leap`, `poses`, `next` and more: [combat](../engine/combat.md)), `spawn_pack`, `body.rune`, `body.motion`, style `"hunt"` (`hunt_orbit`), `prize` (what it leaves floating where it falls: [dropped items](../engine/dropped-items.md)) | `npc/NpcTypes.h` |
| `factions.toml` | who is on whose side | `npc/Factions.h` |
| `roaming.toml` | groups of enemies that turn up in the world round each player | `sim/Roaming.h` |
| `trail_spawns.toml` | who waits along each trail of the Vertical Slices ([trail spawns](../world/trail-spawns.md)) | `world/TrailSpawns.h` |
| `villagers.toml` | who lives in a generated village: names, jobs, haunts | `game/Villagers.h` |
| `village_economy.toml` | a village's daily work | `world/VillageEconomy.h` |
| `dialogue.toml` | what villagers and guards say | `game/Dialogue.h` |

## The fishing loop and the economy

| File | What it holds | Read by |
|---|---|---|
| `fish.toml` | fish, junk, chests and monsters on the line; which water, biomes and lakes they bite in ([Fishing](../engine/fishing.md)) | `game/Fishing.h` |
| `recipes.toml` | what a station makes: the cooking pot (`pot`), field crafting sat at a fire (`field`: the Can Lure from an empty can, Cut Bait from a small fish); "any" matches an item's `cook_as` or `tags` | `game/Cooking.h` |
| `crops.toml` | crops grown in farm plots | `world/Farms.h` |
| `traders.toml` | what a trade menu sells and buys (`buys`: fish, weapons, gear, spellbooks, food, crops, tools, loot, all; [the economy hub](../world/economy-hub.md)) | `game/Trade.h` |

## The MP3 player

| File | What it holds |
|---|---|
| `radio_stations.toml` | internet radio stations (MP3 streams) |
| `audiobooks.toml` | LibriVox audiobooks (public domain only) |

## Other data folders

- `data/resourcepacks/<pack>/`: a pack's block atlas (`atlas.png`,
  `atlas_config.toml`: which tile each block's faces use) and UI pictures.
  `active_pack.txt` names the one in use. A pack can carry its own versions of
  generated textures under `textures/` (the game prefers them).
- `data/textures/`: generated pictures (bark, ground patterns, leaf cards,
  tree pictures...). Most come from a script in `tools/`: re-run the script
  rather than editing the png. See [tools and tests](../tools/tools-and-tests.md).
- `data/blueprints/`: buildings as lists of pieces (the village's buildings).
- `data/models/`: monster models imported by `tools/import_monster.py`.
- `data/controls/`: key and pad bindings.
- `data/settings.toml`: the settings (the game writes it).
