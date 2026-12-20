# Rendering overview

How the world gets onto the screen. OpenGL 4.6, no engine underneath: the
meshers turn voxels into vertices on worker threads, and a handful of shaders
in `shaders/` give everything one painted, toon-like look.

## Two ranges: voxel chunks and the far terrain

```mermaid
flowchart LR
    cam(("camera")) --> near["voxel chunks<br/>meshed from the voxels<br/>(Settings > Chunk distance)"]
    near --> far["far terrain<br/>drawn from the generator<br/>(Settings > Render distance)"]
    far --> sky["sky"]
```

- **Near: voxel chunks.** Each 128³ section is meshed from its voxels on a
  worker thread (`render/Mesher.h`, `ChunkMesher::build`) and drawn by
  `renderer/OpenGLRenderer.h` with `shaders/chunk.*` and `shaders/smooth.*`.
  What you edit is what you see.
- **Far: the far terrain** (`render/FarTerrain.h`, `shaders/far.*`). Past the
  voxel chunks, the world is drawn straight from the generator's columns as a
  height field in regions, coarser with distance (4 voxels between points
  near, 64 far). It never loads a voxel, so it reaches the whole world. Its
  trees are [picture cards](trees.md). A **near mask** hides it wherever a
  chunk is drawn from voxels, and a haze band softens the seam.

Every distance, fade and ring is in [level of detail](lod.md).

## How a chunk becomes a mesh

| Kind of block | Meshed by | Drawn with |
|---|---|---|
| Ordinary cubes (stone walls, planks, ores...) | `render/Mesher.h`: one face per exposed side, ambient occlusion per corner | `chunk.*` |
| Smooth ground (blocks with `smooth = true`: grass, dirt, sand, rock...) | `render/SmoothMesher.h`: a density field and surface nets, so hills are slopes, not steps (Settings > Ground: Smooth) | `smooth.*` |
| Tree trunks | `render/TubeMesher.h`: round tubes from the tree's skeleton (Settings > Trunks: Round) | `smooth.*` |
| Leaves | cubes, plus leaf cards near (`render/LeafCards.h`) and crown blobs | `leaves.*`, `crown.*` |
| Water | `Mesher` `emitWaterTop`: a wave surface with shore distances | `chunk.*` + `waves.glsl` |
| Glass | `ChunkMesher::panes`, drawn after the world | `chunk.*` |
| Plants and grass | sprites; grass blades and cards (`render/GrassField.h`) | `grass*.*` |

A smooth vertex carries up to 8 materials with weights, so two blocks blend
across a vertex instead of meeting at a hard edge.

## The painted look

Two looks exist for the ground (Settings > Ground look):

- **Textured**: the classic 16-pixel atlas tiles from the active resource pack
  (`data/resourcepacks/<pack>/atlas.png`).
- **Painted** (default): `shaders/paint.glsl` colours the ground by its *kind*
  (grass, dirt, sand, rock, snow...) with slow world-scale noise: broad
  swells of light and shade, drifts between two colours, no visible tiling.
  Each kind of block has a **paint class** (set in `main.cpp` from the block's
  name and material). Grass takes its biome's colours; blocks with a
  `ground = ...` pattern (the dirt path) show it. See
  [grass and the painted ground](grass-and-ground.md).

Light is then cut into a few flat bands (`paintShade`), the toon step. The
same functions colour the near ground, the grass blades and the far terrain,
which is why they match.

## Light

- **Block light and sky light** come from each section's light texture,
  baked on worker threads (`world/LightBake.h`; torches, lava, the sky
  reaching down).
- **The sun:** real-time shadow maps (`render/Shadows.h`, Settings >
  Real-time shadows), plus the **terrain light map** (`render/TerrainLight.h`):
  a world-wide height map baked from the generator at load, giving hills'
  shadows and sun shading far beyond the shadow maps (Settings > Sun shading,
  Terrain shadows). Cloud shadows drift across both.
- **Ordinary nights** use a teal horizon, deep blue sky, an ivory moon
  and a rippled moon reflection. The palette blends with the day clock.
  Sky.h moves cloud banks and wisps across the sky and sends a shooting
  star through a different part of the sky every 18 seconds of play.
  The shared aerial.glsl haze separates nearby trees, valleys and mountain
  ridges across the voxel and far terrain passes.
  The red and purple encounter moons keep their own colors. Fireflies
  drift above open grass when particles are on.
- **[Elemental light](weapon-effects.md)** adds local color from weapons,
  projectiles and impacts to nearby surfaces before fog. It uses a bounded
  set of shader uniforms and leaves the baked light textures unchanged.
- **The frame's light** (`gFrameLight`): sky colour, ambient, fog colours and
  density, set once a frame from the time of day and handed to every shader.

## After the world

Water and glass are drawn after the solid world; then characters, props,
effects and portals (a portal draws the world on its far side through its
opening). Bloom (Settings > Glow) runs as post passes (`post_*.frag`).

## Texture units

Units are shared across passes, so this is "who has it when". Check here
before taking one.

| Unit | During the world's solids | During the far terrain |
|---|---|---|
| 0 | the block atlas | |
| 1 | section light (`uLight`) | the near mask |
| 2-4 | (4: glass tint) | tree pictures: leaves, trunks, the kinds' table |
| 5 | the atlas as an array of tiles (mipmapped; leaves, crowns) | |
| 6, 7 | terrain light: heights, shadows | the same |
| 8 | real-time shadow map | |
| 9 | leaf card pictures | |
| 10 | scene depth (water) | |
| 11-13 | sky reflections (water) | |
| 12 | bark patterns (before the water takes it) | |
| 13-15 | grass card maps and pictures | |
| 16 | the biome grass colours | the same |
| 17 | ground patterns | |
| 18 | the near mask (grass) | |
| 22 | the grass tiles being drawn (a buffer) | |
| 19 | surface depth heights | |
| 20, 21 | detailed block pictures and heights | |

## Every feature has a plain setting

Each visual feature has a setting that turns it back to the simple look
(the Display, World, Nature, Light and Characters tabs: [The Settings screen](../engine/settings.md)), and the graphics presets pick among them. When
adding a feature, add its setting too. Some of the pairs:

| Setting | Plain | Fancy |
|---|---|---|
| Ground | Blocky | Smooth |
| Ground look | Textured | Painted |
| Trunks | Cubes | Round |
| Leaves | Plain | Soft, Cards |
| Water | Plain | Moving, Waves |
| Sky | Gradient | Painted |
| Far forest | Flat | Crowns, Pictures |
| Grass colours | One palette | Biomes |
| Ground detail | Plain | Patterns |
| Glow | Off | Bloom |
