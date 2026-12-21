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
