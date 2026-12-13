# Grass and the painted ground

The ground, the grass on it and the far land are coloured by the same few
functions in `shaders/paint.glsl`. That's the one rule here: **anything that
draws grass calls `paintGrass` / `paintTip`**, so the blades, the ground under
them, the grass cards and the far terrain always agree, in every biome.

## The painted ground

With Settings > Ground look: Painted, the smooth ground isn't textured from
the atlas. Each block has a **paint class** (grass, dirt, sand, rock, snow,
mud...), set in `main.cpp` from its name and material, and `paintColor`
colours each class from slow world-scale noise:

- **masses**: broad swells of lighter and darker ground (`paintMass`),
- **drifts**: slow patches where one colour gives way to another (`paintCool`),
- for rock, bands and strata; for sand, ripples.

There's no tile to repeat, so a hillside reads as one painted surface. Light
is then cut into a few flat bands (`paintShade`).

## Grass colours by biome

Each biome has **two pairs of grass colours**, A and B, each a **base** (the
ground and the blades' roots) and a **tip** (what the blades reach up to). The
drift noise moves between A and B across the land; sunny swells lean toward
the tip.

They're in `data/registry/biomes.toml`:

```toml
[default]                          # every biome not listed, worlds without biomes
grass_a = ["#5E9A34", "#C8D86A"]   # base, tip
grass_b = ["#4E8C4A", "#9CC27A"]

[[biome]]
name = "swamp"                     # the biome's key, as decorations.toml spells it
grass_a = ["#4E7A3A", "#9AAE62"]
grass_b = ["#4F8F86", "#A6CFC0"]   # the blue-green pair
```

How it gets to the shaders:

1. When a world loads, the **terrain light map** (`render/TerrainLight.h`)
   reads every cell's height *and* its biome from the generator in one pass.
2. `render/BiomeColors.h` colours that grid from biomes.toml and softens it
   across borders (a box blur over 5 cells), into 4 layers (base A, tip A,
   base B, tip B) on texture unit 16.
3. `paint.glsl` `biomeGrass` samples it (the borders wander a little with
   noise so they don't follow the cells' straight edges).

Settings > Grass colours: **One palette** uses the `[default]` everywhere.
Editing biomes.toml needs no re-bake: reloading the registries re-colours the
map.

## Grass blades, cards and distant grass

From near to far (distances in [level of detail](lod.md)):

| | What | Code | Setting |
|---|---|---|---|
| Blades | thin blades made on the GPU each frame from a small map of the ground round the camera; a few per voxel near, thinning with distance; bend with the wind | `render/GrassField.h`, `shaders/grass.*` | Grass: Off / Short / Full |
| Cards | clumps of grass on cards past the blades | `gGrassFar`, `shaders/grasscard.*` | Grass far |
| Distant | low cards over the land past those | `shaders/grassfar.vert` | Grass distant |
| Far off | the far terrain painted in the grass's own colour, blades and all | `paintGrassFar` in `far.frag` | Grass far off: Ground / Grass |

Blades grow only on grass blocks: not where a plant block already stands, not
on paths, not under water; darker under leaves. They cast no shadows.

## Ground patterns

Some blocks show a higher-res **pattern** on the painted ground instead of a
plain colour. The first is the **dirt path** (`dirt_path`, the Vertical
Slice's roads): packed brown dirt with pebbles, grit and hairline cracks.

- The patterns are `data/textures/ground.png` (256 px over 16 voxels: 16
  pixels a voxel), made by `tools/gen_ground_textures.py`. Re-run it; don't
  hand-edit the png. It also draws each pattern block's tile into every
  resource pack's atlas for the textured look (it refuses a tile another block
  or sprite uses).
- A block opts in with `ground = "path"` in blocks.toml
  (`VoxelRegistry::ground`; `GROUND_STYLES` lists the names in the png's order).
- `shaders/smooth.frag` `groundPattern` cuts the pattern's grey into **4 flat
  tones** of the block's colour, lays big worn patches over it from world
  noise (so the 16-voxel tile never visibly repeats), and **tilts the light by
  the pattern's slopes**, so each pebble has a lit side and a shaded side.
  Texture unit 17.
- Settings > Ground detail: **Plain** uses the paint colour instead.

To add a pattern: add a maker and its name to `NAMES` in the script, the same
name to `GROUND_STYLES`, re-run the script, and give a block `ground = "<name>"`.
