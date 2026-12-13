# Trees

A tree is drawn four different ways depending on distance, and all four come
from the same recipe, so they agree with each other.

```mermaid
flowchart LR
    recipe["recipe<br/>decorations.toml [[tree]]"] --> shape["voxel shape<br/>+ rods (limbs)"]
    shape --> near["near: round trunks,<br/>leaf cards over crown blobs"]
    shape --> pics["baked pictures<br/>(tree_impostors)"]
    pics --> far["far: one picture card a tree"]
```

## Recipes and shapes

Trees are recipes in `data/registry/decorations.toml` (`[[tree]]`): trunk
height and lean, branches, crown shape, leaf block, bark, the biomes they grow
in. `world/Decorations.h` builds each recipe into a voxel **shape** once per
variant (`oak_0`, `oak_1`...). There are also four built-in kinds (the classic
world's trees) in `chunk/`.

While building, every piece of wood is recorded as a **rod** (`decor::Limb`:
two end points, two radii, and the voxels it made): `limb()`, or
`ShapeBuilder::beginLimb / endLimb` round a recipe's own `add` calls. **A new
wooden recipe must draw its wood as rods**, or its trunk stays cubes.

Where trees grow is the generator's `treeInCell` (see
[world generation](../world/world-generation.md)); a tree exists only in the
seed until it's chopped.

## Near: round trunks

Settings > Trunks: Round (Cubes is the plain look).

1. `world/TreeSkeleton.h` turns a shape's rods into smooth **lines of rings**
   (once per kind): each ring a centre, a radius and a direction, with the
   distance along the bark.
2. The streamer gives each section the trees that reach into it
   (`TerrainGenerator::treesNear` → `WorldStreamer` → `MeshInput::trees`).
3. `ChunkMesher::treeTrunks` hides the voxels of each **whole** rod (one with
   none of its voxels turned to air: an unchopped tree) and swaps any other
   log for its cube twin, so a chopped tree still shows what's left of it.
4. `render/TubeMesher.h` draws the tubes from the skeleton alone, so there are
   no seams between sections.

### Bark

Each tube vertex carries its bark: the tile, where it is round and along the
trunk, the tint and the pattern. `shaders/smooth.frag` (`paintedBark`) reads
the pattern from `data/textures/bark.png` and cuts it into **2 or 4 flat tones**
of the tree's bark colour, anti-aliased so it stays crisp at any distance.

- The patterns (furrowed, birch, smooth, plated, charred) come from
  `tools/gen_bark_textures.py`. Re-run it; don't hand-edit the png. Keep its
  order in step with `TreeSkeleton.h` `BARK_STYLES`.
- A tree's bark: decorations.toml `bark`, `bark_color`, `bark_tones`; else the
  log block's `bark` and `color` in blocks.toml.

## Near: leaves

Settings > Leaves (Plain, Soft, Cards).

- **Crown blobs** (`shaders/crown.*`): a soft dark mass for the inside of the
  crown, in the leaf block's colour.
- **Leaf cards** (`render/LeafCards.h`, `shaders/leaves.*`): small cards of
  leaf clusters over the blob, tinted with the leaf block's colour, swaying in
  the wind. The cluster pictures come from `tools/gen_leaf_cards.py`
  (`data/textures/leaf_cards.png`). Cards deep in the crown are darker.
- **Card reach** (Settings): cards are drawn out to 150, 220, 300 voxels, or
  **All** (every voxel chunk). Past 300 they thin as the tree shrinks on
  screen, and only the outer, sunlit cards are kept, so the blob is covered by
  bright leaves. The shadow maps use cards only to 300.

## Far: picture cards (impostors)

Settings > Far forest: **Pictures** (default), Crowns (a six-sided double cone
per tree), Flat (the canopy's colour only).

Each tree kind is **baked** into pictures ahead of time and drawn far off as
one camera-facing card.

### The bake

`tree_impostors` (built with the tests; `tests/tree_impostors.cpp` with
`render/ImpostorBake.h`) draws every kind on the CPU from a **6 x 6 dome of
views**, from the side round to straight down. Each view is two pictures:

- the **trunk** (32 px): the round tubes with their bark, or a built-in
  tree's logs;
- the **leaves** (64 px): the game's own leaf cards over a dark core.

A pixel stores *what* is there, not a colour:

| Channel | Holds |
|---|---|
| R | bit 7: drawn; bits 2-3: which leaf block; bits 0-1: the tone |
| G | depth (128 is the card's plane through the tree's middle) |
| B, A | the surface's facing (an octahedral normal) |

It writes `data/textures/tree_impostors_leaves.png`,
`tree_impostors_trunks.png` (one kind per square, stacked) and
`tree_impostors.toml` (each kind's layer, middle and reach).

### Drawing

`render/TreeImpostors.h` and `shaders/impostor.*`. `FarTerrain` asks for one
card per tree (the same `farTree` placement as the real trees). The fragment
shader:

1. finds the **three views nearest** the direction from the tree to the camera
   and their blend weights;
2. in each, looks up the leaves and the trunk under this point of the card,
   **leaves over trunk** (the trunk only where it's clearly in front), so a
   tree seen from above is leaves, not a bare trunk;
3. **lights it live** from the stored facing and tone: the tree's bark colour
   and its leaf block's colour, the frame's sun, fog and haze. Changing a
   colour in the data needs no re-bake.

### Re-baking

After changing a tree recipe, a `[[tree]]`, `bark.png`, `leaf_cards.png`, the
tubes or the leaf cards, run `tree_impostors` from the repo root (about 6 s).
`impostor_test` fails until you do. A kind with no pictures falls back to its
crown. `tree_impostors --pack <name>` bakes a resource pack's own pictures from
its own bark and leaf textures; the game prefers a pack's pictures when it has
them. `--only <kind>` writes a preview png.
