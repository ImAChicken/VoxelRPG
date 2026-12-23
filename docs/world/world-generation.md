# World generation

A world is made from its **seed** and its **world type**, the same way every
time. Nothing about an unedited chunk is saved: it's generated again from the
seed when it's needed. Only edits (and the things placed in the world) are
written to the save.

## The world types

`worldgen/WorldType.h` lists them; New World offers them.

| Type | Key | What it is | Code |
|---|---|---|---|
| Classic | `classic` | rolling hills from noise: the base class's own world | `chunk/TerrainGenerator.h` |
| Island | `island` | one designed island: mountains, plains, coast, forest and swamp | `IslandChart.h` → `IslandGenerator.h` |
| One biome | `single` | one biome everywhere, with its own features | `IslandGenerator.h` |
| Flat | `flat` | a level field, no structures: for testing | `FlatGenerator.h` |
| Dungeon | `dungeon` | an undead crypt grown from tiles, boxed in by rock | `DungeonGenerator.h`, `dungeon/` |
| Mushroom Islands | `sky` | floating mushroom islands over a void | `SkyGenerator.h` |
| Caribbean Village | `caribbean` | [Resort layout, mountain trails, fishing and saved lots](caribbean.md) | `CaribbeanGenerator.h` |
| Starter Island | `starter` | a small floating island: a lake, a home, a portal | `StarterGenerator.h` |
| Valley | `valley` | a valley ringed by mountains; follow the river up to the high lake | `ValleyChart.h` → `ValleyGenerator.h` |
| Vertical Slice | `slice` | the test map: six lakes joined by wide roads through maple country | `SliceChart.h` → `SliceGenerator.h` |
| Vertical Slice 2 | `slice2`, `slice2_glimmer` | an island in the sea: from a wide beach the land climbs past lakes, rivers and mountains to the big lake's plateau. Started at the beach, or by the Glimmer portal | `SliceChart2.h` → `SliceGenerator.h` (version 2) |
| Vertical Slice 3 | `slice3` | Slice 2's places on a smaller island: its size and how much its trails wind are chosen, with little beach |

## Columns: the one question a world type answers

Every world type is a subclass of `TerrainGenerator` (`chunk/TerrainGenerator.h`).
The heart of it is one function:

```cpp
virtual TerrainColumn column(int wx, int wz) const;
```

It says what one vertical column of the world is made of, bottom to top:

| Field | Meaning |
|---|---|
| `deep` | the block deep down (stone) |
| `sub`, `subDepth` | the layer under the surface (dirt, 6 deep) |
| `top` | the surface block (grass, sand, dirt path...) |
| `ground` | the first voxel above solid ground |
| `fluid`, `waterLevel` | water or lava filling up to this height, if any |
| `deck`, `deckY` | an optional layer above that (bridges) |
| `eco` | the biome there (used by decorations, fishing, grass colours) |
| `strata` | rock layers that show as bands in canyon walls |
| `floor`, `under` | a floating column (the sky world): air below `floor` |

The base class turns columns into voxels for a whole chunk
(`generateChunk`, which touches no shared state so worker threads can run it
in parallel), then adds what grows and stands on top. A world type also
overrides, as it needs:

- `getSurfaceY()`: the ground height (spawning, placing buildings),
- `treeInCell()`: whether a cell holds a tree, where, and which kind,
- `decorInCell()`, `rockInCell()`: other decorations and rocks,
- `spawnPoint()`, `villageSites()`, `gateSite()`, `seaLevel()`, `flowAt()` (rivers)...

## Charts: designed worlds

The designed worlds don't build terrain straight from noise. They first make a
**chart**: a coarse plan of the whole world, one cell per chunk or a grid of
samples, deciding *what* each place is (lake, mountain, maple forest, road,
village). The generator then decides *how it looks up close* by blending the
chart smoothly and adding each biome's own relief.

- **Island**: `IslandChart` is made by a biome "collapse" (`BiomeCollapse.h`,
  rules in `BiomeTable.h`), then `IslandGenerator` blends heights between cell
  centres, mixes biomes along ragged borders, cuts river valleys and sea cliffs.
- **Valley**: `ValleyChart` lays the river, tiers and camps; the climb from the
  gate to the high lake is the fishing loop's first destination.
- **Vertical Slice**: `SliceChart` lays sections out as warped Voronoi cells:
  mountains round the edge, maple forest inside them, six lakes, the Hollow,
  and roads joining them. Mocked up first in the browser
  (`tools/vertical_slice_map.html`), then the same rules in C++.
- **Vertical Slice 2**: `SliceChart2` is the browser preview's generator
  (`tools/vertical_slice2_map.html`) ported line for line, so a seed makes the
  same world in the game as in the preview (`slice2_test` checks them against
  each other). See [Vertical Slice 2](#vertical-slice-2) below.

The New World screen draws a chart as the world's map.

## Biomes

A column's `eco` is an island biome id (`worldgen/IslandChart.h`), spelled in
the data files by its key (`maple_forest`, `swamp`, `plains`...: `decor::biomeKey`).
The other world types map their own areas onto the same ids, so the data files
work across worlds. What a biome affects:

- which trees, plants and decorations grow (`data/registry/decorations.toml`),
- what fish bite (`data/registry/fish.toml`),
- the grass colours (`data/registry/biomes.toml`; see [grass and ground](../rendering/grass-and-ground.md)).

## A world without plants

A world setting leaves the plants, bushes, logs and stones off all dry land, so the ground and the drawn grass
blades can be seen by themselves. Trees, landmarks, ground patches and water plants stay, and the land is the same.
It's `landplants=off` in `world.vxrp` (left out: they grow), read by `TerrainGenerator::setLandPlants` before the
first chunk is made, on a server and its clients alike. Ways to set it:

- **New World > Extras > Plants** (every type but Flat, which has its Grows row, and Dungeon);
- a gate: a destination in `portals.toml` with `land_plants = false` ("Slice 2, no plants");
- the console: `landplants on|off`, from the next time the world is opened. Chunks changed by hand keep theirs.

## Vertical Slice 2

The starter fishing island's gate lists Vertical Slice 2 alongside Vertical Slice.
The shared portal registry uses vertical_slice_2 for a four-hour instance
of slice2 on seed 4 (it has the rare landmark and its golden pole), starting at the beach. The gate there leads home.
"Slice 2, no plants" (vertical_slice_2_bare) is the same island without plants.

Eddie, 2026-12-13: an island in the sea, built in the browser preview first
(`tools/vertical_slice2_map.html`, the "Vertical Slice 2 map" artifact: its
sliders and rules list are the design), then the same code in C++.

| Part | The rule |
|---|---|
| Island | warped Voronoi sections inside an irregular rounded outline; outside it ocean, two rows of beach inside it |
| Corners | where the diagonals meet the coast: the spawn's (a wide beach), the big lake's opposite, the mystery lake's in one of the others |
| Lakes | the big and mystery lakes in their corners, three more apart; every lake two whole sections clear of the beach; each at its own level, climbing from the spawn to the big lake |
| Heights | lake, ring-road, beach and ocean sections fixed; the rest the same climb with mountains lifted on it, then erosion over the mountains. Two thirds of the coast ends in sheer cliffs |
| Roads | the first slice's rules (a spanning tree of the spawn and the lakes, one more link, ring roads), never up a step steeper than a road can climb. The portal two sections in on the spawn beach, its road on to the fishing shack by the sea |
| Rivers | built from the bottom up: each lake flows to the sea, a lower lake or a lower river. A river that comes into a lake's section ends in that lake or on its outflowing river. Never off a cliff or along a cliff top. Each starts at its lake's water level and only falls |
| Trails | where a river joins two lakes no road does, a trail beside it (18 wide), and the rare landmark beside it where it's most desolate |
| Biomes | one per section: beach; the Hollow (the mystery lake and one ring); plains along the first road (the spawn to Lake 1); the big lake's plateau; the rest by where it sits on the climb, plus how rugged it is |
| Glimmer meadow | the rare landmark's section (about one world in four). Teal-tipped grass, and flowers that glow teal and violet (`glimmer_bloom`, `glimmer_bell`) |

The lakes are kept in the first slice's order (Lake 1, the big lake, the
mystery lake, then Lakes 2 and 3), so the first slice's places carry over:
the bonfires, the ATV park at landmark 1, the bandit tower at landmark 2, the
fountain at 3, the Mushroom King's clearing at 4, the second golden pole at the rare landmark ([corruption](corruption.md)), and the fishing shack, which
here faces the sea with its pier out over it.

Who waits along the roads between them: [trail spawns](trail-spawns.md).

**The Mushroom King's clearing** (landmark 4, both slices) needs 124 voxels of
open ground, so it isn't put right on the landmark: `SliceGenerator::kingSpot`
tries spots round it for one that's dry, level and clear of the roads, rivers
and other places. That ground is levelled and covered in mycelium. When you
come near, `GameSession::placeClearing` builds the ring of giant mushrooms, open
where the road is nearest, and `tickKing` puts him in the middle. Once beaten he
stays dead there (`king_down` in sky.dat). `portal corrupt tp 4` takes you to the
way in.

`SliceGenerator` (version 2) turns the chart into columns: the chart's eroded
heights with fine noise on top, the sea at y 160, sheer rock where the cliffs
are, rivers cut in (20 wide, their water falling along them, gorge walls
graded back), and each section's biome.

**The Glimmer portal start** (`slice2_glimmer`, New World's Start row): the
world's seed is the first one up from the one given whose world has a Glimmer
meadow (`slice2::glimmerSeed`, saved as the world's seed). The gate home stands
in the meadow's middle and you arrive by it. It will become an unlock later.

### Where rivers meet lakes (Slices 2 and 3)

The plan works in samples 32 voxels apart, and the drawn shore of a lake is softened and wobbled, so it can lie a few
strides inside the plan's. `SliceGenerator::riversIn` therefore carries each river on past the plan's shore to open
water, at the lake it leaves and the lake it enters. (Eddie, 2026-12-23, "Noticed an issue with the river continuity":
one stopped at a bank of sand, 10 voxels under the lake behind it. The plan had taken its first level from the lake's bed.)

Where the land beside a river is lower than its water, `column2` gives it a low bank. `slice3_test` walks every river:
joined at both ends, never uphill, never over its banks (`SLICE3_RIVERS=40` tries 40 maps of each slice). On a few maps
other than the portals' own, the plan leaves a stray scrap of lake far from the rest, and a river there starts or ends by itself.

### Bridges (Slices 2 and 3)

Eddie, 2026-12-21: "We need bridges over the rivers that cut through roads". Wherever a road or a trail comes over a
river there's a bridge, made with the land (no structures placed, nothing saved):

- **The deck** is planks at the road's own height and along its own line (`TerrainColumn::deckY`, set in
  `SliceGenerator::column2`), as wide as the road and a rail each side: 36 voxels for a road, 18 for a trail.
- **The road clears the water.** Its height is never less than `BRIDGE_CLEAR` (6) over the river, and it climbs to that
  at the roads' usual 1 in 4 (`GradedRoads::add`, `leastAt`). The same rule keeps beach roads out of the sea.
- **Its banks stay up** to the water's edge, faced in cobblestone, so a span is short even across a gorge.
- **Beams, posts to the riverbed and the rails** are stamped with the chunk (`carveSection`).
- `getSurfaceY` is the deck on a bridge, so what's spawned there stands on it.

`slice3_test` walks every road of both maps for water and drops, then crosses every bridge of the gate's map on foot and
on an ATV, both ways. `SLICE3_BRIDGES=1` lists where they are.

## Vertical Slice 3

Eddie, 2026-12-21: "I think the vertical slice map is too big right now. Can we make slice 3 with a few size toggles? Also
we need toggles for the windiness of the trails. Less beach. There was too much open beach with nothing to do."

It's Slice 2's planner with other numbers (`slice2::params3` in `SliceChart2.h`), so every place carries over: five
lakes, the shack, the ATV park, the tower, the fountain, the King's clearing, the golden pole. New World > Slice >
Version: Slice 3 has the two rows, with the map drawn beside them as you choose.

The default is Medium with Winding trails (Eddie: "the default way to go but let's leave the other options in the
generator").

| Size | Across | Land next to Slice 2's |
|---|---|---|
| Small | 56 chunks | about a sixth |
| Medium | 72 chunks | under a third |
| Large | 96 chunks | half |

| Trails | How much longer than straight lines |
|---|---|
| Straight | 2%: only round cliffs and water |
| Gentle | about 10% |
| Winding | about 25% |
| Twisty | about 40% |

- **The world is still 128 chunks**, with the island in the middle and open sea round it. The map shows only the island.
- **Trails** wind because the ground costs more away from the lines where a slow noise crosses its middle
  (`Params::wander`, `wanderSize`), so a road follows those lines. It still never crosses water or a cliff.
- **Beach:** Slice 2 has two rows of beach sections all round and a wide one at the spawn, 38% of its land. Here
  there's none but a small one at the spawn, and even that is sand for only about 130 voxels from the water, meadow
  behind (`SliceGenerator::biomeAt`). Elsewhere low ground meets the sea in a strip about 30 voxels wide. About 5% of
  the land in all.
- **Deep lakes** (Eddie: "Maybe we can make the lakes deeper. We didn't have swimming before"): you wade in as before, then
  the bed goes on down with the way from the shore (`Params::lakeDeep`; `SliceGenerator::column2`), to 50 or 60 voxels in
  the middle of a small lake and about 70 (23 ft) in the big one. The bed is held up to a shelf 2 or 3 deep right at the
  waterline, so you can walk out nearly anywhere (Slice 2's can drop 6 or more there). Slices 1 and 2 keep their neck-deep lakes, as their
  worlds were made.
- The ATV park looks further off, then on rougher ground, until it finds a lot; plain lakes are two sections or more.
- The choices are kept in world.vxrp (`slice.size`, `slice.trails`; `WorldGenParams::sliceSize`, `sliceTrails`), which
  a server sends its clients.
- The gate's list has one (portals.toml `vertical_slice_3`: `map_size`, `trails`, `seed`): medium, winding, seed 5,
  which has the Glimmer meadow and its second golden pole.
- The browser preview is Slice 2's only: New World's is the one to use here.
- Script: `newworld <name> <seed> slice3 [size] [trails]`, `newpage slice3 [size] [trails]`. Test: `slice3_test`
  (`SLICE3_SEEDS=10` for more maps, `SLICE3_MAP=<dir>` to draw them).

## Trees and decorations

Trees and decorations are **recipes** in `data/registry/decorations.toml`,
built into voxel shapes once per variant (`world/Decorations.h`). Where they
go is decided per cell by the generator (`treeInCell`, `decorInCell`), so a
tree exists only in the seed until something changes it. When a chunk is
generated, the shapes that reach into it are stamped in.

Because the same function places them, the far terrain asks the same question
(`farTree`) to draw distant trees exactly where the real ones stand. See
[trees](../rendering/trees.md).

## Streaming and saving

- **Streaming** (`world/WorldStreamer.h`): chunks near the player are loaded
  or generated, then meshed, on worker threads; the main thread only picks
  what's needed next and uploads finished meshes. Chunks are meshed out to
  Settings > Chunk distance; two more rings are kept as data only (for
  physics), nearest your heading first. Past them, the [far terrain](../rendering/overview.md)
  draws the world straight from the generator.
- **Saving** (`world/` save code): a world is a folder in `saves/` with its
  settings (`world.vxrp`: type, seed, size), the chunks that were edited,
  structures, chests, NPCs and the players. Instances (dungeon runs) are world
  saves inside the main world's folder. See [dimensions and dungeons](dungeons.md).
