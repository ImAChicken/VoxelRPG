# Level of detail: every distance in one place

What is drawn how, by distance from the camera, with the code that sets each
number. Keep this up to date: when you change a reach, a fade or a ring, change
its row here in the same commit (AGENTS.md says so).

Units: distances are in voxels unless noted. A voxel is 4 inches, so 3 voxels
is about a foot. A chunk is 128 voxels (about 43 ft). "Short" and "Full" are
Settings > Grass. Short is the default and what every graphics preset uses.

Natural blades use the same per-voxel seed in both blade maps. Each 2x2
cell distributes its ranks across four subcells. During the 8-voxel overlap
blade width hands off between maps while tips keep their height. A partial
turn toward the camera keeps the blade plane visible on approach.

Both vegetation modes keep natural blades short. Clumps in both card ranges
use 48–76% of the blade height setting before wind, terrain variation and fades.
Placed plant sprites gain 20% height and 18% width, placed tufts gain 25%
height and flower heads gain 30% size. The boost fades from 8 to 48 voxels.
Only rendering changes. The planted blocks keep their original bounds.

**Vegetation shader** (Settings > Nature > Trees) selects Classic (default) or Anime.
Both use the distances below. Blades scale through their density threshold,
clumps grow into view and the map and ring overlaps use complementary area
weights. No new height maps or forest bakes are required.

Anime uses camera-facing leaf cards with the crown's lighting normals.
Shadow maps keep the original card positions. The baked far views use
their stored normals, while coarse crowns use a simpler approximation.
Grass blades and both card ranges use the same ramp and each vertex's
wind bend. To compare in a script use `vegshader 0` or `vegshader 1`.
The saved key is `[world] vegetation_shader`.
See Trung Duy Nguyen's [foliage](https://trungduyng.substack.com/p/tutorial-blender-anime-foliage-pipeline)
and [grass](https://trungduyng.substack.com/p/anime-grass-tutorial-blender) tutorials.

Checked against the code on 2026-12-07 (origin efd9a70, plus the distant grass).

## The ground and the world

| What | Near detail | Then | Then | Set in |
|---|---|---|---|---|
| Voxel chunks (meshed) | out to Settings > Chunk distance (2-16 chunks; default 6 = 768 voxels; data/settings.toml now 12 = 1536) | the far terrain | | `MESH_DISTANCE` (chunk/ChunkManager.h), `chunk_distance` |
| Voxel data (not drawn, for physics) | 2 rings of chunks past the meshed ones, ahead of your heading first (2.5 s of travel) | | | world/StreamOrder.h `DATA_RINGS`, `LOOKAHEAD` |
| Far terrain ground spacing | 4 voxels to 1200 | 8 to 2600, 16 to 5500 | 32 to 11000, 64 beyond | render/FarTerrain.h `stepFor` (3D distance: flying high coarsens what's below) |
| Far terrain reach | Settings > Render distance (16-160 chunks; 160 = the whole world) | | | `render_distance` |
| Haze at the chunk / far terrain seam | from max(0.6 x edge, edge - 300) to edge - 16, where edge = chunk distance in voxels | eases to 55% from 200 to 1400 past the seam | | main.cpp (`seamStart`, `seamEnd`), far.frag |
| Fog | density 2.6 / render distance in voxels (at least 3e-5) | | | main.cpp `fogDensity` |
| The fountain pocket's far island and stones ([corruption](../world/corruption.md#the-far-island-and-its-course)) | the whole world, as coarse voxels past the chunks (the Mushroom Islands' far view); through the door's portal too, round the 3 rings of chunks a portal draws | island 1500 voxels past the door (portals.toml `course_distance`) | Sky far view | main.cpp `makeFarView`, the portal pass; render/SkyFarView.h |
| The fountain pocket's sky rooms ([corruption](../world/corruption.md#the-sky-rooms)) | the rooms' floors in the far view like the far island; their sky walls left out of it (drawn as the sky) | first room 1100 voxels past the second door, then one every 420 (portals.toml `arena_distance`; PocketArena.h `SPACING`); the duel's room 900 past the third (`duel_distance`) | Sky far view, Sky walls | worldgen/PocketArena.h, main.cpp `makeSkyFar` |
| The corruption's ring and its pocket world ([corruption](../world/corruption.md)) | the ring's wall of mist: a shell 48 voxels thick outside the circle (portals.toml `radius`, 320), 20% a voxel (opaque), its top fading over 40 voxels: a low band on the ring while it spreads, rising to the pole + 260 when it's complete, sinking after a crossing; the poles' pockets draw no distant terrain (all of it is near) | the pocket world kept meshed over the whole disc round the pole ((radius + rim) / 128 + 1 chunks) from within radius + 200 of the pole; in the pocket, the world it came from likewise | | shaders/corrupt.glsl `corruptVeilAmount`, main.cpp `want` (the far sides), `makeFarView` |
| Occluded sections | sections hidden behind others not drawn (Settings > Occlusion) | | | OpenGLRenderer |
| The moon serpent's glow on the water at night ([chain bodies](../engine/chain-bodies.md#the-moon-serpent)) | light pools 34 voxels across from it, the full glow to 125 voxels off | fades out by 160 | | main.cpp `lights`; render/LightPools.h (Settings > Characters > Rune glow) |
| Its waves and whirlpools | 400 voxels | none past it | | main.cpp, the ground effects with `water` |
| Foam where bodies meet the water ([swimming](../engine/swimming.md#the-look)) | bodies within 30 voxels of the camera (across, not up), in a mask 64 voxels square at 4 texels a voxel; the sea serpent's 150 voxels off, in one 320 square | none past it | | render/WaterMask.h `SPAN`, `SIZE`, `WIDE`; main.cpp `near` (Settings > World > Water foam) |
| Will-o'-wisps ([wisps](../engine/wisps.md)) | the core and its flame to 220 voxels | its light on the ground fades out from 125 to 160 (every light pool's) | | `WispView::SEEN`, `LightPools::add` |
| Under the water ([swimming](../engine/swimming.md#under-the-water)) | the web's light on the bottom full to 28 voxels, gone at 60 | light shafts to 72 | the blue thickens with distance (green light down to a third at about 70 voxels, red at 26) | shaders/underwater.frag, under_rays.frag; render/Underwater.h (Settings > World > Under water) |
| Textures | mipmaps far off (Settings > Textures: smooth far) | | | `textures` |
| Surface depth (stone, brick and boards walked into, their own slopes and shade) | Settings > Surface depth: On 10 steps, High 20 and the stones' own shadows, to 26 voxels | fading flat from 26 to 44 | flat past 44 | chunk.frag `RELIEF_FAR`, `RELIEF_DEPTH` (0.55 voxels at the deepest), heights from a pack's heights.png or the tile's colours |
| Ground patterns (a dirt path's pebbles and wear) | the pattern (16 px a voxel) cut into 4 tones, lit by its own slopes; mipmapped, no other distance change | the worn patches are world noise at every distance | | smooth.frag `groundPattern`, data/textures/ground.png (Settings > Ground detail) |

## Trees

| What | Near | Then | Then | Set in |
|---|---|---|---|---|
| Leaf cards (Settings > Leaves: cards) | all cards to 48 | thinning to a third at 300 (Settings > Card density); past 300 a third falling as 300 / distance (about a quarter at 600), never under 15%, only a crown's outer lit cards, each a little fuller | Settings > Card reach: 150 / 220 / 300 / All (default All: 1.5 x the chunk distance, i.e. every voxel chunk; the far terrain's pictures take over past them); the sun's maps keep cards to 300 | OpenGLRenderer `cardRange`, `cardShare`, `shadowCardRange`, `cardDist` (the distance: the section box's, or across the ground with the eye's height over the treetops, `treeLift` = eye over the ground past 48, whichever is further); leaves.frag |
| Leaf cubes under the cards | skipped where the cards are (Settings > Near leaf cubes) | | | `near_leaf_cubes` |
| Trees' crowns under and past the cards, inside the chunks | the crowns' blobs (Settings > Far trees: Blobs, default) or their leaf blocks; with Card reach: All the cards cover every chunk, so the blobs show only between them | coarse blobs (Settings > Crown detail) | | `far_tree_look`, `crown_detail` |
| Trees in the far terrain | every tree as one picture card (its baked views, trunk under leaves; Far forest: Pictures) or a six-sided double cone (Crowns) where the step is 4-16 (to 5500) | every other one, 1.35x bigger, at step 32 (to 11000) | none at step 64: the canopy's colour, raised 12 (nearer, under the trees: the ground, a little shaded, so the distant grass shows) | FarTerrain `trees`, render/TreeImpostors.h (Settings > Far forest) |
| Trees in the shadows | the crowns' blobs (Settings > Shadow trees) | | | `shadow_trees` |
| Trunks and bark | round tubes from each tree's rods (Settings > Trunks: Round), 6-16 sides by thickness, the same at any distance in the voxel chunks; bark cut into 2 or 4 flat tones, crisp at any distance | past the voxel chunks: the trees' pictures (trunk under leaves) | | render/TubeMesher.h, world/TreeSkeleton.h; smooth.frag `paintedBark` |
| Far tree pictures | baked from a 6 x 6 dome of views, the three nearest blended; trunk 32 px, leaves 64 px a view | | | render/TreeImpostors.h, render/ImpostorBake.h (tests/tree_impostors.cpp re-bakes) |

## Grass and plants (Short / Full)

| What | Near | Then | Then | Set in |
|---|---|---|---|---|
| Blades, full density | every blade (7 / 12 a voxel) to 24 / 32 | fewer as distance^1.5, each wider (at most 3x), never under 0.45 / 0.6 a voxel | thinning out over the last 20% of the reach: 96 / 176 | OpenGLRenderer `drawGrass` (`dens`, `d0`, `densMin`), `grassReach`; grass.vert |
| Blade maps (draw calls) | near map, a cell a voxel: inside a circle of 83 / 115 (twice the area of the old 104 / 144 square) | mid map, a cell every 2 voxels: from 8 voxels inside that circle to the reach (the two maps share coverage across those 8 voxels) | tiles of 8 x 8 cells out of view (the frustum) or on the far side of the circle not drawn; one draw per blades-a-cell count | `nearBladeRadius`, `GRASS_TILE`; render/GrassField.h (`gGrass` 240 wide, `gGrassMid` 192) |
| Height over the ground (all the grass) | an eye up to 24 over the ground under it: distances across the ground | past that, every grass distance (blades, cards, distant) is measured with the extra height as its vertical side: rising hands the near blades to the mid, those to the cards, the cards to the distant grass | the near map read 140 below, the mid and card maps 200 | OpenGLRenderer `grassLift`, `GRASS_EYE`, `setGrassEye` (main.cpp: the ground from the near map, the mid map or the height map); `uGrassLift` in grass/grasscard/grassfar.vert, and chunk.frag / chunk.vert (placed plants) and smooth.frag (the grass-far colour); GrassField `SCAN_DOWN` |
| Placed grass and flowers drawn by the grass shader | to 64 / 128 (half a chunk / a chunk); sprites hidden there, fading back over the last 20% with a stem-stable texture and UV coverage as tuft blades shrink | past it the sprites, in the grass shader's look (Settings > Plants up close: Painted); past 80% of it (or 48 with Sprites) one picture facing you, not the cross (Settings > Plant pictures: Facing) | | `plantReach`; chunk.frag `paintedPlant` |
| Grass through a portal | as above, with your distance measured through the opening | the same | the same, and only over the chunks the portal draws (3 rings); no distant grass | main.cpp `grassRound`, `PortalGrass` |
| Grass cards (Kenney clumps) | each clump scales continuously from 55.2 to 91.2 (Short) or 123.2 to 167.2 (Full) | full | to 192 / 352 (2x the blade reach), shrinking continuously over the last 30% | `grassCardReach`; grasscard.vert; `gGrassFar` (a cell every 4 voxels, 192 wide) |
| Distant grass (Settings > Grass distant) | fading in over 70-95% of the card reach, as the cards fade out | low cards (the grass cards' pictures) over every cell whose top is grass, as many on screen near or far: 2 per 4 x 4 voxels at the start, spacing growing with distance; rings on a world grid, each double the last, overlapping the outer 10% of the finer ring | to 8x the card reach: 1536 / 2816 voxels (12 / 22 chunks), thinning out over the last 35%; same short height range as the nearer cards | `drawGrassDistant`, `grassDistantReach`; shaders/grassfar.vert; render/TerrainLight.h (height map: r the ground, g grass). Past the voxel chunks drawn in the far view's pass (its depth: far trees and hills hide it), over them with the world |
| Ground colour past the grass | the ground's paint | blends to the grass's far colour from 70% of the card reach to its end (Settings > Grass far off) | the far terrain uses the same colour | OpenGLRenderer `uGrassFar`; smooth.frag; paint.glsl `paintGrassFar` |
| Grass maps refresh | near: 2 rows a frame; mid / far: 1 row; new cells 12000 / 6000 a frame, nearest rows first | | | GrassField `refreshRows`, `budget` |

## Shadows and light

| What | Near | Then | Set in |
|---|---|---|---|
| Architectural downlight | 14 cells down (28 voxels), radius 1.25 + 0.58 × depth in cells | Falls off over the last five cells, blocked by opaque cells | world/LightBake.cpp, [bake guide](baked-lighting.md) |
| Architectural window projection | Search 4 cells for sky, project up to 10 cells into a room | Drops one cell every two horizontal steps | world/LightBake.cpp |
| Sun shadows, low (Settings > Shadows) | one map, 96 round, centred 40 ahead of the camera | the hills' shadows (terrain light) | OpenGLRenderer (shadows), render/Shadows.h |
| Sun shadows, high | 48 round, 20 ahead | a far map 200 round, redrawn every few frames (Settings > Shadow far) | same |
| Terrain light (hill shading and shadows) | the whole map, cells of 8 voxels or more (at most 1024 a side) | | render/TerrainLight.h |

## Water

No distance LOD yet: the waves, the web, foam and reflections are drawn the
same at every distance (the lines are kept from shimmering by screen-space
antialiasing, and the web is drawn nearer at a low look). Waterfalls: Settings
> Water falls. [Water plants](water.md#water-plants) ride the waves at every
distance blocks are drawn. Your own foam fades in from 4 to 11 voxels from the
eye. The [glowing lake](water.md#the-glowing-lake) is lit at any distance, on the
distant land too; its light on the shore is within 52 voxels of you.

### Caribbean atmosphere

| Effect | Near | Further away | Owner |
|---|---|---|---|
| Sea color | With scene depth, use the water column behind the fragment up to 85 voxels | Blend to the existing vertex depth by 210 voxels. Without scene depth use vertex depth throughout | shaders/chunk.frag |
| Shore wash | Main fringe near the waterline | Moving ring fades by shore distance 2.8 | shaders/chunk.frag |
| Gulls | Full through 76% of 290 voxels | Fade out at 290 | ParticleRenderer.h |
| Butterflies | Full through 76% of 55 voxels | Fade out at 55 | ParticleRenderer.h |
| Surf and cascades | Sample coast at 16, 48 and 88 voxels. Surf fades with height above or below sea level | Surf cuts off at a vertical difference of 52. Falls fade out at 96 from the drop | CaribbeanGenerator.h |
| Harbor | Centered at the port, x scaled by 0.58 | Fades out at weighted distance 120 | CaribbeanGenerator.h |

## Night haze

Ordinary nights add a near haze band from 42 to 380 voxels and a second
from 290 to 2200 voxels. Distance color fades in from 38 to 250 voxels
and returns to the horizon color from 1200 to 4000. These bands leave
the mesh and tree drawing distances unchanged.

## Characters, creatures and simulation

[Weapon effects](weapon-effects.md) and slash trails stop at 160 voxels
from the camera. Existing particles fade over their remaining lifetimes.
A structure's spray (a fountain's jet) stops at 200 voxels.
Dropped items are drawn to 320 voxels (main.cpp `DROP_DRAW`), which is also how far a server tells you of them;
a treasure's sparks stop at 160 and its light at 180.
Local elemental light fades from 125 to 160 voxels. Up to eight sources
are selected by brightness, radius and distance from at most 32 impact
flashes plus nearby held weapons and projectiles. Night fireflies sample
grass within 42 voxels per horizontal axis of the player.

No distance LOD yet: every character is drawn and animated in full at any
distance, and ragdolls query the ground every substep. A candidate for work.

## Gaps and things to line up

- Water and characters have no LOD (above). Neither do trunks, bark or the ground
  patterns inside the voxel chunks (they're cheap per pixel; the chunks' own
  reach is their limit).
- The far shadow map (200) and the grass card reach (192 on Short) are close: fine.
- Leaf cards (All by default) reach past the grass cards (192 on Short); the
  distant grass carries the meadows on to 1536 (Short), so a forest edge and the
  meadow in front of it now keep detail about as far.
- Card reach All is the default: worth timing on a laptop (Settings > Card reach 300 is the old default).
- data/settings.toml has chunk distance 12, double the default of 6. Grass,
  cards and plant reach don't depend on it, but the seam haze does.

### Wave highlights and reef distance

Wave normals lose fine detail from 28 to 132 voxels. Above 132 the second ripple sample is skipped on still water. The sun exponent widens from 105 to 18 and peak strength drops from 0.72 to 0.09. Open foam and sharp glints fade out. Shore contact and broad sky reflections remain. This applies to Waves in all worlds. Plain and cube water retain their paths.

Coastal terrain caustics fade from 56 to 96 voxels. Schools fade from 50 to 82 and reject groups beyond 95. Idle characters beyond 360 voxels or behind the camera past 100 update poses every eighth frame. New poses, ragdolls and active attacks bypass the throttle.

The detailed toon layer contributes progressively less to Caribbean sea water between 64 and 104 voxels. Beyond 104 the shader skips the web and ripple calculation, keeping depth color, shoreline wash, sky, sun and moon. Submerged wave views render back faces and estimate the sky window with a water-to-air ratio of 1.333. This does not distort scene geometry. A light seam remains where the underwater view reaches the horizon.
