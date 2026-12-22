# Water

How the water is drawn: its waves, the toon look, what floats on it, and the lake that turns to light. Being in it is
[Swimming](../engine/swimming.md); the Caribbean's own sea colours are on [its page](../world/caribbean.md).

Water in the world is an ordinary block, `water`. Everything here is how its top is drawn, so nothing about it is saved,
sent to anyone, or felt by the physics: a swimmer floats at the block's height, not on a wave.

## The surface

With **Water: Waves** the mesher takes the water's top out of the ordinary cube faces and cuts it into cells of two
voxels (one voxel beside a shore or a step), so there are corners to move (`ChunkMesher::emitWaterTop`). Each corner
carries a few numbers about where it is:

| Number | What it does |
|---|---|
| how deep the water is there | deeper water has higher waves and a darker blue |
| how many of its four columns are land | the waves die down toward the shore |
| how far the nearest land is, to 3.5 voxels | the shore's foam and rings |
| the average height round it | a river stepping down a level is a slope, not a wall |

`shaders/chunk.vert` then moves each corner: `waterHeight` adds up four travelling waves (`waves.glsl` `waveAt`) that run
with the wind, at most 0.28 of a voxel up or down, less on a river. The same function of place and time everywhere is
what lets two chunks meet without a crack, and lets other things ride the water (below).

**Water look: Toon** draws over it in `shaders/chunk.frag`: a web of white lines (`wvBlobs`: the gaps between slowly drifting
cells), rings and foam by the distance to land, the sky's reflection and a crisp glint. The web follows the river's flow.

## Water plants

![Left, Still: pads standing on the water. Right, Floating: sitting in it and tilting with the wave](images/water-plants.jpg)

Eddie, 2026-12-21: "Water plant voxels need their own tag so they can float with the same noise as the water. This shader
should be turned on and off in the settings under the water shader."

- **The tag** is `floats = true` in `blocks.toml`. Lily pads and their flowers (`lily_pad`, `petal_white`) have it.
- **On the water:** a tagged voxel with water within 3 voxels under it is drawn one voxel at a time, and each of its
  corners is given the water's own numbers from right below it (`ChunkMesher::floatCell`). The shader hands those to the same
  `waterHeight` as the water, so the pad goes up, down and tilts exactly with it. It also sits 0.4 of a voxel into the
  water (`FLOAT_SINK`), where it used to stand on top.
- **Off the water** (one you've put on the ground) it's an ordinary block.
- **Drawn only.** The block doesn't move: what you hit, stand on or break is where it always was.
- Settings > World > **Water plants**, right under Water: Still or Floating. It changes at once. It needs Waves; with
  Water at Plain or Moving they're still.

To make another plant float, tag every block it's built from in `blocks.toml`. Blocks that only sometimes stand on
water can have the tag too. Reeds are drawn as pictures (`render = "sprite"`), rooted in the bottom, and don't use it.

## Where bodies meet it, and below it

- **Water foam** is white foam round anyone at the surface, traced from their own outline: [Swimming](../engine/swimming.md#the-look).
- **Under water** is the view from below, with the same web overhead:
  [Swimming](../engine/swimming.md#under-the-water).

![The surface from below, in the glowing lake](images/water-from-below.jpg)

## The glowing lake

![Home from the pocket, the red fading into midnight, then the ring crossing the lake](images/glowing-lake.jpg)

Once the last boss has fallen, one lake turns to light. Why and when is on
[the golden pole's page](../world/corruption.md#the-glowing-lake). Drawing it is `shaders/glowlake.glsl`, which `chunk.frag` (near) and
`far.frag` (the distant land) both include:

- `glowWater` says how much of it a point of water is: within the lake's circle, at the lake's height, and inside the
  ring that's running out from the pole. The ring's edge is ragged, and brighter than what's behind it.
- `glowColor` is the light itself: from the deep colour to the bright one, slowly pulsing out from the pole, the web at
  its brightest. It ignores the daylight, so it's bright at noon and a lamp at midnight.
- main.cpp adds pools of its light round you by the water, stronger at night, and `underwater.frag` takes its colour when you're in it.

Settings > World > **Glowing water**: Plain gives the lake the same colours, lit as any water.

## Settings

All under Settings > World > Water. Each has a plain way.

| Setting | Choices | In settings.toml `[world]` |
|---|---|---|
| Water | Plain, Moving, Waves | `water` |
| Water plants | Still, Floating | `water_plants` |
| Caribbean atmosphere | Off, On | `coastal_atmosphere` |
| Water look | Plain, Toon, Toon (blots) | `water_look` |
| Waterfalls | Plain, Falling | `water_falls` |
| Glowing water | Plain, Glowing | `glow_water` |
| Under water | Plain, Drawn | `underwater` |
| Water foam | Off, On | `body_foam` |

The CPU preset turns the toon look, falls, plants and underwater view off and uses Moving.

## Testing

`smooth_test` "the water's top" checks the grid, the depth and shore numbers, that both sides of a chunk seam agree, and
that a lily pad carries the same numbers as the water under it (and one on the grass doesn't). In test scripts,
`water 0|1|2`, `waterfalls 0|1` and `waterplants 0|1` switch the settings between two shots of the same moment.
