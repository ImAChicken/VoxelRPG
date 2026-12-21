# Caribbean Village

Select Caribbean in New World or set server new_world to "caribbean". New islands use 32 by 32 chunks. A northern massif occupies roughly three quarters of the dry land, measured above elevation 167. The port stays at 164. Generated palms supply log skeletons for Round trunks. Hand-placed palms use the voxel model. Original 16 by 16 saves keep their cove, buildings and gate coordinates.

The Caribbean mountain biome starts above elevation 167. Its gumbo limbo and sea grape trees use the natural tree grid, seeded groves, slope checks and a thinning canopy toward the summit. Adjust the species shares and understory in data/registry/decorations.toml under caribbean_mountain. The village and beach keep their placed palms. Previously saved mountain palms remain in saved chunks. Use a new island to see the complete planting change.

Three Sunset Apartments stand north of the shops. Lagoon Hotels flank the beach east and west. Each has five rooms per floor, an outdoor staircase and a shared balcony. Green beds provide 30 resident places. Blue beds provide 20 overnight places. These are normal rest/respawn beds. The counts describe capacity, with no automatic tenants or check-in service.

With the spawn portal enabled, the island gate sits under the round thatched pavilion west of the beach spawn. The clear centre accommodates the frame and both arrival lanes. The repair shop sits on the T-shaped dock.

In the Builder’s Hammer, open Pieces and choose Caribbean. Shop fronts face south at zero rotation. The hotel and apartment pieces are unfurnished shells. Fit a white plaster doorway 12 wide and 27 high into each room and a 10 by 24 ledged door inside it. Generated lodgings use these standard pieces plus separate beds. Place furnishings and doors separately when building by hand. The pavilion is architectural and placing it does not duplicate the portal.

CaribbeanGenerator owns terrain, layout, gateSite and bed offsets. GameSession places the real bed structures and records completed lots in villages.dat. StructureRegistry.cpp builds the models shared with the hammer. See flat_test for checks of room access, bed fit and gate clearance.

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
