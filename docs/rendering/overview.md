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
| [Water](water.md) | `Mesher` `emitWaterTop`: a wave surface with shore distances; water plants on it (`floatCell`) | `chunk.*` + `waves.glsl` |
| Glass | `ChunkMesher::panes`, drawn after the world | `chunk.*` |
| Plants and grass | sprites; grass blades and cards (`render/GrassField.h`) | `grass*.*` |

A smooth vertex carries up to 8 materials with weights, so two blocks blend
across a vertex instead of meeting at a hard edge.

### Smooth terrain against constructed surfaces

An opaque cube can sit flush with the top of the smooth terrain. The bottom course of a wall normally receives a terrain skirt to seal the joint. On flat paving this used to emit a second quad in the same plane. In `src/render/SmoothMesher.h`, flatBlockTop checks the 3×3 neighborhood above and below the crossing. When the density matches a flat plane, the cube owns that face. The mesher skips the redundant quad before vertex allocation. The ground height query uses the same test. The floorInterior check also suppresses a crossing over a solid 3×3 patch of hard flooring when nearby furniture or walls distort the density. The height query matches this rule. Exposed sloping edges retain their skirts. The 8×16 paving regression in smooth_test removes 256 duplicate triangles, with no FPS claim.

[Caribbean materials](../world/caribbean.md) use grayscale patterns, independent color tint and the existing detailed surface path. For a visual comparison, hold the camera still and switch Building textures, then Surface depth. Compare Smooth and Blocky ground separately.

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

See [Baked lighting and outdoor lamps](baked-lighting.md) for the Classic and Architectural paths, clock changes, glass and wall diagnostics.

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

## Caribbean coast

See [Caribbean atmosphere](../world/caribbean.md#coastal-atmosphere) for the settings, generator and audio checks. The per-view FrameLight coastal flag is set from the viewed generator for both the local sky and portal views. OpenGLRenderer passes it to the chunk shaders. Only wave tops near elevation 160 receive the sea tint. Existing wave normals, shore distance, sky reflections, scene depth and moonlight are reused. At sunset the reflected sun direction drives an orange and rose highlight. Mountain waterfalls and inland pools use the ordinary wave material.

The cloth marker is bit 4 on ordinary opaque canopy faces. The vertex shader uses a shared displacement at coincident corners to keep adjacent stripes together. This small visual offset leaves collision unchanged. Palm foliage continues through the existing leaf and card wind paths. Daytime wildlife shares the instanced particle draw. Each wing has its own span vector. The negative stretch values distinguish the two wing orientations from ordinary square particles and streaks.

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

### Coastal rendering checks

The wave shader uses a blue depth ramp, lower grazing reflectance and a broad dusk path in Caribbean worlds. Compare noon and sunset from the same camera. Review [distance limits](lod.md#wave-highlights-and-reef-distance). Both surface nets and voxel terrain include reef.glsl. FrameLight carries the camera water test separately for portal views. Water absorption applies to terrain and chunk materials. Particle colors and sky have their own shaders.

GrassField records a completed world span for each wrapped row. Budget exhaustion leaves the row incomplete. Refresh rows still poll edits, and reset clears all coverage. Even widths must visit the negative outermost row. WorldStreamer retains the uploaded light volume during mesh-only cuts and render-table changes. Dirty lighting, first uploads and stale jobs keep their normal bake path. Interior furniture shares section meshes with visible walls. Keep section visibility tests so views through windows remain correct.

### Caribbean profile on 2026-12-21

Release, seed 7, noon, Waves, 322 frames per stationary view after warm-up. Each pair gives the initial and final average in milliseconds. These are local samples with a 60 Hz cap. Average frame time remained 16.7 ms.

| View | Grass CPU | Water GPU | Total GPU |
| --- | --- | --- | --- |
| Village | 2.69 → 0.79 | 0.28 → 0.28 | 2.67 → 2.70 |
| Pier | 2.69 → 0.68 | 0.78 → 0.69 | 2.54 → 2.47 |
| Ocean | 2.67 → 0.71 | 1.25 → 1.03 | 2.70 → 2.49 |

Reproduce with player at (2048,166,2160). Use camat and look at (2100,208,2210) with angles (-113,-27), (2010,174,2182) with (14,-24), then (2050,177,2220) with (75,-9). Warm up the textures and terrain before resetting frames for each sample.
