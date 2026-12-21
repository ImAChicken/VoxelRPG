# Baked lighting and outdoor lamps

[Rendering overview](overview.md) · [Distances](lod.md) · [Caribbean Village](../world/caribbean.md)

## Choose a baseline

| Question | Setting | What changes |
|---|---|---|
| Can this machine use the earlier bake? | Light → Lamps and torches → Light bake → Classic | Original five-of-eight blocking, lamp flood and neon intensity. Outdoor schedules still apply. |
| Where are the cones? | Light → Light bake → Architectural | Default for new settings. Adds directional downlights, window daylight, four-of-eight blocking and stronger neon. |
| Why does the falloff look different? | Light → Light fade → Classic or Gentle | Changes the response to baked intensity. This is a separate setting. |
| Is the geometry causing an artifact? | World → Ground → Blocky, World → Glass → Plain, Nature → Trunks → Cubes | Isolate terrain smoothing, pane geometry and rounded trunks independently. Leaf cubes near also has a Drawn option. |
| Is the light from a moving weapon? | See [elemental effects](weapon-effects.md) | Transient lights have a separate budget and lifetime. |

Keep the camera, clock and scene fixed when comparing modes. Wait for the streaming queue and resource loading to settle. A mode change refreshes loaded light data in the current and portal worlds. The renderer reuses the same textures and shaders. A switch to Classic does not change terrain or tree settings.

## Same street at noon and midnight

The following captures use the same camera in Caribbean Village, seed 7, on revision 71e47f7. Look at the underside of the bracket, the plaster on the left and the pavement beside the base. The neon sign across the street stays lit.

![Noon with the overhead lamp off and no warm pool on the wall](images/caribbean-noon.png)

![Midnight with warm light spreading across the paving and lower wall](images/caribbean-midnight.png)

## Follow a light from data to the screen

1. The block definition in `data/registry/blocks.toml` supplies `light` in 0–15 RGB, transmission and optional glass filter. The visible surface color is separate. The face maps in the bundled resource packs choose the tile.
2. `src/world/LightBake.cpp` builds an immutable LightTable from the registry. The table holds the world’s sky-gap rule, selected bake and outdoor clock state. The fixture classification currently recognizes two block names. A new lamp with only the emits_light flag behaves like a regular emitter.
3. WorldStreamer snapshots the central column plus its eight neighbors for a worker. A 16-cell margin supplies neighboring light. One cell covers 2×2×2 voxels. A 128-voxel section has 64 cells per axis and a one-cell texture border on each side. Compare both sides of a chunk seam when changing reach.
4. Baker counts opaque voxels, records transmission, and combines emitter strength by channel maximum. Straight sky descends before the lateral sky flood. The sky channel stores exposure so the sun, moon and sky color can change without rebaking every frame. Glass tint has a separate optional texture. The sky-gap setting is used for floating courses.
5. Ordinary emitters spread through open cells. Architectural cones are composited after the flood so they cannot seed another sideways flood. RGB and sky share RGBA4. Uniform sections can keep a single value. WorldStreamer uploads the result and keeps CPU lighting for other consumers.
6. `shaders/chunk.frag` combines the baked sample, sky tint, surface response, shadows and ambient light. For a wall that still looks bright, check ambient light, moving effects, and texture interpolation before changing the bake. Emissive surfaces have a separate brightness override.

## Outdoor clock contract

| Block | 06:00 through 17:59 | 18:00 through 05:59 |
|---|---|---|
| downlight_amber | Off | Architectural cone or Classic flood |
| pier_amber | Off | Warm flood in both modes |
| lamp_amber | Always available | Always available |
| neon_cyan and neon_pink | On | On |

`DayClock::outdoorLights()` compares normalized local time with 0.25 and 0.75. Each streamed world uses its own simulation clock, including remote portal destinations. An encounter that overrides the sky during daytime should leave the streetlights off.

The schedule has two consumers. FrameLight passes the clock state to the chunk vertex shader through `uOutdoorLights`. A scheduled opaque face has flag value 33. Separately, the baker records scheduled fixtures even while they are off and even in the neighbor margin. WorldStreamer refreshes light in affected columns at the boundary and invalidates stale jobs through slot versions. The bulb can switch a little before the surrounding pool. A frozen clock should hold both indefinitely.

Existing lamp_amber voxels cannot tell whether they came from a desk or an old pier post. Replace an old outdoor lantern to give it scheduled behavior. No automatic conversion of interior lighting is intended.

## Architectural details and limits

- **Walls.** A two-voxel wall on an odd grid offset can occupy four voxels in each of two adjacent cells. A four-of-eight threshold closes that path. Thin ledges can also look darker. The geometry rule for new plan walls remains at least two voxels, with three as the default.
- **Windows.** The baker searches up to four cells horizontally for direct sky beside a pane. It projects up to ten cells inward, descending one cell every two horizontal steps. The patch inherits sky brightness and tint. Direction is fixed and does not track the moving sun. Dark interiors can result from deep verandas, opaque trim or no direct sky on the outside.
- **Streetlights.** A single source in the bracket projects downward to 14 cells. The radius in cells is 1.25 + 0.58 × depth. A ray samples intervening cells, losing energy in dim material and taking on the tint of filtered panes. The beam fades at the edge and near its limit. Moving characters do not cast baked shadows. The visible pool is surface lighting, with no translucent cone geometry.
- **Neon.** Architectural multiplies each emitted channel by 1.5 with integer truncation and a cap of 15. The connected tube artwork uses four same-material neighbors in the plane of each visible face. See `src/render/Mesher.h` and the chunk shaders. Letter shape and emitted light are independent.

## Regression checks

Run the Release tests from the repository root. `glass_test` covers both time boundaries, indoor lamps, the Classic fallback, cone direction and widening, interception by a balcony, a wall offset across two cells, and tinted window daylight. `smooth_test` includes the flush-paving and connected-neon checks. Inspect each assertion if another part of a suite fails.

For an in-game check, use a fresh Caribbean world and stand by the Amber Streetlight between the café and the store. Freeze the clock, compare noon, midnight and noon again, and wait after each jump. Confirm the neon stays lit. Repeat with Classic and Blocky ground, then switch back to Architectural. For portal work, set opposite times in two worlds and check the destination before and after crossing.
