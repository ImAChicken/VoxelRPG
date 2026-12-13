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
| Starter Island | `starter` | a small floating island: a lake, a home, a portal | `StarterGenerator.h` |
| Valley | `valley` | a valley ringed by mountains; follow the river up to the high lake | `ValleyChart.h` → `ValleyGenerator.h` |
| Vertical Slice | `slice` | the test map: six lakes joined by wide roads through maple country | `SliceChart.h` → `SliceGenerator.h` |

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

The New World screen draws a chart as the world's map.

## Biomes

A column's `eco` is an island biome id (`worldgen/IslandChart.h`), spelled in
the data files by its key (`maple_forest`, `swamp`, `plains`...: `decor::biomeKey`).
The other world types map their own areas onto the same ids, so the data files
work across worlds. What a biome affects:

- which trees, plants and decorations grow (`data/registry/decorations.toml`),
- what fish bite (`data/registry/fish.toml`),
- the grass colours (`data/registry/biomes.toml`; see [grass and ground](../rendering/grass-and-ground.md)).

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
