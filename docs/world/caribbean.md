# Caribbean Village

Select Caribbean in New World or set server new_world to "caribbean". New islands use 32 by 32 chunks. A northern massif occupies roughly three quarters of the dry land, measured above elevation 167. The port stays at 164. Generated palms supply log skeletons for Round trunks. Hand-placed palms use the voxel model. Original 16 by 16 saves keep their cove, buildings and gate coordinates.

The Caribbean mountain biome starts above elevation 167. Its gumbo limbo and sea grape trees use the natural tree grid, seeded groves, slope checks and a thinning canopy toward the summit. Adjust the species shares and understory in data/registry/decorations.toml under caribbean_mountain. The village and beach keep their placed palms. Previously saved mountain palms remain in saved chunks. Use a new island to see the complete planting change.

Three Sunset Apartments stand north of the shops. Lagoon Hotels flank the beach east and west. Each has five rooms per floor, an outdoor staircase and a shared balcony. Green beds provide 30 resident places. Blue beds provide 20 overnight places. These are normal rest/respawn beds. The counts describe capacity, with no automatic tenants or check-in service.

With the spawn portal enabled, the island gate sits under the round thatched pavilion west of the beach spawn. The clear centre accommodates the frame and both arrival lanes. The repair shop sits on the T-shaped dock.

In the Builder’s Hammer, open Pieces and choose Caribbean. Shop fronts face south at zero rotation. Hotels include desks and apartments include kitchen counters. Fit a white plaster doorway 12 wide and 27 high into each room and a 10 by 24 ledged door inside it. Generated lodgings use these standard pieces plus separate beds. Add the interactive beds, frames and doors separately when building by hand. The pavilion is architectural and placing it does not duplicate the portal.

CaribbeanGenerator owns terrain, layout, gateSite and bed offsets. GameSession places the real bed structures and records completed lots in villages.dat. StructureRegistry.cpp builds the models shared with the hammer. See flat_test for checks of room access, bed fit and gate clearance.

## Coastal atmosphere

Under Settings → World, enable Caribbean atmosphere and use Water → Waves. Plain and Moving keep their old water surfaces. The setting is saved as world.coastal_atmosphere. The low graphics preset switches it off. Turn particles off to skip daytime wildlife and fireflies. Use the Ambience volume for the sound beds. Awnings respond to the shared wind with leaf movement enabled. The legacy island keeps its older terrain layout.

### Reef placement

CaribbeanGenerator::carveSection visits the sea shelf during generation, before the normal tree stamps. It checks the water level, sand top and deck exclusion. Eligible water is 5–19 voxels deep. World-space 12-voxel cells and the seed select patches of limestone, coral branches and small sea grass tufts. Each placement replaces water only and leaves at least two clear voxels at the surface. This preserves the bobber layer. The two fish tables still come from fishKeyAt. A reef patch does not change the catch table.

The new blocks are real world data. Turning the presentation off retains existing coral and grass. Use a fresh world for a consistent shore. Older saved beaches can meet newly generated reefs at a chunk boundary. The coral uses the pink paint swatch and sea grass uses the fern sprite in all three bundled packs. Canopy materials have their own block names so a wall using the same color stays rigid.

### Sound and movement

SoundDirector fades four procedural loops through Ambience. Surf checks for nearby sea, cascades use the four drop segments, insects follow outdoor night hours and the harbor quiets at night. Sky exposure attenuates them indoors. The terrain sample is refreshed four times per second. These are approximate sound zones and do not track player-made pools. No external audio pack is required.

Nine gulls circle over the southern bay. Eighteen butterflies follow short loops near the village gardens. They fade in distance and at night. These visual effects have no hitboxes or saved NPC state. The normal firefly emitter can also appear over exposed dry sand at night.

### Quick checks

Use seed 7, look across the repair dock at noon, then face west at dusk. Check the sand through the shallows, the deeper blue offshore, the breaking edge and the reflected sun. Compare Plain and Waves with the same camera. Walk from the beach into a room, then to the lowest waterfall, and listen for the mix to change. Check [distance limits](../rendering/lod.md#caribbean-atmosphere). Run flat_test for repeatable patches, surface clearance and sound zones, sound_test for loop samples, and fishing_test for catch tables.

## Mountain walks

Face the mountain from the beach. The left gap between the apartments leads to a lookout beside the lowest plunge pool. The right gap leads up the east switchbacks to the summit. Four drops carry water south from the spring. Settings > Waterfalls controls the falling-water effect. Steep faces and cut banks expose banded limestone.

GradedRoads.h shares the vertical slices’ corner smoothing, grade limit and segment lookup. The island distributes the climb along the smoothed path to reach a fixed summit. Both walks use the slice trail width and dirt_path block. These are terrain routes without combat spawn groups. The generator supplies the flow direction and water columns for the normal waterfall rendering and spray. Existing saved terrain is preserved. Create a fresh island to see uninterrupted trails.

## Shops

The island is the economy hub, kept behind the starter gate: a counter in each shop building (structures.toml `fittings`), and `portal reset caribbean` to grow it again after a generator change. See [The economy hub](economy-hub.md).

## Promenade and building materials

The pavilion has a ring of flagstone. Edged paths link the shops, lodging, trailheads and pier at ground level. Under Builder’s Hammer > Pieces > Caribbean, the Harbor Bench, Flower Box, Pier Lantern, Louvered Shutter, Striped Awning and Balcony Rail rotate independently. Automatic shop counters and the portal still belong to world generation.

Building textures > Detailed uses the existing detail color and height arrays. Surface depth controls the relief. CoastalPatterns.h generates grayscale limewash, boards, pantiles, thatch and paving at load. The renderer calculates height before tinting with the block color in data/registry/blocks.toml. To recolor limewash edit lagoon_paint, hibiscus_paint or mango_paint and restart. Plain tiles use the same paint palette. The optional external pack takes precedence for existing materials with an image entry. New paints work independently of it.

A fresh Caribbean world displays the entire layout. Existing saved buildings retain their placed voxels. Back up any kept hub before regenerating it.

Smooth terrain skips duplicate flat tops on flush opaque paving during mesh generation. Sloped contacts retain their terrain skirts. This also applies to player builds when sections remesh.

The Coastal hammer pieces Cyan Neon and Pink Neon join matching neighbors on each face. Edit neon_cyan and neon_pink in blocks.toml, then restart. color is tube RGB (0–1), light is emitted RGB (0–15). A new neon_ block needs its own atlas swatch and face map. Regenerate a fresh village to see new signs.

## Custom signs and room fittings

Right-click the build hammer and choose Signs. Click the keypad to enter 1–12 letters, digits or spaces. Select Cyan or Pink, Regular or Large, then Timber, Lagoon, Hibiscus, Mango or Plaster for the backboard. Preview in world equips the panel for the usual rotation, nudging and placement controls. Each placed panel keeps its own design. Change the draft and place another to vary the signs. The original shop fascia is part of each building.

The coast_sign piece uses the existing structure spec and save/network format. For this piece only, out stores lowercase text with underscores for spaces, in stores the tube block, h is scale 1–2 and w selects backing 0–4. The RGB values of each shared tube material still come from blocks.toml.

Pieces > Caribbean also includes Guest Desk, Kitchen Counter and Market Shelf. These are decorative. New villages use the same models under hotel and apartment windows and in shops. Existing worlds can place the pieces manually.

Enclosed walls keep at least two voxels for separate finishes and light blocking. Shops and lodging have plaster inside and colored outer walls. Windows and doorways pass through both layers. The hammer and plan manager enforce a minimum thickness of two on new walls and rooms. Saved wall geometry is unchanged.

## Fishing

The island has its own fish, in two waters (fish.toml, the "Caribbean island" block;
Eddie, 2026-12-21). **The sea** round the village bites reef fish: sardines,
bonefish and parrotfish (common), red snapper and grouper (uncommon), barracuda,
mahi-mahi and, at night, the lionfish (rare), and by day the Blue Marlin
(legendary). A wreck's Sunken Chest lies on the bottom now and then. **The
stream**'s plunge pools up the mountain bite mountain mullet and river gobies,
the bigmouth sleeper at night, and now and then a snook. Which water a bobber is
in comes from `CaribbeanGenerator::fishKeyAt` (the stream's pools, else the sea),
given to the fishing as its `Spot::lake`, the way each Vertical Slice lake has
its own table: only fish that list that key bite there, plus junk, chests and
fish monsters. The map's Fish tab lists the two. Each new fish has a roasted
meal (`tools/gen_roasted_fish.py`) and an icon (`tools/gen_item_icons.py`).
Test: `fishing_test`.

## Lighting

Settings > Light > Light bake selects Architectural (default) or Classic. Switching asks the active and portal worlds to rebake. Allow the streaming queue to finish. Light fade, shadows, ground blocks, leaf cubes and trunk options remain independent. For older hardware or comparisons select Classic. It keeps the original five-of-eight blocking threshold, original neon strength and omnidirectional lamp spread.

The Caribbean hammer group includes Amber Streetlight. New village streets use it, while the pier keeps its lanterns. Existing worlds can add posts manually. The downlight_amber voxel aims down from the bracket. Architectural traces a warm cone up to 28 voxels down into the existing two-voxel RGB volume during a bake. Opaque cells intercept it, tinted panes filter it, and nearby lamps combine by channel maximum. The cone is static lighting, so moving actors do not cast shadows into it.

Architectural blocks light at four opaque voxels per cell so a wall split between cells still blocks. This can darken thin overhangs too. Glass with a clear line to nearby open sky projects a short downward patch of sky light, tinted by the glass. This approximation follows sky color and brightness through the day and night. The angle is fixed. Neon RGB emission is boosted by 50 percent in this mode. No extra per-frame light pass is needed.

Streetlights and new pier lanterns (downlight_amber and pier_amber) turn on at 18:00 and off at 06:00 in each world's local game time, in both light modes. The normal clock controls this even during a sky override. The light grid records fixtures in its neighbor margin too, so sunrise and sunset refresh nearby columns without rebuilding their meshes. The visible bulb changes immediately and the baked pool updates as workers finish. Ordinary lamp_amber, signs and indoor fixtures remain independent. Old saves with ordinary amber lantern voxels keep their original behavior until the lantern is replaced.

## Generator and save reference

[World generation](world-generation.md) · [Baked lighting](../rendering/baked-lighting.md) · [Economy hub](economy-hub.md)

### Coordinates and ownership

WorldType.h registers the key `caribbean` and constructs CaribbeanGenerator. The current map is 32 columns across. With 128 voxels per column the center is (2048, 2048). The horizontal offsets below use (x, z) from that center. Heights are absolute. South is positive z. The legacy 16-column layout follows a separate branch in `resort()`. Check it before moving any shared landmark.

| Landmark | Offset or rule | Owner |
|---|---|---|
| Sea and port | Water 160, landing surface 164 | seaLevel and land |
| Player spawn | (0, +72) at 164 | spawnPoint |
| Pavilion gate | (−132, +13) at 164 | gateSite and the portal system |
| Apartment origins | x −215, −61, +93 at z −168 | villageSites |
| Hotel origins | x −356, +234 at z −55 | villageSites |
| First shop row | Inn, ice cream, general store and The Soup Pot (x +123, between two palms: its roof stays under their fronds) at z −61 | villageSites and coastalModel |
| Beach row | Fish and café at z +3, bar at +9 | villageSites and coastalModel |
| Pier | Repairs at (+69, +143) | villageSites and deck generation |

Keep the spawn, walking lanes, structure anchors, approaches and gate clearance synchronized when moving a lot. The gate coordinate is the center of the pavilion. Its model origin is offset by the radius. A hammer-built pavilion supplies the roof and posts only.

### Terrain evaluation order

1. `land` computes the coastline, beach bench, massif, base material, promenade and pier. Preserve the flat construction area when adjusting the inland height function. The ridge and bank probes use land directly to avoid recursively sampling the finished column.
2. `column` samples the base surface and checks steep faces above 175. The x and z probes are four voxels away. A sum of squared height differences of at least 25 flags rock. Near the stream, the channel takes priority and the surrounding bank blends back into the original land across 28 voxels.
3. The stream flows south. Its four lips occur at local z −478, −386, −326 and −275. Pool surfaces step from 436 to 380, 315, 243 and 191. Preserve a continuous water face over each drop for the waterfall mesher. A missing spray effect can be a rendering setting even when the water columns are correct.
4. The route lookup samples the center of a voxel. The graded path eases the bank into the slope and returns to port height near the apartments. Keep trees clear of the walks. Terrain routing and combat encounters are separate systems.
5. Village palms are intentional placements. The mountain uses its biome and tree eligibility checks, including clearance near paths. Check [trees](../rendering/trees.md) before changing log skeletons or trunk rendering.

### Fishing and water identity

The fishing changes in 71e47f7 use `fishKeyAt` and `waterKindAt`. Bobber coordinates are floored before subtracting the map center. Within local x −110 through −26 and z −563 through −222, a streamEdge value at most 2 selects `caribbean_stream` and the river water kind. The remaining resort water selects `caribbean_sea` and sea. Legacy layouts return an empty fishing key. Water identity is queried separately from waterfall flow and visual water style.

Use the matching `lakes` entries in `data/registry/fish.toml` to tune catch tables. Mountain Mullet and River Goby are useful stream checks. Grouper and Blue Marlin are sea checks. Verify both water types with `fishing_test` when moving the stream or editing the catch tables. Check the eligibility rules as well as the rendered water.

### Placement and persistence

`src/server/GameSession.cpp` reads the lot coordinates from villages.dat. It waits for the footprint corners to load, checks placement and creates structures. A completion marker is keyed by position. Changing the model name at an already completed coordinate does not schedule a replacement. Saved voxels, placed structure records in structures.dat and village completion markers serve different purposes. Removing just one can create overlaps or missing fittings. Use a disposable world for generator comparisons and leave kept worlds intact.

The lodging shell has two floors separated by 28 voxels. Each has five rooms on a 24-voxel pitch. Bed origins use x = 4 + 24 × (room modulo 5), y = 1 + 28 × floor and z = 4. Keep the bed footprint, door swing, 12-wide doorway and center aisle clear. The desk or kitchen is part of the model. A bed, doorway, functional door and shop counter each have their own structure behavior. Shelf contents are decorative. Counter fittings come from structures.toml. A blocking prop can prevent a fitting from being placed even when the façade looks right.

### Checks after a change

- Run `flat_test` for the island, travel lanes, stairs, gate and hammer models. Run `plan_test` for wall thickness and `build_test` for the sign save round trip.
- In a new resort, visit both lodging wings before counting placed objects. A fully loaded village has 30 green beds, 20 blue beds, 54 ledged doors, seven shop counters, one cooking pot, 12 streetlights and six pier-style lanterns. The latter include the hotel approaches.
- Walk the two routes from the apartment gaps. Inspect the four drops from upstream and downstream, then inspect the shore in Blocky and Smooth modes. A ground mesh problem belongs in the renderer if the voxel and column data agree.
- Reload the same world and check for duplicate structures. Test an existing save separately from new generation. Record the seed, world dimensions, game revision and whether the save was fresh when reporting differences.

### Reef and garden generation

Use a fresh resort to see west-leaning palms and flowering banana stands. Both are available in the coastal hammer group. Mirror the signed trunk offset in StructureRegistry and CaribbeanGenerator together so the 14 cuttable limbs follow the logs. Banana stands are decorative structures. Mountain tree placement is unchanged.

Shelf patches use the existing 12 voxel grid. The patch hash selects rose, amber (209) or blue (210). The base is limestone and the tips contrast with the branches. Writes require water, leave two water layers above and are deterministic across section boundaries. Keep face maps in all three packs synchronized. Test with flat_test.

Fish are daytime particle instances, independent of fishing and spawning. Schools check water at the body and both ends. Turn particles off to isolate reef shading. With coastal atmosphere enabled, the camera cell controls underwater absorption per view. Check a dry room below sea level and a portal facing water. Terrain wetness and caustics approximate the tide by elevation and can affect dry ground in that band.

### Sharing coastal textures

The five original grayscale patterns ship as source in src/render/CoastalPatterns.h. The pattern fields in data/registry/detailed.toml select them. src/render/DetailTextures.h generates the texture arrays at load time. A fresh checkout has all three files. No generated PNG export is required. The other building materials have patterns of the same kind ([Building materials](../rendering/building-materials.md)). To check them, enable Detailed building textures and inspect painted walls, boards, tiled roofs, thatch and paving. Run flat_test to check pattern generation and tinting.

### Service entrances

New counter fittings start at local Z 11. The inn is 48 by 40 with a bank chest offset to the side at (6,1,15). The new awning starts four voxels higher so the 21-high hinged panel can swing outward. Old saves keep their placed blocks. Opening a supported shop door can clear matching legacy canopy cloth in the hinge sweep. Other obstructions still stop it. The shopfront steps down one voxel to the promenade. Test with the pathfinder across the step and check room doors on both floors. See [attendants](economy-hub.md#caribbean-attendants).
